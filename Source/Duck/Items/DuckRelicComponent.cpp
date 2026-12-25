#include "Items/DuckRelicComponent.h"
#include "GameplayEffectAggregator.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Items/DuckInventoryComponent.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckBalance.h"
#include "Character/DuckCharacterClassData.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "AbilitySystemGlobals.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckEmberOrb.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Character/DuckCharacterBase.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

// ============================================================
// FDuckSynergyProfile Helpers
// ============================================================

bool FDuckSynergyProfile::HasAnyTrigger() const
{
	return bHasWaveTrigger
		|| bHasDashTrigger
		|| bHasOrbitalTrigger
		|| bHasBackstabTrigger
		|| bHasAerialTrigger
		|| bHasCritTrigger
		|| WeaponShotScale > 0.f;
}

bool FDuckSynergyProfile::HasAnyModifier() const
{
	return PierceCount > 0
		|| BounceCount > 0
		|| SplitCount > 0
		|| HomingStrength > 0.f
		|| SizeMultiplier > 1.01f
		|| SpeedMultiplier > 1.01f
		|| BlastRadius > 0.f
		|| SlowFraction > 0.f;
}

namespace
{
	const FLinearColor PrismColor(0.76f, 0.36f, 1.0f, 1.f);

	bool IsLiveFoe(const AActor* Actor)
	{
		const auto* Enemy = Cast<ADuckEnemyCharacter>(Actor);
		const auto* Pylon = Cast<ADuckBossPylon>(Actor);
		return (Enemy && !Enemy->IsDead()) || (Pylon && Pylon->IsPylonActive());
	}

	FLinearColor VolleyColor(const FGameplayTag& Element)
	{
		if (Element == DuckTags::Damage_Fire) return FLinearColor(1.0f, 0.44f, 0.12f, 1.f);
		if (Element == DuckTags::Damage_Arcane) return PrismColor;
		return FLinearColor(0.28f, 0.90f, 1.0f, 1.f);
	}
}

TArray<FString> FDuckSynergyProfile::GetActiveTriggerLabels() const
{
	TArray<FString> Labels;
	if (bHasWaveTrigger) Labels.Add(FString::Printf(TEXT("Wave x%d (/%d)"), WaveCount, WaveHitsRequired));
	if (bHasDashTrigger) Labels.Add(FString::Printf(TEXT("Dash x%d"), DashCount));
	if (bHasOrbitalTrigger) Labels.Add(FString::Printf(TEXT("Orbitals x%d"), OrbitalCount));
	if (bHasBackstabTrigger) Labels.Add(TEXT("Backstab Fan"));
	if (bHasAerialTrigger) Labels.Add(TEXT("Dive Waves"));
	if (bHasCritTrigger) Labels.Add(TEXT("Crit Volley"));
	if (WeaponShotScale > 0.f) Labels.Add(TEXT("Weapon Shot"));
	return Labels;
}

TArray<FString> FDuckSynergyProfile::GetActiveModifierLabels() const
{
	TArray<FString> Labels;
	if (PierceCount > 0) Labels.Add(FString::Printf(TEXT("Pierce +%d"), PierceCount));
	if (BounceCount > 0) Labels.Add(FString::Printf(TEXT("Bounce +%d"), BounceCount));
	if (SplitCount > 0) Labels.Add(FString::Printf(TEXT("Split x%d (%.0f%%)"), SplitCount, SplitDamage * 100.f));
	if (HomingStrength > 0.f) Labels.Add(FString::Printf(TEXT("Homing %.0f"), HomingStrength));
	if (BlastRadius > 0.f) Labels.Add(FString::Printf(TEXT("Blast %.1fm"), BlastRadius / 100.f));
	if (SlowFraction > 0.f) Labels.Add(FString::Printf(TEXT("Slow %.0f%%"), SlowFraction * 100.f));
	if (SizeMultiplier > 1.01f) Labels.Add(FString::Printf(TEXT("Size +%d%%"), FMath::RoundToInt((SizeMultiplier - 1.f) * 100.f)));
	if (SpeedMultiplier > 1.01f) Labels.Add(FString::Printf(TEXT("Speed +%d%%"), FMath::RoundToInt((SpeedMultiplier - 1.f) * 100.f)));
	if (RelicDamageScale > 1.f) Labels.Add(FString::Printf(TEXT("Relic damage +%.0f%%"), (RelicDamageScale - 1.f) * 100.f));
	if (DurationScale > 1.f) Labels.Add(FString::Printf(TEXT("Duration +%.0f%%"), (DurationScale - 1.f) * 100.f));
	if (AreaScale > 1.f) Labels.Add(FString::Printf(TEXT("Area +%.0f%%"), (AreaScale - 1.f) * 100.f));
	return Labels;
}

// ============================================================
// UDuckRelicComponent
// ============================================================

UDuckRelicComponent::UDuckRelicComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UDuckRelicComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDuckRelicComponent, Relics);
}

void UDuckRelicComponent::OnRep_Relics()
{
	OnRelicsChanged.Broadcast();
}

void UDuckRelicComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!GetOwner() || !GetOwner()->HasAuthority() || !BoundASC.IsValid())
	{
		return;
	}

	const FDuckSynergyProfile Profile = GetSynergyProfile();
	if (Profile.OrbitalCount <= 0)
	{
		if (ActiveOrbitals != 0)
		{
			ActiveOrbitals = 0;
			SyncOrbitalStateToHero(false);
		}
		SetComponentTickEnabled(false);
		return;
	}

	ADuckPlayerCharacter* Hero = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
	if (!Hero || Hero->IsDead())
	{
		return;
	}

	if (ActiveOrbitals < Profile.OrbitalCount)
	{
		float CDR = 0.f;
		if (const UDuckAttributeSet* AS = BoundASC->GetSet<UDuckAttributeSet>())
		{
			CDR = FMath::Clamp(AS->GetCooldownReduction(), 0.f, 0.75f);
		}
		const float RechargeInterval = FMath::Max(0.45f, 2.4f * (1.f - CDR));
		OrbitalRechargeTimer += DeltaTime;
		if (OrbitalRechargeTimer >= RechargeInterval)
		{
			OrbitalRechargeTimer -= RechargeInterval;
			ActiveOrbitals = FMath::Min(Profile.OrbitalCount, ActiveOrbitals + 1);
			SyncOrbitalStateToHero(false);
		}
	}
	else if (ActiveOrbitals > Profile.OrbitalCount)
	{
		ActiveOrbitals = Profile.OrbitalCount;
		SyncOrbitalStateToHero(false);
	}
}

void UDuckRelicComponent::SyncOrbitalStateToHero(bool bGrantNewOrbitals)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	const FDuckSynergyProfile Profile = GetSynergyProfile();
	const int32 MaxOrbitals = Profile.OrbitalCount;
	if (MaxOrbitals <= 0)
	{
		ActiveOrbitals = 0;
		OrbitalRechargeTimer = 0.f;
		SetComponentTickEnabled(false);
	}
	else
	{
		if (bGrantNewOrbitals && ActiveOrbitals < MaxOrbitals)
		{
			ActiveOrbitals = MaxOrbitals;
		}
		else
		{
			ActiveOrbitals = FMath::Clamp(ActiveOrbitals, 0, MaxOrbitals);
		}
		SetComponentTickEnabled(true);
	}

	if (BoundASC.IsValid())
	{
		if (ADuckPlayerCharacter* Hero = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor()))
		{
			Hero->SetReplicatedOrbitalState(ActiveOrbitals, PrismColor);
		}
	}
}

void UDuckRelicComponent::PruneSynergyProjectiles()
{
	ActiveSynergyProjectiles.RemoveAll([](const TWeakObjectPtr<ADuckProjectile>& Ptr)
	{
		return !Ptr.IsValid() || Ptr->IsActorBeingDestroyed();
	});
}

bool UDuckRelicComponent::CanSpawnSynergyProjectile()
{
	PruneSynergyProjectiles();
	return ActiveSynergyProjectiles.Num() < MaxActiveSynergyProjectiles;
}

void UDuckRelicComponent::RegisterSynergyProjectile(ADuckProjectile* Proj)
{
	if (IsValid(Proj))
	{
		ActiveSynergyProjectiles.Add(Proj);
	}
}

void UDuckRelicComponent::BindToASC(UDuckAbilitySystemComponent* InASC)
{
	if (!InASC || BoundASC.Get() == InASC)
	{
		return;
	}

	BoundASC = InASC;

	if (GetOwner() && GetOwner()->HasAuthority())
	{
		const TArray<FGameplayTag> EventTags = {
			DuckTags::Event_Combat_OnHit,
			DuckTags::Event_Combat_OnCrit,
			DuckTags::Event_Combat_OnKill,
			DuckTags::Event_Combat_OnDodge,
			DuckTags::Event_Combat_OnDamaged,
			DuckTags::Event_Combat_OnAbilityUsed,
			DuckTags::Event_Combat_OnLand,
			DuckTags::Event_Combat_OnChestOpened,
			DuckTags::Event_Combat_OnBarrierBreak
		};

		for (const FGameplayTag& Tag : EventTags)
		{
			InASC->GenericGameplayEventCallbacks.FindOrAdd(Tag).AddLambda(
				[WeakThis = TWeakObjectPtr<UDuckRelicComponent>(this), Tag](const FGameplayEventData* Payload)
				{
					if (WeakThis.IsValid())
					{
						WeakThis->HandleCombatEvent(Tag, Payload);
					}
				});
		}

		ReapplyAllPassiveEffects();
		SyncOrbitalStateToHero(true);
	}
}

void UDuckRelicComponent::AddRelic(UDuckRelicData* Relic, int32 Count)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Relic || Count <= 0)
	{
		return;
	}

	const int32 PrevOrbitalCap = GetSynergyProfile().OrbitalCount;
	int32 NewStacks = Count;
	bool bFound = false;
	for (FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (Entry.Relic == Relic)
		{
			Entry.StackCount += Count;
			NewStacks = Entry.StackCount;
			Relics.MarkItemDirty(Entry);
			bFound = true;
			break;
		}
	}

	if (!bFound)
	{
		FDuckRelicEntry NewEntry;
		NewEntry.Relic = Relic;
		NewEntry.StackCount = Count;
		Relics.Entries.Add(NewEntry);
		Relics.MarkItemDirty(Relics.Entries.Last());
	}
	if (auto* PS = Relic->IsSacrifice() ? nullptr : Cast<ADuckPlayerState>(GetOwner()))
	{
		PS->AnnounceLoot(Relic->RelicId, true);
		int32 Kinds = 0;
		for (const FDuckRelicEntry& Entry : Relics.Entries) if (Entry.Relic && !Entry.Relic->IsSacrifice()) ++Kinds;
		PS->ReportFeat(EDuckFeat::RunRelicKinds, Kinds);
	}

	ReapplyAllPassiveEffects();
	const int32 NewOrbitalCap = GetSynergyProfile().OrbitalCount;
	if (NewOrbitalCap > PrevOrbitalCap)
	{
		ActiveOrbitals = FMath::Min(NewOrbitalCap, ActiveOrbitals + (NewOrbitalCap - PrevOrbitalCap));
	}
	SyncOrbitalStateToHero(false);
	OnRelicAdded.Broadcast(Relic, NewStacks);
	OnRelicsChanged.Broadcast();
}

