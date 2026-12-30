#pragma once

#include "CoreMinimal.h"
#include "Stage/DuckRegion.h"

class ADuckWorldBuilder;
class UInstancedStaticMeshComponent;

/**
 * Tools for whoever puts scenery on the land: knows the ground, what is taken, and where nothing may stand.
 * DressRegion (DuckRegionDressing.cpp) sets it up and does gates, lamps and landmarks. DuckScenery::Dress* then fill
 * the places, one by one, each from its own stream, with the compositions of FComposer.
 *
 * Kinds that DressRegion has made already, for everybody: Tree (black or snow pine) and Maple on the green stages, Crag, Crumb (small stones),
 * Accent (the standing stone of the stage), Lamp, Gate and Monument.
 */
namespace DuckDressing
{
	/** One kind of scenery. Instances are collected first and handed over together. */
	struct FKind
	{
		UInstancedStaticMeshComponent* Mesh = nullptr;
		TArray<FTransform> At;

		void Add(const FVector& P, const FRotator& R, const FVector& Scale) { if (Mesh) At.Emplace(R, P, Scale); }
		void Add(const FVector& P, double Yaw, double Scale) { Add(P, FRotator(0., Yaw, 0.), FVector(Scale)); }
		void Flush();
	};

	/** Keeps scenery from growing through other scenery */
	struct FRoom
	{
		static constexpr double Cell = 900.;
		TMap<FIntPoint, TArray<FVector>> Taken;

		static FIntPoint Key(const FVector2D& XY) { return FIntPoint(FMath::FloorToInt32(XY.X / Cell), FMath::FloorToInt32(XY.Y / Cell)); }
		void Take(const FVector2D& XY, double R) { Taken.FindOrAdd(Key(XY)).Emplace(XY.X, XY.Y, R); }
		bool IsFree(const FVector2D& XY, double R) const;
		bool Claim(const FVector2D& XY, double R)
		{
			if (!IsFree(XY, R)) return false;
			Take(XY, R);
			return true;
		}
	};

	struct FSpot
	{
		FVector P, N;
		double Margin;	// inside open country above zero, up a wall or down a drop below
		double Road;	// distance to the middle of the closest road
		double Hub;		// and of the closest clearing
		bool bLand;		// dry
	};

	struct FDresser
	{
		ADuckWorldBuilder& Builder;
		const FDuckRegion& Land;
		const int32 Chapter, Seed;
		const bool bVisual;		// false on a dedicated server, which only needs what is solid
		FRoom Room;
		TMap<FName, TUniquePtr<FKind>> Kinds;

		FDresser(ADuckWorldBuilder& InBuilder, int32 InSeed);

		/**
		 * The kind of that name, made at the first call. Mesh is a name in /Game/Duck/Meshes. A solid kind collides with its mesh's own
		 * collision and exists on every machine, so place it by dice that every machine rolls. Never null: without a mesh it takes
		 * instances and shows nothing.
		 */
		FKind& Kind(const TCHAR* Tag, const TCHAR* Mesh, bool bSolid = true, const TCHAR* Fallback = nullptr, const TCHAR* Mat0 = nullptr, const TCHAR* Mat1 = nullptr);
		/** A component that is there already, as the kind of that name */
		FKind& Adopt(const TCHAR* Tag, UInstancedStaticMeshComponent* Mesh);

		FSpot Probe(const FVector2D& XY) const;
		/** Level ground under a whole foot */
		bool IsFirm(const FVector& P, double Radius, double Tolerance) const;
		bool InTunnel(const FVector2D& XY) const;
		/** In the way of the first look of the party */
		bool InView(const FVector2D& XY, double Pad) const;
		/** The road or the ledges of a hill are within Radius */
		bool OnClimb(const FVector2D& XY, double Radius) const;
		/** Where a bridge meets the ground */
		bool AtBridge(const FVector& Foot, double Radius) const;
		/** Within Radius of a trail through a narrow passage: whatever stands there cuts off what lies behind */
		bool OnTrail(const FVector2D& XY, double Radius) const { return Trails.Num() && Land.Sample(Trails, XY) < Radius; }
		/** Somebody from a jump pad passes within Radius, not more than Tall above it */
		bool InFlight(const FVector& Foot, double Radius, double Tall) const;
		/** Something solid with a foot this wide may stand here: dry, off roads, ways up, tunnels and the first view. Takes nothing. */
		bool MayStand(const FSpot& S, double Radius) const;
		/** Moves a foot down so that its low side does not hang in the air */
		static FVector Sink(const FVector& N, double Radius) { return FVector::UpVector * -FMath::Min(Radius * N.Size2D() / FMath::Max(N.Z, .3), Radius * 2.2); }

		struct FTunnel { FVector2D A, B; double Wide; };
		TArray<FTunnel> Tunnels;
		TArray<float> Trails;	// FDuckRegion::FindTrails, on invented maps

