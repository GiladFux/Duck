#include "Stage/DuckRegion.h"
#include "Stage/DuckRegionPlan.h"
#include "Stage/DuckWorldBuilder.h"

/*
 * The great forms of an invented land, below everything else: how high the country lies, where it breaks off and where it
 * slopes. Each stage has one kind of country, whatever the seed:
 *
 *   1 Gilded Highlands	broad green steps, one above the other, with long cliffs between them
 *   2 Frostbound Mire	deep winding valleys between high tables of rock
 *   3 Moonlit Cliffs	every island a stack: a bluff over the middle, a shelf below it
 *   4 Ashen Caldera	craters with stepped walls, and rims to walk along
 *   5 Obsidian Spire	the fortress has terraces of its own (Corridor)
 *
 * The land rises in levels of FLay::Tier. Between two levels there is a cliff here, ledges for whoever can jump twice there,
 * and a slope for everyone a little further on. Roads cut through all of it, and CutRamps opens what is still closed.
 * Everything is continuous: compilers that disagree in the last bit still build the same ground.
 */
namespace DuckLay
{
	using namespace DuckRegionGen;
	constexpr double Edge = .1;		// share of a level that its cliff takes
	constexpr double Lean = .15;	// how much a level itself climbs, in shares of its height
	constexpr double RampHalf = 520.;
	constexpr double RampGrade = .44;
	constexpr double CourtHalf = 1650.;	// a court of the city keeps this much to all four sides

	/** Where the foot of a cliff lies within its level decides how high the ground is there */
	double Cliff(double F) { return F < 1. - Edge ? Lean * F / (1. - Edge) : FMath::Lerp(Lean, 1., Smooth(1. - Edge, 1., F)); }
	/** The other way round */
	double Under(double Z) { return Z < Lean ? (1. - Edge) * Z / Lean : 1. - Edge + Edge * (Z - Lean) / (1. - Lean); }
	/** As far as the ground may have left a given height at this distance from it */
	double Give(double Away, double Hard) { return FMath::Max(0., Away) * FMath::Lerp(.36, 4.2, Hard); }
}

void FDuckRegion::DrawLay()
{
	using namespace DuckLay;
	Lay = FLay();
	Ramps.Reset();
	Plots.Reset();
	if (!bWild || Chapter == 5) return;
	FRandomStream Rng(int32(Hash(Seed, Chapter, 9973) & MAX_int32));
	static constexpr double Ranges[] = {8050., 8580., 1., 8100.}, Tiers[] = {1150., 1430., 950., 900.};
	Lay.Range = Ranges[Chapter - 1];
	Lay.Tier = Tiers[Chapter - 1];
	for (FVector2D& Off : Lay.Off)
	{
		Off.X = FMath::RoundToDouble(Rng.FRandRange(0.f, 25000.f)) / 128.;
		Off.Y = FMath::RoundToDouble(Rng.FRandRange(0.f, 25000.f)) / 128.;
	}
	if (Chapter != 4) return;
	// A lake of lava lies in a crater. The others are cold.
	for (const FZone& Zone : Zones) if (Zone.Kind == EZone::Deep && FVector2D::Distance(Zone.A, Zone.B) < 2500. && Lay.Craters.Num() < 1) Lay.Craters.Add({(Zone.A + Zone.B) * .5, (Zone.A + Zone.B) * .5, Zone.Radius + 4600.});
	for (int32 Try = 0; Try < 60 && Lay.Craters.Num() < 3; ++Try)
	{
		const double Radius = FMath::RoundToDouble(Lay.Craters.Num() < 2 ? Rng.FRandRange(6800.f, 8600.f) : Rng.FRandRange(5200.f, 6800.f));
		const FVector2D XY = PickLand(Rng, 3500.);
		if (Lay.Craters.ContainsByPredicate([&](const FZone& Other) { return FVector2D::Distance(XY, Other.A) < .92 * (Radius + Other.Radius); })) continue;
		const FVector2D At(FMath::RoundToDouble(XY.X), FMath::RoundToDouble(XY.Y));
		Lay.Craters.Add({At, At, Radius});
	}
}

/**
 * The great climb. A land that only rolls feels flat however high its hills are: whoever walks up comes down again at once.
 * So every land rises as a whole, from one end to the other, up the flank of a mountain or around a summit, and what has
 * been climbed stays below for the rest of the way.
 */
