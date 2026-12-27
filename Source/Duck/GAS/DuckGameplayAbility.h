#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.h"
#include "GAS/DuckDamageDetails.h"
#include "DuckGameplayAbility.generated.h"

class UDuckAbilitySystemComponent;
class ADuckCharacterBase;

UCLASS(Abstract)
class DUCK_API UDuckGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UDuckGameplayAbility();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FText AbilityDisplayName;

	/** One word for the ability dock, where the full name does not fit. Falls back to AbilityDisplayName. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FText AbilityHudLabel;

	/** Player-facing text shown when hovering the ability while holding Tab. {Names} are filled in from the ability's own numbers. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability", meta = (MultiLine = true))
	FText AbilityDescription;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FString ShortKeyLabel = TEXT("LMB");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FGameplayTag AbilityInputTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FGameplayTag CooldownTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	float BaseCooldown = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	bool bScaleCooldownWithAttackSpeed = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FLinearColor AbilityAccentColor = FLinearColor(0.25f, 0.85f, 1.f, 1.f);

	/** How strongly this ability's hits trigger on-hit relics: 1 = full chance, 0 = never. Below zero = deals no damage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	float ProcCoefficient = -1.f;

	/** The same for the ability's other kind of hit, if it has one. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	float SecondaryProcCoefficient = 0.f;

	/** Tooltip wording when one number is not enough, for example "{Proc} per pellet, {Proc2} for the slug". */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FText ProcDetail;

	/** AbilityDescription with its {Names} replaced by this ability's numbers. DurationScale is the hero's effect duration bonus. */
	FText GetFormattedDescription(float DurationScale = 1.f) const;

	/** Proc coefficient, for example "0.2 per pellet, 1 for the slug". Empty for an ability that deals no damage. */
	FString GetProcText() const;

	/** The hits this ability deals, for the Alt details. A primary attack lists its normal left click first. */
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const { return {}; }

	/** Cooldown after the owner's Attack Speed or Cooldown Reduction */
	float GetEffectiveCooldown(const UAbilitySystemComponent* ASC) const;

	/** True while the hero is somewhere this ability does not work, for example on the ground. Its tile turns grey. */
	virtual bool IsBlockedFor(const ADuckCharacterBase& Hero) const { return false; }

	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	/** How long this use keeps firing by itself. The cooldown begins after that. */
	virtual float GetBusySeconds(const FGameplayAbilityActorInfo* ActorInfo) const { return 0.f; }
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const {}

	UDuckAbilitySystemComponent* GetDuckASC() const;
	ADuckCharacterBase* GetDuckCharacter() const;
	FVector GetAimDirection(FVector& OutMuzzleOrStart, float TraceDistance = 8000.f) const;
	void BroadcastAbilityUsedEvent() const;

	/** One of the special stats of the caster's weapon, upgrades included. */
	float GetWeaponBonus(float FDuckStatBonus::* Stat) const;

	/** A range or radius of this ability, widened by the caster's relics. */
	float Reach(float Distance) const;
};