		/** Ground where grass grows only this thick, from 0 to 1: a floor, a camp, under a thicket. X, Y, radius. */
		struct FWorn { FVector At; double Grass; };
		TArray<FWorn> Worn;

		/** The rock of this stage, about 2.6 m wide at size 1. Its foot is 115 x Size. At size .36 and more nobody steps over it. */
		void AddRock(const FVector& P, const FVector& N, double Size, double Yaw, double Lean);
		/** Growth: not solid, takes no room, leans with the ground. Kept below the knee, whatever the scale. */
		bool Strew(FKind& Kind, const FVector2D& XY, double Yaw, double Scale) const;
		/** Down in a ravine or on its wall. Those are dressed apart from the places above. */
		bool InRavine(const FVector2D& XY) const;
		/** Places of one kind take turns: 0 for the first of its kind, then 1... A map shows all set pieces before it repeats one. */
		int32 TurnOf(int32 Place) const { return Turns[Place]; }

	private:
		TArray<int32> Turns;
	};

	/** What a thing needs to stand */
	struct FStand
	{
		double Foot = 60.;		// radius of what is solid near the ground
		double Gap = 140.;		// free ground around it. Two of them make a way through.
		double Steep = .8;		// least Normal.Z
		double Uneven = 60.;	// what the ground may rise or fall within the foot
		double Bury = 15.;
		double Pitch = 0., Roll = 0.;
	};

	/** What grows together. Tall in the middle, young ones and bushes at the edge. */
	struct FGrowth
	{
		FKind* Tree = nullptr;
		FKind* Bush = nullptr;	// at the edge
		FKind* Fern = nullptr;	// on the floor, not solid
		double Pitch = 430.;	// between trunks
		double Fill = .97;		// share of the spots that are taken in the middle
		double Young = .55, Small = .95, Big = 1.6;	// sizes at the edge, and the range in the middle
		double Edge = 1100.;	// how far in the wood is full grown
		double Trunk = 48.;		// radius at size 1
		double BushSize = 1., BushFoot = 85.;
	};

	/** The parts a ruin is built of. Lengths of the meshes: wall 6 m along X, fallen column 5 m along X. */
	struct FMasonry
	{
		FKind* Wall = nullptr;
		FKind* Column = nullptr;
		FKind* Broken = nullptr;	// a column's stump
		FKind* Fallen = nullptr;	// and the rest of it
		double ColumnSize = 1.5, BrokenSize = 1.15, FallenSize = 1.1, ColumnFoot = 95.;
		double WallFootHalf = 45.;
		double WallSize = 1.;	// ground plans grow with it
	};

	/**
	 * One place while it is being filled. Hands out dice and composes: groves, rows, rings, screes, ruins. All parts ask the
	 * ground first, so a composition near a road or a cliff simply loses the parts that have no room.
	 */
	struct FComposer
	{
		FDresser& D;
		const FDuckRegion& Land;
		const int32 Index;
		const FDuckRegion::FPlace& Place;
		FRandomStream& Rng;
		TArray<FVector> Glades;	// X, Y, radius. Nothing grows there.

		FComposer(FDresser& InD, int32 InPlace, FRandomStream& InRng) : D(InD), Land(InD.Land), Index(InPlace), Place(InD.Land.Places[InPlace]), Rng(InRng) {}

		// --- Dice. One draw each: never two calls in one argument list. ---
		double In(double A, double B) { return FMath::Lerp(A, B, double(Rng.FRand())); }
		int32 Num(int32 A, int32 B) { return Rng.RandRange(A, B); }
		bool Chance(double Share) { return Rng.FRand() < Share; }
		double Turn() { return 360. * Rng.FRand(); }

		// --- Ground ---
		/** Inside this place, open country, and no part of a hill or a ravine */
		bool IsHere(const FSpot& S, double Inside = 0.) const;
		/** Height of the ground, or far below where there is none */
		double Ground(const FVector2D& XY) const;
		/** How much higher the ground around is on average: above zero in a hollow, below on a rise */
		double Shelter(const FVector2D& XY, double Reach = 700.) const;
		/** The best level and free spot for something this wide, close to the heart of the place. More from Score is better; 100 is worth 100 cm of unevenness. */
		bool FindSite(double Radius, FVector2D& Out, TFunctionRef<double(const FSpot&)> Score);
		bool FindSite(double Radius, FVector2D& Out) { return FindSite(Radius, Out, [](const FSpot&) { return 0.; }); }
		/** Foot of a wall with open ground in front of it, never close to one it has found before. Away points from the wall. */
		bool FindWall(double Length, FVector2D& OutFoot, FVector2D& OutAway);
		/** 0 at the edge of the growth, 1 in its heart */
		double Depth(const FVector2D& XY, double Edge) const;

