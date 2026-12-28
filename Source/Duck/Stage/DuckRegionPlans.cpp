#include "Stage/DuckRegionPlan.h"

/*
 * Fifteen drawings: three for each stage. Docs/MAPS.md says what makes a stage itself, whatever its variation.
 * Clearings keep 0.26 apart, roads pass other clearings by 0.2, and hills need room for the road around them.
 */
namespace DuckPlans
{
	using EZone = FDuckRegion::EZone;
	using EDeck = FDuckRegion::EDeck;
	using FEnd = FDuckPlan::FEnd;

	FEnd Hub(int32 I) { return {FEnd::Hub, I}; }
	FEnd Hill(int32 I) { return {FEnd::Hill, I}; }
	FEnd Isle(int32 I) { return {FEnd::Isle, I}; }
	FVector2D Polar(double R, double Degrees) { return FVector2D(R, 0.).GetRotated(Degrees); }

	// ---------------------------------------------------------------- 1 Gilded Highlands: hills around the great tree
	void Tree(FDuckPlan& P, double X, double Y, double Radius, double Rise)
	{
		P.Hills[P.AddHill(X, Y, Radius, Rise)].bTree = true;
	}

	/** The tree on a hill in the middle of the land */
	void CrownHill(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Phase = Rng.FRand() * 360.;
		auto Wave = [&](double A) { return .5 + .5 * FMath::Sin(FMath::DegreesToRadians(2. * A + Phase)); };
		for (int32 I = 0; I < 4; ++I) { const FVector2D C = Polar(.45, 45. + 90. * I); P.Hub(C.X, C.Y, .4 + .2 * Wave(45. + 90. * I)); }
		for (int32 I = 0; I < 8; ++I) { const FVector2D C = Polar(I % 2 ? .92 : .86, 45. * I); P.Hub(C.X, C.Y, .08 + .72 * Wave(45. * I)); }
		for (int32 I = 0; I < 4; ++I) P.Path({I, 5 + 2 * I});
		P.Path({0, 1, 2, 3, 0});
		P.KeepAll();
		for (int32 I = 0; I < 8; ++I) P.Path({4 + I, 4 + (I + 1) % 8});
		Tree(P, 0., 0., 2700., 1450.);
		P.Extra = 8;
		P.Pads = 5;
		P.Tunnels = {Rng.RandRange(0, 3)};
		P.Arches = 2;
	}

	/** A ridge between two vales: a cave through it, the tree on its saddle, open country at both ends */
	void LongRidge(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Low = .1 + .3 * Rng.FRand();
		for (const FVector& H : {FVector(-.72, .5, .35), FVector(-.24, .46, .5), FVector(.26, .5, .6), FVector(.74, .44, .4)}) P.Hub(H.X, H.Y, H.Z);
		for (const FVector& H : {FVector(-.74, -.46, .1), FVector(-.3, -.52, .3), FVector(.22, -.46, .2), FVector(.7, -.52, .0)}) P.Hub(H.X, H.Y, H.Z + Low * .5);
		P.Hub(-.95, .02, .15);
		P.Hub(.95, -.04, .25);
		P.Hub(.02, .93, .95);
		P.Hub(-.04, -.94, .0);
		P.Path({0, 1, 2, 3, 9, 7, 6, 5, 4, 8, 0});
		P.Path({1, 5});
		P.KeepAll();
		P.Path({1, 10, 2});
		P.Path({5, 11, 6});
		P.Zone(EZone::Rock, -.64, .0, -.19, .02, 1900.);
		P.Zone(EZone::Rock, .43, .0, .66, -.02, 1700.);
		Tree(P, .12, .0, 2500., 1500.);
		P.Extra = 7;
		P.Pads = 5;
		P.Tunnels = {P.Link(1, 5)};
		P.Arches = 2;
	}

