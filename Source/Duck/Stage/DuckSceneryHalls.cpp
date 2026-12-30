#include "Stage/DuckDresser.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Stage/DuckRock.h"
#include "Stage/DuckWorldBuilder.h"

/*
 * What a land of rock has beyond open country: lamps along every road, over the land and under it, a pair of lights where
 * one goes underground, and in each great hall its own light, columns, teeth and things as big as the room allows.
 */
namespace DuckHalls
{
	using namespace DuckDressing;

	struct FPiece
	{
		const TCHAR* Tag;
		const TCHAR* Mesh;
		double Low, High;		// how tall, in metres
		double Foot;			// what is solid near the ground, as a share of half its width
		double Each;			// one for so many square metres
		int32 Most;				// in one hall
		bool bWall;				// leans on a wall instead of standing free
		bool bSolid;
	};

	TConstArrayView<FPiece> Pieces(int32 Chapter)
	{
		static const FPiece Highlands[] = {
			{TEXT("HallMushroom"), TEXT("SM_VfxMushroomCluster"), .5, 1.1, 0., 70., 24, true, false},
			{TEXT("HallStone"), TEXT("SM_StandingStone"), 4., 7., .9, 900., 3, false, true},
			{TEXT("HallRock"), TEXT("SM_CragPeak"), 2.5, 6., .85, 260., 8, true, true},
			{TEXT("HallRing"), TEXT("SM_ToadstoolRing"), .5, .8, 0., 300., 6, false, false},
			{TEXT("HallFern"), TEXT("SM_FernClump"), .7, 1.2, 0., 45., 40, true, false},
		};
		static const FPiece Mire[] = {
			{TEXT("HallBoat"), TEXT("SM_FrozenBoat"), 3., 4., .9, 2200., 1, false, true},
			{TEXT("HallSpire"), TEXT("SM_GlacierSpire"), 4., 10., .85, 190., 10, true, true},
			{TEXT("HallShards"), TEXT("SM_IceShards"), 2.5, 5.5, .85, 330., 6, false, true},
			{TEXT("HallFloe"), TEXT("SM_IceShards"), .6, 1.1, 0., 110., 14, true, false},
		};
		static const FPiece Cliffs[] = {
			{TEXT("HallCrystal"), TEXT("SM_MoonCrystals"), 3., 7.5, .85, 240., 8, true, true},
			{TEXT("HallColumn"), TEXT("SM_MoonColumnBroken"), 4., 6., 1., 500., 4, false, true},
			{TEXT("HallShard"), TEXT("SM_MoonCrystals"), .5, 1.1, 0., 90., 18, false, false},
		};
		static const FPiece Caldera[] = {
			{TEXT("HallRibs"), TEXT("SM_BeastRibs"), 6., 8., 1., 2400., 1, false, true},
			{TEXT("HallBasalt"), TEXT("SM_BasaltCluster"), 4., 10., .95, 230., 9, true, true},
			{TEXT("HallObsidian"), TEXT("SM_ObsidianShards"), 2., 4.5, .85, 330., 6, false, true},
			{TEXT("HallVent"), TEXT("SM_VolcanicVent"), 1., 1.8, 1., 500., 4, false, true},
		};
		static const FPiece Spire[] = {
			{TEXT("HallStatue"), TEXT("SM_SpireStatue"), 4.5, 6., 1.05, 420., 4, true, true},
			{TEXT("HallRoot"), TEXT("SM_SanctumGnarledRoot"), 3.5, 6., .7, 480., 4, true, true},
			{TEXT("HallFallen"), TEXT("SM_RuinColumnFallen"), .9, 1.2, 1., 500., 3, false, true},
			{TEXT("HallCrates"), TEXT("SM_SpireCrates"), 1.2, 1.8, 1., 420., 4, true, true},
		};
		switch (Chapter)
		{
		case 1: return Highlands;
		case 2: return Mire;
		case 3: return Cliffs;
		case 4: return Caldera;
		default: return Spire;
		}
	}

	/** One or two things on a map that are bigger than houses: seen from everywhere, and remembered */
	struct FGiant
	{
		const TCHAR* Tag;
		const TCHAR* Mesh;
		double Low, High;		// how tall, in metres
		double Foot;			// what is solid near the ground, as a share of half its width
		double Sunk;			// share of its height that is below ground
		double Lean;			// degrees
		int32 Num;
		bool bLake;				// out on the ice
	};

