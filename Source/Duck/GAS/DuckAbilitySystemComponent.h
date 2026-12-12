#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "GameplayEffect.h"
#include "DuckTypes.h"
#include "DuckAbilitySystemComponent.generated.h"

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
		const FHitResult* OptionalHit = nullptr);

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
};
