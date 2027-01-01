#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckCrowSun.generated.h"

class ADuckCrowKing;
class UInstancedStaticMeshComponent;

UENUM()
enum class EDuckCrowSun : uint8
{
	Dial,	// Hands of light that turn round him
	Wings,	// Two wings as wide as the hall
	Fall	// Drops of the sun, and he himself as the last one
};

USTRUCT()
struct FDuckSunDrop
{
	GENERATED_BODY()
	UPROPERTY() FVector_NetQuantize Place = FVector::ZeroVector;
	UPROPERTY() float At = 0.f;		// Lands this many seconds after the actor began
};

/** What Malcor does with the light he drinks. All of it follows from the time it began, so each machine draws it alone. He deals the damage. */
UCLASS()
class DUCK_API ADuckCrowSun : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowSun();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static ADuckCrowSun* Begin(ADuckCrowKing& King, EDuckCrowSun Kind, const FVector& Floor, float Yaw);
	float GetAge() const;

	UPROPERTY(Replicated) EDuckCrowSun Kind = EDuckCrowSun::Dial;
	UPROPERTY(Replicated) TObjectPtr<ADuckCrowKing> King;
	UPROPERTY(Replicated) double StartTime = 0.;
	UPROPERTY(Replicated) float Hand = 1.f;			// Which way the first hand turns, or which wing falls first
	UPROPERTY(Replicated) float End = 1.e6f;		// Everything is gone by then

	// --- The dial. The actor looks where the first hand starts.
	static constexpr float DialWarn = 1.1f, DialLength = 4200.f, DialHalf = 58.f, DialCore = 130.f;
	UPROPERTY(Replicated) int32 Hands = 1;
	UPROPERTY(Replicated) float Rate = 45.f;		// Degrees per second
	UPROPERTY(Replicated) float SecondYaw = 0.f;
	float GetTurned(float Age) const;
	float GetHandYaw(int32 Index, float Age) const;
	float GetHandWay(int32 Index) const { return Index ? -Hand : Hand; }
	/** Seconds until the edge of this hand reaches the point. Very long when it never does. */
	float GetArrival(int32 Index, const FVector& Point) const;

	// --- The wings. The actor looks along the line between the two halves.
	static constexpr float WingOver = 120.f;		// How far each half reaches over the middle
	static constexpr float WingBack = 1200.f;
	static constexpr float ShutTime = .42f;
	UPROPERTY(Replicated) float Reach = 2000.f;
	UPROPERTY(Replicated) float Strip = 150.f;		// Half width of what the last beat leaves free
	UPROPERTY(Replicated) FVector_NetQuantize10 Beats = FVector::ZeroVector;	// When the two halves and both walls land
	UPROPERTY(Replicated) float ShutYaw = 0.f;
	/** How far the walls still are from the middle. Negative while there are none. */
	float GetWall(float Age) const;

	// --- The fall
	static constexpr float DropRadius = 170.f, BurnRadius = 125.f, BurnTime = 2.4f, DropTime = .6f;
	static constexpr float CometTime = .34f;
	UPROPERTY(Replicated) TArray<FDuckSunDrop> Drops;
	UPROPERTY(Replicated) FDuckSunDrop Comet;		// At is 0 until he has chosen his place
	UPROPERTY(Replicated) float Gathered = 1.e6f;	// He calls all fire on the floor back to himself
	bool IsBurning(const FDuckSunDrop& Drop, float Age) const { return Age > Drop.At && Age < FMath::Min(Drop.At + BurnTime, Gathered); }

protected:
	void Draw();
	void DrawDial(float Age);
	void DrawWings(float Age);
	void DrawFall(float Age);
	void AddFlame(const FVector& Place, float Tall, float Fat, float Seed);
	void AddLine(const FVector& From, const FVector& To, float Wide);

	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Beams;	// One metre along +X
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Flames;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Lines;	// Warnings, in the colour of his marks
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Quills;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Stars;
	TArray<FTransform> BeamAt, FlameAt, LineAt, QuillAt, StarAt;
};
