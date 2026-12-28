#include "Stage/DuckRegion.h"
#include "Stage/DuckRegionPlan.h"

/*
 * The shape of the open country: how each place rolls, rises or sinks, and the ravines between the roads with land bridges
 * above them. Nothing here is smaller than a dozen steps, and everything has a side where anyone can walk up or out.
 *
 * Ravines draw from a stream of their own. Positions are rounded before they decide anything.
 */
namespace DuckRegionGen
{
	constexpr double Wall = 430.;	// from the foot of a ravine's wall to its rim, without shelves
	constexpr double Descent = 2.6;	// length of a ramp in depths
	constexpr double Bearing = 500.;	// how far a land bridge reaches onto the rim
}

double FDuckRegion::FRavine::Length() const
{
	double Sum = 0.;
	for (int32 I = 1; I < Line.Num(); ++I) Sum += FVector2D::Distance(Line[I - 1], Line[I]);
	return Sum;
}

FVector2D FDuckRegion::FRavine::At(double Along, FVector2D& OutWay) const
{
	for (int32 I = 1; I < Line.Num(); ++I)
	{
		const double Step = FVector2D::Distance(Line[I - 1], Line[I]);
		OutWay = (Line[I] - Line[I - 1]) / Step;
		if (Along <= Step || I == Line.Num() - 1) return Line[I - 1] + OutWay * Along;
		Along -= Step;
	}
	return FVector2D::ZeroVector;
}

double FDuckRegion::FRavine::Distance(const FVector2D& XY, double& OutAlong, double& OutSide) const
{
	double Best = MAX_dbl, Run = 0.;
	for (int32 I = 1; I < Line.Num(); ++I)
	{
		const FVector2D Way = Line[I] - Line[I - 1], From = XY - Line[I - 1];
		const double Step = Way.Size();
		const double T = FMath::Clamp((From | Way) / (Step * Step), 0., 1.);
		const double D = (From - Way * T).SizeSquared();
		if (D < Best)
		{
			Best = D;
			OutAlong = Run + T * Step;
			OutSide = (Way ^ From) >= 0. ? 1. : -1.;
		}
		Run += Step;
	}
	return FMath::Sqrt(Best);
}

double FDuckRegion::FRavine::Deep(double Along) const
{
	const double End = Length() - Along;
	const double T = FMath::Clamp((bSide ? End : FMath::Min(Along, End)) / Ramp, 0., 1.);
	return Depth * FMath::Lerp(T, DuckRegionGen::Smooth(0., 1., T), .4);
}

double FDuckRegion::FRavine::FloorAt(double Along) const
{
	const double At = FMath::Clamp(Along / Stride, 0., Floor.Num() - 1.);
	const int32 I = FMath::Min(FMath::FloorToInt32(At), Floor.Num() - 2);
	return FMath::Lerp(Floor[I], Floor[I + 1], At - I);
}

double FDuckRegion::FRavine::Width(double Along, double Side) const
{
	using namespace DuckRegionGen;
	const double Own = Line[0].X * .0013 + Side * 5.3;
	double Close = 0.;
	for (const double Narrow : Narrows) Close = FMath::Max(Close, Smooth(1500., 300., FMath::Abs(Along - Narrow)));
	return FMath::Max(Link == INDEX_NONE ? 470. : 720., Half * (1. + .3 * FMath::Clamp(1.5 * Noise(FVector2D(Along / 1900., Own)), -1., 1.)) * (1. - .2 * Close));
}

int32 FDuckRegion::RavineAt(const FVector2D& XY, double& OutBeside, double& OutDeep) const
{
	int32 Best = INDEX_NONE;
	OutBeside = MAX_dbl;
	OutDeep = 0.;
	for (int32 I = 0; I < Ravines.Num(); ++I)
	{
		double Along, Side;
		const double Away = Ravines[I].Distance(XY, Along, Side);
		const double Beside = Away - Ravines[I].Width(Along, Side);
		if (Beside >= OutBeside) continue;
		Best = I;
		OutBeside = Beside;
		OutDeep = Ravines[I].Deep(Along);
	}
	return Best;
}

