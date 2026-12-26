#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include <type_traits>
#include "Misc/AutomationTest.h"
#include "Boss/DuckFoxBody.h"
#include "Boss/DuckFoxBoss.h"
#include "Boss/DuckFoxMark.h"
#include "Boss/DuckFoxMirage.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "CollisionShape.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Core/DuckContentRegistry.h"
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
#include "Items/DuckInventoryComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

namespace
{
	using E = EDuckFoxAttack;

	/** Reaches into the fight without widening its interface. Never instantiated. */
	struct FFox : ADuckFoxBoss
	{
#define FOX_PEEK(Name) static auto& Name##Of(ADuckFoxBoss& Fox) { return Fox.*(&FFox::Name); }
		FOX_PEEK(Timer) FOX_PEEK(Beat) FOX_PEEK(Attack) FOX_PEEK(Wisps) FOX_PEEK(Waves) FOX_PEEK(Ring) FOX_PEEK(SlamEnds)
		FOX_PEEK(bChained) FOX_PEEK(bResting) FOX_PEEK(ClawSpot) FOX_PEEK(ClawWindup) FOX_PEEK(PounceSpot) FOX_PEEK(Troupe) FOX_PEEK(TricksDone) FOX_PEEK(Performance)
#undef FOX_PEEK
		template <typename F>
		static bool InvokeDash(ADuckFoxBoss& Fox, F Fn, const FVector& To)
		{
			if constexpr (std::is_invocable_v<F, ADuckFoxBoss&, ADuckEnemyCharacter&, const FVector&, float, double, float, bool>)
			{
				return (Fox.*Fn)(Fox, To, .1f, 0., 0.f, false);
			}
			else
			{
				return (Fox.*Fn)(Fox, To, .1f, 0., 0.f, false, false);
			}
		}
		static double DashDistance(ADuckFoxBoss& Fox, const FVector& From, const FVector& To)
		{
			(Fox.*(&FFox::PutOnFloor))(Fox, From);
			if (!InvokeDash(Fox, &FFox::StartDash, To)) return 0.;
			for (int32 Frame = 0; Frame < 72; ++Frame) (Fox.*(&FFox::TickDashes))(1.f / 60.f);
			return FVector::Dist2D(From, Fox.GetActorLocation());
		}
		static bool Start(ADuckFoxBoss& Fox, E Next) { return (Fox.*(&FFox::StartAttack))(Next); }
		static void Reset(ADuckFoxBoss& Fox, float Delay) { (Fox.*(&FFox::ResetMove))(Delay); }
		static void Tick(ADuckFoxBoss& Fox, float Seconds) { (Fox.*(&FFox::TickFight))(Seconds); }
	};

	template <typename T> int32 Count(UWorld* World)
	{
		int32 Found = 0;
		for (TActorIterator<T> It(World); It; ++It) Found += IsValid(*It);
		return Found;
	}

	int32 Standing(UWorld* World)
	{
		int32 Found = 0;
		for (TActorIterator<ADuckFoxMirage> It(World); It; ++It) Found += !It->IsBurrowed();
		return Found;
	}

	FVector FeetOf(const ACharacter& Character) { return Character.GetCharacterMovement()->GetActorFeetLocation(); }

	/** Plays a hero the way someone who knows the fight would: walks, jumps and dashes only, and needs time to react. */
	struct FDodger
	{
		float Reaction = .25f;
		TMap<TWeakObjectPtr<ADuckFoxMark>, float> Noticed;
		float SinceDash = 9.f;
		float SinceWave = 0.f;

		static void Dash(ADuckPlayerCharacter& Hero)
		{
			const auto* PS = Hero.GetPlayerState<ADuckPlayerState>();
			Hero.GetDuckASC()->TryActivateAbilityByClass(TSubclassOf<UGameplayAbility>(PS->GetSelectedClass()->UtilityAbility.Get()), true);
		}

