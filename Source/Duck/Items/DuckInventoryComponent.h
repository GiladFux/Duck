#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ActiveGameplayEffectHandle.h"
#include "DuckTypes.h"
#include "DuckInventoryComponent.generated.h"

class UDuckItemData;
class UDuckAbilitySystemComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDuckOnInventoryChanged);

UCLASS(ClassGroup=(Duck), meta=(BlueprintSpawnableComponent))
class DUCK_API UDuckInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckInventoryComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FDuckOnInventoryChanged OnInventoryChanged;

	/** The single active item the player carries. Passive items live in UDuckRelicComponent. */
	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UDuckItemData> ActiveItem;

	/** Server world time at which the active item can be used again */
	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	double ActiveItemReadyTime = 0.0;

	/** Weapon tied to the selected class */
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UDuckItemData> EquippedWeapon;

	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	int32 WeaponUpgradeLevel = 0;

	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	int32 Gold = 60;

	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	int32 RiftShards = 1;

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void AddGold(int32 Amount);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool SpendGold(int32 Amount);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void AddRiftShards(int32 Amount);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool SpendRiftShards(int32 Amount);

	/** Puts Item in the active slot and returns the item it replaced (null if the slot was empty) */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	UDuckItemData* SetActiveItem(UDuckItemData* Item);

	/** Returns false, without spending the cooldown, when the item is not ready or would do nothing */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool UseActiveItem();

	/** False when the held item only heals or shields and neither can go any higher */
	bool WouldActiveItemHaveEffect() const;

	/** Seconds until the active item is ready (0 = ready). Valid on server and clients. */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	float GetActiveItemCooldownRemaining() const;

	/** Resets the [Q] active item cooldown immediately (used on run restart) */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void ResetActiveItemCooldown();

	/** Resets gold, shards, weapon upgrade level, and active item for a fresh run */
	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void ResetForNewRun();

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void EquipWeaponDirect(UDuckItemData* Weapon, int32 InUpgradeLevel = 0);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool UpgradeEquippedWeapon();

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 GetWeaponUpgradeGoldCost() const { return 45 + WeaponUpgradeLevel * 35; }

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 GetWeaponUpgradeShardCost() const { return 1 + (WeaponUpgradeLevel / 2); }

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void ReapplyEquipmentEffects();

protected:
	// Some class weapons exist only as registry fallbacks on each machine.
	UPROPERTY(ReplicatedUsing = OnRep_EquippedWeapon)
	FName EquippedWeaponId;

	UFUNCTION()
	void OnRep_EquippedWeapon();

	FActiveGameplayEffectHandle WeaponEffectHandle;
	FTimerHandle FirestormTimerHandle;
	int32 FirestormRemainingTicks = 0;
	float FirestormRadius = 0.f;
	FVector FirestormOrigin = FVector::ZeroVector;
	TWeakObjectPtr<class ADuckPlayerCharacter> FirestormCaster;
	int32 FirestormStage = 0;

	void TriggerFirestormPulse(float FirestormAttackMultiplier);

	UDuckAbilitySystemComponent* GetOwnerASC() const;
	double GetServerTime() const;

	UFUNCTION()
	void OnRep_InventoryData();
};
