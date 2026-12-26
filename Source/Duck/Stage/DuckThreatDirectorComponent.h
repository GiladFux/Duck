#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DuckTypes.h"
#include "DuckThreatDirectorComponent.generated.h"

class ADuckEnemyCharacter;
class ADuckPlayerCharacter;
class UDuckEnemyData;

/** Server-side encounter pacing. Each patrol enters from a shared piece of terrain, one member at a time. */
UCLASS(ClassGroup=(Duck), meta=(BlueprintSpawnableComponent))
class DUCK_API UDuckThreatDirectorComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckThreatDirectorComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	void SetDirectorPaused(bool bPaused);
	void ResetForNewStage(int32 StageIndex);

	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> SpawnAmbushPack(const FVector& AroundLocation, float ThreatLevel, bool bForceElites = true);
	void ClearAllNonBossEnemies();

	/** Brings a miniboss in out of sight. No kind picks one of this stage. Null when there is no good place right now. */
	ADuckEnemyCharacter* SpawnMiniboss(float ThreatLevel, const UDuckEnemyData* Kind = nullptr);
	int32 CountMinibosses() const;
	int32 GetMinibossLimit() const;
	/** Seconds on the timer. For tests: Wait sets it. */
	float GetMinibossWait() const { return MinibossIn; }
	void SetMinibossWait(float Wait) { MinibossIn = Wait; }

private:
	bool bIsPaused = true;
	float DirectorCredits = 0.f;
	float NextEntryTimer = 0.f;
	float StageGraceTimer = 0.f;
	float MinibossIn = 60.f;
	FName LastMinibossId;
	void TickMinibosses(float DeltaTime, float ThreatLevel);

	// No deferred timer callbacks. Pause, restart and boss travel cancel a pack immediately.
	UPROPERTY(Transient)
	TWeakObjectPtr<ADuckPlayerCharacter> PackTarget;
	TWeakObjectPtr<ADuckEnemyCharacter> PackLeader;
	FVector PackOrigin = FVector::ZeroVector;
	int32 PackSize = 0;
	int32 MembersSpawned = 0;
	int32 NextPlayerIndex = 0;
	FName LastEnemyId;
	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> RoamingEnemies;

	void AdvanceEncounter(float ThreatLevel);
	ADuckEnemyCharacter* SpawnSingleEnemy(const UDuckEnemyData* Data, const FVector& Location, const FVector& FaceTowards,
		float ThreatLevel, EDuckEliteAffix Affix);
	EDuckEliteAffix RollEliteAffix(float ThreatLevel, bool bForceElite) const;
};
