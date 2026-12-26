#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/App.h"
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
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckRelicComponent.h"
#include "HAL/IConsoleManager.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckEnemyAttackTest, "Duck.Enemies",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

// In DuckHeroKitTest.cpp: the flattest open lane of the map
namespace DuckHeroKitTest { void FindLevelLane(const ADuckWorldBuilder& Land, FVector& Home, FVector& Forward); }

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
		TArray<float> Paces;	// Top speeds of the mothlings
		float SlashAngle = -1.f;	// Between the second dash and the player
		bool bMark = false;		// Free for a case to use
		bool bDied = false;		// The enemy. It may be gone by now.
		ADuckEnemyCharacter* Ally = nullptr;
		float Health = 0.f, AllyHealth = 0.f;	// When the attack begins

		ADuckEnemyCharacter* AddAlly(const TCHAR* Kind, const FVector& Spot)
		{
			for (auto* Data : UDuckContentRegistry::Get(Hero->GetWorld())->GetAllEnemies())
			{
				if (Data->EnemyId != Kind) continue;
				Ally = Hero->GetWorld()->SpawnActor<ADuckEnemyCharacter>(Spot, (-Forward).Rotation());
				if (!Ally) return nullptr;
				Ally->InitializeEnemy(Data, 1.f);
				if (auto* AI = Ally->GetController()) AI->SetActorTickEnabled(false);
			}
			return Ally;
		}

		TArray<AActor*> Props;
		float Peak = 0.f, PeakAt = 0.f, Landed = -1.f;	// The highest the enemy flew, and how far from the start of the player that was, and how close it landed

		// Runs away from the enemy and around whatever stands in the way.
		void Flee() const
		{
			auto* Paths = UDuckPathfinder::Get(Hero->GetWorld());
			const FVector Here = Hero->GetActorLocation();
			for (const float Turn : {0.f, 25.f, -25.f, 50.f, -50.f, 75.f, -75.f})
			{
				const FVector Way = (Here - Enemy->GetActorLocation()).GetSafeNormal2D().RotateAngleAxis(Turn, FVector::UpVector);
				if (!Paths || !Paths->Covers(Here) || Paths->IsLineOpen(FVector2D(Here), FVector2D(Here + Way * 700.)))
				{
					Hero->AddMovementInput(Way, 1.f);
					return;
				}
			}
		}

		void PlantTree(float Ahead, float Side, float Size)
		{
			UWorld* World = Hero->GetWorld();
			FVector Spot = Home + Forward * Ahead + Right * Side;
			// Level with the player's feet. A trace could find the crown of another tree.
			Spot.Z = Hero->GetCharacterMovement()->GetActorFeetLocation().Z;
			// Finished only once it has its mesh, or it would have no body.
			const FTransform Place(FRotator::ZeroRotator, Spot, FVector(Size));
			auto* Tree = World->SpawnActorDeferred<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Place, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Tree->SetMobility(EComponentMobility::Movable);
			auto* Mesh = Tree->GetStaticMeshComponent();
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_BlackPine.SM_BlackPine")));
			Mesh->SetCollisionObjectType(ECC_WorldStatic);
			Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Mesh->SetCollisionResponseToAllChannels(ECR_Block);
			Tree->FinishSpawning(Place);
			Props.Add(Tree);
		}

		// A plain shot of the player, straight at the enemy.
		void Shoot(const FVector& From) const
		{
			const FVector Goal = Enemy->GetActorLocation() - FVector(0, 0, 20);
			FActorSpawnParameters Params;
			Params.Owner = Hero;
			Params.Instigator = Hero;
			auto* Shot = Hero->GetWorld()->SpawnActor<ADuckProjectile>(From, (Goal - From).Rotation(), Params);
			Shot->ConfigureProjectile(Hero, 20.f, 0.f, 3000.f, FLinearColor::White, true, DuckTags::Damage_Physical, 0.f);
		}
	};

	constexpr int32 Idle = -2;		// The enemy only stands there
	constexpr int32 Thinking = -3;	// Its AI decides
	auto HealthOf = [](const ADuckEnemyCharacter* Foe) { return Foe->GetDuckAttributeSet()->GetHealth(); };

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
		bool bDies = false;		// The case ends with a dead enemy
	};

	// Runs the cases one after another on the same open ground.
	class FPlay : public IAutomationLatentCommand
	{
	public:
		FPlay(FAutomationTestBase* InTest, UWorld* InWorld, FString InOutput, TArray<FCase> InCases)
			: Test(InTest), World(InWorld), Output(MoveTemp(InOutput)), Cases(MoveTemp(InCases)), NextTime(InWorld->GetTimeSeconds() + 4.)
		{
			// Every frame counts the same: a slow screenshot must not swallow a wind-up.
			FApp::SetUseFixedTimeStep(true);
			FApp::SetFixedDeltaTime(1. / 60.);
		}
		virtual ~FPlay() override { FApp::SetUseFixedTimeStep(false); }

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
					if (const auto* Mode = Game->GetAuthGameMode<ADuckGameMode>()) DuckHeroKitTest::FindLevelLane(*Mode->GetWorldBuilder(), Home, Forward);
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
				if (auto* AI = Run.Enemy->GetController(); AI && Case.Attack != Thinking) AI->SetActorTickEnabled(false);
				const FVector Focus = Home + Forward * Case.Distance * .5f;
				const FVector Eye = Focus + Run.Right * FMath::Max(720.f, Case.Distance * .85f) - Forward * 130.f + FVector(0, 0, 330);
				PC->SetViewTarget(Game->SpawnActor<ACameraActor>(Eye, (Focus - Eye).Rotation()));
				Phase = 1;
				Settled = Now + 1.1;
				return false;
			}

			const FCase& Case = Cases[Index];
			Run.bDied |= !IsValid(Run.Enemy) || Run.Enemy->IsDead();
			if (Run.bDied && !Case.bDies && !Test->TestFalse(FString::Printf(TEXT("%s stays alive"), Case.Name), Run.bDied)) return true;
			if (Phase == 1)
			{
				if (Case.Before) Case.Before(Run);
				if (Now < Settled) return false;
				Run.Start = Run.Enemy->GetActorLocation();
				Run.Hits.Reset();
				Began = Now;
				Picture = 0;
				Phase = 2;
				Run.Health = HealthOf(Run.Enemy);
				if (Run.Ally) Run.AllyHealth = HealthOf(Run.Ally);
				if (Case.Attack > Idle) Run.Enemy->PerformPrimaryEnemyAction(Hero, Case.Attack);
				if (Case.Attack > Idle) Test->TestTrue(FString::Printf(TEXT("%s begins"), Case.Name), Run.Enemy->IsAttackCommitted() || Case.Enemy == FString(TEXT("HexWeaver")));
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
			const float Speed = Run.bDied ? 0.f : Run.Enemy->GetVelocity().Size();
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
				Run.Shots.Num(), Run.ShotSpeed, Run.Zones.Num(), Run.Rushes, Run.RushAt, Run.TopSpeed, Run.bDied ? 0. : FVector::Dist2D(Run.Start, Run.Enemy->GetActorLocation())));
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
	// The same ground every time. A random start has a rock or a chest in the way now and then.
	constexpr int32 Layout = 32;
	if (auto* Seed = IConsoleManager::Get().FindConsoleVariable(TEXT("Duck.LayoutSeed"))) Seed->Set(Layout);
	for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It) It->GenerateCampaignLayout(1, Layout);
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
		T.TestTrue(TEXT("It falls within 0.9 s instead of 1.05"), R.Hits.Num() && R.Hits[0] < .9f);
	}, {.5f, .84f, 1.1f}});
	Cases.Add({TEXT("moth"), TEXT("MoonMoth"), 0, 900.f, 7.f, [](FRun& R)
	{
		if (R.Shots.Num() != 3 || R.Paces.Num()) return;
		for (const ADuckProjectile* Shot : R.Shots) R.Paces.Add(Shot->MovementComp->MaxSpeed);
		R.Paces.Sort();
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Three mothlings"), R.Shots.Num(), 3);
		T.TestTrue(TEXT("One slow, one normal, one fast"), R.Paces.Num() == 3 && FMath::IsNearlyEqual(R.Paces[0], 518.f, 1.f) &&
			FMath::IsNearlyEqual(R.Paces[1], 740.f, 1.f) && FMath::IsNearlyEqual(R.Paces[2], 962.f, 1.f));
		T.TestTrue(TEXT("Mothlings find a standing player"), R.Hits.Num() >= 2 && R.Hits.Num() <= 3);
	}, {.4f, 1.1f, 1.6f, 2.1f}});
	// Behind the player, so the whole open lane lies ahead.
	Cases.Add({TEXT("moth-outrun"), TEXT("MoonMoth"), 0, -900.f, 7.f, [](FRun& R) { R.Flee(); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.AddInfo(FString::Printf(TEXT("Ran %.0f"), FVector::Dist2D(R.Home, R.Hero->GetActorLocation())));
		T.TestEqual(TEXT("A running player escapes the mothlings"), R.Hits.Num(), 0);
	}, {2.f}});
	Cases.Add({TEXT("charger-rush"), TEXT("ObsidianCharger"), 0, 800.f, 2.4f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The charge hits once"));
		T.TestTrue(TEXT("The wind-up still takes 0.72 s"), FMath::Abs(R.RushAt - .74f) < .08f);
		T.TestTrue(TEXT("The charge is faster than 2200"), R.TopSpeed > 2200.f);
	}, {.5f, .85f, .98f}});
	Cases.Add({TEXT("charger-boulder"), TEXT("ObsidianCharger"), 1, 780.f, 2.2f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("One boulder"), R.Shots.Num(), 1);
		T.TestTrue(TEXT("The boulder is fast"), R.ShotSpeed > 2200.f);
		OneHit(T, R, TEXT("The boulder hits a standing player once"));
	}, {.25f, .48f, .62f, .76f, .9f}});
	Cases.Add({TEXT("charger-boulder-lead"), TEXT("ObsidianCharger"), 1, 780.f, 2.2f, RunSideways, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The boulder lands where a running player will be"));
	}, {.7f, .86f}, [](FRun& R) { R.Hero->AddMovementInput(-R.Right, 1.f); }});
	Cases.Add({TEXT("charger-boulder-dodge"), TEXT("ObsidianCharger"), 1, 780.f, 2.2f, [](FRun& R) { R.Hero->AddMovementInput(R.Right, R.Age > .3f ? 1.f : -1.f); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Turning around avoids the boulder"), R.Hits.Num(), 0);
	}, {}, [](FRun& R) { R.Hero->AddMovementInput(-R.Right, 1.f); }});
	// It thinks for itself here, but may not walk up until it has thrown once. So this covers the longer reach.
	auto StayFar = [](FRun& R)
	{
		if (R.Enemy->IsAttackCommitted() || R.Shots.Num()) return;
		const FVector Spot = R.Home + R.Forward * 2600.f;
		R.Enemy->SetActorLocation(FVector(Spot.X, Spot.Y, R.Enemy->GetActorLocation().Z));
	};
	Cases.Add({TEXT("charger-far"), TEXT("ObsidianCharger"), Thinking, 2600.f, 6.f, [=](FRun& R)
	{
		StayFar(R);
		for (const ADuckProjectile* Shot : R.Shots) R.bMark |= IsValid(Shot) && Shot->VisualStyle == EDuckProjectileStyle::Obsidian;
		if (R.Shots.Num() && !R.bDied && R.SlashAngle < 0.f) R.SlashAngle = FVector::Dist2D(R.Enemy->GetActorLocation(), R.Hero->GetActorLocation());
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.AddInfo(FString::Printf(TEXT("Threw from %.0f away"), R.SlashAngle));
		T.TestTrue(TEXT("A piece of obsidian"), R.bMark);
		T.TestTrue(TEXT("It throws from three times the old range"), R.SlashAngle > 2500.f);
		T.TestTrue(TEXT("The far throw hits a standing player"), R.Hits.Num() >= 1);
	}, {1.f, 1.6f, 2.2f, 2.8f}, StayFar});
	Cases.Add({TEXT("mirror-front"), TEXT("MirrorbackBeetle"), Idle, 800.f, 2.f, [](FRun& R)
	{
		if (R.Age < .2f || R.bMark) return;
		R.bMark = true;
		R.Shoot(R.Hero->GetActorLocation() + R.Forward * 90.f);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("The mirror takes no damage"), HealthOf(R.Enemy), R.Health);
		OneHit(T, R, TEXT("The shot comes back"));
		T.TestTrue(TEXT("Damage from the front is weak"), R.Enemy->GetDamageTakenScale(R.Hero, nullptr) < .3f);
	}, {.3f, .5f, .65f}});
	Cases.Add({TEXT("mirror-back"), TEXT("MirrorbackBeetle"), Idle, 800.f, 1.4f, [](FRun& R)
	{
		if (R.Age < .2f || R.bMark) return;
		R.bMark = true;
		R.Shoot(R.Enemy->GetActorLocation() + R.Forward * 420.f);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("A shot in the back hurts"), HealthOf(R.Enemy) < R.Health - 15.f);
		T.TestEqual(TEXT("Nothing comes back"), R.Hits.Num(), 0);
	}, {}});
	Cases.Add({TEXT("mirror-fan"), TEXT("MirrorbackBeetle"), 0, 700.f, 2.2f, [](FRun& R)
	{
		if (R.Age < .3f || R.bMark) return;
		R.bMark = true;
		R.Shoot(R.Hero->GetActorLocation() + R.Forward * 90.f);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Five splinters and the shot of the player"), R.Shots.Num(), 6);
		OneHit(T, R, TEXT("One splinter hits a standing player"));
		T.TestTrue(TEXT("The open shell takes extra damage"), HealthOf(R.Enemy) < R.Health - 24.f);
	}, {.4f, .7f, .86f, 1.f}});
	Cases.Add({TEXT("mirror-thinks"), TEXT("MirrorbackBeetle"), Thinking, 1500.f, 6.f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("It walks up and fires"), R.Shots.Num() >= 5);
	}, {1.f}});
	Cases.Add({TEXT("bell-toll"), TEXT("BellKeeper"), 0, 380.f, 2.4f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The toll hits once"));
		T.TestTrue(TEXT("It rings after its warning"), R.Hits.Num() && R.Hits[0] > 1.1f && R.Hits[0] < 1.35f);
		T.TestTrue(TEXT("It pushes the player away"), FVector::Dist2D(R.Hero->GetActorLocation(), R.Home) > 150.);
	}, {.6f, 1.f, 1.2f, 1.3f}});
	Cases.Add({TEXT("bell-wards"), TEXT("BellKeeper"), Idle, 900.f, 2.6f, [](FRun& R)
	{
		if (R.Age < .8f || R.bMark) return;
		R.bMark = true;
		R.SlashAngle = R.Ally->GetDamageTakenScale(R.Hero, nullptr);
		R.Hero->GetDuckASC()->ApplyDamageToTarget(R.Enemy, 90000.f, 0.f, DuckTags::Damage_Physical, 0.f, R.Hero, nullptr);
		R.TopSpeed = R.Ally->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Stunned) ? 1.f : 0.f;
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("A warded ally takes 40%"), FMath::IsNearlyEqual(R.SlashAngle, .4f, .01f));
		T.TestTrue(TEXT("The bell dies"), R.bDied);
		T.TestTrue(TEXT("Its allies are stunned"), R.TopSpeed > .5f);
		T.TestFalse(TEXT("The ward ends"), R.Ally->IsWarded());
	}, {.1f, .5f, 1.1f}, [](FRun& R) { if (!R.Ally) R.AddAlly(TEXT("ObsidianCharger"), R.Enemy->GetActorLocation() - R.Forward * 330.f - R.Right * 260.f); }, true});
	Cases.Add({TEXT("puffer-chase"), TEXT("CinderPuffer"), Thinking, 1100.f, 6.f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("It reaches the player and explodes"), R.bDied);
		OneHit(T, R, TEXT("The explosion hits once"));
	}, {.4f, 1.f, 1.6f, 2.f}, nullptr, true});
	Cases.Add({TEXT("puffer-escape"), TEXT("CinderPuffer"), 0, 210.f, 2.2f, [](FRun& R) { R.Hero->AddMovementInput(-R.Forward, 1.f); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("It explodes"), R.bDied);
		T.TestEqual(TEXT("Running away in time works"), R.Hits.Num(), 0);
	}, {.7f, .9f}, nullptr, true});
	Cases.Add({TEXT("puffer-shot"), TEXT("CinderPuffer"), Idle, 330.f, 1.6f, [](FRun& R)
	{
		if (R.Age < .1f || R.bMark) return;
		R.bMark = true;
		R.Hero->GetDuckASC()->ApplyDamageToTarget(R.Enemy, 90000.f, 0.f, DuckTags::Damage_Physical, 0.f, R.Hero, nullptr);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		const float Lost = 1.f - HealthOf(R.Ally) / R.Ally->GetDuckAttributeSet()->GetMaxHealth();
		T.AddInfo(FString::Printf(TEXT("The blast took %.0f%%"), Lost * 100.f));
		T.TestTrue(TEXT("A shot puffer burns its friends"), Lost > .25f && Lost < .7f);
		T.TestEqual(TEXT("It spares whoever shot it"), R.Hits.Num(), 0);
	}, {.25f, .4f}, [](FRun& R) { if (!R.Ally) R.AddAlly(TEXT("ObsidianCharger"), R.Enemy->GetActorLocation() - R.Right * 260.f - R.Forward * 120.f); }, true});
	Cases.Add({TEXT("spitter"), TEXT("PrismSpitter"), 0, 620.f, 1.6f, RunSideways, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("The shot flies at 4620"), R.ShotSpeed > 4500.f);
		OneHit(T, R, TEXT("The shot still leads a running player"));
	}, {.3f, .55f}, [](FRun& R) { R.Hero->AddMovementInput(-R.Right, 1.f); }});
	Cases.Add({TEXT("borer-circle"), TEXT("RiftBorer"), 0, 740.f, 3.6f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Eight stones"), R.Shots.Num(), 8);
		OneHit(T, R, TEXT("The eruption alone hits whoever stays in the circle"));
	}, {1.5f, 1.82f, 1.98f, 2.2f}});
	Cases.Add({TEXT("borer-ring"), TEXT("RiftBorer"), 0, 740.f, 3.6f, LeaveCircle, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("One stone reaches a player outside the circle"));
		T.TestTrue(TEXT("The stones fly at 1260"), R.ShotSpeed > 1200.f);
	}, {2.05f}});
	Cases.Add({TEXT("borer-ring-jump"), TEXT("RiftBorer"), 0, 740.f, 3.6f, [LeaveCircle](FRun& R)
	{
		LeaveCircle(R);
		for (TActorIterator<ADuckProjectile> It(R.Hero->GetWorld()); It; ++It)
		{
			// 420 units away is a third of a second.
			if (It->GetOwner() == R.Enemy && FVector::Dist2D(It->GetActorLocation(), R.Hero->GetActorLocation()) < 420. && !R.Hero->GetCharacterMovement()->IsFalling() && R.Age < 2.6f) R.Hero->Jump();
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
		T.TestTrue(TEXT("Nothing hurts before the glob lands"), R.Hits.Num() && R.Hits[0] > 1.1f);
	}, {.8f, 1.1f, 1.5f, 2.5f}});
	Cases.Add({TEXT("sentinel"), TEXT("StoneSentinel"), 0, 900.f, 2.4f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The wave hits once"));
		T.TestTrue(TEXT("It leaps to the player"), FVector::Dist2D(R.Start, R.Enemy->GetActorLocation()) > 650.);
	}, {.4f, .9f, 1.3f, 1.42f}});
	Cases.Add({TEXT("sentinel-lead"), TEXT("StoneSentinel"), 0, 900.f, 2.4f, RunSideways, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("It lands where a running player will be"));
	}, {1.2f}, [](FRun& R)
	{
		// Trees stand where a longer run would end.
		if (!R.bMark) R.Hero->SetActorLocation(R.Home + R.Right * 420.f, false, nullptr, ETeleportType::TeleportPhysics);
		R.bMark = true;
		R.Hero->AddMovementInput(-R.Right, 1.f);
	}});
	Cases.Add({TEXT("sentinel-far"), TEXT("StoneSentinel"), 0, 2900.f, 3.2f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The far leap hits once"));
		T.TestTrue(TEXT("It crosses the whole distance"), FVector::Dist2D(R.Start, R.Enemy->GetActorLocation()) > 2600.);
	}, {.9f, 1.3f, 1.7f}});
	// Trees between the two, or right in front of the player, do not stop it.
	for (const bool bClose : {false, true})
	{
		for (const bool bAlone : {false, true})
		{
			auto Watch = [](FRun& R)
			{
				const FVector At = R.Enemy->GetActorLocation() - R.Home;
				if (R.Peak < At.Z) R.PeakAt = At | R.Forward;
				R.Peak = FMath::Max(R.Peak, float(At.Z));
				// Before the wave throws the player back
				if (R.Peak > 300.f && At.Z < 100. && R.Landed < 0.f) R.Landed = FVector::Dist2D(R.Enemy->GetActorLocation(), R.Hero->GetActorLocation());
			};
			auto Plant = [=](FRun& R)
			{
				Watch(R);
				if (R.Props.Num()) return;
				for (const float Side : {-210.f, 0.f, 210.f}) R.PlantTree(bClose ? 200.f : 480.f, Side, bClose ? 1.f : 1.6f);
				// One that walks would find its way around a short row and leap low from there.
				if (bAlone && !bClose) for (const float Side : {-630.f, -420.f, 420.f, 630.f}) R.PlantTree(480.f, Side, 1.6f);
			};
			Cases.Add({bClose ? bAlone ? TEXT("sentinel-tree-close-ai") : TEXT("sentinel-tree-close") : bAlone ? TEXT("sentinel-trees-ai") : TEXT("sentinel-trees"),
				TEXT("StoneSentinel"), bAlone ? Thinking : 0, 950.f, bAlone ? 4.5f : 2.8f, Watch, [=](FAutomationTestBase& T, FRun& R)
			{
				T.TestTrue(FString::Printf(TEXT("It leaps over the trees (%.0f high, %.0f away)"), R.Peak, R.PeakAt), R.Peak > 300.f);
				T.TestTrue(FString::Printf(TEXT("It comes down at the player (%.0f away)"), R.Landed), R.Landed >= 0.f && R.Landed < 260.f);
				T.TestTrue(TEXT("The landing hits the player"), R.Hits.Num() >= 1);
				for (AActor* Tree : R.Props)
				{
					const FVector Trunk = Tree->GetActorLocation() + FVector(0, 0, 150);
					TArray<FOverlapResult> Found;
					R.Hero->GetWorld()->OverlapMultiByObjectType(Found, Trunk, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(20.f));
					T.TestTrue(TEXT("The trunk is solid"), Found.ContainsByPredicate([Tree](const FOverlapResult& Hit) { return Hit.GetActor() == Tree; }));
					Tree->Destroy();
				}
			}, {.5f, .9f, 1.2f, 1.6f}, Plant});
		}
	}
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
	// The side it picks is random, so look at a few.
	for (int32 I = 0; I < 4; ++I)
	{
		Cases.Add({TEXT("tengu"), TEXT("StormTengu"), 0, 760.f, 3.f, [](FRun& R)
		{
			if (R.Rushes != 2 || R.SlashAngle >= 0.f) return;
			const FVector Dash = R.Enemy->GetVelocity().GetSafeNormal2D(), Way = (R.Hero->GetActorLocation() - R.Enemy->GetActorLocation()).GetSafeNormal2D();
			R.SlashAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Dash, Way), -1., 1.)));
		}, [](FAutomationTestBase& T, FRun& R)
		{
			T.AddInfo(FString::Printf(TEXT("Second dash %.0f degrees off"), R.SlashAngle));
			T.TestEqual(TEXT("Two dashes"), R.Rushes, 2);
			T.TestTrue(TEXT("The first hits a player who stands still"), R.Hits.Num() >= 1 && R.Hits.Num() <= 2);
			// The first hit is still pushing the player, which adds a little.
			T.TestTrue(TEXT("The second stays near the player"), R.SlashAngle >= 0.f && R.SlashAngle < 30.f);
		}, {.4f, .85f, 1.2f, 1.4f, 1.52f}});
	}

	// -DuckCase=sentinel plays only the cases with that in their name.
	if (FString Only; FParse::Value(FCommandLine::Get(), TEXT("DuckCase="), Only)) Cases.RemoveAll([&Only](const FCase& Case) { return !FString(Case.Name).Contains(Only); });
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShareable(new FPlay(this, World, Output, MoveTemp(Cases))));
	return true;
}

#endif
