#pragma once

#include "CoreMinimal.h"
#include "GAS/DuckGameplayAbility.h"
#include "Character/DuckPlayerMovement.h"
#include "DuckAbilities.generated.h"

class ADuckPlayerCharacter;

// ============================================================
// HERO 1 (Strider -> RICOCHET · Cyborg Desperado) PRIMARY & BASE
// ============================================================

/** Longshot Revolver — One heavy round at a time, or a fanned cylinder right after a roll (Ricochet Primary) */
UCLASS()
class DUCK_API UGA_DuckProjectileAttack : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckProjectileAttack();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float AttackPowerScale = 1.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float ProjectileSpeed = 8500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	int32 ProjectileCount = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float SpreadDegrees = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	int32 PierceCount = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float ExplosionRadius = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	bool bHoming = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float HomingStrength = 6.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	FGameplayTag ElementTag;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/** The shot after a roll: how many rounds, their share of the normal damage and the seconds between them at 100% attack speed. */
	static constexpr int32 RollShotCount = 6;
	static constexpr float RollShotRatio = 0.4f;
	static constexpr float FanInterval = 0.075f;

protected:
	FTimerHandle FanTimer;
	static float GetFanInterval(const UAbilitySystemComponent* ASC);
	void FireRound(ADuckPlayerCharacter& Char, int32 FanShots, bool bFirst);
	virtual float GetBusySeconds(const FGameplayAbilityActorInfo* ActorInfo) const override;
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Ricochet Glaive — Spinning chakram that keeps bouncing for as long as its effect duration lasts (Ricochet Secondary) */
UCLASS()
class DUCK_API UGA_DuckChronoRail : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()

public:
	UGA_DuckChronoRail();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Glaive")
	int32 GlaiveBounces = 6;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Glaive")
	float GlaiveBounceRange = 1150.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Glaive")
	float GlaiveBounceRamp = 0.22f;

	int32 GetBounces(float DurationScale) const { return FMath::Max(1, FMath::RoundToInt(GlaiveBounces * DurationScale)); }

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

// ============================================================
// HERO 0 (Aegis -> IRONBEAK · Juggernaut Grappler) ABILITIES
// ============================================================

/** Rocket Knuckle — Heavy hydraulic 3-hit piston punch with a Shock-Piston Cone finisher (Ironbeak Primary) */
UCLASS()
class DUCK_API UGA_DuckMeleeCombo : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckMeleeCombo();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float CleaveRadius = 265.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float CleaveForwardOffset = 155.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float BaseAttackScale = 1.10f;

	/** Damage multiplier of the third hit (195% AP / 110% AP) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float FinisherDamageMultiplier = 1.7727f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float ShockConeRadius = 340.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
	int32 ComboStep = 0;
	double LastSwingTime = -10.0;
};

// ============================================================
// UTILITY BASE + 5 HERO-SPECIFIC SHIFT UTILITY ABILITIES
// ============================================================

/** Base Directional Dash with 2-charge pool check, brief i-frames, and OnDodge event */
UCLASS()
class DUCK_API UGA_DuckDash : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckDash();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "1.0", Units = "cm/s"))
	float DashSpeed = 2650.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash", meta = (ClampMin = "0.05", Units = "s"))
	float DashDuration = 0.18f;

	/** Seconds until one charge is back, before Cooldown Reduction */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash", meta = (Units = "s"))
	float RechargeSeconds = 2.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash")
	float InvulnDuration = 0.35f;

	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};

/** Hero 0 (Ironbeak SHIFT) — Overdrive Pilebunker: a ram that adds to the speed in the air and can turn into a dive */
UCLASS()
class DUCK_API UGA_DuckOverdrivePilebunker : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckOverdrivePilebunker();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pilebunker")
	float BaseDamageScale = 2.50f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pilebunker")
	float SweepRadius = 165.f;

	/** Share of the dash speed that is added in the air */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pilebunker")
	float AirPush = 0.75f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pilebunker")
	float StunDuration = 1.0f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FTimerHandle PilebunkerTimerHandle;
	TSet<TWeakObjectPtr<AActor>> PilebunkerHitActors;
	FVector PilebunkerPrevLoc = FVector::ZeroVector;
	FVector PilebunkerDir = FVector::ForwardVector;
	float PilebunkerElapsed = 0.f;

	void TickPilebunkerSweep();
	void CleanupPilebunkerTimer();
};

