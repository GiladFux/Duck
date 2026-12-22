#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckLootChest.generated.h"

class USphereComponent;
class UDuckRelicData;

UCLASS()
class DUCK_API ADuckLootChest : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckLootChest();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chest")
	TObjectPtr<USphereComponent> InteractSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chest")
	TObjectPtr<UStaticMeshComponent> BaseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chest")
	TObjectPtr<USceneComponent> LidHinge;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chest")
	TObjectPtr<UStaticMeshComponent> LidMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Chest")
	TObjectPtr<UStaticMeshComponent> RarityBeamMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Chest")
	int32 BaseGoldCost = 45;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Chest")
	int32 GoldCost = 45;

	void RefreshScaledGoldCost();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Chest")
	bool bGuaranteedRareOrBetter = false;

	// Assigned by the server before FinishSpawning. Vaults always give relics.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Chest")
	bool bEquipmentChest = false;

	UPROPERTY(ReplicatedUsing = OnRep_Opened, BlueprintReadOnly, Category = "Chest")
	bool bIsOpened = false;

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return GoldCost; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

	UDuckRelicData* GetStackOffer(ADuckPlayerCharacter* Interactor) const;
	void TryStackRelic(ADuckPlayerCharacter* Interactor, FName RelicId, int32 ExpectedStacks, int32 ExpectedCost);

protected:
	// Replicate once so rounding the chest transform on a client cannot change its offer.
	UPROPERTY(Replicated)
	uint32 StackSeed = 0;

	void OpenChest(ADuckPlayerCharacter* Interactor, UDuckRelicData* SelectedRelic);

	bool bUsingCustomMesh = false;
	bool bUsingSplitCustomMesh = false;
	bool bAnimatingOpen = false;
	float OpenAnimElapsed = 0.f;
	float CostRefreshTimer = 0.f;
	float BaseMeshScale = 1.02f;

	UFUNCTION()
	void OnRep_Opened();
};
