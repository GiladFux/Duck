#pragma once

#include "CoreMinimal.h"
#include "GAS/DuckGameplayAbility.h"
#include "DuckAbilities.generated.h"

// ============================================================
// HERO 1 (Strider -> RICOCHET · Cyborg Desperado) PRIMARY & BASE
// ============================================================

/** Scatterburst 5-pellet plasma shotgun with Desperado Backstab & Stealth Crit (Ricochet Primary) */
UCLASS()
class DUCK_API UGA_DuckProjectileAttack : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckProjectileAttack();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float AttackPowerScale = 0.42f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float ProjectileSpeed = 3400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	int32 ProjectileCount = 5;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float SpreadDegrees = 11.f;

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

protected:
	double LastScatterTime = -1.;
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Ricochet Glaive — Spinning neon-cyan boomerang chakram with 6 ramping bounces (Ricochet Secondary) */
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

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

// ============================================================
// HERO 0 (Aegis -> IRONBEAK · Juggernaut Grappler) ABILITIES
// ============================================================

/** Rocket Knuckle — Heavy hydraulic 3-hit piston punch granting +12 Scrap Barrier per hit + Shock-Piston Cone finisher (Ironbeak Primary) */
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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float ScrapBarrierPerHit = 12.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash")
	float InvulnDuration = 0.35f;

	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
};

/** Hero 0 (Ironbeak SHIFT) — Overdrive Pilebunker: Blazing jet-charge plowing through foes (400% AP after Tether Hook!) */
UCLASS()
class DUCK_API UGA_DuckOverdrivePilebunker : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckOverdrivePilebunker();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pilebunker")
	float BaseDamageScale = 2.60f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pilebunker")
	float GrappleEmpoweredScale = 4.00f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pilebunker")
	float SweepRadius = 165.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Pilebunker")
	float StunDuration = 1.0f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FTimerHandle PilebunkerTimerHandle;
	TSet<TWeakObjectPtr<AActor>> PilebunkerHitActors;
	FVector PilebunkerPrevLoc = FVector::ZeroVector;
	FVector PilebunkerDir = FVector::ForwardVector;
	float PilebunkerElapsed = 0.f;
	float ActiveDamageScale = 2.60f;
	bool bActiveEmpowered = false;

	void TickPilebunkerSweep();
	void CleanupPilebunkerTimer();
};

/** Hero 1 (Ricochet SHIFT) — Smokebomb Vanish: Flash-Smoke stun + vault + 3s Shadow-Cloak (+45% Move Speed & Guaranteed Crit) */
UCLASS()
class DUCK_API UGA_DuckSmokebombVanish : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckSmokebombVanish();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Smokebomb")
	float SmokeRadius = 480.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Smokebomb")
	float SmokeDamageScale = 0.85f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Smokebomb")
	float StunDuration = 1.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Smokebomb")
	float CloakDuration = 3.0f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Hero 2 (Solaris SHIFT) — Ion Ascent: Blazing solar thruster blast rocketing skyward with low-gravity hover */
UCLASS()
class DUCK_API UGA_DuckIonAscent : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckIonAscent();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float BlastRadius = 440.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float BlastDamageScale = 1.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float UpwardVelocity = 940.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float ForwardVelocity = 950.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "IonAscent")
	float HoverDuration = 2.2f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Hero 3 (Vex SHIFT) — Phantom Chain-Dash: Instant 10.5m shadow-slice warp restoring 1 charge on enemy hit */
UCLASS()
class DUCK_API UGA_DuckPhantomChainDash : public UGA_DuckDash
{
	GENERATED_BODY()

public:
	UGA_DuckPhantomChainDash();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PhantomDash")
	float WarpDistance = 1050.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PhantomDash")
	float SliceRadius = 155.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "PhantomDash")
	float SliceDamageScale = 1.75f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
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
	float LeapForwardSpeed = 1250.f;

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
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FTimerHandle SafetySlamTimerHandle;
	FDelegateHandle LandedDelegateHandle;
	double LeapStartTime = 0.0;
	bool bSlamExecuted = false;

	void HandleLeapLanded(const FHitResult& Hit);
	void ExecuteSporeSlam();
	void CleanupLeapBindings();
};

