#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DuckStageThemeComponent.generated.h"

class UDuckStageThemeData;

/** Executes active Stage Theme mechanics (Meteor Storm, Blood Moon, Arcane Tempest) and tints world atmosphere */
UCLASS(ClassGroup=(Duck), meta=(BlueprintSpawnableComponent))
class DUCK_API UDuckStageThemeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckStageThemeComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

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

	float EventTimer = 0.f;

	void TriggerThemeEvent(float ThreatLevel);
};
