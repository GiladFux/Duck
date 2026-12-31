#include "Stage/DuckRock.h"
#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"

namespace DuckRock
{
	constexpr double Air = 12.;
	constexpr int32 Grid = FDuckRock::Grid, Levels = FDuckRock::Levels, Cells = FDuckRock::Cells;
	constexpr double Pitch = FDuckRock::Pitch, Bottom = FDuckRock::Bottom;

	uint32 Hash(int32 X, int32 Y, int32 Z, int32 Salt)
	{
		uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u + uint32(Z) * 2147483647u + uint32(Salt) * 1274126177u;
		H = (H ^ (H >> 13)) * 1274126177u;
		H = (H ^ (H >> 16)) * 2654435769u;
		return H ^ (H >> 15);
	}
	double Fade(double T) { return T * T * T * (T * (T * 6. - 15.) + 10.); }
	double Mix(double A, double B, double T) { return A + (B - A) * T; }

	/** Soft minimum of two distances */
	double Join(double A, double B, double K)
	{
		if (K <= 0.) return FMath::Min(A, B);
		const double H = FMath::Max(K - FMath::Abs(A - B), 0.) / K;
		return FMath::Min(A, B) - H * H * K * .25;
	}
	double Cut(double A, double B, double K) { return -Join(-A, -B, K); }

	/** What a form is over one place */
	struct FColumn
	{
		double Side = 0., Top = 0., Low = 0.;
		bool bHere = false;
	};

	FColumn Over(const FDuckRock::FForm& F, const FVector2D& P)
	{
		FColumn Out;
		const double Ragged = F.Wobble > 0. ? F.Wobble * (FDuckRock::Noise(P / 17., F.Seed + 5) + .45 * FDuckRock::Noise(P / 7.5, F.Seed + 6)) : 0.;
		if (F.Shape == FDuckRock::EShape::Line)
		{
			double Best = MAX_dbl, Z = 0., Wide = 1., Share = 0.;
			for (int32 I = 0; I + 1 < F.Line.Num(); ++I)
			{
				const FVector2D A(F.Line[I]), Way = FVector2D(F.Line[I + 1]) - A;
				const double T = FMath::Clamp(((P - A) | Way) / FMath::Max(Way.SizeSquared(), 1.e-6), 0., 1.);
				const double Far = (P - A - Way * T).Size() - Mix(F.Wide[I], F.Wide[I + 1], T);
				if (Far >= Best) continue;
				Best = Far;
				Z = Mix(F.Line[I].Z, F.Line[I + 1].Z, T);
				Wide = Mix(F.Wide[I], F.Wide[I + 1], T);
				Share = (I + T) / (F.Line.Num() - 1);
			}
			Out.Side = Best + Ragged;
			Out.Top = Z + F.High;
			Out.Low = Z + F.Low;
			if (F.Belly > 0.) Out.Low -= F.Belly * FMath::Pow(FMath::Abs(2. * Share - 1.), 2.6);
			// A tube is round below, a road is not
			if (!F.bVoid && F.Low < -3.) Out.Low += FMath::Min(-F.Low - 2.5, 2.5) * FMath::Square(FMath::Clamp(1. + Best / FMath::Max(Wide, .1), 0., 1.));
		}
		else
		{
			const FVector2D V = P - F.At;
			const double Turn = FMath::DegreesToRadians(F.Yaw), C = FMath::Cos(Turn), S = FMath::Sin(Turn);
			const FVector2D Q(C * V.X + S * V.Y, C * V.Y - S * V.X);
			double Share;
			if (F.Shape == FDuckRock::EShape::Box)
			{
				const double DX = FMath::Abs(Q.X) - F.Half.X, DY = FMath::Abs(Q.Y) - F.Half.Y;
				Out.Side = FVector2D(FMath::Max(DX, 0.), FMath::Max(DY, 0.)).Size() + FMath::Min(FMath::Max(DX, DY), 0.) + Ragged;
				Share = 0.;
			}
			else if (F.Shape == FDuckRock::EShape::Shard)
			{
				Out.Side = -1.e6;
				for (const FVector& Crack : F.Cracks) Out.Side = Cut(Out.Side, P.X * Crack.X + P.Y * Crack.Y - Crack.Z, 5.);
				Out.Side += Ragged;
				Share = 0.;
			}
			else
			{
				const FVector2D Squeezed(Q.X, Q.Y * F.Aspect);
				const double Far = V.Size(), R = FMath::Max(Squeezed.Size(), .01);
				double Radius = F.Radius;
				if (F.Lobes > 0.) Radius *= 1. + F.Lobes * FDuckRock::Noise(Squeezed / R * 1.35 + FVector2D(F.Seed % 97, F.Seed % 89) * 3.7, F.Seed);
				Out.Side = (R - Radius) * FMath::Max(Far, .01) / R + Ragged;
				Share = FMath::Clamp(1. - R / FMath::Max(Radius, .1), 0., 1.);
			}
			Out.Top = F.High + (V | F.Tilt) - F.Dish * Share * (2. - Share);
			Out.Low = F.Low;
		}
		if (F.Swell > 0.) Out.Top += F.Swell * (FDuckRock::Noise(P / 24., F.Seed + 7) + .3 * FDuckRock::Noise(P / 10., F.Seed + 8));
		return Out;
	}

	double Stand(const FDuckRock::FForm& F, double Share)
	{
		if (F.Side.IsEmpty()) return 0.;
		if (Share <= F.Side[0].X) return F.Side[0].Y;
		for (int32 I = 1; I < F.Side.Num(); ++I)
		{
			if (Share > F.Side[I].X) continue;
			return FMath::Lerp(F.Side[I - 1].Y, F.Side[I].Y, FMath::SmoothStep(F.Side[I - 1].X, F.Side[I].X, Share));
		}
		return F.Side.Last().Y;
	}

	double Reach(const FDuckRock::FForm& F)
	{
		double Out = 0.;
		for (const FVector2D& K : F.Side) Out = FMath::Max(Out, K.Y);
		return Out + F.Blend + F.Wobble * 1.5 + 4.;
	}

	/** One form at one place, below zero inside it */
	double At(const FDuckRock::FForm& F, const FColumn& C, double Z)
	{
		const double Share = (Z - C.Low) / FMath::Max(C.Top - C.Low, .1);
		double D = Cut(C.Side - Stand(F, Share), Z - C.Top, F.Edge);
		// A hall has a level floor right up to its walls
		D = F.bVoid ? FMath::Max(D, C.Low - Z) : Cut(D, C.Low - Z, F.Edge);
		return D;
	}
	/** A Windows and a Linux machine must not see different worlds because a cosine ends in another digit */
	float Even(double D) { return float(FMath::RoundToInt32(FMath::Clamp(D, -Air, Air) * 256.)) / 256.f; }
	void Put(const FDuckRock::FForm& F, double D, double& Into)
	{
		Into = F.bVoid ? Cut(Into, -D, F.Blend) : Join(Into, D, F.Blend);
	}
}

double FDuckRock::Noise(const FVector2D& P, int32 Salt)
{
	using namespace DuckRock;
	const int32 X = FMath::FloorToInt32(P.X), Y = FMath::FloorToInt32(P.Y);
	const double FX = P.X - X, FY = P.Y - Y, U = Fade(FX), V = Fade(FY);
	auto Corner = [&](int32 DX, int32 DY)
	{
		const uint32 H = Hash(X + DX, Y + DY, 0, Salt);
		const double GX = double(H & 1023u) / 511.5 - 1., GY = double((H >> 10) & 1023u) / 511.5 - 1.;
		return GX * (FX - DX) + GY * (FY - DY);
	};
	return 1.7 * Mix(Mix(Corner(0, 0), Corner(1, 0), U), Mix(Corner(0, 1), Corner(1, 1), U), V);
}

