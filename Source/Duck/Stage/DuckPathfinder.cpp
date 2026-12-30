#include "Stage/DuckPathfinder.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Haven/DuckHaven.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckRock.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckShop.h"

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

FVector2D UDuckPathfinder::ToWorld(int32 Index) const
{
	if (Rock) return FDuckRock::CellXY(Squares[Index] % FDuckRock::Cells, Squares[Index] / FDuckRock::Cells) * 100.;
	Index %= Layer;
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
		for (FField& Field : Fields) Field = FField();
		Warmed = 0;
		Connected.Reset();
		Rock.Reset();
		if (const FDuckRegion* Region = Land->GetRegion()) Rock = Region->Rock;
		if (Rock)
		{
			const int32 Num = Rock->Floors.Num();
			Cells.Init(ECell::Unknown, Num);
			Heights.SetNumUninitialized(Num);
			Squares.SetNumUninitialized(Num);
			Brinks.Init(0, Num);
			for (int32 Square = 0; Square + 1 < Rock->First.Num(); ++Square)
			{
				for (int32 I = Rock->First[Square]; I < Rock->First[Square + 1]; ++I)
				{
					Squares[I] = Square;
					Heights[I] = Rock->Floors[I].Z * 100.f;
				}
			}
		}
		else
		{
			Cells.Init(ECell::Unknown, Layer);
			Cells.SetNumZeroed(Layer * 2);
			for (int32 I = Layer; I < Layer * 2; ++I) Cells[I] = ECell::Closed;
			Heights.Init(0.f, Layer * 2);
		}
		CloseUnderShops();
		SetGates();
	}
	return true;
}

/** A cart blocks pawns but is WorldDynamic. Reserve the footprint of the stall, including room for a pawn passing
 *  between grid centres. Its offers have overlap triggers and must not close more ground. */
void UDuckPathfinder::CloseUnderShops()
{
	for (TActorIterator<ADuckShop> It(GetWorld()); It; ++It)
	{
		FVector Center, Extent;
		It->GetActorBounds(true, Center, Extent);
		const FVector2D Padding = FVector2D(Extent) + FVector2D(Cell * .5 + 45.);
		if (Rock)
		{
			for (double Y = Center.Y - Padding.Y; Y <= Center.Y + Padding.Y; Y += Cell * .5)
			{
				for (double X = Center.X - Padding.X; X <= Center.X + Padding.X; X += Cell * .5)
				{
					const int32 Square = FDuckRock::CellAt(FVector2D(X, Y) / 100.);
					if (Square == INDEX_NONE) continue;
					const FVector2D Offset = (FDuckRock::CellXY(Square % FDuckRock::Cells, Square / FDuckRock::Cells) * 100. - FVector2D(Center)).GetAbs();
					if (Offset.X > Padding.X || Offset.Y > Padding.Y) continue;
					for (int32 I = Rock->First[Square]; I < Rock->First[Square + 1]; ++I)
					{
						if (Heights[I] > Center.Z - Extent.Z - 300. && Heights[I] < Center.Z + Extent.Z) Cells[I] = ECell::Closed;
					}
				}
			}
			continue;
		}
		const int32 First = ToIndex(FVector2D(Center) - Padding);
		const int32 Last = ToIndex(FVector2D(Center) + Padding);
		if (First == INDEX_NONE || Last == INDEX_NONE) continue;
		for (int32 Y = First / Side; Y <= Last / Side; ++Y)
		for (int32 X = First % Side; X <= Last % Side; ++X)
		{
			const int32 I = Y * Side + X;
			const FVector2D Offset = (ToWorld(I) - FVector2D(Center)).GetAbs();
			if (Offset.X <= Padding.X && Offset.Y <= Padding.Y) Cells[I] = ECell::Closed;
		}
	}
}

