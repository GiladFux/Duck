#include "Stage/DuckRegionPlan.h"

/*
 * Invents the map of a stage instead of taking one of the drawings.
 * Every seed gets an outline, which is the shape of the whole land, one big feature that the map is about, one or two
 * smaller ones, and clearings, roads and hills around them. On top comes what makes each stage itself: lakes and an
 * aqueduct, islands over the void, chained isles over lava, a city. Several sketches are made and the best one wins.
 * Docs/MAPS.md says what makes one good.
 *
 * All places are rounded as soon as they are made and only compared by plain arithmetic, so every machine decides alike.
 * For the same reason no list of arguments holds more than one random number: compilers differ in which they take first.
 */
namespace DuckWild
{
	using EZone = FDuckRegion::EZone;
	using EDeck = FDuckRegion::EDeck;
	using FEnd = FDuckPlan::FEnd;

	constexpr double Cm = 1. / DuckRegionGen::Scale;
	constexpr double Shore = .16;		// clearings keep this far from the rim
	constexpr double Box = 1.112;		// the land fills the grid up to here
	constexpr double Disc = 3.785;		// how much land the round maps have
	constexpr double RoadGap = .19;		// a road passes other clearings by this
	constexpr int32 None = INDEX_NONE;

	/** What the map is about */
	enum EHeadline : int32
	{
		Mountain,	// two storeys with the tree on top
		Ridge,		// a wall through the land: cave, pass and the tree on its saddle
		Bays,		// sea between headlands, arches across
		Gorge,		// a drop right through the land
		Tables,		// great hills joined by arches from top to top
		Vale,		// the tree in a ring of rock
		Moat,		// the tree on an island
		Hundred,	// hills and nothing but hills
		Warren,		// caves through blocks of rock, close together. The small lands are made of them.
		NumHeadlines,
		Islands = NumHeadlines,	// the Moonlit Cliffs: nothing but clearings and causeways
		City					// the Obsidian Spire
	};

	/** The land as a whole, seen from above */
	enum EOutline : int32
	{
		Crescent,
		Ribbon,		// long, with a bend or two
		Elbow,
		Lobes,		// two lands and a neck
		Fork,		// three or four arms
		Loop,		// all the way round a sea or a mountain
		Comma,		// a great head with a tail around it
		Zigzag,
		Pear,		// broad at one end, a cape at the other
		Horseshoe,
		NumOutlines
	};
	constexpr int32 NumCities = 12, SmallCities = 3;	// the fortress has shapes of its own, the last ones are small

