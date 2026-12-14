#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DuckTypes.h"
#include "DuckEnemyData.generated.h"

/** Data Asset defining an Enemy Archetype for the Threat Director */
UCLASS(BlueprintType)
class DUCK_API UDuckEnemyData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy")
	FName EnemyId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy")
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Enemy")
	EDuckEnemyBehavior BehaviorType = EDuckEnemyBehavior::Swarmer;

	/** Minimum threat level before Threat Director can spawn this archetype */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Director")
	float MinThreatLevel = 1.0f;

	/** Director credit cost to spawn one instance */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Director")
	float DirectorCreditCost = 12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Director")
	float SpawnWeight = 1.0f;

	// --- Stats ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float BaseHealth = 85.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float BaseAttackPower = 14.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float BaseArmor = 5.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float MoveSpeed = 480.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float AttackRange = 210.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Stats")
	float AttackCooldown = 1.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	int32 GoldReward = 14;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	float RelicDropChance = 0.08f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loot")
	float ShardDropChance = 0.14f;

	// --- Visuals ---
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	FLinearColor PrimaryColor = FLinearColor(0.85f, 0.22f, 0.28f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	FLinearColor AccentColor = FLinearColor(1.0f, 0.55f, 0.12f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Visuals")
	float Scale = 1.0f;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("DuckEnemy"), EnemyId.IsNone() ? GetFName() : EnemyId);
	}
};
