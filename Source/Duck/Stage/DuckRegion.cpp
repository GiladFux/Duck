#include "Stage/DuckRegion.h"
#include "Async/ParallelFor.h"
#include "Stage/DuckRegionPlan.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckRegionGen
{
	constexpr double MaxGrade = .36;

	/** Sharp crests with smooth valleys, about 0..1 */
	double Ridges(FVector2D P)
	{
		double Sum = 0., Weight = .55, Carry = 1.;
		for (int32 I = 0; I < 4; ++I)
		{
			const double Crest = FMath::Square(1. - FMath::Min(1., FMath::Abs(Noise(P)) * 1.45));
			Sum += Crest * Weight * Carry;
			Carry = FMath::Clamp(Crest * 1.5, 0., 1.);
			Weight *= .48;
			P = FVector2D(P.X * 1.62 - P.Y * 1.27, P.X * 1.27 + P.Y * 1.62) + FVector2D(17.3, 41.7);
		}
		return Sum;
	}

	uint32 Hash(int32 X, int32 Y, int32 Seed)
	{
		uint32 H = uint32(X) * 0x8da6b343u ^ uint32(Y) * 0xd8163841u ^ uint32(Seed) * 0xcb1ab31fu;
		H = (H ^ (H >> 15)) * 0x2c1b3c6du;
		H = (H ^ (H >> 12)) * 0x297a2d39u;
		return H ^ (H >> 15);
	}
	double Hash01(int32 X, int32 Y, int32 Seed) { return (Hash(X, Y, Seed) & 0xffff) / 65535.; }

	/** Rock beds: flat shelves joined by steep faces */
	double Strata(double H, double Bed, double Amount)
	{
		const double Layer = FMath::FloorToDouble(H / Bed);
		const double F = H / Bed - Layer;
		return FMath::Lerp(H, (Layer + Smooth(.5, 1., F)) * Bed, Amount);
	}

	/** What makes the ground of the five regions different */
	struct FStyle
	{
		double Sea, Relief, HubMin, HubMax, WidthMin, WidthMax;
		double Bias;	// rock or drop at the rim of the world
		double Peak, Bed, BedAmount, Spires;
		double Roll;	// how much the open country rolls
		double Rim;		// where the open country ends. 0 leaves nothing but clearings and roads: islands.
		double Sharp;	// how suddenly the land changes between a high and a low road
		double Fall;	// how steeply a drop goes on
		double Low;		// height of the lowest land: ravines need something to be cut into
		int32 Ravines;	// at most
	};
	const FStyle& Style(int32 Chapter)
	{
		static const FStyle Styles[] = {
			{-520., 1900., 2500., 3100., 800., 1200., .06, 3000., 620., .45, 0., 1., 23600., 2., 1.35, 500., 2},	// Gilded Highlands
			{-210., 2300., 2500., 3100., 800., 1200., .30, 3000., 900., .25, 0., .55, 23600., 3., 1.5, 440., 2},	// Frostbound Mire
			{-2350., 3600., 2700., 3500., 700., 950., -1., 3700., 520., .60, 1., .7, 0., 2., 5., 130., 0},		// Moonlit Cliffs
			{-380., 1900., 2450., 3000., 800., 1200., .12, 3400., 760., .55, 0., .5, 23600., 8., 1.6, 440., 2},	// Ashen Caldera
			{-2350., 3400., 2250., 2250., 800., 800., -.10, 3000., 400., .0, 0., 0., 23200., 0., 1., 130., 0},	// Obsidian Spire
		};
		return Styles[FMath::Clamp(Chapter, 1, 5) - 1];
	}

	double LowestLand(int32 Chapter) { return Style(Chapter).Low; }

	double Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C) { return (B - A) ^ (C - A); }
	bool SegmentsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		return Cross(A, B, C) * Cross(A, B, D) < 0. && Cross(C, D, A) * Cross(C, D, B) < 0.;
	}

	bool IsConnected(int32 NumHubs, const TArray<FIntPoint>& Links, int32 Skip)
	{
		TArray<int32, TInlineAllocator<20>> Open = {0};
		uint32 Seen = 1;
		while (!Open.IsEmpty())
		{
			const int32 At = Open.Pop();
			for (int32 I = 0; I < Links.Num(); ++I)
			{
				if (I == Skip || (Links[I].X != At && Links[I].Y != At)) continue;
				const int32 To = Links[I].X == At ? Links[I].Y : Links[I].X;
				if (Seen & (1u << To)) continue;
				Seen |= 1u << To;
				Open.Add(To);
			}
		}
		return Seen == (1u << NumHubs) - 1u;
	}

	/** Links meet only at clearings, and nothing crowds anything else */
	bool IsTidy(const TArray<FVector2D>& At, const TArray<FIntPoint>& Links, double Spacing, double Passing)
	{
		for (int32 I = 0; I < At.Num(); ++I)
		{
			for (int32 J = I + 1; J < At.Num(); ++J) if (FVector2D::Distance(At[I], At[J]) < Spacing) return false;
			for (const FIntPoint& L : Links)
			{
				if (L.X != I && L.Y != I && SegmentDistance(At[I], At[L.X], At[L.Y]) < Passing) return false;
			}
		}
		for (int32 I = 0; I < Links.Num(); ++I)
		{
			for (int32 J = I + 1; J < Links.Num(); ++J)
			{
				if (SegmentsCross(At[Links[I].X], At[Links[I].Y], At[Links[J].X], At[Links[J].Y])) return false;
			}
		}
		return true;
	}
}

int32 FDuckRegion::VariantOf(int32 InSeed)
{
	return DuckRegionGen::Hash(InSeed, 0x5eed, 77) % NumVariants;
}

double FDuckRegion::FZone::Distance(const FVector2D& XY) const
{
	const FVector2D Way = B - A;
	const double T = Way.IsNearlyZero() ? 0. : FMath::Clamp(((XY - A) | Way) / Way.SizeSquared(), 0., 1.);
	return FVector2D::Distance(XY, A + Way * T) - Radius * FMath::Lerp(1., Widen, T);
}

double FDuckRegion::FZone::SquareDistance(const FVector2D& XY) const
{
	return (XY - FMath::ClosestPointOnSegment2D(XY, A, B)).GetAbsMax() - Radius;
}

double FDuckRegion::Inland(const FVector2D& XY) const
{
	const bool bKeep = Chapter == 5;
	if (Rock)
	{
		// Beyond the grid there is no land
		constexpr double Last = Edge - 1.;
		const FVector2D In(FMath::Clamp(XY.X, -Last, Last), FMath::Clamp(XY.Y, -Last, Last));
		return Sample(Shore, In) - FVector2D::Distance(XY, In);
	}
	if (Coast.IsEmpty()) return bKeep ? SquareRim - XY.GetAbsMax() : RoundRim - XY.Size();
	double Inside = -MAX_dbl;
	for (const FZone& Lobe : Coast) Inside = FMath::Max(Inside, -(bKeep ? Lobe.SquareDistance(XY) : Lobe.Distance(XY)));
	return Inside;
}

FVector2D FDuckRegion::PickLand(FRandomStream& Rng, double Inside) const
{
	if (Rock)
	{
		FVector2D Best(Hubs.Num() ? FVector2D(Hubs[0]) : FVector2D::ZeroVector);
		double Widest = -MAX_dbl;
		for (int32 Try = 0; Try < 24 && Country.Num(); ++Try)
		{
			const int32 Cell = Country[Rng.RandRange(0, Country.Num() - 1)].X;
			const double X = Rng.FRand(), Y = Rng.FRand();
			const FVector2D XY = PointXY(Cell % (Grid - 1), Cell / (Grid - 1)) + FVector2D(X, Y) * Pitch;
			const double Far = Sample(Margin, XY);
			if (Far > Widest) { Widest = Far; Best = XY; }
			if (Far >= Inside) return XY;
		}
		return Best;
	}
	if (Coast.IsEmpty())
	{
		const double Out = (RoundRim - Inside) * FMath::Sqrt(Rng.FRand());
		const double Angle = Rng.FRand() * 360.;
		return DuckRegionGen::WayOf(Angle) * Out;
	}
	FVector2D Best = Coast[0].A;
	double Widest = -MAX_dbl;
	for (int32 Try = 0; Try < 24; ++Try)
	{
		const float Half = 24000.f * float(Breadth);
		const double X = Rng.FRandRange(-Half, Half);
		const FVector2D XY(X, Rng.FRandRange(-Half, Half));
		const double Far = Inland(XY);
		if (Far > Widest) { Widest = Far; Best = XY; }
		if (Far >= Inside) return XY;
	}
	return Best;
}

double FDuckRegion::PathLength(int32 A, int32 B) const
{
	TArray<double, TInlineAllocator<20>> Cost;
	Cost.Init(1.e9, Hubs.Num());
	Cost[A] = 0.;
	for (bool bAgain = true; bAgain;)
	{
		bAgain = false;
		for (const FIntPoint& L : Links)
		{
			const double Length = FVector::Dist2D(Hubs[L.X], Hubs[L.Y]);
			if (Cost[L.X] + Length < Cost[L.Y] - .01) { Cost[L.Y] = Cost[L.X] + Length; bAgain = true; }
			if (Cost[L.Y] + Length < Cost[L.X] - .01) { Cost[L.X] = Cost[L.Y] + Length; bAgain = true; }
		}
	}
	return Cost[B];
}

FVector2D FDuckRegion::AlongLink(int32 Link, double Distance, FVector2D& OutDirection) const
{
	const FVector2D A(Hubs[Links[Link].X]), B(Hubs[Links[Link].Y]);
	OutDirection = (B - A).GetSafeNormal();
	return A + OutDirection * Distance;
}

int32 FDuckRegion::ClosestLink(const FVector2D& XY) const
{
	int32 Best = 0;
	double Near = MAX_dbl;
	for (int32 I = 0; I < Links.Num(); ++I)
	{
		const double D = DuckRegionGen::SegmentDistance(XY, FVector2D(Hubs[Links[I].X]), FVector2D(Hubs[Links[I].Y]));
		if (D < Near) { Near = D; Best = I; }
	}
	return Best;
}

FVector FDuckJumpPad::GetLaunch() const
{
	const double Up = FMath::Sqrt(2. * Gravity * FMath::Max(1., Apex - From.Z));
	return FVector(FVector2D(To - From) / GetSeconds(), Up);
}

double FDuckJumpPad::GetSeconds() const
{
	return FMath::Sqrt(2. * FMath::Max(1., Apex - From.Z) / Gravity) + FMath::Sqrt(2. * FMath::Max(1., Apex - To.Z) / Gravity);
}

bool FDuckRegion::FDeck::Covers(const FVector2D& XY, double Inset, double& OutZ) const
{
	if (IsRound())
	{
		OutZ = A.Z;
		return FVector2D::DistSquared(XY, FVector2D(A)) <= FMath::Square(FMath::Max(0., Half - Inset));
	}
	const FVector2D Way(B - A), From = XY - FVector2D(A);
	const double T = (From | Way) / Way.SizeSquared();
	if (T < 0. || T > 1. || FMath::Abs(From ^ Way.GetSafeNormal()) > Half - Inset) return false;
	OutZ = HeightAt(T);
	return true;
}

bool FDuckRegion::IsUnderFlight(const FVector2D& XY, double Room) const
{
	for (const FDuckJumpPad& Pad : Pads)
	{
		const double Seconds = Pad.GetSeconds();
		for (int32 I = 0; I <= 40; ++I)
		{
			const FVector At = Pad.Along(Seconds * I / 40.);
			if (FVector2D::DistSquared(FVector2D(At), XY) < FMath::Square(Room) && At.Z - Sample(Height, FVector2D(At)) < 600.) return true;
		}
	}
	return false;
}

bool FDuckRegion::FindDeck(const FVector2D& XY, double Z, double Above, double& OutZ, double Inset, bool bOnFoot) const
{
	bool bAny = false;
	for (const FDeck& Deck : Decks)
	{
		double Floor;
		if ((bOnFoot && !Deck.bOnFoot) || !Deck.Covers(XY, Inset, Floor) || Floor > Z + Above || (bAny && FMath::Abs(Floor - Z) >= FMath::Abs(OutZ - Z))) continue;
		OutZ = Floor;
		bAny = true;
	}
	return bAny;
}

