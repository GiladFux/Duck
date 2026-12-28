#include "Stage/DuckDresser.h"

/*
 * What stands in the places of the two green stages. Every place shows one set piece, with quiet ground around it, and
 * places of one kind take turns with them.
 */
namespace DuckScenery
{
	using namespace DuckDressing;
	using EPlace = FDuckRegion::EPlace;

	namespace
	{
		/** A few young ones that came up from seed, close together with bushes at their feet */
		void Thicket(FComposer& S, FKind& Tree, FKind& Bush, const FVector2D& XY, double Size)
		{
			S.Open();
			const double First = S.Turn();
			const double Yaw = S.Turn();
			S.Stand(Tree, XY, {.Foot = 48. * Size, .Steep = .74, .Uneven = 75.}, Yaw, Size);
			const int32 Count = S.Num(2, 3);
			for (int32 I = 0; I < Count; ++I)
			{
				const double Wide = S.In(1., 1.35), Turned = S.Turn();
				const double Out = 45. + 80. * Wide + 10. * Size;	// against the trunk, no gap to get stuck in
				S.Stand(Bush, XY + FVector2D(Out, 0.).GetRotated(First + I * 53.), {.Foot = 85. * Wide, .Steep = .75, .Uneven = 70., .Bury = 8.}, Turned, Wide);
			}
			S.Close();
		}

		/** Thickets near the border of open ground, so that it has an end */
		void Hem(FComposer& S, FKind& Tree, FKind& Bush, int32 Count, double Small, double Big)
		{
			// The places of an invented map are smaller, and open country has to stay open
			if (S.Land.bWild && S.Place.Kind == EPlace::Open) --Count;
			for (int32 I = 0, Try = 0; I < Count && Try < 40; ++Try)
			{
				const double Out = S.Place.Radius * S.In(.75, 1.3), Angle = S.Turn();
				const double Size = S.In(Small, Big);
				const FVector2D XY = S.Place.At + FVector2D(Out, 0.).GetRotated(Angle);
				double Inside;
				if (S.Land.PlaceAt(XY, &Inside) != S.Index || Inside > 900. || !S.D.Room.IsFree(XY, 350.)) continue;
				Thicket(S, Tree, Bush, XY, Size);
				++I;
			}
		}

		/** On steep land little of a set piece finds room. Small groups all over it keep a stony place stony and a ruin a ruin. */
		void Rubble(FComposer& S, EPlace Kind, TFunctionRef<void(const FVector2D&, double, double)> Set)
		{
			if (!S.Land.bWild || S.Place.Kind != Kind) return;
			const int32 Most = FMath::Clamp(FMath::RoundToInt32(1.2 * FMath::Square(S.Place.Radius / 1000.)), 5, 16);
			TArray<FVector2D> Stood;
			for (int32 Try = 0; Try < 90 && Stood.Num() < Most; ++Try)
			{
				const double Share = S.In(0., 1.), Angle = S.Turn();
				const double Big = S.In(1.2, 2.7), Yaw = S.Turn();
				const FVector2D XY = S.Place.At + FVector2D(2. * S.Place.Radius * FMath::Sqrt(Share), 0.).GetRotated(Angle);
				double Inside;
				if (S.Land.PlaceAt(XY, &Inside) != S.Index || Inside < 150. || !S.D.Room.IsFree(XY, 420.) || Stood.ContainsByPredicate([&](const FVector2D& Other) { return FVector2D::Distance(Other, XY) < 1400.; })) continue;
				Set(XY, Big, Yaw);
				Stood.Add(XY);
			}
		}

		/** What is left of a house: a corner, and a column that stood by its door */
		void Corners(FComposer& S, const FMasonry& M)
		{
			Rubble(S, EPlace::Ruin, [&](const FVector2D& XY, double Big, double Yaw)
			{
				const FVector2D X = FVector2D(1., 0.).GetRotated(Yaw), Y = X.GetRotated(90.);
				const double Half = 300. * M.WallSize;
				S.Open();
				if (S.Wall(M, XY, Yaw))
				{
					if (Big > 1.7) S.Wall(M, XY - X * Half + Y * Half, Yaw + 90.);
					if (M.Broken) S.Stand(*M.Broken, XY + X * (Half + M.ColumnFoot), {.Foot = M.ColumnFoot, .Uneven = 80., .Bury = 20.}, Yaw, M.BrokenSize);
				}
				S.Close();
			});
		}

		/** Tent, fire and seats round it, near the road. Everybody sits with his back to the wild. */
		bool Camp(FComposer& S, FKind& Tent, FKind& Fire, FKind& Log, FKind& Lamp, int32 Tents)
		{
			FVector2D At;
			if (!S.FindSite(700., At, [](const FSpot& P) { return -.25 * FMath::Abs(P.Road - 1300.); })) return false;
			const double First = S.Turn();
			S.Open();
			S.Stand(Fire, At, {.Foot = 80., .Uneven = 25., .Bury = 4.}, First, .95);	// below the knee
			for (int32 I = 0; I < Tents; ++I)
			{
				const double Angle = First + I * 75.;
				S.Stand(Tent, At + FVector2D(620., 0.).GetRotated(Angle), {.Foot = 170., .Uneven = 70., .Bury = 12.}, Angle + 180., 1.15);
			}
			for (int32 I = 0; I < 4 - Tents; ++I)
			{
				const double Angle = First + (Tents > 2 ? 255. : 160. + I * 110.);
				S.Lay(Log, At + FVector2D(460., 0.).GetRotated(Angle), Angle + 90., 250., 60., .85, true);
			}
			S.Stand(Lamp, At + FVector2D(115., 0.).GetRotated(First + (Tents > 2 ? 200. : 215.)), {.Foot = 65.}, First, .8);
			S.Close();
			S.Wear(At, 600., .08);
			S.Glades.Emplace(At.X, At.Y, 850.);
			return true;
		}

