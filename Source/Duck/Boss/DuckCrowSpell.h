#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckCrowSpell.generated.h"

class ADuckCrowKing;
class ADuckPlayerCharacter;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UPostProcessComponent;
class UStaticMeshComponent;

UENUM()
enum class EDuckCrowSpell : uint8
{
	Scythe,		// His blade: out along a curve, one and a half circles, and home along another curve
	Web,		// Threads between five feathers: a star that snaps stroke by stroke inside a fence that closes at the end
	Storm,		// Three curved arms of crows that turn round one point, and once turn back
	Night		// The dark, and the shadow of whoever is above it
};

/** The big spells of Malcor's first two phases. All of it follows from the time it began and a few replicated values. He deals the damage. */
UCLASS()
class DUCK_API ADuckCrowSpell : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowSpell();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) EDuckCrowSpell Kind = EDuckCrowSpell::Scythe;
	UPROPERTY(Replicated) double StartTime = 0.;
	UPROPERTY(ReplicatedUsing = OnRep_Points) TArray<FVector_NetQuantize> Points;	// Curve of the scythe, or the feathers of the web
	UPROPERTY(ReplicatedUsing = OnRep_Points) TArray<FVector_NetQuantize> Back;		// The way home, known once it circles
	UPROPERTY(Replicated) float Delay = 0.f;	// The blade leaves his hand this long after its mark appears
	UPROPERTY(Replicated) float Pace = 1700.f;
	UPROPERTY(Replicated) float Angle = 0.f;	// Of the first arm of the storm, radians
	UPROPERTY(Replicated) float Hand = 1.f;		// 1 or -1: which way it turns
	UPROPERTY(Replicated) uint8 Broken = 0;		// A bit for each feather of the web that is gone
	UPROPERTY(Replicated) FVector_NetQuantize Spot = FVector::ZeroVector;	// Of the shadow
	UPROPERTY(Replicated) float Grown = 0.f;	// How near he is above it, 0 to 1. Below 0 there is no shadow.
	UPROPERTY(Replicated) bool bOver = false;	// The night lifts

	static ADuckCrowSpell* Begin(ADuckCrowKing& King, EDuckCrowSpell Kind, const FVector& Place, TFunctionRef<void(ADuckCrowSpell&)> Setup);
	float GetAge() const;
	/** Server: what touching it costs this player right now, 0 for nothing. Each blow counts once. */
	float Touch(const ADuckPlayerCharacter& Player);

	// The scythe
	static constexpr float ScytheWidth = 175.f, LoopRadius = 210.f;
	float OutSeconds() const { return Out.Length / Pace; }
	float LoopSeconds() const { return 3.f * UE_PI * LoopRadius / Pace; }
	float BackSeconds() const { return Home.Length / Pace; }
	float ReturnTime() const { return Delay + OutSeconds() + LoopSeconds(); }
	FVector GetLoopEnd() const;
	FVector GetBlade(float Age) const;
	bool IsFlying(float Age) const { return Age >= Delay && (Home.Length <= 0.f || Age <= ReturnTime() + BackSeconds()); }
	void ComeBack(const TArray<FVector>& Curve);

	// The web
	static constexpr int32 Strokes = 5;
	static constexpr float WebGrow = .6f, StrokeStep = .38f, StrokeHeat = .66f, StrokeWidth = 62.f;
	static constexpr float NooseStart = WebGrow + 4 * StrokeStep + StrokeHeat + .25f, NooseWarn = .6f, NooseSeconds = .85f;
	static constexpr float WebSeconds = NooseStart + NooseWarn + NooseSeconds;
	static constexpr float FenceHeight = 50.f;
	/** One stroke of the star. False when a feather of it is gone. */
	bool GetStroke(int32 Index, FVector& From, FVector& To) const;
	bool GetFence(int32 Index, float Age, FVector& From, FVector& To) const;
	static float SnapTime(int32 Stroke) { return WebGrow + Stroke * StrokeStep + StrokeHeat; }

	// The storm
	static constexpr int32 Arms = 3;
	static constexpr float ArmWidth = 125.f, StormEye = 300.f, StormReach = 5300.f;
	static constexpr float StormRise = 1.35f, TurnSign = 4.6f, TurnBack = 5.7f, StormSeconds = 8.9f;
	static float Whirl(float Age);		// Radians a second, before Hand
	float GetArm(int32 Index, double Radius, float Age) const;
	// Three scythes run against the storm, on a circle that creeps to where its prey runs.
	static constexpr int32 Saws = 3;
	static constexpr float SawWidth = 115.f, SawPace = 1.8f, SawCreep = 170.f;
	UPROPERTY(Replicated) float SawAngle = 0.f;		// Of the first one at the start, radians
	UPROPERTY(Replicated) float Orbit = 900.f;
	FVector GetSaw(int32 Index, float Age, double Radius) const;

	// The shadow
	static constexpr float ShadowRadius = 290.f;

protected:
	struct FCurve
	{
		TArray<FVector> Places;
		TArray<float> Runs;
		float Length = 0.f;
		FVector At(float Run) const;
	};
	UFUNCTION() void OnRep_Points();
	FCurve Trace(const TArray<FVector_NetQuantize>& Bezier) const;
	double FloorAt(const FVector& Place) const;

	void DrawScythe(float Age);
	void DrawWeb(float Age);
	void DrawStorm(float Age);
	void DrawNight(float Age, float DeltaTime);
	void Bar(TArray<FTransform>& Into, const FVector& From, const FVector& To, float Wide, float Tall, float Lift) const;
	void Flap(const FTransform& Bird, float Beat);

	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Dim;		// Bars of cool violet
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Hot;		// The same, about to strike
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Bodies;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Wings;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Arcs;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Transient) TObjectPtr<UPostProcessComponent> Dark;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Pool;
	TArray<FTransform> DimBars, HotBars, Birds, Feathers;

	float Turned(float Age) const;		// Radians the storm has turned, before Hand
	void Spin(int32 Index, const FVector& Center, float Turn, float Age);
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Blades;
	float ShownOrbit = 0.f;
	FCurve Out, Home;
	float FloorHeight = 0.f;
	FVector Shown = FVector::ZeroVector;
	TMap<TWeakObjectPtr<const AActor>, double> Struck;
	TMap<TWeakObjectPtr<const AActor>, uint32> Passed;
};