/** Hero 1 (Ricochet SHIFT) — Gunslinger Roll: a somersault that loads six quick rounds for the next left click */
UCLASS()
class DUCK_API UGA_DuckSmokebombVanish : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckSmokebombVanish();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
};

/** Hero 2 (Solaris SHIFT) — Ion Ascent: a sun bolt shot at the ground that bounces her into the air */
UCLASS()
class DUCK_API UGA_DuckIonAscent : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckIonAscent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float BlastRadius = 440.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float BlastDamageScale = 1.40f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float UpwardVelocity = 1600.f;

	/** Extra speed toward the held movement keys */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float SteerVelocity = 380.f;

	/** How far the bolt flies down before it bursts by itself */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float BoltReach = 700.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Hero 3 (Vex SHIFT) — Phantom Step: a 5 m teleport toward the crosshair that restores 1 charge when it cuts a foe */
UCLASS()
class DUCK_API UGA_DuckPhantomChainDash : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckPhantomChainDash();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PhantomDash")
	float WarpDistance = 500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PhantomDash")
	float SliceRadius = 155.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PhantomDash")
	float SliceDamageScale = 1.75f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Hero 4 (Bramble SHIFT) — Feral Spore-Leap: Parabolic monster leap slamming down with acid shockwave, stun, and corrosive pool */
UCLASS()
class DUCK_API UGA_DuckFeralSporeLeap : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckFeralSporeLeap();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SporeLeap")
	float LeapForwardSpeed = 1080.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SporeLeap")
	float LeapUpSpeed = 660.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SporeLeap")
	float SlamRadius = 460.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SporeLeap")
	float SlamDamageScale = 2.10f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SporeLeap")
	float StunDuration = 0.9f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SporeLeap")
	float PoolDuration = 3.5f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FTimerHandle SafetySlamTimerHandle;
	FDelegateHandle LandedDelegateHandle;
	double LeapStartTime = 0.0;
	bool bSlamExecuted = false;

	void HandleLeapLanded(const FHitResult& Hit);
	void ExecuteSporeSlam();
	void CleanupLeapBindings();
};

/** Tether Hook — A cable that pulls Ironbeak through the air for as long as the button is held (Ironbeak Secondary) */
UCLASS()
class DUCK_API UGA_DuckAoEBlast : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckAoEBlast();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple")
	float AttackPowerScale = 0.75f;

	/** Barrier granted when the hook holds */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple", meta = (DisplayName = "Barrier Amount"))
	float ShieldAmount = 25.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple")
	float GrappleRange = 4500.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FDelegateHandle MoveEndedHandle;

	bool FindAnchor(const ADuckPlayerCharacter* Char, const FVector& Start, const FVector& AimDir, FVector& OutAnchor, AActor*& OutFoe) const;
	void HandleMoveEnded(EDuckMove Ended);
};

/** Comet Punch — Wind up in the air, then fly with the fist. Stronger the faster you were when it began (Ironbeak Special) */
UCLASS()
class DUCK_API UGA_DuckLeapSlam : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckLeapSlam();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Punch")
	float WeakestScale = 2.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Punch")
	float StrongestScale = 6.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Punch")
	float PunchRadius = 185.f;

	virtual bool IsBlockedFor(const ADuckCharacterBase& Hero) const override;
	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags = nullptr, const FGameplayTagContainer* TargetTags = nullptr, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FDelegateHandle MoveEndedHandle;
	FDelegateHandle MoveStepHandle;
	TSet<TWeakObjectPtr<AActor>> Struck;
	FVector StrikeFrom = FVector::ZeroVector;
	bool bThrown = false;

	void TickPunch();
	void Strike(ADuckPlayerCharacter& Char);
	void HandleMoveEnded(EDuckMove Ended);
};