		/** Where to walk. Zero when nothing threatens. */
		FVector Think(ADuckFoxBoss& Fox, ADuckPlayerCharacter& Hero, float DeltaTime)
		{
			UWorld* World = Fox.GetWorld();
			const FVector Me = FeetOf(Hero);
			SinceDash += DeltaTime;
			FVector Way = FVector::ZeroVector;
			bool bHurry = false;

			for (TActorIterator<ADuckFoxMark> It(World); It; ++It)
			{
				float& Seen = Noticed.FindOrAdd(*It);
				Seen += DeltaTime;
				if (Seen < Reaction) continue;
				const FVector From = It->GetActorLocation();
				const FVector Ahead = It->GetActorForwardVector();
				const FVector To = Me - From;
				if (It->Shape == EDuckFoxMarkShape::Lane)
				{
					const FVector Side(-Ahead.Y, Ahead.X, 0.);
					const double Off = FVector::DotProduct(To, Side);
					const double Along = FVector::DotProduct(To, Ahead);
					const double Need = It->Width + 75.;
					if (Along < -120. || Along > It->Length + 120. || FMath::Abs(Off) > Need) continue;
					// Out on the nearer side, unless something burns there and either will do.
					double Out = Off >= 0. ? 1. : -1.;
					for (TActorIterator<ADuckHazardZone> Fire(World); Fire && FMath::Abs(Off) < 90.; ++Fire)
					{
						const double There = FVector::DotProduct(Fire->GetActorLocation() - Me, Side);
						if (FVector::Dist2D(Fire->GetActorLocation(), Me) < 520.) { Out = There > 0. ? -1. : 1.; break; }
					}
					Way += Side * Out;
					const double Left = Need - FMath::Abs(Off);
					bHurry |= It->Width > 100.f && Left > (It->Duration - It->GetAge()) * 560.;
				}
				else if (It->Shape == EDuckFoxMarkShape::Fan)
				{
					const bool bWhole = It->Width >= 180.f;
					if (To.Size2D() > It->Length + 60.f) continue;
					if (!bWhole && To.Size2D() > 120. && FVector::DotProduct(To.GetSafeNormal2D(), Ahead) < FMath::Cos(FMath::DegreesToRadians(It->Width + 8.f))) continue;
					Way += To.GetSafeNormal2D();
					bHurry |= It->Length + 60.f - To.Size2D() > (It->Duration - It->GetAge()) * 560.;
				}
			}
			for (TActorIterator<ADuckHazardZone> It(World); It; ++It)
			{
				const FVector To = Me - It->GetActorLocation();
				if (To.Size2D() < 330.) Way += To.GetSafeNormal2D() * .8;
			}
			for (const auto& Wave : FFox::WavesOf(Fox))
			{
				const double Gap = FVector::Dist2D(Me, Wave.Center) - Wave.Radius;
				if (Wave.Delay <= 0.f && Gap > 0. && Gap < DuckFox::WaveSpeed * .32) Hero.Jump();
			}
			for (const auto& Wisp : FFox::WispsOf(Fox))
			{
				if (Wisp.IsValid() && FVector::Dist(Wisp->GetActorLocation(), Hero.GetActorLocation()) < 520.)
				{
					const FVector Along = Wisp->GetActorForwardVector().GetSafeNormal2D();
					if (Way.IsNearlyZero()) Way = FVector(-Along.Y, Along.X, 0.);
					bHurry = true;
				}
			}
			if (const ADuckFoxMark* Ring = FFox::RingOf(Fox).Get())
			{
				const FVector In = Ring->GetCenter() - Me;
				if (In.Size2D() > Ring->GetRadius() - 330.) Way = Way.GetSafeNormal2D() * .5 + In.GetSafeNormal2D();
			}
			Way = Way.GetSafeNormal2D();
			if (!Way.IsNearlyZero()) Hero.AddMovementInput(Way, 1.f);
			if (bHurry && SinceDash > .45f && Hero.GetDashCharges() > 0)
			{
				SinceDash = 0.f;
				Dash(Hero);
			}
			return Way;
		}
	};

	struct FFoxCase
	{
		const TCHAR* Name;
		E Attack;
		int32 Phase;
		FVector Place;			// Of the hero, seen from her
		bool bAnswer;
	};

	/** Everything the attacks have in common: she stands in the open, does one thing, and waits. */
	class FFoxCaseCommand : public IAutomationLatentCommand
	{
	public:
		FFoxCaseCommand(FAutomationTestBase* InTest, UWorld* InWorld, const FFoxCase& InCase) : Test(InTest), World(InWorld), Case(InCase) {}
		virtual ~FFoxCaseCommand() override
		{
			if (Watched.IsValid()) Watched->OnDamageTaken.Remove(Listener);
		}

		virtual bool Update() override
		{
			auto* Hero = Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn());
			TActorIterator<ADuckFoxBoss> Found(World);
			if (!Hero || !Found) { Test->AddError(TEXT("The hero or the fox is missing")); return true; }
			ADuckFoxBoss& Fox = **Found;
			const float DeltaTime = World->GetDeltaSeconds();
			const FVector Middle = World->GetAuthGameMode<ADuckGameMode>()->GetWorldBuilder()->BossArenaCenter - FVector(0., 0., 140.);
			const auto* Stats = Hero->GetDuckAttributeSet();
			if (Age == 0.f)
			{
				for (TActorIterator<ADuckHazardZone> It(World); It; ++It) It->Destroy();
				for (TActorIterator<ADuckProjectile> It(World); It; ++It) It->Destroy();
				FFox::Reset(Fox, 1000.f);
				FFox::WispsOf(Fox).Reset();
				Fox.BossPhase = Case.Phase;
				Fox.SetActorLocation(Middle + FVector(0., 0., 168.), false, nullptr, ETeleportType::TeleportPhysics);
				Hero->SetActorLocation(Middle + Case.Place + FVector(0., 0., 96.), false, nullptr, ETeleportType::TeleportPhysics);
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->GetDuckASC()->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
				Hero->RefillDashCharges();
				World->GetFirstPlayerController()->SetControlRotation(FRotator(-14.f, (-Case.Place).Rotation().Yaw, 0.f));
			}
			Age += FMath::Max(DeltaTime, KINDA_SMALL_NUMBER);
			if (Age < .4f) return false;
			if (!bStarted)
			{
				bStarted = true;
				Watched = Stats;
				Listener = Stats->OnDamageTaken.AddLambda([this](AActor*, float Damage, bool, FVector) { Hits.Add(Damage); });
				if (!Test->TestTrue(FString(Case.Name) + TEXT(" starts"), FFox::Start(Fox, Case.Attack))) return true;
				Began = Age;
				Test->TestFalse(FString(Case.Name) + TEXT(" has a hint"), World->GetGameState<ADuckGameState>() == nullptr);
			}
			if (Case.bAnswer) Dodger.Think(Fox, *Hero, DeltaTime);
			// Keep the hero standing through whatever he does not answer.
			Hero->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());