	double Snap(double V) { return FMath::RoundToDouble(V * 10000.) / 10000.; }
	FVector2D Snap(const FVector2D& P) { return FVector2D(Snap(P.X), Snap(P.Y)); }
	FVector2D Polar(double R, double Degrees) { return Snap(FVector2D(R, 0.).GetRotated(Degrees)); }
	double ToSegment(const FVector2D& P, const FVector2D& A, const FVector2D& B) { return FVector2D::Distance(P, FMath::ClosestPointOnSegment2D(P, A, B)); }
	double Turn(const FVector2D& A, const FVector2D& B, const FVector2D& C) { return (B - A) ^ (C - A); }
	bool DoCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		return Turn(A, B, C) * Turn(A, B, D) < 0. && Turn(C, D, A) * Turn(C, D, B) < 0.;
	}
	double Between(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		return DoCross(A, B, C, D) ? 0. : FMath::Min(FMath::Min(ToSegment(A, C, D), ToSegment(B, C, D)), FMath::Min(ToSegment(C, A, B), ToSegment(D, A, B)));
	}
	/** Ground a hill needs around its middle, as FDuckRegion::PlaceHills reckons it */
	double Extent(double Radius, double Rise)
	{
		return Radius + FMath::Max(FDuckRegion::HillRoad + Rise / 4.6, FMath::CeilToDouble(Rise / FDuckRegion::LedgeRise - 1.) * FDuckRegion::LedgeDepth) + 150.;
	}

	struct FSketch
	{
		struct FBarrier { FVector2D A, B; double Radius; int32 Group; EZone Kind; };
		struct FGroup { int32 Ways; bool bCave, bMust; };	// roads across, the first one through a cave
		struct FMass { FVector2D At; double Clear; };		// a hill, with all the ground it needs
		struct FRoad { int32 A, B; double Length; int32 Group; double Slant; FVector2D Mid; };

		FDuckPlan Plan;
		double Score = -1.e9;

		FSketch(FRandomStream& InRng, int32 InChapter, EHeadline InHeadline, int32 InOutline, int32 InClearings, double InPatience, double InBreadth)
			: Rng(InRng), Chapter(InChapter), Headline(InHeadline), Outline(InOutline), Clearings(InClearings), Patience(InPatience), Breadth(InBreadth) {}

		/** False if this one came to nothing */
		bool Make()
		{
			if (Headline == City) return DrawCity();
			if (!DrawCoast()) return false;
			if (Headline != Islands)
			{
				if (!DrawHeadline()) return false;
				DrawAside();
				if (Chapter == 2 && Headline != Warren && !DrawAqueduct()) return false;
				if (Headline != Warren) DrawBlocks(2);
			}
			const int32 First = Plan.At.Num();
			DrawHubs();
			JoinParts(First);
			if (Plan.At.Num() < Fewest()) return false;
			if (!DrawRoads()) return false;
			DrawRest();
			if (Chapter == 2 && !DrawLakes()) return false;
			if (Chapter == 4 && !DrawIsles()) return false;
			return Headline == Islands ? JudgeIslands() : Judge();
		}

	private:
		FRandomStream& Rng;
		int32 Chapter;
		EHeadline Headline;
		int32 Outline;				// one of EOutline, or of the shapes in DrawCity
		int32 Clearings;
		double Patience;			// how many times longer the way around may be before a road is worth it
		double Breadth;
		TArray<FBarrier> Barriers;
		TArray<FGroup> Groups;
		TArray<FMass> Masses;
		TArray<FIntPoint> Apart;	// clearings that must not get a road between them: an arch leads there
		TArray<FRoad> Roads;
		int32 Inner = None;			// the clearing on the island or inside the ring
		double Longest = 0.;		// the longest way between two clearings
		FVector2D Heart = FVector2D::ZeroVector;	// the widest place of the land
		double Wide = 0.;			// how far its rim is from there
		double Area = 0.;

		double Coastal() const { return Breadth < 1. ? .128 : Shore; }
		int32 Fewest() const { return Breadth < .85 ? 6 : Breadth < 1. ? 9 : 11; }
		double Pick(double A, double B) { return FMath::Lerp(A, B, double(Rng.FRand())); }
		bool Chance(double P) { return Rng.FRand() < P; }
		FVector2D PickPolar(double Near, double Far)
		{
			const double R = Pick(Near, Far);
			return Polar(R, Pick(0., 360.));
		}
		/** Somewhere between two corners */
		FVector2D PickIn(const FVector2D& Low, const FVector2D& High)
		{
			const double X = Pick(Low.X, High.X);
			return Snap(FVector2D(X, Pick(Low.Y, High.Y)));
		}

		int32 AddGroup(int32 Ways, bool bCave, bool bMust) { return Groups.Add({Ways, bCave, bMust}); }
		void Wall(EZone Kind, int32 Group, double Radius, TConstArrayView<FVector2D> Points)
		{
			for (int32 I = 1; I < Points.Num(); ++I)
			{
				const FVector2D A = Snap(Points[I - 1]), B = Snap(Points[I]);
				Plan.Zone(Kind, A.X, A.Y, B.X, B.Y, Radius);
				Barriers.Add({A, B, Radius * Cm, Group, Kind});
			}
		}
		int32 Hill(const FVector2D& Where, double Radius, double Rise, int32 On = None)
		{
			const FVector2D P = Snap(Where);
			const int32 I = Plan.AddHill(P.X, P.Y, FMath::RoundToDouble(Radius), FMath::RoundToDouble(Rise));
			Plan.Hills[I].On = On;
			if (On == None) Masses.Add({P, (Extent(Radius, Rise) - 100.) * Cm});
			else Plan.Hills[On].bSummit = true;
			return I;
		}
		int32 Tree(const FVector2D& Where, double Radius, double Rise, int32 On = None)
		{
			const int32 I = Hill(Where, Radius, Rise, On);
			Plan.Hills[I].bTree = Chapter == 1;
			return I;
		}
		int32 AddHub(const FVector2D& Where) { const FVector2D P = Snap(Where); return Plan.Hub(P.X, P.Y, 0.); }
		void Arch(const FEnd& A, const FEnd& B) { Plan.Span(EDeck::Arch, A, B, 270., 180.); }
		/** An arch from clearing to clearing, over whatever lies between, with a bare path up to both ends of it */
		void Arch(int32 A, int32 B)
		{
			Apart.Emplace(A, B);
			Arch({FEnd::Hub, A}, {FEnd::Hub, B});
			for (const FIntPoint End : {FIntPoint(A, B), FIntPoint(B, A)})
			{
				const FVector2D From = Plan.At[End.X], To = Snap(FMath::Lerp(From, Plan.At[End.Y], .42));
				Plan.Zone(EZone::Flat, From.X, From.Y, To.X, To.Y, 650.);
			}
		}

		/** Distance to everything big that stands there already */
		double Room(const FVector2D& P) const
		{
			double Free = Inland(P) - .018;
			for (const FBarrier& B : Barriers) Free = FMath::Min(Free, ToSegment(P, B.A, B.B) - B.Radius);
			for (const FMass& M : Masses) Free = FMath::Min(Free, FVector2D::Distance(P, M.At) - M.Clear);
			return Free;
		}
		double Nearest(const FVector2D& P) const
		{
			double Near = 9.;
			for (const FVector2D& Hub : Plan.At) Near = FMath::Min(Near, FVector2D::Distance(P, Hub));
			return Near;
		}
		/** The widest of some random places, or false if none has this much room */
		bool FindPlace(double Need, FVector2D& OutAt)
		{
			double Best = Need;
			bool bAny = false;
			for (int32 Try = 0; Try < 40; ++Try)
			{
				const FVector2D P = Anywhere();
				const double Free = FMath::Min(Room(P), Need + .1);
				if (Free <= Best) continue;
				Best = Free;
				OutAt = P;
				bAny = true;
			}
			return bAny;
		}

		bool PlaceTree()
		{
			const double Radius = Breadth < .85 ? Pick(2150., 2350.) : Pick(2250., 2700.);
			const double Rise = Pick(1250., 1500.);
			FVector2D At;
			if (!FindPlace((Extent(Radius, Rise) - 100.) * Cm, At)) return false;
			Tree(At, Radius, Rise);
			return true;
		}

		/** How far P lies inside the rim of the land */
		double Inland(const FVector2D& P) const
		{
			double Inside = -9.;
			for (const FDuckRegion::FZone& L : Plan.Coast)
			{
				const FVector2D Way = L.B - L.A;
				const double T = Way.IsNearlyZero() ? 0. : FMath::Clamp(((P - L.A) | Way) / Way.SizeSquared(), 0., 1.);
				Inside = FMath::Max(Inside, L.Radius * Cm * FMath::Lerp(1., L.Widen, T) - FVector2D::Distance(P, L.A + Way * T));
			}
			return Inside;
		}
		/** The way to the rim */
		double Reach(const FVector2D& From, const FVector2D& Way) const
		{
			double D = 0.;
			while (D < 2.6 && Inland(From + Way * D) > 0.) D += .02;
			return D;
		}
		FVector2D Anywhere()
		{
			FVector2D P = Heart;
			for (int32 Try = 0; Try < 16; ++Try)
			{
				P = PickIn({-Box * Breadth, -Box * Breadth}, {Box * Breadth, Box * Breadth});
				if (Inland(P) > .1) return P;
			}
			return Heart;
		}

		/** The shape of the whole land. Never round, and it touches the edge of the grid all round. */
		bool DrawCoast()
		{
			for (int32 Try = 0; Try < 12; ++Try) if (TryCoast()) return true;
			return false;
		}
		bool TryCoast()
		{
			Plan.Coast.Reset();
			Wide = 0.;
			TArray<FVector, TInlineAllocator<16>> Points;	// place, and half the width of the land there
			TArray<FIntPoint, TInlineAllocator<16>> Lines;
			auto Line = [&](std::initializer_list<FVector> Stops)
			{
				for (const FVector& P : Stops)
				{
					if (&P != Stops.begin()) Lines.Emplace(Points.Num() - 1, Points.Num());
					Points.Add(P);
				}
			};
			const bool bRing = Headline == Vale || Headline == Moat;	// these fill a head of their own
			double Rock = .25;	// how often the bays are filled with rock instead of sea
			switch (Outline)
			{
			case Crescent:
			{
				const double Half = Pick(100., 128.), Middle = Pick(.40, .45), Tip = Pick(.30, .38);
				constexpr int32 Steps = 7;
				for (int32 I = 0; I <= Steps; ++I)
				{
					const double T = 2. * I / Steps - 1.;
					const FVector2D P = FVector2D(.70, 0.).GetRotated(T * Half);
					if (I) Lines.Emplace(I - 1, I);
					Points.Emplace(P.X, P.Y, FMath::Lerp(Middle, Tip, T * T));
				}
				break;
			}
			case Ribbon:
			{
				const double Bow = Pick(.22, .42) * (Chance(.5) ? 1. : -1.);
				if (Chance(.5)) Line({{-1.02, -Bow, .40}, {-.35, .8 * Bow, .46}, {.35, -.8 * Bow, .46}, {1.02, Bow, .40}});
				else Line({{-1.0, -.6 * Bow, .42}, {0., 1.2 * Bow, .52}, {1.0, -.6 * Bow, .42}});
				break;
			}
			case Elbow:
				Line({{.68, -.62, .42}, {-.02, -.66, .46}, {-.62, -.62, .48}, {-.66, -.02, .46}, {-.62, .68, .42}});
				break;
			case Lobes:
				Line({{-.56, -.44, .60}, {0., Pick(-.12, .12), .30}, {.56, .46, .58}});
				break;
			case Fork:
			{
				Points.Emplace(0., 0., .46);
				const int32 Arms = Rng.RandRange(3, 4);
				for (int32 I = 0; I < Arms; ++I)
				{
					const FVector2D P = FVector2D(Arms == 3 ? .86 : .96, 0.).GetRotated(45. + I * 360. / Arms + Pick(-13., 13.));
					Lines.Emplace(0, Points.Num());
					Points.Emplace(P.X, P.Y, Arms == 3 ? .40 : .36);
				}
				break;
			}
			case Loop:
			{
				Rock = .5;
				const double Thin = Pick(.33, .37), Slim = Pick(.56, .70);
				Line({{-.74, -.5 * Slim, Thin + .03}, {-.46, -Slim, Thin}, {.46, -Slim, Thin}, {.74, -.5 * Slim, Thin + .03}, {.74, .5 * Slim, Thin}, {.46, Slim, Thin}, {-.46, Slim, Thin + .03}, {-.74, .5 * Slim, Thin}});
				Lines.Emplace(7, 0);
				break;
			}
			case Comma:
				if (bRing) Line({{-.30, -.30, .80}});
				else Line({{-.40, -.36, .66}});
				Lines.Emplace(0, 1);
				Points.Emplace(.34, -.72, .32);
				Line({{.78, -.36, .30}, {.80, .26, .30}, {.46, .74, .32}});
				Lines.Emplace(1, 2);
				break;
			case Zigzag:
			{
				const double Slant = Pick(.50, .70);
				Line({{-.72, .70, .37}, {.54, .72, .36}, {-Slant + .06, -.70, .36}, {.72, -.70, .37}});
				break;
			}
			case Pear:
				Line({{-.80, -.80, .28}, {-.30, -.34, .40}, {.32, .32, bRing ? .80 : .70}});
				break;
			default:	// Horseshoe
				Line({{-.64, .74, .37}, {-.74, 0., .38}, {-.54, -.62, .42}, {.54, -.62, .42}, {.74, 0., .38}, {.64, .74, .37}});
				break;
			}
			// No two alike, and turned any way
			const double Spin = Pick(0., 360.);
			FVector2D Low(9., 9.), High(-9., -9.);
			for (FVector& P : Points)
			{
				const double X = P.X + Pick(-.055, .055);
				const double Y = P.Y + Pick(-.055, .055);
				const FVector2D XY = FVector2D(X, Y).GetRotated(Spin);
				P = FVector(XY, P.Z * (bRing ? 1. : Pick(.93, 1.08)));
				Low = FVector2D::Min(Low, XY - FVector2D(P.Z));
				High = FVector2D::Max(High, XY + FVector2D(P.Z));
			}
			const double Fit = FMath::Min(1.18, 2. * Box / (High - Low).GetMax()) * Breadth;
			if (Fit < .88 * Breadth) return false;
			const FVector2D Middle = (Low + High) * .5;
			for (const FIntPoint& L : Lines)
			{
				const FVector &A = Points[L.X], &B = Points[L.Y];
				Plan.Coast.Add({Snap((FVector2D(A) - Middle) * Fit), Snap((FVector2D(B) - Middle) * Fit), FMath::RoundToDouble(A.Z * Fit / Cm), EZone::Flat, 0., Snap(B.Z / A.Z)});
			}
			Plan.Core = Chance(Rock) ? 1. : -1.;
			Plan.Outline = Outline;

			// How large, how wide, and how far from a circle
			TArray<FVector2D> Inside;
			FVector2D Sum = FVector2D::ZeroVector;
			for (int32 Y = -22; Y <= 22; ++Y)
			{
				for (int32 X = -22; X <= 22; ++X)
				{
					const FVector2D P(X * .05, Y * .05);
					const double In = Inland(P);
					if (In <= 0.) continue;
					Inside.Add(P);
					Sum += P;
					if (In > Wide) { Wide = In; Heart = P; }
				}
			}
			Area = Inside.Num() * .0025;
			double Far = 0.;
			for (const FVector2D& P : Inside) Far = FMath::Max(Far, FVector2D::Distance(P, Sum / Inside.Num()));
			return Area > .56 * Disc * Breadth * Breadth && Area < .72 * UE_DOUBLE_PI * Far * Far && Wide > (bRing ? .75 : 0.);
		}

		/** A bay from the rim inwards, with a headland clearing on both sides and an arch between them */
		bool Bay(double Angle, double Deep, bool bCareful)
		{
			const double Radius = Pick(1650., 2000.);
			const double Slew = Pick(-9., 9.);
			const double Far = Reach(Heart, Polar(1., Angle));
			const FVector2D Mouth = Heart + Polar(Far + .2, Angle), Tip = Heart + Polar(Far * (1. - Deep), Angle + Slew);
			const double Out = FMath::Max(.35, Far - Pick(.28, .34));
			const double Side = FMath::RadiansToDegrees((Radius + 2550.) * Cm / Out);
			const FVector2D A = Heart + Polar(Out, Angle - Side), B = Heart + Polar(Out, Angle + Side);
			if (Inland(A) < Shore || Inland(B) < Shore || Nearest(A) < .27 || Nearest(B) < .27) return false;
			if (bCareful && (Room(Tip) < .2 || Room(A) < .13 || Room(B) < .13)) return false;
			Wall(EZone::Deep, AddGroup(0, false, false), Radius, {Mouth, Tip});
			const int32 West = AddHub(A), East = AddHub(B);
			Arch(West, East);
			return true;
		}

		bool DrawHeadline()
		{
			switch (Headline)
			{
			case Mountain:
			{
				const double Radius = Pick(3650., 3900.);
				const double Rise = Pick(900., 1100.);
				FVector2D At;
				if (!FindPlace((Extent(Radius, Rise) - 700.) * Cm, At)) return false;
				const int32 Base = Hill(At, Radius, Rise);
				Tree(At, 1950., Pick(850., 1050.), Base);
				return true;
			}
			case Ridge:
			{
				const FVector2D Gap = Snap(Heart + PickPolar(0., .3 * Wide));
				const FVector2D Way = Polar(1., Pick(0., 360.)), Aside(-Way.Y, Way.X);
				const double Radius = Pick(1500., 1900.);
				const double Saddle = Pick(2300., 2550.);
				Tree(Gap, Saddle, Pick(1300., 1500.));
				const int32 Closed = Rng.RandRange(0, 3);	// neither end, one, or both reach the rim
				const double Far[] = {Reach(Gap, -Way), Reach(Gap, Way)};
				const bool bShut[] = {(Closed & 1) != 0 || Far[0] < .82, (Closed & 2) != 0 || Far[1] < .82};
				const int32 Group = AddGroup(bShut[0] && bShut[1] ? 3 : 2, true, true);
				for (int32 Hand = 0; Hand < 2; ++Hand)
				{
					const double Sign = Hand ? 1. : -1.;
					const double End = bShut[Hand] ? Far[Hand] + .2 : Far[Hand] - Pick(.36, .46);
					const double Lean = Pick(-.3, .3) * FMath::Min(1., End);
					const double Bulge = Pick(-.10, .10);
					if (End < .44) continue;
					const FVector2D From = Gap + Way * (Sign * .30) + Aside * (.3 * Lean), To = Gap + Way * (Sign * End) + Aside * (Lean * End);
					Wall(EZone::Rock, Group, Radius, {From, (From + To) * .5 + Aside * Bulge, To});
				}
				return true;
			}
			case Bays:
			{
				const int32 Num = Rng.RandRange(2, 3);
				double Angle = Pick(0., 360.);
				int32 Cut = 0;
				for (int32 I = 0; I < Num; ++I)
				{
					Cut += Bay(Angle, Pick(.48, .60), false);
					Angle += Num == 2 ? Pick(110., 180.) : Pick(108., 128.);
				}
				PlaceTree();
				return Cut > 0;
			}
			case Gorge:
			{
				const double Radius = Pick(1150., 1300.);
				const FVector2D On = Snap(Heart + PickPolar(0., .5 * Wide));
				// The shortest way through the land
				FVector2D Way = FVector2D::ZeroVector;
				double Short = 9.;
				for (int32 I = 0; I < 4; ++I)
				{
					const FVector2D Try = Polar(1., Pick(0., 180.));
					const double Through = Reach(On, Try) + Reach(On, -Try);
					if (Through < Short) { Short = Through; Way = Try; }
				}
				const FVector2D Aside(-Way.Y, Way.X);
				const double Back = Reach(On, -Way), Front = Reach(On, Way);
				const FVector2D P1 = On - Way * .3 * Back + Aside * Pick(-.13, .13), P2 = On + Way * .3 * Front + Aside * Pick(-.13, .13);
				const FVector2D P0 = On - Way * (Back + .2) + Aside * Pick(-.2, .2), P3 = On + Way * (Front + .2) + Aside * Pick(-.2, .2);
				Wall(EZone::Deep, AddGroup(2, false, true), Radius, {P0, P1, P2, P3});
				const FVector2D Mid = FMath::Lerp(P1, P2, Pick(.35, .65)), Along = (P2 - P1).GetSafeNormal();
				const FVector2D Off = FVector2D(-Along.Y, Along.X) * ((Radius + 2500.) * Cm);
				if (Inland(Mid + Off) < Shore || Inland(Mid - Off) < Shore) return false;
				const int32 A = AddHub(Mid + Off), B = AddHub(Mid - Off);
				Arch(A, B);
				PlaceTree();
				return true;
			}
			case Tables:
			{
				const int32 Num = Rng.RandRange(2, 4);
				const double Phase = Pick(0., 360.);
				const FVector2D Middle = Heart + PickPolar(0., .2 * Wide);
				TArray<int32> Tops;
				for (int32 I = 0; I < Num; ++I)
				{
					// Two stand side by side, three in a triangle, four in a square
					const double Away = Num == 2 ? .205 : Num == 3 ? .235 : .295;
					const FVector2D Off = Polar(Away, Phase + I * 360. / Num + Pick(-6., 6.));
					const double Radius = Pick(1950., 2250.);
					const double Rise = Pick(1200., 1450.);
					if (Inland(Middle + Off) < (Extent(Radius, Rise) - 900.) * Cm) return false;
					const int32 Top = I == 0 ? Tree(Middle + Off, 2350., 1450.) : Hill(Middle + Off, Radius, Rise);
					Plan.Hills[Top].Face = Snap(Middle + Off * 4.);
					Plan.Hills[Top].bPad = I == 1;
					Tops.Add(Top);
				}
				for (int32 I = 0; I < (Num == 2 ? 1 : Num); ++I) Arch({FEnd::Hill, Tops[I]}, {FEnd::Hill, Tops[(I + 1) % Num]});
				return true;
			}
			case Vale:
			case Moat:
			{
				const bool bSea = Headline == Moat;
				const double Open = Pick(0., 360.);
				const FVector2D Middle = Snap(Heart);
				const double Around = Pick(.41, .43), Radius = bSea ? Pick(1000., 1120.) : Pick(1100., 1300.);
				const double Gap = bSea ? 0. : Pick(55., 80.);
				const int32 Pieces = 8;
				TArray<FVector2D> Arc;
				for (int32 I = 0; I <= Pieces; ++I)
				{
					const double Angle = Open + Gap + (360. - 2. * Gap) * I / Pieces;
					// The last piece meets the first one
					Arc.Add(bSea && I == Pieces ? Arc[0] : Middle + Polar(Around * Pick(.95, 1.05), Angle));
				}
				Wall(bSea ? EZone::Deep : EZone::Rock, AddGroup(bSea ? 2 : 2, !bSea, true), Radius, Arc);
				Inner = AddHub(Middle + Polar(.175, Open));
				const double Broad = Pick(2150., 2300.);
				Tree(Middle - Polar(.125, Open), Broad, Pick(1200., 1400.));
				if (bSea)
				{
					const FVector2D Bank = Middle + Polar(Around * 1.02 + (Radius + 2500.) * Cm, Open);
					if (Inland(Bank) < .13) return false;
					Arch(Inner, AddHub(Bank));
				}
				return true;
			}
			case Warren:
				return (Chapter != 1 || PlaceTree()) && (Chapter != 2 || DrawAqueduct()) && DrawBlocks(Breadth < .85 ? 3 : 4) >= 2;
			default:
				return PlaceTree();
			}
		}

		/** Smaller features beside the big one */
		void DrawAside()
		{
			int32 Left = Headline == Warren ? 0 : Headline == Hundred ? 3 : Headline == Vale || Headline == Moat ? 1 : Rng.RandRange(1, 2);
			const int32 First = Rng.RandRange(0, 3);
			for (int32 I = 0; I < 4 && Left > 0; ++I)
			{
				const int32 Kind = (First + I) % 4;
				const double Angle = Pick(0., 360.);
				if (Kind == 0 && Headline != Bays && Headline != Gorge && Headline != Moat && Headline != Hundred)
				{
					// One lonely bay
					if (Wide > .55 && Bay(Angle, Pick(.40, .52), true)) --Left;
				}
				else if (Kind == 1 && Headline != Ridge && Headline != Vale && Headline != Gorge && Headline != Moat)
				{
					// A short crest with a cave or a pass
					FVector2D At;
					if (!FindPlace(.17, At)) continue;
					const FVector2D Along = Polar(Pick(.12, .18), Angle);
					if (Room(At + Along) < .13 || Room(At - Along) < .13) continue;
					Wall(EZone::Rock, AddGroup(1, true, false), Pick(1350., 1650.), {At - Along, At + Along});
					--Left;
				}
				else if (Kind == 2 && Headline != Mountain)
				{
					// A hill on a hill
					const double Rise = Pick(800., 850.);
					FVector2D At;
					if (!FindPlace(Extent(2550., Rise) * Cm, At)) continue;
					const int32 Base = Hill(At, 2550., Rise);
					Hill(At, 1000., Pick(780., 850.), Base);
					--Left;
				}
				else if (Kind == 3 && Headline != Tables)
				{
					// Twins with an arch from top to top
					const double Rise = Pick(1000., 1130.);
					const double Clear = (Extent(1400., Rise) - 100.) * Cm;
					FVector2D At;
					if (!FindPlace(.2, At)) continue;
					for (int32 Spin = 0; Spin < 6; ++Spin)
					{
						const FVector2D Off = Polar(.150, Angle + 30. * Spin);
						if (Room(At + Off) < Clear || Room(At - Off) < Clear) continue;
						const int32 A = Hill(At + Off, 1400., Rise), B = Hill(At - Off, 1400., Rise - 90.);
						Plan.Hills[A].Face = Snap(At + Off * 4.);
						Plan.Hills[B].Face = Snap(At - Off * 4.);
						Plan.Hills[B].bPad = true;
						Arch({FEnd::Hill, A}, {FEnd::Hill, B});
						--Left;
						break;
					}
				}
			}
			bool bTree = false;
			for (const FDuckPlan::FHill& H : Plan.Hills) bTree |= H.bTree;
			if (!bTree && Chapter == 1) PlaceTree();
			FVector2D Lake;
			if (Chapter == 4 && Headline != Moat && Headline != Gorge && FindPlace(.21, Lake))
			{
				// A lake of lava for the isles to hang over
				const double Radius = Pick(2300., 3300.);
				Wall(EZone::Deep, AddGroup(0, false, false), Radius, {Lake, Lake + PickPolar(.02, .07)});
			}
		}

		/** Blocks of rock, with open country in front of both ends of their caves */
		int32 DrawBlocks(int32 Num)
		{
			using FBlock = FDuckRegion::FBlock;
			while (Num-- > 0)
			{
				double Best = 0.;
				FDuckPlan::FBlock Found = {};
				for (int32 Try = 0; Try < 90; ++Try)
				{
					const FVector2D At = Anywhere();
					const FVector2D Way = Polar(1., Pick(0., 180.)), Through(-Way.Y, Way.X);
					const double Reach = Pick(950., 1500.);
					const double Half = Pick(1130., 1310.);
					const double Rise = Pick(1120., 1260.);
					const double Need = (Half + FBlock::Skirt) * Cm, Out = Need + 600. * Cm;
					const FVector2D End = Way * (Reach * Cm);
					const double Free = FMath::Min3(Room(At), Room(At + End), Room(At - End)) - Need;
					if (FMath::Min(Free, .05) <= Best || Inland(At + Through * Out) < .05 || Inland(At - Through * Out) < .05) continue;
					Best = Free;
					Found = {Snap(At - End), Snap(At + End), FMath::RoundToDouble(Half), FMath::RoundToDouble(Rise)};
				}
				if (Best <= 0.) break;
				Plan.Blocks.Add(Found);
				for (const double T : {0., .5, 1.}) Masses.Add({FMath::Lerp(Found.A, Found.B, T), (Found.Half + FBlock::Skirt - 80.) * Cm});
			}
			return Plan.Blocks.Num();
		}

		/** Two towers of rock with the frozen aqueduct between them */
		bool DrawAqueduct()
		{
			for (int32 Try = 0; Try < 60; ++Try)
			{
				const double Rise = Pick(1000., 1150.);
				const double Clear = (Extent(1000., Rise) - 300.) * Cm;
				const FVector2D A = Anywhere();
				const double Angle = Pick(0., 360.);
				const FVector2D B = Snap(A + Polar(Pick(.42, .66), Angle));
				if (Room(A) < Clear || Room(B) < Clear) continue;
				if (Masses.ContainsByPredicate([&](const FMass& M) { return ToSegment(M.At, A, B) < .75 * M.Clear; })) continue;
				const int32 West = Hill(A, 1000., Rise), East = Hill(B, 1000., Rise);
				Plan.Hills[West].bPad = Plan.Hills[East].bPad = true;
				Plan.Span(EDeck::Aqueduct, {FEnd::Hill, West}, {FEnd::Hill, East}, 240.);
				return true;
			}
			return false;
		}

		bool IsHubFree(const FVector2D& P) const
		{
			if (Inland(P) < Coastal()) return false;
			for (const FBarrier& B : Barriers) if (ToSegment(P, B.A, B.B) < B.Radius + .092) return false;
			for (const FMass& M : Masses) if (FVector2D::Distance(P, M.At) < M.Clear + .062) return false;
			return true;
		}

		/** A road can lead here from one of the clearings */
		bool IsJoined(const FVector2D& P)
		{
			if (Plan.At.IsEmpty()) return true;
			const int32 New = Plan.At.Add(P);
			bool bJoined = false;
			FRoad R;
			for (int32 I = 0; I < New && !bJoined; ++I) bJoined = FindRoad(I, New, R) && (R.Group == None || Groups[R.Group].Ways > 0);
			Plan.At.Pop();
			return bJoined;
		}

		void DrawHubs()
		{
			bool bClose = false;
			double Spacing = (Headline == Islands ? Pick(.38, .43) : Headline == Hundred ? .32 : Pick(.275, .315)) * FMath::Max(Breadth, .95);
			// The first ones hold the ends of the land together
			for (const FDuckRegion::FZone& Lobe : Plan.Coast)
			{
				for (int32 End = 0; End < 2 && Plan.At.Num() < (Breadth < 1. ? 3 : Clearings - 3); ++End)
				{
					const FVector2D From = End ? Lobe.B : Lobe.A;
					const double Free = FMath::Max(0., Lobe.Radius * Cm * (End ? Lobe.Widen : 1.) - Coastal());
					for (int32 Try = 0; Try < 8; ++Try)
					{
						const FVector2D P = Snap(From + PickPolar(0., Free));
						if (!IsHubFree(P) || Nearest(P) < Spacing) continue;
						AddHub(P);
						break;
					}
				}
			}
			while (Plan.At.Num() < Clearings)
			{
				FVector2D Best = FVector2D::ZeroVector;
				if (bClose) Spacing = .26;
				double Widest = Spacing;
				for (int32 Try = 0; Try < 90; ++Try)
				{
					const FVector2D P = Anywhere();
					const double Near = FMath::Min(Nearest(P), 1.45 * Spacing);
					if (Near <= Widest || !IsHubFree(P) || (Breadth < 1. && Headline != Islands && !IsJoined(P))) continue;
					Widest = Near;
					Best = P;
				}
				if (Widest > Spacing) { AddHub(Best); continue; }
				// Where the land is crowded they move closer together
				if (bClose || Plan.At.Num() >= Fewest() || Headline == Islands) break;
				bClose = true;
			}
		}

		/**
		 * Clearings that no road can reach move to where they join the land together. The first few belong to the big
		 * features and stay.
		 */
		void JoinParts(int32 First)
		{
			for (int32 Round = 0; Round < 8; ++Round)
			{
				const int32 Num = Plan.At.Num();
				TArray<int32, TInlineAllocator<20>> Part;
				for (int32 I = 0; I < Num; ++I) Part.Add(I);
				FRoad R;
				for (int32 A = 0; A < Num; ++A)
				{
					for (int32 B = A + 1; B < Num; ++B)
					{
						if (Part[A] == Part[B] || !FindRoad(A, B, R) || (R.Group != None && Groups[R.Group].Ways == 0)) continue;
						const int32 Old = Part[B], New = Part[A];
						for (int32& I : Part) if (I == Old) I = New;
					}
				}
				if (!Part.ContainsByPredicate([&](int32 I) { return I != Part[0]; })) return;

				FVector2D Best = FVector2D::ZeroVector;
				int32 Most = 1;
				for (int32 Try = 0; Try < 90 && Num < 16; ++Try)
				{
					const FVector2D P = Anywhere();
					if (Nearest(P) < .26 || !IsHubFree(P)) continue;
					Plan.At.Add(P);
					TArray<int32, TInlineAllocator<20>> Met;
					for (int32 I = 0; I < Num; ++I) if (FindRoad(I, Num, R) && R.Group == None) Met.AddUnique(Part[I]);
					Plan.At.Pop();
					if (Met.Num() <= Most) continue;
					Most = Met.Num();
					Best = P;
				}
				if (Most > 1) { AddHub(Best); continue; }
				// No room for one in between: a clearing of the smallest part gives up its place
				int32 Lone = None, Few = Num;
				for (int32 I = First; I < Num; ++I)
				{
					int32 Size = 0;
					for (const int32 Other : Part) Size += Other == Part[I];
					if (Size <= Few) { Few = Size; Lone = I; }
				}
				if (Lone == None) return;
				Plan.At.RemoveAt(Lone);
				Plan.Level.RemoveAt(Lone);
			}
		}

		/** A road from here to there, if the land allows one */
		bool FindRoad(int32 A, int32 B, FRoad& Out) const
		{
			const FVector2D& P = Plan.At[A];
			const FVector2D& Q = Plan.At[B];
			Out = {A, B, FVector2D::Distance(P, Q), None, 1., (P + Q) * .5};
			if (Out.Length < .256 || Out.Length > .74 || Apart.Contains(FIntPoint(A, B)) || Apart.Contains(FIntPoint(B, A))) return false;
			for (int32 I = 0; I < Plan.At.Num(); ++I) if (I != A && I != B && ToSegment(Plan.At[I], P, Q) < RoadGap) return false;
			for (const FMass& M : Masses) if (ToSegment(M.At, P, Q) < M.Clear + .02) return false;
			for (double T = .1; T < .95; T += .1) if (Inland(FMath::Lerp(P, Q, T)) < (Headline == Islands ? -.02 : .055)) return false;
			bool bThrough = true;
			for (const FBarrier& Wall : Barriers)
			{
				if (Between(P, Q, Wall.A, Wall.B) > Wall.Radius + .045) continue;
				if (Out.Group != None && Out.Group != Wall.Group) return false;
				if (Out.Group == None) bThrough = false;
				Out.Group = Wall.Group;
				if (!DoCross(P, Q, Wall.A, Wall.B)) continue;
				// Straight across, and only once
				if (bThrough) return false;
				bThrough = true;
				const double Slant = FMath::Abs((Q - P).GetSafeNormal() ^ (Wall.B - Wall.A).GetSafeNormal());
				if (Slant < .74) return false;
				Out.Slant = Slant;
				const double Far = FMath::Abs(Turn(Wall.A, Wall.B, P)), Beyond = FMath::Abs(Turn(Wall.A, Wall.B, Q));
				Out.Mid = FMath::Lerp(P, Q, Far / (Far + Beyond));
			}
			return bThrough;
		}
		bool Fits(const FRoad& New) const
		{
			const FVector2D Way = (Plan.At[New.B] - Plan.At[New.A]).GetSafeNormal();
			int32 Ways[2] = {};
			for (const FRoad& Old : Roads)
			{
				if (DoCross(Plan.At[New.A], Plan.At[New.B], Plan.At[Old.A], Plan.At[Old.B])) return false;
				for (int32 End = 0; End < 2; ++End)
				{
					const int32 Hub = End ? New.B : New.A;
					if (Old.A != Hub && Old.B != Hub) continue;
					const FVector2D Other = (Plan.At[Old.A == Hub ? Old.B : Old.A] - Plan.At[Hub]).GetSafeNormal();
					if ((Other | (End ? -Way : Way)) > .82 || ++Ways[End] >= 5) return false;
				}
			}
			return true;
		}
		/** The longest way between any two clearings */
		double Farthest() const
		{
			double Far = 0.;
			for (int32 A = 0; A < Plan.At.Num(); ++A) for (int32 B = A + 1; B < Plan.At.Num(); ++B) Far = FMath::Max(Far, Walk(A, B));
			return Far;
		}
		double Walk(int32 From, int32 To) const
		{
			TArray<double, TInlineAllocator<20>> Cost;
			Cost.Init(1.e6, Plan.At.Num());
			Cost[From] = 0.;
			for (bool bAgain = true; bAgain;)
			{
				bAgain = false;
				for (const FRoad& R : Roads)
				{
					if (Cost[R.A] + R.Length < Cost[R.B] - 1.e-9) { Cost[R.B] = Cost[R.A] + R.Length; bAgain = true; }
					if (Cost[R.B] + R.Length < Cost[R.A] - 1.e-9) { Cost[R.A] = Cost[R.B] + R.Length; bAgain = true; }
				}
			}
			return Cost[To];
		}

		bool DrawRoads()
		{
			const int32 Num = Plan.At.Num();
			TArray<FRoad> Plain, Across;
			for (int32 A = 0; A < Num; ++A)
			{
				for (int32 B = A + 1; B < Num; ++B)
				{
					FRoad R;
					if (!FindRoad(A, B, R)) continue;
					if (R.Group != None) { Across.Add(R); continue; }
					// Nobody walks past a clearing that lies on the way
					bool bDirect = true;
					const FVector2D Mid = (Plan.At[A] + Plan.At[B]) * .5;
					for (int32 I = 0; I < Num; ++I) bDirect &= I == A || I == B || FVector2D::Distance(Plan.At[I], Mid) >= R.Length * .47;
					if (bDirect) Plain.Add(R);
				}
			}
			Across.StableSort([](const FRoad& A, const FRoad& B) { return A.Length + .4 * (1. - A.Slant) < B.Length + .4 * (1. - B.Slant); });
			for (int32 Group = 0; Group < Groups.Num(); ++Group)
			{
				int32 Ways = 0;
				bool bCave = Groups[Group].bCave;
				for (const FRoad& R : Across)
				{
					if (R.Group != Group || Ways >= Groups[Group].Ways || !Fits(R)) continue;
					bool bFar = true;
					for (const FRoad& Old : Roads) bFar &= Old.Group != Group || FVector2D::Distance(Old.Mid, R.Mid) > .34;
					if (!bFar) continue;
					// A tunnel needs a good stretch of road on both sides
					if (bCave && FMath::Min(FVector2D::Distance(R.Mid, Plan.At[R.A]), FVector2D::Distance(R.Mid, Plan.At[R.B])) > .15)
					{
						Plan.Tunnels.Add(Roads.Num());
						bCave = false;
					}
					Roads.Add(R);
					++Ways;
				}
				if (Groups[Group].bMust && !Ways) return false;
			}

			// Short roads first, and longer ones where the way around would be long
			Plain.StableSort([](const FRoad& A, const FRoad& B) { return A.Length < B.Length; });
			TArray<FRoad> Loops;
			for (const bool bNeeded : {true, false})
			{
				for (const FRoad& R : Plain)
				{
					if (Roads.ContainsByPredicate([&](const FRoad& Old) { return Old.A == R.A && Old.B == R.B; })) continue;
					const double Around = Walk(R.A, R.B);
					if (bNeeded ? Around < 1.e5 : Around < Patience * R.Length || Loops.Num() > 6) continue;
					if (!Fits(R)) continue;
					Roads.Add(R);
					if (!bNeeded) Loops.Add(R);
				}
			}
			for (int32 I = 1; I < Num; ++I) if (Walk(0, I) > 1.e5) return false;
			for (const FRoad& R : Roads) Plan.Links.Emplace(R.A, R.B);
			// The later half of the loops may be closed for a run, unless that makes the land too long
			const TArray<FRoad> Every = Roads;
			Plan.Keep = Roads.Num() - Loops.Num() / 2;
			Roads.SetNum(Plan.Keep);
			Longest = Farthest();
			Roads = Every;
			if (Longest > 2.9)
			{
				Plan.Keep = Roads.Num();
				Longest = Farthest();
			}
			return Plan.Links.Num() - Num + 1 >= (Headline == Islands ? 1 : 2);
		}

		void DrawRest()
		{
			// No crest to go through? Then a cave under a hill of its own.
			const int32 Want = Headline == Islands ? 0 : Breadth < .85 ? 3 : 4;
			while (Plan.Tunnels.Num() < Want)
			{
				int32 Best = None;
				double Widest = .12;
				for (int32 I = 0; I < Plan.Keep; ++I)
				{
					const FRoad& R = Roads[I];
					if (R.Group != None || R.Length < .345 || Plan.Tunnels.ContainsByPredicate([&](int32 T) { return FVector2D::Distance(Roads[T].Mid, R.Mid) < .36; })) continue;
					double Free = Room(R.Mid);
					for (int32 J = 0; J < Roads.Num(); ++J) if (J != I) Free = FMath::Min(Free, ToSegment(R.Mid, Plan.At[Roads[J].A], Plan.At[Roads[J].B]));
					if (Free > Widest) { Widest = Free; Best = I; }
				}
				if (Best == None) break;
				Plan.Tunnels.Add(Best);
			}
			Plan.Arches = Rng.RandRange(1, 3);
			// Hills take ground as well, and the sea has taken some already
			Plan.Extra = Headline == Hundred ? 12 : Headline == Moat ? 6 : Headline == Gorge || Headline == Bays || Headline == Islands ? 7 : 8;
			Plan.Pads = Chapter == 1 ? Rng.RandRange(4, 6) : 3;
			Plan.Pools = Chapter == 4 ? 4 : 0;
			while (Headline == Islands && Plan.Tunnels.Num() < 3)
			{
				// The longest causeways run through a rock
				int32 Best = None;
				for (int32 I = 0; I < Plan.Keep; ++I)
				{
					if (Plan.Tunnels.ContainsByPredicate([&](int32 T) { return T == I || FVector2D::Distance(Roads[T].Mid, Roads[I].Mid) < .45; })) continue;
					if (Best == None || Roads[I].Length > Roads[Best].Length) Best = I;
				}
				if (Best == None || (Plan.Tunnels.Num() && Roads[Best].Length < .36)) break;
				Plan.Tunnels.Add(Best);
			}
			DrawCrossings();
			if (Headline == Moat)
			{
				// The quick way onto the island, from the two shores without a causeway
				TArray<int32> Shores;
				for (int32 I = 0; I < Plan.At.Num(); ++I)
				{
					if (I != Inner && !Plan.Links.Contains(FIntPoint(I, Inner)) && !Plan.Links.Contains(FIntPoint(Inner, I)) && !Apart.Contains(FIntPoint(Inner, I))) Shores.Add(I);
				}
				Shores.StableSort([this](int32 A, int32 B) { return FVector2D::Distance(Plan.At[A], Plan.At[Inner]) < FVector2D::Distance(Plan.At[B], Plan.At[Inner]); });
				for (int32 I = 0; I < FMath::Min(2, Shores.Num()); ++I) Plan.Throw({FEnd::Hub, Shores[I]}, {FEnd::Hub, Inner});
			}

			// The lay of the land
			const int32 Lay = Rng.RandRange(0, 5);
			int32 Tip = 0;	// one end of the land
			for (int32 I = 1; I < Plan.At.Num(); ++I) if (Walk(I, 0) > Walk(Tip, 0)) Tip = I;
			const FVector2D Way = Polar(1., Headline == Ridge || Headline == Gorge ? Pick(65., 115.) : Pick(0., 360.));
			const FVector2D Summit = PickPolar(0., .5);
			const double Inside = Chance(.5) ? .85 : .12;
			for (int32 I = 0; I < Plan.At.Num(); ++I)
			{
				const FVector2D& P = Plan.At[I];
				const double Along = P | Way;
				double Z = 0.;
				if (Lay == 0 || Headline == Ridge || Headline == Gorge) Z = .5 + .5 * Along;
				else if (Lay >= 4) Z = 1.05 * Walk(Tip, I) / Longest;	// all the way up from one end to the other
				else if (Lay == 1) Z = .95 - .72 * FVector2D::Distance(P, Summit);
				else if (Lay == 2) Z = .08 + .85 * P.Size();
				else Z = .5 + 1.7 * Along * (1. - Along * Along);	// a ridge of high land and a trough
				if (I == Inner) Z = Inside;
				Plan.Level[I] = FMath::RoundToDouble(FMath::Clamp(Z + Pick(-.08, .08), 0., 1.) * 1000.) / 1000.;
			}
		}

		/**
		 * Short cuts over the bays of the coast: an arch where they are narrow, pads where they are wide. They never are the
		 * only way, and they lead where the way round is longest.
		 */
		void DrawCrossings()
		{
			struct FCrossing { int32 A, B; double Length, Gain; };
			TArray<FCrossing> Found;
			for (int32 A = 0; A < Plan.At.Num(); ++A)
			{
				for (int32 B = A + 1; B < Plan.At.Num(); ++B)
				{
					const FVector2D &P = Plan.At[A], &Q = Plan.At[B];
					const double Length = FVector2D::Distance(P, Q);
					if (Length < .3 || Length > .78 || Apart.Contains(FIntPoint(A, B)) || Apart.Contains(FIntPoint(B, A))) continue;
					double Least = 9.;
					for (double T = .3; T < .75; T += .1) Least = FMath::Min(Least, Inland(FMath::Lerp(P, Q, T)));
					const double Around = Walk(A, B);
					if ((Headline != Islands && Least > -.03) || Around < 1.75 * Length) continue;
					bool bFree = true;
					for (int32 I = 0; I < Plan.At.Num(); ++I) bFree &= I == A || I == B || ToSegment(Plan.At[I], P, Q) > .15;
					if (Headline == Islands) for (const FRoad& R : Roads) bFree &= !DoCross(P, Q, Plan.At[R.A], Plan.At[R.B]);
					if (bFree) Found.Add({A, B, Length, Around - Length});
				}
			}
			Found.StableSort([](const FCrossing& X, const FCrossing& Y) { return X.Gain > Y.Gain; });
			TArray<int32, TInlineAllocator<20>> Used;
			Used.Init(0, Plan.At.Num());
			int32 Left = Headline == Islands ? 8 : 3, Arches = Chapter == 1 || Chapter == 2 ? 1 : 0;
			for (const FCrossing& C : Found)
			{
				if (Left <= 0) break;
				if (Used[C.A] >= (Headline == Islands ? 2 : 1) || Used[C.B] >= (Headline == Islands ? 2 : 1)) continue;
				++Used[C.A];
				++Used[C.B];
				--Left;
				if (Headline == Islands && C.Length < .62 && Left % 2) Plan.Span(EDeck::Stone, {FEnd::Hub, C.A}, {FEnd::Hub, C.B}, 240.);
				else if (Arches > 0 && C.Length < .66)
				{
					Plan.Span(EDeck::Arch, {FEnd::Hub, C.A}, {FEnd::Hub, C.B}, 270., 380.);
					--Arches;
				}
				else
				{
					Plan.Throw({FEnd::Hub, C.A}, {FEnd::Hub, C.B});
					Plan.Throw({FEnd::Hub, C.B}, {FEnd::Hub, C.A});
				}
			}
		}

		/** Two clearings lie on wide ice */
		bool DrawLakes()
		{
			auto Free = [this](int32 Hub)
			{
				const FVector2D& P = Plan.At[Hub];
				double Out = Inland(P) + .02;
				for (int32 I = 0; I < Plan.At.Num(); ++I) if (I != Hub) Out = FMath::Min(Out, FVector2D::Distance(P, Plan.At[I]) - .10);
				for (const FRoad& R : Roads) if (R.A != Hub && R.B != Hub) Out = FMath::Min(Out, ToSegment(P, Plan.At[R.A], Plan.At[R.B]) - .06);
				for (const FBarrier& B : Barriers) Out = FMath::Min(Out, ToSegment(P, B.A, B.B) - B.Radius + .02);
				for (const FMass& M : Masses) Out = FMath::Min(Out, FVector2D::Distance(P, M.At) - .75 * M.Clear);
				return FMath::Min(Out, .148);	// a wider one would keep all the land around it on one level
			};
			TArray<int32, TInlineAllocator<4>> Lakes;
			for (int32 N = 0; N < 2; ++N)
			{
				int32 Best = None;
				double Widest = .125;
				for (int32 I = 0; I < Plan.At.Num(); ++I)
				{
					if (Lakes.Num() && FVector2D::Distance(Plan.At[I], Plan.At[Lakes[0]]) < .55) continue;
					const double Room = Free(I) - .02 * Rng.FRand();
					if (Room > Widest) { Widest = Room; Best = I; }
				}
				if (Best == None) break;
				Lakes.Add(Best);
				const FVector2D P = Plan.At[Best], Q = Snap(P + PickPolar(.02, .05));
				Plan.Zone(EZone::Flat, P.X, P.Y, Q.X, Q.Y, FMath::RoundToDouble(Widest / Cm));
				// The first one is the lowest place of the land, the second may lie up on a shoulder
				Plan.Level[Best] = N == 0 || Chance(.5) ? .04 : .75;
				Plan.Held.Add(Best);
			}
			return Lakes.Num() == 2;
		}

		/** The second floor of the caldera: rows of isles on chains, from high shelves out over the lava */
		bool DrawIsles()
		{
			struct FArm { int32 Hub, First, Last; };
			TArray<FArm> Arms;
			auto IsIsleFree = [&](const FVector2D& P, int32 From)
			{
				if (P.GetAbsMax() > Box * FMath::Max(Breadth, .9) - .08) return false;
				for (int32 I = 0; I < Plan.At.Num(); ++I) if (FVector2D::Distance(P, Plan.At[I]) < (I == From ? .24 : .15)) return false;
				for (const FMass& M : Masses) if (FVector2D::Distance(P, M.At) < M.Clear + .03) return false;
				for (const FDuckPlan::FIsle& I : Plan.Isles) if (FVector2D::Distance(P, I.At) < .2) return false;
				for (const FBarrier& B : Barriers) if (B.Kind == EZone::Rock && ToSegment(P, B.A, B.B) < B.Radius + .09) return false;
				for (const int32 T : Plan.Tunnels) if (FVector2D::Distance(P, Roads[T].Mid) < .22) return false;
				for (const FRoad& R : Roads) if (ToSegment(P, Plan.At[R.A], Plan.At[R.B]) < .1) return false;	// or its rock hangs into the road
				return true;
			};
			for (int32 Try = 0; Try < 60 && Arms.Num() < 3; ++Try)
			{
				const int32 Hub = Rng.RandRange(0, Plan.At.Num() - 1);
				if (Arms.ContainsByPredicate([&](const FArm& A) { return A.Hub == Hub || FVector2D::Distance(Plan.At[A.Hub], Plan.At[Hub]) < .42; })) continue;
				double Heading = Pick(0., 360.);
				const int32 Num = Rng.RandRange(2, 3), Before = Plan.Isles.Num();
				FVector2D At = Plan.At[Hub];
				for (int32 I = 0; I < Num; ++I)
				{
					// Out over the deep if there is any close by
					FVector2D Best;
					double Finest = -9.;
					for (int32 Turn = 0; Turn < 9; ++Turn)
					{
						const double Way = Heading + (I ? Pick(-62., 62.) : Turn * 40.);
						const FVector2D P = Snap(At + Polar(I ? Pick(.255, .285) : Pick(.29, .33), Way));
						if (!IsIsleFree(P, Hub)) continue;
						double Deep = Inland(P);
						for (const FBarrier& B : Barriers) Deep = FMath::Min(Deep, ToSegment(P, B.A, B.B) - B.Radius);
						const double Good = -FMath::Clamp(Deep, -.1, .3) + .1 * Rng.FRand();
						if (Good > Finest) { Finest = Good; Best = P; }
					}
					if (Finest < -8.) break;
					Heading = DuckRegionGen::AngleOf(Best - At);
					const double Radius = FMath::RoundToDouble(Pick(1200., 1550.));
					const int32 Isle = Plan.AddIsle(Best.X, Best.Y, Radius, FMath::RoundToDouble(100. * Pick(.93, 1.04)) / 100.);
					Plan.Span(EDeck::Chain, I ? FEnd{FEnd::Isle, Isle - 1} : FEnd{FEnd::Hub, Hub}, {FEnd::Isle, Isle}, 170., -150.);
					At = Best;
				}
				if (Plan.Isles.Num() == Before) continue;
				Arms.Add({Hub, Before, Plan.Isles.Num() - 1});
				Plan.Level[Hub] = .95;
				Plan.Held.Add(Hub);
			}
			// Where two rows come close they are tied together
			for (int32 A = 0; A < Arms.Num(); ++A)
			{
				for (int32 B = A + 1; B < Arms.Num(); ++B)
				{
					const double Length = FVector2D::Distance(Plan.Isles[Arms[A].Last].At, Plan.Isles[Arms[B].Last].At);
					if (Length < .42) Plan.Span(EDeck::Chain, {FEnd::Isle, Arms[A].Last}, {FEnd::Isle, Arms[B].Last}, 170., -170.);
				}
			}
			// And from the low ground a pad leads up to each
			for (const FArm& Arm : Arms)
			{
				int32 Best = None;
				double Near = .7;
				for (int32 I = 0; I < Plan.At.Num(); ++I)
				{
					const double D = FVector2D::Distance(Plan.At[I], Plan.Isles[Arm.Last].At);
					if (Plan.Level[I] < .8 && D > .2 && D < Near) { Near = D; Best = I; }
				}
				if (Best != None) Plan.Throw({FEnd::Hub, Best}, {FEnd::Isle, Arm.Last});
			}
			return Plan.Isles.Num() >= 4 && Arms.Num() >= 2;
		}

		/** Streets on a lattice in the shape of a letter. Courts where they meet, houses between them. */
		bool DrawCity()
		{
			struct FBlock { int32 X0, Y0, X1, Y1; };	// a quarter, from crossing to crossing
			static const TArray<FBlock> Shapes[] = {
				{{-3, -3, 3, -1}, {-3, -3, -1, 3}},										// an L
				{{-3, -3, -2, 3}, {2, -3, 3, 3}, {-3, -3, 3, -2}},						// a U
				{{-3, 1, 3, 3}, {-1, -3, 1, 3}},										// a T
				{{-1, -3, 1, 3}, {-3, -1, 3, 1}},										// a cross
				{{-3, 0, 0, 3}, {0, -3, 3, 0}, {-1, -1, 1, 1}},							// two quarters, corner to corner
				{{-3, -3, -2, 3}, {2, -3, 3, 3}, {-2, -1, 2, 1}},						// an H
				{{-3, -3, 3, -2}, {-3, 2, 3, 3}, {-3, -3, -2, 3}, {2, -3, 3, 3}},		// around a chasm
				{{-3, -3, -1, 0}, {-2, -1, 1, 1}, {0, 0, 3, 3}},						// a stair
				{{-3, 1, 1, 3}, {0, -3, 1, 3}, {0, -3, 3, -1}},							// a Z
				{{-2, -2, 2, 2}},														// a block
				{{-2, -2, 2, 0}, {-2, -2, 0, 2}},										// a small L
				{{-2, -2, 0, 1}, {-1, -1, 2, 2}},										// a small stair
			};
			static_assert(UE_ARRAY_COUNT(Shapes) == NumCities);
			const int32 Kind = Outline;
			const TArray<FBlock>& Blocks = Shapes[Kind];
			auto Holds = [](const FBlock& B, const FIntPoint& P) { return P.X >= B.X0 && P.X <= B.X1 && P.Y >= B.Y0 && P.Y <= B.Y1; };
			/** Both crossings lie in one quarter */
			auto Joined = [&](const FIntPoint& P, const FIntPoint& Q) { return Blocks.ContainsByPredicate([&](const FBlock& B) { return Holds(B, P) && Holds(B, Q); }); };

			TArray<FIntPoint> Nodes, Courts;
			for (int32 Y = -3; Y <= 3; ++Y) for (int32 X = -3; X <= 3; ++X) if (Joined(FIntPoint(X, Y), FIntPoint(X, Y))) Nodes.Emplace(X, Y);
			static const FIntPoint Ways4[] = {FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(-1, 0), FIntPoint(0, -1)};
			TSet<FIntVector> Closed;	// a stretch between two crossings, named after the first one and its direction
			auto Stretch = [](const FIntPoint& P, const FIntPoint& Way) { return Way.X + Way.Y > 0 ? FIntVector(P.X, P.Y, Way.Y) : FIntVector(P.X + Way.X, P.Y + Way.Y, -Way.Y); };
			auto IsStreet = [&](const FIntPoint& P, const FIntPoint& Way) { return Nodes.Contains(P + Way) && Joined(P, P + Way) && !Closed.Contains(Stretch(P, Way)); };
			auto CountWays = [&](const FIntPoint& P)
			{
				int32 Num = 0;
				for (const FIntPoint& Way : Ways4) Num += IsStreet(P, Way);
				return Num;
			};
			/** Where streets meet, turn or end there is a court */
			auto IsCourt = [&](const FIntPoint& P)
			{
				return CountWays(P) != 2 || IsStreet(P, Ways4[0]) != IsStreet(P, Ways4[2]);
			};
			auto CountCourts = [&]()
			{
				int32 Num = 0;
				for (const FIntPoint& P : Nodes) Num += IsCourt(P);
				return Num;
			};
			/** All of it hangs together and nothing is a dead end */
			auto IsWhole = [&]()
			{
				TArray<FIntPoint> Queue = {Nodes[0]};
				for (int32 Head = 0; Head < Queue.Num(); ++Head) for (const FIntPoint& Way : Ways4) if (IsStreet(Queue[Head], Way)) Queue.AddUnique(Queue[Head] + Way);
				return Queue.Num() == Nodes.Num() && !Nodes.ContainsByPredicate([&](const FIntPoint& P) { return CountWays(P) < 2; });
			};
			// Every crossing at first. Then one after the other is built over, or a street between two, until as many courts are left as there should be.
			for (int32 Try = 0; Try < 160 && CountCourts() > Clearings; ++Try)
			{
				const int32 Gone = Rng.RandRange(0, Nodes.Num() - 1);
				const FIntPoint P = Nodes[Gone];
				if (Chance(.6))
				{
					const FIntPoint Way = Ways4[Rng.RandRange(0, 3)];
					if (!IsStreet(P, Way)) continue;
					Closed.Add(Stretch(P, Way));
					if (!IsWhole()) Closed.Remove(Stretch(P, Way));
					continue;
				}
				Nodes.RemoveAt(Gone);
				if (!IsWhole()) Nodes.Insert(P, Gone);
			}
			if (CountCourts() > 17) return false;
			for (const FIntPoint& P : Nodes) if (IsCourt(P)) Courts.Add(P);
			// Long streets get a court half way
			while (Courts.Num() < Clearings)
			{
				FIntPoint Best = FIntPoint::ZeroValue;
				double Finest = 1.5;
				for (const FIntPoint& P : Nodes)
				{
					double Near = 9.;
					for (const FIntPoint& C : Courts) Near = FMath::Min(Near, double(FMath::Abs(P.X - C.X) + FMath::Abs(P.Y - C.Y)));
					if (Near < .5) continue;
					Near += Rng.FRand();
					if (Near > Finest) { Finest = Near; Best = P; }
				}
				if (Finest <= 1.5) break;
				Courts.Add(Best);
			}
			if (Courts.Num() < (Breadth < 1. ? 9 : 12)) return false;

			constexpr double Cell = DuckRegionGen::Lattice / DuckRegionGen::Scale;
			for (const FIntPoint& C : Courts) Plan.Hub(C.X * Cell, C.Y * Cell, 0.);
			TArray<FRoad> Streets;
			for (int32 A = 0; A < Courts.Num(); ++A)
			{
				for (int32 Turn = 0; Turn < 2; ++Turn)
				{
					FIntPoint P = Courts[A];
					for (int32 Steps = 1; IsStreet(P, Ways4[Turn]); ++Steps)
					{
						P += Ways4[Turn];
						const int32 B = Courts.Find(P);
						if (B == None) continue;
						Streets.Add({A, B, Steps * Cell, None, double(Steps + Rng.FRand()), (Plan.At[A] + Plan.At[B]) * .5});
						break;
					}
				}
			}
			// Those that hold it together come first
			Streets.StableSort([](const FRoad& A, const FRoad& B) { return A.Slant < B.Slant; });
			TArray<FRoad> Loops;
			for (const FRoad& Street : Streets)
			{
				if (Walk(Street.A, Street.B) < 1.e5) Loops.Add(Street);
				else Roads.Add(Street);
			}
			for (int32 I = 1; I < Courts.Num(); ++I) if (Walk(0, I) > 1.e5) return false;
			const int32 Rounds = Loops.Num();
			if (Rounds < 2) return false;
			Plan.Keep = Roads.Num() + (Rounds + 1) / 2;
			Roads.Append(Loops);
			for (const FRoad& R : Roads) Plan.Links.Emplace(R.A, R.B);
			Longest = Farthest();

			// Terraces: each quarter at its own height, or one long climb
			const bool bClimb = Chance(.4) || Blocks.Num() < 2;
			TArray<double, TInlineAllocator<4>> Tier;
			for (int32 I = 0; I < Blocks.Num(); ++I) Tier.Add(double(I) / FMath::Max(1, Blocks.Num() - 1));
			for (int32 I = Tier.Num() - 1; I > 0; --I) Tier.Swap(I, Rng.RandRange(0, I));
			for (int32 I = 0; I < Courts.Num(); ++I)
			{
				double Sum = 0., Num = 0.;
				for (int32 B = 0; B < Blocks.Num(); ++B) if (Holds(Blocks[B], Courts[I])) { Sum += Tier[B]; ++Num; }
				const double Z = bClimb ? Walk(0, I) / Longest : .06 + .88 * Sum / Num;
				Plan.Level[I] = FMath::RoundToDouble(FMath::Clamp(Z + Pick(-.07, .07), 0., 1.) * 1000.) / 1000.;
			}

			TSet<FIntPoint> Plots;
			for (int32 Y = -3; Y < 3; ++Y) for (int32 X = -3; X < 3; ++X) if (Joined(FIntPoint(X, Y), FIntPoint(X + 1, Y + 1))) Plots.Add(FIntPoint(X, Y));
			DuckPlans::Houses(Plan, Rng, .8, &Plots);
			for (FDuckPlan::FHill& H : Plan.Hills) H.At *= Cell;
			for (const FBlock& B : Blocks)
			{
				const FVector2D Mid = FVector2D(B.X0 + B.X1, B.Y0 + B.Y1) * .5 * Cell, Half = FVector2D(B.X1 - B.X0, B.Y1 - B.Y0) * .5 * Cell;
				const FVector2D Along = Half.X > Half.Y ? FVector2D(Half.X - Half.Y, 0.) : FVector2D(0., Half.Y - Half.X);
				Plan.Coast.Add({Mid - Along, Mid + Along, FMath::RoundToDouble(FMath::Min(Half.X, Half.Y) / Cm + 2200.), EZone::Flat, 0., 1.});
			}
			Plan.Core = -1.;
			Plan.Outline = NumOutlines + Kind;
			const int32 First = Rng.RandRange(0, Plan.Keep - 1);
			for (int32 I = 0; I < Plan.Keep && Plan.Tunnels.Num() < 2; ++I)
			{
				const int32 Link = (First + 5 * I) % Plan.Keep;
				if (!Plan.Tunnels.ContainsByPredicate([&](int32 T) { return T == Link || FVector2D::Distance(Roads[T].Mid, Roads[Link].Mid) < .5; })) Plan.Tunnels.Add(Link);
			}
			DrawCrossings();
			TArray<int32, TInlineAllocator<20>> Ways;
			Ways.Init(0, Courts.Num());
			for (const FRoad& R : Roads) { ++Ways[R.A]; ++Ways[R.B]; }
			int32 Ends = 0;
			for (const int32 N : Ways) Ends += N < 2;
			Score = Plan.Hills.Num() + 1.5 * FMath::Min(Rounds, 5) - 2. * Ends - 3. * FMath::Max(0., Longest - 3.);
			return Ends <= 4 && Plan.Hills.Num() >= (Breadth < 1. ? 5 : 7);
		}

		/** Islands: many ways round, few dead ends */
		bool JudgeIslands()
		{
			TArray<int32, TInlineAllocator<20>> Ways;
			Ways.Init(0, Plan.At.Num());
			for (const FRoad& R : Roads) { ++Ways[R.A]; ++Ways[R.B]; }
			int32 Ends = 0;
			for (const int32 N : Ways) Ends += N < 2;
			Score = Plan.At.Num() + 1.5 * FMath::Min(Plan.Links.Num() - Plan.At.Num() + 1, 4) + .5 * (Plan.Throws.Num() + Plan.Spans.Num()) - 1.5 * FMath::Max(0, Ends - 2) - 4. * FMath::Max(0., Longest - 3.2);
			return Plan.Throws.Num() >= 2 && Ends <= 6 && Longest < 4.6;
		}

		/** Counts the hills there will be room for, the way FDuckRegion::PlaceHills looks for it */
		bool Judge()
		{
			TArray<FVector> Free;	// place and room in cm
			double Empty = 0.;
			int32 Kept = 0, Blocked = 0;	// ground that roads keep open, and ground that ridges and the sea take
			for (int32 Y = -22; Y <= 22; ++Y)
			{
				for (int32 X = -22; X <= 22; ++X)
				{
					const FVector2D P(X * .05, Y * .05);
					const double In = Inland(P);
					if (In < .128) continue;
					Empty = FMath::Max(Empty, In > .2 ? FMath::Min(Nearest(P), Room(P) + .28) : 0.);
					double Spare = In / Cm - 800.;
					for (const FVector2D& Hub : Plan.At) Spare = FMath::Min(Spare, FVector2D::Distance(P, Hub) / Cm - 1650.);
					for (const FRoad& R : Roads) Spare = FMath::Min(Spare, ToSegment(P, Plan.At[R.A], Plan.At[R.B]) / Cm - 650.);
					const bool bKept = Spare < 250. || Nearest(P) < 2700. * Cm;
					Kept += bKept;
					for (const FBarrier& B : Barriers) Spare = FMath::Min(Spare, (ToSegment(P, B.A, B.B) - B.Radius) / Cm - 350.);
					Blocked += !bKept && Spare < -150.;
					for (const FMass& M : Masses) Spare = FMath::Min(Spare, (FVector2D::Distance(P, M.At) - M.Clear) / Cm - 100.);
					for (const int32 T : Plan.Tunnels) Spare = FMath::Min(Spare, FVector2D::Distance(P, Roads[T].Mid) / Cm - 3900.);
					Free.Emplace(P.X, P.Y, Spare);
				}
			}
			int32 Hills = 0;
			for (; Hills < Plan.Extra; ++Hills)
			{
				int32 Best = 0;
				for (int32 I = 1; I < Free.Num(); ++I) if (Free[I].Z > Free[Best].Z) Best = I;
				if (Free[Best].Z < 2050.) break;
				const FVector At = Free[Best];
				const double Takes = FMath::Min(At.Z, 4200.);
				for (FVector& F : Free) F.Z = FMath::Min(F.Z, FVector2D::Distance(FVector2D(F), FVector2D(At)) / Cm - Takes);
			}
			int32 Drawn = 2 * Plan.Blocks.Num();
			for (const FDuckPlan::FHill& H : Plan.Hills) Drawn += !H.bSummit;
			TArray<int32, TInlineAllocator<20>> Ways;
			Ways.Init(0, Plan.At.Num());
			for (const FRoad& R : Roads) { ++Ways[R.A]; ++Ways[R.B]; }
			int32 Ends = 0;
			for (const int32 N : Ways) Ends += N < 2;
			const int32 Loops = Plan.Links.Num() - Plan.At.Num() + 1;
			Score = 2. * FMath::Min(Hills + Drawn, 11) + 1.2 * FMath::Min(Loops, 5) - 1.2 * (Clearings - Plan.At.Num())
				- 1.5 * FMath::Max(0, Ends - 1) - 30. * FMath::Max(0., Empty - .34) - 6. * FMath::Max(0., Longest - 2.9) + 3. * FMath::Min(Plan.Tunnels.Num(), 3);
			// Half of the land has to be open. Measured on built maps this foretells it to about .01.
			const double Open = .474 + (.241 * Kept - .33 * Blocked) / Free.Num();
			Score -= 200. * FMath::Max(0., .54 - Open);
			// Without a tunnel there have to be roads long enough for an arch over them
			int32 Caves = 2 * Plan.Tunnels.Num();
			for (const FRoad& R : Roads)
			{
				Caves += R.Length > .4 && !Plan.Zones.ContainsByPredicate([&](const FDuckRegion::FZone& Z) { return Z.Kind != EZone::Rock && ToSegment(R.Mid, Z.A, Z.B) < (Z.Radius + 2200.) * Cm; });
			}
			bool bTree = false;
			for (const FDuckPlan::FHill& H : Plan.Hills) bTree |= H.bTree;
			// Less land, fewer hills
			const int32 Least = FMath::Max(Breadth < .85 ? 3 : 6, FMath::RoundToInt32(8. * FMath::Min(1., Area / (.85 * Disc))));
			// Everybody should come past a cave
			if (Plan.Tunnels.Num() + Plan.Blocks.Num() < 2 || (Plan.Tunnels.IsEmpty() && Headline != Warren && Headline != Bays)) return false;
			return (bTree || Chapter != 1) && Open > (Chapter != 1 ? .48 : Headline == Gorge ? .53 : .522) && Caves >= 2 && Hills + Drawn >= Least && Ends <= 4 && Longest < 4.2;
		}
	};
}

