#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DuckTypes.h"
#include "DuckItemData.generated.h"

class UDuckGameplayAbility;

/** Data Asset for class weapons and Active Equipment (Category = Consumable: reusable, one held at a time, on a cooldown) */
UCLASS(BlueprintType)
class DUCK_API UDuckItemData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	FName ItemId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	EDuckItemCategory Category = EDuckItemCategory::Material;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	EDuckRarity Rarity = EDuckRarity::Common;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	FLinearColor AccentColor = FLinearColor(0.8f, 0.85f, 0.9f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	int32 MaxStack = 99;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	int32 GoldValue = 25;

	// --- Equipment Stats (Weapon / Defense) ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	FDuckStatBonus EquipStatBonus;

	/** Additional bonus added per weapon upgrade tier (+1, +2, ...) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	FDuckStatBonus PerUpgradeLevelBonus;

	/** Everything a weapon gives at this upgrade level */
	FDuckStatBonus GetStatsAtLevel(int32 Level) const
	{
		FDuckStatBonus Total = EquipStatBonus;
		Total.Add(PerUpgradeLevelBonus, static_cast<float>(FMath::Max(0, Level)));
		return Total;
	}

	/** Optional weapon primary ability override */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Equipment")
	TSubclassOf<UDuckGameplayAbility> OverridePrimaryAbility;

	// --- Active Equipment Effects ---
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Active Equipment")
	EDuckActiveItemEffect ActiveEffect = EDuckActiveItemEffect::StandardBuff;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Active Equipment")
	float ActiveEffectRadius = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Active Equipment")
	float ActiveEffectMagnitude = 120.f;

	/** How strongly the effect's hits trigger on-hit relics. Below zero = it deals no damage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Active Equipment")
	float ActiveProcCoefficient = -1.f;

	/** Seconds before active equipment can be used again */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Equipment")
	float ActiveCooldown = 45.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Equipment")
	float ConsumableHealAmount = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Equipment", meta = (DisplayName = "Consumable Barrier Amount"))
	float ConsumableShieldAmount = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Equipment")
	FDuckStatBonus ConsumableTempBuff;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Active Equipment")
	float ConsumableBuffDuration = 12.f;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("DuckItem"), ItemId.IsNone() ? GetFName() : ItemId);
	}
};
