#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "ActiveGameplayEffectHandle.h"
#include "DuckTypes.h"
#include "DuckInventoryComponent.generated.h"

class UDuckItemData;
class UDuckAbilitySystemComponent;

USTRUCT(BlueprintType)
struct FDuckInventorySlot : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UDuckItemData> Item = nullptr;

	UPROPERTY(BlueprintReadOnly)
	int32 Quantity = 0;

	UPROPERTY(BlueprintReadOnly)
	int32 UpgradeLevel = 0;
};

USTRUCT(BlueprintType)
struct FDuckInventoryList : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDuckInventorySlot> Items;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FDuckInventorySlot, FDuckInventoryList>(Items, DeltaParms, *this);
	}
};

template<>
struct TStructOpsTypeTraits<FDuckInventoryList> : public TStructOpsTypeTraitsBase2<FDuckInventoryList>
{
	enum { WithNetDeltaSerializer = true };
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDuckOnInventoryChanged);

UCLASS(ClassGroup=(Duck), meta=(BlueprintSpawnableComponent))
class DUCK_API UDuckInventoryComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckInventoryComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(BlueprintAssignable, Category = "Inventory")
	FDuckOnInventoryChanged OnInventoryChanged;

	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	FDuckInventoryList BagItems;

	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UDuckItemData> EquippedWeapon;

	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	int32 WeaponUpgradeLevel = 0;

	UPROPERTY(ReplicatedUsing = OnRep_InventoryData, BlueprintReadOnly, Category = "Inventory")
	TObjectPtr<UDuckItemData> EquippedArmor;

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

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool AddItem(UDuckItemData* Item, int32 Quantity = 1, int32 UpgradeLevel = 0);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool UseBagSlot(int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool EquipItemFromBag(int32 SlotIndex);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void EquipWeaponDirect(UDuckItemData* Weapon, int32 InUpgradeLevel = 0);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void EquipArmorDirect(UDuckItemData* Armor);

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	bool UpgradeEquippedWeapon();

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 GetWeaponUpgradeGoldCost() const { return 45 + WeaponUpgradeLevel * 35; }

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	int32 GetWeaponUpgradeShardCost() const { return 1 + (WeaponUpgradeLevel / 2); }

	UFUNCTION(BlueprintCallable, Category = "Inventory")
	void ReapplyEquipmentEffects();

protected:
	FActiveGameplayEffectHandle WeaponEffectHandle;
	FActiveGameplayEffectHandle ArmorEffectHandle;

	UDuckAbilitySystemComponent* GetOwnerASC() const;

	UFUNCTION()
	void OnRep_InventoryData();
};
