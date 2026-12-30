#pragma once

#include "CoreMinimal.h"

/**
 * The land of a stage as solid rock. Shapes are added to a field and carved out of it, one after the other, and below zero is
 * stone. So halls, overhangs, arches and land above land are all one skin that can be walked on, in and under.
 * A pure function of chapter and seed. Lengths in here are metres; the game gets centimetres from FDuckRegion.
 * What each stage is made of: DuckRockStages.cpp. Why: Docs/MAPS.md.
 */
struct FDuckRock
{
	static constexpr int32 Grid = 275;		// points a side, the same as FDuckRegion's
	static constexpr double Pitch = 2.;
	static constexpr double Bottom = -46.;	// of the field
	static constexpr int32 Levels = 88;
	static constexpr int32 Cells = Grid - 1;

	enum class EShape : uint8
	{
		Round,	// lobed, leaning, never a circle
		Line,	// along a way in space, Low and High count from it
		Box,	// built by somebody
		Shard	// broken off along straight cracks: what lies on this side of all of Cracks
	};
	/** One thing added to the rock, or taken out of it */
	struct FForm
	{
		EShape Shape = EShape::Round;
		bool bVoid = false;
		double Blend = 3.;		// how softly it grows into the rest
		double Edge = 2.;		// how round its own rims are
		double Low = 0., High = 0.;
		TArray<FVector2D> Side;	// from its bottom (0) to its top (1), how far the wall stands out there: lips, waists, feet
		int32 Seed = 0;
		double Wobble = 0.;		// how ragged its outline is
		double Swell = 0.;		// how much its top rolls

		FVector2D At = FVector2D(0., 0.);
		double Radius = 0.;
		FVector2D Half = FVector2D(0., 0.);	// of a box
		double Aspect = 1.;		// a round one is this much narrower across Yaw
		double Yaw = 0.;		// degrees
		double Lobes = 0.;		// share of the radius
		FVector2D Tilt = FVector2D(0., 0.);	// rise of the top per metre
		double Dish = 0.;		// how far the middle of the top lies below its rim

		TArray<FVector> Cracks;	// X, Y: its direction. Z: how far along it the crack runs.

		TArray<FVector> Line;
		TArray<double> Wide;	// half the width at every point of the line
		double Belly = 0.;		// how much thicker a bridge is at its ends
	};

	/** Somewhere to be: the way to it is built, whatever lies between */
	enum class ESpot : uint8 { Land, High, Hall, Roof, Ledge };
	struct FSpot
	{
		FVector At = FVector(0., 0., 0.);
		double Radius = 0.;
		ESpot Kind = ESpot::Land;
		bool bLost = false;		// a high place that came out too rough to stand on
		bool bClearing = false;	// wide enough for a hub of the campaign: gates, rift, camps
	};
	/** A way on foot from spot to spot */
	struct FWay
	{
		int32 A = 0, B = 0;
		double Half = 0.;	// of the ground
		double Lane = 0.;	// of the trail painted on it
		TArray<FVector> Line;
		double Length = 0.;
	};
	struct FPad { FVector From, To; double Apex = 0.; };
	/** A great cave. Told to whoever dresses it. */
	struct FHall
	{
		FVector At = FVector(0., 0., 0.);	// middle of the floor
		double Radius = 0., Height = 0.;
	};

	/** A floor under the sky or a roof, over the middle of a square */
	struct FFloor
	{
		float Z = 0.f;
		float Room = 0.f;	// up to the rock above, 99 under the sky
		float Up = 1.f;		// Z of the normal
		bool bOpen = false;	// somebody can stand here
		bool bReach = false;	// and walk here from the start
		uint16 Steps = 0;		// to which squares around, see StepBit
	};

	int32 Chapter = 1;
	int32 Seed = 1;
	double Breadth = 1.;
	double Sea = -5.2;
	int32 Shape = 0;	// which land its stage made this time
	FString Trouble;	// why this one must not be played

	TArray<FForm> Forms;
	TArray<FForm> Roads;	// after the weather, so that they stay smooth
	TArray<FSpot> Spots;	// the start first, the rift last
	TArray<FWay> Ways;
	TArray<FPad> Pads;
	int32 Hops = 0;		// climbs for whoever jumps twice
	TArray<FHall> Halls;
	TArray<FHall> Lakes;	// frozen, dead level
	/** Columns that somebody has to put up: the foot, and how far it is to the ceiling */
	TArray<TPair<FVector, double>> Posts;
	double Rough = 1.4, Strata = 1., Storey = 6.;	// what the weather did to the walls
	FVector Tree = FVector(0., 0., 0.);
	double Trunk = 0.;	// no road comes closer to the tree

	TArray<float> Field;	// by level, then Y, then X
	TArray<uint8> Soft;		// where the city is not made of squared stone
	TArray<int32> First;	// first floor of a square; one more than there are squares
	TArray<FFloor> Floors;	// from the lowest up

	// The skin
	TArray<FVector3f> Points, Normals;
	TArray<int32> Faces;	// three each, as seen from the air

	/** False if this one has something wrong with it: take the next Draw */
	bool Build(int32 InChapter, int32 InSeed, int32 Draw, bool bAnyway = false);

