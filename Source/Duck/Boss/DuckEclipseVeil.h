#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckBossBody.h"
#include "Boss/DuckDuelBoss.h"
#include "DuckEclipseVeil.generated.h"

class ADuckEclipseVeil;
class ADuckWorldBuilder;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

/** The sun belongs to her right hand and is held high, the moon to her left and is held low: the pose alone tells which comes. */
enum class EVeilPose : uint8
{
	Glide, SunHigh, MoonLow, SunSweep, MoonSweep, SunCall, MoonCall, Whirl, Call, Worn, Death, SunOrbit, MoonOrbit, Count
};

/** Where hands, neck, cloth, sun and moon are. Hands are in the space of the chest, sun and moon in that of the body. */
struct FVeilStance
{
	FVector HandR = FVector(34., 74., -14.);	// Day
	FVector HandL = FVector(34., -74., -14.);	// Night
	float Wing = .12f;							// 0 the sleeves hang, 1 they are open like wings
	FVector Waist = FVector::ZeroVector;
	FRotator WaistTurn = FRotator::ZeroRotator;
	FRotator Chest = FRotator(2.f, 0.f, 0.f);
	float Stretch = 0.f;						// 0 the neck is an S, 1 it is straight
	float Bow = 0.f;							// Degrees that the neck leans forward
	FRotator Head = FRotator(-6.f, 0.f, 0.f);	// From level, whatever neck and chest do
	float Bill = 0.f;
	float Flare = 0.f;							// Degrees the gown opens
	FVector Sun = FVector(8., 158., 300.);
	FVector Moon = FVector(8., -158., 300.);
	float SunSize = 1.f, MoonSize = 1.f;
	float SunGlow = 0.f, MoonGlow = 0.f;
	float Free = 1.f;							// 1: sun and moon bob and circle on their own
	float Dial = 1.f;							// Size of the ring behind her
	float DialTurn = 0.f;
	float Paddle = 1.f;
	FRotator Turn = FRotator::ZeroRotator;		// Of the whole body
	FVector Move = FVector::ZeroVector;
};

/** The Veil: a swan priestess of more than four metres. Calm above, paddling below. */
UCLASS()
class DUCK_API UDuckVeilBody : public UDuckBossBody
{
	GENERATED_BODY()

public:
	static constexpr float Radius = 85.f;
	static constexpr float HalfHeight = 200.f;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	FVector GetOrb(bool bSun) const;

	/** The body and the damage marks sample this same path, in world cm relative to her feet. */
	static constexpr float OrbitWindup = .8f, OrbitLeg = .84f;
	static FVector OrbitPoint(float Trip, bool bSun);

protected:
	virtual void Describe(TArray<FDuckJoint>& Out) const override;
	virtual void Compose(FDuckBossKey& Key, uint8 Pose, float Time, float Duration) const override;
	virtual float BlendInto(uint8 Pose) const override;
	virtual void OnStage(uint8 InStage) override { Stage = InStage; }

	FVeilStance Glide() const;
	FVeilStance StanceAt(EVeilPose Pose, float Time, float Duration) const;
	void Apply(const FVeilStance& Stance, FDuckBossKey& Key) const;

	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> SunLamp;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> MoonLamp;
	uint8 Stage = 1;
	mutable float SunShine = 0.f, MoonShine = 0.f;
	struct FLight { TWeakObjectPtr<UMaterialInstanceDynamic> Skin; float Full; bool bSun; };
	TArray<FLight> Lights;
};

/**
 * Where sun or moon will burn. It is drawn only where it hurts: gold suns on the dark side, violet crescents on the lit side.
 * What it covers is also what the blow hits. Where the light ends inside of it, a dotted line shows the way out.
 */
UCLASS()
class DUCK_API ADuckVeilMark : public AActor
{
	GENERATED_BODY()

public:
	ADuckVeilMark();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) bool bSun = true;
	UPROPERTY(Replicated) float Radius = 300.f;
	UPROPERTY(Replicated) float HalfAngle = 180.f;
	UPROPERTY(Replicated) float Duration = 1.f;
	UPROPERTY(Replicated) double StartTime = 0.;

	static ADuckVeilMark* Begin(ADuckEclipseVeil& Veil, bool bSun, const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Seconds);
	float GetAge() const;
	/** True where the blow hurts. Height is not looked at. */
	bool Covers(const FVector& Point) const;
	static constexpr float BurstTime = .28f;

