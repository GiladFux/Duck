#include "Stage/DuckWorldBuilder.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Stage/DuckLandscapeMesh.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckStageSurface.h"

/* The second floor of a stage: islands, bridges, aqueducts, ramparts and stepping stones. FDuckRegion decides where. */
namespace DuckDeck
{
	using namespace DuckDistrict;
	enum { Top, Path, Body, Masonry, Num };

	struct FBuilder
	{
		const FDuckRegion& Land;
		FSurface Out[Num];

		double Ground(const FVector2D& XY) const { return Land.Sample(Land.Height, XY); }

		/** A block standing at At, turned to Way. Tapers to the top. */
		void Block(FSurface& S, const FVector& At, const FVector2D& Way, double Length, double Width, double Tall, double Taper = 1., bool bCap = true, double Roll = 0.)
		{
			const FVector X(Way, 0.), Y(FVector2D(-Way.Y, Way.X), 0.);
			auto Corner = [&](double U, double V, bool bUp)
			{
				const double Size = bUp ? Taper : 1.;
				return At + X * (U * Length * .5 * Size) + Y * (V * Width * .5 * Size) + FVector::UpVector * ((bUp ? Tall : 0.) + Roll * V);
			};
			static constexpr double Round[5][2] = {{1., -1.}, {1., 1.}, {-1., 1.}, {-1., -1.}, {1., -1.}};
			auto Quad = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D)
			{
				const FCorner P[] = {{A, FVector::UpVector, 0., 0.}, {B, FVector::UpVector, 0., 0.}, {C, FVector::UpVector, 0., 0.}, {D, FVector::UpVector, 0., 0.}};
				S.Triangle(P[0], P[1], P[2], 1.);
				S.Triangle(P[0], P[2], P[3], 1.);
			};
			for (int32 I = 0; I < 4; ++I)
			{
				Quad(Corner(Round[I][0], Round[I][1], false), Corner(Round[I + 1][0], Round[I + 1][1], false),
					Corner(Round[I + 1][0], Round[I + 1][1], true), Corner(Round[I][0], Round[I][1], true));
			}
			if (bCap) Quad(Corner(1., -1., true), Corner(1., 1., true), Corner(-1., 1., true), Corner(-1., -1., true));
		}

		/** Island or stepping stone: a flat top, and below it a pillar or a hanging root of rock */
		void Island(const FDuckRegion::FDeck& Deck)
		{
			const bool bStone = Deck.Kind == FDuckRegion::EDeck::Stone;
			const int32 Turns = bStone ? 12 : 30;
			const FVector2D Seed(Deck.A.X * .0021, Deck.A.Y * .0021);
			auto Around = [&](int32 V) { return FVector2D(1., 0.).GetRotated(360. * (V % Turns) / Turns); };
			auto Rim = [&](int32 V) { return Deck.Half * (1.09 + .07 * FMath::PerlinNoise2D(Around(V) * (bStone ? .8 : 2.3) + Seed)) + 12.; };
			const double Tops[] = {0., .45, .8, 1.};
			Sheet(Out[bStone ? Path : Top], 3, Turns, .3, [&](int32 U, int32 V)
			{
				return FVector(FVector2D(Deck.A) + Around(V) * Rim(V) * Tops[U], Deck.A.Z);
			});
			TArray<FVector2D> Steps;	// share of the rim, and height below it
			if (Deck.Foot > 0.)
			{
				const double Wide = Deck.Foot / Deck.Half, Tall = Deck.A.Z - Ground(FVector2D(Deck.A)) + 260.;
				Steps = {{1., 0.}, {1., 90.}, {.8, 300.}, {Wide * 1.12, 560.}, {Wide * .86, Tall * .6}, {Wide, Tall * .82}, {Wide * 1.25, Tall}};
				if (Tall < 900.) Steps = {{1., 0.}, {1., 90.}, {Wide * 1.1, Tall * .55}, {Wide * 1.2, Tall}};
			}
			else
			{
				const double Tall = bStone ? 190. : Deck.Half * 1.25 + 160.;
				Steps = {{1., 0.}, {.98, Tall * .13}, {.8, Tall * .36}, {.52, Tall * .66}, {.2, Tall}, {0., Tall * 1.12}};
			}
			Sheet(Out[bStone && Land.Chapter == 5 ? Masonry : Body], Steps.Num() - 1, Turns, .55, [&](int32 U, int32 V)
			{
				const double Break = U == 0 ? 1. : 1. + .24 * FMath::PerlinNoise2D(Around(V) * 1.9 + Seed + FVector2D(U * 3.7, U * 1.3));
				return FVector(FVector2D(Deck.A) + Around(V) * Rim(V) * Steps[U].X * Break, Deck.A.Z - Steps[U].Y);
			});
		}