int32 FDuckPlan::Invent(int32 Chapter, FRandomStream& Rng)
{
	using namespace DuckWild;
	// Three of the features need a broad land to stand in, and bays or a moat rarely leave room for the rest
	static constexpr EHeadline Lots[] = {Mountain, Vale, Ridge, Ridge, Gorge, Gorge, Tables, Tables, Tables, Hundred, Hundred, Bays, Bays, Bays, Vale, Moat, Moat};
	// Small, middling or large
	const double Lot = Rng.FRand();
	double Wide = Chapter == 5 ? (Lot < .3 ? .72 : 1.) : Lot < .3 ? .78 : Lot < .6 ? .89 : 1.;
	bool bWarren = false;
	int32 Shape = 0;
	EHeadline Chosen = Mountain;
	for (int32 Round = 0; Round < 60; ++Round)
	{
		// If nothing fits on so little land, take more of it
		if (Round == 30) Wide = 1.;
		const bool bSmall = Wide < .85, bLarge = Wide >= 1.;
		// What is hard to fit in gets several tries, or nearly every map would have the easy ones
		if (EHeadline Drawn = Lots[Rng.RandRange(0, int32(UE_ARRAY_COUNT(Lots)) - 1)]; Round % 4 == 0 || (Wide < 1. && (Chosen == Bays || Chosen == Vale || Chosen == Moat))) Chosen = Drawn;
		EHeadline Headline = Chapter == 3 ? Islands : Chapter == 5 ? City : Chosen;
		// The smaller the land, the more there is above and below each other
		const bool bAsk = Rng.FRand() < (bSmall ? .62f : bLarge ? .08f : .3f);
		if (Round % 12 == 0) bWarren = bAsk;
		if (Headline < NumHeadlines && bWarren) Headline = Warren;
		const int32 Fresh = Headline == City && bSmall ? NumCities - 1 - Rng.RandRange(0, SmallCities - 1) : Rng.RandRange(0, (Headline == City ? NumCities - SmallCities : int32(NumOutlines)) - 1);
		// An outline that is hard to fill gets several tries as well
		if (Round % 4 == 0 || Headline == City) Shape = Fresh;
		int32 Form = Shape;
		const bool bBroad = Headline == Bays || Headline == Vale || Headline == Moat;
		if (bBroad) Form = Rng.FRand() < .5f ? int32(Comma) : int32(Pear);
		if ((bBroad && Wide < 1.) || (Headline == Gorge && bSmall)) continue;	// no room for those
		const int32 Clearings = Headline == Hundred ? Rng.RandRange(11, 13) : Headline == Islands ? Rng.RandRange(12, 15) : Headline == City ? Rng.RandRange(13, 16) : Rng.RandRange(bBroad || Headline == Gorge ? 14 : 12, 16);
		const int32 Crowd = Headline == City ? (bSmall ? Clearings - 3 : Clearings) : bSmall ? FMath::Max(7, FMath::RoundToInt32(.6 * Clearings)) : bLarge ? Clearings : FMath::Max(9, Clearings - 3);
		const double Patience = FMath::Lerp(1.7, 2.5, double(Rng.FRand()));
		double Best = -1.e9;
		int32 Good = 0;
		for (int32 Try = 0; Try < 160 && Good < 5; ++Try)
		{
			FSketch Sketch(Rng, Chapter, Headline, Form, Crowd, Patience, Wide);
			if (!Sketch.Make()) continue;
			++Good;
			if (Sketch.Score <= Best) continue;
			Best = Sketch.Score;
			*this = MoveTemp(Sketch.Plan);
		}
		if (!Good) continue;
		// The land has high ground of its own, so there are fewer hills than Judge() found room for
		if (Chapter == 1 || Chapter == 2 || Chapter == 4) Extra = bLarge ? (Headline == Hundred ? 6 : 4) : 3;
		Breadth = Wide;
		Bridges = bSmall ? 5 : 4;
		return Headline;
	}
	// Never seen in testing. A drawn map is better than none.
	Draw(Chapter, 0, Rng);
	return INDEX_NONE;
}