void FDuckRegion::BuildLayout(int32 InChapter, int32 InSeed, bool bInWild, int32 Draw)
{
	using namespace DuckRegionGen;
	Chapter = FMath::Clamp(InChapter, 1, 5);
	Seed = InSeed;
	Variant = VariantOf(Seed);
	const FStyle& S = Style(Chapter);
	Sea = S.Sea;
	const bool bKeep = Chapter == 5;
	FRandomStream Rng(int32(Hash(Seed, Chapter, 4127 + 31 * Draw) & MAX_int32));

	Drawing = MakeShared<FDuckPlan>();
	FDuckPlan& Plan = *Drawing;
	bWild = bInWild;
	if (bWild) Variant = Plan.Invent(Chapter, Rng);
	else Plan.Draw(Chapter, Variant, Rng);

	// Turn, mirror and bend the drawing as far as it stays a good map
	const bool bCoast = !Plan.Coast.IsEmpty();
	const double Turn = bKeep || bCoast ? 90. * Rng.RandRange(0, 3) : Rng.FRandRange(0.f, 360.f);
	const double Mirror = Rng.FRand() < .5f ? -1. : 1.;
	FVector2D Bend[2];
	for (FVector2D& Offset : Bend)
	{
		Offset.X = Rng.FRandRange(0.f, 200.f);
		Offset.Y = Rng.FRandRange(0.f, 200.f);
	}
	double Nudge = 0.;
	auto Place = [&](const FVector2D& Unit)
	{
		FVector2D XY = Unit + FVector2D(Noise(Unit * 1.25 + Bend[0]), Noise(Unit * 1.25 + Bend[1])) * Nudge;
		XY.Y *= Mirror;
		XY = XY.GetRotated(Turn) * Scale;
		return FVector2D(FMath::RoundToDouble(XY.X), FMath::RoundToDouble(XY.Y));
	};
	TArray<FVector2D> At;
	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		Nudge = bKeep || bWild ? 0. : .15 * (1. - Attempt / 11.);
		At.Reset();
		for (const FVector2D& Unit : Plan.At) At.Add(Place(Unit).GetClampedToMaxSize(bKeep || bCoast ? 1.e6 : .96 * Scale));
		if (IsTidy(At, Plan.Links, 5500., 3700.)) break;
	}
	for (FVector2D& XY : At) XY = FVector2D(FMath::RoundToDouble(XY.X), FMath::RoundToDouble(XY.Y));
	Zones.Reset();
	for (const FZone& Zone : Plan.Zones) Zones.Add({Place(Zone.A), Place(Zone.B), Zone.Radius, Zone.Kind, 0., Zone.Widen});
	Coast.Reset();
	for (const FZone& Lobe : Plan.Coast) Coast.Add({Place(Lobe.A), Place(Lobe.B), Lobe.Radius, Lobe.Kind, 0., Lobe.Widen});
	Core = Plan.Core;
	Outline = Plan.Outline;
	Breadth = bWild ? Plan.Breadth : 1.;
	const double Scope = FMath::Min(1., Breadth);
	for (FDuckPlan::FHill& Hill : Plan.Hills)
	{
		if (!Hill.Face.IsZero()) Hill.Face = Place(Hill.Face);
		Hill.At = Place(Hill.At);
	}
	for (FDuckPlan::FIsle& Isle : Plan.Isles) Isle.At = Place(Isle.At);
	for (FDuckPlan::FBlock& Block : Plan.Blocks) { Block.A = Place(Block.A); Block.B = Place(Block.B); }
	Gates.Reset();
	for (const FDuckPlan::FSpan& Span : Plan.Spans)
	{
		if (!bCoast) break;
		auto Middle = [&](const FDuckPlan::FEnd& End) { return End.Kind == FDuckPlan::FEnd::Hub ? At[End.Index] : End.Kind == FDuckPlan::FEnd::Hill ? Plan.Hills[End.Index].At : Plan.Isles[End.Index].At; };
		Gates.Add({Middle(Span.A), Middle(Span.B), 1300., EZone::Flat});
	}

	Links = Plan.Links;
	// Close some of the optional ways, a different set each run
	for (int32 I = Links.Num() - 1; I >= Plan.Keep; --I)
	{
		const bool bClose = Rng.FRand() < .3f;
		if (!bClose || !IsConnected(At.Num(), Links, I)) continue;
		int32 Ways[2] = {};
		for (const FIntPoint& L : Links)
		{
			Ways[0] += L.X == Links[I].X || L.Y == Links[I].X;
			Ways[1] += L.X == Links[I].Y || L.Y == Links[I].Y;
		}
		if (Ways[0] > 2 && Ways[1] > 2) Links.RemoveAt(I);
	}

	DrawLay();
	Hubs.Reset();
	for (int32 I = 0; I < At.Num(); ++I)
	{
		const double Level = FMath::Clamp(Plan.Level[I] + Rng.FRandRange(-.05f, .05f), 0., 1.05);
		Hubs.Emplace(At[I], S.Low + S.Relief * Level * (!bWild ? 1. : Chapter == 3 ? 1.4 : bKeep ? 1.35 : 1.));
	}
	// Steps between clearings that a walker can climb. A lake is level right to its shore, so the way out of one is steeper.
	TArray<double> Grade;
	for (const FIntPoint& L : Links)
	{
		double Most = bWild ? WildGrade : MaxGrade;
		for (const FZone& Zone : Zones)
		{
			if (!bWild || Zone.Kind != EZone::Flat || Zone.Radius < 1700. || FMath::Min(Zone.Distance(FVector2D(Hubs[L.X])), Zone.Distance(FVector2D(Hubs[L.Y]))) > -1000.) continue;
			Most = FMath::Min(Most, .66 / (1. + 1.5 * (Zone.Radius - 1100.) / 1900.));
		}
		Grade.Add(Most);
	}
	if (bWild) RaiseHubs(Plan, Grade);

	// The party arrives at the outer rim. The rift is any clearing far enough away.
	TArray<int32> Rim;
	TArray<double> Ends;	// the longest way from each. On a land with a shape of its own the party arrives where that is long.
	for (int32 I = 0; I < Hubs.Num(); ++I)
	{
		double Way = 0.;
		for (int32 J = 0; J < Hubs.Num() && bCoast; ++J) Way = FMath::Max(Way, PathLength(I, J));
		Ends.Add(Way);
	}
	for (int32 I = 0; I < Hubs.Num(); ++I)
	{
		bool bFar = false;
		for (const FVector& Other : Hubs) bFar |= FVector::Dist2D(Hubs[I], Other) >= 17000. * Scope;
		if (bFar && (bCoast ? Ends[I] >= .78 * FMath::Max(Ends) : Hubs[I].Size2D() > .55 * Scale)) Rim.Add(I);
	}
	if (Rim.IsEmpty()) Rim.Add(0);
	const int32 Start = Rim[Rng.RandRange(0, Rim.Num() - 1)];
	double Longest = 0.;
	for (int32 I = 0; I < Hubs.Num(); ++I) Longest = FMath::Max(Longest, PathLength(Start, I));
	TArray<int32> Far;
	for (int32 I = 0; I < Hubs.Num(); ++I)
	{
		if (FVector::Dist2D(Hubs[Start], Hubs[I]) < 14000. * Scope || PathLength(Start, I) < FMath::Min(20000., FMath::Max(.6 * Longest, bWild ? FMath::Min(16500. * Scope, .95 * Longest) : 0.))) continue;
		// Nobody has to walk a long land from one end to the other
		if (!bCoast || PathLength(Start, I) <= 58000.) Far.Add(I);
	}
	if (Far.IsEmpty())
	{
		Far.Add(Start ? 0 : 1);
		for (int32 I = 0; I < Hubs.Num(); ++I) if (PathLength(Start, I) > PathLength(Start, Far[0])) Far[0] = I;
	}
	const int32 Rift = Far[Rng.RandRange(0, Far.Num() - 1)];

	for (int32 Pass = 0; Pass < 200 && !bWild; ++Pass)
	{
		double Worst = 0.;
		for (int32 I = 0; I < Links.Num(); ++I)
		{
			const FIntPoint& L = Links[I];
			const double Limit = Grade[I] * (FVector::Dist2D(Hubs[L.X], Hubs[L.Y]) - 2. * HubPad);
			const double Step = Hubs[L.Y].Z - Hubs[L.X].Z;
			const double Excess = FMath::Abs(Step) - Limit;
			if (Excess <= 0.) continue;
			Worst = FMath::Max(Worst, Excess);
			const double Move = .5 * Excess * FMath::Sign(Step);
			Hubs[L.X].Z += Move;
			Hubs[L.Y].Z -= Move;
		}
		if (Worst < 1.) break;
	}
	for (FVector& Hub : Hubs) Hub.Z = FMath::RoundToDouble(FMath::Max(Hub.Z, 110.));

	auto Trade = [&](int32 A, int32 B)
	{
		if (A == B) return;
		Swap(Hubs[A], Hubs[B]);
		for (FIntPoint& L : Links)
		{
			for (int32* End : {&L.X, &L.Y}) *End = *End == A ? B : *End == B ? A : *End;
		}
		auto Follow = [&](FDuckPlan::FEnd& End) { if (End.Kind == FDuckPlan::FEnd::Hub) End.Index = End.Index == A ? B : End.Index == B ? A : End.Index; };
		for (FDuckPlan::FSpan& Span : Plan.Spans) { Follow(Span.A); Follow(Span.B); }
		for (FDuckPlan::FThrow& Throw : Plan.Throws) { Follow(Throw.From); Follow(Throw.To); }
	};
	Trade(Start, 0);
	Trade(Rift == 0 ? Start : Rift, Hubs.Num() - 1);

	HubRadius.Reset();
	for (int32 I = 0; I < Hubs.Num(); ++I) HubRadius.Add(Rng.FRandRange(S.HubMin, S.HubMax) + (bWild && Chapter == 3 ? 650. : 0.));	// more room for its levels
	LinkWidth.Reset();
	for (int32 I = 0; I < Links.Num(); ++I) LinkWidth.Add(Rng.FRandRange(S.WidthMin, S.WidthMax));
	for (FVector2D& Offset : Shift)
	{
		Offset.X = Rng.FRandRange(0.f, 200.f);
		Offset.Y = Rng.FRandRange(0.f, 200.f);
	}
	// A lake lies as high as the clearing in it
	for (FZone& Zone : Zones)
	{
		if (Zone.Kind != EZone::Flat) continue;
		double Near = MAX_dbl;
		for (const FVector& Hub : Hubs)
		{
			const double D = SegmentDistance(FVector2D(Hub), Zone.A, Zone.B);
			if (D < Near) { Near = D; Zone.Level = Hub.Z; }
		}
	}

	FitLay();
	if (Lay.Range > 0.)
	{
		// The land runs down to the ice, and stays clear of what hangs on chains
		for (const FZone& Zone : Zones) if (Zone.Kind == EZone::Flat && Zone.Radius > 1700.) Lay.Dips.Add({Zone.A, Zone.B, Zone.Radius, EZone::Flat, Zone.Level + 130.});
		for (const FDuckPlan::FSpan& Span : Plan.Spans)
		{
			if (Chapter != 4 || Span.A.Kind != FDuckPlan::FEnd::Hub || Span.B.Kind != FDuckPlan::FEnd::Isle) continue;
			const double Level = FMath::Max(Hubs[Span.A.Index].Z - 1000., S.Low);
			for (int32 I = Span.B.Index; I < Plan.Isles.Num() && (I == Span.B.Index || Plan.Spans.ContainsByPredicate([&](const FDuckPlan::FSpan& Next) { return Next.A.Kind == FDuckPlan::FEnd::Isle && Next.A.Index == I - 1 && Next.B.Kind == FDuckPlan::FEnd::Isle && Next.B.Index == I; })); ++I)
			{
				Lay.Dips.Add({Plan.Isles[I].At, Plan.Isles[I].At, Plan.Isles[I].Radius + 700., EZone::Flat, Level});
				// Nothing rises between the clearing and the first one
				if (I == Span.B.Index) Lay.Dips.Add({FVector2D(Hubs[Span.A.Index]), Plan.Isles[I].At, 750., EZone::Flat, Hubs[Span.A.Index].Z});
			}
		}
	}

	TArray<int32> Ways;
	for (int32 I = 0; I < Links.Num(); ++I) if (Links[I].X == 0 || Links[I].Y == 0) Ways.Add(I);
	// The welcome gate stands across the first road, and its feet must not stand on another one
	auto WayTo = [this](int32 I) { return FVector2D(Hubs[Links[I].X == 0 ? Links[I].Y : Links[I].X] - Hubs[0]).GetSafeNormal(); };
	auto Apart = [&](int32 I)
	{
		double Closest = 180.;
		for (const int32 Other : Ways) if (Other != I) Closest = FMath::Min(Closest, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(WayTo(I) | WayTo(Other), -1., 1.))));
		return Closest;
	};
	constexpr double GateRoom = 46.;
	FirstLink = Ways[Rng.RandRange(0, Ways.Num() - 1)];
	if (Apart(FirstLink) < GateRoom) for (const int32 I : Ways) if (Apart(I) > Apart(FirstLink)) FirstLink = I;
	Ravines.Reset();
	Carried.Reset();
	Hills.Reset();
	Caves.Reset();
	if (S.Ravines) SinkRoad(Plan);
	PlaceCaves(Plan, Rng);
	DrawPlots();
	PlaceHills(Plan, Rng);
	DividePlaces();
	if (!TreeSite.IsZero())
	{
		// The first road leads the eye to the great tree
		double Best = -2.;
		for (const int32 I : Ways)
		{
			const double Look = (WayTo(I) | FVector2D(TreeSite - Hubs[0]).GetSafeNormal()) - (Apart(I) < GateRoom ? 1.5 : 0.);
			if (Look > Best) { Best = Look; FirstLink = I; }
		}
	}
}

void FDuckRegion::PlaceCaves(const FDuckPlan& Plan, FRandomStream& Rng)
{
	using namespace DuckRegionGen;
	Caves.Reset();
	const double Ends = Chapter == 5 ? 1500. : 1900.;	// clear of the level ground in both clearings
	for (const int32 Link : Plan.Tunnels)
	{
		if (!Links.IsValidIndex(Link) || Link >= Plan.Keep) continue;
		const double Lift = Rng.FRand();
		const double Half = Rng.FRand();
		double Run = Rng.FRandRange(2600.f, 3500.f);
		// On an invented map a cave is a place of its own: long, and some of them are halls
		const bool bHall = bWild && Chapter != 5;
		if (bHall) Run = 1.45 * Run;
		const FVector2D A(Hubs[Links[Link].X]), B(Hubs[Links[Link].Y]);
		const double Length = FVector2D::Distance(A, B);
		double Mid = Length * .5;
		for (const FZone& Zone : Zones)
		{
			if (Zone.Kind != EZone::Rock || !SegmentsCross(A, B, Zone.A, Zone.B)) continue;
			// Right through the ridge
			const double Away = FMath::Abs(Cross(Zone.A, Zone.B, A)), Beyond = FMath::Abs(Cross(Zone.A, Zone.B, B));
			Mid = Length * Away / (Away + Beyond);
			const double Slant = FMath::Abs((B - A).GetSafeNormal() ^ (Zone.B - Zone.A).GetSafeNormal());
			Run = FMath::Max(Run, 2. * Zone.Radius / FMath::Max(.6, Slant) - 500.);
		}
		Run = FMath::Min(Run, 2. * (FMath::Min(Mid, Length - Mid) - Ends));
		if (Run < 1500.) continue;
		FCave Cave;
		Cave.Link = Link;
		Cave.From = FMath::RoundToDouble(Mid - Run * .5);
		Cave.To = FMath::RoundToDouble(Mid + Run * .5);
		// The rock over a mouth is 40 m wide. Where two roads part it would hang into the other one.
		auto InTheWay = [&](double Along)
		{
			FVector2D Way;
			const FVector2D Mouth = AlongLink(Link, Along, Way), Side = FVector2D(-Way.Y, Way.X) * 2000.;
			for (int32 I = 0; I < Links.Num(); ++I)
			{
				if (I == Link) continue;
				const FVector2D From(Hubs[Links[I].X]), To(Hubs[Links[I].Y]);
				if (SegmentsCross(From, To, Mouth - Side, Mouth + Side) || SegmentDistance(Mouth - Side, From, To) < 450. || SegmentDistance(Mouth + Side, From, To) < 450.) return true;
			}
			return false;
		};
		while (bHall && Cave.To - Cave.From >= 1500. && InTheWay(Cave.From)) Cave.From += 100.;
		while (bHall && Cave.To - Cave.From >= 1500. && InTheWay(Cave.To)) Cave.To -= 100.;
		if (Cave.To - Cave.From < 1500.) continue;
		Cave.Height = bHall ? 900. + 330. * FMath::Max(Lift, Half) : 820. + 170. * Lift;
		Cave.HalfWidth = bHall ? 620. + 360. * Half : 560. + 90. * Half;
		Caves.Add(Cave);
	}
	const int32 First = Rng.RandRange(0, Links.Num() - 1);
	int32 Arches = Plan.Arches;
	for (int32 Step = 0; Step < Links.Num() && Arches > 0; ++Step)
	{
		const int32 Link = (First + Step * 5) % Links.Num();
		const double Lift = Rng.FRand();
		const double Slide = Rng.FRandRange(-.3f, .3f);
		const double Length = FVector::Dist2D(Hubs[Links[Link].X], Hubs[Links[Link].Y]);
		if (Link == FirstLink || (Ravines.Num() && Ravines[0].Link == Link) || Length < 8200. || Caves.ContainsByPredicate([=](const FCave& Other) { return Other.Link == Link; })) continue;
		const double Mid = Length * .5 + Slide * (Length - 8000.);
		// Where the road crosses a gorge there is nothing for an arch to stand on
		FVector2D Way;
		const FVector2D XY = AlongLink(Link, Mid, Way);
		if (Zones.ContainsByPredicate([&](const FZone& Z) { return Z.Kind != EZone::Rock && Z.Distance(XY) < 1800.; })) continue;
		FCave Cave;
		Cave.Link = Link;
		Cave.bArch = true;
		Cave.From = FMath::RoundToDouble(Mid - 300.);
		Cave.To = FMath::RoundToDouble(Mid + 300.);
		Cave.Height = 1000. + 300. * Lift;
		Cave.HalfWidth = 700.;
		Caves.Add(Cave);
		--Arches;
	}
}