double FDuckRock::Noise(const FVector& P, int32 Salt)
{
	using namespace DuckRock;
	const int32 X = FMath::FloorToInt32(P.X), Y = FMath::FloorToInt32(P.Y), Z = FMath::FloorToInt32(P.Z);
	const double FX = P.X - X, FY = P.Y - Y, FZ = P.Z - Z, U = Fade(FX), V = Fade(FY), W = Fade(FZ);
	auto Corner = [&](int32 DX, int32 DY, int32 DZ)
	{
		const uint32 H = Hash(X + DX, Y + DY, Z + DZ, Salt);
		const double GX = double(H & 1023u) / 511.5 - 1., GY = double((H >> 10) & 1023u) / 511.5 - 1., GZ = double((H >> 20) & 1023u) / 511.5 - 1.;
		return GX * (FX - DX) + GY * (FY - DY) + GZ * (FZ - DZ);
	};
	auto Sheet = [&](int32 DZ) { return Mix(Mix(Corner(0, 0, DZ), Corner(1, 0, DZ), U), Mix(Corner(0, 1, DZ), Corner(1, 1, DZ), U), V); };
	return 1.6 * Mix(Sheet(0), Sheet(1), W);
}

int32 FDuckRock::CellAt(const FVector2D& XY)
{
	const int32 X = FMath::FloorToInt32(XY.X / Pitch) + Grid / 2, Y = FMath::FloorToInt32(XY.Y / Pitch) + Grid / 2;
	return X < 0 || Y < 0 || X >= Cells || Y >= Cells ? INDEX_NONE : Y * Cells + X;
}

double FDuckRock::Solid(const FVector& P) const
{
	using namespace DuckRock;
	const double X = FMath::Clamp(P.X / Pitch + Grid / 2, 0., Grid - 1.001), Y = FMath::Clamp(P.Y / Pitch + Grid / 2, 0., Grid - 1.001);
	const double Z = FMath::Clamp((P.Z - Bottom) / Pitch, 0., Levels - 1.001);
	const int32 IX = int32(X), IY = int32(Y), IZ = int32(Z);
	const double U = X - IX, V = Y - IY, W = Z - IZ;
	const float* F = Field.GetData() + (IZ * Grid + IY) * Grid + IX;
	auto Sheet = [&](const float* S) { return Mix(Mix(S[0], S[1], U), Mix(S[Grid], S[Grid + 1], U), V); };
	return Mix(Sheet(F), Sheet(F + Grid * Grid), W);
}

FVector FDuckRock::Slope(const FVector& P) const
{
	constexpr double E = 1.3;
	return FVector(Solid(P + FVector(E, 0., 0.)) - Solid(P - FVector(E, 0., 0.)), Solid(P + FVector(0., E, 0.)) - Solid(P - FVector(0., E, 0.)),
		Solid(P + FVector(0., 0., E)) - Solid(P - FVector(0., 0., E))).GetSafeNormal();
}

void FDuckRock::Raise(const TArray<FForm>& List, int32 From)
{
	using namespace DuckRock;
	constexpr int32 Tile = 11;	// 25 a side
	constexpr int32 Side = Grid / Tile;
	struct FBox { FVector2D Min, Max; };
	TArray<FBox> Boxes;
	for (const FForm& F : List)
	{
		const double Far = Reach(F);
		FBox B{F.At, F.At};
		if (F.Shape == EShape::Line)
		{
			B.Min = FVector2D(1.e6, 1.e6);
			B.Max = -B.Min;
			for (int32 I = 0; I < F.Line.Num(); ++I)
			{
				const double W = F.Wide[I] + Far;
				B.Min = FVector2D(FMath::Min(B.Min.X, F.Line[I].X - W), FMath::Min(B.Min.Y, F.Line[I].Y - W));
				B.Max = FVector2D(FMath::Max(B.Max.X, F.Line[I].X + W), FMath::Max(B.Max.Y, F.Line[I].Y + W));
			}
		}
		else
		{
			const double W = (F.Shape == EShape::Box ? F.Half.Size() : F.Radius * (1. + F.Lobes) / FMath::Min(1., F.Aspect)) + Far;
			B.Min = F.At - FVector2D(W, W);
			B.Max = F.At + FVector2D(W, W);
		}
		Boxes.Add(B);
	}
	ParallelFor(Side * Side, [&](int32 Job)
	{
		const int32 X0 = Job % Side * Tile, Y0 = Job / Side * Tile;
		const FVector2D Min = PointXY(X0, Y0), Max = PointXY(X0 + Tile - 1, Y0 + Tile - 1);
		TArray<int32> Near;
		for (int32 I = From; I < List.Num(); ++I)
		{
			if (Boxes[I].Min.X <= Max.X && Boxes[I].Max.X >= Min.X && Boxes[I].Min.Y <= Max.Y && Boxes[I].Max.Y >= Min.Y) Near.Add(I);
		}
		if (Near.IsEmpty()) return;
		double D[Levels];
		uint8 S[Levels];
		for (int32 Y = Y0; Y < Y0 + Tile; ++Y)
		{
			for (int32 X = X0; X < X0 + Tile; ++X)
			{
				const FVector2D P = PointXY(X, Y);
				float* Column = Field.GetData() + Y * Grid + X;
				for (int32 K = 0; K < Levels; ++K) D[K] = Column[K * Grid * Grid];
				uint8* Softly = Soft.IsEmpty() ? nullptr : Soft.GetData() + Y * Grid + X;
				if (Softly) for (int32 K = 0; K < Levels; ++K) S[K] = Softly[K * Grid * Grid];
				for (const int32 I : Near)
				{
					const FForm& F = List[I];
					const FColumn C = Over(F, P);
					const double Far = Reach(F);
					if (C.Side > Far) continue;
					const int32 K0 = FMath::Clamp(FMath::FloorToInt32((C.Low - Far - Bottom) / Pitch), 0, Levels);
					const int32 K1 = FMath::Clamp(FMath::CeilToInt32((C.Top + Air - Bottom) / Pitch), 0, Levels);
					for (int32 K = K0; K < K1; ++K)
					{
						const double Was = D[K];
						Put(F, At(F, C, Bottom + K * Pitch), D[K]);
						if (Softly && D[K] != Was) S[K] = F.Shape == EShape::Box ? 0 : 1;
					}
				}
				for (int32 K = 0; K < Levels; ++K) Column[K * Grid * Grid] = Even(D[K]);
				if (Softly) for (int32 K = 0; K < Levels; ++K) Softly[K * Grid * Grid] = S[K];
			}
		}
	});
}

/** Walls crumble in layers. Floors stay as they were laid. */
void FDuckRock::Weather()
{
	using namespace DuckRock;
	const TArray<float> Old = Field;
	ParallelFor(Grid, [&](int32 Y)
	{
		for (int32 X = 0; X < Grid; ++X)
		{
			const FVector2D XY = PointXY(X, Y);
			double Bend = 0.;
			bool bBent = false;
			for (int32 K = 1; K + 1 < Levels; ++K)
			{
				const int32 I = (K * Grid + Y) * Grid + X;
				const double D = Old[I];
				if (FMath::Abs(D) > 5.) continue;
				if (!bBent)
				{
					Bend = 2.6 * Noise(XY / 46., Seed + 91);
					bBent = true;
				}
				const double Rise = (Old[I + Grid * Grid] - Old[I - Grid * Grid]) / (2. * Pitch);
				const double Wall = 1. - FMath::SmoothStep(.5, .85, Rise);
				if (Wall <= 0.) continue;
				const FVector P(XY, Bottom + K * Pitch);
				double Push = Rough * (Noise(FVector(P.X / 13., P.Y / 13., P.Z / 10.), Seed + 92) + .5 * Noise(FVector(P.X / 6., P.Y / 6., P.Z / 5.), Seed + 93));
				// Every layer juts out over the one below
				const double Layer = (P.Z + Bend) / Storey;
				const double Share = Layer - FMath::FloorToInt32(Layer);
				Push += Strata * (Share < .72 ? .7 - 1.6 * Share / .72 : -.9 + 1.6 * (Share - .72) / .28);
				Field[I] = Even(D + Push * Wall * (1. - FMath::Abs(D) / 5.));
			}
		}
	});
}

