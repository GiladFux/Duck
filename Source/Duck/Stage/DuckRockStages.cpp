#include "Stage/DuckRock.h"

namespace DuckRock
{
	FVector2D Way(double Degrees)
	{
		const double A = FMath::DegreesToRadians(Degrees);
		return FVector2D(FMath::Cos(A), FMath::Sin(A));
	}
	double In(FRandomStream& Rng, double A, double B) { return A + (B - A) * Rng.FRand(); }

	/** A wall like a mushroom's: a foot, a waist and a lip that hangs over */
	TArray<FVector2D> Lip(double Foot, double Waist, double Over)
	{
		return {FVector2D(0., Foot), FVector2D(.28, -Waist * .4), FVector2D(.62, -Waist), FVector2D(.86, Over * .75), FVector2D(1., Over)};
	}
	/** An arc from A to B with its middle this much higher */
	TArray<FVector> Bow(const FVector& A, const FVector& B, double Rise, double Aside, int32 Num = 14)
	{
		TArray<FVector> Out;
		const FVector2D Across = FVector2D(-(B.Y - A.Y), B.X - A.X).GetSafeNormal();
		for (int32 I = 0; I <= Num; ++I)
		{
			const double T = double(I) / Num, H = 4. * T * (1. - T);
			Out.Add(FMath::Lerp(A, B, T) + FVector(Across * (Aside * H), Rise * H));
		}
		return Out;
	}
	/** Up around a middle, Along degrees from the angle From */
	TArray<FVector> Coil(const FVector2D& At, double Radius, double From, double Along, double Low, double High, double Out = 0.)
	{
		TArray<FVector> Line;
		const int32 Num = FMath::Max(6, FMath::CeilToInt32(FMath::Abs(Along) / 9.));
		for (int32 I = 0; I <= Num; ++I)
		{
			const double T = double(I) / Num;
			Line.Add(FVector(At + Way(From + Along * T) * (Radius + Out * T), FMath::Lerp(Low, High, T)));
		}
		return Line;
	}
}

/**
 * Gilded Highlands: green shelves piled up around a hollow mountain. The great tree grows on the floor of the hall inside,
 * under a hole in the roof. You can go through the mountain, up inside it, around it and over it.
 */