bool FDuckRegion::LayFloor(FRavine& Ravine, const FRavine* From) const
{
	using namespace DuckRegionGen;
	constexpr double Grade = .46;
	const double Length = Ravine.Length();
	const int32 Num = FMath::CeilToInt32(Length / FRavine::Stride) + 1;
	TArray<double> Land;
	FVector2D Way;
	for (int32 I = 0; I < Num; ++I)
	{
		const double Along = FMath::Min(I * FRavine::Stride, Length);
		const FVector2D XY = Ravine.At(Along, Way);
		Land.Add(Corridor(XY, true).Elevation);
		double Z = FMath::Max(Land.Last() - Ravine.Deep(Along), FMath::Min(Land.Last(), 20.));
		if (From)
		{
			double There, Side;
			if (From->Distance(XY, There, Side) < From->Width(There, Side)) Z = From->FloorAt(There);
		}
		Ravine.Floor.Add(Z);
	}
	// Where the land falls too fast the ravine lies deeper before
	for (int32 I = 1; I < Num; ++I) Ravine.Floor[I] = FMath::Min(Ravine.Floor[I], Ravine.Floor[I - 1] + Grade * FRavine::Stride);
	for (int32 I = Num - 2; I >= 0; --I) Ravine.Floor[I] = FMath::Min(Ravine.Floor[I], Ravine.Floor[I + 1] + Grade * FRavine::Stride);
	for (double& Z : Ravine.Floor) Z = FMath::RoundToDouble(Z);
	// At the ends the land itself must not be steeper than a ramp
	for (int32 I = 0; I < Num; ++I)
	{
		const double Deep = Ravine.Deep(FMath::Min(I * FRavine::Stride, Length));
		if (Deep < 260. && Ravine.Floor[I] < Land[I] - Deep - 25.) return false;
	}
	// Land on both sides, or it is a terrace and no ravine
	for (double Along = From ? From->Half + 600. : 0.; Along <= Length; Along += 600.)
	{
		const FVector2D XY = Ravine.At(Along, Way), Aside(-Way.Y, Way.X);
		const double Least = Ravine.FloorAt(Along) + FMath::Min(500., .8 * Ravine.Deep(Along)) - 60.;
		for (const double Side : {1., -1.}) if (Corridor(XY + Aside * Side * (Ravine.Width(Along, Side) + 550.), true).Elevation < Least) return false;
	}
	return Ravine.Floor.Last() > Land.Last() - 40. && (From || Ravine.Floor[0] > Land[0] - 40.) && FMath::Min(Ravine.Floor) >= 10.;
}

bool FDuckRegion::IsPassable(const FRavine& Ravine) const
{
	const double Length = Ravine.Length();
	FVector2D Way;
	float Last = Sample(Height, Ravine.At(0., Way));
	for (double Along = 0.; Along <= Length; Along += 100.)
	{
		const FVector2D XY = Ravine.At(Along, Way);
		const float Z = Sample(Height, XY);
		if (!IsReachable(XY) || FMath::Abs(Z - Last) > 75.f) return false;
		Last = Z;
	}
	return true;
}

void FDuckRegion::DropRavine(int32 Index)
{
	// Its side way goes with it, and so do the bridges
	do
	{
		const FRavine Gone = Ravines[Index];
		Ravines.RemoveAt(Index);
		Carried.RemoveAll([&](const FDeck& Bridge)
		{
			double Along, Side;
			return Gone.Distance(FVector2D(Bridge.A + Bridge.B) * .5, Along, Side) < Gone.Half + 200.;
		});
	}
	while (Ravines.IsValidIndex(Index) && Ravines[Index].bSide);
}

