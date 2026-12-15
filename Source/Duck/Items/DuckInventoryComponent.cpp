#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "Core/DuckContentRegistry.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Character.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"

UDuckInventoryComponent::UDuckInventoryComponent()
{
	SetIsReplicatedByDefault(true);
}

void UDuckInventoryComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FirestormTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}

void UDuckInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDuckInventoryComponent, ActiveItem);
	DOREPLIFETIME(UDuckInventoryComponent, ActiveItemReadyTime);
	DOREPLIFETIME(UDuckInventoryComponent, EquippedWeaponId);
	DOREPLIFETIME(UDuckInventoryComponent, WeaponUpgradeLevel);
	DOREPLIFETIME(UDuckInventoryComponent, Gold);
	DOREPLIFETIME(UDuckInventoryComponent, RiftShards);
}

void UDuckInventoryComponent::OnRep_EquippedWeapon()
{
	EquippedWeapon = nullptr;
	if (const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(this))
	{
		for (UDuckItemData* Candidate : Registry->GetAllItems())
		{
			if (Candidate && Candidate->ItemId == EquippedWeaponId)
			{
				EquippedWeapon = Candidate;
				break;
			}
		}
	}
	OnRep_InventoryData();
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

void UDuckInventoryComponent::ResetActiveItemCooldown()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	ActiveItemReadyTime = 0.0;
	FirestormRemainingTicks = 0;
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(FirestormTimerHandle);
	}
	OnInventoryChanged.Broadcast();
}

