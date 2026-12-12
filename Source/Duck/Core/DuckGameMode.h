#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DuckGameMode.generated.h"

class UDuckThreatDirectorComponent;
class UDuckStageThemeComponent;
class ADuckWorldBuilder;
class ADuckEnemyCharacter;
class ADuckBossCharacter;

UCLASS()
class DUCK_API ADuckGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADuckGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stage")
	TObjectPtr<UDuckThreatDirectorComponent> ThreatDirector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stage")
	TObjectPtr<UDuckStageThemeComponent> StageThemeComponent;

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void StartStage(int32 NewStageIndex);

	UFUNCTION(BlueprintCallable, Category = "Boss")
	void ActivateBossPortal();

	UFUNCTION(BlueprintCallable, Category = "Boss")
	void OnBossDefeated(const FVector& BossDeathLocation);

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void AdvanceToNextStage();

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void RestartRun();

	void CheckTeamWipe();
	const ADuckWorldBuilder* GetWorldBuilder() const { return WorldBuilder; }
	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> SpawnShrineAmbush(const FVector& Location);

protected:
	UPROPERTY()
	TObjectPtr<ADuckWorldBuilder> WorldBuilder;

	UPROPERTY()
	TWeakObjectPtr<ADuckBossCharacter> ActiveBoss;

	FTimerHandle PortalCountdownHandle;

	void TeleportPartyToBossArena();
	void TeleportPartyToStageStart();
};