	/** Two bays cut deep into the land. Around them on foot, or over the stone arches */
	void BrokenShore(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Tilt = Rng.FRandRange(-.12f, .12f);
		for (const FVector& H : {FVector(-.72, -.6, .3), FVector(-.62, -.12, .35), FVector(.03, -.72, .4), FVector(.02, -.2, .3), FVector(.79, -.52, .3),
			FVector(.68, -.06, .4), FVector(-.93, .24, .6), FVector(-.36, .3, .5), FVector(.32, .28, .45), FVector(.92, .36, .6),
			FVector(-.52, .78, .9), FVector(.1, .82, .8), FVector(.6, .76, .95)}) P.Hub(H.X, H.Y, H.Z + Tilt * H.X);
		P.Path({0, 1, 7, 3, 2});
		P.Path({4, 5, 8, 3});
		P.Path({7, 10, 11, 12, 9, 5});
		P.KeepAll();
		P.Path({1, 6, 10});
		P.Path({8, 11});
		P.Path({1, 3, 5});
		P.Zone(EZone::Deep, -.29, -1.2, -.27, -.47, 4300., .42);
		P.Zone(EZone::Deep, .37, -1.2, .33, -.43, 4300., .45);
		P.Span(EDeck::Arch, Hub(0), Hub(2), 270., 420.);
		P.Span(EDeck::Arch, Hub(2), Hub(4), 270., 420.);
		Tree(P, -.05, .53, 2400., 1450.);
		P.Extra = 7;
		P.Pads = 5;
		P.Tunnels = {P.Link(9, 12)};
		P.Arches = 1;
	}

	// ---------------------------------------------------------------- 2 Frostbound Mire: two frozen lakes and an aqueduct
	/** A ridge between two lakes: a cave, a saddle to climb, and the far pass */
	void TwinLakes(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Higher = Rng.FRand() * .3;
		P.Hub(0., .88, .8);
		for (const FVector& H : {FVector(-.4, .6, .35), FVector(-.9, .34, .4), FVector(-.5, -.02, .05), FVector(-.9, -.32, .3), FVector(-.44, -.64, .3)}) P.Hub(H.X, H.Y, H.Z);
		for (const FVector& H : {FVector(.4, .6, .35), FVector(.9, .3, .4), FVector(.5, .02, .05), FVector(.9, -.36, .3), FVector(.44, -.66, .3)}) P.Hub(H.X, H.Y, H.Z + Higher);
		P.Hub(-.76, .74, .7);
		P.Hub(.78, .72, .6);
		P.Path({1, 0, 6, 7, 9, 10, 5, 4, 2, 1});
		P.Path({3, 1});
		P.Path({8, 6});
		P.KeepAll();
		P.Path({3, 5});
		P.Path({8, 10});
		P.Path({3, 4});
		P.Path({8, 9});
		P.Path({1, 11, 2});
		P.Path({6, 12, 7});
		P.Zone(EZone::Flat, -.5, -.03, -.5, .03, 4700.);
		P.Zone(EZone::Flat, .5, -.03, .5, .03, 4700.);
		P.Zone(EZone::Rock, 0., -1.2, .01, -.29, 1900.);
		P.Zone(EZone::Rock, -.01, .29, 0., .6, 1900.);
		const int32 West = P.AddHill(-.67, .23, 1000., 1150.), Saddle = P.AddHill(0., 0., 1900., 1450.), East = P.AddHill(.67, -.2, 1000., 1150.);
		P.Hills[West].bPad = P.Hills[East].bPad = true;
		P.Span(EDeck::Aqueduct, Hill(West), Hill(Saddle), 240.);
		P.Span(EDeck::Aqueduct, Hill(Saddle), Hill(East), 240.);
		P.Extra = 5;
		P.Pads = 2;
		P.Tunnels = {P.Link(5, 10)};
	}

