#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DuckStageThemeComponent.generated.h"

class UDuckStageThemeData;

/** Holds the theme of the stage and gives the sky, the light and the fog its colors */
UCLASS(ClassGroup=(Duck), meta=(BlueprintSpawnableComponent))
class DUCK_API UDuckStageThemeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckStageThemeComponent();

	void SetActiveTheme(UDuckStageThemeData* NewTheme);
	UDuckStageThemeData* GetActiveTheme() const { return ActiveTheme; }

	/** Passed instead of a stage for the bright noon over Duck Haven */
	static constexpr int32 HavenSky = 0;
	/** The morning that the Golden Egg brings back over the crow king's court */
	static constexpr int32 DawnSky = -1;
	static void ApplyAtmosphereVisuals(UWorld* World, const UDuckStageThemeData* Theme, bool bBossArena = false, int32 StageIndex = 1);

protected:
	UPROPERTY()
	TObjectPtr<UDuckStageThemeData> ActiveTheme;
};