void UDuckInventoryComponent::ResetForNewRun()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	Gold = 60;
	RiftShards = 1;
	WeaponUpgradeLevel = 0;
	ActiveItem = nullptr;
	ResetActiveItemCooldown();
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

	if (ActiveItem->ActiveEffect != EDuckActiveItemEffect::StandardBuff)
	{
		return true;
	}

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

	ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(ASC->GetAvatarActor());
	UWorld* World = GetWorld();
	const float Magnitude = ActiveItem->ActiveEffectMagnitude;

	switch (ActiveItem->ActiveEffect)
	{
	case EDuckActiveItemEffect::StormcallerBolts:
	{
		if (PlayerChar && World)
		{
			const FVector Origin = PlayerChar->GetActorLocation();
			const float Radius = FMath::Max(400.f, ActiveItem->ActiveEffectRadius > 0.f ? ActiveItem->ActiveEffectRadius : 1200.f);
			const float RadiusSq = Radius * Radius;

			struct FTargetDist { AActor* Actor; float DistSq; };
			TArray<FTargetDist> Candidates;

			for (TActorIterator<ADuckBossPylon> It(World); It; ++It)
			{
				ADuckBossPylon* Pylon = *It;
				if (!Pylon || !Pylon->IsPylonActive()) continue;
				const float DistSq = FVector::DistSquared(Origin, Pylon->GetActorLocation());
				if (DistSq <= RadiusSq)
				{
					Candidates.Add({ Pylon, DistSq });
				}
			}
			for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
			{
				ADuckEnemyCharacter* Enemy = *It;
				if (!Enemy || Enemy->IsDead()) continue;
				const float DistSq = FVector::DistSquared(Origin, Enemy->GetActorLocation());
				if (DistSq <= RadiusSq)
				{
					Candidates.Add({ Enemy, DistSq });
				}
			}

			Candidates.Sort([](const FTargetDist& A, const FTargetDist& B) { return A.DistSq < B.DistSq; });
			const int32 MaxStrikes = FMath::Min(5, Candidates.Num());
			const FLinearColor StormCol(0.28f, 0.90f, 1.0f, 1.f);

			PlayerChar->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.40f, StormCol);
			PlayerChar->MulticastSpawnVfx(Origin, StormCol, 30.f, 340.f, 0.38f, EDuckVfxShape::ShockwaveRing);

			for (int32 i = 0; i < MaxStrikes; ++i)
			{
				AActor* Target = Candidates[i].Actor;
				if (!Target) continue;
				const FVector TargetLoc = Target->GetActorLocation();
				PlayerChar->MulticastSpawnBeam(TargetLoc + FVector(0.f, 0.f, 1500.f), TargetLoc + FVector(0.f, 0.f, 40.f), StormCol, 28.f, 0.36f);
				PlayerChar->MulticastSpawnNiagara(TargetLoc + FVector(0.f, 0.f, 40.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.15f);
				ASC->ApplyDamageToTarget(Target, 0.f, Magnitude, DuckTags::Damage_Lightning, 0.75f, PlayerChar, nullptr);

				// Brief stagger on non-boss enemies
				if (ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target))
				{
					if (!Enemy->IsBoss() && Enemy->GetDuckASC())
					{
						Enemy->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned, 0.85f, 0.1f);
					}
				}
			}

			if (UDuckCombatJuiceComponent* Juice = PlayerChar->GetCombatJuice())
			{
				Juice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact"), Origin, 1.0f, 1.04f, 0.05f);
			}
			PlayerChar->ClientPunchCamera(FVector::DownVector, 14.f, 0.16f, -2.5f);
		}
		break;
	}

	case EDuckActiveItemEffect::JadeAegisMirror:
	{
		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 3.0f, 1.0f);
		ASC->GrantTemporaryShield(Magnitude);

		if (PlayerChar && World)
		{
			const FVector Origin = PlayerChar->GetActorLocation();
			const float WaveRadius = FMath::Max(320.f, ActiveItem->ActiveEffectRadius > 0.f ? ActiveItem->ActiveEffectRadius : 520.f);
			const FLinearColor JadeCol(0.18f, 0.96f, 0.62f, 1.f);

			PlayerChar->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.38f, JadeCol);
			PlayerChar->MulticastSpawnVfx(Origin, JadeCol, 35.f, WaveRadius, 0.44f, EDuckVfxShape::ShockwaveRing);
			PlayerChar->MulticastSpawnNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), 1.35f);

			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(PlayerChar);
			if (World->OverlapMultiByChannel(Overlaps, Origin, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(WaveRadius), QParams))
			{
				TSet<AActor*> HitSet;
				for (const FOverlapResult& Res : Overlaps)
				{
					AActor* Target = Res.GetActor();
					if (!Target || HitSet.Contains(Target)) continue;
					const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
					if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

					HitSet.Add(Target);
					ASC->ApplyDamageToTarget(Target, 0.f, 1.2f, DuckTags::Damage_Arcane, 0.5f, PlayerChar, nullptr);
					if (ACharacter* TargetChar = Cast<ACharacter>(Target))
					{
						const FVector PushDir = (Target->GetActorLocation() - Origin).GetSafeNormal2D();
						TargetChar->LaunchCharacter(PushDir * 820.f + FVector(0.f, 0.f, 260.f), false, false);
					}
				}
			}
			PlayerChar->ClientPunchCamera(FVector::DownVector, 15.f, 0.16f, 3.0f);
		}
		break;
	}

	case EDuckActiveItemEffect::GalewingSurge:
	{
		if (PlayerChar)
		{
			PlayerChar->RefillDashCharges();
			const FVector Fwd = PlayerChar->GetActorForwardVector().GetSafeNormal2D();
			PlayerChar->LaunchCharacter(Fwd * 950.f + FVector(0.f, 0.f, 420.f), false, true);

			const FLinearColor GaleCol(0.40f, 1.0f, 0.85f, 1.f);
			PlayerChar->MulticastPlayAnimAction(EDuckAnimAction::DashRoll, 0.34f, GaleCol);
			PlayerChar->MulticastSpawnNiagara(PlayerChar->GetActorLocation(), Fwd.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.35f);
			PlayerChar->MulticastSpawnVfx(PlayerChar->GetActorLocation(), GaleCol, 24.f, 260.f, 0.38f, EDuckVfxShape::ShockwaveRing);
			PlayerChar->ClientPunchCamera(-Fwd, 12.f, 0.14f, 6.0f);
		}

		FDuckStatBonus GaleBuff;
		float BaseSpeed = 640.f;
		if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
		{
			BaseSpeed = AS->GetMoveSpeed();
		}
		GaleBuff.MoveSpeed = BaseSpeed * Magnitude;
		GaleBuff.BonusJumps = 2.f;
		ASC->ApplyStatBonusesEffect(GaleBuff, 1.0f, 8.0f);
		break;
	}

	case EDuckActiveItemEffect::CinderFirestorm:
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(FirestormTimerHandle);
			FirestormRadius = FMath::Max(320.f, ActiveItem->ActiveEffectRadius > 0.f ? ActiveItem->ActiveEffectRadius : 480.f);
			FirestormRemainingTicks = 12; // 6.0s total ticking every 0.5s
			TriggerFirestormPulse(Magnitude);
			if (FirestormRemainingTicks > 0)
			{
				const FTimerDelegate Pulse = FTimerDelegate::CreateUObject(this, &UDuckInventoryComponent::TriggerFirestormPulse, Magnitude);
				World->GetTimerManager().SetTimer(FirestormTimerHandle, Pulse, 0.50f, true);
			}
		}
		break;
	}

	case EDuckActiveItemEffect::StandardBuff:
	default:
		break;
	}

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

