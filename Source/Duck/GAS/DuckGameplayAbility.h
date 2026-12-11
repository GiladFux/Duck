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

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FString ShortKeyLabel = TEXT("LMB");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FGameplayTag AbilityInputTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FGameplayTag CooldownTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	float BaseCooldown = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	float StaminaCost = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	bool bScaleCooldownWithAttackSpeed = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Duck|Ability")
	FLinearColor AbilityAccentColor = FLinearColor(0.25f, 0.85f, 1.f, 1.f);

	virtual bool CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual bool CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;
	virtual void ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const override;

protected:
	UDuckAbilitySystemComponent* GetDuckASC() const;
	ADuckCharacterBase* GetDuckCharacter() const;
	FVector GetAimDirection(FVector& OutMuzzleOrStart, float TraceDistance = 8000.f) const;
	void BroadcastAbilityUsedEvent() const;
};
