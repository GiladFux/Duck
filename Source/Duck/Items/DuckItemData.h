#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DuckTypes.h"
#include "DuckItemData.generated.h"

class UDuckGameplayAbility;

/** Data Asset for class weapons and Active Items (Category = Consumable: reusable, one held at a time, on a cooldown) */
UCLASS(BlueprintType)
class DUCK_API UDuckItemData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	FName ItemId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	EDuckItemCategory Category = EDuckItemCategory::Material;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	EDuckRarity Rarity = EDuckRarity::Common;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	FLinearColor AccentColor = FLinearColor(0.8f, 0.85f, 0.9f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	int32 MaxStack = 99;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Item")
	int32 GoldValue = 25;

	// --- Equipment Stats (Weapon / Armor) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	FDuckStatBonus EquipStatBonus;

	/** Additional bonus added per weapon upgrade tier (+1, +2, ...) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	FDuckStatBonus PerUpgradeLevelBonus;

	/** Optional weapon primary ability override */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	TSubclassOf<UDuckGameplayAbility> OverridePrimaryAbility;

	// --- Active Item Effects ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Consumable")
	EDuckActiveItemEffect ActiveEffect = EDuckActiveItemEffect::StandardBuff;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Consumable")
	float ActiveEffectRadius = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Consumable")
	float ActiveEffectMagnitude = 120.f;

	/** Seconds before the active item can be used again */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	float ActiveCooldown = 45.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	float ConsumableHealAmount = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	float ConsumableShieldAmount = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	FDuckStatBonus ConsumableTempBuff;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Consumable")
	float ConsumableBuffDuration = 12.f;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("DuckItem"), ItemId.IsNone() ? GetFName() : ItemId);
	}
};
