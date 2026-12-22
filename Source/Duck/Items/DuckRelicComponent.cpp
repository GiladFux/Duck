#include "Items/DuckRelicComponent.h"
#include "GameplayEffectAggregator.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Items/DuckInventoryComponent.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckBalance.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Combat/DuckProjectile.h"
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
		|| bHasKillSparkTrigger
		|| bHasBarrierShardTrigger
		|| bHasLandingWaveTrigger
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
		|| ChillDuration > 0.f;
}

namespace
{
	const FLinearColor PrismColor(0.76f, 0.36f, 1.0f, 1.f);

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
	if (bHasKillSparkTrigger) Labels.Add(TEXT("Kill Sparks"));
	if (bHasBarrierShardTrigger) Labels.Add(TEXT("Barrier Shards"));
	if (bHasLandingWaveTrigger) Labels.Add(TEXT("Landing Waves"));
	if (WeaponShotScale > 0.f) Labels.Add(TEXT("Weapon Shot"));
	return Labels;
}

TArray<FString> FDuckSynergyProfile::GetActiveModifierLabels() const
{
	TArray<FString> Labels;
	if (PierceCount > 0) Labels.Add(FString::Printf(TEXT("Pierce +%d"), PierceCount));
	if (BounceCount > 0) Labels.Add(FString::Printf(TEXT("Bounce +%d"), BounceCount));
	if (SplitCount > 0) Labels.Add(FString::Printf(TEXT("Split x%d"), SplitCount));
	if (HomingStrength > 0.f) Labels.Add(FString::Printf(TEXT("Homing %.0f"), HomingStrength));
	if (BlastRadius > 0.f) Labels.Add(FString::Printf(TEXT("Blast %.1fm"), BlastRadius / 100.f));
	if (ChillDuration > 0.f) Labels.Add(FString::Printf(TEXT("Chill %.1fs"), ChillDuration));
	if (SizeMultiplier > 1.01f) Labels.Add(FString::Printf(TEXT("Size +%d%%"), FMath::RoundToInt((SizeMultiplier - 1.f) * 100.f)));
	if (SpeedMultiplier > 1.01f) Labels.Add(FString::Printf(TEXT("Speed +%d%%"), FMath::RoundToInt((SpeedMultiplier - 1.f) * 100.f)));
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
		FActiveGameplayEffectHandle Handle = ASC->ApplyStatBonusesEffect(Entry.Relic->PassiveStatBonus, Scale, -1.f);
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
	CoilAnchor.Reset();
	LanternTarget.Reset();
	LanternHits = 0;
	UnhurtKills = 0;
	WaveAttackCounter = 0;
	WeaponShotCounter = 0;
	LastPrimaryAttackWaveTime = -10.0;
	bSuppressNextAbilityUsedOrbital = false;
	OrbitalRechargeTimer = 0.f;
	PruneSynergyProjectiles();
	SyncOrbitalStateToHero(true);
}

FDuckSynergyProfile UDuckRelicComponent::GetSynergyProfile() const
{
	FDuckSynergyProfile Result;

	float WaveCountSum = 0.f;
	float DashCountSum = 0.f;
	float OrbitalCountSum = 0.f;
	float PierceSum = 0.f;
	float BounceSum = 0.f;
	float SplitSum = 0.f;
	float HomingSum = 0.f;
	float SizeSum = 0.f;
	float SpeedSum = 0.f;
	float BlastSum = 0.f;
	float ChillSum = 0.f;

	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (!Entry.Relic || Entry.StackCount <= 0) continue;
		const FDuckSynergyContrib& Syn = Entry.Relic->Synergy;
		const float Extra = static_cast<float>(Entry.StackCount - 1);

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
			OrbitalCountSum += static_cast<float>(Syn.OrbitalCount) + Extra * Syn.OrbitalCountPerExtraStack;
		}
		if (Syn.OrbitalDamage > 0.f)
		{
			Result.OrbitalDamageScale += Syn.OrbitalDamage + Extra * Syn.DamagePerExtraStack;
		}

		if (Syn.Pierce > 0.f) PierceSum += Syn.Pierce + Extra * Syn.PiercePerExtraStack;
		if (Syn.Bounces > 0.f) BounceSum += Syn.Bounces + Extra * Syn.BouncesPerExtraStack;
		if (Syn.Splits > 0.f) SplitSum += Syn.Splits + Extra * Syn.SplitsPerExtraStack;
		if (Syn.Homing > 0.f) HomingSum += Syn.Homing + Extra * Syn.HomingPerExtraStack;
		if (Syn.SizeBonus > 0.f) SizeSum += Syn.SizeBonus + Extra * Syn.SizeBonusPerExtraStack;
		if (Syn.SpeedBonus > 0.f) SpeedSum += Syn.SpeedBonus + Extra * Syn.SpeedBonusPerExtraStack;
		if (Syn.BlastRadius > 0.f) BlastSum += Syn.BlastRadius + Extra * Syn.BlastRadiusPerExtraStack;
		if (Syn.Chill > 0.f) ChillSum += Syn.Chill + Extra * Syn.ChillPerExtraStack;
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
			case EDuckRelicProcType::ExplosiveNova:
				if (Syn.TriggerVolleyCount > 0)
				{
					Result.bHasKillSparkTrigger = true;
				}
				break;
			case EDuckRelicProcType::ShardBurst:
				Result.bHasBarrierShardTrigger = true;
				break;
			case EDuckRelicProcType::ImpactLaunch:
				Result.bHasLandingWaveTrigger = true;
				break;
			default:
				break;
			}
		}
	}

	Result.WaveCount = FMath::Clamp(FMath::FloorToInt(WaveCountSum), 0, 5);
	Result.DashCount = FMath::Clamp(FMath::FloorToInt(DashCountSum), 0, 3);
	Result.OrbitalCount = FMath::Clamp(FMath::FloorToInt(OrbitalCountSum), 0, 5);

	Result.PierceCount = FMath::Clamp(FMath::FloorToInt(PierceSum), 0, 5);
	Result.BounceCount = FMath::Clamp(FMath::FloorToInt(BounceSum), 0, 5);
	Result.SplitCount = FMath::Clamp(FMath::FloorToInt(SplitSum), 0, 4);
	Result.HomingStrength = FMath::Clamp(HomingSum, 0.f, 12.f);
	Result.SizeMultiplier = 1.f + FMath::Clamp(SizeSum, 0.f, 1.2f);
	Result.SpeedMultiplier = 1.f + FMath::Clamp(SpeedSum, 0.f, 0.8f);

	Result.BlastRadius = FMath::Clamp(BlastSum, 0.f, 450.f);
	Result.ChillDuration = FMath::Clamp(ChillSum, 0.f, 2.5f);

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

