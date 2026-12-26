#include "Stage/DuckPathfinder.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Haven/DuckHaven.h"
#include "Stage/DuckWorldBuilder.h"

bool UDuckPathfinder::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDuckPathfinder::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDuckPathfinder, STATGROUP_Tickables);
}

int32 UDuckPathfinder::ToIndex(const FVector2D& XY)
{
	const int32 X = FMath::FloorToInt32(XY.X / Cell) + Half, Y = FMath::FloorToInt32(XY.Y / Cell) + Half;
	return X < 0 || Y < 0 || X >= Side || Y >= Side ? INDEX_NONE : Y * Side + X;
}

FVector2D UDuckPathfinder::ToWorld(int32 Index)
{
	return FVector2D(Index % Side - Half + .5, Index / Side - Half + .5) * Cell;
}

/** Forgets everything when the stage was rebuilt. False on a client or a map without hubs. */
bool UDuckPathfinder::Sync()
{
	if (!Land.IsValid())
	{
		if (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It && It->HasAuthority()) Land = *It;
	}
	if (!Land.IsValid() || Land->GetDistricts().IsEmpty()) return false;
	uint32 Key = GetTypeHash(Land->StageLayoutSeed);
	for (const FVector& Hub : Land->GetDistricts()) Key = HashCombineFast(Key, GetTypeHash(Hub));
	if (Key != LayoutKey || Cells.IsEmpty())
	{
		LayoutKey = Key;
		Cells.Init(ECell::Unknown, Side * Side);
		Heights.Init(0.f, Side * Side);
		for (FField& Field : Fields) Field = FField();
		Warmed = 0;
		Connected.Reset();
	}
	return true;
}

bool UDuckPathfinder::Covers(const FVector& Location)
{
	return Sync() && !Land->IsNearBossArena(Location) && !ADuckHaven::IsNear(Location);
}

bool UDuckPathfinder::IsReachable(const FVector& Location)
{
	const FVector2D XY(Location);
	return Covers(Location) && Land->IsReachable(XY) && FMath::Abs(Land->SampleGroundZ(XY, Location.Z) - Location.Z) < 250.;
}

bool UDuckPathfinder::IsConnected(const FVector2D& XY)
{
	if (!Covers(FVector(XY, 0.))) return true;
	if (Connected.IsEmpty())
	{
		Connected.Init(false, Side * Side);
		TArray<int32> Open;
		if (const int32 Start = FindOpenCell(FVector2D(Land->StageSpawnCenter)); Start != INDEX_NONE)
		{
			Connected[Start] = true;
			Open.Add(Start);
		}
		while (!Open.IsEmpty())
		{
			VisitNeighbors(Open.Pop(EAllowShrinking::No), [&](int32 Next, float)
			{
				if (Connected[Next]) return;
				Connected[Next] = true;
				Open.Add(Next);
			});
		}
	}
	const int32 Index = ToIndex(XY);
	return Index != INDEX_NONE && Connected[Index];
}

void UDuckPathfinder::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// Sample the whole stage in small bites, so that no fight has to wait for it.
	if (Warmed >= Side * Side || GetWorld()->GetNetMode() == NM_Client || !Sync()) return;
	const double Stop = FPlatformTime::Seconds() + 0.0008;
	while (Warmed < Side * Side && FPlatformTime::Seconds() < Stop)
	{
		for (int32 I = 0; I < 16 && Warmed < Side * Side; ++I) IsOpen(Warmed++);
	}
}

bool UDuckPathfinder::IsOpen(int32 Index)
{
	if (Index == INDEX_NONE) return false;
	ECell& State = Cells[Index];
	if (State == ECell::Unknown)
	{
		State = ECell::Closed;
		const FVector2D XY = ToWorld(Index);
		if (Land->IsReachable(XY))
		{
			FVector Normal;
			const float Z = Land->SampleGroundZWithNormal(XY, -1000.f, Normal);
			// Trunks, boulders and ruins count as closed as well.
			if (Z >= ADuckWorldBuilder::MinLandZ && Normal.Z >= 0.71f &&
				!GetWorld()->OverlapAnyTestByObjectType(FVector(XY, Z + 130.), FQuat::Identity,
					FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(45.f)))
			{
				State = ECell::Open;
				Heights[Index] = Z;
			}
		}
	}
	return State == ECell::Open;
}