void FDuckRegion::PlaceHills(FDuckPlan& Plan, FRandomStream& Rng)
{
	using namespace DuckRegionGen;
	const FStyle& S = Style(Chapter);
	const bool bKeep = Chapter == 5, bIslands = S.Rim <= 0.;
	Hills.Reset();
	TreeSite = FVector::ZeroVector;

	RaiseBlocks(Plan);

	auto Room = [this](const FVector2D& XY) { return FreeGround(XY); };
	auto Raise = [&](FHill& Hill, const FVector2D& Face)
	{
		const double Side = Rng.FRand() < .5f ? -1. : 1.;
		if (bKeep)
		{
			// The stair starts from the highest street beside the house
			double Ground[4], High = -MAX_dbl;
			int32 Best = 0;
			for (int32 Q = 0; Q < 4; ++Q)
			{
				Ground[Q] = MAX_dbl;
				for (const double Off : {-.9, .9}) Ground[Q] = FMath::Min(Ground[Q], Corridor(Hill.At + FVector2D(Hill.Radius + 400., Hill.Radius * Off).GetRotated(90. * Q)).Elevation);
				if (Ground[Q] > Ground[Best] + 1.) Best = Q;
				High = FMath::Max(High, Ground[Q]);
			}
			// On a raised block the way up starts where no stair of the block is
			const FPlot* Plot = Plots.FindByPredicate([&](const FPlot& Other) { return FVector2D::Distance(Other.At, Hill.At) < 100.; });
			if (Plot) { Best = (Plot->bAlongX ? 0 : 1) + (Side > 0. ? 2 : 0); High = Plot->Z; }
			Hill.Road = 90. * Best;
			Hill.Wind = 90. * Side;
			Hill.Face = FRotator::ClampAxis(Hill.Road + 180.);
			Hill.Top = FMath::RoundToDouble(High + Hill.Rise);
			return;
		}
		Hill.Face = AngleOf(Face - Hill.At);
		Hill.Road = Hill.Face + Side * (LedgeHalf + 14.);
		Hill.Wind = Side * FMath::Clamp(Landing(Hill.Radius) + FMath::RadiansToDegrees(Hill.Rise / .34 / (Hill.Radius + HillRoad * .5)), 45., 255.);
		Hill.Top = FMath::RoundToDouble((Hill.On == INDEX_NONE ? Corridor(Hill.At).Elevation : Hills[Hill.On].Top) + Hill.Rise);
	};
	// The ledges look at the road most people come along
	auto RoadSide = [&](const FVector2D& XY)
	{
		const FIntPoint Link = Links[ClosestLink(XY)];
		return FMath::ClosestPointOnSegment2D(XY, FVector2D(Hubs[Link.X]), FVector2D(Hubs[Link.Y]));
	};

	for (const FDuckPlan::FHill& Drawn : Plan.Hills)
	{
		const double Taller = Rng.FRandRange(.94f, 1.08f);
		FHill Hill;
		Hill.At = Drawn.At;
		Hill.Radius = Drawn.Radius;
		Hill.Rise = bKeep ? Drawn.Rise : Drawn.Rise * Taller;
		Hill.On = Drawn.On;
		Hill.bPad = Drawn.bPad;
		Hill.bTree = Drawn.bTree;
		Hill.bSummit = Drawn.bSummit;
		if (bKeep && Room(Hill.At) < 900.) Hill.Radius = 0.;	// a tunnel runs here
		// A walk all the way round it, on the level of its block
		if (Plots.ContainsByPredicate([&](const FPlot& Plot) { return FVector2D::Distance(Plot.At, Hill.At) < 100.; })) Hill.Radius = 1000.;
		if (Hill.Radius > 0.) Raise(Hill, Drawn.Face.IsZero() ? RoadSide(Hill.At) : Drawn.Face);
		if (Hill.bTree) TreeSite = FVector(Hill.At, Hill.Top);
		Hills.Add(Hill);
	}
	if (Lay.Range > 0.)
	{
		// Room below a bridge from hill to hill
		for (const FDuckPlan::FSpan& Span : Plan.Spans)
		{
			if (Span.A.Kind != FDuckPlan::FEnd::Hill || Span.B.Kind != FDuckPlan::FEnd::Hill) continue;
			const FHill &A = Hills[Span.A.Index], &B = Hills[Span.B.Index];
			Lay.Dips.Add({A.At, B.At, 900., EZone::Flat, FMath::Min(A.Top - A.Rise, B.Top - B.Rise) + 60.});
		}
	}

	CutRavines(S.Ravines);
	CutPasses();

	// Small pools in the open. Never between a hill and its road: they come first.
	for (int32 N = 0; N < Plan.Pools; ++N)
	{
		const double Wide = Rng.FRandRange(520.f, 1150.f);
		for (int32 Draw = 0; Draw < 50; ++Draw)
		{
			const FVector2D XY = PickLand(Rng, 3100.);
			if (Room(XY) < Wide + 700.) continue;
			Zones.Add({XY, XY + WayOf(AngleOf(XY) * 7.) * Wide, Wide, EZone::Deep});
			break;
		}
	}

	// More of them wherever the country is widest
	TArray<int32> Free;
	const int32 Extra = Plan.Extra - (Ravines.Num() > Blocks.Num() ? 1 : 0);
	for (int32 N = 0; N < Extra; ++N)
	{
		FVector2D Best = FVector2D::ZeroVector;
		double Widest = -MAX_dbl;
		for (int32 Draw = 0; Draw < 260; ++Draw)
		{
			const FVector2D XY = PickLand(Rng, 2600.);
			// Beyond a certain width more room is no better, or every hill would stand in the far corners
			const double Wide = FMath::Min(Room(XY), 4300.) - .02 * XY.Size();
			if (Wide > Widest) { Widest = Wide; Best = XY; }
		}
		Widest = Room(Best);
		const double Pick = Rng.FRand();
		const double Tall = Rng.FRand();
		if (bIslands)
		{
			// Floating islets: one bridge from the closest island, and faster ways from the next one
			if (Widest < 700.) break;
			const double Radius = FMath::RoundToDouble(FMath::Min(Widest, 750. + 550. * Pick));
			TArray<int32> Near;
			for (int32 I = 0; I < Hubs.Num(); ++I) Near.Add(I);
			Near.StableSort([&](int32 A, int32 B) { return FVector2D::Distance(FVector2D(Hubs[A]), Best) - HubRadius[A] < FVector2D::Distance(FVector2D(Hubs[B]), Best) - HubRadius[B]; });
			const int32 Isle = Plan.Isles.Add({FVector2D(FMath::RoundToDouble(Best.X), FMath::RoundToDouble(Best.Y)), Radius, (Hubs[Near[0]].Z + 520. * Tall - 130. - S.Low) / S.Relief});
			for (int32 Turn = 0; Turn < 4; ++Turn)
			{
				Plan.Span(EDeck::Arch, {FDuckPlan::FEnd::Hub, Near[Turn]}, {FDuckPlan::FEnd::Isle, Isle}, 230., 200.);
				Plan.Spans.Last().bSpare = Turn > 0;
			}
			Plan.Span(EDeck::Stone, {FDuckPlan::FEnd::Hub, Near[1]}, {FDuckPlan::FEnd::Isle, Isle}, 240.);
			if (N % 2) Plan.Throw({FDuckPlan::FEnd::Hub, Near[2]}, {FDuckPlan::FEnd::Isle, Isle});
			continue;
		}
		if (Widest < 1950.) break;
		FHill Hill;
		Hill.At = FVector2D(FMath::RoundToDouble(Best.X), FMath::RoundToDouble(Best.Y));
		const int32 Most = FMath::Clamp(FMath::FloorToInt32((Widest - 950.) / LedgeDepth), 2, 5);
		const int32 Ledges = FMath::Max(2, Most - (Tall < .35 ? 1 : 0));
		Hill.Rise = Ledges * LedgeRise + 60. * Pick;
		Hill.Radius = FMath::Clamp(Widest - FMath::Max(HillRoad + Hill.Rise / 4.6, (Ledges - 1) * LedgeDepth) - 150., 800., 1250. + 650. * Pick);
		Raise(Hill, RoadSide(Hill.At));
		Free.Add(Hills.Add(Hill));
	}
	if (bIslands && Lay.Range > 0.)
	{
		// Where a bridge leaves an island its ground stays as it is
		for (const FDuckPlan::FSpan& Span : Plan.Spans)
		{
			auto Middle = [&](const FDuckPlan::FEnd& End) { return End.Kind == FDuckPlan::FEnd::Hub ? FVector2D(Hubs[End.Index]) : Plan.Isles[End.Index].At; };
			for (const bool bFar : {false, true})
			{
				const FDuckPlan::FEnd &From = bFar ? Span.B : Span.A, &To = bFar ? Span.A : Span.B;
				if (From.Kind == FDuckPlan::FEnd::Hub) Lay.Gaps.Emplace(From.Index, AngleOf(Middle(To) - Middle(From)));
			}
		}
	}
	for (int32 N = 0; N < Plan.Pads && !Free.IsEmpty(); ++N)
	{
		const int32 Pick = Rng.RandRange(0, Free.Num() - 1);
		Hills[Free[Pick]].bPad = true;
		Free.RemoveAt(Pick);
	}
}

double FDuckRegion::FreeGround(const FVector2D& XY) const
{
	using namespace DuckRegionGen;
	if (Rock)
	{
		double Room = FMath::Min(Sample(Margin, XY) - 100., Sample(Road, XY) - 700.);
		for (int32 I = 0; I < Hubs.Num(); ++I) Room = FMath::Min(Room, FVector2D::Distance(XY, FVector2D(Hubs[I])) - 1300.);
		return Room;
	}
	const bool bIslands = Style(Chapter).Rim <= 0.;
	double Free = Inland(XY) - (Chapter == 5 ? 1200. : bIslands ? 2100. : 800.);
	for (int32 I = 0; I < Hubs.Num(); ++I) Free = FMath::Min(Free, FVector2D::Distance(XY, FVector2D(Hubs[I])) - (bIslands ? HubRadius[I] + 350. : HubLevel));
	for (int32 I = 0; I < Links.Num(); ++I)
	{
		Free = FMath::Min(Free, SegmentDistance(XY, FVector2D(Hubs[Links[I].X]), FVector2D(Hubs[Links[I].Y])) - (bIslands ? LinkWidth[I] + 500. : 650.));
	}
	for (const FZone& Zone : Zones) if (Zone.Kind != EZone::Flat) Free = FMath::Min(Free, Zone.Distance(XY) - 350.);
	for (const FHill& Hill : Hills) Free = FMath::Min(Free, FVector2D::Distance(XY, Hill.At) - FDuckPlan::Extent(Hill.Radius, Hill.Rise));
	for (const FBlock& Block : Blocks)
	{
		double Along;
		Free = FMath::Min(Free, Block.Distance(XY, Along) - FBlock::Skirt);
	}
	if (Drawing) for (const FDuckPlan::FIsle& Isle : Drawing->Isles) Free = FMath::Min(Free, FVector2D::Distance(XY, Isle.At) - (bIslands ? Isle.Radius + 1500. : 900.));
	for (const FCave& Cave : Caves)
	{
		FVector2D Way;
		const FVector2D A = AlongLink(Cave.Link, Cave.From, Way), B = AlongLink(Cave.Link, Cave.To, Way);
		Free = FMath::Min(Free, SegmentDistance(XY, A, B) - (Cave.bArch ? 1700. : 2900.));
	}
	for (const FRavine& Ravine : Ravines)
	{
		double Along, Side;
		const double Away = Ravine.Distance(XY, Along, Side);
		Free = FMath::Min(Free, Away - Ravine.Half * 1.35 - 1100.);
	}
	for (const FDeck& Bridge : Carried) Free = FMath::Min(Free, SegmentDistance(XY, FVector2D(Bridge.A), FVector2D(Bridge.B)) - Bridge.Half - 900.);
	return Free;
}

double FDuckRegion::HillRadius(const FHill& Hill, double Angle) const
{
	using namespace DuckRegionGen;
	if (Chapter == 5) return Hill.Radius;
	const FVector2D Way = WayOf(Angle), Own = Hill.At / 977.;
	const double Lobe = FMath::Clamp(1.5 * Noise(Way * .8 + Own) + .7 * Noise(Way * 1.9 - Own), Hill.bSummit ? 0. : -.75, .8);
	// The front keeps its line, so that the way up is where it is looked for
	const double Calm = 1. - .6 * Smooth(LedgeHalf + 34., LedgeHalf, FMath::Abs(FMath::FindDeltaAngleDegrees(Angle, Hill.Face)));
	return Hill.Radius * (1. + .17 * Lobe * Calm);
}

FDuckRegion::EHillPart FDuckRegion::OnHill(const FHill& Hill, const FVector2D& XY, double Floor, double& OutZ) const
{
	using namespace DuckRegionGen;
	const bool bKeep = Chapter == 5;
	OutZ = Floor;
	if (Hill.Radius <= 0.) return EHillPart::None;
	const FVector2D Local = XY - Hill.At;
	const double Far = bKeep ? Local.GetAbsMax() : Local.Size();
	if (Far > Hill.Radius * 1.2 + 3600.) return EHillPart::None;
	const double Angle = bKeep ? 0. : AngleOf(Local);
	double R = Far - HillRadius(Hill, Angle);
	if (!bKeep) R += 130. * Noise(XY / 900. + Shift[1]) + 50. * Noise(XY / 350. + Shift[2]);
	if (R <= 0.) { OutZ = Hill.Top; return EHillPart::Top; }

	const double Side = FMath::Sign(Hill.Wind);
	EHillPart Part = EHillPart::Cliff;
	double Best;
	if (bKeep)
	{
		Best = Hill.Top - R * 40.;
		// A stair along one wall, stacked blocks against the opposite one
		const FVector2D Wall = Local.GetRotated(-Hill.Road);
		if (Wall.X > 0. && FMath::Abs(Wall.Y) < Hill.Radius && Wall.X < Hill.Radius + 800.)
		{
			const double Down = FMath::Clamp((Hill.Radius - 420. - Wall.Y * Side) / (2. * Hill.Radius - 420.), 0., 1.);
			OutZ = FMath::Lerp(Hill.Top, Floor, Down);
			return EHillPart::Road;
		}
		if (Wall.X < 0. && FMath::Abs(Wall.Y) < 620.)
		{
			const double Step = Hill.Top - LedgeRise * (FMath::FloorToDouble(R / 600.) + 1.);
			if (Step > Best) { Best = Step; Part = EHillPart::Ledge; }
		}
	}
	else
	{
		const FVector2D Way = WayOf(Angle), Own = Hill.At / 1311.;
		const double Turn = FRotator::ClampAxis((Angle - Hill.Road) * Side), Span = FMath::Abs(Hill.Wind);
		// Beds of rock, steeper here and more broken there
		const double Steep = 3.9 + 1.6 * Noise(Way * 2.3 - Own);
		const double Drop = Strata(R * Steep, 340., .45);
		Best = Hill.Top - Drop;
		if (Turn <= Span)
		{
			const double Level = Landing(Hill.Radius);
			double Down = FMath::Clamp((Turn - Level) / (Span - Level), 0., 1.);
			Down = FMath::Lerp(Down, Smooth(0., 1., Down), .35);
			const double Slope = FMath::Lerp(Hill.Top, Floor, Down);
			if (R <= HillRoad) { OutZ = Slope; return EHillPart::Road; }
			Best = FMath::Max(Best, Slope - (R - HillRoad) * 3.6);
		}
		else
		{
			// Broken shelves down the front, one to the left and one to the right. Each is within reach of two jumps from
			// the one below, and all of them meet on a strip in the middle.
			const double Off = FMath::FindDeltaAngleDegrees(Hill.Face, Angle);
			const double Aside = FMath::DegreesToRadians(Off) * (Hill.Radius + .6 * R);
			const double Fall = R + 90. * Noise(XY / 520. + Own);
			const double Hand = Noise(Own * 3.1) < 0. ? -1. : 1.;
			double Step = -MAX_dbl;
			for (int32 K = 1; K <= 8 && FMath::Abs(Off) < LedgeHalf; ++K)
			{
				const double Pick = Noise(FVector2D(K * 3.7, 1.3) + Own), Other = Noise(FVector2D(K * 1.9, 4.1) - Own);
				const double Wide = 720. + 620. * Pick + 45. * K;
				const double Middle = Hand * (K % 2 ? 1. : -1.) * (.42 + .3 * Other) * Wide;
				const double Across = FMath::Min(1., FMath::Abs(Aside - Middle) / Wide);
				// Rounded at both ends, and none as deep as the next
				const double Outer = (LedgeDepth * K + 130. * Other) * FMath::Sqrt(1. - FMath::Pow(Across, 5.));
				if (Fall < Outer) { Step = Hill.Top - LedgeRise * K; break; }
			}
			if (Step > Best) { Best = Step; Part = EHillPart::Ledge; }
			// A shoulder where the cliff would stand bare
			const double Bare = Smooth(LedgeHalf + 16., LedgeHalf + 40., FMath::Abs(Off)) * Smooth(Span + 14., Span + 38., Turn) * Smooth(360., 336., Turn);
			const double Shoulder = 1100. * Bare * FMath::Clamp(Noise(Way * 1.3 + Own * 1.7) + .35, 0., 1.);
			if (Shoulder > 260. && Hill.Top - Floor > 640.) Best = FMath::Max(Best, Hill.Top - .46 * (Hill.Top - Floor) - FMath::Max(0., R - Shoulder) * 3.2);
			// What fell from the wall lies at its foot
			if (Best <= Floor)
			{
				const double Foot = (Hill.Top - Floor) / Steep;
				const double Clear = Smooth(Span, Span + 26., Turn) * Smooth(360., 340., Turn);
				OutZ = Floor + 130. * Clear * Smooth(Foot + 800., Foot, R);
			}
		}
	}
	if (Best <= Floor) return EHillPart::None;
	OutZ = Best;
	return Part;
}

FDuckRegion::EHillPart FDuckRegion::HillPart(const FVector2D& XY, int32* OutHill) const
{
	for (int32 I = Hills.Num() - 1; I >= 0; --I)
	{
		double Z;
		const EHillPart Part = OnHill(Hills[I], XY, Hills[I].On == INDEX_NONE ? Hills[I].Top - Hills[I].Rise : Hills[Hills[I].On].Top, Z);
		if (Part == EHillPart::None) continue;
		if (OutHill) *OutHill = I;
		return Part;
	}
	// The top of a block is like any other country
	for (const FBlock& Block : Blocks)
	{
		double Along;
		const double Away = Block.Distance(XY, Along);
		if (Away < -100. || Away > FBlock::Wide + 440.) continue;
		if (Along > -200. && Along < Block.Length() + 100.) return EHillPart::Road;
		if (Away < 250.) return EHillPart::Cliff;
	}
	return EHillPart::None;
}

double FDuckRegion::BayBias(const FVector2D& XY) const
{
	// The land reaches the edge of the grid all round, so whatever is not land close to the middle lies in a bay of it
	if (Coast.IsEmpty()) return 0.;
	double Bias = 1.7 * Core * DuckRegionGen::Smooth(21500. * Breadth, 15500. * Breadth, XY.GetAbsMax());
	for (const FZone& Gate : Gates) Bias = FMath::Min(Bias, FMath::Lerp(Bias, -5., DuckRegionGen::Smooth(2200., 600., Gate.Distance(XY))));
	return Bias;
}

