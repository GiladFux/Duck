#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckBossBody.h"
#include "Boss/DuckDuelBoss.h"
#include "DuckCrowKing.generated.h"

class ADuckCrowKing;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

enum class ECrowPose : uint8
{
	Roam, CutRight, CutLeft, Chop, Thrust, Throw, Hop, Clap, Gather, Emerge, Roar, TakeOff, Fly, Perch, Dive, DiveLand, Worn, Tumble, Death, Count
};

/** Where his hands, blade, feet and wings are. Hands are in the space of the chest, feet in that of the body. */
struct FCrowStance
{
	FVector Hand = FVector(8., 60., -26.);		// Right hand
	FVector Blade = FVector(-.9, .34, -.26);	// Where the blade points
	FVector Edge = FVector(0., 0., -1.);		// Where its edge looks
	FVector Free = FVector(16., -58., -22.);	// Left hand, when it does not hold the pole
	float Grip = 0.f;							// 1: the left hand holds the pole too
	FVector Hips = FVector(0., 0., -12.);
	FRotator HipsTurn = FRotator::ZeroRotator;
	FRotator Chest = FRotator(-6.f, 0.f, 0.f);
	FRotator Head = FRotator::ZeroRotator;
	FVector FootL = FVector(8., -26., 0.);
	FVector FootR = FVector(-12., 26., 0.);
	float Wings = 0.f;							// 0 folded, 1 open
	float Lift = 0.f;							// Degrees above the horizon
	float Sweep = 0.f;							// Degrees back
	float Jaw = 0.f;
	float Cape = 0.f;							// Degrees away from his back
	float Glow = 0.f;
	FRotator Turn = FRotator::ZeroRotator;		// Of the whole body
	FVector Move = FVector::ZeroVector;
};

/** Malcor: a crow of three and a half metres who wears the broken shell of a golden egg. Limbs are bent from where hands and feet should be. */
UCLASS()
class DUCK_API UDuckCrowBody : public UDuckBossBody
{
	GENERATED_BODY()

public:
	static constexpr float Radius = 95.f;
	static constexpr float HalfHeight = 205.f;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** Where feathers leave his left hand */
	FVector GetHandPlace() const;

protected:
	virtual void Describe(TArray<FDuckJoint>& Out) const override;
	virtual void Compose(FDuckBossKey& Key, uint8 Pose, float Time, float Duration) const override;
	virtual float BlendInto(uint8 Pose) const override;
	virtual void OnStage(uint8 InStage) override { Stage = InStage; }

	FCrowStance Roam() const;
	FCrowStance StanceAt(ECrowPose Pose, float Time, float Duration) const;
	void Apply(const FCrowStance& Stance, FDuckBossKey& Key) const;

	void ClearView();

	uint8 Stage = 1;
	bool bCleared = false;
	mutable float Shine = 0.f;
	TArray<TPair<TWeakObjectPtr<UMaterialInstanceDynamic>, float>> Lights;
};

UENUM()
enum class EDuckCrowSwarm : uint8
{
	Darts,		// Feathers on their way from his hand into the floor
	Stream		// The crows he turns into, on their way to a feather
};

/** What he lets fly. All of it follows from the time it began, so each machine draws it alone. He deals the damage. */
UCLASS()
class DUCK_API ADuckCrowSwarm : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowSwarm();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) EDuckCrowSwarm Kind = EDuckCrowSwarm::Darts;
	UPROPERTY(Replicated) double StartTime = 0.;
	UPROPERTY(Replicated) TArray<FVector_NetQuantize> Goals;
	UPROPERTY(Replicated) float Speed = 3800.f;

	static ADuckCrowSwarm* Begin(ADuckCrowKing& King, EDuckCrowSwarm Kind, const FVector& From, const TArray<FVector>& Goals, float Speed);
	float GetAge() const;
	/** True once for each player that a feather touches between the last frame and this one */
	bool Touches(const ADuckPlayerCharacter& Player, float DeltaTime);

protected:
	FVector GetPlace(int32 Index, float Age) const;
	void Draw();
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Bodies;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Wings;
	TSet<TWeakObjectPtr<const AActor>> Touched;
};

