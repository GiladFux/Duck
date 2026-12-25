#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckTypes.h"
#include "DuckLootPickup.generated.h"

class USphereComponent;
class UDuckItemData;
class UDuckRelicData;

UENUM(BlueprintType)
enum class EDuckPickupKind : uint8
{
	Gold,
	ActiveItem,
	Relic
};

UCLASS()
class DUCK_API ADuckLootPickup : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckLootPickup();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<USphereComponent> InteractSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UStaticMeshComponent> PedestalMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UStaticMeshComponent> CoreMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UStaticMeshComponent> RarityBeamMesh;

	UPROPERTY(ReplicatedUsing = OnRep_PickupData, BlueprintReadOnly, Category = "Pickup")
	EDuckPickupKind PickupKind = EDuckPickupKind::Gold;

	UPROPERTY(ReplicatedUsing = OnRep_PickupData, BlueprintReadOnly, Category = "Pickup")
	int32 Amount = 15;

	UPROPERTY(ReplicatedUsing = OnRep_PickupData, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UDuckItemData> ItemData;

	UPROPERTY(ReplicatedUsing = OnRep_PickupData, BlueprintReadOnly, Category = "Pickup")
	TObjectPtr<UDuckRelicData> RelicData;

	/** Server world time from which the pickup can be taken. Swapped-out items wait briefly so a second press cannot undo the swap. */
	UPROPERTY(Replicated)
	double InteractableTime = 0.0;

	/** The world model that belongs to a HUD icon, or the missing marker */
	static UStaticMesh* LoadModel(const TCHAR* IconPath);

	void InitAsGold(int32 InGold);
	void InitAsActiveItem(UDuckItemData* InItem);
	void InitAsRelic(UDuckRelicData* InRelic);
	void SetLaunchVelocity(const FVector& InVelocity);

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return 0; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

protected:
	float BobTime = 0.f;
	FVector BaseLocation = FVector::ZeroVector;
	FVector LaunchVelocity = FVector::ZeroVector;
	bool bSettled = false;

	UFUNCTION()
	void OnRep_PickupData();

	void RefreshVisuals();
	void PayParty() const;
};
