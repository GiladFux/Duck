#pragma once

#include "CoreMinimal.h"
#include "Enemies/DuckMiniboss.h"
#include "DuckMinibossKinds.generated.h"

/** The skin the elder leaves behind. It swells until the blast under it goes off. */
UCLASS()
class DUCK_API ADuckEmberscaleHusk : public AActor
{
	GENERATED_BODY()

public:
	ADuckEmberscaleHusk();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	static constexpr float Fuse = 1.7f;

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Skin;
	float RestScale = 1.f;
};

/** Sweeps fire over the ground, swings its tail up close and sheds its skin once. */
UCLASS()
class DUCK_API ADuckEmberscaleElder : public ADuckMiniboss
{
	GENERATED_BODY()

public:
	ADuckEmberscaleElder();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool IsBurrowed() const override { return Act.Kind == EDuckMinibossAct::Gone || Super::IsBurrowed(); }
	virtual float GetEffectiveAttackCooldown() const override;
	virtual FString GetHint() const override { return TEXT("Get behind its fire, and away from the skin it sheds"); }
	virtual FVector ChooseMove(float Distance, const FVector& ToTarget, float Side) const override;
	bool HasShed() const { return bShed; }

	static constexpr float BreathReach = 760.f;
	static constexpr float TailRadius = 350.f;
	static constexpr float HuskRadius = 400.f;

protected:
	/** Smaller and faster from here on */
	UPROPERTY(ReplicatedUsing = OnRep_EnemyConfig)
	bool bShed = false;
	bool bShedDue = false;
	int32 Embers = 0;

	virtual void OnRep_Act() override;
	virtual float GetBodyScale() const override;
	virtual void MountBody(FString& AuraPath) override;
	virtual int32 ChooseAttack(float Distance) const override;
	virtual void BeginAttack(int32 Attack, const FVector& Aim) override;
	virtual void TickAct(float DeltaTime) override;
	virtual void ActEnded(EDuckMinibossAct Ended) override;
	virtual bool CanInterrupt() const override;
	virtual void ShowAct(float Left) override;
	virtual void ComposePose(FDuckMinibossPose& Pose, float DeltaTime) override;
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	void Shed();
	void Reappear();
	bool FindExit(FVector& OutFeet) const;
	void ShowGone();
};

/** Raises lines of ice. Its shell protects it while it spins, until it hits a wall and lands on its back. */
UCLASS()
class DUCK_API ADuckGlacierTortoise : public ADuckMiniboss
{
	GENERATED_BODY()

public:
	ADuckGlacierTortoise();
	virtual float GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const override;
	virtual FString GetHint() const override { return TEXT("Let it spin into a wall, then strike its belly"); }
	bool IsWithdrawn() const;

	static constexpr float ShellDamage = .2f;
	static constexpr float BellyDamage = 1.75f;
	static constexpr float FlipSeconds = 3.8f;

protected:
	int32 SpinsLeft = 0;
	float SpinYaw = 0.f;

	virtual void MountBody(FString& AuraPath) override;
	virtual int32 ChooseAttack(float Distance) const override;
	virtual void BeginAttack(int32 Attack, const FVector& Aim) override;
	virtual void TickAct(float DeltaTime) override;
	virtual void ActEnded(EDuckMinibossAct Ended) override;
	virtual bool CanInterrupt() const override { return Act.Kind != EDuckMinibossAct::Flipped; }
	virtual void ShowAct(float Left) override;
	virtual void ComposePose(FDuckMinibossPose& Pose, float DeltaTime) override;
	virtual void EndRush(bool bBlocked) override;
	virtual void RushHit(ADuckPlayerCharacter* Player, const FVector& Way) override;
	void AimSpin(float Seconds);
	void RaiseSpikes();
};

/** Crescent blades that come back, a dash along a shown line, and a guard that answers whoever strikes it. */
UCLASS()
class DUCK_API ADuckMoonbladeMantis : public ADuckMiniboss
{
	GENERATED_BODY()

public:
	ADuckMoonbladeMantis();
	virtual float GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const override;
	virtual FString GetHint() const override { return TEXT("Hold your attacks while its guard glows"); }
	virtual FVector ChooseMove(float Distance, const FVector& ToTarget, float Side) const override;
	bool IsParrying() const { return Act.Kind == EDuckMinibossAct::Parry; }

	static constexpr float ParryDamage = .1f;
	static constexpr float OpenDamage = 1.3f;

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Guard;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GuardGlow;

	bool bCountering = false;
	virtual void MountBody(FString& AuraPath) override;
	virtual int32 ChooseAttack(float Distance) const override;
	virtual void BeginAttack(int32 Attack, const FVector& Aim) override;
	virtual void ActEnded(EDuckMinibossAct Ended) override;
	virtual void ShowAct(float Left) override;
	virtual void ComposePose(FDuckMinibossPose& Pose, float DeltaTime) override;
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void EndRush(bool bBlocked) override;
	virtual void RushHit(ADuckPlayerCharacter* Player, const FVector& Way) override;
	void ThrowBlades(const FVector& Aim);
	void ThrowStraightBlade(const FVector& Aim);
	void DashTo(const FVector& Aim, float Speed);
	FVector DashEnd(const FVector& Aim) const;
};

/** Pulls players in with its tongue, flops onto them and lets a storm out of its belly. */
UCLASS()
class DUCK_API ADuckThunderToad : public ADuckMiniboss
{
	GENERATED_BODY()

public:
	ADuckThunderToad();
	virtual void Landed(const FHitResult& Hit) override;
	virtual float GetEffectiveAttackCooldown() const override;
	virtual FString GetHint() const override { return TEXT("Sidestep the tongue, jump the ring, leave the storm"); }

	static constexpr float TongueReach = 1050.f;
	static constexpr float FlopRadius = 210.f;
	static constexpr float RingReach = 860.f;
	static constexpr float RingSeconds = .95f;
	static constexpr float StormRadius = 430.f;

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> TongueMesh;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> TongueTip;
	bool bTongueAlongX = false;
	float LeapFlight = .7f;
	float SparkIn = 0.f;
	bool bLeapBroken = false;	// Stunned in the air. The warning is gone, so the landing must not hurt.
	bool bPulledSomeone = false;	// The storm follows at once
	TSet<TWeakObjectPtr<AActor>> RingHits;

	virtual void MountBody(FString& AuraPath) override;
	virtual int32 ChooseAttack(float Distance) const override;
	virtual void BeginAttack(int32 Attack, const FVector& Aim) override;
	virtual void TickAct(float DeltaTime) override;
	virtual void ActEnded(EDuckMinibossAct Ended) override;
	virtual bool CanInterrupt() const override { return Act.Kind != EDuckMinibossAct::Leap; }
	virtual void ShowAct(float Left) override;
	virtual void ComposePose(FDuckMinibossPose& Pose, float DeltaTime) override;
	void DrawTongue();
	void Discharge();
	FVector TongueRoot() const { return Mouth(100.f, 92.f); }
	/** How far the tongue is out, 0 to 1 */
	float TongueOut() const;
};
