#include "Stage/DuckWorldBuilder.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckLandscapeMesh.h"
#include "Stage/DuckStageSurface.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace DuckDistrict
{
	TAutoConsoleVariable<int32> LayoutVariant(TEXT("Duck.LayoutVariant"), -1,
		TEXT("Test maps with this layout: 0, 1 or 2, see Docs/MAPS.md. -1 leaves it to the seed."));

	void BuildGround(const FDuckRegion& Land, FSurface (&Out)[Count])
	{
		constexpr int32 Grid = FDuckRegion::Grid;
		// The face of a ledge is one square wide and hardly shows in the smooth light of its corners: ask the squares too
		TArray<float> Face;
		Face.Init(1.f, Grid * Grid);
		for (int32 I = 0; I < Grid * (Grid - 1); ++I)
		{
			if (I % Grid == Grid - 1) continue;
			const float A = Land.Height[I], B = Land.Height[I + 1], C = Land.Height[I + Grid], P = Land.Height[I + Grid + 1];
			const float Rise = .5f * (FMath::Square(B - A) + FMath::Square(P - C) + FMath::Square(C - A) + FMath::Square(P - B));
			const float Up = FMath::InvSqrt(1.f + Rise / FMath::Square(float(FDuckRegion::Pitch)));
			for (const int32 K : {I, I + 1, I + Grid, I + Grid + 1}) Face[K] = FMath::Min(Face[K], Up);
		}
		auto At = [&Land, &Face](int32 X, int32 Y)
		{
			const int32 I = Y * Grid + X;
			const FVector N(Land.Normal[I]);
			// Roads and level clearings stay paved. Bare rock starts where nobody can walk.
			return FCorner{FVector(FDuckRegion::PointXY(X, Y), Land.Height[I]), N, .755 - .5 * (N.Z + Face[I]), Land.Lane[I]};
		};
		for (FSurface& S : Out) S.Shared.Init(INDEX_NONE, Grid * Grid);
		for (int32 Y = 0; Y + 1 < Grid; ++Y)
		{
			for (int32 X = 0; X + 1 < Grid; ++X)
			{
				const FCorner A = At(X, Y), B = At(X + 1, Y), C = At(X, Y + 1), P = At(X + 1, Y + 1);
				const int32 I = Y * Grid + X;
				const bool bFlip = Land.IsFlipped(I);
				const FCorner* Half[2][3] = {{&A, &B, bFlip ? &C : &P}, {bFlip ? &B : &A, &P, &C}};
				const int32 Index[2][3] = {{I, I + 1, bFlip ? I + Grid : I + Grid + 1}, {bFlip ? I + 1 : I, I + Grid + 1, I + Grid}};
				for (int32 K = 0; K < 2; ++K)
				{
					const FCorner& U = *Half[K][0];
					const FCorner& V = *Half[K][1];
					const FCorner& W = *Half[K][2];
					if (!Land.HasTriangle(U.P.Z, V.P.Z, W.P.Z)) continue;
					if (Land.Chapter == 5)
					{
						// Masonry: every block keeps its own flat faces and sharp edges
						const FVector N = ((V.P - U.P) ^ (W.P - U.P)).GetSafeNormal();
						const bool bRoad = U.Lane + V.Lane + W.Lane > 0.;
						if (N.Z < .8) Out[Rock].Triangle(U, V, W, 1.);
						else Out[bRoad ? Lane : Ground].Triangle(U, V, W, .75);
						continue;
					}
					const int32 Walls = (U.Wall >= 0.) + (V.Wall >= 0.) + (W.Wall >= 0.);
					const int32 Lanes = (U.Lane >= 0.) + (V.Lane >= 0.) + (W.Lane >= 0.);
					if (Walls == 0 && (Lanes == 0 || Lanes == 3))
					{
						// Most of the land: share the grid's own vertices
						FSurface& S = Out[Lanes ? Lane : Ground];
						int32 Corner[3];
						for (int32 J = 0; J < 3; ++J)
						{
							int32& Slot = S.Shared[Index[K][J]];
							if (Slot == INDEX_NONE) Slot = S.Add(Half[K][J]->P, Half[K][J]->N);
							Corner[J] = Slot;
						}
						S.Faces.Append({Corner[0], Corner[2], Corner[1]});
						continue;
					}
					const FShape Whole = {U, V, W};
					Fan(Out[Rock], Walls == 3 ? Whole : Clip(Whole, &FCorner::Wall, 1.), .55);
					if (Walls == 3) continue;
					const FShape Soft = Clip(Whole, &FCorner::Wall, -1.);
					Fan(Out[Lane], Clip(Soft, &FCorner::Lane, 1.), 0.);
					Fan(Out[Ground], Clip(Soft, &FCorner::Lane, -1.), 0.);
				}
			}
		}
	}

	/** The roof over a cut in the mountain: a rough vault, the hill above it and two rocky mouths */
	void BuildCave(const FDuckRegion& Land, const FDuckRegion::FCave& Cave, FSurface& Out)
	{
		const bool bKeep = Land.Chapter == 5;
		const double Rough = bKeep ? 0. : 1.;
		const double Inner = Cave.HalfWidth + (bKeep ? 260. : 560.);
		const double Outer = Cave.bArch ? Inner + 260. : bKeep ? 1500. : 2000.;
		const double Length = Cave.To - Cave.From;
		const int32 Rows = FMath::Max(3, FMath::CeilToInt32(Length / 150.));
		constexpr int32 Half = 14, Columns = Half * 2;
		FVector2D Way;
		Land.AlongLink(Cave.Link, 0., Way);
		const FVector2D Right(-Way.Y, Way.X);
		auto Place = [&](double S, double V) { return Land.AlongLink(Cave.Link, S, Way) + Right * V; };
		// More columns over the opening than over the hill
		auto Across = [&](int32 I)
		{
			const double T = double(I - Half) / Half;
			const double A = FMath::Abs(T);
			return FMath::Sign(T) * (A < .72 ? Inner * A / .72 : FMath::Lerp(Inner, Outer, (A - .72) / .28));
		};
		auto Floor = [&](double S) { return double(Land.Sample(Land.Height, Place(S, 0.))); };
		auto Vault = [&](double S, double V)
		{
			const double X = FMath::Min(1., FMath::Abs(V) / Inner);
			const double Shape = bKeep ? 1. - FMath::Pow(X, 2.4) : FMath::Sqrt(1. - X * X);
			const FVector2D XY = Place(S, V);
			const double Bumps = 110. * FMath::PerlinNoise2D(XY / 330.) + 90. * FMath::PerlinNoise2D(XY / 900. + FVector2D(31.7, 8.2));
			return Floor(S) + (Cave.Height + Rough * Bumps) * Shape - 90. * X * X;
		};
		auto Hill = [&](double S, double V)
		{
			const FVector2D XY = Place(S, V);
			const double E = FMath::Abs(V) / Outer;
			const double Left = Land.Sample(Land.Height, Place(S, -Outer)), Other = Land.Sample(Land.Height, Place(S, Outer));
			double Z = FMath::Lerp(Left, Other, .5 + .5 * V / Outer);
			const double Over = Floor(S) + Cave.Height;
			if (Cave.bArch) Z = FMath::Lerp(Over + 330. + Rough * 170. * FMath::PerlinNoise2D(XY / 420.), FMath::Min(Z, Over + 700.), E * E * E);
			else if (bKeep) Z = FMath::Min(Z, Over + 520.);
			else Z = FMath::Min(Z, Over + 1500.) + 330. * FMath::PerlinNoise2D(XY / 760.) * (1. - E) + 120. * FMath::PerlinNoise2D(XY / 260.) * (1. - E);
			Z = FMath::Max(Z, Vault(S, V) + FMath::Lerp(300., 120., E));
			return Z - 260. * FMath::Square(FMath::Clamp((E - .8) / .2, 0., 1.));
		};
		const double Lean = Cave.bArch ? 90. : bKeep ? 0. : 380.;
		auto Inside = [&](int32 U, int32 V) { const double S = Cave.From + Length * U / Rows, X = Across(V); return FVector(Place(S, X), Vault(S, X)); };
		auto Above = [&](int32 U, int32 V)
		{
			const double S = FMath::Lerp(Cave.From + Lean, Cave.To - Lean, double(U) / Rows), X = Across(V);
			return FVector(Place(S, X), Hill(S, X));
		};
		// Sides are chosen so that each sheet faces the open air
		Sheet(Out, Rows, Columns, .45, [&](int32 U, int32 V) { return Inside(U, Columns - V); });
		Sheet(Out, Rows, Columns, .45, [&](int32 U, int32 V) { return Above(U, V); });
		for (int32 End = 0; End < 2; ++End)
		{
			const int32 U = End ? Rows : 0;
			constexpr int32 Bands = 4;
			Sheet(Out, Bands, Columns, .6, [&](int32 K, int32 V)
			{
				const int32 Column = End ? Columns - V : V;
				const double T = double(K) / Bands;
				FVector P = FMath::Lerp(Inside(U, Column), Above(U, Column), T);
				if (K > 0 && K < Bands && !bKeep)
				{
					const double Push = 130. * FMath::PerlinNoise2D(FVector2D(P.Z / 300., (P.X + P.Y) / 300.)) - 160. * FMath::Sin(T * UE_DOUBLE_PI);
					P += FVector(Way, 0.) * (End ? -Push : Push);
				}
				return P;
			});
		}
	}

	const TCHAR* SurfaceMaterial(int32 Chapter, int32 Section)
	{
		static constexpr const TCHAR* Paths[5][Count] = {
			{TEXT("/Game/Duck/Materials/Highlands/MI_Meadow.MI_Meadow"), TEXT("/Game/Duck/Materials/Highlands/MI_Trail.MI_Trail"),
				TEXT("/Game/Duck/Materials/Highlands/MI_Cliff.MI_Cliff"), nullptr},
			{TEXT("/Game/Duck/Materials/Campaign/MI_MireSnow.MI_MireSnow"), TEXT("/Game/Duck/Materials/Campaign/MI_MireIce.MI_MireIce"),
				TEXT("/Game/Duck/Materials/Campaign/MI_MireCliff.MI_MireCliff"), TEXT("/Game/Duck/Materials/Campaign/MI_MireIce.MI_MireIce")},
			{TEXT("/Game/Duck/Materials/Campaign/MI_MoonGround.MI_MoonGround"), TEXT("/Game/Duck/Materials/Campaign/MI_MoonBridge.MI_MoonBridge"),
				TEXT("/Game/Duck/Materials/Campaign/MI_MoonCliff.MI_MoonCliff"), TEXT("/Game/Duck/Materials/Campaign/MI_MoonFar.MI_MoonFar")},
			{TEXT("/Game/Duck/Materials/Campaign/MI_CalderaAsh.MI_CalderaAsh"), TEXT("/Game/Duck/Materials/Campaign/MI_CalderaRoad.MI_CalderaRoad"),
				TEXT("/Game/Duck/Materials/Campaign/MI_CalderaCliff.MI_CalderaCliff"), TEXT("/Game/Duck/Materials/Campaign/MI_CalderaLava.MI_CalderaLava")},
			{TEXT("/Game/Duck/Materials/Campaign/MI_SpireFlagstone.MI_SpireFlagstone"), TEXT("/Game/Duck/Materials/Campaign/MI_SpireCarpet.MI_SpireCarpet"),
				TEXT("/Game/Duck/Materials/Campaign/MI_SpireWall.MI_SpireWall"), TEXT("/Game/Duck/Materials/Campaign/MI_SpireFar.MI_SpireFar")},
		};
		return Paths[FMath::Clamp(Chapter, 1, 5) - 1][Section];
	}
}

