#pragma once

#include "Stage/DuckRegion.h"

/**
 * Drawing of a stage before anything is built. Places are in units of Scale and get turned, mirrored and bent for every
 * seed. Radii and rises are in cm.
 */
struct FDuckPlan
{
	using EZone = FDuckRegion::EZone;
	using EDeck = FDuckRegion::EDeck;

	/** Where a bridge or a flight begins or ends */
	struct FEnd
	{
		enum EKind : uint8 { Hub, Hill, Isle };
		EKind Kind;
		int32 Index;
	};
	struct FHill
	{
		FVector2D At;
		double Radius, Rise;
		int32 On = INDEX_NONE;
		FVector2D Face = FVector2D::ZeroVector;	// a place the ledges look at, or zero for the closest road
		bool bPad = false, bTree = false, bSummit = false;	// a summit carries another hill and is no place for a chest
	};
	struct FIsle { FVector2D At; double Radius, Level; };
	struct FSpan { EDeck Kind; FEnd A, B; double Half, Bow; bool bSpare = false; };	// a spare one is built only if B has no other
	struct FThrow { FEnd From, To; };

	TArray<FVector2D> At;		// clearings
	TArray<double> Level;		// 0 lowest, 1 highest
	TArray<int32> Held;			// clearings that need their Level, whatever the land around them does
	TArray<FIntPoint> Links;
	int32 Keep = 0;				// links before this one always stay
	TArray<FDuckRegion::FZone> Zones;
	TArray<FDuckRegion::FZone> Coast;	// see FDuckRegion. Fits the grid as it is: it may be turned by quarters only.
	double Core = 0.;
	int32 Outline = INDEX_NONE;
	double Breadth = 1.;			// of the whole land. A small one makes up for it with more layers:
	struct FBlock { FVector2D A, B; double Half, Rise; };	// see FDuckRegion::FBlock
	TArray<FBlock> Blocks;
	int32 Bridges = 0;			// rock from one level to the next, over a road or a valley
	TArray<FHill> Hills;
	int32 Extra = 0;			// more hills, wherever there is room
	int32 Pools = 0;			// small drops in the open
	int32 Pads = 0;				// that many of the hills get a pad
	TArray<int32> Tunnels;		// links that run through rock
	int32 Arches = 0;			// and rock arches over other links
	TArray<FIsle> Isles;
	TArray<FSpan> Spans;
	TArray<FThrow> Throws;

	int32 Hub(double X, double Y, double Z) { At.Emplace(X, Y); Level.Add(Z); return At.Num() - 1; }
	void Path(std::initializer_list<int32> Stops)
	{
		const int32* Last = nullptr;
		for (const int32& Stop : Stops)
		{
			if (Last) Links.Emplace(*Last, Stop);
			Last = &Stop;
		}
	}
	void KeepAll() { Keep = Links.Num(); }
	int32 Link(int32 A, int32 B) const { return Links.IndexOfByPredicate([=](const FIntPoint& L) { return (L.X == A && L.Y == B) || (L.X == B && L.Y == A); }); }
	/** Ground a hill takes up around its middle, with its road and ledges */
	static double Extent(double Radius, double Rise)
	{
		return Radius + FMath::Max(FDuckRegion::HillRoad + Rise / 4.6, FMath::CeilToDouble(Rise / FDuckRegion::LedgeRise - 1.) * FDuckRegion::LedgeDepth) + 150.;
	}
	void Zone(EZone Kind, double AX, double AY, double BX, double BY, double Radius, double Widen = 1.) { Zones.Add({FVector2D(AX, AY), FVector2D(BX, BY), Radius, Kind, 0., Widen}); }
	int32 AddHill(double X, double Y, double Radius, double Rise)
	{
		FHill& New = Hills.AddDefaulted_GetRef();
		New.At = FVector2D(X, Y);
		New.Radius = Radius;
		New.Rise = Rise;
		return Hills.Num() - 1;
	}
	int32 AddIsle(double X, double Y, double Radius, double Z) { return Isles.Add({FVector2D(X, Y), Radius, Z}); }
	void Span(EDeck Kind, FEnd A, FEnd B, double Half, double Bow = 0.) { Spans.Add({Kind, A, B, Half, Bow}); }
	void Throw(FEnd From, FEnd To) { Throws.Add({From, To}); }

	/** The drawing of a chapter's variant. See Docs/MAPS.md for what each must feel like. */
	void Draw(int32 Chapter, int32 Variant, FRandomStream& Rng);
	/** Makes one up (DuckRegionWild.cpp). Returns which big feature it is about. */
	int32 Invent(int32 Chapter, FRandomStream& Rng);
};

namespace DuckPlans
{
	/** Houses of the fortress, on all plots of the lattice or some of them. In lattice steps. */
	void Houses(FDuckPlan& P, FRandomStream& Rng, double Share, const TSet<FIntPoint>* Plots = nullptr);
}

namespace DuckRegionGen
{
	constexpr double Scale = 21500.;
	constexpr double Lattice = 7000.;	// distance between the courts of the fortress

	constexpr double WildGrade = .47, ShortGrade = .56;	// roads of invented maps
	constexpr double HubPad = 1100.;	// a link leaves its clearing level for this long
	constexpr double HubLevel = 1650.;	// a clearing is level this far, and nothing is built there

	// Neighbours on the grid, straight ones first. The way back is Way ^ 1, or 11 - Way slantwise.
	inline constexpr int32 WayX[] = {1, -1, 0, 0, 1, 1, -1, -1};
	inline constexpr int32 WayY[] = {0, 0, 1, -1, 1, -1, 1, -1};

	uint32 Hash(int32 X, int32 Y, int32 Seed);
	double Hash01(int32 X, int32 Y, int32 Seed);
	/** Ravines need something to be cut into */
	double LowestLand(int32 Chapter);
	inline FVector2D Snap(const FVector2D& P) { return FVector2D(FMath::RoundToDouble(P.X), FMath::RoundToDouble(P.Y)); }
	inline double Noise(const FVector2D& P) { return FMath::PerlinNoise2D(P); }
	inline double AngleOf(const FVector2D& Way) { return FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)); }
	inline FVector2D WayOf(double Degrees) { return FVector2D(1., 0.).GetRotated(Degrees); }
	inline double SegmentDistance(const FVector2D& P, const FVector2D& A, const FVector2D& B) { return FVector2D::Distance(P, FMath::ClosestPointOnSegment2D(P, A, B)); }

	inline double Smooth(double A, double B, double X)
	{
		const double T = FMath::Clamp((X - A) / (B - A), 0., 1.);
		return T * T * (3. - 2. * T);
	}
}