/** Deadeye Mark — One shot that grows against a nearly dead foe, crits only after a roll, and is ready again after a kill (Ricochet Special) */
UCLASS()
class DUCK_API UGA_DuckDeployTurret : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckDeployTurret();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deadeye")
	float BeamRange = 5500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deadeye")
	float BaseDamageScale = 2.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deadeye")
	float FinisherDamageScale = 10.f;

	/** The damage starts to grow below this share of the foe's HP and is at its highest at the other. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deadeye")
	float GrowsBelow = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deadeye")
	float FullAt = 0.05f;

	/** Share of Attack Power dealt to a foe with this share of its HP left */
	float GetScaleAt(float HealthLeft) const;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

// ============================================================
// HERO 2 (PyreSeer -> SOLARIS · Astral Gravity Mage) ABILITIES
// ============================================================

/** Tri-Star Salvo — 3 burning stars that meet at the crosshair (Solaris Primary) */
UCLASS()
class DUCK_API UGA_DuckFirebolt : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()

public:
	UGA_DuckFirebolt();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Singularity Well — Aimed Black Hole Gravity Vortex pulling foes inward + 220% AP final implosion (Solaris Secondary) */
UCLASS()
class DUCK_API UGA_DuckSolarEruption : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckSolarEruption();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SolarEruption")
	float MaxCastRange = 2200.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SolarEruption")
	float EruptionRadius = 560.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SolarEruption")
	float TelegraphDuration = 0.25f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SolarEruption")
	float AttackPowerScale = 0.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Singularity")
	float ActiveDuration = 3.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Singularity")
	float PulseInterval = 0.45f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Singularity")
	float FinalImplosionScale = 2.20f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Singularity")
	float GravityPullStrength = 980.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Starfall Cataclysm — Barrier, a piercing beam and falling stars for as long as the effect lasts (Solaris Special) */
UCLASS()
class DUCK_API UGA_DuckSupernovaRing : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckSupernovaRing();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supernova")
	float NovaRadius = 580.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supernova")
	float AttackPowerScale = 1.75f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supernova", meta = (DisplayName = "Barrier Grant"))
	float ShieldGrant = 40.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Starfall")
	float StarBeamScale = 2.10f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Starfall")
	float StarfallDuration = 2.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Starfall")
	float StarInterval = 0.25f;

	int32 GetStarCount(float DurationScale) const { return FMath::Max(1, FMath::RoundToInt(StarfallDuration * DurationScale / StarInterval)); }

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Starfall")
	float MeteorRadius = 310.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FTimerHandle StarfallTimerHandle;
	int32 StarfallMeteors = 0;
	int32 MeteorsSpawned = 0;
	FVector StarfallCenter = FVector::ZeroVector;
	float CachedStarfallAP = 32.f;

	void SpawnNextStarMeteor();
	void CleanupStarfallTimer();
};

// ============================================================
// HERO 3 (UmbraBlade -> VEX · Phantom Scythe-Reaper) ABILITIES
// ============================================================

/** Reaper's Reave — Wide 3-hit Void-Scythe combo with Hit-3 piercing Crescent Wave & HP leech per foe (Vex Primary) */
UCLASS()
class DUCK_API UGA_DuckShadowFlurry : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckShadowFlurry();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowFlurry")
	float StrikeRadius = 295.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowFlurry")
	float ForwardOffset = 155.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowFlurry")
	float BonusCritChance = 0.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowFlurry")
	float FinisherWaveScale = 1.10f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowFlurry")
	float FinisherLeechPerHit = 12.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
	int32 ComboStep = 0;
	double LastSwingTime = -10.0;
};

