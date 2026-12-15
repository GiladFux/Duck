#include "Core/DuckPlayerState.h"
#include "Core/DuckContentRegistry.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Net/UnrealNetwork.h"

ADuckPlayerState::ADuckPlayerState()
{
	SetNetUpdateFrequency(60.f);

	AbilitySystemComponent = CreateDefaultSubobject<UDuckAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);

	AttributeSet = CreateDefaultSubobject<UDuckAttributeSet>(TEXT("AttributeSet"));
	InventoryComponent = CreateDefaultSubobject<UDuckInventoryComponent>(TEXT("InventoryComponent"));
	RelicComponent = CreateDefaultSubobject<UDuckRelicComponent>(TEXT("RelicComponent"));
}

void ADuckPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckPlayerState, SelectedClassId);
	DOREPLIFETIME(ADuckPlayerState, Kills);
	DOREPLIFETIME(ADuckPlayerState, bIsDowned);
}

UAbilitySystemComponent* ADuckPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void ADuckPlayerState::BeginPlay()
{
	Super::BeginPlay();

	if (RelicComponent && AbilitySystemComponent)
	{
		RelicComponent->BindToASC(AbilitySystemComponent);
	}
}

void ADuckPlayerState::SelectCharacterClass(UDuckCharacterClassData* NewClass)
{
	if (!HasAuthority() || !NewClass || !AbilitySystemComponent || !AttributeSet)
	{
		return;
	}

	SelectedClass = NewClass;
	SelectedClassId = NewClass->ClassId;

	// Clear existing class abilities and grant the new class kit
	AbilitySystemComponent->ClearAllAbilities();

	auto GrantWithTag = [&](TSubclassOf<UDuckGameplayAbility> AbilityClass, const FGameplayTag& InputTag)
	{
		if (!AbilityClass) return;
		FGameplayAbilitySpec Spec(AbilityClass, 1);
		Spec.GetDynamicSpecSourceTags().AddTag(InputTag);
		AbilitySystemComponent->GiveAbility(Spec);
	};

	GrantWithTag(NewClass->PrimaryAbility, DuckTags::Ability_Primary);
	GrantWithTag(NewClass->SecondaryAbility, DuckTags::Ability_Secondary);
	GrantWithTag(NewClass->UtilityAbility, DuckTags::Ability_Utility);
	GrantWithTag(NewClass->SpecialAbility, DuckTags::Ability_Special);

	// Replacing a class must update existing GAS aggregators. Raw Init calls
	// leave the old base cached when gear or relic modifiers are reapplied.
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), NewClass->BaseMaxHealth);
	AttributeSet->InitHealth(NewClass->BaseMaxHealth);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMaxShieldAttribute(), NewClass->BaseMaxShield);
	AttributeSet->InitShield(NewClass->BaseMaxShield * 0.5f);
	AttributeSet->InitMaxStamina(100.f);
	AttributeSet->InitStamina(100.f);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetAttackPowerAttribute(), NewClass->BaseAttackPower);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetAttackSpeedAttribute(), NewClass->BaseAttackSpeed);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), NewClass->BaseCritChance);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetArmorAttribute(), NewClass->BaseArmor);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute(), NewClass->BaseMoveSpeed);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetBonusJumpsAttribute(), NewClass->BaseBonusJumps);

	// Equip the class weapon & a starter active item if the slot is empty
	if (InventoryComponent)
	{
		if (NewClass->StartingWeapon)
		{
			InventoryComponent->EquipWeaponDirect(NewClass->StartingWeapon, InventoryComponent->WeaponUpgradeLevel);
		}
		if (!InventoryComponent->ActiveItem)
		{
			if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
			{
				if (UDuckItemData* Potion = Reg->GetHealthPotionItem())
				{
					InventoryComponent->SetActiveItem(Potion);
				}
			}
		}
		InventoryComponent->ReapplyEquipmentEffects();
	}

	if (RelicComponent)
	{
		RelicComponent->BindToASC(AbilitySystemComponent);
		RelicComponent->ReapplyAllPassiveEffects();
	}

	OnRep_SelectedClass();
}

void ADuckPlayerState::OnRep_SelectedClass()
{
	if (!HasAuthority())
	{
		SelectedClass = nullptr;
		if (const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(this))
		{
			for (UDuckCharacterClassData* Candidate : Registry->GetAllClasses())
			{
				if (Candidate && Candidate->ClassId == SelectedClassId)
				{
					SelectedClass = Candidate;
					break;
				}
			}
		}
	}

	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Char->RefreshVisualsFromClass();
	}
}

void ADuckPlayerState::AddKill()
{
	if (HasAuthority())
	{
		Kills++;
	}
}

void ADuckPlayerState::ResetRunStats()
{
	if (HasAuthority())
	{
		Kills = 0;
		bIsDowned = false;
	}
}
