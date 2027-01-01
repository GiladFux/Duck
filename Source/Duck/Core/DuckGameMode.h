#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Core/DuckRunSummary.h"
#include "DuckGameMode.generated.h"

class UDuckThreatDirectorComponent;
class UDuckStageThemeComponent;
class UDuckStageEventComponent;
class ADuckWorldBuilder;
class ADuckTotemPole;
class UDuckCharacterClassData;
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
	/** A player has seen enough of the boss's entrance. The fight starts when everyone has, or when the film is over. */
	void NoteBossFilmDone(class ADuckPlayerController* Player);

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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Stage")
	TObjectPtr<UDuckStageEventComponent> StageEvents;

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void StartStage(int32 NewStageIndex);

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void StartSinglePlayerRun(int32 ClassIndex);

	/** Every stage gets a made-up map. bOldMaps: a test run on the maps drawn by hand instead. It counts for nothing. */
	void StartPartyRun(int32 ClassIndex, ADuckPlayerState* Initiator, bool bAssisted = false, bool bOldMaps = false);
	bool IsOldMapsRun() const { return bOldMapsRun; }
	bool StartSandbox(int32 ClassIndex);
	/** Loads a fresh map of a campaign stage (1-5) into the sandbox. The build is kept, and enemies stay at starting strength. */
	bool GoToSandboxStage(int32 Stage);
	bool IsSandbox() const { return bSandbox; }
	/** Fights the boss of the stage the sandbox is on. Nothing is won, and it can be fought again and again. */
	bool FightSandboxBoss();
	/** Clears that fight, won or not, and brings the hero back to the stage. Does nothing without one. */
	void EndSandboxBoss();
	bool IsSandboxBossFight() const { return bSandboxBoss; }
	/** Debug keys were used: nothing counts for achievements until the next run. */
	void MarkAssistedRun() { bAssistedRun = true; }
	bool IsAssistedRun() const { return bAssistedRun; }
	/** New for every Embark and F6. Players' profiles use it to count each run once. */
	const FGuid& GetRunId() const { return RunId; }

	UFUNCTION(BlueprintCallable, Category = "Stage")
	void ReturnToMainMenu();

	UFUNCTION(BlueprintCallable, Category = "Boss")
	void ActivateBossPortal();

	UFUNCTION(BlueprintCallable, Category = "Boss")
	void OnBossDefeated(const FVector& BossDeathLocation);

	/** After the boss this leads to Duck Haven, and from there to the next stage */
	UFUNCTION(BlueprintCallable, Category = "Stage")
	void AdvanceToNextStage();

	/** The second rift of the last stage: to Duck Haven and the next loop without fighting Malcor */
	void LoopWithoutBoss();

	/** A new run with the same champions. Nothing of the last one is kept. The sandbox keeps its build. */
	UFUNCTION(BlueprintCallable, Category = "Stage")
	void RestartRun();

	void CheckTeamWipe();

	// --- Run summary (DuckRunSummary.cpp) ---
	/** Remembers who downed a player, in case it ends the run. */
	void NoteBlow(const AActor* Killer);
	/** Keeps the numbers of a player who disconnects during a run. */
	void RecordLeaver(const ADuckPlayerState* Leaving);

	const ADuckWorldBuilder* GetWorldBuilder() const { return WorldBuilder; }
	ADuckTotemPole* GetTotemPole() const { return TotemPole.Get(); }
	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> SpawnShrineAmbush(const FVector& Location);

protected:
	UPROPERTY()
	TObjectPtr<ADuckWorldBuilder> WorldBuilder;

	UPROPERTY()
	TWeakObjectPtr<ADuckBossCharacter> ActiveBoss;

	FTimerHandle BossFilmHandle;
	/** Who has watched or skipped the entrance of the last boss */
	TSet<TWeakObjectPtr<class ADuckPlayerController>> BossFilmDone;
	void EndBossFilm();

	UPROPERTY()
	TObjectPtr<ADuckHaven> Haven;

	/** Price of a regular chest when the party left the stage. Gold is converted at this rate. */
	int32 StageChestPrice = 0;

	FTimerHandle PortalCountdownHandle;
	FTimerHandle EndingHandle;
	void GatherPartyForEnding();
	void LeaveWithoutBoss();
	bool bHasFreshMenuWorld = false;
	bool bSandbox = false;
	bool bSandboxBoss = false;
	/** The sandbox always plays on Normal. */
	EDuckDifficulty DifficultyBeforeSandbox = EDuckDifficulty::Normal;
	bool bAssistedRun = false;
	bool bOldMapsRun = false;
	FGuid RunId = FGuid::NewGuid();

	// --- Run summary (DuckRunSummary.cpp) ---
	/** Publishes every player's totals. Call before anything resets them. */
	void FinishRun(bool bVictory);
	/** A new run starts: nothing is left to show or to add. */
	void ClearRunSummary();
	TArray<FDuckRunSummaryRow> Leavers;
	FString LastBlow;

	FString RiftOpener;
	bool IsParty() const { return GetWorld()->GetNetDriver() != nullptr; }
	bool IsRunInProgress() const;
	void UpdatePartySize(const AController* Leaving = nullptr);
	/** Takes everything the player collected and gives them this champion, at full health. */
	void ResetForNewRun(ADuckPlayerState& Player, UDuckCharacterClassData* Class);
	void BeginRiftCountdown(float Seconds);
	void ClearRiftCountdown();
	void StartPlaytestRun();
	void StartPlaytestStage();
	void EnterHaven();
	void MoveToHaven(ADuckPlayerCharacter* Player, int32 Lane);
	void EnterMainMenuWorld(bool bGenerateFreshWorld);
	void PositionPlayersForMenuShowcase();
	void TeleportPartyToBossArena();
	/** Leaves for the next place in a moment, so that everyone sees the rift close over them. At once when nothing is shown. */
	void LeaveRealm(void (ADuckGameMode::*Go)());
	void EnterNextStage();
	/** The party stands in a new place. A new stage begins with the film of its arrival. */
	void NoteArrival(bool bFilm);

	/** A party finds one totem in every stage that brings back the fallen. Alone there is nobody to bring back. */
	void PlaceTotemPole();
	void RemoveTotemPole();
	TWeakObjectPtr<ADuckTotemPole> TotemPole;
	void TeleportPartyToStageStart();
};
