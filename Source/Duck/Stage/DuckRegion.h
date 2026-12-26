#pragma once

#include "CoreMinimal.h"

/**
 * The land of one campaign stage: clearings, links, heights, caves and what can be walked.
 * A pure function of chapter and seed, so every machine builds the same ground without a world.
 */
struct FDuckRegion
{
	static constexpr int32 Grid = 275;
	static constexpr double Pitch = 200.;
	static constexpr int32 NumVariants = 4;
	static constexpr double Edge = Grid / 2 * Pitch;

	/** A roofed stretch of a link, or a short rock arch over it */
	struct FCave
	{
		int32 Link = 0;
		double From = 0., To = 0.;
		double HalfWidth = 560.;
		double Height = 860.;
		bool bArch = false;
	};

	int32 Chapter = 1;
	int32 Seed = 1;
	int32 Variant = 0;

	/** Spawn first, rift last */
	TArray<FVector> Hubs;
	TArray<double> HubRadius;
	TArray<FIntPoint> Links;
	TArray<double> LinkWidth;
	TArray<FCave> Caves;

	/** Link the party looks along at the start. Says nothing about the rift. */
	int32 FirstLink = 0;
	FVector TreeSite = FVector::ZeroVector;
	double Sea = -520.;

	// One value for each grid point
	TArray<float> Height;
	TArray<float> Margin;		// inside a corridor or clearing above zero, distance beyond it below
	TArray<float> Lane;			// inside the painted trail above zero
	TArray<float> Road;			// distance to the nearest link centre
	TArray<FVector3f> Normal;

	static int32 VariantOf(int32 Seed);
	/** The layout alone is cheap enough to survey many seeds */
	void BuildLayout(int32 InChapter, int32 InSeed);
	void Build(int32 InChapter, int32 InSeed);

	static FVector2D PointXY(int32 X, int32 Y) { return FVector2D(X - Grid / 2, Y - Grid / 2) * Pitch; }
	static FIntPoint CellOf(const FVector2D& XY) { return FIntPoint(FMath::FloorToInt32(XY.X / Pitch) + Grid / 2, FMath::FloorToInt32(XY.Y / Pitch) + Grid / 2); }
	static bool InGrid(const FIntPoint& C) { return C.X >= 0 && C.Y >= 0 && C.X < Grid - 1 && C.Y < Grid - 1; }

	/** Exactly the triangle the mesh has here. False beyond the grid or where the sea hides all land. */
	bool SampleGround(const FVector2D& XY, float& OutZ, FVector& OutNormal) const;
	float Sample(const TArray<float>& Values, const FVector2D& XY) const;
	bool IsReachable(const FVector2D& XY) const;
	/** A hero who slid off somewhere can still get back on foot, by dropping down or climbing gentle ground. Knows no scenery and no cave roofs. */
	bool CanLeave(const FVector2D& XY) const;
	/** No wall, drop or water on the straight way. Hopping down a low ledge is fine. */
	bool CanWalk(const FVector2D& A, const FVector2D& B) const;
	/**
	 * Point to head for on the shortest way over open ground, as far ahead as can be walked straight.
	 * The way to a goal is flooded once and shared by everyone who hunts it, until it has moved on.
	 */
	bool StepToward(const FVector2D& From, const FVector2D& Goal, FVector2D& OutXY) const;
	bool HasTriangle(float A, float B, float C) const { return FMath::Max3(A, B, C) > Sea - 700.; }

	int32 ClosestLink(const FVector2D& XY) const;
	double PathLength(int32 A, int32 B) const;
	/** Position and direction of a distance along a link */
	FVector2D AlongLink(int32 Link, double Distance, FVector2D& OutDirection) const;

private:
	struct FCorridor { double Margin, Road, Trail, Elevation, HubDistance, Force; int32 Hub; };
	FCorridor Corridor(const FVector2D& XY) const;
	double GroundHeight(const FVector2D& XY, float& OutMargin, float& OutLane, float& OutRoad) const;
	void PlaceCaves(FRandomStream& Rng);
	void PlaceTree(FRandomStream& Rng);
	void SetNormals();
	void FindReachable();
	/** Raises the floor of every hollow between the mountains until there is a way out of it on foot */
	void FillBasins();
	void FindExits();
	bool CanStep(int32 A, int32 B, int32 Way) const;
	/** Closest reachable grid point, or none within a few steps */
	int32 Footing(const FVector2D& XY, int32 Rings) const;

	struct FTrail
	{
		int32 Goal = INDEX_NONE;
		uint32 LastUsed = 0;
		TArray<uint8> Toward;	// way to the next point, 8 at the goal, 255 where nothing leads there
	};
	static constexpr int32 MaxTrails = 8;
	const FTrail* FindTrail(int32 Goal) const;

	/** Steepest rise anyone can walk between two grid points */
	static constexpr float MaxStep = .88f;

	FVector2D Shift[6];
	TBitArray<> Reach;
	TBitArray<> Exit;	// a walk or a drop leads from here to reachable ground
	TBitArray<> NearRim;	// reachable, but next to a wall or a drop
	mutable TArray<FTrail> Trails;
	mutable uint32 TrailClock = 0;
};