void FDuckRock::Highlands(FRandomStream& Rng)
{
	using namespace DuckRock;
	const double B = Breadth, Snug = FMath::Lerp(.9, 1., (B - .8) / .2);
	Rough = 1.7;
	Strata = .9;
	Storey = 6.5;

	// --- The land as a whole. Shares of 170 m. The rift is last; a way to -1 leads into the mountain. ---
	struct FDraft { FVector2D Mount; TArray<FVector2D> At; TArray<FIntPoint> Ways; TArray<double> Rise; };
	const FDraft Drafts[] = {
		// A hook around the mountain, open on one side
		{FVector2D(-.12, .02), {{-1., -.62}, {-.5, -.98}, {.12, -.95}, {.72, -.7}, {.98, -.1}, {.78, .5}, {.25, .92}, {-.42, .95}},
			{{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {1, -1}, {4, -1}, {6, -1}}, {0., .12, .3, .3, .5, .72, .72, 1.}},
		// A serpent that runs right through it
		{FVector2D(.02, .05), {{-1., -.95}, {-.42, -.98}, {.2, -.92}, {.8, -.62}, {-.72, .1}, {-.95, .68}, {-.35, .98}, {.35, .95}},
			{{0, 1}, {1, 2}, {2, 3}, {3, -1}, {1, -1}, {4, -1}, {4, 5}, {5, 6}, {6, 7}, {7, -1}}, {0., .1, .25, .42, .5, .75, .75, 1.}},
		// Three arms
		{FVector2D(0., -.08), {{-1.1, -.5}, {-.72, -.95}, {.15, -.98}, {.8, -.75}, {1.12, -.25}, {-.35, .62}, {.38, .72}, {.1, 1.15}},
			{{0, 1}, {1, 2}, {1, -1}, {2, 3}, {3, 4}, {3, -1}, {5, -1}, {5, 6}, {6, 7}, {5, 7}}, {0., .12, .22, .45, .62, .62, .8, 1.}},
		// A long back of land, with the mountain at its shoulder
		{FVector2D(.52, .3), {{-1.15, -.55}, {-.98, .05}, {-.5, -.35}, {-.42, .38}, {.05, -.62}, {.72, -.55}, {-.05, .95}, {.62, 1.12}},
			{{0, 1}, {0, 2}, {1, 3}, {2, 3}, {2, 4}, {4, 5}, {5, -1}, {3, -1}, {3, 6}, {6, 7}, {7, -1}}, {0., .12, .2, .42, .3, .55, .72, 1.}},
	};
	Shape = Rng.RandRange(0, 3);
	const FDraft& Draft = Drafts[Shape];
	const double Turn = In(Rng, 0., 360.), Hand = Rng.FRand() < .5f ? 1. : -1.;
	auto Lay = [&](const FVector2D& P) { return FVector2D(P.X, P.Y * Hand).GetRotated(Turn) * (154. * B); };

	const FVector2D Mount = Lay(Draft.Mount);
	const double Wide = In(Rng, 58., 66.) * Snug, Base = In(Rng, 20., 24.), Peak = Base + In(Rng, 48., 56.);
	const double Hall = Wide * .68, Roof = Base + In(Rng, 32., 36.);
	struct FMeadow { FVector2D At; double Z, R; FVector2D Up; };
	TArray<FMeadow> Meadows;
	const int32 Num = Draft.At.Num();
	for (int32 I = 0; I < Num; ++I)
	{
		FMeadow M;
		const double JX = In(Rng, -10., 10.), JY = In(Rng, -10., 10.);
		M.At = Lay(Draft.At[I]) + FVector2D(JX, JY) * B;
		M.R = In(Rng, 45., 58.) * Snug;
		const FVector2D Off = M.At - Mount;
		const double Least = Wide + M.R * .55;
		if (Off.Size() < Least) M.At = Mount + Off.GetSafeNormal() * Least;
		const double Limit = 196. - M.R * .8;
		M.At = FVector2D(FMath::Clamp(M.At.X, -Limit, Limit), FMath::Clamp(M.At.Y, -Limit, Limit));
		M.Z = 8. + 46. * Draft.Rise[I] + In(Rng, -2., 2.);
		Meadows.Add(M);
	}
	// Every meadow leans up towards the ones above it
	for (int32 I = 0; I < Num; ++I)
	{
		FVector2D Up(0., 0.);
		for (const FIntPoint& W : Draft.Ways)
		{
			if (W.Y < 0 || (W.X != I && W.Y != I)) continue;
			const FMeadow& O = Meadows[W.X == I ? W.Y : W.X];
			Up += (O.At - Meadows[I].At).GetSafeNormal() * FMath::Clamp((O.Z - Meadows[I].Z) / 20., -.5, 1.);
		}
		Meadows[I].Up = Up.Size() > .01 ? Up.GetSafeNormal() : Way(In(Rng, 0., 360.));
	}
	for (const FMeadow& M : Meadows)
	{
		FForm& F = Round(M.At, M.R, -40., M.Z, Rng);
		F.Lobes = .45;
		F.Aspect = In(Rng, .75, 1.25);
		F.Yaw = In(Rng, 0., 180.);
		F.Swell = 3.2;
		F.Tilt = M.Up * In(Rng, .06, .13);
		F.Blend = 7.;
		F.Edge = 5.;
		F.Side = {FVector2D(0., 16.), FVector2D(.55, 7.), FVector2D(.82, -1.5), FVector2D(.94, 1.), FVector2D(1., 2.)};
	}

	// --- Dales: low ground in some of the bays, under the bridges ---
	TArray<FVector> Dales;
	TArray<int32> DaleOf;
	for (const FIntPoint& W : Draft.Ways)
	{
		if (W.Y >= 0 || Rng.FRand() < .25f) continue;
		const FMeadow& M = Meadows[W.X];
		if (M.Z < 15.) continue;
		const FVector2D D = (M.At - Mount).GetSafeNormal();
		const double Gap = FVector2D::Distance(M.At, Mount);
		const FVector2D At = Mount + D.GetRotated(In(Rng, -14., 14.)) * FMath::Lerp(Wide, Gap, .5);
		const double DaleR = In(Rng, 34., 44.) * Snug, DaleZ = In(Rng, 5., 8.);
		FForm& F = Round(At, DaleR, -40., DaleZ, Rng);
		F.Lobes = .4;
		F.Swell = 2.;
		F.Blend = 6.;
		F.Edge = 4.;
		F.Side = {FVector2D(0., 14.), FVector2D(.8, 3.), FVector2D(1., 0.)};
		Dales.Add(FVector(At, F.High));
		DaleOf.Add(W.X);
	}

	// --- The hollow mountain ---
	{
		FForm& F = Round(Mount, Wide * 1.12, -40., Base + 1., Rng);	// its foot
		F.Swell = 2.;
		F.Blend = 10.;
		F.Edge = 5.;
		F.Side = {FVector2D(0., 18.), FVector2D(.7, 5.), FVector2D(1., 0.)};
	}
	{
		FForm& F = Round(Mount, Wide, Base - 14., Base + 24., Rng);
		F.Lobes = .3;
		F.Side = Lip(9., 3., 5.);
		F.Swell = 2.;
		F.Blend = 6.;
		F.Edge = 4.;
	}
	const FVector2D Crown = Mount + Way(In(Rng, 0., 360.)) * 6.;
	{
		FForm& F = Round(Crown, Wide * .85, Base + 10., Peak, Rng);
		F.Lobes = .32;
		F.Side = Lip(5., 4.5, 4.);
		F.Tilt = Way(In(Rng, 0., 360.)) * .12;
		F.Swell = 2.5;
		F.Edge = 5.;
	}
	Hollow(Mount, Hall, Base, Roof, Rng);
	{
		FHall H;
		H.At = FVector(Mount, Base);
		H.Radius = Hall;
		H.Height = Roof - Base;
		Halls.Add(H);
	}
	// The hole in its roof, wider at the top
	const double Eye = In(Rng, 17., 21.);
	const FVector2D EyeAt = Mount + Way(In(Rng, 0., 360.)) * 6.;
	{
		FForm& F = Round(EyeAt, Eye, Roof - 12., Peak + 16., Rng);
		F.bVoid = true;
		F.Side = {FVector2D(0., -1.), FVector2D(.4, 0.), FVector2D(1., 10.)};
		F.Blend = 6.;
	}
	{
		FForm& F = Round(EyeAt, 12., Base - 6., Base + 3.5, Rng);	// the tree's own mound
		F.Side = {FVector2D(0., 9.), FVector2D(1., 0.)};
		F.Blend = 6.;
		Tree = FVector(EyeAt, Base + 3.5);
		Trunk = 16.;
	}
	// Gates as wide as a square, towards every meadow that has a way in
	TArray<FVector2D> Mouths;
	TArray<int32> Doors;
	for (const FIntPoint& W : Draft.Ways)
	{
		if (W.Y >= 0) continue;
		const FVector2D D = (Meadows[W.X].At - Mount).GetSafeNormal();
		const double Half = In(Rng, 10., 14.), Tall = In(Rng, 16., 21.);
		TArray<FVector> Line = {FVector(Mount + D * (Hall * .6), Base), FVector(Mount + D * (Hall + 8.), Base + .5), FVector(Mount + D * (Wide * 1.35), Base + 1.)};
		FForm& F = Bore(Line, Half, Tall);
		F.Wide = {Half * .9, Half, Half * 1.6};
		F.Blend = 5.;
		F.Wobble = 1.5;
		Mouths.Add(D);
		Doors.Add(W.X);
	}
	// A gallery winds up the inside, out through a window onto the shoulder. It starts beside a gate, away from the next one.
	const double Shoulder = Base + 24., Climb = 165.;
	double Start = 0., Spin = 1., Clear = -1.;
	for (const FVector2D& D : Mouths)
	{
		for (const double S : {1., -1.})
		{
			const double From = FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)) + S * 30.;
			double Least = 999.;
			for (const FVector2D& O : Mouths)
			{
				// It is still low where it comes past
				for (int32 K = 0; K <= 8; ++K) Least = FMath::Min(Least, FVector2D::Distance(Way(From + S * K * 9.), O));
			}
			if (Least <= Clear) continue;
			Clear = Least;
			Start = From;
			Spin = S;
		}
	}
	const FVector2D Window = Way(Start + Spin * (Climb + 6.));
	{
		FForm& F = Rib(Coil(Mount, Hall - 5., Start, Spin * Climb, Base, Shoulder - 1.5, -2.), 5., 7., 0.);
		F.Side = {FVector2D(0., -4.), FVector2D(.7, 0.), FVector2D(1., 0.)};
		F.Blend = 3.5;
		FForm& Hole = Bore({FVector(Mount + Window * (Hall - 9.), Shoulder - 1.5), FVector(Mount + Window * (Hall + 6.), Shoulder - .5), FVector(Mount + Window * (Wide * 1.05), Shoulder)}, 7.5, 12.);
		Hole.Blend = 3.;
	}

	// --- Halls under the high meadows. Their roof has fallen in at one place. ---
	struct FGrotto { FVector2D At; double Z, R, Top; int32 Under, Door; };
	TArray<FGrotto> Grottos;
	const int32 Wanted = B > .95 ? 2 : B > .85 ? 3 : 4;
	for (int32 Pass = 0; Pass < 2 && Grottos.Num() < Wanted; ++Pass)
	{
		for (const FIntPoint& W : Draft.Ways)
		{
			if (W.Y < 0 || Grottos.Num() >= Wanted) continue;
			const bool bUp = Meadows[W.Y].Z > Meadows[W.X].Z;
			FGrotto G;
			G.Under = bUp ? W.Y : W.X;
			G.Door = bUp ? W.X : W.Y;
			const FMeadow& High = Meadows[G.Under];
			const FMeadow& Low = Meadows[G.Door];
			if (High.Z - 15. < 9. || Grottos.FindByPredicate([&](const FGrotto& O) { return O.Under == G.Under; })) continue;
			G.R = In(Rng, 19., 25.) * Snug;
			G.Z = FMath::Clamp(Low.Z + 1., High.Z - 21., High.Z - 15.);
			if (FMath::Abs(G.Z - Low.Z) > (Pass ? 18. : 9.)) continue;
			G.Top = High.Z - In(Rng, 4., 5.);
			G.At = High.At + (Low.At - High.At).GetSafeNormal() * (High.R * .12);
			Hollow(G.At, G.R, G.Z, G.Top, Rng).Lobes = .35;
			const FVector2D Out = (Low.At - G.At).GetSafeNormal();
			const double Far = FVector2D::Distance(Low.At, G.At);
			FForm& Door = Bore({FVector(G.At + Out * (G.R * .5), G.Z), FVector(G.At + Out * (High.R * .95), FMath::Lerp(G.Z, Low.Z, .4)), FVector(G.At + Out * FMath::Max(Far - Low.R * .45, High.R), Low.Z)}, 9., 12.);
			Door.Wide = {8., 9., 13.};
			Door.Blend = 4.;
			Door.Wobble = 1.2;
			const FVector2D Pit = G.At - Out * (G.R * .35);
			FForm& Hole = Round(Pit, In(Rng, 8., 10.), G.Top - 6., High.Z + 12., Rng);
			Hole.bVoid = true;
			Hole.Blend = 4.;
			Hole.Side = {FVector2D(0., 0.), FVector2D(1., 5.)};
			// Pillars hold what is left
			for (int32 K = 0; K < 2; ++K)
			{
				FForm& P = Round(G.At + Out.GetRotated(K ? 75. : -80.) * (G.R * .55), In(Rng, 3., 4.), G.Z - 3., G.Top + 3., Rng);
				P.Side = {FVector2D(0., 3.5), FVector2D(.4, 0.), FVector2D(.65, 0.), FVector2D(1., 4.5)};
				P.Blend = 3.;
			}
			FHall H;
			H.At = FVector(G.At, G.Z);
			H.Radius = G.R;
			H.Height = G.Top - G.Z;
			Halls.Add(H);
			Grottos.Add(G);
		}
	}

	// --- Tables: storeys of rock with lips that hang over ---
	TArray<FVector> Tops;
	TArray<FSpot> Highs;
	for (int32 I = 1; I < Num; ++I)
	{
		const FMeadow& M = Meadows[I];
		if (Grottos.FindByPredicate([&](const FGrotto& O) { return O.Under == I; }) && Rng.FRand() < .6f) continue;
		// On the side where no road leaves
		FVector2D Best(1., 0.);
		double Free = -9.;
		const double Off = In(Rng, 0., 30.);
		for (int32 K = 0; K < 12; ++K)
		{
			const FVector2D D = Way(Off + K * 30.);
			double Least = 1.2 - .9 * (D | (Mount - M.At).GetSafeNormal());
			for (const FIntPoint& W : Draft.Ways)
			{
				if (W.X != I && W.Y != I) continue;
				const FVector2D O = W.Y < 0 ? Mount : Meadows[W.X == I ? W.Y : W.X].At;
				Least = FMath::Min(Least, FVector2D::Distance(D, (O - M.At).GetSafeNormal()));
			}
			if (Least <= Free) continue;
			Free = Least;
			Best = D;
		}
		double R = In(Rng, 18., 26.), Z = M.Z + (Best | M.Up) * M.R * .06;
		FVector2D At = M.At + Best * (M.R * In(Rng, .55, .75));
		const int32 Storeys = Rng.FRand() < .5f ? 1 : 2;
		const float Style = Rng.FRand();
		for (int32 K = 0; K < Storeys; ++K)
		{
			const double Rise = Storeys == 1 ? In(Rng, 13., 20.) : In(Rng, 9., 13.);
			FForm& F = Round(At, R, Z - 8., Z + Rise, Rng);
			F.Lobes = .38;
			F.Aspect = In(Rng, .65, 1.3);
			F.Yaw = In(Rng, 0., 180.);
			F.Swell = 1.;
			F.Blend = 3.5;
			F.Edge = 3.5;
			// A mushroom, or a slab that leans: its back is a long green slope
			if (Style < .5f || K > 0)
			{
				const double Waist = In(Rng, 2.5, 5.), Over = In(Rng, 2., 4.5);
				F.Side = Lip(5., Waist, Over);
			}
			else
			{
				F.Tilt = Best * In(Rng, .28, .42);
				F.Edge = 5.;
				F.Side = {FVector2D(0., 3.), FVector2D(.6, -2.), FVector2D(1., 3.)};
			}
			FSpot S;
			S.At = FVector(At, Z + Rise);
			S.Radius = R * .6;
			S.Kind = ESpot::High;
			Highs.Add(S);
			Z += Rise;
			At += Way(In(Rng, 0., 360.)) * R * .3;
			R *= In(Rng, .58, .7);
		}
		Tops.Add(FVector(At, Z));
		const double BiteTurn = In(Rng, 60., 110.), BiteR = In(Rng, 9., 13.), BiteUp = In(Rng, 6., 8.);
		FForm& Bite = Hollow(M.At + Best.GetRotated(BiteTurn * Hand) * (M.R * .75), BiteR, M.Z, M.Z + BiteUp, Rng);
		Bite.Blend = 3.;
	}
	// Standing giants, leaning
	for (int32 I = 0; I < Num; ++I)
	{
		if (Rng.FRand() < .35f) continue;
		const FMeadow& M = Meadows[I];
		const FVector2D D = (M.At - Mount).GetSafeNormal().GetRotated(In(Rng, -70., 70.));
		const double High = In(Rng, 14., 34.);
		const double Out = In(Rng, .85, 1.05), Girth = In(Rng, 5., 9.);
		FForm& F = Round(M.At + D * (M.R * Out), Girth, M.Z - 20., M.Z + High, Rng);
		F.Aspect = In(Rng, 1.2, 2.);
		F.Yaw = In(Rng, 0., 180.);
		F.Edge = 5.;
		F.Tilt = Way(In(Rng, 0., 360.)) * .5;
		F.Side = {FVector2D(0., 6.), FVector2D(.5, 0.), FVector2D(.8, 1.), FVector2D(1., -2.)};
	}

	// Stone bows from table to table, and up to the shoulder of the mountain
	int32 Bows = 0;
	for (int32 I = 0; I < Tops.Num(); ++I)
	{
		const FVector& P = Tops[I];
		const FVector Q = I + 1 < Tops.Num() ? Tops[I + 1] : Tops[0];
		const double Gap = FVector::Dist2D(P, Q);
		if (Bows < 3 && Gap > 30. && Gap < 125. && FMath::Abs(P.Z - Q.Z) < Gap * .34)
		{
			const double Arch = In(Rng, 4., 9.), Bend = In(Rng, -10., 10.), Broad = In(Rng, 4.4, 6.);
			Rib(Bow(P - FVector(0., 0., .6), Q - FVector(0., 0., .6), Arch, Bend), Broad, 4.5, 10.);
			++Bows;
		}
		const FVector2D D = (FVector2D(P) - Mount).GetSafeNormal();
		const FVector Rim(Mount + D * (Wide * .97), Shoulder);
		const double Span = FVector::Dist2D(P, Rim);
		if (Span > 25. && Span < 80. && FMath::Abs(P.Z - Rim.Z) < Span * .4)
		{
			const double Arch = In(Rng, 2., 6.), Bend = In(Rng, -6., 6.);
			Rib(Bow(P - FVector(0., 0., .6), Rim - FVector(0., 0., .3), Arch, Bend), 4.8, 4.5, 9.);
		}
	}

	Raise(Forms, 0);
	Weather();

	// --- Who has to get where ---
	for (int32 I = 0; I + 1 < Num; ++I) AddSpot(FVector(Meadows[I].At, Meadows[I].Z), Meadows[I].R * .5, ESpot::Land, true);
	const int32 InHall = AddSpot(FVector(EyeAt - Mouths[0] * 21., Base), 9., ESpot::Hall);
	const int32 OnShoulder = AddSpot(FVector(Mount + Window * (Wide * .98), Shoulder), 7., ESpot::Ledge);
	const int32 OnRoof = AddSpot(FVector(Crown - Window * (Wide * .6), Peak), 14., ESpot::Roof);
	const int32 FirstGrotto = Spots.Num();
	for (const FGrotto& G : Grottos) AddSpot(FVector(G.At, G.Z), G.R * .6, ESpot::Hall);
	const int32 FirstDale = Spots.Num();
	for (const FVector& D : Dales) AddSpot(D, 26., ESpot::Land);
	const int32 FirstHigh = Spots.Num();
	Spots.Append(Highs);
	const int32 Rift = AddSpot(FVector(Meadows[Num - 1].At, Meadows[Num - 1].Z), Meadows[Num - 1].R * .5, ESpot::Land, true);
	auto Hub = [&](int32 I) { return I == Num - 1 ? Rift : I; };
	FindFloors();
	for (FSpot& S : Spots) Plant(S);

	for (const FIntPoint& W : Draft.Ways)
	{
		if (!Connect(Hub(W.X), W.Y < 0 ? InHall : Hub(W.Y), W.Y < 0 ? 6. : 7.5, .5, W.Y < 0 ? 0. : 9.))
		{
			Trouble = TEXT("no way between the meadows");
			return;
		}
	}
	Connect(OnShoulder, OnRoof, 4.);
	for (int32 I = 0; I < Dales.Num(); ++I) Connect(FirstDale + I, Hub(DaleOf[I]), 5., .5, 5.);
	for (int32 I = 0; I < Grottos.Num(); ++I) Connect(Hub(Grottos[I].Door), FirstGrotto + I, 5.);
	for (int32 I = FirstHigh; I < Rift; ++I)
	{
		int32 From = I - 1;
		if (I == FirstHigh || FVector::Dist2D(Spots[I].At, Spots[I - 1].At) > 45. || Spots[I].At.Z < Spots[I - 1].At.Z)
		{
			double Best = MAX_dbl;
			for (int32 K = 0; K < Num; ++K)
			{
				const double Far = FVector::Distance(Spots[Hub(K)].At, Spots[I].At);
				if (Far >= Best || Spots[Hub(K)].At.Z > Spots[I].At.Z) continue;
				Best = Far;
				From = Hub(K);
			}
		}
		Connect(From, I, 4., .5, 3.);
	}
	ReachAll();
}