			bool bBusy = Fox.GetAttack() != E::None || !FFox::WavesOf(Fox).IsEmpty() || Count<ADuckHazardZone>(World) > 0 || Count<ADuckProjectile>(World) > 0;
			if (Fox.GetAttack() == E::None)
			{
				FFox::TimerOf(Fox) = 1000.f;
				if (Ended == 0.f) Ended = Age;
			}
			else
			{
				const FString& Hint = World->GetGameState<ADuckGameState>()->BossGimmickPrompt;
				bHint |= Hint.Contains(TEXT("·"));
			}
			const float Shots[] = {.45f, 1.05f, 1.7f, 2.6f, 4.5f};
			if (!Case.bAnswer && Shot < UE_ARRAY_COUNT(Shots) && Age - Began > Shots[Shot] && Fox.GetAttack() != E::None)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename()))
					/ FString::Printf(TEXT("%s-%d.png"), *FString(Case.Name).Replace(TEXT(" "), TEXT("")), Shot), true, false);
				++Shot;
			}
			if (bBusy && Age < 26.f) return false;

			FString List;
			for (float Hit : Hits) List += FString::Printf(TEXT(" %.1f"), Hit);
			Test->AddInfo(FString::Printf(TEXT("%s, %s: %.2f s, hits:%s"), Case.Name, Case.bAnswer ? TEXT("answered") : TEXT("ignored"), Ended - Began, List.IsEmpty() ? TEXT(" none") : *List));
			UE_LOG(LogTemp, Display, TEXT("FOXCASE %s, %s: %.2f s, hits:%s"), Case.Name, Case.bAnswer ? TEXT("answered") : TEXT("ignored"), Ended - Began, List.IsEmpty() ? TEXT(" none") : *List);
			Test->TestFalse(FString(Case.Name) + TEXT(" comes to an end"), bBusy);
			Test->TestTrue(FString(Case.Name) + TEXT(" shows a hint"), bHint);
			if (Case.bAnswer) Test->TestEqual(FString(Case.Name) + TEXT(" misses whoever answers it"), Hits.Num(), 0);
			else Test->TestTrue(FString(Case.Name) + TEXT(" hits whoever ignores it"), Hits.Num() > 0);
			return true;
		}

	private:
		FAutomationTestBase* Test;
		UWorld* World;
		FFoxCase Case;
		FDodger Dodger;
		TArray<float> Hits;
		TWeakObjectPtr<const UDuckAttributeSet> Watched;
		FDelegateHandle Listener;
		float Age = 0.f, Began = 0.f, Ended = 0.f;
		int32 Shot = 0;
		bool bStarted = false, bHint = false;
	};

	UWorld* ArenaWorld(FAutomationTestBase& Test)
	{
		UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		const auto* State = World ? World->GetGameState<ADuckGameState>() : nullptr;
		if (!GIsEditor && World && World->GetNetMode() == NM_Standalone && State && State->StagePhase == EDuckStagePhase::MainMenu &&
			World->GetPackage()->GetName() == TEXT("/Game/Duck/Maps/L_DuckArena")) return World;
		Test.AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
		return nullptr;
	}

	ADuckFoxBoss* FindFox(UWorld* World)
	{
		TActorIterator<ADuckFoxBoss> It(World);
		return It && !It->IsDead() ? *It : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckFoxBossTest, "Duck.FoxBoss",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDuckFoxBossTest::RunTest(const FString& Parameters)
{
	UWorld* World = ArenaWorld(*this);
	if (!World) return false;
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* State = World->GetGameState<ADuckGameState>();

	// 1. Choosing: never three in a row, never the same order, nothing before its phase.
	for (int32 Phase = 1; Phase <= 3; ++Phase)
	{
		E Last = E::None, Before = E::None;
		TMap<E, int32> Seen;
		bool bThrice = false;
		for (int32 I = 0; I < 3000; ++I)
		{
			const E Next = ADuckFoxBoss::PickAttack(Phase, FMath::FRandRange(100., 3000.), I % 9 == 0, I % 12 == 0, Last, Before);
			bThrice |= Next == Last && Next == Before;
			Before = Last;
			Last = Next;
			++Seen.FindOrAdd(Next);
		}
		TestFalse(TEXT("Never the same attack three times in a row"), bThrice);
		TestEqual(TEXT("Attacks in this phase"), Seen.Num(), 3 + Phase);
		TestEqual(TEXT("Tail Slam needs phase 2"), Seen.Contains(E::TailSlam), Phase >= 2);
		TestEqual(TEXT("Wildfire Hunt needs phase 3"), Seen.Contains(E::WildfireHunt), Phase == 3);
	}

	// 2. Party scaling. Health, attack and what really appears is in Duck.PartyScaling.
	TestEqual(TEXT("Solo wisps"), ADuckFoxBoss::WispCount(1, 1), 5);
	TestEqual(TEXT("Wisps for four in phase 3"), ADuckFoxBoss::WispCount(3, 4), 15);
	for (int32 Phase = 1; Phase <= 3; ++Phase) for (int32 Players = 2; Players <= 4; ++Players)
	{
		TestTrue(TEXT("More players, more wisps, but fewer for each"), ADuckFoxBoss::WispCount(Phase, Players) > ADuckFoxBoss::WispCount(Phase, Players - 1) &&
			ADuckFoxBoss::WispCount(Phase, Players) < Players * ADuckFoxBoss::WispCount(Phase, 1));
		TestTrue(TEXT("More players, more illusions"), ADuckFoxBoss::MirageCount(Phase, Players) > ADuckFoxBoss::MirageCount(Phase, Players - 1));
	}

	Mode->StartSinglePlayerRun(1);
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode]() { Mode->ActivateBossPortal(); }, .6f));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]() { return State->StagePhase == EDuckStagePhase::BossFight && FindFox(World); },
		[this]() { AddError(TEXT("The fox never came")); return true; }, 12.f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World, State]()
	{
		ADuckFoxBoss* Fox = FindFox(World);
		if (!Fox) return;
		TestTrue(TEXT("Stage one is the fox"), Fox->Form == EDuckBossForm::NineTailedFox && State->BossTitle.Contains(TEXT("SORREL")));
		// Test actual dashes between the two rows, then directly towards
		// each brazier. The warning and the dash must stop before the tower.
		const FVector Middle = World->GetAuthGameMode<ADuckGameMode>()->GetWorldBuilder()->BossArenaCenter - FVector(0., 0., 140.);
		const FTransform Before = Fox->GetActorTransform();
		auto HasStaticOverlap = [World](const ADuckFoxBoss& InFox) -> bool
		{
			const FVector Feet = FeetOf(InFox);
			const FCollisionShape Capsule = FCollisionShape::MakeCapsule(UDuckFoxBody::Radius - 2.f, UDuckFoxBody::HalfHeight - 15.f);
			return World->OverlapAnyTestByObjectType(
				Feet + FVector(0., 0., UDuckFoxBody::HalfHeight + 14.),
				FQuat::Identity,
				FCollisionObjectQueryParams(ECC_WorldStatic),
				Capsule);
		};
		for (const double X : {-2450., -3550., 4450.})
		{
			const double Direction = X == -3550. ? 1. : FMath::Sign(X);
			for (const double Side : {-1., 0., 1.})
			{
				const FVector Tower = Middle + FVector(X, Side * (X > 0. ? 1050. : 860.), 0.);
				const double Travel = FFox::DashDistance(*Fox, Tower - FVector(900. * Direction, 0., 0.), Tower + FVector(450. * Direction, 0., 0.));
				const FString Label = FString::Printf(TEXT("Brazier row %.0f side %.0f dash %.0f cm"), X, Side, Travel);
				AddInfo(Label);
				TestTrue(Label, Side == 0. ? Travel > 1330. : Travel > 380. && Travel < 800.);
				TestFalse(Label + TEXT(" ends clear of static collision"), HasStaticOverlap(*Fox));
			}
		}
		// Grazing dashes past processional and inner sanctum braziers must stop or clear with zero WorldStatic overlap.
		static const FVector2D GrazingBraziers[] = {
			{-2450.,   860.},
			{ 4450.,  1050.},
			{ 2990.,  1320.},
			{-2990., -1320.}
		};
		for (const FVector2D& Brazier : GrazingBraziers)
		{
			const double Direction = FMath::Sign(Brazier.X);
			const FVector Tower = Middle + FVector(Brazier.X, Brazier.Y, 0.);
			for (const double Offset : {170., 230.})
			{
				for (const double SideSign : {-1., 1.})
				{
					const FVector Lateral(0., SideSign * Offset, 0.);
					const double Travel = FFox::DashDistance(
						*Fox,
						Tower - FVector(900. * Direction, 0., 0.) + Lateral,
						Tower + FVector(450. * Direction, 0., 0.) + Lateral);
					const FString Label = FString::Printf(
						TEXT("Brazier graze (%.0f, %.0f) offset %+.0f cm dash %.0f cm"),
						Brazier.X, Brazier.Y, SideSign * Offset, Travel);
					AddInfo(Label);
					TestFalse(Label + TEXT(" ends clear of static collision"), HasStaticOverlap(*Fox));
				}
			}
		}
		Fox->SetActorTransform(Before, false, nullptr, ETeleportType::TeleportPhysics);
		UE_LOG(LogTemp, Display, TEXT("FOXCASE stats: health %.0f attack %.1f speed %.0f"), Fox->AttributeSet->GetMaxHealth(), Fox->AttributeSet->GetAttackPower(), Fox->AttributeSet->GetMoveSpeed());
	}, .1f));

	// 3. Every attack hits whoever stands still and misses whoever answers it.
	static const FFoxCase Cases[] = {
		{TEXT("Ember Dash"), E::EmberDash, 1, FVector(900., 0., 0.), false},
		{TEXT("Ember Dash"), E::EmberDash, 1, FVector(900., 0., 0.), true},
		{TEXT("Ember Dash phase 3"), E::EmberDash, 3, FVector(1000., 0., 0.), true},
		{TEXT("Claw Combo"), E::ClawCombo, 1, FVector(330., 0., 0.), false},
		{TEXT("Claw Combo"), E::ClawCombo, 1, FVector(330., 0., 0.), true},
		{TEXT("Pounce"), E::Pounce, 1, FVector(900., 0., 0.), false},
		{TEXT("Pounce"), E::Pounce, 1, FVector(900., 0., 0.), true},
		{TEXT("Foxfire Fan"), E::FoxfireFan, 1, FVector(1200., 0., 0.), false},
		{TEXT("Foxfire Fan"), E::FoxfireFan, 1, FVector(1200., 0., 0.), true},
		{TEXT("Foxfire Fan phase 3"), E::FoxfireFan, 3, FVector(1200., 0., 0.), true},
		{TEXT("Tail Slam"), E::TailSlam, 2, FVector(260., 0., 0.), false},
		{TEXT("Tail Slam"), E::TailSlam, 2, FVector(700., 0., 0.), true},
		{TEXT("Wildfire Hunt"), E::WildfireHunt, 3, FVector(1000., 0., 0.), false},
		{TEXT("Wildfire Hunt"), E::WildfireHunt, 3, FVector(1000., 0., 0.), true}
	};
	for (const FFoxCase& Case : Cases) ADD_LATENT_AUTOMATION_COMMAND(FFoxCaseCommand(this, World, Case));

	// 4. Stuns only make her flinch.
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		ADuckFoxBoss* Fox = FindFox(World);
		if (!Fox) return;
		FFox::Reset(*Fox, 1.f);
		for (int32 I = 0; I < 20; ++I)
		{
			Fox->AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Stunned, 5.f, 0.f);
			FFox::Tick(*Fox, .01f);
			TestFalse(TEXT("No stun lasts on her"), Fox->AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned));
			TestTrue(TEXT("Nor does it root her"), Fox->GetCharacterMovement()->MaxWalkSpeed >= Fox->AttributeSet->GetMoveSpeed() * .8f && Fox->GetCharacterMovement()->MaxWalkSpeed > 500.f);
		}
		// Twenty stuns in a row cost her one short delay.
		TestEqual(TEXT("Time lost to twenty stuns"), FFox::TimerOf(*Fox), 1.f - .2f + DuckFox::FlinchDelay, .02f);
	}, .1f));

	// 5. Both Masquerades, started by blows that would have killed her several times over.
	struct FTrick { float Seen = 0.f; float Began = 0.f; int32 Most = 0; int32 Kills = 0, Gold = 0, XP = 0; float Boss = 0.f, Bank = 0.f; bool bGone = false; int32 Step = 0; };
	for (int32 Trick = 0; Trick < 2; ++Trick)
	{
		TSharedRef<FTrick> Run = MakeShared<FTrick>();
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
		{
			ADuckFoxBoss* Fox = FindFox(World);
			auto* Hero = Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn());
			if (!Fox || !Hero) return;
			FFox::Reset(*Fox, 1000.f);
			for (int32 I = 0; I < 4; ++I) Hero->GetDuckASC()->ApplyDamageToTarget(Fox, 1.e6f, 0.f, DuckTags::Damage_Physical, 0.f, Hero);
			TestFalse(TEXT("A huge blow cannot skip a Masquerade"), Fox->IsDead());
			TestEqual(TEXT("It stops at the threshold"), Fox->GetHealthPercent(), DuckFox::TrickAt[Trick], .001f);
		}, .2f));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this]()
		{
			ADuckFoxBoss* Fox = FindFox(World);
			auto* Hero = Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn());
			if (!Fox || !Hero) return true;
			auto* PS = Hero->GetPlayerState<ADuckPlayerState>();
			const auto* Stats = Hero->GetDuckAttributeSet();
			Hero->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
			Run->Seen += World->GetDeltaSeconds();
			Run->bGone |= Fox->IsBurrowed();
			Run->Most = FMath::Max(Run->Most, Standing(World));
			if (Run->Step == 0)
			{
				if (Standing(World) == 0) return false;
				Run->Step = 1;
				Run->Began = Run->Seen;
				TestTrue(TEXT("She was gone for a moment"), Run->bGone);
				TestEqual(TEXT("Phase"), Fox->BossPhase, Trick + 2);
				TestEqual(TEXT("Illusions"), Standing(World), ADuckFoxBoss::MirageCount(Trick + 2, 1));
				TestTrue(TEXT("The HUD does not point her out"), State->bBossMasked);
				TestFalse(TEXT("She can be hurt during the trick"), Fox->AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
				for (TActorIterator<ADuckFoxMirage> It(World); It; ++It)
				{
					TestTrue(TEXT("An illusion is a boss to every relic, under the same name"), It->IsBoss() && It->DisplayTitle == Fox->DisplayTitle);
					TestTrue(TEXT("An illusion has the same tails and size"), It->GetBody()->GetLook().LitTails == Fox->GetBody()->GetLook().LitTails && It->GetActorScale3D().Equals(Fox->GetActorScale3D()));
					TestTrue(TEXT("Only the illusion lacks a shadow"), It->GetBody()->GetLook().bMirage && !Fox->GetBody()->GetLook().bMirage);
				}
			}
			if (Run->Step == 1 && Run->Seen > Run->Began + .5f)
			{
				Run->Step = 2;
				FScreenshotRequest::RequestScreenshot(FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename()))
					/ FString::Printf(TEXT("Masquerade-%d.png"), Trick), true, false);
				return false;
			}
			if (Trick == 1)
			{
				// Left alone, the trick wears off.
				if (Fox->GetAttack() == E::Masquerade) return false;
				UE_LOG(LogTemp, Display, TEXT("FOXCASE Masquerade ignored: %.1f s"), Run->Seen - Run->Began);
				TestTrue(TEXT("It ends by itself"), Run->Seen - Run->Began < 16.f);
				TestEqual(TEXT("Without illusions left"), Standing(World), 0);
				return true;
			}
			if (Run->Step == 2 && Run->Seen > Run->Began + 1.f)
			{
				Run->Step = 3;
				TActorIterator<ADuckFoxMirage> Mirage(World);
				Run->Kills = PS->RunStats.Kills;
				Run->Gold = PS->GetInventoryComponent()->Gold;
				Run->XP = PS->GetRunXP();
				Run->Bank = PS->RunStats.DamageDealt;
				Run->Boss = Fox->AttributeSet->GetHealth();
				const int32 Hazards = Count<ADuckHazardZone>(World), Shots = Count<ADuckProjectile>(World);
				Hero->GetDuckASC()->ApplyDamageToTarget(*Mirage, 0.f, 1.f, DuckTags::Damage_Physical, 1.f, Hero);
				TestTrue(TEXT("One hit bursts it"), Mirage->IsBurrowed());
				TestEqual(TEXT("It leaves foxfire behind"), Count<ADuckHazardZone>(World), Hazards + 1);
				TestTrue(TEXT("And wisps for the shooter"), Count<ADuckProjectile>(World) >= Shots + 3);
				TestTrue(TEXT("The trick goes on"), Fox->GetAttack() == E::Masquerade && Fox->AttributeSet->GetHealth() == Run->Boss);
			}
			if (Run->Step == 3 && Run->Seen > Run->Began + 2.6f)
			{
				Run->Step = 4;
				TestTrue(TEXT("No kill, gold, XP or credit for it"), PS->RunStats.Kills == Run->Kills && PS->GetInventoryComponent()->Gold == Run->Gold &&
					PS->GetRunXP() == Run->XP && PS->RunStats.DamageDealt == Run->Bank);
				Hero->GetDuckASC()->ApplyDamageToTarget(Fox, 40.f, 0.f, DuckTags::Damage_Physical, 0.f, Hero);
				Run->Bank = Run->Boss - Fox->AttributeSet->GetHealth();
				TestTrue(TEXT("The real one feels it"), Run->Bank > 0.f);
				return false;
			}
			if (Run->Step == 4)
			{
				Run->Step = 5;
				return false;
			}
			if (Run->Step != 5) return false;
			TestTrue(TEXT("Finding her ends the trick"), Fox->GetAttack() == E::None && Standing(World) == 0);
			TestTrue(TEXT("A short breather, no slump"), FFox::TimerOf(*Fox) <= DuckFox::FoundRest && FFox::bRestingOf(*Fox) &&
				!Fox->AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned));
			const float Before = Fox->AttributeSet->GetHealth();
			TestTrue(TEXT("She takes bonus damage"), Fox->GetBonusDamageTaken() >= DuckFox::FoundBonus - .001f && Before > 0.f);
			return true;
		}, [this]() { AddError(TEXT("The Masquerade hung")); return true; }, 25.f));
	}

	// 6. Nothing outlives her, killed in the middle of everything.
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		ADuckFoxBoss* Fox = FindFox(World);
		if (!Fox) return;
		FFox::Reset(*Fox, 0.f);
		TestTrue(TEXT("Fan"), FFox::Start(*Fox, E::FoxfireFan));
	}, .5f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		ADuckFoxBoss* Fox = FindFox(World);
		auto* Hero = Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn());
		if (!Fox || !Hero) return;
		FFox::Reset(*Fox, 0.f);
		FFox::Start(*Fox, E::WildfireHunt);
		TestTrue(TEXT("There is something to clean up"), Count<ADuckFoxMark>(World) > 0);
		Hero->GetDuckASC()->ApplyDamageToTarget(Fox, 1.e6f, 0.f, DuckTags::Damage_Physical, 0.f, Hero);
		TestTrue(TEXT("After both tricks she can die"), Fox->IsDead());
	}, 1.7f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World, State]()
	{
		TestEqual(TEXT("Marks left"), Count<ADuckFoxMark>(World), 0);
		TestEqual(TEXT("Hazards left"), Count<ADuckHazardZone>(World), 0);
		TestEqual(TEXT("Shots left"), Count<ADuckProjectile>(World), 0);
		TestEqual(TEXT("Illusions left"), Count<ADuckFoxMirage>(World), 0);
		TestTrue(TEXT("The stage is cleared"), State->StagePhase == EDuckStagePhase::StageCleared);
	}, .3f));

	// 7. Removed in the middle of a trick, as F6 does.
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World, Mode]()
	{
		TestEqual(TEXT("Her body is gone"), Count<ADuckFoxBoss>(World), 0);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Center = Mode->GetWorldBuilder()->BossArenaCenter;
		auto* Fox = World->SpawnActor<ADuckFoxBoss>(Center + FVector(300., 0., 120.), FRotator::ZeroRotator, Params);
		Fox->InitBossForStage(6, 3.f, Center);
		TestTrue(TEXT("The next loop is harder"), Fox->Form == EDuckBossForm::NineTailedFox && Fox->AttributeSet->GetMaxHealth() > 4000.f);
		auto* Hero = Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn());
		Hero->GetDuckASC()->ApplyDamageToTarget(Fox, 1.e6f, 0.f, DuckTags::Damage_Physical, 0.f, Hero);
	}, 2.6f));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([World]() { return Standing(World) > 0; }, [this]() { AddError(TEXT("No second Masquerade")); return true; }, 5.f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, World]()
	{
		if (ADuckFoxBoss* Fox = FindFox(World)) Fox->Destroy();
		TestEqual(TEXT("Illusions go with her"), Count<ADuckFoxMirage>(World), 0);
		TestEqual(TEXT("Marks go with her"), Count<ADuckFoxMark>(World), 0);
	}, 1.8f));
	return true;
}