protected:
	bool IsLit(const FVector& Point) const;
	bool IsInShape(const FVector& Point) const;
	void Trace();
	void Draw();
	static void Put(UInstancedStaticMeshComponent& Mesh, int32& Used, const FTransform& Pose);

	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Signs;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Lines;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glow;
	mutable TWeakObjectPtr<ADuckWorldBuilder> Builder;
	TArray<FVector> Places;		// Of the signs, on the floor
	TArray<FVector> Border;		// Where the light ends
	float SignSize = 100.f;
	float NextTrace = 0.f;
};

enum class EVeilAttack : int32
{
	None,
	Great,		// Noon or midnight: everything around burns but one side of the light
	Sweep,		// Sun or moon on a long arm. The moon comes in low, so it can be jumped.
	Call,		// Small suns on everybody, or rows of moons toward them
	Whirl,		// Her gown, for whoever hugs her
	Orbit,		// Throws an orb. It curves back on the other side.
	Eclipse		// The sun burns the middle, then the moon strikes the hearts of all three pools
};

/**
 * The boss of stage 3, a priestess of day and night. Her gold attacks spare whoever stands in the light, her violet ones
 * whoever stands in the dark. Her first two attacks are slow and teach just that.
 */
UCLASS()
class DUCK_API ADuckEclipseVeil : public ADuckDuelBoss
{
	GENERATED_BODY()

public:
	ADuckEclipseVeil();
	virtual void InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter) override;
	virtual FLinearColor GetMarkColor() const override { return FLinearColor(1.f, .62f, .78f); }

	EVeilAttack GetVeilAttack() const { return EVeilAttack(Attack); }
	bool IsSunAttack() const { return bSun; }
	bool IsLit(const FVector& Point) const;
	/** For tests and pictures */
	bool ForceSky(EVeilAttack Next, bool bWithSun);

protected:
	virtual TConstArrayView<float> PhaseStarts() const override;
	virtual int32 PickAttack(ADuckPlayerCharacter& Target, double Distance) override;
	virtual bool BeginAttack(int32 Next, ADuckPlayerCharacter& Target) override;
	virtual float BeginPhase(int32 Phase) override;
	virtual float Pause() const override { return .55f - .08f * BossPhase; }
	virtual void Stalk(ADuckPlayerCharacter& Target, float DeltaTime) override;
	virtual void ClearKind() override;
	virtual uint8 DeathPose() const override { return uint8(EVeilPose::Death); }
	virtual float DeathSeconds() const override { return 2.4f; }
	virtual FString DescribeAttack() const override;
	virtual FLinearColor GetSpellColor() const override { return FLinearColor(.67f, .13f, 1.f); }

private:
	void Strike(EVeilPose Pose, float Duration = 0.f) { Body->Strike(uint8(Pose), Duration); }
	ADuckPlayerCharacter* Aim();
	/** The nearest place where light and dark meet */
	bool FindBorder(const FVector& Near, double Within, FVector& Out) const;
	ADuckVeilMark* Warn(const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Seconds);
	/** Hurts everyone on the mark whose feet are not above Height */
	void Land(const TWeakObjectPtr<ADuckVeilMark>& Mark, float Height, float Damage, bool bNeedsSight);
	void Sing(float Volume = 1.f);

	// Parts of attacks. Each begins at a time after the start of the attack and returns when it is over.
	float Approach(float At, double Gap);
	float Swing(float At, float Windup);
	void Drop(float At, const FVector& Spot, float Radius, float Damage);

	TArray<TWeakObjectPtr<ADuckVeilMark>> Skies;
	TOptional<bool> Forced;
	bool bSun = true;
	int32 Lessons = 0;
	EVeilAttack Opening = EVeilAttack::None;
	float Circle = 1.f;
	float CircleLeft = 0.f;
};