/**
 * Frostbound Mire: a glacier has broken into blocks between two frozen lakes. White fields on top, joined by bridges of snow;
 * cracks as deep as houses between them; blue halls inside the ice, open to the cracks and to the sky.
 */
void FDuckRock::Mire(FRandomStream& Rng)
{
	using namespace DuckRock;
	const double B = Breadth, Snug = FMath::Lerp(.88, 1., (B - .8) / .2);
	Rough = 1.2;
	Strata = .55;
	Storey = 9.;
	const double Turn = In(Rng, 0., 360.), Hand = Rng.FRand() < .5f ? 1. : -1.;
	auto Lay = [&](const FVector2D& P) { return FVector2D(P.X, P.Y * Hand).GetRotated(Turn) * ((Shape == 0 ? 138. : 146.) * B); };
	// Two lakes, where the ice lies, and the shores. The first shore is the start, the last one the rift.
	struct FDraft { FVector2D Lake[2]; TArray<FVector2D> Ice, Shore; };
	const FDraft Drafts[] = {
		// The ice is a wall between the lakes
		{{FVector2D(-.78, -.25), FVector2D(.82, .3)}, {{-.1, -1.}, {.12, -.5}, {-.22, -.12}, {.18, .12}, {-.12, .52}, {.22, .72}, {0., 1.1}}, {{-1.12, .45}, {-.75, -.92}, {.8, -.5}, {1., .98}}},
		// It fills a corner, one lake at its foot, the other one up behind it
		{{FVector2D(-.55, .62), FVector2D(.75, -.72)}, {{-.75, -.5}, {-.25, -.25}, {.2, -.05}, {.62, .1}, {-.1, -.8}, {.25, .5}, {.85, .55}}, {{-1.05, 1.02}, {.35, 1.1}, {-1.1, .05}, {1.15, -.2}}},
		// A tongue of ice, the lakes to both sides of it
		{{FVector2D(-.15, .8), FVector2D(-.05, -.82)}, {{-.95, .1}, {-.5, -.08}, {-.05, .1}, {.4, -.08}, {.8, .12}, {.75, -.5}, {.85, .7}}, {{-1., .85}, {.42, 1.1}, {-.85, -.75}, {.72, -1.05}}},
	};
	Shape = Rng.RandRange(0, 2);
	const FDraft& Draft = Drafts[Shape];

	const double Lower = 6., Upper = In(Rng, 20., 25.);
	const FVector2D L0 = Lay(Draft.Lake[0]), L1 = Lay(Draft.Lake[1]);
	const double R0 = In(Rng, 52., 62.) * Snug, R1 = In(Rng, 44., 54.) * Snug;
	const FVector2D Along = L1 - L0;
	auto FloorZ = [&](const FVector2D& P) { return FMath::Lerp(Lower + 1., Upper, FMath::SmoothStep(.15, .85, ((P - L0) | Along) / Along.SizeSquared())); };

	// --- What lies under it all ---
	TArray<FVector2D> Ice;
	for (const FVector2D& P : Draft.Ice)
	{
		const double JX = In(Rng, -9., 9.), JY = In(Rng, -9., 9.);
		Ice.Add(Lay(P) + FVector2D(JX, JY));
	}
	for (const FVector2D& P : Ice)
	{
		FForm& F = Round(P, 48. * Snug, -40., FloorZ(P), Rng);
		F.Blend = 8.;
		F.Edge = 5.;
		F.Swell = 1.2;
		F.Side = {FVector2D(0., 12.), FVector2D(.6, 5.), FVector2D(1., 0.)};
	}
	for (int32 I = 0; I < 2; ++I)
	{
		const double Z = I ? Upper : Lower;
		FForm& Shore = Round(I ? L1 : L0, (I ? R1 : R0) * 1.34, -40., Z + 4., Rng);
		Shore.Lobes = .32;
		Shore.Swell = 3.;
		Shore.Blend = 8.;
		Shore.Edge = 6.;
		Shore.Side = {FVector2D(0., 14.), FVector2D(.7, 4.), FVector2D(1., 0.)};
	}
	TArray<FVector> Shores;
	for (int32 I = 0; I < Draft.Shore.Num(); ++I)
	{
		const FVector2D P = Lay(Draft.Shore[I]) + Way(In(Rng, 0., 360.)) * 6.;
		const double Z = FloorZ(P) + (I == 0 ? 3. : In(Rng, 8., 15.));
		const double R = In(Rng, 36., 46.) * Snug;
		FForm& F = Round(P, R, -40., Z, Rng);
		F.Lobes = .4;
		F.Swell = 3.5;
		F.Blend = 9.;
		F.Edge = 6.;
		F.Tilt = (P - (L0 + L1) * .5).GetSafeNormal() * In(Rng, .04, .12);
		F.Side = {FVector2D(0., 16.), FVector2D(.7, 5.), FVector2D(1., 0.)};
		Shores.Add(FVector(P, Z));
	}

	// --- The blocks of the glacier ---
	struct FBlock { FVector2D At; double Z, R; };
	TArray<FBlock> Blocks;
	const FVector2D Rise = Way(In(Rng, 0., 360.));
	for (int32 I = 0; I < Ice.Num(); ++I)
	{
		FBlock K;
		K.At = Ice[I];
		K.Z = FloorZ(K.At) + In(Rng, 23., 35.) + 7. * ((K.At | Rise) / (146. * B)) + (I % 3 == 0 ? 6. : 0.);
		FForm F;
		F.Shape = EShape::Shard;
		F.At = K.At;
		F.Seed = Rng.RandRange(1, 1 << 20);
		K.R = 999.;
		for (int32 J = 0; J < Ice.Num(); ++J)
		{
			if (J == I) continue;
			const FVector2D D = Ice[J] - K.At;
			if (D.Size() > 150.) continue;
			const FVector2D N = D.GetSafeNormal();
			const double Gap = 5.6 + 2. * Noise((Ice[J] + K.At) / 31., Seed + 3);
			F.Cracks.Add(FVector(N, (K.At | N) + D.Size() * .5 - Gap));
			K.R = FMath::Min(K.R, D.Size() * .5 - Gap);
		}
		F.Radius = 62. * Snug;
		const int32 Corners = Rng.RandRange(4, 6);
		const double First_ = In(Rng, 0., 360.);
		for (int32 J = 0; J < Corners; ++J)
		{
			const FVector2D N = Way(First_ + J * 360. / Corners + In(Rng, -14., 14.));
			F.Cracks.Add(FVector(N, (K.At | N) + In(Rng, 32., 52.) * Snug));
		}
		F.Low = FloorZ(K.At) - 9.;
		F.High = K.Z;
		F.Wobble = 1.8;
		F.Swell = 2.6;
		const double Lean = In(Rng, 0., 360.), Steep = In(Rng, .05, .2);
		F.Tilt = Way(Lean) * Steep;
		F.Blend = 3.;
		F.Edge = 3.;
		// The cracks close towards the top
		F.Side = {FVector2D(0., 3.), FVector2D(.25, -.5), FVector2D(.6, -1.), FVector2D(.9, 2.5), FVector2D(1., 1.5)};
		Forms.Add(F);
		Blocks.Add(K);
	}
	// Frozen lakes, dead level
	for (int32 I = 0; I < 2; ++I)
	{
		FForm& F = Round(I ? L1 : L0, I ? R1 : R0, I ? Upper : Lower, (I ? Upper : Lower) + 26., Rng);
		F.bVoid = true;
		F.Lobes = .3;
		F.Edge = 1.;
		F.Blend = 5.;
		F.Side = {FVector2D(0., 0.), FVector2D(.2, 6.), FVector2D(1., 14.)};
		FHall& Lake = Lakes.AddDefaulted_GetRef();
		Lake.At = FVector(F.At, F.Low);
		Lake.Radius = F.Radius;
		// Bergs frozen into it: slabs that came up slanting
		const int32 Num = Rng.RandRange(2, 3);
		for (int32 K = 0; K < Num; ++K)
		{
			const FVector2D D = Way(K * 360. / Num + In(Rng, 0., 70.));
			const double Out = In(Rng, .3, .62), Girth = In(Rng, 9., 14.), Up = In(Rng, 7., 11.);
			FForm& Berg = Round((I ? L1 : L0) + D * ((I ? R1 : R0) * Out), Girth, F.Low - 6., F.Low + Up, Rng);
			const double Lean = In(Rng, 0., 360.), Steep = In(Rng, .4, .52);
			Berg.Tilt = Way(Lean) * Steep;
			Berg.Lobes = .4;
			Berg.Aspect = In(Rng, .7, 1.4);
			Berg.Edge = 2.;
			Berg.Blend = 1.5;
		}
	}

	// --- Halls in the ice ---
	TArray<int32> Order;
	for (int32 I = 0; I < Blocks.Num(); ++I) Order.Add(I);
	Order.StableSort([&](int32 P, int32 Q) { return Blocks[P].R > Blocks[Q].R; });
	const int32 Wanted = B > .95 ? 3 : 4;
	for (int32 N = 0; N < Order.Num() && Halls.Num() < Wanted; ++N)
	{
		const FBlock& K = Blocks[Order[N]];
		const double Z = FloorZ(K.At) + .5, R = FMath::Clamp(K.R * .82, 17., 32.);
		if (K.Z - Z < 21.) continue;
		const double Top = K.Z - In(Rng, 4.5, 6.);
		FForm& F = Hollow(K.At, R, Z, Top, Rng);
		F.Lobes = .4;
		F.Aspect = In(Rng, .8, 1.25);
		F.Yaw = In(Rng, 0., 180.);
		FHall H;
		H.At = FVector(K.At, Z);
		H.Radius = R;
		H.Height = Top - Z;
		Halls.Add(H);
		// Doors to the cracks on all sides, tall and narrowing like a flame
		const double Off = In(Rng, 0., 360.);
		const int32 Doors = Rng.RandRange(3, 4);
		for (int32 D = 0; D < Doors; ++D)
		{
			const FVector2D O = Way(Off + D * 360. / Doors + In(Rng, -20., 20.));
			const double Half = In(Rng, 5.5, 9.);
			FForm& Door = Bore({FVector(K.At + O * (R * .5), Z), FVector(K.At + O * (R + 7.), FloorZ(K.At + O * (R + 7.)) + .4), FVector(K.At + O * (K.R + 22.), FloorZ(K.At + O * (K.R + 22.)) + .4)}, Half, In(Rng, 12., 17.));
			Door.Side = {FVector2D(0., 0.), FVector2D(.4, 0.), FVector2D(1., -.8 * Half)};
			Door.Blend = 3.;
			Door.Wobble = 1.;
		}
		// The sky comes in
		{
			const double HoleTurn = In(Rng, 0., 360.), HoleR = In(Rng, 7., 11.);
			FForm& Hole = Round(K.At + Way(HoleTurn) * (R * .3), HoleR, Top - 7., K.Z + 10., Rng);
			Hole.bVoid = true;
			Hole.Blend = 4.;
			Hole.Side = {FVector2D(0., -1.), FVector2D(1., 4.)};
		}
		const int32 Pillars = Rng.RandRange(3, 4);
		for (int32 P = 0; P < Pillars; ++P)
		{
			const FVector2D O = Way(Off + 40. + P * 360. / Pillars);
			const double PostOut = In(Rng, .5, .66), PostR = In(Rng, 2.6, 4.2);
			FForm& Post = Round(K.At + O * (R * PostOut), PostR, Z - 3., Top + 4., Rng);
			Post.Side = {FVector2D(0., 5.), FVector2D(.3, .3), FVector2D(.6, 0.), FVector2D(1., 7.)};
			Post.Blend = 4.;
		}
	}
	// Teeth of ice along the edges
	for (int32 I = 0; I < Blocks.Num() * 2; ++I)
	{
		const FBlock& K = Blocks[I % Blocks.Num()];
		const double Bearing = In(Rng, 0., 360.), Out = In(Rng, .75, .95), Girth = In(Rng, 3., 6.), Up = In(Rng, 6., 15.);
		FForm& F = Round(K.At + Way(Bearing) * (K.R * Out), Girth, K.Z - 6., K.Z + Up, Rng);
		F.Side = {FVector2D(0., 3.), FVector2D(.5, 0.), FVector2D(1., -2.)};
		F.Tilt = Way(In(Rng, 0., 360.)) * .9;
		F.Edge = 2.;
		F.Aspect = In(Rng, 1., 1.8);
		F.Yaw = In(Rng, 0., 180.);
	}
	// Snow bridges over the cracks
	TArray<FIntPoint> Pairs;
	for (int32 I = 0; I < Blocks.Num(); ++I)
	{
		for (int32 J = I + 1; J < Blocks.Num(); ++J)
		{
			const double Gap = FVector2D::Distance(Blocks[I].At, Blocks[J].At);
			if (Gap > 100. * B + 8.) continue;
			bool bBetween = false;
			const FVector2D Mid = (Blocks[I].At + Blocks[J].At) * .5;
			for (int32 K = 0; K < Blocks.Num(); ++K) bBetween |= K != I && K != J && FVector2D::Distance(Blocks[K].At, Mid) < Gap * .5;
			if (!bBetween) Pairs.Add(FIntPoint(I, J));
		}
	}

	Raise(Forms, 0);
	Weather();

	AddSpot(Shores[0], 18., ESpot::Land, true);
	const int32 OnLake0 = AddSpot(FVector(L0, Lower), 20., ESpot::Land, true);
	const int32 OnLake1 = AddSpot(FVector(L1, Upper), 20., ESpot::Land, true);
	AddSpot(Shores[1], 16., ESpot::Land, true);
	AddSpot(Shores[2], 16., ESpot::Land, true);
	const int32 FirstHall = Spots.Num();
	for (const FHall& H : Halls) AddSpot(H.At, H.Radius * .6, ESpot::Hall, true);
	const int32 FirstTop = Spots.Num();
	for (const FBlock& K : Blocks) AddSpot(FVector(K.At, K.Z), K.R * .7, ESpot::High, true);
	const int32 Rift = AddSpot(Shores.Last(), 18., ESpot::Land, true);
	FindFloors();
	for (FSpot& S : Spots) Plant(S);

	bool bGood = Connect(0, OnLake0, 8., .5, 9.);
	bGood &= Connect(OnLake0, 3, 6., .5, 8.);
	bGood &= Connect(4, OnLake1, 6., .5, 8.);
	bGood &= Connect(OnLake1, Rift, 7., .5, 9.);
	// Through the ice, from hall to hall
	int32 Last = OnLake0;
	TArray<int32> Left;
	for (int32 I = FirstHall; I < FirstTop; ++I) Left.Add(I);
	while (!Left.IsEmpty())
	{
		int32 Best = 0;
		for (int32 I = 1; I < Left.Num(); ++I) if (FVector::Dist2D(Spots[Left[I]].At, Spots[Last].At) < FVector::Dist2D(Spots[Left[Best]].At, Spots[Last].At)) Best = I;
		bGood &= Connect(Last, Left[Best], 5.);
		Last = Left[Best];
		Left.RemoveAt(Best);
	}
	bGood &= Connect(Last, OnLake1, 5.);
	// Up onto it from both shores, and over the bridges
	for (const int32 From : {3, 4})
	{
		int32 Best = FirstTop;
		for (int32 I = FirstTop; I < Rift; ++I) if (FVector::Dist2D(Spots[I].At, Spots[From].At) < FVector::Dist2D(Spots[Best].At, Spots[From].At)) Best = I;
		bGood &= Connect(From, Best, 6., .5, 4.);
	}
	for (const FIntPoint& P : Pairs) Connect(FirstTop + P.X, FirstTop + P.Y, 4.5);
	if (!bGood)
	{
		Trouble = TEXT("no way over the ice");
		return;
	}
	Tree = FVector(L0, Lower);
	ReachAll();
}