double FDuckRegion::Openness(const FVector2D& XY, double& OutSide, double& OutFlat, double& OutLevel) const
{
	using namespace DuckRegionGen;
	const FStyle& S = Style(Chapter);
	const bool bKeep = Chapter == 5;
	OutFlat = -1.e5;
	OutLevel = 0.;
	double Open = -1.e5;
	OutSide = -1.;
	if (S.Rim > 0.)
	{
		Open = Inland(XY) - (bKeep ? 0. : 1500. * Noise(XY / 5200. + Shift[1]));
		OutSide = 1.15 * Noise(XY / 7600. + Shift[0]) + .45 * Noise(XY / 3300. + Shift[1]) + S.Bias + BayBias(XY);
	}
	const FVector2D Bent = bKeep ? XY : XY + FVector2D(Noise(XY / 2300. + Shift[4]), Noise(XY / 2300. + Shift[3])) * 800.;
	for (const FZone& Zone : Zones)
	{
		const double Away = Zone.Distance(Bent);
		if (Zone.Kind == EZone::Flat)
		{
			if (-Away > OutFlat) { OutFlat = -Away; OutLevel = Zone.Level; }
		}
		else if (Away < Open)
		{
			Open = Away;
			OutSide = Zone.Kind == EZone::Rock ? 1. : -1.;
		}
	}
	// A tunnel brings its own hill, and an arch the rocks it rests on
	for (const FCave& Cave : Caves)
	{
		FVector2D Way;
		const double Inset = Cave.bArch ? 300. : FMath::Min(1300., (Cave.To - Cave.From) * .5);
		const FVector2D A = AlongLink(Cave.Link, Cave.From + Inset, Way), B = AlongLink(Cave.Link, Cave.To - Inset, Way);
		const double Away = SegmentDistance(Bent, A, B) - (Cave.bArch ? 1650. : bKeep ? 2100. : 2700.);
		if (Away < Open) { Open = Away; OutSide = 1.; }
	}
	return Open;
}

FDuckRegion::FCorridor FDuckRegion::Corridor(const FVector2D& XY, bool bSoft) const
{
	using namespace DuckRegionGen;
	const FStyle& S = Style(Chapter);
	const bool bKeep = Chapter == 5;
	FCorridor Out{-1.e8, 1.e8, 1.e8, 0., 1.e8, 0., 0};
	const FVector2D Bend = bKeep ? FVector2D::ZeroVector
		: FVector2D(Noise(XY / 1650. + Shift[0]), Noise(XY / 1650. + Shift[1]));
	const FVector2D Warped = XY + Bend * 520.;
	const FVector2D Trail = XY + Bend * 330.;

	for (int32 I = 0; I < Hubs.Num(); ++I)
	{
		const FVector2D Delta = XY - FVector2D(Hubs[I]);
		const double D = bKeep ? Delta.GetAbsMax() : Delta.Size();
		if (D < Out.HubDistance) { Out.HubDistance = D; Out.Hub = I; }
		const double Rough = bKeep ? D : FVector2D::Distance(Warped, FVector2D(Hubs[I])) + 520. * Noise(XY / 2300. + Shift[2]);
		Out.Margin = FMath::Max(Out.Margin, HubRadius[I] - Rough);
	}

	TArray<FVector2D, TInlineAllocator<32>> Roads;	// squared distance and height of every road
	double Nearest = MAX_dbl;
	for (int32 I = 0; I < Links.Num(); ++I)
	{
		const FVector& A = Hubs[Links[I].X];
		const FVector& B = Hubs[Links[I].Y];
		const FVector2D Way = FVector2D(B - A).GetSafeNormal();
		const double Length = FVector::Dist2D(A, B);
		const FVector2D From = XY - FVector2D(A);
		const double Run = FMath::Clamp(From | Way, 0., Length);
		const double D = (From - Way * Run).Size();
		Out.Road = FMath::Min(Out.Road, D);

		const FVector2D FromTrail = Trail - FVector2D(A);
		Out.Trail = FMath::Min(Out.Trail, (FromTrail - Way * FMath::Clamp(FromTrail | Way, 0., Length)).Size());

		// Under a roof the walls stand close and straight
		double Narrow = 0., Half = 0.;
		for (const FCave& Cave : Caves)
		{
			if (Cave.Link != I) continue;
			const double Near = Smooth(-750., -80., FMath::Min(Run - Cave.From, Cave.To - Run));
			if (Near > Narrow) { Narrow = Near; Half = Cave.HalfWidth; }
			const double Flank = Cave.bArch ? 1700. : 2700.;
			Out.Force = FMath::Max(Out.Force, Smooth(-1100., -350., FMath::Min(Run - Cave.From, Cave.To - Run)) * Smooth(Flank + 700., Flank, D));
		}
		double Side = D;
		double Width = LinkWidth[I];
		if (!bKeep)
		{
			const FVector2D FromWarp = Warped - FVector2D(A);
			Side = (FromWarp - Way * FMath::Clamp(FromWarp | Way, 0., Length)).Size();
			Width *= 1. + .55 * Noise(FVector2D(Run / 1500., I * 7.31) + Shift[3]);
		}
		Side = FMath::Lerp(Side, D, Narrow);
		Width = FMath::Lerp(Width, Half, Narrow);
		// However the walls wander, the road itself stays wide enough for a big enemy
		Out.Margin = FMath::Max3(Out.Margin, Width - Side, 520. - D);

		double Climb = FMath::Clamp((Run - HubPad) / (Length - 2. * HubPad), 0., 1.);
		Climb = FMath::Lerp(Climb, Climb * Climb * (3. - 2. * Climb), .35);
		// Half way between two roads the seam winds, or it would run as straight as they do
		const double Off = bKeep ? D : FMath::Max(1., D + Smooth(900., 3200., D) * 900. * Noise(XY / 2600. + FVector2D(I * 5.7, I * 3.1) + Shift[2]));
		Roads.Emplace(Off * Off + 90. * 90., FMath::Lerp(A.Z, B.Z, Climb));
		Nearest = FMath::Min(Nearest, Roads.Last().X);
	}
	// The land between two roads takes its height from both. The sharper, the more of a cliff lies between them.
	double Sum = 0., Weight = 0.;
	const double Sharp = bKeep || bWild ? 2. : S.Sharp;
	for (const FVector2D& Way : Roads)
	{
		const double W = FMath::Pow(Nearest / Way.X, Sharp);
		Sum += W * Way.Y;
		Weight += W;
	}
	Out.Elevation = Sum / Weight;
	// Streets of the fortress are stairs between level terraces
	if (bKeep) Out.Elevation = OnPlot(XY, FMath::Lerp(Hubs[Out.Hub].Z, Out.Elevation, Smooth(880., 720., Out.Road)));
	if (Lay.Range > 0.)
	{
		double Beside = MAX_dbl;
		for (const FRavine& Ravine : Ravines)
		{
			double Along, Side;
			if (!bSoft && !Ravine.bPass) Beside = FMath::Min(Beside, Ravine.Distance(XY, Along, Side) - Ravine.Half);
		}
		const double Calm = bSoft ? 1. : Smooth(2900., 1600., Beside);
		const double Steps = Calm < 1. ? OnLay(XY, Out, false) : 0.;
		Out.Elevation = Calm > 0. ? FMath::Lerp(Steps, OnLay(XY, Out, true), Calm) : Steps;
	}
	// Every clearing has a level middle, whatever it is used for
	const double Level = Smooth(HubLevel, 1250., Out.HubDistance);
	Out.Elevation = FMath::Lerp(Out.Elevation, Hubs[Out.Hub].Z, Level);
	return Out;
}

double FDuckRegion::GroundHeight(const FVector2D& XY, float& OutMargin, float& OutLane, float& OutRoad) const
{
	using namespace DuckRegionGen;
	const FStyle& S = Style(Chapter);
	const bool bKeep = Chapter == 5;
	const FCorridor C = Corridor(XY);
	double Side, Flat, Level;
	// Roads and clearings are open wherever they lead, and so is all the country between ridges, drops and the rim
	double Rim = FMath::Max(C.Margin, Openness(XY, Side, Flat, Level));
	if (!bKeep) Rim += (1. - C.Force) * (120. * Noise(XY / 520. + Shift[4]) + 60. * Noise(XY / 230. + Shift[5]));
	OutMargin = Rim;
	OutRoad = C.Road;
	OutLane = (bKeep ? 430. : 400. + 110. * Noise(XY / 1900. + Shift[2]) + 75. * Noise(XY / 310. + Shift[1])) - (bKeep ? C.Road : C.Trail);
	if (Flat > -1.e4) OutLane = FMath::Max(OutLane, float(Flat + 260. * Noise(XY / 700. + Shift[3])));

	double Z = C.Elevation;
	const double Ice = Smooth(-300., 900., Flat);
	Z = FMath::Lerp(Z, Level, Smooth(-200., 1700., Flat));
	// Off the roads and clearings every place has a ground of its own
	const double Free = Smooth(560., 1500., C.Road) * Smooth(1350., 2500., C.HubDistance) * (1. - C.Force) * (1. - Ice);
	if (Free > 0. && Rim > -900. && S.Roll > 0.)
	{
		// It calms down towards a ravine, whose ends have to come out level
		double Beside, Deep;
		RavineAt(XY, Beside, Deep);
		const double Calm = Smooth(200., 1500., Beside);
		if (Calm > 0.) Z += Free * Calm * Relief(XY, C.Elevation);
	}
	if (Blocks.Num()) Z = OnBlocks(XY, Z, FMath::Min(C.Road, C.HubDistance - 700.));
	Z = Carve(XY, Z);
	if (Ramps.Num()) Z = FMath::Lerp(Z, Ramped(XY, Z), Smooth(420., 800., C.Road) * Smooth(1050., 1500., C.HubDistance));

	const double T = -Rim;
	if (T > 0.)
	{
		double Up, Down;
		if (bKeep)
		{
			constexpr double Block = 2000.;	// whole grid cells keep the masonry square
			const FIntPoint B(FMath::FloorToInt32(XY.X / Block), FMath::FloorToInt32(XY.Y / Block));
			const FVector2D Centre = FVector2D(B.X + .5, B.Y + .5) * Block;
			if (Side != 1. && Side != -1.) Side = Noise(Centre / 7800. + Shift[0]) * 1.2 + .5 * Noise(Centre / 3100. + Shift[1]) + S.Bias + BayBias(Centre);
			const FCorridor Middle = Corridor(Centre);
			const double Floor = Middle.Elevation;
			const double Tier = FMath::FloorToDouble(3. * Hash01(B.X, B.Y, Seed + 3)) / 2.;
			const double Wall = Z + 1150.;
			Up = FMath::Lerp(Z, FMath::Lerp(Wall, FMath::Max(Wall, Floor + 1300. + S.Peak * Tier * Smooth(700., 5200., -Middle.Margin)), Smooth(560., 700., T)), Smooth(0., 180., T));
			Down = FMath::Lerp(Z, S.Sea - 900., Smooth(0., 380., T));
			// Keep the silhouette of the battlements above the new escape ramps.
			const int32 Merlon = FMath::FloorToInt32(XY.X / 400.) + FMath::FloorToInt32(XY.Y / 400.);
			if (T > 190. && T < 700. && (Merlon & 1)) Up += 580. * (1. - C.Force);
		}
		else
		{
			const double Ridge = Ridges(XY / 6200. + Shift[4]);
			const double Face = 1050. + 420. * Noise(XY / 2500. + Shift[3]);
			const double Lift = FMath::Lerp(Face, 1650., C.Force) * Smooth(0., 440., T)
				+ FMath::Pow(FMath::Clamp((T - 280.) / 3400., 0., 1.), 1.15) * (650. + S.Peak * 1.35 * Ridge)
				+ Smooth(3000., 8000., T) * 900.;
			Up = Z + Strata(Lift, S.Bed + 140. * Noise(XY / 3900. + Shift[5]), S.BedAmount * Smooth(150., 900., T));

			const double Drop = (850. + 450. * Noise(XY / 2100. + Shift[2])) * Smooth(0., 380., T)
				+ FMath::Max(0., T - 260.) * S.Fall * (1. + .65 * Noise(XY / 1500. + Shift[4]));
			Down = Z - Strata(Drop, 540., .5 * Smooth(200., 700., T));
			Down = FMath::Max(Down, S.Sea - 900.);
			if (S.Spires > 0. && T > 700.)
			{
				// Lone pillars of rock standing out of the deep
				constexpr double Cell = 3600.;
				const FIntPoint At(FMath::FloorToInt32(XY.X / Cell), FMath::FloorToInt32(XY.Y / Cell));
				for (int32 DY = -1; DY <= 1; ++DY)
				{
					for (int32 DX = -1; DX <= 1; ++DX)
					{
						const int32 CX = At.X + DX, CY = At.Y + DY;
						if (Hash01(CX, CY, Seed + 11) > .5 * S.Spires) continue;
						const FVector2D Foot = FVector2D(CX + .2 + .6 * Hash01(CX, CY, Seed + 12), CY + .2 + .6 * Hash01(CX, CY, Seed + 13)) * Cell;
						const double Wide = 380. + 420. * Hash01(CX, CY, Seed + 14);
						const double R = FVector2D::Distance(XY, Foot) + 190. * Noise(XY / 420. + Shift[1]);
						// They end below the islands and leave the air to those who fly
						const double Top = FMath::Min(C.Elevation, 1500.) - 2300. + 1500. * Hash01(CX, CY, Seed + 15) - 260. * FMath::Max(0., R / Wide);
						const double Stone = Top - FMath::Pow(FMath::Max(0., R - Wide * .55) / 260., 1.6) * 900.;
						Down = FMath::Max(Down, FMath::Lerp(Down, Stone, Smooth(700., 1500., T)));
					}
				}
			}
		}
		Side = FMath::Lerp(Side, 1., Smooth(0., .8, C.Force));
		Z = FMath::Lerp(Down, Up, Smooth(-.055, .055, Side));
	}

	// Hills last: they may stand against a ridge or out of the deep, but never on a road
	const double Ground = Z;
	for (const FHill& Hill : Hills)
	{
		double Raised;
		const EHillPart Part = OnHill(Hill, XY, Hill.On == INDEX_NONE ? Ground : Z, Raised);
		if (Part == EHillPart::None) { Z = FMath::Max(Z, Raised); continue; }
		const bool bBuilt = Part == EHillPart::Top || Part == EHillPart::Road;
		Z = bBuilt ? Raised : FMath::Max(Z, Raised);
		OutMargin = FMath::Max(OutMargin, bBuilt ? 400.f : 100.f);
	}
	if (Z != Ground) Z = FMath::Lerp(Ground, Z, Smooth(560., 830., C.Road) * Smooth(1250., 1500., C.HubDistance));

	// Very high ground levels off, and the world ends in the water
	const double Ceiling = bWild ? 12500. : 7600.;
	if (Z > Ceiling) Z = Ceiling + 1500. * (1. - FMath::Exp(-(Z - Ceiling) / 1500.));
	Z = FMath::Lerp(Z, FMath::Min(Z, S.Sea - 1000.), bKeep ? Smooth(2100., 3800., -Inland(XY)) : Smooth(1700., 3400., -Inland(XY) + 500. * Noise(XY / 2600. + Shift[0])));
	return Z;
}

void FDuckRegion::Shape()
{
	ParallelFor(Grid, [this](int32 Y)
	{
		for (int32 X = 0; X < Grid; ++X)
		{
			const int32 I = Y * Grid + X;
			// Rounding hides the last bits that compilers disagree about
			Height[I] = float(FMath::RoundToDouble(GroundHeight(PointXY(X, Y), Margin[I], Lane[I], Road[I]) * 2.) * .5);
		}
	});
}

void FDuckRegion::Build(int32 InChapter, int32 InSeed, bool bInWild, int32 Draw)
{
	BuildLayout(InChapter, InSeed, bInWild, Draw);
	constexpr int32 Count = Grid * Grid;
	Height.SetNumUninitialized(Count);
	Margin.SetNumUninitialized(Count);
	Lane.SetNumUninitialized(Count);
	Road.SetNumUninitialized(Count);
	Normal.SetNumUninitialized(Count);
	// An invented land has levels to be opened first
	for (int32 Pass = Lay.Range > 0. ? -6 : 0; Pass < 6; ++Pass)
	{
		Shape();
		FindReachable();
		if (Pass < 0 && CutRamps()) continue;
		Pass = FMath::Max(Pass, 0);
		// A hill whose road ends at a wall or a drop gets its road somewhere else
		bool bAgain = false;
		for (FHill& Hill : Hills)
		{
			if (Hill.Radius <= 0. || Pass >= 4 || IsReachable(Hill.At)) continue;
			if (Hill.On != INDEX_NONE && !IsReachable(Hills[Hill.On].At + FVector2D(Hills[Hill.On].Radius - 300., 0.))) continue;
			if (Chapter == 5) Hill.Road = FRotator::ClampAxis(Hill.Road + (Plots.ContainsByPredicate([&](const FPlot& Plot) { return FVector2D::Distance(Plot.At, Hill.At) < 100.; }) ? 180. : 90.));
			else if (Pass % 2) { Hill.Face += 75.; Hill.Road += 75.; }
			else
			{
				Hill.Road = 2. * Hill.Face - Hill.Road;
				Hill.Wind = -Hill.Wind;
			}
			bAgain = true;
		}
		// Something unforeseen stands in a ravine: better none than one that is closed
		for (int32 I = Ravines.Num() - 1; I >= 0; --I)
		{
			if (Pass == 5 || !Ravines.IsValidIndex(I) || IsPassable(Ravines[I])) continue;
			DropRavine(I);
			bAgain = true;
		}
		if (!bAgain) break;
	}
	for (int32 Pass = 0; Pass < 2 && CutRamps(); ++Pass)
	{
		Shape();
		FindReachable();
	}
	FillBasins();
	SetNormals();
	FindReachable();
	// Filling a basin beside a ravine may close it, which is rare
	const int32 Before = Ravines.Num();
	for (int32 I = Before - 1; I >= 0; --I) if (Ravines.IsValidIndex(I) && !IsPassable(Ravines[I])) DropRavine(I);
	if (Ravines.Num() != Before)
	{
		Shape();
		FindReachable();
		FillBasins();
		SetNormals();
		FindReachable();
	}
	FindExits();
	DropPlaces();
	PlaceDecks(*Drawing);
	PlacePads(*Drawing);
	DropLoose();
	PlacePerches();
	Drawing.Reset();
	Draws = Draw;
	// An invented map that came out poor is thrown away
	const bool bLayered = Chapter == 3 || Chapter == 5 || Decks.ContainsByPredicate([](const FDeck& Deck) { return Deck.Kind == EDeck::Land; });
	if (bWild && Draw < 9 && (!IsSound() || (Draw < 3 && !bLayered))) Build(InChapter, InSeed, bInWild, Draw + 1);
}