		/** One old tree that is seen from everywhere, what fell from it, and two bushes in its lee. Takes a smaller site where there is no big one. */
		bool Lone(FComposer& S, FKind& Tree, FKind& Log, FKind& Bush, double Tall, TFunctionRef<double(const FVector2D&)> Rooted)
		{
			FVector2D At;
			for (const double Wide : {650., 350., 170.})
			{
				auto Rise = [&](const FSpot& P) { return -.4 * S.Shelter(FVector2D(P.P), 1500.) - .2 * FVector2D::Distance(FVector2D(P.P), S.Place.At) + 4000. * FMath::Min(Rooted(FVector2D(P.P)), .4); };
				const bool bSite = S.FindSite(Wide, At, Rise);
				if (!bSite || Rooted(At) <= 0.) continue;
				const double Yaw = S.Turn(), Lee = S.Turn();
				if (!S.Stand(Tree, At, {.Foot = 50. * Tall, .Gap = 220., .Steep = .76, .Uneven = 110., .Bury = 25.}, Yaw, Tall)) continue;
				for (int32 I = 0; I < 6; ++I) if (S.Lay(Log, At + FVector2D(560., 0.).GetRotated(Lee + 180. + I * 40.), Lee + 90. + I * 40., 290., 72., 1., true)) break;
				S.Open();
				for (int32 I = 0; I < 2; ++I)
				{
					const double Size = S.In(1.05, 1.35), Turned = S.Turn();
					S.Stand(Bush, At + FVector2D(600. + 30. * I, 0.).GetRotated(Lee + 15. * I), {.Foot = 85. * Size, .Bury = 8.}, Turned, Size);
				}
				S.Close();
				return true;
			}
			return false;
		}

		/** Direction from here to the closest road */
		double ToRoad(const FComposer& S, const FVector2D& XY)
		{
			double Best = MAX_dbl, Yaw = 0.;
			for (int32 I = 0; I < 24; ++I)
			{
				const double Road = S.Land.Sample(S.Land.Road, XY + FVector2D(700., 0.).GetRotated(I * 15.));
				if (Road < Best) { Best = Road; Yaw = I * 15.; }
			}
			return Yaw;
		}
	}

	// ---------------------------------------------------------------- 1 Gilded Highlands
	bool IsRed(const FDresser& D, int32 Place)
	{
		const int32 Turn = D.TurnOf(Place) % 3;
		switch (D.Land.Places[Place].Kind)
		{
		case EPlace::Stone: return false;
		case EPlace::Ruin: return true;
		case EPlace::Hollow: return Turn == 1;
		default: return Turn != 1;
		}
	}

