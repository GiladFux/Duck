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
		/** The same with square corners. The line has to run along X or Y. */
		double SquareDistance(const FVector2D& XY) const;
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

	/** A long block of rock of an invented land. It is level on top, has a cave right through its middle, and on each half
	 *  a path winds up around the end: one way below, one above, and every pack gets to both. */
	struct FBlock
	{
		static constexpr double Skirt = 1450.;	// from its wall to where the country begins: the path and level ground
		static constexpr double Wide = 960., Grade = .36, First = 1250., Rest = 750.;	// of the path. It starts this far from the cave.
		FVector2D At, Way;
		double Reach = 0.;		// from the middle to where an end begins to round
		double Half = 0.;
		double Base = 0., Rise = 0.;
		double Hand[2] = {1., 1.};	// on which side each path starts

		/** From its wall, below zero on top of it. Along the path of this half, from its foot. */
		double Distance(const FVector2D& XY, double& OutAlong) const;
		double Length() const { return Rise / Grade + Rest; }
	};
	TArray<FBlock> Blocks;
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
		bool bLevel = false;	// the ground is level at both ends already
		int32 To = INDEX_NONE;	// the island this stone leads to
		int32 Row = INDEX_NONE;	// stones of one row share it

		bool IsRound() const { return Kind == EDeck::Isle || Kind == EDeck::Stone; }
		/** Height of the floor over XY if it is there, at least Inset from its edge */
		bool Covers(const FVector2D& XY, double Inset, double& OutZ) const;
		double FlatA = 0., FlatB = 0.;	// share of the length that lies level on an island at that end
		double HeightAt(double T) const
		{
			const double Q = FMath::Clamp((T - FlatA) / (1. - FlatA - FlatB), 0., 1.);
			return FMath::Lerp(A.Z, B.Z, Q) + Bow * 4. * Q * (1. - Q);
		}
	};

	/** A gorge with a floor to walk on. Both ends come up to the land as gentle ramps, rock walls close in between. */
	struct FRavine
	{
		TArray<FVector2D> Line;	// along the middle of the floor
		double Half = 0.;		// half the floor, about: it widens and narrows
		double Depth = 0.;
		double Ramp = 0.;		// length of the way down at an end
		int32 Link = INDEX_NONE;	// the road that runs along the floor
		bool bPass = false;		// a cave through a block of rock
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

	/** The great forms under an invented land, see DuckRegionLay.cpp */
	struct FLay
	{
		double Range = 0.;		// from the lowest to the highest land. Zero where there are none.
		double Tier = 0.;		// height of one level
		FVector2D Off[5];
		TArray<FZone> Craters;
		TArray<double> Pull;	// for every clearing, how much higher than its form the land has to lie there
		TArray<FZone> Dips;		// something hangs over the land here: it stays below Level
		TArray<TPair<int32, double>> Gaps;	// a clearing, and a direction in which its ground stays as it is
	};
	/** A way for everyone onto a level that would have none */
	struct FRamp { FVector A, B; };
	/** A block of the city between four crossings, on a level of its own */
	struct FPlot
	{
		FVector2D At;
		double Z = 0.;
		bool bAlongX = false;	// how its two stairs run
		double Foot[2] = {}, Hand[2] = {};	// where each of them starts
		bool bStair[2] = {};
	};

	int32 Chapter = 1;
	int32 Seed = 1;
	int32 Variant = 0;
	bool bWild = false;	// made up for this seed instead of drawn by hand. Variant is then its big feature.
	int32 Draws = 0;	// invented maps of this seed that were thrown away
	double Breadth = 1.;	// of an invented land as a whole. The largest are as wide as the drawn ones.
	int32 Outline = INDEX_NONE;	// which shape an invented land has as a whole (DuckRegionWild.cpp)

	/** Spawn first, rift last */
	TArray<FVector> Hubs;
	TArray<double> HubRadius;
	TArray<FIntPoint> Links;
	TArray<double> LinkWidth;
	TArray<FCave> Caves;
	TArray<FZone> Zones;
	/** The whole land is what lies inside any of these. Empty for the drawn maps, which are round, or square in the fortress. */
	TArray<FZone> Coast;
	double Core = 0.;	// what fills the bays of the coast: below zero the sea or a drop, above it rock
	TArray<FZone> Gates;	// no rock along the rim where a bridge leaves the land
	TArray<FHill> Hills;
	TArray<FRavine> Ravines;
	TArray<FPlace> Places;
	FLay Lay;
	TArray<FRamp> Ramps;
	TArray<FPlot> Plots;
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
	/** Makes the land up out of solid rock, with floors above floors (DuckRock.h). This is what a run is played on. */
	void BuildRock(int32 InChapter, int32 InSeed);

	/** The land of BuildRock. Null for the drawn maps. Then the grids below show only what lies under the sky, and
	 *  whoever stands somewhere asks for the floor at his height: every query here that takes a FVector. */
	TSharedPtr<struct FDuckRock> Rock;
	/** Which way the road leaves the start, and the rift. Zero on the drawn maps. */
	FVector2D Leads[2] = {FVector2D::ZeroVector, FVector2D::ZeroVector};
	/** The floor closest to this height, rather below it than above */
	bool SampleNear(const FVector& Place, float& OutZ, FVector& OutNormal) const;
	bool IsReachable(const FVector& Feet) const;
	/** Stands on ground without any way back to the rest of the land, not even by dropping down */
	bool IsStranded(const FVector& Feet) const;
	/** Distance to the closest road on this level */
	double RoadAt(const FVector& Feet) const;
	/** Any floor that can be walked to, in the halls as well. Only on rock. */
	bool PickFloor(FRandomStream& Rng, FVector& OutFeet) const;
	bool IsRoofed(const FVector& Feet) const;
	/** Up to the rock above, or very far under the sky */
	double Headroom(const FVector& Feet) const;
	/** The next stretch of the shortest way over all the floors of the rock */
	bool StepToward(const FVector& From, const FVector& Goal, FVector& OutPlace) const;
	/** Whether the land has a rim of its own instead of a round or square one */
	bool HasCoast() const { return Rock.IsValid() || Coast.Num() > 0; }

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
	/** How far inside the rim of the world. Below zero beyond it. */
	double Inland(const FVector2D& XY) const;
	/** A random place at least this far inside the rim */
	FVector2D PickLand(FRandomStream& Rng, double Inside) const;
	/** The rim of a land without a coast of its own */
	static constexpr double RoundRim = 23600., SquareRim = 23200.;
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
	/** Somebody gets onto this bridge or island, on foot or by a pad */
	bool IsUseful(const FDeck& Deck) const;
	/** The floor above the ground here that is closest to Z and not more than Above over it */
	bool FindDeck(const FVector2D& XY, double Z, double Above, double& OutZ, double Inset = 0., bool bOnFoot = false) const;
	/** Position and direction of a distance along a link */
	FVector2D AlongLink(int32 Link, double Distance, FVector2D& OutDirection) const;

private:
	struct FCorridor { double Margin, Road, Trail, Elevation, HubDistance, Force; int32 Hub; };
	/** Soft leaves the levels out: only slopes, as they lie around a ravine */
	FCorridor Corridor(const FVector2D& XY, bool bSoft = false) const;
	void DrawLay();
	/** Bends the great forms to the clearings */
	void FitLay();
	/** How high every clearing lies: the whole land climbs, and no road is steeper than its Grade */
	void RaiseHubs(const struct FDuckPlan& Plan, const TArray<double>& Grade);
	/** Height of the great forms above the lowest land */
	double Form(const FVector2D& XY) const;
	/** Whether the land breaks off here (above zero), falls in ledges, or slopes */
	double Hardness(const FVector2D& XY) const;
	double Stepped(double Z, double Hard) const;
	double OnLay(const FVector2D& XY, const FCorridor& C, bool bSoft) const;
	/** The levels of one island, against its middle */
	double Stack(const FVector2D& XY, const FCorridor& C, double Hard) const;
	double Ramped(const FVector2D& XY, double Z) const;
	void DrawPlots();
	double OnPlot(const FVector2D& XY, double Street) const;
	/** Finds levels that nobody can walk to and lays a ramp to each. True if there are new ones. */
	bool CutRamps();
	TBitArray<> FindSteep() const;
public:
	/**
	 * For every point of the grid, how far it is to a trail through a narrow passage (cm). The trails lead from the start
	 * into every corner of the land. What stands in their way would cut something off, so scenery keeps clear of them.
	 */
	TArray<float> FindTrails() const;
private:
	/** Leaning to sea or rock in the bays of the coast, and always to a drop below a bridge */
	double BayBias(const FVector2D& XY) const;
	/** Nothing that a run needs is cut off or missing */
	bool IsSound() const;
	/** Distance to the closest ridge, drop or rim of the world. Side is above zero where rock rises there. */
	double Openness(const FVector2D& XY, double& OutSide, double& OutFlat, double& OutLevel) const;
	EHillPart OnHill(const FHill& Hill, const FVector2D& XY, double Floor, double& OutZ) const;
	void DividePlaces();
	/** A place of which only a scrap can be walked on goes to its neighbours */
	void DropPlaces();
	/** On a land of rock: two places of the same kind side by side change with others until as few as possible touch */
	void MixPlaces();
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
	/** The drawn blocks of rock on their ground */
	void RaiseBlocks(const FDuckPlan& Plan);
	/** Their caves, once everything else that is cut into the ground is there */
	void CutPasses();
	double OnBlocks(const FVector2D& XY, double Z, double ToRoad) const;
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
	/** Takes away the few islands that no bridge came to fit, with their chains, and bridges without a way up */
	void DropLoose();
	/** Nobody walks through the pillar an island stands on */
	void StandPillar(const FDeck& Isle);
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

	void SortFaces();
	void SeeFromAbove();
	bool SampleTop(const FVector2D& XY, float& OutZ, FVector& OutNormal) const;
	/** Visit gets the height, the highest corner and the corners of every triangle over XY, and says whether to go on */
	template <typename TVisit> void EachFloor(const FVector2D& XY, TVisit Visit) const;
	FVector FaceNormal(const int32* Face) const;
	int32 FloorUnder(const FVector& Feet) const;
	TArray<int32> FaceFirst, FaceList;	// for every square, the triangles over it
	TArray<FIntPoint> Country;	// squares and their floors that are good to walk on
	TArray<float> Shore;	// for every point, how far it is to the edge of the land. Below zero outside.
	TBitArray<> Leaves;		// for every floor of the rock: somebody gets away from it

	struct FTrail
	{
		int32 Goal = INDEX_NONE;
		int32 Cell = INDEX_NONE;	// of that floor, on rock
		TArray<FIntPoint> Next;	// from every floor of the rock to the next, with its square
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