bool FDuckRegion::PlanBridges(FRavine& Ravine, int32 Most, FRandomStream& Rng)
{
	using namespace DuckRegionGen;
	const double Length = Ravine.Length(), First = .92 * Ravine.Ramp, Last = Length - First;
	const double Phase = Rng.FRand();
	int32 Num = 0;
	for (int32 Try = 0; Try < 14 && Num < Most; ++Try)
	{
		const double Along = FMath::RoundToDouble(FMath::Lerp(First, Last, FMath::Frac(Phase + Try * .381966)));
		const double Skew = Rng.FRandRange(-15.f, 15.f);
		const double Broad = Rng.FRandRange(400.f, 540.f);
		const double Bow = Rng.FRandRange(110.f, 200.f);
		if (Ravine.Narrows.ContainsByPredicate([=](double Other) { return FMath::Abs(Other - Along) < 3000.; })) continue;
		Ravine.Narrows.Add(Along);
		FVector2D Way;
		const FVector2D Mid = Ravine.At(Along, Way), Across = FVector2D(-Way.Y, Way.X).GetRotated(Skew);
		FDeck Deck;
		Deck.Kind = EDeck::Land;
		Deck.Half = FMath::RoundToDouble(Broad);
		Deck.Bow = FMath::RoundToDouble(Bow);
		const FVector2D A = Snap(Mid - Across * (Ravine.Width(Along, -1.) + Wall + Bearing)), B = Snap(Mid + Across * (Ravine.Width(Along, 1.) + Wall + Bearing));
		const double Far = FVector2D::Distance(A, B), Floor = Ravine.FloorAt(Along);
		double Low = Corridor(A, true).Elevation + 60., High = Corridor(B, true).Elevation + 60.;
		// The land at both ends gives in to the bridge, but not without limit
		const double Even = .5 * (Low + High), Lean = FMath::Clamp(High - Low, -.2 * Far, .2 * Far);
		bool bFits = FMath::Abs(High - Low) < .2 * Far + 420. && Even + Deck.Bow - 480. - Floor > 370.;
		for (const FVector2D& End : {A, B}) bFits = bFits && FreeGround(End) > 150. && FreeGround(End + (End - Mid).GetSafeNormal() * 700.) > -150.;
		if (!bFits)
		{
			Ravine.Narrows.Pop();
			continue;
		}
		Deck.A = FVector(A, FMath::RoundToDouble(Even - .5 * Lean));
		Deck.B = FVector(B, FMath::RoundToDouble(Even + .5 * Lean));
		Carried.Add(Deck);
		++Num;
	}
	return Num > 0;
}

