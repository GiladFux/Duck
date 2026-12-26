#include "Stage/DuckRegion.h"
#include "Async/ParallelFor.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckRegionGen
{
	// Neighbours on the grid, straight ones first. The way back is Way ^ 1, or 11 - Way slantwise.
	constexpr int32 WayX[] = {1, -1, 0, 0, 1, 1, -1, -1};
	constexpr int32 WayY[] = {0, 0, 1, -1, 1, -1, 1, -1};

	constexpr double Scale = 21500.;
	constexpr double Lattice = 7000.;
	constexpr double HubPad = 1100.;	// a link leaves its clearing level for this long
	constexpr double MaxGrade = .36;

	double Smooth(double A, double B, double X)
	{
		const double T = FMath::Clamp((X - A) / (B - A), 0., 1.);
		return T * T * (3. - 2. * T);
	}

	double Noise(const FVector2D& P) { return FMath::PerlinNoise2D(P); }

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

	/** What makes the five regions different */
	struct FStyle
	{
		double Sea, Relief, HubMin, HubMax, WidthMin, WidthMax, Bias, Peak, Bed, BedAmount, Spires;
	};
	const FStyle& Style(int32 Chapter)
	{
		static const FStyle Styles[] = {
			{-520., 4300., 2500., 3100., 1150., 1750.,  .20, 3500., 620., .45, .0},	// Gilded Highlands: mountains and sea bays
			{-210., 3900., 2550., 3150., 1200., 1950.,  .17, 3300., 900., .25, .0},	// Frostbound Mire: snow ranges and frozen lakes
			{-2350., 5200., 2350., 2800., 900., 1350., -.17, 3700., 520., .60, 1.},	// Moonlit Cliffs: chasms and spires
			{-380., 4300., 2450., 3000., 1050., 1650.,  .00, 3400., 760., .55, .4},	// Ashen Caldera: half lava, half ridges
			{-2350., 4700., 2250., 2250., 1050., 1250.,  .05, 3000., 400., .0,  .0},	// Obsidian Spire: fortress blocks and drops
		};
		return Styles[FMath::Clamp(Chapter, 1, 5) - 1];
	}

	double Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C) { return (B - A) ^ (C - A); }
	bool SegmentsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		return Cross(A, B, C) * Cross(A, B, D) < 0. && Cross(C, D, A) * Cross(C, D, B) < 0.;
	}
	double SegmentDistance(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		return FVector2D::Distance(P, FMath::ClosestPointOnSegment2D(P, A, B));
	}

	struct FPlan
	{
		TArray<FVector2D> At;
		TArray<double> Level;		// 0 lowest, 1 highest
		TArray<FIntPoint> Links;
		int32 Keep = 0;				// links before this one always stay

		int32 Hub(double X, double Y, double Z) { At.Emplace(X, Y); Level.Add(Z); return At.Num() - 1; }
	};

	// (a) A road around the range, a high ring inside it, and passes between the two
	void RingPlan(FPlan& P, FRandomStream& Rng)
	{
		const double Phase = Rng.FRand() * UE_DOUBLE_TWO_PI;
		for (int32 I = 0; I < 10; ++I)
		{
			const double A = I * UE_DOUBLE_PI / 5.;
			const double R = I % 2 ? .97 : .87;
			P.Hub(R * FMath::Cos(A), R * FMath::Sin(A), .24 + .24 * FMath::Sin(2. * A + Phase));
		}
		for (int32 I = 0; I < 5; ++I)
		{
			const double A = (I * 2 + .5) * UE_DOUBLE_PI / 5.;
			P.Hub(.47 * FMath::Cos(A), .47 * FMath::Sin(A), I % 2 ? .95 : .7);
			P.Links.Emplace(10 + I, I * 2);
		}
		for (int32 I = 0; I < 10; ++I) P.Links.Emplace(I, (I + 1) % 10);
		P.Keep = 5;
		for (int32 I = 0; I < 5; ++I)
		{
			P.Links.Emplace(10 + I, 10 + (I + 1) % 5);
			P.Links.Emplace(10 + I, I * 2 + 1);
		}
	}

	// (b) Three canyons at different heights with a few ways across
	void LanePlan(FPlan& P, FRandomStream& Rng)
	{
		double Level[] = {.04, .5, .97};
		for (int32 I = 2; I > 0; --I) Swap(Level[I], Level[Rng.RandRange(0, I)]);
		const double SideX[] = {-.68, -.36, 0., .36, .68};
		const double MidX[] = {-.96, -.48, 0., .48, .96};
		const double Wave = Rng.FRand() < .5f ? .06 : -.06;
		for (int32 I = 0; I < 5; ++I) P.Hub(SideX[I], .63 + (I % 2 ? Wave : -Wave), Level[0]);
		for (int32 I = 0; I < 5; ++I) P.Hub(MidX[I], I % 2 ? -Wave : Wave, I == 0 || I == 4 ? .45 : Level[1]);
		for (int32 I = 0; I < 5; ++I) P.Hub(SideX[I], -.63 + (I % 2 ? Wave : -Wave), Level[2]);
		for (int32 Row = 0; Row < 3; ++Row)
		{
			for (int32 I = 0; I < 4; ++I) P.Links.Emplace(Row * 5 + I, Row * 5 + I + 1);
		}
		P.Links.Append({{5, 0}, {5, 10}, {9, 4}, {9, 14}});
		P.Keep = P.Links.Num();
		P.Links.Append({{6, 1}, {7, 12}, {8, 3}, {6, 11}, {8, 13}});
	}

	// (c) One long climb that winds in to the summit, with steep short cuts between the turns
	void SpiralPlan(FPlan& P, FRandomStream& Rng)
	{
		constexpr int32 Num = 14, Fine = 700;
		constexpr double Turns = 1.62 * UE_DOUBLE_TWO_PI;
		auto At = [](double T) { return FVector2D(FMath::Cos(T * Turns), FMath::Sin(T * Turns)) * (.96 * (1. - T)); };
		double Total = 0.;
		for (int32 I = 0; I < Fine; ++I) Total += FVector2D::Distance(At(double(I) / Fine), At(double(I + 1) / Fine));
		double Run = 0.;
		for (int32 I = 0; I <= Fine && P.At.Num() < Num; ++I)
		{
			if (I > 0) Run += FVector2D::Distance(At(double(I - 1) / Fine), At(double(I) / Fine));
			const int32 N = P.At.Num();
			if (Run + 1.e-6 < Total * N / (Num - 1) - (N == Num - 1 ? .002 : 0.)) continue;
			const FVector2D XY = At(double(I) / Fine);
			P.Hub(XY.X, XY.Y, .02 + .98 * N / (Num - 1));
			if (N > 0) P.Links.Emplace(N - 1, N);
		}
		P.Keep = P.Links.Num();
		for (int32 I = Rng.RandRange(0, 1); I < Num - 4; I += 2)
		{
			// The nearest clearing of the next turn in
			int32 Best = INDEX_NONE;
			for (int32 J = I + 4; J < Num; ++J)
			{
				if (Best == INDEX_NONE || FVector2D::Distance(P.At[I], P.At[J]) < FVector2D::Distance(P.At[I], P.At[Best])) Best = J;
			}
			P.Links.Emplace(I, Best);
		}
	}

	// (d) A low loop and a high loop, joined by a neck and by the passes around it
	void LoopPlan(FPlan& P, FRandomStream& Rng)
	{
		const double Low = .1 + .1 * Rng.FRand();
		for (int32 Side = 0; Side < 2; ++Side)
		{
			for (int32 I = 0; I < 6; ++I)
			{
				const double A = (I * 60. + 30.) * UE_DOUBLE_PI / 180.;
				const double X = .52 + .42 * FMath::Cos(A);
				P.Hub(Side ? X : -X, .62 * FMath::Sin(A), (Side ? .78 : Low) + .12 * FMath::Sin(A));
			}
			for (int32 I = 0; I < 6; ++I) P.Links.Emplace(Side * 6 + I, Side * 6 + (I + 1) % 6);
		}
		const int32 Neck = P.Hub(0., 0., .45);
		const int32 North = P.Hub(0., .84, .98);
		const int32 South = P.Hub(0., -.84, .0);
		// Clearings 2 and 3 of each loop face the middle
		P.Links.Append({{Neck, 2}, {Neck, 9}, {North, 1}, {North, 7}, {South, 4}, {South, 10}});
		P.Keep = P.Links.Num();
		P.Links.Append({{Neck, 3}, {Neck, 8}});
	}

	// The fortress stays square: the same four ideas on a lattice of courts
	void FortressPlan(FPlan& P, int32 Variant, FRandomStream& Rng)
	{
		auto Add = [&](std::initializer_list<FIntVector> Courts) { for (const FIntVector& C : Courts) P.Hub(C.X, C.Y, C.Z / 100.); };
		auto Path = [&](std::initializer_list<int32> Stops)
		{
			const int32* Last = nullptr;
			for (const int32& Stop : Stops)
			{
				if (Last) P.Links.Emplace(*Last, Stop);
				Last = &Stop;
			}
		};
		switch (Variant)
		{
		case 0:
			Add({{-2,-2,5},{0,-2,18},{2,-2,30},{2,0,45},{2,2,25},{0,2,10},{-2,2,0},{-2,0,30},
				{-1,-1,85},{0,-1,60},{1,-1,95},{1,0,70},{1,1,90},{0,1,60},{-1,1,100},{-1,0,65}});
			Path({1,9}); Path({3,11}); Path({5,13}); Path({7,15});
			Path({8,9}); Path({10,11}); Path({12,13}); Path({14,15});
			P.Keep = P.Links.Num();
			Path({0,1,2,3,4,5,6,7,0});
			Path({9,10}); Path({11,12}); Path({13,14}); Path({15,8});
			break;
		case 1:
			Add({{-2,2,95},{-1,2,80},{1,2,90},{2,2,75},
				{-3,0,30},{-2,0,42},{-1,0,50},{0,0,35},{1,0,55},{2,0,48},{3,0,40},
				{-2,-2,10},{0,-2,0},{2,-2,8}});
			Path({0,1,2,3}); Path({4,5,6,7,8,9,10}); Path({11,12,13});
			Path({0,5,11}); Path({3,9,13});
			P.Keep = P.Links.Num();
			Path({1,6}); Path({2,8}); Path({12,7});
			break;
		case 2:
			Add({{-2,-2,0},{0,-2,8},{2,-2,16},{2,0,24},{2,2,32},{0,2,40},{-2,2,47},{-2,0,54},
				{-1,0,62},{-1,-1,69},{0,-1,75},{1,-1,81},{1,0,86},{1,1,91},{0,1,96},{0,0,100}});
			Path({0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15});
			P.Keep = P.Links.Num();
			Path({1,10}); Path({3,12}); Path({5,14});
			break;
		default:
			Add({{-3,1,5},{-2,1,20},{-1,1,30},{-1,0,40},{-1,-1,25},{-3,-1,0},
				{3,1,85},{1,1,65},{1,0,60},{1,-1,75},{2,-1,90},{3,-1,100},
				{0,0,50},{-2,2,45},{0,2,60},{1,2,75}});
			Path({0,1,2,3,4,5,0}); Path({6,7,8,9,10,11,6}); Path({3,12,8});
			Path({1,13,14,15,7});
			P.Keep = P.Links.Num();
			break;
		}
		for (FVector2D& C : P.At) C *= Lattice / Scale;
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

void FDuckRegion::BuildLayout(int32 InChapter, int32 InSeed)
{
	using namespace DuckRegionGen;
	Chapter = FMath::Clamp(InChapter, 1, 5);
	Seed = InSeed;
	Variant = VariantOf(Seed);
	const FStyle& S = Style(Chapter);
	Sea = S.Sea;
	const bool bKeep = Chapter == 5;
	FRandomStream Rng(int32(Hash(Seed, Chapter, 4127) & MAX_int32));

	FPlan Plan;
	if (bKeep) FortressPlan(Plan, Variant, Rng);
	else if (Variant == 0) RingPlan(Plan, Rng);
	else if (Variant == 1) LanePlan(Plan, Rng);
	else if (Variant == 2) SpiralPlan(Plan, Rng);
	else LoopPlan(Plan, Rng);

	// Turn, mirror and nudge the drawing until it is still a good map
	const double Turn = bKeep ? 90. * Rng.RandRange(0, 3) : Rng.FRandRange(0.f, 360.f);
	const double Mirror = Rng.FRand() < .5f ? -1. : 1.;
	TArray<FVector2D> At;
	for (int32 Attempt = 0; Attempt < 40; ++Attempt)
	{
		const double Nudge = bKeep ? 0. : .075 * (1. - Attempt / 39.);
		At.Reset();
		for (const FVector2D& Unit : Plan.At)
		{
			const double DX = Rng.FRandRange(-1.f, 1.f);
			const double DY = Rng.FRandRange(-1.f, 1.f);
			FVector2D XY = FVector2D(Unit.X + DX * Nudge, (Unit.Y + DY * Nudge) * Mirror);
			if (!bKeep) XY = XY.GetClampedToMaxSize(1.);
			XY = XY.GetRotated(Turn) * Scale;
			At.Emplace(FMath::RoundToDouble(XY.X), FMath::RoundToDouble(XY.Y));
		}
		if (IsTidy(At, Plan.Links, 5500., 4200.)) break;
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

	Hubs.Reset();
	for (int32 I = 0; I < At.Num(); ++I)
	{
		const double Level = FMath::Clamp(Plan.Level[I] + Rng.FRandRange(-.09f, .09f), 0., 1.);
		Hubs.Emplace(At[I], 130. + S.Relief * Level);
	}

	// The party arrives at the outer rim. The rift is any clearing far enough away.
	TArray<int32> Rim;
	for (int32 I = 0; I < Hubs.Num(); ++I)
	{
		bool bFar = false;
		for (const FVector& Other : Hubs) bFar |= FVector::Dist2D(Hubs[I], Other) >= 17000.;
		if (bFar && Hubs[I].Size2D() > .55 * Scale) Rim.Add(I);
	}
	const int32 Start = Rim[Rng.RandRange(0, Rim.Num() - 1)];
	double Longest = 0.;
	for (int32 I = 0; I < Hubs.Num(); ++I) Longest = FMath::Max(Longest, PathLength(Start, I));
	TArray<int32> Far;
	for (int32 I = 0; I < Hubs.Num(); ++I)
	{
		if (FVector::Dist2D(Hubs[Start], Hubs[I]) >= 14000. && PathLength(Start, I) >= FMath::Min(20000., .6 * Longest)) Far.Add(I);
	}
	const int32 Rift = Far[Rng.RandRange(0, Far.Num() - 1)];

	// Steps between clearings that a walker can climb
	for (int32 Pass = 0; Pass < 200; ++Pass)
	{
		double Worst = 0.;
		for (const FIntPoint& L : Links)
		{
			const double Limit = MaxGrade * (FVector::Dist2D(Hubs[L.X], Hubs[L.Y]) - 2. * HubPad);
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
	};
	Trade(Start, 0);
	Trade(Rift == 0 ? Start : Rift, Hubs.Num() - 1);

	HubRadius.Reset();
	for (int32 I = 0; I < Hubs.Num(); ++I) HubRadius.Add(Rng.FRandRange(S.HubMin, S.HubMax));
	LinkWidth.Reset();
	for (int32 I = 0; I < Links.Num(); ++I) LinkWidth.Add(Rng.FRandRange(S.WidthMin, S.WidthMax));
	for (FVector2D& Offset : Shift)
	{
		Offset.X = Rng.FRandRange(0.f, 200.f);
		Offset.Y = Rng.FRandRange(0.f, 200.f);
	}

	TArray<int32> Ways;
	for (int32 I = 0; I < Links.Num(); ++I) if (Links[I].X == 0 || Links[I].Y == 0) Ways.Add(I);
	FirstLink = Ways[Rng.RandRange(0, Ways.Num() - 1)];
	TreeSite = FVector::ZeroVector;
	if (Chapter == 1) PlaceTree(Rng);
	PlaceCaves(Rng);
}

void FDuckRegion::PlaceTree(FRandomStream& Rng)
{
	// A summit the party can see from the first clearing, close to the first road it looks along
	double Best = -MAX_dbl;
	// Hardly any layout is too crowded for the first width
	for (const double Least : {1700., 1100., 500., -1000.}) if (TreeSite.IsZero())
	for (int32 I = 0; I < Links.Num(); ++I)
	{
		if (Links[I].X != 0 && Links[I].Y != 0) continue;
		const int32 To = Links[I].X == 0 ? Links[I].Y : Links[I].X;
		const FVector2D Way = FVector2D(Hubs[To] - Hubs[0]).GetSafeNormal();
		for (int32 Angle = -40; Angle <= 40; Angle += 4)
		{
			for (int32 Step = 0; Step <= 20; ++Step)
			{
				const FVector2D XY = FVector2D(Hubs[0]) + Way.GetRotated(Angle) * (8000. + Step * 500.);
				if (XY.Size() > 21000.) continue;
				double Room = 7000.;
				for (int32 J = 0; J < Links.Num(); ++J)
				{
					Room = FMath::Min(Room, DuckRegionGen::SegmentDistance(XY, FVector2D(Hubs[Links[J].X]), FVector2D(Hubs[Links[J].Y])) - LinkWidth[J]);
				}
				for (int32 J = 0; J < Hubs.Num(); ++J) Room = FMath::Min(Room, FVector2D::Distance(XY, FVector2D(Hubs[J])) - HubRadius[J]);
				const double Score = Room - 55. * FMath::Max(0, FMath::Abs(Angle) - 8) - .06 * Step * 500.;
				if (Room < Least || Score <= Best) continue;
				Best = Score;
				FirstLink = I;
				TreeSite = FVector(FMath::RoundToDouble(XY.X), FMath::RoundToDouble(XY.Y), 0.);
			}
		}
	}
	if (TreeSite.IsZero()) return;
	const double Distance = FVector::Dist2D(TreeSite, Hubs[0]);
	TreeSite.Z = FMath::RoundToDouble(FMath::Clamp(Hubs[0].Z + 1100. + Distance * .16, 2600., 7000.));
}

void FDuckRegion::PlaceCaves(FRandomStream& Rng)
{
	using namespace DuckRegionGen;
	Caves.Reset();
	struct FSite { int32 Link; double From, To, Score; };
	TArray<FSite> Sites;
	for (int32 I = 0; I < Links.Num(); ++I)
	{
		const double Pick = Rng.FRand();
		const double Want = Rng.FRandRange(2300.f, 3500.f);
		const double Length = FVector::Dist2D(Hubs[Links[I].X], Hubs[Links[I].Y]);
		const double A = HubRadius[Links[I].X] + 350., B = Length - HubRadius[Links[I].Y] - 350.;
		const double Run = FMath::Min(Want, B - A);
		if (Run < (Chapter == 5 ? 1700. : 1900.)) continue;
		const double Mid = FMath::RoundToDouble((A + B) * .5);
		// Solid rock is needed on both sides of the tunnel
		double Room = 9000.;
		FVector2D Way;
		for (int32 Step = -1; Step <= 1; ++Step)
		{
			const FVector2D XY = AlongLink(I, Mid + Step * Run * .5, Way);
			for (int32 J = 0; J < Links.Num(); ++J)
			{
				if (J != I) Room = FMath::Min(Room, SegmentDistance(XY, FVector2D(Hubs[Links[J].X]), FVector2D(Hubs[Links[J].Y])) - LinkWidth[J]);
			}
			for (int32 J = 0; J < Hubs.Num(); ++J)
			{
				if (J != Links[I].X && J != Links[I].Y) Room = FMath::Min(Room, FVector2D::Distance(XY, FVector2D(Hubs[J])) - HubRadius[J]);
			}
		}
		Sites.Add({I, FMath::RoundToDouble(Mid - Run * .5), FMath::RoundToDouble(Mid + Run * .5),
			(I == FirstLink ? -20. : 0.) + (Room > 2500. ? 10. : Room / 1000.) + Pick * 3.});
	}
	Sites.StableSort([](const FSite& A, const FSite& B) { return A.Score > B.Score; });
	const int32 Tunnels = Rng.RandRange(3, 4);
	const int32 Arches = Rng.RandRange(2, 4);
	for (int32 I = 0; I < Sites.Num() && I < Tunnels + Arches; ++I)
	{
		FCave Cave;
		Cave.Link = Sites[I].Link;
		Cave.bArch = I >= Tunnels || (I >= 2 && Sites[I].Score < 8.);
		const double Lift = Rng.FRand();
		const double Half = Rng.FRand();
		const double Slide = Rng.FRandRange(-.8f, .8f);
		Cave.From = Sites[I].From;
		Cave.To = Sites[I].To;
		Cave.Height = 820. + 170. * Lift;
		Cave.HalfWidth = 560. + 90. * Half;
		if (Cave.bArch)
		{
			const double Mid = (Cave.From + Cave.To) * .5 + Slide * (Cave.To - Cave.From) * .4;
			Cave.From = FMath::RoundToDouble(Mid - 260. - 130. * Half);
			Cave.To = FMath::RoundToDouble(Mid + 260. + 130. * Half);
			Cave.Height = 1050. + 350. * Lift;
			Cave.HalfWidth = 720. + 160. * Half;
		}
		Caves.Add(Cave);
	}
}

FDuckRegion::FCorridor FDuckRegion::Corridor(const FVector2D& XY) const
{
	using namespace DuckRegionGen;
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

	double Sum = 0., Weight = 0.;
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
		const double W = 1. / FMath::Square(D * D + 90. * 90.);
		Sum += W * FMath::Lerp(A.Z, B.Z, Climb);
		Weight += W;
	}
	Out.Elevation = Sum / Weight;
	// Every clearing has a level middle, whatever it is used for
	const double Level = Smooth(1650., 1250., bKeep ? Out.HubDistance : FVector2D::Distance(XY, FVector2D(Hubs[Out.Hub])));
	Out.Elevation = FMath::Lerp(Out.Elevation, Hubs[Out.Hub].Z, Level);
	return Out;
}

double FDuckRegion::GroundHeight(const FVector2D& XY, float& OutMargin, float& OutLane, float& OutRoad) const
{
	using namespace DuckRegionGen;
	const FStyle& S = Style(Chapter);
	const bool bKeep = Chapter == 5;
	const FCorridor C = Corridor(XY);
	double Rim = C.Margin;
	if (!bKeep) Rim += (1. - C.Force) * (120. * Noise(XY / 520. + Shift[4]) + 60. * Noise(XY / 230. + Shift[5]));
	OutMargin = Rim;
	OutRoad = C.Road;
	OutLane = (bKeep ? 430. : 400. + 110. * Noise(XY / 1900. + Shift[2]) + 75. * Noise(XY / 310. + Shift[1])) - (bKeep ? C.Road : C.Trail);

	double Z = C.Elevation;
	// Off the roads, clearings and wide verges break into shelves, mounds and hollows
	const double Free = Smooth(560., 860., C.Road) * Smooth(1300., 1650., C.HubDistance) * (1. - C.Force);
	if (Free > 0. && Rim > -900.)
	{
		if (bKeep)
		{
			// Raised quarters in the corners of a court, with a stair on one side
			const FVector2D Local = XY - FVector2D(Hubs[C.Hub]);
			const int32 Corner = (Local.X > 0.) + 2 * (Local.Y > 0.);
			const double Pick = Hash01(C.Hub, Corner, Seed);
			if (C.HubDistance < HubRadius[C.Hub] && Pick < .72)
			{
				const FVector2D Side = Local.GetAbs();
				const bool bAlongX = Hash(C.Hub, Corner + 9, Seed) & 1;
				const double Ramp = Smooth(1200., 1950., bAlongX ? Side.X : Side.Y);
				const double Face = Smooth(1280., 1430., bAlongX ? Side.Y : Side.X);
				Z += (180. + 330. * Pick) * Ramp * Face;
			}
		}
		else
		{
			const double P = Noise(XY / 1400. + Shift[3]) + .12 * Noise(XY / 610. + Shift[0]);
			const double Soft = FMath::Lerp(.09, .6, Smooth(-.25, .3, Noise(XY / 2300. + Shift[5])));
			Z += Free * (Smooth(.13, .13 + Soft, P) * (290. + 160. * Noise(XY / 1900. + Shift[1]))
				+ Smooth(.36, .36 + Soft, P) * 260. - Smooth(.2, .2 + Soft * 1.3, -P) * 210.
				+ 70. * Noise(XY / 900. + Shift[4]));
		}
	}

	const double T = -Rim;
	double Up, Down, Side;
	if (bKeep)
	{
		constexpr double Block = 2000.;	// whole grid cells keep the masonry square
		const FIntPoint B(FMath::FloorToInt32(XY.X / Block), FMath::FloorToInt32(XY.Y / Block));
		const FVector2D Centre = FVector2D(B.X + .5, B.Y + .5) * Block;
		Side = Noise(Centre / 7800. + Shift[0]) * 1.2 + .5 * Noise(Centre / 3100. + Shift[1]) + S.Bias;
		if (T <= 0.) { Up = Down = Z; }
		else
		{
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
	}
	else
	{
		Side = 1.15 * Noise(XY / 7600. + Shift[0]) + .45 * Noise(XY / 3300. + Shift[1]) + .1 * Noise(XY / 900. + Shift[2]) + S.Bias;
		if (T <= 0.) { Up = Down = Z; }
		else
		{
			const double Ridge = Ridges(XY / 6200. + Shift[4]);
			const double Face = 1050. + 420. * Noise(XY / 2500. + Shift[3]);
			const double Lift = FMath::Lerp(Face, 1650., C.Force) * Smooth(0., 440., T)
				+ FMath::Pow(FMath::Clamp((T - 280.) / 3400., 0., 1.), 1.15) * (650. + S.Peak * 1.35 * Ridge)
				+ Smooth(3000., 8000., T) * 900.;
			Up = Z + Strata(Lift, S.Bed + 140. * Noise(XY / 3900. + Shift[5]), S.BedAmount * Smooth(150., 900., T));

			const double Drop = (850. + 450. * Noise(XY / 2100. + Shift[2])) * Smooth(0., 380., T)
				+ FMath::Max(0., T - 260.) * (1.35 + .9 * Noise(XY / 1500. + Shift[4]));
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
						if (Hash01(CX, CY, Seed + 11) > .62 * S.Spires) continue;
						const FVector2D Foot = FVector2D(CX + .2 + .6 * Hash01(CX, CY, Seed + 12), CY + .2 + .6 * Hash01(CX, CY, Seed + 13)) * Cell;
						const double Wide = 420. + 620. * Hash01(CX, CY, Seed + 14);
						const double R = FVector2D::Distance(XY, Foot) + 190. * Noise(XY / 420. + Shift[1]);
						const double Top = C.Elevation - 900. + 3600. * Hash01(CX, CY, Seed + 15) - 260. * FMath::Max(0., R / Wide);
						const double Stone = Top - FMath::Pow(FMath::Max(0., R - Wide * .55) / 260., 1.6) * 900.;
						Down = FMath::Max(Down, FMath::Lerp(Down, Stone, Smooth(700., 1500., T)));
					}
				}
			}
		}
	}

	Side = FMath::Lerp(Side, 1., Smooth(0., .8, C.Force));
	double Tree = 1.e8;
	if (!TreeSite.IsZero())
	{
		Tree = FVector2D::Distance(XY, FVector2D(TreeSite));
		Side = FMath::Lerp(Side, 1., Smooth(4600., 3300., Tree));
	}
	Z = FMath::Lerp(Down, Up, Smooth(-.055, .055, Side));

	if (!TreeSite.IsZero() && T > 0.)
	{
		// The summit of the great tree, and an open view of it from the first clearing
		const double Crown = TreeSite.Z - FMath::Max(0., Tree - 850. + 260. * Noise(XY / 700. + Shift[3])) * 1.25;
		Z = FMath::Max(Z, FMath::Min(Crown, C.Elevation + T * 2.1));
		const FVector2D Eye(Hubs[0]);
		const FVector2D View = FVector2D(TreeSite) - Eye;
		const double Along = FMath::Clamp(((XY - Eye) | View) / View.SizeSquared(), 0., 1.);
		const double Off = FVector2D::Distance(XY, Eye + View * Along);
		const double Sill = FMath::Lerp(Hubs[0].Z + 250., TreeSite.Z - 250., Along);
		const double Open = Smooth(2600., 1300., Off) * Smooth(.97, .85, Along);
		Z = FMath::Lerp(Z, FMath::Min(Z, Sill), Open);
		Z = FMath::Lerp(Z, TreeSite.Z, Smooth(900., 650., Tree));
	}

	// Very high ground levels off, and the world ends in the water
	if (Z > 7600.) Z = 7600. + 1500. * (1. - FMath::Exp(-(Z - 7600.) / 1500.));
	Z = FMath::Lerp(Z, FMath::Min(Z, S.Sea - 1000.), Smooth(25300., 27000., bKeep ? XY.GetAbsMax() : XY.Size() + 500. * Noise(XY / 2600. + Shift[0])));
	return Z;
}

