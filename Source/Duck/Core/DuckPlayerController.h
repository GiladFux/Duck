#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "InputActionValue.h"
#include "GameplayTagContainer.h"
#include "DuckPlayerController.generated.h"

class UInputMappingContext;
class UInputAction;
class UDuckRelicData;
class UDuckItemData;

UCLASS()
class DUCK_API ADuckPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ADuckPlayerController();

	virtual void BeginPlay() override;
	virtual void SetupInputComponent() override;

	/** True while Tab is held */
	UPROPERTY(BlueprintReadOnly, Category = "UI")
	bool bShowInventoryOverlay = false;

	UPROPERTY(BlueprintReadOnly, Category = "UI")
	bool bShowClassSelectOverlay = false;

	UFUNCTION(Server, Reliable)
	void ServerInteract();

	UFUNCTION(Server, Reliable)
	void ServerSelectClassByIndex(int32 ClassIndex);

	UFUNCTION(Server, Reliable)
	void ServerUseActiveItem();

	UFUNCTION(Server, Reliable)
	void ServerWarpToBossDebug();

	UFUNCTION(Server, Reliable)
	void ServerRestartRun();

	UFUNCTION(Server, Reliable)
	void ServerGrantTestLootDebug();

	UFUNCTION(Client, Reliable)
	void ClientNotifyRelicAcquired(UDuckRelicData* Relic, int32 NewStackCount);

	UFUNCTION(Client, Reliable)
	void ClientNotifyItemAcquired(UDuckItemData* Item);

	/** Quiet cue when [Q] did nothing (on cooldown, or the item would have no effect) */
	UFUNCTION(Client, Unreliable)
	void ClientNotifyItemRefused();

protected:
	UPROPERTY() TObjectPtr<UInputMappingContext> DefaultIMC;
	UPROPERTY() TObjectPtr<UInputAction> IA_Move;
	UPROPERTY() TObjectPtr<UInputAction> IA_Look;
	UPROPERTY() TObjectPtr<UInputAction> IA_Jump;
	UPROPERTY() TObjectPtr<UInputAction> IA_Primary;
	UPROPERTY() TObjectPtr<UInputAction> IA_Secondary;
	UPROPERTY() TObjectPtr<UInputAction> IA_Utility;
	UPROPERTY() TObjectPtr<UInputAction> IA_Special;
	UPROPERTY() TObjectPtr<UInputAction> IA_Interact;
	UPROPERTY() TObjectPtr<UInputAction> IA_ActiveItem;
	UPROPERTY() TObjectPtr<UInputAction> IA_HoldInventory;
	UPROPERTY() TObjectPtr<UInputAction> IA_ToggleClassMenu;
	UPROPERTY() TObjectPtr<UInputAction> IA_Slot1;
	UPROPERTY() TObjectPtr<UInputAction> IA_Slot2;
	UPROPERTY() TObjectPtr<UInputAction> IA_DebugBoss;
	UPROPERTY() TObjectPtr<UInputAction> IA_DebugRestart;
	UPROPERTY() TObjectPtr<UInputAction> IA_DebugLoot;

	void BuildDefaultEnhancedInput();

	void HandleMove(const FInputActionValue& Value);
	void HandleLook(const FInputActionValue& Value);
	void HandleJump();
	void HandleAbilityPressed(FGameplayTag InputTag);
	void HandleAbilityReleased(FGameplayTag InputTag);
	void HandleInteract();
	void HandleActiveItem();
	void HandleInventoryPressed();
	void HandleInventoryReleased();
	void SetInventoryOverlay(bool bShow);
	void HandleToggleClassMenu();
	void HandleSlot1();
	void HandleSlot2();
	void HandleDebugBoss();
	void HandleDebugRestart();
	void HandleDebugLoot();
};
