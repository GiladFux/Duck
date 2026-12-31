#include "Stage/DuckRegion.h"
#include "Async/ParallelFor.h"
#include "Stage/DuckRock.h"

/*
 * What the rest of the game asks about a made-up land. The rock knows every floor there is. The grids of FDuckRegion hold
 * the land as it is seen from above, which is what scenery needs; whoever stands somewhere asks for the floor at his height.
 */
namespace DuckRockLand
{
	constexpr int32 Cells = FDuckRock::Cells;
	constexpr float Never = 1.e5f;

	/** Steps from every square to the closest one that starts at a value, in metres */
	void Spread(TArray<float>& D)
	{
		constexpr float Slant = 2.8284271f;
		auto Pull = [&D](int32 I, int32 From, float Far) { D[I] = FMath::Min(D[I], D[From] + Far); };
		for (int32 I = 0; I < Cells * Cells; ++I)
		{
			const int32 X = I % Cells, Y = I / Cells;
			if (X > 0) Pull(I, I - 1, 2.f);
			if (Y > 0) Pull(I, I - Cells, 2.f);
			if (X > 0 && Y > 0) Pull(I, I - Cells - 1, Slant);
			if (X + 1 < Cells && Y > 0) Pull(I, I - Cells + 1, Slant);
		}
		for (int32 I = Cells * Cells - 1; I >= 0; --I)
		{
			const int32 X = I % Cells, Y = I / Cells;
			if (X + 1 < Cells) Pull(I, I + 1, 2.f);
			if (Y + 1 < Cells) Pull(I, I + Cells, 2.f);
			if (X + 1 < Cells && Y + 1 < Cells) Pull(I, I + Cells + 1, Slant);
			if (X > 0 && Y + 1 < Cells) Pull(I, I + Cells - 1, Slant);
		}
	}
	/** From the middles of the squares to their corners, in centimetres */
	void ToCorners(const TArray<float>& Squares, TArray<float>& Out)
	{
		constexpr int32 Grid = FDuckRegion::Grid;
		Out.SetNumUninitialized(Grid * Grid);
		for (int32 I = 0; I < Grid * Grid; ++I)
		{
			const int32 X = FMath::Clamp(I % Grid, 1, Cells - 1), Y = FMath::Clamp(I / Grid, 1, Cells - 1), C = Y * Cells + X;
			Out[I] = 25.f * (Squares[C] + Squares[C - 1] + Squares[C - Cells] + Squares[C - Cells - 1]);
		}
	}
}