	TConstArrayView<FGiant> Giants(int32 Chapter)
	{
		static const FGiant Highlands[] = {
			{TEXT("GiantStone"), TEXT("SM_StandingStone"), 19., 27., .9, .1, 7., 3, false},
		};
		static const FGiant Mire[] = {
			{TEXT("GiantBoat"), TEXT("SM_FrozenBoat"), 13., 16., .8, .2, 13., 1, true},
			{TEXT("GiantIce"), TEXT("SM_GlacierSpire"), 24., 34., .85, .08, 8., 2, false},
		};
		static const FGiant Cliffs[] = {
			{TEXT("GiantCrystal"), TEXT("SM_MoonCrystals"), 14., 20., .85, .1, 6., 3, false},
		};
		static const FGiant Caldera[] = {
			{TEXT("GiantRibs"), TEXT("SM_BeastRibs"), 19., 26., .62, .14, 5., 2, false},
		};
		static const FGiant Spire[] = {
			{TEXT("GiantStatue"), TEXT("SM_SpireStatue"), 24., 32., 1.05, .01, 0., 3, false},
		};
		switch (Chapter)
		{
		case 1: return Highlands;
		case 2: return Mire;
		case 3: return Cliffs;
		case 4: return Caldera;
		default: return Spire;
		}
	}

	/** What is taken below ground, where one hall can lie under another */
	struct FTaken
	{
		TArray<FVector4> All;
		bool IsFree(const FVector& P, double R) const
		{
			return !All.ContainsByPredicate([&](const FVector4& T) { return FMath::Abs(T.Z - P.Z) < 700. && FVector2D::DistSquared(FVector2D(T.X, T.Y), FVector2D(P)) < FMath::Square(R + T.W); });
		}
		void Take(const FVector& P, double R) { All.Emplace(P.X, P.Y, P.Z, R); }
	};
}

void ADuckWorldBuilder::DressGiants(DuckDressing::FDresser& D, TConstArrayView<FVector> Busy)
{
	using namespace DuckHalls;
	const FDuckRegion& Land = D.Land;
	FRandomStream Rng(D.Seed ^ 0x4749414E);
	auto In = [&Rng](double A, double B) { return FMath::Lerp(A, B, double(Rng.FRand())); };
	TArray<FVector2D> Seen;
	for (const FGiant& Giant : Giants(Chapter))
	{
		FKind& Kind = D.Kind(Giant.Tag, Giant.Mesh);
		if (!Kind.Mesh || !Kind.Mesh->GetStaticMesh()) continue;
		const FBox Box = Kind.Mesh->GetStaticMesh()->GetBoundingBox();
		const FVector Size = Box.GetSize();
		for (int32 N = 0; N < Giant.Num; ++N)
		{
			const double Tall = In(Giant.Low, Giant.High) * 100., Yaw = In(0., 360.), Lean = Giant.Lean * In(.5, 1.), Roll = Giant.Lean * In(-1., 1.);
			// As big as the land allows
			for (const double Share : {1., .82, .66, .52})
			{
				const double Scale = Share * Tall / FMath::Max(1., Size.Z), Foot = .5 * FMath::Max(Size.X, Size.Y) * Scale * Giant.Foot;
				double Most = 0.;
				FSpot Best;
				for (int32 Try = 0; Try < 500; ++Try)
				{
					FVector2D XY;
					if (Giant.bLake)
					{
						if (Land.Rock->Lakes.IsEmpty()) break;
						const FDuckRock::FHall& Lake = Land.Rock->Lakes[Rng.RandRange(0, Land.Rock->Lakes.Num() - 1)];
						const double Out = Lake.Radius * 90. * FMath::Sqrt(In(0., 1.));
						XY = FVector2D(Lake.At) * 100. + FVector2D(Out, 0.).GetRotated(In(0., 360.));
					}
					else
					{
						FVector Feet;
						if (!Land.PickFloor(Rng, Feet) || Land.IsRoofed(Feet)) continue;
						XY = FVector2D(Feet);
					}
					const FSpot S = D.Probe(XY);
					const double Free = FMath::Min(S.Margin, S.Road);
					if (Free <= Most || S.N.Z < .9 || S.Margin < Foot + 250. || S.Hub < 1200. + Foot || S.Road < 440. + .5 * FMath::Max(Size.X, Size.Y) * Scale || D.InView(XY, 200. + Foot) || !D.Room.IsFree(XY, Foot + 150.) || !D.IsFirm(S.P, Foot, .22 * Foot + 60.)) continue;
					if (Seen.ContainsByPredicate([&](const FVector2D& P) { return FVector2D::Distance(P, XY) < 6500.; })) continue;
					if (Busy.ContainsByPredicate([&](const FVector& P) { return FVector2D::Distance(FVector2D(P), XY) < Foot + 500.; })) continue;
					Most = Free;
					Best = S;
				}
				if (Most <= 0.) continue;
				const FVector2D XY(Best.P);
				Seen.Add(XY);
				D.Room.Take(XY, Foot + 200.);
				Kind.Add(Best.P + FDresser::Sink(Best.N, .5 * Foot) - FVector::UpVector * (Box.Min.Z * Scale + Giant.Sunk * Size.Z * Scale), FRotator(Lean, Yaw, Roll), FVector(Scale));
				break;
			}
		}
	}
}

