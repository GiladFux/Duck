#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckBossBody.h"
#include "Boss/DuckDuelBoss.h"
#include "DuckGlacierRook.generated.h"

enum class EDuckRookAttack : uint8
{
	None,
	// The keep
	Bash,			// One shield, then the other
	Slam,			// Both shields, and a wave to jump
	Ramparts,		// Ice walls around the target
	Charge,			// Breaks on an ice wall, and its armour with it
	Spit,			// Merlons out of the drawbridge
	Whirl,			// Against whoever stays behind it
	// The knight
	Thrusts,		// Three steps, three thrusts, the last one long
	KnightMoves,	// Two squares ahead and one aside
	Joust,			// The lance gets stuck in an ice wall
	Spin,			// Against whoever stays close
	Garden,			// Walls, then ice under the feet
	// On skates
	Figure,			// A circle of walls around the target that bursts
	Slalom,			// Three runs in one go
	Pirouette,		// Two waves
	Count
};

enum class EDuckRookPose : uint8
{
	Idle, BashR, BashL, Slam, Plant, Brace, Charge, Crashed, Spit, Whirl,
	Burst, Thrust, LongThrust, Crouch, Hop, HopLand, Spin, Couch, Joust, Stuck, Call, Skate, Pirouette, Worn, Death
};

/** A keep on two webbed feet, and the knight inside it */
UCLASS()
class DUCK_API UDuckRookBody : public UDuckBossBody
{
	GENERATED_BODY()

public:
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	static constexpr float KeepRadius = 170.f;
	static constexpr float KnightRadius = 105.f;
	static constexpr float HalfHeight = 215.f;

protected:
	virtual void Describe(TArray<FDuckJoint>& Out) const override;
	virtual void Compose(FDuckBossKey& Key, uint8 Pose, float Time, float Duration) const override;
	virtual float BlendInto(uint8 Pose) const override;
	virtual void OnStage(uint8 InStage) override;

private:
	void ComposeKeep(FDuckBossKey& Key, EDuckRookPose Pose, float Time, float Hit) const;
	void ComposeKnight(FDuckBossKey& Key, EDuckRookPose Pose, float Time, float Hit) const;
	uint8 Stage = 1;
	float Cracks = 0.f;
};

/** Commander of stage 2. It raises walls of ice, and whoever lures it into one breaks its armour. */
UCLASS()
class DUCK_API ADuckGlacierRook : public ADuckDuelBoss
{
	GENERATED_BODY()

public:
	ADuckGlacierRook();
	virtual float GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const override;
	virtual FLinearColor GetMarkColor() const override { return FLinearColor(1.f, .10f, .34f); }
	virtual void InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter) override;
	/** Its charge or its lance hit a wall of ice and it is open to attack */
	bool IsBroken() const;

	static constexpr float FrontDamage = .65f;		// What the shields let through
	static constexpr float BrokenDamage = 1.5f;
	static constexpr int32 MaxWalls = 8;

protected:
	virtual TConstArrayView<float> PhaseStarts() const override;
	virtual int32 PickAttack(ADuckPlayerCharacter& Target, double Distance) override;
	virtual bool BeginAttack(int32 Next, ADuckPlayerCharacter& Target) override;
	virtual float BeginPhase(int32 Phase) override;
	virtual float Pause() const override { return BossPhase == 1 ? .5f : BossPhase == 2 ? .35f : .25f; }
	virtual void Stalk(ADuckPlayerCharacter& Target, float DeltaTime) override;
	virtual void TickKind(float DeltaTime) override;
	virtual void ClearKind() override;
	virtual uint8 DeathPose() const override { return uint8(EDuckRookPose::Death); }
	virtual float DeathSeconds() const override { return 2.1f; }
	virtual FString DescribeAttack() const override;
	virtual FString GetTell() const override;

private:
	using EPose = EDuckRookPose;
	void Strike(EPose Pose, float Seconds = 0.f);
	void Tire(float Seconds, EPose Pose = EPose::Worn);
	void Quake(const FVector& Center, float Radius, float Strength);
	void Frost(const FVector& Place, float Radius);
	/** Warns on its footprint, hurts whoever still stands there and comes up. */
	bool RaiseWall(const FVector& Near, float Yaw, float Delay, float Lasts = 15.f);
	/** Walls behind and beside the target, with gaps to walk through */
	void Surround(const ADuckPlayerCharacter& Target, float Delay);
	/** The wall it has just run into */
	class ADuckBossBlock* FindWallAhead(double Reach) const;
	void Thrust(float At, float Windup, bool bLong);
	void Hop(float At, int32 Left);
	bool BeginFigure(ADuckPlayerCharacter& Target);
	void TickFigure(float DeltaTime);
	void RunAt(float Windup, float RunSpeed, double Farthest, float HalfWidth, float Damage, EPose Ready, EPose Run, TFunction<void()> Then);

	TWeakObjectPtr<ADuckPlayerCharacter> Prey;
	float BaseSpeed = 0.f;
	float Turning = 0.f;			// While above 0 it turns with its prey
	float Behind = 0.f;				// How long somebody has been at its back
	float Weave = 1.f;
	FVector Hinge = FVector::ZeroVector, Square = FVector::ZeroVector;
	TArray<FVector> Track;
	double Skated = -1.;			// Along the track. Below 0 it does not skate.
	int32 Planted = 0;
	TSet<TWeakObjectPtr<AActor>> Cut;
};