void FDuckRegion::BuildRock(int32 InChapter, int32 InSeed)
{
	*this = FDuckRegion();
	Chapter = InChapter;
	Seed = InSeed;
	bWild = true;
	const TSharedRef<FDuckRock> Land = MakeShared<FDuckRock>();
	constexpr int32 Most = 12;
	while (!Land->Build(Chapter, Seed, Draws, Draws == Most) && Draws < Most) ++Draws;
	Rock = Land;
	Variant = Outline = Land->Shape;
	Breadth = Land->Breadth;
	Sea = Land->Sea * 100.;
	SortFaces();
	SeeFromAbove();

	using ESpot = FDuckRock::ESpot;
	auto OnSkin = [this](const FVector& Metres)
	{
		FVector At = Metres * 100., N;
		float Z;
		if (SampleNear(At, Z, N)) At.Z = Z;
		return At;
	};
	TArray<int32> Of;	// the spot of every hub
	for (int32 I = 0; I < Land->Spots.Num(); ++I)
	{
		const FDuckRock::FSpot& S = Land->Spots[I];
		if (S.bLost) continue;
		const FVector At = OnSkin(S.At);
		if (S.bClearing && S.Kind == ESpot::Land)
		{
			Of.Add(I);
			Hubs.Add(At);
			HubRadius.Add(FMath::Max(S.Radius * 100., 900.));
		}
		else if (S.Kind != ESpot::Land) Perches.Add({At});
	}
	if (Chapter == 3)
	{
		// Up here every island is a height of its own. The upper ones hide their chests at the outer rim.
		TArray<double> Heights;
		FVector2D Middle(0., 0.);
		for (const FVector& Hub : Hubs)
		{
			Heights.Add(Hub.Z);
			Middle += FVector2D(Hub) / Hubs.Num();
		}
		Heights.Sort();
		for (int32 I = 1; I + 1 < Hubs.Num(); ++I)
		{
			if (Hubs[I].Z < Heights[Heights.Num() / 3]) continue;
			const FVector2D Out = (FVector2D(Hubs[I]) - Middle).GetSafeNormal();
			for (int32 K = 0; K < 12; ++K)
			{
				FVector At(FVector2D(Hubs[I]) + Out.GetRotated((K % 2 ? 1. : -1.) * 25. * K) * HubRadius[I] * 1.05, Hubs[I].Z), N;
				float Z;
				if (!SampleNear(At, Z, N) || N.Z < .9 || FMath::Abs(Z - At.Z) > 400.) continue;
				At.Z = Z;
				if (!IsReachable(At) || Perches.ContainsByPredicate([&](const FPerch& P) { return FVector::Dist(P.At, At) < 1200.; })) continue;
				Perches.Add({At});
				break;
			}
		}
	}
	// The shortest ways on foot that join them all
	TArray<TArray<float>> Far;
	for (const int32 I : Of)
	{
		const FVector& At = Land->Spots[I].At;
		Land->Walk(FDuckRock::CellAt(FVector2D(At)), Land->FloorAt(FVector2D(At), At.Z, 2.), Far.AddDefaulted_GetRef());
	}
	TArray<bool> bJoined;
	bJoined.Init(false, Of.Num());
	bJoined[0] = true;
	for (int32 N = 1; N < Of.Num(); ++N)
	{
		float Near = MAX_flt;
		FIntPoint Best(0, 1);
		for (int32 A = 0; A < Of.Num(); ++A)
		{
			for (int32 B = 0; B < Of.Num() && bJoined[A]; ++B)
			{
				if (bJoined[B]) continue;
				const FVector& At = Land->Spots[Of[B]].At;
				const float Walk = FMath::Min(Far[A][Land->FloorAt(FVector2D(At), At.Z, 2.)], 1.e30f);
				if (Walk < Near) { Near = Walk; Best = FIntPoint(A, B); }
			}
		}
		bJoined[Best.Y] = true;
		Links.Add(Best);
		LinkWidth.Add(500.);
	}
	FirstLink = 0;
	// Which way the first road leaves the start, and the last one the rift
	for (int32 End = 0; End < 2; ++End)
	{
		const int32 I = End ? Of.Last() : Of[0];
		const FVector At = Land->Spots[I].At;
		Leads[End] = -FVector2D(At).GetSafeNormal();
		for (const FDuckRock::FWay& Way : Land->Ways)
		{
			if ((Way.A != I && Way.B != I) || Way.Line.Num() < 4) continue;
			const bool bBack = Way.A != I;
			double Along = 0.;
			for (int32 K = 1; K < Way.Line.Num() && Along < 11.; ++K)	// the gate stands across the road
			{
				const FVector& P = Way.Line[bBack ? Way.Line.Num() - 1 - K : K];
				Along = FVector2D::Distance(FVector2D(P), FVector2D(At));
				if (Along > 8.) Leads[End] = FVector2D(P - At).GetSafeNormal();
			}
			break;
		}
	}
	for (const FDuckRock::FPad& Pad : Land->Pads)
	{
		FDuckJumpPad& New = Pads.AddDefaulted_GetRef();
		New.From = OnSkin(Pad.From);
		New.To = OnSkin(Pad.To);
		New.Apex = Pad.Apex * 100.;
	}
	for (const FDuckRock::FHall& Lake : Land->Lakes)
	{
		const FVector2D At(Lake.At * 100.);
		Zones.Add({At, At, Lake.Radius * 100., EZone::Flat, Lake.At.Z * 100.});
	}
	TreeSite = Chapter == 1 ? OnSkin(Land->Tree) : Hubs.Last();
	DividePlaces();
	DropPlaces();
	MixPlaces();
}

