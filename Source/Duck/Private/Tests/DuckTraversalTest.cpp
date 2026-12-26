#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckLootPickup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckTraversalTest, "Duck.Traversal",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/**
 * On every campaign map: enemies that start out of sight find their way to the hero, the director only spawns on ground
 * with a way to the party, and heroes and loot that go over an edge come back close to where they fell.
 */
bool FDuckTraversalTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	auto* State = World ? World->GetGameState<ADuckGameState>() : nullptr;
	auto* PC = World ? World->GetFirstPlayerController() : nullptr;
	auto* Paths = UDuckPathfinder::Get(World);
	if (GIsEditor || !Mode || !State || !PC || !Paths || World->GetNetMode() != NM_Standalone || State->StagePhase != EDuckStagePhase::MainMenu)
	{
		AddError(TEXT("Run in a fresh standalone arena game"));
		return false;
	}

	struct FHunter
	{
		TWeakObjectPtr<ADuckEnemyCharacter> Foe;
		double Walk = 0.;
		double Closest = MAX_dbl;
		FVector From = FVector::ZeroVector;
		bool bArrived = false;
	};
	struct FShared
	{
		TArray<FHunter> Hunters;
		TSet<TWeakObjectPtr<ADuckEnemyCharacter>> Seen;
		TWeakObjectPtr<ADuckLootPickup> Loot;
		FVector Pit = FVector::ZeroVector;
		FVector Fall = FVector::ZeroVector;
		double Started = 0.;
	};
	const TSharedRef<FShared> Data = MakeShared<FShared>();
	auto Hero = [PC]() { return CastChecked<ADuckPlayerCharacter>(PC->GetPawn()); };
	auto Step = [](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto PutHero = [=](const FVector& Feet)
	{
		Hero()->GetCharacterMovement()->StopMovementImmediately();
		Hero()->SetActorLocation(Feet + FVector(0., 0., 110.), false, nullptr, ETeleportType::TeleportPhysics);
	};

	Mode->StartSinglePlayerRun(0);
	for (int32 Stage = 1; Stage <= DuckCampaign::Length; ++Stage)
	{
		Step(0.2f, [=, this]()
		{
			// The same five maps on every run. -DuckTraversalSeed=N tries others.
			int32 Seed = 4100;
			FParse::Value(FCommandLine::Get(), TEXT("DuckTraversalSeed="), Seed);
			IConsoleVariable* Fixed = IConsoleManager::Get().FindConsoleVariable(TEXT("Duck.LayoutSeed"));
			if (Fixed) Fixed->Set(Seed + Stage);
			Mode->StartStage(Stage);
			if (Fixed) Fixed->Set(0);
			Mode->ThreatDirector->SetDirectorPaused(true);
			Mode->ThreatDirector->ClearAllNonBossEnemies();
			// Added, not set: the arrival shield counts on the same tag and takes its share away when it ends.
			Hero()->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
			const auto* Land = Mode->GetWorldBuilder();
			const auto Hubs = Land->GetDistricts();
			Data->Hunters.Reset();
			FVector Feet;
			// The hub in the thick of it, with the most ground around
			int32 Middle = 0, Most = 0;
			for (int32 I = 0; I < Hubs.Num(); ++I)
			{
				const auto* Around = Paths->FindField(Hubs[I]);
				if (Around && Around->Reached.Num() > Most) { Most = Around->Reached.Num(); Middle = I; }
			}
			if (!TestTrue(TEXT("Campaign maps have hubs"), Hubs.Num() > 2)) return;
			if (!TestTrue(TEXT("Standing ground at a hub"), Paths->FindStandingSpot(FVector2D(Hubs[Middle]), 3000., Feet))) return;
			PutHero(Feet);

			// Walkers and wings all around, each out of sight and a real walk away.
			const auto* Field = Paths->FindField(Feet);
			if (!TestNotNull(TEXT("Walking distances"), Field)) return;
			const double Began = FPlatformTime::Seconds();
			Paths->FindField(Feet + FVector(320., 0., 0.));
			AddInfo(FString::Printf(TEXT("Stage %d: distances over %d cells in %.2f ms"), Stage, Field->Reached.Num(), (FPlatformTime::Seconds() - Began) * 1000.));
			Field = Paths->FindField(Feet);
			FRandomStream Random(911 + Stage);
			const TCHAR* Kinds[] = {TEXT("EmberJackal"), TEXT("RiftSwarmer"), TEXT("ObsidianCharger"), TEXT("StoneSentinel"), TEXT("HexWeaver"), TEXT("PrismSpitter")};
			auto* Registry = UDuckContentRegistry::Get(World);
			for (int32 Try = 0; Try < 6000 && Data->Hunters.Num() < UE_ARRAY_COUNT(Kinds); ++Try)
			{
				const double Turn = Random.FRandRange(0.f, 360.f);
				const double Reach = Random.FRandRange(2200.f, 7500.f);
				const FVector2D XY = FVector2D(Feet) + FVector2D(Reach, 0.).GetRotated(Turn);
				if (!Land->IsReachable(XY)) continue;
				const double Walk = Paths->GetWalk(*Field, XY);
				const FVector Ground(XY, Land->SampleGroundZ(XY, -500.f));
				// The way around has to be clearly longer than the flight, except when the stage offers too few such places.
				if (Walk < 3000. || Walk > 9500. || Walk < Reach * (Try < 3000 ? 1.3 : 1.)) continue;
				if (!Land->IsSafeStandingSpot(Ground) || !Land->IsClearOfFoliage(Ground, 160.f)) continue;
				if (!World->LineTraceTestByObjectType(Ground + FVector(0., 0., 120.), Feet + FVector(0., 0., 120.), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
				if (Data->Hunters.ContainsByPredicate([&](const FHunter& Other) { return FVector::Dist2D(Other.From, Ground) < 900.; })) continue;
				UDuckEnemyData* Kind = nullptr;
				for (UDuckEnemyData* Each : Registry->GetAllEnemies()) if (Each && Each->EnemyId == Kinds[Data->Hunters.Num()]) Kind = Each;
				if (!TestNotNull(TEXT("Enemy kind"), Kind)) return;
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
				auto* Foe = World->SpawnActor<ADuckEnemyCharacter>(Ground + FVector(0., 0., 130.), FRotator::ZeroRotator, Params);
				Foe->InitializeEnemy(Kind, 1.f, EDuckEliteAffix::None, Stage);
				FHunter& Hunter = Data->Hunters.AddDefaulted_GetRef();
				Hunter.Foe = Foe;
				Hunter.Walk = Walk;
				Hunter.From = Ground;
			}
			TestTrue(FString::Printf(TEXT("Stage %d has hunters (%d)"), Stage, Data->Hunters.Num()), Data->Hunters.Num() >= 4);
			Data->Started = World->GetTimeSeconds();
		});
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			TestFalse(TEXT("The hero lives"), Hero()->IsDead());
			bool bAll = true;
			for (FHunter& Hunter : Data->Hunters)
			{
				if (const auto* Foe = Hunter.Foe.Get(); Foe && !Hunter.bArrived)
				{
					Hunter.Closest = FMath::Min(Hunter.Closest, FVector::Dist(Foe->GetActorLocation(), Hero()->GetActorLocation()));
					// Close enough to touch, or a shooter with the hero in range and in sight
					Hunter.bArrived = Foe->IsAttackCommitted() || Hunter.Closest < 700. ||
						(FVector::Dist2D(Foe->GetActorLocation(), Hero()->GetActorLocation()) <= Foe->GetAttackReach() &&
							!World->LineTraceTestByObjectType(Foe->GetActorLocation(), Hero()->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic)));
				}
				bAll &= Hunter.bArrived;
			}
			if (!bAll && World->GetTimeSeconds() - Data->Started < 36.) return false;
			const auto* Land = Mode->GetWorldBuilder();
			for (const FHunter& Hunter : Data->Hunters)
			{
				const auto* Foe = Hunter.Foe.Get();
				if (Foe && !Hunter.bArrived)
				{
					const FVector At = Foe->GetActorLocation();
					const auto* Field = Paths->FindField(Hero()->GetActorLocation());
					FVector Way;
					const bool bWay = Paths->Steer(At, Hero()->GetActorLocation(), (Hero()->GetActorLocation() - At).GetSafeNormal2D(), false, Way);
					AddInfo(FString::Printf(TEXT("Stage %d: lost %.0f on foot, way %d %s, speed %.0f, input %s, reachable %d"), Stage,
						Field ? Paths->GetWalk(*Field, FVector2D(At)) : -2., bWay, *Way.ToCompactString(), Foe->GetVelocity().Size(),
						*Foe->GetLastMovementInputVector().ToCompactString(), Land->IsReachable(FVector2D(At))));
				}
				TestTrue(FString::Printf(TEXT("Stage %d: %s from %s found its way over %.0f (closest %.0f, now %s)"), Stage,
					Foe && Foe->EnemyData ? *Foe->EnemyData->EnemyId.ToString() : TEXT("a lost one"), *Hunter.From.ToCompactString(), Hunter.Walk, Hunter.Closest,
					Foe ? *Foe->GetActorLocation().ToCompactString() : TEXT("gone")), Hunter.bArrived);
			}
			AddInfo(FString::Printf(TEXT("Stage %d: %d hunters done after %.1f s"), Stage, Data->Hunters.Num(), World->GetTimeSeconds() - Data->Started));
			Mode->ThreatDirector->ClearAllNonBossEnemies();
			Data->Seen.Reset();
			Mode->ThreatDirector->ResetForNewStage(Stage);
			Data->Started = World->GetTimeSeconds();
			return true;
		}));

		// The director's own patrols, watched as they enter
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			const auto* Land = Mode->GetWorldBuilder();
			for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
			{
				if (It->IsDead() || !It->EnemyData || Data->Seen.Contains(*It)) continue;
				Data->Seen.Add(*It);
				const FVector At = It->GetActorLocation();
				if (It->IsFlyer())
				{
					TestTrue(TEXT("A flyer enters over land"), Land->SampleGroundZ(FVector2D(At), -1000.f) >= ADuckWorldBuilder::MinLandZ);
					continue;
				}
				const auto* Field = Paths->FindField(Hero()->GetActorLocation());
				const double Walk = Field ? Paths->GetWalk(*Field, FVector2D(At)) : -1.;
				TestTrue(FString::Printf(TEXT("Stage %d: %s enters on the hero's side (%.0f on foot)"), Stage, *It->EnemyData->EnemyId.ToString(), Walk),
					Land->IsReachable(FVector2D(At)) && Walk >= 0. && Walk < 7600.);
			}
			if (Data->Seen.Num() < 6 && World->GetTimeSeconds() - Data->Started < 26.) return false;
			TestTrue(FString::Printf(TEXT("Stage %d: patrols enter (%d in %.1f s)"), Stage, Data->Seen.Num(), World->GetTimeSeconds() - Data->Started), Data->Seen.Num() >= 3);
			Mode->ThreatDirector->SetDirectorPaused(true);
			Mode->ThreatDirector->ClearAllNonBossEnemies();
			return true;
		}));

		// Down a pit between the mountains, with walls too steep to climb
		Step(0.1f, [=, this]()
		{
			const FDuckRegion* Region = Mode->GetWorldBuilder()->GetRegion();
			Data->Pit = FVector::ZeroVector;
			TArray<int32> Order;
			for (int32 I = 0; I < Region->Height.Num(); I += 7) Order.Add(I);
			for (const int32 I : Order)
			{
				const FVector2D XY = FDuckRegion::PointXY(I % FDuckRegion::Grid, I / FDuckRegion::Grid);
				FVector Feet;
				if (XY.Size() > 22000. || Region->Height[I] < ADuckWorldBuilder::MinLandZ || Region->Normal[I].Z < .9f || Region->CanLeave(XY)) continue;
				if (!Mode->GetWorldBuilder()->IsClearOfFoliage(FVector(XY, Region->Height[I]), 120.f) || !Paths->FindStandingSpot(XY, 3000., Feet)) continue;
				Data->Pit = FVector(XY, Region->Height[I]);
				break;
			}
			AddInfo(FString::Printf(TEXT("Stage %d pit: %s"), Stage, *Data->Pit.ToCompactString()));
			if (!Data->Pit.IsZero()) PutHero(Data->Pit);
		});
		Step(4.f, [=, this]()
		{
			if (!Data->Pit.IsZero()) TestTrue(TEXT("There is time to climb out first"), FVector::Dist2D(Hero()->GetActorLocation(), Data->Pit) < 400.);
		});
		Step(5.f, [=, this]()
		{
			if (Data->Pit.IsZero()) return;
			const FVector At = Hero()->GetActorLocation();
			TestTrue(FString::Printf(TEXT("Stage %d: out of the pit (%.0f away)"), Stage, FVector::Dist2D(At, Data->Pit)),
				Mode->GetWorldBuilder()->IsReachable(FVector2D(At)) && FVector::Dist2D(At, Data->Pit) < 6500.);
		});

		// Over the edge, far from the spawn and with nothing remembered nearby
		Step(0.1f, [=, this]()
		{
			const auto* Land = Mode->GetWorldBuilder();
			Data->Fall = FVector::ZeroVector;
			double Best = 0.;
			for (int32 Turn = 0; Turn < 72; ++Turn)
			{
				for (double Reach = 6000.; Reach < Land->GetPlayableStageRadius(); Reach += 500.)
				{
					const FVector2D XY = FVector2D(Reach, 0.).GetRotated(Turn * 5.);
					if (Land->SampleGroundZ(XY, -1000.f) >= ADuckWorldBuilder::MinLandZ) continue;
					const double Away = FVector2D::Distance(XY, FVector2D(Land->StageSpawnCenter));
					FVector Feet;
					if (Away <= Best || !Paths->FindStandingSpot(XY, 2500., Feet)) continue;
					Best = Away;
					Data->Fall = FVector(XY, ADuckWorldBuilder::FallRescueZ - 150.);
				}
			}
			if (!TestTrue(TEXT("A place to fall"), Best > 5000.)) return;
			PutHero(Data->Fall);
			auto* Loot = World->SpawnActor<ADuckLootPickup>(Data->Fall + FVector(0., 0., 900.), FRotator::ZeroRotator);
			Loot->InitAsRelic(UDuckContentRegistry::Get(World)->GetRandomRelic());
			Loot->SetLaunchVelocity(FVector(0., 0., 100.));
			Data->Loot = Loot;
		});
		Step(4.5f, [=, this]()
		{
			const auto* Land = Mode->GetWorldBuilder();
			const FVector At = Hero()->GetActorLocation();
			TestTrue(FString::Printf(TEXT("Stage %d: fallen hero is back close by (%.0f)"), Stage, FVector::Dist2D(At, Data->Fall)),
				FVector::Dist2D(At, Data->Fall) < 6500. && Land->IsReachable(FVector2D(At)) && At.Z > ADuckWorldBuilder::MinLandZ);
			if (TestTrue(TEXT("Loot survives the fall"), Data->Loot.IsValid()))
			{
				const FVector Lies = Data->Loot->GetActorLocation();
				TestTrue(FString::Printf(TEXT("Stage %d: fallen loot can be reached (%.0f away)"), Stage, FVector::Dist2D(Lies, Data->Fall)),
					Land->IsReachable(FVector2D(Lies)) && FMath::Abs(Land->SampleGroundZ(FVector2D(Lies), -500.f) - Lies.Z) < 60. && FVector::Dist2D(Lies, Data->Fall) < 6500.);
				Data->Loot->Destroy();
			}
		});
	}
	return true;
}
#endif
