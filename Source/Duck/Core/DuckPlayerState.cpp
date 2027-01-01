#include "Core/DuckPlayerState.h"
#include "Core/DuckCommsComponent.h"
#include "Core/DuckSkins.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckBalance.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckGameState.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlaytestSettings.h"
#include "Core/DuckProgression.h"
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
	CommsComponent = CreateDefaultSubobject<UDuckCommsComponent>(TEXT("CommsComponent"));
}

void ADuckPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckPlayerState, SelectedClassId);
	DOREPLIFETIME(ADuckPlayerState, SelectedSkinId);
	DOREPLIFETIME(ADuckPlayerState, bReady);
	DOREPLIFETIME(ADuckPlayerState, bPartyHost);
	DOREPLIFETIME(ADuckPlayerState, bChoosingChampion);
	DOREPLIFETIME(ADuckPlayerState, Kills);
	DOREPLIFETIME(ADuckPlayerState, RunLevel);
	DOREPLIFETIME(ADuckPlayerState, RunXP);
	DOREPLIFETIME(ADuckPlayerState, XPToNextLevel);
	DOREPLIFETIME(ADuckPlayerState, RegenPercentPerSecond);
	DOREPLIFETIME(ADuckPlayerState, RegenPerSecond);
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
		RegenPercentPerSecond = Progression.RegenPercentPerSecond;
		RegenPerSecond = Progression.RegenPerSecond;
	}
}

void ADuckPlayerState::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority())
	{
		FTimerHandle RegenTimer;
		GetWorldTimerManager().SetTimer(RegenTimer, this, &ADuckPlayerState::RegenerateHealth, 1.f, true);
		FTimerHandle FeatTimer;
		GetWorldTimerManager().SetTimer(FeatTimer, this, &ADuckPlayerState::FlushFeats, 1.f, true);
	}

	if (RelicComponent && AbilitySystemComponent)
	{
		RelicComponent->BindToASC(AbilitySystemComponent);
	}
}

void ADuckPlayerState::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Quitting mid-run keeps the last second as well.
	if (HasAuthority()) FlushFeats();
	Super::EndPlay(EndPlayReason);
}

