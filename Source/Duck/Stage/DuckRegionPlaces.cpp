#include "Stage/DuckRegion.h"
#include "Stage/DuckRegionPlan.h"

/*
 * Divides the land into places. Scenery and the shape of the ground both ask which place they are in, so a wood, a field
 * of stones or a ruin is one thing with a middle and an edge, and not a share of everything everywhere.
 *
 * Draws from a stream of its own: roads, hills and everything else stay as they were for a seed.
 */
namespace DuckPlaces
{
	using EPlace = FDuckRegion::EPlace;
	constexpr int32 Kinds = int32(EPlace::Num);

	/** Borders wander, so that nobody sees the straight edges between two middles */
	FVector2D Bend(const FVector2D& XY, int32 Seed)
	{
		const FVector2D Off(Seed % 173 + .37, Seed % 211 + .81);
		return XY + FVector2D(FMath::PerlinNoise2D(XY / 3900. + Off), FMath::PerlinNoise2D(XY / 3900. - Off)) * 1900.
			+ FVector2D(FMath::PerlinNoise2D(XY / 1100. - Off), FMath::PerlinNoise2D(XY / 1100. + Off)) * 420.;
	}
}

int32 FDuckRegion::PlaceAt(const FVector2D& XY, double* OutInside) const
{
	const FVector2D P = Chapter == 5 ? XY : DuckPlaces::Bend(XY, Seed);
	double Near = MAX_dbl, Next = MAX_dbl;
	int32 Best = INDEX_NONE;
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		const double D = Chapter == 5 ? (P - Places[I].At).GetAbsMax() : FVector2D::Distance(P, Places[I].At);
		if (D < Near) { Next = Near; Near = D; Best = I; }
		else Next = FMath::Min(Next, D);
	}
	if (OutInside) *OutInside = Next < 1.e9 ? .5 * (Next - Near) : 1.e4;
	return Best;
}

double FDuckRegion::PlaceDistances(const FVector2D& XY, TArray<double, TInlineAllocator<24>>& Out) const
{
	const FVector2D P = DuckPlaces::Bend(XY, Seed);
	double Near = MAX_dbl;
	for (const FPlace& Place : Places)
	{
		Out.Add(FVector2D::Distance(P, Place.At));
		Near = FMath::Min(Near, Out.Last());
	}
	return Near;
}

void FDuckRegion::DropPlaces()
{
	if (!bWild) return;
	TArray<int32> Room;
	Room.Init(0, Places.Num());
	for (int32 I = 0; I < Grid * Grid; ++I)
	{
		if (!Reach[I]) continue;
		if (const int32 Place = PlaceAt(PointXY(I % Grid, I / Grid)); Place != INDEX_NONE) ++Room[Place];
	}
	const int32 Least = Chapter == 3 || Chapter == 5 ? 5 : 8;
	TArray<int32, TInlineAllocator<8>> Used;
	Used.Init(0, 5);
	for (const FPlace& Place : Places) ++Used[int32(Place.Kind)];
	for (int32 I = Places.Num() - 1; I >= 0; --I)
	{
		if (Room[I] >= 130 || Places.Num() <= Least || Used[int32(Places[I].Kind)] < 2) continue;
		--Used[int32(Places[I].Kind)];
		Places.RemoveAt(I);
		Room.RemoveAt(I);
	}
	if (Chapter > 2) return;
	// Green country without a proper wood: a wide open or stony place far from the small ones becomes one
	int32 Woods = 0, Widest = INDEX_NONE;
	double Most = 0.;
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		const EPlace Kind = Places[I].Kind;
		if (Kind == EPlace::Wood) Woods = FMath::Max(Woods, Room[I]);
		if ((Kind != EPlace::Open && Kind != EPlace::Stone) || Used[int32(Kind)] < 2) continue;
		double Away = 14000.;
		for (const FPlace& Other : Places) if (Other.Kind == EPlace::Wood) Away = FMath::Min(Away, FVector2D::Distance(Other.At, Places[I].At));
		const double Score = FMath::Min(Room[I], 2600) + .2 * FMath::RoundToDouble(Away);
		if (Score <= Most) continue;
		Most = Score;
		Widest = I;
	}
	if (Woods < 2000 && Widest != INDEX_NONE) Places[Widest].Kind = EPlace::Wood;
}