void ADuckWorldBuilder::DressRock(DuckDressing::FDresser& D, const FLinearColor& Glow)
{
	using namespace DuckHalls;
	const FDuckRegion& Land = D.Land;
	const FDuckRock& Rock = *Land.Rock;
	const bool bWoods = Chapter <= 2, bCity = Chapter == 5;
	const FVector Up = FVector::UpVector;
	FRandomStream Rng(D.Seed ^ 0x48414C4C);
	auto In = [&Rng](double A, double B) { return FMath::Lerp(A, B, double(Rng.FRand())); };
	FKind& Lamp = D.Kind(TEXT("Lamp"), TEXT("SM_Votive"));
	int32 Lights = 0;
	auto Light = [&](const FVector& At, double Reach, double Strength)
	{
		AddChapterPointLight(*FString::Printf(TEXT("HallLight_%d_%d_%d"), Chapter, D.Seed, Lights++), At, Glow, float(Strength * 52000. * FMath::Square(Reach / 2300.)), float(Reach));
	};
	auto Floor = [&](const FVector& Near, FVector& Feet, FVector& Normal)
	{
		float Z;
		if (!Land.SampleNear(Near, Z, Normal)) return false;
		Feet = FVector(FVector2D(Near), Z);
		return true;
	};
	/** Metres to the closest stone, this far above the floor */
	auto Room = [&](const FVector& Feet, double Above) { return Rock.Solid(Feet * .01 + Up * Above); };
	/** No part of a foot this wide hangs over an edge */
	auto IsEven = [&](const FVector& Feet, double Radius)
	{
		for (int32 I = 0; I < 8; ++I)
		{
			float Z;
			FVector N;
			if (!Land.SampleNear(Feet + FVector(Radius, 0., 0.).RotateAngleAxis(45. * I, FVector::UpVector), Z, N) || Feet.Z - Z > 40. + .35 * Radius) return false;
		}
		return true;
	};
	const double Lane = Chapter == 3 ? 345. : 435.;	// from the middle of a road to whatever stands beside it
	auto BoxOf = [](const FKind& Kind) { return Kind.Mesh && Kind.Mesh->GetStaticMesh() ? Kind.Mesh->GetStaticMesh()->GetBoundingBox() : FBox(FVector(-50.), FVector(50.)); };

	FTaken Taken;
	for (const FDuckRegion::FPerch& Perch : Land.Perches) Taken.Take(Perch.At, 380.);
	for (const FDuckJumpPad& Pad : Land.Pads)
	{
		Taken.Take(Pad.From, 420.);
		Taken.Take(Pad.To, 420.);
	}

	if (Rock.Trunk > 0.) Taken.Take(GreatTreeLocation, 1300.);

	// --- Lamps along every road, so none looks like the right one ---
	const double LampSize = bWoods ? 1. : .76;
	for (const FDuckRock::FWay& Way : Rock.Ways)
	{
		double Next = In(9., 20.), Along = 0.;
		int32 Hand = Rng.RandRange(0, 1);
		bool bUnder = Way.Line.Num() && Land.IsRoofed(Way.Line[0] * 100.);
		for (int32 I = 1; I < Way.Line.Num(); ++I)
		{
			const FVector A = Way.Line[I - 1], B = Way.Line[I];
			const FVector2D Ahead = FVector2D(B - A).GetSafeNormal(), Side(-Ahead.Y, Ahead.X);
			Along += FVector2D::Distance(FVector2D(A), FVector2D(B));
			auto Put = [&](double Turn, double Size)
			{
				for (const double Out : {Way.Half + 1., Way.Half + 2.2, Way.Half - .4})
				{
					FVector Feet, N;
					const FVector2D XY = (FVector2D(B) + Side * Turn * Out) * 100.;
					if (!Floor(FVector(XY, B.Z * 100. + 60.), Feet, N) || FMath::Abs(Feet.Z - B.Z * 100.) > 130. || N.Z < .8 || Room(Feet, 2.) < .8 || !IsEven(Feet, 85. * Size)) continue;
					const bool bRoofed = Land.IsRoofed(Feet);
					if (Land.RoadAt(Feet) < 230. || !Taken.IsFree(Feet, 150.)) continue;
					if (!bRoofed && (D.InView(XY, 0.) || Land.Sample(Land.Margin, XY) < 60. || !D.Room.Claim(XY, 150.))) continue;
					Taken.Take(Feet, 150.);
					Lamp.Add(Feet - Up * 10., FVector(-Side * Turn, 0.).Rotation().Yaw, Size);
					return true;
				}
				return false;
			};
			const bool bRoofed = Land.IsRoofed(B * 100.);
			if (bRoofed != bUnder)
			{
				// Where it goes underground: a light on both sides, to be seen from afar
				bUnder = bRoofed;
				Put(-1., LampSize * 1.35);
				Put(1., LampSize * 1.35);
				if (Along > 4. && Along < Way.Length - 4.) Light(B * 100. + Up * 420., 1700., 1.2);
				Next = Along + In(10., 15.);
			}
			else if (Along >= Next)
			{
				if (!Put(Hand ? 1. : -1., LampSize)) Put(Hand ? -1. : 1., LampSize);
				Hand = !Hand;
				Next = Along + (bRoofed ? In(12., 17.) : In(17., 25.));
			}
		}
	}

	// --- Columns that carry the city ---
	if (Rock.Posts.Num())
	{
		FKind& Column = D.Kind(TEXT("HallPillar"), TEXT("SM_SanctumColossusPillar"), true, TEXT("SM_RuinPillar"));
		const FBox Box = BoxOf(Column);
		const FVector Size = Box.GetSize();
		for (const TPair<FVector, double>& Post : Rock.Posts)
		{
			FVector Feet, N;
			if (!Floor(Post.Key * 100. + Up * 60., Feet, N) || FMath::Abs(Feet.Z - Post.Key.Z * 100.) > 80.) continue;
			const double Tall = Land.Headroom(Feet);
			const double Wide = FMath::Clamp(.24 * Tall, 210., 340.);
			if (Tall > Post.Value * 100. + 250. || Land.RoadAt(Feet) < .5 * Wide + Lane || Room(Feet, 3.) < .5 * Wide / 100. + .6 || !Taken.IsFree(Feet, .5 * Wide + 60.)) continue;
			Taken.Take(Feet, .5 * Wide + 120.);
			const double Scale = Wide / FMath::Max(1., FMath::Max(Size.X, Size.Y)), Stretch = (Tall + 90.) / FMath::Max(1., Size.Z);
			Column.Add(Feet - Up * (Box.Min.Z * Stretch + 30.), FRotator(0., 90. * Rng.RandRange(0, 3), 0.), FVector(Scale, Scale, Stretch));
		}
	}

	// --- The halls ---
	FKind& Tooth = D.Kind(TEXT("HighCrag"), TEXT("SM_CragPeak"));
	FKind* Chandelier = bCity ? &D.Kind(TEXT("HallChandelier"), TEXT("SM_SanctumChandelier"), false) : nullptr;
	for (const FDuckRock::FHall& Hall : Rock.Halls)
	{
		const double Area = UE_DOUBLE_PI * FMath::Square(Hall.Radius);
		auto Somewhere = [&](FVector& Feet, FVector& N)
		{
			const double Turn = In(0., 360.), Out = Hall.Radius * 1.12 * FMath::Sqrt(In(0., 1.));
			const FVector2D XY = (FVector2D(Hall.At) + FVector2D(Out, 0.).GetRotated(Turn)) * 100.;
			return Floor(FVector(XY, Hall.At.Z * 100. + 120.), Feet, N) && FMath::Abs(Feet.Z - Hall.At.Z * 100.) < 40. * Hall.Height + 100. && N.Z > .8 && Land.IsReachable(Feet);
		};
		const int32 Num = Hall.Radius < 13. ? 1 : Hall.Radius < 21. ? 2 : Hall.Radius < 32. ? 3 : 4;
		const double First = In(0., 360.);
		for (int32 I = 0; I < Num; ++I)
		{
			const FVector2D XY = (FVector2D(Hall.At) + FVector2D(Num > 1 ? .5 * Hall.Radius : 0., 0.).GetRotated(First + 360. * I / Num)) * 100.;
			FVector Feet, N;
			if (!Floor(FVector(XY, Hall.At.Z * 100. + 120.), Feet, N)) continue;
			const double Tall = FMath::Min(Land.Headroom(Feet), Hall.Height * 100.);
			Light(Feet + Up * FMath::Clamp(.55 * Tall, 350., 1100.), FMath::Clamp(Hall.Radius * 140., 2200., 4000.), bCity ? 1.3 : 1.9);
			if (Chandelier && Land.IsRoofed(Feet) && Tall > 700.)
			{
				const FBox Box = BoxOf(*Chandelier);
				const double Scale = FMath::Clamp(.3 * Tall, 230., 420.) / FMath::Max(1., Box.GetSize().Z);
				Chandelier->Add(Feet + Up * (Land.Headroom(Feet) + 20. - Box.Max.Z * Scale), First, Scale);
			}
		}
		for (const FPiece& Piece : Pieces(Chapter))
		{
			FKind& Kind = D.Kind(Piece.Tag, Piece.Mesh, Piece.bSolid);
			const FBox Box = BoxOf(Kind);
			const FVector Size = Box.GetSize();
			int32 Left = FMath::Min(Piece.Most, FMath::Max(Piece.Each > 1500. ? (Area > .6 * Piece.Each ? 1 : 0) : 1, FMath::RoundToInt32(Area / Piece.Each)));
			for (int32 Try = 0; Try < Left * 40 && Left > 0; ++Try)
			{
				FVector Feet, N;
				const bool bThere = Somewhere(Feet, N);
				const double Share = In(0., 1.), Yaw = In(0., 360.);
				if (!bThere) continue;
				// Small ones between the large
				const double Tall = FMath::Min(100. * FMath::Lerp(Piece.Low, Piece.High, Share * Share), .72 * Land.Headroom(Feet));
				const double Scale = Tall / FMath::Max(1., Size.Z), Foot = .5 * FMath::Max(Size.X, Size.Y) * Scale * Piece.Foot;
				if (Tall < 60. * Piece.Low) continue;
				if (Piece.bSolid)
				{
					const double Free = Room(Feet, 3.);
					if (Land.RoadAt(Feet) < Foot / Piece.Foot + Lane || !Taken.IsFree(Feet, Foot + (Piece.bWall ? 90. : 260.))) continue;
					if (Piece.bWall ? Free > 2.6 || Free < .4 : Room(Feet, 5.) < FMath::Min(4.6, .01 * Foot + 1.5)) continue;
					Taken.Take(Feet, Foot + (Piece.bWall ? 90. : 200.));
				}
				else if (!Taken.IsFree(Feet, 40.) || (Piece.bWall && Room(Feet, 3.) > 2.8)) continue;
				Kind.Add(Feet + FDresser::Sink(N, .6 * Foot) - Up * (Box.Min.Z * Scale + (bCity ? 6. : .06 * Tall)), Yaw, Scale);
				--Left;
			}
		}
		// Teeth hang from the ceiling, longer where there is more room below them
		for (int32 I = bCity ? 0 : FMath::Min(46, FMath::RoundToInt32(Area / 38.)); I > 0; --I)
		{
			FVector Feet, N;
			const bool bThere = Somewhere(Feet, N);
			const double Share = In(0., 1.), Yaw = In(0., 360.), Slim = In(.8, 1.7);
			if (!bThere || !Land.IsRoofed(Feet)) continue;
			const double Tall = Land.Headroom(Feet);
			const FBox Box = BoxOf(Tooth);
			const double Long = FMath::Min(FMath::Lerp(120., 700., Share * Share), Tall - 560.);
			if (Long < 90.) continue;
			const double Scale = Long / FMath::Max(1., Box.Max.Z), Wide = Scale / Slim;
			Tooth.Add(Feet + Up * (Tall + 70.), FRotator(180., Yaw, 0.), FVector(Wide, Wide, Scale));
		}
	}
}