/** Tether Hook — Plasma grapple slingshot onto Thunder Pylons, foes, or terrain (Ironbeak Secondary) */
UCLASS()
class DUCK_API UGA_DuckAoEBlast : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckAoEBlast();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
	float BlastRadius = 2400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
	float AttackPowerScale = 0.75f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
	float KnockbackStrength = 2300.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
	float StunDuration = 0.45f;

	/** Barrier granted on Tether Hook anchor */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE", meta = (DisplayName = "Barrier Amount"))
	float ShieldAmount = 25.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple")
	float GrappleRange = 2400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Grapple")
	float EnemyCloseRange = 1200.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Thunder Pylon — Launch a hovering Magnetic Tesla Pylon that zaps 5 foes and serves as a midair grapple anchor (Ironbeak Special) */
UCLASS()
class DUCK_API UGA_DuckLeapSlam : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckLeapSlam();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LeapSlam")
	float SlamRadius = 1500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LeapSlam")
	float AttackPowerScale = 0.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ThunderPylon")
	float DeployDistance = 950.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ThunderPylon")
	float HoverHeight = 320.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Deadeye Mark — Penetrating guaranteed-crit execution rail-beam with Lights Out full kill reset (Ricochet Special) */
UCLASS()
class DUCK_API UGA_DuckDeployTurret : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckDeployTurret();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deadeye")
	float BeamRange = 5500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deadeye")
	float BaseDamageScale = 3.80f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Deadeye")
	float MaxMissingHpBonusScale = 1.20f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

// ============================================================
// HERO 2 (PyreSeer -> SOLARIS · Astral Gravity Mage) ABILITIES
// ============================================================

/** Tri-Star Salvo — 3 curving Fire/Frost alternating astral orbs (Solaris Primary) */
UCLASS()
class DUCK_API UGA_DuckFirebolt : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()

public:
	UGA_DuckFirebolt();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
	uint8 SalvoStep = 0;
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
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Starfall Cataclysm — +40 Barrier + piercing Solar Star-Beam + 8 staggered Sky-Strike Star-Meteors (Solaris Special) */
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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supernova")
	float BuffDuration = 1.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Starfall")
	float StarBeamScale = 2.10f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Starfall")
	int32 MeteorCount = 8;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Starfall")
	float MeteorRadius = 310.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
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

/** Reaper's Reave — Wide 3-hit Void-Scythe combo with Hit-3 piercing Crescent Wave & +6 HP leech per hit (Vex Primary) */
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
	float FinisherLeechPerHit = 6.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
	int32 ComboStep = 0;
	double LastSwingTime = -10.0;
};

/** Whirling Scythe — Giant Boomerang Void-Scythe that hovers shredding foes then returns slicing everything (Vex Secondary) */
UCLASS()
class DUCK_API UGA_DuckShadowFan : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()

public:
	UGA_DuckShadowFan();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float ReturnDelay = 0.55f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float HoverDuration = 1.15f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float SawTickInterval = 0.22f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float SawDamageScale = 0.68f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "WhirlingScythe")
	float SawRadius = 220.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Eviscerate Omnislash — 1.45s invulnerability + 7 teleporting guaranteed-crit shadow strikes (Vex Special) */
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
	float AttackPowerScale = 0.95f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float InvulnDuration = 1.45f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Omnislash")
	int32 StrikeCount = 7;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Omnislash")
	float StrikeInterval = 0.16f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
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
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Caustic Mortar — Aimed Bio-Spore Mortar spawning a 5.5s Dual Toxic/Healing Zone (Bramble Secondary) */
UCLASS()
class DUCK_API UGA_DuckGaleCyclone : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckGaleCyclone();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GaleCyclone")
	float CycloneRadius = 440.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GaleCyclone")
	float AttackPowerScale = 0.75f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GaleCyclone")
	float HealAmount = 14.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mortar")
	float MaxCastRange = 1900.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mortar")
	float PoolDuration = 5.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mortar")
	float TelegraphDelay = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Mortar")
	float AllyShieldPerTick = 10.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

/** Epidemic Bloom — Team burst-heal (+45 HP, +35 Barrier) + Living Contagion chaining across up to 12 foes (Bramble Special) */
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
	float AllyHealAmount = 45.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Epidemic")
	float AllyBarrierAmount = 35.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;

	FTimerHandle EpidemicTimerHandle;
	int32 EpidemicJumpsRemaining = 0;
	int32 EpidemicPoolsSpawned = 0;
	FVector EpidemicLastLoc = FVector::ZeroVector;
	float CachedEpidemicAP = 25.f;
	TSet<TWeakObjectPtr<AActor>> EpidemicHitActors;

	void ExecuteNextEpidemicJump();
	void CleanupEpidemicTimer();
};
