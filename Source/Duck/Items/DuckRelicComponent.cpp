#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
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
			DuckTags::Event_Combat_OnAbilityUsed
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
				if (Now - *LastTime < Proc.InternalCooldown)
				{
					continue;
				}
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
			if (++LanternHits < 3)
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
		const float HealAmt = Power * 12.f;
		ASC->ApplyHealToSelf(HealAmt);
		if (OwnerChar)
		{
			OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 15.f, 95.f, 0.28f, EDuckVfxShape::SphereBurst);
		}

		// Soul Chalice co-op synergy: also heal nearby living teammates!
		if (Relic && Relic->RelicId == FName(TEXT("SoulChalice")) && OwnerChar && GetWorld())
		{
			const float AllyHeal = HealAmt * 0.75f;
			const FVector MyLoc = OwnerChar->GetActorLocation();
			for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
			{
				ADuckPlayerCharacter* Ally = *It;
				if (!Ally || Ally == OwnerChar || Ally->IsDead()) continue;
				if (FVector::Dist(MyLoc, Ally->GetActorLocation()) <= 1600.f)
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
		const int32 Count = FMath::Clamp(1 + Stacks, 1, 5);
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
				Power * 18.f,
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
		ASC->GrantTemporaryShield(Power * 22.f);
		if (OwnerChar && Relic->RelicId == TEXT("LotusWard"))
		{
			const FVector Center = OwnerChar->GetActorLocation();
			OwnerChar->MulticastSpawnVfx(Center, Proc.VfxColor, 20.f, Proc.Radius, 0.38f, EDuckVfxShape::ShockwaveRing);
			for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
			{
				if (*It == OwnerChar || It->IsDead() || FVector::DistSquared(Center, It->GetActorLocation()) > FMath::Square(Proc.Radius)) continue;
				if (UDuckAbilitySystemComponent* AllyASC = It->GetDuckASC())
				{
					AllyASC->GrantTemporaryShield(Power * 22.f);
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