void FDuckRegion::RaiseHubs(const FDuckPlan& Plan, const TArray<double>& Grade)
{
	using namespace DuckLay;
	const int32 Num = Hubs.Num();
	FRandomStream Rng(int32(Hash(Seed, Chapter, 9041) & MAX_int32));
	const double Pick = Rng.FRand();
	const int32 Lot = Rng.RandRange(0, 2);
	const FVector2D Tilt = WayOf(Rng.RandRange(0, 359));
	int32 Tip = 0;	// one end of the land
	for (int32 I = 1; I < Num; ++I) if (PathLength(I, 0) > PathLength(Tip, 0)) Tip = I;
	int32 Summit = 0;
	double Deep = -MAX_dbl;
	for (int32 I = 0; I < Num; ++I)
	{
		// Somewhere in the middle of the land
		const double In = FMath::Min(Inland(FVector2D(Hubs[I])), 9000.) + 6000. * Hash01(I, 3, Seed) * Pick;
		if (In > Deep) { Deep = In; Summit = I; }
	}
	const bool bLevels = Lay.Range > 0. && Chapter != 3;
	const double Tier = bLevels ? Lay.Tier : 50., Range = bLevels ? Lay.Range : Chapter == 3 ? 7000. : 6300.;
	// Several clearings share a plateau, and the next one lies two or three levels higher
	const int32 Step = !bLevels ? 1 : Chapter == 4 ? 3 : 2;
	TArray<int32> Best;
	// If short roads keep the land low one way, it climbs another way
	for (int32 Try = 0; Try < 3 && (!Try || FMath::Max(Best) * Tier < .6 * Range); ++Try)
	{
		TArray<double> Up;
		for (int32 I = 0; I < Num; ++I)
		{
			const FVector2D XY(Hubs[I]);
			const int32 Kind = (Lot + Try) % 3;
			Up.Add(Kind == 0 ? PathLength(Tip, I) : Kind == 1 ? -FVector2D::Distance(XY, FVector2D(Hubs[Summit])) : XY | Tilt);
		}
		const double Low = FMath::Min(Up), High = FMath::Max(Up);
		TArray<int32> Level;
		for (int32 I = 0; I < Num; ++I)
		{
			double Z = Range * FMath::RoundToDouble(1000. * (Up[I] - Low) / FMath::Max(1., High - Low)) / 1000. + (Chapter == 4 ? FMath::RoundToDouble(Form(FVector2D(Hubs[I]))) : 0.);
			if (!bLevels) Z += (Hash01(I, 7, Seed) - .5) * 900.;
			int32 L = Step * FMath::RoundToInt32(Z / (Step * Tier));
			const double Odd = Hash01(I, 8, Seed);
			// Rows of isles hang from a height, a lake lies in a basin
			if (Plan.Held.Contains(I)) L += Chapter == 4 ? 1 : -1;
			else if (bLevels && Odd < .24) L += Odd < .12 ? 1 : -1;
			Level.Add(L);
		}
		// Higher than what lies below its isles
		for (const FDuckPlan::FSpan& Span : Plan.Spans)
		{
			if (Chapter != 4 || Span.A.Kind != FDuckPlan::FEnd::Hub || Span.B.Kind != FDuckPlan::FEnd::Isle) continue;
			for (int32 I = 0; I < Num; ++I) if (FVector2D::Distance(FVector2D(Hubs[I]), Plan.Isles[Span.B.Index].At) < 8000.) Level[Span.A.Index] = FMath::Max(Level[Span.A.Index], Level[I]);
		}
		const int32 Least = FMath::Min(Level);
		for (int32& L : Level) L -= Least;
		// The higher end of a road that would be too steep comes down
		for (bool bAgain = true; bAgain;)
		{
			bAgain = false;
			for (int32 I = 0; I < Links.Num(); ++I)
			{
				const FIntPoint& L = Links[I];
				const double Run = FVector::Dist2D(Hubs[L.X], Hubs[L.Y]) - 2. * HubPad;
				// A short road may be a little steeper, or both its ends stay on one level
				const int32 Most = FMath::Max(Grade[I] >= WildGrade && ShortGrade * Run >= Tier ? 1 : 0, FMath::FloorToInt32(Grade[I] * Run / Tier));
				for (const FIntPoint& End : {L, FIntPoint(L.Y, L.X)})
				{
					if (Level[End.X] <= Level[End.Y] + Most) continue;
					Level[End.X] = Level[End.Y] + Most;
					bAgain = true;
				}
			}
		}
		if (Best.IsEmpty() || FMath::Max(Level) > FMath::Max(Best)) Best = MoveTemp(Level);
	}
	for (int32 I = 0; I < Num; ++I) Hubs[I].Z = bLevels ? LowestLand(Chapter) + (Best[I] + .07) * Tier : 110. + Best[I] * Tier;
}