void UDuckRelicComponent::LaunchSynergyVolley(
	const FVector& Origin,
	const FVector& Direction,
	int32 Count,
	float FanHalfAngleDeg,
	float DamageScale,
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
	// RoR2-inspired multi-projectile damage distribution: powerful without runaway exponential scaling
	const float PerProjDamageScale = DamageScale / FMath::Pow(static_cast<float>(FMath::Max(1, Count)), 0.35f);

	float BaseSpeed = 2250.f;
	if (Style == EDuckProjectileStyle::CrescentWave) BaseSpeed = 1600.f;
	else if (Style == EDuckProjectileStyle::PrismOrb) BaseSpeed = 1850.f;
	else if (Style == EDuckProjectileStyle::CrystalShard) BaseSpeed = 2400.f;
	else if (Style == EDuckProjectileStyle::FallingStar) BaseSpeed = 2300.f;
	else if (Style == EDuckProjectileStyle::VoidOrb) BaseSpeed = 1000.f;
	else if (Style == EDuckProjectileStyle::ThornSpike) BaseSpeed = 1500.f;
	const float FinalSpeed = BaseSpeed * Profile.SpeedMultiplier;

	const FVector SafeDir = Direction.IsNearlyZero() ? Hero->GetActorForwardVector() : Direction.GetSafeNormal();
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
				0.0f, // Synergy projectiles always use Proc=0 to guarantee loop safety
				Profile.PierceCount,
				Profile.BlastRadius,
				HomingTarget);

			Proj->ApplySynergyConfig(
				Style,
				Profile.SizeMultiplier,
				Generation,
				Profile.BounceCount,
				ProjSplits,
				HomingRate,
				Profile.ChillDuration);
			if (Customize) Customize(*Proj);

			Proj->FinishSpawning(SpawnTransform);
			if (MaxRange > 0.f && IsValid(Proj)) Proj->SetLifeSpan(MaxRange / FinalSpeed);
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
	if (!Profile.HasAnyModifier())
	{
		return;
	}

	const int32 SafeVolley = FMath::Max(1, VolleySize);
	const int32 StampedSplits = (SafeVolley > 1)
		? FMath::Min(Profile.SplitCount, SafeVolley >= 4 ? 1 : 2)
		: Profile.SplitCount;
	const int32 StampedBounces = (SafeVolley > 1)
		? FMath::Min(Profile.BounceCount, 2)
		: Profile.BounceCount;
	const float BlastScale = SafeVolley == 1 ? 1.f : (SafeVolley >= 3 ? 0.45f : 0.60f);

	Projectile->RemainingPierces += Profile.PierceCount;
	if (Profile.BlastRadius > 0.f)
	{
		Projectile->ExplosionRadius = FMath::Sqrt(FMath::Square(Projectile->ExplosionRadius) + FMath::Square(Profile.BlastRadius * BlastScale));
	}
	if (Profile.SpeedMultiplier > 1.01f && Projectile->MovementComp)
	{
		const float SpeedBoost = 1.f + (Profile.SpeedMultiplier - 1.f) * 0.50f;
		const float NewSpeed = Projectile->MovementComp->Velocity.Size() * SpeedBoost;
		Projectile->MovementComp->InitialSpeed = NewSpeed;
		Projectile->MovementComp->MaxSpeed = FMath::Max(Projectile->MovementComp->MaxSpeed, NewSpeed * 1.2f);
		Projectile->MovementComp->Velocity = Projectile->MovementComp->Velocity.GetSafeNormal() * NewSpeed;
	}

	const float PartialScale = 1.f + (Profile.SizeMultiplier - 1.f) * 0.55f;
	Projectile->ApplySynergyConfig(
		Projectile->VisualStyle,
		FMath::Max(Projectile->VisualScale, PartialScale),
		0,
		Projectile->RemainingBounces + StampedBounces,
		FMath::Max(Projectile->SplitCount, StampedSplits),
		FMath::Max(Projectile->HomingTurnRate, Profile.HomingStrength),
		FMath::Max(Projectile->ChillDuration, Profile.ChillDuration));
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
	LastPrimaryAttackWaveTime = GetWorld()->GetTimeSeconds();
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
			Style,
			0,
			OriginType);
	}

	// A melee volley is already made of crescents, so the greatsword skips that swing.
	if (Profile.WeaponShotScale > 0.f && !(bFiredVolley && bIsMelee && GetWeaponKind() == EDuckWeaponKind::Greatsword))
	{
		FireWeaponShot(Origin, Direction, BaseDamageScale, Profile);
	}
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
			AttackScale * Rules.SwordDamagePercent * 0.01f * Profile.WeaponShotScale,
			EDuckProjectileStyle::CrescentWave, 0, EDuckAttackOrigin::Melee,
			nullptr, FGameplayTag(), Rules.SwordRange);
		return;
	}

	if (++WeaponShotCounter < Rules.AttacksRequired) return;
	WeaponShotCounter = 0;

	const FVector Aim = Direction.IsNearlyZero() ? Hero->GetActorForwardVector() : Direction.GetSafeNormal();
	const FVector FlatAim = Aim.GetSafeNormal2D().IsNearlyZero() ? Hero->GetActorForwardVector() : Aim.GetSafeNormal2D();
	auto CombineBlast = [](ADuckProjectile& Shot, float Radius)
	{
		Shot.ExplosionRadius = FMath::Sqrt(FMath::Square(Shot.ExplosionRadius) + FMath::Square(Radius));
	};

	switch (Kind)
	{
	case EDuckWeaponKind::Carbine:
		// A heavy round that jumps between foes and hits harder each time.
		LaunchSynergyVolley(Origin + FVector(0.f, 0.f, 20.f), Aim, 1, 0.f,
			Rules.CarbineDamagePercent * 0.01f * Profile.WeaponShotScale,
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
		constexpr float Reach = 2400.f;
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
			Rules.StaffDamagePercent * 0.01f * Profile.WeaponShotScale,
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
			Rules.ScytheDamagePercent * 0.01f * Profile.WeaponShotScale,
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
			Rules.HalberdDamagePercent * 0.01f * Profile.WeaponShotScale,
			EDuckProjectileStyle::ThornSpike, 0, EDuckAttackOrigin::Weapon, nullptr, DuckTags::Damage_Physical, 1500.f,
			[&Rules](ADuckProjectile& Shot)
			{
				Shot.ProjectileColor = FLinearColor(0.34f, 1.0f, 0.32f, 1.f);
				Shot.StunDuration = Rules.HalberdStunDuration;
				Shot.bHugGround = true;
			});
		Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast")), Origin, 0.6f, 0.8f);
		break;

	default:
		break;
	}
}

