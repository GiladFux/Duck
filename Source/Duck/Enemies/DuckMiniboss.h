#pragma once

#include "CoreMinimal.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "DuckMiniboss.generated.h"

/** What a miniboss is doing right now. Guests draw its pose, its warnings and its lasting effects from this. */
UENUM()
enum class EDuckMinibossAct : uint8
{
	None,
	// Emberscale Elder
	BreathAim, Breath, TailAim, TailSwing, Gone, Emerge,
	// Glacier Tortoise
	SpikeAim, SpikeSlam, Withdraw, SpinAim, Spin, Flipped, Unfold,
	// Moonblade Mantis
	BladeAim, BladeThrow, DashAim, Dash, DashEnd, ParryRaise, Parry, ParryEnd, Counter,
	// Thunder Toad
	TongueAim, Tongue, LeapAim, Leap, Bellyflop, StormCharge, StormBurst,
	Dead
};

USTRUCT()
struct FDuckMinibossActState
{
	GENERATED_BODY()

	UPROPERTY() EDuckMinibossAct Kind = EDuckMinibossAct::None;
	UPROPERTY() uint8 Serial = 0;	// Two acts of the same kind in a row still replicate
	UPROPERTY() int8 Side = 1;
	UPROPERTY() float Duration = 0.f;
	UPROPERTY() double Start = 0.;	// Server time
	UPROPERTY() FVector_NetQuantize Place = FVector::ZeroVector;
};

/** Offsets from the resting rig, in unscaled cm. Part 0-3 are PartL1, PartR1, PartL2, PartR2. */
struct FDuckMinibossPose
{
	FVector Loc = FVector::ZeroVector;
	FRotator Rot = FRotator::ZeroRotator;
	FRotator Part[4] = {FRotator::ZeroRotator, FRotator::ZeroRotator, FRotator::ZeroRotator, FRotator::ZeroRotator};
	float PartScale[4] = {1.f, 1.f, 1.f, 1.f};
	float Size = 1.f;
	float Spin = 0.f;		// Extra yaw, shown at once instead of blended in
	bool bShell = false;	// The closed shell replaces body and limbs
};

/**
 * Bigger than an elite, smaller than a boss. It runs on the enemy code and its AI, but its attacks are a chain of
 * replicated acts: the server decides when one ends, every machine draws it from its start time.
 */