/** Whirling Scythe — A spinning scythe that hunts foes on its own and then returns (Vex Secondary) */
UCLASS()
class DUCK_API UGA_DuckShadowFan : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()

public:
	UGA_DuckShadowFan();

	/** Seconds it flies straight when it meets no foe on the way */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float OutwardTime = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float HuntDuration = 2.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float CutInterval = 0.7f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float CutRadius = 250.f;

	/** How far it looks for its next foe */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float SeekRange = 1300.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Eviscerate Omnislash — Teleporting guaranteed-crit strikes for as long as the effect lasts (Vex Special) */
UCLASS()
class DUCK_API UGA_DuckEclipseBlink : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckEclipseBlink();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float BlinkDistance = 1500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float NovaRadius = 210.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float AttackPowerScale = 0.6f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float SlashDuration = 1.05f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Omnislash")
	float StrikeInterval = 0.15f;

	/** Stays untouchable a moment longer than the last strike */
	static constexpr float SafeAfter = 0.35f;

	int32 GetStrikeCount(float DurationScale) const { return FMath::Max(1, FMath::RoundToInt(SlashDuration * DurationScale / StrikeInterval)); }

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FTimerHandle OmnislashTimerHandle;
	int32 StrikesRemaining = 0;
	int32 StrikeIndex = 0;
	FVector OmnislashAnchor = FVector::ZeroVector;
	FVector SafeReturnOrigin = FVector::ZeroVector;
	TWeakObjectPtr<AActor> PrimaryTarget;

	void ExecuteNextOmnislashStrike();
	void CleanupOmnislashTimer();
};

// ============================================================
// HERO 4 (VerdantWarden -> BRAMBLE · Bio-Alchemist Beast) ABILITIES
// ============================================================

/** Venom Spore-Volley — 3 homing Bio-Acid Globules with Blight slow & Bio-Leech heal (Bramble Primary) */
UCLASS()
class DUCK_API UGA_DuckThornLance : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()

public:
	UGA_DuckThornLance();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Venom")
	float BioLeechHeal = 3.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Venom")
	float BioLeechBlightedHeal = 5.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Lotus Flask — A thrown flask that breaks into a healing bloom, which also burns and slows foes (Bramble Secondary) */
UCLASS()
class DUCK_API UGA_DuckGaleCyclone : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckGaleCyclone();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flask")
	float ThrowSpeed = 1900.f;

	/** Times normal gravity */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Flask")
	float ThrowGravity = 1.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bloom")
	float BloomRadius = 440.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bloom")
	float BloomDuration = 5.5f;

	// Shares of each ally's max health
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bloom")
	float FirstHeal = 0.05f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bloom")
	float FirstBarrier = 0.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bloom")
	float HealPerTick = 0.03f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Bloom")
	float BarrierPerTick = 0.02f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	void OpenBloom(ADuckCharacterBase& Char, const FVector& Where) const;
};

/** Epidemic Bloom — Heals the whole team while a plague jumps from foe to foe (Bramble Special) */
UCLASS()
class DUCK_API UGA_DuckSanctuaryTotem : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckSanctuaryTotem();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Epidemic")
	int32 MaxChainTargets = 12;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Epidemic")
	float InitialRange = 1600.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Epidemic")
	float ChainRange = 1400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Epidemic")
	float ChainDamageScale = 1.85f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Epidemic")
	float AllyHealRange = 1800.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Epidemic")
	float AllyHealShare = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Epidemic")
	float AllyBarrierShare = 0.2f;

	int32 GetFoeCount(float DurationScale) const { return FMath::Max(1, FMath::RoundToInt(MaxChainTargets * DurationScale)); }

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FTimerHandle EpidemicTimerHandle;
	int32 EpidemicJumpsRemaining = 0;
	FVector EpidemicLastLoc = FVector::ZeroVector;
	TSet<TWeakObjectPtr<AActor>> EpidemicHitActors;

	void ExecuteNextEpidemicJump();
	void CleanupEpidemicTimer();
};