void FDuckRegion::SinkRoad(const FDuckPlan& Plan)
{
	using namespace DuckRegionGen;
	FRandomStream Rng(int32(Hash(Seed, Chapter, 6151) & MAX_int32));
	const double Wide = Rng.FRandRange(860.f, 1020.f);
	const int32 First = Rng.RandRange(0, Links.Num() - 1);
	const bool bWanted = Rng.FRand() < .7f;
	if (!bWanted) return;
	auto IsLong = [this](int32 I) { return FVector::Dist2D(Hubs[Links[I].X], Hubs[Links[I].Y]) > 8200.; };
	int32 Long = 0;	// an arch over a road needs one as well
	for (int32 I = 0; I < Links.Num(); ++I) Long += I != FirstLink && !Plan.Tunnels.Contains(I) && IsLong(I);
	if (Long < 1 + Plan.Arches) return;
	for (int32 Step = 0; Step < Links.Num(); ++Step)
	{
		const int32 Link = (First + Step) % Links.Num();
		const FIntPoint& Ends = Links[Link];
		// The first roads show nothing special, and tunnels have a hill of their own
		if (Ends.X == 0 || Ends.Y == 0 || Plan.Tunnels.Contains(Link)) continue;
		const FVector2D A(Hubs[Ends.X]), B(Hubs[Ends.Y]);
		const double Length = FVector2D::Distance(A, B) - 2. * 1500.;
		const double Low = FMath::Min(Hubs[Ends.X].Z, Hubs[Ends.Y].Z) + .25 * FMath::Abs(Hubs[Ends.X].Z - Hubs[Ends.Y].Z);
		FRavine Ravine;
		Ravine.Link = Link;
		Ravine.Half = FMath::RoundToDouble(Wide);
		// Roads go down more gently than wild ravines
		Ravine.Depth = FMath::RoundToDouble(FMath::Min3(Low - 20., (Length - 1500.) / 6.2, 950.));
		if (Ravine.Depth < 680. || FMath::Abs(Hubs[Ends.X].Z - Hubs[Ends.Y].Z) > .14 * Length) continue;
		Ravine.Ramp = FMath::RoundToDouble(Ravine.Depth * 3.1);
		const FVector2D Way = (B - A).GetSafeNormal();
		Ravine.Line = {Snap(A + Way * 1500.), Snap(B - Way * 1500.)};
		bool bFree = true;
		for (double Along = 700.; Along < Length - 600. && bFree; Along += 500.)
		{
			const FVector2D P = Ravine.Line[0] + Way * Along;
			const double Need = Ravine.Half * 1.2 + Wall * FMath::Min(1., Ravine.Deep(Along) / 500.) + 250.;
			for (int32 I = 0; I < Links.Num(); ++I)
			{
				if (I != Link) bFree &= SegmentDistance(P, FVector2D(Hubs[Links[I].X]), FVector2D(Hubs[Links[I].Y])) > Need + 500.;
				if (I != Link && Plan.Tunnels.Contains(I)) bFree &= FVector2D::Distance(P, FVector2D(Hubs[Links[I].X] + Hubs[Links[I].Y]) * .5) > Need + 4300.;
			}
			for (int32 I = 0; I < Hubs.Num(); ++I) if (I != Ends.X && I != Ends.Y) bFree &= FVector2D::Distance(P, FVector2D(Hubs[I])) > Need + HubLevel;
			for (const FDuckPlan::FHill& Hill : Plan.Hills) bFree &= FVector2D::Distance(P, Hill.At) > Need + FDuckPlan::Extent(Hill.Radius, Hill.Rise);
			for (const FDuckPlan::FIsle& Isle : Plan.Isles) bFree &= FVector2D::Distance(P, Isle.At) > Need + 500.;
			for (const FZone& Zone : Zones) bFree &= Zone.Distance(P) > Need + 700.;
			bFree &= Inland(P) > 2100. + Need;
		}
		if (!bFree || !LayFloor(Ravine, nullptr) || !PlanBridges(Ravine, Length - 2. * Ravine.Ramp > 3400. ? 2 : 1, Rng)) continue;
		Ravines.Add(Ravine);
		return;
	}
}

