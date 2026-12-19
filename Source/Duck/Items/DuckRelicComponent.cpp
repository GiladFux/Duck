#include "Items/DuckRelicComponent.h"
#include "GameplayEffectAggregator.h"
#include "Items/DuckRelicData.h"
#include "Items/DuckInventoryComponent.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckBalance.h"
#include "GameFramework/CharacterMovementComponent.h"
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

UDuckRelicComponent::UDuckRelicComponent()
{
	SetIsReplicatedByDefault(true);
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
	}
}

void UDuckRelicComponent::AddRelic(UDuckRelicData* Relic, int32 Count)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Relic || Count <= 0)
	{
		return;
	}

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
	ProcCooldownMap.Empty();
	CoilAnchor.Reset();
	LanternTarget.Reset();
	LanternHits = 0;
	UnhurtKills = 0;
	Relics.Entries.Empty();
	Relics.MarkArrayDirty();
	OnRelicsChanged.Broadcast();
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
		OwnerChar->MulticastSpawnVfx(EffectOrigin, Proc.VfxColor, 14.f, 105.f, 0.24f, EDuckVfxShape::SphereBurst);
		ASC->ApplyDamageToTarget(TargetActor, 0.f, Power, DuckTags::Damage_Physical, 0.f, Avatar, nullptr);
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
		// OnHit also fires on a lethal strike, before the original kill is credited.
		auto* Enemy = Cast<ADuckEnemyCharacter>(TargetActor);
		if (IsValid(Enemy) && !Enemy->IsDead() && Enemy->GetDuckAttributeSet() && Enemy->GetDuckAttributeSet()->GetHealth() > 0.f)
		{
			ASC->ApplyDamageToTarget(Enemy, 0.f, Power, DuckTags::Damage_Physical, 0.f, Avatar, nullptr);
		}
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
		OwnerChar->MulticastSpawnBeam(Start, EffectOrigin, Proc.VfxColor, 28.f, 0.36f);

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
		const FVector MyLoc = Avatar->GetActorLocation();
		for (int32 i = 0; i < Count; ++i)
		{
			AActor* HomingTarget = TargetActor;
			const ADuckEnemyCharacter* TargetEnemy = Cast<ADuckEnemyCharacter>(HomingTarget);
			const ADuckBossPylon* TargetPylon = Cast<ADuckBossPylon>(HomingTarget);
			const bool bTargetInvalid = !HomingTarget || HomingTarget == Avatar
				|| (TargetEnemy && (TargetEnemy->IsDead() || (TargetEnemy->GetDuckASC() && TargetEnemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable))))
				|| (TargetPylon && !TargetPylon->IsPylonActive());

			if (bTargetInvalid)
			{
				HomingTarget = nullptr;
				float BestDistSq = 2800.f * 2800.f;

				// Prefer active boss pylons so homing missiles help shatter barriers!
				for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
				{
					ADuckBossPylon* Pylon = *It;
					if (!Pylon || !Pylon->IsPylonActive()) continue;
					const float DistSq = FVector::DistSquared(MyLoc, Pylon->GetActorLocation());
					if (DistSq < BestDistSq)
					{
						BestDistSq = DistSq;
						HomingTarget = Pylon;
					}
				}

				if (!HomingTarget)
				{
					BestDistSq = 2800.f * 2800.f;
					for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
					{
						ADuckEnemyCharacter* Enemy = *It;
						if (!Enemy || Enemy->IsDead()) continue;
						if (Enemy->GetDuckASC() && Enemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable)) continue;
						const float DistSq = FVector::DistSquared(MyLoc, Enemy->GetActorLocation());
						if (DistSq < BestDistSq)
						{
							BestDistSq = DistSq;
							HomingTarget = Enemy;
						}
					}
				}
			}

			const FVector SpawnLoc = Avatar->GetActorLocation() + FVector(0.f, 0.f, 110.f) + FMath::VRand() * 45.f;
			const FRotator SpawnRot = FRotator(25.f, Avatar->GetActorRotation().Yaw + (i - Count * 0.5f) * 35.f, 0.f);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ADuckProjectile* Missile = GetWorld()->SpawnActor<ADuckProjectile>(SpawnLoc, SpawnRot, Params))
			{
				Missile->ConfigureProjectile(
					Avatar,
					0.f,
					Power,
					1950.f,
					Proc.VfxColor,
					true,
					DuckTags::Damage_Arcane,
					0.0f,
					0,
					110.f,
					HomingTarget);
			}
		}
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