/** What the country does around the height of its clearings: up and down by a level or so, in the way of its stage */
double FDuckRegion::Form(const FVector2D& XY) const
{
	using namespace DuckLay;
	const double Broad = Noise(XY / 17000. + Lay.Off[0]), Fine = Noise(XY / 6700. + Lay.Off[1]);
	double Z = 0.;
	switch (Chapter)
	{
	case 1:
		Z = .19 * Broad + .07 * Fine;
		break;
	case 2:
	{
		// Valleys follow the lines where broad noise is zero: they wind, fork and never end in the open
		const double Valley = FMath::Abs(Noise(XY / 15500. + Lay.Off[0]) + .16 * Fine);
		Z = .27 * Smooth(.02, .16, Valley) - .2 + .08 * Fine;
		break;
	}
	case 4:
	{
		Z = .16 * Broad + .07 * Fine;
		for (const FZone& Crater : Lay.Craters)
		{
			const double T = (FVector2D::Distance(XY, Crater.A) + 1500. * Noise(XY / 4600. + Lay.Off[2])) / Crater.Radius;
			// As deep as its walls can still be climbed
			const double Deep = FMath::Min(.33 * Crater.Radius, 2700.) / Lay.Range;
			const double Fall = T < 1. ? 1. - FMath::Clamp((T - .34) / .66, 0., 1.) : .4 * Smooth(1., 1.75, T);
			Z = FMath::Lerp(Z, .1 - Deep * Fall, Smooth(1.75, 1.15, T));
		}
		break;
	}
	default: break;
	}
	return Z * Lay.Range;
}

void FDuckRegion::FitLay()
{
	// The land passes through the clearings, wherever those had to go
	Lay.Pull.Reset();
	if (Lay.Range <= 0. || Chapter == 3) return;
	const double Low = DuckRegionGen::LowestLand(Chapter);
	for (const FVector& Hub : Hubs)
	{
		const double Level = (Hub.Z - Low) / Lay.Tier, Layer = FMath::FloorToDouble(Level);
		Lay.Pull.Add(FMath::RoundToDouble((Layer + DuckLay::Under(Level - Layer)) * Lay.Tier - Form(FVector2D(Hub))));
	}
}

double FDuckRegion::Hardness(const FVector2D& XY) const
{
	using namespace DuckLay;
	static constexpr double Bias[] = {.10, .16, .05, .14};
	return 1.5 * Noise(XY / 5600. + Lay.Off[3]) + .4 * Noise(XY / 1900. + Lay.Off[4]) + Bias[Chapter - 1];
}

double FDuckRegion::Stepped(double Z, double Hard) const
{
	using namespace DuckLay;
	const double H = Z / Lay.Tier, Layer = FMath::FloorToDouble(H), F = H - Layer;
	const int32 Ledges = FMath::RoundToInt32(Lay.Tier / LedgeRise);
	const double K = FMath::FloorToDouble(F * Ledges);
	const double Ledge = (K + Smooth(.84, 1., F * Ledges - K)) / Ledges;
	return (Layer + FMath::Lerp(FMath::Lerp(F, Ledge, Smooth(-.19, -.13, Hard)), Cliff(F), Smooth(0., .06, Hard))) * Lay.Tier;
}