/** Last look over everything solid on a land of rock: off the roads at its own height, nothing in the air, no gap that holds a big enemy */
void DuckScenery::TidyRock(DuckDressing::FDresser& D)
{
	using namespace DuckDressing;
	const FDuckRegion& Land = D.Land;
	const double Lane = D.Chapter == 3 ? 345. : 440.;
	struct FFoot { FVector P; double Radius; FKind* Kind; int32 Item; };
	TArray<FFoot> Rocks;
	int32 Off = 0, Sunk = 0;
	for (auto& [Tag, Kind] : D.Kinds)
	{
		if (!Kind->Mesh || !Kind->Mesh->GetStaticMesh() || Kind->Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
		const FString Name = Kind->Mesh->GetStaticMesh()->GetName();
		// Gates span their road, and what carries a roof was measured where it stands
		if (Name.EndsWith(TEXT("Gate")) || Name.EndsWith(TEXT("Arch")) || Tag == TEXT("Monument") || Tag == TEXT("Tower") || Tag == TEXT("Ring") || Tag == TEXT("HallPillar")) continue;
		const bool bLamp = Tag == TEXT("Lamp"), bTree = Name.Contains(TEXT("Tree")) || Name.Contains(TEXT("Pine")) || Name.Contains(TEXT("Maple"));
		const bool bRock = Name == TEXT("SM_CragPeak") || Name == TEXT("SM_IceShards") || Name == TEXT("SM_GlacierSpire") || Name == TEXT("SM_MoonCrystals") || Name == TEXT("SM_ObsidianShards") || Name == TEXT("SM_BasaltCluster");
		const FBox Box = Kind->Mesh->GetStaticMesh()->GetBoundingBox();
		const FVector Half = Box.GetExtent();
		for (int32 I = Kind->At.Num() - 1; I >= 0; --I)
		{
			FTransform& T = Kind->At[I];
			const double Upright = T.GetRotation().GetUpVector().Z;
			if (Upright < 0.) continue;	// hangs from a ceiling
			const FVector P = T.GetLocation(), Size = T.GetScale3D();
			const double Wide = bTree ? 55. * Size.X : Half.X * Size.X, Deep = bTree ? 55. * Size.Y : Half.Y * Size.Y;
			// The middle of a mesh is not always where it is held. The corners of its box count, not only a circle in it.
			const FVector2D Middle = bTree ? FVector2D::ZeroVector : FVector2D(Box.GetCenter()) * FVector2D(Size);
			auto Rim = [&](int32 K, double Share)
			{
				const FVector2D Side(K % 4 == 2 ? 0. : K > 2 && K < 6 ? -1. : 1., K % 4 == 0 ? 0. : K < 4 ? 1. : -1.);
				return P + T.GetRotation().RotateVector(FVector(Middle + Side * FVector2D(Wide, Deep) * Share, 0.));
			};
			float Z;
			FVector N;
			bool bKeep = Land.SampleNear(P, Z, N);
			if (bKeep && !bLamp)
			{
				const double Road = Land.RoadAt(FVector(P.X, P.Y, Z));
				bKeep = Road > Lane;
				for (int32 K = 0; K < 8 && bKeep && Road < Lane + Middle.Size() + FVector2D(Wide, Deep).Size(); ++K) bKeep = Land.RoadAt(FVector(FVector2D(Rim(K, 1.)), Z)) > Lane;
			}
			if (bKeep && Upright > .8)
			{
				const double Foot = T.TransformPosition(FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z)).Z;
				TArray<double, TInlineAllocator<8>> Gaps;
				for (int32 K = 0; K < 8; ++K)
				{
					float Below;
					if (Land.SampleNear(FVector(FVector2D(Rim(K, .8)), Z), Below, N)) Gaps.Add(Foot - Below);
				}
				Gaps.Sort();
				const double Gap = Gaps.Num() ? Gaps[Gaps.Num() * 3 / 4] : 0.;
				if (Gap > 30.)
				{
					// A little deeper into the ground, or not at all
					bKeep = Gap < FMath::Max(70., .16 * Box.GetSize().Z * Size.Z);
					T.SetLocation(P - FVector::UpVector * (Gap - 5.));
					Sunk += bKeep;
				}
			}
			if (!bKeep)
			{
				Kind->At.RemoveAt(I);
				++Off;
			}
		}
		for (int32 I = 0; I < Kind->At.Num() && bRock; ++I)
		{
			const FVector Size = Kind->At[I].GetScale3D();
			if (Kind->At[I].GetRotation().GetUpVector().Z > 0.) Rocks.Add({Kind->At[I].GetLocation(), .42 * (Half.X * Size.X + Half.Y * Size.Y), Kind.Get(), I});
		}
	}
	// The big ones are 184 wide. Between two rocks they pass, or there is no way in.
	TArray<bool> bGone;
	bGone.Init(false, Rocks.Num());
	for (int32 A = 0; A < Rocks.Num(); ++A)
	{
		for (int32 B = A + 1; B < Rocks.Num() && !bGone[A]; ++B)
		{
			if (bGone[B] || FMath::Abs(Rocks[A].P.Z - Rocks[B].P.Z) > 400.) continue;
			const double Gap = FVector::Dist2D(Rocks[A].P, Rocks[B].P) - Rocks[A].Radius - Rocks[B].Radius;
			if (Gap > 75. && Gap < 210.) bGone[Rocks[A].Radius < Rocks[B].Radius ? A : B] = true;
		}
	}
	int32 Tight = 0;
	for (int32 A = Rocks.Num() - 1; A >= 0; --A)
	{
		if (!bGone[A]) continue;
		Rocks[A].Kind->At.RemoveAt(Rocks[A].Item);
		++Tight;
	}
	UE_LOG(LogTemp, Display, TEXT("Tidied the scenery: %d taken away, %d set deeper, %d gaps closed"), Off, Sunk, Tight);
}