		/** Everything a bridge shares: where a point across and below it lies */
		struct FLine
		{
			const FDuckRegion::FDeck& Deck;
			FVector2D Way, Right;
			double Length;
			explicit FLine(const FDuckRegion::FDeck& In) : Deck(In), Way(FVector2D(In.B - In.A).GetSafeNormal()), Right(-Way.Y, Way.X), Length(FVector::Dist2D(In.A, In.B)) {}
			FVector At(double S, double Across, double Lift = 0.) const
			{
				const double T = S / Length;
				return FVector(FMath::Lerp(FVector2D(Deck.A), FVector2D(Deck.B), T) + Right * Across, Deck.HeightAt(T) + Lift);
			}
		};

		void RockArch(const FDuckRegion::FDeck& Deck)
		{
			const FLine Line(Deck);
			const int32 Rows = FMath::Clamp(FMath::CeilToInt32(Line.Length / 170.), 6, 60);
			auto Away = [&](int32 U) { return FMath::Abs(2. * U / Rows - 1.); };	// 1 at the ends
			auto Wide = [&](int32 U, double Side) { return Deck.Half + 60. + 230. * FMath::Pow(Away(U), 5.) + 45. * FMath::PerlinNoise2D(FVector2D(U * .37 + Side * 9.3, Deck.A.X * .001)); };
			Sheet(Out[Top], Rows, 4, .15, [&](int32 U, int32 V)
			{
				const double Side = V / 2. - 1.;
				return Line.At(Line.Length * U / Rows, Side * Wide(U, FMath::Sign(Side)), FMath::Abs(Side) > .9 ? -9. : 0.);
			});
			Sheet(Out[Body], Rows, 8, .55, [&](int32 U, int32 V)
			{
				const double Angle = UE_DOUBLE_PI * V / 8.;
				const double Thick = 130. + 480. * FMath::Pow(Away(U), 2.6) + 70. * FMath::PerlinNoise2D(FVector2D(U * .31, V * .6 + Deck.A.Y * .001));
				return Line.At(Line.Length * U / Rows, FMath::Cos(Angle) * Wide(U, FMath::Cos(Angle)), -9. - Thick * FMath::Pow(FMath::Sin(Angle), .7));
			});
		}

