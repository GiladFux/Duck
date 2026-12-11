#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DuckTypes.h"
#include "DuckThreatDirectorComponent.generated.h"

class ADuckEnemyCharacter;
class UDuckEnemyData;

/**
 * Smart Time-Based Threat Director:
 * Accumulates Director Credits over time and spawns increasingly diverse enemy compositions,
 * Elite Affixes, and tactical packs rather than boring HP sponges.
 */
UCLASS(ClassGroup=(Duck), meta=(BlueprintSpawnableComponent))
class DUCK_API UDuckThreatDirectorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckThreatDirectorComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SetDirectorPaused(bool bPaused) { bIsPaused = bPaused; }
	void ResetForNewStage(int32 StageIndex);

	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> SpawnAmbushPack(const FVector& AroundLocation, float ThreatLevel, bool bForceElites = true);
	void ClearAllNonBossEnemies();

protected:
	bool bIsPaused = false;
	float DirectorCredits = 22.f;
	float SpawnWaveTimer = 2.0f;
	float StageGraceTimer = 3.5f;
	int32 MaxActiveEnemies = 18;

	int32 CountActiveEnemies() const;
	void SpendCreditsOnWave(float ThreatLevel);
	ADuckEnemyCharacter* SpawnSingleEnemy(UDuckEnemyData* Data, const FVector& SpawnLoc, float ThreatLevel, EDuckEliteAffix Affix);
	EDuckEliteAffix RollEliteAffix(float ThreatLevel, bool bForceElite) const;
};