	/** One lake at the foot of the mountain, one up on its shoulder */
	void HighLake(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Foot = Rng.FRand() * .08;
		for (const FVector& H : {FVector(-.36, -.28, .0), FVector(-.82, .06, .2), FVector(-.85, -.46, .1), FVector(-.42, -.84, .12), FVector(.14, -.78, .15),
			FVector(.18, -.3, .12), FVector(-.55, .52, .35), FVector(.14, .14, .5), FVector(.52, .46, .95), FVector(.08, .7, 1.), FVector(.46, .84, .92),
			FVector(.92, .3, .95), FVector(.7, -.52, .25)}) P.Hub(H.X, H.Y, H.Z + (H.Z < .5 ? Foot : 0.));
		P.Path({0, 1, 2, 3, 4, 5, 7, 8, 10, 9});
		P.Path({1, 6});
		P.Path({4, 12, 11, 8});
		P.Path({0, 5});
		P.KeepAll();
		P.Path({0, 2});
		P.Path({0, 3});
		P.Path({5, 12});
		P.Path({9, 7});
		P.Zone(EZone::Flat, -.4, -.3, -.3, -.26, 4900.);
		P.Zone(EZone::Flat, .52, .44, .52, .48, 3300.);
		P.Zone(EZone::Rock, -.36, 1.2, -.1, .44, 1900.);
		P.Zone(EZone::Rock, .43, .02, 1.2, -.1, 1900.);
		const int32 Tower = P.AddHill(-.3, .13, 1000., 1450.), Shore = P.AddHill(.3, .56, 850., 570.);
		P.Hills[Tower].bPad = true;
		P.Span(EDeck::Aqueduct, Hill(Tower), Hill(Shore), 240.);
		P.Extra = 5;
		P.Pads = 3;
		P.Tunnels = {P.Link(12, 11)};
	}

	/** The ice has split. Two ice bridges lead across the gorge, and the aqueduct high above */
	void SplitIce(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Higher = Rng.FRand() * .35;
		for (const FVector& H : {FVector(-.52, .0, .05), FVector(-.86, .42, .5), FVector(-.4, .6, .3), FVector(-.93, -.14, .4), FVector(-.66, -.62, .35), FVector(-.36, -.36, .2)}) P.Hub(H.X, H.Y, H.Z);
		for (const FVector& H : {FVector(.52, .05, .05), FVector(.86, .42, .45), FVector(.4, .6, .3), FVector(.93, -.18, .4), FVector(.66, -.64, .35), FVector(.38, -.32, .2)}) P.Hub(H.X, H.Y, H.Z + Higher);
		P.Path({0, 2, 1, 3, 4, 5, 0});
		P.Path({6, 8, 7, 9, 10, 11, 6});
		P.Path({2, 8});
		P.Path({5, 11});
		P.KeepAll();
		P.Path({0, 3});
		P.Path({6, 7});
		P.Zone(EZone::Flat, -.54, -.02, -.54, .04, 4100.);
		P.Zone(EZone::Flat, .54, .02, .54, .08, 4100.);
		P.Zone(EZone::Deep, -.1, -1.3, .05, -.38, 2700., .7);
		P.Zone(EZone::Deep, .05, -.38, -.05, .3, 1850.);
		P.Zone(EZone::Deep, -.05, .3, .08, 1.3, 1850., 1.5);
		const int32 West = P.AddHill(-.29, .24, 1000., 1000.), East = P.AddHill(.29, .28, 1000., 1000.);
		P.Hills[West].bPad = P.Hills[East].bPad = true;
		P.Span(EDeck::Aqueduct, Hill(West), Hill(East), 240.);
		P.Span(EDeck::Stone, Hub(4), Hub(10), 240.);
		P.Extra = 6;
		P.Pads = 2;
		P.Tunnels = {Rng.FRand() < .5f ? P.Link(3, 4) : P.Link(9, 10)};
	}

	// ---------------------------------------------------------------- 3 Moonlit Cliffs: islands over the void
	/** Rings of islands around a great one */
	void Moonwell(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Phase = Rng.FRand() * 360.;
		P.Hub(0., 0., .85);
		for (int32 I = 0; I < 6; ++I) { const FVector2D C = Polar(.47, 60. * I); P.Hub(C.X, C.Y, .38 + .07 * I); }
		for (int32 I = 0; I < 6; ++I) { const FVector2D C = Polar(.93, 60. * I + 14.); P.Hub(C.X, C.Y, .25 + .25 * FMath::Sin(FMath::DegreesToRadians(120. * I + Phase))); }
		P.Path({0, 1, 2, 3});
		P.Path({0, 4, 5, 6});
		for (int32 I = 0; I < 6; ++I) P.Path({1 + I, 7 + I});
		P.KeepAll();
		P.Path({3, 4});
		P.Path({6, 1});
		for (const int32 I : {2, 5}) P.Span(EDeck::Stone, Hub(I), Hub(0), 240.);
		P.Span(EDeck::Stone, Hub(3), Hub(4), 240.);
		P.Span(EDeck::Stone, Hub(6), Hub(1), 240.);
		for (int32 I = 0; I < 6; ++I) P.Throw(Hub(7 + I), Hub(I % 2 ? 1 + (I + 1) % 6 : 1 + (I + 5) % 6));
		P.Throw(Hub(3), Hub(0));
		P.Throw(Hub(6), Hub(0));
		P.Extra = 7;
		P.Tunnels = {P.Link(2, 8)};
		P.Arches = 2;
	}

