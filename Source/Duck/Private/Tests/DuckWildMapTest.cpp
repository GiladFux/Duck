#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "ImageUtils.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

/** From DuckTerrainTest.cpp */
namespace DuckTerrainQA
{
	int32 FindTraps(const FDuckRegion& Land, int32& OutTriangles);
	void DrawPlan(const FDuckRegion& Land, const FString& Path);
	FString CheckLayers(const FDuckRegion& Land);
}

/** The made-up maps of the "random map" test run. They have to be as good as the drawn ones of the Gilded Highlands. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckWildMapTest, "Duck.WildMap",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckWildMapTest::RunTest(const FString& Parameters)
{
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
	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	if (!Mode || !Mode->GetWorldBuilder() || !PC) return false;
	const ADuckWorldBuilder* Layout = Mode->GetWorldBuilder();
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);
	constexpr int32 Grid = FDuckRegion::Grid;

	// --- Drawings alone: every seed gets a map of its own, and the same one twice ---
	TSet<int32> Headlines;
	TSet<uint32> Shapes;
	constexpr int32 Many = 300;
	for (int32 N = 0; N < Many; ++N)
	{
		const int32 Seed = 104729 * (N + 1);
		FDuckRegion Land, Again;
		Land.BuildLayout(1, Seed, true);
		Again.BuildLayout(1, Seed, true);
		const FString Name = FString::Printf(TEXT("Seed %d about %d: "), Seed, Land.Variant);
		TestTrue(Name + TEXT("made up, not drawn"), Land.bWild && Land.Variant != INDEX_NONE);
		TestTrue(Name + TEXT("same seed, same map"), Land.Hubs == Again.Hubs && Land.Links == Again.Links);
		Headlines.Add(Land.Variant);
		Shapes.Add(FCrc::MemCrc32(Land.Hubs.GetData(), Land.Hubs.Num() * sizeof(FVector)));
		TestTrue(Name + FString::Printf(TEXT("clearings %d"), Land.Hubs.Num()), Land.Hubs.Num() >= 11 && Land.Hubs.Num() <= 17);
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
		const double Rift = FVector::Dist2D(Land.Hubs[0], Land.Hubs.Last()), Walk = Land.PathLength(0, Land.Hubs.Num() - 1);
		TestTrue(Name + FString::Printf(TEXT("rift is far (%.0f)"), Rift), Rift >= 14000.);
		TestTrue(Name + FString::Printf(TEXT("the walk to the rift is long, but not endless (%.0f)"), Walk), Walk >= 16000. && Walk <= 75000.);
		TestFalse(Name + TEXT("the great tree has a place"), Land.TreeSite.IsZero());
	}
	TestEqual(TEXT("Different seeds, different maps"), Shapes.Num(), Many);
	TestEqual(TEXT("Every big feature comes up"), Headlines.Num(), 8);

	// --- Built ground: what Docs/MAPS.md asks of every map, measured like the drawn ones ---
	int32 Trapped = 0, Area = 0, Layered = 0;
	for (int32 N = 0; N < 48; ++N)
	{
		const int32 Seed = 5000 + 7919 * N;
		FDuckRegion Land;
		Land.Build(1, Seed, true);
		const FString Name = FString::Printf(TEXT("Seed %d about %d: "), Seed, Land.Variant);
		if (N < 6)
		{
			FDuckRegion Again;
			Again.Build(1, Seed, true);
			TestTrue(Name + TEXT("same ground twice"), Land.Height == Again.Height && Land.Road == Again.Road && Land.Decks.Num() == Again.Decks.Num() && Land.Pads.Num() == Again.Pads.Num());
			// Compare these between machines
			AddInfo(Name + FString::Printf(TEXT("height CRC %08x"), FCrc::MemCrc32(Land.Height.GetData(), Land.Height.Num() * sizeof(float))));
		}
		double Low = 1.e9, High = -1.e9;
		int32 Open = 0, Cells = 0;
		for (int32 I = 0; I < Land.Height.Num(); ++I)
		{
			const FVector2D XY = FDuckRegion::PointXY(I % Grid, I / Grid);
			if (XY.Size() > 24000.) continue;
			++Cells;
			if (!Land.IsReachable(XY)) continue;
			++Open;
			Low = FMath::Min(Low, double(Land.Height[I]));
			High = FMath::Max(High, double(Land.Height[I]));
		}
		int32 Cut = 0;
		for (int32 I = 0; I < Land.Hubs.Num(); ++I)
		{
			const FVector2D Hub(Land.Hubs[I]);
			Cut += !Land.IsReachable(Hub);
			for (int32 A = 0; A < 8; ++A)
			{
				float Z = 0.f;
				FVector Normal;
				const bool bLand = Land.SampleGround(Hub + FVector2D(950., 0.).GetRotated(A * 45.), Z, Normal);
				if (!bLand || FMath::Abs(Z - Land.Hubs[I].Z) > 60. || Normal.Z < .95) AddError(Name + FString::Printf(TEXT("clearing %d is not level (%.0f)"), I, Z - Land.Hubs[I].Z));
			}
		}
		for (int32 I = 0; I < Land.Links.Num(); ++I)
		{
			const double Length = FVector::Dist2D(Land.Hubs[Land.Links[I].X], Land.Hubs[Land.Links[I].Y]);
			FVector2D Way;
			for (double Along = 0.; Along < Length; Along += 100.) Cut += !Land.IsReachable(Land.AlongLink(I, Along, Way));
		}
		TestEqual(Name + TEXT("places cut off"), Cut, 0);

		// Dry squares that hang together with the roads: from each of their corners a way leads out
		TArray<int32> Queue;
		TBitArray<> Main(false, Grid * Grid);
		auto IsDry = [&Land](int32 I) { return FMath::Min(FMath::Min(Land.Height[I], Land.Height[I + 1]), FMath::Min(Land.Height[I + Grid], Land.Height[I + Grid + 1])) >= FMath::Max(float(Land.Sea), ADuckWorldBuilder::FallRescueZ); };
		for (int32 I = 0; I < Grid * Grid; ++I)
		{
			if (Land.IsReachable(FDuckRegion::PointXY(I % Grid, I / Grid) + FVector2D(1., 1.))) { Main[I] = true; Queue.Add(I); }
		}
		int32 Closed = 0;
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const int32 I = Queue[Head];
			for (const int32 Next : {I - 1, I + 1, I - Grid, I + Grid})
			{
				if (Next % Grid < 1 || Next / Grid < 1 || Next % Grid > Grid - 3 || Next / Grid > Grid - 3 || Main[Next] || !IsDry(Next)) continue;
				Main[Next] = true;
				Queue.Add(Next);
				for (const int32 P : {Next, Next + 1, Next + Grid, Next + Grid + 1}) Closed += !Land.CanLeave(FDuckRegion::PointXY(P % Grid, P / Grid));
			}
		}
		TestEqual(Name + TEXT("ground without a way out"), Closed, 0);
		if (N % 3 == 0)
		{
			int32 All = 0;
			Trapped += DuckTerrainQA::FindTraps(Land, All);
			Area += All;
		}

		int32 Tunnels = 0, Bridges = 0, Broad = 0;
		for (const auto& Cave : Land.Caves) Tunnels += !Cave.bArch;
		for (const auto& Deck : Land.Decks) { Bridges += !Deck.IsRound(); Broad += Deck.Kind == FDuckRegion::EDeck::Land; }
		Layered += Land.Ravines.Num() > 0 && Broad > 0;
		const FString Wrong = DuckTerrainQA::CheckLayers(Land);
		if (!Wrong.IsEmpty()) AddError(Name + Wrong);
		TestTrue(Name + FString::Printf(TEXT("relief on foot %.0f"), High - Low), High - Low >= 1500.);
		TestTrue(Name + FString::Printf(TEXT("high places %d"), Land.Perches.Num()), Land.Perches.Num() >= 6);
		TestTrue(Name + FString::Printf(TEXT("pads %d"), Land.Pads.Num()), Land.Pads.Num() >= 2);
		TestTrue(Name + TEXT("a cave or an arch over a road"), Land.Caves.Num() >= 1);
		TestTrue(Name + FString::Printf(TEXT("walkable share %.2f"), double(Open) / Cells), Open >= Cells * .5);
		AddInfo(Name + FString::Printf(TEXT("clearings %d, roads %d, relief %.0f, walkable %.2f, tunnels %d of %d, hills %d, ravines %d, bridges %d, pads %d, high places %d, walk %.0f"), Land.Hubs.Num(), Land.Links.Num(),
			High - Low, double(Open) / Cells, Tunnels, Land.Caves.Num(), Land.Hills.Num(), Land.Ravines.Num(), Bridges, Land.Pads.Num(), Land.Perches.Num(), Land.PathLength(0, Land.Hubs.Num() - 1)));
		if (N < 9 && FParse::Param(FCommandLine::Get(), TEXT("DuckPlans"))) DuckTerrainQA::DrawPlan(Land, Output / FString::Printf(TEXT("wild-%d.png"), N));
	}
	TestTrue(FString::Printf(TEXT("A ravine and a land bridge in %d of 48 maps"), Layered), Layered >= 36);
	TestTrue(FString::Printf(TEXT("%d of %d slopes and floors lead nowhere"), Trapped, Area), Trapped <= Area / 500);

	// --- The run: only the button leads to a made-up map ---
	auto Shoot = [this](const FString& Shot, float Settle)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Shot]() { FScreenshotRequest::RequestScreenshot(Shot, true, false); }, Settle));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Shot]() { return IFileManager::Get().FileSize(*Shot) > 0; },
			[this, Shot]() { AddError(TEXT("Missing screenshot ") + Shot); return true; }, 10.f));
	};
	// A client knows no more than the seed, the chapter and the flag
	auto IsWhatClientsBuild = [Layout]()
	{
		FDuckRegion Client;
		Client.Build(1, Layout->StageLayoutSeed, Layout->IsWild());
		const FDuckRegion* Land = Layout->GetRegion();
		return Land && Land->bWild == Layout->IsWild() && Land->Height == Client.Height && Land->Hubs == Client.Hubs;
	};
	TSharedRef<int32> First = MakeShared<int32>(0);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]() { PC->OpenCharacterSelect(); return true; }));
	Shoot(Output / TEXT("button.png"), 2.f);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		TestFalse(TEXT("The menu shows a drawn map"), Layout->IsWild());
		PC->EmbarkRandomMap();
		*First = Layout->StageLayoutSeed;
		TestTrue(TEXT("The button starts a made-up map"), Mode->IsWildRun() && Layout->IsWild() && IsWhatClientsBuild());
		TestTrue(TEXT("It counts for nothing"), Mode->IsAssistedRun());
		if (Mode->ThreatDirector) Mode->ThreatDirector->SetDirectorPaused(true);

		// A walker fits along the middle of every road, and stands on the ground the samples promise
		FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckWildMap), false);
		const auto Points = Layout->GetDistricts();
		for (const FIntPoint& Link : Layout->GetSpans())
		{
			const FVector A = Points[Link.X], B = Points[Link.Y];
			const int32 Steps = FMath::CeilToInt32(FVector::Dist2D(A, B) / 100.);
			for (int32 I = 0; I <= Steps; ++I)
			{
				const FVector2D XY(FMath::Lerp(A, B, double(I) / Steps));
				const double Z = Layout->SampleGroundZ(XY, -1000.f);
				TArray<FOverlapResult> Hits;
				World->OverlapMultiByObjectType(Hits, FVector(XY, Z + 127.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(40.f, 95.f), Query);
				const FOverlapResult* Wall = Hits.FindByPredicate([=](const FOverlapResult& Hit) { return Hit.GetActor() == Layout; });
				if (Wall) AddError(FString::Printf(TEXT("Road %d-%d blocked at %s by %s"), Link.X, Link.Y, *XY.ToString(), *GetNameSafe(Wall->GetComponent())));
				FHitResult Floor;
				const bool bFloor = I % 8 != 0 || (World->LineTraceSingleByObjectType(Floor, FVector(XY, Z + 200.), FVector(XY, Z - 200.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) && FMath::Abs(Floor.ImpactPoint.Z - Z) <= 4.);
				if (!bFloor) AddError(FString::Printf(TEXT("Ground sample is not the ground at %s"), *XY.ToString()));
				if (Wall || !bFloor) break;
			}
		}
		return true;
	}));
	Shoot(Output / TEXT("spawn.png"), 6.f);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		Mode->RestartRun();
		TestTrue(TEXT("F6 makes up another map"), Mode->IsWildRun() && Mode->IsAssistedRun() && Layout->IsWild() && Layout->StageLayoutSeed != *First && IsWhatClientsBuild());
		Mode->StartStage(2);
		TestFalse(TEXT("The next stage is a drawn one"), Layout->IsWild());
		Mode->StartStage(6);
		TestFalse(TEXT("So are the Highlands of the second loop"), Layout->IsWild());
		Mode->ReturnToMainMenu();
		TestFalse(TEXT("So is the menu"), Layout->IsWild());
		PC->OpenCharacterSelect();
		PC->EmbarkSelectedClass();
		TestTrue(TEXT("Embark is a normal run"), !Mode->IsWildRun() && !Mode->IsAssistedRun() && !Layout->IsWild() && IsWhatClientsBuild());
		Mode->RestartRun();
		TestTrue(TEXT("And stays one after F6"), !Mode->IsWildRun() && !Mode->IsAssistedRun() && !Layout->IsWild());
		return true;
	}));
	return true;
}
#endif
