#pragma once

#include "CoreMinimal.h"

/** Throws a hero from here to there */
struct FDuckJumpPad
{
	static constexpr double Radius = 135.;
	static constexpr double Gravity = 1700.;
	FVector From, To;
	double Apex = 0.;	// highest point of the flight

	FVector GetLaunch() const;
	FVector Along(double Seconds) const { return From + GetLaunch() * Seconds - FVector(0., 0., .5 * Gravity * Seconds * Seconds); }
	double GetSeconds() const;
};

/**
 * The land of one campaign stage: clearings, links, heights, hills, caves, the floors above it and what can be walked.
 * A pure function of chapter and seed, so every machine builds the same ground without a world.
 * What the stages should feel like is written down in Docs/MAPS.md.
 */
struct FDuckRegion
{
	static constexpr int32 Grid = 275;
	static constexpr double Pitch = 200.;
	static constexpr int32 NumVariants = 3;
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

	/** A stretch of land unlike the open country around it. All within Radius of the line from A to B. */
	enum class EZone : uint8
	{
		Rock,	// a ridge nobody climbs
		Deep,	// sea, lava or a drop
		Flat	// level and bare, like a frozen lake
	};
	struct FZone
	{
		FVector2D A, B;
		double Radius = 0.;
		EZone Kind = EZone::Rock;
		double Level = 0.;	// of a flat one
		double Widen = 1.;	// radius at B in shares of the one at A

		/** Below zero inside */
		double Distance(const FVector2D& XY) const;
	};

	/**
	 * A place worth the climb: a level top, a road that winds up the back, ledges for whoever can jump twice on the side
	 * that faces the traveller, and cliff all round the rest. Angles in degrees.
	 */
	struct FHill
	{
		FVector2D At;
		double Radius = 0.;
		double Rise = 0.;		// above the ground, or above the hill it stands on
		double Top = 0.;
		double Face = 0.;		// middle of the ledges
		double Road = 0.;		// where the road arrives at the top
		double Wind = 0.;		// how far around the hill it runs down from there
		int32 On = INDEX_NONE;	// the hill below this one
		bool bPad = false;		// a jump pad stands at its foot
		bool bTree = false;		// the great tree grows here
		bool bSummit = false;	// carries another hill
	};
	enum class EHillPart : uint8 { None, Top, Road, Ledge, Cliff };
	static constexpr double HillRoad = 1000.;	// width of the road
	/** Degrees the road stays level where it meets the top, so that a whole pack can step over */
	static double Landing(double Radius) { return FMath::RadiansToDegrees(1100. / (Radius + .5 * HillRoad)); }
	static constexpr double LedgeRise = 285.;	// out of reach of one jump, within reach of two
	static constexpr double LedgeDepth = 560.;
	static constexpr double LedgeHalf = 34.;

	/** A floor above the ground. A bridge runs from A to B, an island has both in one place. Land is a broad bridge of
	 *  grown rock with grass on it, wide enough for trees. A shelf juts out from A over lower ground and ends at B. */
	enum class EDeck : uint8 { Arch, Aqueduct, Chain, Rampart, Isle, Stone, Land, Shelf };
	struct FDeck
	{
		EDeck Kind = EDeck::Arch;
		FVector A, B;
		double Half = 0.;	// half the width, or the radius
		double Bow = 0.;	// how far the middle rises or sags
		double Foot = 0.;	// radius of the pillar an island stands on, or zero if it floats
		bool bOnFoot = false;	// a walker gets here

		bool IsRound() const { return Kind == EDeck::Isle || Kind == EDeck::Stone; }
		/** Height of the floor over XY if it is there, at least Inset from its edge */
		bool Covers(const FVector2D& XY, double Inset, double& OutZ) const;
		double HeightAt(double T) const { return FMath::Lerp(A.Z, B.Z, T) + Bow * 4. * T * (1. - T); }
	};

