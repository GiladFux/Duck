#pragma once

#include "CoreMinimal.h"
#include "GAS/DuckProc.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "DuckTypes.h"
#include "DuckAbilitySystemComponent.generated.h"

/** Whether a hit rolls for a crit with the attacker's chance or ignores it */
enum class EDuckCrit : uint8 { Chance, Never, Always };

/**
 * Grants tags for a while (cooldowns, invulnerability). Duration and tags are set per spec.
 * Being a class, clients can resolve it; effects built at runtime with NewObject reach them without a definition.
 */
UCLASS()
class DUCK_API UDuckTimedTagEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UDuckTimedTagEffect() { DurationPolicy = EGameplayEffectDurationType::HasDuration; }
};

// Active effect specs replicate their definition. Keep the modifier layout
// stable on every peer, with per-application values supplied by the server.
UCLASS()
class DUCK_API UDuckStatBonusEffect : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UDuckStatBonusEffect();
};

UCLASS()
class DUCK_API UDuckTimedStatBonusEffect : public UDuckStatBonusEffect
{
	GENERATED_BODY()

public:
	UDuckTimedStatBonusEffect() { DurationPolicy = EGameplayEffectDurationType::HasDuration; }
};

UCLASS()
class DUCK_API UDuckTimedSpeedEffect : public UDuckTimedTagEffect
{
	GENERATED_BODY()

public:
	UDuckTimedSpeedEffect();
};

UCLASS()
class DUCK_API UDuckAbilitySystemComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UDuckAbilitySystemComponent();

	UFUNCTION(BlueprintCallable, Category = "Duck|GAS")
	void AbilityInputTagPressed(const FGameplayTag& InputTag);

	UFUNCTION(BlueprintCallable, Category = "Duck|GAS")
	void AbilityInputTagReleased(const FGameplayTag& InputTag);

	bool ApplyDamageToTarget(
		AActor* TargetActor,
		float FlatDamage,
		float AttackPowerScale,
		FGameplayTag ElementTag,
		float ProcCoefficient = 1.0f,
		AActor* EffectCauser = nullptr,
		const FHitResult* OptionalHit = nullptr,
		const FDuckProcChain* ProcChain = nullptr,
		FName SourceRelic = NAME_None,
		bool bMainAttack = false,
		EDuckCrit Crit = EDuckCrit::Chance);

	/** The hit ApplyDamageToTarget is resolving right now. On-hit and on-crit effects read it during their event. */
	const FDuckProcInfo& GetCurrentHit() const { return CurrentHit; }

	UFUNCTION(BlueprintCallable, Category = "Duck|GAS", meta = (DisplayName = "Apply Damage To Target"))
	bool K2_ApplyDamageToTarget(
		AActor* TargetActor,
		float FlatDamage,
		float AttackPowerScale,
		FGameplayTag ElementTag,
		float ProcCoefficient = 1.0f,
		AActor* EffectCauser = nullptr)
	{
		return ApplyDamageToTarget(TargetActor, FlatDamage, AttackPowerScale, ElementTag, ProcCoefficient, EffectCauser, nullptr);
	}

	UFUNCTION(BlueprintCallable, Category = "Duck|GAS")
	void ApplyHealToSelf(float HealAmount);
	/** Every heal is multiplied by this. Relics raise it above 1. */
	float GetHealingScale() const;

	/** Healing and Barrier from a teammate or from the hero itself, both as shares of this hero's max health */
	void ReceiveSupport(const AActor* Healer, float HealShare, float BarrierShare);

	UFUNCTION(BlueprintCallable, Category = "Duck|GAS")
	void GrantTemporaryShield(float ShieldAmount);

	/** The most shield GrantTemporaryShield can stack up to */
	float GetTemporaryShieldCap() const;

	UFUNCTION(BlueprintCallable, Category = "Duck|GAS")
	FActiveGameplayEffectHandle ApplyStatBonusesEffect(const FDuckStatBonus& Bonus, float Scale = 1.0f, float DurationSeconds = -1.0f);

	UFUNCTION(BlueprintCallable, Category = "Duck|GAS")
	FActiveGameplayEffectHandle ApplyTimedTagEffect(FGameplayTag TagToGrant, float DurationSeconds, float MoveSpeedMult = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Duck|GAS")
	bool GetCooldownRemainingForTag(FGameplayTag CooldownTag, float& OutRemaining, float& OutTotal) const;

private:
	FDuckProcInfo CurrentHit;
};
