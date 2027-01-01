#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckCrowShadow.generated.h"

class ADuckCrowKing;
class ADuckPlayerCharacter;
class UDuckCrowBody;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class USpotLightComponent;
class UStaticMeshComponent;

/** One throw from hand to hand */
USTRUCT()
struct FDuckCrowToss
{
	GENERATED_BODY()

	UPROPERTY() TObjectPtr<AActor> From;
	UPROPERTY() TObjectPtr<AActor> To;
	UPROPERTY() double Start = 0.;		// Of the wind-up
	UPROPERTY() float Windup = 0.f;
	UPROPERTY() float Flight = 0.f;
};

/** The scythe between Malcor and his shade, and the line on the floor along which it rolls. The line follows both of them. */
UCLASS()
class DUCK_API ADuckCrowScythe : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowScythe();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static constexpr float HalfWidth = 110.f;
	void Throw(AActor& From, AActor& To, float Windup, float Flight);
	bool IsFlying() const;
	/** True once per throw for each player the wheel rolls over */
	bool Touches(const ADuckPlayerCharacter& Player, float DeltaTime);
	/** Both ends of the line, on the floor */
	bool GetLine(FVector& A, FVector& B) const;

protected:
	UPROPERTY(Replicated) FDuckCrowToss Toss;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Blade;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Arcs;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Line;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glow;
	TSet<TWeakObjectPtr<const AActor>> Touched;
	float GetAge() const;
	void Draw();
};

/** The shade as a flood of black thorns over the whole hall. Islands of light keep it off. Malcor deals the damage. */
UCLASS()
class DUCK_API ADuckCrowGloom : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowGloom();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static constexpr int32 Bites = 3;
	static constexpr float BiteTimes[Bites] = {2.5f, 4.3f, 5.9f};
	static constexpr float Radii[Bites] = {350.f, 300.f, 255.f};
	static constexpr float Recede = 6.3f, Gone = 7.05f;
	static constexpr float Reach = 3400.f;

	/** Bites places for each island, one after the other */
	UPROPERTY(Replicated) TArray<FVector_NetQuantize> Spots;
	UPROPERTY(Replicated) double StartTime = 0.;
	UPROPERTY(Replicated) FVector_NetQuantize Home = FVector::ZeroVector;	// Where it gathers again

	float GetAge() const;
	int32 GetIslands() const { return Spots.Num() / Bites; }
	/** Where the island is at this age, and how wide */
	FVector GetIsland(int32 Index, float Age, float& Radius) const;
	bool IsLit(const FVector& Feet, float Margin = 20.f) const;

protected:
	struct FThorn { FVector Root; float Tall, Phase; };
	TArray<FThorn> Thorns;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Carpet;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Rims;
	UPROPERTY(Transient) TArray<TObjectPtr<USpotLightComponent>> Lamps;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Skin;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glow;
	void Draw();
};

/** What is left of the shade after he has swallowed it: an afterimage that repeats his cuts */
UCLASS()
class DUCK_API ADuckCrowEcho : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowEcho();
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	static ADuckCrowEcho* Begin(ADuckCrowKing& King);
	UDuckCrowBody* GetBody() const { return Body; }
	/** Stands here and strikes after so many seconds, then fades */
	void Repeat(const FVector& Floor, const FRotator& Facing, uint8 Pose, float Delay);
	/** Flies into its master, and is gone */
	void FlyInto(const FVector& From, const FVector& Mouth, float Seconds);
	bool IsFree() const { return Left <= 0.f; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "Crow") TObjectPtr<UDuckCrowBody> Body;
	UPROPERTY(Replicated) FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY(Replicated) FVector_NetQuantize Goal = FVector::ZeroVector;
	UPROPERTY(Replicated) double FlyStart = 0.;
	UPROPERTY(Replicated) float FlySeconds = 0.f;
	float Left = 0.f;		// Server only
};