void FDuckRegion::CutRavines(int32 Most)
{
	using namespace DuckRegionGen;
	FRandomStream Rng(int32(Hash(Seed, Chapter, 7331) & MAX_int32));
	auto Free = [this](const FVector2D& P)
	{
		double Out = FMath::Min(FreeGround(P), Inland(P) - 2400.);	// the rim of the world is ragged
		for (const FZone& Zone : Zones) Out = FMath::Min(Out, Zone.Distance(P) - (Zone.Kind == EZone::Flat ? 300. : 900.));	// so are drops and ridges
		for (const FCave& Cave : Caves)
		{
			FVector2D Way;
			const FVector2D A = AlongLink(Cave.Link, Cave.From, Way), B = AlongLink(Cave.Link, Cave.To, Way);
			Out = FMath::Min(Out, SegmentDistance(P, A, B) - (Cave.bArch ? 2200. : 3500.));
		}
		for (const FHill& Hill : Hills) Out = FMath::Min(Out, FVector2D::Distance(P, Hill.At) - FDuckPlan::Extent(Hill.Radius, Hill.Rise) - 250.);
		return Out;
	};
	constexpr double Stride = 1200.;
	/** Walks on from a point where the country is widest, never turning sharply */
	auto Grow = [&](TArray<FVector2D>& Line, double Heading, double Bend, double Need, int32 Steps)
	{
		for (int32 I = 0; I < Steps; ++I)
		{
			double Best = -MAX_dbl, Next = Heading;
			for (const double Turn : {0., 12., -12., 24., -24.})
			{
				const double Room = Free(Line.Last() + WayOf(Heading + Turn) * Stride);
				const double Score = FMath::Min(Room, Need + 700.) - 16. * FMath::Abs(Turn - Bend);
				if (Room < Need || Score <= Best) continue;
				Best = Score;
				Next = Heading + Turn;
			}
			if (Best == -MAX_dbl) break;
			Heading = Next;
			Line.Add(Snap(Line.Last() + WayOf(Heading) * Stride));
			if (I % 3 == 2) Bend = -Bend;
		}
		// The way out may be narrower: there are no walls any more
		for (int32 I = 0; I < 2; ++I)
		{
			const FVector2D P = Snap(Line.Last() + WayOf(Heading) * Stride * .6);
			if (Free(P) < 600.) break;
			Line.Add(P);
		}
	};
	auto Lowest = [this](const FRavine& Ravine)
	{
		double Low = MAX_dbl;
		FVector2D Way;
		const double Length = Ravine.Length();
		for (double Along = .22 * Length; Along <= .79 * Length; Along += 600.) Low = FMath::Min(Low, Corridor(Ravine.At(Along, Way), true).Elevation);
		return Low;
	};
	auto Round = [](TArray<FVector2D>& Line)
	{
		TArray<FVector2D> Soft = {Line[0]};
		for (int32 I = 1; I + 1 < Line.Num(); ++I)
		{
			Soft.Add(Snap(FMath::Lerp(Line[I], Line[I - 1], .27)));
			Soft.Add(Snap(FMath::Lerp(Line[I], Line[I + 1], .27)));
		}
		Soft.Add(Line.Last());
		Line = MoveTemp(Soft);
	};

	while (Ravines.Num() < Most)
	{
		FRavine Best;
		double Finest = 0.;
		// An arm of land is narrow
		for (int32 Try = 0; Try < (Coast.IsEmpty() ? 110 : 260); ++Try)
		{
			const FVector2D Mid = Snap(PickLand(Rng, Coast.IsEmpty() ? 5600. : 4000.));
			const double Heading = 360. * Rng.FRand();
			const double Bend = Rng.FRand() < .5f ? 12. : -12.;
			const double Wide = Rng.FRand();
			FRavine New;
			New.Half = FMath::RoundToDouble(560. + 300. * Wide * Wide);
			const double Need = New.Half * 1.2 + Wall + 120.;
			if (Free(Mid) < Need) continue;
			TArray<FVector2D> Back = {Mid};
			New.Line = {Mid};
			Grow(Back, Heading + 180., -Bend, Need, 5);
			Grow(New.Line, Heading, Bend, Need, 5);
			for (int32 I = 1; I < Back.Num(); ++I) New.Line.Insert(Back[I], 0);
			const double Length = New.Length();
			if (Length < 5400.) continue;
			New.Depth = FMath::RoundToDouble(FMath::Min3(Lowest(New) - 20., (Length - 1600.) / (2. * Descent), 1050.));
			const double Score = FMath::Min(Length, 11500.) + 6. * New.Depth;
			if (New.Depth < 690. || Score <= Finest) continue;
			New.Ramp = FMath::RoundToDouble(New.Depth * Descent);
			if (!LayFloor(New, nullptr)) continue;
			New.Floor.Reset();
			Finest = Score;
			Best = MoveTemp(New);
		}
		if (Finest <= 0.) break;
		Round(Best.Line);
		Best.Ramp = FMath::RoundToDouble(Best.Depth * Descent);
		const double Length = Best.Length();
		if (!LayFloor(Best, nullptr) || !PlanBridges(Best, Length - 2. * Best.Ramp > 3000. ? 2 : 1, Rng)) break;
		// A second way out half way along, where the country has room for one
		FRavine Way;
		for (int32 Try = 0; Try < 24 && Way.Line.Num() == 0; ++Try)
		{
			const double Along = FMath::Lerp(.3, .7, double(Rng.FRand())) * Length;
			const double Side = Rng.FRand() < .5f ? 1. : -1.;
			const double Slant = Rng.FRandRange(48.f, 82.f);
			if (Best.Narrows.ContainsByPredicate([=](double Narrow) { return FMath::Abs(Narrow - Along) < 1900.; })) continue;
			FVector2D Ahead;
			const FVector2D From = Snap(Best.At(Along, Ahead));
			Way.Half = 500.;
			Way.Depth = FMath::RoundToDouble(Best.Deep(Along));
			Way.Ramp = FMath::RoundToDouble(Way.Depth * Descent);
			Way.bSide = true;
			Way.Line = {From, Snap(From + Ahead.GetRotated(Side * Slant) * (Best.Half + 700.))};
			const double Heading = AngleOf(Way.Line[1] - From);
			if (Free(Way.Line[1]) > 1000.) Grow(Way.Line, Heading, 0., 1000., 2);
			if (Way.Length() < Best.Half + .9 * Way.Ramp) Way.Line.Reset();
			else
			{
				Way.Ramp = FMath::RoundToDouble(FMath::Min(Way.Ramp, Way.Length() - Best.Half));
				Way.Floor.Reset();
				// It joins the ravine at the height that has already
				if (!LayFloor(Way, &Best) || Way.Floor[0] < Best.FloorAt(Along) - 5.) Way.Line.Reset();
			}
		}
		Ravines.Add(Best);
		if (Way.Line.Num()) { Ravines.Add(Way); ++Most; }
	}
}

