#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/OverlapResult.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMeshActor.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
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
		double NextTrace = 0.;
		double Closest = MAX_dbl;
		FVector From = FVector::ZeroVector;
		bool bArrived = false;
	};
	struct FShared
	{
		TArray<FHunter> Hunters;
		TSet<TWeakObjectPtr<ADuckEnemyCharacter>> Seen;
		// Where unaware patrols were last frame, and how far each has walked
		TMap<TWeakObjectPtr<ADuckEnemyCharacter>, TPair<FVector, double>> Strolls;
		TWeakObjectPtr<ADuckLootPickup> Loot;
		FVector Pit = FVector::ZeroVector;
		FVector Fall = FVector::ZeroVector;
		double Started = 0., NextTrace = 0.;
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

	// -DuckTraversalStage=N plays only that map, -DuckTraversalTrace writes down the flight of the wings.
	int32 OnlyStage = 0;
	FParse::Value(FCommandLine::Get(), TEXT("DuckTraversalStage="), OnlyStage);
	const bool bTrace = FParse::Param(FCommandLine::Get(), TEXT("DuckTraversalTrace"));

	Mode->StartSinglePlayerRun(0);
	for (int32 Stage = 1; Stage <= DuckCampaign::Length; ++Stage)
	{
		if (OnlyStage && Stage != OnlyStage) continue;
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
			Data->NextTrace = 0.;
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
				const double Walk = Paths->GetWalk(*Field, FVector(XY, Land->SampleGroundZ(XY, -500.f)));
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
					if (bTrace && Foe->IsFlyer() && World->GetTimeSeconds() >= Data->NextTrace)
					{
						Data->NextTrace = World->GetTimeSeconds() + .4;
						const FVector At = Foe->GetActorLocation(), To = Hero()->GetActorLocation();
						FVector Way;
						const bool bWay = Paths->Steer(At, To, (To - At).GetSafeNormal2D(), false, Way);
						// What stands in the way of the body
						FHitResult Stop;
						FCollisionResponseParams Solid(Foe->GetCapsuleComponent()->GetCollisionResponseToChannels());
						Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
						World->SweepSingleByChannel(Stop, At, At + (To - At).GetSafeNormal2D() * 200., FQuat::Identity, Foe->GetCapsuleComponent()->GetCollisionObjectType(),
							Foe->GetCapsuleComponent()->GetCollisionShape(), FCollisionQueryParams(SCENE_QUERY_STAT(DuckWings), false, Foe), Solid);
						UE_LOG(LogTemp, Display, TEXT("WINGS %.1f at %s hero %s ground %.0f speed %s input %s way %d %s sight %d void %d stop %s"), World->GetTimeSeconds() - Data->Started,
							*At.ToCompactString(), *To.ToCompactString(), Mode->GetWorldBuilder()->SampleGroundZ(FVector2D(At), -1000.f), *Foe->GetVelocity().ToCompactString(),
							*Foe->GetLastMovementInputVector().ToCompactString(), bWay, *Way.ToCompactString(),
							!World->LineTraceTestByObjectType(At, To, FCollisionObjectQueryParams(ECC_WorldStatic)), Foe->IsOverVoid(), *GetNameSafe(Stop.GetComponent()));
					}
					if (bTrace && !Foe->IsFlyer() && World->GetTimeSeconds() - Data->Started > 12. && World->GetTimeSeconds() >= Hunter.NextTrace)
					{
						Hunter.NextTrace = World->GetTimeSeconds() + .25;
						const FVector At = Foe->GetActorLocation(), To = Hero()->GetActorLocation();
						FVector Way;
						const bool bWay = Paths->Steer(At, To, (To - At).GetSafeNormal2D(), false, Way);
						UE_LOG(LogTemp, Display, TEXT("FEET %s %.2f at %s speed %.0f input %s way %d %s"), *Foe->EnemyId.ToString(), World->GetTimeSeconds() - Data->Started, *At.ToCompactString(),
							Foe->GetVelocity().Size(), *Foe->GetLastMovementInputVector().ToCompactString(), bWay, *Way.ToCompactString());
					}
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
						Field ? Paths->GetWalk(*Field, At) : -2., bWay, *Way.ToCompactString(), Foe->GetVelocity().Size(),
						*Foe->GetLastMovementInputVector().ToCompactString(), Land->IsReachable(FVector2D(At))));
					// What holds it: everything solid within a step, with the place and turn of each piece
					TArray<FOverlapResult> Near;
					World->OverlapMultiByObjectType(Near, At, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Foe->GetCapsuleComponent()->GetScaledCapsuleRadius() + 700.f));
					for (const FOverlapResult& Hit : Near)
					{
						const auto* Many = Cast<UInstancedStaticMeshComponent>(Hit.GetComponent());
						FTransform Pose = Hit.GetComponent() ? Hit.GetComponent()->GetComponentTransform() : FTransform::Identity;
						if (Many) Many->GetInstanceTransform(Hit.ItemIndex, Pose, true);
						AddInfo(FString::Printf(TEXT("Stage %d: held by %s #%d at %s turned %.0f scale %s"), Stage, *GetNameSafe(Hit.GetComponent()), Hit.ItemIndex, *Pose.GetLocation().ToCompactString(), Pose.Rotator().Yaw, *Pose.GetScale3D().ToCompactString()));
					}
				}
				TestTrue(FString::Printf(TEXT("Stage %d: %s from %s found its way over %.0f (closest %.0f, now %s)"), Stage,
					Foe && Foe->EnemyData ? *Foe->EnemyData->EnemyId.ToString() : TEXT("a lost one"), *Hunter.From.ToCompactString(), Hunter.Walk, Hunter.Closest,
					Foe ? *Foe->GetActorLocation().ToCompactString() : TEXT("gone")), Hunter.bArrived);
			}
			AddInfo(FString::Printf(TEXT("Stage %d: %d hunters done after %.1f s"), Stage, Data->Hunters.Num(), World->GetTimeSeconds() - Data->Started));
			Mode->ThreatDirector->ClearAllNonBossEnemies();
			Data->Seen.Reset();
			Data->Strolls.Reset();
			Mode->ThreatDirector->ResetForNewStage(Stage);
			Data->Started = World->GetTimeSeconds();
			return true;
		}));

		// The director's own patrols, watched as they enter
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			const auto* Land = Mode->GetWorldBuilder();
			double Strolled = 0.;
			for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
			{
				const auto* Brain = Cast<ADuckEnemyAIController>(It->GetController());
				if (It->IsDead() || !Brain || Brain->IsAlert()) continue;
				const FVector At = It->GetActorLocation();
				auto& Way = Data->Strolls.FindOrAdd(*It, TPair<FVector, double>(At, 0.));
				Way.Value += FVector::Dist2D(Way.Key, At);
				Way.Key = At;
				Strolled = FMath::Max(Strolled, Way.Value);
				if (Land->SampleGroundZ(FVector2D(At), -1000.f) < ADuckWorldBuilder::MinLandZ)
				{
					AddError(FString::Printf(TEXT("Stage %d: %s strolled off the land at %s"), Stage, *It->EnemyId.ToString(), *At.ToCompactString()));
					It->Destroy();
				}
			}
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
				const double Walk = Field ? Paths->GetWalk(*Field, At) : -1.;
				TestTrue(FString::Printf(TEXT("Stage %d: %s enters on the hero's side (%.0f on foot)"), Stage, *It->EnemyData->EnemyId.ToString(), Walk),
					Land->IsReachable(It->GetCharacterMovement()->GetActorFeetLocation()) && Walk >= 0. && Walk < 7600.);
			}
			if ((Data->Seen.Num() < 6 || Strolled < 800.) && World->GetTimeSeconds() - Data->Started < 26.) return false;
			AddInfo(FString::Printf(TEXT("Stage %d: strolled %.0f, %d patrol members"), Stage, Strolled, Data->Seen.Num()));
			TestTrue(FString::Printf(TEXT("Stage %d: patrols stroll about (%.0f)"), Stage, Strolled), Strolled > 300.);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckWayOutTest, "Duck.WayOut",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/**
 * Off the roads of every chapter: a hero penned in by walls and one wedged between two slabs are brought back,
 * while those who rest or fight on a ledge are left alone.
 */
