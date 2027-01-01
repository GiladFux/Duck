#pragma once

#include "CoreMinimal.h"
#include "Character/DuckCharacterBase.h"
#include "DuckTypes.h"
#include "DuckEnemyCharacter.generated.h"

class ADuckPlayerCharacter;

class UDuckEnemyData;
class UDuckAbilitySystemComponent;
class UDuckAttributeSet;
class UNiagaraComponent;
class ADuckProjectile;

UCLASS()
class DUCK_API ADuckEnemyCharacter : public ADuckCharacterBase
{
	GENERATED_BODY()

public:
	ADuckEnemyCharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual UDuckAbilitySystemComponent* GetDuckASC() const override { return AbilitySystemComponent; }
	virtual UDuckAttributeSet* GetDuckAttributeSet() const override { return AttributeSet; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> EliteCrownMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UNiagaraComponent> AmbientAuraComp;

	// The registry creates fallback archetypes in each game instance. Only their IDs travel over the network.
	UPROPERTY(BlueprintReadOnly, Category = "Enemy")
	TObjectPtr<UDuckEnemyData> EnemyData;

	UPROPERTY(ReplicatedUsing = OnRep_EnemyConfig)
	FName EnemyId;

	UPROPERTY(ReplicatedUsing = OnRep_EnemyConfig, BlueprintReadOnly, Category = "Enemy")
	EDuckEliteAffix EliteAffix = EDuckEliteAffix::None;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Enemy")
	FString DisplayTitle;

	// Snapshot at spawn so late joiners see the same variant even during a stage transition.
	UPROPERTY(ReplicatedUsing = OnRep_EnemyConfig, BlueprintReadOnly, Category = "Enemy")
	uint8 EncounterStage = 1;

	void InitializeEnemy(UDuckEnemyData* InData, float ThreatLevel, EDuckEliteAffix InAffix = EDuckEliteAffix::None, uint8 InEncounterStage = 1);

	virtual float GetEffectiveAttackCooldown() const;

	/** Attack 0 is the usual attack. Some kinds have a second (1) and the Rift Borer a third (2). -1 picks one. */
	UFUNCTION(BlueprintCallable, Category = "Enemy")
	virtual void PerformPrimaryEnemyAction(AActor* Target, int32 Attack = -1);

	virtual bool IsAttackCommitted() const;
	/** Out of reach: nothing may aim at it, name it or hit it. */
	virtual bool IsBurrowed() const { return BurrowEndTime > 0.; }
	/** Fights like a foe, but killing it is worth nothing. */
	virtual bool IsIllusion() const { return false; }

	/** Called by AI when a LanternWraith's target closes within 420 uu to execute a Misty Blink escape */
	bool TryWraithMistyBlink(AActor* ThreatTarget);

	/** Prism Spitter and Storm Tengu hover above the ground instead of walking on it. */
	bool IsFlyer() const;
	/** Flying, or off the ground for a moment. */
	bool IsAirborne() const;
	/** A flyer with no land below it. */
	bool IsOverVoid() const { return bOverVoid; }

	UFUNCTION(BlueprintCallable, Category = "Enemy")
	bool IsBoss() const { return bIsBoss; }
	/** Bigger than an elite, smaller than a boss. IsBoss() stays false for these. */
	virtual bool IsMiniboss() const { return false; }
	/** An elite, a miniboss or a boss. */
	bool IsBigFoe() const { return bIsBoss || IsMiniboss() || EliteAffix != EDuckEliteAffix::None; }

	UFUNCTION(BlueprintCallable, Category = "Enemy")
	float GetHealthPercent() const;

	/** Slows this enemy for Duration seconds. Server only; bosses keep their speed. */
	void ApplyRelicSlow(float Duration, float SlowFraction);

	/** Sunfire Lantern: take this much more damage (as a fraction) for Duration seconds. Marks add up and each runs out on its own. Server only. */
	void AddDamageMark(float Fraction, float Duration);
	float GetBonusDamageTaken() const;

	/** What is left of a hit after marks, bell wards and mirrors. 1 is normal damage. */
	virtual float GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const;

	/** How far away it can start an attack. */
	float GetAttackReach() const;

	/** Its attack goes over trees and walls, so it needs no line of sight. */
	bool LeapsOverCover() const;

	/** Mirrorback Beetle: true when its raised mirror is between it and Origin. The mirror is down while it attacks. */
	bool IsBehindMirror(const FVector& Origin) const;

	/** Sends a shot that came from Origin back to the shooter. False when there is no mirror in its way. Server only. */
	bool ReflectShot(AActor* Shooter, const FVector& Origin, const ADuckProjectile* Shot);

	/** Protected by a living Bell Keeper. */
	bool IsWarded() const;
	const TArray<TObjectPtr<ADuckEnemyCharacter>>& GetWards() const { return Wards; }

protected:
	struct FDamageMark { double Expires; float Fraction; };
	TArray<FDamageMark> DamageMarks;
	bool bIsBoss = false;
	float SpawnThreatLevel = 1.f;
	float ThreatAttackCooldownScale = 1.f;
	float AffixTickTimer = 0.f;
	float ChargerTelegraphTimer = 0.f;
	FVector PendingChargeDir = FVector::ForwardVector;
	bool bChargingNow = false;
	float CrownAnimTime = 0.f;
	float ChargeWakeTimer = 0.f;
	float ChargeWakeTickAccum = 0.f;

	// Charger bull-rush and Tengu dive: a fast committed run that hits each player it touches once.
	bool bRushing = false;
	bool bRushStarted = false;
	FVector RushVelocity = FVector::ZeroVector;
	FVector RushLastLocation = FVector::ZeroVector;
	float RushTime = 0.f;
	float RushStallTime = 0.f;
	TSet<TWeakObjectPtr<AActor>> RushHits;
	void BeginRush(const FVector& Velocity, float Duration);
	void TickRush(float DeltaTime);
	virtual void EndRush(bool bBlocked);
	virtual void HitPlayersInRush();

	// While submerged the capsule stays at the entry until a safe exit is found.
	UPROPERTY(Replicated)
	FVector BurrowGoal = FVector::ZeroVector;

	UPROPERTY(ReplicatedUsing = OnRep_Burrow)
	double BurrowEndTime = 0.;

	UFUNCTION()
	void OnRep_Burrow();

	TWeakObjectPtr<class ADuckVfxBurst> BurrowWarning;
	UPROPERTY(Transient)
	TObjectPtr<class UInstancedStaticMeshComponent> BurrowRocks;
	TArray<FVector> BurrowSoil;
	float TrailDelay = 0.f;
	bool CanBurrowTo(const FVector& TargetLocation, FVector& OutGoal) const;
	bool BeginBurrow(const FVector& TargetLocation);
	void ThrowRubbleRing(const TSet<AActor*>& Spared);
	void SpitAcid();

	// Rift Borer: rolled up into a ball that hops after the player.
	UPROPERTY(ReplicatedUsing = OnRep_Ball)
	bool bBall = false;
	UFUNCTION()
	void OnRep_Ball();
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> BallBody;
	float BallAge = 0.f;
	float BallTurn = 0.f;
	int32 HopsLeft = 0;
	float HopWait = 0.f;
	TWeakObjectPtr<AActor> HopTarget;
	void SpinBall(float DeltaTime);
	void Hop();
	void BallLanding();
	void Uncurl();

	// Mirrorback Beetle: a ray of light straight out of the mirror
	FVector GetMirrorFace() const;
	FVector GetRayEnd(const FVector& Mirror) const;
	void FireMirrorRay();

	void ClapShields();	// Stone Sentinel, up close
	void CallThunder();	// Storm Tengu: a row of lightning
	void TickBurrow(float DeltaTime);
	void FinishBurrow(bool bErupt);
	bool FindBurrowExit(FVector& OutCenter) const;

	// Hovering
	float HoverProbeIn = 0.f;
	float HoverGroundZ = 0.f;
	float KnockbackTime = 0.f;
	bool bHasHoverGround = false;
	bool bOverVoid = false;
	void TickHover(float DeltaTime);
	virtual void ApplyEffectiveMoveSpeed(float BaseMoveSpeed) override;

	// New dark-mythic enemy ability state
	TWeakObjectPtr<ADuckPlayerCharacter> ClawTarget;
	FVector ClawDirection = FVector::ZeroVector;
	float ClawTime = 0.f;
	void TickClaw(float DeltaTime);

	float WraithBlinkCooldown = 0.f;
	bool bSentinelSlamming = false;
	float SentinelSlamTimer = 0.f;
	FVector SentinelSlamCenter = FVector::ZeroVector;
	int32 SentinelAttackCounter = 0;
	float SentinelFlight = 0.f;
	float SentinelArch = 0.f;	// How far the leap rises above both ends. 0 is the usual low leap.
	float SentinelAirTime = 0.f;	// Left of a high leap
	FVector GetLeapVelocity(const FVector& Landing, float Flight, float MinRise, float MaxRise) const;
	/** Launch speed of a sentinel's leap. A high one also falls faster, so it is not in the air much longer. */
	FVector GetSentinelLaunch(const FVector& Landing, float Flight, float Arch, float& OutGravityScale) const;
	void BeginLeap(const FVector& Velocity);
	/** Picks the landing ahead of the player. False when there is no way to reach them. */
	bool AimSentinelLeap(const AActor& Target);
	void SentinelQuake();
	bool bTenguDiving = false;
	bool bTenguSlash = false;		// This dash is the second one
	bool bTenguFollowUp = false;	// A second dash comes after this one
	float TenguTelegraphTimer = 0.f;
	bool AimTenguSlash();

	double NextReflection = 0.;

	// Bell Keeper: the allies it protects. Clients draw the chains from this.
	UPROPERTY(Replicated)
	TArray<TObjectPtr<ADuckEnemyCharacter>> Wards;
	TWeakObjectPtr<ADuckEnemyCharacter> WardedBy;
	float WardCheckIn = 0.f;
	void TickWards(float DeltaTime);
	void ReleaseWards();
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> WardChimes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> WardChains;
	void DrawWards(float DeltaTime);
	void Toll();

	// Cinder Puffer
	bool bOwnFuse = false;	// It blew itself up and was not killed
	void Detonate(AActor* Killer);

	/** The flash of an attack, and a sound that everyone nearby hears. */
	void StrikePulse(const FLinearColor& Color, const TCHAR* Sound, float Volume = .8f, float Pitch = 1.f);
	void Cry(const TCHAR* Sound, const FVector& Location, float Volume = .8f, float Pitch = 1.f);

	int32 AttackKind = 0;
	float BoulderFlight = 0.f;	// Seconds the thrown boulder is in the air
	void ThrowBoulder();

	// Shots that leave one after another.
	int32 VolleySize = 0;
	int32 VolleyShot = 0;
	float VolleyIn = 0.f;
	float VolleySide = 1.f;
	int32 VolleyShift = 0;	// Which mothling is the slow one
	TWeakObjectPtr<AActor> VolleyTarget;
	void TickVolley(float DeltaTime);
	void FireVolleyShot();

	TWeakObjectPtr<AActor> WindupTarget;
	FVector StrikePoint = FVector::ZeroVector;
	float WindupTime = 0.f;
	float RecoveryTime = 0.f;
	bool bPouncing = false;
	virtual void ReleaseAttack(AActor* Target, FVector AimPoint);

	struct FLuminousSlot
	{
		TWeakObjectPtr<UMaterialInstanceDynamic> Material;
		float Intensity;
		FLinearColor Glow;
	};
	TArray<FLuminousSlot> LuminousSlots;
	float LightUpdateIn = 0.f;
	float SpawnSettleTime = 0.f;
	float CrownBaseZ = 255.f;
	void UpdateOrnaments(float DeltaTime);
	virtual void GetAdditionalRigAnimOffset(float DeltaTime, FVector& OutLocOffset, FRotator& OutRotOffset) const override;

	virtual bool IsGaitSurging() const override { return bChargingNow || bRushing || bSentinelSlamming || bTenguDiving || Super::IsGaitSurging(); }

	UFUNCTION()
	void OnRep_EnemyConfig();

	virtual void RefreshEnemyVisuals();
	/** Puts on the meshes of a kind that has its own class. RefreshEnemyVisuals does the rest. */
	virtual void MountBody(FString& AuraPath) {}
	/** On top of the archetype and elite scale */
	virtual float GetBodyScale() const { return 1.f; }
	/** Fell off the island. False when it is lost. */
	virtual bool ReturnFromFall() { return false; }
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation);
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage);
};
