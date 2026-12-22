#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckCraftingStation.generated.h"

class USphereComponent;
class UMaterialInstanceDynamic;

UENUM(BlueprintType)
enum class EDuckStationAction : uint8
{
	UpgradeWeapon,
	CraftHealthPotion,
	ForgeRandomRelic
};

/** Stage Forge / Upgrade Anvil where players spend Gold */
UCLASS()
class DUCK_API ADuckCraftingStation : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckCraftingStation();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static constexpr int32 PotionCraftGoldCost = 50;
	static constexpr int32 RelicForgeGoldCost = 135;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<USphereComponent> InteractSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<UStaticMeshComponent> AnvilBaseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Station")
	TObjectPtr<UStaticMeshComponent> CrystalCoreMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_StationAction, Category = "Station")
	EDuckStationAction StationAction = EDuckStationAction::UpgradeWeapon;

	// Tracks repeated uses on this station so Relic Forges / Brews escalate exponentially too.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Station")
	int32 ForgeUseCount = 0;

	UFUNCTION(BlueprintCallable, Category = "Station")
	void SetStationAction(EDuckStationAction NewAction);

	UFUNCTION(BlueprintCallable, Category = "Station")
	int32 GetCurrentGoldCost(const ADuckPlayerCharacter* Interactor = nullptr) const;

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override;
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

protected:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CrystalCoreMID;

	double LastRefuseFeedbackTime = -10.0;

	UFUNCTION()
	void OnRep_StationAction();

	void UpdateStationVisuals();
	static FLinearColor GetActionGlowColor(EDuckStationAction Action);
};