bool FDuckRegion::IsSound() const
{
	// The land has to climb. A few short roads around a lake may leave it flat, once in hundreds of maps.
	double Lowest = MAX_dbl, Highest = -MAX_dbl;
	for (const FVector& Hub : Hubs)
	{
		Lowest = FMath::Min(Lowest, Hub.Z);
		Highest = FMath::Max(Highest, Hub.Z);
	}
	if (Highest - Lowest < 2800.) return false;
	if (Perches.Num() < 6 || Pads.Num() < 2 || Caves.IsEmpty()) return false;
	// A cave whose rock would have hung into another road was cut short or left out
	int32 Hollow = Blocks.Num();
	for (const auto& Cave : Caves) Hollow += !Cave.bArch;
	if (bWild && Hollow < 2) return false;
	for (const FVector& Hub : Hubs)
	{
		if (!IsReachable(FVector2D(Hub))) return false;
		for (int32 I = 0; I < 8; ++I)
		{
			float Z = 0.f;
			FVector Up;
			if (!SampleGround(FVector2D(Hub) + DuckRegionGen::WayOf(I * 45.) * 950., Z, Up) || FMath::Abs(Z - Hub.Z) > 60. || Up.Z < .95) return false;
		}
	}
	for (int32 I = 0; I < Links.Num(); ++I)
	{
		const double Length = FVector::Dist2D(Hubs[Links[I].X], Hubs[Links[I].Y]);
		FVector2D Way;
		float Last = Hubs[Links[I].X].Z;
		for (double Along = 0.; Along < Length; Along += 100.)
		{
			const FVector2D XY = AlongLink(I, Along, Way);
			float Z = 0.f;
			FVector Up;
			// Too steep a road stops the small ones
			if (!IsReachable(XY) || !SampleGround(XY, Z, Up) || Up.Z < .78 || FMath::Abs(Z - Last) > 74.) return false;
			Last = Z;
		}
	}
	// Enough of the land is for walking
	int32 Cells = 0, Open = 0;
	for (int32 I = 0; I < Grid * Grid; ++I)
	{
		const FVector2D XY = PointXY(I % Grid, I / Grid);
		if (Inland(XY) < -400.) continue;
		++Cells;
		Open += IsReachable(XY);
	}
	static constexpr double Least[] = {.5, .45, .14, .45, .4};
	if (Open < Cells * Least[FMath::Clamp(Chapter, 1, 5) - 1]) return false;
	// Islands and bridges that nobody can walk to
	return (Chapter != 3 && Chapter != 4) || !Decks.ContainsByPredicate([](const FDeck& Deck) { return Deck.Kind != EDeck::Stone && !Deck.bOnFoot; });
}

void FDuckRegion::StandPillar(const FDeck& Isle)
{
	const FVector2D At(Isle.A);
	const double Wide = Isle.Foot * 1.5;
	const FIntPoint First = CellOf(At - FVector2D(Wide)), Last = CellOf(At + FVector2D(Wide));
	for (int32 Y = First.Y; Y <= Last.Y; ++Y)
	{
		for (int32 X = First.X; X <= Last.X; ++X) if (InGrid(FIntPoint(X, Y)) && FVector2D::Distance(PointXY(X, Y), At) < Wide) Reach[Y * Grid + X] = false;
	}
}

bool FDuckRegion::IsUseful(const FDeck& Deck) const
{
	return Deck.bOnFoot || Pads.ContainsByPredicate([&](const FDuckJumpPad& Pad)
	{
		// On the same roof as one of its ends
		for (const FVector& End : {Deck.A, Deck.B}) if (FVector2D::Distance(FVector2D(Pad.To), FVector2D(End)) < 2200. && FMath::Abs(Pad.To.Z - End.Z) < 150.) return true;
		return false;
	});
}

void FDuckRegion::DropLoose()
{
	if (!bWild) return;
	if (Chapter != 3 && Chapter != 4)
	{
		// From one roof or hilltop to the next, and no way up to either
		Decks.RemoveAll([this](const FDeck& Deck) { return Deck.Kind != EDeck::Stone && !IsUseful(Deck); });
		return;
	}
	int32 Kept = 0, Loose = 0;
	for (const FDeck& Deck : Decks) if (Deck.Kind == EDeck::Isle) ++(Deck.bOnFoot ? Kept : Loose);
	// If there are more of them something is wrong with the land
	if (!Loose || Kept < 3 || Loose > Kept) return;
	Decks.RemoveAll([this](const FDeck& Deck) { return Deck.Kind == EDeck::Stone && Deck.To != INDEX_NONE && !Decks[Deck.To].bOnFoot; });	// the islands come first, so those stay where they are
	Decks.RemoveAll([](const FDeck& Deck) { return Deck.Kind != EDeck::Stone && !Deck.bOnFoot; });
	FindReachable();
	for (const FDeck& Deck : Decks) if (Deck.Foot > 0.) StandPillar(Deck);
}