	/** One long chain of islands with two bends. Pads and stones cut across */
	void Serpent(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Phase = Rng.FRand() * 360.;
		int32 N = 0;
		for (const FVector2D& C : {FVector2D(-.76, .56), FVector2D(-.27, .68), FVector2D(.24, .62), FVector2D(.74, .56), FVector2D(.93, .06), FVector2D(.43, .08), FVector2D(-.06, .02),
			FVector2D(-.55, .06), FVector2D(-.94, -.2), FVector2D(-.62, -.6), FVector2D(-.14, -.62), FVector2D(.36, -.56), FVector2D(.82, -.44)})
		{
			P.Hub(C.X, C.Y, .5 + .42 * FMath::Sin(FMath::DegreesToRadians(47. * N++ + Phase)));
		}
		P.Path({0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12});
		P.KeepAll();
		P.Path({1, 6});
		P.Path({6, 10});
		P.Span(EDeck::Stone, Hub(2), Hub(5), 240.);
		P.Span(EDeck::Stone, Hub(5), Hub(11), 240.);
		P.Span(EDeck::Stone, Hub(0), Hub(7), 240.);
		for (const FIntPoint& T : {FIntPoint(0, 7), FIntPoint(3, 5), FIntPoint(12, 4), FIntPoint(11, 6), FIntPoint(9, 7), FIntPoint(5, 2), FIntPoint(8, 0)}) P.Throw(Hub(T.X), Hub(T.Y));
		P.Extra = 7;
		P.Tunnels = {P.Link(3, 4)};
		P.Arches = 2;
	}

	/** Islands wind in and up to a summit. Whoever flies skips a whole turn */
	void Stair(FDuckPlan& P, FRandomStream& Rng)
	{
		constexpr int32 Num = 12, Fine = 700;
		constexpr double Turns = 1.55 * UE_DOUBLE_TWO_PI;
		auto At = [](double T) { return FVector2D(FMath::Cos(T * Turns), FMath::Sin(T * Turns)) * (.95 * (1. - T)); };
		double Total = 0., Run = 0.;
		for (int32 I = 0; I < Fine; ++I) Total += FVector2D::Distance(At(double(I) / Fine), At(double(I + 1) / Fine));
		for (int32 I = 0; I <= Fine && P.At.Num() < Num; ++I)
		{
			if (I > 0) Run += FVector2D::Distance(At(double(I - 1) / Fine), At(double(I) / Fine));
			const int32 N = P.At.Num();
			if (Run + 1.e-6 < Total * N / (Num - 1) - (N == Num - 1 ? .002 : 0.)) continue;
			const FVector2D XY = At(double(I) / Fine);
			P.Hub(XY.X, XY.Y, .02 + .98 * N / (Num - 1));
			if (N > 0) P.Links.Emplace(N - 1, N);
		}
		P.KeepAll();
		auto Inward = [&](int32 I)
		{
			int32 Best = INDEX_NONE;
			for (int32 J = I + 4; J < Num; ++J) if (Best == INDEX_NONE || FVector2D::Distance(P.At[I], P.At[J]) < FVector2D::Distance(P.At[I], P.At[Best])) Best = J;
			return Best;
		};
		for (int32 I = 0; I < Num - 4; ++I) P.Throw(Hub(I), Hub(Inward(I)));
		const int32 First = Rng.RandRange(0, 1);
		P.Links.Emplace(First + 2, Inward(First + 2));
		P.Links.Emplace(First + 5, Inward(First + 5));
		P.Span(EDeck::Stone, Hub(First), Hub(Inward(First)), 240.);
		P.Span(EDeck::Stone, Hub(First + 3), Hub(Inward(First + 3)), 240.);
		P.Extra = 7;
		P.Tunnels = {4};
		P.Arches = 2;
	}