int32 UDuckRelicComponent::GetRelicStacks(const UDuckRelicData* Relic) const
{
	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (Entry.Relic == Relic)
		{
			return Entry.StackCount;
		}
	}
	return 0;
}

int32 UDuckRelicComponent::GetRelicStacksById(FName RelicId) const
{
	if (RelicId.IsNone()) return 0;
	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (Entry.Relic && Entry.Relic->RelicId == RelicId)
		{
			return Entry.StackCount;
		}
	}
	return 0;
}

int32 UDuckRelicComponent::GetTotalRelicCount() const
{
	int32 Total = 0;
	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		Total += Entry.StackCount;
	}
	return Total;
}

void UDuckRelicComponent::ReapplyAllPassiveEffects()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !BoundASC.IsValid())
	{
		return;
	}

	UDuckAbilitySystemComponent* ASC = BoundASC.Get();

	// Only the final max HP should cap Barrier when replacing passive effects.
	FScopedAggregatorOnDirtyBatch Batch;
	for (auto& Pair : ActivePassiveHandles)
	{
		if (Pair.Value.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(Pair.Value);
		}
	}
	ActivePassiveHandles.Empty();

	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (!Entry.Relic || Entry.StackCount <= 0) continue;
		const float Scale = Entry.Relic->ComputeStackScale(Entry.StackCount);
		FDuckStatBonus Bonus = Entry.Relic->PassiveStatBonus;
		if (Entry.Relic->Synergy.BaseMoveSpeed > 0.f)
		{
			const auto* PS = Cast<ADuckPlayerState>(GetOwner());
			const auto* Class = PS ? PS->GetSelectedClass() : nullptr;
			if (Class) Bonus.MoveSpeed += Class->BaseMoveSpeed * Entry.Relic->Synergy.BaseMoveSpeed;
		}
		Bonus.CritMultiplier += GetDefault<UDuckAttributeSet>()->GetCritMultiplier() * Entry.Relic->Synergy.BaseCritDamage;
		for (const FDuckRelicProcDefinition& Proc : Entry.Relic->Procs)
		{
			if (Proc.ProcType == EDuckRelicProcType::KillTally && AbacusTallies > 0 && Scale > 0.f)
			{
				Bonus.AttackPower += AbacusTallies * (Proc.BaseMagnitude + Proc.MagnitudePerExtraStack * (Entry.StackCount - 1)) / Scale;
			}
		}
		FActiveGameplayEffectHandle Handle = ASC->ApplyStatBonusesEffect(Bonus, Scale, -1.f);
		if (Handle.IsValid())
		{
			ActivePassiveHandles.Add(Entry.Relic, Handle);
		}
	}
}

void UDuckRelicComponent::ClearRelics()
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}
	if (BoundASC.IsValid())
	{
		UDuckAbilitySystemComponent* ASC = BoundASC.Get();
		for (auto& Pair : ActivePassiveHandles)
		{
			if (Pair.Value.IsValid())
			{
				ASC->RemoveActiveGameplayEffect(Pair.Value);
			}
		}
	}
	ActivePassiveHandles.Empty();
	AbacusKills = 0;
	AbacusTallies = 0;
	Relics.Entries.Empty();
	Relics.MarkArrayDirty();
	ResetProcState();
	OnRelicsChanged.Broadcast();
}

void UDuckRelicComponent::RemoveOneRelic(UDuckRelicData* Relic)
{
	if (!Relic || !GetOwner() || !GetOwner()->HasAuthority()) return;
	const int32 Index = Relics.Entries.IndexOfByPredicate([Relic](const FDuckRelicEntry& E){ return E.Relic == Relic; });
	if (Index == INDEX_NONE) return;
	auto& Entry = Relics.Entries[Index];
	if (--Entry.StackCount == 0)
	{
		Relics.Entries.RemoveAt(Index);
		Relics.MarkArrayDirty();
	}
	else Relics.MarkItemDirty(Entry);
	ResetProcState();
	ReapplyAllPassiveEffects();
	OnRelicsChanged.Broadcast();
}

void UDuckRelicComponent::ResetProcState()
{
	ProcCooldownMap.Empty();
	DodgeUntil = 0.;
	WaveAttackCounter = 0;
	WeaponShotCounter = 0;
	bSuppressNextAbilityUsedOrbital = false;
	OrbitalRechargeTimer = 0.f;
	PruneSynergyProjectiles();
	SyncOrbitalStateToHero(true);
}

float UDuckRelicComponent::SumBonus(float FDuckSynergyContrib::* First, float FDuckSynergyContrib::* PerExtraStack) const
{
	float Scale = 1.f;
	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (!Entry.Relic || Entry.StackCount <= 0) continue;
		Scale += Entry.Relic->Synergy.*First + Entry.Relic->Synergy.*PerExtraStack * (Entry.StackCount - 1);
	}
	return Scale;
}

float UDuckRelicComponent::GetDurationScale() const
{
	return SumBonus(&FDuckSynergyContrib::EffectDuration, &FDuckSynergyContrib::EffectDurationPerExtraStack);
}

float UDuckRelicComponent::GetAreaScale() const
{
	return SumBonus(&FDuckSynergyContrib::Area, &FDuckSynergyContrib::AreaPerExtraStack);
}

float UDuckRelicComponent::GetRegenScale() const
{
	return SumBonus(&FDuckSynergyContrib::Regen, &FDuckSynergyContrib::RegenPerExtraStack);
}

float UDuckRelicComponent::GetHealingScale() const
{
	return SumBonus(&FDuckSynergyContrib::Healing, &FDuckSynergyContrib::HealingPerExtraStack);
}

static const UDuckRelicComponent* FindRelics(const AActor* Instigator)
{
	const auto* Pawn = Cast<APawn>(Instigator);
	const auto* PS = Pawn ? Pawn->GetPlayerState<ADuckPlayerState>() : nullptr;
	return PS ? PS->GetRelicComponent() : nullptr;
}

float UDuckRelicComponent::GetDurationScale(const AActor* Instigator)
{
	const auto* Component = FindRelics(Instigator);
	return Component ? Component->GetDurationScale() : 1.f;
}

float UDuckRelicComponent::GetAreaScale(const AActor* Instigator)
{
	const auto* Component = FindRelics(Instigator);
	return Component ? Component->GetAreaScale() : 1.f;
}

float UDuckRelicComponent::GetVolleyShotDamage(float Damage, int32 Count, float RelicDamageScale)
{
	// RoR2-inspired multi-projectile damage distribution: powerful without runaway exponential scaling
	return Damage * RelicDamageScale / FMath::Pow(static_cast<float>(FMath::Max(1, Count)), 0.35f);
}

int32 UDuckRelicComponent::GetSplitsPerShot(int32 SplitCount, int32 VolleySize)
{
	return VolleySize > 1 ? FMath::Min(SplitCount, VolleySize >= 4 ? 1 : 2) : SplitCount;
}

int32 UDuckRelicComponent::GetTriggerVolleyCount(const FDuckSynergyContrib& Syn, EDuckRelicProcType Type, int32 Stacks)
{
	if (Type == EDuckRelicProcType::HomingMissiles)
	{
		const auto& Rules = DuckBalance::RelicRules();
		return static_cast<int32>(FMath::Min<int64>(Rules.QuiverMaxBolts, Rules.QuiverBolts + int64(Stacks - 1) * Rules.QuiverBoltsPerExtraStack));
	}
	return FMath::Clamp(FMath::FloorToInt(static_cast<float>(FMath::Max(1, Syn.TriggerVolleyCount)) + FMath::Max(0, Stacks - 1) * Syn.TriggerVolleyPerExtraStack),
		1, Type == EDuckRelicProcType::RearStrike ? 6 : 5);
}