double FDuckRegion::FBlock::Distance(const FVector2D& XY, double& OutAlong) const
{
	const FVector2D From = XY - At;
	const double Along = From | Way, X = FMath::Abs(Along);
	const double Y = (Way ^ From) * Hand[Along < 0. ? 1 : 0];
	const double Turn = Half + 190. + .5 * Wide;	// the middle of the path, where it goes around the end
	const double Past = X - Reach;
	if (Past > 0.)
	{
		OutAlong = Reach - First + (UE_DOUBLE_HALF_PI - FMath::Atan2(Y, Past)) * Turn;
		return FMath::Sqrt(Past * Past + Y * Y) - Half;
	}
	OutAlong = Y > 0. ? X - First : Reach - First + UE_DOUBLE_PI * Turn - Past;
	return FMath::Abs(Y) - Half;
}

void FDuckRegion::RaiseBlocks(const FDuckPlan& Plan)
{
	Blocks.Reset();
	for (const FDuckPlan::FBlock& Drawn : Plan.Blocks)
	{
		FBlock Block;
		Block.At = FVector2D(FMath::RoundToDouble((Drawn.A.X + Drawn.B.X) * .5), FMath::RoundToDouble((Drawn.A.Y + Drawn.B.Y) * .5));
		Block.Way = (Drawn.B - Drawn.A).GetSafeNormal();
		Block.Reach = FMath::RoundToDouble(FVector2D::Distance(Drawn.A, Drawn.B) * .5);
		Block.Half = Drawn.Half;
		Block.Rise = Drawn.Rise;
		Block.Base = FMath::RoundToDouble(Corridor(Block.At).Elevation);
		for (int32 K = 0; K < 2; ++K) Block.Hand[K] = DuckRegionGen::Hash01(int32(Block.At.X), K, Seed + 31) < .5 ? -1. : 1.;
		Blocks.Add(Block);
	}
}