	// ---------------------------------------------------------------- 4 Ashen Caldera: a lava field, and islands tied together above it
	/** A shelf half around the crater, and three arms of islands that meet over its lava lake */
	void Bowl(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Floor = .04 + .08 * Rng.FRand();
		for (int32 I = 0; I < 5; ++I) { const FVector2D C = Polar(.47, 72. * I); P.Hub(C.X, C.Y, Floor + (I % 2 ? .08 : 0.)); }
		for (int32 I = 0; I < 5; ++I) { const FVector2D C = Polar(.92, 100. + 40. * I); P.Hub(C.X, C.Y, .95); }
		for (const double A : {-35., 35.}) { const FVector2D C = Polar(.92, A); P.Hub(C.X, C.Y, .2); }
		P.Path({0, 1, 2, 3, 4, 0});
		P.Path({5, 6, 7, 8, 9});
		P.Path({5, 11, 10, 9});
		P.Path({7, 3});
		P.Path({11, 1});
		P.KeepAll();
		P.Path({10, 4});
		P.Zone(EZone::Deep, 0., 0., .01, 0., 4700.);
		auto Add = [&](double R, double A, double Radius) { const FVector2D C = Polar(R, A); return P.AddIsle(C.X, C.Y, Radius, .92 + .1 * Rng.FRand()); };
		const int32 Heart = P.AddIsle(0., 0., 1700., 1.06);
		for (const FVector& Arm : {FVector(5, 108., 88.), FVector(7, 172., 190.), FVector(9, 252., 280.)})
		{
			const int32 Outer = Add(.55, Arm.Y, 1350.), Inner = Add(.27, Arm.Z, 1150.);
			P.Span(EDeck::Chain, Hub(int32(Arm.X)), Isle(Outer), 170., -170.);
			P.Span(EDeck::Chain, Isle(Outer), Isle(Inner), 170., -220.);
			P.Span(EDeck::Chain, Isle(Inner), Isle(Heart), 170., -110.);
		}
		P.Throw(Hub(0), Isle(6));
		P.Throw(Hub(1), Isle(2));
		P.Throw(Hub(3), Isle(4));
		P.Throw(Hub(2), Hub(6));
		P.Extra = 7;
		P.Pads = 2;
		P.Pools = 5;
		P.Tunnels = {P.Link(10, 11)};
	}

	/** A lava river through the crater, and a second way high above it */
	void RedRiver(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Tilt = Rng.FRandRange(-.05f, .05f);
		for (const FVector& H : {FVector(-.72, .4, .1), FVector(-.17, .44, .12), FVector(.4, .38, .08), FVector(.84, .5, .2), FVector(-.5, .84, .95), FVector(.02, .93, 1.), FVector(.52, .84, .95),
			FVector(-.68, -.44, .15), FVector(-.13, -.42, .06), FVector(.42, -.46, .12), FVector(.9, -.22, .2), FVector(.12, -.9, .3), FVector(-.5, -.86, .35)}) P.Hub(H.X, H.Y, H.Z + Tilt * H.X);
		P.Path({0, 1, 2, 3, 10, 9, 8, 7});
		P.Path({4, 5, 6, 3});
		P.Path({4, 0});
		P.Path({1, 8});
		P.Path({7, 12, 11});
		P.KeepAll();
		P.Path({11, 8});
		P.Path({11, 9});
		P.Zone(EZone::Deep, -1.3, -.22, -.42, .06, 1800.);
		P.Zone(EZone::Deep, -.42, .06, .36, -.06, 1800.);
		P.Zone(EZone::Deep, .36, -.06, 1.3, .22, 1800.);
		const int32 Gate = P.AddIsle(.13, .55, 1300., .98), Middle = P.AddIsle(.14, .1, 1600., 1.04);
		const int32 West = P.AddIsle(-.42, .13, 1250., .96), End = P.AddIsle(-.82, -.04, 1350., 1.02), East = P.AddIsle(.5, -.04, 1250., .94), Last = P.AddIsle(.68, .16, 1150., 1.);
		P.Span(EDeck::Chain, Hub(5), Isle(Gate), 170., -120.);
		P.Span(EDeck::Chain, Isle(Gate), Isle(Middle), 170., -260.);
		P.Span(EDeck::Chain, Isle(Middle), Isle(West), 170., -260.);
		P.Span(EDeck::Chain, Isle(West), Isle(End), 170., -200.);
		P.Span(EDeck::Chain, Isle(Middle), Isle(East), 170., -180.);
		P.Span(EDeck::Chain, Isle(East), Isle(Last), 170., -100.);
		P.Throw(Hub(8), Isle(Middle));
		P.Throw(Hub(7), Isle(End));
		P.Throw(Hub(9), Isle(East));
		P.Throw(Hub(1), Hub(5));
		P.Extra = 7;
		P.Pads = 3;
		P.Pools = 4;
		P.Tunnels = {P.Link(7, 12)};
	}

