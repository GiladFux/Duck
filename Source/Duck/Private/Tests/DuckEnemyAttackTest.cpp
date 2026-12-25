#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "Items/DuckRelicComponent.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckEnemyAttackTest, "Duck.Enemies",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace DuckEnemyAttackTest
{
	struct FRun
	{
		ADuckPlayerCharacter* Hero = nullptr;
		ADuckEnemyCharacter* Enemy = nullptr;
		FVector Home, Forward, Right, Start;
		float Age = 0.f;
		TArray<float> Hits;		// Seconds after the attack began
		TSet<const ADuckProjectile*> Shots;
		TSet<const ADuckHazardZone*> Zones;
		TArray<FVector> ZonePlaces;
		float TopSpeed = 0.f, RushAt = -1.f;
		int32 Rushes = 0;
		bool bFast = false;
		float ShotSpeed = 0.f;
		bool bMark = false;		// Free for a case to use
	};

	struct FCase
	{
		const TCHAR* Name;
		const TCHAR* Enemy;
		int32 Attack;
		float Distance;
		float Seconds;
		TFunction<void(FRun&)> Each;
		TFunction<void(FAutomationTestBase&, FRun&)> Check;
		TArray<float> Pictures;
		TFunction<void(FRun&)> Before;	// While the enemy settles
	};

	// Runs the cases one after another on the same open ground.
	class FPlay : public IAutomationLatentCommand
	{
	public:
		FPlay(FAutomationTestBase* InTest, UWorld* InWorld, FString InOutput, TArray<FCase> InCases)
			: Test(InTest), World(InWorld), Output(MoveTemp(InOutput)), Cases(MoveTemp(InCases)), NextTime(InWorld->GetTimeSeconds() + 4.) {}

		virtual bool Update() override
		{
			UWorld* Game = World.Get();
			auto* PC = Game ? Game->GetFirstPlayerController() : nullptr;
			auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
			if (!Test->TestNotNull(TEXT("Hero"), Hero)) return true;
			const double Now = Game->GetTimeSeconds();
			if (Now < NextTime) return false;
			auto* Stats = Hero->GetPlayerState<ADuckPlayerState>();

			if (Phase == 0)
			{
				if (Index == Cases.Num())
				{
					Stats->GetDuckAttributeSet()->OnDamageTaken.Remove(Listener);
					Game->RemoveOnActorSpawnedHandler(SpawnListener);
					return true;
				}
				if (Index == 0)
				{
					Home = Hero->GetActorLocation();
					Forward = Hero->GetActorForwardVector().GetSafeNormal2D();
					Stats->GetRelicComponent()->ClearRelics();
					// A shot can hit in the frame it appears, so count the spawns. Nobody else shoots here.
					SpawnListener = Game->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([this](AActor* Actor)
					{
						if (Phase == 2 && Actor->IsA<ADuckProjectile>()) Run.Shots.Add(static_cast<ADuckProjectile*>(Actor));
					}));
					Listener = Stats->GetDuckAttributeSet()->OnDamageTaken.AddLambda([this](AActor* Source, float Damage, bool, FVector) { if (Damage > 0.f && Source == Run.Enemy) Run.Hits.Add(Run.Age); });
				}
				for (TActorIterator<ADuckEnemyCharacter> It(Game); It; ++It) It->Destroy();
				for (TActorIterator<ADuckProjectile> It(Game); It; ++It) It->Destroy();
				for (TActorIterator<ADuckHazardZone> It(Game); It; ++It) It->Destroy();
				Stats->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 9000.f);
				Stats->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 9000.f);
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->SetActorLocationAndRotation(Home, Forward.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);

				const FCase& Case = Cases[Index];
				Run = FRun();
				Run.Hero = Hero;
				Run.Home = Home;
				Run.Forward = Forward;
				Run.Right = FVector::CrossProduct(FVector::UpVector, Forward);
				UDuckEnemyData* Data = nullptr;
				for (auto* Candidate : UDuckContentRegistry::Get(Game)->GetAllEnemies()) if (Candidate->EnemyId == Case.Enemy) Data = Candidate;
				if (!Test->TestNotNull(Case.Enemy, Data)) return true;
				FVector Spot = Home + Forward * Case.Distance;
				FHitResult Ground;
				if (Game->LineTraceSingleByObjectType(Ground, Spot + FVector(0, 0, 500), Spot - FVector(0, 0, 900), FCollisionObjectQueryParams(ECC_WorldStatic))) Spot.Z = Ground.ImpactPoint.Z + 130.;
				Run.Enemy = Game->SpawnActor<ADuckEnemyCharacter>(Spot, (-Forward).Rotation());
				if (!Test->TestNotNull(TEXT("Enemy"), Run.Enemy)) return true;
				Run.Enemy->InitializeEnemy(Data, 1.f);
				if (auto* AI = Run.Enemy->GetController()) AI->SetActorTickEnabled(false);
				const FVector Focus = Home + Forward * Case.Distance * .5f;
				const FVector Eye = Focus + Run.Right * FMath::Max(720.f, Case.Distance * .85f) - Forward * 130.f + FVector(0, 0, 330);
				PC->SetViewTarget(Game->SpawnActor<ACameraActor>(Eye, (Focus - Eye).Rotation()));
				Phase = 1;
				Settled = Now + 1.1;
				return false;
			}

			const FCase& Case = Cases[Index];
			if (!Test->TestTrue(TEXT("Enemy stays alive"), IsValid(Run.Enemy) && !Run.Enemy->IsDead())) return true;
			if (Phase == 1)
			{
				if (Case.Before) Case.Before(Run);
				if (Now < Settled) return false;
				Run.Start = Run.Enemy->GetActorLocation();
				Run.Hits.Reset();
				Began = Now;
				Picture = 0;
				Phase = 2;
				Run.Enemy->PerformPrimaryEnemyAction(Hero, Case.Attack);
				Test->TestTrue(FString::Printf(TEXT("%s begins"), Case.Name), Run.Enemy->IsAttackCommitted() || Case.Enemy == FString(TEXT("HexWeaver")));
			}

			Run.Age = Now - Began;
			for (TActorIterator<ADuckProjectile> It(Game); It; ++It)
			{
				if (It->GetOwner() == Run.Enemy) Run.ShotSpeed = FMath::Max(Run.ShotSpeed, float(It->GetVelocity().Size()));
			}
			for (TActorIterator<ADuckHazardZone> It(Game); It; ++It)
			{
				// The weather of the stage would spoil the pictures.
				if (It->GetOwner() != Run.Enemy) It->Destroy();
				if (It->GetOwner() != Run.Enemy || Run.Zones.Contains(*It)) continue;
				Run.Zones.Add(*It);
				Run.ZonePlaces.Add(It->GetActorLocation());
			}
			const float Speed = Run.Enemy->GetVelocity().Size();
			Run.TopSpeed = FMath::Max(Run.TopSpeed, Speed);
			if (Speed > 1300.f && !Run.bFast)
			{
				++Run.Rushes;
				if (Run.RushAt < 0.f) Run.RushAt = Run.Age;
			}
			Run.bFast = Speed > 1300.f;
			if (Case.Each) Case.Each(Run);
			if (Case.Pictures.IsValidIndex(Picture) && Run.Age >= Case.Pictures[Picture])
			{
				FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("%02d-%s-%d.png"), Index + 1, Case.Name, ++Picture), false, false);
			}
			if (Run.Age < Case.Seconds) return false;

			FString Ages;
			for (const float Age : Run.Hits) Ages += FString::Printf(TEXT(" %.2f"), Age);
			Test->AddInfo(FString::Printf(TEXT("%s: hits%s, shots %d at %.0f, zones %d, rushes %d first %.2f top %.0f, moved %.0f"), Case.Name, *Ages,
				Run.Shots.Num(), Run.ShotSpeed, Run.Zones.Num(), Run.Rushes, Run.RushAt, Run.TopSpeed, FVector::Dist2D(Run.Start, Run.Enemy->GetActorLocation())));
			Case.Check(*Test, Run);
			++Index;
			Phase = 0;
			NextTime = Now + .3;
			return false;
		}

	private:
		FAutomationTestBase* Test;
		TWeakObjectPtr<UWorld> World;
		FString Output;
		TArray<FCase> Cases;
		FRun Run;
		FDelegateHandle Listener, SpawnListener;
		FVector Home, Forward;
		double NextTime;
		double Settled = 0., Began = 0.;
		int32 Index = 0, Phase = 0, Picture = 0;
	};
}