// ---------------------------------------------------------------- A whole fight

/** Measures the fight: every hero at the level and threat of a normal first stage, against a real fox. The numbers go to the log. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckFoxDuelTest, "Duck.FoxDuel",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDuckFoxDuelTest::RunTest(const FString& Parameters)
{
	UWorld* World = ArenaWorld(*this);
	if (!World) return false;
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	int32 HeroClass = 0;
	FParse::Value(FCommandLine::Get(), TEXT("DuckHero="), HeroClass);
	Mode->StartSinglePlayerRun(HeroClass);
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode]() { Mode->ActivateBossPortal(); }, .6f));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]() { return FindFox(World) != nullptr; }, [this]() { AddError(TEXT("The fox never came")); return true; }, 12.f));

	struct FDuel
	{
		FDodger Dodger;
		float Seconds = 0.f, Taken = 0.f, Biggest = 0.f, Life = 0.f, Combat = 0.f;
		int32 Hits = 0, Deaths = 0;
		float Next[3] = {};
		TMap<FString, int32> By;
		TMap<FString, FVector2f> Dealt;	// damage and hits by the kind of hit
		bool bReady = false;
	};
	TSharedRef<FDuel> Duel = MakeShared<FDuel>();
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this]()
	{
		auto* PC = World->GetFirstPlayerController();
		auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		ADuckFoxBoss* Fox = FindFox(World);
		if (!Hero) return true;
		auto* PS = Hero->GetPlayerState<ADuckPlayerState>();
		auto* ASC = Hero->GetDuckASC();
		const auto* Stats = Hero->GetDuckAttributeSet();
		if (!Duel->bReady)
		{
			Duel->bReady = true;
			Duel->Dodger.Reaction = .35f;
			// Fifty, seventy-eight and a hundred and twenty: level 4, about what stage 1 pays.
			PS->AddRunXP(50 + 78 + 120);
			Fox->InitBossForStage(1, 1.55f, Mode->GetWorldBuilder()->BossArenaCenter);
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
			Duel->Life = Stats->GetHealth() + Stats->GetShield();
			Stats->OnDamageTaken.AddLambda([Duel, World](AActor*, float Damage, bool, FVector)
			{
				Duel->Taken += Damage;
				Duel->Biggest = FMath::Max(Duel->Biggest, Damage);
				++Duel->Hits;
				if (ADuckFoxBoss* Now = FindFox(World)) ++Duel->By.FindOrAdd(World->GetGameState<ADuckGameState>()->BossGimmickPrompt.Left(26));
			});
			Fox->AttributeSet->OnDamageTaken.AddLambda([Duel](AActor* From, float Damage, bool bCrit, FVector)
			{
				const auto* Source = Cast<ADuckPlayerCharacter>(From);
				if (!Source || !Source->GetDuckASC()) return;
				const FDuckProcInfo& Hit = Source->GetDuckASC()->GetCurrentHit();
				Duel->Dealt.FindOrAdd(FString::Printf(TEXT("%s proc %.2f%s"), Hit.bMainAttack ? TEXT("main") : TEXT("skill"), Hit.Coefficient, bCrit ? TEXT(" crit") : TEXT(""))) += FVector2f(Damage, 1.f);
			});
			UE_LOG(LogTemp, Display, TEXT("FOXDUEL hero %d level %d: health %.0f barrier %.0f attack %.1f; fox health %.0f attack %.1f"), HeroClass, PS->GetRunLevel(),
				Stats->GetMaxHealth(), Stats->GetMaxShield(), Stats->GetAttackPower(), Fox->AttributeSet->GetMaxHealth(), Fox->AttributeSet->GetAttackPower());
		}
		if (!Fox)
		{
			FString Causes;
			for (const auto& Pair : Duel->By) Causes += FString::Printf(TEXT(" [%s x%d]"), *Pair.Key, Pair.Value);
			UE_LOG(LogTemp, Display, TEXT("FOXDUEL hero %d won in %.1f s: %d hits, %.0f damage taken of %.0f life, biggest %.1f, fell %d times.%s"),
				HeroClass, Duel->Seconds, Duel->Hits, Duel->Taken, Duel->Life, Duel->Biggest, Duel->Deaths, *Causes);
			for (const auto& Pair : Duel->Dealt) UE_LOG(LogTemp, Display, TEXT("FOXDUEL hero %d dealt %.0f in %.0f hits: %s"), HeroClass, Pair.Value.X, Pair.Value.Y, *Pair.Key);
			TestTrue(TEXT("The fight ends in reasonable time"), Duel->Seconds > 45.f && Duel->Seconds < 240.f);
			return true;
		}
		const float DeltaTime = World->GetDeltaSeconds();
		Duel->Seconds += DeltaTime;
		if (Stats->GetHealth() < Stats->GetMaxHealth() * .25f)
		{
			++Duel->Deaths;		// Would soon be down. Counted, then patched up to see the rest of the fight.
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
		}

		// Aim at her, or during a trick at the nearest fox for want of better eyes.
		ADuckEnemyCharacter* Aim = Fox;
		if (Fox->GetAttack() == E::Masquerade)
		{
			for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
			{
				if (It->IsBurrowed() || It->IsDead()) continue;
				if (Aim->IsBurrowed() || FVector::Dist(It->GetActorLocation(), Hero->GetActorLocation()) < FVector::Dist(Aim->GetActorLocation(), Hero->GetActorLocation())) Aim = *It;
			}
		}
		const FVector Eye = Hero->GetActorLocation() + FVector(0., 0., 60.);
		PC->SetControlRotation((Aim->GetActorLocation() - Eye).Rotation());
		const FVector Way = Duel->Dodger.Think(*Fox, *Hero, DeltaTime);
		const double Gap = FVector::Dist2D(Aim->GetActorLocation(), Hero->GetActorLocation());
		const bool bMelee = HeroClass == 0 || HeroClass == 3 || HeroClass == 4;
		if (Way.IsNearlyZero())
		{
			const FVector To = (Aim->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
			const FVector Side(-To.Y, To.X, 0.);
			const double Best = bMelee ? 260. : 1050.;
			Hero->AddMovementInput((Gap > Best + 80. ? To : Gap < Best - 80. ? -To : Side).GetSafeNormal2D(), 1.f);
		}
		// Nobody attacks while dodging, or lands everything in between.
		if (Aim->IsBurrowed() || !Way.IsNearlyZero() || FMath::Fmod(Duel->Seconds, 2.f) > 1.3f) return false;
		const FGameplayTag Inputs[] = {DuckTags::Ability_Primary, DuckTags::Ability_Secondary, DuckTags::Ability_Special};
		for (int32 I = 0; I < 3; ++I)
		{
			if ((Duel->Next[I] -= DeltaTime) > 0.f) continue;
			Duel->Next[I] = I ? 1.1f : .12f;
			ASC->AbilityInputTagPressed(Inputs[I]);
			ASC->AbilityInputTagReleased(Inputs[I]);
		}
		return false;
	}, [this, World]()
	{
		if (ADuckFoxBoss* Fox = FindFox(World)) AddError(FString::Printf(TEXT("She still has %.0f%% health"), Fox->GetHealthPercent() * 100.f));
		return true;
	}, 260.f));
	return true;
}

#endif
