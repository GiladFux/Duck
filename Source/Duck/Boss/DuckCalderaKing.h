#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckBossBody.h"
#include "Boss/DuckDuelBoss.h"
#include "DuckCalderaKing.generated.h"

class UPointLightComponent;

enum class EDuckKingAttack : uint8
{
	None,
	// The mountain
	Fists,			// Two blows, and the second fist is stuck
	Hammer,			// Both fists, and a wave to jump
	Clap,			// Twice, for whoever is in front
	Cracks,			// Three, then the four between them
	Flop,			// A jump on his belly
	Sit,			// On whoever stays behind him
	// The furnace
	Boulders,		// Stay as cover and as high ground
	Furnace,		// Boulders keep it off, and so does his back
	Embers,			// Three burning fists
	Slide,			// Eruption train. Retains the former slide attack ID.
	// One arm
	Sweep,			// There and back, both to be jumped
	Club,			// Overhead along a lane, and stuck
	Bat,			// Three rocks
	Tantrum,		// Five waves in the rhythm of his feet
	Count
};

enum class EDuckKingPose : uint8
{
	Idle, FistR, FistL, Stuck, Hammer, Clap, Dig, Crouch, Fly, Flop, Sit,
	Roar, Heave, Furnace, Erupt, Tear, SweepR, SweepL, Club, ClubStuck, Bat, Stamp, Worn, Death
};

/** A whole posture. Places are in the space of the body: origin at the feet, +X ahead, +Y right. */
struct FKingStance
{
	FVector Hips = FVector::ZeroVector;
	FRotator HipsTurn = FRotator::ZeroRotator;
	FRotator Torso = FRotator(-4.f, 0.f, 0.f);
	FRotator Head = FRotator::ZeroRotator;
	FVector HandL = FVector(85., -335., 109.), HandR = FVector(85., 335., 109.);	// The wrists. 109 rests the knuckles on the ground.
	FQuat FistL = FQuat::Identity, FistR = FQuat::Identity;
	FVector FootL = FVector::ZeroVector, FootR = FVector::ZeroVector;
	FRotator Turn = FRotator::ZeroRotator;	// Around his middle
	FVector Move = FVector::ZeroVector;
	FVector Stone = FVector(300., 0., 0.);
	float StoneSize = 0.f;
	float Jaw = .12f;
	float Doors = 0.f;
	float Glow = 0.f;
	float Crown = 0.f;		// Slides over his eyes
};

/** A mountain with the temper of a duck. Meshes come from Tools/blender/build_caldera.py. */
UCLASS()
class DUCK_API UDuckKingBody : public UDuckBossBody
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	static constexpr float Radius = 225.f;
	static constexpr float HalfHeight = 290.f;
	/** Between his hands, where the boulder is */
	FVector GetStonePlace() const;

protected:
	virtual void Describe(TArray<FDuckJoint>& Out) const override;
	virtual void Compose(FDuckBossKey& Key, uint8 Pose, float Time, float Duration) const override;
	virtual float BlendInto(uint8 Pose) const override;
	virtual void OnStage(uint8 InStage) override;

private:
	FKingStance Roam() const;
	FKingStance StanceAt(EDuckKingPose Pose, float Time, float Hit) const;
	void Apply(const FKingStance& S, FDuckBossKey& Key, bool bWhole) const;

	uint8 Stage = 1;
	mutable float Shine = 0.f, Open = 0.f;
	float Anger = 0.f;
	float Flames[5] = {};		// How far each jet of the furnace reaches
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> Seams;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Fire;
};

/**
 * Stage 4. Slow to start and frightening when he lands. His furnace opens whenever he is worn out, stuck or breathes
 * fire: that is when he can be hurt most.
 */
UCLASS()
class DUCK_API ADuckCalderaKing : public ADuckDuelBoss
{
	GENERATED_BODY()

public:
	ADuckCalderaKing();
	virtual float GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const override;
	virtual FLinearColor GetMarkColor() const override { return FLinearColor(.16f, .92f, 1.f); }	// The opposite of lava
	virtual void InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter) override;
	bool IsFurnaceOpen() const;

	static constexpr float OpenDamage = 1.4f;
	static constexpr int32 MaxBoulders = 4;

protected:
	virtual TConstArrayView<float> PhaseStarts() const override;
	virtual int32 PickAttack(ADuckPlayerCharacter& Target, double Distance) override;
	virtual bool BeginAttack(int32 Next, ADuckPlayerCharacter& Target) override;
	virtual float BeginPhase(int32 Phase) override;
	virtual float Pause() const override { return BossPhase == 1 ? .75f : BossPhase == 2 ? .6f : .5f; }
	virtual void Stalk(ADuckPlayerCharacter& Target, float DeltaTime) override;
	virtual void TickKind(float DeltaTime) override;
	virtual void ClearKind() override;
	virtual uint8 DeathPose() const override { return uint8(EDuckKingPose::Death); }
	virtual float DeathSeconds() const override { return 2.9f; }
	virtual FString DescribeAttack() const override;
	virtual FString GetTell() const override;

private:
	using EPose = EDuckKingPose;
	void Strike(EPose Pose, float Seconds = 0.f);
	void Tire(float Seconds, EPose Pose = EPose::Worn);
	void Quake(const FVector& Center, float Radius, float Strength);
	/** Dust, flames and a shaking camera. Size is the radius of the blow. */
	void Crash(const FVector& Place, float Size, float Strength, bool bFire = false);
	/** One fist, At seconds into the attack. He steps up to his prey while he draws back. */
	void Punch(float At, float Windup, EPose Pose, bool bBurn);
	/** Cracks that run outward from him, at these angles */
	void Crack(float At, float Windup, TArray<float> Angles);
	bool IsFreeForBoulder(const FVector& Floor) const;

	TWeakObjectPtr<ADuckPlayerCharacter> Prey;
	float BaseSpeed = 0.f;
	float Turning = 0.f;		// While above 0 he turns with his prey
	float Behind = 0.f;			// How long somebody has been at his back
	double Trodden = 0.;		// Since the last heavy step
	FVector LastFeet = FVector::ZeroVector;
	FVector Spot = FVector::ZeroVector;
	float Burning = 0.f;		// Left of the breath of the furnace
	float NextBurn = 0.f;
	int32 Breaths = 0;
};