double FDuckRegion::OnLay(const FVector2D& XY, const FCorridor& C, bool bSoft) const
{
	using namespace DuckLay;
	const double Low = LowestLand(Chapter), Hard = Hardness(XY);
	// Slopes here, walls there
	const double Wall = bSoft ? 0. : Smooth(-.24, -.10, Hard);
	double Z = 0.;
	if (Chapter == 3) Z = C.Elevation + Stack(XY, C, Hard);
	else
	{
		double Sum = 0., Weight = 0.;
		for (int32 I = 0; I < Lay.Pull.Num(); ++I)
		{
			const double D2 = FVector2D::DistSquared(XY, FVector2D(Hubs[I])) + FMath::Square(1500.);
			const double W = 1. / (D2 * D2);	// broad levels, with the climb between them
			Sum += W * Lay.Pull[I];
			Weight += W;
		}
		const double Raw = FMath::Max(0., Form(XY) + (Weight > 0. ? Sum / Weight : 0.));
		// Cliffs do not run as straight as the levels do
		Z = Low + (bSoft ? Raw : Stepped(FMath::Max(0., Raw + 110. * Noise(XY / 1250. + Lay.Off[2]) + 45. * Noise(XY / 480. + Lay.Off[1])), Hard));
	}
	for (const FZone& Dip : Lay.Dips) Z = FMath::Min(Z, Dip.Level + Give(Dip.Distance(XY), Wall));
	// A hill stands on level ground
	for (const FHill& Hill : Hills)
	{
		if (Hill.Radius <= 0. || Hill.On != INDEX_NONE) continue;
		// The country slopes down to where its road starts
		const double Aside = FMath::Abs(FMath::FindDeltaAngleDegrees(Hill.Road + Hill.Wind, AngleOf(XY - Hill.At)));
		const double Room = Give(FVector2D::Distance(XY, Hill.At) - FDuckPlan::Extent(Hill.Radius, Hill.Rise) + 100., Wall * Smooth(35., 75., Aside)), Foot = Hill.Top - Hill.Rise;
		Z = FMath::Clamp(Z, Foot - Room, Foot + Room);
	}
	for (const FBlock& Block : Blocks)
	{
		double Along;
		// Open country in front of the cave, where the paths start as well
		const double Aside = FMath::RadiansToDegrees(FMath::Acos(FMath::Min(1., FMath::Abs(Block.Way ^ (XY - Block.At).GetSafeNormal()))));
		const double Room = Give(Block.Distance(XY, Along) - FBlock::Skirt - 100., Wall * Smooth(40., 75., Aside));
		Z = FMath::Clamp(Z, Block.Base - Room, Block.Base + Room);
	}
	const double Room = Give(FMath::Min(C.Road - 950. - 480. * Noise(XY / 2400. + Lay.Off[1]), C.HubDistance - (C.Hub == 0 || C.Hub == Hubs.Num() - 1 ? 2300. : 1750.)), Wall) * (1. - C.Force);
	return FMath::Clamp(Z, C.Elevation - Room, C.Elevation + Room);
}

double FDuckRegion::Stack(const FVector2D& XY, const FCorridor& C, double Hard) const
{
	using namespace DuckLay;
	// Two of the gaps between the roads: over one of them a bluff, below the other a shelf
	const FVector2D Hub(Hubs[C.Hub]), Local = XY - Hub;
	const double Angle = AngleOf(Local), Turn = 360. * Hash01(C.Hub, 3, Seed);
	double Out = 0.;
	for (int32 K = 0; K < 2; ++K)
	{
		const double Middle = Turn + 180. * K + 50. * Hash01(C.Hub, 4 + K, Seed);
		const double Half = 58. + 22. * Hash01(C.Hub, 6 + K, Seed), Tall = K ? -(600. + 500. * Hash01(C.Hub, 8, Seed)) : 900. + 560. * Hash01(C.Hub, 9, Seed);
		const double Off = FMath::FindDeltaAngleDegrees(Middle, Angle) * (Hash01(C.Hub, 10 + K, Seed) < .5 ? -1. : 1.);
		// Up along the rim on one side, straight down on the other
		const double Along = Smooth(-Half - 34., -Half + 34., Off) * Smooth(Half, Half - 9., Off);
		Out += Tall * Along * Smooth(0., 330., C.HubDistance - 1750. - 260. * Noise(XY / 900. + Lay.Off[2]));
	}
	for (const TPair<int32, double>& Gap : Lay.Gaps)
	{
		if (Gap.Key == C.Hub) Out *= Smooth(13., 26., FMath::Abs(FMath::FindDeltaAngleDegrees(Gap.Value, Angle)));
	}
	return Out;
}

