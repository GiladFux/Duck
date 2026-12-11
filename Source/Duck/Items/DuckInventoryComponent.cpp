#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "AbilitySystemGlobals.h"
#include "Net/UnrealNetwork.h"

UDuckInventoryComponent::UDuckInventoryComponent()
{
	SetIsReplicatedByDefault(true);
}

void UDuckInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDuckInventoryComponent, BagItems);
	DOREPLIFETIME(UDuckInventoryComponent, EquippedWeapon);
	DOREPLIFETIME(UDuckInventoryComponent, WeaponUpgradeLevel);
	DOREPLIFETIME(UDuckInventoryComponent, EquippedArmor);
	DOREPLIFETIME(UDuckInventoryComponent, Gold);
	DOREPLIFETIME(UDuckInventoryComponent, RiftShards);
}

void UDuckInventoryComponent::OnRep_InventoryData()
{
	OnInventoryChanged.Broadcast();
}

UDuckAbilitySystemComponent* UDuckInventoryComponent::GetOwnerASC() const
{
	return Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()));
}

void UDuckInventoryComponent::AddGold(int32 Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Amount <= 0) return;

	float Mult = 1.0f;
	if (UDuckAbilitySystemComponent* ASC = GetOwnerASC())
	{
		if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
		{
			Mult = FMath::Max(0.5f, AS->GetGoldMultiplier());
		}
	}

	Gold += FMath::Max(1, FMath::RoundToInt(Amount * Mult));
	OnInventoryChanged.Broadcast();
}

bool UDuckInventoryComponent::SpendGold(int32 Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Amount < 0 || Gold < Amount) return false;
	Gold -= Amount;
	OnInventoryChanged.Broadcast();
	return true;
}

void UDuckInventoryComponent::AddRiftShards(int32 Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Amount <= 0) return;
	RiftShards += Amount;
	OnInventoryChanged.Broadcast();
}

bool UDuckInventoryComponent::SpendRiftShards(int32 Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Amount < 0 || RiftShards < Amount) return false;
	RiftShards -= Amount;
	OnInventoryChanged.Broadcast();
	return true;
}

bool UDuckInventoryComponent::AddItem(UDuckItemData* Item, int32 Quantity, int32 UpgradeLevel)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Item || Quantity <= 0) return false;

	// Auto-equip if empty slot
	if (Item->Category == EDuckItemCategory::Weapon && !EquippedWeapon)
	{
		EquipWeaponDirect(Item, UpgradeLevel);
		return true;
	}
	if (Item->Category == EDuckItemCategory::Armor && !EquippedArmor)
	{
		EquipArmorDirect(Item);
		return true;
	}

	// Stack if stackable
	if (Item->MaxStack > 1)
	{
		for (FDuckInventorySlot& Slot : BagItems.Items)
		{
			if (Slot.Item == Item && Slot.UpgradeLevel == UpgradeLevel && Slot.Quantity < Item->MaxStack)
			{
				Slot.Quantity = FMath::Min(Item->MaxStack, Slot.Quantity + Quantity);
				BagItems.MarkItemDirty(Slot);
				OnInventoryChanged.Broadcast();
				return true;
			}
		}
	}

	FDuckInventorySlot NewSlot;
	NewSlot.Item = Item;
	NewSlot.Quantity = Quantity;
	NewSlot.UpgradeLevel = UpgradeLevel;
	BagItems.Items.Add(NewSlot);
	BagItems.MarkItemDirty(BagItems.Items.Last());
	OnInventoryChanged.Broadcast();
	return true;
}

bool UDuckInventoryComponent::UseBagSlot(int32 SlotIndex)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !BagItems.Items.IsValidIndex(SlotIndex)) return false;

	FDuckInventorySlot& Slot = BagItems.Items[SlotIndex];
	if (!Slot.Item || Slot.Quantity <= 0) return false;

	if (Slot.Item->Category == EDuckItemCategory::Weapon || Slot.Item->Category == EDuckItemCategory::Armor)
	{
		return EquipItemFromBag(SlotIndex);
	}

	if (Slot.Item->Category == EDuckItemCategory::Consumable)
	{
		if (UDuckAbilitySystemComponent* ASC = GetOwnerASC())
		{
			if (Slot.Item->ConsumableHealAmount > 0.f)
			{
				ASC->ApplyHealToSelf(Slot.Item->ConsumableHealAmount);
			}
			if (Slot.Item->ConsumableShieldAmount > 0.f)
			{
				ASC->GrantTemporaryShield(Slot.Item->ConsumableShieldAmount);
			}
			ASC->ApplyStatBonusesEffect(Slot.Item->ConsumableTempBuff, 1.0f, Slot.Item->ConsumableBuffDuration);
		}

		Slot.Quantity--;
		if (Slot.Quantity <= 0)
		{
			BagItems.Items.RemoveAt(SlotIndex);
			BagItems.MarkArrayDirty();
		}
		else
		{
			BagItems.MarkItemDirty(Slot);
		}
		OnInventoryChanged.Broadcast();
		return true;
	}

	return false;
}