/** Finds the cells of the upper floor and where each bridge meets the ground */
void UDuckPathfinder::SetGates()
{
	Gates.Reset();
	HasGate.Init(false, NumNodes());
	const FDuckRegion* Region = Land->GetRegion();
	if (!Region || Rock) return;
	for (const FDuckRegion::FDeck& Deck : Region->Decks)
	{
		if (!Deck.bOnFoot) continue;
		const FVector2D Wide(Deck.Half + Cell);
		const int32 First = ToIndex(FVector2D::Min(FVector2D(Deck.A), FVector2D(Deck.B)) - Wide), Last = ToIndex(FVector2D::Max(FVector2D(Deck.A), FVector2D(Deck.B)) + Wide);
		if (First == INDEX_NONE || Last == INDEX_NONE) continue;
		for (int32 Y = First / Side; Y <= Last / Side; ++Y)
		for (int32 X = First % Side; X <= Last % Side; ++X)
		{
			const int32 I = Y * Side + X;
			double Z;
			if (Deck.Covers(ToWorld(I), DeckInset, Z)) Cells[Layer + I] = ECell::Unknown;
		}
	}
	for (const FDuckRegion::FDeck& Deck : Region->Decks)
	{
		if (Deck.IsRound() || !Deck.bOnFoot) continue;
		for (const bool bFar : {false, true})
		{
			const FVector End = bFar ? Deck.B : Deck.A;
			const FVector2D Way = FVector2D(bFar ? Deck.A - Deck.B : Deck.B - Deck.A).GetSafeNormal();
			if (FMath::Abs(Land->SampleGroundZ(FVector2D(End), -1000.f) - End.Z) > 60.) continue;	// it hangs from an island
			// The first firm cell of the ground behind the end, and the first one on the bridge
			int32 Up = INDEX_NONE, Down = INDEX_NONE;
			for (double D = 40.; D < 520. && Up == INDEX_NONE; D += 40.)
			{
				for (const double Aside : {0., 70., -70., 130., -130.})
				{
					const int32 I = ToIndex(FVector2D(End) + Way * D + FVector2D(-Way.Y, Way.X) * Aside);
					if (I != INDEX_NONE && IsOpen(Layer + I)) { Up = Layer + I; break; }
				}
			}
			for (double D = 60.; D < 520. && Down == INDEX_NONE; D += 40.)
			{
				const int32 I = ToIndex(FVector2D(End) - Way * D);
				if (IsOpen(I) && FMath::Abs(Heights[I] - End.Z) < 130.) Down = I;
			}
			if (Up == INDEX_NONE || Down == INDEX_NONE) continue;
			Gates.Add(Up, Down);
			Gates.Add(Down, Up);
			HasGate[Up] = true;
			HasGate[Down] = true;
		}
	}
}

bool UDuckPathfinder::Covers(const FVector& Location)
{
	return Sync() && !Land->IsNearBossArena(Location) && !ADuckHaven::IsNear(Location);
}

bool UDuckPathfinder::IsReachable(const FVector& Location)
{
	if (!Covers(Location)) return false;
	if (Rock) return Land->IsReachable(Location);
	const FVector2D XY(Location);
	const int32 Here = Under(XY, Location.Z);
	if (Here >= Layer) return IsOpen(Here) && FMath::Abs(Heights[Here] - Location.Z) < 250.;
	return Land->IsReachable(XY) && FMath::Abs(Land->SampleGroundZ(XY, Location.Z) - Location.Z) < 250.;
}

