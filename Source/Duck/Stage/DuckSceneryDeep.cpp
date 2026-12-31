#include "Stage/DuckDresser.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

/*
 * What stands in the places of stages 3 to 5. A place gets one set piece with a middle, then a little of what belongs
 * around it. The dice choose the piece and its numbers, never whether it makes sense.
 */
namespace DuckDeep
{
	using namespace DuckDressing;
	using EPlace = FDuckRegion::EPlace;
	using EHillPart = FDuckRegion::EHillPart;

	/** Something to put down. Size is what it measures at scale 1, and a stand-in is pressed into that box. */
	struct FThing
	{
		const TCHAR* Tag;
		const TCHAR* Mesh;
		FVector Size;
		double Foot;		// what it covers, half across
		const TCHAR* Fallback = nullptr;
		const TCHAR* Mat0 = nullptr;	// of the stand-in
		const TCHAR* Mat1 = nullptr;
		bool bSolid = true;
		bool bPress = false;	// the mesh itself is pressed into the box too
		double Tall = 1.;		// steeper than it was made, so that nobody strolls over it
		double Least = 0.;		// smaller would be a step
		double Crown = 0.;		// half as wide as this at its head
	};

#define DUCK_MI(Name) TEXT("/Game/Duck/Materials/Campaign/" Name "." Name)
	// Stage 3
	const FThing Crystals{TEXT("Crystals"), TEXT("SM_MoonCrystals"), {240., 240., 260.}, 105., TEXT("SM_GlacierSpire"), DUCK_MI("MI_MalcorPlum"), DUCK_MI("MI_MoonTrim")};
	const FThing PaleTree{TEXT("PaleTree"), TEXT("SM_PaleTree"), {500., 500., 700.}, 45., TEXT("SM_StylizedTree"), DUCK_MI("MI_MoonTrim"), DUCK_MI("MI_MalcorPlum")};
	const FThing Lily{TEXT("Lily"), TEXT("SM_MoonLily"), {100., 100., 50.}, 50., TEXT("SM_VfxMushroomCluster"), DUCK_MI("MI_MoonGlow"), DUCK_MI("MI_MoonGlow"), false};
	const FThing MoonWall{TEXT("MoonWall"), TEXT("SM_MoonWall"), {600., 90., 320.}, 45., TEXT("SM_SanctumPier"), DUCK_MI("MI_MoonSlate"), DUCK_MI("MI_MoonTrim")};
	const FThing MoonStump{TEXT("MoonStump"), TEXT("SM_MoonColumnBroken"), {130., 130., 300.}, 70., TEXT("SM_MoonBridgePier")};
	const FThing MoonColumn{TEXT("MoonColumn"), TEXT("SM_MoonBridgePier"), {200., 200., 460.}, 90.};
	const FThing Obelisk{TEXT("Obelisk"), TEXT("SM_MoonObelisk"), {230., 230., 906.}, 115.};
	const FThing MoonRock{TEXT("MoonRock"), TEXT("SM_CragPeak"), {1146., 916., 1635.}, 480., nullptr, DUCK_MI("MI_MoonCliff"), DUCK_MI("MI_MoonGround")};
	// Stage 4
	const FThing Charred{TEXT("Charred"), TEXT("SM_CharredTree"), {400., 400., 600.}, 45., TEXT("SM_SanctumGnarledRoot"), nullptr, nullptr, true, false, 1., 0., 130.};
	const FThing Shards{TEXT("Shards"), TEXT("SM_ObsidianShards"), {240., 240., 240.}, 105., TEXT("SM_GlacierSpire"), DUCK_MI("MI_CalderaObsidian"), DUCK_MI("MI_CalderaObsidian")};
	const FThing Vine{TEXT("Vine"), TEXT("SM_EmberVine"), {140., 140., 40.}, 60., TEXT("SM_VfxMushroomCluster"), DUCK_MI("MI_CalderaLava"), DUCK_MI("MI_CalderaLava"), false};
	const FThing ForgeWall{TEXT("ForgeWall"), TEXT("SM_ForgeWall"), {600., 90., 300.}, 45., TEXT("SM_SanctumPier"), DUCK_MI("MI_CalderaBasalt"), DUCK_MI("MI_CalderaTrim")};
	const FThing Ribs{TEXT("Ribs"), TEXT("SM_BeastRibs"), {800., 420., 400.}, 210.};
	const FThing Anvil{TEXT("Anvil"), TEXT("SM_ForgeAnvil"), {180., 110., 130.}, 85., TEXT("SM_CraftingStation")};
	const FThing Channel{TEXT("Channel"), TEXT("SM_SanctumPier"), {400., 95., 32.}, 45., nullptr, DUCK_MI("MI_CalderaLava"), DUCK_MI("MI_CalderaBasalt"), true, true};
	const FThing Basalt{TEXT("Basalt"), TEXT("SM_BasaltCluster"), {334., 336., 873.}, 160.};
	const FThing Vent{TEXT("Smoker"), TEXT("SM_VolcanicVent"), {514., 514., 120.}, 250.};
	const FThing Brazier{TEXT("Brazier"), TEXT("SM_SanctumBrazierTower"), {298., 298., 480.}, 145.};
	const FThing AshRock{TEXT("AshRock"), TEXT("SM_CragPeak"), {1146., 916., 1635.}, 480., nullptr, DUCK_MI("MI_CalderaCliff"), DUCK_MI("MI_CalderaAsh")};
	// Stage 5
	const FThing Hedge{TEXT("Hedge"), TEXT("SM_SpireHedge"), {400., 120., 150.}, 60., TEXT("SM_SanctumPier"), DUCK_MI("MI_SpirePlum"), DUCK_MI("MI_SpirePlum")};
	const FThing Statue{TEXT("Statue"), TEXT("SM_SpireStatue"), {160., 160., 420.}, 85., TEXT("SM_BossPylon"), DUCK_MI("MI_SpireObsidian"), DUCK_MI("MI_SpireGoldTrim")};
	const FThing Rubble{TEXT("Rubble"), TEXT("SM_SpireRubble"), {300., 260., 130.}, 135., TEXT("SM_IslandRock"), DUCK_MI("MI_SpireWall"), DUCK_MI("MI_SpireWall"), true, false, 1.5, .9};
	const FThing SpireWall{TEXT("SpireWall"), TEXT("SM_SpireWallBroken"), {600., 90., 340.}, 45., TEXT("SM_SanctumPier"), DUCK_MI("MI_SpireWall"), DUCK_MI("MI_SpireWall")};
	const FThing Fountain{TEXT("Fountain"), TEXT("SM_SpireFountain"), {440., 460., 240.}, 235., TEXT("SM_DuckFountain"), DUCK_MI("MI_SpireObsidian"), DUCK_MI("MI_SpireGlow")};
	const FThing Crates{TEXT("Crates"), TEXT("SM_SpireCrates"), {220., 180., 170.}, 105., TEXT("SM_SanctumPier"), DUCK_MI("MI_SpirePlum"), DUCK_MI("MI_SpireGoldTrim")};
	const FThing Buttress{TEXT("Buttress"), TEXT("SM_SpireButtress"), {320., 320., 1201.}, 160.};
	const FThing SpirePillar{TEXT("SpirePillar"), TEXT("SM_SanctumColossusPillar"), {566., 566., 1884.}, 270.};
#undef DUCK_MI

	FVector2D Aim(double Degrees) { return FVector2D(1., 0.).GetRotated(Degrees); }

	/** Exactly along the lattice: a quarter turn for each step */
	FVector2D AimQuarter(int32 Quarter) { return Quarter & 1 ? FVector2D(0., Quarter & 2 ? -1. : 1.) : FVector2D(Quarter & 2 ? -1. : 1., 0.); }

	/** The work on one place */
	struct FWork
	{
		FDresser& D;
		const FDuckRegion& Land;
		const int32 Index;
		const FDuckRegion::FPlace& Here;
		FRandomStream& Rng;
		struct FFoot { FVector2D At; double R; int32 Item; };
		TArray<FFoot> Mine;		// what the things of the group being laid stand on
		TArray<FFoot> Next;		// and the one that wants to join them
		int32 Items = 0;

		FWork(FDresser& InD, int32 InPlace, FRandomStream& InRng) : D(InD), Land(InD.Land), Index(InPlace), Here(InD.Land.Places[InPlace]), Rng(InRng) {}

		double Pick(double A, double B) { return FMath::Lerp(A, B, double(Rng.FRand())); }
		int32 Roll(int32 A, int32 B) { return Rng.RandRange(A, B); }
		double Spin() { return Pick(0., 360.); }
		bool Chance(double Share) { return Rng.FRand() < Share; }

		/** Two things of a group touch, or the largest walker passes between them */
		static constexpr double Pad = 130., Pass = 235.;
		void Reach(const FVector2D& XY, double R) { Next.Add({XY, R, Items}); }
		/** Whether Next may join. What fell lies on nothing but the last thing, its own foot. */
		bool HasRoom(bool bFallen = false) const
		{
			for (const FFoot& N : Next) if (!D.Room.IsFree(N.At, N.R + Pad + 40.)) return false;
			for (int32 I = 0; I < Mine.Num();)
			{
				const int32 Item = Mine[I].Item;
				double Gap = MAX_dbl;
				for (; I < Mine.Num() && Mine[I].Item == Item; ++I) for (const FFoot& N : Next) Gap = FMath::Min(Gap, FVector2D::Distance(N.At, Mine[I].At) - Mine[I].R - N.R);
				if (Gap < Pass && (Gap > 20. || (bFallen && Item != Items - 1))) return false;
			}
			return true;
		}
		void Join() { Mine.Append(Next); ++Items; }
		bool MayStand(const FSpot& S, double Foot) const
		{
			const FVector2D XY(S.P);
			return S.Margin > 45. + .35 * Foot && S.N.Z > .82 && D.MayStand(S, Foot) && Land.PlaceAt(XY) == Index
				&& Land.HillPart(XY) == EHillPart::None && D.IsFirm(S.P, Foot, 45. + .5 * Foot);
		}
		/** The group is done. The next one keeps away from it. */
		void Done()
		{
			for (const FFoot& T : Mine) D.Room.Take(T.At, T.R + Pad);
			Mine.Reset();
		}