	/** A gorge with a floor to walk on. Both ends come up to the land as gentle ramps, rock walls close in between. */
	struct FRavine
	{
		TArray<FVector2D> Line;	// along the middle of the floor
		double Half = 0.;		// half the floor, about: it widens and narrows
		double Depth = 0.;
		double Ramp = 0.;		// length of the way down at an end
		int32 Link = INDEX_NONE;	// the road that runs along the floor
		bool bSide = false;		// a way out of the ravine before this one: deep from its first point on
		TArray<double> Narrows;	// distances along it with a land bridge above
		TArray<double> Floor;	// its height every two steps along the line
		static constexpr double Stride = 200.;

		double Length() const;
		FVector2D At(double Along, FVector2D& OutWay) const;
		double Distance(const FVector2D& XY, double& OutAlong, double& OutSide) const;
		/** How far below the land the floor lies there */
		double Deep(double Along) const;
		double FloorAt(double Along) const;
		/** From the middle to the foot of the wall. Side is above zero on the left. */
		double Width(double Along, double Side) const;
	};

	/** A place that deserves a reward: high up, or down in a ravine */
	struct FPerch
	{
		FVector At;
		int32 Hill = INDEX_NONE, Deck = INDEX_NONE, Ravine = INDEX_NONE;
	};

	/** What a part of the land is. Every stage has its own idea of each, see Docs/MAPS.md. */
	enum class EPlace : uint8
	{
		Open,	// wide and nearly bare, with one thing to look at
		Wood,	// growth: thick in the middle, thin at the edge, glades inside
		Stone,	// broken ground, shelves and boulders
		Ruin,	// something was built here once
		Hollow,	// sunken and overgrown
		Num
	};
	/** The land falls into places, each a few dozen steps across, that border on each other */
	struct FPlace
	{
		FVector2D At;
		EPlace Kind = EPlace::Open;
		double Radius = 0.;		// about, half the way to the neighbours
		double Axis = 0.;		// degrees. What was built or laid here follows it: the way of the closest road.
		int32 Seed = 0;
		FVector2D Heart = FVector2D::ZeroVector;	// the widest free ground in it: here is the outcrop, the bowl or the terrace
		double Room = 0.;		// free ground around the heart, clear of roads, hills and ravines. Below zero if there is none.
		double Level = 0.;		// height of the land at the heart
		double Tilt = 0.;		// degrees. The steep side of an outcrop or a hollow looks this way.
	};

	int32 Chapter = 1;
	int32 Seed = 1;
	int32 Variant = 0;
	bool bWild = false;	// made up for this seed instead of drawn by hand. Variant is then its big feature.

	/** Spawn first, rift last */
	TArray<FVector> Hubs;
	TArray<double> HubRadius;
	TArray<FIntPoint> Links;
	TArray<double> LinkWidth;
	TArray<FCave> Caves;
	TArray<FZone> Zones;
	TArray<FHill> Hills;
	TArray<FRavine> Ravines;
	TArray<FPlace> Places;
	// Known once the ground is built
	TArray<FDeck> Decks;
	TArray<FDuckJumpPad> Pads;
	TArray<FPerch> Perches;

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
	void BuildLayout(int32 InChapter, int32 InSeed, bool bInWild = false, int32 Draw = 0);
	void Build(int32 InChapter, int32 InSeed, bool bInWild = false, int32 Draw = 0);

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
	/** Each square of the grid is cut along the diagonal that is closer to level, so ledges and rims run smoothly.
	 *  True where that is the one from its right to its upper corner. */
	bool IsFlipped(int32 I) const { return FMath::Abs(Height[I + 1] - Height[I + Grid]) < FMath::Abs(Height[I] - Height[I + Grid + 1]); }
	bool HasTriangle(float A, float B, float C) const { return FMath::Max3(A, B, C) > Sea - 700.; }