void FDuckRegion::MixPlaces()
{
	// How long the border is between any two, as far as one can walk across it
	const int32 Num = Places.Num();
	TArray<int32> Border, Of, Room;
	Border.Init(0, Num * Num);
	Of.Init(INDEX_NONE, Grid * Grid);
	Room.Init(0, Num);
	for (int32 I = 0; I < Grid * Grid; ++I)
	{
		if (!Reach[I]) continue;
		Of[I] = PlaceAt(PointXY(I % Grid, I / Grid));
		if (Of[I] != INDEX_NONE) ++Room[Of[I]];
	}
	for (int32 I = 0; I < Grid * (Grid - 1); ++I)
	{
		for (const int32 Next : {I + 1, I + Grid})
		{
			if ((Next == I + 1 && Next % Grid == 0) || Of[I] == INDEX_NONE || Of[Next] == INDEX_NONE || Of[I] == Of[Next]) continue;
			++Border[Of[I] * Num + Of[Next]];
			++Border[Of[Next] * Num + Of[I]];
		}
	}
	auto CountAlike = [&]
	{
		int32 Sum = 0;
		for (int32 A = 0; A < Num; ++A) for (int32 B = 0; B < A; ++B) Sum += Border[A * Num + B] >= 6 && Places[A].Kind == Places[B].Kind;
		return Sum;
	};
	// The widest wood stays where it is
	int32 Wood = INDEX_NONE;
	for (int32 I = 0; I < Num; ++I) if (Places[I].Kind == EPlace::Wood && (Wood == INDEX_NONE || Room[I] > Room[Wood])) Wood = I;
	for (int32 Alike = CountAlike(); Alike > 0;)
	{
		int32 Least = Alike;
		FIntPoint Best(INDEX_NONE, INDEX_NONE);
		for (int32 A = 0; A < Num; ++A)
		{
			for (int32 B = 0; B < A; ++B)
			{
				if (A == Wood || B == Wood || Places[A].Kind == Places[B].Kind) continue;
				Swap(Places[A].Kind, Places[B].Kind);
				if (const int32 New = CountAlike(); New < Least)
				{
					Least = New;
					Best = FIntPoint(A, B);
				}
				Swap(Places[A].Kind, Places[B].Kind);
			}
		}
		if (Best.X == INDEX_NONE) return;
		Swap(Places[Best.X].Kind, Places[Best.Y].Kind);
		Alike = Least;
	}
}