void FDuckRegion::PlaceDecks(const FDuckPlan& Plan)
{
	using namespace DuckRegionGen;
	const FStyle& S = Style(Chapter);
	Decks.Reset();
	TArray<int32> IsleDecks;
	auto Ground = [this](const FVector2D& XY) { return double(Sample(Height, XY)); };
	for (int32 Index = 0; Index < Plan.Isles.Num(); ++Index)
	{
		FDuckPlan::FIsle Isle = Plan.Isles[Index];
		double Z = S.Low + S.Relief * Isle.Level;
		if (const FDuckPlan::FSpan* Tie = Chapter == 4 ? Plan.Spans.FindByPredicate([&](const FDuckPlan::FSpan& Span) { return Span.A.Kind == FDuckPlan::FEnd::Hub && Span.B.Kind == FDuckPlan::FEnd::Isle && Span.B.Index == Index; }) : nullptr)
		{
			// The chain comes from a shelf: hang about as high as that, and clear of its slope
			const FVector Shelf = Hubs[Tie->A.Index];
			const FVector2D Way = (Isle.At - FVector2D(Shelf)).GetSafeNormal();
			Z = FMath::Clamp(Z, Shelf.Z - 150., Shelf.Z + 250.);
			double Least = MAX_dbl;
			FVector2D Best = Isle.At;
			for (double Slide = 0.; Slide <= 3000. && Least > Z - 420.; Slide += 200.)
			{
				const FVector2D At = Isle.At + Way * Slide;
				if (bWild && Slide > 0. && Sample(Road, At) < Isle.Radius + 600.) break;	// not over a road
				if (Plan.Isles.ContainsByPredicate([&](const FDuckPlan::FIsle& Other) { return &Other != &Plan.Isles[Index] && FVector2D::Distance(Other.At, At) < Other.Radius + Isle.Radius + 900.; })) break;
				double High = -MAX_dbl;
				for (const double R : {0., .5, 1., 1.4}) for (int32 I = 0; I < 8; ++I) High = FMath::Max(High, Ground(At + WayOf(I * 45.) * R * Isle.Radius));
				if (High < Least) { Least = High; Best = At; }
			}
			Isle.At = FVector2D(FMath::RoundToDouble(Best.X), FMath::RoundToDouble(Best.Y));
		}
		else if (const FDuckPlan::FSpan* Last = bWild && Chapter == 4 ? Plan.Spans.FindByPredicate([&](const FDuckPlan::FSpan& Span) { return Span.A.Kind == FDuckPlan::FEnd::Isle && Span.B.Kind == FDuckPlan::FEnd::Isle && Span.B.Index == Index && Span.A.Index < Index; }) : nullptr)
		{
			// The rest of the row goes on from there, a little higher or lower
			Z = Decks[IsleDecks[Last->A.Index]].A.Z + S.Relief * (Isle.Level - .985);
		}
		// Clear of whatever lies below
		for (const double R : {0., .5, 1.}) for (int32 I = 0; I < 8; ++I) Z = FMath::Max(Z, Ground(Isle.At + WayOf(I * 45.) * R * Isle.Radius) + 420.);
		FDeck Deck;
		Deck.Kind = EDeck::Isle;
		Deck.A = Deck.B = FVector(Isle.At, FMath::RoundToDouble(Z));
		Deck.Half = Isle.Radius;
		// A pillar holds it up, unless a road or a clearing is in the way
		if (Chapter == 4)
		{
			const double Wide = .4 * Isle.Radius;
			double Clear = Sample(Road, Isle.At) - 700.;
			for (const FVector& Hub : Hubs) Clear = FMath::Min(Clear, FVector2D::Distance(Isle.At, FVector2D(Hub)) - HubLevel - 200.);
			if (Clear > Wide * 1.3)
			{
				Deck.Foot = Wide;
				StandPillar(Deck);
			}
		}
		IsleDecks.Add(Decks.Add(Deck));
	}

	/** Level across for this far to both sides, or one edge of a bridge would be a step too high for small feet */
	auto IsEven = [&](const FVector& At, const FVector2D& Way, double Half)
	{
		const FVector2D Right = FVector2D(-Way.Y, Way.X) * Half;
		return FMath::Abs(Ground(FVector2D(At) + Right) - At.Z) < 34. && FMath::Abs(Ground(FVector2D(At) - Right) - At.Z) < 34.;
	};
	/** Where a bridge leaves this place: the last firm step towards the other end */
	auto Leave = [&](const FDuckPlan::FEnd& End, const FVector2D& Toward, FVector& Out)
	{
		if (End.Kind == FDuckPlan::FEnd::Isle)
		{
			const FDeck& Isle = Decks[IsleDecks[End.Index]];
			const FVector2D At(Isle.A);
			Out = FVector(At + (Toward - At).GetSafeNormal() * Isle.Half * .82, Isle.A.Z);
			return true;
		}
		if (End.Kind == FDuckPlan::FEnd::Hill)
		{
			const FHill& Hill = Hills[End.Index];
			if (Hill.Radius <= 0.) return false;
			const FVector2D Way = (Toward - Hill.At).GetSafeNormal();
			const double Edge = Chapter == 5 ? (Hill.Radius - 330.) / Way.GetAbsMax() : HillRadius(Hill, AngleOf(Way)) - 480.;
			Out = FVector(Hill.At + Way * Edge, Hill.Top);
			// Not from the tip of a lobe
			for (double In = 100.; Chapter != 5 && In <= 600. && !IsEven(Out, Way, 260.); In += 100.) Out = FVector(Hill.At + Way * (Edge - In), Hill.Top);
			return FMath::Abs(Ground(FVector2D(Out)) - Hill.Top) < 40.;
		}
		const FVector2D At(Hubs[End.Index]), Way = (Toward - At).GetSafeNormal();
		const double Far = FVector2D::Distance(At, Toward);
		for (double D = 900.; D < Far; D += 100.)
		{
			const double Here = Ground(At + Way * D);
			if (Ground(At + Way * (D + 100.)) > Here - 85. || Ground(At + Way * (D + 600.)) > Here - 420.) continue;
			for (; D > 900.; D -= 100.)
			{
				Out = FVector(At + Way * D, Ground(At + Way * D));
				FVector N;
				float Z;
				if (!SampleGround(FVector2D(Out), Z, N) || N.Z < .93 || !IsReachable(FVector2D(Out))) continue;
				if (IsEven(Out, Way, 190.)) return true;
			}
			return false;
		}
		return false;
	};
	auto Middle = [&](const FDuckPlan::FEnd& End)
	{
		return End.Kind == FDuckPlan::FEnd::Hub ? FVector2D(Hubs[End.Index]) : End.Kind == FDuckPlan::FEnd::Hill ? Hills[End.Index].At : FVector2D(Decks[IsleDecks[End.Index]].A);
	};
	if (bWild && Chapter == 3)
	{
		// An islet hangs as high as the place its bridge starts from, not as the middle of that island
		for (int32 Index = 0; Index < IsleDecks.Num(); ++Index)
		{
			const FDuckPlan::FSpan* Span = Plan.Spans.FindByPredicate([&](const FDuckPlan::FSpan& Other) { return Other.A.Kind == FDuckPlan::FEnd::Hub && Other.B.Kind == FDuckPlan::FEnd::Isle && Other.B.Index == Index; });
			FDeck& Isle = Decks[IsleDecks[Index]];
			FVector From;
			if (!Span || !Leave(Span->A, FVector2D(Isle.A), From)) continue;
			double Z = From.Z + S.Low + S.Relief * Plan.Isles[Index].Level - Hubs[Span->A.Index].Z;
			for (const double R : {0., .5, 1.}) for (int32 I = 0; I < 8; ++I) Z = FMath::Max(Z, Ground(FVector2D(Isle.A) + WayOf(I * 45.) * R * Isle.Half) + 420.);
			Isle.A.Z = Isle.B.Z = FMath::RoundToDouble(Z);
		}
	}
	/** Under or over another bridge or island. Enemies know one floor above the ground and no more. */
	auto Crowded = [&](const FDuckPlan::FSpan& Span, const FDeck& New)
	{
		if (!bWild || Chapter == 5) return false;
		const FVector2D From(New.A), Till(New.B);
		TArray<int32, TInlineAllocator<2>> Own;
		for (const FDuckPlan::FEnd& End : {Span.A, Span.B}) if (End.Kind == FDuckPlan::FEnd::Isle) Own.Add(IsleDecks[End.Index]);
		for (int32 I = 0; I < Decks.Num(); ++I)
		{
			const FDeck& Other = Decks[I];
			if (Own.Contains(I) || Other.Kind == EDeck::Stone) continue;
			for (double T = 0.; T < 1.01; T += .04)
			{
				const FVector2D XY = FMath::Lerp(From, Till, T);
				if (SegmentDistance(XY, FVector2D(Other.A), FVector2D(Other.B)) > New.Half + Other.Half + 30.) continue;
				// Those that share an island meet there
				if (!Own.ContainsByPredicate([&](int32 Isle) { return FVector2D::Distance(XY, FVector2D(Decks[Isle].A)) < Decks[Isle].Half + 60.; })) return true;
			}
		}
		return false;
	};
	/** The bridge between two ends, unless it would be too steep or run into the ground */
	auto Fit = [&](const FDuckPlan::FSpan& Span, const FVector& A, const FVector& B, FDeck& Deck)
	{
		const double Length = FVector::Dist2D(A, B);
		if (Length < 500. || FMath::Abs(A.Z - B.Z) > .42 * Length) return false;
		Deck.Kind = Span.Kind;
		// Flush with the ground at both ends
		Deck.A = A + FVector(0., 0., 5.);
		Deck.B = B + FVector(0., 0., 5.);
		Deck.Half = Span.Half;
		Deck.Bow = Span.Bow;
		// An island reaches out past its edge. A steep bridge would run into the rock below its top, so it comes up to it outside.
		auto Rest = [&](const FDuckPlan::FEnd& End, bool bLast)
		{
			if (End.Kind != FDuckPlan::FEnd::Isle) return 0.;
			const FDeck& Isle = Decks[IsleDecks[End.Index]];
			const double Share = FMath::Min(.3, (.35 * Isle.Half + 50.) / Length);
			for (double T = 0.; T <= Share; T += .2 * Share) if (Deck.HeightAt(bLast ? 1. - T : T) < Isle.A.Z - 15.) return Share;
			return 0.;
		};
		const double FlatA = Rest(Span.A, false), FlatB = Rest(Span.B, true);
		Deck.FlatA = FlatA;
		Deck.FlatB = FlatB;
		const double Run = Length * (1. - FlatA - FlatB);
		// Where there is land enough at both ends, a stretch of it was left standing instead of a thin arch
		const bool bHubs = Span.A.Kind == FDuckPlan::FEnd::Hub && Span.B.Kind == FDuckPlan::FEnd::Hub;
		const bool bIslet = Chapter == 3 && Span.B.Kind == FDuckPlan::FEnd::Isle && Decks[IsleDecks[Span.B.Index]].Half > 980. && Length < 5600.;
		const FVector2D Way = FVector2D(B - A).GetSafeNormal();
		if (Span.Kind == EDeck::Arch && (Chapter == 1 ? bHubs : bIslet) && (!bHubs || IsEven(A, Way, 300.)) && (bHubs ? IsEven(B, Way, 300.) : Span.A.Kind == FDuckPlan::FEnd::Isle || IsEven(A, Way, 260.)))
		{
			Deck.Kind = EDeck::Land;
			Deck.Half = bIslet ? 330. : 390.;
		}
		// Whoever walks below needs headroom, and nothing may stick out of the floor
		double Lack = 0.;
		for (double T = .08; T < .93; T += .04)
		{
			const FVector2D XY(FMath::Lerp(A, B, T));
			const double Clear = Deck.HeightAt(T) - Ground(XY), Ends = FMath::Min(T, 1. - T) * Length;
			// A rampart over a street that climbs needs more of it than its middle shows
			const bool bThick = bWild && Deck.Kind == EDeck::Land && FMath::Abs(T - .5) < .23;	// rock hangs down 2 m and more
			const double Head = bThick ? 600. : Span.Kind == EDeck::Rampart && Sample(Road, XY) < 700.f ? 420. : 330.;
			if (Clear < Head && Ends > 700.) Lack = FMath::Max(Lack, (Head - Clear) / (4. * T * (1. - T)));
			if (Clear < 0.) Lack = FMath::Max(Lack, (60. - Clear) / (4. * T * (1. - T)));
		}
		Deck.Bow += Lack;
		if (Deck.Bow > .13 * Length) return false;
		// Close to a wall there is less of it. That does where nobody walks, but not over a stair.
		for (double T = 0.; T < 1.01 && (Span.Kind == EDeck::Rampart || (bWild && Deck.Kind == EDeck::Land)); T += .02)
		{
			for (const double Aside : {-1., 0., 1.})
			{
				const FVector2D XY = FVector2D(FMath::Lerp(A, B, T)) + FVector2D(-Way.Y, Way.X) * Aside * Deck.Half;
				const double Clear = Deck.HeightAt(T) - Ground(XY);
				if (HillPart(XY) == EHillPart::Road && Clear > 30. && Clear < 400.) return false;
			}
		}
		// Its slabs are steps
		if (Deck.Kind == EDeck::Chain && FMath::Abs(A.Z - B.Z) + 4. * Deck.Bow > .5 * Run) return false;
		// Too low for that much rock: a thin arch after all
		for (double T = .25; T < .76 && Deck.Kind == EDeck::Land; T += .05)
		{
			if (Deck.HeightAt(T) - Ground(FVector2D(FMath::Lerp(A, B, T))) > 760.) continue;
			Deck.Kind = Span.Kind;
			Deck.Half = Span.Half;
		}
		return !Crowded(Span, Deck);
	};
	TSet<int32> Held;	// islands with a bridge
	for (const FDuckPlan::FSpan& Span : Plan.Spans)
	{
		FVector A, B;
		if (Span.bSpare && Held.Contains(Span.B.Index)) continue;
		if (!Leave(Span.B, Middle(Span.A), B)) continue;
		const bool bLeft = Leave(Span.A, Middle(Span.B), A);
		if (!bLeft && (Chapter != 4 || Span.A.Kind != FDuckPlan::FEnd::Hub)) continue;
		const double Length = FVector::Dist2D(A, B);
		const FVector2D Way = FVector2D(B - A).GetSafeNormal();
		if (Span.Kind == EDeck::Stone)
		{
			// Stones too far apart for a plain jump, and close enough for a second one or a dash
			const double Gap = 700., Wide = 2. * Span.Half;
			const int32 Num = FMath::RoundToInt32((Length - Gap) / (Wide + Gap));
			if (Num < 1 || Num > 9 || FMath::Abs(A.Z - B.Z) > 115. * (Num + 1)) continue;
			for (int32 I = 1; I <= Num; ++I)
			{
				const FVector At = FMath::Lerp(A, B, double(I) / (Num + 1));
				const double Sway = 170. * FMath::Sin(I * 2.1 + Seed % 7);
				if (Ground(FVector2D(At)) > At.Z - 260.) continue;
				FDeck Deck;
				Deck.Kind = EDeck::Stone;
				Deck.A = Deck.B = At + FVector(FVector2D(-Way.Y, Way.X) * Sway, 0.);
				Deck.Half = Span.Half;
				if (Span.B.Kind == FDuckPlan::FEnd::Isle) Deck.To = IsleDecks[Span.B.Index];
				Deck.Row = int32(&Span - Plan.Spans.GetData());
				Decks.Add(Deck);
			}
			continue;
		}
		FDeck Deck;
		bool bFits = bLeft && Fit(Span, A, B, Deck);
		if (!bFits && Chapter == 4 && Span.A.Kind == FDuckPlan::FEnd::Hub)
		{
			// No sharp edge, or too close to it: the nearest firm ground a chain fits to, high up if there is any
			const FVector2D From(Hubs[Span.A.Index]), Out = (FVector2D(B) - From).GetSafeNormal();
			for (const double Drop : {450., 1.e6})
			{
				for (double D = FVector2D::Distance(From, FVector2D(B)) - 500.; D > 500. && !bFits; D -= 100.)
				{
					const FVector2D XY = From + Out * D;
					float Z;
					FVector N;
					if (!IsReachable(XY) || !SampleGround(XY, Z, N) || N.Z < .93 || Z < B.Z - Drop || !IsEven(FVector(XY, Z), Out, 190.)) continue;
					bFits = Fit(Span, FVector(XY, Z), B, Deck);
				}
			}
		}
		if (!bFits) continue;
		Decks.Add(Deck);
		if (Span.B.Kind == FDuckPlan::FEnd::Isle) Held.Add(Span.B.Index);
	}

	for (const FDeck& Bridge : Carried)
	{
		FDeck Deck = Bridge;
		if (!IsReachable(FVector2D(Deck.A)) || !IsReachable(FVector2D(Deck.B)) || FMath::Abs(Ground(FVector2D(Deck.A)) - Deck.A.Z) > 40. || FMath::Abs(Ground(FVector2D(Deck.B)) - Deck.B.Z) > 40.) continue;
		Deck.A.Z = Ground(FVector2D(Deck.A)) + 5.;
		Deck.B.Z = Ground(FVector2D(Deck.B)) + 5.;
		// A side way or a bend may bite into one shoulder: as wide as the land carries it
		const FVector2D Way = FVector2D(Deck.B - Deck.A).GetSafeNormal();
		while (Deck.Half > 300. && !(IsEven(Deck.A, Way, Deck.Half * .7) && IsEven(Deck.B, Way, Deck.Half * .7))) Deck.Half -= 20.;
		if (Deck.Half < 305.) continue;
		Decks.Add(Deck);
	}

	if (Lay.Range > 0. && Chapter != 3)
	{
		// Rock left standing between two levels, with the low ground below it
		FRandomStream Rng(int32(Hash(Seed, Chapter, 3203) & MAX_int32));
		int32 Left = Plan.Bridges;
		auto IsFirm = [&](const FVector2D& XY)
		{
			float Z;
			FVector N;
			if (!IsReachable(XY) || !SampleGround(XY, Z, N) || N.Z < .95 || Sample(Margin, XY) < 400.f) return false;
			for (const FVector& Hub : Hubs) if (FVector2D::Distance(XY, FVector2D(Hub)) < HubLevel) return false;
			const EHillPart Part = HillPart(XY);
			return Part == EHillPart::None || Part == EHillPart::Top;
		};
		for (int32 Try = 0; Try < 2400 && Left > 0; ++Try)
		{
			const bool bOver = Try < 1300;	// first of all over a road
			const FVector2D A = Snap(PickLand(Rng, 1800.));
			const double Phase = Rng.FRandRange(0.f, 360.f);
			if (!IsFirm(A) || Decks.ContainsByPredicate([&](const FDeck& Other) { return SegmentDistance(A, FVector2D(Other.A), FVector2D(Other.B)) < 3900.; })) continue;
			const double High = Ground(A);
			bool bDone = false;
			for (int32 Turn = 0; Turn < 12 && !bDone; ++Turn)
			{
				const FVector2D Way = WayOf(Phase + 30. * Turn);
				if (Ground(A + Way * 1100.) > High - 600.) continue;
				for (double Length = 2600.; Length <= 6400. && !bDone; Length += 200.)
				{
					const FVector2D B = Snap(A + Way * Length);
					if (FMath::Abs(Ground(B) - High) > .17 * Length || !IsFirm(B)) continue;
					if (bOver && !Links.ContainsByPredicate([&](const FIntPoint& L) { return SegmentsCross(A, B, FVector2D(Hubs[L.X]), FVector2D(Hubs[L.Y])); })) continue;
					FDeck Deck;
					Deck.Kind = EDeck::Land;
					Deck.Half = 430.;
					Deck.Bow = FMath::RoundToDouble(.035 * Length);
					Deck.A = FVector(A, High + 5.);
					Deck.B = FVector(B, Ground(B) + 5.);
					bool bFits = IsEven(Deck.A, Way, 300.) && IsEven(Deck.B, Way, 300.);
					for (double T = .04; T < .97 && bFits; T += .04)
					{
						const double Ends = FMath::Min(T, 1. - T) * Length;
						for (const double Aside : {-1., 0., 1.})
						{
							const double Clear = Deck.HeightAt(T) - Ground(FVector2D(FMath::Lerp(Deck.A, Deck.B, T)) + FVector2D(-Way.Y, Way.X) * Aside * Deck.Half);
							if (bWild && Clear > 30. && Clear < 500.) bFits &= HillPart(FVector2D(FMath::Lerp(Deck.A, Deck.B, T)) + FVector2D(-Way.Y, Way.X) * Aside * Deck.Half) != EHillPart::Road;
							bFits &= Clear > (Ends > 1300. ? 780. : bWild && FMath::Abs(T - .5) < .23 ? 620. : Ends > 800. ? 520. : Aside == 0. ? 0. : -45.);
						}
					}
					for (const FCave& Cave : Caves)
					{
						FVector2D Along;
						const FVector2D From = AlongLink(Cave.Link, Cave.From, Along), To = AlongLink(Cave.Link, Cave.To, Along);
						for (const double T : {0., .25, .5, .75, 1.}) bFits &= SegmentDistance(FMath::Lerp(A, B, T), From, To) > (Cave.bArch ? 2600. : 3800.);
					}
					for (const FDeck& Other : Decks) for (const double T : {.25, .5, .75, 1.}) bFits &= SegmentDistance(FMath::Lerp(A, B, T), FVector2D(Other.A), FVector2D(Other.B)) > Deck.Half + Other.Half + 900.;
					if (!bFits) continue;
					Decks.Add(Deck);
					--Left;
					bDone = true;
				}
			}
		}
	}

	PlaceShelves();
	if (bWild)
	{
		// Stepping stones that got in the way of a bridge, and the rest of their row
		TArray<int32> Blocked;
		for (const FDeck& Stone : Decks)
		{
			if (Stone.Kind == EDeck::Stone && Decks.ContainsByPredicate([&](const FDeck& Bridge) { return !Bridge.IsRound() && SegmentDistance(FVector2D(Stone.A), FVector2D(Bridge.A), FVector2D(Bridge.B)) < Stone.Half + Bridge.Half + 30.; })) Blocked.AddUnique(Stone.Row);
		}
		Decks.RemoveAll([&](const FDeck& Deck) { return Deck.Kind == EDeck::Stone && Blocked.Contains(Deck.Row); });
	}

	// Which of them can be walked to
	auto Touches = [](const FDeck& Bridge, const FDeck& Isle)
	{
		double Z;
		return (Isle.Covers(FVector2D(Bridge.A), 0., Z) && FMath::Abs(Z - Bridge.A.Z) < 60.) || (Isle.Covers(FVector2D(Bridge.B), 0., Z) && FMath::Abs(Z - Bridge.B.Z) < 60.);
	};
	for (FDeck& Deck : Decks)
	{
		if (Deck.IsRound()) continue;
		for (const FVector& End : {Deck.A, Deck.B}) Deck.bOnFoot |= IsReachable(FVector2D(End)) && FMath::Abs(Ground(FVector2D(End)) - End.Z) < 60.;
	}
	for (bool bAgain = true; bAgain;)
	{
		bAgain = false;
		for (FDeck& Bridge : Decks)
		{
			if (Bridge.IsRound()) continue;
			for (FDeck& Isle : Decks)
			{
				if (Isle.Kind != EDeck::Isle || Isle.bOnFoot == Bridge.bOnFoot || !Touches(Bridge, Isle)) continue;
				Isle.bOnFoot = Bridge.bOnFoot = bAgain = true;
			}
		}
	}
}

void FDuckRegion::PlaceShelves()
{
	using namespace DuckRegionGen;
	if (Chapter == 3 || Chapter == 5) return;
	FRandomStream Rng(int32(Hash(Seed, Chapter, 8887) & MAX_int32));
	int32 Left = 2;
	const int32 First = Rng.RandRange(0, FMath::Max(0, Hills.Num() - 1));
	for (int32 N = 0; N < Hills.Num() && Left > 0; ++N)
	{
		const FHill& Hill = Hills[(First + N) % Hills.Num()];
		const double Phase = Rng.FRandRange(0.f, 360.f);
		const double Half = FMath::RoundToDouble(Rng.FRandRange(390.f, 450.f));
		const double Out = FMath::RoundToDouble(Rng.FRandRange(620.f, 800.f));
		if (Hill.Radius < 1000. || Hill.bSummit || Hill.Rise < 800. || !IsReachable(Hill.At)) continue;
		for (int32 Q = 0; Q < 18; ++Q)
		{
			const double Angle = Phase + 20. * Q;
			const double Turn = FRotator::ClampAxis((Angle - Hill.Road) * FMath::Sign(Hill.Wind));
			if (FMath::Abs(FMath::FindDeltaAngleDegrees(Angle, Hill.Face)) < LedgeHalf + 26. || Turn < FMath::Abs(Hill.Wind) + 24. || Turn > 336.) continue;
			const FVector2D Way = WayOf(Angle), Right(-Way.Y, Way.X);
			const double Rim = HillRadius(Hill, Angle);
			FDeck Deck;
			Deck.Kind = EDeck::Shelf;
			Deck.Half = Half;
			Deck.A = FVector(Hill.At + Way * (Rim - 620.), Hill.Top + 5.);
			Deck.B = FVector(Hill.At + Way * (Rim + Out), Hill.Top + 95.);
			// Nothing sticks out of it, and there is room to stand below
			bool bFits = true;
			for (const double Aside : {-1., -.5, 0., .5, 1.})
			{
				const FVector2D Off = Right * Aside * Half;
				bFits &= IsReachable(FVector2D(Deck.A) + Off * .8) && FMath::Abs(Sample(Height, FVector2D(Deck.A) + Off) - Hill.Top) < 12.;
				for (double D = -400.; D <= Out + 100.; D += 100.) bFits &= Sample(Height, Hill.At + Way * (Rim + D) + Off) < Hill.Top + 6.;
				for (double D = .55 * Out; D <= Out + 200.; D += 100.) bFits &= Sample(Height, Hill.At + Way * (Rim + D) + Off) < Hill.Top - 640.;
				bFits &= Sample(Road, FVector2D(Deck.B) + Off) > 500.;
				// Its root hangs low. A path up the side of a cave block may pass right there.
				for (double D = 0.; D <= Out + 100. && bWild; D += 100.) bFits &= HillPart(Hill.At + Way * (Rim + D) + Off) != EHillPart::Road;
			}
			for (const FDeck& Other : Decks) bFits &= SegmentDistance(FVector2D(Deck.B), FVector2D(Other.A), FVector2D(Other.B)) > Half + Other.Half + 500.;
			if (!bFits) continue;
			Decks.Add(Deck);
			--Left;
			break;
		}
	}
}

