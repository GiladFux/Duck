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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash")
	float DashImpulse = 1650.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Dash")
	float InvulnDuration = 0.35f;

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
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "AoE")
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

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const override;
	FTimerHandle SlamTimerHandle;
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