/** Every square gets a list of the triangles above it that a foot could come down on, the highest first */
void FDuckRegion::SortFaces()
{
	using namespace DuckRockLand;
	const FDuckRock& Land = *Rock;
	const int32 Num = Land.Faces.Num() / 3;
	auto Corner = [&Land](int32 T, int32 K) -> const FVector3f& { return Land.Points[Land.Faces[T * 3 + K]]; };
	auto Range = [&](int32 T, FIntRect& Out)
	{
		const FVector3f &A = Corner(T, 0), &B = Corner(T, 1), &C = Corner(T, 2);
		if ((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X) < 1.f) return false;
		Out.Min = CellOf(FVector2D(FMath::Min3(A.X, B.X, C.X), FMath::Min3(A.Y, B.Y, C.Y)));
		Out.Max = CellOf(FVector2D(FMath::Max3(A.X, B.X, C.X), FMath::Max3(A.Y, B.Y, C.Y)));
		Out.Min = FIntPoint(FMath::Max(Out.Min.X, 0), FMath::Max(Out.Min.Y, 0));
		Out.Max = FIntPoint(FMath::Min(Out.Max.X, Cells - 1), FMath::Min(Out.Max.Y, Cells - 1));
		return true;
	};
	FaceFirst.Init(0, Cells * Cells + 1);
	FIntRect R;
	for (int32 T = 0; T < Num; ++T)
	{
		if (!Range(T, R)) continue;
		for (int32 Y = R.Min.Y; Y <= R.Max.Y; ++Y) for (int32 X = R.Min.X; X <= R.Max.X; ++X) ++FaceFirst[Y * Cells + X + 1];
	}
	for (int32 I = 0; I < Cells * Cells; ++I) FaceFirst[I + 1] += FaceFirst[I];
	TArray<int32> Next = FaceFirst;
	FaceList.SetNumUninitialized(FaceFirst.Last());
	for (int32 T = 0; T < Num; ++T)
	{
		if (!Range(T, R)) continue;
		for (int32 Y = R.Min.Y; Y <= R.Max.Y; ++Y) for (int32 X = R.Min.X; X <= R.Max.X; ++X) FaceList[Next[Y * Cells + X]++] = T;
	}
	auto Top = [&](int32 T) { return FMath::Max3(Corner(T, 0).Z, Corner(T, 1).Z, Corner(T, 2).Z); };
	ParallelFor(Cells, [&](int32 Y)
	{
		for (int32 I = Y * Cells; I < (Y + 1) * Cells; ++I)
		{
			TArrayView<int32>(FaceList.GetData() + FaceFirst[I], FaceFirst[I + 1] - FaceFirst[I]).Sort([&](int32 A, int32 B)
			{
				const float ZA = Top(A), ZB = Top(B);
				return ZA == ZB ? A < B : ZA > ZB;
			});
		}
	});
}

template <typename TVisit> void FDuckRegion::EachFloor(const FVector2D& XY, TVisit Visit) const
{
	using namespace DuckRockLand;
	const FIntPoint C = CellOf(XY);
	if (!InGrid(C)) return;
	const FDuckRock& Land = *Rock;
	const int32 I = C.Y * Cells + C.X;
	for (int32 K = FaceFirst[I]; K < FaceFirst[I + 1]; ++K)
	{
		const int32* Face = &Land.Faces[FaceList[K] * 3];
		const FVector A(Land.Points[Face[0]]), B(Land.Points[Face[1]]), P(Land.Points[Face[2]]);
		const double Area = (B.X - A.X) * (P.Y - A.Y) - (B.Y - A.Y) * (P.X - A.X);
		const double U = ((XY.X - A.X) * (P.Y - A.Y) - (XY.Y - A.Y) * (P.X - A.X)) / Area;
		const double V = ((B.X - A.X) * (XY.Y - A.Y) - (B.Y - A.Y) * (XY.X - A.X)) / Area;
		constexpr double Slack = 1.e-6;	// no gap between two triangles
		if (U < -Slack || V < -Slack || U + V > 1. + Slack) continue;
		if (!Visit(A.Z + (B.Z - A.Z) * U + (P.Z - A.Z) * V, FMath::Max3(A.Z, B.Z, P.Z), Face)) return;
	}
}