		void Add(const FThing& T, const FVector& P, const FRotator& R, const FVector& Scale)
		{
			FKind& Kind = D.Kind(T.Tag, T.Mesh, T.bSolid, T.Fallback);
			if (!Kind.Mesh) return;
			FVector Fit(1.);
			const UStaticMesh* Mesh = Kind.Mesh->GetStaticMesh();
			const bool bStandIn = Mesh->GetName() != T.Mesh;
			if (bStandIn || T.bPress) Fit = T.Size / Mesh->GetBoundingBox().GetSize().ComponentMax(FVector(1.));
			if (Kind.At.IsEmpty() && D.bVisual && T.Mat0 && (bStandIn || !T.Fallback))
			{
				for (int32 I = 0; I < Kind.Mesh->GetNumMaterials(); ++I)
				{
					if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, I ? T.Mat1 : T.Mat0)) Kind.Mesh->SetMaterial(I, Mat);
				}
			}
			FVector Size = Scale * Fit * FVector(1., 1., T.Tall);
			// What nobody bumps into stays below the knee
			if (!T.bSolid) Size.Z = FMath::Min(Size.Z, 46. / FMath::Max(1., Mesh->GetBoundingBox().Max.Z));
			Kind.Add(P, R, Size);
		}

		/** Puts one thing down if it may stand there. Lean tips it over towards Yaw. */
		bool Put(const FThing& T, const FVector2D& XY, double Yaw, double Scale = 1., double Lean = 0., double Tall = 1.)
		{
			Scale = FMath::Max(Scale, T.Least);
			const double Foot = T.Foot * Scale;
			const FSpot S = D.Probe(XY);
			if (!MayStand(S, FMath::Max(Foot, 40.))) return false;
			if (T.bSolid)
			{
				Next.Reset();
				Reach(XY, Foot);
				if (!HasRoom()) return false;
				Join();
			}
			Add(T, S.P + FDresser::Sink(S.N, Foot) - FVector(0., 0., 5. + 6. * Scale), FRotator(-Lean, Yaw, 0.), FVector(Scale, Scale, Scale * Tall));
			return true;
		}

		/** A long thing along Yaw, with its middle at XY: walls upright, everything else along the ground */
		bool PutLong(const FThing& T, const FVector2D& XY, double Yaw, double Scale = 1., bool bUpright = true)
		{
			const FVector2D Along = Aim(Yaw);
			const double Half = .5 * T.Size.X * Scale, Foot = T.Foot * Scale;
			const int32 Steps = FMath::CeilToInt32(Half / 100.);
			double Low = MAX_dbl, High = -MAX_dbl, Ends[2] = {0., 0.};
			Next.Reset();
			for (int32 I = -Steps; I <= Steps; ++I)
			{
				const FVector2D At = XY + Along * ((Half - 20.) * I / Steps);
				const FSpot S = D.Probe(At);
				if (!MayStand(S, FMath::Max(Foot, 40.))) return false;
				Reach(At, Foot);
				Low = FMath::Min(Low, S.P.Z);
				High = FMath::Max(High, S.P.Z);
				if (FMath::Abs(I) == Steps) Ends[I > 0] = S.P.Z;
			}
			if (!HasRoom() || High - Low > (bUpright ? .36 : .55) * Half) return false;
			Join();
			const double Pitch = bUpright ? 0. : FMath::RadiansToDegrees(FMath::Atan2(Ends[1] - Ends[0], 2. * Half));
			Add(T, FVector(XY, (bUpright ? Low : .5 * (Ends[0] + Ends[1])) - 10.), FRotator(Pitch, Yaw, 0.), FVector(Scale));
			return true;
		}

		/** An upright thing that fell: its foot still at XY, its head towards Yaw */
		bool PutFallen(const FThing& T, const FVector2D& XY, double Yaw, double Scale = 1.)
		{
			const double Long = T.Size.Z * Scale, Thick = .5 * T.Size.GetAbsMin() * Scale;
			const FVector2D Along = Aim(Yaw), Middle = XY + Along * (.5 * Long);
			const FSpot A = D.Probe(XY + Along * 60.), M = D.Probe(Middle), B = D.Probe(XY + Along * (Long - 60.));
			for (const FSpot* S : {&A, &M, &B}) if (!MayStand(*S, FMath::Max(50., (S == &A ? 0. : T.Crown) * Scale))) return false;
			if (FMath::Abs(.5 * (A.P.Z + B.P.Z) - M.P.Z) > .7 * Thick) return false;
			Next.Reset();
			for (double S = 60.; S < Long; S += 110.) Reach(XY + Along * S, FMath::Max(FMath::Min(T.Foot * Scale, 1.2 * Thick), T.Crown * Scale * S / Long));
			if (!HasRoom(true)) return false;
			Join();
			const FVector Axis = (B.P - A.P).GetSafeNormal();
			Add(T, FVector(XY, A.P.Z + FMath::Min(.72 * Thick, .8 * T.Foot * Scale + 10.)), FRotationMatrix::MakeFromZX(Axis, FVector::UpVector).Rotator(), FVector(Scale));
			return true;
		}

		/** A splinter of crag, about 2.7 m wide at size 1 */
		bool PutRock(const FThing& T, const FVector2D& XY, double Size)
		{
			Size = FMath::Max(Size, .5);	// anything smaller is a step and not a rock
			const double Yaw = Spin(), Lean = Pick(-9., 9.), Roll = Pick(-7., 7.), Tall = Pick(1., 1.4), Foot = 112. * Size;
			const FSpot S = D.Probe(XY);
			Next.Reset();
			Reach(XY, Foot);
			if (!MayStand(S, FMath::Max(Foot, 40.)) || !HasRoom()) return false;
			Join();
			Add(T, S.P + FDresser::Sink(S.N, .7 * Foot) - FVector(0., 0., 38. * Size), FRotator(Lean, Yaw, Roll), FVector(.24, .24, .16 * Tall) * Size);
			return true;
		}

		/** What came down from a wall at Foot and rolled away towards Out: the big one stayed, the small ones went far */
		void Scree(const FThing& Rock, const FVector2D& Foot, double Out, double Size)
		{
			if (!PutRock(Rock, Foot, Size)) return;
			// One closed heap, and a stone on each side that rolled on
			for (int32 Hand = -1; Hand <= 1; Hand += 2)
			{
				const double Turn = Out + Hand * Pick(30., 40.), Half = Size * Pick(.5, .68);
				const double Side = Out + Hand * Pick(10., 50.), Small = Size * Pick(.25, .36), Far = Pick(270., 420.);
				const FVector2D At = Foot + Aim(Turn) * (70. * (Size + FMath::Max(Half, .5)));
				if (PutRock(Rock, At, Half)) PutRock(Rock, At + Aim(Side) * (112. * (Half + FMath::Max(Small, .5)) + Far), Small);
			}
			Done();
		}

		/** Something grows on the ground around At: dense in the middle */
		void Sprinkle(const FThing& T, const FVector2D& At, double Radius, int32 Num, double Small, double Big)
		{
			for (int32 I = 0; I < Num; ++I)
			{
				// Even turns, so that nothing piles up
				const double Share = (I + .5) / Num, Turn = I * 137.5 + Pick(-20., 20.), Yaw = Spin();
				const double Size = FMath::Lerp(Big, Small, Share);
				Put(T, At + Aim(Turn) * (Radius * FMath::Pow(Share, .62)), Yaw, Size);
			}
		}
	};

	// ================================================================ 3 Moonlit Cliffs
	/** A stretch of an island between two roads */
	struct FArc { double Mid = 0., Half = 0., Rim = 0.; };

	struct FIsland : FWork
	{
		const FVector2D C;
		double Rims[72];
		TArray<FArc, TInlineAllocator<8>> Arcs;		// widest first

		FIsland(FDresser& InD, int32 InPlace, FRandomStream& InRng) : FWork(InD, InPlace, InRng), C(Here.At)
		{
			bool Free[72];
			int32 Start = INDEX_NONE;
			for (int32 A = 0; A < 72; ++A)
			{
				double R = 1300.;
				for (; R < 4300.; R += 100.)
				{
					const FSpot S = D.Probe(At(R, A * 5.));
					if (!S.bLand || S.Margin < 90. || S.N.Z < .8) break;
				}
				Rims[A] = R - 100.;
				Free[A] = Rims[A] > 1650. && Land.Sample(Land.Road, At(1750., A * 5.)) > 640.;
				if (!Free[A]) Start = A;
			}
			if (Start == INDEX_NONE) Start = 0;
			for (int32 I = 1; I <= 72;)
			{
				int32 Num = 0;
				double Rim = 0.;
				while (I + Num <= 72 && Free[(Start + I + Num) % 72]) Rim += Rims[(Start + I + Num++) % 72];
				if (Num >= 5) Arcs.Add({FRotator::ClampAxis((Start + I + .5 * (Num - 1)) * 5.), .5 * Num * 5., Rim / Num});
				I += Num + 1;
			}
			Arcs.StableSort([](const FArc& A, const FArc& B) { return A.Half > B.Half; });
		}

		FVector2D At(double R, double Angle) const { return C + Aim(Angle) * R; }
		double Rim(double Angle) const { return Rims[FMath::RoundToInt32(FRotator::ClampAxis(Angle) / 5.) % 72]; }

		/** Who arrives by a road passes between two of a kind */
		void Gateways(const FThing& T, double Scale, double Broken, const FThing* Stump = nullptr)
		{
			for (int32 L = 0; L < Land.Links.Num(); ++L)
			{
				const FIntPoint Link = Land.Links[L];
				if (Link.X != Index && Link.Y != Index) continue;
				FVector2D Dir;
				const double Length = FVector::Dist2D(Land.Hubs[Link.X], Land.Hubs[Link.Y]), Out = 1720.;
				const FVector2D Mid = Land.AlongLink(L, Link.X == Index ? Out : Length - Out, Dir);
				const FVector2D Side(-Dir.Y, Dir.X);
				for (const double Hand : {-1., 1.})
				{
					const FVector2D P = Mid + Side * Hand * (640. + FMath::Max(T.Foot, .3 * T.Size.X) * Scale);
					const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
					const double Size = Scale * Pick(.92, 1.08);
					if (Stump && Chance(Broken))
					{
						const double Fall = Yaw + (Hand > 0. ? 90. : -90.) + Pick(-30., 30.);
						if (Put(*Stump, P, Yaw, Scale)) PutFallen(*Stump, P + Aim(Fall) * 100. * Scale, Fall, Scale * .9);
					}
					else Put(T, P, Yaw, Size);
				}
				Done();
			}
		}

		/** Blocks that are about to break off, right at the drop */
		void Edge(int32 Num)
		{
			const double First = Spin();
			for (int32 I = 0, Tries = 0; I < Num && Tries < 3 * Num; ++Tries)
			{
				const double Angle = First + Tries * 97. + Pick(-15., 15.), Size = Pick(1., 1.7);
				const FVector2D P = At(Rim(Angle) - 110. * Size, Angle);
				if (Land.Sample(Land.Road, P) < 800. || !D.Room.IsFree(P, 112. * Size + 400.)) continue;
				Scree(MoonRock, P, Angle + 180., Size);
				++I;
			}
		}

		/** An island of an invented map is no circle. Single trees where the rows of a grove did not get to. */
		void Fill()
		{
			constexpr double Gap = 620.;
			const int32 Span = Land.bWild ? FMath::CeilToInt32(FMath::Min(2.2 * Here.Radius, 8000.) / Gap) : -1;
			for (int32 Y = -Span; Y <= Span; ++Y)
			{
				for (int32 X = -Span; X <= Span; ++X)
				{
					const double JX = Pick(-.35, .35), JY = Pick(-.35, .35), Dice = Pick(0., 1.), Size = Pick(.6, 1.05), Yaw = Spin();
					const FVector2D P = Here.At + FVector2D(X + JX, Y + JY) * Gap;
					double Inside = 0.;
					if (Dice > .75 || Land.PlaceAt(P, &Inside) != Index || Inside < 80. || Land.Sample(Land.Road, P) < 880. || !D.Room.IsFree(P, 340.)) continue;
					Put(PaleTree, P, Yaw, Size, 4.);
					Done();
				}
			}
		}

		/** Pale trees between two roads: tall inside, young ones outside, all bent away from the wind that comes up the drop */
		void Grove(const FArc& Arc, double Spacing, bool bOld)
		{
			// The oldest of them stands in the middle, twice as tall
			if (bOld) PutOut(PaleTree, Arc.Rim - 350., Arc.Mid, Arc.Mid + 180., 2.4, 5.);
			const double Deep = Arc.Rim - 1350.;
			int32 Row = 0;
			for (double R = 1400.; R < Arc.Rim - 60.; R += Spacing * .87, ++Row)
			{
				const double Step = FMath::RadiansToDegrees(Spacing / R);
				for (double A = Arc.Mid - Arc.Half + (Row % 2 ? .5 : 0.) * Step; A < Arc.Mid + Arc.Half; A += Step)
				{
					const double JA = Pick(-.12, .12), JR = Pick(-.12, .12), Dice = Pick(0., 1.), Size = Pick(.85, 1.15), Yaw = Pick(-25., 25.);
					const double Side = FMath::Abs(A - Arc.Mid) / Arc.Half, Out = FMath::Abs(R - 1350. - .5 * Deep) / (.5 * Deep);
					const double Core = 1. - FMath::Max(Side * Side, .8 * Out * Out);
					if (Dice > .35 + 1.3 * Core) continue;
					const double Angle = A + JA * Step, Near = R + JR * Spacing, Drop = FMath::Clamp(1. - (Rim(Angle) - Near) / 900., 0., 1.);
					const FVector2D P = At(Near, Angle);
					if (Land.Sample(Land.Road, P) < 880.) continue;	// nothing hangs into the face of who walks by
					if (Put(PaleTree, P, Angle + 180. + Yaw, FMath::Lerp(.5, 1.3, Core) * Size, 4. + 13. * Drop) && Dice < .4 * Core) Sprinkle(Lily, P, 190., 4, .6, 1.2);
				}
			}
			Done();
		}

		// ---- Open: the moon's own ground
		/** A stone circle. The stones grow towards the tallest, which stands with its back to the drop. One of them has fallen. */
		void StoneCircle()
		{
			const double Back = Arcs.Num() ? Arcs[0].Mid : Spin();
			const int32 Num = Roll(9, 12), Down = Roll(2, Num / 2 - 1);
			const double R = FMath::Clamp(Arcs.Num() ? Arcs[0].Rim - 650. : 1700., 1550., 2050.);
			for (int32 I = 0; I < Num; ++I)
			{
				const double Turn = I * 360. / Num, Far = FMath::Abs(FRotator::NormalizeAxis(Turn)) / 180.;
				const double Size = I ? FMath::Lerp(.7, .4, Far) : 2., Lean = Pick(-3., 3.);
				const FVector2D P = At(R, Back + Turn);
				if (I == Down)
				{
					PutFallen(Obelisk, P, Back + Turn + 70., Size);
					Sprinkle(Lily, P, 260., 5, .6, 1.);
				}
				else if (Put(Obelisk, P, Back + Turn, Size, Lean)) for (const double Hand : {-1., 1.}) Put(Lily, P + Aim(Back + Turn + 180. + 50. * Hand) * (120. + 130. * Size), Turn, .8 + .5 * Size);
			}
			Done();
		}
		/** A crescent of lilies around one stone */
		void LilyMoon()
		{
			if (Arcs.IsEmpty()) return;
			const FArc& Arc = Arcs[0];
			const double R = .5 * (1400. + Arc.Rim), Half = FMath::Min(Arc.Half - 6., 75.);
			Put(Obelisk, At(R + 100., Arc.Mid), Arc.Mid, 2.1);
			Done();
			const double Step = FMath::RadiansToDegrees(150. / R);
			for (double A = -Half; A <= Half; A += Step)
			{
				const double Wide = FMath::Cos(A / Half * UE_HALF_PI), Thick = 520. * Wide;
				for (double Off = -Thick; Off <= Thick; Off += 160.)
				{
					const double JA = Pick(-.35, .35), JR = Pick(-55., 55.), Yaw = Spin(), Size = Pick(.7, 1.15);
					Put(Lily, At(R + 60. + .45 * Thick + Off + JR, Arc.Mid + A + JA * Step), Yaw, Size * (.7 + .6 * Wide));
				}
			}
			// Two low stones where the crescent ends
			for (const double Hand : {-1., 1.}) Put(Obelisk, At(R, Arc.Mid + Hand * (Half - 2.)), Arc.Mid, .4);
			Done();
		}

		// ---- Stone: crystals
		/** As far out as the ground carries it */
		bool PutOut(const FThing& T, double R, double Angle, double Yaw, double Scale, double Lean = 0., double Tall = 1.)
		{
			for (double In = 0.; In < 900. && R - In > 1300.; In += 90.) if (Land.Sample(Land.Road, At(R - In, Angle)) > 760. + T.Foot * Scale && Put(T, At(R - In, Angle), Yaw, Scale, Lean, Tall)) return true;
			return false;
		}
		/** Grown outwards from one great cluster, both ways along the rim */
		void CrystalMoon()
		{
			if (Arcs.IsEmpty()) return;
			const FArc& Arc = Arcs[0];
			const double Great = Pick(3., 3.8), R = Arc.Rim - 400.;
			PutOut(Crystals, R, Arc.Mid, Spin(), Great, 0., 1.25);
			for (const double Hand : {-1., 1.})
			{
				double Last = Great, Walk = Arc.Mid;
				for (int32 I = 0; I < 9; ++I)
				{
					const double Size = FMath::Max(.5, Last * Pick(.7, .84)), Yaw = Pick(-15., 15.);
					// The first one leans on it, from there on there is room to walk through
					Walk += Hand * FMath::RadiansToDegrees((105. * (Last + Size) + (I ? 275. : -30.)) / R);
					const double In = 40. * I;
					if (FMath::Abs(Walk - Arc.Mid) > Arc.Half) break;
					PutOut(Crystals, FMath::Min(R, Rim(Walk) - 200.) - In, Walk, Walk + Hand * 90. + Yaw, Size, 6. + 2. * I);
					Last = Size;
				}
			}
			// Across the road the same thing began and stayed small
			for (int32 K = 1; K < FMath::Min(Arcs.Num(), 3); ++K)
			{
				const double Size = Great * Pick(.42, .55), A = Arcs[K].Mid + Pick(-8., 8.), Out = Arcs[K].Rim - 250.;
				if (!PutOut(Crystals, Out, A, Spin(), Size, 5.)) continue;
				for (const double Hand : {-1., 1.}) PutOut(Crystals, Out - 60., A + Hand * FMath::RadiansToDegrees(150. * Size / Out), A + Hand * 80., .55 * Size, 13.);
			}
			// Splinters in front of it, small and few
			for (int32 I = 0; I < 5; ++I)
			{
				const double Turn = Arc.Mid + 180. + (I - 2) * 34. + Pick(-8., 8.), Size = Pick(.35, .6), Out = 105. * Great + Pick(330., 620.);
				Put(Crystals, At(R, Arc.Mid) + Aim(Turn) * Out, Turn, Size, 14.);
			}
			Done();
		}
		/** A crack runs over the whole island, and what is below grows out of it */
		void CrystalVein()
		{
			const double Start = Arcs.Num() ? Arcs[0].Mid : Spin(), Along = Start + Pick(-12., 12.), Bend = Pick(-300., 300.);
			const FVector2D Dir = Aim(Along), Side(-Dir.Y, Dir.X);
			for (const double Hand : {1., -1.})
			{
				const double Peak = Pick(1700., 2100.), Great = Hand > 0. ? Pick(2.6, 3.4) : Pick(1.6, 2.1);
				double S = 1420., Off = 0., Last = 0.;
				for (int32 I = 0; I < 14 && S < 3700.; ++I)
				{
					const double Size = FMath::Max(.5, Great * FMath::Exp(-FMath::Square((S - Peak) / 760.)) * Pick(.85, 1.15)), Yaw = Spin();
					// Two and two, with a way through between the pairs
					if (I) S += 105. * (Last + Size) + (I & 1 ? -25. : 290.);
					Last = Size;
					Off = FMath::Clamp(Off + Pick(-60., 60.), -130., 130.);
					const double Lean = Pick(4., 12.);
					// Around a bump, if there is one
					for (const double Try : {0., 180., -180., 360., -360.}) if (Put(Crystals, C + Dir * Hand * S + Side * (Off + Try + Bend * FMath::Square(S / 3000.)), Yaw, Size, Lean)) break;
				}
				Done();
			}
		}

		// ---- Ruin: the temples of the moon
		/** Columns in two rows along the road, a wall behind them towards the drop, and the stone they prayed to in the middle */
		void Temple()
		{
			if (Arcs.IsEmpty()) return;
			const FArc& Arc = Arcs[0];
			// Square to the road, whichever side faces the middle of the island
			const double Face = Here.Axis + 90. * FMath::RoundToDouble(FRotator::NormalizeAxis(Arc.Mid - Here.Axis) / 90.);
			const FVector2D Out = Aim(Face), Side(-Out.Y, Out.X);
			const double Depth = FMath::Clamp(Arc.Rim - 1500., 700., 1250.), Front = Arc.Rim - Depth - 60.;
			const FVector2D O = C + Aim(Arc.Mid) * (Front + .5 * Depth);
			const double Fall = Face + (Chance(.5) ? 25. : 155.);		// one quake, one direction
			const int32 Half = 2;
			constexpr double Big = 1.35;
			for (int32 I = -Half; I <= Half; ++I) PutLong(MoonWall, O + Out * (.5 * Depth) + Side * (600. * Big * I), Face + 90., Big);
			for (const double End : {-1., 1.})
			{
				if (Chance(.75)) PutLong(MoonWall, O + Side * End * (600. * Half + 345.) * Big + Out * (.5 * Depth - 300. * Big), Face, Big);
			}
			for (int32 Row = 0; Row < 2; ++Row)
			{
				for (int32 I = -3; I <= 3; ++I)
				{
					const FVector2D P = O + Out * (Row ? .5 * Depth - 560. : -.5 * Depth) + Side * (560. * I);
					const double Dice = Pick(0., 1.);
					if (!I) continue;	// the way in
					if (Dice < .5) Put(MoonColumn, P, Face, 1.25, 0., 1.15);
					else if (Put(MoonStump, P, Face + 90. * I, 1.6) && Dice > .72 && !Row) PutFallen(MoonColumn, P + Aim(Fall) * 150., Fall, 1.15);
				}
			}
			Put(Obelisk, O + Out * (.5 * Depth - 160.), Face, 1.6);
			Done();
			for (const double Hand : {-1., 1.}) Sprinkle(Lily, O + Side * Hand * 260., 130., 5, .7, 1.1);
		}
		/** Seats of a theatre: a curved wall at the back, columns before it, open towards the middle */
		void Theatre()
		{
			if (Arcs.IsEmpty()) return;
			const FArc& Arc = Arcs[0];
			const double R = Arc.Rim - 200., Step = FMath::RadiansToDegrees(765. / R);
			const int32 Half = FMath::FloorToInt32((Arc.Half - 8.) / Step), Breach = Roll(-Half, Half);
			for (int32 I = -Half; I <= Half; ++I)
			{
				const double A = Arc.Mid + I * Step;
				if (I && I == Breach) { Scree(MoonRock, At(R - 60., A), A + 180., 1.); continue; }
				PutLong(MoonWall, At(R, A), A + 90., 1.3);
			}
			Done();
			const double Inner = FMath::Max(1500., R - 620.), Pace = FMath::RadiansToDegrees(590. / Inner);
			const int32 Num = FMath::FloorToInt32((Arc.Half - 6.) / Pace);
			for (int32 I = -Num; I <= Num; ++I)
			{
				const double A = Arc.Mid + I * Pace, Dice = Pick(0., 1.);
				if (!I) { Put(Obelisk, At(R - 230., A), A, 1.7); continue; }
				if (Dice < .62) Put(MoonColumn, At(Inner, A), A, 1.25, 0., 1.15);
				else if (Put(MoonStump, At(Inner, A), A, 1.6) && Dice > .8) PutFallen(MoonColumn, At(Inner, A) + Aim(A + 80.) * 130., A + 80., .8);
			}
			Done();
		}
		/** Columns on both sides of the road, all over the island */
		void Procession()
		{
			for (int32 L = 0; L < Land.Links.Num(); ++L)
			{
				const FIntPoint Link = Land.Links[L];
				if (Link.X != Index && Link.Y != Index) continue;
				const double Length = FVector::Dist2D(Land.Hubs[Link.X], Land.Hubs[Link.Y]);
				for (int32 I = 0; I < 4; ++I)
				{
					FVector2D Dir;
					const double Out = 1450. + 480. * I;
					const FVector2D Mid = Land.AlongLink(L, Link.X == Index ? Out : Length - Out, Dir);
					const FVector2D Side(-Dir.Y, Dir.X);
					for (const double Hand : {-1., 1.})
					{
						const FVector2D P = Mid + Side * Hand * 800.;
						const double Dice = Pick(0., 1.), Yaw = FMath::RadiansToDegrees(FMath::Atan2(Side.Y * Hand, Side.X * Hand));
						if (Dice < .6) Put(MoonColumn, P, Yaw, 1.2, 0., 1.25);
						else if (Put(MoonStump, P, Yaw, 1.55) && Dice > .75) PutFallen(MoonColumn, P + Aim(Yaw) * 150., Yaw + (Dice - .87) * 200., 1.1);
					}
				}
			}
			Done();
			if (Arcs.Num()) { Put(Obelisk, At(Arcs[0].Rim - 350., Arcs[0].Mid), Arcs[0].Mid, 2.1); Done(); }
		}
	};

	// ================================================================ 4 Ashen Caldera
	struct FCrater : FWork
	{
		static constexpr int32 Wide = 27;
		static constexpr double Step = 300.;
		bool Free[Wide * Wide];
		TArray<FVector2D, TInlineAllocator<8>> Used;

		FCrater(FDresser& InD, int32 InPlace, FRandomStream& InRng) : FWork(InD, InPlace, InRng)
		{
			for (int32 I = 0; I < Wide * Wide; ++I)
			{
				const FVector2D XY = Cell(I);
				Free[I] = Land.PlaceAt(XY) == Index && MayStand(D.Probe(XY), 90.) && D.Room.IsFree(XY, 150.);
			}
		}
		FVector2D Cell(int32 I) const { return Here.At + FVector2D(I % Wide - Wide / 2, I / Wide - Wide / 2) * Step; }

		/** The best ground for something this wide, close to the middle and away from what is there already. Returns how much of it is free. */
		double FindSite(double Radius, FVector2D& Out)
		{
			const int32 R = FMath::CeilToInt32(Radius / Step);
			double Best = -1., Share = 0.;
			for (int32 I = 0; I < Wide * Wide; ++I)
			{
				if (!Free[I]) continue;
				const FVector2D XY = Cell(I);
				double Score = 0.;
				for (const FVector2D& U : Used) if (FVector2D::Distance(U, XY) < Radius + 1500.) Score = -9.;
				if (Score < 0.) continue;
				int32 Num = 0, Good = 0;
				for (int32 Y = -R; Y <= R; ++Y)
				{
					for (int32 X = -R; X <= R; ++X)
					{
						if (X * X + Y * Y > R * R) continue;
						++Num;
						const int32 CX = I % Wide + X, CY = I / Wide + Y;
						Good += CX >= 0 && CY >= 0 && CX < Wide && CY < Wide && Free[CY * Wide + CX];
					}
				}
				Score = double(Good) / Num - .00004 * FVector2D::Distance(XY, Here.At);
				if (Score > Best) { Best = Score; Share = double(Good) / Num; Out = XY; }
			}
			if (Best >= 0.) Used.Add(Out);
			return Best < 0. ? 0. : Share;
		}

		/** Rubble below the walls and hills that border on this place */
		void Feet(int32 Num)
		{
			int32 Left = Num;
			const int32 First = Roll(0, Wide * Wide - 1);
			for (int32 N = 0; N < Wide * Wide && Left > 0; ++N)
			{
				const FVector2D XY = Cell((First + N * 211) % (Wide * Wide));
				const FSpot S = D.Probe(XY);
				if (!S.bLand || S.Margin < 60. || Land.PlaceAt(XY) != Index || Land.HillPart(XY) != EHillPart::None) continue;
				FVector2D Up = FVector2D::ZeroVector;
				for (int32 A = 0; A < 8; ++A)
				{
					const FVector2D Dir = Aim(A * 45.);
					float Z = -1.e4f;
					FVector N2;
					if (Land.SampleGround(XY + Dir * 420., Z, N2) && Z > S.P.Z + 320.) Up += Dir;
				}
				if (Up.Size() < .9) continue;
				Up.Normalize();
				const double Size = Pick(1.1, 2.1);
				Scree(AshRock, XY + Up * 120., FMath::RadiansToDegrees(FMath::Atan2(-Up.Y, -Up.X)), Size);
				--Left;
			}
		}

		// ---- Open: ash plains
		/** Something huge died here. Its ribs still stand, and the ground around it burst. */
		void Carcass(const FVector2D& At)
		{
			const double Yaw = Here.Axis + Pick(-35., 35.), Size = Pick(1.5, 1.9);
			PutLong(Ribs, At, Yaw, Size, false);
			// The head lay before it, the tail behind
			PutRock(AshRock, At + Aim(Yaw) * (435. * Size + 770.), 1.5);	// far enough to walk in under the ribs
			for (int32 I = 0; I < 4; ++I) PutRock(AshRock, At - Aim(Yaw + 5. * I) * (400. * Size + 330. + 385. * I), .62 - .1 * I);
			Done();
			for (int32 I = 0; I < 6; ++I)
			{
				const double Turn = Yaw + (I % 2 ? 90. : -90.) + (I / 2 - 1) * 38. + Pick(-8., 8.), Out = Pick(850., 1250.), S = Pick(.5, 1.1);
				Put(Shards, At + Aim(Turn) * Out, Turn, S, 10.);
			}
			Done();
		}
		/** Four fires around a black stone */
		void FireCourt(const FVector2D& At)
		{
			// One great group, its fires close around it. The rest of the place stays bare.
			constexpr double Big = 1.45;
			Put(Basalt, At, Here.Axis, 1.1 * Big, 0., 1.25);
			for (int32 I = 0; I < 3; ++I) Put(Shards, At + Aim(Here.Axis + 120. * I) * 255. * Big, Here.Axis + 120. * I, .7 * Big, 16.);
			for (int32 I = 0; I < 3; ++I) Put(Brazier, At + Aim(Here.Axis + 60. + 120. * I) * 740., Here.Axis + 60. + 120. * I, .9);
			Done();
		}

		// ---- Wood: burnt by one breath of the vent
		void Burnt(const FVector2D& At, bool bGiant)
		{
			Put(Vent, At, Spin(), bGiant ? 1.5 : 1.15);
			for (int32 I = 0; I < 9; ++I)
			{
				const double Turn = I * 40. + Pick(-12., 12.), Out = 250. * (bGiant ? 1.5 : 1.15) + Pick(60., 380.), Size = Pick(.8, 1.4);
				Put(Vine, At + Aim(Turn) * Out, Turn, Size);
			}
			Done();
			// Those close to it lie flat, all away from it. Those behind them still stand, and grow tall where it was far.
			for (int32 I = 0; I < 11; ++I)
			{
				const double Away = I * 32.7 + Pick(-14., 14.), Far = Pick(720., 1250.), Dice = Pick(0., 1.), Size = Pick(.76, 1.14);
				if (Dice < .85) PutFallen(Charred, At + Aim(Away) * Far, Away + 12. * (Size - 1.), Size);
				Done();
			}
			// They stand in families of three to six round their eldest, close together near the middle and scattered at the rim
			TArray<FVector2D> Families;
			for (int32 Try = 0; Try < 700; ++Try)
			{
				const double Share = Pick(0., 1.), Turn = Spin(), Dice = Pick(.8, 1.35);
				const double Far = 1450. + 3250. * FMath::Pow(Share, .7), Apart = Dice * FMath::GetMappedRangeValueClamped(FVector2D(1500., 4500.), FVector2D(900., 1350.), Far) * (Land.bWild ? .72 : 1.);	// narrower woods
				const FVector2D Mid = At + Aim(Turn) * Far;
				double Inside = 0.;
				if (Land.PlaceAt(Mid, &Inside) != Index || Inside < 120. || Families.ContainsByPredicate([&](const FVector2D& F) { return FVector2D::Distance(F, Mid) < Apart; })) continue;
				Families.Add(Mid);
				const double Tall = FMath::GetMappedRangeValueClamped(FVector2D(1500., 2500.), FVector2D(.8, 1.45), Far) * FMath::Clamp(Inside / 500., .55, 1.);
				const int32 Num = Roll(3, 6);
				const double First = Spin();
				for (int32 I = 0; I < Num; ++I)
				{
					const double Side = First + 360. / (Num - 1) * I + Pick(-20., 20.), Off = I ? Pick(375., 640.) : 0., Size = I ? Pick(.7, 1.05) : 1.2, Yaw = Spin();
					const FVector2D P = Mid + Aim(Side) * Off;
					if (FVector2D::Distance(P, At) < 1300. || Land.PlaceAt(P) != Index) continue;
					Put(Charred, P, Yaw, Tall * Size, Far < 2100. ? 14. : 3.);
				}
			}
			Done();
			// On steep land whole families rarely fit. Single ones close the gaps they leave.
			constexpr double Gap = 640.;
			const int32 Span = Land.bWild ? FMath::CeilToInt32(FMath::Min(2.1 * Here.Radius, 9000.) / Gap) : -1;
			for (int32 Y = -Span; Y <= Span; ++Y)
			{
				for (int32 X = -Span; X <= Span; ++X)
				{
					const double JX = Pick(-.4, .4), JY = Pick(-.4, .4), Dice = Pick(0., 1.), Size = Pick(.6, 1.15), Yaw = Spin();
					const FVector2D P = Here.At + FVector2D(X + JX, Y + JY) * Gap;
					double Inside = 0.;
					if (Dice > .8 || FVector2D::Distance(P, At) < 1500. || Land.PlaceAt(P, &Inside) != Index || Inside < 60.) continue;
					Put(Charred, P, Yaw, Size * FMath::Clamp(Inside / 700., .6, 1.15), 4.);
					Done();
				}
			}
		}

		// ---- Stone: basalt
		/** Columns in steps, higher and higher towards one of them */
		void Stairway(const FVector2D& At, int32 Rings, double Peak)
		{
			constexpr double Pack = 370.;
			const double Turn = Spin(), Off = Pick(.2, .6);
			for (int32 Q = -Rings; Q <= Rings; ++Q)
			{
				for (int32 R = -Rings; R <= Rings; ++R)
				{
					const int32 Ring = FMath::Max3(FMath::Abs(Q), FMath::Abs(R), FMath::Abs(Q + R));
					const double Dice = Pick(0., 1.), High = Pick(.88, 1.12);
					if (Ring > Rings || (Ring == Rings && Dice < .45)) continue;
					const FVector2D Local = FVector2D(Q + .5 * R, .866 * R) * Pack;
					// One side is steep, the other runs out slowly
					const double Slope = FMath::Clamp((Local.Size() + Off * Local.X) / (Pack * (Rings + .6)), 0., 1.);
					Put(Basalt, At + Local.GetRotated(Turn), Turn + 60. * Ring, 1.3, 0., FMath::Max(.14, .85 * Peak * FMath::Pow(1. - Slope, 1.5) * High));
				}
			}
			for (int32 I = 0; I < 5; ++I)
			{
				const double A = Turn + Pick(-60., 60.), Size = Pick(.35, .7);
				Put(Basalt, At + Aim(A) * (Pack * (Rings + 1.6) + 330. * I * .5), A, Size, 0., .4);
			}
			Done();
		}
		/** A row like the pipes of an organ, bent around the ground before it */
		void Organ(const FVector2D& At)
		{
			const double Face = Here.Axis + (Chance(.5) ? 90. : -90.), Bow = Pick(1900., 2500.), Peak = Pick(1.1, 1.5);
			const FVector2D O = At - Aim(Face) * (Bow - 500.);
			const int32 Half = Roll(4, 5);
			for (int32 I = -Half; I <= Half; ++I)
			{
				const double A = Face + FMath::RadiansToDegrees(375. * I / Bow), Share = double(I) / (Half + 1);
				const double High = Peak * (1. - .75 * Share * Share) * Pick(.85, 1.1);
				if (I == Half - 2) continue;	// a gate for whoever comes from behind
				Put(Basalt, O + Aim(A) * Bow, A, 1.35, 0., High);
				if (I < Half - 3 && I & 1) Put(Shards, O + Aim(A + FMath::RadiansToDegrees(187. / Bow)) * (Bow - 200.), A + 180., .75, 14.);
			}
			Done();
		}

		// ---- Ruin: the forge people
		/** Three walls, the furnace at the back, its channel through the middle, and beside it the anvil with its coal */
		void Forge(const FVector2D& At)
		{
			// Open towards the road
			FVector2D Dir = Aim(Here.Axis + 90.);
			if (Land.Sample(Land.Road, At + Dir * 900.) > Land.Sample(Land.Road, At - Dir * 900.)) Dir *= -1.;
			const FVector2D Side(-Dir.Y, Dir.X);
			const double Front = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));
			const int32 Lost = Roll(0, 2);
			constexpr double Big = 1.35;
			constexpr double Apart = 1190., W = Apart + 300. * Big, Deep = 1150.;	// doors on both sides of the furnace
			for (int32 I = -1; I <= 1; ++I) PutLong(ForgeWall, At - Dir * Deep + Side * (Apart * I), Front + 90., Big);
			for (const double Hand : {-1., 1.})
			{
				for (int32 I = 1; I < 3; ++I)	// the corners at the back are open, or enemies get caught in them
				{
					if (I == 2 && (Lost == 2 || (Hand > 0.) == (Lost == 1))) continue;
					const FVector2D P = At - Dir * (Deep - (345. + 600. * I) * Big) + Side * Hand * W;
					if (I == 1 && Lost == 0 && Hand > 0.)
					{
						// This one came down, outwards
						for (int32 K = 0; K < 4; ++K) { const double Size = .75 - .14 * K; PutRock(AshRock, P + Side * (40. + 175. * K) + Dir * (K % 2 ? 130. : -90.), Size); }
						continue;
					}
					PutLong(ForgeWall, P, Front, Big);
				}
				Put(Brazier, At + Dir * (Deep + 260.) + Side * Hand * (W - 60.), Front, .82);
			}
			Put(Vent, At - Dir * (Deep - 340.), Front, 1.25);
			for (int32 I = 0; I < 4; ++I) PutLong(Channel, At - Dir * (Deep - 830. - 385. * I), Front, 1., false);
			for (int32 I = 0; I < 12; ++I) { const double Off = Pick(-90., 90.), Size = Pick(.85, 1.15); Put(Vine, At - Dir * (Deep - 880. - 150. * I) + Side * Off, Front + 180. * (I % 2), Size); }
			const double Smith = Chance(.5) ? 1. : -1.;
			Put(Anvil, At + Dir * 120. + Side * Smith * 440., Front + 90., 1.6);
			for (int32 I = 0; I < 2; ++I) Put(Shards, At - Dir * (330. - 170. * I) - Side * Smith * (W - 170.), Front + 90. * I, 1. - .2 * I, 8.);	// coal, heaped against the wall
			Done();
		}
		/** What is left of a smelter in the open: one furnace still burns between two dead ones, the smith worked before it */
		void Smelter(const FVector2D& At)
		{
			const FVector2D Dir = Aim(Here.Axis), Side = Aim(Here.Axis + 90.);
			const double Hand = Land.Sample(Land.Road, At + Side * 700.) < Land.Sample(Land.Road, At - Side * 700.) ? 1. : -1.;
			constexpr double Big = 1.35;
			for (int32 I = -1; I <= 1; ++I) PutLong(ForgeWall, At + Dir * (1190. * I) - Side * Hand * 380., Here.Axis, Big);
			Put(Vent, At, Here.Axis, 1.35);
			for (int32 I = 0; I < 2; ++I) PutLong(Channel, At + Side * Hand * (500. + 385. * I), Here.Axis + 90., 1., false);
			Put(Anvil, At + Side * Hand * 660. + Dir * 440., Here.Axis, 1.6);
			for (const double End : {-1., 1.})
			{
				for (int32 K = 0; K < 2; ++K) Put(Shards, At + Dir * End * (850. + 160. * K) - Side * Hand * 210., Here.Axis + 90. * K, 1.2 - .25 * K, 8.);
				Put(Brazier, At + Dir * End * 1850. - Side * Hand * 380., Here.Axis, .85);
			}
			Done();
		}

		// ---- Hollow: where the ground is open
		/** The ground split. It smokes in the middle, glows along the crack, and glass grew on both sides of it. */
		void Crack(const FVector2D& At)
		{
			const double Yaw = Here.Axis + Pick(20., 70.), Bend = Pick(-.00012, .00012), Size = Pick(1.5, 1.9);
			const FVector2D Dir = Aim(Yaw), Side = Aim(Yaw + 90.);
			auto On = [&](double S) { return At + Dir * S + Side * (Bend * S * S); };
			Put(Vent, At, Spin(), Size);
			for (const double Hand : {-1., 1.})
			{
				for (int32 I = 0; I < 6; ++I)
				{
					const double S = Hand * (250. * Size + 170. + 370. * I);
					PutLong(Channel, On(S), Yaw + FMath::RadiansToDegrees(2. * Bend * S), 1., false);
				}
				for (int32 I = 0; I < 4; ++I)
				{
					// Left and right in turn, smaller and smaller
					const double Glass = (1.7 - .32 * I) * Pick(.9, 1.1), Edge = I & 1 ? 1. : -1., S = Hand * (250. * Size + 420. + 520. * I);
					Put(Shards, On(S) + Side * Edge * (40. + 105. * Glass), Yaw + 90. * Edge, Glass, 16.);
				}
			}
			Done();
			for (double S = -2700.; S < 2700.; S += 170.) { const double Off = Pick(-170., 170.), Leaf = Pick(.8, 1.3); Put(Vine, On(S) + Side * Off, Yaw + Off, Leaf); }
		}
		/** One great vent in a crown of glass */
		void Crown(const FVector2D& At)
		{
			Put(Vent, At, Spin(), 2.);
			const double First = Spin();
			for (int32 I = 0; I < 12; ++I)
			{
				const double Turn = First + 30. * I + Pick(-5., 5.), Size = (I % 3 ? .8 : 1.5) * Pick(.9, 1.1);
				if (I % 4 == 3) continue;
				Put(Shards, At + Aim(Turn) * 1080., Turn, Size, 17.);
			}
			Done();
			Sprinkle(Vine, At, 1500., 40, .7, 1.3);
			for (int32 I = 0; I < 7; ++I) { const double Turn = First + 51. * I, Out = Pick(1600., 2100.), Size = Pick(.7, 1.1); Put(Charred, At + Aim(Turn) * Out, Turn, Size, 15.); }
			Done();
		}
	};

	// ================================================================ 5 Obsidian Spire
	/** The city lies on a lattice of courts. Halfway between four of them is a plot, with a house on it or not. */
	struct FCity : FWork
	{
		static constexpr double Lattice = 7000., Street = 620.;
		static constexpr double Bed = 490.;		// length of one piece of hedge
		const FVector2D C;

		FCity(FDresser& InD, int32 InPlace, FRandomStream& InRng) : FWork(InD, InPlace, InRng), C(Here.At) {}

		/** Rows of the same on both sides of every street that leaves the court. Out of step where a lamp stands already. */
		void Streets(TFunctionRef<void(const FVector2D& At, double Along, double Hand, int32 Step)> Lay, double From, double To, double Step, double Off)
		{
			for (int32 A = 0; A < 4; ++A)
			{
				const FVector2D Dir = AimQuarter(A), Side(-Dir.Y, Dir.X);
				if (Land.Sample(Land.Road, C + Dir * 2200.) > 300.) continue;
				for (const double Hand : {-1., 1.})
				{
					int32 N = 0;
					for (double S = From; S <= To; S += Step) Lay(C + Dir * S + Side * Hand * Off, 90. * A, Hand, N++);
				}
				Done();
			}
		}
		/** The four inner corners of the court. Turn points from the corner to the middle. */
		void Corners(TFunctionRef<void(const FVector2D& At, const FVector2D& Out)> Lay)
		{
			for (int32 A = 0; A < 4; ++A)
			{
				const FVector2D Out(A & 1 ? 1. : -1., A & 2 ? 1. : -1.);
				Lay(C, Out);
				Done();
			}
		}
		/** Where no street leaves the court, something closes it */
		void Ends(TFunctionRef<void(const FVector2D& At, const FVector2D& Out, double Yaw)> Lay)
		{
			for (int32 A = 0; A < 4; ++A)
			{
				const FVector2D Dir = AimQuarter(A);
				if (Land.Sample(Land.Road, C + Dir * 2200.) <= 1200.) continue;
				Lay(C + Dir * 1900., Dir, 90. * A);
				Done();
			}
		}
		/** Every quarter of the court without a house, and what else is wide enough and lies all in this place. About 25 m each. */
		void Yards(double Share, TFunctionRef<void(const FVector2D& At)> Lay)
		{
			int32 Num = 0;
			for (int32 Y = -4; Y <= 4; ++Y)
			{
				for (int32 X = -4; X <= 4; ++X)
				{
					if ((X ^ Y) & 1 || !(X | Y)) continue;	// plots are odd both ways, crossings even both ways
					const FVector2D Plot = C + FVector2D(X, Y) * (.5 * Lattice);
					const bool bCourt = FMath::Abs(X) == 1 && FMath::Abs(Y) == 1;
					const FVector2D At = bCourt ? C + FVector2D(X, Y) * 2200. : Plot;
					if (Land.Inland(Plot) < 1700. || Land.HillPart(Plot) != EHillPart::None) continue;
					bool bMine = true;
					for (int32 A = 0; A < 4; ++A)
					{
						const FVector2D Corner = At + FVector2D(A & 1 ? 1230. : -1230., A & 2 ? 1230. : -1230.);
						const FSpot S = D.Probe(Corner);
						bMine &= Land.PlaceAt(Corner) == Index && S.bLand && S.Road > 750. && S.Hub > 1250.;
					}
					if (!bMine || !Chance(Num++ ? Share : 1.)) continue;	// the rest is a bare square, for a fight
					Lay(At);
					Done();
				}
			}
		}
		/** Along the walls of the houses, where neither stair nor ledge is */
		void Walls(TFunctionRef<void(const FVector2D& At, const FVector2D& Out, const FVector2D& Along)> Lay)
		{
			for (const FDuckRegion::FHill& House : Land.Hills)
			{
				if (House.Radius <= 0. || (House.At - C).GetAbsMax() > 5000.) continue;
				for (int32 A = 0; A < 4; ++A)
				{
					const FVector2D Out = AimQuarter(A), Foot = House.At + Out * House.Radius;
					if (Land.PlaceAt(Foot + Out * 200.) != Index || FMath::Abs(FRotator::NormalizeAxis(90. * A - House.Road)) < 45. || FMath::Abs(FRotator::NormalizeAxis(90. * A - House.Road + 180.)) < 45.) continue;
					Lay(Foot, Out, FVector2D(-Out.Y, Out.X));
					Done();
				}
			}
		}

		/** Hedges around a square with an opening in the middle of each side */
		void HedgeSquare(const FVector2D& At, double Half, int32 Pieces, double Open)
		{
			// A hedge on each side and all four corners open: the ways of enemies ignore scenery, they feel along it. A closed corner would hold them.
			const double Long = 2. * (Half - Open) / Pieces;
			for (int32 A = 0; A < 4; ++A)
			{
				const FVector2D Out = AimQuarter(A), Along(-Out.Y, Out.X);
				for (int32 I = 0; I < Pieces; ++I) PutLong(Hedge, At + Out * Half + Along * (Long * (I + .5) - Half + Open), 90. * A + 90., Long / Hedge.Size.X);
			}
		}
		/** Half a wall stands. The other half lies where it stood, its stones smaller the further it fell. No corner between them: enemies would walk into it. */
		bool Collapse(const FVector2D& At, int32 Quarter)
		{
			// All of it or nothing: a wall without its stones, or stones without a wall, tell nothing
			const FVector2D Out = AimQuarter(Quarter);
			FVector2D Along(-Out.Y, Out.X);
			auto Fits = [&]
			{
				for (double S = -1200.; S < 1150.; S += 150.)
				{
					const FVector2D P = At + Along * S + Out * 40.;
					if (Land.PlaceAt(P) != Index || !MayStand(D.Probe(P), S < 200. ? 170. : 70.) || !D.Room.IsFree(P, S < 200. ? 340. : 240.)) return false;
				}
				return true;
			};
			if (!Fits())
			{
				Along *= -1.;
				if (!Fits()) return false;
			}
			const double Yaw = 90. * Quarter;
			if (!PutLong(SpireWall, At + Along * 680., Yaw + 90., 1.35)) return false;
			Put(Rubble, At + Out * 40., Yaw + 90., 2.);
			Put(Rubble, At - Along * 430. + Out * 60., Yaw + 70., 1.6);
			return true;
		}
		/** The squares of a city built on rock have no street to their middle. There small groups stand wherever is room, square to the walls. */
		void Squares()
		{
			static constexpr int32 Most[] = {2, 8, 5, 5, 4};	// by kind of place
			int32 Left = Most[int32(Here.Kind)];
			const bool bMarket = Here.Seed & 4;
			for (int32 Try = 0; Try < 140 && Left > 0; ++Try)
			{
				const double Far = Here.Radius * 1.25 * FMath::Sqrt(Pick(0., 1.)), Angle = Spin();
				const int32 Quarter = Roll(0, 3);
				const FVector2D Loose = C + Aim(Angle) * Far, At(FMath::RoundToDouble(Loose.X / 100.) * 100., FMath::RoundToDouble(Loose.Y / 100.) * 100.);
				if (!MayStand(D.Probe(At), 420.) || !D.Room.IsFree(At, 640.)) continue;
				const FVector2D Out = AimQuarter(Quarter), Along(-Out.Y, Out.X);
				const double Yaw = 90. * Quarter;
				const int32 Had = Items;
				switch (Here.Kind)
				{
				case EPlace::Wood:
					// A bed with a hedge on every side and open corners
					for (int32 A = 0; A < 8; ++A) PutLong(Hedge, At + AimQuarter(A % 4) * (A < 4 ? 470. : 598.), 90. * A + 90., (A < 4 ? 480. : 600.) / Hedge.Size.X);
					if (Left % 3) Put(Statue, At, Yaw, 1.5); else Put(Fountain, At, Yaw);
					break;
				case EPlace::Stone:
					PutLong(SpireWall, At + Out * 260., Yaw + 90., 1.2);
					Put(Rubble, At - Out * 260. + Along * 120., Yaw + 70., 1.5);
					Put(Rubble, At - Out * 380. - Along * 330., Yaw - 30., 1.);
					if (Left % 2) PutFallen(Buttress, At - Out * 640. - Along * 300., Yaw + 90., .55);
					break;
				case EPlace::Ruin:
					if (bMarket) for (int32 I = 0; I < 6; ++I) Put(Crates, At + Along * (270. * (I % 3 - 1)) - Out * (272. * (I / 3)), Yaw + 180. * (I & 1), 1.25);
					else for (int32 I = 0; I < 5; ++I) Pillar(At + (I < 3 ? Along * (460. * (I - 1)) : Along * -460. - Out * (460. * (I - 2))), .35, Yaw);
					Put(Brazier, At + Out * 540., 0., .8);
					break;
				case EPlace::Hollow:
					Put(Statue, At, Yaw + 180., 2.2);
					for (const double Hand : {-1., 1.}) Put(Brazier, At + Along * (Hand * 570.), 0., .8);
					Put(Rubble, At - Out * 560., Yaw, 1.2);
					break;
				default:
					if (Left % 2) Put(SpirePillar, At, Yaw, .9); else Put(Statue, At, Yaw, 2.4);
					Put(Rubble, At + Along * 420. - Out * 150., Yaw + 40., 1.1);
					break;
				}
				Left -= Items > Had;
				Done();
			}
		}
		/** Half of a court stays empty: the two corners on this side of it are built on */
		bool IsBuilt(const FVector2D& Out) const { return Here.Seed & 1 ? Out.X * (Here.Seed & 2 ? 1. : -1.) > 0. : Out.Y * (Here.Seed & 2 ? 1. : -1.) > 0.; }
		/** A column of the arcade, or what is left of it */
		void Pillar(const FVector2D& At, double Broken, double Fall)
		{
			const double Dice = Pick(0., 1.);
			if (Dice > Broken) Put(Buttress, At, 0., .75, 0., .75);
			else if (Dice < .6 * Broken) { if (Put(Rubble, At, Fall, .62)) PutFallen(Buttress, At + Aim(Fall) * 150., Fall, .55); }
		}
	};
}