void FDuckRegion::DrawPlots()
{
	using namespace DuckLay;
	// Between the streets of the city every block of houses stands on ground of its own: high above the courts or sunken
	// below them, with stairs along two of its sides
	Plots.Reset();
	if (!bWild || Chapter != 5) return;
	TArray<FPlot> Built;
	for (int32 Y = -4; Y < 4; ++Y)
	{
		for (int32 X = -4; X < 4; ++X)
		{
			FPlot Plot;
			Plot.At = FVector2D(X + .5, Y + .5) * Lattice;
			if (Inland(Plot.At) < 2500.) continue;
			bool bRock = false;
			for (const FCave& Cave : Caves)
			{
				FVector2D Way;
				const FVector2D From = AlongLink(Cave.Link, Cave.From, Way), To = AlongLink(Cave.Link, Cave.To, Way);
				bRock |= SegmentDistance(Plot.At, From, To) < 4900.;
			}
			if (bRock) continue;
			double Corner[4];
			for (int32 C = 0; C < 4; ++C) Corner[C] = Corridor(Plot.At + FVector2D(C & 1 ? 1900. : -1900., C & 2 ? 1900. : -1900.)).Elevation;
			const double Pick = Hash01(X, Y, Seed + 21);
			const double Rise = Pick < .24 ? -640. : Pick < .5 ? 560. : Pick < .8 ? 880. : 1140.;
			const double From = Corner[Hash(X, Y, Seed + 22) & 3];
			Plot.Z = FMath::RoundToDouble(From + Rise < 60. ? From + 560. : From + Rise);
			Plot.bAlongX = (Hash(X, Y, Seed + 23) & 1) != 0;
			for (int32 K = 0; K < 2; ++K)
			{
				// On this side there is a corner at either end. The stair starts at the one that is closer in height.
				auto Of = [&](int32 End) { return Plot.bAlongX ? (End ? 1 : 0) + (K ? 2 : 0) : (End ? 2 : 0) + (K ? 1 : 0); };
				const int32 End = FMath::Abs(Corner[Of(1)] - Plot.Z) < FMath::Abs(Corner[Of(0)] - Plot.Z) - 1. ? 1 : 0;
				Plot.Foot[K] = Corner[Of(End)];
				Plot.Hand[K] = End ? -1. : 1.;
				Plot.bStair[K] = FMath::Abs(Plot.Foot[K] - Plot.Z) <= 1160.;
			}
			Built.Add(Plot);
		}
	}
	Plots = MoveTemp(Built);
}

double FDuckRegion::OnPlot(const FVector2D& XY, double Street) const
{
	using namespace DuckLay;
	for (const FPlot& Plot : Plots)
	{
		const FVector2D P = XY - Plot.At, Q = P.GetAbs();
		if (Q.GetMax() >= 2600.) continue;
		// The courts at its corners stay as they are
		const double Inside = FMath::Min(2600. - Q.GetMax(), FMath::Max(.5 * Lattice - Q.X, .5 * Lattice - Q.Y) - CourtHalf);
		if (Inside <= 0.) return Street;
		double Z = Plot.Z;
		const double Out = Plot.bAlongX ? P.Y : P.X, Along = Plot.bAlongX ? P.X : P.Y;
		const int32 K = Out > 0. ? 1 : 0;
		if (Plot.bStair[K] && FMath::Abs(Out) > 1640.) Z = FMath::Lerp(Plot.Foot[K], Plot.Z, FMath::Clamp((Plot.Hand[K] * Along + .5 * Lattice - CourtHalf) / FMath::Max(400., 2.05 * FMath::Abs(Plot.Z - Plot.Foot[K])), 0., 1.));
		return FMath::Lerp(Street, Z, Smooth(0., 90., Inside));
	}
	return Street;
}

double FDuckRegion::Ramped(const FVector2D& XY, double Z) const
{
	using namespace DuckLay;
	for (const FRamp& Ramp : Ramps)
	{
		const FVector2D Way(Ramp.B - Ramp.A), From = XY - FVector2D(Ramp.A);
		const double Length = Way.Size(), Along = (From | Way) / Length, Aside = FMath::Abs(From ^ Way) / Length + 90. * Noise(XY / 700. + Lay.Off[4]);
		const double Beyond = FMath::Max(-Along, Along - Length);
		if (Beyond > 450. || Aside > RampHalf + 420.) continue;
		Z = FMath::Lerp(Z, FMath::Lerp(Ramp.A.Z, Ramp.B.Z, FMath::Clamp(Along / Length, 0., 1.)), Smooth(450., 60., Beyond) * Smooth(RampHalf + 420., RampHalf, Aside));
	}
	return Z;
}