	/** A black mountain in the middle with islands in orbit, tied to three shelves at the rim */
	void BlackCrown(FDuckPlan& P, FRandomStream& Rng)
	{
		const double Floor = .05 + .08 * Rng.FRand();
		for (int32 I = 0; I < 6; ++I) { const FVector2D C = Polar(.52, 60. * I); P.Hub(C.X, C.Y, Floor + (I % 2 ? .06 : 0.)); }
		for (int32 I = 0; I < 6; ++I) { const FVector2D C = Polar(.94, 30. + 60. * I); P.Hub(C.X, C.Y, I % 2 ? .15 : .95); }
		P.Path({0, 1, 2, 3, 4, 5, 0});
		for (int32 I = 0; I < 6; ++I) P.Path({6 + I, (I + 1) % 6});
		P.KeepAll();
		for (int32 I = 1; I < 6; I += 2) P.Path({6 + I, I});
		for (int32 I = 0; I < 3; ++I)
		{
			const FVector2D A = Polar(.72, 60. + 120. * I + 28.), B = Polar(.78, 60. + 120. * I + 34.);
			P.Zone(EZone::Deep, A.X, A.Y, B.X, B.Y, 1500.);
		}
		const int32 Base = P.AddHill(0., 0., 3000., 1000.), Crown = P.AddHill(0., 0., 1300., 860.);
		P.Hills[Base].bSummit = true;
		P.Hills[Crown].On = Base;
		int32 Orbit[6];
		for (int32 I = 0; I < 6; ++I)
		{
			const FVector2D C = Polar(.335, 30. + 60. * I);
			Orbit[I] = P.AddIsle(C.X, C.Y, 1150., .93 + .12 * Rng.FRand());
		}
		for (int32 I = 0; I < 6; I += 2)
		{
			const FVector2D C = Polar(.6, 30. + 60. * I - 4.);
			const int32 Outer = P.AddIsle(C.X, C.Y, 1300., 1.);
			P.Span(EDeck::Chain, Hub(6 + I), Isle(Outer), 170., -120.);
			P.Span(EDeck::Chain, Isle(Outer), Isle(Orbit[I]), 170., -220.);
			P.Span(EDeck::Chain, Isle(Orbit[I]), Hill(Crown), 170., -140.);
			P.Span(EDeck::Chain, Isle(Orbit[I]), Isle(Orbit[I + 1]), 170., -160.);
			P.Throw(Hub((I + 2) % 6), Isle(Orbit[I + 1]));
		}
		P.Extra = 7;
		P.Pads = 2;
		P.Pools = 4;
		P.Tunnels = {P.Link(7, 2)};
	}

	// ---------------------------------------------------------------- 5 Obsidian Spire: streets below, roofs above
	void Courts(FDuckPlan& P, std::initializer_list<FIntVector> List) { for (const FIntVector& C : List) P.Hub(C.X, C.Y, C.Z / 100.); }

	/** Houses stand where four courts meet. Ramparts join neighbours of about one height */
	void Houses(FDuckPlan& P, FRandomStream& Rng, double Share, const TSet<FIntPoint>* Plots)
	{
		TMap<FIntPoint, int32> Built;
		for (int32 Y = -3; Y < 3; ++Y)
		{
			for (int32 X = -3; X < 3; ++X)
			{
				const double Pick = Rng.FRand();
				const double Wide = Rng.FRand();
				const double Tall = Rng.FRand();
				const double Throw = Rng.FRand();
				if (Pick > Share || (Plots && !Plots->Contains(FIntPoint(X, Y)))) continue;
				Built.Add(FIntPoint(X, Y), P.AddHill(X + .5, Y + .5, 1200. + 200. * FMath::RoundToDouble(2. * Wide), 560. + 285. * FMath::FloorToDouble(2.6 * Tall)));
				P.Hills.Last().bPad = Throw < .4;
			}
		}
		for (const auto& [Cell, House] : Built)
		{
			for (const FIntPoint& Step : {FIntPoint(1, 0), FIntPoint(0, 1)})
			{
				const int32* Next = Built.Find(Cell + Step);
				const double Pick = Rng.FRand();
				if (Next && Pick < .75) P.Span(EDeck::Rampart, Hill(House), Hill(*Next), 210.);
			}
		}
	}

