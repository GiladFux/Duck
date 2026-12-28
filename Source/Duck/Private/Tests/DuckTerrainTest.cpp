#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/CapsuleComponent.h"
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
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "StaticMeshResources.h"
#include "UnrealClient.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckLootChest.h"
#include "World/DuckRiskShrine.h"
#include "World/DuckShop.h"

namespace DuckTerrainQA
{
	uint64 FrameCount = 0;
	double FrameStart = 0.;

	int32 SeedFor(int32 Variant, int32 Skip)
	{
		for (int32 Seed = 1000 + Skip * 317;; ++Seed) if (FDuckRegion::VariantOf(Seed) == Variant) return Seed;
	}

	/**
	 * Triangles of dry land that lead nowhere for a hero without skills: he stands and climbs up to 50 degrees, slides
	 * down anything steeper and cannot climb the crease between two steep faces. Knows nothing of how the land is made.
	 */
	int32 FindTraps(const FDuckRegion& Land, int32& OutTriangles)
	{
		constexpr int32 Grid = FDuckRegion::Grid;
		const float Dry = FMath::Max(float(Land.Sea), ADuckWorldBuilder::FallRescueZ);
		// Triangle 2I is I, I+1, across. 2I+1 is I, across, I+Grid.
		auto Corner = [](int32 T, int32 K)
		{
			const int32 I = T / 2, First[] = {I, I + 1, I + Grid + 1}, Second[] = {I, I + Grid + 1, I + Grid};
			return T & 1 ? Second[K] : First[K];
		};
		auto Beside = [](int32 T, int32 Edge)	// the edge from corner K to the next one
		{
			const int32 First[] = {T - 2 * Grid + 1, T + 3, T + 1}, Second[] = {T - 1, T + 2 * Grid - 1, T - 3};
			return T & 1 ? Second[Edge] : First[Edge];
		};
		const int32 Count = Grid * Grid * 2;
		TArray<uint8> Kind;	// 0 none, 1 walkable, 2 steep
		Kind.Init(0, Count);
		TArray<FVector2D> Down;
		Down.SetNumZeroed(Count);
		TBitArray<> Free(false, Count);
		TArray<TArray<int32, TInlineAllocator<4>>> From;	// who can get here
		From.SetNum(Count);
		TArray<int32> Open;
		auto Inside = [](int32 I) { const int32 X = I % Grid, Y = I / Grid; return X > 1 && Y > 1 && X < Grid - 3 && Y < Grid - 3; };
		for (int32 T = 0; T < Count; ++T)
		{
			if (!Inside(T / 2)) continue;
			const float A = Land.Height[Corner(T, 0)], B = Land.Height[Corner(T, 1)], C = Land.Height[Corner(T, 2)];
			const FVector2D Rise = T & 1 ? FVector2D(B - C, C - A) : FVector2D(B - A, C - B);
			Down[T] = -Rise / FDuckRegion::Pitch;
			Kind[T] = Down[T].Size() <= 1.19 ? 1 : 2;
			// The deep takes a hero home, and reachable ground is home
			bool bHome = FMath::Min3(A, B, C) < Dry;
			if (!bHome && Kind[T] == 1)
			{
				FVector2D Middle = FVector2D::ZeroVector;
				for (int32 K = 0; K < 3; ++K) Middle += FDuckRegion::PointXY(Corner(T, K) % Grid, Corner(T, K) / Grid) / 3.;
				bHome = Land.IsReachable(Middle);
			}
			if (bHome) { Free[T] = true; Open.Add(T); }
		}
		for (int32 T = 0; T < Count; ++T)
		{
			if (!Kind[T]) continue;
			for (int32 K = 0; K < 3; ++K)
			{
				const int32 Next = Beside(T, K), P = Corner(T, K), Q = Corner(T, (K + 1) % 3);
				if (!Kind[Next]) continue;
				const FVector2D Side = FDuckRegion::PointXY(Q % Grid, Q / Grid) - FDuckRegion::PointXY(P % Grid, P / Grid);
				const FVector2D Out(Side.Y, -Side.X);
				const bool bSlide = (Down[T] | Out) > 0.;
				if (Kind[T] == 2 && !bSlide) continue;
				const bool bInto = Kind[Next] == 1 || (Down[Next] | Out) > 0.;
				if (bInto) From[Next].Add(T);
				else if (Kind[T] == 2)
				{
					// Down along the crease and on from its lower end
					const int32 V = Land.Height[P] < Land.Height[Q] ? P : Q;
					for (const int32 Around : {2 * V, 2 * V + 1, 2 * (V - 1) + 1, 2 * (V - Grid), 2 * (V - Grid - 1), 2 * (V - Grid - 1) + 1})
					{
						bool bLowest = true;
						for (int32 J = 0; J < 3; ++J) bLowest &= Land.Height[Corner(Around, J)] >= Land.Height[V];
						if (Kind[Around] == 1 || (Kind[Around] == 2 && !bLowest)) From[Around].Add(T);
					}
				}
			}
		}
		for (int32 Head = 0; Head < Open.Num(); ++Head)
		{
			for (const int32 T : From[Open[Head]]) if (!Free[T]) { Free[T] = true; Open.Add(T); }
		}
		int32 Traps = 0;
		OutTriangles = 0;
		for (int32 T = 0; T < Count; ++T)
		{
			const FVector2D XY = FDuckRegion::PointXY(T / 2 % Grid, T / 2 / Grid);
			if (!Kind[T] || XY.Size() > 24000.) continue;
			++OutTriangles;
			Traps += !Free[T];
		}
		return Traps;
	}