/** Both are next to each other. No steeper than a hero can walk, and never through the corner of something closed. */
bool UDuckPathfinder::CanStep(int32 From, int32 To)
{
	if (From == To) return IsOpen(From);
	if (!IsOpen(From) || !IsOpen(To)) return false;
	const int32 X = To % Side - From % Side, Y = To / Side - From / Side;
	const bool bDiagonal = X != 0 && Y != 0;
	if (FMath::Abs(Heights[To] - Heights[From]) > Cell * (bDiagonal ? UE_DOUBLE_SQRT_2 : 1.)) return false;
	return !bDiagonal || (IsOpen(From + X) && IsOpen(From + Y * Side));
}

template <typename TVisit> void UDuckPathfinder::VisitNeighbors(int32 Index, TVisit Visit)
{
	const int32 X = Index % Side, Y = Index / Side;
	for (int32 StepY = -1; StepY <= 1; ++StepY)
	{
		for (int32 StepX = -1; StepX <= 1; ++StepX)
		{
			if ((!StepX && !StepY) || X + StepX < 0 || Y + StepY < 0 || X + StepX >= Side || Y + StepY >= Side) continue;
			const int32 Next = Index + StepY * Side + StepX;
			if (CanStep(Index, Next)) Visit(Next, float(Cell * (StepX && StepY ? UE_DOUBLE_SQRT_2 : 1.)));
		}
	}
}

int32 UDuckPathfinder::FindOpenCell(const FVector2D& XY, const double* Feet)
{
	const int32 Here = ToIndex(XY);
	if (Here == INDEX_NONE || IsOpen(Here)) return Here;
	// Beside a boulder or up on a ledge: the closest ground that belongs to the grid.
	int32 Best = INDEX_NONE;
	double BestDist = MAX_dbl;
	for (int32 Y = -4; Y <= 4; ++Y)
	{
		for (int32 X = -4; X <= 4; ++X)
		{
			const FVector2D Spot = ToWorld(Here) + FVector2D(X, Y) * Cell;
			double Dist = FVector2D::Distance(Spot, XY);
			if (Dist >= BestDist) continue;
			const int32 Index = ToIndex(Spot);
			if (!IsOpen(Index)) continue;
			if (Feet) Dist += 3. * FMath::Max(0., FMath::Abs(Heights[Index] - *Feet) - Dist);
			if (Dist >= BestDist) continue;
			Best = Index;
			BestDist = Dist;
		}
	}
	return Best;
}

const UDuckPathfinder::FField* UDuckPathfinder::FindField(const FVector& Place)
{
	if (!Covers(Place)) return nullptr;
	FField* Use = &Fields[0];
	for (FField& Field : Fields)
	{
		if (Field.bUsed && FVector::DistSquared2D(Field.Source, Place) < FMath::Square(300.))
		{
			Field.LastUse = GFrameCounter;
			return &Field;
		}
		if (Field.LastUse < Use->LastUse) Use = &Field;
	}
	const int32 Source = FindOpenCell(FVector2D(Place));
	if (Source == INDEX_NONE) return nullptr;

	FField& Field = *Use;
	if (Field.Cost.IsEmpty())
	{
		Field.Cost.Init(MAX_flt, Side * Side);
		Field.Length.Init(0.f, Side * Side);
	}
	for (const int32 Index : Field.Reached) Field.Cost[Index] = MAX_flt;
	Field.Reached.Reset();
	Field.Source = Place;
	Field.LastUse = GFrameCounter;
	Field.bUsed = true;

	typedef TPair<float, int32> FOpen;
	auto Nearer = [](const FOpen& A, const FOpen& B) { return A.Key < B.Key; };
	TArray<FOpen> Heap;
	Field.Cost[Source] = Field.Length[Source] = 0.f;
	Field.Reached.Add(Source);
	Heap.HeapPush(FOpen(0.f, Source), Nearer);
	while (!Heap.IsEmpty())
	{
		FOpen Next;
		Heap.HeapPop(Next, Nearer);
		if (Next.Key > Field.Cost[Next.Value]) continue;
		// Prefer the middle of a valley. Big creatures get caught on its walls.
		int32 Around = 0;
		VisitNeighbors(Next.Value, [&Around](int32, float) { ++Around; });
		VisitNeighbors(Next.Value, [&](int32 To, float Step)
		{
			const float Cost = Next.Key + Step * (Around < 8 ? 1.6f : 1.f);
			const float Length = Field.Length[Next.Value] + Step;
			if (Length > FieldRange || Cost >= Field.Cost[To]) return;
			if (Field.Cost[To] == MAX_flt) Field.Reached.Add(To);
			Field.Cost[To] = Cost;
			Field.Length[To] = Length;
			Heap.HeapPush(FOpen(Cost, To), Nearer);
		});
	}
	return &Field;
}

