#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckTestLane
{
	/**
	 * Tests measure moves and attacks on level ground. The spawn may lie on a slope or face a cliff, so look for the flattest open lane.
	 * Home is the place to stand, with Behind and Ahead free of obstacles. Returns how uneven it is; 200 and more means that some of it cannot be walked.
	 */
	inline double Find(const ADuckWorldBuilder& Land, FVector& Home, FVector& Forward, double Behind = 300., double Front = 3300.)
	{
		double Best = MAX_dbl;
		for (const FVector& Hub : Land.GetDistricts())
		{
			for (int32 Spot = 0; Spot < 13; ++Spot)
			{
				const FVector2D From = FVector2D(Hub) + (Spot ? FVector2D(Spot <= 6 ? 700. : 1400., 0.).GetRotated(Spot * 60.) : FVector2D::ZeroVector);
				const double Level = Land.SampleGroundZ(From, -1000.f);
				if (!Land.IsReachable(From) || !Land.IsClearOfFoliage(FVector(From, Level), 150.f)) continue;
				for (int32 Turn = 0; Turn < 24; ++Turn)
				{
					const FVector2D Way = FVector2D(1., 0.).GetRotated(Turn * 15.);
					double Uneven = 0.;
					for (double Ahead = -Behind; Ahead <= Front && Uneven < Best; Ahead += 200.)
					{
						for (const double Side : {0., 350., -350., 700., -700.})
						{
							const FVector2D XY = From + Way * Ahead + Way.GetRotated(90.) * Side;
							Uneven = FMath::Max(Uneven, (Land.IsReachable(XY) ? 0. : 200.) + FMath::Abs(Land.SampleGroundZ(XY, -1000.f) - Level));
						}
					}
					if (Uneven >= Best) continue;
					const FVector Eye(From, Level + 130.);
					if (Land.GetWorld()->SweepTestByObjectType(Eye - FVector(Way * (Behind - 300.), 0.), Eye + FVector(Way * (Front - 700.), 40.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(60.f))) continue;
					Best = Uneven;
					Home = FVector(From, Level + 100.);
					Forward = FVector(Way, 0.);
				}
			}
		}
		return Best;
	}
}
