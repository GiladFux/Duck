#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

namespace DuckTerrainQA
{
	uint64 FrameCount = 0;
	double FrameStart = 0.;

	int32 SeedFor(int32 Variant, int32 Skip)
	{
		for (int32 Seed = 1000 + Skip * 317;; ++Seed) if (FDuckRegion::VariantOf(Seed) == Variant) return Seed;
	}

	/** Shaded relief of the whole map with roads, reach, caves, spawn and rift, for a quick look */
	void DrawPlan(const FDuckRegion& Land, const FString& Path)
	{
		constexpr int32 Grid = FDuckRegion::Grid;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Grid * Grid);
		for (int32 I = 0; I < Pixels.Num(); ++I)
		{
			const FVector2D XY = FDuckRegion::PointXY(I % Grid, I / Grid);
			const float Z = Land.Height[I];
			const float Light = FMath::Clamp(.35f + .75f * (Land.Normal[I] | FVector3f(-.55f, -.45f, .7f)), .08f, 1.2f);
			FLinearColor C = FMath::Lerp(FLinearColor(.16f, .20f, .12f), FLinearColor(.85f, .82f, .78f), FMath::Clamp(Z / 8000.f, 0.f, 1.f));
			if (Land.IsReachable(XY)) C = FMath::Lerp(C, FLinearColor(.2f, .75f, .25f), .35f);
			if (Land.Lane[I] > 0.f && Land.Margin[I] > 0.f) C = FLinearColor(.75f, .55f, .3f);
			if (Z < Land.Sea) C = FLinearColor(.03f, .1f, .25f);
			else C *= Light;
			for (const FDuckRegion::FCave& Cave : Land.Caves)
			{
				FVector2D Way;
				const FVector2D A = Land.AlongLink(Cave.Link, Cave.From, Way), B = Land.AlongLink(Cave.Link, Cave.To, Way);
				if (FVector2D::Distance(XY, FMath::ClosestPointOnSegment2D(XY, A, B)) < 700.) C = Cave.bArch ? FLinearColor(.1f, .7f, .9f) : FLinearColor(.6f, .1f, .8f);
			}
			if (FVector2D::Distance(XY, FVector2D(Land.Hubs[0])) < 700.) C = FLinearColor::White;
			if (FVector2D::Distance(XY, FVector2D(Land.Hubs.Last())) < 700.) C = FLinearColor::Red;
			if (!Land.TreeSite.IsZero() && FVector2D::Distance(XY, FVector2D(Land.TreeSite)) < 700.) C = FLinearColor::Yellow;
			Pixels[I] = C.ToFColor(true);
			Pixels[I].A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Grid, Grid, Pixels, Png);
		FFileHelper::SaveArrayToFile(Png, *Path);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckTerrainTest, "Duck.Terrain",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckTerrainTest::RunTest(const FString& Parameters)
{
	using namespace DuckTerrainQA;
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	FString Run;
	FGuid Id;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone ||
		World->GetPackage()->GetName() != TEXT("/Game/Duck/Maps/L_DuckArena") ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	if (!Mode || !Mode->GetWorldBuilder() || !World->GetFirstPlayerController()) return false;
	ADuckWorldBuilder* Layout = const_cast<ADuckWorldBuilder*>(Mode->GetWorldBuilder());
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);
	int32 OnlyChapter = 0, OnlyVariant = -1;
	const bool bAllShots = FParse::Param(FCommandLine::Get(), TEXT("DuckShots"));
	FParse::Value(FCommandLine::Get(), TEXT("DuckChapter="), OnlyChapter);
	FParse::Value(FCommandLine::Get(), TEXT("DuckVariant="), OnlyVariant);

