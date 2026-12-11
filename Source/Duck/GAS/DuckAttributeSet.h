#pragma once

#include "CoreMinimal.h"
#include "AttributeSet.h"
#include "AbilitySystemComponent.h"
#include "DuckAttributeSet.generated.h"

#define DUCK_ATTRIBUTE_ACCESSORS(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_PROPERTY_GETTER(ClassName, PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_GETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_SETTER(PropertyName) \
	GAMEPLAYATTRIBUTE_VALUE_INITTER(PropertyName)

DECLARE_MULTICAST_DELEGATE_ThreeParams(FDuckOnOutOfHealth, AActor* /*Instigator*/, AActor* /*Causer*/, float /*KillingDamage*/);
DECLARE_MULTICAST_DELEGATE_FourParams(FDuckOnDamageTaken, AActor* /*Instigator*/, float /*Damage*/, bool /*bWasCrit*/, FVector /*HitLocation*/);

UCLASS()
class DUCK_API UDuckAttributeSet : public UAttributeSet
{
	GENERATED_BODY()

public:
	UDuckAttributeSet();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue) override;
	virtual void PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data) override;

	mutable FDuckOnOutOfHealth OnOutOfHealth;
	mutable FDuckOnDamageTaken OnDamageTaken;

	// --- Vitals ---
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Health, Category = "Attributes|Vitals")
	FGameplayAttributeData Health;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, Health)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxHealth, Category = "Attributes|Vitals")
	FGameplayAttributeData MaxHealth;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, MaxHealth)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Shield, Category = "Attributes|Vitals")
	FGameplayAttributeData Shield;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, Shield)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxShield, Category = "Attributes|Vitals")
	FGameplayAttributeData MaxShield;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, MaxShield)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Stamina, Category = "Attributes|Vitals")
	FGameplayAttributeData Stamina;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, Stamina)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MaxStamina, Category = "Attributes|Vitals")
	FGameplayAttributeData MaxStamina;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, MaxStamina)

	// --- Offense ---
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_AttackPower, Category = "Attributes|Offense")
	FGameplayAttributeData AttackPower;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, AttackPower)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_AttackSpeed, Category = "Attributes|Offense")
	FGameplayAttributeData AttackSpeed;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, AttackSpeed)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CritChance, Category = "Attributes|Offense")
	FGameplayAttributeData CritChance;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, CritChance)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CritMultiplier, Category = "Attributes|Offense")
	FGameplayAttributeData CritMultiplier;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, CritMultiplier)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_ArmorPenetration, Category = "Attributes|Offense")
	FGameplayAttributeData ArmorPenetration;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, ArmorPenetration)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_CooldownReduction, Category = "Attributes|Offense")
	FGameplayAttributeData CooldownReduction;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, CooldownReduction)

	// --- Defense & Mobility ---
	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_Armor, Category = "Attributes|Defense")
	FGameplayAttributeData Armor;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, Armor)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_MoveSpeed, Category = "Attributes|Mobility")
	FGameplayAttributeData MoveSpeed;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, MoveSpeed)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_LifeSteal, Category = "Attributes|Utility")
	FGameplayAttributeData LifeSteal;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, LifeSteal)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_GoldMultiplier, Category = "Attributes|Utility")
	FGameplayAttributeData GoldMultiplier;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, GoldMultiplier)

	UPROPERTY(BlueprintReadOnly, ReplicatedUsing = OnRep_BonusJumps, Category = "Attributes|Mobility")
	FGameplayAttributeData BonusJumps;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, BonusJumps)

	// --- Meta Attributes (Server-only transient) ---
	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Meta")
	FGameplayAttributeData IncomingDamage;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, IncomingDamage)

	UPROPERTY(BlueprintReadOnly, Category = "Attributes|Meta")
	FGameplayAttributeData IncomingHeal;
	DUCK_ATTRIBUTE_ACCESSORS(UDuckAttributeSet, IncomingHeal)

protected:
	UFUNCTION() void OnRep_Health(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxHealth(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Shield(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxShield(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Stamina(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MaxStamina(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_AttackPower(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_AttackSpeed(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_CritChance(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_CritMultiplier(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_ArmorPenetration(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_CooldownReduction(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_Armor(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_MoveSpeed(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_LifeSteal(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_GoldMultiplier(const FGameplayAttributeData& OldValue);
	UFUNCTION() void OnRep_BonusJumps(const FGameplayAttributeData& OldValue);

private:
	bool bOutOfHealthTriggered = false;
};
