#pragma once

#include "CoreMinimal.h"
#include "GAS/DuckGameplayAbility.h"
#include "DuckAbilities.generated.h"

/** Generic configurable projectile ability (bolts, spread shot, piercing rail, explosive orb) */
UCLASS()
class DUCK_API UGA_DuckProjectileAttack : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckProjectileAttack();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float AttackPowerScale = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float ProjectileSpeed = 2800.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	int32 ProjectileCount = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float SpreadDegrees = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	int32 PierceCount = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float ExplosionRadius = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float ProcCoefficient = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	bool bHoming = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	float HomingStrength = 6.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	FGameplayTag ElementTag;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
};

/** Piercing Chrono-Rail (Strider Secondary) */
UCLASS()
class DUCK_API UGA_DuckChronoRail : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()
public:
	UGA_DuckChronoRail();
};

/** 3-Hit Melee Cleave Combo (Aegis Primary) */
UCLASS()
class DUCK_API UGA_DuckMeleeCombo : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckMeleeCombo();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float CleaveRadius = 260.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float CleaveForwardOffset = 150.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float BaseAttackScale = 1.15f;

	/** Damage multiplier of the third hit */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Melee")
	float FinisherDamageMultiplier = 1.65f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	int32 ComboStep = 0;
	double LastSwingTime = -10.0;
};

/** Directional Dash with brief i-frames + OnDodge event */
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

/** Shockwave Nova / Shield Bash (Aegis Secondary) */
UCLASS()
class DUCK_API UGA_DuckAoEBlast : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckAoEBlast();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
	float BlastRadius = 420.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
	float AttackPowerScale = 1.85f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
	float KnockbackStrength = 950.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
	float StunDuration = 1.1f;

	/** Shield granted to the caster */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE", meta = (DisplayName = "Barrier Amount"))
	float ShieldAmount = 35.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
};

/** Skybreaker Leap Slam (Aegis Special) */
UCLASS()
class DUCK_API UGA_DuckLeapSlam : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckLeapSlam();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LeapSlam")
	float SlamRadius = 560.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "LeapSlam")
	float AttackPowerScale = 3.2f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	FTimerHandle ApexPlungeTimerHandle;
	FTimerHandle SlamTimerHandle;
	FDelegateHandle LandedDelegateHandle;
	FVector PendingSlamDir = FVector::ForwardVector;
	double LeapStartTime = 0.0;
	bool bSlamImpactExecuted = false;

	void TriggerApexPlunge();
	void HandlePlayerLanded(const FHitResult& Hit);
	void CleanupLeapSlamBindings();
	void ExecuteSlamImpact();
};

/** Deploy Autonomous Rift Sentinel Turret (Strider Special) */
UCLASS()
class DUCK_API UGA_DuckDeployTurret : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckDeployTurret();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
};

// ============================================================
// PYRE SEER (Ember Spellblade) ABILITIES
// ============================================================

/** Explosive Amber-Orange Firebolt (Pyre Seer Primary) */
UCLASS()
class DUCK_API UGA_DuckFirebolt : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()
public:
	UGA_DuckFirebolt();
};

/** Aimed Volcanic Solar Eruption Pillar (Pyre Seer Secondary) */
UCLASS()
class DUCK_API UGA_DuckSolarEruption : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckSolarEruption();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SolarEruption")
	float MaxCastRange = 2200.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SolarEruption")
	float EruptionRadius = 320.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SolarEruption")
	float TelegraphDuration = 0.55f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "SolarEruption")
	float AttackPowerScale = 2.3f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
};

/** Radial Blazing Supernova Ring + Shield + Solar Frenzy (Pyre Seer Special) */
UCLASS()
class DUCK_API UGA_DuckSupernovaRing : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckSupernovaRing();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supernova")
	float NovaRadius = 680.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supernova")
	float AttackPowerScale = 2.8f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supernova", meta = (DisplayName = "Barrier Grant"))
	float ShieldGrant = 45.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Supernova")
	float BuffDuration = 5.0f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
};

// ============================================================
// UMBRA BLADE (Shadow Assassin) ABILITIES
// ============================================================

/** Ultra-Fast 3-Hit Shadow Flurry Melee Combo (Umbra Blade Primary) */
UCLASS()
class DUCK_API UGA_DuckShadowFlurry : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckShadowFlurry();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowFlurry")
	float StrikeRadius = 240.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowFlurry")
	float ForwardOffset = 140.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "ShadowFlurry")
	float BonusCritChance = 0.15f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	int32 ComboStep = 0;
	double LastSwingTime = -10.0;
};

/** 5-Dagger Piercing Shadow Spread Fan (Umbra Blade Secondary) */
UCLASS()
class DUCK_API UGA_DuckShadowFan : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()
public:
	UGA_DuckShadowFan();
};

/** Instant Forward Shadow Blink + Lethal Crescent Slash-Nova (Umbra Blade Special) */
UCLASS()
class DUCK_API UGA_DuckEclipseBlink : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckEclipseBlink();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float BlinkDistance = 950.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float NovaRadius = 480.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float AttackPowerScale = 3.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "EclipseBlink")
	float InvulnDuration = 0.50f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
};

// ============================================================
// VERDANT WARDEN (Grove Mystic) ABILITIES
// ============================================================

/** Homing Emerald Spirit Thorn Lance (Verdant Warden Primary) */
UCLASS()
class DUCK_API UGA_DuckThornLance : public UGA_DuckProjectileAttack
{
	GENERATED_BODY()
public:
	UGA_DuckThornLance();
};

/** Radial Emerald Wind-Cyclone + Self-Heal + Haste (Verdant Warden Secondary) */
UCLASS()
class DUCK_API UGA_DuckGaleCyclone : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckGaleCyclone();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GaleCyclone")
	float CycloneRadius = 520.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GaleCyclone")
	float AttackPowerScale = 1.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "GaleCyclone")
	float HealAmount = 28.f;

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
};

/** Summon Emerald Sanctuary Spire Turret + Healing/Shielding Aura (Verdant Warden Special) */
UCLASS()
class DUCK_API UGA_DuckSanctuaryTotem : public UDuckGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_DuckSanctuaryTotem();

	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
};
