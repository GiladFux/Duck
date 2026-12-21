#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DuckTypes.h"
#include "DuckCharacterClassData.generated.h"

class UDuckGameplayAbility;
class UDuckItemData;
class UDuckRelicData;

/** Data Asset defining a pickable playable Class / Survivor */
UCLASS(BlueprintType)
class DUCK_API UDuckCharacterClassData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class")
	FName ClassId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class")
	FText RoleTitle;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Visuals")
	FLinearColor PrimaryColor = FLinearColor(0.18f, 0.78f, 1.0f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Visuals")
	FLinearColor AccentColor = FLinearColor(1.0f, 0.82f, 0.25f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Visuals")
	float CharacterScale = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Visuals")
	FString WeaponMeshPath;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Stats")
	float BaseMaxHealth = 150.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Stats", meta = (DisplayName = "Base Max Barrier"))
	float BaseMaxShield = 40.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Stats")
	float BaseAttackPower = 24.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Stats")
	float BaseAttackSpeed = 1.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Stats")
	float BaseCritChance = 0.12f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Stats")
	float BaseMoveSpeed = 640.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Stats")
	float BaseBonusJumps = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Abilities")
	TSubclassOf<UDuckGameplayAbility> PrimaryAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Abilities")
	TSubclassOf<UDuckGameplayAbility> SecondaryAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Abilities")
	TSubclassOf<UDuckGameplayAbility> UtilityAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Abilities")
	TSubclassOf<UDuckGameplayAbility> SpecialAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Abilities")
	TSubclassOf<UDuckGameplayAbility> SignatureAbility;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Loadout")
	TObjectPtr<UDuckItemData> StartingWeapon;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Class|Loadout")
	TObjectPtr<UDuckRelicData> StartingRelic;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("DuckClass"), ClassId.IsNone() ? GetFName() : ClassId);
	}
};