bool FDuckRegion::CutRamps()
{
	using namespace DuckLay;
	if (Lay.Range <= 0. || Ramps.Num() >= 60) return false;
	constexpr int32 Count = Grid * Grid;
	const TBitArray<> Steep = FindSteep();
	const float Dry = FMath::Max(float(Sea), ADuckWorldBuilder::FallRescueZ);
	TBitArray<> Seen(false, Count);
	const int32 Before = Ramps.Num();
	auto IsFloor = [&](int32 I) { return !Steep[I] && Margin[I] > 60.f && Height[I] > Dry; };
	for (int32 First = 0; First < Count; ++First)
	{
		if (Seen[First] || Reach[First] || !IsFloor(First)) continue;
		// One level that nobody can walk to
		TArray<int32> Part = {First};
		Seen[First] = true;
		for (int32 Head = 0; Head < Part.Num(); ++Head)
		{
			const int32 X = Part[Head] % Grid, Y = Part[Head] / Grid;
			for (int32 Way = 0; Way < 8; ++Way)
			{
				const int32 NX = X + WayX[Way], NY = Y + WayY[Way], To = NY * Grid + NX;
				if (NX < 1 || NY < 1 || NX >= Grid - 1 || NY >= Grid - 1 || Seen[To] || Reach[To] || !IsFloor(To) || !CanStep(Part[Head], To, Way)) continue;
				Seen[To] = true;
				Part.Add(To);
			}
		}
		if (Part.Num() < 70) continue;
		// The least digging
		FRamp Best;
		double Least = MAX_dbl;
		const int32 Skip = 1 + Part.Num() / 400;
		// With less elbow room if there is no other way
		for (int32 Look = 0; Look < 2 && Least == MAX_dbl; ++Look)
		for (int32 N = 0; N < Part.Num(); N += Skip)
		{
			const FVector2D From = PointXY(Part[N] % Grid, Part[N] / Grid);
			if (Margin[Part[N]] < (Look ? 200.f : 350.f)) continue;
			for (int32 Turn = 0; Turn < 24; ++Turn)
			{
				const FVector2D Way = WayOf(15. * Turn);
				for (double Length = 1200.; Length <= (Look ? 7000. : 5000.); Length += 200.)
				{
					const FVector2D End = From + Way * Length;
					const FIntPoint Cell = CellOf(End);
					if (!InGrid(Cell)) break;
					const int32 To = Cell.Y * Grid + Cell.X;
					if (!Reach[To] || NearRim[To]) continue;
					const double Rise = FMath::Abs(Height[Part[N]] - Height[To]);
					if (Rise > RampGrade * Length) continue;
					double Work = 0.;
					bool bFree = true;
					for (double D = 0.; D <= Length && bFree; D += 200.)
					{
						const FVector2D XY = From + Way * D;
						double Beside, Deep;
						bFree = Sample(Road, XY) > 800.f && Sample(Margin, XY) > (Look ? 150.f : 350.f) && HillPart(XY) == EHillPart::None && (RavineAt(XY, Beside, Deep) == INDEX_NONE || Beside > 1000.);
						for (const FVector& Hub : Hubs) bFree &= FVector2D::Distance(XY, FVector2D(Hub)) > HubLevel + (Look ? 100. : 500.);
						for (const FDeck& Bridge : Carried) bFree &= SegmentDistance(XY, FVector2D(Bridge.A), FVector2D(Bridge.B)) > Bridge.Half + 1500.;
						for (const FRamp& Other : Ramps) bFree &= SegmentDistance(XY, FVector2D(Other.A), FVector2D(Other.B)) > 2. * RampHalf + 500.;
						Work += FMath::Abs(Sample(Height, XY) - FMath::Lerp(double(Height[Part[N]]), double(Height[To]), D / Length));
					}
					Work += .5 * Length;
					if (bFree && Work < Least - .5)
					{
						Least = Work;
						Best.A = FVector(From, FMath::RoundToDouble(Height[Part[N]]));
						Best.B = FVector(End, FMath::RoundToDouble(Sample(Height, End)));
					}
					break;
				}
			}
		}
		if (Least < MAX_dbl) Ramps.Add(Best);
	}
	return Ramps.Num() > Before;
}