bool UDuckPathfinder::CanGetOut(const FVector& Feet, const AActor* Hero, bool bStranded)
{
	if (!Covers(Feet)) return true;
	constexpr double Step = 100., Tall = 92., Skin = 3., Hop = 150.;
	constexpr int32 Enough = 450;	// ground this wide is no trap
	const FCollisionShape Body = FCollisionShape::MakeCapsule(40.f, Tall);
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckGetOut), false, Hero);
	const UWorld* World = GetWorld();
	struct FPlace { FVector Feet; bool bSteep; };
	auto Lower = [](const FPlace& A, const FPlace& B) { return A.Feet.Z < B.Feet.Z; };
	auto Key = [&Feet](const FVector& P) { return FIntVector(FMath::RoundToInt32((P.X - Feet.X) / Step), FMath::RoundToInt32((P.Y - Feet.Y) / Step), FMath::RoundToInt32(P.Z / 150.)); };
	TArray<FPlace> Heap;
	TSet<FIntVector> Seen;
	Heap.HeapPush({Feet, false}, Lower);
	Seen.Add(Key(Feet));
	while (!Heap.IsEmpty())
	{
		FPlace At;
		Heap.HeapPop(At, Lower);
		const FVector Middle = At.Feet + FVector(0., 0., Tall + Skin);
		FHitResult Hit;
		// Room to hop, as far as there is headroom
		double Lift = Hop;
		if (World->SweepSingleByObjectType(Hit, Middle, Middle + FVector(0., 0., Hop), FQuat::Identity, Solid, Body, Query)) Lift = FMath::Max(0., Hit.Distance - Skin);
		for (int32 Turn = 0; Turn < 8; ++Turn)
		{
			const FVector Aside = FVector(Step, 0., 0.).RotateAngleAxis(Turn * 45., FVector::UpVector) * (Turn % 2 ? UE_DOUBLE_SQRT_2 : 1.);
			for (const double Up : {Lift, FMath::Min(Lift, 50.)})
			{
				const FVector From = Middle + FVector(0., 0., Up), To = From + Aside;
				if (World->SweepTestByObjectType(From, To, FQuat::Identity, Solid, Body, Query)) continue;
				// Falling into the void cannot reconnect an isolated patch to land.
				if (!World->SweepSingleByObjectType(Hit, To, To - FVector(0., 0., 12000.), FQuat::Identity, Solid, Body, Query))
				{
					if (bStranded) continue;
					return true;
				}
				const FVector Next(FVector2D(To), Hit.Location.Z - Tall);
				if (Next.Z < ADuckWorldBuilder::FallRescueZ)
				{
					if (bStranded) continue;
					return true;
				}
				const bool bSteep = Hit.ImpactNormal.Z < .62;
				// Nobody climbs what he slides down
				if ((bSteep || At.bSteep) && Next.Z > At.Feet.Z - 5.) continue;
				bool bKnown = false;
				Seen.Add(Key(Next), &bKnown);
				if (bKnown) continue;
				// A path cell can also be inside the enclosure. Require room to
				// actually leave it, even when fighting away from the roads.
				if (bStranded)
				{
					if (!bSteep && IsReachable(Next) && IsConnected(Next)) return true;
				}
				else if (FVector::DistSquared2D(Next, Feet) >= FMath::Square(400.)) return true;
				// But a rock out at sea is one, however wide
				if (Seen.Num() > (bStranded ? 2 * Enough : Enough)) return !bStranded;
				Heap.HeapPush({Next, bSteep}, Lower);
			}
		}
	}
	return false;
}

bool UDuckPathfinder::IsConnected(const FVector2D& XY)
{
	return IsConnected(FVector(XY, -1.e6));
}

