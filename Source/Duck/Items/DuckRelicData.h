#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.h"
#include "DuckRelicData.generated.h"

class UDuckGameplayAbility;

USTRUCT(BlueprintType)
struct FDuckRelicProcDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	FGameplayTag TriggerEventTag;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	EDuckRelicProcType ProcType = EDuckRelicProcType::None;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	float BaseProcChance = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	float ChancePerExtraStack = 0.12f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	float BaseMagnitude = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	float MagnitudePerExtraStack = 0.45f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc", meta = (ClampMin = "0", ClampMax = "1"))
	float HealMaxHealthFractionPerStack = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	float Radius = 420.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	float Duration = 4.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	float InternalCooldown = 0.35f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc", meta = (ClampMin = "0"))
	float CooldownReductionPerExtraStack = 0.f;

	float GetCooldown(int32 Stacks) const
	{
		return FMath::Max(0.f, InternalCooldown - CooldownReductionPerExtraStack * FMath::Max(0, Stacks - 1));
	}

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	FLinearColor VfxColor = FLinearColor(0.3f, 0.9f, 1.0f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	FDuckStatBonus TempBuffStats;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Proc")
	TSubclassOf<UDuckGameplayAbility> CustomAbilityClass;
};

/** Data Asset for Stackable Roguelike Buff Items (Relics) */
UCLASS(BlueprintType)
class DUCK_API UDuckRelicData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	FName RelicId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	FString ShortGlyph = TEXT("RL");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	EDuckRarity Rarity = EDuckRarity::Common;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	FLinearColor AccentColor = FLinearColor(0.25f, 0.9f, 1.f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	EDuckRelicStackingMode StackingMode = EDuckRelicStackingMode::Linear;

	/** Passive stat bonus granted per stack (scaled according to StackingMode) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	FDuckStatBonus PassiveStatBonus;

	/** Event-driven combat procs (OnHit, OnKill, OnCrit, OnDodge, OnDamaged, OnAbilityUsed) */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Relic")
	TArray<FDuckRelicProcDefinition> Procs;

	UFUNCTION(BlueprintCallable, Category = "Relic")
	float ComputeStackScale(int32 StackCount) const;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("DuckRelic"), RelicId.IsNone() ? GetFName() : RelicId);
	}
};
