#pragma once

#include "CoreMinimal.h"

namespace DuckStageLandmarks
{
	// SM_StageTerrain, Tools/blender/build_wukong_world_assets.py. The Y-up
	// GLB stores Blender Y as -Z, which Interchange imports as Unreal Y.
	inline const FVector2D Clearings[] = {
		{-10440., 8640.}, {-2880., -1800.}, {1440., -13320.}, {11520., -9000.},
		{14040., 2880.}, {-2520., 13680.}, {-12240., -8280.}, {9000., 11880.}
	};
	inline constexpr int32 NumClearings = UE_ARRAY_COUNT(Clearings);

	// The opening four processions frame the Great Tree or its outer court.
	// Later journeys include coast roads and the opposite approach to the hub.
	struct FJourney { int32 Start, Rift; };
	inline constexpr FJourney Journeys[] = {
		{0,3}, {6,3}, {5,2}, {4,2},
		{0,6}, {0,7}, {5,4}, {5,6}, {7,3}, {7,0},
		{4,1}, {4,0}, {6,4}, {6,0}, {0,2}, {5,3}
	};
	inline constexpr int32 OpeningCount = 4;

	struct FRoad
	{
		int32 A, B;
		double Bend, Phase;

		FVector2D At(double T) const
		{
			const FVector2D Along = (Clearings[B] - Clearings[A]).GetSafeNormal();
			const double Angle = UE_DOUBLE_PI * T;
			const double Offset = Bend * FMath::Sin(Angle) *
				(.7 * FMath::Sin(Angle + Phase) + .3 * FMath::Sin(2. * Angle - Phase));
			return FMath::Lerp(Clearings[A], Clearings[B], T) + FVector2D(Along.Y, -Along.X) * Offset;
		}

		FVector2D Direction(double T) const
		{
			return (At(FMath::Min(1., T + 1./24.)) - At(FMath::Max(0., T - 1./24.))).GetSafeNormal();
		}
	};

	inline constexpr FRoad Roads[] = {
		{1,0,860.,.3}, {1,2,-920.,.7}, {1,4,640.,0.}, {1,5,-780.,.4},
		{0,6,980.,.2}, {6,2,840.,.6}, {2,3,-900.,.1}, {3,4,860.,.8},
		{4,7,-820.,.3}, {7,5,940.,.5}, {5,0,-760.,.9}
	};

	// Direct the lit procession along connected paths even when the endpoints
	// change. The unlit branches lead to optional courts.
	inline TArray<const FRoad*> RouteToRift(int32 Start, int32 Rift)
	{
		double Cost[NumClearings];
		const FRoad* Next[NumClearings] = {};
		for (double& Distance : Cost) Distance = UE_BIG_NUMBER;
		Cost[Rift] = 0.;
		for (int32 Pass = 1; Pass < NumClearings; ++Pass)
		{
			for (const FRoad& Road : Roads)
			{
				const int32 Near = Cost[Road.A] < Cost[Road.B] ? Road.A : Road.B;
				const int32 Far = Near == Road.A ? Road.B : Road.A;
				const double Via = Cost[Near] + FVector2D::Distance(Clearings[Near], Clearings[Far]);
				if (Via < Cost[Far])
				{
					Cost[Far] = Via;
					Next[Far] = &Road;
				}
			}
		}
		TArray<const FRoad*> Route;
		for (int32 I = Start; I != Rift && Next[I];)
		{
			const FRoad* Road = Next[I];
			Route.Add(Road);
			I = Road->A == I ? Road->B : Road->A;
		}
		return Route;
	}
}