void FDuckRock::FindFloors()
{
	using namespace DuckRock;
	TArray<TArray<FFloor>> Rows;
	TArray<TArray<int32>> Counts;
	Rows.SetNum(Cells);
	Counts.SetNum(Cells);
	ParallelFor(Cells, [&](int32 Y)
	{
		for (int32 X = 0; X < Cells; ++X)
		{
			const float* F = Field.GetData() + Y * Grid + X;
			const int32 Had = Rows[Y].Num();
			double Last = 0.;
			for (int32 K = 0; K < Levels; ++K, F += Grid * Grid)
			{
				const double D = .25 * (F[0] + F[1] + F[Grid] + F[Grid + 1]);
				if (K > 0 && (Last < 0.) != (D < 0.))
				{
					const double Z = Bottom + (K - 1 + Last / (Last - D)) * Pitch;
					if (Last < 0.)
					{
						FFloor& New = Rows[Y].AddDefaulted_GetRef();
						New.Z = float(Z);
						New.Room = 99.f;
						New.Up = float(Slope(FVector(CellXY(X, Y), Z)).Z);
					}
					else if (Rows[Y].Num() > Had) Rows[Y].Last().Room = float(Z) - Rows[Y].Last().Z;
				}
				Last = D;
			}
			Counts[Y].Add(Rows[Y].Num() - Had);
		}
	});
	Floors.Reset();
	First.Reset();
	First.Reserve(Cells * Cells + 1);
	for (int32 Y = 0; Y < Cells; ++Y)
	{
		int32 At = Floors.Num();
		for (const int32 Num : Counts[Y])
		{
			First.Add(At);
			At += Num;
		}
		Floors.Append(Rows[Y]);
	}
	First.Add(Floors.Num());
	// Level enough, high enough, and room for the shoulders between walls (UDuckPathfinder::IsOpen asks the same of the finished stone)
	ParallelFor(Cells, [&](int32 Y)
	{
		for (int32 Cell = Y * Cells; Cell < (Y + 1) * Cells; ++Cell)
		{
			for (int32 I = First[Cell]; I < First[Cell + 1]; ++I)
			{
				FFloor& F = Floors[I];
				F.bOpen = F.Up > .74f && F.Room > 3.f && F.Z > Sea + 3.2 && Solid(FVector(CellXY(Cell % Cells, Y), F.Z + 1.3)) > .5;
			}
		}
	});
	// Two squares can be level and still have a sill between them that nobody walks up
	ParallelFor(Cells, [&](int32 Y)
	{
		for (int32 X = 0; X < Cells; ++X)
		{
			for (int32 I = First[Y * Cells + X]; I < First[Y * Cells + X + 1]; ++I)
			{
				FFloor& F = Floors[I];
				if (!F.bOpen) continue;
				for (int32 DY = FMath::Max(-1, -Y); DY <= FMath::Min(1, Cells - 1 - Y); ++DY)
				{
					for (int32 DX = FMath::Max(-1, -X); DX <= FMath::Min(1, Cells - 1 - X); ++DX)
					{
						const int32 Next = (Y + DY) * Cells + X + DX;
						for (int32 G = First[Next]; G < First[Next + 1] && Next != Y * Cells + X; ++G)
						{
							const double Rise = Floors[G].Z - F.Z;
							if (!Floors[G].bOpen || FMath::Abs(Rise) > 2.8) continue;
							if ((FMath::Abs(Rise) < .7 && F.Up > .9f && Floors[G].Up > .9f) || IsRamp(FVector(CellXY(X, Y), F.Z), FVector(CellXY(X + DX, Y + DY), Floors[G].Z))) F.Steps |= StepBit(DX, DY);
						}
					}
				}
			}
		}
	});
}

bool FDuckRock::IsRamp(const FVector& A, const FVector& B) const
{
	using namespace DuckRock;
	for (const double Share : {.25, .5, .75})
	{
		const FVector Even = A * (1. - Share) + B * Share;
		FVector P = Even;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const double Up = Slope(P).Z;
			if (Up < .4) return false;
			P.Z -= Solid(P) / Up;
		}
		if (FMath::Abs(P.Z - Even.Z) > .8 || Slope(P).Z < .74) return false;
	}
	return true;
}

int32 FDuckRock::FloorAt(const FVector2D& XY, double Z, double Far) const
{
	const int32 Cell = CellAt(XY);
	if (Cell == INDEX_NONE) return INDEX_NONE;
	int32 Best = INDEX_NONE;
	double Gap = Far;
	for (int32 I = First[Cell]; I < First[Cell + 1]; ++I)
	{
		const double Off = FMath::Abs(Floors[I].Z - Z);
		if (Off > Gap) continue;
		Gap = Off;
		Best = I;
	}
	return Best;
}

void FDuckRock::Flood()
{
	using namespace DuckRock;
	for (FFloor& F : Floors) F.bReach = false;
	if (Spots.IsEmpty()) return;
	TArray<FIntPoint> Open;
	for (int32 Y = -3; Y <= 3 && Open.IsEmpty(); ++Y)
	{
		for (int32 X = -3; X <= 3 && Open.IsEmpty(); ++X)
		{
			const FVector2D XY = FVector2D(Spots[0].At) + FVector2D(X * Pitch, Y * Pitch);
			const int32 F = FloorAt(XY, Spots[0].At.Z, 4.);
			if (F == INDEX_NONE || !Floors[F].bOpen) continue;
			Floors[F].bReach = true;
			Open.Add(FIntPoint(CellAt(XY), F));
		}
	}
	while (!Open.IsEmpty())
	{
		const FIntPoint At = Open.Pop(EAllowShrinking::No);
		Beside(At.X, At.Y, [&](int32 Cell, int32 F)
		{
			if (Floors[F].bReach) return;
			Floors[F].bReach = true;
			Open.Add(FIntPoint(Cell, F));
		});
	}
}