void FDuckRegion::CutPasses()
{
	using namespace DuckRegionGen;
	for (const FBlock& Block : Blocks)
	{
		const FVector2D Through(-Block.Way.Y, Block.Way.X);
		FRavine Pass;
		Pass.bPass = true;
		Pass.Line = {Snap(Block.At - Through * (Block.Half + 400.)), Snap(Block.At + Through * (Block.Half + 400.))};
		Pass.Half = 600.;
		Pass.Ramp = 300.;
		Pass.Depth = Block.Rise;
		const double Mid = FMath::RoundToDouble(Pass.Length() * .5);
		Pass.Floor.Init(Block.Base, FMath::CeilToInt32(Pass.Length() / FRavine::Stride) + 1);
		Pass.Narrows.Add(Mid);
		// The roof is as wide as the block is thick
		FDeck Roof;
		Roof.Kind = EDeck::Land;
		Roof.Half = FMath::Min(Block.Half - 160., 1250.);
		Roof.Bow = 60.;
		Roof.bLevel = true;
		Roof.A = FVector(Snap(Block.At - Block.Way * (Pass.Width(Mid, 1.) + Wall + Bearing)), Block.Base + Block.Rise);
		Roof.B = FVector(Snap(Block.At + Block.Way * (Pass.Width(Mid, -1.) + Wall + Bearing)), Block.Base + Block.Rise);
		Carried.Add(Roof);
		Ravines.Add(Pass);
	}
}

double FDuckRegion::OnBlocks(const FVector2D& XY, double Z, double ToRoad) const
{
	using namespace DuckRegionGen;
	for (const FBlock& Block : Blocks)
	{
		double Along;
		const double Away = Block.Distance(XY, Along);
		if (Away > FBlock::Skirt + 400.) continue;
		// A road that comes close keeps its own height
		Z = FMath::Lerp(Z, Block.Base, Smooth(FBlock::Skirt + 400., FBlock::Skirt - 100., Away) * Smooth(420., 1250., ToRoad));
		const double Rough = Away + 50. * Noise(XY / 430. + Shift[2]), Full = Block.Length();
		const double Path = FMath::Clamp(Along * FBlock::Grade, 0., Block.Rise) * Smooth(Full + 160., Full, Along);
		if (Rough < 190.) Z += FMath::Lerp(Path, Block.Rise, Smooth(190., -60., Rough));
		else Z += Path * Smooth(FBlock::Wide + 440., FBlock::Wide + 190., Rough);
	}
	return Z;
}

double FDuckRegion::Carve(const FVector2D& XY, double Z) const
{
	using namespace DuckRegionGen;
	if (Ravines.IsEmpty()) return Z;
	for (const FDeck& Bridge : Carried)
	{
		if (Bridge.bLevel) continue;
		const FVector2D A(Bridge.A), Way = FVector2D(Bridge.B) - A;
		const double Length = Way.Size(), Along = ((XY - A) | Way) / Length, Aside = FMath::Abs((XY - A) ^ Way) / Length;
		const double Beyond = FMath::Max(-Along, Along - Length);
		if (Beyond > 1300. || Aside > Bridge.Half + 900.) continue;
		Z = FMath::Lerp(Z, FMath::Lerp(Bridge.A.Z, Bridge.B.Z, FMath::Clamp(Along / Length, 0., 1.)), Smooth(1300., 100., Beyond) * Smooth(Bridge.Half + 900., Bridge.Half + 220., Aside));
	}
	const double Rim = Z;
	for (const FRavine& Ravine : Ravines)
	{
		double Along, Side;
		const double Away = Ravine.Distance(XY, Along, Side);
		if (Away > Ravine.Half * 1.35 + 1500.) continue;
		const double Deep = Ravine.Deep(Along);
		if (Deep <= 0.) continue;
		double Close = 0.;
		for (const double Narrow : Ravine.Narrows) Close = FMath::Max(Close, Smooth(1300., 700., FMath::Abs(Along - Narrow)));
		const double Beside = Away - Ravine.Width(Along, Side) + 75. * Noise(XY / 430. + Shift[2]);
		// Here and there the wall steps back half way up
		const double Shelf = Ravine.bPass ? 0. : (1. - Close) * FMath::Clamp(1100. * Noise(FVector2D(Along / 1700., Side * 4.7 + Ravine.Line[0].Y * .0011)) - 60., 0., 480.);
		const double Up = .52 * Smooth(-40., 190., Beside) + .48 * Smooth(190. + Shelf, Wall + Shelf, Beside);
		if (Up >= 1.) continue;
		const double Floor = Ravine.FloorAt(Along) + 45. * Noise(XY / 1300. + Shift[4]) + .1 * Deep * Smooth(-420., 0., Beside);
		Z = FMath::Min(Z, FMath::Lerp(Rim, FMath::Min(Rim, Floor), (1. - Up) * Smooth(0., 160., Deep)));
	}
	return Z;
}