namespace DuckScenery
{
	using namespace DuckDressing;

	// ---------------------------------------------------------------- 3 Moonlit Cliffs
	void DressCliffs(FDresser& D, int32 Place, FRandomStream& Rng)
	{
		using namespace DuckDeep;
		FIsland W(D, Place, Rng);
		const int32 Piece = W.Roll(0, 5);
		switch (W.Here.Kind)
		{
		case EPlace::Wood:
			W.Gateways(PaleTree, 1.15, 0.);
			for (int32 I = 0; I < W.Arcs.Num(); ++I)
			{
				// One wood, and on the other side of the road only its outliers
				if (!I || Piece > 2) { W.Grove(W.Arcs[I], I ? 440. : 410., !I); continue; }
				const FArc& Arc = W.Arcs[I];
				if (W.Put(PaleTree, W.At(Arc.Rim - 420., Arc.Mid), Arc.Mid + 180., 1.9, 9.)) W.Sprinkle(Lily, W.At(Arc.Rim - 420., Arc.Mid), 430., 16, .7, 1.3);
				W.Done();
			}
			W.Fill();
			W.Edge(1);
			break;
		case EPlace::Stone:
			if (Piece % 2) W.CrystalMoon(); else W.CrystalVein();
			W.Edge(4);
			break;
		case EPlace::Ruin:
			if (Piece < 2) { W.Temple(); W.Gateways(MoonColumn, 1.35, .35, &MoonStump); }
			else if (Piece < 4) { W.Theatre(); W.Gateways(MoonColumn, 1.35, .35, &MoonStump); }
			else W.Procession();
			W.Edge(1);
			break;
		default:
			if (Piece % 2) W.StoneCircle(); else { W.LilyMoon(); W.Gateways(Obelisk, .6, 0.); }
			W.Edge(1);
			break;
		}
	}