FDuckSynergyProfile UDuckRelicComponent::GetSynergyProfile(const UDuckRelicData* Preview) const
{
	FDuckSynergyProfile Result;

	float WaveCountSum = 0.f;
	float DashCountSum = 0.f;
	float OrbitalCountSum = 0.f;
	float CritOrbitalSum = 0.f;
	float PierceSum = 0.f;
	float BounceSum = 0.f;
	float SplitSum = 0.f;
	float HomingSum = 0.f;
	float SizeSum = 0.f;
	float SpeedSum = 0.f;
	float BlastSum = 0.f;
	float SlowSum = 0.f;

	FDuckRelicEntry PreviewEntry;
	if (Preview && GetRelicStacks(Preview) <= 0)
	{
		PreviewEntry.Relic = const_cast<UDuckRelicData*>(Preview);
		PreviewEntry.StackCount = 1;
	}
	for (int32 Index = 0; Index <= Relics.Entries.Num(); ++Index)
	{
		const FDuckRelicEntry& Entry = Relics.Entries.IsValidIndex(Index) ? Relics.Entries[Index] : PreviewEntry;
		if (!Entry.Relic || Entry.StackCount <= 0) continue;
		const FDuckSynergyContrib& Syn = Entry.Relic->Synergy;
		const float Extra = static_cast<float>(Entry.StackCount - 1);
		const float ProcCoefficient = Syn.GetProcCoefficient();
		if (Syn.WaveCount > 0) Result.WaveProc = FMath::Max(Result.WaveProc, ProcCoefficient);
		if (Syn.DashCount > 0) Result.DashProc = FMath::Max(Result.DashProc, ProcCoefficient);
		if (Syn.OrbitalCount > 0) Result.OrbitalProc = FMath::Max(Result.OrbitalProc, ProcCoefficient);
		if (Syn.Splits > 0.f) Result.SplitProc = FMath::Max(Result.SplitProc, ProcCoefficient);

		if (Syn.WaveHitsRequired > 0)
		{
			Result.WaveHitsRequired = (Result.WaveHitsRequired == 0)
				? Syn.WaveHitsRequired
				: FMath::Min(Result.WaveHitsRequired, Syn.WaveHitsRequired);
		}
		if (Syn.WaveCount > 0)
		{
			WaveCountSum += static_cast<float>(Syn.WaveCount) + Extra * Syn.WaveCountPerExtraStack;
		}
		if (Syn.WaveDamage > 0.f)
		{
			Result.WaveDamageScale += Syn.WaveDamage + Extra * Syn.DamagePerExtraStack;
		}

		if (Syn.DashCount > 0)
		{
			DashCountSum += static_cast<float>(Syn.DashCount) + Extra * Syn.DashCountPerExtraStack;
		}
		if (Syn.DashDamage > 0.f)
		{
			Result.DashDamageScale += Syn.DashDamage + Extra * Syn.DamagePerExtraStack;
		}

		if (Syn.OrbitalCount > 0)
		{
			const float Prisms = static_cast<float>(Syn.OrbitalCount) + Extra * Syn.OrbitalCountPerExtraStack;
			OrbitalCountSum += Prisms;
			if (Syn.OrbitalLaunchOnCrit > 0) CritOrbitalSum += Prisms;
		}
		if (Syn.OrbitalDamage > 0.f)
		{
			const float Damage = Syn.OrbitalDamage + Extra * Syn.DamagePerExtraStack;
			Result.OrbitalDamageScale += Damage;
			if (Syn.OrbitalLaunchOnCrit > 0) Result.CritOrbitalDamageScale += Damage;
		}

		if (Syn.Pierce > 0.f) PierceSum += Syn.Pierce + Extra * Syn.PiercePerExtraStack;
		if (Syn.Bounces > 0.f) BounceSum += Syn.Bounces + Extra * Syn.BouncesPerExtraStack;
		if (Syn.Splits > 0.f)
		{
			SplitSum += Syn.Splits + Extra * Syn.SplitsPerExtraStack;
			Result.SplitDamage += Syn.SplitDamage + Extra * Syn.SplitDamagePerExtraStack;
		}
		if (Syn.Homing > 0.f) HomingSum += Syn.Homing + Extra * Syn.HomingPerExtraStack;
		if (Syn.SizeBonus > 0.f) SizeSum += Syn.SizeBonus + Extra * Syn.SizeBonusPerExtraStack;
		if (Syn.SpeedBonus > 0.f) SpeedSum += Syn.SpeedBonus + Extra * Syn.SpeedBonusPerExtraStack;
		if (Syn.BlastRadius > 0.f) BlastSum += Syn.BlastRadius + Extra * Syn.BlastRadiusPerExtraStack;
		if (Syn.Slow > 0.f)
		{
			SlowSum += Syn.Slow + Extra * Syn.SlowPerExtraStack;
			Result.SlowDuration = FMath::Max(Result.SlowDuration, Syn.SlowDuration);
		}
		if (Syn.RelicDamage > 0.f) Result.RelicDamageScale += Syn.RelicDamage + Extra * Syn.RelicDamagePerExtraStack;
		if (Syn.WeaponShot > 0.f) Result.WeaponShotScale += Syn.WeaponShot + Extra * Syn.WeaponShotPerExtraStack;

		for (const FDuckRelicProcDefinition& Proc : Entry.Relic->Procs)
		{
			switch (Proc.ProcType)
			{
			case EDuckRelicProcType::RearStrike:
				Result.bHasBackstabTrigger = true;
				break;
			case EDuckRelicProcType::AirRebound:
				Result.bHasAerialTrigger = true;
				break;
			case EDuckRelicProcType::HomingMissiles:
				Result.bHasCritTrigger = true;
				break;
			default:
				break;
			}
		}
	}

	Result.DurationScale = GetDurationScale();
	Result.AreaScale = GetAreaScale();
	Result.SlowDuration *= Result.DurationScale;

	Result.WaveCount = FMath::Clamp(FMath::FloorToInt(WaveCountSum), 0, 5);
	Result.DashCount = FMath::Clamp(FMath::FloorToInt(DashCountSum), 0, 3);
	Result.OrbitalCount = FMath::Clamp(FMath::FloorToInt(OrbitalCountSum), 0, 5);
	Result.CritOrbitalCount = FMath::Clamp(FMath::FloorToInt(CritOrbitalSum), 0, Result.OrbitalCount);

	Result.PierceCount = FMath::Clamp(FMath::FloorToInt(PierceSum), 0, 5);
	Result.BounceCount = FMath::Clamp(FMath::FloorToInt(BounceSum), 0, 5);
	Result.SplitCount = FMath::Clamp(FMath::FloorToInt(SplitSum), 0, 4);
	Result.HomingStrength = FMath::Clamp(HomingSum, 0.f, 12.f);
	Result.SizeMultiplier = 1.f + FMath::Clamp(SizeSum, 0.f, 1.2f);
	Result.SpeedMultiplier = 1.f + FMath::Clamp(SpeedSum, 0.f, 2.f);

	Result.BlastRadius = FMath::Clamp(BlastSum, 0.f, 450.f);
	Result.SlowFraction = FMath::Clamp(SlowSum, 0.f, 0.8f);

	Result.bHasWaveTrigger = (Result.WaveHitsRequired > 0 && Result.WaveCount > 0 && Result.WaveDamageScale > 0.f);
	Result.bHasDashTrigger = (Result.DashCount > 0 && Result.DashDamageScale > 0.f);
	Result.bHasOrbitalTrigger = (Result.OrbitalCount > 0 && Result.OrbitalDamageScale > 0.f);

	return Result;
}

AActor* UDuckRelicComponent::FindBestHomingTarget(const FVector& Origin, const FVector& AimDir, AActor* PreferredTarget, float MaxRange) const
{
	auto IsValidTarget = [](AActor* Cand)
	{
		if (!IsValid(Cand)) return false;
		if (const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Cand))
		{
			return Pylon->IsPylonActive();
		}
		if (const ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Cand))
		{
			return !Enemy->IsDead() && !Enemy->IsBurrowed()
				&& (!Enemy->GetDuckASC() || !Enemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
		}
		return false;
	};

	if (IsValidTarget(PreferredTarget))
	{
		return PreferredTarget;
	}
	if (!GetWorld()) return nullptr;

	const FVector SafeDir = AimDir.IsNearlyZero() ? FVector::ForwardVector : AimDir.GetSafeNormal();
	MaxRange *= GetAreaScale();
	AActor* Best = nullptr;
	float BestScore = FLT_MAX;

	auto Evaluate = [&](AActor* Cand, bool bPylonBonus)
	{
		if (!IsValidTarget(Cand)) return;
		const FVector Delta = Cand->GetActorLocation() - Origin;
		const float Dist = Delta.Size();
		if (Dist > MaxRange || Dist < 10.f) return;
		const float Dot = FVector::DotProduct(Delta / Dist, SafeDir);
		const float AnglePenalty = FMath::Clamp(1.35f - Dot * 0.55f, 0.65f, 2.0f);
		const float Score = Dist * AnglePenalty * (bPylonBonus ? 0.85f : 1.0f);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Cand;
		}
	};

	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It) Evaluate(*It, true);
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It) Evaluate(*It, false);
	return Best;
}

TArray<FName> UDuckRelicComponent::GetShotSources(int32 FDuckSynergyContrib::* Count, float FDuckSynergyContrib::* PerExtraStack, bool bCritOnly) const
{
	TArray<FName> Out;
	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (!Entry.Relic || Entry.StackCount <= 0 || Entry.Relic->Synergy.*Count <= 0) continue;
		const FDuckSynergyContrib& Syn = Entry.Relic->Synergy;
		if (bCritOnly && Syn.OrbitalLaunchOnCrit <= 0) continue;
		const int32 Shots = FMath::Min(16, FMath::FloorToInt(Syn.*Count + (Entry.StackCount - 1) * (Syn.*PerExtraStack)));
		for (int32 I = 0; I < Shots; ++I) Out.Add(Entry.Relic->RelicId);
	}
	return Out;
}

/** Hands a volley's shots out to the relics that add to it, one after another. */
static TFunction<void(ADuckProjectile&)> CreditShots(TArray<FName> Sources)
{
	return [Sources = MoveTemp(Sources), Shot = 0](ADuckProjectile& Projectile) mutable
	{
		if (Sources.Num() > 0) Projectile.SourceRelic = Sources[Shot++ % Sources.Num()];
	};
}