	// --- Forty layouts of every chapter: enough room, and a rift nobody can predict ---
	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		TSet<int32> Directions;
		TSet<FIntPoint> Places;
		TArray<double> Turns;
		int32 Ahead = 0;
		for (int32 N = 0; N < 40; ++N)
		{
			FDuckRegion Land, Again;
			const int32 Seed = 7919 * (N + 1) + Chapter;
			Land.BuildLayout(Chapter, Seed);
			Again.BuildLayout(Chapter, Seed);
			const FString Name = FString::Printf(TEXT("Chapter %d seed %d variant %d: "), Chapter, Seed, Land.Variant);
			TestTrue(Name + TEXT("same seed, same clearings"), Land.Hubs == Again.Hubs && Land.Links == Again.Links);
			TestTrue(Name + TEXT("12 to 17 clearings"), Land.Hubs.Num() >= 12 && Land.Hubs.Num() <= 17);
			double Nearest = 1.e9;
			for (int32 A = 0; A < Land.Hubs.Num(); ++A)
			{
				for (int32 B = A + 1; B < Land.Hubs.Num(); ++B) Nearest = FMath::Min(Nearest, FVector::Dist2D(Land.Hubs[A], Land.Hubs[B]));
			}
			TestTrue(Name + FString::Printf(TEXT("clearings apart (%.0f)"), Nearest), Nearest >= 5400.);
			for (int32 A = 0; A < Land.Links.Num(); ++A)
			{
				for (int32 B = A + 1; B < Land.Links.Num(); ++B)
				{
					const FIntPoint L = Land.Links[A], M = Land.Links[B];
					FVector At;
					if (L.X == M.X || L.X == M.Y || L.Y == M.X || L.Y == M.Y) continue;
					auto Flat = [&](int32 I) { return FVector(Land.Hubs[I].X, Land.Hubs[I].Y, 0.); };
					if (FMath::SegmentIntersection2D(Flat(L.X), Flat(L.Y), Flat(M.X), Flat(M.Y), At)) AddError(Name + TEXT("roads cross away from a clearing"));
				}
			}
			const FVector ToRift = Land.Hubs.Last() - Land.Hubs[0];
			TestTrue(Name + FString::Printf(TEXT("rift is far (%.0f)"), ToRift.Size2D()), ToRift.Size2D() >= 14000.);
			TestTrue(Name + TEXT("the walk to the rift is long"), Land.PathLength(0, Land.Hubs.Num() - 1) >= 16000.);
			const double Yaw = FRotator::ClampAxis(ToRift.Rotation().Yaw);
			Directions.Add(int32(Yaw / 45.));
			Places.Add(FIntPoint(FMath::RoundToInt32(Land.Hubs.Last().X / 6000.), FMath::RoundToInt32(Land.Hubs.Last().Y / 6000.)));
			const FIntPoint First = Land.Links[Land.FirstLink];
			const double Look = (Land.Hubs[First.X == 0 ? First.Y : First.X] - Land.Hubs[0]).Rotation().Yaw;
			Ahead += FMath::Abs(FMath::FindDeltaAngleDegrees(Look, Yaw)) < 25.;
		}
		TestTrue(FString::Printf(TEXT("Chapter %d rift directions (%d) and places (%d)"), Chapter, Directions.Num(), Places.Num()), Directions.Num() >= 6 && Places.Num() >= 10);
		TestTrue(FString::Printf(TEXT("Chapter %d first view gives the rift away in %d of 40 runs"), Chapter, Ahead), Ahead <= 26);
	}

	// --- Height fields: every clearing on foot, real relief and real walls ---
	double Slowest = 0.;
	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		if (OnlyChapter && Chapter != OnlyChapter) continue;
		for (int32 N = 0; N < 12; ++N)
		{
			FDuckRegion Land;
			const int32 Seed = SeedFor(N % 4, N / 4);
			const double Began = FPlatformTime::Seconds();
			Land.Build(Chapter, Seed);
			Slowest = FMath::Max(Slowest, FPlatformTime::Seconds() - Began);
			const FString Name = FString::Printf(TEXT("Chapter %d seed %d variant %d: "), Chapter, Seed, Land.Variant);
			double Low = 1.e9, High = -1.e9, Top = -1.e9;
			int32 Open = 0, Wall = 0, Cells = 0;
			for (int32 I = 0; I < Land.Height.Num(); ++I)
			{
				const FVector2D XY = FDuckRegion::PointXY(I % FDuckRegion::Grid, I / FDuckRegion::Grid);
				if (XY.Size() > 24000.) continue;
				++Cells;
				Top = FMath::Max(Top, double(Land.Height[I]));
				if (Land.Height[I] > Land.Sea && Land.Normal[I].Z < .7f) ++Wall;
				if (!Land.IsReachable(XY)) continue;
				++Open;
				Low = FMath::Min(Low, double(Land.Height[I]));
				High = FMath::Max(High, double(Land.Height[I]));
			}
			for (int32 I = 0; I < Land.Hubs.Num(); ++I)
			{
				const FVector2D Hub(Land.Hubs[I]);
				TestTrue(Name + FString::Printf(TEXT("clearing %d on foot"), I), Land.IsReachable(Hub));
				// Nothing about the middle of the rift's clearing is special: all of them are level
				for (int32 A = 0; A < 8; ++A)
				{
					float Z = 0.f;
					FVector Normal;
					const bool bLand = Land.SampleGround(Hub + FVector2D(950., 0.).GetRotated(A * 45.), Z, Normal);
					if (!bLand || FMath::Abs(Z - Land.Hubs[I].Z) > 60. || Normal.Z < .95) AddError(Name + FString::Printf(TEXT("clearing %d is not level (%.0f)"), I, Z - Land.Hubs[I].Z));
				}
			}
			int32 Tunnels = 0;
			for (const auto& Cave : Land.Caves) Tunnels += !Cave.bArch;
			TestTrue(Name + FString::Printf(TEXT("tunnels %d"), Tunnels), Tunnels >= 2);
			TestTrue(Name + FString::Printf(TEXT("relief on foot %.0f"), High - Low), High - Low >= 1500.);
			TestTrue(Name + FString::Printf(TEXT("mountains above the roads %.0f"), Top - High), Top - High >= 700.);
			TestTrue(Name + FString::Printf(TEXT("wall share %.2f"), double(Wall) / Cells), Wall >= Cells * .16);
			TestTrue(Name + FString::Printf(TEXT("walkable share %.2f"), double(Open) / Cells), Open >= Cells * .15 && Open <= Cells * .6);
			AddInfo(Name + FString::Printf(TEXT("relief %.0f, top %.0f, walls %.2f, walkable %.2f, tunnels %d of %d"), High - Low, Top, double(Wall) / Cells, double(Open) / Cells, Tunnels, Land.Caves.Num()));
			if (N < 4) DrawPlan(Land, Output / FString::Printf(TEXT("plan-%d-%d.png"), Chapter, Land.Variant));
		}
	}
	// --- Many more seeds: every clearing and every step of every road can be reached ---
	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		if (OnlyChapter && Chapter != OnlyChapter) continue;
		for (int32 Seed = 7000; Seed < 7060; ++Seed)
		{
			FDuckRegion Land;
			Land.Build(Chapter, Seed);
			int32 Cut = 0;
			for (const FVector& Hub : Land.Hubs) Cut += !Land.IsReachable(FVector2D(Hub));
			for (int32 I = 0; I < Land.Links.Num(); ++I)
			{
				const double Length = FVector::Dist2D(Land.Hubs[Land.Links[I].X], Land.Hubs[Land.Links[I].Y]);
				FVector2D Way;
				for (double Along = 0.; Along < Length; Along += 100.) 
				{
					const FVector2D At = Land.AlongLink(I, Along, Way);
					if (Land.IsReachable(At)) continue;
					++Cut;
					float Z = 0.f;
					FVector Normal;
					Land.SampleGround(At, Z, Normal);
					AddInfo(FString::Printf(TEXT("Chapter %d seed %d: road %d cut at %.0f of %.0f, height %.0f, normal %.2f"), Chapter, Seed, I, Along, Length, Z, Normal.Z));
				}
			}
			TestEqual(FString::Printf(TEXT("Chapter %d seed %d: places cut off"), Chapter, Seed), Cut, 0);
		}
	}
	AddInfo(FString::Printf(TEXT("Slowest height field %.0f ms"), Slowest * 1000.));
	if (FParse::Param(FCommandLine::Get(), TEXT("DuckPlans"))) return true;

	// --- The built world ---
	APlayerController* PC = World->GetFirstPlayerController();
	auto Shoot = [this](const FString& Shot, float Settle, bool bUI)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Shot, bUI]() { FScreenshotRequest::RequestScreenshot(Shot, bUI, false); }, Settle));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Shot]() { return IFileManager::Get().FileSize(*Shot) > 0; },
			[this, Shot]() { AddError(TEXT("Missing screenshot ") + Shot); return true; }, 10.f));
	};
	// The title and the champion page look out over these maps too
	if (auto* Duck = Cast<ADuckPlayerController>(PC); Duck && OnlyVariant < 0 && OnlyChapter <= 1)
	{
		for (int32 Variant = 0; Variant < FDuckRegion::NumVariants; ++Variant)
		{
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
			{
				Layout->GenerateCampaignLayout(1, SeedFor(Variant, 1));
				if (Duck->GetPawn()) Duck->GetPawn()->SetActorLocation(Layout->StageSpawnCenter, false, nullptr, ETeleportType::TeleportPhysics);
				return true;
			}));
			Shoot(Output / FString::Printf(TEXT("title-%d.png"), Variant), 3.f, true);
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]() { Duck->OpenCharacterSelect(); return true; }));
			Shoot(Output / FString::Printf(TEXT("champion-%d.png"), Variant), 1.6f, true);
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]() { Duck->OpenMainMenu(); return true; }));
		}
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
	{
		Mode->StartSinglePlayerRun(0);
		if (auto* PS = PC->GetPlayerState<ADuckPlayerState>()) PS->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
		if (Mode->ThreatDirector) Mode->ThreatDirector->SetDirectorPaused(true);
		return true;
	}));
	ACameraActor* Camera = World->SpawnActor<ACameraActor>();
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);

	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		if (OnlyChapter && Chapter != OnlyChapter) continue;
		for (int32 Variant = 0; Variant < FDuckRegion::NumVariants; ++Variant)
		{
			if (OnlyVariant >= 0 && Variant != OnlyVariant) continue;
			const FString Tag = FString::Printf(TEXT("%d-%d"), Chapter, Variant);
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
			{
				const int32 Seed = SeedFor(Variant, 0);
				const double Began = FPlatformTime::Seconds();
				Layout->GenerateCampaignLayout(Chapter, Seed);
				const double Took = FPlatformTime::Seconds() - Began;
				AddInfo(FString::Printf(TEXT("%s built in %.2f s"), *Tag, Took));
				const FDuckRegion* Land = Layout->GetRegion();
				if (!TestTrue(Tag + TEXT(" has land"), Land != nullptr)) return true;
				TestEqual(Tag + TEXT(" seed kept"), Layout->StageLayoutSeed, Seed);
				UDuckStageThemeComponent::ApplyAtmosphereVisuals(World, nullptr, false, Chapter);

				FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckTerrain), false);
				if (PC->GetPawn())
				{
					PC->GetPawn()->SetActorLocation(Layout->StageSpawnCenter, false, nullptr, ETeleportType::TeleportPhysics);
					Query.AddIgnoredActor(PC->GetPawn());
				}

				// A walker fits along the middle of every road, tunnels included, on the ground the samples promise
				const auto Points = Layout->GetDistricts();
				for (const FIntPoint& Link : Layout->GetSpans())
				{
					const FVector A = Points[Link.X], B = Points[Link.Y];
					const int32 Steps = FMath::CeilToInt32(FVector::Dist2D(A, B) / 100.);
					double Last = A.Z;
					for (int32 I = 0; I <= Steps; ++I)
					{
						const FVector2D XY(FMath::Lerp(A, B, double(I) / Steps));
						FVector Normal;
						const double Z = Layout->SampleGroundZWithNormal(XY, -1000.f, Normal);
						if (Z < ADuckWorldBuilder::MinLandZ || Normal.Z < .76 || FMath::Abs(Z - Last) > 76. || !Layout->IsReachable(XY))
						{
							AddError(FString::Printf(TEXT("%s road %d-%d broken at %s, Z %.0f to %.0f, normal %.2f"), *Tag, Link.X, Link.Y, *XY.ToString(), Last, Z, Normal.Z));
							break;
						}
						Last = Z;
						TArray<FOverlapResult> Hits;
						World->OverlapMultiByObjectType(Hits, FVector(XY, Z + 95. + 32.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
							FCollisionShape::MakeCapsule(40.f, 95.f), Query);
						bool bBlocked = false;
						for (const FOverlapResult& Hit : Hits)
						{
							if (Hit.GetActor() != Layout) continue;
							AddError(FString::Printf(TEXT("%s road %d-%d blocked at %s by %s"), *Tag, Link.X, Link.Y, *XY.ToString(), *GetNameSafe(Hit.GetComponent())));
							bBlocked = true;
							break;
						}
						FHitResult Floor;
						if (I % 8 == 0 && (!World->LineTraceSingleByObjectType(Floor, FVector(XY, Z + 200.), FVector(XY, Z - 200.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) || FMath::Abs(Floor.ImpactPoint.Z - Z) > 4.))
						{
							AddError(FString::Printf(TEXT("%s ground sample is not the ground at %s"), *Tag, *XY.ToString()));
							break;
						}
						if (bBlocked) break;
					}
				}

				// Look for the rock overhead, not for a lamp standing there
				FCollisionQueryParams RockOnly = Query;
				for (UActorComponent* Part : Layout->GetComponents())
				{
					if (const auto* Mesh = Cast<UInstancedStaticMeshComponent>(Part)) RockOnly.AddIgnoredComponent(Mesh);
				}
				int32 Tunnels = 0;
				for (const auto& Cave : Land->Caves)
				{
					if (Cave.bArch) continue;
					++Tunnels;
					for (double T : {.1, .3, .5, .7, .9})
					{
						FVector2D Way;
						const FVector2D Mid = Land->AlongLink(Cave.Link, FMath::Lerp(Cave.From, Cave.To, T), Way);
						for (double Side : {-420., 0., 420.})
						{
							const FVector2D XY = Mid + FVector2D(-Way.Y, Way.X) * Side;
							const double Z = Layout->SampleGroundZ(XY, -1000.f);
							FHitResult Roof;
							const bool bRoof = World->LineTraceSingleByObjectType(Roof, FVector(XY, Z + 120.), FVector(XY, Z + 9000.), FCollisionObjectQueryParams(ECC_WorldStatic), RockOnly);
							if (!bRoof || Roof.Distance < 330. || Roof.Distance > 1300.)
							{
								AddError(FString::Printf(TEXT("%s tunnel on road %d has no good roof at %.0f%%, side %.0f: %.0f"), *Tag, Cave.Link, T * 100., Side, bRoof ? Roof.Distance : -1.f));
							}
						}
					}
				}
				TestTrue(Tag + TEXT(" tunnels built"), Tunnels >= 2);
				int32 Pieces = 0, Crowding = 0;
				for (UActorComponent* Part : Layout->GetComponents())
				{
					const auto* Mesh = Cast<UInstancedStaticMeshComponent>(Part);
					if (!Mesh || Mesh == Layout->GrassISM || Mesh == Layout->WildflowersISM) continue;
					Pieces += Mesh->GetInstanceCount();
					// Every clearing keeps the room a rift needs
					FTransform At;
					for (int32 I = 0; Mesh->IsCollisionEnabled() && I < Mesh->GetInstanceCount(); ++I)
					{
						Mesh->GetInstanceTransform(I, At, true);
						for (int32 Hub = 1; Hub < Points.Num(); ++Hub) Crowding += FVector::Dist2D(At.GetLocation(), Points[Hub]) < 1000.;
					}
				}
				TestEqual(Tag + TEXT(" scenery in the middle of clearings"), Crowding, 0);
				AddInfo(FString::Printf(TEXT("%s scenery %d, grass %d"), *Tag, Pieces, Layout->GrassISM->GetInstanceCount()));
				TestTrue(Tag + FString::Printf(TEXT(" scenery count %d"), Pieces), Pieces >= 500 && Pieces <= 9000);
				if (PC->MyHUD) PC->MyHUD->bShowHUD = false;

				// Enemies find their way: walk the routing from anywhere to anywhere, only over ground a walker can cross
				FRandomStream Rng(Seed);
				auto AnyPlace = [&]()
				{
					for (;;)
					{
						const double X = Rng.FRandRange(-24000.f, 24000.f);
						const double Y = Rng.FRandRange(-24000.f, 24000.f);
						if (Layout->IsReachable(FVector2D(X, Y))) return FVector2D(X, Y);
					}
				};
				int32 Lost = 0;
				constexpr int32 Walks = 40;
				for (int32 Walk = 0; Walk < Walks; ++Walk)
				{
					FVector2D At = AnyPlace();
					const FVector2D From = At, Goal = AnyPlace();
					int32 Steps = 0;
					for (; Steps < 1200 && FVector2D::Distance(At, Goal) > 200.; ++Steps)
					{
						const FVector Direct = FVector(Goal - At, 0.).GetSafeNormal();
						const FVector Head = Layout->FollowDistricts(FVector(At, Layout->SampleGroundZ(At)), FVector(Goal, Layout->SampleGroundZ(Goal)), Direct);
						const FVector2D Way(Head.IsNearlyZero() ? Direct : Head);
						bool bMoved = false;
						// The controller slides past what it bumps into
						for (double Turn : {0., 30., -30., 60., -60.})
						{
							const FVector2D Next = At + Way.GetRotated(Turn) * 100.;
							if (!Land->CanWalk(At, Next)) continue;
							At = Next;
							bMoved = true;
							break;
						}
						if (!bMoved) break;
					}
					if (FVector2D::Distance(At, Goal) > 200.)
					{
						++Lost;
						AddInfo(FString::Printf(TEXT("%s walk from %s to %s stopped at %s after %d steps"), *Tag, *From.ToString(), *Goal.ToString(), *At.ToString(), Steps));
					}
				}
				TestTrue(Tag + FString::Printf(TEXT(" enemies lost on %d of %d walks"), Lost, Walks), Lost <= 1);
				return true;
			}));

			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([]() { FrameCount = GFrameCounter; FrameStart = FPlatformTime::Seconds(); return true; }));
			enum { Overview, Start, Mouth, Inside, Middle, Vista, Views };
			static const TCHAR* Names[] = {TEXT("over"), TEXT("start"), TEXT("mouth"), TEXT("cave"), TEXT("mid"), TEXT("vista")};
			for (int32 View = 0; View < Views; ++View)
			{
				// Three views of each map unless asked for all: every kind still shows up in every chapter
				if (!bAllShots && View != Overview && View != 1 + Variant && View != (Variant ? int32(Start) : int32(Vista))) continue;
				const FString Shot = Output / FString::Printf(TEXT("%s-%s.png"), Names[View], *Tag);
				ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
				{
					const FDuckRegion* Land = Layout->GetRegion();
					if (!Land) return true;
					const auto Points = Layout->GetDistricts();
					FVector Eye, At;
					auto Stand = [&](const FVector2D& XY, double Up) { return FVector(XY, Layout->SampleGroundZ(XY, 0.f) + Up); };
					const FDuckRegion::FCave* Cave = Land->Caves.FindByPredicate([](const auto& C) { return !C.bArch; });
					FVector2D Way(1., 0.);
					if (View == Overview)
					{
						Eye = FVector(-27000., -15000., 25000.);
						At = FVector(-2500., -1500., 0.);
					}
					else if (View == Start)
					{
						const FVector2D Look(Layout->SpawnFacingRotation.Vector());
						Eye = Stand(FVector2D(Points[0]) - Look * 550., 300.);
						At = Eye + FVector(Look, .03) * 1000.;
					}
					else if (View == Mouth && Cave)
					{
						Eye = Stand(Land->AlongLink(Cave->Link, Cave->From - 1900., Way), 330.);
						At = Stand(Land->AlongLink(Cave->Link, Cave->From, Way), 560.);
					}
					else if (View == Inside && Cave)
					{
						Eye = Stand(Land->AlongLink(Cave->Link, Cave->From + 250., Way), 260.);
						At = Stand(Land->AlongLink(Cave->Link, Cave->From + 1300., Way), 270.);
					}
					else
					{
						// Across a clearing, half aside from one of its roads
						const int32 Hub = View == Middle ? Points.Num() / 2 : Points.Num() / 3;
						for (const FIntPoint& Link : Layout->GetSpans())
						{
							if (Link.X == Hub || Link.Y == Hub) Way = FVector2D(Points[Link.X == Hub ? Link.Y : Link.X] - Points[Hub]).GetSafeNormal();
						}
						const FVector2D Look = Way.GetRotated(View == Middle ? 35. : -50.);
						Eye = Stand(FVector2D(Points[Hub]) - Look * 700., 330.);
						At = Eye + FVector(Look, .06) * 1000.;
					}
					Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
					Camera->GetCameraComponent()->SetFieldOfView(View == Overview ? 75.f : 90.f);
					PC->SetViewTarget(Camera);
					return true;
				}));
				Shoot(Shot, View == Overview ? 1.6f : .7f, false);
			}
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Tag]()
			{
				AddInfo(FString::Printf(TEXT("%s ran at %.1f frames a second"), *Tag, (GFrameCounter - FrameCount) / (FPlatformTime::Seconds() - FrameStart)));
				return true;
			}));
		}
	}
	return true;
}
#endif