bool UDuckPathfinder::IsConnected(const FVector& Feet)
{
	if (!Covers(Feet)) return true;
	if (Connected.IsEmpty())
	{
		Connected.Init(false, NumNodes());
		TArray<int32> Open;
		if (const int32 Start = FindOpenCell(FVector2D(Land->StageSpawnCenter), Rock ? &Land->StageSpawnCenter.Z : nullptr); Start != INDEX_NONE)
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
	const int32 Index = Under(FVector2D(Feet), Feet.Z);
	return Index != INDEX_NONE && Connected[Index];
}

void UDuckPathfinder::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// Sample the whole stage in small bites, so that no fight has to wait for it.
	if ((Warmed > 0 && Warmed >= NumNodes()) || GetWorld()->GetNetMode() == NM_Client || !Sync()) return;
	const double Stop = FPlatformTime::Seconds() + 0.0008;
	while (Warmed < NumNodes() && FPlatformTime::Seconds() < Stop)
	{
		for (int32 I = 0; I < 16 && Warmed < NumNodes(); ++I) IsOpen(Warmed++);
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
		if (Rock)
		{
			// Trunks, boulders and ruins count as closed as well
			if (Rock->Floors[Index].bReach && Heights[Index] >= ADuckWorldBuilder::MinLandZ && !GetWorld()->OverlapAnyTestByObjectType(FVector(XY, Heights[Index] + 130.),
				FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(45.f))) State = ECell::Open;
		}
		else if (Index >= Layer)
		{
			double Z;
			if (Land->GetRegion()->FindDeck(XY, 1.e6, 0., Z, DeckInset, true) && !GetWorld()->OverlapAnyTestByObjectType(FVector(XY, Z + 130.),
				FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(45.f)))
			{
				State = ECell::Open;
				Heights[Index] = Z;
			}
		}
		else if (Land->IsReachable(XY))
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

int32 UDuckPathfinder::StepOnRock(int32 From, int32 Square)
{
	if (Square == INDEX_NONE || !IsOpen(From)) return INDEX_NONE;
	const int32 Here = Squares[From];
	if (Square == Here) return From;
	constexpr int32 Wide = FDuckRock::Cells;
	const int32 X = Square % Wide - Here % Wide, Y = Square / Wide - Here / Wide;
	const bool bDiagonal = X != 0 && Y != 0;
	if (!(Rock->Floors[From].Steps & FDuckRock::StepBit(X, Y))) return INDEX_NONE;	// a sill in between
	auto Level = [&](int32 At, double Rise)
	{
		int32 Best = INDEX_NONE;
		for (int32 I = Rock->First[At]; I < Rock->First[At + 1]; ++I)
		{
			const double Gap = FMath::Abs(Heights[I] - Heights[From]);
			if (Gap <= Rise && IsOpen(I)) { Rise = Gap; Best = I; }
		}
		return Best;
	};
	if (bDiagonal && (Level(Here + X, Cell) == INDEX_NONE || Level(Here + Y * Wide, Cell) == INDEX_NONE)) return INDEX_NONE;
	return Level(Square, Cell * (bDiagonal ? UE_DOUBLE_SQRT_2 : 1.));
}

bool UDuckPathfinder::IsBrink(int32 Index)
{
	uint8& State = Brinks[Index];
	if (State != 0) return State == 2;
	State = 1;
	constexpr int32 Wide = FDuckRock::Cells;
	const int32 Here = Squares[Index];
	for (int32 I = 0; I < 9 && State == 1; ++I)
	{
		const int32 X = Here % Wide + I % 3 - 1, Y = Here / Wide + I / 3 - 1;
		if (X < 0 || Y < 0 || X >= Wide || Y >= Wide) { State = 2; break; }
		bool bFirm = false;
		for (int32 F = Rock->First[Y * Wide + X]; F < Rock->First[Y * Wide + X + 1]; ++F) bFirm |= FMath::Abs(Heights[F] - Heights[Index]) < 420.;
		// Nothing to stand on: a wall is fine, air is not
		if (!bFirm && Rock->Solid(FVector(FDuckRock::CellXY(X, Y), Heights[Index] / 100. + .8)) > .2) State = 2;
	}
	return State == 2;
}

bool UDuckPathfinder::IsOverEdge(const FVector& Location, const FVector& Way, double Reach)
{
	if (!Sync() || !Rock) return false;
	const double Feet = Location.Z - 90.;
	for (double Far = 100.; Far <= Reach; Far += 80.)
	{
		const FVector At = Location + Way * Far;
		const int32 Floor = Under(FVector2D(At), Feet + 100.);
		if (Floor != INDEX_NONE && Heights[Floor] > Feet - 380.) continue;
		return Rock->Solid(FVector(At.X, At.Y, Feet + 80.) / 100.) > .2;
	}
	return false;
}

/** Both are next to each other. No steeper than a hero can walk, and never through the corner of something closed. */
bool UDuckPathfinder::CanStep(int32 From, int32 To)
{
	if (From == To) return IsOpen(From);
	if (!IsOpen(From) || !IsOpen(To) || (From < Layer) != (To < Layer)) return false;
	const int32 X = To % Side - From % Side, Y = To / Side - From / Side;
	const bool bDiagonal = X != 0 && Y != 0;
	if (FMath::Abs(Heights[To] - Heights[From]) > Cell * (bDiagonal ? UE_DOUBLE_SQRT_2 : 1.)) return false;
	if (!bDiagonal) return true;
	double Z;
	if (From >= Layer) return Land->GetRegion()->FindDeck((ToWorld(From) + ToWorld(To)) * .5, 1.e6, 0., Z, DeckInset, true);
	return IsOpen(From + X) && IsOpen(From + Y * Side);
}

template <typename TVisit> void UDuckPathfinder::VisitNeighbors(int32 Index, TVisit Visit)
{
	if (Rock)
	{
		constexpr int32 Wide = FDuckRock::Cells;
		const int32 Here = Squares[Index];
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				if ((X == 0 && Y == 0) || Here % Wide + X < 0 || Here / Wide + Y < 0 || Here % Wide + X >= Wide || Here / Wide + Y >= Wide) continue;
				if (const int32 Next = StepOnRock(Index, Here + Y * Wide + X); Next != INDEX_NONE) Visit(Next, float(Cell * (X != 0 && Y != 0 ? UE_DOUBLE_SQRT_2 : 1.)));
			}
		}
		return;
	}
	const int32 X = Index % Side, Y = Index % Layer / Side;
	if (HasGate[Index]) for (auto It = Gates.CreateConstKeyIterator(Index); It; ++It) Visit(It.Value(), float(FVector2D::Distance(ToWorld(Index), ToWorld(It.Value()))));
	// Where a bridge lies flush with the ground one is as good as the other
	if (const int32 Other = Index < Layer ? Index + Layer : Index - Layer; Cells[Other] != ECell::Closed && IsOpen(Other) && FMath::Abs(Heights[Other] - Heights[Index]) < Flush) Visit(Other, 1.f);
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

int32 UDuckPathfinder::Under(const FVector2D& XY, double Feet)
{
	if (Rock)
	{
		const int32 Square = FDuckRock::CellAt(XY / 100.);
		if (Square == INDEX_NONE || Rock->First[Square] == Rock->First[Square + 1]) return INDEX_NONE;
		// Far below everything: whoever does not say where means the land on top
		int32 Best = Rock->First[Square + 1] - 1;
		if (Feet > -1.e5) while (Best > Rock->First[Square] && Heights[Best] > Feet + 150.) --Best;
		return Best;
	}
	const int32 Here = ToIndex(XY);
	double Z;
	if (Here == INDEX_NONE || !Land->GetRegion() || !Land->GetRegion()->FindDeck(XY, Feet, 60., Z, 0., true)) return Here;
	const double Ground = Land->SampleGroundZ(XY, -1.e5f);
	const int32 Closer = Z > Ground ? Here + Layer : Here, Other = Z > Ground ? Here : Here + Layer;
	// At its ends a bridge lies in the ground. One is as good as the other there, so take the one that leads on.
	return FMath::Abs(Z - Ground) < Flush && !IsOpen(Closer) && IsOpen(Other) ? Other : Closer;
}

int32 UDuckPathfinder::FindOpenCell(const FVector2D& XY, const double* Feet)
{
	const int32 Here = Rock || Feet ? Under(XY, Feet ? *Feet : -1.e6) : ToIndex(XY);
	if (Rock)
	{
		if (Here != INDEX_NONE && IsOpen(Here)) return Here;
		int32 Closest = INDEX_NONE;
		double Near = MAX_dbl;
		for (int32 Y = -4; Y <= 4; ++Y)
		{
			for (int32 X = -4; X <= 4; ++X)
			{
				const int32 Square = FDuckRock::CellAt((XY + FVector2D(X, Y) * Cell) / 100.);
				if (Square == INDEX_NONE) continue;
				for (int32 I = Rock->First[Square]; I < Rock->First[Square + 1]; ++I)
				{
					double Dist = FVector2D::Distance(ToWorld(I), XY);
					if (Feet) Dist += 3. * FMath::Max(0., FMath::Abs(Heights[I] - *Feet) - Dist);
					if (Dist >= Near || !IsOpen(I)) continue;
					Closest = I;
					Near = Dist;
				}
			}
		}
		return Closest;
	}
	if (Here == INDEX_NONE || IsOpen(Here)) return Here;
	// On a bridge or an island: the closest part of it that is
	if (Here >= Layer)
	{
		int32 Close = INDEX_NONE;
		double Gap = MAX_dbl;
		for (int32 Y = -2; Y <= 2; ++Y)
		{
			for (int32 X = -2; X <= 2; ++X)
			{
				const int32 Ground = ToIndex(ToWorld(Here) + FVector2D(X, Y) * Cell);
				if (Ground == INDEX_NONE || !IsOpen(Ground + Layer) || FMath::Abs(Heights[Ground + Layer] - *Feet) > 250.) continue;
				const double Dist = FVector2D::Distance(ToWorld(Ground), XY);
				if (Dist < Gap) { Gap = Dist; Close = Ground + Layer; }
			}
		}
		if (Close != INDEX_NONE) return Close;
	}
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
		if (Field.bUsed && FVector::DistSquared2D(Field.Source, Place) < FMath::Square(300.) && FMath::Abs(Field.Source.Z - Place.Z) < 280.)
		{
			Field.LastUse = GFrameCounter;
			return &Field;
		}
		if (Field.LastUse < Use->LastUse) Use = &Field;
	}
	const int32 Source = FindOpenCell(FVector2D(Place), &Place.Z);
	if (Source == INDEX_NONE) return nullptr;

	FField& Field = *Use;
	if (Field.Cost.IsEmpty())
	{
		Field.Cost.Init(MAX_flt, NumNodes());
		Field.Length.Init(0.f, NumNodes());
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
		if (!Rock && Next.Value >= Layer) Around = 8;	// a bridge is all rim
		else VisitNeighbors(Next.Value, [&Around](int32, float) { ++Around; });
		// And nobody runs along a drop who does not have to
		const float Care = Rock && Around < 8 && IsBrink(Next.Value) ? 3.f : Around < 8 ? 1.6f : 1.f;
		VisitNeighbors(Next.Value, [&](int32 To, float Step)
		{
			const float Cost = Next.Key + Step * Care;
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

double UDuckPathfinder::GetWalk(const FField& Field, const FVector& Place)
{
	const int32 Index = FindOpenCell(FVector2D(Place), &Place.Z);
	return Index == INDEX_NONE || Field.Cost[Index] == MAX_flt ? -1. : Field.Length[Index];
}

bool UDuckPathfinder::IsOnNarrowBridge(const FVector& Location)
{
	if (!Sync() || !Land->GetRegion()) return false;
	for (const FDuckRegion::FDeck& Deck : Land->GetRegion()->Decks)
	{
		double Floor;
		if (Deck.IsRound() || Deck.Half > 320. || Deck.Kind == FDuckRegion::EDeck::Land || Deck.Kind == FDuckRegion::EDeck::Shelf || !Deck.Covers(FVector2D(Location), 0., Floor)) continue;
		if (Location.Z > Floor - 50. && Location.Z < Floor + 260.) return true;
	}
	return false;
}

bool UDuckPathfinder::IsLineOpen(const FVector& From, const FVector& To)
{
	return WalkLine(From, To) != INDEX_NONE;
}

int32 UDuckPathfinder::WalkLine(const FVector& From, const FVector& To, bool bSafe)
{
	if (!Sync()) return INDEX_NONE;
	const FVector2D Start(From), End(To);
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(Start, End) / 90.));
	int32 Last = Under(Start, From.Z);
	if (!IsOpen(Last)) return INDEX_NONE;
	if (Rock)
	{
		for (int32 I = 1; I <= Steps && Last != INDEX_NONE; ++I)
		{
			Last = StepOnRock(Last, FDuckRock::CellAt(FMath::Lerp(Start, End, double(I) / Steps) / 100.));
			// A straight line does not run along a drop. Whoever stands beside one may step away from it, or up to it.
			if (bSafe && Last != INDEX_NONE && I > 2 && I < Steps && IsBrink(Last)) return INDEX_NONE;
		}
		return Last;
	}
	for (int32 I = 1; I <= Steps; ++I)
	{
		const FVector2D XY = FMath::Lerp(Start, End, double(I) / Steps);
		int32 Next = ToIndex(XY);
		if (Next == INDEX_NONE) return INDEX_NONE;
		// The cells of a narrow bridge that runs aslant stick out over its edge
		double Floor;
		if (Last >= Layer && !Land->GetRegion()->FindDeck(XY, Heights[Last] + 250., 0., Floor, I > 1 ? 45. : 0., true)
			&& (!IsOpen(Next) || FMath::Abs(Heights[Next] - Heights[Last]) > 130.)) return INDEX_NONE;
		if (Last >= Layer) Next += Layer;
		if (!CanStep(Last, Next))
		{
			// Onto a bridge, or off it
			const int32 Other = Next < Layer ? Next + Layer : Next - Layer;
			if (Cells[Other] == ECell::Closed || !IsOpen(Other) || FMath::Abs(Heights[Other] - Heights[Last]) > 130. || (!Gates.FindPair(Last, Other) && FMath::Abs(Heights[Other] - Heights[Last]) > Flush)) return INDEX_NONE;
			Next = Other;
		}
		Last = Next;
	}
	return Last;
}

bool UDuckPathfinder::Steer(const FVector& From, const FVector& Target, const FVector& Desired, bool bInCombat, FVector& OutHeading)
{
	OutHeading = FVector::ZeroVector;
	if (!Covers(From) || !Covers(Target)) return false;
	const FVector2D Here(From);
	// Below or above him is not there
	auto Leads = [this, &From](const FVector& To)
	{
		const int32 Last = WalkLine(From, To, true);
		return Last != INDEX_NONE && (!Rock || FMath::Abs(Heights[Last] - Heights[Under(FVector2D(To), To.Z)]) < 260.);
	};
	if (bInCombat || (FMath::Abs(From.Z - Target.Z) < 900. && Leads(Target)))
	{
		// Circling and backing off must not end over an edge or against a cliff.
		constexpr double Look = 300.;
		if (Desired.IsNearlyZero() || !IsOpen(Under(Here, From.Z)) || IsLineOpen(From, From + Desired * Look)) return true;
		for (const double Turn : {45., -45., 90., -90., 135., -135.})
		{
			const FVector Way = Desired.RotateAngleAxis(Turn, FVector::UpVector);
			if (!IsLineOpen(From, From + Way * Look)) continue;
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
	const bool bOnGrid = IsOpen(Under(Here, From.Z));
	// Off the grid, get back onto it first.
	bool bReturn = !bOnGrid && FVector2D::DistSquared(Here, Aim) > FMath::Square(90.);
	if (bReturn)
	{
		// Between the last firm ground and the first slab of a bridge there may be no square at all. Going back to the closest one would never end.
		for (const TPair<int32, int32>& Gate : Gates)
		{
			if (Gate.Key >= Layer || FMath::Abs(Heights[Gate.Key] - Feet) > 200.) continue;
			const FVector2D On = ToWorld(Gate.Key), Off = ToWorld(Gate.Value);
			if (FMath::PointDistToSegmentSquared(FVector(Here, 0.), FVector(On, 0.), FVector(Off, 0.)) > FMath::Square(130.)) continue;
			const int32 Ahead = Field->Cost[Gate.Key] < Field->Cost[Gate.Value] ? Gate.Key : Gate.Value;
			if (Field->Cost[Ahead] == MAX_flt || Field->Cost[Ahead] >= Field->Cost[Node] + 1.) continue;
			Node = Ahead;
			Aim = ToWorld(Node);
		}
	}
	for (int32 Step = 0; !bReturn && Step < 11 && Field->Cost[Node] > 0.f; ++Step)
	{
		int32 Best = Node;
		VisitNeighbors(Node, [&](int32 To, float) { if (Field->Cost[To] < Field->Cost[Best]) Best = To; });
		if (Best == Node) break;
		Node = Best;
		if (Step > 0 && (!bOnGrid || !(Rock ? Leads(FVector(ToWorld(Node), Heights[Node])) : IsLineOpen(From, FVector(ToWorld(Node), 0.))))) break;
		Aim = ToWorld(Node);
	}
	OutHeading = FVector(Aim - Here, 0.).GetSafeNormal();
	return true;
}

bool UDuckPathfinder::FindStandingSpot(const FVector2D& XY, double MaxDistance, FVector& OutFeet, double MinDistance, const double* Level)
{
	if (!Covers(FVector(XY, 0.))) return false;
	// Between floors the closest one is not always the closest one on the map: only if there is nothing about as high, any height will do
	for (const bool bLevel : {true, false})
	for (double Radius = 0.; Radius <= MaxDistance && (bLevel || (Rock && Level)); Radius += Cell)
	{
		const int32 Turns = FMath::Max(1, FMath::CeilToInt32(UE_DOUBLE_TWO_PI * Radius / Cell));
		for (int32 Turn = 0; Turn < Turns; ++Turn)
		{
			const FVector2D Spot = XY + FVector2D(Radius, 0.).GetRotated(Turn * 360. / Turns);
			int32 Index = Rock ? Under(Spot, Level ? *Level : -1.e6) : ToIndex(Spot);
			// A floor just overhead is closer than one far below
			if (Rock && Level && Index != INDEX_NONE && Index + 1 < Rock->First[Squares[Index] + 1] && Heights[Index + 1] - *Level < *Level - Heights[Index]) ++Index;
			if (!IsOpen(Index) || !IsConnected(Rock ? FVector(ToWorld(Index), Heights[Index]) : FVector(ToWorld(Index), -1.e6))) continue;
			if (Rock && Rock->Floors[Index].Up < .8f) continue;
			if (Rock && Level && bLevel && FMath::Abs(Heights[Index] - *Level) > 300. + .8 * Radius) continue;
			const FVector Feet(ToWorld(Index), Heights[Index]);
			if (FVector2D::Distance(XY, FVector2D(Feet)) < MinDistance) continue;
			if (!Land->IsSafeStandingSpot(Feet) || !Land->IsClearOfFoliage(Feet, 90.f)) continue;
			OutFeet = Feet;
			return true;
		}
	}
	return false;
}
