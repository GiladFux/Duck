#include "Async/ParallelFor.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckRock.h"
#include "Stage/DuckStageSurface.h"

/* Paints the skin of the rock: what grows under the sky, trails and cave floors, and bare stone wherever nobody can walk. */
namespace DuckDistrict
{
	namespace
	{
		struct FStretch { FVector A, B; double Lane; };

		/** The trails, sorted by squares of 8 m */
		struct FTrails
		{
			static constexpr double Wide = 8.;
			static constexpr int32 Side = 71;
			TArray<FStretch> All;
			TArray<TArray<int32>> Near;

			explicit FTrails(const FDuckRock& Land)
			{
				Near.SetNum(Side * Side);
				for (const FDuckRock::FWay& Way : Land.Ways)
				{
					for (int32 I = 1; I < Way.Line.Num(); ++I)
					{
						const FStretch S = {Way.Line[I - 1], Way.Line[I], Way.Lane};
						const int32 New = All.Add(S);
						const double Out = Way.Lane + 3.;
						const FIntPoint Min = Square(FMath::Min(S.A.X, S.B.X) - Out, FMath::Min(S.A.Y, S.B.Y) - Out), Max = Square(FMath::Max(S.A.X, S.B.X) + Out, FMath::Max(S.A.Y, S.B.Y) + Out);
						for (int32 Y = Min.Y; Y <= Max.Y; ++Y) for (int32 X = Min.X; X <= Max.X; ++X) Near[Y * Side + X].Add(New);
					}
				}
			}
			static FIntPoint Square(double X, double Y)
			{
				return FIntPoint(FMath::Clamp(FMath::FloorToInt32(X / Wide) + Side / 2, 0, Side - 1), FMath::Clamp(FMath::FloorToInt32(Y / Wide) + Side / 2, 0, Side - 1));
			}
			/** Metres inside the closest trail on this level, or below zero */
			double Inside(const FVector& P) const
			{
				double Best = -3.;
				const FIntPoint At = Square(P.X, P.Y);
				for (const int32 I : Near[At.Y * Side + At.X])
				{
					const FStretch& S = All[I];
					const FVector2D D(S.B - S.A), Off(P - S.A);
					const double T = FMath::Clamp((Off | D) / FMath::Max(D.SizeSquared(), .01), 0., 1.);
					if (FMath::Abs(FMath::Lerp(S.A.Z, S.B.Z, T) - P.Z) < 2.6) Best = FMath::Max(Best, S.Lane - (Off - D * T).Size());
				}
				return Best;
			}
		};

		/** Share of the sky that stone hides */
		double Shade(const FDuckRock& Land, const FVector& P)
		{
			static const FVector Ways[] = {FVector(0., 0., 1.), FVector(.5, 0., .86), FVector(-.5, 0., .86), FVector(0., .5, .86), FVector(0., -.5, .86)};
			int32 Hidden = 0;
			for (const FVector& Way : Ways)
			{
				for (double Far = 2.5; Far < 44.;)
				{
					const double D = Land.Solid(P + Way * Far);
					if (D < 0.) { ++Hidden; break; }
					Far += FMath::Max(1.5, .9 * D);
				}
			}
			return Hidden / 5.;
		}
	}

	void BuildRockGround(const FDuckRegion& Region, FSurface (&Out)[Count])
	{
		const FDuckRock& Land = *Region.Rock;
		const FTrails Trails(Land);
		const bool bCity = Land.Chapter == 5;
		const int32 Num = Land.Points.Num();
		TArray<FCorner> Corners;
		Corners.SetNumUninitialized(Num);
		constexpr int32 Batch = 2048;
		ParallelFor(FMath::DivideAndRoundUp(Num, Batch), [&](int32 Job)
		{
			for (int32 I = Job * Batch; I < FMath::Min(Num, (Job + 1) * Batch); ++I)
			{
				FCorner& C = Corners[I];
				C.P = FVector(Land.Points[I]);
				C.N = FVector(Land.Normals[I]);
				C.Wall = .755 - C.N.Z;
				C.Lane = -300.;
				if (C.N.Z < .55) continue;
				const FVector P = C.P * .01;
				// Its edges are worn
				C.Lane = 100. * Trails.Inside(P) + (bCity ? 0. : 60. * FDuckRock::Noise(FVector2D(P) / 3.4, Land.Seed + 71));
				// No grass where the sky does not reach
				if (!bCity) C.Lane = FMath::Max(C.Lane, 500. * (Shade(Land, P) - .5) + 70. * FDuckRock::Noise(FVector2D(P) / 5., Land.Seed + 72));
				for (const FDuckRock::FHall& Lake : Land.Lakes)
				{
					if (FMath::Abs(P.Z - Lake.At.Z) < .35 && FVector2D::Distance(FVector2D(P), FVector2D(Lake.At)) < Lake.Radius * 1.6) C.Lane = FMath::Max(C.Lane, 1000. * (C.N.Z - .985));
				}
			}
		});
		const double Drowned = Land.Chapter == 3 ? -1.e9 : Region.Sea - 700.;
		for (FSurface& S : Out) S.Shared.Init(INDEX_NONE, Num);
		for (int32 T = 0; T < Land.Faces.Num(); T += 3)
		{
			const int32* Index = &Land.Faces[T];
			const FCorner &U = Corners[Index[0]], &V = Corners[Index[1]], &W = Corners[Index[2]];
			if (FMath::Max3(U.P.Z, V.P.Z, W.P.Z) < Drowned) continue;
			if (bCity)
			{
				// Masonry: every block keeps its own flat faces and sharp edges
				const FVector N = ((V.P - U.P) ^ (W.P - U.P)).GetSafeNormal();
				if (N.Z < .78)
				{
					Out[Rock].Triangle(U, V, W, .9);
					continue;
				}
				// The carpet has straight edges all the same
				const FShape Slab = {U, V, W};
				Fan(Out[Lane], Clip(Slab, &FCorner::Lane, 1.), .75);
				Fan(Out[Ground], Clip(Slab, &FCorner::Lane, -1.), .75);
				continue;
			}
			const int32 Walls = (U.Wall >= 0.) + (V.Wall >= 0.) + (W.Wall >= 0.);
			const int32 Lanes = (U.Lane >= 0.) + (V.Lane >= 0.) + (W.Lane >= 0.);
			if (Walls == 0 && (Lanes == 0 || Lanes == 3))
			{
				FSurface& S = Out[Lanes ? Lane : Ground];
				int32 Corner[3];
				for (int32 J = 0; J < 3; ++J)
				{
					int32& Slot = S.Shared[Index[J]];
					if (Slot == INDEX_NONE) Slot = S.Add(Corners[Index[J]].P, Corners[Index[J]].N);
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