FVector FDuckRegion::FaceNormal(const int32* Face) const
{
	const FVector A(Rock->Points[Face[0]]), B(Rock->Points[Face[1]]), C(Rock->Points[Face[2]]);
	return ((B - A) ^ (C - A)).GetSafeNormal();
}

bool FDuckRegion::SampleTop(const FVector2D& XY, float& OutZ, FVector& OutNormal) const
{
	double Best = -1.e9;
	const int32* On = nullptr;
	EachFloor(XY, [&](double Z, double Highest, const int32* Face)
	{
		if (Highest <= Best) return false;
		if (Z > Best) { Best = Z; On = Face; }
		return true;
	});
	if (!On) return false;
	OutZ = float(Best);
	OutNormal = FaceNormal(On);
	return true;
}

bool FDuckRegion::SampleNear(const FVector& Place, float& OutZ, FVector& OutNormal) const
{
	if (!Rock) return SampleGround(FVector2D(Place), OutZ, OutNormal);
	double Gap = MAX_dbl, Best = 0.;
	const int32* On = nullptr;
	EachFloor(FVector2D(Place), [&](double Z, double, const int32* Face)
	{
		// What is overhead has to be much closer to count
		const double Off = Z > Place.Z ? 2. * (Z - Place.Z) : Place.Z - Z;
		if (Off < Gap) { Gap = Off; Best = Z; On = Face; }
		return true;
	});
	if (!On) return false;
	OutZ = float(Best);
	OutNormal = FaceNormal(On);
	return true;
}

int32 FDuckRegion::FloorUnder(const FVector& Feet) const
{
	const int32 Cell = FDuckRock::CellAt(FVector2D(Feet) / 100.);
	if (Cell == INDEX_NONE) return INDEX_NONE;
	// Half a square aside a slope is a metre and a half higher
	int32 Best = INDEX_NONE;
	for (int32 I = Rock->First[Cell]; I < Rock->First[Cell + 1]; ++I) if (Best == INDEX_NONE || Rock->Floors[I].Z * 100. < Feet.Z + 150.) Best = I;
	return Best;
}

bool FDuckRegion::IsReachable(const FVector& Feet) const
{
	if (!Rock) return IsReachable(FVector2D(Feet));
	const int32 F = FloorUnder(Feet);
	return F != INDEX_NONE && Rock->Floors[F].bReach && FMath::Abs(Rock->Floors[F].Z * 100. - Feet.Z) < 250.;
}

bool FDuckRegion::IsStranded(const FVector& Feet) const
{
	if (!Rock) return !CanLeave(FVector2D(Feet)) && FMath::Abs(Feet.Z - Sample(Height, FVector2D(Feet))) < 35.;
	const int32 F = FloorUnder(Feet);
	float Z;
	FVector N;
	return F != INDEX_NONE && !Leaves[F] && SampleNear(Feet, Z, N) && FMath::Abs(Feet.Z - Z) < 35.;
}

double FDuckRegion::RoadAt(const FVector& Feet) const
{
	if (!Rock) return Sample(Road, FVector2D(Feet));
	double Best = 1.e5;
	const FVector P = Feet * .01;
	for (const FDuckRock::FWay& Way : Rock->Ways)
	{
		for (int32 I = 1; I < Way.Line.Num(); ++I)
		{
			const FVector2D A(Way.Line[I - 1]), D = FVector2D(Way.Line[I]) - A;
			const double T = FMath::Clamp(((FVector2D(P) - A) | D) / FMath::Max(D.SizeSquared(), .01), 0., 1.);
			if (FMath::Abs(FMath::Lerp(Way.Line[I - 1].Z, Way.Line[I].Z, T) - P.Z) < 6.) Best = FMath::Min(Best, 100. * (FVector2D(P) - A - D * T).Size());
		}
	}
	return Best;
}

