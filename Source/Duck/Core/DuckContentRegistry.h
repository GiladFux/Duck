#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DuckContentRegistry.generated.h"

class UDuckCharacterClassData;
class UDuckItemData;
class UDuckRelicData;
enum class EDuckRarity : uint8;
class UDuckEnemyData;
class UDuckStageThemeData;
struct FStreamableHandle;

/**
 * Central generic content catalog (GameInstanceSubsystem).
 * Automatically discovers Data Assets placed in /Game/Duck/Data/ and merges/falls back
 * to built-in default definitions so adding/modifying content in the Editor works seamlessly!
 */
UCLASS()
class DUCK_API UDuckContentRegistry : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	static UDuckContentRegistry* Get(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	const TArray<UDuckCharacterClassData*>& GetAllClasses() const { return Classes; }

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	const TArray<UDuckItemData*>& GetAllItems() const { return Items; }

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	const TArray<UDuckRelicData*>& GetAllRelics() const { return Relics; }

	/** One per rarity, Common first. Kept out of GetAllRelics so only chests can turn a drop into one. */
	const TArray<UDuckRelicData*>& GetSacrifices() const { return Sacrifices; }
	UDuckRelicData* GetSacrifice(EDuckRarity Rarity) const { return Sacrifices[static_cast<int32>(Rarity)]; }

	UDuckRelicData* FindRelic(FName RelicId) const;
	/** Different relics rolled with the normal rarity chances */
	TArray<UDuckRelicData*> RollShopRelics(EDuckRarity Rarity, int32 Count) const;

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	const TArray<UDuckEnemyData*>& GetAllEnemies() const { return Enemies; }

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	const TArray<UDuckStageThemeData*>& GetAllThemes() const { return StageThemes; }

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	UDuckCharacterClassData* GetClassByIndex(int32 Index) const;

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	UDuckRelicData* GetRandomRelic(bool bRareOrBetter = false) const;

	/** Chances are relative weights, Common to Legendary. */
	UDuckRelicData* RollRelic(const int32 (&Chances)[4]) const;

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	UDuckItemData* GetRandomActiveItem(const UDuckItemData* Exclude = nullptr) const;

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	UDuckItemData* GetHealthPotionItem() const;

	UFUNCTION(BlueprintCallable, Category = "Duck|Registry")
	UDuckStageThemeData* GetThemeForStage(int32 StageIndex) const;

protected:
	UPROPERTY() TArray<TObjectPtr<UDuckCharacterClassData>> Classes;
	UPROPERTY() TArray<TObjectPtr<UDuckItemData>> Items;
	UPROPERTY() TArray<TObjectPtr<UDuckRelicData>> Relics;
	UPROPERTY() TArray<TObjectPtr<UDuckRelicData>> Sacrifices;
	UPROPERTY() TArray<TObjectPtr<UDuckEnemyData>> Enemies;
	UPROPERTY() TArray<TObjectPtr<UDuckStageThemeData>> StageThemes;

	/** Loads models, effects, sounds and icons in the background and keeps them, so nothing is read from disk mid-fight. */
	void PreloadCombatAssets();
	TSharedPtr<FStreamableHandle> CombatAssets;

	void ScanAssetDirectory();
	void PopulateBuiltInFallbacks();
};