	void TwoWalls(FDuckPlan& P, FRandomStream& Rng)
	{
		Courts(P, {{-2,-2,5},{0,-2,18},{2,-2,30},{2,0,40},{2,2,25},{0,2,10},{-2,2,0},{-2,0,25},
			{-1,-1,85},{0,-1,75},{1,-1,95},{1,0,80},{1,1,90},{0,1,75},{-1,1,100},{-1,0,80}});
		P.Path({1, 9}); P.Path({3, 11}); P.Path({5, 13}); P.Path({7, 15});
		P.Path({8, 9}); P.Path({10, 11}); P.Path({12, 13}); P.Path({14, 15});
		P.KeepAll();
		P.Path({0, 1, 2, 3, 4, 5, 6, 7, 0});
		P.Path({9, 10}); P.Path({11, 12}); P.Path({13, 14}); P.Path({15, 8});
		Houses(P, Rng, .66);
		P.Tunnels = {P.Link(8, 9), P.Link(12, 13)};
	}

	void ThreeTerraces(FDuckPlan& P, FRandomStream& Rng)
	{
		Courts(P, {{-2,2,95},{0,2,90},{2,2,100},
			{-3,0,40},{-2,0,48},{-1,0,52},{0,0,45},{1,0,55},{2,0,48},{3,0,42},
			{-2,-2,5},{0,-2,0},{2,-2,8}});
		P.Path({0, 1, 2}); P.Path({3, 4, 5, 6, 7, 8, 9}); P.Path({10, 11, 12});
		P.Path({0, 4, 10}); P.Path({2, 8, 12});
		P.KeepAll();
		P.Path({1, 6}); P.Path({6, 11});
		Houses(P, Rng, .66);
		P.Tunnels = {P.Link(0, 1), P.Link(11, 12)};
	}

	void TwinKeeps(FDuckPlan& P, FRandomStream& Rng)
	{
		Courts(P, {{-3,1,5},{-2,1,20},{-1,1,30},{-1,0,40},{-1,-1,25},{-3,-1,0},
			{3,1,85},{1,1,65},{1,0,60},{1,-1,75},{2,-1,90},{3,-1,100},
			{0,0,50},{-2,2,45},{0,2,60},{1,2,75}});
		P.Path({0, 1, 2, 3, 4, 5, 0}); P.Path({6, 7, 8, 9, 10, 11, 6}); P.Path({3, 12, 8});
		P.Path({1, 13, 14, 15, 7});
		P.KeepAll();
		Houses(P, Rng, .7);
		P.Tunnels = {P.Link(4, 5), P.Link(13, 14)};
	}
}

void FDuckPlan::Draw(int32 Chapter, int32 Variant, FRandomStream& Rng)
{
	using namespace DuckPlans;
	using FDrawing = void (*)(FDuckPlan&, FRandomStream&);
	static constexpr FDrawing Drawings[5][FDuckRegion::NumVariants] = {
		{CrownHill, LongRidge, BrokenShore},
		{TwinLakes, HighLake, SplitIce},
		{Moonwell, Serpent, Stair},
		{Bowl, RedRiver, BlackCrown},
		{TwoWalls, ThreeTerraces, TwinKeeps},
	};
	Drawings[Chapter - 1][Variant](*this, Rng);
	if (Chapter == 5)
	{
		// The fortress is drawn on its lattice
		constexpr double Cell = DuckRegionGen::Lattice / DuckRegionGen::Scale;
		for (FVector2D& C : At) C *= Cell;
		for (FHill& H : Hills) H.At *= Cell;
	}
}