	double Solid(const FVector& P) const;	// below zero in stone, about metres to the skin near it
	FVector Slope(const FVector& P) const;	// away from the stone
	static FVector2D PointXY(int32 X, int32 Y) { return FVector2D((X - Grid / 2) * Pitch, (Y - Grid / 2) * Pitch); }
	static FVector2D CellXY(int32 X, int32 Y) { return FVector2D((X - Grid / 2 + .5) * Pitch, (Y - Grid / 2 + .5) * Pitch); }
	static int32 CellAt(const FVector2D& XY);
	/** The floor closest to Z, none further than Reach */
	int32 FloorAt(const FVector2D& XY, double Z, double Reach) const;
	/** How far it is on foot from a floor to all the others, in metres */
	void Walk(int32 Cell, int32 Floor, TArray<float>& Out) const;
	static constexpr int32 StepBit(int32 DX, int32 DY) { return 1 << ((DY + 1) * 3 + DX + 1); }
	bool Goes(int32 Next, int32 Floor) const
	{
		for (int32 I = First[Next]; I < First[Next + 1]; ++I) if (Floors[I].bOpen && FMath::Abs(double(Floors[I].Z - Floors[Floor].Z)) <= 1.9) return true;
		return false;
	}
	/** All squares around with a floor that can be stepped onto */
	template <typename TVisit> void Beside(int32 Cell, int32 Floor, TVisit Visit) const
	{
		const int32 X = Cell % Cells, Y = Cell / Cells;
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				if ((DX == 0 && DY == 0) || X + DX < 0 || Y + DY < 0 || X + DX >= Cells || Y + DY >= Cells) continue;
				const int32 Next = Cell + DY * Cells + DX;
				// Never through the corner between two closed squares, and a little stricter than those who will walk here
				const bool bCorner = DX != 0 && DY != 0;
				if (!(Floors[Floor].Steps & StepBit(DX, DY))) continue;
				if (bCorner && !(Goes(Cell + DX, Floor) && Goes(Cell + DY * Cells, Floor))) continue;
				const double Rise = bCorner ? 2.7 : 1.9;
				for (int32 I = First[Next]; I < First[Next + 1]; ++I)
				{
					// Who gets there has to get back
					if (bCorner && !(Goes(Cell + DX, I) && Goes(Cell + DY * Cells, I))) continue;
					if (Floors[I].bOpen && (Floors[I].Steps & StepBit(-DX, -DY)) && FMath::Abs(double(Floors[I].Z - Floors[Floor].Z)) <= Rise) Visit(Next, I);
				}
			}
		}
	}

	static double Noise(const FVector2D& P, int32 Salt);	// smooth, about -1 to 1
	static double Noise(const FVector& P, int32 Salt);

private:
	// The five lands
	void Highlands(FRandomStream& Rng);
	void Mire(FRandomStream& Rng);
	void Cliffs(FRandomStream& Rng);
	void Caldera(FRandomStream& Rng);
	void Spire(FRandomStream& Rng);

	void Raise(const TArray<FForm>& List, int32 From);
	void Weather();
	void FindFloors();
	void Flood();
	void Skin();
	void Judge();

	// What the stages build with
	FForm& Round(const FVector2D& At, double Radius, double Low, double High, FRandomStream& Rng);
	FForm& Hollow(const FVector2D& At, double Radius, double Low, double High, FRandomStream& Rng);
	FForm& Rib(const TArray<FVector>& Line, double Half, double Thick, double Belly);
	FForm& Bore(const TArray<FVector>& Line, double Half, double High);
	/** Moves a place to level open ground close by, before there is any road */
	void Plant(FSpot& Spot) const;
	int32 AddSpot(const FVector& At, double Radius, ESpot Kind, bool bClearing = false);
	/** Lays a road from spot to spot that keeps to the land where it can. False if there is no way that anyone could walk. */
	bool Connect(int32 A, int32 B, double Half, double Steepest = .5, double Skirt = 0.);
	bool FindWay(const FVector& From, const FVector& To, double Steepest, double Half, TArray<FVector>& Out);
	/** Skirt is how far its banks reach out */
	void Pave(const TArray<FVector>& Line, double Half, double Skirt);
	/** Moves a place to the closest ground that can be reached. False if there is none. */
	bool Settle(FSpot& Spot) const;
	/** Straight up from one step of the city to the next */
	void Stair(const FVector& Foot, const FVector& Head, double Half);
	bool Throw(const FVector& From, const FVector& To, double Over = 7.);
	/** Jump pads where they save the longest walks */
	void AddPads(int32 Wanted);
	/** Stones up the side of a height, for whoever jumps twice */
	void AddHops(int32 Wanted, FRandomStream& Rng);
	bool NearWay(const FVector& P, double Aside, double Under, double Over) const;
	/** Every level somebody could want to stand on gets a way up */
	void ReachAll();
	/** No steep bank anywhere between two squares */
	bool IsRamp(const FVector& A, const FVector& B) const;
	void ClearWays();
	/** Lays the roads again that nobody can walk from end to end in their own lane: a sharp bend on a slope, or two roads that spoiled each other */
	bool MendWays();

	TArray<uint32> Search;	// of FindWay, only while the land is built
	uint32 SearchId = 0;
};