		/** A stretch of land left standing across a gorge: grass over thick broken rock, and the belly springs from both walls */
		void LandBridge(const FDuckRegion::FDeck& Deck)
		{
			const FLine Line(Deck);
			const int32 Rows = FMath::Clamp(FMath::CeilToInt32(Line.Length / 120.), 10, 60);
			const FVector2D Own(Deck.A.X * .0017, Deck.A.Y * .0017);
			auto Away = [&](int32 U) { return FMath::Abs(2. * U / Rows - 1.); };	// 1 at the ends
			auto Wide = [&](int32 U, double Side)
			{
				// The roof of a cave stays inside its block, anything else spreads onto the rim
				const double Spread = Deck.bLevel ? -FMath::Max(0., .2 * Deck.Half - 90.) * FMath::Pow(Away(U), 1.5) : 420. * FMath::Pow(Away(U), 2.4);
				return Deck.Half + 95. + Spread + 75. * FMath::PerlinNoise2D(FVector2D(U * .23 + Side * 9.3, 0.) + Own) + 40. * FMath::PerlinNoise2D(FVector2D(U * .71, Side * 5.1) + Own);
			};
			// The shoulders lean into the land instead of sticking out over it
			auto Lean = [&](int32 U, double Side) { return 190. * FMath::Pow(Away(U), 2.4) * FMath::Clamp((FMath::Abs(Side) - .75) / .25, 0., 1.); };
			// Level as far as anyone is promised a floor, then it rounds off
			static constexpr double Across[] = {-1., -.9, -.75, -.4, 0., .4, .75, .9, 1.};
			auto Top = [&](int32 U, int32 V)
			{
				const double Off = FMath::Abs(Across[V]), Edge = Wide(U, FMath::Sign(Across[V]));
				const double Floor = Deck.bLevel ? FMath::Min(Deck.Half, Edge - 60.) : Deck.Half;
				const double Reach = Off <= .75 ? Off / .75 * Floor : FMath::Lerp(Floor, Edge, (Off - .75) / .25);
				const double Sag = (Off <= .75 ? 0. : Off < .95 ? 16. : 62.) + Lean(U, Off);
				// Both ends dive under the turf
				if (U == 0 || U == Rows)
				{
					FVector Under = Line.At(U ? Line.Length + 180. : -180., FMath::Sign(Across[V]) * Reach, -45. - Sag);
					Under.Z = FMath::Min(Under.Z, Ground(FVector2D(Under)) - 40.);
					return Under;
				}
				return Line.At(Line.Length * FMath::Clamp((U - 1.) / (Rows - 2.), 0., 1.), FMath::Sign(Across[V]) * Reach, -Sag);
			};
			Sheet(Out[DuckDeck::Top], Rows, 8, .1, Top);
			constexpr int32 Ribs = 12;
			Sheet(Out[Body], Rows, Ribs, .6, [&](int32 U, int32 V)
			{
				const double Angle = UE_DOUBLE_PI * V / Ribs, C = FMath::Cos(Angle);
				const double Rough = FMath::Min(1.15, 1. + .3 * FMath::PerlinNoise2D(FVector2D(U * .37, V * .55) + Own) + .16 * FMath::PerlinNoise2D(FVector2D(U * .9, V * 1.3) - Own));
				const double Thick = (270. + 900. * FMath::Pow(Away(U), 1.9)) * Rough;
				const double Bulge = V == 0 || V == Ribs ? 1. : 1. + .1 * FMath::Sin(Angle * 2.) * FMath::Sign(C);
				return Line.At(Line.Length * U / Rows, C * Wide(U, FMath::Sign(C)) * Bulge, -62. - Lean(U, C) - Thick * FMath::Pow(FMath::Sin(Angle), .62));
			});
		}

