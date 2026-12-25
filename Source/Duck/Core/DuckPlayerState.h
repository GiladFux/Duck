#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "Core/DuckProgression.h"
#include "DuckPlayerState.generated.h"

class UDuckAbilitySystemComponent;
class UDuckAttributeSet;
class UDuckInventoryComponent;
class UDuckRelicComponent;
class UDuckHavenComponent;
class UDuckCharacterClassData;

UCLASS()
class DUCK_API ADuckPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ADuckPlayerState();

	virtual void BeginPlay() override;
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

	/** Sets the base health, attack and speed from the class, the level and what was bought in Duck Haven */
	void ApplyLevelStats();

	UFUNCTION(BlueprintCallable, Category = "Class")
	UDuckCharacterClassData* GetSelectedClass() const { return SelectedClass; }

	UFUNCTION(BlueprintCallable, Category = "Class")
	void SelectCharacterClass(UDuckCharacterClassData* NewClass);

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void AddKill();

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
	float GetHealthRegenPerSecond() const { return HealthRegenPerSecond; }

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

	void ShareKillXP(bool bBoss, bool bElite);
	void MatchPartyProgress();

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void SetIsDowned(bool bDowned) { bIsDowned = bDowned; }

	UFUNCTION(BlueprintCallable, Category = "Stats")
	bool IsDowned() const { return bIsDowned; }

protected:
	FDuckProgression Progression;
	void RegenerateHealth();

	UPROPERTY(Replicated)
	int32 RunLevel = 1;

	UPROPERTY(Replicated)
	int32 RunXP = 0;

	UPROPERTY(Replicated)
	int32 XPToNextLevel = 50;

	UPROPERTY(Replicated)
	float HealthRegenPerSecond = 1.f;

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

	UPROPERTY(Replicated)
	bool bReady = false;

	UPROPERTY(Replicated)
	bool bPartyHost = false;

	UPROPERTY(Replicated)
	bool bChoosingChampion = false;

	// Built-in classes are local registry objects, so send their stable IDs.
	UPROPERTY(ReplicatedUsing = OnRep_SelectedClass)
	FName SelectedClassId;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Class")
	TObjectPtr<UDuckCharacterClassData> SelectedClass;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stats")
	int32 Kills = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stats")
	bool bIsDowned = false;

	UFUNCTION()
	void OnRep_SelectedClass();
};