bool UDuckInventoryComponent::EquipItemFromBag(int32 SlotIndex)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !BagItems.Items.IsValidIndex(SlotIndex)) return false;

	FDuckInventorySlot Slot = BagItems.Items[SlotIndex];
	if (!Slot.Item) return false;

	if (Slot.Item->Category == EDuckItemCategory::Weapon)
	{
		UDuckItemData* OldWeapon = EquippedWeapon;
		const int32 OldLvl = WeaponUpgradeLevel;

		BagItems.Items.RemoveAt(SlotIndex);
		BagItems.MarkArrayDirty();

		EquipWeaponDirect(Slot.Item, Slot.UpgradeLevel);
		if (OldWeapon)
		{
			AddItem(OldWeapon, 1, OldLvl);
		}
		return true;
	}
	else if (Slot.Item->Category == EDuckItemCategory::Armor)
	{
		UDuckItemData* OldArmor = EquippedArmor;

		BagItems.Items.RemoveAt(SlotIndex);
		BagItems.MarkArrayDirty();

		EquipArmorDirect(Slot.Item);
		if (OldArmor)
		{
			AddItem(OldArmor, 1, 0);
		}
		return true;
	}

	return false;
}

void UDuckInventoryComponent::EquipWeaponDirect(UDuckItemData* Weapon, int32 InUpgradeLevel)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	EquippedWeapon = Weapon;
	WeaponUpgradeLevel = FMath::Max(0, InUpgradeLevel);
	ReapplyEquipmentEffects();
	OnInventoryChanged.Broadcast();
}

void UDuckInventoryComponent::EquipArmorDirect(UDuckItemData* Armor)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	EquippedArmor = Armor;
	ReapplyEquipmentEffects();
	OnInventoryChanged.Broadcast();
}

bool UDuckInventoryComponent::UpgradeEquippedWeapon()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !EquippedWeapon) return false;

	const int32 GoldCost = GetWeaponUpgradeGoldCost();
	const int32 ShardCost = GetWeaponUpgradeShardCost();
	if (Gold < GoldCost || RiftShards < ShardCost)
	{
		return false;
	}

	Gold -= GoldCost;
	RiftShards -= ShardCost;
	WeaponUpgradeLevel++;
	ReapplyEquipmentEffects();
	OnInventoryChanged.Broadcast();
	return true;
}

void UDuckInventoryComponent::ReapplyEquipmentEffects()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;

	UDuckAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC) return;

	if (WeaponEffectHandle.IsValid())
	{
		ASC->RemoveActiveGameplayEffect(WeaponEffectHandle);
		WeaponEffectHandle.Invalidate();
	}
	if (ArmorEffectHandle.IsValid())
	{
		ASC->RemoveActiveGameplayEffect(ArmorEffectHandle);
		ArmorEffectHandle.Invalidate();
	}

	if (EquippedWeapon)
	{
		FDuckStatBonus Total = EquippedWeapon->EquipStatBonus;
		const float Lvl = static_cast<float>(WeaponUpgradeLevel);
		Total.AttackPower += EquippedWeapon->PerUpgradeLevelBonus.AttackPower * Lvl;
		Total.AttackSpeed += EquippedWeapon->PerUpgradeLevelBonus.AttackSpeed * Lvl;
		Total.CritChance += EquippedWeapon->PerUpgradeLevelBonus.CritChance * Lvl;
		Total.CritMultiplier += EquippedWeapon->PerUpgradeLevelBonus.CritMultiplier * Lvl;
		Total.ArmorPenetration += EquippedWeapon->PerUpgradeLevelBonus.ArmorPenetration * Lvl;
		Total.LifeSteal += EquippedWeapon->PerUpgradeLevelBonus.LifeSteal * Lvl;

		WeaponEffectHandle = ASC->ApplyStatBonusesEffect(Total, 1.0f, -1.f);
	}

	if (EquippedArmor)
	{
		ArmorEffectHandle = ASC->ApplyStatBonusesEffect(EquippedArmor->EquipStatBonus, 1.0f, -1.f);
	}
}