		/** A slab of rock that sticks out of a cliff, thick where it grows from the hill and thin at the tip */
		void Shelf(const FDuckRegion::FDeck& Deck)
		{
			const FLine Line(Deck);
			constexpr int32 Rows = 14, Ribs = 12;
			const FVector2D Own(Deck.B.X * .0017, Deck.B.Y * .0017);
			// Past the promised floor the tip rounds off within two steps
			auto Run = [&](int32 U) { return U == 0 ? -80. : U <= 10 ? Line.Length * (U - 1.) / 9. : Line.Length + 210. * FMath::Sin((U - 10) / 4. * UE_DOUBLE_HALF_PI); };
			auto Wide = [&](int32 U, double Side)
			{
				const double Tip = U <= 10 ? 1. : FMath::Sqrt(FMath::Max(0., 1. - FMath::Square((U - 10) / 4.)));
				return (Deck.Half + 85. + 110. * FMath::PerlinNoise2D(FVector2D(U * .33 + Side * 7.1, 0.) + Own) + 200. * FMath::Square(FMath::Max(0., 1. - U / 9.))) * FMath::Lerp(.22, 1., Tip);
			};
			static constexpr double Across[] = {-1., -.88, -.5, 0., .5, .88, 1.};
			Sheet(Out[DuckDeck::Top], Rows, 6, .1, [&](int32 U, int32 V)
			{
				const double Sag = U == 0 || U == Rows || FMath::Abs(Across[V]) > .95 ? 46. : 0.;
				return Line.At(Run(U), Across[V] * Wide(U, FMath::Sign(Across[V])), -Sag);
			});
			Sheet(Out[Body], Rows, Ribs, .65, [&](int32 U, int32 V)
			{
				const double Angle = UE_DOUBLE_PI * V / Ribs, C = FMath::Cos(Angle), T = FMath::Min(1., U / 11.);
				const double Rough = 1. + .55 * FMath::PerlinNoise2D(FVector2D(U * .41, V * .6) + Own);
				const double Thick = U == Rows ? 0. : FMath::Lerp(230., 900., FMath::Pow(1. - T, 1.25)) * Rough;
				return Line.At(Run(U), C * Wide(U, FMath::Sign(C)), -46. - Thick * FMath::Pow(FMath::Sin(Angle), .55));
			});
		}

		/** Walls, belly and rim of a stone bridge around a floor. Soffit is the thickness at a distance. */
		void Vault(const FDuckRegion::FDeck& Deck, FSurface& Floor, double Lip, TFunctionRef<double(double)> Soffit)
		{
			const FLine Line(Deck);
			const int32 Rows = FMath::Clamp(FMath::CeilToInt32(Line.Length / 95.), 6, 110);
			const double In = Deck.Half, Edge = In + 60.;
			Sheet(Floor, Rows, 2, 0., [&](int32 U, int32 V) { return Line.At(Line.Length * U / Rows, (V - 1.) * In); });
			const FVector2D Ring[] = {{In, 0.}, {In, Lip}, {Edge, Lip}, {Edge, -1.}, {-Edge, -1.}, {-Edge, Lip}, {-In, Lip}, {-In, 0.}};
			Sheet(Out[Masonry], Rows, 7, 1., [&](int32 U, int32 V)
			{
				const double S = Line.Length * U / Rows;
				return Line.At(S, Ring[V].X, Ring[V].Y < 0. ? -Soffit(S) : Ring[V].Y);
			});
		}

		void Aqueduct(const FDuckRegion::FDeck& Deck)
		{
			const FLine Line(Deck);
			constexpr double PierHalf = 125.;
			TArray<double> Piers = {-PierHalf};
			const int32 Spans = FMath::Max(1, FMath::RoundToInt32(Line.Length / 1150.));
			for (int32 I = 1; I < Spans; ++I)
			{
				// A road passes under a wider arch
				const FVector At = Line.At(Line.Length * I / Spans, 0.);
				const FVector2D XY(At);
				if (Land.Sample(Land.Road, XY) < 800.f || At.Z - Ground(XY) < 260.) continue;
				// So does the way up a hill
				bool bClimb = Land.HillPart(XY) == FDuckRegion::EHillPart::Road;
				for (int32 Q = 0; Q < 8; ++Q) bClimb |= Land.HillPart(XY + FVector2D(420., 0.).GetRotated(45. * Q)) == FDuckRegion::EHillPart::Road;
				if (bClimb) continue;
				Piers.Add(Line.Length * I / Spans);
			}
			Piers.Add(Line.Length + PierHalf);
			auto Rise = [&](int32 I) { return FMath::Min(560., .4 * (Piers[I + 1] - Piers[I])); };
			auto Soffit = [&](double S)
			{
				int32 I = 0;
				while (I + 2 < Piers.Num() && S > Piers[I + 1]) ++I;
				const double A = Piers[I] + PierHalf, B = Piers[I + 1] - PierHalf;
				const double Q = FMath::Clamp((2. * S - A - B) / (B - A), -1., 1.);
				return 150. + Rise(I) * (1. - FMath::Sqrt(1. - Q * Q));
			};
			Vault(Deck, Out[Path], 42., Soffit);
			for (int32 I = 1; I + 1 < Piers.Num(); ++I)
			{
				const FVector Head = Line.At(Piers[I], 0., -130.);
				const double Foot = Ground(FVector2D(Head)) - 220., Tall = Head.Z - Foot;
				Block(Out[Masonry], FVector(FVector2D(Head), Foot), Line.Way, PierHalf * 2. + 60., 2. * Deck.Half + 200., Tall, .82, false);
				Block(Out[Masonry], FVector(FVector2D(Head), Foot), Line.Way, PierHalf * 2. + 190., 2. * Deck.Half + 330., 330., .93);
			}
		}