/** One of his feathers, stuck in the floor. He can step out of it, until the heroes have cut it down. It is worth nothing. */
UCLASS()
class DUCK_API ADuckCrowRoad : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckCrowRoad();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool IsBurrowed() const override { return IsHidden() || Super::IsBurrowed(); }
	virtual bool IsIllusion() const override { return true; }
	virtual void PlayHitFlash(FLinearColor FlashColor) override { Flash = 1.f; }

	static constexpr float HalfHeight = 115.f;
	static constexpr int32 HitsToBreak = 3;

	static ADuckCrowRoad* Plant(ADuckCrowKing& King, const FVector& Floor, float Yaw);
	FVector GetFloor() const { return GetActorLocation() - FVector(0., 0., HalfHeight); }
	bool IsStanding() const { return !IsHidden(); }
	/** Lights up: he will step out of this one in so many seconds */
	void Call(float Seconds);
	void Break();

protected:
	UPROPERTY(VisibleAnywhere, Category = "Crow") TObjectPtr<UStaticMeshComponent> Feather;
	UPROPERTY(Replicated) float CallSeconds = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Called) uint8 Called = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Hits) uint8 Hits = 0;
	UFUNCTION() void OnRep_Called() { CallAge = 0.f; }
	UFUNCTION() void OnRep_Hits() { Flash = 1.f; }

	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins;
	TArray<float> Lights;
	float CallAge = 1000.f;
	float Age = 0.f;
	float Flash = 0.f;
	double LastHit = 0.;

	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override { Break(); }
};

enum class ECrowAttack : int32
{
	None,
	Chain,		// Three cuts, the last one late
	Plant,		// Throws feathers that stay in the floor
	Road,		// Bursts into crows and steps out of a feather
	Lunge,
	Clap		// Both wings, for whoever hugs him
};

/**
 * The last boss. He stole the Golden Egg and lives off its light. His feathers are his roads: he steps out of any that still
 * stands, always after it has lit up, and falls out of it when the heroes break it in time.
 */
UCLASS()
class DUCK_API ADuckCrowKing : public ADuckDuelBoss
{
	GENERATED_BODY()

public:
	ADuckCrowKing();
	virtual FLinearColor GetMarkColor() const override { return FLinearColor(.72f, .12f, 1.f); }

	UDuckCrowBody* GetCrow() const;
	ECrowAttack GetCrowAttack() const { return ECrowAttack(Attack); }
	TArray<ADuckCrowRoad*> GetRoads() const;
	static constexpr int32 MostRoads = 6;
	/** For tests and pictures: plants one feather and begins to step out of it */
	bool ForceRoad(const FVector& Floor);

protected:
	virtual TConstArrayView<float> PhaseStarts() const override;
	virtual int32 PickAttack(ADuckPlayerCharacter& Target, double Distance) override;
	virtual bool BeginAttack(int32 Next, ADuckPlayerCharacter& Target) override;
	virtual float BeginPhase(int32 Phase) override;
	virtual float Pause() const override { return .45f - .06f * BossPhase; }
	virtual void Stalk(ADuckPlayerCharacter& Target, float DeltaTime) override;
	virtual void TickKind(float DeltaTime) override;
	virtual void ClearKind() override;
	virtual uint8 DeathPose() const override { return uint8(ECrowPose::Death); }
	virtual float DeathSeconds() const override { return 2.1f; }
	virtual FString DescribeAttack() const override;
	virtual FLinearColor GetSpellColor() const override { return FLinearColor(.62f, .16f, 1.f); }

private:
	void Strike(ECrowPose Pose, float Duration = 0.f) { Body->Strike(uint8(Pose), Duration); }
	/** Turns to whoever he fights right now */
	ADuckPlayerCharacter* Aim();

	// Parts of attacks. Each begins at a time after the start of the attack and returns when it is over.
	float Close(float At, double Gap);
	float SideStep(float At);
	float Cut(float At, bool bRight, float Windup, float Damage);
	float Chop(float At, float Windup);
	float Stab(float At, float Windup);
	float Throw(float At, int32 Count);
	float StepOut(float At, bool bRight);

	ADuckCrowRoad* FindRoad(const ADuckPlayerCharacter& Target) const;

	TArray<TWeakObjectPtr<ADuckCrowRoad>> Roads;
	TArray<TWeakObjectPtr<ADuckCrowSwarm>> Swarms;
	TWeakObjectPtr<ADuckCrowRoad> Way;		// The feather he is on his way to
	FVector WayOut = FVector::ZeroVector;
	float Circle = 1.f;
	float CircleLeft = 0.f;
	bool bKeepRoads = false;
};