void ADuckPlayerState::SelectCharacterClass(UDuckCharacterClassData* NewClass)
{
	if (!HasAuthority() || !NewClass || !AbilitySystemComponent || !AttributeSet)
	{
		return;
	}

	if (SelectedClass != NewClass)
	{
		KillTimes.Reset();
		LoseFlawless();
	}
	SelectedClass = NewClass;
	SelectedClassId = NewClass->ClassId;
	SelectedSkinId = ChampionSkins.FindRef(SelectedClassId);

	// Clear existing class abilities and stale cooldown tags from the previous champion
	AbilitySystemComponent->ClearAllAbilities();
	{
		FGameplayTagContainer CooldownsToClear;
		CooldownsToClear.AddTag(DuckTags::Cooldown_Primary);
		CooldownsToClear.AddTag(DuckTags::Cooldown_Secondary);
		CooldownsToClear.AddTag(DuckTags::Cooldown_Utility);
		CooldownsToClear.AddTag(DuckTags::Cooldown_Special);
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

	// The class weapon is all a run starts with. Equipment has to be found.
	if (InventoryComponent)
	{
		if (NewClass->StartingWeapon)
		{
			InventoryComponent->EquipWeaponDirect(NewClass->StartingWeapon, InventoryComponent->WeaponUpgradeLevel);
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

const FDuckSkinDef* ADuckPlayerState::GetSkin() const
{
	return SelectedClass ? DuckSkins::Resolve(SelectedClass->ClassId, SelectedSkinId) : nullptr;
}

void ADuckPlayerState::SetSkin(FName NewSkinId)
{
	const FDuckSkinDef* Skin = DuckSkins::Find(NewSkinId);
	if (!HasAuthority() || !Skin) return;
	ChampionSkins.Add(Skin->ClassId, NewSkinId);
	if (Skin->ClassId != SelectedClassId || SelectedSkinId == NewSkinId) return;
	SelectedSkinId = NewSkinId;
	OnRep_SelectedClass();
}

void ADuckPlayerState::AddKill(bool bElite)
{
	if (!HasAuthority()) return;
	Kills++;
	++RunStats.Kills;
	if (bElite) ++RunStats.Elites;
	CountFeat(EDuckFeat::Kills);
	if (bElite) CountFeat(EDuckFeat::Elites);
	const double Now = GetWorld()->GetTimeSeconds();
	KillTimes.RemoveAll([Now](double Time) { return Now - Time > 4.0; });
	KillTimes.Add(Now);
	ReportFeat(EDuckFeat::MultiKill, KillTimes.Num());
}

static bool IsRunActive(const ADuckGameState* State)
{
	return State && (State->StagePhase == EDuckStagePhase::Exploring ||
		State->StagePhase == EDuckStagePhase::PortalCountdown ||
		State->StagePhase == EDuckStagePhase::BossFight ||
		State->StagePhase == EDuckStagePhase::StageCleared ||
		State->StagePhase == EDuckStagePhase::Haven);
}

float ADuckPlayerState::GetHealthRegenPerSecond() const
{
	return (AttributeSet->GetMaxHealth() * RegenPercentPerSecond * 0.01f + RegenPerSecond) * RelicComponent->GetRegenScale() * RelicComponent->GetHealingScale() *
		DuckScaling::DifficultyRules(GetWorld()).Regen;
}

bool ADuckPlayerState::CountsFeats() const
{
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ADuckGameMode>() : nullptr;
	return Mode && SelectedClass && !bChoosingChampion && !IsOnlyASpectator() && !Mode->IsAssistedRun() && !Mode->IsSandbox() &&
		!UDuckPlaytestSettings::GetActive() && IsRunActive(GetWorld()->GetGameState<ADuckGameState>());
}

void ADuckPlayerState::ReportFeat(EDuckFeat Feat, int32 Value, int32 Param)
{
	if (!CountsFeats()) return;
	FFeatCount& Count = RunFeats.FindOrAdd({ Feat, SelectedClassId, Param });
	if (Value <= Count.Value) return;
	Count.Value = Value;
	Count.bPending = true;
}

void ADuckPlayerState::CountFeat(EDuckFeat Feat, int32 Amount, int32 Param)
{
	const FFeatCount* Count = RunFeats.Find({ Feat, SelectedClassId, Param });
	ReportFeat(Feat, int32(FMath::Min<int64>(int64(Count ? Count->Value : 0) + Amount, MAX_int32)), Param);
}

void ADuckPlayerState::CountRelic(FName RelicId)
{
	RunRelics.Add(RelicId);
	ReportFeat(EDuckFeat::RelicKinds, RunRelics.Num());
}

void ADuckPlayerState::FlushFeats()
{
	auto* PC = Cast<ADuckPlayerController>(GetPlayerController());
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ADuckGameMode>() : nullptr;
	if (!PC || !Mode) return;
	for (auto& [Key, Count] : RunFeats)
	{
		if (!Count.bPending) continue;
		Count.bPending = false;
		FDuckFeatReport Report;
		Report.Run = Mode->GetRunId();
		Report.Session = GetPlayerId();
		Report.Feat = Key.Get<0>();
		Report.ClassId = Key.Get<1>();
		Report.Param = Key.Get<2>();
		Report.Value = Count.Value;
		PC->ClientReportFeat(Report);
	}
}

void ADuckPlayerState::CountHavenVisit()
{
	auto* PC = Cast<ADuckPlayerController>(GetPlayerController());
	if (!PC || !CountsFeats()) return;
	// No session or champion: whoever leaves and rejoins gets new ones, but it is still the same visit.
	FDuckFeatReport Report;
	Report.Run = GetWorld()->GetAuthGameMode<ADuckGameMode>()->GetRunId();
	Report.Feat = EDuckFeat::VisitHaven;
	Report.Param = GetWorld()->GetGameState<ADuckGameState>()->StageIndex;
	Report.Value = 1;
	PC->ClientReportFeat(Report);
}

void ADuckPlayerState::CreditBoss(int32 Chapter, bool bParty)
{
	if (!CountsFeats()) return;
	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	CountFeat(EDuckFeat::DefeatCommander, 1, Chapter);
	if (bParty) CountFeat(EDuckFeat::PartyCommander, 1, Chapter);
	if (State->Difficulty == EDuckDifficulty::Hard) CountFeat(EDuckFeat::HardCommander, 1, Chapter);
	if (State->StageIndex > DuckCampaign::Length) CountFeat(EDuckFeat::LoopCommander, 1, Chapter);
	if (bFlawlessFight && !bIsDowned && GetPawn()) CountFeat(EDuckFeat::FlawlessCommander, 1, Chapter);
	LoseFlawless();
	FlushFeats();
}

void ADuckPlayerState::AnnounceLoot(FName Id, bool bRelic)
{
	if (Id.IsNone() || AnnouncedLoot.Contains(Id) || !CountsFeats()) return;
	if (auto* PC = Cast<ADuckPlayerController>(GetPlayerController()))
	{
		AnnouncedLoot.Add(Id);
		PC->ClientDiscover(Id, bRelic);
	}
}

void ADuckPlayerState::RegenerateHealth()
{
	if (!HasAuthority() || bIsDowned || !IsRunActive(GetWorld()->GetGameState<ADuckGameState>())) return;
	const auto* Hero = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Hero || Hero->IsDead() || AttributeSet->GetHealth() <= 0.f) return;
	if (AttributeSet->GetHealth() >= AttributeSet->GetMaxHealth()) return;
	// Every heal is scaled as it lands.
	AbilitySystemComponent->ApplyHealToSelf(GetHealthRegenPerSecond() / RelicComponent->GetHealingScale());
}

void ADuckPlayerState::ApplyLevelStats()
{
	const float Gains = static_cast<float>(RunLevel - 1);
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
	while (Remaining >= XPToNextLevel)
	{
		Remaining -= XPToNextLevel;
		if (RunLevel < MAX_int32) ++RunLevel;
		XPToNextLevel = Progression.XPToLeave(RunLevel);
	}
	RunXP = static_cast<int32>(Remaining);
	if (RunLevel != OldLevel) ApplyLevelStats();
}

void ADuckPlayerState::ShareKillXP(bool bBoss, bool bElite)
{
	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	if (!HasAuthority() || !IsRunActive(State)) return;
	const int32 Award = Progression.KillXP(bBoss, bElite, State->GetShownThreat());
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
		FlushFeats();
		RunFeats.Reset();
		RunRelics.Reset();
		KillTimes.Reset();
		LoseFlawless();
		Kills = 0;
		RunStats = FDuckRunStats();
		RelicDamage.Reset();
		RunLevel = 1;
		RunXP = 0;
		XPToNextLevel = Progression.FirstLevelXP;
		HavenComponent->ResetForNewRun();
		ApplyLevelStats();
		bIsDowned = false;
	}
}
