#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckLootChest.generated.h"

class UPointLightComponent;
class USphereComponent;
class UDuckRelicData;

UENUM(BlueprintType)
enum class EDuckChestKind : uint8
{
	Relic,
	Twin,	// Two relics for a higher price
	Cursed,	// Costs health instead of gold
	Gamble	// Cheap, but holds nothing, one relic or two
};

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
	bool bGuaranteedRareOrBetter = false;	// The Large Chest

	// Assigned by the server before FinishSpawning. Large chests always give relics.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Chest")
	bool bEquipmentChest = false;

	// Also assigned before FinishSpawning. Large and equipment chests stay on Relic.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Chest")
	EDuckChestKind Kind = EDuckChestKind::Relic;

	/** Chance from 0 to 1 that a relic becomes the Sacrifice of its rarity. Below 0 uses the balance file. */
	float SacrificeChance = -1.f;

	/** Health a cursed chest takes from this hero */
	float GetHealthCost(const ADuckPlayerCharacter* Interactor) const;

	UPROPERTY(ReplicatedUsing = OnRep_Opened, BlueprintReadOnly, Category = "Chest")
	bool bIsOpened = false;

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return GoldCost; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;
	virtual FString GetPingName() const override;

	UDuckRelicData* GetStackOffer(ADuckPlayerCharacter* Interactor) const;
	/** The rival duck emptied it. Opens without paying anyone. */
	void Rob();
	/** The lid rattles for this long, then it bursts open and the loot flies out. */
	float GetBurstSeconds() const { return bGuaranteedRareOrBetter ? 1.1f : 0.7f; }
	void TryStackRelic(ADuckPlayerCharacter* Interactor, FName RelicId, int32 ExpectedStacks, int32 ExpectedCost);

protected:
	// Replicate once so rounding the chest transform on a client cannot change its offer.
	UPROPERTY(Replicated)
	uint32 StackSeed = 0;

	void OpenChest(ADuckPlayerCharacter* Interactor, UDuckRelicData* SelectedRelic);
	int32 RollRelicCount() const;

	bool bAnimatingOpen = false;
	bool bBurst = false;
	float OpenAnimElapsed = 0.f;
	FTransform BaseRest, HingeRest;
	FLinearColor TrimColor = FLinearColor::White;

	/** The light inside, only there while it opens */
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> OpenGlow;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> OpenLight;

	void AnimateOpening();
	void BurstOpen();
	void PoseLid(const FRotator& Lean, float Hop, float Stretch, float LidPitch);
	float CostRefreshTimer = 0.f;
	float BaseMeshScale = 1.02f;

	UFUNCTION()
	void OnRep_Opened();
};
