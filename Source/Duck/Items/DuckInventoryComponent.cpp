#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

UDuckInventoryComponent::UDuckInventoryComponent()
{
	SetIsReplicatedByDefault(true);
}

void UDuckInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDuckInventoryComponent, ActiveItem);
	DOREPLIFETIME(UDuckInventoryComponent, ActiveItemReadyTime);
	DOREPLIFETIME(UDuckInventoryComponent, EquippedWeapon);
	DOREPLIFETIME(UDuckInventoryComponent, WeaponUpgradeLevel);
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

double UDuckInventoryComponent::GetServerTime() const
{
	const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	return GS ? GS->GetServerWorldTimeSeconds() : 0.0;
}

float UDuckInventoryComponent::GetActiveItemCooldownRemaining() const
{
	return static_cast<float>(FMath::Max(0.0, ActiveItemReadyTime - GetServerTime()));
}

UDuckItemData* UDuckInventoryComponent::SetActiveItem(UDuckItemData* Item)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Item || Item->Category != EDuckItemCategory::Consumable) return nullptr;

	// The cooldown belongs to the slot, so swapping items never refreshes it
	UDuckItemData* Replaced = ActiveItem;
	ActiveItem = Item;
	OnInventoryChanged.Broadcast();
	return Replaced;
}

bool UDuckInventoryComponent::WouldActiveItemHaveEffect() const
{
	const UDuckAbilitySystemComponent* ASC = GetOwnerASC();
	const UDuckAttributeSet* AS = ASC ? ASC->GetSet<UDuckAttributeSet>() : nullptr;
	if (!AS || !ActiveItem) return false;

	const FDuckStatBonus NoBuff;
	return !FDuckStatBonus::StaticStruct()->CompareScriptStruct(&ActiveItem->ConsumableTempBuff, &NoBuff, PPF_None)
		|| (ActiveItem->ConsumableHealAmount > 0.f && AS->GetHealth() < AS->GetMaxHealth())
		|| (ActiveItem->ConsumableShieldAmount > 0.f && AS->GetShield() < ASC->GetTemporaryShieldCap());
}

bool UDuckInventoryComponent::UseActiveItem()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !ActiveItem || GetActiveItemCooldownRemaining() > 0.f) return false;

	UDuckAbilitySystemComponent* ASC = GetOwnerASC();
	if (!ASC || !WouldActiveItemHaveEffect()) return false;

	if (ActiveItem->ConsumableHealAmount > 0.f)
	{
		ASC->ApplyHealToSelf(ActiveItem->ConsumableHealAmount);
	}
	if (ActiveItem->ConsumableShieldAmount > 0.f)
	{
		ASC->GrantTemporaryShield(ActiveItem->ConsumableShieldAmount);
	}
	ASC->ApplyStatBonusesEffect(ActiveItem->ConsumableTempBuff, 1.0f, ActiveItem->ConsumableBuffDuration);

	ActiveItemReadyTime = GetServerTime() + ActiveItem->ActiveCooldown;
	OnInventoryChanged.Broadcast();
	return true;
}

void UDuckInventoryComponent::EquipWeaponDirect(UDuckItemData* Weapon, int32 InUpgradeLevel)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	EquippedWeapon = Weapon;
	WeaponUpgradeLevel = FMath::Max(0, InUpgradeLevel);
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
}
