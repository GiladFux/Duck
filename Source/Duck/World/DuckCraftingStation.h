#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckCraftingStation.generated.h"

class USphereComponent;

UENUM(BlueprintType)
enum class EDuckStationAction : uint8
{
	UpgradeWeapon,
	CraftHealthPotion,
	ForgeRandomRelic
};

/** Stage Forge / Upgrade Anvil where players spend Gold & Rift Shards */
UCLASS()
class DUCK_API ADuckCraftingStation : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckCraftingStation();

	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<USphereComponent> InteractSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<UStaticMeshComponent> AnvilBaseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<UStaticMeshComponent> CrystalCoreMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Station")
	EDuckStationAction StationAction = EDuckStationAction::UpgradeWeapon;

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override;
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;
};