void FDuckRegion::Build(int32 InChapter, int32 InSeed)
{
	BuildLayout(InChapter, InSeed);
	constexpr int32 Count = Grid * Grid;
	Height.SetNumUninitialized(Count);
	Margin.SetNumUninitialized(Count);
	Lane.SetNumUninitialized(Count);
	Road.SetNumUninitialized(Count);
	Normal.SetNumUninitialized(Count);
	ParallelFor(Grid, [this](int32 Y)
	{
		for (int32 X = 0; X < Grid; ++X)
		{
			const int32 I = Y * Grid + X;
			// Rounding hides the last bits that compilers disagree about
			Height[I] = float(FMath::RoundToDouble(GroundHeight(PointXY(X, Y), Margin[I], Lane[I], Road[I]) * 2.) * .5);
		}
	});
	FindReachable();
	FillBasins();
	SetNormals();
	FindReachable();
	FindExits();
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

void FDuckRegion::FindReachable()
{
	using namespace DuckRegionGen;
	constexpr int32 Count = Grid * Grid;
	Trails.Reset();
	// Two gentle steps along the grid can cross ground too steep to stand on, so every triangle around a point counts
	TBitArray<> Steep(false, Count);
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
			Mark(FMath::Square(Height[I + 1] - Height[I]) + FMath::Square(Height[J + 1] - Height[I + 1]), {I, I + 1, J + 1});
			Mark(FMath::Square(Height[J + 1] - Height[J]) + FMath::Square(Height[J] - Height[I]), {I, J, J + 1});
		}
	}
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
	const FIntPoint C = CellOf(XY);
	if (!InGrid(C)) return false;
	const int32 I = C.Y * Grid + C.X;
	const double FX = XY.X / Pitch + Grid / 2 - C.X, FY = XY.Y / Pitch + Grid / 2 - C.Y;
	const double A = Height[I], B = Height[I + 1], D = Height[I + Grid], P = Height[I + Grid + 1];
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