bool FDuckRegion::PickFloor(FRandomStream& Rng, FVector& OutFeet) const
{
	using namespace DuckRockLand;
	if (Country.IsEmpty()) return false;
	const FIntPoint At = Country[Rng.RandRange(0, Country.Num() - 1)];
	const double X = Rng.FRand(), Y = Rng.FRand();
	OutFeet = FVector(PointXY(At.X % Cells, At.X / Cells) + FVector2D(X, Y) * Pitch, Rock->Floors[At.Y].Z * 100.);
	FVector N;
	float Z;
	if (!SampleNear(OutFeet, Z, N)) return false;
	OutFeet.Z = Z;
	return true;
}

double FDuckRegion::Headroom(const FVector& Feet) const
{
	const int32 F = Rock ? FloorUnder(Feet) : INDEX_NONE;
	return F != INDEX_NONE && Rock->Floors[F].Room < 90.f ? Rock->Floors[F].Room * 100. : 1.e5;
}

bool FDuckRegion::IsRoofed(const FVector& Feet) const { return Headroom(Feet) < 9.e4; }

/** Fills the grids with the land as it looks from the sky */
void FDuckRegion::SeeFromAbove()
{
	using namespace DuckRockLand;
	constexpr int32 Count = Grid * Grid;
	const FDuckRock& Land = *Rock;
	Height.Init(float(Sea) - 2000.f, Count);
	ParallelFor(Grid, [&](int32 Y)
	{
		for (int32 X = 0; X < Grid; ++X)
		{
			const float* F = Land.Field.GetData() + Y * Grid + X;
			for (int32 K = FDuckRock::Levels - 2; K >= 0; --K)
			{
				const double Below = F[K * Count], Above = F[(K + 1) * Count];
				if (Below >= 0.) continue;
				Height[Y * Grid + X] = float(100. * (FDuckRock::Bottom + FDuckRock::Pitch * (K + (Above > 0. ? Below / (Below - Above) : 1.))));
				break;
			}
		}
	});
	Normal.SetNumUninitialized(Count);
	SetNormals();
	Exit.Init(true, Count);	// IsStranded knows better
	NearRim.Init(false, Count);

	// Where the highest floor can be walked, and how far that goes on
	TArray<uint8> Open;
	Open.Init(0, Cells * Cells);
	TArray<float> Top;
	Top.Init(-1.e4f, Cells * Cells);
	Reach.Init(false, Count);
	for (int32 C = 0; C < Cells * Cells; ++C)
	{
		for (int32 F = Land.First[C]; F < Land.First[C + 1]; ++F)
		{
			if (Land.Floors[F].bReach && Land.Floors[F].Up > .8f) Country.Add(FIntPoint(C, F));
		}
		if (Land.First[C] == Land.First[C + 1]) continue;
		const FDuckRock::FFloor& Floor = Land.Floors[Land.First[C + 1] - 1];
		Top[C] = Floor.Z;
		Open[C] = Floor.bReach ? 1 : 0;
		if (Floor.bReach) Reach[C / Cells * Grid + C % Cells] = true;
	}
	TArray<float> In, Out, Wet, Dry;
	for (TArray<float>* D : {&In, &Out, &Wet, &Dry}) D->Init(Never, Cells * Cells);
	for (int32 C = 0; C < Cells * Cells; ++C)
	{
		const int32 X = C % Cells, Y = C / Cells;
		bool bRim = false, bShore = false;
		const bool bLand = Top[C] > Land.Sea;
		auto Ask = [&](bool bHere, int32 N)
		{
			if (!bHere) return;
			bRim |= Open[N] != Open[C] || (Open[C] && FMath::Abs(Top[N] - Top[C]) > 2.f);
			bShore |= (Top[N] > Land.Sea) != bLand;
		};
		Ask(X > 0, C - 1);
		Ask(X + 1 < Cells, C + 1);
		Ask(Y > 0, C - Cells);
		Ask(Y + 1 < Cells, C + Cells);
		if (bRim) (Open[C] ? In : Out)[C] = 1.f;
		if (bShore) (bLand ? Dry : Wet)[C] = 1.f;
	}
	for (TArray<float>* D : {&In, &Out, &Wet, &Dry}) Spread(*D);
	TArray<float> Mine, Coast_;
	Mine.SetNumUninitialized(Cells * Cells);
	Coast_.SetNumUninitialized(Cells * Cells);
	for (int32 C = 0; C < Cells * Cells; ++C)
	{
		Mine[C] = FMath::Clamp(Open[C] ? In[C] : -Out[C], -400.f, 400.f);
		Coast_[C] = FMath::Clamp(Top[C] > Land.Sea ? Dry[C] : -Wet[C], -400.f, 400.f);
	}
	ToCorners(Mine, Margin);
	ToCorners(Coast_, Shore);

	// The roads that lie under the sky
	Road.Init(6000.f, Count);
	Lane.Init(-6000.f, Count);
	for (const FDuckRock::FWay& Way : Land.Ways)
	{
		for (int32 I = 1; I < Way.Line.Num(); ++I)
		{
			const FVector Middle = (Way.Line[I - 1] + Way.Line[I]) * .5;
			const int32 Cell = FDuckRock::CellAt(FVector2D(Middle));
			if (Cell == INDEX_NONE || FMath::Abs(Top[Cell] - Middle.Z) > 3.) continue;
			const FVector2D A(Way.Line[I - 1] * 100.), B(Way.Line[I] * 100.), D = B - A;
			constexpr double Wide = 6000.;
			const FIntPoint Min = CellOf(FVector2D(FMath::Min(A.X, B.X) - Wide, FMath::Min(A.Y, B.Y) - Wide)), Max = CellOf(FVector2D(FMath::Max(A.X, B.X) + Wide, FMath::Max(A.Y, B.Y) + Wide));
			for (int32 Y = FMath::Max(Min.Y, 0); Y <= FMath::Min(Max.Y, Grid - 1); ++Y)
			{
				for (int32 X = FMath::Max(Min.X, 0); X <= FMath::Min(Max.X, Grid - 1); ++X)
				{
					const FVector2D P = PointXY(X, Y) - A;
					const float Far = float((P - D * FMath::Clamp((P | D) / FMath::Max(D.SizeSquared(), 1.), 0., 1.)).Size());
					const int32 K = Y * Grid + X;
					Road[K] = FMath::Min(Road[K], Far);
					Lane[K] = FMath::Max(Lane[K], float(Way.Lane * 100.) - Far);
				}
			}
		}
	}

	// From where somebody finds back: on foot, or by dropping down
	Leaves.Init(false, Land.Floors.Num());
	TArray<FIntPoint> Queue;
	for (int32 C = 0; C < Cells * Cells; ++C)
	{
		for (int32 F = Land.First[C]; F < Land.First[C + 1]; ++F)
		{
			if (!Land.Floors[F].bReach) continue;
			Leaves[F] = true;
			Queue.Add(FIntPoint(C, F));
		}
	}
	for (int32 Head = 0; Head < Queue.Num(); ++Head)
	{
		const FIntPoint To = Queue[Head];
		const int32 X = To.X % Cells, Y = To.X / Cells;
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			for (int32 DX = -1; DX <= 1; ++DX)
			{
				if ((DX == 0 && DY == 0) || X + DX < 0 || Y + DY < 0 || X + DX >= Cells || Y + DY >= Cells) continue;
				const int32 C = To.X + DY * Cells + DX;
				for (int32 F = Land.First[C]; F < Land.First[C + 1]; ++F)
				{
					if (Leaves[F] || Land.Floors[F].Room < 2.f) continue;
					// Steep ground only leads down
					const float Climb = Land.Floors[F].Up > .66f ? (DX != 0 && DY != 0 ? 2.6f : 1.8f) : -.2f;
					if (Land.Floors[To.Y].Z - Land.Floors[F].Z > Climb) continue;
					// The first floor below is where he lands
					bool bFirst = true;
					for (int32 G = To.Y + 1; G < Land.First[To.X + 1]; ++G) bFirst &= Land.Floors[G].Z - Land.Floors[F].Z > Climb;
					if (!bFirst) continue;
					Leaves[F] = true;
					Queue.Add(FIntPoint(C, F));
				}
			}
		}
	}
}