void UDuckRelicComponent::LaunchSynergyVolley(
	const FVector& Origin,
	const FVector& Direction,
	int32 Count,
	float FanHalfAngleDeg,
	float DamageScale,
	const FDuckProcInfo& Proc,
	EDuckProjectileStyle Style,
	uint8 Generation,
	EDuckAttackOrigin AttackOrigin,
	AActor* IgnoreOrPrimaryTarget,
	FGameplayTag ElementTag,
	float MaxRange,
	const TFunction<void(ADuckProjectile&)>& Customize)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !BoundASC.IsValid() || !GetWorld() || Count <= 0 || DamageScale <= 0.f)
	{
		return;
	}

	ADuckPlayerCharacter* Hero = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
	if (!Hero || Hero->IsDead())
	{
		return;
	}

	PruneSynergyProjectiles();
	const int32 RemainingBudget = MaxActiveSynergyProjectiles - ActiveSynergyProjectiles.Num();
	if (RemainingBudget <= 0)
	{
		return;
	}
	const int32 SpawnCount = FMath::Min(Count, RemainingBudget);

	const FDuckSynergyProfile Profile = GetSynergyProfile();
	const float PerProjDamageScale = GetVolleyShotDamage(DamageScale, Count, Profile.RelicDamageScale);

	float BaseSpeed = 2250.f;
	if (Style == EDuckProjectileStyle::CrescentWave) BaseSpeed = 1600.f;
	else if (Style == EDuckProjectileStyle::PrismOrb) BaseSpeed = 1850.f;
	else if (Style == EDuckProjectileStyle::CrystalShard) BaseSpeed = 2400.f;
	else if (Style == EDuckProjectileStyle::FallingStar) BaseSpeed = 2300.f;
	else if (Style == EDuckProjectileStyle::VoidOrb) BaseSpeed = 1000.f;
	else if (Style == EDuckProjectileStyle::ThornSpike) BaseSpeed = 1500.f;
	const float FinalSpeed = BaseSpeed * Profile.SpeedMultiplier;

	// Crescents always fly at the crosshair, whatever triggered them.
	const FVector SafeDir = Style == EDuckProjectileStyle::CrescentWave ? Hero->GetAimDirectionFromPoint(Origin)
		: Direction.IsNearlyZero() ? Hero->GetActorForwardVector() : Direction.GetSafeNormal();
	const FRotator BaseRot = SafeDir.Rotation();
	const bool bRadial = (FanHalfAngleDeg >= 179.f);

	const bool bIgnoreTargetActor = (AttackOrigin == EDuckAttackOrigin::Kill) || (Generation >= 2);
	AActor* HomingTarget = nullptr;
	float HomingRate = Profile.HomingStrength;
	if (AttackOrigin == EDuckAttackOrigin::Orbital || Style == EDuckProjectileStyle::PrismOrb)
	{
		HomingRate = FMath::Max(HomingRate, 9.0f);
		HomingTarget = FindBestHomingTarget(Origin, SafeDir, bIgnoreTargetActor ? nullptr : IgnoreOrPrimaryTarget);
	}
	else if (HomingRate > 0.f)
	{
		HomingTarget = FindBestHomingTarget(Origin, SafeDir, bIgnoreTargetActor ? nullptr : IgnoreOrPrimaryTarget);
	}

	const int32 ProjSplits = (Generation < 2) ? Profile.SplitCount : 0;

	for (int32 i = 0; i < SpawnCount; ++i)
	{
		float YawOffset = 0.f;
		if (SpawnCount > 1)
		{
			if (bRadial)
			{
				YawOffset = static_cast<float>(i) * (360.f / static_cast<float>(SpawnCount));
			}
			else
			{
				// Keep the first projectile on the reticle even with an even number of shots.
				const int32 Lane = (i + 1) / 2;
				YawOffset = (i % 2 ? 1.f : -1.f) * Lane * FanHalfAngleDeg / (SpawnCount / 2);
			}
		}

		FRotator ShotRot = BaseRot + FRotator(0.f, YawOffset, 0.f);
		if (bRadial)
		{
			ShotRot.Pitch = 0.f;
		}

		FVector SpawnLoc = Origin;
		if (AttackOrigin == EDuckAttackOrigin::Orbital)
		{
			SpawnLoc = Hero->GetOrbitalLaunchLocation(i, SpawnCount);
		}
		else if (AttackOrigin == EDuckAttackOrigin::Ranged && !bRadial)
		{
			// Separate bonus bolts from the underlying shot, converging downrange.
			SpawnLoc += FVector::UpVector * 48.f;
			ShotRot = (Origin + ShotRot.Vector() * 900.f - SpawnLoc).Rotation();
		}
		else if (bRadial)
		{
			SpawnLoc += ShotRot.Vector() * 56.f;
		}

		const FTransform SpawnTransform(ShotRot, SpawnLoc);
		if (ADuckProjectile* Proj = GetWorld()->SpawnActorDeferred<ADuckProjectile>(
			ADuckProjectile::StaticClass(), SpawnTransform, Hero, Hero,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			if (bIgnoreTargetActor && IgnoreOrPrimaryTarget)
			{
				Proj->AddIgnoredAlreadyHitActor(IgnoreOrPrimaryTarget);
			}

			Proj->ConfigureProjectile(
				Hero,
				0.f,
				PerProjDamageScale,
				FinalSpeed,
				VolleyColor(ElementTag),
				true,
				ElementTag,
				Proc.Coefficient,
				Profile.PierceCount,
				Profile.BlastRadius * Profile.AreaScale,
				HomingTarget);

			Proj->ApplySynergyConfig(
				Style,
				Profile.SizeMultiplier,
				Generation,
				Profile.BounceCount,
				ProjSplits,
				HomingRate,
				0.f);
			Proj->SplitDamageRatio = Profile.SplitDamage; // The shot already carries RelicDamageScale
			Proj->SplitProcCoefficient = Profile.SplitProc;
			Proj->ProcChain = Proc.Chain;
			Proj->SourceRelic = Proc.GetSource();
			if (Customize) Customize(*Proj);

			if (MaxRange > 0.f) Proj->InitialLifeSpan = MaxRange / FinalSpeed;
			Proj->InitialLifeSpan *= Profile.AreaScale;
			Proj->FinishSpawning(SpawnTransform);
			ActiveSynergyProjectiles.Add(Proj);
		}
	}

	// Distinct stylized audio cues (gracefully no-ops if sound wave is not imported yet)
	if (Style == EDuckProjectileStyle::CrescentWave)
	{
		Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_EnergyWaveSlash.SFX_EnergyWaveSlash")), Origin, 0.72f, FMath::FRandRange(0.95f, 1.07f));
	}
	else if (Style == EDuckProjectileStyle::PrismOrb
		|| AttackOrigin == EDuckAttackOrigin::Orbital
		|| AttackOrigin == EDuckAttackOrigin::Barrier
		|| AttackOrigin == EDuckAttackOrigin::Kill)
	{
		Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_SynergyTrigger.SFX_SynergyTrigger")), Origin, 0.68f, FMath::FRandRange(0.96f, 1.06f));
	}
}

void UDuckRelicComponent::StampRangedProjectile(ADuckProjectile* Projectile, int32 VolleySize) const
{
	if (!Projectile || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	const FDuckSynergyProfile Profile = GetSynergyProfile();
	Projectile->InitialLifeSpan *= Profile.AreaScale;
	Projectile->ExplosionRadius *= Profile.AreaScale;
	if (!Profile.HasAnyModifier())
	{
		return;
	}

	const int32 SafeVolley = FMath::Max(1, VolleySize);
	const int32 StampedSplits = GetSplitsPerShot(Profile.SplitCount, SafeVolley);
	const int32 StampedBounces = (SafeVolley > 1)
		? FMath::Min(Profile.BounceCount, 2)
		: Profile.BounceCount;
	const float BlastScale = SafeVolley == 1 ? 1.f : (SafeVolley >= 3 ? 0.45f : 0.60f);

	Projectile->RemainingPierces += Profile.PierceCount;
	Projectile->RelicPierces += Profile.PierceCount;
	if (Profile.BlastRadius > 0.f)
	{
		Projectile->ExplosionRadius = FMath::Sqrt(FMath::Square(Projectile->ExplosionRadius) + FMath::Square(Profile.BlastRadius * BlastScale * Profile.AreaScale));
	}
	if (Profile.SpeedMultiplier > 1.01f && Projectile->MovementComp)
	{
		const float NewSpeed = Projectile->MovementComp->Velocity.Size() * Profile.SpeedMultiplier;
		Projectile->MovementComp->InitialSpeed = NewSpeed;
		Projectile->MovementComp->MaxSpeed = FMath::Max(Projectile->MovementComp->MaxSpeed, NewSpeed * 1.2f);
		Projectile->MovementComp->Velocity = Projectile->MovementComp->Velocity.GetSafeNormal() * NewSpeed;
	}

	if (Profile.SplitCount > 0)
	{
		Projectile->SplitDamageRatio = Profile.SplitDamage * Profile.RelicDamageScale;
		Projectile->SplitProcCoefficient = Profile.SplitProc;
	}
	const float PartialScale = 1.f + (Profile.SizeMultiplier - 1.f) * 0.55f;
	Projectile->ApplySynergyConfig(
		Projectile->VisualStyle,
		FMath::Max(Projectile->VisualScale, PartialScale),
		0,
		Projectile->RemainingBounces + StampedBounces,
		FMath::Max(Projectile->SplitCount, StampedSplits),
		FMath::Max(Projectile->HomingTurnRate, Profile.HomingStrength),
		Projectile->ChillDuration);
}

void UDuckRelicComponent::NotifyPrimaryAttackFired(
	const FVector& Origin,
	const FVector& Direction,
	bool bIsMelee,
	float BaseDamageScale,
	ADuckProjectile* PrimaryProjectile)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld())
	{
		return;
	}

	if (!bIsMelee && PrimaryProjectile)
	{
		StampRangedProjectile(PrimaryProjectile);
	}

	const FDuckSynergyProfile Profile = GetSynergyProfile();
	bool bFiredVolley = false;
	if (Profile.bHasWaveTrigger && ++WaveAttackCounter >= Profile.WaveHitsRequired)
	{
		bFiredVolley = true;
		WaveAttackCounter = 0;
		const int32 Count = Profile.WaveCount;
		const float FanHalfAngle = (Count <= 1) ? 0.f : FMath::Min(38.f, 10.f * static_cast<float>(Count - 1));
		const EDuckProjectileStyle Style = bIsMelee ? EDuckProjectileStyle::CrescentWave : EDuckProjectileStyle::Bolt;
		const EDuckAttackOrigin OriginType = bIsMelee ? EDuckAttackOrigin::Melee : EDuckAttackOrigin::Ranged;

		LaunchSynergyVolley(
			Origin,
			Direction,
			Count,
			FanHalfAngle,
			Profile.WaveDamageScale,
			FDuckProcInfo{Profile.WaveProc},
			Style,
			0,
			OriginType,
			nullptr,
			FGameplayTag(),
			0.f,
			CreditShots(GetShotSources(&FDuckSynergyContrib::WaveCount, &FDuckSynergyContrib::WaveCountPerExtraStack)));
	}

	// A melee volley is already made of crescents, so the greatsword skips that swing.
	if (Profile.WeaponShotScale > 0.f && !(bFiredVolley && bIsMelee && GetWeaponKind() == EDuckWeaponKind::Greatsword))
	{
		FireWeaponShot(Origin, Direction, BaseDamageScale, Profile);
	}
}

void UDuckRelicComponent::NotifyMeleeHit(AActor* Target, float AttackScale, float ProcCoefficient)
{
	const FDuckSynergyProfile Profile = GetSynergyProfile();
	if (!GetOwner() || !GetOwner()->HasAuthority() || !GetWorld() || !Target || Profile.SplitCount <= 0 || Profile.SplitDamage <= 0.f) return;
	const FDuckProcInfo Hit{ProcCoefficient};
	if (!Hit.Roll()) return;

	FTimerHandle Timer;
	GetWorld()->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this,
		[this, WeakTarget = TWeakObjectPtr<AActor>(Target), Damage = AttackScale * Profile.SplitDamage * Profile.RelicDamageScale,
			Echo = Hit.Next(TEXT("BriarMirror"), Profile.SplitProc)]()
		{
			auto* ASC = BoundASC.Get();
			auto* Hero = ASC ? Cast<ADuckPlayerCharacter>(ASC->GetAvatarActor()) : nullptr;
			AActor* Victim = WeakTarget.Get();
			if (!Hero || Hero->IsDead() || !IsLiveFoe(Victim)) return;

			// A cut through the victim, tilted left or right at random.
			const FLinearColor EchoColor(0.24f, 1.f, 0.42f, 1.f);
			const FVector Center = Victim->GetActorLocation();
			const FVector Dir = (Center - Hero->GetActorLocation()).GetSafeNormal2D();
			const bool bReverse = FMath::RandBool();
			Hero->MulticastSpawnSlashArc(Center - Dir * 140.f + FVector(0.f, 0.f, 25.f),
				FRotator(0.f, Dir.Rotation().Yaw, bReverse ? 48.f : -48.f), EchoColor, 205.f, 0.24f, bReverse);
			Hero->MulticastSpawnVfx(Center, EchoColor, 8.f, 75.f, 0.16f, EDuckVfxShape::SphereBurst);
			const double Now = GetWorld()->GetTimeSeconds();
			if (Now != LastEchoSlashTime)
			{
				LastEchoSlashTime = Now;
				Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_AttackSwing.SFX_AttackSwing")), Center, 0.55f, 1.4f);
			}
			ASC->ApplyDamageToTarget(Victim, 0.f, Damage, DuckTags::Damage_Physical, Echo.Coefficient, Hero, nullptr, &Echo.Chain);
		}), 0.14f, false);
}