void UDuckInventoryComponent::TriggerFirestormPulse(float FirestormAttackMultiplier)
{
	UWorld* World = GetWorld();
	UDuckAbilitySystemComponent* ASC = GetOwnerASC();
	ADuckPlayerCharacter* PlayerChar = ASC ? Cast<ADuckPlayerCharacter>(ASC->GetAvatarActor()) : nullptr;

	if (!World || !ASC || !PlayerChar || PlayerChar->IsDead() || FirestormRemainingTicks <= 0)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(FirestormTimerHandle);
		}
		FirestormRemainingTicks = 0;
		return;
	}

	FirestormRemainingTicks--;
	const FVector Origin = PlayerChar->GetActorLocation();
	const FLinearColor SolarCol(1.0f, 0.42f, 0.08f, 1.f);

	PlayerChar->MulticastSpawnVfx(Origin, SolarCol, 32.f, FirestormRadius, 0.42f, EDuckVfxShape::ShockwaveRing);
	const bool bBigBurst = (FirestormRemainingTicks % 3 == 0);
	PlayerChar->MulticastSpawnNiagara(
		Origin + FVector(0.f, 0.f, 20.f),
		FRotator::ZeroRotator,
		FName(bBigBurst ? TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact") : TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")),
		bBigBurst ? 0.95f : 1.15f);

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QParams;
	QParams.AddIgnoredActor(PlayerChar);
	if (World->OverlapMultiByChannel(Overlaps, Origin, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(FirestormRadius), QParams))
	{
		TSet<AActor*> HitSet;
		for (const FOverlapResult& Res : Overlaps)
		{
			AActor* Target = Res.GetActor();
			if (!Target || HitSet.Contains(Target)) continue;
			const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
			if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

			HitSet.Add(Target);
			ASC->ApplyDamageToTarget(Target, 0.f, FirestormAttackMultiplier, DuckTags::Damage_Fire, 0.35f, PlayerChar, nullptr);
		}
	}

	if (FirestormRemainingTicks <= 0)
	{
		World->GetTimerManager().ClearTimer(FirestormTimerHandle);
	}
}

void UDuckInventoryComponent::EquipWeaponDirect(UDuckItemData* Weapon, int32 InUpgradeLevel)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	EquippedWeapon = Weapon;
	EquippedWeaponId = Weapon ? Weapon->ItemId : NAME_None;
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