	/**
	 * What a ravine promises: a floor anyone can walk from end to end, walls that make it one, and room for a tall body
	 * under every land bridge, which can be entered from both sides. Returns what is wrong, or nothing.
	 */
	FString CheckLayers(const FDuckRegion& Land)
	{
		FString Wrong;
		for (int32 I = 0; I < Land.Ravines.Num(); ++I)
		{
			const FDuckRegion::FRavine& Ravine = Land.Ravines[I];
			const double Length = Ravine.Length();
			FVector2D Way;
			float Last = Land.Sample(Land.Height, Ravine.At(0., Way));
			int32 Cut = 0, Steep = 0, Low = 0, Deep = 0;
			for (double Along = 0.; Along <= Length; Along += 100.)
			{
				const FVector2D XY = Ravine.At(Along, Way), Aside(-Way.Y, Way.X);
				const float Z = Land.Sample(Land.Height, XY);
				Cut += !Land.IsReachable(XY);
				Steep += FMath::Abs(Z - Last) > 80.f;
				Last = Z;
				if (Ravine.bSide || Ravine.Deep(Along) < .95 * Ravine.Depth) continue;
				++Deep;
				// The higher ground on both sides, shelves and all
				for (const double Side : {1., -1.})
				{
					float Rim = -1.e6f;
					for (double Out = 600.; Out <= 1200.; Out += 100.) Rim = FMath::Max(Rim, Land.Sample(Land.Height, XY + Aside * Side * (Ravine.Width(Along, Side) + Out)));
					Low += Rim - Z < 450.f;
				}
			}
			if (Cut || Steep || Low > .3 * 2 * Deep) Wrong += FString::Printf(TEXT("ravine %d: floor cut %d, steep %d, low walls %d of %d. "), I, Cut, Steep, Low, Deep * 2);
		}
		// Nobody stumbles where a bridge leaves the ground, on either edge
		for (const FDuckRegion::FDeck& Deck : Land.Decks)
		{
			if (!Deck.bOnFoot || Deck.IsRound() || Deck.Kind == FDuckRegion::EDeck::Shelf || Land.Chapter == 5) continue;
			if (Deck.Kind == FDuckRegion::EDeck::Chain && FMath::Abs(Deck.A.Z - Deck.B.Z) + 4. * Deck.Bow > .505 * FVector::Dist2D(Deck.A, Deck.B)) Wrong += FString::Printf(TEXT("The chain bridge at %s is too steep. "), *Deck.A.ToCompactString());
			const FVector2D Along = FVector2D(Deck.B - Deck.A).GetSafeNormal(), Right(-Along.Y, Along.X);
			for (const FVector& End : {Deck.A, Deck.B})
			{
				if (FMath::Abs(Land.Sample(Land.Height, FVector2D(End)) - End.Z) > 40.) continue;	// on another deck
				for (const double Side : {-.7, .7})
				{
					const double Lip = End.Z - Land.Sample(Land.Height, FVector2D(End) + Right * Side * Deck.Half);
					if (Lip > 45.) Wrong += FString::Printf(TEXT("A step of %.0f onto the bridge at %s, kind %d. "), Lip, *End.ToCompactString(), int32(Deck.Kind));
				}
			}
		}
		for (const FDuckRegion::FDeck& Deck : Land.Decks)
		{
			if (Deck.Kind != FDuckRegion::EDeck::Land && Deck.Kind != FDuckRegion::EDeck::Shelf) continue;
			if (!Deck.bOnFoot || Deck.Half < 300.) Wrong += FString::Printf(TEXT("%s cannot be used. "), *Deck.A.ToCompactString());
			const bool bShelf = Deck.Kind == FDuckRegion::EDeck::Shelf;
			const FVector2D Middle(FMath::Lerp(Deck.A, Deck.B, bShelf ? .9 : .5));
			if (Deck.HeightAt(bShelf ? .9 : .5) - Land.Sample(Land.Height, Middle) < 600.) Wrong += FString::Printf(TEXT("No room below %s. "), *Deck.A.ToCompactString());
			if (bShelf) continue;
			for (const FVector& End : {Deck.A, Deck.B})
			{
				double Isle;
				if (Land.Decks.ContainsByPredicate([&](const auto& Other) { return Other.Kind == FDuckRegion::EDeck::Isle && Other.bOnFoot && Other.Covers(FVector2D(End), 0., Isle) && FMath::Abs(Isle - End.Z) < 60.; })) continue;
				if (!Land.IsReachable(FVector2D(End)) || FMath::Abs(Land.Sample(Land.Height, FVector2D(End)) - End.Z) > 40.) Wrong += FString::Printf(TEXT("No way onto %s. "), *End.ToCompactString());
			}
		}
		return Wrong;
	}

	/** Hills whose front nobody can climb with two jumps, from firm step to firm step */
	int32 CountClosedFronts(const FDuckRegion& Land, int32& OutFronts)
	{
		constexpr int32 Grid = FDuckRegion::Grid;
		int32 Closed = 0;
		OutFronts = 0;
		for (int32 H = 0; H < Land.Hills.Num(); ++H)
		{
			const FDuckRegion::FHill& Hill = Land.Hills[H];
			if (Hill.Radius <= 0. || Land.Chapter == 5 || !Land.IsReachable(Hill.At)) continue;
			++OutFronts;
			auto IsFront = [&](int32 I)
			{
				const FVector2D From = FDuckRegion::PointXY(I % Grid, I / Grid) - Hill.At;
				return From.Size() < Hill.Radius * 1.2 + 3400. && FMath::Abs(FMath::FindDeltaAngleDegrees(FMath::RadiansToDegrees(FMath::Atan2(From.Y, From.X)), Hill.Face)) < 44.;
			};
			auto IsFirm = [&](int32 I)
			{
				for (const int32 Step : {1, -1, Grid, -Grid}) if (FMath::Abs(Land.Height[I + Step] - Land.Height[I]) < 90.f) return true;
				return false;
			};
			TBitArray<> Seen(false, Grid * Grid);
			TArray<int32> Open;
			for (int32 I = 3 * Grid; I < Grid * (Grid - 3); ++I)
			{
				const FVector2D XY = FDuckRegion::PointXY(I % Grid, I / Grid);
				if (I % Grid < 3 || I % Grid > Grid - 4 || !IsFront(I) || Land.HillPart(XY) != FDuckRegion::EHillPart::None || !Land.IsReachable(XY)) continue;
				Seen[I] = true;
				Open.Add(I);
			}
			bool bUp = false;
			for (int32 Head = 0; Head < Open.Num() && !bUp; ++Head)
			{
				for (int32 DY = -2; DY <= 2 && !bUp; ++DY) for (int32 DX = -2; DX <= 2; ++DX)
				{
					const int32 To = Open[Head] + DY * Grid + DX;
					if (!Seen.IsValidIndex(To) || To < 3 * Grid || To >= Grid * (Grid - 3) || Seen[To] || !IsFront(To) || !IsFirm(To) || Land.Height[To] - Land.Height[Open[Head]] > 315.f) continue;
					int32 On = INDEX_NONE;
					const auto Part = Land.HillPart(FDuckRegion::PointXY(To % Grid, To / Grid), &On);
					// The road is the slow way
					if (Part == FDuckRegion::EHillPart::Road) continue;
					if (Part == FDuckRegion::EHillPart::Top && On == H) { bUp = true; break; }
					Seen[To] = true;
					Open.Add(To);
				}
			}
			Closed += !bUp;
		}
		return Closed;
	}

