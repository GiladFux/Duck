#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckFoxMark.generated.h"

class UInstancedStaticMeshComponent;
class USpotLightComponent;
class UStaticMeshComponent;

UENUM()
enum class EDuckFoxMarkShape : uint8
{
	Lane,		// From the actor along its forward axis
	Fan,		// Part of a circle around the forward axis, or all of it
	Wave,		// Ring of low flames that runs outward. Jump over it.
	FireRing,	// Ring of tall flames that closes in and wanders off. Stay inside.
	Stage		// Pale moonlit ritual disc & overhead spotlight for Masquerade shadow contrast.
};

/** Foxfire drawn on the ground: where an attack will land, or where the fire is. It only shows; Sorrel deals the damage. */
UCLASS()
class DUCK_API ADuckFoxMark : public AActor
{
	GENERATED_BODY()

public:
	ADuckFoxMark();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) EDuckFoxMarkShape Shape = EDuckFoxMarkShape::Lane;
	UPROPERTY(Replicated) float Length = 0.f;		// Lane length, or outer radius
	UPROPERTY(Replicated) float Width = 0.f;		// Half width of a lane, half angle of a fan, start radius of a ring
	UPROPERTY(Replicated) float Duration = 1.f;		// Until it lands, or for a ring until it has reached its last radius
	UPROPERTY(Replicated) float Hold = 0.f;			// How long a fire ring wanders once it is small
	UPROPERTY(Replicated) FVector_NetQuantize Goal = FVector::ZeroVector;	// Where a fire ring wanders to
	UPROPERTY(Replicated) double StartTime = 0.;
	UPROPERTY(Replicated) FColor Tint = FColor(0, 0, 0, 0);	// Colour of the caster. Without alpha it is foxfire.

	static ADuckFoxMark* Lane(AActor& Caster, const FVector& From, const FVector& To, float HalfWidth, float Windup);
	static ADuckFoxMark* Fan(AActor& Caster, const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Windup);
	static ADuckFoxMark* Wave(AActor& Caster, const FVector& Center, float From, float To, float Seconds);
	static ADuckFoxMark* FireRing(AActor& Caster, const FVector& Center, const FVector& Goal, float From, float To, float Closing, float Holding);
	static ADuckFoxMark* Stage(AActor& Caster, const FVector& Center, float Radius, float Seconds);

	float GetAge() const;
	float GetRadius() const;
	FVector GetCenter() const;

protected:
	static ADuckFoxMark* Begin(AActor& Caster, const FVector& Place, const FRotator& Facing, EDuckFoxMarkShape Shape);
	ADuckFoxMark* Finish(float LifeSeconds);
	void Draw();
	void Put(UInstancedStaticMeshComponent* Mesh, int32& Used, const FVector& Place, const FRotator& Turn, const FVector& Scale) const;
	float FloorAt(const FVector& Place) const;
	bool IsRing() const { return Shape == EDuckFoxMarkShape::Wave || Shape == EDuckFoxMarkShape::FireRing; }

	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Outline;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Fill;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Flames;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> StageDisc;
	UPROPERTY(Transient) TObjectPtr<USpotLightComponent> StageLight;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glow;
	TArray<float> Floors;
	float Seen = 0.f;
};
