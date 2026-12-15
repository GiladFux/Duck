#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "DuckPlayerState.generated.h"

class UDuckAbilitySystemComponent;
class UDuckAttributeSet;
class UDuckInventoryComponent;
class UDuckRelicComponent;
class UDuckCharacterClassData;

UCLASS()
class DUCK_API ADuckPlayerState : public APlayerState, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ADuckPlayerState();

	virtual void BeginPlay() override;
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

	UFUNCTION(BlueprintCallable, Category = "Stats")
	void SetIsDowned(bool bDowned) { bIsDowned = bDowned; }

	UFUNCTION(BlueprintCallable, Category = "Stats")
	bool IsDowned() const { return bIsDowned; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UDuckInventoryComponent> InventoryComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Relics")
	TObjectPtr<UDuckRelicComponent> RelicComponent;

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