	/** Shaded relief of the whole map with roads, reach, bridges, pads, caves, spawn and rift, for a quick look */
	void DrawPlan(const FDuckRegion& Land, const FString& Path)
	{
		constexpr int32 Fine = 3, Size = (FDuckRegion::Grid - 1) * Fine;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Size * Size);
		for (int32 I = 0; I < Pixels.Num(); ++I)
		{
			const FVector2D XY = FVector2D(I % Size, I / Size) * (FDuckRegion::Pitch / Fine) - FVector2D(FDuckRegion::Edge) + FVector2D(1.);
			float Z = Land.Sample(Land.Height, XY);
			FVector N = FVector::UpVector;
			float Ground = 0.f;
			Land.SampleGround(XY, Ground, N);
			const float Light = FMath::Clamp(.35f + .75f * float(N | FVector(-.55, -.45, .7)), .08f, 1.2f);
			// Green lowland, yellow, red, violet, white. A line every ten metres.
			static const FLinearColor Heights[] = {FLinearColor(.05f, .2f, .06f), FLinearColor(.22f, .5f, .12f), FLinearColor(.75f, .65f, .16f), FLinearColor(.65f, .25f, .08f), FLinearColor(.36f, .12f, .3f), FLinearColor(.95f, .93f, .95f)};
			const float Step = FMath::Clamp(Z / 2100.f, 0.f, 4.99f);
			FLinearColor C = FMath::Lerp(Heights[int32(Step)], Heights[int32(Step) + 1], FMath::Frac(Step));
			if (!Land.IsReachable(XY)) C = FMath::Lerp(C, FLinearColor(.12f, .11f, .1f), .62f);
			if (FMath::FloorToInt32(Z / 1000.f) != FMath::FloorToInt32(Land.Sample(Land.Height, XY + FVector2D(FDuckRegion::Pitch / Fine, 0.)) / 1000.f)) C *= .55f;
			if (Land.Sample(Land.Lane, XY) > 0.f && Land.Sample(Land.Margin, XY) > 0.f) C = FMath::Lerp(C, FLinearColor(.75f, .55f, .3f), .6f);
			// Each kind of place in a colour of its own, with a line around it
			double Inside = 1.e4;
			const int32 Place = Land.PlaceAt(XY, &Inside);
			if (Place != INDEX_NONE)
			{
				static const FLinearColor Kinds[] = {FLinearColor(.85f, .8f, .3f), FLinearColor(.05f, .4f, .1f), FLinearColor(.45f, .45f, .5f), FLinearColor(.75f, .35f, .25f), FLinearColor(.1f, .45f, .6f)};
				if (!Land.bWild) C = FMath::Lerp(C, Kinds[int32(Land.Places[Place].Kind)], Inside < 60. ? .75f : .28f);
				if (FVector2D::Distance(XY, Land.Places[Place].Heart) < 130.) C = FLinearColor::Black;
			}
			if (Z < Land.Sea) C = FLinearColor(.03f, .1f, .25f);
			else C *= Light;
			double Beside, Deep;
			if (Land.RavineAt(XY, Beside, Deep) != INDEX_NONE && Beside < 0. && Deep > 60.) C = FMath::Lerp(C, FLinearColor(.35f, .15f, .6f), .45f);
			for (const FDuckRegion::FDeck& Deck : Land.Decks)
			{
				double Floor;
				if (Deck.Covers(XY, 0., Floor)) C = Deck.Kind == FDuckRegion::EDeck::Stone ? FLinearColor(1.f, .9f, .4f) : Deck.bOnFoot ? FLinearColor(.95f, .6f, .1f) : FLinearColor(1.f, .1f, .1f);
			}
			for (const FDuckJumpPad& Pad : Land.Pads)
			{
				if (FVector2D::Distance(XY, FMath::ClosestPointOnSegment2D(XY, FVector2D(Pad.From), FVector2D(Pad.To))) < 60.) C = FLinearColor(.1f, 1.f, 1.f);
				if (FVector2D::Distance(XY, FVector2D(Pad.From)) < 280.) C = FLinearColor(.1f, 1.f, 1.f);
			}
			for (const FDuckRegion::FPerch& Perch : Land.Perches) if (FVector2D::Distance(XY, FVector2D(Perch.At)) < 220.) C = FLinearColor(1.f, 0.f, 1.f);
			for (const FDuckRegion::FCave& Cave : Land.Caves)
			{
				FVector2D Way;
				const FVector2D A = Land.AlongLink(Cave.Link, Cave.From, Way), B = Land.AlongLink(Cave.Link, Cave.To, Way);
				if (FVector2D::Distance(XY, FMath::ClosestPointOnSegment2D(XY, A, B)) < 500.) C = Cave.bArch ? FLinearColor(.1f, .7f, .9f) : FLinearColor(.6f, .1f, .8f);
			}
			if (FVector2D::Distance(XY, FVector2D(Land.Hubs[0])) < 700.) C = FLinearColor::White;
			if (FVector2D::Distance(XY, FVector2D(Land.Hubs.Last())) < 700.) C = FLinearColor::Red;
			if (!Land.TreeSite.IsZero() && FVector2D::Distance(XY, FVector2D(Land.TreeSite)) < 700.) C = FLinearColor::Yellow;
			Pixels[I] = C.ToFColor(true);
			Pixels[I].A = 255;
		}
		TArray64<uint8> Png;
		FImageUtils::PNGCompressImageArray(Size, Size, Pixels, Png);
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
		const double Began = FPlatformTime::Seconds();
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
		AddInfo(FString::Printf(TEXT("Chapter %d layouts take %.1f ms"), Chapter, (FPlatformTime::Seconds() - Began) * 1000. / 80.));
		TestTrue(FString::Printf(TEXT("Chapter %d rift directions (%d) and places (%d)"), Chapter, Directions.Num(), Places.Num()), Directions.Num() >= 6 && Places.Num() >= 10);
		TestTrue(FString::Printf(TEXT("Chapter %d first view gives the rift away in %d of 40 runs"), Chapter, Ahead), Ahead <= 26);
	}

	// --- Height fields: every clearing on foot, real relief and real walls ---
	double Slowest = 0.;
	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		if (OnlyChapter && Chapter != OnlyChapter) continue;
		int32 Layered = 0, AllClosed = 0, AllFronts = 0;
		for (int32 N = 0; N < 12; ++N)
		{
			FDuckRegion Land;
			const int32 Seed = SeedFor(N % FDuckRegion::NumVariants, N / FDuckRegion::NumVariants);
			const double Began = FPlatformTime::Seconds();
			Land.Build(Chapter, Seed);
			const double Took = FPlatformTime::Seconds() - Began;
			Slowest = FMath::Max(Slowest, Took);
			const FString Name = FString::Printf(TEXT("Chapter %d seed %d variant %d: "), Chapter, Seed, Land.Variant);
			if (N < FDuckRegion::NumVariants)
			{
				FDuckRegion Repeat;
				Repeat.Build(Chapter, Seed);
				TestTrue(Name + TEXT("same terrain after basin fill"), Land.Height == Repeat.Height && Land.Road == Repeat.Road && Land.Decks.Num() == Repeat.Decks.Num() && Land.Pads.Num() == Repeat.Pads.Num());
				AddInfo(Name + FString::Printf(TEXT("height CRC %08x"), FCrc::MemCrc32(Land.Height.GetData(), Land.Height.Num() * sizeof(float))));
			}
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
			int32 Climbs = 0, Isles = 0, Bridges = 0, Loose = 0;
			for (const auto& Hill : Land.Hills) Climbs += Hill.Radius > 0. && Land.IsReachable(Hill.At);
			for (const auto& Deck : Land.Decks)
			{
				Isles += Deck.Kind == FDuckRegion::EDeck::Isle && Deck.bOnFoot;
				Bridges += !Deck.IsRound() && Deck.bOnFoot;
				Loose += Deck.Kind != FDuckRegion::EDeck::Stone && !Deck.bOnFoot;
			}
			int32 Gorges = 0, Planned = 0, Carried = 0;
			for (const auto& Ravine : Land.Ravines) { Gorges += !Ravine.bSide; Planned += Ravine.Narrows.Num(); }
			for (const auto& Deck : Land.Decks) Carried += Deck.Kind == FDuckRegion::EDeck::Land;
			// What Docs/MAPS.md asks of every map: high places to climb, a cave, and room to choose a way
			const double Least[] = {.5, .45, .14, .45, .4};
			TestTrue(Name + FString::Printf(TEXT("tunnels %d"), Tunnels), Tunnels >= 1);
			TestTrue(Name + FString::Printf(TEXT("relief on foot %.0f"), High - Low), High - Low >= 1500.);
			TestTrue(Name + FString::Printf(TEXT("high places %d"), Land.Perches.Num()), Land.Perches.Num() >= 6);
			if (Land.Chapter == 3 || Land.Chapter == 4) TestEqual(Name + TEXT("islands and bridges nobody can walk to"), Loose, 0);
			TestTrue(Name + FString::Printf(TEXT("pads %d"), Land.Pads.Num()), Land.Pads.Num() >= 2);
			TestTrue(Name + FString::Printf(TEXT("walkable share %.2f"), double(Open) / Cells), Open >= Cells * Least[Chapter - 1]);
			AddInfo(Name + FString::Printf(TEXT("relief %.0f, top %.0f, walls %.2f, walkable %.2f, tunnels %d of %d, hills %d of %d, isles %d, bridges %d, loose %d, decks %d, pads %d, perches %d, ravines %d, land bridges %d of %d, %.0f ms"), High - Low, Top, double(Wall) / Cells, double(Open) / Cells,
				Tunnels, Land.Caves.Num(), Climbs, Land.Hills.Num(), Isles, Bridges, Loose, Land.Decks.Num(), Land.Pads.Num(), Land.Perches.Num(), Gorges, Carried, Planned, Took * 1000.));
			Layered += Gorges > 0 && Carried > 0;
			int32 Fronts = 0;
			const int32 Closed = CountClosedFronts(Land, Fronts);
			AllClosed += Closed;
			AllFronts += Fronts;
			const FString Wrong = CheckLayers(Land);
			if (!Wrong.IsEmpty()) AddError(Name + Wrong);
			if (N < FDuckRegion::NumVariants) DrawPlan(Land, Output / FString::Printf(TEXT("plan-%d-%d.png"), Chapter, Land.Variant));
		}
		if (AllFronts) TestTrue(FString::Printf(TEXT("Chapter %d: %d of %d hills cannot be climbed over their ledges"), Chapter, AllClosed, AllFronts), AllClosed <= AllFronts / 25);
		if (AllFronts) AddInfo(FString::Printf(TEXT("Chapter %d: %d of %d hill fronts closed"), Chapter, AllClosed, AllFronts));
		if (Chapter != 3 && Chapter != 5) TestTrue(FString::Printf(TEXT("Chapter %d has a ravine and a land bridge in %d of 12 maps"), Chapter, Layered), Layered >= 10);
	}
	AddInfo(FString::Printf(TEXT("Slowest map %.0f ms"), Slowest * 1000.));
	if (FParse::Param(FCommandLine::Get(), TEXT("DuckSketch"))) return true;
	// --- Many more seeds: every clearing and every step of every road can be reached ---
	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		if (OnlyChapter && Chapter != OnlyChapter) continue;
		constexpr int32 Grid = FDuckRegion::Grid;
		int32 Trapped = 0, Area = 0;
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
			const FString Wrong = CheckLayers(Land);
			if (!Wrong.IsEmpty()) AddError(FString::Printf(TEXT("Chapter %d seed %d: "), Chapter, Seed) + Wrong);

			// Dry squares that hang together with the roads: from each of their corners a way leads out
			TArray<int32> Open;
			TBitArray<> Main(false, Grid * Grid);
			auto IsDry = [&Land](int32 I) { return FMath::Min(FMath::Min(Land.Height[I], Land.Height[I + 1]), FMath::Min(Land.Height[I + Grid], Land.Height[I + Grid + 1])) >= FMath::Max(float(Land.Sea), ADuckWorldBuilder::FallRescueZ); };
			for (int32 I = 0; I < Grid * Grid; ++I)
			{
				if (Land.IsReachable(FDuckRegion::PointXY(I % Grid, I / Grid) + FVector2D(1., 1.))) { Main[I] = true; Open.Add(I); }
			}
			int32 Closed = 0;
			for (int32 Head = 0; Head < Open.Num(); ++Head)
			{
				const int32 I = Open[Head];
				for (const int32 Next : {I - 1, I + 1, I - Grid, I + Grid})
				{
					if (Next % Grid < 1 || Next / Grid < 1 || Next % Grid > Grid - 3 || Next / Grid > Grid - 3 || Main[Next] || !IsDry(Next)) continue;
					Main[Next] = true;
					Open.Add(Next);
					for (const int32 P : {Next, Next + 1, Next + Grid, Next + Grid + 1}) Closed += !Land.CanLeave(FDuckRegion::PointXY(P % Grid, P / Grid));
				}
			}
			TestEqual(FString::Printf(TEXT("Chapter %d seed %d: ground without a way out"), Chapter, Seed), Closed, 0);
			if (Seed % 3 == 0)
			{
				int32 All = 0;
				Trapped += FindTraps(Land, All);
				Area += All;
			}
		}
		// A choke between two cliffs may remain here and there. The rescue takes care of those.
		TestTrue(FString::Printf(TEXT("Chapter %d: %d of %d slopes and floors lead nowhere"), Chapter, Trapped, Area), Trapped <= Area / 500);
		AddInfo(FString::Printf(TEXT("Chapter %d: %d of %d slopes and floors lead nowhere"), Chapter, Trapped, Area));
	}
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
				int32 Seed = SeedFor(Variant, 0);
				FParse::Value(FCommandLine::Get(), TEXT("DuckSeed="), Seed);
				const double Began = FPlatformTime::Seconds();
				Layout->GenerateCampaignLayout(Chapter, Seed, FParse::Param(FCommandLine::Get(), TEXT("DuckWild")));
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
							for (const FDuckRegion::FDeck& Deck : Land->Decks)
							{
								double Floor;
								if (Deck.Covers(XY, -300., Floor)) AddInfo(FString::Printf(TEXT("%s: a deck of kind %d from %s to %s, %.0f above the road"), *Tag, int32(Deck.Kind), *Deck.A.ToCompactString(), *Deck.B.ToCompactString(), Floor - Z));
							}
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

				// Broad bridges and shelves of rock: firm on top, with headroom below
				for (const FDuckRegion::FDeck& Deck : Land->Decks)
				{
					const bool bShelf = Deck.Kind == FDuckRegion::EDeck::Shelf;
					if (Deck.Kind != FDuckRegion::EDeck::Land && !bShelf) continue;
					const FVector2D Along = FVector2D(Deck.B - Deck.A).GetSafeNormal(), Right(-Along.Y, Along.X);
					const UPrimitiveComponent* Rock = nullptr;
					for (UActorComponent* Part : Layout->GetComponents()) if (Part && Part->GetName().StartsWith(TEXT("Decks_"))) Rock = Cast<UPrimitiveComponent>(Part);
					if (!TestNotNull(Tag + TEXT(" bridges built"), Rock)) break;
					int32 Soft = 0, Tight = 0;
					for (double T = .06; T < .97; T += .1)
					{
						for (const double Side : {-.8, 0., .8})
						{
							const FVector2D XY = FVector2D(FMath::Lerp(Deck.A, Deck.B, T)) + Right * Side * Deck.Half;
							const double Z = Deck.HeightAt(T), Floor = FMath::Max(double(Layout->SampleGroundZ(XY, -1.e4f)), Land->Sea);
							FHitResult Hit;
							FCollisionQueryParams Simple(SCENE_QUERY_STAT(DuckTerrain), true);
							Soft += !const_cast<UPrimitiveComponent*>(Rock)->LineTraceComponent(Hit, FVector(XY, Z + 200.), FVector(XY, Z - 200.), Simple) || FMath::Abs(Hit.ImpactPoint.Z - Z) > 12.;
							// Rock and wall meet somewhere, but not above ground that somebody can walk on
							if (FMath::Abs(T - (bShelf ? 1. : .5)) > .2 || Floor < -900. || !Land->IsReachable(XY)) continue;
							if (!const_cast<UPrimitiveComponent*>(Rock)->LineTraceComponent(Hit, FVector(XY, Floor + 20.), FVector(XY, Z), Simple) || Hit.Distance >= 330.f) continue;
							++Tight;
							AddInfo(FString::Printf(TEXT("%s: %.0f of room at %.2f of the bridge, side %.1f"), *Tag, Hit.Distance, T, Side));
						}
					}
					if (Soft || Tight) AddError(FString::Printf(TEXT("%s bridge at %s: not firm in %d places, too low in %d"), *Tag, *Deck.A.ToCompactString(), Soft, Tight));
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
				// The cave through a block of rock is one as well: its roof was checked with the bridges
				for (const auto& Pass : Land->Ravines) Tunnels += Pass.bPass;
				TestTrue(Tag + TEXT(" tunnels built"), Tunnels >= 1);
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
						for (int32 Hub = 1; Hub < Points.Num(); ++Hub)
						{
							if (FVector::Dist2D(At.GetLocation(), Points[Hub]) >= 1000.) continue;
							++Crowding;
							AddInfo(FString::Printf(TEXT("%s: %s at %s in clearing %d"), *Tag, *Mesh->GetName(), *At.GetLocation().ToCompactString(), Hub));
						}
					}
				}
				TestEqual(Tag + TEXT(" scenery in the middle of clearings"), Crowding, 0);
				AddInfo(FString::Printf(TEXT("%s scenery %d, grass %d"), *Tag, Pieces, Layout->GrassISM->GetInstanceCount()));
				// As dense as 500 pieces on a round map, however much land this one has
				int32 Inside = 0, Round = 0;
				for (int32 I = 0; I < FDuckRegion::Grid * FDuckRegion::Grid; ++I)
				{
					const FVector2D XY = FDuckRegion::PointXY(I % FDuckRegion::Grid, I / FDuckRegion::Grid);
					Inside += Land->Inland(XY) > 0.;
					Round += (Chapter == 5 ? FDuckRegion::SquareRim - XY.GetAbsMax() : FDuckRegion::RoundRim - XY.Size()) > 0.;
				}
				const int32 Least = 500. * FMath::Min(1., double(Inside) / Round);
				TestTrue(Tag + FString::Printf(TEXT(" scenery count %d of %d"), Pieces, Least), Pieces >= Least && Pieces <= 9000);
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
			enum { Overview, Start, Mouth, Inside, Middle, Vista, Climb, High, Ravine, Rim, Bridge, Beneath, Outcrop, Hollow, Ruin, Shelf, Foot, Summit, Hall, Views };
			static const TCHAR* Names[] = {TEXT("over"), TEXT("start"), TEXT("mouth"), TEXT("cave"), TEXT("mid"), TEXT("vista"), TEXT("climb"), TEXT("high"),
				TEXT("ravine"), TEXT("rim"), TEXT("bridge"), TEXT("beneath"), TEXT("outcrop"), TEXT("hollow"), TEXT("ruin"), TEXT("shelf"), TEXT("foot"), TEXT("summit"), TEXT("hall")};
			for (int32 View = 0; View < Views; ++View)
			{
				// Four views of each map unless asked for all: every kind still shows up in every chapter
				if (!bAllShots && View != Overview && View != Climb && View != Ravine && View != 1 + Variant && View != (Variant ? int32(Start) : int32(Vista))) continue;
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
					else if (View == Climb && Land->Hills.ContainsByPredicate([](const auto& Hill) { return Hill.Radius > 0.; }))
					{
						// Up at the side with the ledges
						const auto* Hill = Land->Hills.FindByPredicate([](const auto& H) { return H.Radius > 0. && H.bPad; });
						if (!Hill) Hill = Land->Hills.FindByPredicate([](const auto& H) { return H.Radius > 0.; });
						const FVector2D Out = FVector2D(1., 0.).GetRotated(Hill->Face + 24.);
						Eye = Stand(Hill->At + Out * (Hill->Radius + 2900.), 420.);
						At = FVector(Hill->At, Hill->Top - 150.);
					}
					else if (View == Climb && Land->Decks.Num())
					{
						const auto* Isle = Land->Decks.FindByPredicate([](const auto& Deck) { return Deck.Kind == FDuckRegion::EDeck::Isle; });
						if (!Isle) Isle = &Land->Decks[0];
						const FVector2D Back = (FVector2D(Points[Points.Num() / 2]) - FVector2D(Isle->A)).GetSafeNormal();
						Eye = Isle->A + FVector(Back * (Isle->Half + 2300.), 900.);
						At = Isle->A;
					}
					else if (View == Rim && Land->Ravines.Num())
					{
						// Beside the bridge, over the edge
						const FDuckRegion::FRavine* Gorge = Land->Ravines.FindByPredicate([](const auto& R) { return R.Narrows.Num() > 0; });
						if (!Gorge) Gorge = &Land->Ravines[0];
						const double Narrow = Gorge->Narrows.Num() ? Gorge->Narrows[0] : .5 * Gorge->Length();
						const double From = Narrow > .5 * Gorge->Length() ? Narrow - 1700. : Narrow + 1700.;
						const FVector2D Mid = Gorge->At(From, Way);
						Eye = Stand(Mid + FVector2D(-Way.Y, Way.X) * (Gorge->Width(From, 1.) + 800.), 620.);
						At = FVector(Gorge->At(Narrow, Way), Gorge->FloorAt(Narrow) + 350.);
					}
					else if ((View == Ravine || View == Beneath) && Land->Ravines.Num())
					{
						// From above one end, or from the floor towards a bridge
						const FDuckRegion::FRavine* Gorge = Land->Ravines.FindByPredicate([](const auto& R) { return R.Narrows.Num() > 0; });
						if (!Gorge) Gorge = &Land->Ravines[0];
						const double Narrow = Gorge->Narrows.Num() ? Gorge->Narrows[0] : .5 * Gorge->Length();
						const double Back = View == Ravine ? 3000. : 1500.;
						const double From = Narrow > Back + 500. ? Narrow - Back : FMath::Min(Narrow + Back, Gorge->Length());
						Eye = Stand(Gorge->At(From, Way), View == Ravine ? 1500. : 250.);
						At = Stand(Gorge->At(Narrow, Way), View == Ravine ? 500. : 550.);
					}
					else if (View == Bridge && Land->Decks.ContainsByPredicate([](const auto& Deck) { return Deck.Kind == FDuckRegion::EDeck::Land; }))
					{
						const auto* Span = Land->Decks.FindByPredicate([](const auto& Deck) { return Deck.Kind == FDuckRegion::EDeck::Land; });
						const FVector2D Along = FVector2D(Span->B - Span->A).GetSafeNormal();
						Eye = Span->A + FVector(-Along * 900. + FVector2D(-Along.Y, Along.X) * 260., 330.);
						At = Span->B;
					}
					else if (View == Shelf && Land->Decks.ContainsByPredicate([](const auto& Deck) { return Deck.Kind == FDuckRegion::EDeck::Shelf; }))
					{
						const auto* Slab = Land->Decks.FindByPredicate([](const auto& Deck) { return Deck.Kind == FDuckRegion::EDeck::Shelf; });
						Eye = Stand(FVector2D(Slab->B) + FVector2D(Slab->B - Slab->A).GetSafeNormal().GetRotated(50.) * 2000., 200.);
						At = Slab->B - FVector(0., 0., 250.);
					}
					else if (View == Foot || View == Summit)
					{
						// Up from the lowest clearing, or down from the highest one
						int32 Low = 0, High = 0;
						for (int32 I = 1; I < Points.Num(); ++I)
						{
							if (Points[I].Z < Points[Low].Z) Low = I;
							if (Points[I].Z > Points[High].Z) High = I;
						}
						const FVector From = Points[View == Foot ? Low : High], To = Points[View == Foot ? High : Low];
						const FVector2D Look = FVector2D(To - From).GetSafeNormal();
						Eye = Stand(FVector2D(From) + Look * (View == Foot ? -900. : 1200.), View == Foot ? 700. : 1100.);
						At = FMath::Lerp(Eye, To, .5);
					}
					else if (View == Hall && Land->Blocks.Num())
					{
						const auto& Block = Land->Blocks[0];
						Eye = Stand(Block.At + Block.Way.GetRotated(78.) * (Block.Half + 2300.), 330.);
						At = FVector(Block.At, Block.Base + 500.);
					}
					else if (View == Outcrop || View == Hollow || View == Ruin)
					{
						// The widest one of its kind, from where its rock looks
						const auto Kind = View == Outcrop ? FDuckRegion::EPlace::Stone : View == Hollow ? FDuckRegion::EPlace::Hollow : FDuckRegion::EPlace::Ruin;
						const FDuckRegion::FPlace* Best = &Land->Places[0];
						for (const auto& Place : Land->Places) if (Place.Kind == Kind && (Best->Kind != Kind || Place.Room > Best->Room)) Best = &Place;
						const FVector2D Out = FVector2D(1., 0.).GetRotated(Best->Tilt + (View == Hollow ? 200. : 25.));
						Eye = Stand(Best->Heart + Out * 4200., 500.);
						Eye.Z = FMath::Max(Eye.Z, Best->Level + 900.);
						At = Stand(Best->Heart, 100.);
					}
					else if (View == High && Land->Perches.Num())
					{
						const FVector Perch = Land->Perches.Last().At;
						const FVector2D Look = -FVector2D(Perch).GetSafeNormal();
						Eye = Perch + FVector(-Look * 380., 330.);
						At = Eye + FVector(Look, -.14) * 1000.;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckSceneryTest, "Duck.Scenery",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Whatever stands higher than a knee within reach of the players stops them: swept on every map, walked into on some. */
bool FDuckSceneryTest::RunTest(const FString& Parameters)
{
	using namespace DuckTerrainQA;
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	if (GIsEditor || !Mode || !Mode->GetWorldBuilder() || World->GetNetMode() != NM_Standalone)
	{
		AddError(TEXT("Run in a fresh standalone arena game"));
		return false;
	}
	auto* Layout = const_cast<ADuckWorldBuilder*>(Mode->GetWorldBuilder());
	auto* PC = World->GetFirstPlayerController();
	Mode->StartSinglePlayerRun(0);
	Mode->ThreatDirector->SetDirectorPaused(true);

	struct FWalk { FVector From, Trunk; FString Name; TWeakObjectPtr<ADuckPlayerCharacter> Hero; double Closest = MAX_dbl; double Way = 0.; bool bPassed = false; };
	const TSharedRef<TArray<FWalk>> Walks = MakeShared<TArray<FWalk>>();
	const TSharedRef<double> Until = MakeShared<double>(0.);
	for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
	{
		for (int32 Variant = 0; Variant < FDuckRegion::NumVariants; ++Variant)
		{
			const FString Tag = FString::Printf(TEXT("%d-%d"), Chapter, Variant);
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
			{
				Mode->ThreatDirector->ClearAllNonBossEnemies();
				Layout->GenerateCampaignLayout(Chapter, SeedFor(Variant, 0));
				PC->GetPawn()->SetActorLocation(Layout->StageSpawnCenter, false, nullptr, ETeleportType::TeleportPhysics);
				return true;
			}));
			ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
			{
				const FVector Arena = Layout->BossArenaCenter;
				auto GroundAt = [&](const FVector& P)
				{
					if (!Layout->IsNearBossArena(P)) return P.Size2D() < Layout->GetPlayableStageRadius() ? double(Layout->SampleGroundZ(FVector2D(P), -1.e5f)) : -1.e5;
					return FVector::Dist2D(P, Arena) < ADuckWorldBuilder::BossFloorRadius ? Arena.Z - 140. : -1.e5;
				};
				TMap<FString, FIntPoint> Kinds;	// tried and open
				Walks->Reset();
				for (TActorIterator<AActor> It(World); It; ++It)
				{
					AActor* Actor = *It;
					if (Actor != Layout && !Actor->IsA<ADuckLootChest>() && !Actor->IsA<ADuckShop>() && !Actor->IsA<ADuckCraftingStation>() && !Actor->IsA<ADuckRiskShrine>()) continue;
					if (Actor->IsHidden()) continue;
					TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
					for (UStaticMeshComponent* Part : Parts)
					{
						const UStaticMesh* Mesh = Part->GetStaticMesh();
						if (!Mesh || !Part->IsVisible() || !Mesh->GetRenderData()) continue;
						// Ground cover, falling leaves and light are nothing to bump into
						if (Part == Layout->GrassISM || Part == Layout->WildflowersISM || Mesh->GetName() == TEXT("SM_LeafDrift") || Mesh->GetPathName().StartsWith(TEXT("/Engine/"))) continue;
						const FString Name = Mesh->GetName();
						// A jump pad is there to be stepped on
						if (Name == TEXT("SM_PortalRuneRing") || Name == TEXT("SM_JumpPad") || (Actor->IsA<ADuckShop>() && Part->GetName() != TEXT("Stall"))) continue;
						const bool bTree = Name.Contains(TEXT("Pine")) || Name.Contains(TEXT("Maple"));
						const auto& Points = Mesh->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
						const auto* Many = Cast<UInstancedStaticMeshComponent>(Part);
						const int32 Num = Many ? Many->GetInstanceCount() : 1;
						const FString Kind = Many ? Part->GetName() + TEXT(" ") + Name : Actor->GetClass()->GetName() + TEXT(" ") + Name;
						for (int32 N = 0; N < Num; N += FMath::Max(1, Num / 30))
						{
							FTransform At = Part->GetComponentTransform();
							if (Many) Many->GetInstanceTransform(N, At, true);
							// Three visible places at the height of a hero's body, or the trunk of a tree
							for (uint32 V = 0, Tested = 0; V < Points.GetNumVertices() && Tested < 3; V += FMath::Max<uint32>(1, Points.GetNumVertices() / 400))
							{
								FVector Spot = At.TransformPosition(FVector(Points.VertexPosition(V)));
								if (bTree) { Spot = At.GetLocation(); Spot.Z = GroundAt(Spot) + 90.; }
								double Ground = GroundAt(Spot);
								// A tree on a bridge is met on that floor, not in the ravine below
								double Floor;
								if ((bTree || Name.Contains(TEXT("Tree"))) && Layout->GetRegion()->FindDeck(FVector2D(Spot), At.GetLocation().Z, 100., Floor) && At.GetLocation().Z > Floor - 100.)
								{
									Ground = Floor;
									if (bTree) Spot.Z = Floor + 90.;
								}
								if (Ground < ADuckWorldBuilder::FallRescueZ || Spot.Z < Ground + 55. || Spot.Z > Ground + 150.) continue;
								FVector Out = (Spot - At.GetLocation()).GetSafeNormal2D();
								if (Out.IsNearlyZero()) Out = FVector::ForwardVector;
								// Well outside, or the sweep would begin inside a big rock and miss its skin
								const double Clear = 260. + Mesh->GetBounds().BoxExtent.Size2D() * At.GetScale3D().GetMax();
								const FVector Body(0., 0., Ground + 25. + 92. - Spot.Z);
								TArray<FHitResult> Hits;
								World->SweepMultiByObjectType(Hits, Spot + Body + Out * Clear, Spot + Body, FQuat::Identity, FCollisionObjectQueryParams(FCollisionObjectQueryParams::AllObjects),
									FCollisionShape::MakeCapsule(42.f, 92.f), FCollisionQueryParams(SCENE_QUERY_STAT(DuckScenery), false));
								const bool bStops = Hits.ContainsByPredicate([&](const FHitResult& Hit)
								{
									const auto* Struck = Hit.GetComponent();
									return Struck && (Many ? Struck == Part && Hit.Item == N : Hit.GetActor() == Actor) && Struck->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
								});
								FIntPoint& Count = Kinds.FindOrAdd(Kind);
								++Count.X;
								if (!bStops && ++Count.Y <= 2) AddInfo(FString::Printf(TEXT("%s: %s lets a body through at %s"), *Tag, *Kind, *Spot.ToCompactString()));
								++Tested;
								if (bTree) break;
							}
							// A real hero walks at one or two of each kind from level ground close by
							if (Variant == 0 && Many && Walks->Num() < 40 && At.GetLocation().Z > ADuckWorldBuilder::MinLandZ && At.GetLocation().Z < GroundAt(At.GetLocation()) + 100.	// not the teeth of a cave
								&& Walks->FilterByPredicate([&](const FWalk& W) { return W.Name == Kind; }).Num() < 2 && (bTree || Name.Contains(TEXT("Votive")) || Name.Contains(TEXT("Pillar")) || Name.Contains(TEXT("Obelisk")) || Name.Contains(TEXT("Spire")) || Name.Contains(TEXT("Crag")) || Name.Contains(TEXT("Basalt"))))
							{
								const FVector Trunk = At.GetLocation();
								const double Wide = bTree ? 0. : Mesh->GetBounds().BoxExtent.Size2D() * At.GetScale3D().X;
								for (int32 Turn = 0; Turn < 12; ++Turn)
								{
									const FVector Way = FRotator(0., Turn * 30., 0.).Vector();
									FVector From = Trunk + Way * (230. + Wide);
									From.Z = GroundAt(From);
									bool bLevel = From.Z > ADuckWorldBuilder::MinLandZ && Wide < 700.;
									for (double D = 0.; D < 230. + Wide && bLevel; D += 60.) bLevel &= FMath::Abs(GroundAt(Trunk + Way * D) - From.Z) < 50. + D * .5;
									if (!bLevel || World->OverlapAnyTestByObjectType(From + FVector(0., 0., 130.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(44.f, 92.f))) continue;
									FWalk& Walk = Walks->AddDefaulted_GetRef();
									Walk.From = From;
									Walk.Trunk = Trunk;
									Walk.Name = Kind;
									break;
								}
							}
						}
					}
				}
				int32 Tried = 0;
				for (const auto& [Kind, Count] : Kinds)
				{
					Tried += Count.X;
					TestEqual(FString::Printf(TEXT("%s: %s, open places of %d"), *Tag, *Kind, Count.X), Count.Y, 0);
				}
				TestTrue(Tag + FString::Printf(TEXT(" kinds %d, places %d"), Kinds.Num(), Tried), Kinds.Num() >= 6 && Tried >= 200);
				AddInfo(Tag + FString::Printf(TEXT(" kinds %d, places %d, walks %d"), Kinds.Num(), Tried, Walks->Num()));
				for (FWalk& Walk : *Walks)
				{
					FActorSpawnParameters Params;
					Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					auto* Hero = World->SpawnActor<ADuckPlayerCharacter>(PC->GetPawn()->GetClass(), Walk.From + FVector(0., 0., 100.), FRotator::ZeroRotator, Params);
					Hero->GetCharacterMovement()->bRunPhysicsWithNoController = true;
					Hero->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
					Hero->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
					Walk.Hero = Hero;
				}
				*Until = World->GetTimeSeconds() + 2.;
			}, .1f));
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
			{
				if (Walks->IsEmpty()) return true;
				for (FWalk& Walk : *Walks)
				{
					auto* Hero = Walk.Hero.Get();
					if (!Hero) continue;
					const FVector Way = (Walk.Trunk - Walk.From).GetSafeNormal2D();
					const FVector Off = Hero->GetActorLocation() - Walk.Trunk;
					Walk.Way = FMath::Max(Walk.Way, FVector::Dist2D(Hero->GetActorLocation(), Walk.From));
					// Sliding past the side is fine, standing in the middle is not
					Walk.Closest = FMath::Min(Walk.Closest, Off.Size2D());
					Walk.bPassed |= Off.Size2D() < 30. && Off.Z < 260.;
					Hero->AddMovementInput(Way);
				}
				if (World->GetTimeSeconds() < *Until) return false;
				for (FWalk& Walk : *Walks)
				{
					TestFalse(FString::Printf(TEXT("%s: a hero walks into %s at %s (%.0f from its middle)"), *Tag, *Walk.Name, *Walk.Trunk.ToCompactString(), Walk.Closest), Walk.bPassed);
					TestTrue(FString::Printf(TEXT("%s: the hero at %s walks (%.0f)"), *Tag, *Walk.Name, Walk.Way), Walk.Way > 40.);
					if (auto* Hero = Walk.Hero.Get()) Hero->Destroy();
				}
				Walks->Reset();
				return true;
			}));
		}
	}
	return true;
}
#endif