UCLASS(Abstract)
class DUCK_API ADuckMiniboss : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckMiniboss();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaTime) override;
	virtual void LaunchCharacter(FVector LaunchVelocity, bool bXYOverride, bool bZOverride) override;

	static bool IsKind(EDuckEnemyBehavior Behavior);
	/** The class that plays this archetype. Ordinary enemies share one. */
	static TSubclassOf<ADuckEnemyCharacter> ClassFor(const UDuckEnemyData* Data);
	static ADuckEnemyCharacter* Spawn(UWorld* World, const UDuckEnemyData* Data, const FVector& Location, const FRotator& Rotation, const FActorSpawnParameters& Params = FActorSpawnParameters());

	/** Stuns and launches from outside work at this strength. */
	static constexpr float Heaviness = .5f;

	virtual bool IsMiniboss() const override { return true; }
	virtual bool IsAttackCommitted() const override { return Act.Kind != EDuckMinibossAct::None || Super::IsAttackCommitted(); }
	virtual void PerformPrimaryEnemyAction(AActor* Target, int32 Attack = -1) override;

	EDuckMinibossAct GetAct() const { return Act.Kind; }
	FVector GetActPlace() const { return Act.Place; }
	/** One line for the banner: how to beat it. */
	virtual FString GetHint() const { return FString(); }
	/** Its call when it arrives. Server only. */
	void Announce() { Sound(TEXT("Cry"), TEXT("SFX_BossTelegraph"), 1.f, .85f); }
	/** Where it wants to walk between two attacks. */
	virtual FVector ChooseMove(float Distance, const FVector& ToTarget, float Side) const;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_Act)
	FDuckMinibossActState Act;
	float ActLeft = 0.f;	// Server
	TWeakObjectPtr<ADuckPlayerCharacter> Prey;

	UFUNCTION()
	virtual void OnRep_Act();

	void SetAct(EDuckMinibossAct Kind, float Duration = 0.f, const FVector& Place = FVector::ZeroVector, int32 Side = 1);
	float ActAge() const;
	float ActAlpha() const { return FMath::Clamp(ActAge() / FMath::Max(.01f, Act.Duration), 0.f, 1.f); }

	// --- What a kind defines ---
	virtual int32 ChooseAttack(float Distance) const { return 0; }
	virtual void BeginAttack(int32 Attack, const FVector& Aim) {}
	virtual void TickAct(float DeltaTime) {}
	/** The act is over. Set the next one here, or it goes back to walking. */
	virtual void ActEnded(EDuckMinibossAct Ended) {}
	virtual bool CanInterrupt() const { return true; }
	/** Warnings and flashes, on every machine that draws. Left is what remains of the act. */
	virtual void ShowAct(float Left) {}
	virtual void ComposePose(FDuckMinibossPose& Pose, float DeltaTime) {}

	// --- Tools ---
	bool Hurt(ADuckPlayerCharacter* Player, float Power, const FGameplayTag& Element, const FVector& Launch = FVector::ZeroVector);
	/** Hits everyone in the circle once. A jumpable blast misses whoever is in the air. */
	int32 Blast(const FVector& Center, float Radius, float Power, const FGameplayTag& Element, float Knock, float Lift, bool bJumpable, TSet<TWeakObjectPtr<AActor>>* Struck = nullptr);
	/** True in the one frame in which this many seconds of the act remain. */
	bool Reaches(float SecondsLeft, float DeltaTime) const { return ActLeft > SecondsLeft && ActLeft - DeltaTime <= SecondsLeft; }
	bool FindGround(const FVector& Near, FVector& OutGround) const;
	FVector Feet() const;
	FVector Mouth(float Ahead, float Up) const;
	void WarnCircle(const FVector& Center, float Radius, float Left, const FLinearColor& Color, EDuckVfxGroundTheme Theme);
	void WarnLine(const FVector& From, const FVector& To, float Width, float Left, const FLinearColor& Color);
	void Sound(const TCHAR* Kind, const TCHAR* Fallback, float Volume = 1.f, float Pitch = 1.f);
	/** Uses the sculpted meshes when they are there and FallbackBody at Scale when not. */
	bool MountRig(const TCHAR* FallbackBody, float FallbackScale, const FVector (&Joints)[4]);
	void MountExtra(UStaticMeshComponent* Part, const TCHAR* Mesh);
	static bool HasMesh(const FString& Name);

	bool bSculpted = false;
	bool bOwnLaunch = false;
	void Leap(const FVector& Velocity);

	virtual float GetBodyScale() const override;
	virtual bool ReturnFromFall() override;
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override;
	virtual void EndRush(bool bBlocked) override;
	virtual void HitPlayersInRush() override;
	virtual void RushHit(ADuckPlayerCharacter* Player, const FVector& Way) {}
	float RushReach = 60.f;	// Around the capsule
	int32 LastAttack = -1;

	/** Replaces body and limbs while it is closed. Only the tortoise has one. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Shell;

	float StepPhase = 0.f;
	float Stride = 210.f;
	float LifeClock = 0.f;

private:
	/** Gets the credit when something else finishes it */
	TWeakObjectPtr<ADuckPlayerCharacter> LastHurtBy;
	/** Where it last stood with land all around */
	FVector SafeGround = FVector::ZeroVector;
	float GroundCheckIn = 0.f;
	void RememberGround(float DeltaTime);
	void Think(float DeltaTime);
	void DrawPose(float DeltaTime);
	FDuckMinibossPose Shown;
	bool bSizeShown = false;
};
