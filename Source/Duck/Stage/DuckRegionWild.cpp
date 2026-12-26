#include "Stage/DuckRegionPlan.h"

/*
 * Invents a map of the Gilded Highlands instead of taking one of the drawings, for the "random map" test run.
 * Every seed gets one big feature that the map is about, one or two smaller ones, and clearings, roads and hills around
 * them. Several sketches are made and the best one wins. Docs/MAPS.md says what makes one good.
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
	constexpr double Land = .93;		// clearings lie this far out at most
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
		NumHeadlines
	};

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
		struct FBarrier { FVector2D A, B; double Radius; int32 Group; };
		struct FGroup { int32 Ways; bool bCave, bMust; };	// roads across, the first one through a cave
		struct FMass { FVector2D At; double Clear; };		// a hill, with all the ground it needs
		struct FRoad { int32 A, B; double Length; int32 Group; double Slant; FVector2D Mid; };

		FDuckPlan Plan;
		double Score = -1.e9;

		FSketch(FRandomStream& InRng, EHeadline InHeadline, int32 InClearings, double InPatience) : Rng(InRng), Headline(InHeadline), Clearings(InClearings), Patience(InPatience) {}

		/** False if this one came to nothing */
		bool Make()
		{
			DrawHeadline();
			DrawAside();
			DrawHubs();
			if (Plan.At.Num() < 11 || !DrawRoads()) return false;
			DrawRest();
			return Judge();
		}

	private:
		FRandomStream& Rng;
		EHeadline Headline;
		int32 Clearings;
		double Patience;			// how many times longer the way around may be before a road is worth it
		TArray<FBarrier> Barriers;
		TArray<FGroup> Groups;
		TArray<FMass> Masses;
		TArray<FIntPoint> Apart;	// clearings that must not get a road between them: an arch leads there
		TArray<FRoad> Roads;
		int32 Inner = None;			// the clearing on the island or inside the ring
		double Longest = 0.;		// the longest way between two clearings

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
				Barriers.Add({A, B, Radius * Cm, Group});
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
			Plan.Hills[I].bTree = true;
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
			double Free = 1.08 - P.Size();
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
		bool FindPlace(double Need, double Out, FVector2D& OutAt)
		{
			double Best = Need;
			bool bAny = false;
			for (int32 Try = 0; Try < 40; ++Try)
			{
				const double R = Out * FMath::Sqrt(Rng.FRand());
				const double Angle = Pick(0., 360.);
				const FVector2D P = Polar(R, Angle);
				const double Free = FMath::Min(Room(P), Need + .1);
				if (Free <= Best) continue;
				Best = Free;
				OutAt = P;
				bAny = true;
			}
			return bAny;
		}

		bool PlaceTree(double Out)
		{
			const double Radius = Pick(2250., 2700.);
			const double Rise = Pick(1250., 1500.);
			FVector2D At;
			if (!FindPlace((Extent(Radius, Rise) - 100.) * Cm, Out, At)) return false;
			Tree(At, Radius, Rise);
			return true;
		}

		/** A bay from the rim inwards, with a headland clearing on both sides and an arch between them */
		void Bay(double Angle, double Reach)
		{
			const double Radius = Pick(1650., 2000.);
			const double Slew = Pick(-9., 9.);
			Wall(EZone::Deep, AddGroup(0, false, false), Radius, {Polar(1.3, Angle), Polar(Reach, Angle + Slew)});
			const double Out = Pick(.74, .82);
			const double Side = FMath::RadiansToDegrees((Radius + 2550.) * Cm / Out);
			const int32 A = AddHub(Polar(Out, Angle - Side)), B = AddHub(Polar(Out, Angle + Side));
			Arch(A, B);
		}

		void DrawHeadline()
		{
			switch (Headline)
			{
			case Mountain:
			{
				const FVector2D At = PickPolar(0., .34);
				const double Radius = Pick(3650., 3900.);
				const int32 Base = Hill(At, Radius, Pick(900., 1100.));
				Tree(At, 1950., Pick(850., 1050.), Base);
				break;
			}
			case Ridge:
			{
				const FVector2D Gap = PickIn({-.28, -.16}, {.28, .16});
				const double Radius = Pick(1500., 1900.);
				const double Saddle = Pick(2300., 2550.);
				Tree(Gap, Saddle, Pick(1300., 1500.));
				const int32 Closed = Rng.RandRange(0, 3);	// neither end, one, or both reach the rim
				const int32 Group = AddGroup(Closed == 3 ? 3 : 2, true, true);
				for (const int32 Hand : {-1, 1})
				{
					const bool bRim = Hand < 0 ? (Closed & 1) != 0 : (Closed & 2) != 0;
					const double End = bRim ? 1.3 : Pick(.60, .72);
					const double Lean = Pick(-.3, .3);
					const double Bulge = Pick(-.10, .10);
					const FVector2D From = Gap + FVector2D(Hand * .30, .3 * Lean * .3), To(Hand * End, Gap.Y + Lean * (End - Hand * Gap.X));
					if (Hand * (To.X - From.X) < .12) continue;
					Wall(EZone::Rock, Group, Radius, {From, (From + To) * .5 + FVector2D(0., Bulge), To});
				}
				break;
			}
			case Bays:
			{
				const int32 Num = Rng.RandRange(2, 3);
				double Angle = Pick(0., 360.);
				for (int32 I = 0; I < Num; ++I)
				{
					Bay(Angle, Pick(.42, .54));
					Angle += Num == 2 ? Pick(110., 180.) : Pick(108., 128.);
				}
				PlaceTree(.74);
				break;
			}
			case Gorge:
			{
				const double Radius = Pick(1150., 1300.);
				const FVector2D P1 = PickIn({-.42, -.24}, {-.24, .24}), P2 = PickIn({.24, -.24}, {.42, .24});
				const FVector2D P0 = Polar(1.3, 180. + Pick(-22., 22.)), P3 = Polar(1.3, Pick(-22., 22.));
				Wall(EZone::Deep, AddGroup(2, false, true), Radius, {P0, P1, P2, P3});
				const FVector2D On = FMath::Lerp(P1, P2, Pick(.35, .65)), Way = (P2 - P1).GetSafeNormal();
				const FVector2D Aside = FVector2D(-Way.Y, Way.X) * ((Radius + 2500.) * Cm);
				const int32 A = AddHub(On + Aside), B = AddHub(On - Aside);
				Arch(A, B);
				PlaceTree(.62);
				break;
			}
			case Tables:
			{
				const int32 Num = Rng.RandRange(2, 4);
				const double Phase = Pick(0., 360.);
				const FVector2D Middle = PickPolar(0., .16);
				TArray<int32> Tops;
				for (int32 I = 0; I < Num; ++I)
				{
					// Two stand side by side, three in a triangle, four in a square
					const double Away = Num == 2 ? .205 : Num == 3 ? .235 : .295;
					const FVector2D Off = Polar(Away, Phase + I * 360. / Num + Pick(-6., 6.));
					const double Radius = Pick(1950., 2250.);
					const double Rise = Pick(1200., 1450.);
					const int32 Top = I == 0 ? Tree(Middle + Off, 2350., 1450.) : Hill(Middle + Off, Radius, Rise);
					Plan.Hills[Top].Face = Snap(Middle + Off * 4.);
					Plan.Hills[Top].bPad = I == 1;
					Tops.Add(Top);
				}
				for (int32 I = 0; I < (Num == 2 ? 1 : Num); ++I) Arch({FEnd::Hill, Tops[I]}, {FEnd::Hill, Tops[(I + 1) % Num]});
				break;
			}
			case Vale:
			case Moat:
			{
				const bool bSea = Headline == Moat;
				const double Open = Pick(0., 360.);
				const FVector2D Middle = PickPolar(0., .1);
				const double Around = Pick(.42, .45), Radius = bSea ? Pick(1000., 1120.) : Pick(1100., 1300.);
				const double Gap = bSea ? 0. : Pick(55., 80.);
				const int32 Pieces = 8;
				TArray<FVector2D> Arc;
				for (int32 I = 0; I <= Pieces; ++I)
				{
					const double Angle = Open + Gap + (360. - 2. * Gap) * I / Pieces;
					// The last piece meets the first one
					Arc.Add(bSea && I == Pieces ? Arc[0] : Middle + Polar(Around * Pick(.95, 1.06), Angle));
				}
				Wall(bSea ? EZone::Deep : EZone::Rock, AddGroup(bSea ? 2 : 2, !bSea, true), Radius, Arc);
				Inner = AddHub(Middle + Polar(.175, Open));
				const double Wide = Pick(2150., 2300.);
				Tree(Middle - Polar(.125, Open), Wide, Pick(1200., 1400.));
				if (bSea) Arch(Inner, AddHub(Middle + Polar(Around * 1.02 + (Radius + 2500.) * Cm, Open)));
				break;
			}
			default:
			{
				const FVector2D At = PickPolar(.22, .5);
				const double Radius = Pick(2300., 2700.);
				Tree(At, Radius, Pick(1300., 1550.));
				break;
			}
			}
		}

		/** Smaller features beside the big one */
		void DrawAside()
		{
			int32 Left = Headline == Hundred ? 3 : Headline == Vale || Headline == Moat ? 1 : Rng.RandRange(1, 2);
			const int32 First = Rng.RandRange(0, 3);
			for (int32 I = 0; I < 4 && Left > 0; ++I)
			{
				const int32 Kind = (First + I) % 4;
				const double Angle = Pick(0., 360.);
				if (Kind == 0 && Headline != Bays && Headline != Gorge && Headline != Moat && Headline != Hundred)
				{
					// One lonely bay
					const double Reach = Pick(.52, .64);
					if (Room(Polar(Reach, Angle)) < .2 || Room(Polar(.78, Angle - 17.)) < .13 || Room(Polar(.78, Angle + 17.)) < .13) continue;
					Bay(Angle, Reach);
					--Left;
				}
				else if (Kind == 1 && Headline != Ridge && Headline != Vale && Headline != Gorge && Headline != Moat)
				{
					// A short crest with a cave or a pass
					FVector2D At;
					if (!FindPlace(.17, .72, At)) continue;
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
					if (!FindPlace(Extent(2550., Rise) * Cm, .76, At)) continue;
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
					if (!FindPlace(.2, .7, At)) continue;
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
			if (!bTree) PlaceTree(.7);
		}

		bool IsHubFree(const FVector2D& P) const
		{
			for (const FBarrier& B : Barriers) if (ToSegment(P, B.A, B.B) < B.Radius + .092) return false;
			for (const FMass& M : Masses) if (FVector2D::Distance(P, M.At) < M.Clear + .062) return false;
			return true;
		}

		void DrawHubs()
		{
			const double Spacing = Headline == Hundred ? .33 : Pick(.275, .315);
			// The first ones hold the four corners of the land together
			const double Phase = Pick(0., 360.);
			for (int32 I = 0; I < 5 && Plan.At.Num() < Clearings; ++I)
			{
				for (int32 Try = 0; Try < 14; ++Try)
				{
					const double Angle = Phase + 72. * I + Pick(-26., 26.);
					const FVector2D P = Polar(Pick(.76, Land), Angle);
					if (!IsHubFree(P) || Nearest(P) < Spacing) continue;
					AddHub(P);
					break;
				}
			}
			while (Plan.At.Num() < Clearings)
			{
				FVector2D Best = FVector2D::ZeroVector;
				double Widest = Spacing;
				for (int32 Try = 0; Try < 90; ++Try)
				{
					const double R = Land * FMath::Sqrt(Rng.FRand());
					const double Angle = Pick(0., 360.);
					const FVector2D P = Polar(R, Angle);
					const double Near = FMath::Min(Nearest(P), 1.45 * Spacing);
					if (Near <= Widest || !IsHubFree(P)) continue;
					Widest = Near;
					Best = P;
				}
				if (Widest <= Spacing) break;
				AddHub(Best);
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
					if (bNeeded ? Around < 1.e5 : Around < Patience * R.Length || !Loops.IsEmpty() && Loops.Num() > 6) continue;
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
			if (Longest > 2.4)
			{
				Plan.Keep = Roads.Num();
				Longest = Farthest();
			}
			return Plan.Links.Num() - Num + 1 >= 2;
		}

		void DrawRest()
		{
			// No crest to go through? Then a cave under a hill of its own.
			if (Plan.Tunnels.IsEmpty() && Chance(.7))
			{
				int32 Best = None;
				double Widest = .15;
				for (int32 I = 0; I < Plan.Keep; ++I)
				{
					const FRoad& R = Roads[I];
					if (R.Group != None || R.Length < .37) continue;
					double Free = Room(R.Mid);
					for (int32 J = 0; J < Roads.Num(); ++J) if (J != I) Free = FMath::Min(Free, ToSegment(R.Mid, Plan.At[Roads[J].A], Plan.At[Roads[J].B]));
					if (Free > Widest) { Widest = Free; Best = I; }
				}
				if (Best != None) Plan.Tunnels.Add(Best);
			}
			Plan.Arches = Rng.RandRange(1, 3);
			// Hills take ground as well, and the sea has taken some already
			Plan.Extra = Headline == Hundred ? 12 : Headline == Moat ? 6 : Headline == Gorge || Headline == Bays ? 7 : 8;
			Plan.Pads = Rng.RandRange(4, 6);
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
			const int32 Lay = Rng.RandRange(0, 3);
			const FVector2D Way = Polar(1., Headline == Ridge || Headline == Gorge ? Pick(65., 115.) : Pick(0., 360.));
			const FVector2D Summit = PickPolar(0., .5);
			const double Inside = Chance(.5) ? .85 : .12;
			for (int32 I = 0; I < Plan.At.Num(); ++I)
			{
				const FVector2D& P = Plan.At[I];
				const double Along = P | Way;
				double Z = 0.;
				if (Lay == 0 || Headline == Ridge || Headline == Gorge) Z = .5 + .5 * Along;
				else if (Lay == 1) Z = .95 - .72 * FVector2D::Distance(P, Summit);
				else if (Lay == 2) Z = .08 + .85 * P.Size();
				else Z = .5 + 1.7 * Along * (1. - Along * Along);	// a ridge of high land and a trough
				if (I == Inner) Z = Inside;
				Plan.Level[I] = FMath::RoundToDouble(FMath::Clamp(Z + Pick(-.08, .08), 0., 1.) * 1000.) / 1000.;
			}
		}

		/** Counts the hills there will be room for, the way FDuckRegion::PlaceHills looks for it */
		bool Judge()
		{
			TArray<FVector> Free;	// place and room in cm
			double Empty = 0.;
			int32 Kept = 0, Blocked = 0;	// ground that roads keep open, and ground that ridges and the sea take
			for (int32 Y = -19; Y <= 19; ++Y)
			{
				for (int32 X = -19; X <= 19; ++X)
				{
					const FVector2D P(X * .05, Y * .05);
					if (P.Size() > .97) continue;
					Empty = FMath::Max(Empty, P.Size() < .9 ? FMath::Min(Nearest(P), Room(P) + .28) : 0.);
					double Wide = 22800. - P.Size() / Cm;
					for (const FVector2D& Hub : Plan.At) Wide = FMath::Min(Wide, FVector2D::Distance(P, Hub) / Cm - 1650.);
					for (const FRoad& R : Roads) Wide = FMath::Min(Wide, ToSegment(P, Plan.At[R.A], Plan.At[R.B]) / Cm - 650.);
					const bool bKept = Wide < 250. || Nearest(P) < 2700. * Cm;
					Kept += bKept;
					for (const FBarrier& B : Barriers) Wide = FMath::Min(Wide, (ToSegment(P, B.A, B.B) - B.Radius) / Cm - 350.);
					Blocked += !bKept && Wide < -150.;
					for (const FMass& M : Masses) Wide = FMath::Min(Wide, (FVector2D::Distance(P, M.At) - M.Clear) / Cm - 100.);
					for (const int32 T : Plan.Tunnels) Wide = FMath::Min(Wide, FVector2D::Distance(P, Roads[T].Mid) / Cm - 3900.);
					Free.Emplace(P.X, P.Y, Wide);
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
			int32 Drawn = 0;
			for (const FDuckPlan::FHill& H : Plan.Hills) Drawn += !H.bSummit;
			TArray<int32, TInlineAllocator<20>> Ways;
			Ways.Init(0, Plan.At.Num());
			for (const FRoad& R : Roads) { ++Ways[R.A]; ++Ways[R.B]; }
			int32 Ends = 0;
			for (const int32 N : Ways) Ends += N < 2;
			const int32 Loops = Plan.Links.Num() - Plan.At.Num() + 1;
			Score = 2. * FMath::Min(Hills + Drawn, 11) + 1.2 * FMath::Min(Loops, 5) - 1.2 * (Clearings - Plan.At.Num())
				- 1.5 * FMath::Max(0, Ends - 1) - 30. * FMath::Max(0., Empty - .34) - 10. * FMath::Max(0., Longest - 2.2) + 1.5 * FMath::Min(Plan.Tunnels.Num(), 2);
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
			return bTree && Open > (Headline == Gorge ? .53 : .522) && Caves >= 2 && Hills + Drawn >= 8 && Ends <= 4 && Longest < 3.2;
		}
	};
}

int32 FDuckPlan::Invent(FRandomStream& Rng)
{
	using namespace DuckWild;
	EHeadline Headline = EHeadline(Rng.RandRange(0, NumHeadlines - 1));
	const int32 Clearings = Headline == Hundred ? Rng.RandRange(11, 13) : Rng.RandRange(Headline == Bays || Headline == Gorge || Headline == Vale || Headline == Moat ? 14 : 12, 16);
	const double Patience = FMath::Lerp(1.7, 2.5, double(Rng.FRand()));
	double Best = -1.e9;
	int32 Good = 0;
	for (int32 Try = 0; Try < 500 && Good < 6; ++Try)
	{
		if (Try == 400 && !Good) Headline = Mountain;	// there is always room for one of those
		FSketch Sketch(Rng, Headline, Clearings, Patience);
		if (!Sketch.Make()) continue;
		++Good;
		if (Sketch.Score <= Best) continue;
		Best = Sketch.Score;
		*this = MoveTemp(Sketch.Plan);
	}
	if (Good) return Headline;
	// Never seen in testing. A drawn map is better than none.
	Draw(1, 0, Rng);
	return INDEX_NONE;
}
