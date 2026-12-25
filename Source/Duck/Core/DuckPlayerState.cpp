#include "Core/DuckPlayerState.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameState.h"
#include "Haven/DuckHavenComponent.h"
#include "TimerManager.h"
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
	HavenComponent = CreateDefaultSubobject<UDuckHavenComponent>(TEXT("HavenComponent"));
}

void ADuckPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckPlayerState, SelectedClassId);
	DOREPLIFETIME(ADuckPlayerState, bReady);
	DOREPLIFETIME(ADuckPlayerState, bPartyHost);
	DOREPLIFETIME(ADuckPlayerState, bChoosingChampion);
	DOREPLIFETIME(ADuckPlayerState, Kills);
	DOREPLIFETIME(ADuckPlayerState, RunLevel);
	DOREPLIFETIME(ADuckPlayerState, RunXP);
	DOREPLIFETIME(ADuckPlayerState, XPToNextLevel);
	DOREPLIFETIME(ADuckPlayerState, HealthRegenPerSecond);
	DOREPLIFETIME(ADuckPlayerState, bIsDowned);
}

UAbilitySystemComponent* ADuckPlayerState::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void ADuckPlayerState::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (HasAuthority() && GetWorld()->IsGameWorld())
	{
		Progression.Load();
		XPToNextLevel = Progression.FirstLevelXP;
		HealthRegenPerSecond = Progression.StartingRegenPerSecond;
	}
}

void ADuckPlayerState::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		FTimerHandle RegenTimer;
		GetWorldTimerManager().SetTimer(RegenTimer, this, &ADuckPlayerState::RegenerateHealth, 1.f, true);
	}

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

	// Clear existing class abilities and stale cooldown tags from the previous champion
	AbilitySystemComponent->ClearAllAbilities();
	{
		FGameplayTagContainer CooldownsToClear;
		CooldownsToClear.AddTag(DuckTags::Cooldown_Primary);
		CooldownsToClear.AddTag(DuckTags::Cooldown_Secondary);
		CooldownsToClear.AddTag(DuckTags::Cooldown_Utility);
		CooldownsToClear.AddTag(DuckTags::Cooldown_Special);
		CooldownsToClear.AddTag(DuckTags::Cooldown_Signature);
		AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(CooldownsToClear);
	}
	if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		PlayerChar->RefillDashCharges();
	}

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
	GrantWithTag(NewClass->SignatureAbility, DuckTags::Ability_Signature);

	// Replacing a class must update existing GAS aggregators. Raw Init calls
	// leave the old base cached when gear or relic modifiers are reapplied.
	ApplyLevelStats();
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth());
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMaxShieldAttribute(), NewClass->BaseMaxShield);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(),
		FMath::Min(NewClass->BaseMaxShield * 0.5f, AttributeSet->GetMaxHealth()));
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetAttackSpeedAttribute(), NewClass->BaseAttackSpeed);
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), NewClass->BaseCritChance);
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

static bool IsRunActive(const ADuckGameState* State)
{
	return State && (State->StagePhase == EDuckStagePhase::Exploring ||
		State->StagePhase == EDuckStagePhase::PortalCountdown ||
		State->StagePhase == EDuckStagePhase::BossFight ||
		State->StagePhase == EDuckStagePhase::StageCleared ||
		State->StagePhase == EDuckStagePhase::Haven);
}

void ADuckPlayerState::RegenerateHealth()
{
	if (!HasAuthority() || bIsDowned || !IsRunActive(GetWorld()->GetGameState<ADuckGameState>())) return;
	const auto* Hero = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Hero || Hero->IsDead() || AttributeSet->GetHealth() <= 0.f) return;
	const float Missing = AttributeSet->GetMaxHealth() - AttributeSet->GetHealth();
	if (Missing > 0.f) AbilitySystemComponent->ApplyHealToSelf(FMath::Min(Missing, HealthRegenPerSecond));
}