int32 ADuckWorldBuilder::PickLayoutSeed(int32 Seed)
{
	// Clients read the variant from the replicated seed, so step on to a seed that has it
	const int32 Wanted = DuckDistrict::LayoutVariant.GetValueOnGameThread();
	while (Wanted >= 0 && FDuckRegion::VariantOf(Seed) != Wanted % FDuckRegion::NumVariants) Seed = Seed == MAX_int32 ? 1 : Seed + 1;
	return Seed;
}

UDuckLandscapeMesh* ADuckWorldBuilder::AddLandscape(const FName& Name)
{
	// Named after chapter and seed: a stable movement base on every machine
	UDuckLandscapeMesh* Mesh = NewObject<UDuckLandscapeMesh>(this, Name);
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionObjectType(ECC_WorldStatic);
	Mesh->SetCollisionResponseToAllChannels(ECR_Block);
	Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Mesh->bUseAsyncCooking = false;
	Mesh->SetNetAddressable();
	Mesh->SetCastShadow(true);
	Mesh->RegisterComponent();
	return Mesh;
}

void ADuckWorldBuilder::BuildDistricts(int32 Seed, FVector2D& Start, FVector2D& End, FRotator& Exit)
{
	using namespace DuckDistrict;
	const double Began = FPlatformTime::Seconds();
	Region = MakeShared<FDuckRegion>();
	if (bWild) Region->BuildRock(Chapter, Seed);
	else Region->Build(Chapter, Seed);
	for (const FVector& Hub : Region->Hubs)
	{
		ensureMsgf(Region->IsReachable(FVector2D(Hub)), TEXT("Stage %d seed %d: the clearing at %s cannot be reached"), Chapter, Seed, *Hub.ToCompactString());
	}
	const double Shaped = FPlatformTime::Seconds();

	Districts = Region->Hubs;
	Spans = Region->Links;
	for (const FIntPoint Link : Spans) Crossings.Add((Districts[Link.X] + Districts[Link.Y]) * .5);
	Start = FVector2D(Districts[0]);
	End = FVector2D(Districts.Last());
	auto Beyond = [this](const FIntPoint& Link, int32 Hub) { return Districts[Link.X == Hub ? Link.Y : Link.X]; };
	SpawnFacingRotation = (Beyond(Spans[Region->FirstLink], 0) - Districts[0]).GetSafeNormal2D().Rotation();
	SpawnArchLocation = Districts[0] + SpawnFacingRotation.Vector() * 880.;
	const int32 Rift = Districts.Num() - 1;
	for (const FIntPoint& Link : Spans)
	{
		if (Link.X == Rift || Link.Y == Rift) Exit = (Beyond(Link, Rift) - Districts[Rift]).GetSafeNormal2D().Rotation();
	}
	if (Region->Rock)
	{
		SpawnFacingRotation = FVector(Region->Leads[0], 0.).Rotation();
		SpawnArchLocation = Districts[0] + SpawnFacingRotation.Vector() * 880.;
		// Neither of its pillars may stand in the mouth of another road that leaves here
		const FVector Side = FVector::UpVector ^ SpawnFacingRotation.Vector();
		bool bFree = false;
		for (const double Off : {0., 120., -120., 240., -240.})	// two roads close together share its opening
		{
			for (const double Away : {880., 960., 800., 1040., 1120., 720., 1200.})
			{
				const FVector Arch = Districts[0] + SpawnFacingRotation.Vector() * Away + Side * Off;
				// 3.7 x 3.2 m each, 5.5 m out, and a body has to pass
				if (Region->RoadAt(Arch - Side * 550.) < 270. || Region->RoadAt(Arch + Side * 550.) < 270.) continue;
				if (Off != 0. || Away != 880.) UE_LOG(LogTemp, Log, TEXT("Stage %d seed %d: the first gate stands %.0f away and %.0f aside"), Chapter, Seed, Away, Off);
				SpawnArchLocation = Arch;
				bFree = true;
				break;
			}
			if (bFree) break;
		}
		if (!bFree) UE_LOG(LogTemp, Log, TEXT("Stage %d seed %d: no free place for the first gate"), Chapter, Seed);
		Exit = FVector(Region->Leads[1], 0.).Rotation();
	}

	FSurface Surfaces[Count];
	if (Region->Rock) BuildRockGround(*Region, Surfaces);
	else BuildGround(*Region, Surfaces);
	const double Sea = Region->Sea;
	constexpr double Far = 60000.;
	for (int32 X = 0; X < 8; ++X)
	{
		for (int32 Y = 0; Y < 8 && Chapter != 1; ++Y)
		{
			const FVector A((X / 4. - 1.) * Far, (Y / 4. - 1.) * Far, Sea);
			const FVector DX(Far / 4., 0., 0.), DY(0., Far / 4., 0.), Up = FVector::UpVector;
			Surfaces[Water].Triangle({A, Up, 0., 0.}, {A + DX, Up, 0., 0.}, {A + DX + DY, Up, 0., 0.}, 0.);
			Surfaces[Water].Triangle({A, Up, 0., 0.}, {A + DX + DY, Up, 0., 0.}, {A + DY, Up, 0., 0.}, 0.);
		}
	}

	LandscapeMesh = AddLandscape(*FString::Printf(TEXT("Landscape_%d_%d"), Chapter, Seed));
	CaveMesh = AddLandscape(*FString::Printf(TEXT("Caves_%d_%d"), Chapter, Seed));
	FSurface Roofs;
	for (const FDuckRegion::FCave& Cave : Region->Caves) BuildCave(*Region, Cave, Roofs);
	if (Roofs.Faces.Num()) Roofs.Emit(CaveMesh, 0, true);

	UMaterialInterface* Fallback = LoadOptionalMaterial(TEXT("/Game/Duck/Materials/M_DuckStylizedGround.M_DuckStylizedGround"));
	auto Paint = [&](UProceduralMeshComponent* Mesh, int32 Section, int32 Kind)
	{
		if (GetNetMode() == NM_DedicatedServer) return;
		UMaterialInterface* Material = LoadOptionalMaterial(SurfaceMaterial(Chapter, Kind));
		Mesh->SetMaterial(Section, Material ? Material : Fallback);
	};
	for (int32 I = Count - 1; I >= 0; --I)
	{
		if (Surfaces[I].Vertices.IsEmpty() || (I == Water && GetNetMode() == NM_DedicatedServer)) continue;
		Surfaces[I].Emit(LandscapeMesh, I, false);
		Paint(LandscapeMesh, I, I);
	}
	// Every section with collision cooks all of them again. So once, when they are all there.
	for (const int32 I : {Ground, Lane, Rock}) if (FProcMeshSection* Section = LandscapeMesh->GetProcMeshSection(I)) Section->bEnableCollision = Section->ProcIndexBuffer.Num() > 0;
	LandscapeMesh->ClearCollisionConvexMeshes();
	Paint(CaveMesh, 0, Rock);
	// These surfaces are seen from kilometres away: coarser grain hides the repeats
	if (GetNetMode() != NM_DedicatedServer)
	{
		auto Coarsen = [&](int32 Kind, float Factor, float Bright = 1.f)
		{
			UMaterialInterface* Base = LandscapeMesh->GetMaterial(Kind);
			float Tile = 0.f;
			if (!Base || !Base->GetScalarParameterValue(FName(TEXT("TileCM")), Tile)) return;
			UMaterialInstanceDynamic* Coarse = UMaterialInstanceDynamic::Create(Base, this);
			Coarse->SetScalarParameterValue(TEXT("TileCM"), Tile * Factor);
			FLinearColor Tint;
			if (Bright != 1.f && Base->GetVectorParameterValue(FName(TEXT("Tint")), Tint)) Coarse->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Tint.R * Bright, Tint.G * Bright, Tint.B * Bright, Tint.A));
			// Dark basalt against the glowing ash
			if (Chapter == 4 && Kind == Rock) Coarse->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.075f, .066f, .074f));
			LandscapeMesh->SetMaterial(Kind, Coarse);
			if (Kind == Rock) CaveMesh->SetMaterial(0, Coarse);
		};
		// Overhangs keep the sky off the walls below them
		Coarsen(Rock, Chapter == 5 ? 1.35f : 2.2f, !Region->Rock ? 1.f : Chapter == 2 ? 1.25f : Chapter == 4 ? 1.f : 1.6f);
		if (Chapter == 2 || Chapter == 4) Coarsen(Water, 3.2f);
		// Far below the islands there is only the night
		if (Chapter == 3 && Region->Rock)
		{
			Coarsen(Water, 6.f);
			if (auto* Night = Cast<UMaterialInstanceDynamic>(LandscapeMesh->GetMaterial(Water))) Night->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.022f, .009f, .06f));
		}
	}
	BuildDecks(Seed);
	const double Meshed = FPlatformTime::Seconds();
	DressRegion(Seed);
	UE_LOG(LogTemp, Display, TEXT("Stage land %d variant %d outline %d seed %d draw %d: shape %.0f ms, mesh %.0f ms, scenery %.0f ms, %d corners, %d caves"),
		Chapter, Region->Variant, Region->Outline, Seed, Region->Draws, (Shaped - Began) * 1000., (Meshed - Shaped) * 1000., (FPlatformTime::Seconds() - Meshed) * 1000.,
		Surfaces[Ground].Vertices.Num() + Surfaces[Lane].Vertices.Num() + Surfaces[Rock].Vertices.Num(), Region->Caves.Num());
}