	void DressHighlands(FDresser& D, int32 Place, FRandomStream& Rng)
	{
		FComposer S(D, Place, Rng);
		FKind& Pine = D.Kind(TEXT("Tree"), TEXT("SM_BlackPine"));
		FKind& Maple = D.Kind(TEXT("Maple"), TEXT("SM_AmberMaple"));
		FKind& Bush = D.Kind(TEXT("Bush"), TEXT("SM_BerryBush"));
		FKind& Fern = D.Kind(TEXT("Fern"), TEXT("SM_FernClump"), false, TEXT("SM_Sedge"));
		FKind& Toadstools = D.Kind(TEXT("Toadstools"), TEXT("SM_ToadstoolRing"), false);
		FKind& Log = D.Kind(TEXT("Log"), TEXT("SM_FallenLog"));
		FKind& Stump = D.Kind(TEXT("Stump"), TEXT("SM_TreeStump"));
		FKind& Stone = D.Kind(TEXT("Stone"), TEXT("SM_StandingStone"), true, TEXT("SM_RuinPillar"));
		FKind& Lamp = D.Kind(TEXT("Lamp"), TEXT("SM_Votive"));
		FMasonry Abbey;
		Abbey.Wall = &D.Kind(TEXT("Wall"), TEXT("SM_RuinWall"));
		Abbey.Column = &D.Kind(TEXT("Accent"), TEXT("SM_RuinPillar"));
		Abbey.Broken = &D.Kind(TEXT("Broken"), TEXT("SM_RuinColumnBroken"), true, TEXT("SM_RuinPillar"));
		Abbey.Fallen = &D.Kind(TEXT("Fallen"), TEXT("SM_RuinColumnFallen"));
		Abbey.WallSize = 1.35;
		Abbey.ColumnSize = 1.8;
		Abbey.BrokenSize = 1.45;
		Abbey.FallenSize = 1.25;
		Abbey.ColumnFoot = 112.;
		const int32 Turn = D.TurnOf(Place) % 3;
		const bool bRed = IsRed(D, Place);
		FVector2D At;

		auto Stood = [&]() { return Maple.At.Num() + Stone.At.Num() + Log.At.Num(); };
		const int32 Before = Stood();

		switch (S.Place.Kind)
		{
		case EPlace::Open:
			if (Turn == 0)
			{
				// One old maple on the rise, seen from everywhere, and its fallen fruit around it
				if (S.FindSite(700., At, [&](const FSpot& P) { return -.7 * S.Shelter(FVector2D(P.P), 1500.); }))
				{
					const double Yaw = S.Turn();
					S.Stand(Maple, At, {.Foot = 125., .Gap = 260., .Uneven = 110., .Bury = 25.}, Yaw, 2.5);
					const double Lee = S.Turn();
					S.Open();
					for (int32 I = 0; I < 2; ++I)
					{
						const double Wide = S.In(.9, 1.3), Turned = S.Turn();
						S.Stand(Bush, At + FVector2D(560. + 40. * I, 0.).GetRotated(Lee + 17. * I), {.Foot = 85. * Wide, .Bury = 8.}, Turned, Wide);
					}
					S.Close();
					S.Boulders(At + FVector2D(620., 0.).GetRotated(Lee + 190.), 1.1, Lee);
				}
			}
			else if (Turn == 1)
			{
				Camp(S, D.Kind(TEXT("Tent"), TEXT("SM_CampTent")), D.Kind(TEXT("Fire"), TEXT("SM_CampFire"), false), Log, Lamp, 2);
			}
			else if (S.FindSite(420., At, [](const FSpot& P) { return .1 * FMath::Min(P.Road, 2600.); }))
			{
				// Two rows of stones lead from the road to a great one
				const double Yaw = ToRoad(S, At);
				const FVector2D Way = FVector2D(1., 0.).GetRotated(Yaw), Side(-Way.Y, Way.X);
				S.Stand(Stone, At, {.Foot = 135., .Uneven = 90., .Bury = 30.}, Yaw, 2.1);
				S.Wear(At, 380., .3);
				for (int32 I = 1; I < 8; ++I)
				{
					for (const double Hand : {-1., 1.})
					{
						const double Size = S.In(.62, .85), Off = S.In(-30., 30.), Lean = S.In(-7., 7.);
						const FVector2D XY = At + Way * (I * 470. + Off) + Side * Hand * 270.;
						if (S.Chance(.15)) S.Stand(Stone, XY + Side * Hand * 60., {.Foot = 60., .Gap = 60., .Bury = -25., .Pitch = 86.}, Yaw + 90. * Hand, Size);
						else S.Stand(Stone, XY, {.Foot = 62., .Bury = 25., .Roll = Lean}, Yaw, Size);
					}
					S.Wear(At + Way * I * 470., 260., .35);
				}
			}
			if (Stood() == Before) Lone(S, bRed ? Maple : Pine, Log, Bush, 2.4, [](const FVector2D&) { return 1.; });
			Hem(S, bRed ? Maple : Pine, Bush, 3, .6, .95);
			break;

		case EPlace::Wood:
			if (Turn == 2)
			{
				// An orchard gone wild: still in its rows, with stumps in the gaps and what is left of its wall
				const FVector2D X = FVector2D(1., 0.).GetRotated(S.Place.Axis), Y = X.GetRotated(90.);
				for (const double Hand : {-1., 1.})
				{
					for (int32 I = -2; I <= 2; ++I) if (S.Chance(.72)) S.Wall(Abbey, S.Place.Heart + X * I * 810. + Y * Hand * 2650., S.Place.Axis);
				}
				for (int32 V = -4; V <= 4; ++V)
				{
					for (int32 U = -6; U <= 5; ++U)
					{
						const double JX = S.In(-30., 30.), JY = S.In(-30., 30.), Yaw = S.Turn();
						const double Grown = S.In(.85, 1.15), Dice = S.In(0., 1.);
						// Beds of four by three, with a cart's way between them
						const double Along = 430. * U + 480. * FMath::FloorToDouble((U + 6) / 4.) - 265., Across = 440. * V + 480. * (FMath::FloorToDouble((V + 4) / 3.) - 1.);
						const FVector2D XY = S.Place.Heart + X * (Along + JX) + Y * (Across + JY);
						double Inside;
						if (S.Land.PlaceAt(XY, &Inside) != Place || Inside < 200.) continue;
						const double Size = Grown * FMath::Lerp(.65, 1.05, FMath::Clamp(Inside / 1500., 0., 1.));
						if (Dice < .80) S.Stand(Maple, XY, {.Foot = 45., .Steep = .76, .Uneven = 70.}, Yaw, Size);
						else if (Dice < .9) S.Stand(Stump, XY, {.Foot = 70., .Uneven = 70.}, Yaw, .8);
						else S.Stand(Bush, XY, {.Foot = 90., .Uneven = 70., .Bury = 8.}, Yaw, 1.1);
					}
				}
			}
			else
			{
				if (S.FindSite(520., At, [&](const FSpot&) { return 0.; }))
				{
					S.Glades.Emplace(At.X, At.Y, 430.);
					if (bRed)
					{
						// A fairy ring round a stump
						const double Yaw = S.Turn();
						S.Stand(Stump, At, {.Foot = 90.}, Yaw, 1.2);
						S.Ring(At, 270., 9, [&](const FVector2D& XY, double Angle, int32) { const double Size = S.In(.9, 1.5); S.Strew(Toadstools, XY, Angle, Size); });
					}
					else S.FallenTree(Stump, Log, At - FVector2D(330., 0.).GetRotated(S.Place.Axis), S.Place.Axis, 1.35);
				}
				for (int32 I = 0; I < 2; ++I)
				{
					const double Out = S.In(700., 1900.), Angle = S.Turn(), Yaw = S.Turn();
					const FVector2D XY = S.Place.Heart + FVector2D(Out, 0.).GetRotated(Angle);
					if (bRed) S.FallenTree(Stump, Log, XY, Yaw, 1.);
					else S.Boulders(XY, S.In(1.3, 1.8), Yaw);
				}
				FGrowth Wood;
				Wood.Tree = bRed ? &Maple : &Pine;
				Wood.Bush = &Bush;
				Wood.Fern = &Fern;
				Wood.Pitch = bRed ? 440. : 395.;
				Wood.Small = bRed ? .95 : 1.15;
				Wood.Big = bRed ? 1.7 : 2.2;
				S.Grow(Wood);
			}
			break;

		case EPlace::Stone:
			if (Turn == 1 && S.FindSite(950., At, [&](const FSpot& P) { return -.4 * S.Shelter(FVector2D(P.P), 1600.); }))
			{
				// A circle of stones, one of them outside on the line of the road, where the sun came up
				const double Yaw = S.Turn();
				S.Open();
				S.Stand(Stone, At, {.Foot = 125., .Uneven = 90., .Bury = 30.}, Yaw, 1.9);
				const int32 Down = S.Num(1, 9);
				S.Ring(At, 800., 11, [&](const FVector2D& XY, double Angle, int32 I)
				{
					const double Size = S.In(1., 1.25), Lean = S.In(-5., 5.);
					if (I == 0) return;	// the way in
					if (I == Down || I == Down + 1) S.Stand(Stone, XY - (At - XY).GetSafeNormal() * 60., {.Foot = 80., .Uneven = 110., .Bury = -35., .Pitch = -86.}, Angle + 180., Size);
					else S.Stand(Stone, XY, {.Foot = 85., .Uneven = 80., .Bury = 30., .Roll = Lean}, Angle, Size);
				});
				S.Close();
				S.Stand(Stone, At + FVector2D(1500., 0.).GetRotated(S.Place.Axis), {.Foot = 95., .Uneven = 90., .Bury = 30.}, S.Place.Axis, 1.5);
				S.Wear(At, 900., .25);
				Hem(S, Pine, Bush, 3, .8, 1.2);
				break;
			}
			if (Turn == 2)
			{
				// A vein of hard rock breaks through the grass in one line, and pines hold on beside it
				const double Strike = S.Place.Tilt + S.In(75., 105.);
				const FVector2D X = FVector2D(1., 0.).GetRotated(Strike), Y = X.GetRotated(90.);
				double U = -2600., Last = 0.;
				S.Open();
				for (int32 I = -4; I <= 4; ++I)
				{
					const double Off = S.In(-60., 60.), Size = (3. - .3 * FMath::Abs(I)) * S.In(.9, 1.1), Yaw = Strike + S.In(-9., 9.);
					// Rock on rock, with two ways through
					U += 125. * (Last + Size) + (FMath::Abs(I) == 2 ? 420. : 0.);
					Last = Size;
					const FVector2D XY = S.Place.Heart + X * U + Y * (Off + 200. * FMath::Sin(I * .7));
					S.Rock(XY, Size, Yaw);
					for (const double Hand : {-1., 1.})
					{
						const double Out = 115. * Size * S.In(1.2, 1.7), Slip = S.In(-150., 150.), Turned = S.Turn();
						S.Crumb(XY + Y * Hand * Out + X * Slip, .24, Turned);
					}
					const double Tall = S.In(.9, 1.5), Turned = S.Turn();
					if (S.Chance(.55)) S.Stand(Pine, XY + Y * (150. * Size + 330.), {.Foot = 48. * Tall, .Steep = .74, .Uneven = 80.}, Turned, Tall);
				}
				S.Close();
				break;
			}
			// Rocks that fell from the walls and rolled out into the grass
			for (int32 I = 0; I < 3; ++I)
			{
				FVector2D Foot, Away;
				const double Length = S.In(1200., 1800.), Big = S.In(3.1, 4.2);
				const int32 Count = S.Num(10, 14);
				if (!S.FindWall(Length, Foot, Away)) break;
				S.Scree(Foot, Away, Length, Count, Big);
				const FVector2D Side(-Away.Y, Away.X);
				for (const double Hand : {-1., 1.})
				{
					const double Tall = S.In(1.1, 1.8), Yaw = S.Turn();
					S.Stand(Pine, Foot + Away * 160. + Side * Hand * S.In(900., 1200.), {.Foot = 48. * Tall, .Steep = .72, .Uneven = 90.}, Yaw, Tall);
				}
			}
			Hem(S, Pine, Bush, 2, .8, 1.3);
			break;

		case EPlace::Ruin:
			if (Turn == 0 && S.FindSite(1650., At))
			{
				constexpr int32 Bays = 4;
				const double Half = .5 * Bays * 600. * Abbey.WallSize;
				S.Nave(Abbey, At, S.Place.Axis, Bays);
				const FVector2D X = FVector2D(1., 0.).GetRotated(S.Place.Axis), Y = X.GetRotated(90.);
				S.Stand(D.Kind(TEXT("Monument"), TEXT("SM_EldenMonument")), At - X * (Half - 330.), {.Foot = 170., .Uneven = 80., .Bury = 15.}, S.Place.Axis, .7);
				// The churchyard, still in its rows
				const double Hand = S.Chance(.5) ? 1. : -1.;
				for (int32 Row = 0; Row < 2; ++Row)
				{
					for (int32 I = -2; I <= 2; ++I)
					{
						const double Size = S.In(.6, .75), Lean = S.In(-7., 7.), Dice = S.In(0., 1.);
						if (Dice < .85) S.Stand(Stone, At + X * I * 520. + Y * Hand * (1560. + Row * 480.), {.Foot = 55., .Gap = 150., .Bury = 12., .Roll = Lean}, S.Place.Axis, Size);
					}
				}
				// Trees came in where the roof fell first
				for (int32 I = 0; I < 3; ++I)
				{
					const double U = S.In(.1, .75) * Half, V = S.In(-800., 800.), Size = S.In(.6, 1.15), Yaw = S.Turn();
					if (FMath::Abs(V) > 180.) S.Stand(Maple, At + X * U + Y * V, {.Foot = 48. * Size, .Gap = 135.}, Yaw, Size);
				}
			}
			else if (Turn == 1 && S.FindSite(1350., At))
			{
				// A cloister round a tree that has outgrown it
				const double Yaw = S.Turn();
				S.Court(Abbey, At, S.Place.Axis);
				S.Stand(Maple, At, {.Foot = 85., .Uneven = 90., .Bury = 20.}, Yaw, 1.75);
			}
			else if (S.FindSite(1500., At))
			{
				S.Hamlet(Abbey, At, S.Place.Axis, 5, [&](const FVector2D& House, int32 I)
				{
					const double Yaw = S.Turn();
					if (I % 3 == 0) S.Stand(Maple, House, {.Foot = 40., .Gap = 0.}, Yaw, .85);
					else if (I % 3 == 1) S.Stand(Bush, House, {.Foot = 95., .Gap = 0., .Bury = 8.}, Yaw, 1.15);
				});
			}
			S.Glades.Emplace(At.X, At.Y, 1850.);
			Corners(S, Abbey);
			S.Grow({.Tree = &Maple, .Bush = &Bush, .Pitch = 500., .Fill = S.Land.bWild ? .38 : .5, .Young = .7, .Small = .8, .Big = 1.2, .Edge = 1500.});
			break;

		case EPlace::Hollow:
			if (S.FindSite(900., At, [&](const FSpot& P) { return 1.2 * S.Shelter(FVector2D(P.P), 1300.); }))
			{
				S.Glades.Emplace(At.X, At.Y, 620.);
				if (Turn == 1)
				{
					// What the rim lost lies in a ring, and somebody lit a lamp in the middle
					const double Yaw = S.Turn();
					S.Stand(Stone, At, {.Foot = 100.}, Yaw, 1.4);
					for (int32 I = 0; I < 4; ++I)
					{
						const FVector2D XY = At + FVector2D(230., 0.).GetRotated(Yaw + 45. + 90. * I);
						if (I % 2) S.Strew(Toadstools, XY, Yaw, 1.3);
						else S.Strew(Fern, XY, Yaw, 1.2);
					}
					S.Ring(At, 860., 7, [&](const FVector2D& XY, double Angle, int32) { const double Size = S.In(1.2, 2.); S.Boulders(XY, Size, Angle + 90.); });
				}
				else
				{
					const double Yaw = S.Turn();
					S.FallenTree(Stump, Log, At + FVector2D(350., 0.).GetRotated(Yaw + 180.), Yaw, 1.5);
					S.Ring(At, 480., 5, [&](const FVector2D& XY, double Angle, int32) { const double Size = S.In(1., 1.7); S.Strew(Toadstools, XY, Angle, Size); });
				}
			}
			S.Grow({.Tree = bRed ? &Maple : &Pine, .Bush = &Bush, .Pitch = 450., .Fill = .85, .Young = .7, .Small = 1.1, .Big = 1.9, .Edge = 900.});
			S.Patches(Fern, 200., .8, 1.7, [&](const FVector2D& XY) { return 1.4 * FMath::Clamp(1. - FVector2D::Distance(XY, At) / 2600., 0., 1.); });
			break;

		default:
			break;
		}
		Rubble(S, EPlace::Stone, [&](const FVector2D& XY, double Big, double Yaw) { S.Boulders(XY, Big, Yaw); });
	}