TArray<float> FDuckRegion::FindTrails() const
{
	using namespace DuckLay;
	if (Rock) return {};	// its ways are roads
	constexpr int32 Count = Grid * Grid;
	constexpr float Far = 1.e5f, Straight = float(Pitch), Slant = float(Pitch * 1.41421356);
	auto Spread = [](TArray<float>& Out)
	{
		auto Pull = [&Out](int32 To, int32 From, float Step) { Out[To] = FMath::Min(Out[To], Out[From] + Step); };
		for (int32 I = Grid + 1; I < Count - Grid - 1; ++I)
		{
			Pull(I, I - 1, Straight);
			Pull(I, I - Grid, Straight);
			Pull(I, I - Grid - 1, Slant);
			Pull(I, I - Grid + 1, Slant);
		}
		for (int32 I = Count - Grid - 2; I > Grid; --I)
		{
			Pull(I, I + 1, Straight);
			Pull(I, I + Grid, Straight);
			Pull(I, I + Grid + 1, Slant);
			Pull(I, I + Grid - 1, Slant);
		}
	};
	// Elbow room on foot
	TArray<float> Room;
	Room.Init(0.f, Count);
	for (int32 I = 0; I < Count; ++I) if (Reach[I]) Room[I] = Far;
	Spread(Room);

	// The easiest way from the start to everywhere: along the roads, else down the middle of whatever is open. Whole numbers, so that all machines agree.
	struct FStep
	{
		int32 Cost, At;
		bool operator<(const FStep& Other) const { return Cost != Other.Cost ? Cost < Other.Cost : At < Other.At; }
	};
	TArray<int32> Cost, From;
	Cost.Init(MAX_int32, Count);
	From.Init(INDEX_NONE, Count);
	const FIntPoint Start = CellOf(FVector2D(Hubs[0]));
	TArray<FStep> Heap = {{0, Start.Y * Grid + Start.X}};
	Cost[Heap[0].At] = 0;
	while (!Heap.IsEmpty())
	{
		FStep Next;
		Heap.HeapPop(Next, EAllowShrinking::No);
		if (Next.Cost > Cost[Next.At]) continue;
		for (int32 Way = 0; Way < 8; ++Way)
		{
			const int32 X = Next.At % Grid + WayX[Way], Y = Next.At / Grid + WayY[Way], To = Y * Grid + X;
			if (X < 1 || Y < 1 || X >= Grid - 1 || Y >= Grid - 1 || !Reach[To] || !CanStep(Next.At, To, Way)) continue;
			// In a narrow place right down the middle
			const int32 Rough = Road[To] < 500.f ? 1 : Room[To] < 300.f ? 20 : Room[To] < 380.f ? 13 : Room[To] < 450.f ? 9 : Room[To] < 850.f ? 4 : 2;
			const int32 Sum = Next.Cost + (Way < 4 ? 10 : 14) * Rough;
			if (Sum >= Cost[To]) continue;
			Cost[To] = Sum;
			From[To] = Next.At;
			Heap.HeapPush({Sum, To});
		}
	}

	// One trail to the widest spot of every square of 27 m. Only where it is narrow does it have to be kept open.
	TBitArray<> Seen(false, Count);
	TArray<float> Out;
	Out.Init(Far, Count);
	constexpr int32 Block = 10;
	for (int32 BY = 0; BY < Grid; BY += Block)
	{
		for (int32 BX = 0; BX < Grid; BX += Block)
		{
			int32 Best = INDEX_NONE;
			for (int32 Y = BY; Y < FMath::Min(BY + Block, Grid); ++Y)
			{
				for (int32 X = BX; X < FMath::Min(BX + Block, Grid); ++X)
				{
					const int32 I = Y * Grid + X;
					if (Cost[I] != MAX_int32 && (Best == INDEX_NONE || Room[I] > Room[Best])) Best = I;
				}
			}
			for (int32 At = Best; At != INDEX_NONE && !Seen[At]; At = From[At])
			{
				Seen[At] = true;
				if (Room[At] < 560.f && Road[At] > 400.f) Out[At] = 0.f;
			}
		}
	}
	Spread(Out);
	return Out;
}