bool UDuckRelicComponent::TryLaunchReadyOrbitals(const FVector& Origin, const FVector& AimDir, AActor* PreferredTarget)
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

	const int32 LaunchCount = FMath::Clamp(ActiveOrbitals, 1, Profile.OrbitalCount);
	ActiveOrbitals = 0;
	OrbitalRechargeTimer = 0.f;
	SyncOrbitalStateToHero(false);

	LaunchSynergyVolley(
		Origin,
		AimDir,
		LaunchCount,
		LaunchCount > 1 ? 26.f : 0.f,
		Profile.OrbitalDamageScale,
		EDuckProjectileStyle::PrismOrb,
		0,
		EDuckAttackOrigin::Orbital,
		PreferredTarget,
		DuckTags::Damage_Arcane);
	return true;
}

void UDuckRelicComponent::HandleCombatEvent(FGameplayTag EventTag, const FGameplayEventData* Payload)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !BoundASC.IsValid())
	{
		return;
	}

	if (EventTag == DuckTags::Event_Combat_OnDamaged) UnhurtKills = 0;
	const double Now = GetWorld()->GetTimeSeconds();

	for (const FDuckRelicEntry& Entry : Relics.Entries)
	{
		if (!Entry.Relic || Entry.StackCount <= 0) continue;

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
			if (Proc.ProcType == EDuckRelicProcType::ThornReturn)
			{
				const auto* Attacker = Payload ? Cast<ADuckEnemyCharacter>(Payload->Instigator.Get()) : nullptr;
				if (!IsValid(Attacker) || Attacker->IsDead() || Payload->EventMagnitude <= 0.f) continue;
			}
			if (Proc.ProcType == EDuckRelicProcType::QuickStep || Proc.ProcType == EDuckRelicProcType::ReelIn)
			{
				const auto* Player = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
				const auto* Enemy = Payload ? Cast<ADuckEnemyCharacter>(Payload->Target.Get()) : nullptr;
				if (!Player || Player->IsDead() || !IsValid(Enemy)) continue;
				const double RangeSq = FVector::DistSquared(Player->GetActorLocation(), Enemy->GetActorLocation());
				if (Proc.ProcType == EDuckRelicProcType::QuickStep)
				{
					if (RangeSq > FMath::Square(Proc.Radius) || Player->GetDashCharges() >= Player->GetMaxDashCharges()) continue;
				}
				else if (RangeSq < FMath::Square(Proc.Radius) || Enemy->IsBoss() || Enemy->IsDead() ||
					!Enemy->GetDuckAttributeSet() || Enemy->GetDuckAttributeSet()->GetHealth() <= 0.f) continue;
			}
			if (Proc.ProcType == EDuckRelicProcType::AirRebound)
			{
				const auto* Player = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
				if (!Payload || !Cast<ADuckEnemyCharacter>(Payload->Target.Get()) ||
					!Player || Player->IsDead() || !Player->GetCharacterMovement()->IsFalling() ||
					Player->GetVelocity().Z >= 0.f) continue;
			}
			if (Proc.ProcType == EDuckRelicProcType::BorrowedTime || Proc.ProcType == EDuckRelicProcType::DistantBounty)
			{
				const auto* Player = Cast<ADuckPlayerCharacter>(BoundASC->GetAvatarActor());
				const auto* PS = Cast<ADuckPlayerState>(GetOwner());
				const AActor* Target = Payload ? Payload->Target.Get() : nullptr;
				if (!Player || Player->IsDead() || !PS || !PS->GetInventoryComponent() || !Target) continue;
				const double RangeSq = FVector::DistSquared(Player->GetActorLocation(), Target->GetActorLocation());
				if (Proc.ProcType == EDuckRelicProcType::DistantBounty)
				{
					if (!Target->IsA<ADuckEnemyCharacter>() || RangeSq < FMath::Square(Proc.Radius)) continue;
				}
				else if (RangeSq > FMath::Square(Proc.Radius) ||
					PS->GetInventoryComponent()->GetActiveItemCooldownRemaining() <= 0.f) continue;
			}

			const float Chance = FMath::Clamp(Proc.BaseProcChance + Proc.ChancePerExtraStack * (Entry.StackCount - 1), 0.f, 1.f);
			if (Chance > 0.f && (Chance >= 1.f || FMath::FRand() < Chance))
			{
				ProcCooldownMap.Add(CooldownKey, Now);
				ExecuteProc(Entry.Relic, Proc, Entry.StackCount, Payload);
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

	// 1. Dash-wave relics: Dash launches Crescent Waves!
	if (EventTag == DuckTags::Event_Combat_OnDodge && Profile.bHasDashTrigger)
	{
		FVector DashDir = Hero->LastDashDirection.GetSafeNormal2D();
		if (DashDir.IsNearlyZero()) DashDir = Hero->GetActorForwardVector().GetSafeNormal2D();
		const FVector Origin = Hero->GetActorLocation() + DashDir * 45.f + FVector(0.f, 0.f, 36.f);
		LaunchSynergyVolley(
			Origin,
			DashDir,
			Profile.DashCount,
			Profile.DashCount > 1 ? 14.f : 0.f,
			Profile.DashDamageScale,
			EDuckProjectileStyle::CrescentWave,
			0,
			EDuckAttackOrigin::Dash);
	}

	// 2. Aether Prism: Launch ready orbiting prisms on Secondary/Special ability use OR Crit!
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
	else if (EventTag == DuckTags::Event_Combat_OnCrit && ActiveOrbitals > 0)
	{
		AActor* CritTarget = Payload ? const_cast<AActor*>(Payload->Target.Get()) : nullptr;
		const FVector StartLoc = Hero->GetActorLocation() + FVector(0.f, 0.f, 45.f);
		const FVector AimDir = CritTarget
			? (CritTarget->GetActorLocation() - StartLoc).GetSafeNormal()
			: Hero->GetActorForwardVector();
		TryLaunchReadyOrbitals(StartLoc, AimDir, CritTarget);
	}

	// 3. Primary-wave OnHit fallback for builds that only use non-primary abilities
	if (EventTag == DuckTags::Event_Combat_OnHit && Profile.bHasWaveTrigger &&
		Payload && Payload->Target && Payload->EventMagnitude > 0.f &&
		(Now - LastPrimaryAttackWaveTime) > 3.0)
	{
		if (++WaveAttackCounter >= Profile.WaveHitsRequired)
		{
			WaveAttackCounter = 0;
			FVector UnusedMuzzle;
			const bool bIsRanged = Hero->GetWeaponMuzzleLocation(UnusedMuzzle);
			const FVector StartLoc = Hero->GetActorLocation() + FVector(0.f, 0.f, 36.f);
			const FVector Dir = (Payload->Target->GetActorLocation() - StartLoc).GetSafeNormal2D();
			const float FanHalfAngle = (Profile.WaveCount <= 1) ? 0.f : FMath::Min(38.f, 10.f * static_cast<float>(Profile.WaveCount - 1));
			LaunchSynergyVolley(
				StartLoc + Dir * 40.f,
				Dir.IsNearlyZero() ? Hero->GetActorForwardVector() : Dir,
				Profile.WaveCount,
				FanHalfAngle,
				Profile.WaveDamageScale,
				bIsRanged ? EDuckProjectileStyle::Bolt : EDuckProjectileStyle::CrescentWave,
				0,
				EDuckAttackOrigin::Proc);
		}
	}
}

void UDuckRelicComponent::ExecuteProc(
	const UDuckRelicData* Relic,
	const FDuckRelicProcDefinition& Proc,
	int32 Stacks,
	const FGameplayEventData* Payload)
{
	UDuckAbilitySystemComponent* ASC = BoundASC.Get();
	if (!ASC) return;

	AActor* Avatar = ASC->GetAvatarActor();
	ADuckCharacterBase* OwnerChar = Cast<ADuckCharacterBase>(Avatar);
	AActor* TargetActor = Payload ? const_cast<AActor*>(Payload->Target.Get()) : nullptr;
	const FVector EffectOrigin = TargetActor ? TargetActor->GetActorLocation() : (Avatar ? Avatar->GetActorLocation() : FVector::ZeroVector);
	const float Power = Proc.BaseMagnitude + Proc.MagnitudePerExtraStack * (Stacks - 1);
	const double Now = GetWorld()->GetTimeSeconds();
	const FDuckSynergyContrib Syn = Relic ? Relic->Synergy : FDuckSynergyContrib{};
	const float ExtraStacks = static_cast<float>(FMath::Max(0, Stacks - 1));

	switch (Proc.ProcType)
	{
	case EDuckRelicProcType::ImpactLaunch:
	case EDuckRelicProcType::ShardBurst:
	{
		if (!OwnerChar || OwnerChar->IsDead()) break;
		const FVector Origin = OwnerChar->GetActorLocation();
		const bool bLaunch = Proc.ProcType == EDuckRelicProcType::ImpactLaunch;
		OwnerChar->MulticastSpawnVfx(Origin, Proc.VfxColor, 20.f, Proc.Radius, 0.36f, EDuckVfxShape::ShockwaveRing);
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || FVector::DistSquared(Origin, It->GetActorLocation()) > FMath::Square(Proc.Radius)) continue;
			if (bLaunch)
			{
				if (!It->IsBoss()) It->LaunchCharacter(FVector::UpVector * Power, false, true);
			}
			else
			{
				ASC->ApplyDamageToTarget(*It, 0.f, Power, DuckTags::Damage_Frost, 0.f, Avatar, nullptr);
			}
		}

		// Synergy radial volleys for MeteorBoot (ground-hugging Shockwave Crescents) and ShardUrchin (Crystal Shards)
		if (Syn.TriggerVolleyCount > 0)
		{
			const int32 MaxCap = bLaunch ? 8 : 12;
			const int32 VolleyCount = FMath::Clamp(
				FMath::FloorToInt(static_cast<float>(Syn.TriggerVolleyCount) + ExtraStacks * Syn.TriggerVolleyPerExtraStack),
				1,
				MaxCap);
			if (bLaunch)
			{
				const FVector FeetLoc = OwnerChar->GetCharacterMovement()
					? (OwnerChar->GetCharacterMovement()->GetActorFeetLocation() + FVector(0.f, 0.f, 28.f))
					: (Origin - FVector(0.f, 0.f, 55.f));
				const float WaveDmg = Syn.TriggerDamage > 0.f
					? Syn.TriggerDamage + Syn.DamagePerExtraStack * ExtraStacks
					: 0.85f + 0.30f * ExtraStacks;
				LaunchSynergyVolley(
					FeetLoc,
					OwnerChar->GetActorForwardVector().GetSafeNormal2D(),
					VolleyCount,
					180.f,
					WaveDmg,
					EDuckProjectileStyle::CrescentWave,
					0,
					EDuckAttackOrigin::Proc);
			}
			else
			{
				LaunchSynergyVolley(
					Origin + FVector(0.f, 0.f, 36.f),
					OwnerChar->GetActorForwardVector().GetSafeNormal2D(),
					VolleyCount,
					180.f,
					Power * 0.55f,
					EDuckProjectileStyle::CrystalShard,
					0,
					EDuckAttackOrigin::Barrier);
			}
		}
		break;
	}
	case EDuckRelicProcType::HoneyHeal:
	{
		const auto* Stats = ASC->GetSet<UDuckAttributeSet>();
		if (!OwnerChar || !Stats || Stats->GetHealth() <= 0.f || Stats->GetHealth() >= Stats->GetMaxHealth()) break;
		const float Heal = (Stats->GetMaxHealth() - Stats->GetHealth()) * FMath::Clamp(Power, 0.f, 1.f);
		ASC->ApplyHealToSelf(Heal);
		OwnerChar->MulticastSpawnBeam(EffectOrigin, OwnerChar->GetActorLocation(), Proc.VfxColor, 15.f, 0.35f);
		break;
	}
	case EDuckRelicProcType::RearStrike:
	{
		if (!OwnerChar || OwnerChar->IsDead() || !TargetActor) break;
		const int32 VolleyCount = FMath::Clamp(
			FMath::FloorToInt(static_cast<float>(FMath::Max(1, Syn.TriggerVolleyCount)) + ExtraStacks * Syn.TriggerVolleyPerExtraStack),
			1,
			6);
		const FVector StartLoc = OwnerChar->GetActorLocation() + FVector(0.f, 0.f, 36.f);
		const FVector Dir = (TargetActor->GetActorLocation() - StartLoc).GetSafeNormal2D();
		LaunchSynergyVolley(
			StartLoc + Dir * 32.f,
			Dir.IsNearlyZero() ? OwnerChar->GetActorForwardVector() : Dir,
			VolleyCount,
			VolleyCount > 1 ? 16.f : 0.f,
			Power,
			EDuckProjectileStyle::CrescentWave,
			0,
			EDuckAttackOrigin::Proc,
			TargetActor);
		break;
	}
	case EDuckRelicProcType::CleanStreak:
	{
		auto* PS = Cast<ADuckPlayerState>(GetOwner());
		if (!PS || !PS->GetInventoryComponent() || !OwnerChar || OwnerChar->IsDead() ||
			!Cast<ADuckEnemyCharacter>(TargetActor)) break;
		if (++UnhurtKills < DuckBalance::RelicRules().AbacusKills) break;
		UnhurtKills = 0;
		PS->GetInventoryComponent()->AddGold(FMath::RoundToInt(Power));
		OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 15.f, 100.f, 0.32f, EDuckVfxShape::PillarBeam);
		break;
	}
	case EDuckRelicProcType::WindSweep:
	{
		if (!OwnerChar || OwnerChar->IsDead()) break;
		const FVector Origin = OwnerChar->GetActorLocation();
		for (TActorIterator<ADuckProjectile> It(GetWorld()); It; ++It)
		{
			if (It->bFriendlyToPlayers || Cast<ADuckBossPylon>(It->GetOwner()) ||
				FVector::DistSquared(Origin, It->GetActorLocation()) > FMath::Square(Power)) continue;
			It->Destroy();
		}
		OwnerChar->MulticastSpawnVfx(Origin, Proc.VfxColor, 12.f, Power, 0.24f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckRelicProcType::LastGleam:
	{
		if (!OwnerChar || OwnerChar->IsDead()) break;
		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, Power, 1.f);
		OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 35.f, 120.f, Power, EDuckVfxShape::PillarBeam);
		break;
	}
	case EDuckRelicProcType::QuickStep:
	{
		auto* Player = CastChecked<ADuckPlayerCharacter>(Avatar);
		Player->AdvanceDashRecharge(Power);
		Player->MulticastSpawnBeam(EffectOrigin, Player->GetActorLocation(), Proc.VfxColor, 12.f, 0.2f);
		break;
	}
	case EDuckRelicProcType::ReelIn:
	{
		const FVector Origin = OwnerChar->GetActorLocation();
		CastChecked<ADuckEnemyCharacter>(TargetActor)->LaunchCharacter(
			(Origin - EffectOrigin).GetSafeNormal2D() * Power + FVector(0, 0, 250), true, true);
		OwnerChar->MulticastSpawnBeam(Origin, EffectOrigin, Proc.VfxColor, 18.f, 0.36f);
		break;
	}
	case EDuckRelicProcType::ThornReturn:
	{
		if (!OwnerChar || OwnerChar->IsDead() || !Payload) break;
		AActor* Attacker = const_cast<AActor*>(Payload->Instigator.Get());
		OwnerChar->MulticastSpawnBeam(OwnerChar->GetActorLocation(), Attacker->GetActorLocation(), Proc.VfxColor, 14.f, 0.22f);
		ASC->ApplyDamageToTarget(Attacker, Payload->EventMagnitude * Power, 0.f, DuckTags::Damage_Arcane, 0.f, Avatar, nullptr);
		break;
	}
	case EDuckRelicProcType::Undertow:
	{
		if (!OwnerChar || OwnerChar->IsDead()) break;
		const FVector Origin = OwnerChar->GetActorLocation();
		OwnerChar->MulticastSpawnVfx(Origin, Proc.VfxColor, 15.f, Proc.Radius, 0.36f, EDuckVfxShape::ShockwaveRing);
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || It->IsBoss() || !It->GetDuckASC() ||
				FVector::DistSquared(Origin, It->GetActorLocation()) > FMath::Square(Proc.Radius)) continue;
			It->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned, Power, 0.1f);
			OwnerChar->MulticastSpawnVfx(It->GetActorLocation(), Proc.VfxColor, 10.f, 95.f, 0.35f, EDuckVfxShape::PillarBeam);
		}
		break;
	}
	case EDuckRelicProcType::DistantBounty:
	case EDuckRelicProcType::BorrowedTime:
	{
		auto* PS = Cast<ADuckPlayerState>(GetOwner());
		auto* Inv = PS ? PS->GetInventoryComponent() : nullptr;
		if (!Inv || !OwnerChar) break;
		if (Proc.ProcType == EDuckRelicProcType::DistantBounty)
		{
			Inv->AddGold(FMath::RoundToInt(Power));
		}
		else
		{
			// Preserve ongoing equipment effects even when the refund finishes the cooldown.
			Inv->ActiveItemReadyTime -= FMath::Min(Power, Inv->GetActiveItemCooldownRemaining());
			Inv->OnInventoryChanged.Broadcast();
		}
		OwnerChar->MulticastSpawnBeam(EffectOrigin, OwnerChar->GetActorLocation(), Proc.VfxColor, 9.f, 0.28f);
		break;
	}
	case EDuckRelicProcType::AirRebound:
	{
		if (!OwnerChar) break;
		OwnerChar->LaunchCharacter(FVector::UpVector * DuckBalance::RelicRules().KiteLaunchSpeed, false, true);
		const int32 DiveCount = FMath::Clamp(
			FMath::FloorToInt(static_cast<float>(FMath::Max(1, Syn.TriggerVolleyCount)) + ExtraStacks * Syn.TriggerVolleyPerExtraStack),
			1,
			5);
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
		if (!CoilAnchor.IsValid() || CoilAnchor.Get() == TargetActor || Now > CoilExpires)
		{
			CoilAnchor = TargetActor;
			CoilExpires = Now + Proc.Duration;
			OwnerChar->MulticastSpawnVfx(EffectOrigin, Proc.VfxColor, 14.f, 80.f, 0.22f, EDuckVfxShape::ShockwaveRing);
			break;
		}

		const FVector Start = CoilAnchor->GetActorLocation();
		CoilAnchor.Reset();
		OwnerChar->MulticastSpawnLightningArc(Start + FVector(0.f, 0.f, 45.f), EffectOrigin + FVector(0.f, 0.f, 45.f), Proc.VfxColor, 18.f, 0.36f);

		// Strike the entire chord once, including its endpoints and any active pylons.
		auto Discharge = [&](AActor* Candidate)
		{
			if (FMath::PointDistToSegmentSquared(Candidate->GetActorLocation(), Start, EffectOrigin) <= FMath::Square(Proc.Radius))
			{
				ASC->ApplyDamageToTarget(Candidate, 0.f, Power, DuckTags::Damage_Lightning, 0.f, Avatar, nullptr);
			}
		};
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->IsDead()) Discharge(*It);
		}
		for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
		{
			if (It->IsPylonActive()) Discharge(*It);
		}
		break;
	}

	case EDuckRelicProcType::ExplosiveNova:
	{
		if (!OwnerChar || !TargetActor) break;
		const bool bImplode = Relic->RelicId == TEXT("EmberCore");
		if (Relic->RelicId == TEXT("SunfireLantern"))
		{
			if (LanternTarget.Get() != TargetActor || Now > LanternExpires)
			{
				LanternTarget = TargetActor;
				LanternHits = 0;
				LanternExpires = Now + Proc.Duration;
			}
			if (++LanternHits < DuckBalance::RelicRules().LanternHits)
			{
				OwnerChar->MulticastSpawnVfx(EffectOrigin, Proc.VfxColor, 12.f, 55.f * LanternHits, 0.24f, EDuckVfxShape::ShockwaveRing);
				break;
			}
			LanternTarget.Reset();
			LanternHits = 0;
		}

		// Zero proc coefficient suppresses hits, but a lethal burst still emits OnKill.
		TGuardValue<bool> Guard(bResolvingNova, true);
		OwnerChar->MulticastSpawnVfx(EffectOrigin, Proc.VfxColor, bImplode ? Proc.Radius : 20.f,
			bImplode ? 20.f : Proc.Radius, 0.38f, EDuckVfxShape::ShockwaveRing);
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || (bImplode && *It == TargetActor)) continue;
			const FVector Delta = EffectOrigin - It->GetActorLocation();
			if (Delta.SizeSquared() > FMath::Square(Proc.Radius)) continue;
			if (bImplode && !It->IsBoss())
			{
				It->LaunchCharacter(Delta.GetSafeNormal2D() * FMath::Min(1350., Delta.Size2D() * 2.5) + FVector(0, 0, 230), true, true);
			}
			ASC->ApplyDamageToTarget(*It, 0.f, Power, DuckTags::Damage_Fire, 0.f, Avatar, nullptr);
		}
		for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
		{
			if (It->IsPylonActive() && FVector::DistSquared(It->GetActorLocation(), EffectOrigin) <= FMath::Square(Proc.Radius))
			{
				ASC->ApplyDamageToTarget(*It, 0.f, Power, DuckTags::Damage_Fire, 0.f, Avatar, nullptr);
			}
		}

		// EmberCore kill implosion also scatters fire sparks!
		if (bImplode && Syn.TriggerVolleyCount > 0)
		{
			const int32 SparkCount = FMath::Clamp(
				FMath::FloorToInt(static_cast<float>(Syn.TriggerVolleyCount) + ExtraStacks * Syn.TriggerVolleyPerExtraStack),
				1,
				6);
			const float SparkDmg = Syn.TriggerDamage > 0.f
				? Syn.TriggerDamage + Syn.DamagePerExtraStack * ExtraStacks
				: 0.75f + 0.25f * ExtraStacks;
			LaunchSynergyVolley(
				EffectOrigin + FVector(0.f, 0.f, 42.f),
				OwnerChar->GetActorForwardVector().GetSafeNormal2D(),
				SparkCount,
				180.f,
				SparkDmg,
				EDuckProjectileStyle::Bolt,
				1,
				EDuckAttackOrigin::Kill,
				TargetActor,
				DuckTags::Damage_Fire);
		}
		break;
	}

	case EDuckRelicProcType::VampiricHeal:
	{
		const bool bFang = Relic && Relic->RelicId == TEXT("CrimsonFang");
		if (bFang && (!Payload || !Payload->InstigatorTags.HasTagExact(DuckTags::Damage_HeavyHit) ||
			!OwnerChar || OwnerChar->IsDead())) break;
		const auto* Stats = ASC->GetSet<UDuckAttributeSet>();
		const float HealAmt = Power
			+ (Stats ? Stats->GetMaxHealth() * Proc.HealMaxHealthFractionPerStack * Stacks : 0.f);
		ASC->ApplyHealToSelf(HealAmt);
		if (OwnerChar)
		{
			OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 15.f, 95.f, 0.28f, EDuckVfxShape::SphereBurst);
		}

		// Soul Chalice co-op synergy: also heal nearby living teammates!
		if (Relic && Relic->RelicId == FName(TEXT("SoulChalice")) && OwnerChar && GetWorld())
		{
			const float AllyHeal = HealAmt * DuckBalance::RelicRules().ChaliceAllyHealPercent / 100.f;
			const FVector MyLoc = OwnerChar->GetActorLocation();
			for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
			{
				ADuckPlayerCharacter* Ally = *It;
				if (!Ally || Ally == OwnerChar || Ally->IsDead()) continue;
				if (AllyHeal > 0.f && FVector::DistSquared(MyLoc, Ally->GetActorLocation()) <= FMath::Square(Proc.Radius))
				{
					if (UDuckAbilitySystemComponent* AllyASC = Ally->GetDuckASC())
					{
						AllyASC->ApplyHealToSelf(AllyHeal);
						Ally->MulticastDamageNumber(Ally->GetActorLocation() + FVector(0.f, 0.f, 80.f), AllyHeal, false, true);
						OwnerChar->MulticastSpawnBeam(MyLoc + FVector(0.f, 0.f, 70.f), Ally->GetActorLocation() + FVector(0.f, 0.f, 70.f), FLinearColor(0.24f, 1.0f, 0.52f, 1.f), 10.f, 0.30f);
					}
				}
			}
		}
		break;
	}

	case EDuckRelicProcType::TempFrenzyBuff:
	{
		ASC->ApplyStatBonusesEffect(Proc.TempBuffStats, 1.0f + 0.35f * (Stacks - 1), Proc.Duration);
		if (OwnerChar)
		{
			OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 20.f, 130.f, 0.3f, EDuckVfxShape::ShockwaveRing);
		}
		break;
	}

	case EDuckRelicProcType::HomingMissiles:
	{
		if (!Avatar) break;
		const auto& Rules = DuckBalance::RelicRules();
		const int32 Count = static_cast<int32>(FMath::Min<int64>(Rules.QuiverMaxBolts,
			Rules.QuiverBolts + int64(Stacks - 1) * Rules.QuiverBoltsPerExtraStack));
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
		if (ADuckHazardZone* Zone = GetWorld()->SpawnActor<ADuckHazardZone>(EffectOrigin, FRotator::ZeroRotator, Params))
		{
			Zone->ConfigureHazard(
				Avatar,
				Proc.Radius,
				0.2f,
				Proc.Duration,
				Power,
				false,
				true,
				Proc.VfxColor,
				DuckTags::Damage_Frost,
				true);
		}
		break;
	}

	case EDuckRelicProcType::GrantBarrier:
	{
		ASC->GrantTemporaryShield(Power);
		if (OwnerChar && Relic->RelicId == TEXT("LotusWard"))
		{
			const FVector Center = OwnerChar->GetActorLocation();
			OwnerChar->MulticastSpawnVfx(Center, Proc.VfxColor, 20.f, Proc.Radius, 0.38f, EDuckVfxShape::ShockwaveRing);
			for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
			{
				if (*It == OwnerChar || It->IsDead() || FVector::DistSquared(Center, It->GetActorLocation()) > FMath::Square(Proc.Radius)) continue;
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
				if (Delta.SizeSquared() <= FMath::Square(Proc.Radius))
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