bool UDuckRelicComponent::TryDodgeHit()
{
	if (!GetWorld() || GetWorld()->GetTimeSeconds() >= DodgeUntil ||
		FMath::FRand() * 100.f >= DuckBalance::RelicRules().CombDodgeChancePercent) return false;
	if (auto* Hero = BoundASC.IsValid() ? Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor()) : nullptr)
	{
		Hero->MulticastSpawnVfx(Hero->GetActorLocation(), FLinearColor(0.04f, 0.92f, 0.78f), 90.f, 30.f, 0.25f, EDuckVfxShape::ShockwaveRing);
	}
	return true;
}

AActor* UDuckRelicComponent::PickCoilTarget(const AActor* From) const
{
	if (!From || !GetWorld()) return nullptr;
	const FVector Start = From->GetActorLocation();
	const float Reach = DuckBalance::RelicRules().CoilReach * GetAreaScale();
	TArray<AActor*> Found;
	auto Consider = [&](AActor* Candidate)
	{
		if (Candidate != From && FVector::DistSquared(Start, Candidate->GetActorLocation()) <= FMath::Square(Reach) &&
			!GetWorld()->LineTraceTestByObjectType(Start, Candidate->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			Found.Add(Candidate);
		}
	};
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && !It->IsBurrowed()) Consider(*It);
	}
	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		if (It->IsPylonActive()) Consider(*It);
	}
	return Found.IsEmpty() ? nullptr : Found[FMath::RandHelper(Found.Num())];
}

EDuckWeaponKind UDuckRelicComponent::GetWeaponKind() const
{
	const auto* PS = Cast<ADuckPlayerState>(GetOwner());
	const auto* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	const FString Id = Inv && Inv->EquippedWeapon ? Inv->EquippedWeapon->ItemId.ToString() : FString();
	if (Id.Contains(TEXT("Carbine"))) return EDuckWeaponKind::Carbine;
	if (Id.Contains(TEXT("SolarStaff"))) return EDuckWeaponKind::Staff;
	if (Id.Contains(TEXT("Voidfang"))) return EDuckWeaponKind::Scythe;
	if (Id.Contains(TEXT("Halberd"))) return EDuckWeaponKind::Halberd;
	return EDuckWeaponKind::Greatsword;
}

void UDuckRelicComponent::FireWeaponShot(
	const FVector& Origin,
	const FVector& Direction,
	float AttackScale,
	const FDuckSynergyProfile& Profile)
{
	auto* Hero = BoundASC.IsValid() ? Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor()) : nullptr;
	if (!Hero || !GetWorld()) return;

	const auto& Rules = DuckBalance::RelicRules().Armory;
	const EDuckWeaponKind Kind = GetWeaponKind();
	if (Kind == EDuckWeaponKind::Greatsword)
	{
		LaunchSynergyVolley(Origin, Direction, 1, 0.f,
			AttackScale * Rules.SwordDamagePercent * 0.01f * Profile.WeaponShotScale, FDuckProcInfo{Rules.SwordProc, {}, TEXT("EchoArmory")},
			EDuckProjectileStyle::CrescentWave, 0, EDuckAttackOrigin::Melee,
			nullptr, FGameplayTag(), Rules.SwordRange);
		return;
	}

	if (++WeaponShotCounter < Rules.AttacksRequired) return;
	WeaponShotCounter = 0;

	const FVector Aim = Direction.IsNearlyZero() ? Hero->GetActorForwardVector() : Direction.GetSafeNormal();
	const FVector FlatAim = Aim.GetSafeNormal2D().IsNearlyZero() ? Hero->GetActorForwardVector() : Aim.GetSafeNormal2D();
	auto CombineBlast = [&Profile](ADuckProjectile& Shot, float Radius)
	{
		Shot.ExplosionRadius = FMath::Sqrt(FMath::Square(Shot.ExplosionRadius) + FMath::Square(Radius * Profile.AreaScale));
	};

	switch (Kind)
	{
	case EDuckWeaponKind::Carbine:
		// A heavy round that jumps between foes and hits harder each time.
		LaunchSynergyVolley(Origin + FVector(0.f, 0.f, 20.f), Aim, 1, 0.f,
			Rules.CarbineDamagePercent * 0.01f * Profile.WeaponShotScale, FDuckProcInfo{Rules.CarbineProc, {}, TEXT("EchoArmory")},
			EDuckProjectileStyle::Bolt, 0, EDuckAttackOrigin::Weapon, nullptr, DuckTags::Damage_Lightning, 0.f,
			[&Rules](ADuckProjectile& Shot)
			{
				Shot.VisualScale = FMath::Max(Shot.VisualScale, 1.7f);
				Shot.RemainingBounces += Rules.CarbineBounces;
				Shot.BounceDamageRamp = Rules.CarbineBounceBonusPercent * 0.01f;
			});
		Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc")), Origin, 0.5f, 1.3f);
		break;

	case EDuckWeaponKind::Staff:
	{
		// Drop a star on the aimed foe, or on the ground under the crosshair.
		const float Reach = 2400.f * Profile.AreaScale;
		AActor* Target = nullptr;
		float BestScore = 0.90f;
		auto Consider = [&](AActor* Candidate)
		{
			const FVector To = Candidate->GetActorLocation() - Origin;
			const float Score = FVector::DotProduct(To.GetSafeNormal(), Aim);
			if (Score <= BestScore || To.SizeSquared() > FMath::Square(Reach) ||
				GetWorld()->LineTraceTestByObjectType(Origin, Candidate->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) return;
			BestScore = Score;
			Target = Candidate;
		};
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->IsDead() && !It->IsBurrowed()) Consider(*It);
		}
		for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
		{
			if (It->IsPylonActive()) Consider(*It);
		}

		const FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
		FHitResult Hit;
		FVector Mark = Origin + Aim * Reach;
		if (Target)
		{
			Mark = Target->GetActorLocation();
		}
		else
		{
			if (GetWorld()->LineTraceSingleByObjectType(Hit, Origin, Mark, Terrain)) Mark = Hit.ImpactPoint + Hit.ImpactNormal * 45.f;
			if (GetWorld()->LineTraceSingleByObjectType(Hit, Mark, Mark - FVector(0.f, 0.f, 4000.f), Terrain)) Mark = Hit.ImpactPoint;
		}
		// Slant in from the player's side, and start below any ceiling.
		const FVector Base = Mark + FVector(0.f, 0.f, 50.f);
		FVector Sky = Mark + FVector(0.f, 0.f, 950.f) - FlatAim * 300.f;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Base, Sky, Terrain)) Sky = Base + (Sky - Base) * FMath::Max(0.f, Hit.Time - 0.08f);

		LaunchSynergyVolley(Sky, Mark - Sky, 1, 0.f,
			Rules.StaffDamagePercent * 0.01f * Profile.WeaponShotScale, FDuckProcInfo{Rules.StaffProc, {}, TEXT("EchoArmory")},
			EDuckProjectileStyle::FallingStar, 0, EDuckAttackOrigin::Weapon, Target, DuckTags::Damage_Fire, 0.f,
			[&](ADuckProjectile& Shot)
			{
				CombineBlast(Shot, Rules.StaffBlastRadius);
				Shot.HomingTarget = Target;
				if (Target) Shot.HomingTurnRate = FMath::Max(Shot.HomingTurnRate, 8.f);
			});
		Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_EmberCast.SFX_EmberCast")), Mark, 0.6f, 0.8f);
		break;
	}

	case EDuckWeaponKind::Scythe:
		// A slow orb that drags the pack together when it bursts.
		LaunchSynergyVolley(Origin, Aim, 1, 0.f,
			Rules.ScytheDamagePercent * 0.01f * Profile.WeaponShotScale, FDuckProcInfo{Rules.ScytheProc, {}, TEXT("EchoArmory")},
			EDuckProjectileStyle::VoidOrb, 0, EDuckAttackOrigin::Weapon, nullptr, DuckTags::Damage_Arcane, 1800.f,
			[&](ADuckProjectile& Shot)
			{
				CombineBlast(Shot, Rules.ScytheBlastRadius);
				Shot.PullSpeed = Rules.ScythePullSpeed;
				Shot.bSpinHorizontal = true;
			});
		Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast")), Origin, 0.55f, 0.85f);
		break;

	case EDuckWeaponKind::Halberd:
		// Thorns race along the ground and stun whatever they reach.
		LaunchSynergyVolley(Hero->GetActorLocation() + FlatAim * 70.f, FlatAim, Rules.HalberdThorns, 16.f,
			Rules.HalberdDamagePercent * 0.01f * Profile.WeaponShotScale, FDuckProcInfo{Rules.HalberdProc, {}, TEXT("EchoArmory")},
			EDuckProjectileStyle::ThornSpike, 0, EDuckAttackOrigin::Weapon, nullptr, DuckTags::Damage_Physical, 1500.f,
			[&Rules, &Profile](ADuckProjectile& Shot)
			{
				Shot.ProjectileColor = FLinearColor(0.34f, 1.0f, 0.32f, 1.f);
				Shot.StunDuration = Rules.HalberdStunDuration * Profile.DurationScale;
				Shot.bHugGround = true;
			});
		Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast")), Origin, 0.6f, 0.8f);
		break;

	default:
		break;
	}
}