double UDuckPathfinder::GetWalk(const FField& Field, const FVector2D& XY)
{
	const int32 Index = FindOpenCell(XY);
	return Index == INDEX_NONE || Field.Cost[Index] == MAX_flt ? -1. : Field.Length[Index];
}

bool UDuckPathfinder::IsLineOpen(const FVector2D& From, const FVector2D& To)
{
	if (!Sync()) return false;
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / 90.));
	int32 Last = ToIndex(From);
	if (!IsOpen(Last)) return false;
	for (int32 I = 1; I <= Steps; ++I)
	{
		const int32 Next = ToIndex(FMath::Lerp(From, To, double(I) / Steps));
		if (Next == INDEX_NONE || !CanStep(Last, Next)) return false;
		Last = Next;
	}
	return true;
}

bool UDuckPathfinder::Steer(const FVector& From, const FVector& Target, const FVector& Desired, bool bInCombat, FVector& OutHeading)
{
	OutHeading = FVector::ZeroVector;
	if (!Covers(From) || !Covers(Target)) return false;
	const FVector2D Here(From);
	if (bInCombat || IsLineOpen(Here, FVector2D(Target)))
	{
		// Circling and backing off must not end over an edge or against a cliff.
		constexpr double Look = 300.;
		if (Desired.IsNearlyZero() || !IsOpen(ToIndex(Here)) || IsLineOpen(Here, Here + FVector2D(Desired) * Look)) return true;
		for (const double Turn : {45., -45., 90., -90., 135., -135.})
		{
			const FVector Way = Desired.RotateAngleAxis(Turn, FVector::UpVector);
			if (!IsLineOpen(Here, Here + FVector2D(Way) * Look)) continue;
			OutHeading = Way;
			return true;
		}
		return true;
	}

	const FField* Field = FindField(Target);
	const double Feet = From.Z - 90.;
	int32 Node = FindOpenCell(Here, &Feet);
	if (!Field || Node == INDEX_NONE || Field->Cost[Node] == MAX_flt) return false;
	// Follow the shortest way for a few steps and head for the last point that can be reached in a straight line.
	FVector2D Aim = ToWorld(Node);
	const bool bOnGrid = IsOpen(ToIndex(Here));
	// Off the grid, get back onto it first.
	const bool bReturn = !bOnGrid && FVector2D::DistSquared(Here, Aim) > FMath::Square(90.);
	for (int32 Step = 0; !bReturn && Step < 11 && Field->Cost[Node] > 0.f; ++Step)
	{
		int32 Best = Node;
		VisitNeighbors(Node, [&](int32 To, float) { if (Field->Cost[To] < Field->Cost[Best]) Best = To; });
		if (Best == Node) break;
		Node = Best;
		if (Step > 0 && (!bOnGrid || !IsLineOpen(Here, ToWorld(Node)))) break;
		Aim = ToWorld(Node);
	}
	OutHeading = FVector(Aim - Here, 0.).GetSafeNormal();
	return true;
}

bool UDuckPathfinder::FindStandingSpot(const FVector2D& XY, double MaxDistance, FVector& OutFeet)
{
	if (!Covers(FVector(XY, 0.))) return false;
	for (double Radius = 0.; Radius <= MaxDistance; Radius += Cell)
	{
		const int32 Turns = FMath::Max(1, FMath::CeilToInt32(UE_DOUBLE_TWO_PI * Radius / Cell));
		for (int32 Turn = 0; Turn < Turns; ++Turn)
		{
			const int32 Index = ToIndex(XY + FVector2D(Radius, 0.).GetRotated(Turn * 360. / Turns));
			if (!IsOpen(Index) || !IsConnected(ToWorld(Index))) continue;
			const FVector Feet(ToWorld(Index), Heights[Index]);
			if (!Land->IsSafeStandingSpot(Feet) || !Land->IsClearOfFoliage(Feet, 90.f)) continue;
			OutFeet = Feet;
			return true;
		}
	}
	return false;
}
