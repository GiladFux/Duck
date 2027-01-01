#pragma once

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/DuckBossBlock.h"
#include "Boss/DuckBossBody.h"
#include "Boss/DuckDuelBoss.h"
#include "Boss/DuckFoxMark.h"
#include "Camera/CameraActor.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "HAL/PlatformOutputDevices.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

/** What Duck.Boss.Rook and Duck.Boss.Caldera share: one attack at a time in an open arena, ignored or answered. */
namespace DuckGiantBout
{
	struct FPeek : ADuckDuelBoss
	{
		static void Reset(ADuckDuelBoss& Boss, float Delay) { (Boss.*(&FPeek::ResetMove))(Delay); }
		static bool Resting(ADuckDuelBoss& Boss) { return Boss.*(&FPeek::bResting); }
	};

	template <typename T> int32 Count(UWorld* World)
	{
		int32 Found = 0;
		for (TActorIterator<T> It(World); It; ++It) Found += IsValid(*It);
		return Found;
	}
	inline int32 Blocks(UWorld* World)
	{
		int32 Found = 0;
		for (TActorIterator<ADuckBossBlock> It(World); It; ++It) Found += !It->IsBroken();
		return Found;
	}
	inline ADuckDuelBoss* FindBoss(UWorld* World)
	{
		for (TActorIterator<ADuckDuelBoss> It(World); It; ++It) if (!It->IsDead()) return *It;
		return nullptr;
	}
	inline ADuckPlayerCharacter* FindHero(UWorld* World) { return Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn()); }
	inline FVector Middle(UWorld* World) { return World->GetAuthGameMode<ADuckGameMode>()->GetWorldBuilder()->BossArenaCenter - FVector(0., 0., 140.); }
	inline void Put(ACharacter& Who, const FVector& Floor)
	{
		Who.SetActorLocation(Floor + FVector(0., 0., Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.), false, nullptr, ETeleportType::TeleportPhysics);
		Who.GetCharacterMovement()->StopMovementImmediately();
	}
	inline void Heal(ADuckPlayerCharacter& Hero)
	{
		Hero.GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Hero.GetDuckAttributeSet()->GetMaxHealth());
	}
	inline void Shoot(const FString& Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename())) / Name + TEXT(".png"), false, false);
	}
	/** Beside the line between both, so that the whole body is in the picture */
	inline void Watch(UWorld* World, const FVector& Look, const FVector& From)
	{
		auto* PC = World->GetFirstPlayerController();
		TActorIterator<ACameraActor> It(World);
		ACameraActor* Camera = It ? *It : World->SpawnActor<ACameraActor>();
		Camera->SetActorLocationAndRotation(From, (Look - From).Rotation());
		if (PC->GetViewTarget() != Camera) PC->SetViewTarget(Camera);
	}

	/** Walks, jumps and dashes the way the marks on the ground tell him, after a moment to react. */
	struct FDodger
	{
		TMap<TWeakObjectPtr<AActor>, float> Noticed;
		float SinceDash = 9.f;
		bool bJumpSweeps = true;		// A wide sweep is low: over it, not out of it

		void Think(ADuckPlayerCharacter& Hero, float DeltaTime)
		{
			UWorld* World = Hero.GetWorld();
			const FVector Me = Hero.GetCharacterMovement()->GetActorFeetLocation();
			SinceDash += DeltaTime;
			FVector Way = FVector::ZeroVector;
			bool bHurry = false;
			for (TActorIterator<ADuckFoxMark> It(World); It; ++It)
			{
				const FVector To = Me - It->GetCenter();
				if (It->Shape == EDuckFoxMarkShape::Wave)
				{
					const double Pace = (It->Length - It->Width) / FMath::Max(.1f, It->Duration), Gap = To.Size2D() - It->GetRadius();
					if (Gap > 0. && Gap < Pace * .32) Hero.Jump();
					continue;
				}
				float& Seen = Noticed.FindOrAdd(*It);
				if ((Seen += DeltaTime) < .22f) continue;
				const float Left = It->Duration - It->GetAge();
				if (Left > 1.4f) continue;
				const FVector Ahead = It->GetActorForwardVector(), Side(-Ahead.Y, Ahead.X, 0.);
				if (It->Shape == EDuckFoxMarkShape::Lane)
				{
					const double Off = FVector::DotProduct(To, Side), Along = FVector::DotProduct(To, Ahead), Need = It->Width + 80.;
					if (Along < -130. || Along > It->Length + 130. || FMath::Abs(Off) > Need) continue;
					Way += Side * (Off >= 0. ? 1. : -1.);
					bHurry |= Need - FMath::Abs(Off) > Left * 560.;
				}
				else if (It->Shape == EDuckFoxMarkShape::Fan)
				{
					const double Need = It->Length + 70.;
					if (To.Size2D() > Need) continue;
					if (bJumpSweeps && It->Length > 800. && It->Width > 90.f)
					{
						if (Left < .3f) Hero.Jump();
						continue;
					}
					if (It->Width < 180.f && To.Size2D() > 120. && FVector::DotProduct(To.GetSafeNormal2D(), Ahead) < FMath::Cos(FMath::DegreesToRadians(It->Width + 10.f))) continue;
					Way += To.Size2D() > 1. ? To.GetSafeNormal2D() : FVector::RightVector;
					bHurry |= Need - To.Size2D() > Left * 560.;
				}
			}
			for (TActorIterator<ADuckHazardZone> It(World); It; ++It)
			{
				const FVector To = Me - It->GetActorLocation();
				if (!It->bDamagesPlayers || To.Size2D() > It->Radius + 90.) continue;
				Way += To.Size2D() > 1. ? To.GetSafeNormal2D() : FVector::RightVector;
				bHurry |= To.Size2D() < 110.;
			}
			if (Way.IsNearlyZero()) return;
			Hero.AddMovementInput(Way.GetSafeNormal2D(), 1.f);
			if (!bHurry || SinceDash < .45f || Hero.GetDashCharges() < 1) return;
			SinceDash = 0.f;
			const auto* PS = Hero.GetPlayerState<ADuckPlayerState>();
			Hero.GetDuckASC()->TryActivateAbilityByClass(TSubclassOf<UGameplayAbility>(PS->GetSelectedClass()->UtilityAbility.Get()), true);
		}
	};

	struct FCase
	{
		const TCHAR* Name;
		int32 Attack;
		double Distance;			// Of the hero, in front of it
		bool bAnswer;
		TArray<float> Shots;		// Seconds after the start, with -DuckShots
		bool bHurts = true;			// Whoever stands still gets hit
	};

	class FCaseCommand : public IAutomationLatentCommand
	{
	public:
		FCaseCommand(FAutomationTestBase* InTest, UWorld* InWorld, const FCase& InCase) : Test(InTest), World(InWorld), Case(InCase) {}
		virtual ~FCaseCommand() override { if (Watched.IsValid()) Watched->OnDamageTaken.Remove(Listener); }

		virtual bool Update() override
		{
			ADuckPlayerCharacter* Hero = FindHero(World);
			ADuckDuelBoss* Boss = FindBoss(World);
			if (!Hero || !Boss) { Test->AddError(FString(Case.Name) + TEXT(": the hero or the boss is missing")); return true; }
			const float DeltaTime = World->GetDeltaSeconds();
			const bool bShots = FParse::Param(FCommandLine::Get(), TEXT("DuckShots"));
			const FVector Floor = Middle(World);
			if (Age == 0.f)
			{
				FPeek::Reset(*Boss, 1000.f);
				Put(*Boss, Floor - FVector(Case.Distance * .5, 0., 0.));
				Boss->SetActorRotation(FRotator::ZeroRotator);
				Put(*Hero, Floor + FVector(Case.Distance * .5, 0., 0.));
				Hero->RefillDashCharges();
				World->GetFirstPlayerController()->SetControlRotation(FRotator(-14.f, 180.f, 0.f));
			}
			Age += FMath::Max(DeltaTime, KINDA_SMALL_NUMBER);
			if (bShots) Watch(World, Boss->GetActorLocation() * .65 + Hero->GetActorLocation() * .35 + FVector(0., 0., 40.), Boss->GetActorLocation() * .6 + Hero->GetActorLocation() * .4 + FVector(560., -1150., 260.) * (Boss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() > 250.f ? 1.4 : 1.));
			if (Age < 1.1f) return false;
			const FString Name = FString(Case.Name) + (Case.bAnswer ? TEXT(", answered") : TEXT(", ignored"));
			if (!bStarted)
			{
				bStarted = true;
				// It has circled him in the meantime.
				Put(*Boss, Floor - FVector(Case.Distance * .5, 0., 0.));
				Boss->SetActorRotation(FRotator::ZeroRotator);
				Put(*Hero, Floor + FVector(Case.Distance * .5, 0., 0.));
				Hero->GetDuckASC()->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
				Watched = Hero->GetDuckAttributeSet();
				Listener = Watched->OnDamageTaken.AddLambda([this](AActor*, float Damage, bool, FVector) { Hits.Add(FVector2f(Age - Began, Damage)); });
				Began = Age;
				if (!Test->TestTrue(Name + TEXT(": starts"), Boss->ForceAttack(Case.Attack))) return true;
			}
			if (Case.bAnswer) Dodger.Think(*Hero, DeltaTime);
			Heal(*Hero);
			bHint |= World->GetGameState<ADuckGameState>()->BossGimmickPrompt.Contains(TEXT("·"));
			if (bShots && !Case.bAnswer && Case.Shots.IsValidIndex(Shot) && Age - Began >= Case.Shots[Shot])
			{
				Shoot(FString::Printf(TEXT("%s-%d"), *FString(Case.Name).Replace(TEXT(" "), TEXT("")), Shot));
				++Shot;
			}
			if (Boss->GetAttack() == 0 && Ended == 0.f)
			{
				Ended = Age;
				bRested = FPeek::Resting(*Boss);
			}
			// Waves and hazards may outlive the attack. The next attack may not begin.
			if (Ended == 0.f && Age - Began < 14.f) return false;
			if (Boss->GetAttack() == 0 && Age - Ended < 1.f) return false;
			FPeek::Reset(*Boss, 1000.f);
			FString List;
			for (const FVector2f& Hit : Hits) List += FString::Printf(TEXT(" %.1f at %.2f"), Hit.Y, Hit.X);
			UE_LOG(LogTemp, Display, TEXT("GIANTCASE %s: %.2f s%s, hits:%s"), *Name, Ended - Began, bRested ? TEXT(", then worn out") : TEXT(""), List.IsEmpty() ? TEXT(" none") : *List);
			Test->TestTrue(Name + TEXT(": comes to an end"), Ended > 0.f);
			Test->TestTrue(Name + TEXT(": shows a hint"), bHint);
			if (Case.bAnswer) Test->TestEqual(Name + TEXT(": misses"), Hits.Num(), 0);
			else if (Case.bHurts) Test->TestTrue(Name + TEXT(": hits"), Hits.Num() > 0);
			return true;
		}

	private:
		FAutomationTestBase* Test;
		UWorld* World;
		FCase Case;
		FDodger Dodger;
		TArray<FVector2f> Hits;
		TWeakObjectPtr<const UDuckAttributeSet> Watched;
		FDelegateHandle Listener;
		float Age = 0.f, Began = 0.f, Ended = 0.f;
		int32 Shot = 0;
		bool bStarted = false, bHint = false, bRested = false;
	};

	inline UWorld* GiantArenaWorld(FAutomationTestBase& Test)
	{
		UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		const auto* State = World ? World->GetGameState<ADuckGameState>() : nullptr;
		if (!GIsEditor && World && World->GetNetMode() == NM_Standalone && State && State->StagePhase == EDuckStagePhase::MainMenu &&
			World->GetPackage()->GetName() == TEXT("/Game/Duck/Maps/L_DuckArena")) return World;
		Test.AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
		return nullptr;
	}

	/** Brings the hero to the boss of this stage and holds it still. */
	inline void Meet(FAutomationTestBase& Test, UWorld* World, int32 Stage)
	{
		auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
		Mode->StartSinglePlayerRun(1);
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode, Stage]() { Mode->StartStage(Stage); }, .4f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode]() { Mode->ActivateBossPortal(); }, .6f));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([World]() { return World->GetGameState<ADuckGameState>()->StagePhase == EDuckStagePhase::BossFight && FindBoss(World); },
			[&Test]() { Test.AddError(TEXT("The boss never came")); return true; }, 15.f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([World]() { if (auto* Boss = FindBoss(World)) FPeek::Reset(*Boss, 1000.f); }, .1f));
	}

	/** A blow that would kill it several times over only opens the next phase. Pictures at these seconds. */
	inline void NextPhase(FAutomationTestBase& Test, UWorld* World, int32 Phase, TArray<float> Shots, const TCHAR* Name)
	{
		struct FRun { float Age = 0.f; int32 Shot = 0; };
		TSharedRef<FRun> Run = MakeShared<FRun>();
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, &Test]()
		{
			ADuckDuelBoss* Boss = FindBoss(World);
			ADuckPlayerCharacter* Hero = FindHero(World);
			if (!Boss || !Hero) return;
			FPeek::Reset(*Boss, 1000.f);
			Put(*Boss, Middle(World) - FVector(300., 0., 0.));
			Put(*Hero, Middle(World) + FVector(560., 0., 0.));
			for (int32 I = 0; I < 3; ++I) Hero->GetDuckASC()->ApplyDamageToTarget(Boss, 1.e7f, 0.f, DuckTags::Damage_Physical, 0.f, Hero);
			Test.TestFalse(TEXT("No blow skips a phase"), Boss->IsDead());
		}, .2f));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, &Test]()
		{
			ADuckDuelBoss* Boss = FindBoss(World);
			ADuckPlayerCharacter* Hero = FindHero(World);
			if (!Boss || !Hero) return true;
			Heal(*Hero);
			if (Boss->BossPhase != Phase) return false;
			Run->Age += World->GetDeltaSeconds();
			if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots")))
			{
				Watch(World, Boss->GetActorLocation() + FVector(100., 0., 50.), Boss->GetActorLocation() + FVector(1000., -900., 220.));
				if (Shots.IsValidIndex(Run->Shot) && Run->Age >= Shots[Run->Shot]) Shoot(FString::Printf(TEXT("%s-%d"), Name, Run->Shot++));
			}
			if (Boss->AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Invulnerable) || Run->Age < .5f) return false;
			Test.TestTrue(TEXT("The transition releases the boss within 1.65 seconds"), Run->Age < 1.65f);
			FPeek::Reset(*Boss, 1000.f);
			return true;
		}, [&Test, Phase]() { Test.AddError(FString::Printf(TEXT("Phase %d never began"), Phase)); return true; }, 8.f));
	}

	/** Killed in the middle of everything */
	inline void Finish(FAutomationTestBase& Test, UWorld* World, int32 LastAttack, float Into, TArray<float> Shots)
	{
		struct FRun { float Age = 0.f; int32 Shot = 0; FVector Place; };
		TSharedRef<FRun> Run = MakeShared<FRun>();
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=]() { if (auto* Boss = FindBoss(World)) Boss->ForceAttack(LastAttack); }, .5f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, &Test]()
		{
			ADuckDuelBoss* Boss = FindBoss(World);
			ADuckPlayerCharacter* Hero = FindHero(World);
			if (!Boss || !Hero) return;
			Run->Place = Boss->GetActorLocation();
			Test.TestTrue(TEXT("There is something to clean up"), Count<ADuckFoxMark>(World) + Count<ADuckHazardZone>(World) + Blocks(World) > 0);
			Hero->GetDuckASC()->ApplyDamageToTarget(Boss, 1.e7f, 0.f, DuckTags::Damage_Physical, 0.f, Hero);
			Test.TestTrue(TEXT("It can die in its last phase"), Boss->IsDead());
			Test.TestEqual(TEXT("Blocks left"), Blocks(World), 0);
		}, Into));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]()
		{
			Run->Age += World->GetDeltaSeconds();
			if (FParse::Param(FCommandLine::Get(), TEXT("DuckShots")))
			{
				Watch(World, Run->Place, Run->Place + FVector(900., -800., 260.));
				if (Shots.IsValidIndex(Run->Shot) && Run->Age >= Shots[Run->Shot]) Shoot(FString::Printf(TEXT("Death-%d"), Run->Shot++));
			}
			return Run->Age > 4.5f;
		}, []() { return true; }, 9.f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, &Test]()
		{
			Test.TestEqual(TEXT("Marks left"), Count<ADuckFoxMark>(World), 0);
			Test.TestEqual(TEXT("Hazards left"), Count<ADuckHazardZone>(World), 0);
			Test.TestEqual(TEXT("Shots left"), Count<ADuckProjectile>(World), 0);
			Test.TestEqual(TEXT("Wrecks left"), Count<ADuckBossBlock>(World), 0);
			Test.TestEqual(TEXT("Its body is gone"), Count<ADuckDuelBoss>(World), 0);
			Test.TestTrue(TEXT("The stage is cleared"), World->GetGameState<ADuckGameState>()->StagePhase == EDuckStagePhase::StageCleared);
		}, .1f));
	}
}

#endif