/**
 * Moonlit Cliffs: rocks that float above nothing, piled up like plates. Between the plates there are floors with a roof and a view on
 * all sides, some have a hole right through, and ribbons of stone wind from one to the next, higher and higher.
 */
void FDuckRock::Cliffs(FRandomStream& Rng)
{
	using namespace DuckRock;
	const double B = Breadth, Snug = FMath::Lerp(.9, 1., (B - .8) / .2);
	Rough = 1.5;
	Strata = .7;
	Storey = 8.;
	Sea = -44.;
	const double Turn = In(Rng, 0., 360.), Hand = Rng.FRand() < .5f ? 1. : -1.;
	auto Lay = [&](const FVector2D& P) { return FVector2D(P.X, P.Y * Hand).GetRotated(Turn) * (141. * B); };
	struct FDraft { TArray<FVector2D> At; TArray<double> Rise; TArray<FIntPoint> Ways; };
	const FDraft Drafts[] = {
		// A stair that winds up around an empty middle
		{{{-1.05, -.6}, {-.45, -1.}, {.3, -.95}, {.95, -.6}, {1.08, .15}, {.6, .75}, {-.1, .95}, {-.75, .7}, {-.75, .02}, {-.08, -.12}, {.42, .12}}, {0., .1, .22, .32, .45, .55, .66, .76, .5, .85, 1.},
			{{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 8}, {0, 8}, {7, 9}, {9, 10}, {5, 10}}},
		// Two rows, one high and one low
		{{{-1.1, -.35}, {-.55, -.6}, {.05, -.75}, {.65, -.62}, {1.12, -.2}, {1.02, .42}, {.5, .3}, {-.05, .1}, {-.6, .2}, {-1.02, .62}, {-.35, .85}, {.3, .95}}, {0., .12, .2, .12, .3, .5, .66, .56, .42, .6, .78, 1.},
			{{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 8}, {8, 9}, {9, 10}, {10, 11}, {6, 11}, {1, 8}}},
		// A tower of islands in the middle, arms around it
		{{{-1.15, .1}, {-.6, -.3}, {-.25, -.95}, {.45, -.9}, {1., -.5}, {.95, .3}, {.45, .85}, {-.3, .9}, {-.85, .72}, {-.02, -.05}, {.4, .2}}, {0., .15, .05, .25, .4, .55, .45, .3, .15, .75, 1.},
			{{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {6, 7}, {7, 8}, {8, 0}, {1, 9}, {5, 10}, {9, 10}, {6, 10}}},
	};
	Shape = Rng.RandRange(0, 2);
	const FDraft& Draft = Drafts[Shape];

	struct FIsle { FVector2D At; double Z, R; int32 Kind; };
	TArray<FIsle> Isles;
	const int32 Num = Draft.At.Num();
	TArray<FSpot> Highs;
	for (int32 I = 0; I < Num; ++I)
	{
		FIsle K;
		const double JX = In(Rng, -11., 11.), JY = In(Rng, -11., 11.);
		K.At = Lay(Draft.At[I]) + FVector2D(JX, JY) * B;
		K.Z = 9. + 62. * Draft.Rise[I] + In(Rng, -2., 2.);
		K.R = (I == 0 || I == Num - 1 ? In(Rng, 40., 46.) : In(Rng, 36., 54.)) * Snug;
		const double Limit = 214. - K.R;
		K.At = FVector2D(FMath::Clamp(K.At.X, -Limit, Limit), FMath::Clamp(K.At.Y, -Limit, Limit));
		// Plain, with a hole, or a pile of plates
		K.Kind = I == 0 || I == Num - 1 ? 0 : (I + Seed) % 3;
		Isles.Add(K);
	}
	const int32 Off = Rng.RandRange(0, 2);
	for (int32 I = 0; I < Num; ++I)
	{
		FIsle& K = Isles[I];
		if (I > 0 && I < Num - 1) K.Kind = (I + Off) % 3;
		// Three lobes below, each smaller and off to a side
		FVector2D At = K.At;
		double R = K.R, Z = K.Z;
		for (int32 L = 0; L < 3; ++L)
		{
			const double Thick = L == 0 ? In(Rng, 8., 11.) : In(Rng, 10., 14.);
			FForm& F = Round(At, R, Z - Thick, Z, Rng);
			F.Lobes = .42;
			F.Aspect = L ? 1. : In(Rng, .72, 1.3);
			F.Yaw = In(Rng, 0., 180.);
			F.Edge = 6.;
			F.Blend = 6.;
			F.Side = {FVector2D(0., -.34 * R), FVector2D(.4, -.08 * R), FVector2D(.75, 1.), FVector2D(1., 0.)};
			if (L == 0)
			{
				F.Swell = 2.4;
				F.Dish = K.Kind == 1 ? 0. : In(Rng, 0., 3.);
				const double Lean = In(Rng, 0., 360.), Steep = In(Rng, .02, .1);
				F.Tilt = Way(Lean) * Steep;
			}
			Z -= Thick * .72;
			At += Way(In(Rng, 0., 360.)) * R * .22;
			R *= In(Rng, .58, .72);
		}
		if (K.Kind == 1)
		{
			// A hole to look down through
			const double Bearing = In(Rng, 0., 360.), Girth = In(Rng, .24, .32);
			FForm& F = Round(K.At + Way(Bearing) * (K.R * .2), K.R * Girth, K.Z - 44., K.Z + 9., Rng);
			F.bVoid = true;
			F.Lobes = .4;
			F.Edge = 1.;
			F.Blend = 6.;
		}
		if (K.Kind == 2)
		{
			// One or two more plates above it, on legs of rock
			const int32 Plates = Rng.FRand() < .45f ? 2 : 1;
			FVector2D Up = K.At;
			double Low = K.Z, W = K.R * In(Rng, .8, .92);
			for (int32 L = 0; L < Plates; ++L)
			{
				const double Top = Low + In(Rng, 15., 18.);
				Up += Way(In(Rng, 0., 360.)) * W * .2;
				FForm& F = Round(Up, W, Top - In(Rng, 5., 6.5), Top, Rng);
				F.Lobes = .42;
				F.Aspect = In(Rng, .75, 1.25);
				F.Yaw = In(Rng, 0., 180.);
				F.Edge = 4.;
				F.Blend = 5.;
				F.Swell = 1.5;
				F.Side = {FVector2D(0., -3.), FVector2D(.6, 1.), FVector2D(1., 0.)};
				const double First_ = In(Rng, 0., 360.);
				for (int32 P = 0; P < 3; ++P)
				{
					const double Bearing = In(Rng, -15., 15.), Out = In(Rng, .45, .6), Girth = In(Rng, 3., 5.);
					FForm& Leg = Round(Up + Way(First_ + P * 120. + Bearing) * (W * Out), Girth, Low - 4., Top - 1.5, Rng);
					Leg.Side = {FVector2D(0., 4.), FVector2D(.35, 0.), FVector2D(.6, 0.), FVector2D(1., 6.)};
					Leg.Blend = 4.;
				}
				FHall H;
				H.At = FVector(Up, Low);
				H.Radius = W * .8;
				H.Height = Top - 6. - Low;
				Halls.Add(H);
				FSpot S;
				S.At = FVector(Up, Top);
				S.Radius = W * .5;
				S.Kind = ESpot::High;
				Highs.Add(S);
				Low = Top;
				W *= .72;
			}
		}
	}
	// Crumbs that hang around: too small to live on, fine to hop over
	for (int32 I = 0; I < 16; ++I)
	{
		const FIsle& K = Isles[I % Num];
		const double Bearing = In(Rng, 0., 360.), Out = In(Rng, 8., 18.), Girth = In(Rng, 3.5, 6.5);
		FForm& F = Round(K.At + Way(Bearing) * (K.R + Out), Girth, 0., 0., Rng);
		F.High = K.Z + In(Rng, -8., 14.);
		F.Low = F.High - In(Rng, 6., 11.);
		F.Edge = 3.;
		F.Side = {FVector2D(0., -3.), FVector2D(.7, .5), FVector2D(1., 0.)};
	}

	Raise(Forms, 0);
	Weather();

	for (int32 I = 0; I + 1 < Num; ++I) AddSpot(FVector(Isles[I].At, Isles[I].Z), Isles[I].R * .6, ESpot::Land, true);
	const int32 FirstHigh = Spots.Num();
	Spots.Append(Highs);
	const int32 Rift = AddSpot(FVector(Isles[Num - 1].At, Isles[Num - 1].Z), Isles[Num - 1].R * .5, ESpot::Land, true);
	auto Hub = [&](int32 I) { return I == Num - 1 ? Rift : I; };
	FindFloors();
	for (FSpot& S : Spots) Plant(S);
	for (const FIntPoint& W : Draft.Ways)
	{
		if (Connect(Hub(W.X), Hub(W.Y), 4.8)) continue;
		Trouble = TEXT("no way between the islands");
		return;
	}
	for (int32 I = FirstHigh; I < Rift; ++I)
	{
		int32 From = I - 1;
		if (I == FirstHigh || FVector::Dist2D(Spots[I].At, Spots[I - 1].At) > 30. || Spots[I].At.Z < Spots[I - 1].At.Z)
		{
			double Best = MAX_dbl;
			for (int32 K = 0; K < Num; ++K)
			{
				const double Far = FVector::Distance(Spots[Hub(K)].At, Spots[I].At);
				if (Far >= Best) continue;
				Best = Far;
				From = Hub(K);
			}
		}
		Connect(From, I, 3.6);
	}
	Tree = Spots[Num / 2].At;
	ReachAll();
}

/**
 * Ashen Caldera: a drowned crater. Pillars as thick as houses open up like trees and carry a second land over the lava. A wall leans over
 * one side of it all with a gallery in it, and a cone smokes at the other.
 */
void FDuckRock::Caldera(FRandomStream& Rng)
{
	using namespace DuckRock;
	const double B = Breadth, Snug = FMath::Lerp(.9, 1., (B - .8) / .2);
	Rough = 1.9;
	Strata = 1.;
	Storey = 5.;
	const double Turn = In(Rng, 0., 360.), Hand = Rng.FRand() < .5f ? 1. : -1.;
	auto Lay = [&](const FVector2D& P) { return FVector2D(P.X, P.Y * Hand).GetRotated(Turn) * (157. * B); };
	// Ash fields below, pillars, where the wall runs, and the cone
	struct FDraft { TArray<FVector2D> Field; TArray<double> Rise; TArray<FIntPoint> Ways; TArray<FVector2D> Pillar; TArray<FVector2D> Wall; FVector2D Cone; };
	const FDraft Drafts[] = {
		{{{-1., -.55}, {-.4, -.85}, {.3, -.8}, {.95, -.4}, {.35, -.1}, {-.35, .02}, {.75, .5}, {.05, .75}}, {0., .1, .25, .4, .3, .2, .7, 1.},
			{{0, 1}, {1, 2}, {2, 3}, {2, 4}, {4, 5}, {5, 0}, {3, 6}, {4, 6}, {6, 7}},
			{{-.72, -.12}, {-.08, -.48}, {.62, -.62}, {.7, .02}, {.02, .3}, {-.42, .45}, {.4, .98}, {-.62, -.95}}, {{-1.15, .1}, {-1.05, .62}, {-.62, 1.02}, {-.05, 1.2}}, FVector2D(-.75, .55)},
		{{{-1.05, .3}, {-.5, .62}, {.1, .85}, {.75, .75}, {-.45, -.05}, {.2, .18}, {.85, .05}, {.35, -.75}}, {0., .12, .22, .42, .2, .35, .55, 1.},
			{{0, 1}, {1, 2}, {2, 3}, {0, 4}, {4, 5}, {1, 5}, {5, 6}, {3, 6}, {6, 7}},
			{{-.85, .85}, {-.18, .35}, {.45, .5}, {-.05, -.25}, {.52, -.25}, {-.75, -.35}, {.95, -.42}, {-.2, 1.2}}, {{1.18, .5}, {1.2, -.1}, {1.05, -.62}, {.8, -1.05}}, FVector2D(-.42, -.82)},
		{{{-1.1, -.1}, {-.62, .35}, {-.6, -.55}, {0., .7}, {.02, -.8}, {.1, -.05}, {.65, .38}, {1.02, -.3}}, {0., .1, .15, .3, .35, .25, .6, 1.},
			{{0, 1}, {0, 2}, {1, 3}, {2, 4}, {1, 5}, {2, 5}, {3, 6}, {5, 6}, {6, 7}, {4, 7}},
			{{-.32, .08}, {-.28, .98}, {.38, .28}, {-.3, -.92}, {.42, -.42}, {.5, .85}, {.95, .12}, {-.98, .72}}, {{.62, 1.12}, {1.05, .85}, {1.22, .4}, {1.25, 0.}}, FVector2D(.62, -.95)},
	};
	Shape = Rng.RandRange(0, 2);
	const FDraft& Draft = Drafts[Shape];

	struct FAsh { FVector2D At; double Z, R; };
	TArray<FAsh> Ash;
	const int32 Num = Draft.Field.Num();
	for (int32 I = 0; I < Num; ++I)
	{
		FAsh K;
		const double JX = In(Rng, -9., 9.), JY = In(Rng, -9., 9.);
		K.At = Lay(Draft.Field[I]) + FVector2D(JX, JY) * B;
		K.R = In(Rng, 42., 54.) * Snug;
		const double Limit = 208. - K.R * .85;
		K.At = FVector2D(FMath::Clamp(K.At.X, -Limit, Limit), FMath::Clamp(K.At.Y, -Limit, Limit));
		K.Z = 5. + 26. * Draft.Rise[I] + In(Rng, -1., 1.);
		Ash.Add(K);
		FForm& F = Round(K.At, K.R, -40., K.Z, Rng);
		F.Lobes = .48;
		F.Aspect = In(Rng, .75, 1.3);
		F.Yaw = In(Rng, 0., 180.);
		F.Swell = 3.;
		F.Blend = 7.;
		F.Edge = 4.;
		F.Side = {FVector2D(0., 12.), FVector2D(.7, 5.), FVector2D(.9, 0.), FVector2D(1., 1.)};
	}
	// Lava has eaten its way through
	for (const FIntPoint& W : Draft.Ways)
	{
		if (Rng.FRand() < .45f) continue;
		const FVector2D P = Ash[W.X].At, Q = Ash[W.Y].At, Mid = (P + Q) * .5, N = FVector2D(-(Q - P).Y, (Q - P).X).GetSafeNormal();
		const double S = In(Rng, -8., 8.);
		FForm& F = Bore(Bow(FVector(Mid - N * 62., -12.), FVector(Mid + N * 62., -12.), 0., S * 2.), In(Rng, 6., 9.), 70.);
		F.Side = {FVector2D(0., 0.), FVector2D(.25, -1.), FVector2D(.4, 2.), FVector2D(1., 8.)};
		F.Blend = 4.;
		F.Wobble = 2.5;
	}

	// --- The second land ---
	TArray<FVector> Tops;
	TArray<double> TopR;
	for (int32 I = 0; I < Draft.Pillar.Num(); ++I)
	{
		const double JX = In(Rng, -8., 8.), JY = In(Rng, -8., 8.);
		FVector2D At = Lay(Draft.Pillar[I]) + FVector2D(JX, JY);
		At = FVector2D(FMath::Clamp(At.X, -188., 188.), FMath::Clamp(At.Y, -188., 188.));
		const double Waist = In(Rng, 8., 11.), Z = In(Rng, 42., 50.) + 14. * (I % 3 == 1) + 6. * (I % 2), Wide = In(Rng, 25., 33.) * Snug;
		FForm& F = Round(At, Waist, -40., Z, Rng);
		F.Lobes = .35;
		F.Swell = 1.6;
		F.Blend = 5.;
		F.Edge = 3.;
		const double Foot = (0. + 40.) / (Z + 40.);
		F.Side = {FVector2D(Foot, 9.), FVector2D(Foot + .14, 1.5), FVector2D(.72, 0.), FVector2D(.9, (Wide - Waist) * .62), FVector2D(.965, Wide - Waist), FVector2D(1., Wide - Waist - 1.)};
		Tops.Add(FVector(At, Z));
		TopR.Add(Wide);
	}
	TArray<FIntPoint> Pairs;
	{
		// The shortest net that ties them together, and a few more
		TArray<int32> Tied = {0};
		while (Tied.Num() < Tops.Num())
		{
			FIntPoint Best(0, 0);
			double Gap = MAX_dbl;
			for (const int32 P : Tied)
			{
				for (int32 Q = 0; Q < Tops.Num(); ++Q)
				{
					const double Far = FVector::Distance(Tops[P], Tops[Q]);
					if (Tied.Contains(Q) || Far >= Gap) continue;
					Gap = Far;
					Best = FIntPoint(P, Q);
				}
			}
			Tied.Add(Best.Y);
			Pairs.Add(Best);
		}
		for (int32 P = 0; P < Tops.Num(); ++P)
		{
			for (int32 Q = P + 1; Q < Tops.Num(); ++Q)
			{
				if (FVector::Dist2D(Tops[P], Tops[Q]) < 105. * B && !Pairs.Contains(FIntPoint(P, Q)) && !Pairs.Contains(FIntPoint(Q, P)) && Rng.FRand() < .4f) Pairs.Add(FIntPoint(P, Q));
			}
		}
	}

	// --- The wall, with a gallery behind windows ---
	TArray<FVector> Crest, Gallery;
	TArray<FVector2D> Inwards;
	{
		TArray<FVector2D> Rim;
		for (const FVector2D& P : Draft.Wall) Rim.Add(Lay(P));
		for (int32 I = 0; I + 1 < Rim.Num(); ++I)
		{
			for (int32 K = 0; K < 5 || (K == 5 && I + 2 == Rim.Num()); ++K)
			{
				const FVector2D P0 = Rim[FMath::Max(I - 1, 0)], P1 = Rim[I], P2 = Rim[I + 1], P3 = Rim[FMath::Min(I + 2, Rim.Num() - 1)];
				const double T = K / 5.;
				FVector2D P = (P1 * 2. + (P2 - P0) * T + (P0 * 2. - P1 * 5. + P2 * 4. - P3) * (T * T) + (P1 * 3. - P0 - P2 * 3. + P3) * (T * T * T)) * .5;
				P = FVector2D(FMath::Clamp(P.X, -200., 200.), FMath::Clamp(P.Y, -200., 200.));
				Crest.Add(FVector(P, 0.));
			}
		}
		const double Up = In(Rng, 54., 62.);
		for (int32 I = 0; I < Crest.Num(); ++I)
		{
			const double T = double(I) / (Crest.Num() - 1);
			const FVector2D D = FVector2D(Crest[FMath::Min(I + 1, Crest.Num() - 1)]) - FVector2D(Crest[FMath::Max(I - 1, 0)]);
			FVector2D N = FVector2D(-D.Y, D.X).GetSafeNormal();
			if ((N | FVector2D(Crest[I])) > 0.) N = -N;
			Inwards.Add(N);
			Crest[I].Z = Up + 5. * FMath::Sin(T * 7. + Seed % 7);
			Gallery.Add(FVector(FVector2D(Crest[I]) + N * 9., 27. + 4. * FMath::Sin(T * 5. + Seed % 5)));
		}
		FForm& F = Rib(Crest, 15., 100., 0.);
		F.Seed = Rng.RandRange(1, 1 << 20);
		F.Wobble = 3.5;
		F.Swell = 2.;
		F.Edge = 5.;
		F.Side = {FVector2D(0., 10.), FVector2D(.5, 7.), FVector2D(.72, 0.), FVector2D(.9, 5.), FVector2D(1., 4.)};
		FForm& G = Bore(Gallery, 11., 17.);
		G.Blend = 3.;
		G.Wobble = 2.;
		G.Side = {FVector2D(0., 0.), FVector2D(.55, 0.), FVector2D(1., -5.)};
		{
			// Open to the crater all along; pillars of rock hold the brow
			TArray<FVector> Front;
			for (int32 I = 0; I < Gallery.Num(); ++I) Front.Add(Gallery[I] + FVector(Inwards[I] * 15., .3));
			FForm& Open = Bore(Front, 9., 14.);
			Open.Blend = 3.;
			Open.Wobble = 2.;
		}
		for (int32 I = 2; I + 1 < Gallery.Num(); I += 3)
		{
			FForm& Post = Round(FVector2D(Gallery[I]) + Inwards[I] * 12., In(Rng, 2.6, 4.), Gallery[I].Z - 4., Gallery[I].Z + 21., Rng);
			Post.Side = {FVector2D(0., 4.), FVector2D(.3, 0.), FVector2D(.6, 0.), FVector2D(1., 6.)};
			Post.Blend = 4.;
		}
		for (int32 I = 1; I < Gallery.Num(); I += 4)
		{
			FHall H;
			H.At = Gallery[I];
			H.Radius = 13.;
			H.Height = 13.;
			Halls.Add(H);
		}
	}

	// --- The cone ---
	const FVector2D Cone = Lay(Draft.Cone);
	const double Mouth = In(Rng, 60., 68.), ConeR = 46. * Snug, Hearth = In(Rng, 12., 15.);
	{
		FForm& F = Round(Cone, 17., -40., Mouth, Rng);
		F.Lobes = .2;
		F.Swell = 1.5;
		F.Edge = 4.;
		F.Blend = 7.;
		F.Side = {FVector2D(0., ConeR), FVector2D(.38, ConeR - 14.), FVector2D(.7, 9.), FVector2D(1., 0.)};
		// It is hollow: a hearth with a lake of fire, and the sky at the end of the chimney
		FForm& Room = Hollow(Cone, 30. * Snug, Hearth, Hearth + 27., Rng);
		Room.Side = {FVector2D(0., 0.), FVector2D(.35, -3.), FVector2D(1., -21.)};
		Room.Blend = 4.;
		FForm& Pit = Round(Cone, 10., Hearth + 16., Mouth + 9., Rng);
		Pit.bVoid = true;
		Pit.Side = {FVector2D(0., -1.), FVector2D(1., 3.)};
		Pit.Blend = 4.;
		FForm& Fire = Round(Cone, 10., -14., Hearth + 3., Rng);
		Fire.bVoid = true;
		Fire.Lobes = .4;
		Fire.Edge = 1.;
		Fire.Blend = 3.;
		const FVector2D Near = (Ash[0].At - Cone).GetSafeNormal();
		const FVector2D Doors[] = {Near.GetRotated(In(Rng, -40., 40.)), Near.GetRotated(In(Rng, 110., 200.))};
		for (const FVector2D& D : Doors)
		{
			const double DoorR = In(Rng, 9., 12.), DoorUp = In(Rng, 13., 17.);
			FForm& Door = Bore({FVector(Cone + D * 20., Hearth), FVector(Cone + D * 66., Hearth - 2.)}, DoorR, DoorUp);
			Door.Blend = 5.;
			Door.Wobble = 1.5;
		}
		FHall H;
		H.At = FVector(Cone, Hearth);
		H.Radius = 30. * Snug;
		H.Height = 26.;
		Halls.Insert(H, 0);
	}

	Raise(Forms, 0);
	Weather();

	for (int32 I = 0; I + 1 < Num; ++I) AddSpot(FVector(Ash[I].At, Ash[I].Z), Ash[I].R * .6, ESpot::Land, true);
	const int32 FirstTop = Spots.Num();
	for (int32 I = 0; I < Tops.Num(); ++I) AddSpot(Tops[I], TopR[I] * .6, ESpot::High, true);
	const int32 InWall = AddSpot(Gallery[1], 7., ESpot::Hall, true);
	const int32 InWall2 = AddSpot(Gallery[Gallery.Num() - 2], 7., ESpot::Hall);
	const int32 OnCrest = AddSpot(Crest[Crest.Num() / 2], 10., ESpot::Roof);
	const int32 InCone = AddSpot(FVector(Cone + (Ash[0].At - Cone).GetSafeNormal() * 20., Hearth), 9., ESpot::Hall);
	const int32 OnCone = AddSpot(FVector(Cone + Way(In(Rng, 0., 360.)) * 15., Mouth), 9., ESpot::Roof);
	const int32 Rift = AddSpot(FVector(Ash[Num - 1].At, Ash[Num - 1].Z), Ash[Num - 1].R * .6, ESpot::Land, true);
	auto Hub = [&](int32 I) { return I == Num - 1 ? Rift : I; };
	FindFloors();
	for (FSpot& S : Spots) Plant(S);
	auto Closest = [&](int32 To, int32 From, int32 End)
	{
		int32 Best = From;
		for (int32 I = From; I < End; ++I) if (FVector::Dist2D(Spots[I].At, Spots[To].At) < FVector::Dist2D(Spots[Best].At, Spots[To].At)) Best = I;
		return Best;
	};
	bool bGood = true;
	for (const FIntPoint& W : Draft.Ways) bGood &= Connect(Hub(W.X), Hub(W.Y), 7., .5, 7.);
	for (const FIntPoint& P : Pairs) bGood &= Connect(FirstTop + P.X, FirstTop + P.Y, 4.5);
	bGood &= Connect(Closest(InWall, 0, Num - 1), InWall, 4.5);
	bGood &= Connect(InWall, InWall2, 4.5);
	bGood &= Connect(Closest(OnCone, 0, Num - 1), OnCone, 4.5);
	bGood &= Connect(Closest(OnCrest, FirstTop, InWall), OnCrest, 4.5);
	bGood &= Connect(InWall2, Closest(InWall2, FirstTop, InWall), 4.5);
	bGood &= Connect(OnCone, Closest(OnCone, FirstTop, InWall), 4.5);
	bGood &= Connect(Closest(InCone, 0, Num - 1), InCone, 5.5, .5, 4.);
	if (!bGood)
	{
		Trouble = TEXT("no way over the lava");
		return;
	}
	Tree = FVector(Cone, Mouth);
	ReachAll();
}

/**
 * Obsidian Spire: a city that climbs a mountain in great steps. Every square is the roof of a pillared hall that opens onto the square
 * below it, so there is always a way under the city, a way up its stairs, and one over its walls.
 */
void FDuckRock::Spire(FRandomStream& Rng)
{
	using namespace DuckRock;
	const double B = Breadth, Snug = FMath::Lerp(.9, 1., (B - .8) / .2);
	Rough = 0.;
	Strata = 0.;
	// The city keeps to its own streets: quarter turns only
	const int32 Quarter = Rng.RandRange(0, 3);
	const double Hand = Rng.FRand() < .5f ? 1. : -1.;
	auto Lay = [&](const FVector2D& P)
	{
		FVector2D Q(P.X, P.Y * Hand);
		for (int32 I = 0; I < Quarter; ++I) Q = FVector2D(-Q.Y, Q.X);
		return Q * (165. * B);
	};
	auto Sides = [&](const FVector2D& P) { return Quarter % 2 ? FVector2D(P.Y, P.X) : P; };
	// Squares: where, half their size, which step of the mountain, and to which side their hall opens
	struct FSquare { FVector2D At, Half; int32 Step; FVector2D Open; };
	struct FDraft { TArray<FSquare> Squares; TArray<FIntPoint> Ways, Walls; };
	const FDraft Drafts[] = {
		// Straight up, two wings
		{{{{-.98, 0.}, {.27, .4}, 0, {0., 0.}}, {{-.42, .02}, {.27, .3}, 1, {-1., 0.}}, {{-.3, .72}, {.34, .27}, 1, {-1., 0.}}, {{-.25, -.74}, {.32, .27}, 1, {-1., 0.}}, {{.2, .08}, {.27, .34}, 2, {-1., 0.}},
			{{.45, .8}, {.3, .25}, 2, {-1., 0.}}, {{.45, -.72}, {.32, .27}, 3, {-1., 0.}}, {{.88, .05}, {.32, .4}, 4, {-1., 0.}}}, {{0, 1}, {0, 2}, {1, 3}, {1, 4}, {2, 5}, {4, 5}, {4, 6}, {3, 6}, {4, 7}, {6, 7}}, {{2, 4}, {5, 7}, {3, 4}}},
		// Around a court
		{{{{-.9, -.8}, {.3, .3}, 0, {0., 0.}}, {{-.2, -.88}, {.3, .25}, 1, {-1., 0.}}, {{.5, -.82}, {.3, .3}, 1, {-1., 0.}}, {{.92, -.18}, {.26, .3}, 2, {0., -1.}}, {{.8, .5}, {.3, .3}, 3, {0., -1.}},
			{{.12, .75}, {.3, .3}, 3, {1., 0.}}, {{-.58, .62}, {.32, .34}, 4, {1., 0.}}, {{-.95, -.12}, {.24, .28}, 1, {0., -1.}}, {{0., -.05}, {.36, .34}, 0, {0., 0.}}}, {{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 5}, {5, 6}, {0, 7}, {7, 6}, {8, 1}, {8, 7}, {8, 3}}, {{5, 3}, {7, 5}}},
		// Two hills with a deep street between them
		{{{{-1., .55}, {.26, .32}, 0, {0., 0.}}, {{-.5, .72}, {.24, .3}, 1, {-1., 0.}}, {{.08, .82}, {.3, .26}, 2, {-1., 0.}}, {{.72, .75}, {.3, .3}, 3, {-1., 0.}}, {{-.1, .02}, {.62, .2}, 0, {0., 0.}},
			{{-.72, -.55}, {.3, .3}, 1, {0., 1.}}, {{-.05, -.7}, {.3, .3}, 2, {-1., 0.}}, {{.62, -.6}, {.3, .32}, 4, {-1., 0.}}}, {{0, 1}, {1, 2}, {2, 3}, {0, 4}, {4, 5}, {5, 6}, {6, 7}, {4, 6}, {4, 2}}, {{2, 6}, {3, 7}}},
	};
	Shape = Rng.RandRange(0, 2);
	const FDraft& Draft = Drafts[Shape];
	const double Step = In(Rng, 15.5, 17.);
	struct FCourt { FVector2D At, Half, Open; double Z; };
	TArray<FCourt> Courts;
	TArray<TPair<FVector, FVector>> Flights;
	auto Box = [&](const FVector2D& At, const FVector2D& Half, double Low, double High) -> FForm&
	{
		FForm& F = Forms.AddDefaulted_GetRef();
		F.Shape = EShape::Box;
		F.At = At;
		F.Half = Half;
		F.Low = Low;
		F.High = High;
		F.Blend = 0.;
		F.Edge = 0.;
		return F;
	};
	for (const FSquare& S : Draft.Squares)
	{
		FCourt C;
		auto Even = [](const FVector2D& P) { return FVector2D(FMath::RoundToInt32(P.X * .5) * 2., FMath::RoundToInt32(P.Y * .5) * 2.); };
		C.At = Even(Lay(S.At));
		C.Half = Even(Sides(S.Half) * (165. * B)) + FVector2D(1., 1.);
		C.Open = Lay(S.Open).GetSafeNormal();
		C.Z = 7. + Step * S.Step;
		Courts.Add(C);
		Box(C.At, C.Half, -40., C.Z);
	}
	// A darker rock carries it
	for (const FCourt& C : Courts)
	{
		FForm& F = Round(C.At, C.Half.Size() * .82, -40., C.Z - 9., Rng);
		F.Lobes = .3;
		F.Wobble = 3.;
		F.Swell = 3.;
		F.Edge = 4.;
		F.Blend = 6.;
		F.Side = {FVector2D(0., 14.), FVector2D(.8, 3.), FVector2D(1., 0.)};
	}
	// --- Every square has levels of its own: a terrace, and a sunken garden with the light of the hall under it ---
	for (int32 I = 0; I < Courts.Num(); ++I)
	{
		const FCourt& C = Courts[I];
		const double TurnX = Rng.FRand() < .5f ? 1. : -1., TurnY = Rng.FRand() < .5f ? 1. : -1.;
		const FVector2D Turned(TurnX, TurnY);
		// The terrace fills one corner, away from the stairs
		const double ShareX = In(Rng, .38, .5), ShareY = In(Rng, .38, .5);
		const FVector2D Half(C.Half.X * ShareX, C.Half.Y * ShareY);
		FVector2D At(C.At.X + Turned.X * (C.Half.X - Half.X), C.At.Y + Turned.Y * (C.Half.Y - Half.Y));
		if (FMath::Abs(C.Open.X) > .5) At.X = C.At.X - C.Open.X * (C.Half.X - Half.X);
		if (FMath::Abs(C.Open.Y) > .5) At.Y = C.At.Y - C.Open.Y * (C.Half.Y - Half.Y);
		const double Up = In(Rng, 5., 7.5);
		Box(At, Half, C.Z - 2., C.Z + Up);
		if (Rng.FRand() < .55f) Box(At * 1. + (At - C.At).GetSafeNormal() * 6., Half * .55, C.Z, C.Z + Up * 2.);
		// Two broad flights, one on each open side
		const FVector2D In_(At.X > C.At.X ? -1. : 1., At.Y > C.At.Y ? -1. : 1.);
		Flights.Add({FVector(At.X + In_.X * (Half.X + Up * 2.), At.Y, C.Z), FVector(At.X + In_.X * Half.X, At.Y, C.Z + Up)});
		Flights.Add({FVector(At.X, At.Y + In_.Y * (Half.Y + Up * 2.), C.Z), FVector(At.X, At.Y + In_.Y * Half.Y, C.Z + Up)});
	}
	// --- Halls under the squares ---
	for (const FCourt& C : Courts)
	{
		if (C.Z < 20.) continue;
		const double Z = C.Z - Step, Top = C.Z - 3.6;
		const FVector2D Deep = C.Half - FVector2D(6., 6.);
		Box(C.At + C.Open * 5., Deep + FVector2D(FMath::Abs(C.Open.X), FMath::Abs(C.Open.Y)) * 9., Z, Top).bVoid = true;
		const int32 NX = FMath::Max(2, FMath::RoundToInt32(Deep.X * 2. / 13.)), NY = FMath::Max(2, FMath::RoundToInt32(Deep.Y * 2. / 13.));
		for (int32 X = 0; X < NX; ++X)
		{
			for (int32 Y = 0; Y < NY; ++Y) Posts.Add(TPair<FVector, double>(FVector(C.At + C.Open * 4. + FVector2D((X + .5) / NX * 2. - 1., (Y + .5) / NY * 2. - 1.) * Deep, Z), Top - Z));
		}
		// Light falls in
		FForm& Shaft = Box(C.At - C.Open * (FVector2D(C.Half.X * C.Open.X, C.Half.Y * C.Open.Y).Size() * .35), FVector2D(5., 5.), Top - 1., C.Z + 8.);
		Shaft.bVoid = true;
		FHall H;
		H.At = FVector(C.At, Z);
		H.Radius = FMath::Min(Deep.X, Deep.Y);
		H.Height = Top - Z;
		Halls.Add(H);
	}
	// --- What stands on them ---
	TArray<FSpot> Highs;
	for (int32 I = 0; I < Courts.Num(); ++I)
	{
		const FCourt& C = Courts[I];
		const int32 Num = Rng.RandRange(1, 2);
		for (int32 K = 0; K < Num; ++K)
		{
			const double CornerX = Rng.FRand() < .5f ? 1. : -1., CornerY = Rng.FRand() < .5f ? 1. : -1.;
			const FVector2D Corner((K ? 1. : -1.) * CornerX, CornerY);
			const double HalfX = In(Rng, 7., 10.), HalfY = In(Rng, 7., 10.);
			const FVector2D Half(HalfX, HalfY);
			const FVector2D At = C.At + FVector2D(Corner.X * (C.Half.X - Half.X), Corner.Y * (C.Half.Y - Half.Y));
			const double Tall = In(Rng, 8., 13.);
			Box(At, Half, C.Z - 2., C.Z + Tall);
			// A passage goes through it
			Box(At, Rng.FRand() < .5f ? FVector2D(3.6, 40.) : FVector2D(40., 3.6), C.Z, C.Z + 6.).bVoid = true;
			FSpot S;
			S.At = FVector(At, C.Z + Tall);
			S.Radius = 5.;
			S.Kind = ESpot::Roof;
			Highs.Add(S);
		}
	}
	{
		// The Spire
		const FCourt& C = Courts[Draft.Squares.Num() - 1];
		const FVector2D At = C.At - C.Open * (FMath::Abs(C.Open.X) > .5 ? C.Half.X - 9. : C.Half.Y - 9.);
		for (int32 K = 0; K < 4; ++K) Box(At, FVector2D(9. - 2. * K, 9. - 2. * K), C.Z - 2., C.Z + 12. + 11. * K);
	}

	Raise(Forms, 0);

	int32 Top = 0;
	for (int32 I = 0; I < Courts.Num(); ++I) if (Courts[I].Z > Courts[Top].Z) Top = I;
	TArray<int32> Index;
	Index.Init(INDEX_NONE, Courts.Num());
	for (int32 I = 0; I < Courts.Num(); ++I) if (I != Top) Index[I] = AddSpot(FVector(Courts[I].At, Courts[I].Z), 14., ESpot::Land, true);
	const int32 FirstHall = Spots.Num();
	for (const FHall& H : Halls) AddSpot(H.At + FVector(0., 0., 0.), 12., ESpot::Hall, false);
	const int32 FirstHigh = Spots.Num();
	Spots.Append(Highs);
	const int32 Rift = AddSpot(FVector(Courts[Top].At, Courts[Top].Z), 14., ESpot::Land, true);
	Index[Top] = Rift;
	FindFloors();
	for (FSpot& S : Spots) Plant(S);
	// Grand stairs lead from the front of every hall up onto its roof
	TArray<uint8> Done;
	Done.Init(0, Courts.Num() * Courts.Num());
	for (int32 I = 0; I < Courts.Num(); ++I)
	{
		const FCourt& C = Courts[I];
		if (C.Z < 20.) continue;
		const FVector2D Edge = C.At + FVector2D(C.Open.X * C.Half.X, C.Open.Y * C.Half.Y), Across(-C.Open.Y, C.Open.X);
		int32 Below = INDEX_NONE;
		double Aside = 0.;
		for (int32 K = 0; K < Courts.Num() && Below == INDEX_NONE; ++K)
		{
			const FCourt& D = Courts[K];
			if (K == I || D.Z > C.Z - Step * .5) continue;
			const double Run = (C.Z - D.Z) * 2. + 4.;
			for (const double Off : {0., 10., -10., 20., -20.})
			{
				const FVector2D Foot = Edge + C.Open * Run + Across * Off - D.At;
				if (FMath::Abs(Foot.X) > D.Half.X - 3. || FMath::Abs(Foot.Y) > D.Half.Y - 3.) continue;
				Below = K;
				Aside = Off;
				break;
			}
		}
		if (Below == INDEX_NONE) continue;
		const double Run = (C.Z - Courts[Below].Z) * 2.;
		Stair(FVector(Edge + C.Open * Run + Across * Aside, Courts[Below].Z), FVector(Edge + Across * Aside, C.Z), 7.);
		Done[I * Courts.Num() + Below] = Done[Below * Courts.Num() + I] = 1;
	}
	for (const TPair<FVector, FVector>& F : Flights) Stair(F.Key, F.Value, 6.);
	// Up to the roofs, along the wall
	auto Reached = [&](int32 Spot)
	{
		const int32 F = FloorAt(FVector2D(Spots[Spot].At), Spots[Spot].At.Z, 3.);
		return F != INDEX_NONE && Floors[F].bReach;
	};
	FindFloors();
	Flood();
	for (const FIntPoint& W : Draft.Ways)
	{
		if (Done[W.X * Courts.Num() + W.Y] || (Reached(Index[W.X]) && Reached(Index[W.Y]) && Courts[W.X].Z == Courts[W.Y].Z)) continue;
		if (Connect(Index[W.X], Index[W.Y], 5.)) continue;
		Trouble = TEXT("no way between the squares");
		return;
	}
	for (const FIntPoint& W : Draft.Walls) Connect(Index[W.X], Index[W.Y], 4.);
	FindFloors();
	Flood();
	for (int32 I = FirstHall; I < Rift; ++I)
	{
		if (Reached(I)) continue;
		int32 Best = 0;
		double Gap = MAX_dbl;
		for (int32 K = 0; K < Courts.Num(); ++K)
		{
			const double Far = FVector2D::Distance(FVector2D(Spots[I].At), Courts[K].At) + 3. * FMath::Abs(Courts[K].Z - Spots[I].At.Z);
			if (Far >= Gap || Courts[K].Z > Spots[I].At.Z + 2.) continue;
			Gap = Far;
			Best = K;
		}
		Connect(Index[Best], I, 3.4);
	}
	Tree = Spots[Rift].At;
	ReachAll();
}
