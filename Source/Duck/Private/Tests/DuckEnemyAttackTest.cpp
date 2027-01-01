#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckMiniboss.h"
#include "Enemies/DuckMinibossKinds.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "HAL/FileManager.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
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
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

#include "DuckTestLane.h"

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
		double Runway = 0.;		// Level ground needed behind the hero. The spawn has a wall 8 m behind it.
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
					DuckTestLane::Find(**TActorIterator<ADuckWorldBuilder>(Game), Home, Forward);
					// A shot can hit in the frame it appears, so count the spawns. Nobody else shoots here.
					SpawnListener = Game->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([this](AActor* Actor)
					{
						if (Phase == 2 && Actor->IsA<ADuckProjectile>()) Run.Shots.Add(static_cast<ADuckProjectile*>(Actor));
					}));
					Listener = Stats->GetDuckAttributeSet()->OnDamageTaken.AddLambda([this](AActor* Source, float Damage, bool, FVector) { if (Damage > 0.f && Source == Run.Enemy) Run.Hits.Add(Run.Age); });
				}
				for (TActorIterator<ADuckEnemyCharacter> It(Game); It; ++It) It->Destroy();
				for (TActorIterator<ADuckProjectile> It(Game); It; ++It) It->Destroy();
				// A dead miniboss may drop one.
				Stats->GetRelicComponent()->ClearRelics();
				for (TActorIterator<ADuckHazardZone> It(Game); It; ++It) It->Destroy();
				Stats->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 9000.f);
				Stats->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 9000.f);
				Hero->GetCharacterMovement()->StopMovementImmediately();
				const FCase& Case = Cases[Index];
				FVector Stand = Home, Facing = Forward;
				if (Case.Runway > 0.)
				{
					const double Uneven = DuckTestLane::Find(**TActorIterator<ADuckWorldBuilder>(Game), Stand, Facing, Case.Runway, Case.Distance + 800.);
					Test->TestTrue(FString::Printf(TEXT("%s has a free lane from %s (uneven %.0f)"), Case.Name, *Stand.ToCompactString(), Uneven), Uneven < 150.);
				}
				Hero->SetActorLocationAndRotation(Stand, Facing.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);

				Run = FRun();
				Run.Hero = Hero;
				Run.Home = Stand;
				Run.Forward = Facing;
				Run.Right = FVector::CrossProduct(FVector::UpVector, Facing);
				UDuckEnemyData* Data = nullptr;
				for (auto* Candidate : UDuckContentRegistry::Get(Game)->GetAllEnemies()) if (Candidate->EnemyId == Case.Enemy) Data = Candidate;
				if (!Test->TestNotNull(Case.Enemy, Data)) return true;
				FVector Spot = Stand + Facing * Case.Distance;
				FHitResult Ground;
				if (Game->LineTraceSingleByObjectType(Ground, Spot + FVector(0, 0, 500), Spot - FVector(0, 0, 900), FCollisionObjectQueryParams(ECC_WorldStatic))) Spot.Z = Ground.ImpactPoint.Z + 130.;
				if (ADuckMiniboss::IsKind(Data->BehaviorType)) Spot.Z += 30.;
				Run.Enemy = ADuckMiniboss::Spawn(Game, Data, Spot, (-Facing).Rotation());
				if (!Test->TestNotNull(TEXT("Enemy"), Run.Enemy)) return true;
				Run.Enemy->InitializeEnemy(Data, 1.f);
				if (auto* AI = Run.Enemy->GetController(); AI && Case.Attack != Thinking) AI->SetActorTickEnabled(false);
				const FVector Focus = Stand + Facing * Case.Distance * .5f;
				const FVector Eye = Focus + Run.Right * FMath::Max(720.f, Case.Distance * .85f) - Facing * 130.f + FVector(0, 0, 330);
				PC->SetViewTarget(Game->SpawnActor<ACameraActor>(Eye, (Focus - Eye).Rotation()));
				Phase = 1;
				Settled = Now + 1.1;
				return false;
			}

			const FCase& Case = Cases[Index];
			// Once it is dead the pointer may lead nowhere, so do not look again.
			Run.bDied = Run.bDied || !IsValid(Run.Enemy) || Run.Enemy->IsDead();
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
			if (bTrace && Now >= NextTrace)
			{
				NextTrace = Now + .5;
				FString Chasers;
				for (TActorIterator<ADuckProjectile> It(Game); It; ++It) Chasers += FString::Printf(TEXT(" %.0f at %.0f/s"), FVector::Dist(It->GetActorLocation(), Hero->GetActorLocation()), It->GetVelocity().Size());
				UE_LOG(LogTemp, Display, TEXT("ENEMYCASE %s %.1f hero %s speed %.0f, %.0f from home, shots%s"), Case.Name, Run.Age, *Hero->GetActorLocation().ToCompactString(),
					Hero->GetVelocity().Size2D(), FVector::Dist2D(Hero->GetActorLocation(), Run.Home), *Chasers);
			}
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
		const bool bTrace = FParse::Param(FCommandLine::Get(), TEXT("DuckEnemyTrace"));
		double NextTrace = 0.;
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
	Cases.Add({TEXT("miniboss-lasts"), TEXT("ThunderToad"), Idle, 250.f, 24.f, [](FRun& R)
	{
		// The first hero at level 1, who strikes without a pause. So this comes before any case that ends with a kill.
		if (auto* PC = R.Hero->GetController()) PC->SetControlRotation(R.Forward.Rotation());
		if (R.bDied) return;
		R.SlashAngle = R.Age;
		if (FMath::Fmod(R.Age, .12f) > .02f) return;
		for (const FGameplayTag& Input : {DuckTags::Ability_Primary.GetTag(), DuckTags::Ability_Secondary.GetTag(), DuckTags::Ability_Special.GetTag()})
		{
			R.Hero->GetDuckASC()->AbilityInputTagPressed(Input);
			R.Hero->GetDuckASC()->AbilityInputTagReleased(Input);
		}
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.AddInfo(FString::Printf(TEXT("It took %.1f s, dead %d, health left %.0f"), R.SlashAngle, R.bDied, R.bDied ? 0.f : HealthOf(R.Enemy)));
		T.TestTrue(TEXT("It lasts for more than 10 s of steady blows"), R.SlashAngle > 10.f);
		T.TestTrue(TEXT("It falls in the end"), R.bDied);
	}, {4.f}, nullptr, true});
	Cases.Add({TEXT("jackal-pounce"), TEXT("EmberJackal"), 0, 560.f, 1.6f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The pounce hits once"));
		T.TestTrue(TEXT("The jump takes about 0.15 s after its crouch of 0.26"), R.Hits.Num() && R.Hits[0] > .36f && R.Hits[0] < .5f);
	}, {.2f, .34f, .5f}});
	Cases.Add({TEXT("jackal-embers"), TEXT("EmberJackal"), 1, 430.f, 1.7f, [](FRun& R) { if (R.Shots.Num() && R.SlashAngle < 0.f) R.SlashAngle = R.Shots.Num(); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Seven embers"), R.Shots.Num(), 7);
		T.TestTrue(TEXT("All in the same moment"), R.SlashAngle > 6.5f);
		T.TestTrue(TEXT("The fan hits a standing player once or twice"), R.Hits.Num() >= 1 && R.Hits.Num() <= 2);
	}, {.25f, .46f, .58f}});
	Cases.Add({TEXT("weaver"), TEXT("HexWeaver"), 0, 900.f, 2.2f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		if (!T.TestEqual(TEXT("Four eruptions"), R.ZonePlaces.Num(), 4)) return;
		T.TestTrue(TEXT("The first is on the player"), FVector::Dist2D(R.ZonePlaces[0], R.Home) < 15.);
		for (int32 I = 1; I < 4; ++I)
		{
			const double Away = FVector::Dist2D(R.ZonePlaces[I], R.Home);
			T.TestTrue(TEXT("The others are near the player"), Away > 415. && Away < 845.);
		}
		for (int32 I = 1; I < 4; ++I) for (int32 J = 0; J < I; ++J) T.TestTrue(TEXT("They keep apart"), FVector::Dist2D(R.ZonePlaces[J], R.ZonePlaces[I]) > 380.);
		OneHit(T, R, TEXT("A standing player is hit once"));
		T.TestTrue(TEXT("The first falls after 0.97 s"), R.Hits.Num() && R.Hits[0] > .9f && R.Hits[0] < 1.06f);
	}, {.5f, 1.02f, 1.35f}});
	Cases.Add({TEXT("moth"), TEXT("MoonMoth"), 0, 900.f, 7.f, [](FRun& R)
	{
		if (R.Shots.Num() != 3 || R.Paces.Num()) return;
		for (const ADuckProjectile* Shot : R.Shots) R.Paces.Add(Shot->MovementComp->MaxSpeed);
		R.Paces.Sort();
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Three mothlings"), R.Shots.Num(), 3);
		T.TestTrue(TEXT("One slow, one normal, one fast"), R.Paces.Num() == 3 && FMath::IsNearlyEqual(R.Paces[0], 444.f, 1.f) &&
			FMath::IsNearlyEqual(R.Paces[1], 740.f, 1.f) && FMath::IsNearlyEqual(R.Paces[2], 1051.f, 1.f));
		T.TestTrue(TEXT("Mothlings find a standing player"), R.Hits.Num() >= 2 && R.Hits.Num() <= 3);
	}, {.4f, 1.1f, 1.6f, 2.1f}});
	Cases.Add({TEXT("moth-outrun"), TEXT("MoonMoth"), 0, 900.f, 7.f, [](FRun& R) { R.Hero->AddMovementInput(-R.Forward, 1.f); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A running player escapes the mothlings"), R.Hits.Num(), 0);
		T.TestTrue(TEXT("Nothing stopped the runner"), FVector::Dist2D(R.Hero->GetActorLocation(), R.Home) > 4000.);
	}, {2.f}, nullptr, false, 4600.});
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
	Cases.Add({TEXT("mirror-ray"), TEXT("MirrorbackBeetle"), 1, 800.f, 2.4f, [](FRun& R)
	{
		if (R.Age < .15f || R.bMark) return;
		R.bMark = true;
		R.SlashAngle = R.Enemy->GetDamageTakenScale(R.Hero, nullptr);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The ray hits a standing player once"));
		T.TestTrue(TEXT("It comes after its line of 0.8 s"), R.Hits.Num() && FMath::IsNearlyEqual(R.Hits[0], .8f, .08f));
		T.TestTrue(TEXT("The mirror still protects it while it gathers light"), R.SlashAngle < .3f);
	}, {.4f, .74f, .84f, .98f, 1.3f}});
	Cases.Add({TEXT("mirror-ray-lead"), TEXT("MirrorbackBeetle"), 1, 800.f, 1.6f, RunSideways, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("It points where a running player will be"));
	}, {}, [](FRun& R) { R.Hero->AddMovementInput(-R.Right, 1.f); }});
	Cases.Add({TEXT("mirror-ray-dodge"), TEXT("MirrorbackBeetle"), 1, 800.f, 1.6f, [](FRun& R) { if (R.Age > .3f) R.Hero->AddMovementInput(R.Right, 1.f); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A step to the side avoids the ray"), R.Hits.Num(), 0);
	}, {}});
	Cases.Add({TEXT("mirror-thinks"), TEXT("MirrorbackBeetle"), Thinking, 1500.f, 6.f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("It walks up and attacks"), R.Shots.Num() >= 5 || R.Hits.Num() >= 1);
	}, {1.f}, nullptr, false, 300.});
	Cases.Add({TEXT("bell-toll"), TEXT("BellKeeper"), 0, 380.f, 2.4f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The toll hits once"));
		T.TestTrue(TEXT("It rings after its warning"), R.Hits.Num() && R.Hits[0] > 1.1f && R.Hits[0] < 1.35f);
		T.TestTrue(TEXT("It pushes the player away"), FVector::Dist2D(R.Hero->GetActorLocation(), R.Home) > 150.);
	}, {.6f, 1.f, 1.2f, 1.3f}});
	Cases.Add({TEXT("bell-toll-far"), TEXT("BellKeeper"), 0, 980.f, 2.f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The toll reaches almost 10.4 m"));
	}, {.9f, 1.25f, 1.4f}});
	Cases.Add({TEXT("bell-toll-outside"), TEXT("BellKeeper"), 0, 1120.f, 2.f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("And no further"), R.Hits.Num(), 0);
	}, {}, nullptr, false, 300.});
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
	}, {.4f, 1.f, 1.6f, 2.f}, nullptr, true, 300.});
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
	Cases.Add({TEXT("borer-acid"), TEXT("RiftBorer"), 1, 1000.f, 5.6f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("One pool"), R.Zones.Num(), 1);
		T.TestEqual(TEXT("One glob"), R.Shots.Num(), 1);
		T.TestTrue(TEXT("The pool keeps burning"), R.Hits.Num() >= 4 && R.Hits.Num() <= 8);
		T.TestTrue(TEXT("Nothing hurts before the glob lands"), R.Hits.Num() && R.Hits[0] > 1.1f);
	}, {.45f, .8f, 1.16f, 1.5f, 2.5f}, nullptr, false, 300.});
	Cases.Add({TEXT("borer-ball"), TEXT("RiftBorer"), 2, 1000.f, 5.f, [](FRun& R)
	{
		// Count its jumps.
		const bool bUp = R.Enemy->GetCharacterMovement()->IsFalling();
		if (bUp && !R.bMark) R.Paces.Add(R.Age);
		R.bMark = bUp;
		R.Peak = FMath::Max(R.Peak, float(R.Enemy->GetActorLocation().Z - R.Start.Z));
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.AddInfo(FString::Printf(TEXT("%d jumps, %.0f high"), R.Paces.Num(), R.Peak));
		T.TestEqual(TEXT("Four jumps"), R.Paces.Num(), 4);
		T.TestTrue(TEXT("It starts after rolling up"), R.Paces.Num() && FMath::IsNearlyEqual(R.Paces[0], .5f, .08f));
		T.TestTrue(TEXT("It reaches a standing player"), R.Hits.Num() >= 1 && R.Hits.Num() <= 3);
		T.TestFalse(TEXT("It unrolls again"), R.Enemy->IsAttackCommitted());
		T.TestEqual(TEXT("It falls normally again"), R.Enemy->GetCharacterMovement()->GravityScale, 1.f);
	}, {.3f, .8f, 1.1f, 1.6f, 2.3f, 3.1f, 3.5f, 3.9f}, nullptr, false, 300.});
	Cases.Add({TEXT("borer-ball-stun"), TEXT("RiftBorer"), 2, 900.f, 3.f, [](FRun& R)
	{
		if (R.Age < .8f || R.bMark) return;
		R.bMark = true;
		R.Enemy->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned, .6f, .1f);
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A stun ends the jumps"), R.Hits.Num(), 0);
		T.TestFalse(TEXT("It is free again"), R.Enemy->IsAttackCommitted());
	}, {1.2f}, nullptr, false, 300.});
	Cases.Add({TEXT("sentinel-clap"), TEXT("StoneSentinel"), 1, 260.f, 1.8f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The clap hits once"));
		T.TestTrue(TEXT("After its warning"), R.Hits.Num() && FMath::IsNearlyEqual(R.Hits[0], .5f, .07f));
	}, {.3f, .46f, .54f, .64f, .8f}});
	Cases.Add({TEXT("sentinel-clap-dodge"), TEXT("StoneSentinel"), 1, 260.f, 1.8f, [](FRun& R) { R.Hero->AddMovementInput(-R.Forward, 1.f); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Backing off at once avoids it"), R.Hits.Num(), 0);
	}, {}});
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
	}, {.9f, 1.3f, 1.7f}, nullptr, false, 300.});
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
				TEXT("StoneSentinel"), bAlone ? Thinking : 0, bAlone && bClose ? 1600.f : 950.f, bAlone ? 4.5f : 2.8f, Watch, [=](FAutomationTestBase& T, FRun& R)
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
			}, {.5f, .9f, 1.2f, 1.6f}, Plant, false, bAlone && bClose ? 300. : 0.});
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
	Cases.Add({TEXT("tengu-thunder"), TEXT("StormTengu"), 1, 700.f, 2.6f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Seven bolts"), R.Zones.Num(), 7);
		OneHit(T, R, TEXT("One bolt hits a standing player"));
	}, {.3f, .7f, .95f, 1.1f, 1.25f, 1.45f}});
	Cases.Add({TEXT("tengu-thunder-dodge"), TEXT("StormTengu"), 1, 700.f, 2.4f, [](FRun& R) { if (R.Age > .45f) R.Hero->AddMovementInput(-R.Right, 1.f); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A step out of the line avoids it"), R.Hits.Num(), 0);
	}, {}});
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
			T.TestTrue(TEXT("The second stays near the player"), R.SlashAngle >= 0.f && R.SlashAngle < 38.f);
		}, {.4f, .85f, 1.2f, 1.4f, 1.52f}});
	}

	// --- Minibosses
	auto BackAway = [](FRun& R) { R.Hero->AddMovementInput(-R.Forward, 1.f); };
	auto NoHit = [](FAutomationTestBase& T, FRun& R, const TCHAR* What) { T.TestEqual(What, R.Hits.Num(), 0); };
	auto Strike = [](FRun& R, float Damage) { R.Hero->GetDuckASC()->ApplyDamageToTarget(R.Enemy, Damage, 0.f, DuckTags::Damage_Physical, 1.f, R.Hero, nullptr); };
	auto HeroAway = [](const FRun& R) { return FVector::Dist2D(R.Hero->GetActorLocation(), R.Home); };
	auto Place = [](const FRun& R, const FVector& Spot) { R.Hero->SetActorLocation(Spot + FVector(0, 0, 20), false, nullptr, ETeleportType::TeleportPhysics); };

	Cases.Add({TEXT("elder-breath"), TEXT("EmberscaleElder"), 0, 560.f, 5.f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Twenty-one embers"), R.Shots.Num(), 21);
		T.TestTrue(TEXT("The ground burns behind the fire"), R.Zones.Num() >= 3);
		T.TestTrue(TEXT("A standing player burns"), R.Hits.Num() >= 1 && R.Hits.Num() <= 10);
		T.TestTrue(TEXT("Nothing before the wind-up is over"), R.Hits.Num() && R.Hits[0] > .9f);
	}, {.5f, .85f, 1.2f, 1.6f, 2.1f, 2.8f}});
	Cases.Add({TEXT("elder-breath-escape"), TEXT("EmberscaleElder"), 0, 560.f, 3.f, BackAway, [=](FAutomationTestBase& T, FRun& R) { NoHit(T, R, TEXT("Backing off in time avoids the fire")); }, {1.4f}});
	Cases.Add({TEXT("elder-tail"), TEXT("EmberscaleElder"), 1, 260.f, 1.8f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The tail hits once"));
		T.TestTrue(TEXT("The tail sweeps the player away"), HeroAway(R) > 150.);
	}, {.4f, .68f, .8f, .95f}});
	Cases.Add({TEXT("elder-tail-jump"), TEXT("EmberscaleElder"), 1, 260.f, 1.8f, [](FRun& R)
	{
		if (R.Age < .5f || R.bMark) return;
		R.bMark = true;
		R.Hero->Jump();
	}, [=](FAutomationTestBase& T, FRun& R) { NoHit(T, R, TEXT("A jump clears the tail")); }, {.8f}});
	auto ShedSkin = [=](FRun& R)
	{
		if (R.Age < .2f || R.bMark) return;
		R.bMark = true;
		Strike(R, 90000.f);
	};
	Cases.Add({TEXT("elder-shed"), TEXT("EmberscaleElder"), Idle, 300.f, 5.f, [=](FRun& R)
	{
		if (!R.bMark) R.SlashAngle = R.Enemy->GetActorScale3D().X;
		ShedSkin(R);
		int32 Husks = 0;
		for (TActorIterator<ADuckEmberscaleHusk> It(R.Hero->GetWorld()); It; ++It) ++Husks;
		if (Husks && !R.Paces.Num()) R.Paces.Add(R.Age);
		if (!Husks && R.Paces.Num() == 1) R.Paces.Add(R.Age);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		auto* Elder = Cast<ADuckEmberscaleElder>(R.Enemy);
		if (!T.TestNotNull(TEXT("An elder"), Elder)) return;
		T.TestTrue(TEXT("It leaves its skin"), Elder->HasShed());
		T.TestTrue(TEXT("The husk stands for 1.7 s"), R.Paces.Num() == 2 && FMath::IsNearlyEqual(R.Paces[1] - R.Paces[0], 1.7f, .1f));
		OneHit(T, R, TEXT("The husk explodes once on whoever stays"));
		T.TestTrue(TEXT("The blast comes with the end of the husk"), R.Hits.Num() && FMath::IsNearlyEqual(R.Hits[0], 1.92f, .15f));
		T.TestTrue(TEXT("One huge hit stops at half its health"), FMath::IsNearlyEqual(HealthOf(R.Enemy), R.Health * .5f, 1.f));
		T.TestTrue(TEXT("It comes back elsewhere"), FVector::Dist2D(R.Start, R.Enemy->GetActorLocation()) > 480.);
		T.TestTrue(TEXT("It is smaller"), FMath::IsNearlyEqual(R.Enemy->GetActorScale3D().X, R.SlashAngle * .78f, .01f));
		T.TestFalse(TEXT("It can be hit again"), R.Enemy->IsBurrowed());
		T.TestFalse(TEXT("It stands on the ground"), R.Enemy->GetCharacterMovement()->IsFalling());
	}, {.1f, .5f, 1.3f, 1.8f, 1.95f, 2.6f}});
	Cases.Add({TEXT("elder-shed-escape"), TEXT("EmberscaleElder"), Idle, 300.f, 4.6f, [=](FRun& R)
	{
		ShedSkin(R);
		if (R.Age < 2.2f) R.Hero->AddMovementInput(-R.Forward, 1.f);
		if (R.Age > 3.5f && R.Paces.IsEmpty())
		{
			R.Paces.Add(R.Age);
			Strike(R, 90000.f);
		}
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		NoHit(T, R, TEXT("Running from the husk works"));
		T.TestTrue(TEXT("The second time it dies"), R.bDied);
	}, {3.9f, 4.3f}, nullptr, true});
	Cases.Add({TEXT("tortoise-spikes"), TEXT("GlacierTortoise"), 0, 900.f, 3.2f, nullptr, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("Eight spikes"), R.Zones.Num(), 8);
		T.TestTrue(TEXT("The line hits a standing player once or twice"), R.Hits.Num() >= 1 && R.Hits.Num() <= 2);
	}, {.5f, .72f, 1.05f, 1.3f, 1.6f}});
	Cases.Add({TEXT("tortoise-spikes-sidestep"), TEXT("GlacierTortoise"), 0, 700.f, 3.f, [](FRun& R) { if (R.Age < 1.2f) R.Hero->AddMovementInput(-R.Right, 1.f); }, [=](FAutomationTestBase& T, FRun& R) { NoHit(T, R, TEXT("A sidestep avoids the spikes")); }, {}});
	Cases.Add({TEXT("tortoise-spin"), TEXT("GlacierTortoise"), 1, 800.f, 2.6f, [](FRun& R)
	{
		const auto* Tortoise = Cast<ADuckGlacierTortoise>(R.Enemy);
		if (Tortoise && Tortoise->IsWithdrawn()) R.SlashAngle = R.Enemy->GetDamageTakenScale(R.Hero, nullptr);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The first spin hits once"));
		T.TestTrue(TEXT("It winds up for more than a second"), R.Hits.Num() && R.Hits[0] > 1.5f);
		T.TestTrue(TEXT("The shell takes a fifth"), FMath::IsNearlyEqual(R.SlashAngle, .2f, .01f));
	}, {.3f, .8f, 1.3f, 1.6f, 1.8f}});
	Cases.Add({TEXT("tortoise-wall"), TEXT("GlacierTortoise"), 1, 800.f, 6.4f, [=](FRun& R)
	{
		if (R.Paces.IsEmpty())
		{
			R.Paces.Add(0.f);
			if (auto* Wall = R.Hero->GetWorld()->SpawnActor<AStaticMeshActor>(R.Home - R.Forward * 330.f + FVector(0, 0, 100), R.Forward.Rotation()))
			{
				Wall->SetMobility(EComponentMobility::Movable);
				Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
				Wall->SetActorScale3D(FVector(1.f, 9.f, 6.f));
				Wall->SetLifeSpan(6.3f);
			}
		}
		// The line is fixed now. One step to the side.
		if (R.Age > 1.f && !R.bMark)
		{
			R.bMark = true;
			Place(R, R.Home - R.Right * 420.f);
		}
		const auto* Tortoise = Cast<ADuckMiniboss>(R.Enemy);
		if (Tortoise && Tortoise->GetAct() == EDuckMinibossAct::Flipped)
		{
			R.SlashAngle = R.Enemy->GetDamageTakenScale(R.Hero, nullptr);
			if (R.Paces.Num() == 1) R.Paces.Add(R.Age);
			if (R.Paces.Num() == 2 && R.Age > R.Paces[1] + 1.f)
			{
				R.Paces.Add(R.Age);
				R.Health = HealthOf(R.Enemy);
				Strike(R, 100.f);
				R.AllyHealth = R.Health - HealthOf(R.Enemy);
			}
		}
		else if (R.Paces.Num() == 3) R.Paces.Add(R.Age);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		NoHit(T, R, TEXT("A sidestep avoids the spin"));
		if (!T.TestEqual(TEXT("It hits the wall, falls on its back and gets up"), R.Paces.Num(), 4)) return;
		T.TestTrue(TEXT("It lies there for 3.8 s"), FMath::IsNearlyEqual(R.Paces[3] - R.Paces[1], 3.8f, .1f));
		T.TestTrue(TEXT("Its belly takes 175%"), FMath::IsNearlyEqual(R.SlashAngle, 1.75f, .01f));
		T.AddInfo(FString::Printf(TEXT("A blow of 100 took %.0f"), R.AllyHealth));
		T.TestTrue(TEXT("A blow on the belly hurts more"), R.AllyHealth > 130.f);
	}, {1.5f, 2.f, 2.2f, 2.6f, 3.4f}});
	Cases.Add({TEXT("mantis-blades"), TEXT("MoonbladeMantis"), 0, 700.f, 4.f, [](FRun& R)
	{
		for (TActorIterator<ADuckProjectile> It(R.Hero->GetWorld()); It; ++It)
		{
			if (It->GetOwner() != R.Enemy) continue;
			const float Away = FVector::Dist2D(It->GetActorLocation(), R.Start);
			R.SlashAngle = FMath::Max(R.SlashAngle, Away);
			R.AllyHealth = Away;	// Where it was last seen
		}
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.AddInfo(FString::Printf(TEXT("The blades went %.0f out and ended %.0f away"), R.SlashAngle, R.AllyHealth));
		T.TestEqual(TEXT("Two blades"), R.Shots.Num(), 2);
		T.TestTrue(TEXT("They meet at a standing player"), R.Hits.Num() >= 1 && R.Hits.Num() <= 2);
	}, {.4f, .68f, 1.f, 1.3f, 1.8f}});
	Cases.Add({TEXT("mantis-blades-return"), TEXT("MoonbladeMantis"), 0, 500.f, 4.f, [=](FRun& R)
	{
		BackAway(R);
		for (TActorIterator<ADuckProjectile> It(R.Hero->GetWorld()); It; ++It)
		{
			if (It->GetOwner() != R.Enemy) continue;
			R.AllyHealth = FVector::Dist2D(It->GetActorLocation(), R.Start);
			R.SlashAngle = FMath::Max(R.SlashAngle, R.AllyHealth);
		}
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		T.AddInfo(FString::Printf(TEXT("The blades went %.0f out and ended %.0f away"), R.SlashAngle, R.AllyHealth));
		NoHit(T, R, TEXT("Outside the loops nothing hits"));
		T.TestTrue(TEXT("The blades fly past the target"), R.SlashAngle > 500.f);
		T.TestTrue(TEXT("The blades come back"), R.AllyHealth > 0.f && R.AllyHealth < 330.f);
	}, {2.2f, 2.9f}});
	Cases.Add({TEXT("mantis-dash"), TEXT("MoonbladeMantis"), 1, 760.f, 2.2f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The dash hits once"));
		T.TestTrue(TEXT("It goes past the player"), FVector::Dist2D(R.Start, R.Enemy->GetActorLocation()) > 800.);
	}, {.3f, .5f, .7f, .8f}});
	Cases.Add({TEXT("mantis-dash-sidestep"), TEXT("MoonbladeMantis"), 1, 760.f, 2.2f, RunSideways, [=](FAutomationTestBase& T, FRun& R) { NoHit(T, R, TEXT("A sidestep avoids the dash")); }, {.8f}});
	auto StrikeGuard = [=](FRun& R)
	{
		const auto* Mantis = Cast<ADuckMoonbladeMantis>(R.Enemy);
		if (R.bMark || !Mantis || !Mantis->IsParrying() || R.Age < .8f) return;
		R.bMark = true;
		Strike(R, 200.f);
		R.AllyHealth = R.Health - HealthOf(R.Enemy);
	};
	Cases.Add({TEXT("mantis-parry"), TEXT("MoonbladeMantis"), 2, 420.f, 2.6f, StrikeGuard, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("The guard was struck"), R.bMark);
		T.TestTrue(TEXT("The guard stops nine tenths"), R.AllyHealth > 0.f && R.AllyHealth < 45.f);
		OneHit(T, R, TEXT("The answer hits once"));
		T.TestTrue(TEXT("The answer has a wind-up"), R.Hits.Num() && R.Hits[0] > 1.2f && R.Hits[0] < 1.6f);
	}, {.3f, .7f, 1.f, 1.2f, 1.32f}});
	Cases.Add({TEXT("mantis-parry-sidestep"), TEXT("MoonbladeMantis"), 2, 420.f, 2.6f, [=](FRun& R)
	{
		StrikeGuard(R);
		if (R.bMark) R.Hero->AddMovementInput(-R.Right, 1.f);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("The guard was struck"), R.bMark);
		NoHit(T, R, TEXT("The answer can be sidestepped"));
	}, {}});
	Cases.Add({TEXT("mantis-parry-far"), TEXT("MoonbladeMantis"), 2, 1300.f, 3.f, StrikeGuard, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A far shooter gets one blade"), R.Shots.Num(), 1);
		OneHit(T, R, TEXT("The blade hits a standing player"));
	}, {1.3f, 1.5f}, nullptr, false, 300.});
	Cases.Add({TEXT("mantis-parry-wait"), TEXT("MoonbladeMantis"), 2, 420.f, 4.4f, [](FRun& R)
	{
		const auto* Mantis = Cast<ADuckMiniboss>(R.Enemy);
		if (Mantis && Mantis->GetAct() == EDuckMinibossAct::ParryEnd) R.SlashAngle = R.Enemy->GetDamageTakenScale(R.Hero, nullptr);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		NoHit(T, R, TEXT("Waiting is safe"));
		T.TestTrue(TEXT("Afterwards it is open"), FMath::IsNearlyEqual(R.SlashAngle, 1.3f, .01f));
		T.TestFalse(TEXT("Then it moves on"), R.Enemy->IsAttackCommitted());
	}, {1.5f, 3.f}});
	Cases.Add({TEXT("toad-tongue"), TEXT("ThunderToad"), 0, 800.f, 2.4f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The tongue hits once"));
		const float Left = FVector::Dist2D(R.Hero->GetActorLocation(), R.Enemy->GetActorLocation());
		T.AddInfo(FString::Printf(TEXT("Pulled to %.0f"), Left));
		T.TestTrue(TEXT("It pulls the player to its mouth"), Left > 130.f && Left < 420.f);
	}, {.4f, .66f, .74f, .8f, 1.f, 1.5f}});
	Cases.Add({TEXT("toad-tongue-sidestep"), TEXT("ThunderToad"), 0, 800.f, 2.4f, RunSideways, [=](FAutomationTestBase& T, FRun& R)
	{
		NoHit(T, R, TEXT("A sidestep avoids the tongue"));
		T.TestTrue(TEXT("Nobody is pulled"), FVector::Dist2D(R.Hero->GetActorLocation(), R.Enemy->GetActorLocation()) > 700.);
	}, {.8f}});
	Cases.Add({TEXT("toad-leap"), TEXT("ThunderToad"), 1, 800.f, 3.f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The belly hits once and the ring spares its victim"));
		T.TestTrue(TEXT("It leaps to the player"), FVector::Dist2D(R.Start, R.Enemy->GetActorLocation()) > 550.);
	}, {.4f, .8f, 1.05f, 1.2f, 1.4f}});
	auto LeaveLanding = [=](FRun& R)
	{
		if (R.Age < .8f || R.bMark) return;
		R.bMark = true;
		Place(R, R.Home - R.Forward * 480.f);
	};
	Cases.Add({TEXT("toad-ring"), TEXT("ThunderToad"), 1, 800.f, 3.2f, LeaveLanding, [=](FAutomationTestBase& T, FRun& R) { OneHit(T, R, TEXT("The ring reaches whoever left the circle")); }, {1.25f, 1.4f, 1.6f}});
	Cases.Add({TEXT("toad-ring-jump"), TEXT("ThunderToad"), 1, 800.f, 3.2f, [=](FRun& R)
	{
		LeaveLanding(R);
		const auto* Toad = Cast<ADuckMiniboss>(R.Enemy);
		if (Toad && Toad->GetAct() == EDuckMinibossAct::Bellyflop && R.RushAt < 100.f)
		{
			R.RushAt = 100.f;
			R.Hero->Jump();
		}
	}, [=](FAutomationTestBase& T, FRun& R) { NoHit(T, R, TEXT("A jump clears the ring")); }, {1.4f}});
	Cases.Add({TEXT("toad-storm"), TEXT("ThunderToad"), 2, 320.f, 3.f, nullptr, [=](FAutomationTestBase& T, FRun& R)
	{
		OneHit(T, R, TEXT("The storm hits once"));
		T.TestTrue(TEXT("It takes 1.2 s"), R.Hits.Num() && FMath::IsNearlyEqual(R.Hits[0], 1.2f, .08f));
		T.TestEqual(TEXT("No bolt for whoever it struck"), R.Zones.Num(), 0);
	}, {.4f, 1.f, 1.24f, 1.32f}});
	Cases.Add({TEXT("toad-storm-escape"), TEXT("ThunderToad"), 2, 320.f, 3.f, [](FRun& R) { if (R.Age < 2.4f) R.Hero->AddMovementInput(-R.Right, 1.f); }, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestEqual(TEXT("A bolt follows whoever left"), R.Zones.Num(), 1);
		NoHit(T, R, TEXT("Who keeps moving is safe"));
	}, {1.7f, 2.15f}});
	Cases.Add({TEXT("miniboss-heavy"), TEXT("ThunderToad"), Idle, 700.f, 2.6f, [](FRun& R)
	{
		auto* ASC = R.Enemy->GetDuckASC();
		if (!R.bMark)
		{
			R.bMark = true;
			ASC->ApplyTimedTagEffect(DuckTags::State_Stunned, 2.f);
			R.SlashAngle = 0.f;
		}
		else if (ASC->HasMatchingGameplayTag(DuckTags::State_Stunned)) R.SlashAngle = R.Age;
		if (R.Age > 1.6f && R.Paces.IsEmpty())
		{
			R.Paces.Add(0.f);
			R.Enemy->LaunchCharacter(FVector(0, 0, 800), true, true);
		}
		else if (R.Paces.Num()) R.Paces[0] = FMath::Max(R.Paces[0], float(R.Enemy->GetVelocity().Z));
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("A stun lasts half as long"), FMath::IsNearlyEqual(R.SlashAngle, 1.f, .1f));
		T.AddInfo(FString::Printf(TEXT("Launched at %.0f"), R.Paces.Num() ? R.Paces[0] : 0.f));
		T.TestTrue(TEXT("A launch is half as strong"), R.Paces.Num() && R.Paces[0] > 330.f && R.Paces[0] < 410.f);
		T.TestTrue(TEXT("It is a miniboss and no boss"), R.Enemy->IsMiniboss() && !R.Enemy->IsBoss());
	}, {.4f}});
	Cases.Add({TEXT("miniboss-puffer"), TEXT("ThunderToad"), Idle, 900.f, 1.6f, [](FRun& R)
	{
		if (R.Age < .1f || R.bMark || !IsValid(R.Ally)) return;
		R.bMark = true;
		R.Hero->GetDuckASC()->ApplyDamageToTarget(R.Ally, 90000.f, 0.f, DuckTags::Damage_Physical, 0.f, R.Hero, nullptr);
	}, [](FAutomationTestBase& T, FRun& R)
	{
		const float Lost = 1.f - HealthOf(R.Enemy) / R.Enemy->GetDuckAttributeSet()->GetMaxHealth();
		T.AddInfo(FString::Printf(TEXT("The puffer took %.1f%%"), Lost * 100.f));
		T.TestTrue(TEXT("A puffer takes about a twentieth from a miniboss"), Lost > .03f && Lost < .08f);
	}, {}, [](FRun& R) { if (!R.Ally) R.AddAlly(TEXT("CinderPuffer"), R.Enemy->GetActorLocation() - R.Forward * 260.f); }});
	// Another enemy lands the last blow, once after the player and once without.
	for (const bool bHelped : {true, false})
	{
		Cases.Add({bHelped ? TEXT("miniboss-credit") : TEXT("miniboss-no-credit"), TEXT("ThunderToad"), Idle, 900.f, 1.4f, [=](FRun& R)
		{
			if (R.Age < .1f || R.bMark || !IsValid(R.Ally)) return;
			R.bMark = true;
			R.SlashAngle = R.Hero->GetPlayerState<ADuckPlayerState>()->GetKills();
			if (bHelped) Strike(R, 50.f);
			R.Ally->GetDuckASC()->ApplyDamageToTarget(R.Enemy, 90000.f, 0.f, DuckTags::Damage_Fire, 0.f, R.Ally, nullptr);
		}, [=](FAutomationTestBase& T, FRun& R)
		{
			if (!T.TestTrue(TEXT("The other enemy is there"), R.bMark)) return;
			T.TestTrue(TEXT("The other enemy kills it"), R.bDied);
			T.TestEqual(bHelped ? TEXT("The last player who hurt it gets the kill") : TEXT("Nobody gets a kill without a player"),
				R.Hero->GetPlayerState<ADuckPlayerState>()->GetKills() - int32(R.SlashAngle), bHelped ? 1 : 0);
		}, {}, [](FRun& R) { if (!R.Ally) R.AddAlly(TEXT("ObsidianCharger"), R.Enemy->GetActorLocation() - R.Forward * 420.f); }, true});
	}
	Cases.Add({TEXT("miniboss-pushed"), TEXT("ThunderToad"), 2, 320.f, 2.4f, [](FRun& R)
	{
		if (R.Age < .4f || R.bMark) return;
		R.bMark = true;
		R.Enemy->LaunchCharacter(R.Forward * 1600.f + FVector(0, 0, 500), true, true);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("A push does not move it off its warning"), FVector::Dist2D(R.Start, R.Enemy->GetActorLocation()) < 15.);
		OneHit(T, R, TEXT("The storm breaks where it was shown"));
	}, {}});
	// The stun is over before it lands, but the warning is gone for good.
	Cases.Add({TEXT("toad-leap-stunned"), TEXT("ThunderToad"), 1, 800.f, 3.f, [](FRun& R)
	{
		const auto* Toad = Cast<ADuckMiniboss>(R.Enemy);
		if (R.bMark || !Toad || Toad->GetAct() != EDuckMinibossAct::Leap || R.Age < .7f) return;
		R.bMark = true;
		R.Enemy->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned, .3f);
	}, [=](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("It was stunned in the air"), R.bMark);
		T.TestTrue(TEXT("It still comes down"), !R.Enemy->GetCharacterMovement()->IsFalling() && !R.Enemy->IsAttackCommitted());
		NoHit(T, R, TEXT("Neither belly nor ring hurts after a stun in the air"));
	}, {1.3f}});
	Cases.Add({TEXT("miniboss-falls"), TEXT("GlacierTortoise"), Idle, 700.f, 2.f, [](FRun& R)
	{
		if (R.Age < .3f || R.bMark) return;
		R.bMark = true;
		R.Enemy->SetActorLocation(FVector(R.Start.X, R.Start.Y, ADuckWorldBuilder::FallRescueZ - 150.), false, nullptr, ETeleportType::TeleportPhysics);
	}, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("It comes back to its last safe ground"), FVector::Dist(R.Start, R.Enemy->GetActorLocation()) < 60.);
		T.TestEqual(TEXT("Its health stays"), HealthOf(R.Enemy), R.Health);
		T.TestFalse(TEXT("It stands"), R.Enemy->GetCharacterMovement()->IsFalling());
	}, {}});
	Cases.Add({TEXT("elder-shed-flurry"), TEXT("EmberscaleElder"), Idle, 300.f, 3.4f, [=](FRun& R)
	{
		if (R.Age < .2f || R.bMark) return;
		R.bMark = true;
		for (int32 I = 0; I < 4; ++I) Strike(R, 90000.f);
	}, [](FAutomationTestBase& T, FRun& R)
	{
		const auto* Elder = Cast<ADuckEmberscaleElder>(R.Enemy);
		T.TestTrue(TEXT("Four blows in one frame do not skip the husk"), Elder && Elder->HasShed() && R.Zones.Num() == 1);
		T.TestTrue(TEXT("Half its health is left"), FMath::IsNearlyEqual(HealthOf(R.Enemy), R.Health * .5f, 1.f));
	}, {}});
	Cases.Add({TEXT("miniboss-dies"), TEXT("ThunderToad"), Idle, 600.f, 2.2f, [=](FRun& R) { ShedSkin(R); }, [](FAutomationTestBase& T, FRun& R)
	{
		T.TestTrue(TEXT("It dies"), R.bDied);
	}, {.4f, .8f, 1.2f, 1.6f}, nullptr, true});
	// Left to themselves. Each has to fight, with more than one kind of attack.
	for (const TCHAR* Kind : {TEXT("EmberscaleElder"), TEXT("GlacierTortoise"), TEXT("MoonbladeMantis"), TEXT("ThunderToad")})
	{
		Cases.Add({Kind, Kind, Thinking, 1000.f, 22.f, [](FRun& R)
		{
			const auto* Big = Cast<ADuckMiniboss>(R.Enemy);
			if (Big && Big->GetAct() != EDuckMinibossAct::None) R.Paces.AddUnique(float(uint8(Big->GetAct())));
		}, [](FAutomationTestBase& T, FRun& R)
		{
			FString Acts;
			for (const float Kind : R.Paces) Acts += TEXT(" ") + StaticEnum<EDuckMinibossAct>()->GetNameStringByValue(int64(Kind));
			T.AddInfo(FString::Printf(TEXT("%s acts:%s"), *R.Enemy->EnemyId.ToString(), *Acts));
			T.TestTrue(TEXT("It uses several attacks"), R.Paces.Num() >= 4);
			T.TestTrue(TEXT("It hurts a player who stands still"), R.Hits.Num() >= 3);
		}, {1.f, 3.f, 5.f, 7.f, 9.f}});
	}

	// -DuckCases=toad+shed plays only the cases with one of these in their name.
	FString Only;
	if (FParse::Value(FCommandLine::Get(), TEXT("DuckCases="), Only))
	{
		TArray<FString> Names;
		Only.ParseIntoArray(Names, TEXT("+"));
		Cases.RemoveAll([&Names](const FCase& Case) { return Case.Name != FString(TEXT("warm-up")) && !Names.ContainsByPredicate([&Case](const FString& Name) { return FString(Case.Name).Contains(Name); }); });
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShareable(new FPlay(this, World, Output, MoveTemp(Cases))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckMinibossArrivalTest, "Duck.Minibosses",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace DuckEnemyAttackTest
{
	// Plays the first stage with a player nobody can hurt and watches who comes.
	class FArrivals : public IAutomationLatentCommand
	{
	public:
		FArrivals(FAutomationTestBase* InTest, ADuckGameMode* InMode, FString InOutput) : Test(InTest), Mode(InMode), Output(MoveTemp(InOutput)) {}

		virtual bool Update() override
		{
			UWorld* World = Mode.IsValid() ? Mode->GetWorld() : nullptr;
			auto* PC = World ? World->GetFirstPlayerController() : nullptr;
			auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
			if (!Test->TestNotNull(TEXT("Hero"), Hero)) return true;
			UDuckThreatDirectorComponent* Director = Mode->ThreatDirector;
			auto* GS = World->GetGameState<ADuckGameState>();
			const double Now = World->GetTimeSeconds();
			ADuckEnemyCharacter* Big = nullptr;
			for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It) if (It->IsMiniboss() && !It->IsDead()) Big = *It;

			switch (Step)
			{
			case 0:
			{
				Hero->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
				const float First = Director->GetMinibossWait();
				Test->AddInfo(FString::Printf(TEXT("The first comes after %.0f s"), First));
				Test->TestTrue(TEXT("The first comes between 60 and 85 s"), First > 59.f && First <= 85.f);
				Test->TestEqual(TEXT("One alone, one at a time"), Director->GetMinibossLimit(), 1);
				for (int32 Stage = 1; Stage <= 5; ++Stage)
				{
					Test->TestTrue(TEXT("Every stage has a miniboss"), DuckBalance::StageMinibosses(Stage).Num() > 0);
					for (const auto* Data : UDuckContentRegistry::Get(World)->GetAllEnemies())
						if (ADuckMiniboss::IsKind(Data->BehaviorType)) Test->TestFalse(TEXT("None is in an ordinary roster"), DuckBalance::StageEnemies(Stage).Contains(Data->EnemyId));
				}
				// Shrines at every threat
				int32 Ordinary = 0;
				for (int32 I = 0; I < 40; ++I)
				{
					for (const auto& Member : Director->SpawnAmbushPack(Hero->GetActorLocation(), 1.f + I % 10, I % 2 == 0))
					{
						if (!Member.IsValid()) continue;
						++Ordinary;
						Test->TestFalse(TEXT("A shrine never calls a miniboss"), Member->IsMiniboss());
					}
					Director->ClearAllNonBossEnemies();
				}
				Test->TestTrue(TEXT("The shrines did call someone"), Ordinary > 40);
				Until = Now + 12.;
				++Step;
				break;
			}
			case 1:
				// Ordinary packs are on their way, and it is too early for a big one.
				if (!Test->TestNull(TEXT("No miniboss before its time"), Big)) return true;
				if (Now < Until) break;
				Director->SetMinibossWait(.5f);
				Until = Now + 25.;
				++Step;
				break;
			case 2:
				if (!Big)
				{
					if (!Test->TestTrue(TEXT("It comes when its timer runs out"), Now < Until)) return true;
					break;
				}
				Test->AddInfo(FString::Printf(TEXT("%s, %.0f away, banner %s"), *Big->EnemyId.ToString(), FVector::Dist2D(Big->GetActorLocation(), Hero->GetActorLocation()), *GS->BannerSubtitle));
				Test->TestTrue(TEXT("One of this stage"), DuckBalance::StageMinibosses(1).Contains(Big->EnemyId));
				Test->TestTrue(TEXT("It enters far away"), FVector::Dist2D(Big->GetActorLocation(), Hero->GetActorLocation()) > 1800.);
				Test->TestEqual(TEXT("A banner names it"), GS->BannerTitle, Big->DisplayTitle);
				Test->TestTrue(TEXT("No elite this early"), Big->EliteAffix == EDuckEliteAffix::None);
				Next = Director->GetMinibossWait();
				Test->TestTrue(TEXT("The next takes 75 to 110 s"), Next >= 74.f && Next <= 110.f);
				Seen = Big;
				Closest = FVector::Dist2D(Big->GetActorLocation(), Hero->GetActorLocation());
				Until = Now + 14.;
				++Step;
				break;
			case 3:
				if (!Test->TestTrue(TEXT("It stays alive"), Big && Big == Seen.Get())) return true;
				Closest = FMath::Min(Closest, FVector::Dist2D(Big->GetActorLocation(), Hero->GetActorLocation()));
				if (!bPictured && Closest < 900.)
				{
					bPictured = true;
					PC->SetControlRotation((Big->GetActorLocation() - Hero->GetActorLocation()).Rotation());
					Until = FMath::Max(Until, Now + 2.);
					PictureAt = Now + .7;
				}
				if (PictureAt > 0. && Now > PictureAt)
				{
					PictureAt = 0.;
					FScreenshotRequest::RequestScreenshot(Output / TEXT("arrival.png"), true, false);
				}
				if (Now < Until) break;
				Test->TestTrue(TEXT("The wait stands still while it lives"), FMath::IsNearlyEqual(Director->GetMinibossWait(), Next, .05f));
				Test->AddInfo(FString::Printf(TEXT("It came within %.0f"), Closest));
				Test->TestTrue(TEXT("It hunts the player"), Closest < 1300.);
				Director->SetMinibossWait(.1f);
				Until = Now + 3.;
				++Step;
				break;
			case 4:
				if (!Test->TestEqual(TEXT("Never two at once"), Director->CountMinibosses(), 1)) return true;
				if (Now < Until) break;
				// The boss phase is quiet, even with nobody left and the timer at its end.
				Director->ClearAllNonBossEnemies();
				GS->StagePhase = EDuckStagePhase::BossFight;
				Until = Now + 3.;
				++Step;
				break;
			case 5:
				if (!Test->TestNull(TEXT("None during the boss phase"), Big)) return true;
				if (Now < Until) break;
				GS->StagePhase = EDuckStagePhase::Exploring;
				GS->StageIndex = 6;
				Test->TestEqual(TEXT("Two at once from the second loop"), Director->GetMinibossLimit(), 2);
				GS->StageIndex = 1;
				Director->SetDirectorPaused(true);
				for (const auto* Data : UDuckContentRegistry::Get(World)->GetAllEnemies())
				{
					if (!ADuckMiniboss::IsKind(Data->BehaviorType)) continue;
					auto* One = Director->SpawnMiniboss(1.f, Data);
					Test->TestTrue(FString::Printf(TEXT("%s finds a place"), *Data->EnemyId.ToString()), One && One->EnemyId == Data->EnemyId);
				}
				Director->ClearAllNonBossEnemies();
				return true;
			}
			return false;
		}

	private:
		FAutomationTestBase* Test;
		TWeakObjectPtr<ADuckGameMode> Mode;
		TWeakObjectPtr<ADuckEnemyCharacter> Seen;
		FString Output;
		double Until = 0., Closest = 0., PictureAt = 0.;
		float Next = 0.f;
		int32 Step = 0;
		bool bPictured = false;
	};
}

bool FDuckMinibossArrivalTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	if (!Mode || !Mode->ThreatDirector || World->GetNetMode() != NM_Standalone)
	{
		AddError(TEXT("Run Duck.Minibosses in a standalone -game session"));
		return false;
	}
	for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It) It->GenerateCampaignLayout(1, 32);
	Mode->StartSinglePlayerRun(0);
	FString Tag;
	FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Tag);
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShareable(new DuckEnemyAttackTest::FArrivals(this, Mode,
		FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Tag))));
	return true;
}

#endif