void FDuckRegion::PlacePads(const FDuckPlan& Plan)
{
	using namespace DuckRegionGen;
	Pads.Reset();
	auto Ground = [this](const FVector2D& XY) { return double(Sample(Height, XY)); };
	auto IsLevel = [&](const FVector2D& XY, double Radius)
	{
		float Z;
		FVector N;
		if (!IsReachable(XY) || !SampleGround(XY, Z, N) || N.Z < .95) return false;
		for (int32 I = 0; I < 8; ++I)
		{
			const FVector2D Beside = XY + WayOf(I * 45.) * Radius;
			if (!IsReachable(Beside) || FMath::Abs(Ground(Beside) - Z) > Radius * .32) return false;
		}
		return true;
	};
	/** The rock over a tunnel is no part of the ground: how high it may reach here */
	auto OverCaves = [&](const FVector2D& XY)
	{
		double Top = -MAX_dbl;
		for (const FCave& Cave : Caves)
		{
			FVector2D Way;
			const FVector2D A = AlongLink(Cave.Link, Cave.From, Way), B = AlongLink(Cave.Link, Cave.To, Way);
			const FVector2D Mid = FMath::ClosestPointOnSegment2D(XY, A, B), Side = FVector2D(-Way.Y, Way.X) * (Cave.bArch ? 1380. : Chapter == 5 ? 1500. : 2000.);
			if (FVector2D::Distance(XY, Mid) > Side.Size() + 60.) continue;
			const double Over = Ground(Mid) + Cave.Height, Wall = FMath::Max(Ground(Mid + Side), Ground(Mid - Side));
			Top = FMath::Max(Top, Cave.bArch ? Over + 700. : Chapter == 5 ? Over + 560. : FMath::Clamp(Wall, Over + 300., Over + 1500.) + (bWild ? 620. : 400.));
		}
		return Top;
	};
	// The gate of the first clearing stands across its road
	const FIntPoint Out = Links[FirstLink];
	const FVector2D Start(Hubs[0]), Gate = Start + (FVector2D(Hubs[Out.X == 0 ? Out.Y : Out.X]) - Start).GetSafeNormal() * 880.;
	/** Tries to throw from the ground at From to To */
	auto Add = [&](const FVector2D& From, const FVector& To)
	{
		if (bWild && (FVector2D::Distance(From, Gate) < 1100. || FVector2D::Distance(FVector2D(To), Gate) < 1100.)) return false;
		FDuckJumpPad Pad;
		Pad.From = FVector(From, Ground(From));
		Pad.To = To;
		const double Length = FVector::Dist2D(Pad.From, To);
		if (Length > 16500. || Pads.ContainsByPredicate([&](const FDuckJumpPad& Other) { return FVector::Dist2D(Other.From, Pad.From) < 900. || FVector::Dist2D(Other.To, Pad.From) < 500.; })) return false;
		double Roof;
		if (FindDeck(From, Pad.From.Z, 1400., Roof)) return false;
		for (int32 Higher = 0; Higher < 4; ++Higher)
		{
			Pad.Apex = FMath::Max(Pad.From.Z, To.Z) + 320. + .13 * Length + 300. * Higher;
			const double Seconds = Pad.GetSeconds();
			bool bClear = true;
			// Between two of the steps below, and as wide as a body: cliffs are high and thin
			const FVector2D Aside = (FVector2D(To) - From).GetSafeNormal().GetRotated(90.) * 110.;
			for (int32 I = 5; I < 116 && bWild && bClear; ++I)
			{
				const FVector At = Pad.Along(Seconds * I / 120.);
				const FVector2D XY(At);
				bClear = At.Z > FMath::Max3(Ground(XY), Ground(XY + Aside), Ground(XY - Aside)) + (I < 12 || I > 108 ? 20. : 150.);
			}
			for (int32 I = 1; I < 40 && bClear; ++I)
			{
				const FVector At = Pad.Along(Seconds * I / 40.);
				const FVector2D XY(At);
				const bool bEnds = I < 3 || I > 37;
				double Deck;
				// Room for the whole body, with the feet at At
				bClear = At.Z > Ground(XY) + (bEnds ? -5. : 70.) && At.Z > OverCaves(XY);
				if (bClear && FindDeck(XY, At.Z, 260., Deck, -90.) && Deck > At.Z - (I > 36 ? 2. : 60.)) bClear = I > 36 && Deck < At.Z + 40.;
			}
			if (!bClear) continue;
			Pads.Add(Pad);
			return true;
		}
		return false;
	};
	auto Search = [&](const FVector2D& Around, double Heading, double Near, double Far, const FVector& To)
	{
		for (double D = Near; D <= Far; D += 150.)
		{
			for (const double Turn : {0., 14., -14., 28., -28., 42., -42., 58., -58.})
			{
				const FVector2D XY = Around + WayOf(Heading + Turn) * D;
				if (Sample(Road, XY) >= 520. && IsLevel(XY, 240.) && Add(XY, To)) return true;
			}
		}
		return false;
	};

	for (const FHill& Hill : Hills)
	{
		if (!Hill.bPad || Hill.Radius <= 0.) continue;
		const FVector2D Front = WayOf(Hill.Face);
		const FVector To(Hill.At + Front * Hill.Radius * .3, Hill.Top);
		if (FMath::Abs(Ground(FVector2D(To)) - Hill.Top) > 30.) continue;
		const double Foot = Hill.Radius + (Chapter == 5 ? 700. : FMath::Max(700., FMath::CeilToDouble(Hill.Rise / LedgeRise - 1.) * LedgeDepth + 250.));
		Search(Hill.At, Hill.Face, Foot, Foot + 1800., To);
	}
	for (const FDuckPlan::FThrow& Throw : Plan.Throws)
	{
		const FVector2D From(Hubs[Throw.From.Index]);
		FVector To;
		if (Throw.To.Kind == FDuckPlan::FEnd::Isle)
		{
			// The islands are the first decks, in the order of the drawing
			const FDeck& Isle = Decks[Throw.To.Index];
			if (bWild && !Isle.bOnFoot) continue;
			To = Isle.A + FVector((From - FVector2D(Isle.A)).GetSafeNormal() * Isle.Half * .25, 0.);
		}
		else
		{
			const FVector2D Hub(Hubs[Throw.To.Index]);
			const double Back = AngleOf(From - Hub);
			bool bFound = false;
			for (const double Turn : {0., 20., -20., 40., -40., 60., -60.})
			{
				const FVector2D XY = Hub + WayOf(Back + Turn) * 1450.;
				if (!IsLevel(XY, 300.)) continue;
				To = FVector(XY, Ground(XY));
				bFound = true;
				break;
			}
			if (!bFound) continue;
		}
		Search(From, AngleOf(FVector2D(To) - From), 1400., 2700., To);
	}
	if (Lay.Range <= 0. || Chapter == 3) return;
	// From the foot of a cliff up to the edge, where the way round is long
	FRandomStream Rng(int32(Hash(Seed, Chapter, 3307) & MAX_int32));
	int32 Left = 4;
	for (int32 Try = 0; Try < 900 && Left > 0; ++Try)
	{
		const FVector2D Top = Snap(PickLand(Rng, 1600.));
		const double Phase = Rng.FRandRange(0.f, 360.f);
		if (Sample(Road, Top) < 700.f || HillPart(Top) != EHillPart::None || !IsLevel(Top, 330.)) continue;
		if (Pads.ContainsByPredicate([&](const FDuckJumpPad& Other) { return FVector2D::Distance(FVector2D(Other.From), Top) < 6500. || FVector2D::Distance(FVector2D(Other.To), Top) < 4500.; })) continue;
		const double High = Ground(Top);
		bool bDone = false;
		for (int32 Turn = 0; Turn < 16 && !bDone; ++Turn)
		{
			for (double Away = 900.; Away <= 2300. && !bDone; Away += 200.)
			{
				const FVector2D From = Snap(Top + WayOf(Phase + 22.5 * Turn) * Away);
				const double Rise = High - Ground(From);
				if (Rise < 750. || Rise > 2700. || Sample(Road, From) < 520.f || !IsLevel(From, 240.) || CanWalk(From, Top)) continue;
				bDone = Add(From, FVector(Top, High));
			}
		}
		Left -= bDone;
	}
}

void FDuckRegion::PlacePerches()
{
	using namespace DuckRegionGen;
	Perches.Reset();
	for (int32 I = 0; I < Hills.Num(); ++I)
	{
		const FHill& Hill = Hills[I];
		if (Hill.Radius <= 0. || Hill.bSummit) continue;
		// Away from where the pad lands, and beside the trunk of the tree
		const FVector2D At = Hill.At - WayOf(Hill.Face) * (Hill.bTree ? HillRadius(Hill, Hill.Face + 180.) - 650. : Hill.Radius * .3);
		if (IsReachable(At)) Perches.Add({FVector(At, Sample(Height, At)), I, INDEX_NONE});
	}
	for (int32 I = 0; I < Decks.Num(); ++I)
	{
		if (Decks[I].Kind == EDeck::Isle && Decks[I].bOnFoot) Perches.Add({Decks[I].A, INDEX_NONE, I});
		if (!Decks[I].bOnFoot || Chapter == 3) continue;
		const FVector2D Way = FVector2D(Decks[I].B - Decks[I].A).GetSafeNormal();
		// Beside the way across, so that nobody has to climb over it, and at the tip of a shelf
		if (Decks[I].Kind == EDeck::Land) Perches.Add({FMath::Lerp(Decks[I].A, Decks[I].B, .5) + FVector(FVector2D(-Way.Y, Way.X) * (Decks[I].Half - 330.), Decks[I].Bow), INDEX_NONE, I});
		if (Decks[I].Kind == EDeck::Shelf)
		{
			const double T = 1. - 420. / FVector::Dist2D(Decks[I].A, Decks[I].B);
			Perches.Add({FVector(FVector2D(FMath::Lerp(Decks[I].A, Decks[I].B, T)), Decks[I].HeightAt(T)), INDEX_NONE, I});
		}
	}
	for (int32 I = 0; I < Ravines.Num(); ++I)
	{
		// Down where the walls are highest, away from the bridges
		const FRavine& Ravine = Ravines[I];
		if (Ravine.bSide) continue;
		const double Length = Ravine.Length();
		FVector2D Best = FVector2D::ZeroVector;
		double Lonely = 500.;
		for (double Along = Ravine.Ramp * .8; Along <= Length - Ravine.Ramp * .8; Along += 200.)
		{
			// In a cave right below the roof
			double Free = Ravine.bPass ? 3000. - FMath::Abs(Along - Ravine.Narrows[0]) : 3000.;
			if (!Ravine.bPass) for (const double Narrow : Ravine.Narrows) Free = FMath::Min(Free, FMath::Abs(Along - Narrow));
			for (const double Side : {1., -1.})
			{
				FVector2D Way;
				const FVector2D Mid = Ravine.At(Along, Way);
				const FVector2D XY = Mid + FVector2D(-Way.Y, Way.X) * Side * (Ravine.Width(Along, Side) - 480.);
				if (Free <= Lonely || Sample(Road, XY) < 460.) continue;
				// Chests keep 17 m apart, so a place right below another one stays empty
				if (bWild && Perches.ContainsByPredicate([&](const FPerch& Other) { return FVector2D::Distance(FVector2D(Other.At), XY) < 1800.; })) continue;
				float Z;
				FVector N;
				if (!IsReachable(XY) || !SampleGround(XY, Z, N) || N.Z < .9) continue;
				bool bLevel = true;
				for (int32 Q = 0; Q < 8; ++Q) bLevel &= FMath::Abs(Sample(Height, XY + WayOf(45. * Q) * 330.) - Z) < 150.;
				if (!bLevel) continue;
				Lonely = Free;
				Best = XY;
			}
		}
		if (!Best.IsZero()) Perches.Add({FVector(Best, Sample(Height, Best)), INDEX_NONE, INDEX_NONE, I});
	}
	for (const FPlot& Plot : Plots)
	{
		if (IsReachable(Plot.At) && !Hills.ContainsByPredicate([&](const FHill& Hill) { return Hill.Radius > 0. && FVector2D::Distance(Hill.At, Plot.At) < 100.; })) Perches.Add({FVector(Plot.At, Sample(Height, Plot.At))});
	}
	if (Lay.Range <= 0.) return;
	// The edges with the widest view: high above most of what lies around them
	const bool bIslands = Chapter == 3;
	const double Around = bIslands ? 1700. : 2700., Apart = bIslands ? 7000. : 5500.;
	struct FView { FVector At; double Over; };
	TArray<FView> Views;
	for (int32 Y = 4; Y < Grid - 4; Y += 3)
	{
		for (int32 X = 4; X < Grid - 4; X += 3)
		{
			const int32 I = Y * Grid + X;
			const FVector2D XY = PointXY(X, Y);
			if (!Reach[I] || Road[I] < (bIslands ? 900.f : 1100.f) || Margin[I] < 200.f || HillPart(XY) != EHillPart::None) continue;
			const double Z = Height[I];
			bool bLevel = true;
			for (int32 Q = 0; Q < 8 && bLevel; ++Q) bLevel = IsReachable(XY + WayOf(45. * Q) * 330.) && FMath::Abs(Sample(Height, XY + WayOf(45. * Q) * 330.) - Z) < 70.;
			if (!bLevel) continue;
			double Sum = 0.;
			for (int32 Q = 0; Q < 12; ++Q) Sum += FMath::Clamp(double(Sample(Height, XY + WayOf(30. * Q) * Around)), Z - 1500., Z + 700.);
			const double Over = FMath::RoundToDouble(Z - Sum / 12.);
			double Roof;
			if (Over < 330. || FindDeck(XY, Z, 1200., Roof, -200.)) continue;
			bool bFree = true;
			for (const FVector& Hub : Hubs) bFree &= FVector2D::Distance(XY, FVector2D(Hub)) > (bIslands ? 1900. : 2400.);
			for (const FDuckJumpPad& Pad : Pads) bFree &= FVector2D::Distance(XY, FVector2D(Pad.To)) > 520. && FVector2D::Distance(XY, FVector2D(Pad.From)) > 700.;
			if (bFree) Views.Add({FVector(XY, Z), Over});
		}
	}
	Views.StableSort([](const FView& A, const FView& B) { return A.Over > B.Over; });
	int32 Left = bIslands ? 5 : 6;
	for (const FView& View : Views)
	{
		if (Left <= 0) break;
		if (Perches.ContainsByPredicate([&](const FPerch& Other) { return FVector::Dist2D(Other.At, View.At) < Apart; })) continue;
		Perches.Add({View.At});
		--Left;
	}
}

void FDuckRegion::SetNormals()
{
	ParallelFor(Grid, [this](int32 Y)
	{
		for (int32 X = 0; X < Grid; ++X)
		{
			const int32 I = Y * Grid + X;
			const float DX = Height[X + 1 < Grid ? I + 1 : I] - Height[X ? I - 1 : I];
			const float DY = Height[Y + 1 < Grid ? I + Grid : I] - Height[Y ? I - Grid : I];
			Normal[I] = FVector3f(-DX, -DY, 2.f * float(Pitch)).GetSafeNormal();
		}
	});
}

bool FDuckRegion::CanStep(int32 A, int32 B, int32 Way) const
{
	const float Run = float(Pitch) * (Way < 4 ? 1.f : UE_SQRT_2);
	return FMath::Abs(Height[A] - Height[B]) <= MaxStep * Run && Height[B] >= ADuckWorldBuilder::MinLandZ && Margin[B] > -800.f;
}

TBitArray<> FDuckRegion::FindSteep() const
{
	// Two gentle steps along the grid can cross ground too steep to stand on, so every triangle around a point counts
	TBitArray<> Steep(false, Grid * Grid);
	for (int32 Y = 0; Y < Grid - 1; ++Y)
	{
		for (int32 X = 0; X < Grid - 1; ++X)
		{
			const int32 I = Y * Grid + X, J = I + Grid;
			// Roads may brush the foot of a wall. Up to 50 degrees, heroes and enemies still stand on it.
			auto Mark = [&](float Slope2, std::initializer_list<int32> Points)
			{
				for (const int32 P : Points)
				{
					if (Slope2 > FMath::Square((Road[P] < 330.f ? 1.19f : .97f) * float(Pitch))) Steep[P] = true;
				}
			};
			if (IsFlipped(I))
			{
				Mark(FMath::Square(Height[I + 1] - Height[I]) + FMath::Square(Height[J] - Height[I]), {I, I + 1, J});
				Mark(FMath::Square(Height[J + 1] - Height[J]) + FMath::Square(Height[J + 1] - Height[I + 1]), {I + 1, J, J + 1});
				continue;
			}
			Mark(FMath::Square(Height[I + 1] - Height[I]) + FMath::Square(Height[J + 1] - Height[I + 1]), {I, I + 1, J + 1});
			Mark(FMath::Square(Height[J + 1] - Height[J]) + FMath::Square(Height[J] - Height[I]), {I, J, J + 1});
		}
	}
	return Steep;
}