void ADuckPlayerState::ApplyLevelStats()
{
	const float Gains = static_cast<float>(RunLevel - 1);
	HealthRegenPerSecond = Progression.StartingRegenPerSecond + Gains * Progression.RegenPerLevel;
	if (!SelectedClass) return;
	// Replace only class bases. Existing gear and temporary modifiers remain active.
	const struct { FGameplayAttribute Attribute; float ClassBase; float PercentPerLevel; } Stats[] = {
		{UDuckAttributeSet::GetMaxHealthAttribute(), SelectedClass->BaseMaxHealth, Progression.MaxHealthPercent},
		{UDuckAttributeSet::GetAttackPowerAttribute(), SelectedClass->BaseAttackPower, Progression.AttackPowerPercent},
		{UDuckAttributeSet::GetMoveSpeedAttribute(), SelectedClass->BaseMoveSpeed, 0.f},
	};
	static_assert(UE_ARRAY_COUNT(Stats) == UDuckHavenComponent::NumStats);
	for (int32 I = 0; I < UE_ARRAY_COUNT(Stats); ++I)
	{
		const float Base = Stats[I].ClassBase * (1.f + Gains * Stats[I].PercentPerLevel / 100.f);
		HavenComponent->Gain[I] = Base * DuckBalance::RewardRules().StatPercent / 100.f;
		AbilitySystemComponent->SetNumericAttributeBase(Stats[I].Attribute, Base + HavenComponent->Bonus[I]);
	}
}

void ADuckPlayerState::AddRunXP(int32 Amount)
{
	if (!HasAuthority() || Amount <= 0 || !SelectedClass) return;
	int64 Remaining = int64(RunXP) + Amount;
	const int32 OldLevel = RunLevel;
	if (Progression.XPIncreasePerLevel == 0)
	{
		RunLevel = static_cast<int32>(FMath::Min<int64>(MAX_int32, RunLevel + Remaining / XPToNextLevel));
		Remaining %= XPToNextLevel;
	}
	while (Remaining >= XPToNextLevel)
	{
		Remaining -= XPToNextLevel;
		if (RunLevel < MAX_int32) ++RunLevel;
		XPToNextLevel = static_cast<int32>(FMath::Min<int64>(MAX_int32, int64(XPToNextLevel) + Progression.XPIncreasePerLevel));
	}
	RunXP = static_cast<int32>(Remaining);
	if (RunLevel != OldLevel) ApplyLevelStats();
}

void ADuckPlayerState::ShareKillXP(bool bBoss, bool bElite)
{
	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	if (!HasAuthority() || !IsRunActive(State)) return;
	const int32 Award = bBoss ? Progression.BossXP : (bElite ? Progression.EliteXP : Progression.EnemyXP);
	for (APlayerState* Member : State->PlayerArray)
	{
		auto* Player = Cast<ADuckPlayerState>(Member);
		if (Player && !Player->IsOnlyASpectator()) Player->AddRunXP(Award);
	}
}

void ADuckPlayerState::MatchPartyProgress()
{
	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	if (!HasAuthority() || !IsRunActive(State)) return;
	for (APlayerState* Member : State->PlayerArray)
	{
		const auto* Player = Cast<ADuckPlayerState>(Member);
		if (!Player || Player == this || Player->IsOnlyASpectator() || Player->IsChoosingChampion()) continue;
		RunLevel = Player->RunLevel;
		RunXP = Player->RunXP;
		XPToNextLevel = Player->XPToNextLevel;
		ApplyLevelStats();
		break;
	}
}

void ADuckPlayerState::ResetRunStats()
{
	if (HasAuthority())
	{
		Kills = 0;
		RunLevel = 1;
		RunXP = 0;
		XPToNextLevel = Progression.FirstLevelXP;
		HavenComponent->ResetForNewRun();
		ApplyLevelStats();
		bIsDowned = false;
	}
}