bool UDuckRelicComponent::TryLaunchReadyOrbitals(const FVector& Origin, const FVector& AimDir, AActor* PreferredTarget, bool bFromCrit,
	const FDuckProcInfo& Trigger)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || ActiveOrbitals <= 0)
	{
		return false;
	}

	const FDuckSynergyProfile Profile = GetSynergyProfile();
	if (!Profile.bHasOrbitalTrigger)
	{
		ActiveOrbitals = 0;
		SyncOrbitalStateToHero(false);
		return false;
	}

	const int32 Reserved = bFromCrit ? Profile.OrbitalCount - Profile.CritOrbitalCount : 0;
	const int32 LaunchCount = FMath::Min(ActiveOrbitals, Profile.OrbitalCount) - Reserved;
	if (LaunchCount <= 0) return false;
	ActiveOrbitals = Reserved;
	OrbitalRechargeTimer = 0.f;
	SyncOrbitalStateToHero(false);

	LaunchSynergyVolley(
		Origin,
		AimDir,
		LaunchCount,
		LaunchCount > 1 ? 26.f : 0.f,
		bFromCrit ? Profile.CritOrbitalDamageScale : Profile.OrbitalDamageScale,
		Trigger.Next(TEXT("AetherPrism"), Profile.OrbitalProc), // Prism crits never launch more prisms
		EDuckProjectileStyle::PrismOrb,
		0,
		EDuckAttackOrigin::Orbital,
		PreferredTarget,
		DuckTags::Damage_Arcane,
		0.f,
		CreditShots(GetShotSources(&FDuckSynergyContrib::OrbitalCount, &FDuckSynergyContrib::OrbitalCountPerExtraStack, bFromCrit)));
	return true;
}

void UDuckRelicComponent::HandleCombatEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !BoundASC.IsValid())
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	// Everything a hit or crit can trigger multiplies its chance by the hit's proc coefficient.
	// Copied, because effects triggered below deal hits of their own.
	const bool bFromHit = EventTag == DuckTags::Event_Combat_OnHit || EventTag == DuckTags::Event_Combat_OnCrit;
	const FDuckProcInfo Trigger = bFromHit ? BoundASC->GetCurrentHit() : FDuckProcInfo();

	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (!Entry.Relic || Entry.StackCount <= 0 || Trigger.Chain.Contains(Entry.Relic->RelicId)) continue;

		for (int32 ProcIdx = 0; ProcIdx < Entry.Relic->Procs.Num(); ++ProcIdx)
		{
			const FDuckRelicProcDefinition& Proc = Entry.Relic->Procs[ProcIdx];
			if (Proc.ProcType == EDuckRelicProcType::None || Proc.TriggerEventTag != EventTag ||
				(bResolvingNova && Proc.ProcType == EDuckRelicProcType::ExplosiveNova))
			{
				continue;
			}

			const FName CooldownKey(*FString::Printf(TEXT("%s_%d"), *Entry.Relic->RelicId.ToString(), ProcIdx));
			if (const double* LastTime = ProcCooldownMap.Find(CooldownKey))
			{
				if (Now - *LastTime < Proc.GetCooldown(Entry.StackCount))
				{
					continue;
				}
			}

			// Check eligibility before spending a cooldown.
			if (Proc.ProcType == EDuckRelicProcType::ImpactLaunch && (!Payload || Payload->EventMagnitude < DuckBalance::RelicRules().BootMinLandingSpeed)) continue;
			if (Proc.ProcType == EDuckRelicProcType::RearStrike)
			{
				const auto* Player = BoundASC->GetAvatarActor();
				const auto* Enemy = Payload ? Cast<ADuckEnemyCharacter>(Payload->Target.Get()) : nullptr;
				if (!Player || !IsValid(Enemy) || Enemy->IsDead() || !Enemy->GetDuckAttributeSet() ||
					Enemy->GetDuckAttributeSet()->GetHealth() <= 0.f) continue;
				const FVector ToPlayer = (Player->GetActorLocation() - Enemy->GetActorLocation()).GetSafeNormal2D();
				if (FVector::DotProduct(ToPlayer, Enemy->GetActorForwardVector().GetSafeNormal2D()) > -0.5) continue;
			}
			if (Proc.ProcType == EDuckRelicProcType::LastGleam)
			{
				const auto* Stats = BoundASC->GetSet<UDuckAttributeSet>();
				if (!Stats || Stats->GetHealth() <= 0.f || Stats->GetHealth() * 100.f > Stats->GetMaxHealth() * DuckBalance::RelicRules().CrownThresholdPercent) continue;
			}
			if (Proc.ProcType == EDuckRelicProcType::QuickStep)
			{
				const auto* Player = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
				if (!Player || Player->IsDead() || Player->GetDashCharges() >= Player->GetMaxDashCharges()) continue;
			}
			if (Proc.ProcType == EDuckRelicProcType::ReelIn)
			{
				const auto* Player = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
				if (!Player || Player->IsDead() || !Payload || !Payload->Target) continue;
			}
			// The hit must have found the foe at full health, and hurt it. A barrier that took it all keeps the strike ready.
			if (Proc.ProcType == EDuckRelicProcType::OpeningStrike)
			{
				const auto* Foe = Payload ? Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Payload->Target.Get())) : nullptr;
				const auto* Stats = Foe ? Foe->GetSet<UDuckAttributeSet>() : nullptr;
				if (!Stats || !Payload->InstigatorTags.HasTagExact(DuckTags::Damage_FullHealth) ||
					Stats->GetHealth() <= 0.f || Stats->GetHealth() >= Stats->GetMaxHealth()) continue;
			}
			// Hold the charge until the orb has somewhere to go.
			if (Proc.ProcType == EDuckRelicProcType::ChainLightning && !PickCoilTarget(Payload ? Payload->Target.Get() : nullptr)) continue;
			if (Proc.ProcType == EDuckRelicProcType::AirRebound)
			{
				const auto* Player = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
				if (!Payload || !Cast<ADuckEnemyCharacter>(Payload->Target.Get()) ||
					!Player || Player->IsDead() || !Player->GetCharacterMovement()->IsFalling() ||
					Player->GetVelocity().Z >= 0.f) continue;
			}
			const float Chance = FMath::Clamp(Proc.BaseProcChance + Proc.ChancePerExtraStack * (Entry.StackCount - 1), 0.f, 1.f) * Trigger.Coefficient;
			if (Chance > 0.f && (Chance >= 1.f || FMath::FRand() < Chance))
			{
				ProcCooldownMap.Add(CooldownKey, Now);
				ExecuteProc(Entry.Relic, Proc, Entry.StackCount, Payload, Trigger);
			}
		}
	}

	// Synergy triggers evaluated after conditional procs so lethal bursts do not steal backstab/aerial procs
	ADuckPlayerCharacter* Hero = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
	if (!Hero || Hero->IsDead())
	{
		bSuppressNextAbilityUsedOrbital = false;
		return;
	}

	const FDuckSynergyProfile Profile = GetSynergyProfile();

	// Glacial Heart's slow. Applied after the hit is done, so an ability's own slow cannot replace it.
	if (EventTag == DuckTags::Event_Combat_OnHit && Profile.SlowFraction > 0.f && Trigger.Roll())
	{
		if (auto* Enemy = Payload ? Cast<ADuckEnemyCharacter>(const_cast<AActor*>(Payload->Target.Get())) : nullptr)
		{
			GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Enemy,
				[Enemy, Duration = Profile.SlowDuration, Fraction = Profile.SlowFraction]() { Enemy->ApplyRelicSlow(Duration, Fraction); }));
		}
	}

	// 1. Dash-wave relics: a dash launches crescents
	if (EventTag == DuckTags::Event_Combat_OnDodge && Profile.bHasDashTrigger)
	{
		const FVector Center = Hero->GetActorLocation() + FVector(0.f, 0.f, 36.f);
		const FVector AimDir = Hero->GetAimDirectionFromPoint(Center);
		const FVector Origin = Center + AimDir * 45.f;
		LaunchSynergyVolley(
			Origin,
			AimDir,
			Profile.DashCount,
			Profile.DashCount > 1 ? 14.f : 0.f,
			Profile.DashDamageScale,
			FDuckProcInfo{Profile.DashProc},
			EDuckProjectileStyle::CrescentWave,
			0,
			EDuckAttackOrigin::Dash,
			nullptr,
			FGameplayTag(),
			0.f,
			CreditShots(GetShotSources(&FDuckSynergyContrib::DashCount, &FDuckSynergyContrib::DashCountPerExtraStack)));
	}

	// 2. Launch ready orbiting prisms on Secondary/Special use. Aether Prism also launches its own on crits.
	if (EventTag == DuckTags::Event_Combat_OnAbilityUsed)
	{
		const bool bSuppress = bSuppressNextAbilityUsedOrbital;
		bSuppressNextAbilityUsedOrbital = false;
		if (!bSuppress && ActiveOrbitals > 0)
		{
			const FVector StartLoc = Hero->GetActorLocation() + FVector(0.f, 0.f, 45.f);
			const FVector AimDir = Hero->GetAimDirectionFromPoint(StartLoc);
			TryLaunchReadyOrbitals(StartLoc, AimDir, nullptr);
		}
	}
	else if (EventTag == DuckTags::Event_Combat_OnCrit && ActiveOrbitals > 0 && Trigger.Roll(TEXT("AetherPrism")))
	{
		AActor* CritTarget = Payload ? const_cast<AActor*>(Payload->Target.Get()) : nullptr;
		const FVector StartLoc = Hero->GetActorLocation() + FVector(0.f, 0.f, 45.f);
		const FVector AimDir = CritTarget
			? (CritTarget->GetActorLocation() - StartLoc).GetSafeNormal()
			: Hero->GetActorForwardVector();
		TryLaunchReadyOrbitals(StartLoc, AimDir, CritTarget, true, Trigger);
	}
}

