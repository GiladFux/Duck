#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "DuckGameMode.generated.h"

class UDuckThreatDirectorComponent;
class UDuckStageThemeComponent;
class ADuckWorldBuilder;
class ADuckPlayerState;
class ADuckPlayerCharacter;
class ADuckEnemyCharacter;
class ADuckBossCharacter;
class ADuckHaven;

UCLASS()
class DUCK_API ADuckGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ADuckGameMode();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
	virtual FString InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal = TEXT("")) override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	/** Gives a player who joined mid-run a body beside a living teammate. */
	void SpawnLateJoiner(APlayerController* Joiner);
	/** Named in the party's rift countdown. */
	void SetRiftOpener(const APawn* Opener);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stage")
	TObjectPtr<UDuckThreatDirectorComponent> ThreatDirector;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stage")
	TObjectPtr<UDuckStageThemeComponent> StageThemeComponent;

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void StartStage(int32 NewStageIndex);

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void StartSinglePlayerRun(int32 ClassIndex);

	void StartPartyRun(int32 ClassIndex, ADuckPlayerState* Initiator);
	bool StartSandbox(int32 ClassIndex);
	bool IsSandbox() const { return bSandbox; }

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void ReturnToMainMenu();

	UFUNCTION(BlueprintCallable, Category = "Boss")
	void ActivateBossPortal();

	UFUNCTION(BlueprintCallable, Category = "Boss")
	void OnBossDefeated(const FVector& BossDeathLocation);

	/** After the boss this leads to Duck Haven, and from there to the next stage */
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

	UPROPERTY()
	TObjectPtr<ADuckHaven> Haven;

	/** Price of a regular chest when the party left the stage. Gold is converted at this rate. */
	int32 StageChestPrice = 0;

	FTimerHandle PortalCountdownHandle;
	bool bHasFreshMenuWorld = false;
	bool bSandbox = false;

	FString RiftOpener;
	bool IsParty() const { return GetWorld()->GetNetDriver() != nullptr; }
	bool IsRunInProgress() const;
	void UpdatePartySize(const AController* Leaving = nullptr);
	void BeginRiftCountdown(float Seconds);
	void ClearRiftCountdown();
	void StartPlaytestRun();
	void StartPlaytestStage();
	void EnterHaven();
	void MoveToHaven(ADuckPlayerCharacter* Player, int32 Lane);
	void EnterMainMenuWorld(bool bGenerateFreshWorld);
	void PositionPlayersForMenuShowcase();
	void TeleportPartyToBossArena();
	void TeleportPartyToStageStart();
};
