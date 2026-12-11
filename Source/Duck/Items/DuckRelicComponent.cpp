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
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"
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
			if (Proc.ProcType == EDuckRelicProcType::None || Proc.TriggerEventTag != EventTag)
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
			if (FMath::FRand() <= Chance)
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

	switch (Proc.ProcType)
	{
	case EDuckRelicProcType::ChainLightning:
	{
		const int32 MaxBounces = FMath::Clamp(2 + Stacks, 2, 8);
		TSet<AActor*> Visited;
		if (TargetActor) Visited.Add(TargetActor);

		FVector PrevPos = EffectOrigin + FVector(0.f, 0.f, 60.f);
		for (int32 Bounce = 0; Bounce < MaxBounces; ++Bounce)
		{
			AActor* BestNext = nullptr;
			float BestDistSq = Proc.Radius * Proc.Radius;
			for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
			{
				ADuckEnemyCharacter* Enemy = *It;
				if (!Enemy || Enemy->IsDead() || Visited.Contains(Enemy)) continue;
				const float DistSq = FVector::DistSquared(PrevPos, Enemy->GetActorLocation());
				if (DistSq < BestDistSq)
				{
					BestDistSq = DistSq;
					BestNext = Enemy;
				}
			}

			if (!BestNext) break;
			Visited.Add(BestNext);
			const FVector NextPos = BestNext->GetActorLocation() + FVector(0.f, 0.f, 60.f);
			ASC->ApplyDamageToTarget(BestNext, 0.f, Power, DuckTags::Damage_Lightning, 0.0f, Avatar, nullptr);
			if (OwnerChar)
			{
				OwnerChar->MulticastSpawnBeam(PrevPos, NextPos, Proc.VfxColor, 14.f, 0.22f);
			}
			PrevPos = NextPos;
		}
		break;
	}

	case EDuckRelicProcType::ExplosiveNova:
	{
		if (OwnerChar)
		{
			OwnerChar->MulticastSpawnVfx(EffectOrigin + FVector(0.f, 0.f, 25.f), Proc.VfxColor, 20.f, Proc.Radius, 0.38f, EDuckVfxShape::ShockwaveRing);
		}
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QParams;
		QParams.AddIgnoredActor(Avatar);
		if (GetWorld()->OverlapMultiByChannel(Overlaps, EffectOrigin, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Proc.Radius), QParams))
		{
			TSet<AActor*> HitSet;
			for (const FOverlapResult& Res : Overlaps)
			{
				AActor* Candidate = Res.GetActor();
				if (!Candidate || HitSet.Contains(Candidate)) continue;
				if (!Candidate->IsA<ADuckEnemyCharacter>() && !Candidate->IsA<ADuckBossPylon>()) continue;
				HitSet.Add(Candidate);
				ASC->ApplyDamageToTarget(Candidate, 0.f, Power, DuckTags::Damage_Fire, 0.0f, Avatar, nullptr);
			}
		}
		break;
	}

	case EDuckRelicProcType::VampiricHeal:
	{
		ASC->ApplyHealToSelf(Power * 12.f);
		if (OwnerChar)
		{
			OwnerChar->MulticastSpawnVfx(OwnerChar->GetActorLocation(), Proc.VfxColor, 15.f, 95.f, 0.28f, EDuckVfxShape::SphereBurst);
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
		for (int32 i = 0; i < Count; ++i)
		{
			AActor* HomingTarget = TargetActor;
			if (!HomingTarget || HomingTarget == Avatar)
			{
				for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
				{
					if (*It && !(*It)->IsDead())
					{
						HomingTarget = *It;
						break;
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