	int32 ClosestLink(const FVector2D& XY) const;
	double PathLength(int32 A, int32 B) const;
	/** The part of a hill that lies here, and which hill that is */
	EHillPart HillPart(const FVector2D& XY, int32* OutHill = nullptr) const;
	/** The place XY belongs to, and how far inside it lies: 0 on the border, growing inwards */
	int32 PlaceAt(const FVector2D& XY, double* OutInside = nullptr) const;
	/** The ravine closest to XY, and how far it is from the foot of its wall: below zero on the floor. Deep is the height of the wall there. */
	int32 RavineAt(const FVector2D& XY, double& OutBeside, double& OutDeep) const;
	/** The rim of a hill's level top in a direction, in degrees. No hill is round. */
	double HillRadius(const FHill& Hill, double Angle) const;
	/** Somebody thrown by a pad comes low past here, or takes off or lands within Room */
	bool IsUnderFlight(const FVector2D& XY, double Room) const;
	/** The floor above the ground here that is closest to Z and not more than Above over it */
	bool FindDeck(const FVector2D& XY, double Z, double Above, double& OutZ, double Inset = 0., bool bOnFoot = false) const;
	/** Position and direction of a distance along a link */
	FVector2D AlongLink(int32 Link, double Distance, FVector2D& OutDirection) const;

private:
	struct FCorridor { double Margin, Road, Trail, Elevation, HubDistance, Force; int32 Hub; };
	FCorridor Corridor(const FVector2D& XY) const;
	/** Distance to the closest ridge, drop or rim of the world. Side is above zero where rock rises there. */
	double Openness(const FVector2D& XY, double& OutSide, double& OutFlat, double& OutLevel) const;
	EHillPart OnHill(const FHill& Hill, const FVector2D& XY, double Floor, double& OutZ) const;
	void DividePlaces();
	/** How far each place is, borders and all. Returns the least. */
	double PlaceDistances(const FVector2D& XY, TArray<double, TInlineAllocator<24>>& Out) const;
	/** Free ground around a point, clear of roads, clearings, hills, ravines, drops and caves */
	double FreeGround(const FVector2D& XY) const;
	/** A road that runs through a gorge */
	void SinkRoad(const struct FDuckPlan& Plan);
	/** Ravines through the widest country between the roads */
	void CutRavines(int32 Most);
	/** Lays the floor so that nobody meets a step in it. False if it would not come out level with the land. */
	bool LayFloor(FRavine& Ravine, const FRavine* From) const;
	/** Somebody can walk the built floor from end to end */
	bool IsPassable(const FRavine& Ravine) const;
	void DropRavine(int32 Index);
	bool PlanBridges(FRavine& Ravine, int32 Most, FRandomStream& Rng);
	/** How the land of the places rolls, rises and sinks */
	double Relief(const FVector2D& XY, double Elevation) const;
	/** Cuts the ravines into the land and beds the ends of their bridges */
	double Carve(const FVector2D& XY, double Z) const;
	void PlaceHills(struct FDuckPlan& Plan, FRandomStream& Rng);
	void Shape();
	void PlaceDecks(const struct FDuckPlan& Plan);
	/** Rock that juts out from a cliff, with shelter below */
	void PlaceShelves();
	void PlacePads(const struct FDuckPlan& Plan);
	void PlacePerches();
	double GroundHeight(const FVector2D& XY, float& OutMargin, float& OutLane, float& OutRoad) const;
	void PlaceCaves(const struct FDuckPlan& Plan, FRandomStream& Rng);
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

	TSharedPtr<struct FDuckPlan> Drawing;
	TArray<FDeck> Carried;	// the land bridges, as planned
	FVector2D Shift[6];
	TBitArray<> Reach;
	TBitArray<> Exit;	// a walk or a drop leads from here to reachable ground
	TBitArray<> NearRim;	// reachable, but next to a wall or a drop
	mutable TArray<FTrail> Trails;
	mutable uint32 TrailClock = 0;
};