		void Rampart(const FDuckRegion::FDeck& Deck)
		{
			const FLine Line(Deck);
			Vault(Deck, Out[Top], 8., [&](double S) { return 150. + 520. * FMath::Pow(FMath::Abs(2. * S / Line.Length - 1.), 3.); });
			const int32 Teeth = FMath::FloorToInt32(Line.Length / 270.);
			for (int32 I = 0; I < Teeth; ++I)
			{
				for (const double Side : {-1., 1.}) Block(Out[Masonry], Line.At(Line.Length * (I + .5) / Teeth, Side * (Deck.Half + 32.), 4.), Line.Way, 130., 56., 96., .94);
			}
		}

		/** Stone slabs between two chains */
		void Slabs(const FDuckRegion::FDeck& Deck, TArray<FTransform> (&Chain)[2])
		{
			const FLine Line(Deck);
			// Every slab lies flat: short ones where it climbs, so that none is too high a step
			const double Climb = (FMath::Abs(Deck.B.Z - Deck.A.Z) + 4. * FMath::Abs(Deck.Bow)) / (Line.Length * (1. - Deck.FlatA - Deck.FlatB));
			const int32 Rows = FMath::Max(2, FMath::CeilToInt32(Line.Length / FMath::Min(165., 30. / FMath::Max(Climb, .01))));
			for (int32 I = 0; I < Rows; ++I)
			{
				const double Loose = FMath::PerlinNoise2D(FVector2D(I * .73, Deck.A.X * .003));
				Block(Out[Masonry], Line.At(Line.Length * (I + .5) / Rows, Loose * 26., -42. + 5. * Loose), Line.Way, Line.Length / Rows - 9., 2. * Deck.Half + 70., 42., .97, true, 6. * Loose);
			}
			// The slabs hang close together, so nobody falls through between them
			const int32 Links = FMath::Max(2, FMath::RoundToInt32(Line.Length / ChainPitch));
			for (const double Side : {-1., 1.})
			{
				for (int32 I = -1; I <= Links; ++I)
				{
					const double S = Line.Length * (I + .5) / Links;
					const FVector At = Line.At(S, Side * (Deck.Half + 92.), -26.), Ahead = Line.At(S + 40., Side * (Deck.Half + 92.), -26.);
					const FQuat Along = (Ahead - At).Rotation().Quaternion();
					// Nobody bumps into the ones in the air
					// A link is as long as a man, and the ground may rise beside its middle
					double Highest = Ground(FVector2D(At));
					for (int32 Turn = 0; Turn < 8; ++Turn) Highest = FMath::Max(Highest, Ground(FVector2D(At) + FVector2D(150., 0.).GetRotated(Turn * 45.)));
					// Where the slabs still lie on the ground people step onto them from the side as well
					if (At.Z - Highest < 95.) continue;
					const bool bLow = At.Z - Highest < 290.;
					Chain[bLow].Emplace(Along * FQuat(FVector::XAxisVector, FMath::DegreesToRadians(I % 2 ? 52. : -38.)), At, FVector(1.));
				}
			}
		}
		static constexpr double ChainPitch = 208.;
	};

	const TCHAR* MasonryMaterial(int32 Chapter)
	{
		static constexpr const TCHAR* Paths[] = {TEXT("/Game/Duck/Materials/Highlands/MI_Ashlar.MI_Ashlar"), TEXT("/Game/Duck/Materials/Campaign/MI_FrostStone.MI_FrostStone"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MoonSlate.MI_MoonSlate"), TEXT("/Game/Duck/Materials/Campaign/MI_CalderaBasalt.MI_CalderaBasalt"),
			TEXT("/Game/Duck/Materials/Campaign/MI_SpireWall.MI_SpireWall")};
		return Paths[FMath::Clamp(Chapter, 1, 5) - 1];
	}
}

