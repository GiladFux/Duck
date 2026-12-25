#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "DuckPlaytestSettings.generated.h"

/**
 * Developer-only overrides edited in the "Duck Playtest" editor panel and saved per user.
 * Game code reads them through GetActive(), which is always null outside a run started from that panel.
 */
UCLASS(config = EditorPerProjectUserSettings)
class DUCK_API UDuckPlaytestSettings : public UObject
{
	GENERATED_BODY()

public:
	/** Enemy types that may spawn. Changes apply straight away, also while playing. */
	UPROPERTY(config)
	TMap<FName, bool> EnemyTypes;

	/** How fast enemies arrive. 1 = normal, 2 = twice as fast, 0 = no patrols. Blood shrines still summon theirs. */
	UPROPERTY(EditAnywhere, config, Category = "Enemies", meta = (ClampMin = 0, ClampMax = 20, UIMax = 10))
	float SpawnRate = 1.f;

	UPROPERTY(EditAnywhere, config, Category = "Enemies", meta = (InlineEditConditionToggle))
	bool bOverrideMaxEnemies = false;

	/** Tick to choose how many enemies can be alive at once. Unticked, it grows with the difficulty (8 at the start of a run). */
	UPROPERTY(EditAnywhere, config, Category = "Enemies", meta = (EditCondition = "bOverrideMaxEnemies", ClampMin = 1, ClampMax = 100, UIMax = 50, DisplayName = "Max Enemies At Once"))
	int32 MaxEnemies = 20;

	UPROPERTY(EditAnywhere, config, Category = "Enemies", meta = (InlineEditConditionToggle))
	bool bOverrideEliteChance = false;

	/** Tick to choose how many enemies are elites, in percent. Unticked, it grows with the difficulty. */
	UPROPERTY(EditAnywhere, config, Category = "Enemies", meta = (EditCondition = "bOverrideEliteChance", ClampMin = 0, ClampMax = 100, Units = "Percent", DisplayName = "Elite Chance"))
	float EliteChance = 50.f;

	/** Allow selected enemies from any stage, ignoring roster and threat requirements. */
	UPROPERTY(EditAnywhere, config, Category = "Enemies", meta = (DisplayName = "Unlock All Types At Start"))
	bool bIgnoreUnlocks = true;

	UPROPERTY(EditAnywhere, config, Category = "Run", meta = (GetOptions = "GetClassOptions"))
	FName StartingClass;

	UPROPERTY(EditAnywhere, config, Category = "Run", meta = (ClampMin = 1, ClampMax = 20, UIMax = 6))
	int32 StartingStage = 1;

	/** Start in Duck Haven, as if the Starting Stage was just cleared. The altar opens after stages 2, 4 and 6, the race after 3 and 6. */
	UPROPERTY(EditAnywhere, config, Category = "Run")
	bool bStartInDuckHaven = false;

	UPROPERTY(EditAnywhere, config, Category = "Run", meta = (ClampMin = 0, ClampMax = 1000, UIMax = 50))
	int32 StartingDuckPower = 0;

	UPROPERTY(EditAnywhere, config, Category = "Run", meta = (InlineEditConditionToggle))
	bool bOverrideDifficulty = false;

	/** Tick to hold the difficulty at one level. It makes enemies stronger. A solo run starts at 1, gains about 1 every 10 minutes and 15% with every stage. */
	UPROPERTY(EditAnywhere, config, Category = "Run", meta = (EditCondition = "bOverrideDifficulty", ClampMin = 1, ClampMax = 20, DisplayName = "Fixed Difficulty"))
	float Difficulty = 1.f;

	/** The player takes no damage */
	UPROPERTY(EditAnywhere, config, Category = "Run")
	bool bInvincible = false;

	/** The settings of the running playtest, or null in a normal run and in the shipped game */
	static const UDuckPlaytestSettings* GetActive();

	bool AllowsEnemy(const FText& DisplayName) const;

#if WITH_EDITOR
	static bool bRunActive;

	/** Lists the enemies and classes the game currently has, keeping earlier choices */
	void RefreshContent();

	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

protected:
	UFUNCTION()
	TArray<FString> GetClassOptions() const { return ClassNames; }

private:
	TArray<FString> ClassNames;
};
