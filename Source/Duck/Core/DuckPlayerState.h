#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "Core/DuckAchievements.h"
#include "Core/DuckProgression.h"
#include "Core/DuckRunSummary.h"
#include "DuckPlayerState.generated.h"

class UDuckAbilitySystemComponent;
class UDuckAttributeSet;
class UDuckInventoryComponent;
class UDuckRelicComponent;
class UDuckHavenComponent;
class UDuckCommsComponent;
class UDuckCharacterClassData;

UCLASS()
class DUCK_API ADuckPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ADuckPlayerState();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void PostInitializeComponents() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintCallable, Category = "GAS")
	UDuckAbilitySystemComponent* GetDuckASC() const { return AbilitySystemComponent; }

	UFUNCTION(BlueprintCallable, Category = "GAS")
	UDuckAttributeSet* GetDuckAttributeSet() const { return AttributeSet; }

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	UDuckInventoryComponent* GetInventoryComponent() const { return InventoryComponent; }

	UFUNCTION(BlueprintCallable, Category = "Relics")
	UDuckRelicComponent* GetRelicComponent() const { return RelicComponent; }

	UDuckHavenComponent* GetHaven() const { return HavenComponent; }
	UDuckCommsComponent* GetComms() const { return CommsComponent; }

	/** Sets the base health, attack and speed from the class, the level and what was bought in Duck Haven */
	void ApplyLevelStats();

	UFUNCTION(BlueprintCallable, Category = "Class")
	UDuckCharacterClassData* GetSelectedClass() const { return SelectedClass; }

	UFUNCTION(BlueprintCallable, Category = "Class")
	void SelectCharacterClass(UDuckCharacterClassData* NewClass);

	/** Skin worn by the current champion. Never null once a champion is chosen. Everyone sees it. */
	const struct FDuckSkinDef* GetSkin() const;
	/** Server only. Remembered for the skin's champion and worn whenever that champion is played. Unknown skins are ignored. */
	void SetSkin(FName NewSkinId);

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void AddKill(bool bElite = false);

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void ResetRunStats();

	UFUNCTION(BlueprintCallable, Category = "Stats")
	int32 GetKills() const { return Kills; }

	UFUNCTION(BlueprintPure, Category = "Progression")
	int32 GetRunLevel() const { return RunLevel; }

	UFUNCTION(BlueprintPure, Category = "Progression")
	int32 GetRunXP() const { return RunXP; }

	UFUNCTION(BlueprintPure, Category = "Progression")
	int32 GetXPToNextLevel() const { return XPToNextLevel; }

	UFUNCTION(BlueprintPure, Category = "Progression")
	float GetHealthRegenPerSecond() const;

	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Progression")
	void AddRunXP(int32 Amount);

	// --- Lobby (replicated to everyone, written by the server) ---
	bool IsReady() const { return bReady; }
	bool IsPartyHost() const { return bPartyHost; }
	/** Joined a run in progress and is still picking a champion. Has no pawn yet. */
	bool IsChoosingChampion() const { return bChoosingChampion; }
	void SetReady(bool bNewReady) { if (HasAuthority()) bReady = bNewReady; }
	void SetPartyHost(bool bNewHost) { if (HasAuthority()) bPartyHost = bNewHost; }
	void SetChoosingChampion(bool bNewChoosing) { if (HasAuthority()) bChoosingChampion = bNewChoosing; }

	// --- Achievements. Counted here on the server; the owning client keeps the profile. ---
	/** Raises a value of this run for the champion in play. */
	void ReportFeat(EDuckFeat Feat, int32 Value, int32 Param = 0);
	void CountFeat(EDuckFeat Feat, int32 Amount = 1, int32 Param = 0);
	/** Coming back during the same visit does not count again. */
	void CountHavenVisit();
	void CountRelic(FName RelicId);
	void BeginBossFight() { bFlawlessFight = true; }
	void LoseFlawless() { bFlawlessFight = false; }
	void CreditBoss(int32 Chapter, bool bParty);
	/** Reveals loot in the owner's collection. */
	void AnnounceLoot(FName Id, bool bRelic);

	/** Server only totals for the run summary. */
	FDuckRunStats RunStats;
	/** Damage dealt by each relic's effects in this run. Server only. */
	TMap<FName, float> RelicDamage;
	/** Relic is the one that dealt the hit. None for the hero's own attacks. */
	void RecordDamage(const AActor* Target, float Lost, FName Relic);

	void ShareKillXP(bool bBoss, bool bElite);
	void MatchPartyProgress();

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void SetIsDowned(bool bDowned) { bIsDowned = bDowned; }

	UFUNCTION(BlueprintCallable, Category = "Stats")
	bool IsDowned() const { return bIsDowned; }

protected:
	/** False in menus, the sandbox, playtests and runs helped by debug keys. */
	bool CountsFeats() const;
	/** Sends every counter that rose since the last time. */
	void FlushFeats();

	struct FFeatCount { int32 Value = 0; bool bPending = false; };
	TMap<TTuple<EDuckFeat, FName, int32>, FFeatCount> RunFeats;	// Feat, champion, param. A swap keeps each champion's own count
	TSet<FName> RunRelics;			// Collected in this run
	TArray<double> KillTimes;
	TSet<FName> AnnouncedLoot;
	bool bFlawlessFight = false;
	TMap<FName, FName> ChampionSkins;

	FDuckProgression Progression;
	void RegenerateHealth();

	UPROPERTY(Replicated)
	int32 RunLevel = 1;

	UPROPERTY(Replicated)
	int32 RunXP = 0;

	UPROPERTY(Replicated)
	int32 XPToNextLevel = 50;

	UPROPERTY(Replicated)
	float RegenPercentPerSecond = 0.75f;

	UPROPERTY(Replicated)
	float RegenPerSecond = 1.f;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UDuckInventoryComponent> InventoryComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Relics")
	TObjectPtr<UDuckRelicComponent> RelicComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Haven")
	TObjectPtr<UDuckHavenComponent> HavenComponent;

	UPROPERTY()
	TObjectPtr<UDuckCommsComponent> CommsComponent;

	UPROPERTY(Replicated)
	bool bReady = false;

	UPROPERTY(Replicated)
	bool bPartyHost = false;

	UPROPERTY(Replicated)
	bool bChoosingChampion = false;

	// Built-in classes are local registry objects, so send their stable IDs.
	UPROPERTY(ReplicatedUsing = OnRep_SelectedClass)
	FName SelectedClassId;

	UPROPERTY(ReplicatedUsing = OnRep_SelectedClass)
	FName SelectedSkinId;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Class")
	TObjectPtr<UDuckCharacterClassData> SelectedClass;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stats")
	int32 Kills = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stats")
	bool bIsDowned = false;

	UFUNCTION()
	void OnRep_SelectedClass();
};
