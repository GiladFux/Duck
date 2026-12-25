#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayTagContainer.h"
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

	/** AbilityDescription with its {Names} replaced by this ability's current numbers, then its proc coefficient */
	FText GetFormattedDescription(bool bWithProc = true) const;

	/** Cooldown after the owner's Attack Speed or Cooldown Reduction */
	float GetEffectiveCooldown(const UAbilitySystemComponent* ASC) const;

	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	virtual void AddDescriptionArguments(FFormatNamedArguments& Args) const {}

	UDuckAbilitySystemComponent* GetDuckASC() const;
	ADuckCharacterBase* GetDuckCharacter() const;
	FVector GetAimDirection(FVector& OutMuzzleOrStart, float TraceDistance = 8000.f) const;
	void BroadcastAbilityUsedEvent() const;
};
