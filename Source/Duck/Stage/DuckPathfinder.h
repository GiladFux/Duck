#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DuckPathfinder.generated.h"

class ADuckWorldBuilder;
struct FDuckRock;

/**
 * Walking distances over the generated stage. Server only.
 * There is no nav mesh: the ground is sampled once into a grid and distances spread over it like water.
 * Islands and bridges above the ground are a second grid, joined to the first where a bridge ends.
 * On a land of rock (FDuckRock) every floor of it is a node of its own instead, so halls and the land above them are apart.
 * The classic Highlands, the boss arena and Duck Haven are not covered, so every query there says "unknown".
 */
UCLASS()
class DUCK_API UDuckPathfinder : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Distance on foot from one place to every cell within reach of it */
	struct FField
	{
		FVector Source = FVector::ZeroVector;
		TArray<float> Cost;	// Ranks the ways. MAX_flt where the walk is longer than FieldRange or there is none
		TArray<float> Length;	// Of that way in cm
		TArray<int32> Reached;
		uint64 LastUse = 0;
		bool bUsed = false;
	};
	static constexpr float FieldRange = 12000.f;

	static UDuckPathfinder* Get(const UWorld* World) { return World ? World->GetSubsystem<UDuckPathfinder>() : nullptr; }

	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Reward placement can change the obstacles without changing the layout seed. */
	void InvalidateObstacles() { Cells.Reset(); }

	/** Distances to and from Place, shared by everyone who asks about roughly the same place. Null where nothing is known. Use it at once. */
	const FField* FindField(const FVector& Place);
	/** Walk between the field's source and Place, or a negative number if there is none within FieldRange */
	double GetWalk(const FField& Field, const FVector& Place);

	/** Between two edges, with nothing to walk around: here a way aside is a way down */
	bool IsOnNarrowBridge(const FVector& Location);
	/** On a land of rock: a step or two this way goes down a drop */
	bool IsOverEdge(const FVector& Location, const FVector& Way, double Reach = 260.);
	/** A walker can go straight from one to the other. Only the height of From matters. */
	bool IsLineOpen(const FVector& From, const FVector& To);

	/**
	 * Direction to walk. Zero means Desired is fine: the way is clear and does not lead over an edge.
	 * bInCombat keeps the caller's own footwork while its target is close and in sight.
	 * False if this place is not covered or there is no way.
	 */
	bool Steer(const FVector& From, const FVector& Target, const FVector& Desired, bool bInCombat, FVector& OutHeading);

	/** The closest level, open, reachable ground to XY. Feet height. With Level, the floor closest to that height; without, the land on top. */
	bool FindStandingSpot(const FVector2D& XY, double MaxDistance, FVector& OutFeet, double MinDistance = 0., const double* Level = nullptr);

	/** A body fits all the way from the spawn to the ground here, past cliffs and scenery. True where nothing is known. */
	bool IsConnected(const FVector2D& XY);
	/** The same for whichever floor is closer to these feet */
	bool IsConnected(const FVector& Feet);

	/** Whether Location is on the generated island rather than in the arena, in the haven or on the classic map */
	bool Covers(const FVector& Location);

	/** Location is over walkable ground and no more than a jump above it. Only for places that are covered. */
	bool IsReachable(const FVector& Location);

	/**
	 * Tries the ground around Feet with a body of a hero's size, past scenery and caves: he walks, hops and drops.
	 * False only if every way ends within a small place. Costs some milliseconds, so ask when somebody seems stuck.
	 */
	bool CanGetOut(const FVector& Feet, const AActor* Hero, bool bStranded);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	// The same squares as FDuckRegion, sampled in their middle, so both agree on what connects.
	static constexpr double Cell = 200.;
	static constexpr int32 Half = 135;
	static constexpr int32 Side = Half * 2;
	static constexpr int32 Layer = Side * Side;	// from the ground to the floor above it
	static constexpr double DeckInset = 30.;
	static constexpr double Flush = 45.;	// anyone steps this high
	enum class ECell : uint8 { Unknown, Open, Closed };

	TWeakObjectPtr<const ADuckWorldBuilder> Land;
	uint32 LayoutKey = 0;
	TSharedPtr<const FDuckRock> Rock;
	TArray<int32> Squares;	// of every floor of the rock
	TArray<uint8> Brinks;	// 0 where nobody has looked yet, 1 firm all around, 2 beside a drop
	TArray<ECell> Cells;
	TArray<float> Heights;
	FField Fields[8];
	int32 Warmed = 0;
	TBitArray<> Connected;	// Empty until somebody asks
	TMultiMap<int32, int32> Gates;	// between the ground and a bridge that ends there
	TBitArray<> HasGate;

	bool Sync();
	void CloseUnderShops();
	int32 NumNodes() const { return Cells.Num(); }
	bool IsOpen(int32 Index);
	bool CanStep(int32 From, int32 To);
	/** With a height, ground on the same level wins over closer ground up or down a cliff. Without one it is the ground. */
	int32 FindOpenCell(const FVector2D& XY, const double* Feet = nullptr);
	/** The cell under these feet, on whichever floor. Need not be open. */
	int32 Under(const FVector2D& XY, double Feet);
	void SetGates();
	static int32 ToIndex(const FVector2D& XY);
	FVector2D ToWorld(int32 Index) const;
	/** The node where a straight walk ends, or INDEX_NONE if it is stopped before */
	int32 WalkLine(const FVector& From, const FVector& To, bool bSafe = false);
	/** The floor in that square that can be stepped onto */
	int32 StepOnRock(int32 From, int32 Square);
	/** There is a drop right beside this floor */
	bool IsBrink(int32 Index);
	template <typename TVisit> void VisitNeighbors(int32 Index, TVisit Visit);
};