// Routes run on the server's existing steering probe interval. Normal combat
// steering keeps working wherever the straight way is open.
FVector ADuckWorldBuilder::FollowDistricts(FVector Origin, FVector Target, FVector Desired) const
{
	if (!Region || Spans.IsEmpty() || IsNearBossArena(Origin) || Desired.IsNearlyZero()) return FVector::ZeroVector;
	if (Region->Rock)
	{
		FVector Place;
		return Region->StepToward(Origin - FVector(0., 0., 90.), Target, Place) ? (Place - Origin).GetSafeNormal2D() : FVector::ZeroVector;
	}
	const FVector2D Here(Origin), Goal(Target);
	auto Head = [&](const FVector2D& To) { return FVector(To - Here, 0.).GetSafeNormal(); };
	const bool bNear = FVector2D::Distance(Here, Goal) < 4500.;
	if (bNear && Region->CanWalk(Here, Goal))
	{
		// Strafing and circling must not lead over a rim either
		return Region->CanWalk(Here, Here + FVector2D(Desired) * 390.) ? FVector::ZeroVector : Head(Goal);
	}

	FVector2D Next;
	if (!Region->StepToward(Here, Goal, Next)) return FVector::ZeroVector;
	return Head(FVector2D::Distance(Next, Here) > 30. ? Next : Goal);
}