void FDuckRegion::DividePlaces()
{
	using namespace DuckPlaces;
	Places.Reset();
	FRandomStream Rng(int32((uint32(Seed) * 2654435761u ^ uint32(Chapter) * 40503u) & uint32(MAX_int32)));
	auto Add = [&](const FVector2D& XY)
	{
		FPlace& New = Places.AddDefaulted_GetRef();
		New.At = FVector2D(FMath::RoundToDouble(XY.X), FMath::RoundToDouble(XY.Y));
		New.Seed = Rng.RandRange(1, MAX_int32 - 1);
	};
	if (Chapter == 3 || Chapter == 5)
	{
		// An island or a court is a place already
		for (const FVector& Hub : Hubs) Add(FVector2D(Hub));
	}
	else
	{
		constexpr int32 Most = 19;
		constexpr double Spacing = 7300.;
		for (int32 N = 0; N < Most; ++N)
		{
			FVector2D Best = FVector2D::ZeroVector;
			double Widest = -1.;
			for (int32 Draw = 0; Draw < 40; ++Draw)
			{
				const FVector2D XY = PickLand(Rng, 2600.);
				double Free = 1.e5;
				for (const FPlace& Other : Places) Free = FMath::Min(Free, FVector2D::Distance(XY, Other.At));
				if (Free > Widest) { Widest = Free; Best = XY; }
			}
			// A narrow land has few wide spots. Then they may lie closer.
			if (Widest < (bWild && N < 10 ? 5000. : Spacing)) break;
			Add(Best);
		}
	}

	// What suits a place best, and is neither next to its like nor all over the map
	int32 Used[Kinds] = {};
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		FPlace& Place = Places[I];
		double Near = MAX_dbl;
		for (const FPlace& Other : Places) if (&Other != &Place) Near = FMath::Min(Near, FVector2D::Distance(Other.At, Place.At));
		Place.Radius = .5 * Near;
		const int32 Link = ClosestLink(Place.At);
		const FVector2D Way(Hubs[Links[Link].Y] - Hubs[Links[Link].X]);
		Place.Axis = FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X));

		// Where there is most room for something big
		Place.Heart = Place.At;
		Place.Room = -MAX_dbl;
		for (int32 Q = 0; Q < 60; ++Q)
		{
			const FVector2D XY = Place.At + DuckRegionGen::WayOf(137.508 * Q) * (.8 * Place.Radius * FMath::Sqrt(Q / 59.));
			double Free = FreeGround(XY);
			for (const FZone& Zone : Zones) if (Zone.Kind == EZone::Flat) Free = FMath::Min(Free, Zone.Distance(XY) - 200.);
			// Of two like it, the one closer to the middle
			if (FMath::Min(Free, 3200.) - 2. * Q <= Place.Room) continue;
			Place.Room = FMath::Min(Free, 3200.) - 2. * Q;
			Place.Heart = FVector2D(FMath::RoundToDouble(XY.X), FMath::RoundToDouble(XY.Y));
		}
		Place.Level = Rock ? double(Sample(Height, Place.Heart)) : Corridor(Place.Heart).Elevation;
		const FVector2D Look = FMath::ClosestPointOnSegment2D(Place.Heart, FVector2D(Hubs[Links[Link].X]), FVector2D(Hubs[Links[Link].Y])) - Place.Heart;
		Place.Tilt = DuckRegionGen::AngleOf(Look);

		double HubNear = MAX_dbl, HillNear = MAX_dbl, Lake = MAX_dbl;
		for (const FVector& Hub : Hubs) HubNear = FMath::Min(HubNear, FVector2D::Distance(Place.At, FVector2D(Hub)));
		for (const FHill& Hill : Hills) if (Hill.Radius > 0.) HillNear = FMath::Min(HillNear, FVector2D::Distance(Place.At, Hill.At) - Hill.Radius);
		for (const FZone& Zone : Zones) if (Zone.Kind == EZone::Flat) Lake = FMath::Min(Lake, Zone.Distance(Place.At));
		double Want[Kinds];
		for (int32 K = 0; K < Kinds; ++K) Want[K] = .9 * Rng.FRand() - .55 * Used[K] * Kinds / FMath::Max(8., double(Places.Num()));
		Want[int32(EPlace::Open)] += (HubNear < 2600. ? .35 : 0.) + (Lake < 0. ? 3. : 0.);
		Want[int32(EPlace::Wood)] += .3;
		Want[int32(EPlace::Stone)] += (Place.Room > 1700. ? .35 : 0.) + (HillNear < 1200. ? .15 : 0.);
		Want[int32(EPlace::Ruin)] += (HubNear < 3400. ? .2 : -.1) + (Place.Room < 900. ? -.5 : 0.);
		// Nothing takes root on ice
		int32 Own = 0, Ice = 0;
		for (int32 Q = 0; Q < 80 && bWild && Chapter == 2; ++Q)
		{
			const FVector2D XY = Place.At + DuckRegionGen::WayOf(137.508 * Q) * (2.4 * Place.Radius * FMath::Sqrt(Q / 79.));
			if (Inland(XY) < 0. || PlaceAt(XY) != I) continue;
			++Own;
			Ice += Zones.ContainsByPredicate([&](const FZone& Zone) { return Zone.Kind == EZone::Flat && Zone.Distance(XY) < 200.; });
		}
		if (Own) Want[int32(EPlace::Wood)] -= 4. * Ice / Own;
		// A sunken place needs ground that belongs to no road, clearing or hill
		Want[int32(EPlace::Hollow)] += Chapter == 3 || Chapter == 5 || Place.Room < 1750. || Lake < 1500. ? -9. : .5;
		for (int32 J = 0; J < I; ++J) if (FVector2D::Distance(Places[J].At, Place.At) < 10500.) Want[int32(Places[J].Kind)] -= .8;
		// At least four kinds on every map
		int32 Known = 0;
		for (const int32 N : Used) Known += N > 0;
		if (bWild && Places.Num() - I <= 4 - Known) for (int32 K = 0; K < Kinds; ++K) Want[K] += Used[K] ? 0. : 4.;
		int32 Best = 0;
		for (int32 K = 1; K < Kinds; ++K) if (Want[K] > Want[Best]) Best = K;
		Place.Kind = EPlace(Best);
		++Used[Best];
	}
}