		// --- Single things ---
		/** Parts between Open and Close belong together: they may touch each other, but nothing else */
		void Open() { bOpen = true; }
		void Close();
		bool Stand(FKind& Kind, const FVector2D& XY, const FStand& How, double Yaw, const FVector& Scale);
		bool Stand(FKind& Kind, const FVector2D& XY, const FStand& How, double Yaw, double Scale) { return Stand(Kind, XY, How, Yaw, FVector(Scale)); }
		/** Something long, with its middle at XY. It lies along the slope, or stands upright in it. Half sizes are the final ones. */
		bool Lay(FKind& Kind, const FVector2D& XY, double Yaw, double HalfLength, double HalfWidth, double Scale, bool bFollow, double Bury = 12.);
		bool Strew(FKind& Kind, const FVector2D& XY, double Yaw, double Scale) const { return D.Strew(Kind, XY, Yaw, Scale); }
		bool Rock(const FVector2D& XY, double Size, double Yaw, double Gap = 150.);
		/** A small one below the knee: not solid, and may lie against anything */
		void Crumb(const FVector2D& XY, double Size, double Yaw);
		void Wear(const FVector2D& XY, double Radius, double Grass) { D.Worn.Add({FVector(XY, Radius), Grass}); }

		// --- Compositions ---
		/** Trees with a heart and an edge, all over the place but the glades. Shape scales the depth, 1 for all of it. */
		void Grow(const FGrowth& G, TFunctionRef<double(const FVector2D&)> Shape);
		void Grow(const FGrowth& G) { Grow(G, [](const FVector2D&) { return 1.; }); }
		/** Low things in patches where Where is above zero, more of them the higher it is */
		void Patches(FKind& Kind, double Pitch, double Small, double Big, TFunctionRef<double(const FVector2D&)> Where);
		/** One big rock, two that broke off it, and crumbs on the side it falls to */
		bool Boulders(const FVector2D& XY, double Big, double Yaw);
		/** Rocks that came down a wall: big and close at its foot, small and wide apart where they rolled out */
		void Scree(const FVector2D& Foot, const FVector2D& Away, double Length, int32 Count, double Big);
		/** Evenly spaced, with one opening or more. Put gets the place, the angle outwards and the number. */
		void Ring(const FVector2D& Centre, double Radius, int32 Count, TFunctionRef<void(const FVector2D&, double, int32)> Put);
		void Row(const FVector2D& From, const FVector2D& To, double Spacing, TFunctionRef<void(const FVector2D&, int32)> Put);
		/** A stump and the trunk that was cut or blown from it */
		bool FallenTree(FKind& Stump, FKind& Log, const FVector2D& XY, double Yaw, double Scale);
		/** Whole, broken with the rest lying where it fell, or gone. Wear 0 is as built, 1 is gone. */
		void Column(const FMasonry& M, const FVector2D& XY, double Yaw, double FellYaw, double WearShare);
		bool Wall(const FMasonry& M, const FVector2D& XY, double Yaw);
		/** A hall of two rows of columns between two walls with corners at both ends. The apse stands best, and it decays towards the door. */
		void Nave(const FMasonry& M, const FVector2D& Centre, double Yaw, int32 Bays);
		/** A square of three walls a side with an arcade inside. Open in the middle of two sides or more. */
		void Court(const FMasonry& M, const FVector2D& Centre, double Yaw);
		/** Houses along a lane, three walls each, open to the lane. Inside is told where every house stood. */
		void Hamlet(const FMasonry& M, const FVector2D& Centre, double Yaw, int32 Houses, TFunctionRef<void(const FVector2D&, int32)> Inside);

	private:
		bool bOpen = false;
		TArray<FVector2D> Walls;	// the feet found so far
		TArray<FVector> Held;
		void Hold(const FVector2D& XY, double R) { if (bOpen) Held.Emplace(XY.X, XY.Y, R); else D.Room.Take(XY, R); }
	};
}

/** Fill one place with what belongs there. Everything random comes from Rng, in the same order on every machine. */
namespace DuckScenery
{
	/** Wherever the country is widest and nothing tall is near: something big that belongs to the stage. Keeps clear of Busy, where bridges and flights end. */
	void DressOpen(DuckDressing::FDresser& D, TConstArrayView<FVector> Busy);
	void DressHighlands(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);	// stage 1
	/** Maples grow in this place of stage 1, and black pines in the others */
	bool IsRed(const DuckDressing::FDresser& D, int32 Place);
	void DressMire(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);		// stage 2
	void DressCliffs(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);		// stage 3
	void DressCaldera(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);	// stage 4
	void DressSpire(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);		// stage 5
	/** Takes away or sinks whatever ended up on a road, in the air or a hand's breadth beside another rock */
	void TidyRock(DuckDressing::FDresser& D);
	/** No place is shut off by what stands around it */
	void OpenRock(DuckDressing::FDresser& D);
}