/** As FindTrail, over all floors of the rock */
bool FDuckRegion::StepToward(const FVector& From, const FVector& Goal, FVector& OutPlace) const
{
	using namespace DuckRockLand;
	auto Ground = [this](const FVector& P, int32& OutCell)
	{
		// The closest floor that belongs to the ways
		int32 Best = INDEX_NONE;
		double Near = MAX_dbl;
		for (int32 Y = -5; Y <= 5; ++Y)
		{
			for (int32 X = -5; X <= 5; ++X)
			{
				const int32 Cell = FDuckRock::CellAt(FVector2D(P) / 100. + FVector2D(X, Y) * FDuckRock::Pitch);
				if (Cell == INDEX_NONE) continue;
				for (int32 F = Rock->First[Cell]; F < Rock->First[Cell + 1]; ++F)
				{
					const double Far = FVector2D(X, Y).Size() * 200. + 2. * FMath::Max(0., FMath::Abs(Rock->Floors[F].Z * 100. - P.Z) - 200.);
					if (!Rock->Floors[F].bReach || Far >= Near) continue;
					Near = Far;
					Best = F;
					OutCell = Cell;
				}
			}
		}
		return Best;
	};
	int32 GoalCell = 0, Cell = 0;
	const int32 End = Ground(Goal, GoalCell);
	int32 At = Ground(From, Cell);
	if (End == INDEX_NONE || At == INDEX_NONE) return false;
	++TrailClock;
	FTrail* Use = nullptr;
	for (FTrail& Trail : Trails)
	{
		if (FMath::Abs(Trail.Cell % Cells - GoalCell % Cells) <= 2 && FMath::Abs(Trail.Cell / Cells - GoalCell / Cells) <= 2 && FMath::Abs(Rock->Floors[Trail.Goal].Z - Rock->Floors[End].Z) < 2.f)
		{
			Use = &Trail;
			break;
		}
	}
	if (!Use)
	{
		if (Trails.Num() < MaxTrails) Use = &Trails.AddDefaulted_GetRef();
		else
		{
			Use = &Trails[0];
			for (FTrail& Trail : Trails) if (Trail.LastUsed < Use->LastUsed) Use = &Trail;
		}
		Use->Goal = End;
		Use->Cell = GoalCell;
		Use->Next.Init(FIntPoint(INDEX_NONE, INDEX_NONE), Rock->Floors.Num());
		Use->Next[End] = FIntPoint(GoalCell, End);
		// Plain steps are near enough for whoever is this far away
		TArray<FIntPoint> Queue;
		Queue.Add(FIntPoint(GoalCell, End));
		for (int32 Head = 0; Head < Queue.Num(); ++Head)
		{
			const FIntPoint Here = Queue[Head];
			Rock->Beside(Here.X, Here.Y, [&](int32 C, int32 F)
			{
				if (!Rock->Floors[F].bReach || Use->Next[F].X != INDEX_NONE) return;
				Use->Next[F] = Here;
				Queue.Add(FIntPoint(C, F));
			});
		}
	}
	Use->LastUsed = TrailClock;
	if (Use->Next[At].X == INDEX_NONE) return false;
	FIntPoint Here(Cell, At);
	for (int32 I = 0; I < 3; ++I) Here = Use->Next[Here.Y];
	OutPlace = FVector(FDuckRock::CellXY(Here.X % Cells, Here.X / Cells) * 100., Rock->Floors[Here.Y].Z * 100.);
	return true;
}