bool FDuckEnemyAttackTest::RunTest(const FString& Parameters)
{
	using namespace DuckEnemyAttackTest;
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.World() && Context.WorldType == EWorldType::Game && Context.World()->GetNetMode() == NM_Standalone) World = Context.World();
	}
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	if (!Mode || !Mode->ThreatDirector)
	{
		AddError(TEXT("Run Duck.Enemies in a standalone -game session"));
		return false;
	}
	Mode->StartSinglePlayerRun(0);
	Mode->ThreatDirector->SetDirectorPaused(true);
	Mode->ThreatDirector->ClearAllNonBossEnemies();
	FString Tag;
	FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Tag);
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / (Tag.IsEmpty() ? TEXT("enemies") : *Tag));
	IFileManager::Get().MakeDirectory(*Output, true);

	auto RunSideways = [](FRun& R) { R.Hero->AddMovementInput(-R.Right, 1.f); };
	auto OneHit = [](FAutomationTestBase& T, FRun& R, const TCHAR* What) { T.TestEqual(What, R.Hits.Num(), 1); };
	// Steps out of the borer's circle while it digs, so only the ring can reach the player.
	auto LeaveCircle = [](FRun& R)
	{
		if (R.Age < 1.f || R.bMark) return;
		R.bMark = true;
		R.Hero->SetActorLocation(R.Home - R.Forward * 520.f + FVector(0, 0, 20), false, nullptr, ETeleportType::TeleportPhysics);
	};

	TArray<FCase> Cases;
	// The first attack loads its effects, which would upset the timing.
	Cases.Add({TEXT("warm-up"), TEXT("EmberJackal"), 0, 560.f, 1.6f, nullptr, [](FAutomationTestBase&, FRun&) {}, {}});
	Cases.Add({TEXT("jackal-pounce"), TEXT("EmberJackal"), 0, 560.f, 1.6f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The pounce hits once"));
		T.TestTrue(TEXT("The pounce lands within 0.8 s instead of 1.1"), R.Hits.Num() && R.Hits[0] < .8f);
	}, {.3f, .5f, .72f}});
	Cases.Add({TEXT("jackal-embers"), TEXT("EmberJackal"), 1, 430.f, 1.7f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Seven embers"), R.Shots.Num(), 7);
		T.TestTrue(TEXT("The sweep hits a standing player once or twice"), R.Hits.Num() >= 1 && R.Hits.Num() <= 2);
	}, {.25f, .55f, .7f}});
	Cases.Add({TEXT("weaver"), TEXT("HexWeaver"), 0, 900.f, 2.2f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		if (!T.TestEqual(TEXT("Three eruptions"), R.ZonePlaces.Num(), 3)) return;
		T.TestTrue(TEXT("The first is on the player"), FVector::Dist2D(R.ZonePlaces[0], R.Home) < 15.);
		for (int32 I = 1; I < 3; ++I)
		{
			const double Away = FVector::Dist2D(R.ZonePlaces[I], R.Home);
			T.TestTrue(TEXT("The others are near the player"), Away > 320. && Away < 650.);
		}
		T.TestTrue(TEXT("The others keep apart"), FVector::Dist2D(R.ZonePlaces[1], R.ZonePlaces[2]) > 320.);
		OneHit(T, R, TEXT("A standing player is hit once"));
	}, {.7f, 1.12f, 1.4f}});
	Cases.Add({TEXT("moth"), TEXT("MoonMoth"), 0, 900.f, 5.5f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Three mothlings"), R.Shots.Num(), 3);
		T.TestTrue(TEXT("Mothlings find a standing player"), R.Hits.Num() >= 2 && R.Hits.Num() <= 3);
	}, {.4f, 1.1f, 1.6f, 2.1f}});
	Cases.Add({TEXT("moth-outrun"), TEXT("MoonMoth"), 0, 900.f, 5.5f, [](FRun& R) { R.Hero->AddMovementInput(-R.Forward, 1.f); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A running player escapes the mothlings"), R.Hits.Num(), 0);
	}, {2.f}});
	Cases.Add({TEXT("charger-rush"), TEXT("ObsidianCharger"), 0, 800.f, 2.4f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The charge hits once"));
		T.TestTrue(TEXT("The wind-up still takes 0.72 s"), FMath::Abs(R.RushAt - .74f) < .08f);
		T.TestTrue(TEXT("The charge is faster than 2200"), R.TopSpeed > 2200.f);
	}, {.5f, .85f, .98f}});
	Cases.Add({TEXT("charger-fissure"), TEXT("ObsidianCharger"), 1, 780.f, 2.4f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Five spikes"), R.Zones.Num(), 5);
		OneHit(T, R, TEXT("The row hits a standing player once"));
	}, {.45f, .8f, 1.05f, 1.25f}});
	Cases.Add({TEXT("charger-fissure-dodge"), TEXT("ObsidianCharger"), 1, 780.f, 2.4f, RunSideways, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A sidestep avoids the row"), R.Hits.Num(), 0);
	}, {}});
	Cases.Add({TEXT("spitter"), TEXT("PrismSpitter"), 0, 620.f, 1.6f, RunSideways, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("The shot flies at 3300"), R.ShotSpeed > 3200.f);
		OneHit(T, R, TEXT("The shot still leads a running player"));
	}, {.3f, .55f}, [](FRun& R) { R.Hero->AddMovementInput(-R.Right, 1.f); }});
	Cases.Add({TEXT("borer-circle"), TEXT("RiftBorer"), 0, 740.f, 3.6f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Six stones"), R.Shots.Num(), 6);
		OneHit(T, R, TEXT("The eruption alone hits whoever stays in the circle"));
	}, {1.5f, 1.82f, 1.98f, 2.2f}});
	Cases.Add({TEXT("borer-ring"), TEXT("RiftBorer"), 0, 740.f, 3.6f, LeaveCircle, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("One stone reaches a player outside the circle"));
	}, {2.05f}});
	Cases.Add({TEXT("borer-ring-jump"), TEXT("RiftBorer"), 0, 740.f, 3.6f, [LeaveCircle](FRun& R)
	{
		LeaveCircle(R);
		for (TActorIterator<ADuckProjectile> It(R.Hero->GetWorld()); It; ++It)
		{
			// 300 units away is a third of a second.
			if (It->GetOwner() == R.Enemy && FVector::Dist2D(It->GetActorLocation(), R.Hero->GetActorLocation()) < 300. && !R.Hero->GetCharacterMovement()->IsFalling() && R.Age < 2.6f) R.Hero->Jump();
		}
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A normal jump clears the ring"), R.Hits.Num(), 0);
	}, {2.3f}});
	Cases.Add({TEXT("borer-magma"), TEXT("RiftBorer"), 1, 1000.f, 5.6f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("One pool"), R.Zones.Num(), 1);
		T.TestEqual(TEXT("One glob"), R.Shots.Num(), 1);
		T.TestTrue(TEXT("The pool keeps burning"), R.Hits.Num() >= 4 && R.Hits.Num() <= 8);
		T.TestTrue(TEXT("Nothing hurts before the glob lands"), R.Hits.Num() && R.Hits[0] > 1.3f);
	}, {.8f, 1.1f, 1.5f, 2.5f}});
	Cases.Add({TEXT("sentinel"), TEXT("StoneSentinel"), 0, 900.f, 2.4f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The wave hits once"));
		T.TestTrue(TEXT("It leaps to the player"), FVector::Dist2D(R.Start, R.Enemy->GetActorLocation()) > 650.);
	}, {.4f, .9f, 1.3f, 1.42f}});
	Cases.Add({TEXT("sentinel-jump"), TEXT("StoneSentinel"), 0, 900.f, 2.4f, [](FRun& R)
	{
		if (R.Age > .95f && !R.bMark)
		{
			R.bMark = true;
			R.Hero->Jump();
		}
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A normal jump clears the wave"), R.Hits.Num(), 0);
	}, {1.32f}});
	Cases.Add({TEXT("tengu"), TEXT("StormTengu"), 0, 760.f, 3.f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Two dashes"), R.Rushes, 2);
		T.TestEqual(TEXT("Both hit a player who stands still"), R.Hits.Num(), 2);
	}, {.4f, .85f, 1.2f, 1.4f, 1.52f}});

	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShareable(new FPlay(this, World, Output, MoveTemp(Cases))));
	return true;
}

#endif
