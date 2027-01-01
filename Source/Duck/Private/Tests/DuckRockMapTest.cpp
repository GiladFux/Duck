#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckRock.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"
#include "World/DuckLootChest.h"
#include "World/DuckRiskShrine.h"
#include "World/DuckShop.h"

/**
 * The made-up lands of rock every run is played on (Docs/MAPS.md). First the land alone, over many seeds. Then whole maps in the
 * game: roads a body fits through, rewards on every level that can be walked to, pads that land, enemies that find up and down.
 * -DuckChapter=N one stage, -DuckSeed=N one map, -DuckMaps=N maps a stage, -DuckLand no game, -DuckShots pictures as well.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckRockMapTest, "Duck.RockMap",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckRockMapTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	auto* PC = World ? World->GetFirstPlayerController() : nullptr;
	auto* Paths = UDuckPathfinder::Get(World);
	FString Run;
	FGuid Id;
	if (GIsEditor || !Mode || !PC || !Paths || World->GetNetMode() != NM_Standalone ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);
	const TCHAR* Line = FCommandLine::Get();
	int32 Only = 0, OneSeed = 0, Maps = 2;
	FParse::Value(Line, TEXT("DuckChapter="), Only);
	FParse::Value(Line, TEXT("DuckMaps="), Maps);
	if (FParse::Value(Line, TEXT("DuckSeed="), OneSeed)) Maps = 1;
	const bool bShots = FParse::Param(Line, TEXT("DuckShots")), bLand = FParse::Param(Line, TEXT("DuckLand"));
	auto SeedOf = [OneSeed](int32 N) { return OneSeed ? OneSeed : 5000 + 7919 * N; };

	// --- The land alone ---
	for (int32 Chapter = 1; Chapter <= 5 && !bShots; ++Chapter)
	{
		if (Only && Chapter != Only) continue;
		const int32 Num = OneSeed ? 1 : bLand ? 60 : 8;
		TSet<uint32> Shapes;
		int32 Thrown = 0, Halls = 0;
		double Took = 0., Slowest = 0., Climb = 0., Roofed = 0.;
		for (int32 N = 0; N < Num; ++N)
		{
			const FString Name = FString::Printf(TEXT("Stage %d seed %d: "), Chapter, SeedOf(N));
			FDuckRegion Land;
			const double Began = FPlatformTime::Seconds();
			Land.BuildRock(Chapter, SeedOf(N));
			const double Seconds = FPlatformTime::Seconds() - Began;
			Took += Seconds;
			Slowest = FMath::Max(Slowest, Seconds);
			Thrown += Land.Draws;
			const FDuckRock& Rock = *Land.Rock;
			TestTrue(Name + TEXT("nothing wrong with it: ") + Rock.Trouble, Rock.Trouble.IsEmpty());
			Shapes.Add(FCrc::MemCrc32(Land.Height.GetData(), Land.Height.Num() * sizeof(float)));
			if (N < 2)
			{
				FDuckRegion Again;
				Again.BuildRock(Chapter, SeedOf(N));
				TestTrue(Name + TEXT("same land twice"), Again.Height == Land.Height && Again.Hubs == Land.Hubs && Again.Rock->Points == Rock.Points && Again.Rock->Faces == Rock.Faces && Again.Pads.Num() == Land.Pads.Num());
				// Compare this one between machines
				AddInfo(Name + FString::Printf(TEXT("skin CRC %08x"), FCrc::MemCrc32(Rock.Points.GetData(), Rock.Points.Num() * sizeof(FVector3f))));
			}
			TestTrue(Name + FString::Printf(TEXT("clearings %d"), Land.Hubs.Num()), Land.Hubs.Num() >= 6);
			TestTrue(Name + FString::Printf(TEXT("high places %d"), Land.Perches.Num()), Land.Perches.Num() >= 8);
			TestTrue(Name + FString::Printf(TEXT("pads %d"), Land.Pads.Num()), Land.Pads.Num() >= 3);
			TestTrue(Name + FString::Printf(TEXT("great caves %d"), Rock.Halls.Num()), Rock.Halls.Num() >= 3);
			TestTrue(Name + TEXT("the rift is far"), FVector::Dist2D(Land.Hubs[0], Land.Hubs.Last()) >= 13000. * Land.Breadth);
			TestEqual(Name + TEXT("links join all clearings"), Land.Links.Num(), Land.Hubs.Num() - 1);
			double Low = MAX_dbl, High = -MAX_dbl;
			FBox2D Size(ForceInit);
			int32 Reached = 0, Under = 0, Lost = 0;
			for (int32 Cell = 0; Cell + 1 < Rock.First.Num(); ++Cell)
			{
				for (int32 F = Rock.First[Cell]; F < Rock.First[Cell + 1]; ++F)
				{
					const FDuckRock::FFloor& Floor = Rock.Floors[F];
					Lost += Floor.bOpen && !Floor.bReach;
					if (!Floor.bReach) continue;
					++Reached;
					Under += Floor.Room < 90.f;
					Low = FMath::Min(Low, double(Floor.Z));
					High = FMath::Max(High, double(Floor.Z));
					Size += FDuckRock::CellXY(Cell % FDuckRock::Cells, Cell / FDuckRock::Cells);
				}
			}
			for (const FVector& Hub : Land.Hubs) TestTrue(Name + TEXT("clearing in reach ") + Hub.ToCompactString(), Land.IsReachable(Hub) && !Land.IsRoofed(Hub));
			for (const FDuckRegion::FPerch& Perch : Land.Perches) TestTrue(Name + TEXT("high place in reach ") + Perch.At.ToCompactString(), Land.IsReachable(Perch.At));
			TestTrue(Name + FString::Printf(TEXT("ground out of reach %d of %d"), Lost, Reached), Lost <= Reached / 8);
			TestTrue(Name + FString::Printf(TEXT("not larger than the old maps (%.0f by %.0f)"), Size.GetSize().X, Size.GetSize().Y), Size.GetSize().GetMax() <= 465.);
			TestTrue(Name + FString::Printf(TEXT("it climbs (%.0f to %.0f)"), Low, High), High - Low >= 38.);
			TestTrue(Name + FString::Printf(TEXT("under a roof %.2f"), double(Under) / Reached), Under >= .08 * Reached);
			Climb += High - Low;
			Roofed += double(Under) / Reached;
			Halls += Rock.Halls.Num();
		}
		TestEqual(FString::Printf(TEXT("Stage %d: another land for every seed"), Chapter), Shapes.Num(), Num);
		AddInfo(FString::Printf(TEXT("ROCK stage %d: %.0f ms a land, at most %.0f, %d drawn again for %d, %.0f m from the lowest floor to the highest, %.0f%% under a roof, %.1f great caves"), Chapter, 1000. * Took / Num, 1000. * Slowest,
			Thrown, Num, Climb / Num, 100. * Roofed / Num, double(Halls) / Num));
	}
	if (bLand) return true;

	// --- Whole maps ---
	struct FHunter { TWeakObjectPtr<ADuckEnemyCharacter> Foe; double Walk = 0., Closest = MAX_dbl; bool bArrived = false; FVector Last = FVector::ZeroVector, Before = FVector::ZeroVector, Speed = FVector::ZeroVector; };
	struct FView { FString Name; FVector From, To; double Fov = 85.; };
	struct FShared { TArray<FDuckJumpPad> Pads; TArray<FHunter> Hunters; TArray<FView> Views; FVector Goal; double Started = 0.; bool bUp = false; int32 Hitches = 0; };
	const TSharedRef<FShared> Data = MakeShared<FShared>();
	auto Hero = [PC]() { return CastChecked<ADuckPlayerCharacter>(PC->GetPawn()); };
	auto PutHero = [=](const FVector& Feet)
	{
		Hero()->GetCharacterMovement()->StopMovementImmediately();
		Hero()->SetActorLocation(Feet + FVector(0., 0., 97.), false, nullptr, ETeleportType::TeleportPhysics);
	};
	auto Haste = [World](float Times) { World->GetWorldSettings()->SetTimeDilation(Times); };
	Mode->StartSinglePlayerRun(0);
	ACameraActor* Camera = bShots ? World->SpawnActor<ACameraActor>() : nullptr;
	if (Camera)
	{
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
	}
	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		if (Only && Chapter != Only) continue;
		for (int32 N = 0; N < Maps; ++N)
		{
			const int32 Seed = SeedOf(N);
			const FString Tag = FString::Printf(TEXT("%d-%d"), Chapter, Seed);
			ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
			{
				Haste(1.f);
				IConsoleVariable* Fixed = IConsoleManager::Get().FindConsoleVariable(TEXT("Duck.LayoutSeed"));
				if (Fixed) Fixed->Set(Seed);
				const double Began = FPlatformTime::Seconds();
				Mode->StartStage(Chapter);
				const double Took = FPlatformTime::Seconds() - Began;
				if (Fixed) Fixed->Set(0);
				Mode->ThreatDirector->SetDirectorPaused(true);
				Mode->ThreatDirector->ClearAllNonBossEnemies();
				Hero()->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
				const auto* Land = Mode->GetWorldBuilder();
				const FDuckRegion* Region = Land->GetRegion();
				if (!TestTrue(Tag + TEXT(" is a land of rock"), Region && Region->Rock)) return;
				const FDuckRock& Rock = *Region->Rock;

				// Every stop, on whichever level
				int32 Chests = 0, High = 0, Caves = 0, Shrines = 0, Cut = 0, Shops = 0;
				auto Check = [&](const AActor* Stop, const TCHAR* What)
				{
					const FVector At = Stop->GetActorLocation();
					if (Stop->IsHidden() || Land->IsNearBossArena(At)) return false;
					if (!Paths->IsConnected(At + FVector(0., 0., 20.))) { ++Cut; AddInfo(FString::Printf(TEXT("%s %s at %s cannot be walked to"), *Tag, What, *At.ToCompactString())); }
					return true;
				};
				for (TActorIterator<ADuckLootChest> It(World); It; ++It)
				{
					if (!Check(*It, TEXT("chest"))) continue;
					++Chests;
					High += Region->Perches.ContainsByPredicate([&](const FDuckRegion::FPerch& Perch) { return FVector::Dist(Perch.At, It->GetActorLocation()) < 250.; });
					Caves += Region->IsRoofed(It->GetActorLocation());
				}
				for (TActorIterator<ADuckRiskShrine> It(World); It; ++It) Shrines += Check(*It, TEXT("shrine"));
				for (TActorIterator<ADuckShop> It(World); It; ++It) Shops += !Land->IsNearBossArena(It->GetActorLocation());
				const auto& Rules = DuckBalance::RewardRules();
				TestEqual(Tag + TEXT(" stops out of reach"), Cut, 0);
				TestTrue(Tag + FString::Printf(TEXT(" chests %d"), Chests), Chests >= Rules.MinChests && Chests <= Rules.MaxChests + 1);
				TestTrue(Tag + FString::Printf(TEXT(" shrines %d"), Shrines), Shrines >= Rules.MinShrines && Shrines <= Rules.MaxShrines);
				TestEqual(Tag + TEXT(" shops"), Shops, Rules.ShopsPerStage);
				TestTrue(Tag + FString::Printf(TEXT(" chests in caves %d"), Caves), Caves >= 2);
				TestTrue(Tag + TEXT(" the rift can be walked to"), Paths->IsConnected(Region->Hubs.Last()));

				int32 Lone = 0, Grown = 0, Rough = 0;
				for (const FDuckRegion::FPerch& Perch : Region->Perches)
				{
					if (!Paths->IsConnected(Perch.At))
					{
						++Lone;
						// From there back to where everybody can go, and what is in the way
						TArray<FIntPoint> Open;
						TSet<int32> Seen;
						TMap<FString, int32> Walls;
						const int32 Cell = FDuckRock::CellAt(FVector2D(Perch.At) / 100.), Under = Rock.FloorAt(FVector2D(Perch.At) / 100., Perch.At.Z / 100., 3.);
						if (Under != INDEX_NONE) { Open.Add(FIntPoint(Cell, Under)); Seen.Add(Under); }
						for (int32 I = 0; I < Open.Num() && I < 600; ++I)
						{
							const FVector Here(FDuckRock::CellXY(Open[I].X % FDuckRock::Cells, Open[I].X / FDuckRock::Cells) * 100., Rock.Floors[Open[I].Y].Z * 100.);
							if (Paths->IsConnected(Here)) break;
							TArray<FOverlapResult> Hits;
							if (World->OverlapMultiByObjectType(Hits, Here + FVector(0., 0., 130.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(45.f))) ++Walls.FindOrAdd(GetNameSafe(Hits[0].GetComponent()));
							Rock.Beside(Open[I].X, Open[I].Y, [&](int32 Next, int32 F) { if (Rock.Floors[F].bReach && !Seen.Contains(F)) { Seen.Add(F); Open.Add(FIntPoint(Next, F)); } });
						}
						FString Text;
						for (const auto& [What, Count] : Walls) Text += FString::Printf(TEXT(" %s %d"), *What, Count);
						AddInfo(FString::Printf(TEXT("%s: cannot walk to %s, %d squares around, shut off by%s"), *Tag, *Perch.At.ToCompactString(), Open.Num(), *Text));
					}
					Grown += !Land->IsClearOfFoliage(Perch.At, 140.f);
					Rough += !Land->IsSafeStandingSpot(Perch.At);
				}
				TestEqual(Tag + TEXT(" high places out of reach"), Lone, 0);

				// Nothing stands in a flight
				int32 Struck = 0;
				for (const FDuckJumpPad& Pad : Region->Pads)
				{
					const double Seconds = Pad.GetSeconds();
					for (int32 I = 3; I < 48; ++I)
					{
						FHitResult Hit;
						const FVector Lift(0., 0., 105.);
						if (!World->SweepSingleByObjectType(Hit, Pad.Along(Seconds * (I - 1) / 50.) + Lift, Pad.Along(Seconds * I / 50.) + Lift, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(40.f, 95.f), FCollisionQueryParams(SCENE_QUERY_STAT(DuckRockFlight), false))) continue;
						++Struck;
						AddInfo(FString::Printf(TEXT("%s: the flight from %s to %s strikes %s at %s, %d %% of the way"), *Tag, *Pad.From.ToCompactString(), *Pad.To.ToCompactString(), *GetNameSafe(Hit.GetComponent()), *Hit.ImpactPoint.ToCompactString(), 2 * I));
						break;
					}
				}
				TestEqual(Tag + TEXT(" flights that strike something"), Struck, 0);

				// A body fits along every road, and stands where the samples say
				FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckRockMap), false);
				int32 Points = 0, Blocked = 0, Off = 0;
				for (const FDuckRock::FWay& Way : Rock.Ways)
				{
					for (const FVector& Metres : Way.Line)
					{
						float Z;
						FVector Normal;
						if (!Region->SampleNear(Metres * 100. + FVector(0., 0., 40.), Z, Normal)) { ++Off; continue; }
						++Points;
						const FVector At(FVector2D(Metres * 100.), Z);
						TArray<FOverlapResult> Hits;
						World->OverlapMultiByObjectType(Hits, At + FVector(0., 0., 135.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(40.f, 95.f), Query);
						if (const FOverlapResult* Hit = Hits.FindByPredicate([=](const FOverlapResult& Each) { return Each.GetActor() == Land; }))
						{
							if (++Blocked <= 4) AddInfo(FString::Printf(TEXT("%s: road blocked at %s by %s"), *Tag, *At.ToCompactString(), *GetNameSafe(Hit->GetComponent())));
						}
						FHitResult Floor;
						if (!World->LineTraceSingleByObjectType(Floor, At + FVector(0., 0., 150.), At - FVector(0., 0., 150.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) || FMath::Abs(Floor.ImpactPoint.Z - Z) > 5.)
						{
							if (++Off <= 4) AddInfo(FString::Printf(TEXT("%s: the ground is not at %s but at %.0f (%s)"), *Tag, *At.ToCompactString(), Floor.ImpactPoint.Z, *GetNameSafe(Floor.GetComponent())));
						}
					}
				}
				TestTrue(Tag + FString::Printf(TEXT(" roads blocked at %d of %d"), Blocked, Points), Blocked <= Points / 200);
				TestTrue(Tag + FString::Printf(TEXT(" ground elsewhere at %d of %d"), Off, Points), Off <= Points / 200);

				const double Flood = FPlatformTime::Seconds();
				Paths->FindField(Region->Hubs[Region->Hubs.Num() / 2]);
				const double Flooded = FPlatformTime::Seconds() - Flood;
				int32 Solid = 0;
				TInlineComponentArray<UInstancedStaticMeshComponent*> Parts(Land);
				for (const auto* Part : Parts) Solid += Part->GetInstanceCount();
				AddInfo(FString::Printf(TEXT("ROCK map %s: chests %d (high %d, in caves %d), shrines %d, high places %d (overgrown %d, at an edge %d), pads %d, stage ready in %.0f ms, field %.1f ms, things %d, triangles %dk"), *Tag, Chests, High, Caves, Shrines,
					Region->Perches.Num(), Grown, Rough, Region->Pads.Num(), 1000. * Took, 1000. * Flooded, Solid, Rock.Faces.Num() / 3000));

				Data->Pads.Reset();
				const int32 Num = Region->Pads.Num();
				for (int32 I = 0; I < FMath::Min(Num, 3); ++I) Data->Pads.Add(Region->Pads[I * (Num - 1) / FMath::Max(1, FMath::Min(Num, 3) - 1)]);

				// Where to look from
				Data->Views.Reset();
				const FVector Up = FVector::UpVector;
				FBox Box(ForceInit);
				for (const FVector& Hub : Region->Hubs) Box += Hub;
				const FVector Middle = Box.GetCenter();
				for (int32 I = 0; I < 2; ++I)
				{
					const FVector Way = FVector(1., 0., 0.).RotateAngleAxis(40. + 180. * I, Up);
					Data->Views.Add({FString::Printf(TEXT("above%d"), I + 1), FVector(FVector2D(Middle), 0.) - Way * 25500. + Up * 21000., FVector(FVector2D(Middle), 1500.) - Way * 1500., 70.});
				}
				auto Eye = [&](const TCHAR* Name, const FVector& Feet, const FVector& To, double Back, double Fov = 90.)
				{
					const FVector2D Way = FVector2D(To - Feet).GetSafeNormal();
					const FVector From = Feet + Up * 330. - FVector(Way * Back, 0.);
					Data->Views.Add({Name, From, To, Fov});
				};
				Eye(TEXT("start"), Region->Hubs[0], Region->Hubs[0] + FVector(Region->Leads[0], 0.) * 3000. + Up * 500., 0.);
				// The view from the highest place, towards the middle
				const FDuckRegion::FPerch* Top = &Region->Perches[0];
				for (const auto& Perch : Region->Perches) if (Perch.At.Z > Top->At.Z) Top = &Perch;
				{
					// From its rim, the way that shows the most of the land
					FVector From = Top->At + Up * 600., To = Middle;
					double Most = 0.;
					for (int32 Turn = 0; Turn < 36; ++Turn)
					{
						const FVector Way = FVector(1., 0., 0.).RotateAngleAxis(10. * Turn, Up);
						FVector Rim = Top->At + Up * 330.;
						while (FVector::Dist2D(Rim, Top->At) < 4000. && Region->IsReachable(Rim + Way * 200. - Up * 330.)) Rim += Way * 200.;
						double Seen = 0.;
						for (double D = 1000.; D < 26000.; D += 500.)
						{
							if (Rock.Solid((Rim + (Way - Up * .12) * D) * .01) < 1.) break;
							Seen += Region->Sample(Region->Height, FVector2D(Rim + Way * D)) > Region->Sea + 200.;
						}
						if (FVector::Dist2D(Rim, FVector(FVector2D(Rock.Tree * 100.), 0.)) < 2500. || Rock.Solid(Rim * .01) < 1.8) continue;
						if (Seen > Most) { Most = Seen; From = Rim; To = Rim + (Way - Up * .22) * 5000.; }
					}
					Data->Views.Add({TEXT("summit"), From, To, 95.});
				}
				for (int32 I = 0; I < FMath::Min(3, Rock.Halls.Num()); ++I)
				{
					// The longest look through the hall
					const auto& Hall = Rock.Halls[I * (Rock.Halls.Num() - 1) / FMath::Max(1, FMath::Min(3, Rock.Halls.Num()) - 1)];
					FVector From = Hall.At * 100., To = From;
					double Far = 0.;
					for (int32 Turn = 0; Turn < 24; ++Turn)
					{
						const FVector Way = FVector(1., 0., 0.).RotateAngleAxis(15. * Turn, Up);
						const FVector Base = Hall.At * 100. + Up * 420. + (I ? FVector::ZeroVector : Way.RotateAngleAxis(90., Up) * .55 * Hall.Radius * 100.);
						auto Clear = [&](double Sign) { double D = 0.; while (D < Hall.Radius * 130. && Rock.Solid((Base + Way * Sign * (D + 100.)) * .01) > 1.2) D += 100.; return D; };
						const double A = Clear(1.), B = Clear(-1.);
						if (Rock.Trunk > 0. && FMath::PointDistToSegment(FVector(FVector2D(Rock.Tree * 100.), 0.), FVector(FVector2D(Base - Way * B), 0.), FVector(FVector2D(Base + Way * A), 0.)) < 900.) continue;
						if (A + B > Far) { Far = A + B; From = Base - Way * B; To = Base + Way * A; }
					}
					Data->Views.Add({FString::Printf(TEXT("hall%d"), I + 1), From, To + Up * Hall.Height * 12., 95.});
				}
				// Where roads go underground
				int32 Mouths = 0;
				for (int32 W = 0; W < Rock.Ways.Num() && Mouths < 2; ++W)
				{
					const auto& Way = Rock.Ways[W].Line;
					for (int32 I = 14; I + 6 < Way.Num(); ++I)
					{
						if (Region->IsRoofed(Way[I - 1] * 100.) || !Region->IsRoofed(Way[I] * 100.) || !Region->IsRoofed(Way[I + 5] * 100.) || Region->IsRoofed(Way[I - 12] * 100.)) continue;
						Eye(Mouths ? TEXT("mouth2") : TEXT("mouth1"), Way[I - 12] * 100., Way[I] * 100. + Up * 350., 0.);
						++Mouths;
						break;
					}
				}
				// The biggest things on the map, from thirty metres away
				int32 Big = 0;
				for (const auto* Part : Parts)
				{
					if (!Part->GetStaticMesh() || !Part->GetName().Contains(TEXT("_Giant")) || Part->GetName().EndsWith(TEXT("_Giant"))) continue;
					for (int32 I = 0; I < Part->GetInstanceCount(); ++I)
					{
						FTransform Where;
						Part->GetInstanceTransform(I, Where, true);
						const double Tall = Part->GetStaticMesh()->GetBoundingBox().GetSize().Z * Where.GetScale3D().Z;
						AddInfo(FString::Printf(TEXT("%s: %s, %.0f m tall, at %s"), *Tag, *Part->GetName(), Tall / 100., *Where.GetLocation().ToCompactString()));
						if (Big++ > 1) continue;
						for (int32 Turn = 0; Turn < 12; ++Turn)
						{
							const FVector2D Aside(Where.GetLocation() + FVector(2200. + .8 * Tall, 0., 0.).RotateAngleAxis(30. * Turn, Up));
							const double Z = Region->Sample(Region->Height, Aside);
							if (FMath::Abs(Z - Where.GetLocation().Z) > 1500. || !Region->IsReachable(FVector(Aside, Z))) continue;
							bool bSeen = true;
							for (double Share = 0.; Share < .8; Share += .05) bSeen &= Rock.Solid(FMath::Lerp(FVector(Aside, Z + 330.), Where.GetLocation() + Up * .6 * Tall, Share) * .01) > 1.;
							if (!bSeen) continue;
							Data->Views.Add({FString::Printf(TEXT("giant%d"), Big), FVector(Aside, Z + 330.), Where.GetLocation() + Up * .4 * Tall, 90.});
							break;
						}
					}
				}
				for (int32 I = 0; I < 3; ++I)
				{
					const int32 H = 1 + I * (Region->Hubs.Num() - 2) / 3;
					Eye(*FString::Printf(TEXT("walk%d"), I + 1), Region->Hubs[H], Region->Hubs[(H + 3) % Region->Hubs.Num()] + Up * 300., 0.);
				}
			}, .3f));
			if (bShots)
			{
				for (int32 I = 0; I < 16; ++I)
				{
					ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
					{
						if (!Data->Views.IsValidIndex(I)) return true;
						const FView& View = Data->Views[I];
						PutHero(Mode->GetWorldBuilder()->GetRegion()->Hubs[0] - FVector(0., 0., I < 2 ? 0. : 0.));
						Camera->SetActorLocationAndRotation(View.From, (View.To - View.From).Rotation());
						Camera->GetCameraComponent()->SetFieldOfView(View.Fov);
						PC->SetViewTarget(Camera);
						Data->Started = FPlatformTime::Seconds();
						return true;
					}));
					ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]() { return !Data->Views.IsValidIndex(I) || FPlatformTime::Seconds() - Data->Started > (I ? 2.2 : 5.); }));
					ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
					{
						if (Data->Views.IsValidIndex(I)) FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("%s-%02d-%s.png"), *Tag, I, *Data->Views[I].Name), false, false);
						Data->Started = FPlatformTime::Seconds();
						return true;
					}));
					ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]() { return !Data->Views.IsValidIndex(I) || FPlatformTime::Seconds() - Data->Started > .5; }));
				}
				continue;
			}

			// --- Pads land where they should ---
			for (int32 I = 0; I < 3; ++I)
			{
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
				{
					Data->Started = World->GetTimeSeconds();
					Data->bUp = false;
					Data->Hitches = 0;
					Haste(3.f);
					if (Data->Pads.IsValidIndex(I)) PutHero(Data->Pads[I].From);
					return true;
				}));
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
				{
					if (!Data->Pads.IsValidIndex(I)) return true;
					const FDuckJumpPad& Pad = Data->Pads[I];
					if (World->GetDeltaSeconds() > .4 && Data->Hitches < 3)
					{
						// Seen for the first time a place may take that long to draw
						++Data->Hitches;
						Data->Started = World->GetTimeSeconds();
						Data->bUp = false;
						PutHero(Pad.From);
						return false;
					}
					const double Past = World->GetTimeSeconds() - Data->Started;
					const FVector Feet = Hero()->GetCharacterMovement()->GetActorFeetLocation();
					Data->bUp |= Feet.Z > Pad.From.Z + 250.;
					if (Past < 9. && !(Data->bUp && Hero()->GetCharacterMovement()->IsMovingOnGround())) return false;
					TestTrue(FString::Printf(TEXT("%s pad %d from %s to %s lands there (%.0f beside, %.0f above, %.1f s, on %s of %s)"), *Tag, I, *Pad.From.ToCompactString(), *Pad.To.ToCompactString(),
						FVector::Dist2D(Feet, Pad.To), Feet.Z - Pad.To.Z, Past, *GetNameSafe(Hero()->GetCharacterMovement()->CurrentFloor.HitResult.GetComponent()), *GetNameSafe(Hero()->GetCharacterMovement()->CurrentFloor.HitResult.GetActor())), Data->bUp && FVector::Dist2D(Feet, Pad.To) < 170. && FMath::Abs(Feet.Z - Pad.To.Z) < 70.);
					return true;
				}));
			}

			// --- Nobody is safe, neither on a height nor in a cave ---
			for (const bool bCave : {false, true})
			{
				const FString Where = Tag + (bCave ? TEXT(" in a cave") : TEXT(" up high"));
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
				{
					const auto* Land = Mode->GetWorldBuilder();
					const FDuckRegion* Region = Land->GetRegion();
					Data->Hunters.Reset();
					TArray<FVector> Goals;
					for (const auto& Perch : Region->Perches) if (Region->IsRoofed(Perch.At) == bCave) Goals.Add(Perch.At);
					if (bCave && Goals.IsEmpty()) for (const auto& Hall : Region->Rock->Halls) if (Region->IsRoofed(Hall.At * 100. + FVector(0., 0., 60.)) && Region->IsReachable(Hall.At * 100.)) Goals.Add(Hall.At * 100.);
					if (!TestTrue(Where + TEXT(": there is somewhere to be"), Goals.Num() > 0)) return true;
					Goals.Sort([](const FVector& A, const FVector& B) { return A.Z > B.Z; });
					Data->Goal = Goals[bCave ? Goals.Num() / 2 : 0];
					Paths->FindStandingSpot(FVector2D(Data->Goal) + FVector2D(150., 0.), 900., Data->Goal, 0., &Data->Goal.Z);
					PutHero(Data->Goal);
					const auto* Field = Paths->FindField(Data->Goal);
					if (!TestNotNull(Where + TEXT(": ways there"), Field)) return true;
					FRandomStream Random(300 + Chapter);
					const TCHAR* Kinds[] = {TEXT("EmberJackal"), TEXT("RiftSwarmer"), TEXT("ObsidianCharger"), TEXT("StoneSentinel")};
					for (int32 Try = 0; Try < 9000 && Data->Hunters.Num() < UE_ARRAY_COUNT(Kinds); ++Try)
					{
						FVector Ground;
						if (!Region->PickFloor(Random, Ground) || FVector::Dist2D(Ground, Data->Goal) > 7000. || !Land->IsSafeStandingSpot(Ground) || !Land->IsClearOfFoliage(Ground, 160.f)) continue;
						const double Walk = Paths->GetWalk(*Field, Ground);
						if (Walk < 2500. || Walk > 8000. || Data->Hunters.ContainsByPredicate([&](const FHunter& Other) { return FVector::Dist2D(Other.Foe->GetActorLocation(), Ground) < 700.; })) continue;
						UDuckEnemyData* Kind = nullptr;
						for (UDuckEnemyData* Each : UDuckContentRegistry::Get(World)->GetAllEnemies()) if (Each && Each->EnemyId == Kinds[Data->Hunters.Num()]) Kind = Each;
						if (!TestNotNull(TEXT("Enemy kind"), Kind)) return true;
						FActorSpawnParameters Params;
						Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
						auto* Foe = World->SpawnActor<ADuckEnemyCharacter>(Ground + FVector(0., 0., 130.), FRotator::ZeroRotator, Params);
						Foe->InitializeEnemy(Kind, 1.f, EDuckEliteAffix::None, Chapter);
						FHunter& Hunter = Data->Hunters.AddDefaulted_GetRef();
						Hunter.Foe = Foe;
						Hunter.Walk = Walk;
					}
					TestTrue(Where + FString::Printf(TEXT(": hunters (%d)"), Data->Hunters.Num()), Data->Hunters.Num() >= 3);
					Data->Started = World->GetTimeSeconds();
					return true;
				}));
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
				{
					const FVector Here = Hero()->GetActorLocation();
					if (FVector::Dist(Here, Data->Goal) > 600.) PutHero(Data->Goal);
					bool bAll = true;
					for (FHunter& Hunter : Data->Hunters)
					{
						if (const auto* Foe = Hunter.Foe.Get(); Foe && !Hunter.bArrived)
						{
							Hunter.Closest = FMath::Min(Hunter.Closest, FVector::Dist(Foe->GetActorLocation(), Here));
							if (Foe->GetCharacterMovement()->IsMovingOnGround()) { Hunter.Before = Hunter.Last; Hunter.Last = Foe->GetActorLocation(); }
							Hunter.Speed = Foe->GetVelocity();
							Hunter.bArrived = Hunter.Closest < FMath::Max(700., double(Foe->GetAttackReach())) && FMath::Abs(Foe->GetActorLocation().Z - Here.Z) < 350.;
						}
						bAll &= Hunter.bArrived;
					}
					if (!bAll && World->GetTimeSeconds() - Data->Started < 45.) return false;
					int32 Up = 0;
					for (const FHunter& Hunter : Data->Hunters)
					{
						const auto* Foe = Hunter.Foe.Get();
						Up += Hunter.bArrived;
						if (!Hunter.bArrived && !Foe) AddInfo(FString::Printf(TEXT("%s: one with %.0f to walk is gone, last on its feet at %s after %s, then at %s a second"), *Where, Hunter.Walk, *Hunter.Last.ToCompactString(), *Hunter.Before.ToCompactString(), *Hunter.Speed.ToCompactString()));
						if (!Hunter.bArrived && Foe)
						{
							// What it leans against, and what is around it
							TArray<FOverlapResult> Hits;
							World->OverlapMultiByObjectType(Hits, Foe->GetActorLocation(), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(220.f));
							FString Around;
							for (const FOverlapResult& Hit : Hits) Around += TEXT(" ") + GetNameSafe(Hit.GetComponent());
							AddInfo(FString::Printf(TEXT("%s: %s has beside it:%s"), *Where, *Foe->EnemyData->EnemyId.ToString(), *Around));
						}
						if (!Hunter.bArrived && Foe) AddInfo(FString::Printf(TEXT("%s: %s is still at %s, %.0f walk to %s, closest %.0f, speed %.0f"), *Where, *Foe->EnemyData->EnemyId.ToString(), *Foe->GetActorLocation().ToCompactString(),
							Hunter.Walk, *Here.ToCompactString(), Hunter.Closest, Foe->GetVelocity().Size()));
					}
					// One may be held up by the others
					TestTrue(Where + FString::Printf(TEXT(": %d of %d hunters arrive (%.1f s)"), Up, Data->Hunters.Num(), World->GetTimeSeconds() - Data->Started), Up >= Data->Hunters.Num() - 1);
					Mode->ThreatDirector->ClearAllNonBossEnemies();
					return true;
				}));
			}
		}
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]() { Haste(1.f); return true; }));
	return true;
}
#endif