void FDuckRegion::FindReachable()
{
	using namespace DuckRegionGen;
	constexpr int32 Count = Grid * Grid;
	Trails.Reset();
	const TBitArray<> Steep = FindSteep();
	Reach.Init(false, Count);
	const FIntPoint Start = CellOf(FVector2D(Hubs[0]));
	TArray<int32> Open;
	Open.Reserve(Count);
	Open.Add(Start.Y * Grid + Start.X);
	Reach[Open[0]] = true;
	for (int32 Head = 0; Head < Open.Num(); ++Head)
	{
		const int32 At = Open[Head], X = At % Grid, Y = At / Grid;
		for (int32 Way = 0; Way < 8; ++Way)
		{
			const int32 NX = X + WayX[Way], NY = Y + WayY[Way], To = NY * Grid + NX;
			if (NX < 1 || NY < 1 || NX >= Grid - 1 || NY >= Grid - 1 || Reach[To] || Steep[To] || !CanStep(At, To, Way)) continue;
			Reach[To] = true;
			Open.Add(To);
		}
	}
	// A single line of points is no way for anybody with a body: only what hangs together by whole squares counts
	auto IsSquare = [this](int32 I) { return Reach[I] && Reach[I + 1] && Reach[I + Grid] && Reach[I + Grid + 1]; };
	TBitArray<> Wide(false, Count), Seen(false, Count);
	TArray<int32> Squares;
	for (int32 DY = -1; DY <= 0; ++DY) for (int32 DX = -1; DX <= 0; ++DX)
	{
		const int32 I = Open[0] + DY * Grid + DX;
		if (IsSquare(I) && !Seen[I]) { Seen[I] = true; Squares.Add(I); }
	}
	for (int32 Head = 0; Head < Squares.Num(); ++Head)
	{
		const int32 At = Squares[Head];
		for (const int32 Corner : {At, At + 1, At + Grid, At + Grid + 1}) Wide[Corner] = true;
		for (const int32 To : {At - 1, At + 1, At - Grid, At + Grid})
		{
			if (To < Grid || To % Grid < 1 || To % Grid >= Grid - 1 || To / Grid >= Grid - 1 || Seen[To] || !IsSquare(To)) continue;
			Seen[To] = true;
			Squares.Add(To);
		}
	}
	Reach = Wide;
	Open.RemoveAll([this](int32 I) { return !Reach[I]; });
	NearRim.Init(false, Count);
	for (int32 At : Open)
	{
		for (int32 Way = 0; Way < 8 && !NearRim[At]; ++Way)
		{
			const int32 To = At + WayY[Way] * Grid + WayX[Way];
			NearRim[At] = !Reach[To] || !CanStep(At, To, Way);
		}
	}
}

void FDuckRegion::FillBasins()
{
	using namespace DuckRegionGen;
	// Squares of ground are settled outward from the walkable land, lowest first, so a hollow is entered over its lowest
	// pass. A ramp spreads from there until it meets ground that is already high enough. Whole squares, because nobody can
	// climb the bottom of a crack.
	// Two such steps can meet on one edge, which is still easy to walk
	constexpr float Climb = .5f * float(Pitch);
	const float Dry = FMath::Max(float(Sea), ADuckWorldBuilder::FallRescueZ);
	typedef TPair<float, int32> FOpen;
	auto Lower = [](const FOpen& A, const FOpen& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); };
	TArray<FOpen> Heap;
	TArray<float> Floor;
	Floor.Init(MAX_flt, Grid * Grid);
	auto Top = [this](int32 I) { return FMath::Max(FMath::Max(Height[I], Height[I + 1]), FMath::Max(Height[I + Grid], Height[I + Grid + 1])); };
	auto Bottom = [this](int32 I) { return FMath::Min(FMath::Min(Height[I], Height[I + 1]), FMath::Min(Height[I + Grid], Height[I + Grid + 1])); };
	for (int32 Y = 1; Y < Grid - 2; ++Y)
	{
		for (int32 X = 1; X < Grid - 2; ++X)
		{
			const int32 I = Y * Grid + X;
			if (!Reach[I] || !Reach[I + 1] || !Reach[I + Grid] || !Reach[I + Grid + 1]) continue;
			Floor[I] = Top(I);
			Heap.HeapPush(FOpen(Floor[I], I), Lower);
		}
	}
	TArray<int32> Ramp;
	auto Spread = [&]()
	{
		while (!Heap.IsEmpty())
		{
			FOpen Next;
			Heap.HeapPop(Next, Lower, EAllowShrinking::No);
			Ramp.Reset();
			Ramp.Add(Next.Value);
			for (int32 Head = 0; Head < Ramp.Num(); ++Head)
			{
				const int32 At = Ramp[Head];
				for (int32 Way = 0; Way < 8; ++Way)
				{
					const int32 X = At % Grid + WayX[Way], Y = At / Grid + WayY[Way], To = Y * Grid + X;
					if (X < 1 || Y < 1 || X >= Grid - 2 || Y >= Grid - 2 || Floor[To] != MAX_flt || Bottom(To) < Dry) continue;
					// Slantwise only where one of the squares between them is open too
					if (Way >= 4 && FMath::Min(Floor[At + WayX[Way]], Floor[At + WayY[Way] * Grid]) > Floor[At]) continue;
					Floor[To] = FMath::Max(Top(To), Floor[At] - Climb);
					if (Floor[To] > Top(To)) Ramp.Add(To);
					else Heap.HeapPush(FOpen(Floor[To], To), Lower);
				}
			}
		}
	};
	Spread();
	// Islands: from there the way home is a jump into the deep
	for (int32 Y = 1; Y < Grid - 2; ++Y)
	{
		for (int32 X = 1; X < Grid - 2; ++X)
		{
			const int32 I = Y * Grid + X;
			if (Floor[I] != MAX_flt || Top(I) < Dry || Bottom(I) >= Dry) continue;
			Floor[I] = Top(I);
			Heap.HeapPush(FOpen(Floor[I], I), Lower);
		}
	}
	Spread();
	// The water's edge counts for nothing beside dry ground, or a beach below a cliff would stay a trap
	for (int32 I = 0; I < Grid * (Grid - 1) - 1; ++I) if (Bottom(I) < Dry) Floor[I] = MAX_flt;
	const TArray<float> Old = Height;
	for (int32 Y = 2; Y < Grid - 2; ++Y)
	{
		for (int32 X = 2; X < Grid - 2; ++X)
		{
			const int32 I = Y * Grid + X;
			if (Reach[I] || Old[I] < Dry) continue;
			float Level = FMath::Min(FMath::Min(Floor[I], Floor[I - 1]), FMath::Min(Floor[I - Grid], Floor[I - Grid - 1]));
			if (Level == MAX_flt) continue;
			// Never a new wall beside a road
			for (int32 Way = 0; Way < 8; ++Way)
			{
				const int32 Near = I + WayY[Way] * Grid + WayX[Way];
				if (Reach[Near]) Level = FMath::Min(Level, Old[Near] + Climb);
			}
			Height[I] = FMath::Max(Old[I], Level);
		}
	}

	// A shore or a diagonal seam may have only one dry corner. The minimum of
	// the adjacent square floors can leave that corner below every way out.
	// Extend the lowest existing pass into each remaining pocket, one vertex
	// at a time. Never change a vertex on an established escape route.
	FindExits();
	auto Offer = [&](int32 I)
	{
		for (int32 Way = 0; Way < 4; ++Way)
		{
			const int32 Near = I + WayY[Way] * Grid + WayX[Way];
			if (!Exit[Near] || Height[Near] < Dry) continue;
			Heap.HeapPush(FOpen(FMath::Max(Height[I], Height[Near] - Climb), I), Lower);
		}
	};
	for (int32 I = Grid + 1; I < Grid * (Grid - 1) - 1; ++I)
	{
		if (!Exit[I] && Height[I] >= Dry && I % Grid > 0 && I % Grid < Grid - 1) Offer(I);
	}
	while (!Heap.IsEmpty())
	{
		FOpen Next;
		Heap.HeapPop(Next, Lower, EAllowShrinking::No);
		const int32 I = Next.Value;
		if (Exit[I]) continue;
		Height[I] = Next.Key;
		Exit[I] = true;
		for (int32 Way = 0; Way < 4; ++Way)
		{
			const int32 To = I + WayY[Way] * Grid + WayX[Way];
			if (Exit[To] || Height[To] < Dry || To % Grid < 1 || To % Grid >= Grid - 1 || To / Grid < 1 || To / Grid >= Grid - 1) continue;
			Heap.HeapPush(FOpen(FMath::Max(Height[To], Next.Key - Climb), To), Lower);
		}
	}
}

void FDuckRegion::FindExits()
{
	using namespace DuckRegionGen;
	Exit = Reach;
	TArray<int32> Open;
	Open.Reserve(Grid * Grid);
	for (TConstSetBitIterator<> It(Reach); It; ++It) Open.Add(It.GetIndex());
	for (int32 Head = 0; Head < Open.Num(); ++Head)
	{
		const int32 At = Open[Head], X = At % Grid, Y = At / Grid;
		for (int32 Way = 0; Way < 8; ++Way)
		{
			const int32 NX = X + WayX[Way], NY = Y + WayY[Way], From = NY * Grid + NX;
			if (NX < 1 || NY < 1 || NX >= Grid - 1 || NY >= Grid - 1 || Exit[From] || Height[From] < ADuckWorldBuilder::FallRescueZ) continue;
			// Down is always open. Up only as far as anyone can walk.
			const float Run = float(Pitch) * (Way < 4 ? 1.f : UE_SQRT_2);
			if (Height[At] - Height[From] > MaxStep * Run) continue;
			Exit[From] = true;
			Open.Add(From);
		}
	}
}

bool FDuckRegion::CanLeave(const FVector2D& XY) const
{
	const FIntPoint C = CellOf(XY);
	if (!InGrid(C)) return false;
	// The top of a wall beside the hero is no help
	const int32 I = C.Y * Grid + C.X;
	const float Level = Sample(Height, XY) + .5f * MaxStep * float(Pitch);
	for (const int32 P : {I, I + 1, I + Grid, I + Grid + 1}) if (Exit[P] && Height[P] <= Level) return true;
	return false;
}

int32 FDuckRegion::Footing(const FVector2D& XY, int32 Rings) const
{
	const int32 X = FMath::RoundToInt32(XY.X / Pitch) + Grid / 2, Y = FMath::RoundToInt32(XY.Y / Pitch) + Grid / 2;
	int32 Best = INDEX_NONE;
	double Near = MAX_dbl;
	for (int32 Ring = 1; Ring <= Rings && Best == INDEX_NONE; Ring *= 2)
	{
		for (int32 NY = FMath::Max(1, Y - Ring); NY <= FMath::Min(Grid - 2, Y + Ring); ++NY)
		{
			for (int32 NX = FMath::Max(1, X - Ring); NX <= FMath::Min(Grid - 2, X + Ring); ++NX)
			{
				const double D = FVector2D::DistSquared(XY, PointXY(NX, NY));
				if (Reach[NY * Grid + NX] && D < Near) { Near = D; Best = NY * Grid + NX; }
			}
		}
	}
	return Best;
}

const FDuckRegion::FTrail* FDuckRegion::FindTrail(int32 Goal) const
{
	using namespace DuckRegionGen;
	++TrailClock;
	// A trail to a place close by still leads near enough: the last stretch is walked straight
	FTrail* Oldest = nullptr;
	for (FTrail& Trail : Trails)
	{
		if (FMath::Abs(Trail.Goal % Grid - Goal % Grid) <= 2 && FMath::Abs(Trail.Goal / Grid - Goal / Grid) <= 2
			&& (Trail.Goal == Goal || CanWalk(PointXY(Trail.Goal % Grid, Trail.Goal / Grid), PointXY(Goal % Grid, Goal / Grid))))
		{
			Trail.LastUsed = TrailClock;
			return &Trail;
		}
		if (!Oldest || Trail.LastUsed < Oldest->LastUsed) Oldest = &Trail;
	}
	FTrail& Trail = Trails.Num() < MaxTrails ? Trails.AddDefaulted_GetRef() : *Oldest;
	Trail.Goal = Goal;
	Trail.LastUsed = TrailClock;
	Trail.Toward.Init(255, Grid * Grid);

	// Shortest ways outward from the goal. Steps cost 2, 3 slantwise, and 4 more along a rim.
	constexpr int32 Ring = 8;
	TArray<int32> Open[Ring];
	TArray<int32> Cost;
	Cost.Init(MAX_int32, Grid * Grid);
	Cost[Goal] = 0;
	Trail.Toward[Goal] = 8;
	Open[0].Add(Goal);
	for (int32 Now = 0, Empty = 0; Empty < Ring; ++Now)
	{
		TArray<int32>& Front = Open[Now % Ring];
		Empty = Front.IsEmpty() ? Empty + 1 : 0;
		for (int32 At : Front)
		{
			if (Cost[At] != Now) continue;
			for (int32 Way = 0; Way < 8; ++Way)
			{
				const int32 To = At + WayY[Way] * Grid + WayX[Way];
				if (!Reach[To] || !CanStep(At, To, Way)) continue;
				const int32 Total = Now + (Way < 4 ? 2 : 3) + (NearRim[To] ? 4 : 0);
				if (Total >= Cost[To]) continue;
				Cost[To] = Total;
				Trail.Toward[To] = uint8(Way < 4 ? Way ^ 1 : 11 - Way);
				Open[Total % Ring].Add(To);
			}
		}
		Front.Reset();
	}
	return &Trail;
}

bool FDuckRegion::StepToward(const FVector2D& From, const FVector2D& Goal, FVector2D& OutXY) const
{
	using namespace DuckRegionGen;
	// The goal may be in the air over a chasm: go where the land comes closest
	const int32 End = Footing(Goal, 16);
	int32 At = Footing(From, 4);
	if (End == INDEX_NONE || At == INDEX_NONE) return false;
	const FTrail* Trail = FindTrail(End);
	if (Trail->Toward[At] == 255) return false;
	OutXY = PointXY(At % Grid, At / Grid);
	// Standing on the first point: the next one is open by the way the trail was made
	if (FVector2D::DistSquared(From, OutXY) < 60. * 60. && Trail->Toward[At] < 8)
	{
		At += WayY[Trail->Toward[At]] * Grid + WayX[Trail->Toward[At]];
		OutXY = PointXY(At % Grid, At / Grid);
	}
	bool bAny = false;
	for (int32 Steps = 0; Steps < 9 && Trail->Toward[At] < 8; ++Steps)
	{
		const int32 Way = Trail->Toward[At];
		At += WayY[Way] * Grid + WayX[Way];
		const FVector2D Next = PointXY(At % Grid, At / Grid);
		if (CanWalk(From, Next)) { OutXY = Next; bAny = true; }
		else if (bAny) break;
	}
	return true;
}

bool FDuckRegion::SampleGround(const FVector2D& XY, float& OutZ, FVector& OutNormal) const
{
	if (Rock) return SampleTop(XY, OutZ, OutNormal);
	const FIntPoint C = CellOf(XY);
	if (!InGrid(C)) return false;
	const int32 I = C.Y * Grid + C.X;
	const double FX = XY.X / Pitch + Grid / 2 - C.X, FY = XY.Y / Pitch + Grid / 2 - C.Y;
	const double A = Height[I], B = Height[I + 1], D = Height[I + Grid], P = Height[I + Grid + 1];
	if (IsFlipped(I))
	{
		const bool bLow = FX + FY <= 1.;
		if (!HasTriangle(bLow ? A : P, B, D)) return false;
		const double GX = bLow ? B - A : P - D;
		const double GY = bLow ? D - A : P - B;
		OutZ = float(bLow ? A + GX * FX + GY * FY : P + GX * (FX - 1.) + GY * (FY - 1.));
		OutNormal = FVector(-GX, -GY, Pitch).GetSafeNormal();
		return true;
	}
	const bool bFirst = FX >= FY;
	if (!HasTriangle(A, bFirst ? B : D, P)) return false;
	const double GX = bFirst ? B - A : P - D;
	const double GY = bFirst ? P - B : D - A;
	OutZ = float(A + GX * FX + GY * FY);
	OutNormal = FVector(-GX, -GY, Pitch).GetSafeNormal();
	return true;
}

float FDuckRegion::Sample(const TArray<float>& Values, const FVector2D& XY) const
{
	const FIntPoint C = CellOf(XY);
	if (!InGrid(C)) return -1.e6f;
	const int32 I = C.Y * Grid + C.X;
	const float FX = float(XY.X / Pitch + Grid / 2 - C.X), FY = float(XY.Y / Pitch + Grid / 2 - C.Y);
	return FMath::BiLerp(Values[I], Values[I + 1], Values[I + Grid], Values[I + Grid + 1], FX, FY);
}

bool FDuckRegion::IsReachable(const FVector2D& XY) const
{
	const FIntPoint C = CellOf(XY);
	if (!InGrid(C)) return false;
	const int32 I = C.Y * Grid + C.X;
	if (Rock) return Reach[I];
	return Reach[I] && Reach[I + 1] && Reach[I + Grid] && Reach[I + Grid + 1];
}

bool FDuckRegion::CanWalk(const FVector2D& A, const FVector2D& B) const
{
	const double Length = FVector2D::Distance(A, B);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / 150.));
	float Last = Sample(Height, A);
	for (int32 I = 1; I <= Steps; ++I)
	{
		const FVector2D XY = FMath::Lerp(A, B, double(I) / Steps);
		const float Z = Sample(Height, XY);
		if (Z < ADuckWorldBuilder::MinLandZ || Z - Last > Length / Steps * .95 || Last - Z > 330.f) return false;
		// The nearest grid point will do: a way along a rim has walls on one side
		const int32 Near = (FMath::RoundToInt32(XY.Y / Pitch) + Grid / 2) * Grid + FMath::RoundToInt32(XY.X / Pitch) + Grid / 2;
		if (I < Steps && !Reach[Near]) return false;
		Last = Z;
	}
	return true;
}