/** One point in every cube that the surface runs through, and a face wherever two neighbours are on different sides of it */
void FDuckRock::Skin()
{
	constexpr int32 Tall = Levels - 1;
	TArray<int32> Ids;
	Ids.Init(INDEX_NONE, Cells * Cells * Tall);
	TArray<TArray<FVector3f>> RowPoints, RowNormals;
	TArray<TArray<int32>> RowFaces;
	RowPoints.SetNum(Cells);
	RowNormals.SetNum(Cells);
	RowFaces.SetNum(Cells);
	auto Id = [&](int32 X, int32 Y, int32 K) -> int32& { return Ids[(Y * Cells + X) * Tall + K]; };
	ParallelFor(Cells, [&](int32 Y)
	{
		static const int32 Ends[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
		for (int32 X = 0; X < Cells; ++X)
		{
			for (int32 K = 0; K < Tall; ++K)
			{
				const float* F = Field.GetData() + (K * Grid + Y) * Grid + X;
				const double D[8] = {F[0], F[1], F[Grid], F[Grid + 1], F[Grid * Grid], F[Grid * Grid + 1], F[Grid * Grid + Grid], F[Grid * Grid + Grid + 1]};
				int32 Inside = 0;
				for (const double V : D) Inside += V < 0. ? 1 : 0;
				if (Inside == 0 || Inside == 8) continue;
				FVector Sum(0., 0., 0.);
				int32 Num = 0;
				for (const auto& E : Ends)
				{
					const double A = D[E[0]], B = D[E[1]];
					if ((A < 0.) == (B < 0.)) continue;
					const double T = A / (A - B);
					auto Corner = [](int32 C) { return FVector(C & 1, (C >> 1) & 1, C >> 2); };
					Sum += Corner(E[0]) + (Corner(E[1]) - Corner(E[0])) * T;
					++Num;
				}
				Sum = Sum / Num;
				bool bSquared = !Soft.IsEmpty();
				for (int32 C = 0; C < 8 && bSquared; ++C) bSquared = Soft[((K + (C >> 2)) * Grid + Y + ((C >> 1) & 1)) * Grid + X + (C & 1)] == 0;
				if (bSquared)
				{
					// Masonry has corners: each side of a wall is asked only about itself
					double Along[3] = {0., 0., 0.};
					int32 Hits[3] = {0, 0, 0};
					for (int32 E = 0; E < 12; ++E)
					{
						const double A = D[Ends[E][0]], B = D[Ends[E][1]];
						if ((A < 0.) == (B < 0.)) continue;
						Along[E / 4] += A / (A - B);
						++Hits[E / 4];
					}
					if (Hits[0] > 0) Sum.X = Along[0] / Hits[0];
					if (Hits[1] > 0) Sum.Y = Along[1] / Hits[1];
					if (Hits[2] > 0) Sum.Z = Along[2] / Hits[2];
				}
				const FVector P = FVector(PointXY(X, Y), Bottom + K * Pitch) + Sum * Pitch;
				Id(X, Y, K) = RowPoints[Y].Add(FVector3f(P * 100.));
				RowNormals[Y].Add(FVector3f(Slope(P)));
			}
		}
	});
	TArray<int32> Base;
	Points.Reset();
	Normals.Reset();
	Faces.Reset();
	for (int32 Y = 0; Y < Cells; ++Y)
	{
		Base.Add(Points.Num());
		Points.Append(RowPoints[Y]);
		Normals.Append(RowNormals[Y]);
	}
	ParallelFor(Cells, [&](int32 Y)
	{
		auto Quad = [&](int32 A, int32 B, int32 C, int32 D, bool bFlip)
		{
			// Split along the shorter diagonal
			const FVector PA(Points[A]), PB(Points[B]), PC(Points[C]), PD(Points[D]);
			if ((PA - PC).SizeSquared() <= (PB - PD).SizeSquared())
			{
				if (bFlip) RowFaces[Y].Append({A, C, B, A, D, C});
				else RowFaces[Y].Append({A, B, C, A, C, D});
			}
			else if (bFlip) RowFaces[Y].Append({B, D, C, B, A, D});
			else RowFaces[Y].Append({B, C, D, B, D, A});
		};
		for (int32 X = 0; X < Cells; ++X)
		{
			for (int32 K = 0; K < Tall; ++K)
			{
				const float* F = Field.GetData() + (K * Grid + Y) * Grid + X;
				const bool bIn = F[0] < 0.f;
				auto Global = [&](int32 DX, int32 DY, int32 DK) { return Id(X - DX, Y - DY, K - DK) + Base[Y - DY]; };
				if (Y > 0 && K > 0 && bIn != (F[1] < 0.f)) Quad(Global(0, 1, 1), Global(0, 0, 1), Global(0, 0, 0), Global(0, 1, 0), !bIn);
				if (X > 0 && K > 0 && bIn != (F[Grid] < 0.f)) Quad(Global(1, 0, 1), Global(0, 0, 1), Global(0, 0, 0), Global(1, 0, 0), bIn);
				if (X > 0 && Y > 0 && bIn != (F[Grid * Grid] < 0.f)) Quad(Global(1, 1, 0), Global(0, 1, 0), Global(0, 0, 0), Global(1, 0, 0), !bIn);
			}
		}
	});
	for (int32 Y = 0; Y < Cells; ++Y) Faces.Append(RowFaces[Y]);
}

// --- What the stages build with ---

FDuckRock::FForm& FDuckRock::Round(const FVector2D& At, double Radius, double Low, double High, FRandomStream& Rng)
{
	using namespace DuckRock;
	FForm& F = Forms.AddDefaulted_GetRef();
	F.At = At;
	F.Radius = Radius;
	F.Low = Low;
	F.High = High;
	F.Seed = Rng.RandRange(1, 1 << 20);
	F.Lobes = .3;
	F.Wobble = 1.5;
	return F;
}

FDuckRock::FForm& FDuckRock::Hollow(const FVector2D& At, double Radius, double Low, double High, FRandomStream& Rng)
{
	using namespace DuckRock;
	FForm& F = Round(At, Radius, Low, High, Rng);
	F.bVoid = true;
	F.Lobes = .22;
	F.Edge = 6.;
	// Walls close in towards the roof
	F.Side = {FVector2D(0., 0.), FVector2D(.45, -.03 * Radius), FVector2D(.8, -.2 * Radius), FVector2D(1., -.45 * Radius)};
	return F;
}

FDuckRock::FForm& FDuckRock::Rib(const TArray<FVector>& Line, double Half, double Thick, double Belly)
{
	FForm& F = Forms.AddDefaulted_GetRef();
	F.Shape = EShape::Line;
	F.Line = Line;
	F.Wide.Init(Half, Line.Num());
	F.Low = -Thick;
	F.Belly = Belly;
	F.Blend = 5.;
	return F;
}

FDuckRock::FForm& FDuckRock::Bore(const TArray<FVector>& Line, double Half, double High)
{
	FForm& F = Forms.AddDefaulted_GetRef();
	F.Shape = EShape::Line;
	F.bVoid = true;
	F.Line = Line;
	F.Wide.Init(Half, Line.Num());
	F.High = High;
	F.Edge = FMath::Min(Half, High) * .7;
	F.Side = {FVector2D(0., 0.), FVector2D(.5, 0.), FVector2D(1., -.3 * Half)};
	return F;
}

void FDuckRock::Plant(FSpot& Spot) const
{
	using namespace DuckRock;
	double Best = MAX_dbl;
	FVector At = Spot.At;
	for (double Far = 0.; Far < Spot.Radius + 14.; Far += 2.)
	{
		for (int32 K = 0; K < 12; ++K)
		{
			const double A = K * UE_DOUBLE_TWO_PI / 12.;
			const FVector2D XY = FVector2D(Spot.At) + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Far;
			const int32 F = FloorAt(XY, Spot.At.Z, 9.);
			if (F == INDEX_NONE || !Floors[F].bOpen || Floors[F].Up < .85f || Floors[F].Room < 7.f) continue;
			const double Bad = Far + 2. * FMath::Abs(Floors[F].Z - Spot.At.Z) + (Solid(FVector(XY, Floors[F].Z + 5.)) < 4. ? 12. : 0.);
			if (Bad >= Best) continue;
			Best = Bad;
			At = FVector(XY, Floors[F].Z);
		}
	}
	Spot.At = At;
}

int32 FDuckRock::AddSpot(const FVector& At, double Radius, ESpot Kind, bool bClearing)
{
	using namespace DuckRock;
	FSpot S;
	S.At = At;
	S.Radius = Radius;
	S.Kind = Kind;
	S.bClearing = bClearing;
	return Spots.Add(S);
}

bool FDuckRock::FindWay(const FVector& From, const FVector& To, double Steepest, double Half, TArray<FVector>& Out)
{
	using namespace DuckRock;
	// Squares of 4 m, steps of 1 m up or down, and which way one walks: nobody turns on the spot to get higher
	constexpr double Step = 4.;
	constexpr int32 Side = 137, High = 118, Turns = 8;
	static const int32 DX[Turns] = {1, 1, 0, -1, -1, -1, 0, 1}, DY[Turns] = {0, 1, 1, 1, 0, -1, -1, -1};
	auto Node = [](int32 X, int32 Y, int32 Z, int32 H) { return ((Z * Side + Y) * Side + X) * Turns + H; };
	auto Place = [](int32 X, int32 Y, int32 Z) { return FVector((X - Side / 2) * Step, (Y - Side / 2) * Step, Z); };
	auto Snap = [](const FVector& P)
	{
		return FIntVector(FMath::Clamp(FMath::RoundToInt32(P.X / Step) + Side / 2, 1, Side - 2), FMath::Clamp(FMath::RoundToInt32(P.Y / Step) + Side / 2, 1, Side - 2),
			FMath::Clamp(FMath::RoundToInt32(P.Z), 1, High - 2));
	};
	const FIntVector Start = Snap(From), Goal = Snap(To);
	if (Search.Num() == 0 || SearchId == 255)
	{
		Search.Reset();
		Search.SetNumZeroed(Side * Side * High * Turns);
		SearchId = 0;
	}
	++SearchId;
	TArray<float> Known;
	Known.Init(-1.f, Side * Side * High);
	// The heights of the roads there are, by square
	TArray<TArray<float>> Lanes;
	Lanes.SetNum(Side * Side);
	for (const FWay& W : Ways)
	{
		const double Wide = W.Half + Half + 1.5;
		const int32 Reach_ = FMath::CeilToInt32(Wide / Step);
		for (const FVector& P : W.Line)
		{
			if (FMath::Min(FVector2D::Distance(FVector2D(P), FVector2D(From)), FVector2D::Distance(FVector2D(P), FVector2D(To))) < 9.) continue;
			const FIntVector C = Snap(P);
			for (int32 Y = FMath::Max(0, C.Y - Reach_); Y <= FMath::Min(Side - 1, C.Y + Reach_); ++Y)
			{
				for (int32 X = FMath::Max(0, C.X - Reach_); X <= FMath::Min(Side - 1, C.X + Reach_); ++X)
				{
					if (FVector2D::Distance(FVector2D(Place(X, Y, 0)), FVector2D(P)) < Wide) Lanes[Y * Side + X].Add(P.Z);
				}
			}
		}
	}
	// How much has to be moved to have a road here
	auto Work = [&](int32 X, int32 Y, int32 Z)
	{
		float& Much = Known[(Z * Side + Y) * Side + X];
		if (Much >= 0.f) return Much;
		const FVector P = Place(X, Y, Z);
		const double Here = Solid(P + FVector(0., 0., .2)), Head = Solid(P + FVector(0., 0., 5.));
		double Sum = Here > 0. ? .32 * FMath::Min(Here, 9.) : .3 * FMath::Min(-Here, 9.);
		if (Head < 1.5) Sum += .5 * (1.5 - FMath::Max(Head, -4.));
		// Nobody lays a road with a ruler
		Sum += .45 * (1. + Noise(FVector2D(P) / 17., Seed + 501));
		if (Trunk > 0. && P.Z > Tree.Z - 8. && FVector::Dist2D(P, Tree) < Trunk) Sum += 25.;
		// Either on the same level as another road or well apart
		for (const float L : Lanes[Y * Side + X])
		{
			if (const double Gap = FMath::Abs(L - P.Z); Gap > 1.6 && Gap < 10.) { Sum += 5.; break; }
		}
		return Much = float(Sum);
	};
	struct FOpen { float Guess; int32 At; };
	auto Nearer = [](const FOpen& A, const FOpen& B) { return A.Guess < B.Guess || (A.Guess == B.Guess && A.At < B.At); };
	auto Left = [&](int32 X, int32 Y, int32 Z)
	{
		const double Flat = FVector2D(X - Goal.X, Y - Goal.Y).Size() * Step;
		return 1.7 * FMath::Max(Flat, FMath::Abs(Z - Goal.Z) / Steepest);
	};
	// Every node: whose search it is, the step that led there, and the cost in 1/128 m
	constexpr uint32 Origin = 15, Dear = (1u << 20) - 1;
	auto Pack = [this](uint32 Cost, uint32 Back) { return SearchId << 24 | Back << 20 | Cost; };
	TArray<FOpen> Heap;
	for (int32 H = 0; H < Turns; ++H)
	{
		const int32 I = Node(Start.X, Start.Y, Start.Z, H);
		Search[I] = Pack(0, Origin);
		Heap.HeapPush({float(Left(Start.X, Start.Y, Start.Z)), I}, Nearer);
	}
	int32 End = INDEX_NONE;
	while (!Heap.IsEmpty())
	{
		FOpen At;
		Heap.HeapPop(At, Nearer, EAllowShrinking::No);
		const int32 H = At.At % Turns, X0 = At.At / Turns % Side, Y0 = At.At / (Turns * Side) % Side, Z0 = At.At / (Turns * Side * Side);
		const uint32 Paid = Search[At.At] & Dear;
		const double Cost = Paid / 128.;
		if (At.Guess > Cost + Left(X0, Y0, Z0) + .01) continue;
		if (X0 == Goal.X && Y0 == Goal.Y && Z0 == Goal.Z)
		{
			End = At.At;
			break;
		}
		for (int32 Turn = -1; Turn <= 1; ++Turn)
		{
			const int32 H1 = (H + Turn + Turns) % Turns, X = X0 + DX[H1], Y = Y0 + DY[H1];
			if (X < 1 || Y < 1 || X >= Side - 1 || Y >= Side - 1) continue;
			const double Run = Step * (DX[H1] != 0 && DY[H1] != 0 ? UE_DOUBLE_SQRT_2 : 1.);
			for (int32 DZ = -2; DZ <= 2; ++DZ)
			{
				const int32 Z = Z0 + DZ;
				const double Grade = FMath::Abs(DZ) / Run;
				if (Z < 1 || Z >= High - 1 || Grade > Steepest) continue;
				const uint32 New = Paid + uint32(FMath::RoundToInt32(128. * (Run * (1. + 1.4 * Grade + Work(X, Y, Z)) + (Turn != 0 ? 2. : 0.))));
				uint32& Next = Search[Node(X, Y, Z, H1)];
				if (New >= Dear || (Next >> 24 == SearchId && New >= (Next & Dear))) continue;
				Next = Pack(New, (Turn + 1) * 5 + DZ + 2);
				Heap.HeapPush({float(New / 128. + Left(X, Y, Z)), Node(X, Y, Z, H1)}, Nearer);
			}
		}
	}
	if (End == INDEX_NONE) return false;
	Out.Reset();
	for (int32 I = End; ; )
	{
		const int32 H = I % Turns, X = I / Turns % Side, Y = I / (Turns * Side) % Side, Z = I / (Turns * Side * Side);
		Out.Add(Place(X, Y, Z));
		const int32 Back = Search[I] >> 20 & 15;
		if (Back == int32(Origin)) break;
		I = Node(X - DX[H], Y - DY[H], Z - (Back % 5 - 2), (H - (Back / 5 - 1) + Turns) % Turns);
	}
	Algo::Reverse(Out);
	Out[0] = From;
	Out.Last() = To;
	// People do not walk in eighths of a circle
	for (int32 Pass = 0; Pass < 6; ++Pass)
	{
		// In, and out again: bends stay as wide as they are
		const double Share = Pass % 2 ? -.28 : .27;
		const TArray<FVector> Old = Out;
		for (int32 I = 1; I + 1 < Out.Num(); ++I) Out[I] = Old[I] + ((Old[I - 1] + Old[I + 1]) * .5 - Old[I]) * (2. * Share);
	}
	return true;
}

void FDuckRock::Pave(const TArray<FVector>& Line, double Half, double Skirt)
{
	FForm Room;
	Room.Shape = EShape::Line;
	Room.bVoid = true;
	Room.Line = Line;
	Room.Wide.Init(Half + .5, Line.Num());
	Room.High = Skirt > 0. ? 10. : 7.5;
	Room.Edge = 3.;
	Room.Blend = 1.5;
	Room.Side = {FVector2D(0., 0.), FVector2D(.5, .3 + .45 * Skirt), FVector2D(1., Skirt > 0. ? .8 * Skirt : -.35 * Half)};
	FForm Bed;
	Bed.Shape = EShape::Line;
	Bed.Line = Line;
	Bed.Wide.Init(Half + .8, Line.Num());
	Bed.Low = -5.;
	Bed.Edge = 1.2;
	Bed.Blend = 2.;
	Bed.Seed = Seed + Roads.Num();
	Bed.Wobble = Chapter == 5 ? 0. : .9;
	Bed.Side = {FVector2D(0., -.45 * Half), FVector2D(.7, 0.), FVector2D(1., 0.)};
	if (Skirt > 0.)
	{
		Bed.Low = -1.1 * Skirt;
		Bed.Edge = 3.;
		Bed.Blend = 5.;
		Bed.Side = {FVector2D(0., Skirt), FVector2D(.5, .55 * Skirt), FVector2D(1., 0.)};
	}
	Roads.Add(Room);
	Roads.Add(Bed);
}

bool FDuckRock::Connect(int32 A, int32 B, double Half, double Steepest, double Skirt)
{
	FWay W;
	W.A = A;
	W.B = B;
	W.Half = Half;
	W.Lane = FMath::Min(3.4, Half * .75);
	if (!FindWay(Spots[A].At, Spots[B].At, Steepest, Half, W.Line)) return false;
	for (int32 I = 1; I < W.Line.Num(); ++I) W.Length += FVector::Distance(W.Line[I - 1], W.Line[I]);
	Pave(W.Line, Half, Skirt);
	Ways.Add(W);
	Raise(Roads, Roads.Num() - 2);
	return true;
}

void FDuckRock::Stair(const FVector& Foot, const FVector& Head, double Half)
{
	const FVector2D Along = FVector2D(Head - Foot).GetSafeNormal();
	const TArray<FVector> Line = {Foot - FVector(Along * 1., 0.), Head + FVector(Along * 1., 0.)};
	FForm Room;
	Room.Shape = EShape::Line;
	Room.bVoid = true;
	Room.Line = Line;
	Room.Wide.Init(Half, 2);
	Room.High = 7.;
	Room.Edge = Room.Blend = 0.;
	FForm Bed = Room;
	Bed.bVoid = false;
	Bed.Low = -5.;
	Bed.High = 0.;
	Bed.Wide.Init(Half + 1., 2);
	Roads.Add(Room);
	Roads.Add(Bed);
	Raise(Roads, Roads.Num() - 2);
	FWay W;
	W.Half = Half;
	W.Lane = Half * .6;
	W.Line = Line;
	W.A = W.B = INDEX_NONE;
	W.Length = FVector::Distance(Foot, Head);
	Ways.Add(W);
}

bool FDuckRock::Throw(const FVector& From, const FVector& To, double Over)
{
	using namespace DuckRock;
	FPad Pad;
	Pad.From = From;
	Pad.To = To;
	const double Top = FMath::Max(From.Z, To.Z);
	for (double Lift = Over; Lift <= Over + 16.; Lift += 4.)
	{
		Pad.Apex = Top + Lift;
		constexpr double Gravity = 17.;
		const double Up = FMath::Sqrt(2. * (Pad.Apex - From.Z) / Gravity), Down = FMath::Sqrt(2. * (Pad.Apex - To.Z) / Gravity);
		bool bFree = true;
		for (double T = .02; T < .96 && bFree; T += .02)
		{
			const double S = T * (Up + Down);
			const FVector P(FMath::Lerp(FVector2D(From), FVector2D(To), T), Pad.Apex - .5 * Gravity * FMath::Square(S - Up));
			const double Room = T > .88 ? .6 : T < .12 ? FMath::Min(1.9, .7 * (P.Z - From.Z + 1.)) : 1.9;
			bFree = Solid(P + FVector(0., 0., 1.)) > Room && Solid(P + FVector(0., 0., 2.6)) > (T < .12 ? 1.4 : .8);
		}
		if (!bFree) continue;
		Pads.Add(Pad);
		return true;
	}
	return false;
}

/** Looks for level ground that nobody gets to, the widest first, and builds a way or a pad */
void FDuckRock::ReachAll()
{
	using namespace DuckRock;
	TArray<FVector> Given;
	for (int32 Round_ = 0; Round_ < 14; ++Round_)
	{
		FindFloors();
		Flood();
		struct FIsle { TArray<FIntPoint> At; };
		TArray<uint8> Seen;
		Seen.Init(0, Floors.Num());
		FIsle Best;
		for (int32 Cell = 0; Cell < Cells * Cells; ++Cell)
		{
			for (int32 F = First[Cell]; F < First[Cell + 1]; ++F)
			{
				if (Seen[F] || !Floors[F].bOpen || Floors[F].bReach) continue;
				FIsle Isle;
				Isle.At.Add(FIntPoint(Cell, F));
				Seen[F] = 1;
				for (int32 I = 0; I < Isle.At.Num(); ++I)
				{
					const FIntPoint At = Isle.At[I];
					Beside(At.X, At.Y, [&](int32 Next, int32 G)
					{
						if (Seen[G]) return;
						Seen[G] = 1;
						Isle.At.Add(FIntPoint(Next, G));
					});
				}
				if (Isle.At.Num() <= Best.At.Num()) continue;
				const FVector Here(CellXY(Isle.At[0].X % Cells, Isle.At[0].X / Cells), Floors[Isle.At[0].Y].Z);
				if (!Given.ContainsByPredicate([&](const FVector& P) { return FVector::Distance(P, Here) < 5.; })) Best = Isle;
			}
		}
		if (Best.At.Num() < 45) return;
		// From its middle to the closest ground that is reached
		FVector Middle(0., 0., 0.);
		auto Place = [&](const FIntPoint& At) { return FVector(CellXY(At.X % Cells, At.X / Cells), Floors[At.Y].Z); };
		for (const FIntPoint& At : Best.At) Middle += Place(At) / Best.At.Num();
		FVector To = Place(Best.At[0]);
		for (const FIntPoint& At : Best.At) if (FVector::Distance(Place(At), Middle) < FVector::Distance(To, Middle)) To = Place(At);
		FVector From(0., 0., 0.);
		double Gap = MAX_dbl;
		for (int32 Cell = 0; Cell < Cells * Cells; ++Cell)
		{
			for (int32 F = First[Cell]; F < First[Cell + 1]; ++F)
			{
				if (!Floors[F].bReach || Floors[F].Room < 8.f || Floors[F].Up < .9f) continue;
				const FVector P = Place(FIntPoint(Cell, F));
				const double Far = FVector2D::Distance(FVector2D(P), FVector2D(To)) + 1.6 * FMath::Abs(P.Z - To.Z);
				if (Far >= Gap || Far < 8.) continue;
				Gap = Far;
				From = P;
			}
		}
		if (Gap > 160.)
		{
			Given.Add(Place(Best.At[0]));
			continue;
		}
		const int32 A = AddSpot(From, 3., ESpot::Ledge), B = AddSpot(To, FMath::Sqrt(double(Best.At.Num())) * .8, ESpot::Ledge);
		if (Connect(A, B, 3.2, .5)) continue;
		Spots.SetNum(Spots.Num() - 2);
		Given.Add(Place(Best.At[0]));
	}
}

/** A road that was laid later may lean over one that was there before: room for a body along all of them */
void FDuckRock::ClearWays()
{
	TArray<FForm> Gaps;
	for (const FWay& W : Ways)
	{
		FForm& F = Gaps.AddDefaulted_GetRef();
		F.Shape = EShape::Line;
		F.bVoid = true;
		F.Line = W.Line;
		F.Wide.Init(FMath::Min(W.Half, 2.), W.Line.Num());
		F.Low = 1.;	// the road itself stays as it is
		F.High = 4.2;
		F.Edge = F.Blend = .8;
	}
	Raise(Gaps, 0);
}

bool FDuckRock::MendWays()
{
	using namespace DuckRock;
	const int32 From = Roads.Num();
	TArray<int32> Seen;	// by floor: the last way that came along
	Seen.Init(INDEX_NONE, Floors.Num());
	for (int32 I = 0; I < Ways.Num(); ++I)
	{
		FWay& W = Ways[I];
		if (W.Line.Num() < 2) continue;
		// How far along the line a floor is, or -1 beside it
		auto Along = [&W, this](int32 Cell, int32 Floor)
		{
			const FVector2D XY = CellXY(Cell % Cells, Cell / Cells);
			double Best = FMath::Max(2.2, .6 * W.Half), At = -1.;	// down the middle, not along its rim
			for (int32 K = 1; K < W.Line.Num(); ++K)
			{
				const FVector2D A(W.Line[K - 1]), D = FVector2D(W.Line[K]) - A;
				const double T = FMath::Clamp(((XY - A) | D) / FMath::Max(D.SizeSquared(), .01), 0., 1.), Aside = (XY - A - D * T).Size();
				if (Aside >= Best || FMath::Abs(FMath::Lerp(W.Line[K - 1].Z, W.Line[K].Z, T) - Floors[Floor].Z) > 3.) continue;
				Best = Aside;
				At = K - 1 + T;
			}
			return At;
		};
		TArray<FIntPoint> Open;
		double Far = 0.;
		// From the one square it begins on: those around may lie beyond the very sill that has to be found
		double Closest = MAX_dbl;
		for (int32 Y = -2; Y <= 2; ++Y)
		{
			for (int32 X = -2; X <= 2; ++X)
			{
				const FVector2D XY = FVector2D(W.Line[0]) + FVector2D(X, Y) * Pitch;
				const int32 F = FloorAt(XY, W.Line[0].Z, 3.);
				if (F == INDEX_NONE || !Floors[F].bOpen) continue;
				const double Gap = FVector::Distance(FVector(CellXY(CellAt(XY) % Cells, CellAt(XY) / Cells), Floors[F].Z), W.Line[0]);
				if (Gap >= Closest) continue;
				Closest = Gap;
				Open.Reset();
				Open.Add(FIntPoint(CellAt(XY), F));
			}
		}
		if (!Open.IsEmpty()) Seen[Open[0].Y] = I;
		for (int32 K = 0; K < Open.Num(); ++K)
		{
			Beside(Open[K].X, Open[K].Y, [&](int32 Next, int32 F)
			{
				if (Seen[F] == I) return;
				const double At = Along(Next, F);
				if (At < 0.) return;
				Seen[F] = I;
				Far = FMath::Max(Far, At);
				Open.Add(FIntPoint(Next, F));
			});
		}
		if (Far > W.Line.Num() - 2.2) continue;
		// The same line at an even slope, with sharp edges
		for (int32 Pass = 0; Pass < 24; ++Pass) for (int32 K = 1; K + 1 < W.Line.Num(); ++K) W.Line[K].Z = .5 * W.Line[K].Z + .25 * (W.Line[K - 1].Z + W.Line[K + 1].Z);
		FForm Room;
		Room.Shape = EShape::Line;
		Room.bVoid = true;
		Room.Line = W.Line;
		Room.Wide.Init(W.Half, W.Line.Num());
		Room.High = 5.5;
		Room.Edge = Room.Blend = .8;
		FForm Bed = Room;
		Bed.bVoid = false;
		Bed.Low = -3.;
		Bed.High = 0.;
		Bed.Wide.Init(W.Half + .4, W.Line.Num());
		Roads.Add(Room);
		Roads.Add(Bed);
	}
	if (Roads.Num() == From) return false;
	Raise(Roads, From);
	return true;
}

bool FDuckRock::NearWay(const FVector& P, double Aside, double Under, double Over) const
{
	using namespace DuckRock;
	for (const FWay& W : Ways)
	{
		for (int32 I = 1; I < W.Line.Num(); ++I)
		{
			const FVector2D A(W.Line[I - 1]), D = FVector2D(W.Line[I]) - A;
			const double T = FMath::Clamp(((FVector2D(P) - A) | D) / FMath::Max(D.SizeSquared(), .01), 0., 1.);
			if ((FVector2D(P) - A - D * T).Size() > W.Half + Aside) continue;
			const double Z = FMath::Lerp(W.Line[I - 1].Z, W.Line[I].Z, T);
			if (Z > P.Z - Under && Z < P.Z + Over) return true;
		}
	}
	return false;
}

void FDuckRock::Walk(int32 Cell, int32 Floor, TArray<float>& Out) const
{
	using namespace DuckRock;
	Out.Init(MAX_flt, Floors.Num());
	// Steps of 2 and 2.8 m: rings of a metre keep them in order
	TArray<TArray<FIntPoint>> Rings;
	Rings.SetNum(1);
	Rings[0].Add(FIntPoint(Cell, Floor));
	Out[Floor] = 0.f;
	for (int32 R = 0; R < Rings.Num(); ++R)
	{
		for (int32 I = 0; I < Rings[R].Num(); ++I)
		{
			const FIntPoint At = Rings[R][I];
			if (int32(Out[At.Y]) != R) continue;
			Beside(At.X, At.Y, [&](int32 Next, int32 F)
			{
				const int32 Gap = FMath::Abs(Next - At.X);
				const float Far = Out[At.Y] + (Gap == 1 || Gap == Cells ? 2.f : 2.83f);
				if (Far >= Out[F]) return;
				Out[F] = Far;
				if (Rings.Num() <= int32(Far)) Rings.SetNum(int32(Far) + 1);
				Rings[int32(Far)].Add(FIntPoint(Next, F));
			});
		}
	}
}

void FDuckRock::AddPads(int32 Wanted)
{
	using namespace DuckRock;
	auto Level = [&](int32 Cell, int32 F)
	{
		if (!Floors[F].bReach || Floors[F].Up < .93f || Floors[F].Room < (Chapter == 3 ? 11.f : 16.f)) return false;
		int32 Num = 0;
		Beside(Cell, F, [&](int32, int32 G) { Num += Floors[G].bReach && FMath::Abs(Floors[G].Z - Floors[F].Z) < .9f ? 1 : 0; });
		return Num >= 8;
	};
	struct FThrow { FVector From, To; double Worth; };
	TArray<FThrow> List;
	TArray<float> Far;
	for (const FSpot& S : Spots)
	{
		if (S.bLost || S.Kind == ESpot::Hall) continue;
		const int32 Cell = CellAt(FVector2D(S.At)), F = FloorAt(FVector2D(S.At), S.At.Z, 2.);
		if (F == INDEX_NONE) continue;
		Walk(Cell, F, Far);
		TArray<FThrow> Mine;
		for (int32 Y = 2; Y < Cells; Y += 4)
		{
			for (int32 X = 2; X < Cells; X += 4)
			{
				const FVector2D XY = CellXY(X, Y);
				const double Gap = FVector2D::Distance(XY, FVector2D(S.At));
				if (Gap < 16. || Gap > 72.) continue;
				const int32 At = Y * Cells + X;
				for (int32 I = First[At]; I < First[At + 1]; ++I)
				{
					if (!Level(At, I) || Far[I] > 9999.f) continue;
					const FVector P(XY, Floors[I].Z);
					const double Rise = S.At.Z - P.Z;
					if (Rise < -6. || Rise > 42. || NearWay(P, -1., 3., 3.)) continue;
					// It has to be seen by who comes along
					const double Worth = Far[I] - 1.3 * Gap + 1.5 * FMath::Max(Rise, 0.) - (NearWay(P, 9., 4., 4.) ? 0. : 40.);
					if (Worth > (Chapter == 3 ? 20. : 55.)) Mine.Add({P, S.At, Worth});
				}
			}
		}
		Mine.StableSort([](const FThrow& A, const FThrow& B) { return A.Worth > B.Worth; });
		if (Mine.Num() > 40) Mine.SetNum(40);
		List.Append(Mine);
	}
	List.StableSort([](const FThrow& A, const FThrow& B) { return A.Worth > B.Worth; });
	for (const FThrow& T : List)
	{
		if (Pads.Num() >= Wanted) return;
		bool bFree = true;
		for (const FPad& P : Pads) bFree &= FVector::Distance(P.From, T.From) > 34. && FVector::Distance(P.To, T.To) > 20. && FVector::Distance(P.To, T.From) > 9.;
		if (!bFree) continue;
		// Land on this side of whatever stands in the middle
		const FVector2D Back = FVector2D(T.From - T.To).GetSafeNormal();
		for (const double Off : {7., 5., 10., -6.})	// not on the chest up there
		{
			const FVector2D XY = FVector2D(T.To) + Back * Off;
			const int32 Cell = CellAt(XY), F = FloorAt(XY, T.To.Z, 3.);
			if (F == INDEX_NONE || !Level(Cell, F)) continue;
			if (Throw(T.From, FVector(CellXY(Cell % Cells, Cell / Cells), Floors[F].Z))) break;
		}
	}
}

void FDuckRock::AddHops(int32 Wanted, FRandomStream& Rng)
{
	using namespace DuckRock;
	FindFloors();
	Flood();
	constexpr double Lift = 2.7;
	TArray<int32> Order;
	for (int32 I = 0; I < Spots.Num(); ++I) if (Spots[I].Kind != ESpot::Hall) Order.Add(I);
	for (int32 I = Order.Num() - 1; I > 0; --I) Order.Swap(I, Rng.RandRange(0, I));
	TArray<FForm> Stones;
	int32 Num = 0;
	for (const int32 I : Order)
	{
		if (Num >= Wanted) break;
		const FSpot& S = Spots[I];
		const int32 Top = FloorAt(FVector2D(S.At), S.At.Z, 3.);
		if (Top == INDEX_NONE || !Floors[Top].bOpen) continue;
		const double Off = Rng.FRand() * UE_DOUBLE_TWO_PI, Side = Rng.FRand() < .5f ? 1. : -1.;
		for (int32 K = 0; K < 16; ++K)
		{
			const double A = Off + K * UE_DOUBLE_TWO_PI / 16.;
			const FVector2D D(FMath::Cos(A), FMath::Sin(A)), Across(-D.Y * Side, D.X * Side);
			// Out to the rim, and down
			double Rim = 0., Z = S.At.Z;
			for (; Rim < 48.; Rim += 1.)
			{
				const int32 F = FloorAt(FVector2D(S.At) + D * (Rim + 1.), Z, 1.6);
				if (F == INDEX_NONE || !Floors[F].bOpen) break;
				Z = Floors[F].Z;
			}
			if (Rim >= 48.) continue;
			const FVector2D Foot = FVector2D(S.At) + D * (Rim + 6.);
			const int32 Cell = CellAt(Foot);
			if (Cell == INDEX_NONE) continue;
			int32 Low = INDEX_NONE;
			for (int32 F = First[Cell]; F < First[Cell + 1]; ++F) if (Floors[F].bReach && Floors[F].Z < Z - 5.5 && Floors[F].Z > Z - 24.) Low = F;
			if (Low == INDEX_NONE) continue;
			const int32 Steps = FMath::CeilToInt32((Z - Floors[Low].Z) / Lift) - 1;
			TArray<FForm> Mine;
			for (int32 N = 1; N <= Steps; ++N)
			{
				const double High = Z - N * Lift;
				const FVector2D From = FVector2D(S.At) + Across * ((N - 1) * 4.1) + D * FMath::Max(0., Rim - 9.);
				double Out = 0.;
				while (Out < 16. && Solid(FVector(From + D * Out, High)) < 0.) Out += .5;
				const FVector2D At = From + D * (Out + 1.2);
				const FVector P(At, High);
				if (Out >= 16. || Solid(P + FVector(D * 1.5, 3.)) < 1.3 || Solid(P + FVector(D * 2., 1.2)) < .6 || NearWay(P, 3., 8.5, 1.5)) break;
				FForm F;
				F.At = At;
				F.Radius = 2.9;
				F.High = High;
				F.Low = High - 3.2;
				F.Seed = Rng.RandRange(1, 1 << 20);
				F.Edge = .8;
				F.Blend = 1.2;
				F.Side = {FVector2D(0., -1.8), FVector2D(.7, 0.), FVector2D(1., 0.)};
				Mine.Add(F);
			}
			if (Mine.Num() != Steps) continue;
			Stones.Append(Mine);
			++Num;
			break;
		}
	}
	Raise(Stones, 0);
	Hops = Num;
}

bool FDuckRock::Build(int32 InChapter, int32 InSeed, int32 Draw, bool bAnyway)
{
	using namespace DuckRock;
	*this = FDuckRock();
	Chapter = InChapter;
	Seed = InSeed;
	FRandomStream Rng(InSeed * 31 + InChapter * 7919 + Draw * 104729);
	for (int32 I = 0; I < 4; ++I) Rng.FRand();
	Field.Init(float(Air), Grid * Grid * Levels);
	if (Chapter == 5) Soft.Init(0, Grid * Grid * Levels);
	const float Size = Rng.FRand();
	Breadth = Size < .4f ? 1. : Size < .72f ? .9 : .8;
	switch (Chapter)
	{
		case 1: Highlands(Rng); break;
		case 2: Mire(Rng); break;
		case 3: Cliffs(Rng); break;
		case 4: Caldera(Rng); break;
		default: Spire(Rng); break;
	}
	if (!Trouble.IsEmpty()) return false;
	Search.Empty();
	ClearWays();
	for (int32 Pass = 0; Pass < 3; ++Pass)
	{
		FindFloors();
		if (!MendWays()) break;
	}
	AddHops(Chapter == 3 ? 5 : 4, Rng);
	FindFloors();
	Flood();
	Judge();
	AddPads(Chapter == 3 ? 10 : 6);
	if (!Trouble.IsEmpty() && !bAnyway) return false;
	Skin();
	return Trouble.IsEmpty();
}

bool FDuckRock::Settle(FSpot& Spot) const
{
	using namespace DuckRock;
	const int32 Far = FMath::Max(1, FMath::CeilToInt32(Spot.Radius / Pitch));
	double Best = MAX_dbl;
	FVector At = Spot.At;
	for (int32 Y = -Far; Y <= Far; ++Y)
	{
		for (int32 X = -Far; X <= Far; ++X)
		{
			const FVector2D XY = FVector2D(Spot.At) + FVector2D(X, Y) * Pitch;
			const int32 F = FloorAt(XY, Spot.At.Z, 5.);
			if (F == INDEX_NONE || !Floors[F].bReach) continue;
			const int32 Cell = CellAt(XY);
			int32 Around = 0;
			Beside(Cell, F, [&](int32, int32 G) { Around += Floors[G].bReach ? 1 : 0; });
			const double Bad = FVector2D(X, Y).Size() * Pitch + 12. * (1. - Floors[F].Up) + 1.5 * FMath::Max(0, 8 - Around);
			if (Bad >= Best) continue;
			Best = Bad;
			At = FVector(CellXY(Cell % Cells, Cell / Cells), Floors[F].Z);
		}
	}
	Spot.At = At;
	return Best < MAX_dbl;
}

void FDuckRock::Judge()
{
	for (int32 I = 0; I < Spots.Num(); ++I)
	{
		if (Settle(Spots[I]))
		{
			// Gates, rifts and camps stand under the sky
			const int32 Cell = CellAt(FVector2D(Spots[I].At));
			if (!Spots[I].bClearing || Floors[First[Cell + 1] - 1].Z < Spots[I].At.Z + .5) continue;
			Spots[I].bClearing = false;
			if (I > 0 && I + 1 < Spots.Num()) continue;
		}
		if (Spots[I].Kind == ESpot::High || Spots[I].Kind == ESpot::Ledge)
		{
			Spots[I].bLost = true;
			continue;
		}
		Trouble = FString::Printf(TEXT("place %d kind %d at %.0f %.0f %.0f is cut off"), I, int32(Spots[I].Kind), Spots[I].At.X, Spots[I].At.Y, Spots[I].At.Z);
		return;
	}
}