void ADuckWorldBuilder::BuildDecks(int32 Seed)
{
	using namespace DuckDeck;
	const bool bVisual = GetNetMode() != NM_DedicatedServer;
	FBuilder Build{*Region};
	TArray<FTransform> Chain[2];	// in the air, and within reach of the ground
	for (const FDuckRegion::FDeck& Deck : Region->Decks)
	{
		switch (Deck.Kind)
		{
		case FDuckRegion::EDeck::Arch: Build.RockArch(Deck); break;
		case FDuckRegion::EDeck::Land: Build.LandBridge(Deck); break;
		case FDuckRegion::EDeck::Shelf: Build.Shelf(Deck); break;
		case FDuckRegion::EDeck::Aqueduct: Build.Aqueduct(Deck); break;
		case FDuckRegion::EDeck::Chain: Build.Slabs(Deck, Chain); break;
		case FDuckRegion::EDeck::Rampart: Build.Rampart(Deck); break;
		default: Build.Island(Deck); break;
		}
	}
	DeckMesh = AddLandscape(*FString::Printf(TEXT("Decks_%d_%d"), Chapter, Seed));
	for (int32 I = 0; I < Num; ++I)
	{
		if (Build.Out[I].Vertices.IsEmpty()) continue;
		Build.Out[I].Emit(DeckMesh, I, true);
		if (!bVisual) continue;
		// The same rock and grass as the land below, with the same grain
		UMaterialInterface* Material = I == Masonry ? LoadOptionalMaterial(MasonryMaterial(Chapter)) : nullptr;
		if (!Material) Material = LandscapeMesh->GetMaterial(I == Top ? Ground : I == Path ? Lane : Rock);
		DeckMesh->SetMaterial(I, Material);
	}
	for (const bool bLow : {true, false})
	{
		if (Chain[bLow].IsEmpty() || (!bLow && !bVisual)) continue;
		if (auto* Links = CreateChapterISM(*FString::Printf(TEXT("ChVista_%d_%d_%s"), Chapter, Seed, bLow ? TEXT("ChainFoot") : TEXT("Chain")), TEXT("/Game/Duck/Meshes/SM_ChainLink.SM_ChainLink"), nullptr, bLow, true, true))
			Links->AddInstances(Chain[bLow], false, true, false);
	}
	if (!bVisual) return;
	TArray<FTransform> Plates;
	for (const FDuckJumpPad& Pad : Region->Pads)
	{
		FVector Normal;
		float Z;
		Region->SampleGround(FVector2D(Pad.From), Z, Normal);
		const FQuat Lean = FQuat::FindBetweenNormals(FVector::UpVector, Normal);
		Plates.Emplace(Lean * FQuat(FVector::UpVector, FVector(Pad.To - Pad.From).Rotation().Quaternion().Euler().Z * UE_DOUBLE_PI / 180.), Pad.From - FVector(0., 0., 4.), FVector(1.));
	}
	if (Plates.Num())
	{
		if (auto* Mesh = CreateChapterISM(*FString::Printf(TEXT("ChVista_%d_%d_Pads"), Chapter, Seed), TEXT("/Game/Duck/Meshes/SM_JumpPad.SM_JumpPad"), TEXT("/Game/Duck/Meshes/SM_LootPedestal.SM_LootPedestal"), false, true, true))
			Mesh->AddInstances(Plates, false, true, false);
	}
}
