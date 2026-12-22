#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.h"
#include "DuckRelicData.generated.h"

class UDuckGameplayAbility;

// Runtime balance fields populated from Config/Balance/Relics.ini by DuckBalance::Apply.
// Every held relic can contribute triggers, movement/multiplication modifiers, or payloads.
struct FDuckSynergyContrib
{
	// Triggers / Forms
	int32 WaveHitsRequired = 0;
	int32 WaveCount = 0;
	float WaveCountPerExtraStack = 0.f;
	float WaveDamage = 0.f;
	float DamagePerExtraStack = 0.f;

	int32 DashCount = 0;
	float DashCountPerExtraStack = 0.f;
	float DashDamage = 0.f;

	int32 OrbitalCount = 0;
	float OrbitalCountPerExtraStack = 0.f;
	float OrbitalDamage = 0.f;

	int32 TriggerVolleyCount = 0;
	float TriggerVolleyPerExtraStack = 0.f;
	float TriggerDamage = 0.f;

	// Movement & Multiplication
	float Pierce = 0.f;
	float PiercePerExtraStack = 0.f;
	float Bounces = 0.f;
	float BouncesPerExtraStack = 0.f;
	float Splits = 0.f;
	float SplitsPerExtraStack = 0.f;
	float Homing = 0.f;
	float HomingPerExtraStack = 0.f;
	float SizeBonus = 0.f;
	float SizeBonusPerExtraStack = 0.f;
	float SpeedBonus = 0.f;
	float SpeedBonusPerExtraStack = 0.f;

	// Payloads
	float BlastRadius = 0.f;
	float BlastRadiusPerExtraStack = 0.f;
	float Chill = 0.f;
	float ChillPerExtraStack = 0.f;

	// Echoing Armory: damage multiplier for the shot matching the equipped weapon
	float WeaponShot = 0.f;
	float WeaponShotPerExtraStack = 0.f;
};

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
	FDuckSynergyContrib Synergy;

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