void UDuckRelicComponent::ExecuteProc(
	const UDuckRelicData* Relic,
	const FDuckRelicProcDefinition& Proc,
	int32 Stacks,
	const FGameplayEventData* Payload,
	const FDuckProcInfo& Trigger)
{
	UDuckAbilitySystemComponent* ASC = BoundASC.Get();
	if (!ASC) return;

	AActor* Avatar = ASC->GetAvatarActor();
	ADuckCharacterBase* OwnerChar = Cast<ADuckCharacterBase>(Avatar);
	AActor* TargetActor = Payload ? const_cast<AActor*>(Payload->Target.Get()) : nullptr;
	const FVector EffectOrigin = TargetActor ? TargetActor->GetActorLocation() : (Avatar ? Avatar->GetActorLocation() : FVector::ZeroVector);
	const float Power = Proc.BaseMagnitude + Proc.MagnitudePerExtraStack * (Stacks - 1);
	// For damage dealt here. LaunchSynergyVolley scales its own shots.
	const float RelicDamageScale = GetSynergyProfile().RelicDamageScale;
	const float DamagePower = Power * RelicDamageScale;
	const float DurationScale = GetDurationScale();
	const float AreaScale = GetAreaScale();
	const float ProcRadius = Proc.GetRadius(Stacks) * AreaScale;
	const double Now = GetWorld()->GetTimeSeconds();
	const FDuckSynergyContrib Syn = Relic ? Relic->Synergy : FDuckSynergyContrib{};
	const float ExtraStacks = static_cast<float>(FMath::Max(0, Stacks - 1));
	// Carried by all damage dealt here, so the relic can never trigger itself.
	const FDuckProcInfo Shot = Trigger.Next(Relic ? Relic->RelicId : NAME_None, Syn.GetProcCoefficient());

	switch (Proc.ProcType)
	{
	case EDuckRelicProcType::ImpactLaunch:
	{
		if (!OwnerChar || OwnerChar->IsDead() || !Payload) break;
		const auto& Rules = DuckBalance::RelicRules();
		const FVector Origin = OwnerChar->GetActorLocation();
		// Faster landings hit harder.
		const float Momentum = FMath::Clamp(Payload->EventMagnitude / Rules.BootMinLandingSpeed, 1.f, Rules.BootMaxMomentum);
		OwnerChar->MulticastSpawnVfx(Origin - FVector(0.f, 0.f, 60.f), Proc.VfxColor, 20.f, ProcRadius, 0.36f, EDuckVfxShape::ShockwaveRing);
		OwnerChar->MulticastSpawnVfx(Origin - FVector(0.f, 0.f, 60.f), Proc.VfxColor, 10.f, ProcRadius * 0.6f, 0.24f, EDuckVfxShape::ShockwaveRing);
		OwnerChar->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_SynergyTrigger.SFX_SynergyTrigger")), Origin, 0.6f, 0.7f);
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || FVector::DistSquared(Origin, It->GetActorLocation()) > FMath::Square(ProcRadius)) continue;
			if (!It->IsBoss()) It->LaunchCharacter(FVector::UpVector * Rules.BootLaunchSpeed, false, true);
			ASC->ApplyDamageToTarget(*It, 0.f, DamagePower * Momentum, DuckTags::Damage_Physical, Shot.Coefficient, Avatar, nullptr, &Shot.Chain);
		}
		for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
		{
			if (It->IsPylonActive() && FVector::DistSquared(Origin, It->GetActorLocation()) <= FMath::Square(ProcRadius))
			{
				ASC->ApplyDamageToTarget(*It, 0.f, DamagePower * Momentum, DuckTags::Damage_Physical, Shot.Coefficient, Avatar, nullptr, &Shot.Chain);
			}
		}
		break;
	}
	case EDuckRelicProcType::HoneyHeal:
	{
		const auto* Stats = ASC->GetSet<UDuckAttributeSet>();
		if (!OwnerChar || !Stats || Stats->GetHealth() <= 0.f) break;
		const float Missing = Stats->GetMaxHealth() - Stats->GetHealth();
		if (Missing > 0.f) ASC->ApplyHealToSelf(Missing * FMath::Clamp(Power, 0.f, 1.f));
		const auto& Rules = DuckBalance::RelicRules();
		ASC->GrantTemporaryShield(Rules.KeyBarrier + Rules.KeyBarrierPerExtraStack * ExtraStacks);
		if (auto* PS = Cast<ADuckPlayerState>(GetOwner()); PS && PS->GetInventoryComponent())
		{
			PS->GetInventoryComponent()->AddGold(FMath::RoundToInt(Rules.KeyGold + Rules.KeyGoldPerExtraStack * ExtraStacks));
		}
		OwnerChar->MulticastSpawnBeam(EffectOrigin, OwnerChar->GetActorLocation(), Proc.VfxColor, 15.f, 0.35f);
		break;
	}
	case EDuckRelicProcType::RearStrike:
	{
		if (!OwnerChar || OwnerChar->IsDead() || !TargetActor) break;
		const int32 VolleyCount = GetTriggerVolleyCount(Syn, Proc.ProcType, Stacks);
		const FVector StartLoc = OwnerChar->GetActorLocation() + FVector(0.f, 0.f, 36.f);
		const FVector Dir = (TargetActor->GetActorLocation() - StartLoc).GetSafeNormal2D();
		LaunchSynergyVolley(
			StartLoc + Dir * 32.f,
			Dir.IsNearlyZero() ? OwnerChar->GetActorForwardVector() : Dir,
			VolleyCount,
			VolleyCount > 1 ? 10.f : 0.f,
			Power,
			Shot,
			EDuckProjectileStyle::CrescentWave,
			0,
			EDuckAttackOrigin::Proc,
			TargetActor);
		break;
	}
	case EDuckRelicProcType::KillTally:
	{
		const auto& Rules = DuckBalance::RelicRules();
		if (!OwnerChar || !Cast<ADuckEnemyCharacter>(TargetActor) || AbacusTallies >= Rules.AbacusMaxSteps) break;
		if (++AbacusKills < Rules.AbacusKills) break;
		AbacusKills = 0;
		++AbacusTallies;
		ReapplyAllPassiveEffects();
		OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 15.f, 100.f, 0.32f, EDuckVfxShape::PillarBeam);
		break;
	}
	case EDuckRelicProcType::WindSweep:
	{
		if (!OwnerChar || OwnerChar->IsDead()) break;
		const FVector Origin = OwnerChar->GetActorLocation();
		const float Reach = Power * AreaScale;
		for (TActorIterator<ADuckProjectile> It(GetWorld()); It; ++It)
		{
			if (It->bFriendlyToPlayers || Cast<ADuckBossPylon>(It->GetOwner()) ||
				FVector::DistSquared(Origin, It->GetActorLocation()) > FMath::Square(Reach)) continue;
			It->Destroy();
		}
		OwnerChar->MulticastSpawnVfx(Origin, Proc.VfxColor, 12.f, Reach, 0.24f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckRelicProcType::LastGleam:
	{
		if (!OwnerChar || OwnerChar->IsDead()) break;
		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, Power * DurationScale, 1.f);
		if (const auto* Stats = ASC->GetSet<UDuckAttributeSet>())
		{
			const float Goal = Stats->GetMaxHealth() * DuckBalance::RelicRules().CrownThresholdPercent * 0.01f;
			if (Stats->GetHealth() < Goal) ASC->ApplyHealToSelf(Goal - Stats->GetHealth());
		}
		OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 35.f, 120.f, Power * DurationScale, EDuckVfxShape::PillarBeam);
		break;
	}
	case EDuckRelicProcType::QuickStep:
	{
		auto* Player = CastChecked<ADuckPlayerCharacter>(Avatar);
		Player->AdvanceDashRecharge(Power * Player->GetDashRechargeDuration());
		Player->MulticastSpawnBeam(EffectOrigin, Player->GetActorLocation(), Proc.VfxColor, 12.f, 0.2f);
		break;
	}
	case EDuckRelicProcType::ReelIn:
	{
		const auto& Rules = DuckBalance::RelicRules();
		ASC->GrantTemporaryShield(Rules.BellBarrier + Rules.BellBarrierPerExtraStack * ExtraStacks);
		const FVector Origin = OwnerChar->GetActorLocation();
		if (auto* Enemy = Cast<ADuckEnemyCharacter>(TargetActor); Enemy && !Enemy->IsBoss() && !Enemy->IsDead())
		{
			// Land the foe in front of the player instead of flinging it past.
			const FVector Delta = Origin - EffectOrigin;
			const float Speed = FMath::Min(Power, static_cast<float>(FMath::Max(0., Delta.Size2D() - 130.) * 2.));
			Enemy->LaunchCharacter(Delta.GetSafeNormal2D() * Speed + FVector(0, 0, 250), true, true);
		}
		OwnerChar->MulticastSpawnBeam(Origin, EffectOrigin, Proc.VfxColor, 18.f, 0.36f);
		OwnerChar->MulticastSpawnVfx(Origin, Proc.VfxColor, 30.f, 110.f, 0.3f, EDuckVfxShape::SphereBurst);
		break;
	}
	case EDuckRelicProcType::Undertow:
	{
		if (!OwnerChar || OwnerChar->IsDead()) break;
		const FVector Origin = OwnerChar->GetActorLocation();
		const auto& Rules = DuckBalance::RelicRules();
		DodgeUntil = Now + DurationScale * Rules.CombDodgeDuration * FMath::Pow(1.f + Rules.CombDodgeGrowthPercent * 0.01f, ExtraStacks);
		OwnerChar->MulticastSpawnVfx(Origin, Proc.VfxColor, 15.f, ProcRadius, 0.36f, EDuckVfxShape::ShockwaveRing);
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || It->IsBoss() || !It->GetDuckASC() ||
				FVector::DistSquared(Origin, It->GetActorLocation()) > FMath::Square(ProcRadius)) continue;
			It->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned, Power * DurationScale, 0.1f);
			OwnerChar->MulticastSpawnVfx(It->GetActorLocation(), Proc.VfxColor, 10.f, 95.f, 0.35f, EDuckVfxShape::PillarBeam);
		}
		break;
	}
	case EDuckRelicProcType::AirRebound:
	{
		if (!OwnerChar) break;
		OwnerChar->LaunchCharacter(FVector::UpVector * DuckBalance::RelicRules().KiteLaunchSpeed, false, true);
		const int32 DiveCount = GetTriggerVolleyCount(Syn, Proc.ProcType, Stacks);
		const FVector StartLoc = OwnerChar->GetActorLocation() + FVector(0.f, 0.f, 20.f);
		const FVector DiveDir = TargetActor
			? (TargetActor->GetActorLocation() - StartLoc).GetSafeNormal()
			: (OwnerChar->GetActorForwardVector() + FVector(0.f, 0.f, -0.5f)).GetSafeNormal();
		LaunchSynergyVolley(
			StartLoc,
			DiveDir,
			DiveCount,
			DiveCount > 1 ? 18.f : 0.f,
			Power,
			Shot,
			EDuckProjectileStyle::CrescentWave,
			0,
			EDuckAttackOrigin::Aerial,
			TargetActor);
		OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation() - FVector::UpVector * 75.f,
			Proc.VfxColor, 20.f, 180.f, 0.3f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckRelicProcType::ChainLightning:
	{
		if (!OwnerChar || !TargetActor) break;
		AActor* Goal = PickCoilTarget(TargetActor);
		if (!Goal) break;

		// Shock the struck foe, then send an orb through everything up to the chosen one.
		OwnerChar->MulticastSpawnVfx(EffectOrigin, Proc.VfxColor, 14.f, 90.f, 0.22f, EDuckVfxShape::ShockwaveRing);
		OwnerChar->MulticastSpawnLightningArc(EffectOrigin + FVector(0.f, 0.f, 45.f), Goal->GetActorLocation() + FVector(0.f, 0.f, 45.f), Proc.VfxColor, 10.f, 0.3f);
		OwnerChar->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc")), EffectOrigin, 0.55f, 1.1f);
		const FVector Start = EffectOrigin + FVector(0.f, 0.f, 30.f);
		LaunchSynergyVolley(
			Start,
			Goal->GetActorLocation() + FVector(0.f, 0.f, 50.f) - Start,
			1,
			0.f,
			Power,
			Shot,
			EDuckProjectileStyle::VoidOrb,
			2,
			EDuckAttackOrigin::Proc,
			TargetActor,
			DuckTags::Damage_Lightning,
			DuckBalance::RelicRules().CoilReach * 1.6f,
			[Goal, &Proc](ADuckProjectile& Orb)
			{
				Orb.ProjectileColor = Proc.VfxColor;
				Orb.RemainingPierces = 99;
				Orb.RemainingBounces = 0;
				Orb.HomingTarget = Goal;
				Orb.HomingTurnRate = 14.f;
				Orb.FinalTarget = Goal;
			});
		ASC->ApplyDamageToTarget(TargetActor, 0.f, DamagePower, DuckTags::Damage_Lightning, Shot.Coefficient, Avatar, nullptr, &Shot.Chain);
		break;
	}

	case EDuckRelicProcType::ExplosiveNova:
	{
		if (!OwnerChar || !TargetActor) break;
		if (Relic->RelicId == TEXT("SunfireLantern"))
		{
			if (auto* Enemy = Cast<ADuckEnemyCharacter>(TargetActor))
			{
				const auto& Rules = DuckBalance::RelicRules();
				Enemy->AddDamageMark((Rules.LanternMarkPercent + Rules.LanternMarkPerExtraStack * ExtraStacks) * 0.01f, Rules.LanternMarkDuration * DurationScale);
				// The ring grows with the total mark.
				OwnerChar->MulticastSpawnVfx(EffectOrigin, Proc.VfxColor, 12.f,
					FMath::Min(50.f + 400.f * Enemy->GetBonusDamageTaken(), 160.f), 0.24f, EDuckVfxShape::ShockwaveRing);
			}
			break;
		}

		// A lethal burst still emits OnKill, so stop it from triggering itself.
		TGuardValue<bool> Guard(bResolvingNova, true);
		OwnerChar->MulticastSpawnVfx(EffectOrigin, Proc.VfxColor, ProcRadius, 20.f, 0.38f, EDuckVfxShape::ShockwaveRing);
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || *It == TargetActor) continue;
			const FVector Delta = EffectOrigin - It->GetActorLocation();
			if (Delta.SizeSquared() > FMath::Square(ProcRadius)) continue;
			if (!It->IsBoss())
			{
				It->LaunchCharacter(Delta.GetSafeNormal2D() * FMath::Min(1350., Delta.Size2D() * 2.5) + FVector(0, 0, 230), true, true);
			}
			ASC->ApplyDamageToTarget(*It, 0.f, DamagePower, DuckTags::Damage_Fire, Shot.Coefficient, Avatar, nullptr, &Shot.Chain);
		}
		for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
		{
			if (It->IsPylonActive() && FVector::DistSquared(It->GetActorLocation(), EffectOrigin) <= FMath::Square(ProcRadius))
			{
				ASC->ApplyDamageToTarget(*It, 0.f, DamagePower, DuckTags::Damage_Fire, Shot.Coefficient, Avatar, nullptr, &Shot.Chain);
			}
		}
		if (Proc.Duration > 0.f)
		{
			// The implosion leaves a burning orb behind.
			const FTransform Pose(EffectOrigin);
			if (auto* Orb = GetWorld()->SpawnActorDeferred<ADuckEmberOrb>(ADuckEmberOrb::StaticClass(), Pose, Avatar,
				Cast<APawn>(Avatar), ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				const auto& Rules = DuckBalance::RelicRules();
				Orb->Radius = ProcRadius;
				Orb->Duration = Proc.Duration * DurationScale;
				Orb->DamagePerSecond = (Rules.EmberBurnPercent + Rules.EmberBurnPerExtraStack * ExtraStacks) * 0.01f * RelicDamageScale;
				Orb->Color = Proc.VfxColor;
				Orb->Proc = Shot;
				Orb->FinishSpawning(Pose);
			}
		}
		break;
	}

	case EDuckRelicProcType::VampiricHeal:
	{
		if (!OwnerChar || OwnerChar->IsDead()) break;
		ASC->ApplyHealToSelf(Power);
		OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 15.f, 95.f, 0.28f, EDuckVfxShape::SphereBurst);
		break;
	}

	case EDuckRelicProcType::OpeningStrike:
	{
		if (!OwnerChar || !TargetActor) break;
		FTimerHandle Timer;
		GetWorld()->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(this,
			[this, WeakTarget = TWeakObjectPtr<AActor>(TargetActor), DamagePower, Shot, Color = Proc.VfxColor]()
			{
				auto* Source = BoundASC.Get();
				auto* Hero = Source ? Cast<ADuckPlayerCharacter>(Source->GetAvatarActor()) : nullptr;
				AActor* Victim = WeakTarget.Get();
				if (!Hero || Hero->IsDead() || !IsLiveFoe(Victim)) return;
				// A quick peck from above.
				const FVector Center = Victim->GetActorLocation();
				Hero->MulticastSpawnBeam(Center + FVector(0.f, 0.f, 330.f), Center, Color, 20.f, 0.2f);
				Hero->MulticastSpawnVfx(Center, Color, 10.f, 110.f, 0.22f, EDuckVfxShape::SphereBurst);
				Hero->MulticastSpawnNiagara(Center, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.f);
				Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_AttackSwing.SFX_AttackSwing")), Center, 0.6f, 1.7f);
				Source->ApplyDamageToTarget(Victim, 0.f, DamagePower, DuckTags::Damage_Physical, Shot.Coefficient, Hero, nullptr, &Shot.Chain);
			}), 0.12f, false);
		break;
	}

	case EDuckRelicProcType::TempFrenzyBuff:
	{
		ASC->ApplyStatBonusesEffect(Proc.TempBuffStats, 1.0f + 0.35f * (Stacks - 1), Proc.Duration * DurationScale);
		if (OwnerChar)
		{
			OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 20.f, 130.f, 0.3f, EDuckVfxShape::ShockwaveRing);
		}
		break;
	}

	case EDuckRelicProcType::HomingMissiles:
	{
		if (!Avatar) break;
		const int32 Count = GetTriggerVolleyCount(Syn, Proc.ProcType, Stacks);
		const FVector SpawnLoc = Avatar->GetActorLocation() + FVector(0.f, 0.f, 95.f);
		const FVector AimDir = TargetActor
			? (TargetActor->GetActorLocation() - SpawnLoc).GetSafeNormal()
			: Avatar->GetActorForwardVector();
		// Route Tempest Quiver crit bolts through the unified Synergy projectile pipeline!
		LaunchSynergyVolley(
			SpawnLoc,
			AimDir,
			Count,
			Count > 1 ? 26.f : 0.f,
			Power,
			Shot,
			EDuckProjectileStyle::Bolt,
			0,
			EDuckAttackOrigin::Proc,
			TargetActor);
		break;
	}

	case EDuckRelicProcType::FrostZone:
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		// The field lies on the ground, also when the hit foe is in the air.
		FHitResult Floor;
		const FVector Spot = GetWorld()->LineTraceSingleByObjectType(Floor, EffectOrigin, EffectOrigin - FVector(0.f, 0.f, 3000.f),
			FCollisionObjectQueryParams(ECC_WorldStatic)) ? Floor.ImpactPoint : EffectOrigin;
		if (ADuckHazardZone* Zone = GetWorld()->SpawnActor<ADuckHazardZone>(Spot, FRotator::ZeroRotator, Params))
		{
			Zone->bAttackPowerDamage = true;
			Zone->bGroundedOnly = true;
			Zone->TickDamageRatio = 1.f;
			Zone->ConfigureHazard(
				Avatar,
				ProcRadius,
				0.2f,
				Proc.Duration * DurationScale,
				DamagePower * Zone->TickInterval, // Power is per second
				false,
				true,
				Proc.VfxColor,
				DuckTags::Damage_Frost,
				true);
			Zone->Proc = Shot;
			if (Syn.Slow > 0.f) Zone->ChillSpeedMultiplier = 1.f - GetSynergyProfile().SlowFraction;
		}
		break;
	}

	case EDuckRelicProcType::GrantBarrier:
	{
		ASC->GrantTemporaryShield(Power);
		if (OwnerChar && Relic->RelicId == TEXT("LotusWard"))
		{
			const FVector Center = OwnerChar->GetActorLocation();
			OwnerChar->MulticastSpawnVfx(Center, Proc.VfxColor, 20.f, ProcRadius, 0.38f, EDuckVfxShape::ShockwaveRing);
			for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
			{
				if (*It == OwnerChar || It->IsDead() || FVector::DistSquared(Center, It->GetActorLocation()) > FMath::Square(ProcRadius)) continue;
				if (UDuckAbilitySystemComponent* AllyASC = It->GetDuckASC())
				{
					AllyASC->GrantTemporaryShield(Power);
					OwnerChar->MulticastSpawnBeam(Center, It->GetActorLocation(), Proc.VfxColor, 12.f, 0.32f);
				}
			}
			for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
			{
				if (It->IsDead() || It->IsBoss()) continue;
				const FVector Delta = It->GetActorLocation() - Center;
				if (Delta.SizeSquared() <= FMath::Square(ProcRadius))
				{
					It->LaunchCharacter(Delta.GetSafeNormal2D() * 1050.f + FVector(0, 0, 270), true, true);
				}
			}
		}
		if (OwnerChar)
		{
			OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 30.f, 140.f, 0.35f, EDuckVfxShape::SphereBurst);
		}
		break;
	}

	case EDuckRelicProcType::CustomAbility:
	{
		if (Proc.CustomAbilityClass)
		{
			FGameplayAbilitySpec Spec(Proc.CustomAbilityClass, Stacks);
			ASC->GiveAbilityAndActivateOnce(Spec);
		}
		break;
	}

	default:
		break;
	}
}