double FDuckRegion::Relief(const FVector2D& XY, double Elevation) const
{
	using namespace DuckRegionGen;
	TArray<double, TInlineAllocator<24>> Away;
	const double Near = PlaceDistances(XY, Away);
	const double Long = Noise(XY / 4300. + Shift[3]);
	const double Roll = Chapter == 1 ? 1. : .75;
	double Sum = 0., Weight = 0.;
	for (int32 I = 0; I < Places.Num(); ++I)
	{
		// Neighbours blend over some twenty steps
		const double W = Smooth(2300., 0., Away[I] - Near);
		if (W <= 0.) continue;
		const FPlace& Place = Places[I];
		const FVector2D From = XY - Place.Heart, Own(Place.Seed % 101 + .23, Place.Seed % 89 + .71);
		const double R = From.Size(), Size = FMath::Min(Place.Room, 3100.);
		const double Ragged = Size * (1. + .3 * Noise(From / 1700. + Own));
		double Z = Roll * 230. * Long;
		switch (Place.Kind)
		{
		case EPlace::Wood:
			Z = Roll * (170. * Noise(XY / 2700. + Shift[3]) + 85. * Noise(XY / 1500. + Shift[5]));
			break;
		case EPlace::Stone:
			if (Size > 1600.)
			{
				// Beds of rock that tilt out of the ground: up the back anyone walks, at the front they break off in steps
				const FVector2D Tilt = From.GetRotated(-Place.Tilt);
				const int32 Beds = Size > 2300. ? 3 : 2;
				const double Tall = Beds * 290., Into = 1. - FVector2D(Tilt.X / (Size * .95), Tilt.Y / (Size * .8)).Size() + .22 * Noise(From / 1500. + Own);
				const double Back = Tall * FMath::Clamp((Tilt.X + .72 * Size) / (1.12 * Size), 0., 1.);
				double Steps = 0.;
				for (int32 K = 0; K < Beds; ++K) Steps += 290. * Smooth(0., 210., Into * Size * .85 - K * (520. + 240. * Noise(From / 1900. - Own)));
				Z = .5 * Z + FMath::Min(Back, Steps);
			}
			break;
		case EPlace::Ruin:
			// Levelled long ago
			if (Size > 900.) Z = FMath::Lerp(Z, FMath::Clamp(Place.Level + 70. - Elevation, -420., 420.), Smooth(Ragged, .62 * Ragged, R));
			break;
		case EPlace::Hollow:
			if (Size > 1650.)
			{
				// One dell. Rock stands over it on the far side, elsewhere the ground runs down gently.
				const double Deep = FMath::Clamp(.25 * Size, 400., FMath::Clamp(Place.Level - 60., 400., 700.));
				const double Bluff = Smooth(.1, .75, (From / FMath::Max(R, 1.)) | WayOf(Place.Tilt));
				const double Rim = FMath::Lerp(1., .72, Bluff) * Ragged;
				Z = .5 * Z - Deep * Smooth(Rim, FMath::Lerp(.2, .52, Bluff) * Ragged, R) + 90. * Bluff * Smooth(1.25 * Rim, Rim, R);
			}
			break;
		default: break;
		}
		Sum += W * Z;
		Weight += W;
	}
	return Weight > 0. ? Sum / Weight : 0.;
}