	// ---------------------------------------------------------------- 4 Ashen Caldera
	void DressCaldera(FDresser& D, int32 Place, FRandomStream& Rng)
	{
		using namespace DuckDeep;
		FCrater W(D, Place, Rng);
		const int32 Piece = W.Roll(0, 5);
		FVector2D At = W.Here.At, Next;
		switch (W.Here.Kind)
		{
		case EPlace::Wood:
			W.FindSite(1500., At);
			W.Burnt(At, Piece % 2 > 0);
			W.Feet(2);
			break;
		case EPlace::Stone:
			W.FindSite(1200., At);
			if (Piece % 2) W.Stairway(At, 3, W.Pick(1.7, 2.3)); else W.Organ(At);
			for (int32 I = 0; I < 3; ++I) if (W.FindSite(750., Next) > .5) W.Stairway(Next, I ? 1 : 2, I ? .7 : 1.2);
			W.Feet(7);
			break;
		case EPlace::Ruin:
			W.FindSite(1400., At);
			if (Piece % 2) W.Forge(At); else W.Smelter(At);
			if (W.FindSite(1000., Next) > .6) W.FireCourt(Next);
			W.Feet(3);
			break;
		case EPlace::Hollow:
			W.FindSite(1500., At);
			if (Piece % 2) W.Crack(At); else W.Crown(At);
			W.Feet(4);
			break;
		default:
			W.FindSite(1300., At);
			if (Piece % 3) W.Carcass(At); else W.FireCourt(At);
			W.Feet(2);
			break;
		}
	}