bool FDuckWayOutTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	auto* PC = World ? World->GetFirstPlayerController() : nullptr;
	auto* Paths = UDuckPathfinder::Get(World);
	if (GIsEditor || !Mode || !PC || !Paths || !Mode->GetWorldBuilder() || World->GetNetMode() != NM_Standalone)
	{
		AddError(TEXT("Run in a fresh standalone arena game"));
		return false;
	}
	constexpr int32 Grid = FDuckRegion::Grid;
	constexpr float Fast = 3.f;
	enum class ERole : uint8 { Idle, Fighter, Penned, Wedged };
	struct FHero
	{
		TWeakObjectPtr<ADuckPlayerCharacter> Pawn;
		ERole Role = ERole::Idle;
		FVector From, Last, Held;
		double Limit = 0., HeldSince = 0., TurnUntil = 0., Home = -1.;
		float Turn = 0.f;
		int32 Rescues = 0;
		double Lowest = MAX_dbl;
	};
	struct FShared
	{
		TArray<FHero> Heroes;
		TArray<TWeakObjectPtr<AActor>> Walls;
		TArray<int32> Steps;	// to the reachable ground, by the lie of the land
		TArray<int32> Next;
		FRandomStream Random{77};
		double Began = 0.;
	};
	const TSharedRef<FShared> Data = MakeShared<FShared>();
	auto IsHome = [=](const ADuckPlayerCharacter* Pawn)
	{
		const FVector Feet = Pawn->GetActorLocation() - FVector(0., 0., 92.);
		return Paths->IsReachable(Feet) && Paths->IsConnected(Feet);
	};

	Mode->StartSinglePlayerRun(0);
	for (int32 Round = 0; Round < 5; ++Round)
	{
		const int32 Chapter = 1 + Round % 5;
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
		{
			auto* Land = const_cast<ADuckWorldBuilder*>(Mode->GetWorldBuilder());
			Mode->ThreatDirector->SetDirectorPaused(true);
			Mode->ThreatDirector->ClearAllNonBossEnemies();
			Land->GenerateCampaignLayout(Chapter, 5200 + Round, true);
			PC->GetPawn()->SetActorLocation(Land->StageSpawnCenter, false, nullptr, ETeleportType::TeleportPhysics);
		}, .1f));

		// Finish the map load before starting the accelerated movement clock.
		// Otherwise a single slow generation frame can move a runner over 500 cm.
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
		{
			const auto* Land = Mode->GetWorldBuilder();
			const FDuckRegion& Region = *Land->GetRegion();

			// What a player sees: which way the slopes lead down and home
			Data->Steps.Init(MAX_int32, Grid * Grid);
			Data->Next.Init(INDEX_NONE, Grid * Grid);
			TArray<int32> Open;
			for (int32 I = 0; I < Grid * Grid; ++I)
			{
				if (!Region.IsReachable(FDuckRegion::PointXY(I % Grid, I / Grid) + FVector2D(1., 1.))) continue;
				Data->Steps[I] = 0;
				Open.Add(I);
			}
			for (int32 Head = 0; Head < Open.Num(); ++Head)
			{
				const int32 I = Open[Head];
				for (const int32 From : {I - 1, I + 1, I - Grid, I + Grid})
				{
					if (From % Grid < 1 || From / Grid < 1 || From % Grid > Grid - 2 || From / Grid > Grid - 2 || Data->Next[From] != INDEX_NONE || !Data->Steps[From]) continue;
					if (Region.Height[I] - Region.Height[From] > 170.f || Region.Height[From] < FMath::Max(float(Region.Sea), ADuckWorldBuilder::FallRescueZ)) continue;
					Data->Next[From] = I;
					Data->Steps[From] = Data->Steps[I] + 1;
					Open.Add(From);
				}
			}

			auto Put = [&](const FVector& Feet, ERole Role)
			{
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				auto* Pawn = World->SpawnActor<ADuckPlayerCharacter>(PC->GetPawn()->GetClass(), Feet + FVector(0., 0., 100.), FRotator::ZeroRotator, Params);
				Pawn->GetCharacterMovement()->bRunPhysicsWithNoController = true;
				Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
				Pawn->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
				FHero& Hero = Data->Heroes.AddDefaulted_GetRef();
				Hero.Pawn = Pawn;
				Hero.Role = Role;
				Hero.From = Hero.Last = Hero.Held = Pawn->GetActorLocation();
				Hero.HeldSince = World->GetTimeSeconds();
				return Pawn;
			};
			auto Block = [&](const FVector& At, const FRotator& Turn, const FVector& Scale)
			{
				auto* Wall = World->SpawnActor<AStaticMeshActor>(At, Turn);
				Wall->SetMobility(EComponentMobility::Movable);
				Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
				Wall->SetActorScale3D(Scale);
				Wall->GetStaticMeshComponent()->SetCollisionObjectType(ECC_WorldStatic);
				Wall->GetStaticMeshComponent()->SetCollisionResponseToAllChannels(ECR_Block);
				Data->Walls.Add(Wall);
			};
			Data->Heroes.Reset();
			// Level places off the roads that a hero could leave if he wanted to
			int32 Level = 0;
			for (int32 Try = 0; Try < 60000 && Level < 6; ++Try)
			{
				const int32 I = Data->Random.RandRange(0, Grid * Grid - 1);
				const FVector2D XY = FDuckRegion::PointXY(I % Grid, I / Grid);
				const FVector Feet(XY, Region.Height[I]);
				// On a land of rock hardly any level ground is off the ways, so there any place away from the roads will do
				if (XY.Size() > 23000. || (Region.Rock ? !Region.IsReachable(XY) || Region.RoadAt(Feet) < 900. || !Paths->IsConnected(Feet) : Region.IsReachable(XY) || Data->Steps[I] == MAX_int32 || Data->Steps[I] < 2) || Region.Normal[I].Z < .93f || Feet.Z < ADuckWorldBuilder::MinLandZ || !Land->IsClearOfFoliage(Feet, 260.f)) continue;
				// Who fights on a cliff may fall into the sea, and is fetched out of it at once
				bool bCliff = false;
				for (int32 Turn = 0; Turn < 24; ++Turn) bCliff |= Region.Sample(Region.Height, XY + FVector2D(350. * (1 + Turn % 3), 0.).GetRotated(Turn * 45.)) < ADuckWorldBuilder::MinLandZ;
				if (bCliff) continue;
				// Nobody stands in the walls put up around another one
				if (Data->Heroes.ContainsByPredicate([&](const FHero& Other) { return FVector::Dist2D(Other.From, Feet) < 1500.; })) continue;
				const ERole Roles[] = {ERole::Idle, ERole::Fighter, ERole::Penned, ERole::Wedged, ERole::Idle, ERole::Fighter};
				const ERole Role = Roles[Level++];
				if (Role == ERole::Penned) for (int32 Turn = 0; Turn < 4; ++Turn)
				{
					Block(Feet + FRotator(0., Turn * 90., 0.).RotateVector(FVector(210., 0., 150.)), FRotator(0., Turn * 90., 0.), FVector(.6, 5., 9.));
				}
				if (Role == ERole::Wedged) for (const double Side : {-1., 1.})
				{
					Block(Feet + FVector(130. * Side, 0., 330.), FRotator(-22. * Side, 0., 0.), FVector(1., 6., 8.));
				}
				Put(Role == ERole::Wedged ? Feet + FVector(0., 0., 430.) : Feet, Role);
				Data->Heroes.Last().Limit = 14.;
			}
			World->GetWorldSettings()->SetTimeDilation(Fast);
			Data->Began = World->GetTimeSeconds();
		}, .1f));

		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			const double Now = World->GetTimeSeconds(), Age = Now - Data->Began;
			bool bBusy = false;
			for (FHero& Hero : Data->Heroes)
			{
				auto* Pawn = Hero.Pawn.Get();
				if (!Pawn || Hero.Home >= 0.) continue;
				const FVector At = Pawn->GetActorLocation();
				if (FVector::Dist(At, Hero.Last) > 500.) ++Hero.Rescues;
				Hero.Lowest = FMath::Min(Hero.Lowest, At.Z);
				Hero.Last = At;
				if (Hero.Role != ERole::Idle && Hero.Role != ERole::Fighter && IsHome(Pawn) && (!Mode->GetWorldBuilder()->GetRegion()->Rock || FVector::Dist2D(At, Hero.From) > 400.)) { Hero.Home = Age; Pawn->SetActorEnableCollision(false); Pawn->GetCharacterMovement()->DisableMovement(); continue; }
				if (Age > Hero.Limit) continue;
				bBusy = true;
				if (Hero.Role == ERole::Fighter)
				{
					// Back and forth on the spot
					Pawn->AddMovementInput(FVector(FMath::Fmod(Age, 1.2) < .6 ? 1. : -1., 0., 0.));
				}
				else if (Hero.Role == ERole::Penned)
				{
					const int32 X = FMath::Clamp(FMath::RoundToInt32(At.X / FDuckRegion::Pitch) + Grid / 2, 0, Grid - 1), Y = FMath::Clamp(FMath::RoundToInt32(At.Y / FDuckRegion::Pitch) + Grid / 2, 0, Grid - 1);
					int32 Aim = Y * Grid + X;
					for (int32 I = 0; I < 2 && Data->Next[Aim] != INDEX_NONE; ++I) Aim = Data->Next[Aim];
					FVector Way = FVector(FDuckRegion::PointXY(Aim % Grid, Aim / Grid) - FVector2D(At), 0.).GetSafeNormal();
					if (Way.IsNearlyZero() || Data->Steps[Aim] == MAX_int32) Way = -At.GetSafeNormal2D();
					// Whoever gets nowhere tries another way and hops
					if (FVector::Dist2D(At, Hero.Held) > 130.) { Hero.Held = At; Hero.HeldSince = Now; }
					else if (Now - Hero.HeldSince > 1.)
					{
						Hero.HeldSince = Now;
						Hero.Turn = Data->Random.FRandRange(50.f, 310.f);
						Hero.TurnUntil = Now + 1.;
						Pawn->Jump();
					}
					if (Now < Hero.TurnUntil) Way = Way.RotateAngleAxis(Hero.Turn, FVector::UpVector);
					else Pawn->StopJumping();
					Pawn->AddMovementInput(Way);
				}
			}
			if (bBusy) return false;

			World->GetWorldSettings()->SetTimeDilation(1.f);
			for (FHero& Hero : Data->Heroes)
			{
				auto* Pawn = Hero.Pawn.Get();
				if (!Pawn) { AddError(TEXT("A hero is gone")); continue; }
				const FString Who = FString::Printf(TEXT("Chapter %d round %d, dropped at %s, down to %.0f, now at %s"), Chapter, Round, *Hero.From.ToCompactString(), Hero.Lowest, *Pawn->GetActorLocation().ToCompactString());
				switch (Hero.Role)
				{
				case ERole::Idle:
				case ERole::Fighter:
					TestEqual(Who + TEXT(": left alone"), Hero.Rescues, 0);
					TestEqual(Who + TEXT(": no rescue even over short distances"), Pawn->GetRescueCountForTesting(), 0);
					break;
				case ERole::Penned:
				case ERole::Wedged:
					AddInfo(Who + FString::Printf(TEXT(": %s, freed after %.2f s"), Hero.Role == ERole::Wedged ? TEXT("wedged") : TEXT("penned in"), Hero.Home));
					TestTrue(Who + FString::Printf(TEXT(": %s, freed after %.1f s"), Hero.Role == ERole::Wedged ? TEXT("wedged") : TEXT("penned in"), Hero.Home), Hero.Home >= 0. && Hero.Home < (Hero.Role == ERole::Wedged ? 5. : 11.));
					break;
				}
				Pawn->Destroy();
			}
			for (auto& Wall : Data->Walls) if (Wall.IsValid()) Wall->Destroy();
			Data->Walls.Reset();
			TestTrue(TEXT("Places off the roads"), Data->Heroes.Num() >= 4);
			return true;
		}));
	}
	return true;
}
#endif