	// ---------------------------------------------------------------- 2 Frostbound Mire
	void DressMire(FDresser& D, int32 Place, FRandomStream& Rng)
	{
		FComposer S(D, Place, Rng);
		const TCHAR* const FrostStone = TEXT("/Game/Duck/Materials/Campaign/MI_FrostStone.MI_FrostStone");
		FKind& Pine = D.Kind(TEXT("Tree"), TEXT("SM_SnowPine"));
		FKind& Bush = D.Kind(TEXT("Bush"), TEXT("SM_SnowBush"));
		FKind& Log = D.Kind(TEXT("Log"), TEXT("SM_SnowLog"));
		FKind& Stump = D.Kind(TEXT("Stump"), TEXT("SM_TreeStump"));
		FKind& Cairn = D.Kind(TEXT("Cairn"), TEXT("SM_StoneCairn"));
		FKind& Shards = D.Kind(TEXT("Shards"), TEXT("SM_IceShards"));
		FKind& Spire = D.Kind(TEXT("Accent"), TEXT("SM_GlacierSpire"));
		FKind& Boat = D.Kind(TEXT("Boat"), TEXT("SM_FrozenBoat"));
		FKind& Tent = D.Kind(TEXT("Tent"), TEXT("SM_CampTent"));
		FKind& Fire = D.Kind(TEXT("Fire"), TEXT("SM_CampFire"), false);
		FKind& Lamp = D.Kind(TEXT("Lamp"), TEXT("SM_Votive"));
		FMasonry Watch;
		Watch.Wall = &D.Kind(TEXT("Wall"), TEXT("SM_FrostWall"));
		Watch.Column = &D.Kind(TEXT("Column"), TEXT("SM_RuinPillar"), true, nullptr, FrostStone, FrostStone);
		Watch.WallSize = 1.35;
		Watch.ColumnSize = 1.8;
		Watch.ColumnFoot = 112.;
		const int32 Turn = D.TurnOf(Place) % 3;
		FVector2D At;
		auto Shard = [&](const FVector2D& XY, double Size, double Yaw, double Lean, double Gap = 155.)
		{
			return S.Stand(Shards, XY, {.Foot = 115. * Size, .Gap = Gap, .Uneven = 90., .Bury = 20., .Pitch = -Lean}, Yaw, Size);
		};
		auto Pillar = [&](const FVector2D& XY, double Size, double Yaw, double Lean)
		{
			return S.Stand(Spire, XY, {.Foot = 165. * Size, .Steep = .78, .Uneven = 60. + 80. * Size, .Bury = 45. * Size, .Pitch = -Lean}, Yaw, Size);
		};
		// Below zero on a lake
		auto Lake = [&](const FVector2D& XY)
		{
			double Near = MAX_dbl;
			for (const FDuckRegion::FZone& Zone : S.Land.Zones) if (Zone.Kind == FDuckRegion::EZone::Flat) Near = FMath::Min(Near, Zone.Distance(XY));
			return Near;
		};
		// Nothing takes root on the ice
		auto Rooted = [&](const FVector2D& XY) { return FMath::Clamp((Lake(XY) - 150.) / 500., 0., 1.); };
		auto FromLake = [&](const FVector2D& XY)
		{
			const FVector2D Out(Lake(XY + FVector2D(200., 0.)) - Lake(XY - FVector2D(200., 0.)), Lake(XY + FVector2D(0., 200.)) - Lake(XY - FVector2D(0., 200.)));
			return FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X));
		};

		// Wherever a place touches a lake, the ice has pushed its edge up on the shore. All of it leans the way it was pushed.
		if (Lake(S.Place.At) < S.Place.Radius + 1500.)
		{
			int32 Boats = 0;
			const double Reach = S.Place.Radius * 1.8;
			for (double Y = -Reach; Y <= Reach; Y += 260.)
			{
				for (double X = -Reach; X <= Reach; X += 260.)
				{
					const double JX = S.In(-60., 60.), JY = S.In(-60., 60.), Size = S.In(.55, 1.25), Dice = S.In(0., 1.), Askew = S.In(-14., 14.);
					const FVector2D XY = S.Place.At + FVector2D(X + JX, Y + JY);
					const double Shore = Lake(XY);
					if (Shore < -40. || Shore > 620. || S.Land.PlaceAt(XY) != Place) continue;
					const double Out = FromLake(XY) + Askew;
					// In stretches, with open shore between them
					const double Push = FMath::PerlinNoise2D(XY / 1900. + FVector2D(D.Seed % 71 + .4, .6));
					if (Shore < 230.) { if (Push > .02 && Dice < .8) Shard(XY, Size * (.8 + Push), Out, 16.); }
					else if (Shore > 300. && Push < -.02 && Dice < .12 && Boats < 3 && S.Lay(Boat, XY, Out + (Dice < .06 ? 0. : 180.), 300., 105., 1., true, 25.)) ++Boats;
				}
			}
		}

		switch (S.Place.Kind)
		{
		case EPlace::Open:
			if (Lake(S.Place.At) < 0.)
			{
				// Two sheets of ice met here
				const double Yaw = S.Place.Axis + S.In(40., 80.);
				const FVector2D X = FVector2D(1., 0.).GetRotated(Yaw), Y = X.GetRotated(90.);
				const int32 Pass = S.Num(3, 5);
				double U = -2700., Last = 0.;
				S.Open();
				for (int32 I = -9; I <= 9; ++I)
				{
					const double Size = S.In(.7, 1.) * (1.5 - .1 * FMath::Abs(I)), Askew = S.In(-12., 12.), Off = S.In(-60., 60.);
					U += 112. * (Last + Size) + (I > -9 && (I + 9) % Pass == 0 ? 400. : 0.);	// ice on ice, and a way through now and then
					Last = Size;
					Shard(S.Place.Heart + X * U + Y * (Off + 300. * FMath::Sin(I * .45)), Size, Yaw + 90. + Askew, 20.);
				}
				S.Close();
				// The boat it closed on, and an old pine on the shore if there is any
				if (S.FindSite(420., At)) for (int32 I = 0; I < 6; ++I) if (S.Lay(Boat, At, Yaw + I * 30., 300., 135., 1., true, 25.)) break;
				Lone(S, Pine, Log, Bush, 2.4, Rooted);
			}
			else if (Turn == 0 && Camp(S, Tent, Fire, Log, Lamp, 2))
			{
				Lone(S, Pine, Log, Bush, 2.6, Rooted);	// the camp keeps to the road
				Hem(S, Pine, Bush, 2, .7, 1.);
			}
			else
			{
				// Cairns show the way over the snow when nothing else does
				const double Bend = S.In(-500., 500.);
				const FVector2D X = FVector2D(1., 0.).GetRotated(S.Place.Axis + 70.), Y = X.GetRotated(90.);
				for (int32 I = -4; I <= 4; ++I)
				{
					const double Size = I == 0 ? 1.9 : S.In(.75, 1.05), Yaw = S.Turn();
					const FVector2D XY = S.Place.Heart + X * I * 720. + Y * Bend * (1. - I * I / 8.);
					if (S.Stand(Cairn, XY, {.Foot = 75. * Size, .Uneven = 80.}, Yaw, Size) && I == 0) S.Stand(Lamp, XY - Y * 330., {.Foot = 65.}, S.Place.Axis, .9);
				}
				Lone(S, Pine, Log, Bush, 2.6, Rooted);
				Hem(S, Pine, Bush, 2, .7, 1.);
			}
			break;

		case EPlace::Wood:
			if (Turn == 1)
			{
				// Old giants, each with its young ones around it, and clear snow between the families
				// In a wide place further out as well
				for (int32 I = 0; I < 19; ++I)
				{
					const double Out = I == 0 ? 0. : S.Place.Radius * (I < 7 ? .85 : 1.7), Tall = S.In(2., 2.7), Yaw = S.Turn();
					const FVector2D XY = S.Place.Heart + FVector2D(Out, 0.).GetRotated(I * (I < 7 ? 60. : 30.) + S.In(-16., 16.));
					if (Rooted(XY) <= 0. || !S.Stand(Pine, XY, {.Foot = 50. * Tall, .Gap = 200., .Steep = .76, .Uneven = 110., .Bury = 25.}, Yaw, Tall)) continue;
					const int32 Young = S.Num(8, 12);
					for (int32 K = 0; K < Young; ++K)
					{
						const double Far = S.In(0., 1.), Angle = K * 137.5 + S.In(-20., 20.), Turned = S.Turn();
						const double Size = FMath::Lerp(1.05, .38, Far) * S.In(.85, 1.15);
						const FVector2D At2 = XY + FVector2D(520. + 620. * Far, 0.).GetRotated(Angle);
						if (Rooted(At2) > 0.) S.Stand(Pine, At2, {.Foot = 50. * Size, .Steep = .74, .Uneven = 75.}, Turned, Size);
					}
				}
				// Between cliffs there is no room for whole families: whatever they left free
				if (S.Land.bWild) S.Grow({.Tree = &Pine, .Bush = &Bush, .Pitch = 420., .Fill = .85, .Small = 1., .Big = 1.8, .BushSize = 1.42, .BushFoot = 75.}, Rooted);
			}
			else
			{
				if (Turn == 2) Camp(S, Tent, Fire, Log, Lamp, 3);
				else if (S.FindSite(560., At, [&](const FSpot& P) { return Rooted(FVector2D(P.P)) * 900.; }))
				{
					S.Glades.Emplace(At.X, At.Y, 450.);
					S.FallenTree(Stump, Log, At - FVector2D(330., 0.).GetRotated(S.Place.Axis), S.Place.Axis, 1.35);
				}
				S.Grow({.Tree = &Pine, .Bush = &Bush, .Pitch = S.Land.bWild ? 410. : 450., .Small = 1., .Big = 1.9, .BushSize = 1.42, .BushFoot = 75.}, Rooted);
			}
			break;

		case EPlace::Stone:
			if (Turn == 1 && S.FindSite(1100., At))
			{
				// The roof of an ice cave fell in: the slabs lean away from the hole, smaller the further out
				const double Yaw = S.Turn();
				S.Open();
				Pillar(At, 1.5, Yaw, 0.);
				S.Ring(At, 780., 7, [&](const FVector2D& XY, double Angle, int32 I) { const double Size = S.In(1.25, 1.55); if (I % 4) Shard(XY, Size, Angle, 24.); });
				S.Close();
				S.Ring(At, 1250., 12, [&](const FVector2D& XY, double Angle, int32 I) { const double Size = S.In(.6, .95); if (I % 3) Shard(XY, Size, Angle, 16.); });
				break;
			}
			if (Turn == 2)
			{
				// A tongue of the glacier: rows of ice that all lean downstream, high in the middle
				const double Yaw = S.Place.Axis + S.In(50., 85.);
				const FVector2D X = FVector2D(1., 0.).GetRotated(Yaw), Y = X.GetRotated(90.);
				for (int32 U = -3; U <= 3; ++U)
				{
					for (int32 V = -2; V <= 2; ++V)
					{
						const double JX = S.In(-110., 110.), JY = S.In(-80., 80.), Dice = S.In(0., 1.), Askew = S.In(-10., 10.);
						const double Size = (1.75 - .3 * FMath::Abs(V) - .13 * (U + 3)) * S.In(.85, 1.1);
						const FVector2D XY = S.Place.Heart + X * (U * 860. + JX + (V & 1 ? 430. : 0.)) + Y * (V * 620. + JY);
						if (Dice > .85) continue;
						if (FMath::Abs(V) == 2) Shard(XY, Size, Yaw + Askew, 14.);
						else Pillar(XY, Size, Yaw + Askew, 9.);
					}
				}
				break;
			}
			for (int32 I = 0; I < 3; ++I)
			{
				FVector2D Foot, Away;
				const double Length = S.In(1200., 1800.), Big = S.In(3.1, 4.2);
				const int32 Count = S.Num(10, 14);
				if (!S.FindWall(Length, Foot, Away)) break;
				S.Scree(Foot, Away, Length, Count, Big);
			}
			Hem(S, Pine, Bush, 2, .8, 1.3);
			break;

		case EPlace::Ruin:
			if (Turn == 0 && S.FindSite(1650., At))
			{
				constexpr int32 Bays = 4;
				const double Half = .5 * Bays * 600. * Watch.WallSize;
				S.Nave(Watch, At, S.Place.Axis, Bays);
				S.Stand(D.Kind(TEXT("Monument"), TEXT("SM_EldenMonument")), At - FVector2D(Half - 330., 0.).GetRotated(S.Place.Axis), {.Foot = 170., .Uneven = 80.}, S.Place.Axis, .7);
			}
			else if (Turn == 1 && S.FindSite(1350., At))
			{
				// The watch never left: tents and a cold fire inside its fort
				S.Court(Watch, At, S.Place.Axis);
				S.Stand(Fire, At, {.Foot = 80., .Uneven = 25., .Bury = 4.}, S.Place.Axis, .95);
				S.Stand(Tent, At + FVector2D(-20., 560.).GetRotated(S.Place.Axis + 45.) * .5, {.Foot = 150., .Gap = 0.}, S.Place.Axis - 45., 1.);
			}
			else if (S.FindSite(1500., At))
			{
				S.Hamlet(Watch, At, S.Place.Axis, 5, [&](const FVector2D& House, int32 I)
				{
					const double Yaw = S.Turn();
					if (I % 3 == 0) S.Stand(Pine, House, {.Foot = 45., .Gap = 0.}, Yaw, .8);
					else if (I % 3 == 1) S.Stand(Bush, House, {.Foot = 75., .Gap = 0., .Bury = 8.}, Yaw, 1.1);
				});
			}
			S.Glades.Emplace(At.X, At.Y, 1850.);
			Corners(S, Watch);
			// The places of an invented map are smaller, and a ruin among too many pines is just one more wood
			S.Grow({.Tree = &Pine, .Bush = &Bush, .Pitch = 520., .Fill = S.Land.bWild ? .42 : .7, .Young = .6, .Small = .8, .Big = 1.2, .Edge = 1500., .BushSize = 1.42, .BushFoot = 75.}, Rooted);
			break;

		case EPlace::Hollow:
			if (S.FindSite(900., At, [&](const FSpot& P) { return 1.2 * S.Shelter(FVector2D(P.P), 1300.); }))
			{
				S.Glades.Emplace(At.X, At.Y, 1000.);
				if (Turn == 1)
				{
					const double Yaw = S.Turn();
					S.FallenTree(Stump, Log, At + FVector2D(350., 0.).GetRotated(Yaw + 180.), Yaw, 1.4);
					S.Stand(Cairn, At + FVector2D(420., 0.).GetRotated(Yaw + 90.), {.Foot = 90.}, Yaw, 1.2);
				}
				else
				{
					// Cold air sinks: ice grew from the rim towards the middle
					S.Ring(At, 640., 8, [&](const FVector2D& XY, double Angle, int32 I) { const double Size = S.In(.8, 1.2); if (I % 3) Shard(XY, Size, Angle + 180., 18.); });
					S.Ring(At, 1080., 8, [&](const FVector2D& XY, double Angle, int32 I) { const double Size = S.In(.8, 1.4); if (I % 4) Pillar(XY, Size, Angle + 180., 10.); });
				}
			}
			Rubble(S, EPlace::Hollow, [&](const FVector2D& XY, double Big, double Yaw)
			{
				S.Open();
				if (Turn == 1)
				{
					S.Stand(Stump, XY, {.Foot = 60. * (.6 + .3 * Big), .Uneven = 70., .Bury = 10.}, Yaw, .6 + .3 * Big);
					S.Lay(Log, XY + FVector2D(330., 0.).GetRotated(Yaw), Yaw + 70., 250., 60., .9, true);
				}
				else
				{
					Shard(XY, .5 * Big, Yaw, 16.);
					Shard(XY + FVector2D(105. * Big, 0.).GetRotated(Yaw + 70.), .35 * Big, Yaw + 50., 20.);
				}
				S.Close();
			});
			S.Grow({.Tree = &Pine, .Bush = &Bush, .Pitch = 460., .Fill = (Turn == 1 ? .85 : .45) * (S.Land.bWild ? .8 : 1.), .Young = .65, .Small = 1.1, .Big = 2.1, .Edge = 900., .BushSize = 1.42, .BushFoot = 75.}, Rooted);
			break;

		default:
			break;
		}
		Rubble(S, EPlace::Stone, [&](const FVector2D& XY, double Big, double Yaw)
		{
			S.Open();
			Pillar(XY, .55 * Big, Yaw, 6.);
			// So close that nobody gets stuck between them
			Shard(XY + FVector2D(130. * Big, 0.).GetRotated(Yaw + 25.), .4 * Big, Yaw + 25., 16.);
			Shard(XY + FVector2D(125. * Big, 0.).GetRotated(Yaw - 25.), .3 * Big, Yaw - 25., 20.);
			S.Close();
		});
	}
}