	// ---------------------------------------------------------------- 5 Obsidian Spire
	void DressSpire(FDresser& D, int32 Place, FRandomStream& Rng)
	{
		using namespace DuckDeep;
		FCity W(D, Place, Rng);
		const int32 Piece = W.Roll(0, 5);
		const FVector2D& C = W.C;
		switch (W.Here.Kind)
		{
		case EPlace::Wood:
		{
			// A walled garden: clipped hedges along every street, beds in the corners, a maze where a house is missing
			bool bMaze = false;
			W.Yards(1., [&](const FVector2D& At)
			{
				bMaze = true;
				// Hedged on every side, in at the corners, and the fountain in the middle
				const bool bTurned = W.Chance(.5);
				W.HedgeSquare(At, 1225., 4, 325.);
				if (Piece % 2) W.HedgeSquare(At, 735., 2, 295.);
				else for (const double Hand : {-1., 1.}) for (int32 I = -1; I <= 1; ++I)
				{
					// Beds on both sides of the walk
					const FVector2D P(FCity::Bed * I, Hand * 640.);
					W.PutLong(Hedge, At + (bTurned ? P : FVector2D(P.Y, P.X)), bTurned ? 0. : 90., FCity::Bed / 400.);
				}
				W.Put(Fountain, At, 0., 1.15);
			});
			W.Corners([&](const FVector2D& At, const FVector2D& Out)
			{
				// The street is hedged on both sides, only one half is planted behind it. All of it where there is no room for a maze.
				const bool bBeds = !bMaze || W.IsBuilt(Out) || (W.Land.bWild && Out.X * Out.Y > 0.);
				for (int32 I = 0; I < 5; ++I)
				{
					W.PutLong(Hedge, At + Out * FVector2D(1360. + FCity::Bed * I, 880.), 0., FCity::Bed / 400.);
					W.PutLong(Hedge, At + Out * FVector2D(880., 1360. + FCity::Bed * I), 90., FCity::Bed / 400.);
					// More beds behind the first, with a walk between them and a gate in the middle
					if (I == 2) continue;
					if (bBeds && I) W.PutLong(Hedge, At + Out * FVector2D(1360. + FCity::Bed * I, 1380.), 0., FCity::Bed / 400.);
					if (bBeds && I) W.PutLong(Hedge, At + Out * FVector2D(1360. + FCity::Bed * I, 1880.), 0., FCity::Bed / 400.);
					if (bBeds && I > 1) W.PutLong(Hedge, At + Out * FVector2D(1380., 1360. + FCity::Bed * I), 90., FCity::Bed / 400.);
				}
			});
			W.Ends([&](const FVector2D& At, const FVector2D& Out, double Yaw)
			{
				const FVector2D Side(-Out.Y, Out.X);
				for (int32 I = -2; I <= 2; ++I) W.PutLong(Hedge, At + Out * 600. + Side * (FCity::Bed * I), Yaw + 90., FCity::Bed / 400.);
				W.Put(Fountain, At, Yaw + 180.);
			});
			// A last hedge where the garden ends at the rim of the city. Its corners stay open.
			for (int32 A = 0; A < 4 && W.Land.bWild; ++A)
			{
				const FVector2D Out = AimQuarter(A), Along(-Out.Y, Out.X);
				for (int32 I = -14; I <= 14; ++I)
				{
					FVector2D P = C + Along * (FCity::Bed * I);
					if (W.Land.Inland(P) < 600.) continue;
					for (int32 K = 0; K < 80 && W.Land.Inland(P + Out * 100.) >= 600.; ++K) P += Out * 100.;
					if (W.Land.Inland(P) < 720. && W.Land.Inland(P + Along * 900.) > 590. && W.Land.Inland(P - Along * 900.) > 590.) W.PutLong(Hedge, P, 90. * A + 90., FCity::Bed / 400.);
				}
				W.Done();
			}
			// Beds under the walls of the houses
			W.Walls([&](const FVector2D& At, const FVector2D& Out, const FVector2D& Along)
			{
				for (int32 I = -2; I <= 2; ++I) W.PutLong(Hedge, At + Out * 120. + Along * (FCity::Bed * I), Out.X != 0. ? 90. : 0., FCity::Bed / 400.);
			});
			break;
		}
		case EPlace::Stone:
		{
			// Something came down here. Everything lies in the direction it fell.
			const double FellX = W.Chance(.5) ? 1. : -1., FellY = W.Chance(.5) ? 1. : -1.;
			const FVector2D Fell(FellX, FellY);
			const double Turn = W.Chance(.5) ? 0. : 90.;
			W.Yards(.6, [&](const FVector2D& At)
			{
				// The shell of a house. One wall fell into it.
				const FVector2D Gone = AimQuarter((Turn > 0. ? 1 : 0) + (Fell.X > 0. ? 0 : 2));
				for (int32 A = 0; A < 4; ++A)
				{
					const FVector2D Out = AimQuarter(A), Along(-Out.Y, Out.X);
					for (int32 I = -1; I <= 1; ++I)
					{
						const FVector2D P = At + Out * 1200. + Along * (810. * I);
						if ((Out | Gone) > .5) continue;
						// All four corners are open and the back has a door. Enemies feel along walls, a closed corner would hold them.
						const bool bBack = (Out | Gone) < -.5;
						if (bBack == (I == 0)) continue;
						W.PutLong(SpireWall, P, 90. * A + 90., 1.35);
					}
				}
				W.Collapse(At + Gone * 1200., (Turn > 0. ? 1 : 0) + (Fell.X > 0. ? 2 : 0));
				W.Put(SpirePillar, At - Gone * 1000., 0., .75);
			});
			// The court itself always shows it, whatever lies in its yards: with the wall's back to a house if that fits
			bool bDown = false;
			W.Corners([&](const FVector2D& At, const FVector2D& Out)
			{
				for (const double Far : {1950., 2300., 1600.})
				{
					for (const double Off : {1900., 1500., 2300.})
					{
						if (!bDown) bDown = W.Collapse(At + Out * FVector2D(Off, Far), Out.Y > 0. ? 3 : 1);
						if (!bDown) bDown = W.Collapse(At + Out * FVector2D(Far, Off), Out.X > 0. ? 2 : 0);
					}
				}
			});
			// No room for that? Then a statue still stands in the stones of what it stood before.
			W.Corners([&](const FVector2D& At, const FVector2D& Out)
			{
				for (const double Far : {1500., 1250., 1900., 2300.})
				{
					for (const double Off : {1500., 1100., 1900.})
					{
						const FVector2D P = At + Out * FVector2D(Off, Far);
						if (bDown || !W.Put(Statue, P, Out.Y > 0. ? -90. : 90., 1.9)) continue;
						bDown = true;
						for (const double Hand : {-1., 1.}) W.Put(Rubble, P + FVector2D(Hand * 270., 40. * Hand), 90. + 20. * Hand, 1.2);
						W.Put(Rubble, P + FVector2D(540., 0.), 75., .9);
					}
				}
			});
			break;
		}
		case EPlace::Ruin:
		{
			// A market in front of the houses, or the court of a shrine behind an arcade
			const bool bMarket = Piece % 2 > 0;
			const double Quarter = 90. * W.Roll(0, 3), Fall = Quarter + W.Pick(-12., 12.);
			W.Yards(.7, [&](const FVector2D& At)
			{
				// An arcade along the back. What it is for stands before it, and the rest is free.
				const int32 Back = W.Roll(0, 3);
				const FVector2D Out = AimQuarter(Back), Along(-Out.Y, Out.X);
				for (int32 I = -2; I <= 2; ++I) W.Pillar(At + Out * 1130. + Along * (560. * I), .3, 90. * Back + 180. + 8. * I);
				if (bMarket)
				{
					for (const double Stall : {-.5, .5}) for (int32 I = 0; I < 3; ++I) W.Put(Crates, At + Out * 560. + Along * (1080. * Stall + 270. * (I - 1)), 90. * Back + 90. + 180. * (I & 1), 1.25);
				}
				else
				{
					W.Put(Statue, At + Out * 450., 90. * Back + 180., 2.6);
					for (const double Hand : {-1., 1.}) W.Put(Brazier, At + Out * 100. + Along * Hand * 700., 0., 1.);
				}
			});
			if (bMarket)
			{
				bool bDone = false;
				W.Walls([&](const FVector2D& At, const FVector2D& Out, const FVector2D& Along)
				{
					// One row of stalls with their backs to a house
					if (bDone) return;
					const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)) + 90.;
					int32 Num = 0;
					for (int32 Stall = -1; Stall <= 1; ++Stall) for (int32 I = 0; I < 3; ++I) Num += W.Put(Crates, At + Out * 140. + Along * (1080. * Stall + 270. * (I - 1)), Yaw + 180. * (I & 1), 1.25);
					bDone = Num > 5;
				});
			}
			else
			{
				W.Corners([&](const FVector2D& At, const FVector2D& Out)
				{
					if (!W.IsBuilt(Out)) return;
					W.Put(Brazier, At + Out * 1130., 0., .95);
					for (int32 I = 0; I < 3; ++I)
					{
						W.Pillar(At + Out * FVector2D(1640. + 560. * I, 860.), .35, Fall);
						W.Pillar(At + Out * FVector2D(860., 1640. + 560. * I), .35, Fall);
					}
				});
			}
			W.Ends([&](const FVector2D& At, const FVector2D& Out, double Yaw)
			{
				const FVector2D Side(-Out.Y, Out.X);
				W.Put(Statue, At + Out * 150., Yaw + 180., 1.7);
				for (const double Hand : {-1., 1.})
				{
					W.Put(Brazier, At + Side * Hand * 520., Yaw, .7);
					W.PutLong(SpireWall, At + Out * 420. + Side * Hand * 680., Yaw + 90., 1.2);
				}
			});
			break;
		}
		default:
		{
			// The parade ground: a pair of knights where a street comes in, and room for a whole company
			W.Streets([&](const FVector2D& At, double Along, double Hand, int32) { W.Put(Statue, At, Along - 90. * Hand, 1.8); }, 2050., 2050., 1000., FCity::Street + 158.);
			W.Ends([&](const FVector2D& At, const FVector2D& Out, double Yaw) { W.Put(Fountain, At, Yaw + 180., 1.3); });
			W.Yards(.25, [&](const FVector2D& At)
			{
				// One row along one side looks over it
				const int32 Back = W.Roll(0, 3);
				const FVector2D Out = AimQuarter(Back), Along(-Out.Y, Out.X);
				for (int32 I = -1; I <= 1; ++I) W.Put(Statue, At + Out * 1050. + Along * (850. * I), 90. * Back + 180., I ? 1.6 : 2.4);
			});
			break;
		}
		}
		if (D.Land.Rock) W.Squares();
		// What shook loose from the houses lies at the foot of their walls
		W.Walls([&](const FVector2D& At, const FVector2D& Out, const FVector2D& Along)
		{
			for (const double Hand : {-1., 1.}) W.Put(Rubble, At + Out * 130. + Along * (Hand * W.Pick(380., 900.)), 90. + W.Pick(-30., 30.), W.Pick(.7, 1.1));
		});
	}
}