/** Walks over the land as it is now, and takes away what shuts off a place. Woods and rocks are laid by dice: sooner or later they close a narrow way. */
void DuckScenery::OpenRock(DuckDressing::FDresser& D)
{
	using namespace DuckDressing;
	const FDuckRock& Rock = *D.Land.Rock;
	constexpr int32 Cells = FDuckRock::Cells;
	constexpr double Body = 45., Head = 130.;	// what UDuckPathfinder::IsOpen asks for
	struct FItem { FKind* Kind; int32 Index; };
	int32 Gone = 0;
	for (int32 Pass = 0; Pass < 6; ++Pass)
	{
		TArray<FItem> Items;
		TMultiMap<int32, int32> Near;	// floor -> what stands on it, with room for the shoulders of a big one
		TArray<uint8> Shut;
		Shut.Init(0, Rock.Floors.Num());
		for (auto& [Tag, Kind] : D.Kinds)
		{
			if (!Kind->Mesh || !Kind->Mesh->GetStaticMesh() || Kind->Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
			const FString Name = Kind->Mesh->GetStaticMesh()->GetName();
			if (Name.EndsWith(TEXT("Gate")) || Name.EndsWith(TEXT("Arch")) || Tag == TEXT("Monument") || Tag == TEXT("Tower") || Tag == TEXT("Ring")) continue;	// one walks through
			const bool bTree = Name.Contains(TEXT("Tree")) || Name.Contains(TEXT("Pine")) || Name.Contains(TEXT("Maple"));
			FBox Box = Kind->Mesh->GetStaticMesh()->GetBoundingBox();
			if (bTree)
			{
				Box.Min.X = Box.Min.Y = -55.;
				Box.Max.X = Box.Max.Y = 55.;
			}
			for (int32 I = 0; I < Kind->At.Num(); ++I)
			{
				const FTransform& T = Kind->At[I];
				const FVector Size = T.GetScale3D().GetAbs();
				const FBox Around = Box.TransformBy(T).ExpandBy(110.);
				const int32 Item = Items.Add({Kind.Get(), I});
				const int32 A = FDuckRock::CellAt(FVector2D(Around.Min) / 100.), B = FDuckRock::CellAt(FVector2D(Around.Max) / 100.);
				if (A == INDEX_NONE || B == INDEX_NONE) continue;
				for (int32 Y = A / Cells; Y <= B / Cells; ++Y)
				{
					for (int32 X = A % Cells; X <= B % Cells; ++X)
					{
						const FVector2D XY = FDuckRock::CellXY(X, Y) * 100.;
						for (int32 F = Rock.First[Y * Cells + X]; F < Rock.First[Y * Cells + X + 1]; ++F)
						{
							const FVector P(XY, Rock.Floors[F].Z * 100. + Head);
							if (!Rock.Floors[F].bReach || P.Z < Around.Min.Z || P.Z > Around.Max.Z) continue;
							const FVector Inside = T.InverseTransformPosition(P);
							const double Gap = ((Inside - Box.GetClosestPointTo(Inside)) * Size).Size();
							if (Gap < 110.) Near.Add(F, Item);
							if (Gap < Body) Shut[F] = 1;
						}
					}
				}
			}
		}
		// From the start to everywhere: open ground costs nothing, whatever is in the way one
		const int32 Start = Rock.FloorAt(FVector2D(D.Land.Hubs[0]) / 100., D.Land.Hubs[0].Z / 100., 3.);
		if (Start == INDEX_NONE) return;
		struct FStep { int32 Cell, Floor; };
		TArray<int32> Cost, From, Where;
		Cost.Init(MAX_int32, Rock.Floors.Num());
		From.Init(INDEX_NONE, Rock.Floors.Num());
		Where.Init(INDEX_NONE, Rock.Floors.Num());
		TArray<FStep> Now, Later;
		Now.Add({FDuckRock::CellAt(FVector2D(D.Land.Hubs[0]) / 100.), Start});
		Cost[Start] = 0;
		Where[Start] = Now[0].Cell;
		auto IsClear = [&](int32 Cell, int32 Floor)
		{
			for (int32 F = Rock.First[Cell]; F < Rock.First[Cell + 1]; ++F) if (Rock.Floors[F].bReach && !Shut[F] && FMath::Abs(Rock.Floors[F].Z - Rock.Floors[Floor].Z) <= 1.95f) return true;
			return false;
		};
		auto Visit = [&](const FStep& At, TFunctionRef<void(int32 Cell, int32 Floor)> Do)
		{
			Rock.Beside(At.Cell, At.Floor, [&](int32 Next, int32 F)
			{
				if (!Rock.Floors[F].bReach) return;
				const int32 X = Next % Cells, Y = At.Cell / Cells;
				// Never through the corner between two closed squares
				if (X != At.Cell % Cells && Next / Cells != Y)
				{
					const int32 One = Y * Cells + X, Other = Next / Cells * Cells + At.Cell % Cells;
					if (!IsClear(One, At.Floor) || !IsClear(Other, At.Floor) || !IsClear(One, F) || !IsClear(Other, F)) return;
				}
				Do(Next, F);
			});
		};
		for (int32 Level = 0; !Now.IsEmpty(); ++Level)
		{
			for (int32 I = 0; I < Now.Num(); ++I)
			{
				const FStep At = Now[I];
				if (Cost[At.Floor] != Level) continue;
				Visit(At, [&](int32 Cell, int32 F)
				{
					const int32 New = Level + Shut[F];
					if (New >= Cost[F]) return;
					Cost[F] = New;
					From[F] = At.Floor;
					Where[F] = Cell;
					(Shut[F] ? Later : Now).Add({Cell, F});
				});
			}
			Now = MoveTemp(Later);
			Later.Reset();
		}
		// Every patch of open ground of any size that costs something: clear the cheapest way in
		TSet<int32> Away;
		TArray<uint8> Seen;
		Seen.Init(0, Rock.Floors.Num());
		for (int32 F = 0; F < Rock.Floors.Num(); ++F)
		{
			if (Seen[F] || Shut[F] || Cost[F] == 0 || Cost[F] == MAX_int32) continue;
			TArray<FStep> Patch;
			Patch.Add({Where[F], F});
			Seen[F] = 1;
			int32 Best = F;
			for (int32 I = 0; I < Patch.Num(); ++I)
			{
				const FStep At = Patch[I];
				if (Cost[At.Floor] < Cost[Best]) Best = At.Floor;
				Visit(At, [&](int32 Cell, int32 G)
				{
					if (Seen[G] || Shut[G]) return;
					Seen[G] = 1;
					Patch.Add({Cell, G});
				});
			}
			if (Patch.Num() < 9) continue;	// a nook between two rocks
			for (int32 At = Best; At != INDEX_NONE && Cost[At] > 0; At = From[At])
			{
				if (!Shut[At]) continue;
				TArray<int32> There;
				Near.MultiFind(At, There);
				Away.Append(There);
			}
		}
		if (Away.IsEmpty()) break;
		TArray<int32> List = Away.Array();
		List.Sort();
		for (int32 I = List.Num() - 1; I >= 0; --I) Items[List[I]].Kind->At.RemoveAt(Items[List[I]].Index);
		Gone += List.Num();
	}
	if (Gone > 0) UE_LOG(LogTemp, Display, TEXT("Cleared the ways: %d pieces of scenery taken away"), Gone);
}
