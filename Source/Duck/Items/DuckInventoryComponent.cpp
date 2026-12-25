#include "Items/DuckInventoryComponent.h"
#include "GameplayEffectAggregator.h"
#include "Items/DuckItemData.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlayerState.h"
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
#include "Combat/DuckProjectile.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"

namespace
{
	// Combatants and active pylons have different collision responses. Snapshot both before applying damage.
	TArray<AActor*> EquipmentTargets(UWorld* World, const FVector& Origin, float Radius)
	{
		TArray<AActor*> Targets;
		const float RadiusSq = FMath::Square(Radius);
		for (TActorIterator<ADuckBossPylon> It(World); It; ++It)
		{
			if (It->IsPylonActive() && FVector::DistSquared(Origin, It->GetActorLocation()) <= RadiusSq) Targets.Add(*It);
		}
		for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
		{
			if (!It->IsDead() && FVector::DistSquared(Origin, It->GetActorLocation()) <= RadiusSq) Targets.Add(*It);
		}
		return Targets;
	}

	TArray<ADuckPlayerCharacter*> ElixirRecipients(UWorld* World, const AActor* Source, float Radius)
	{
		TArray<ADuckPlayerCharacter*> Recipients;
		if (!World || !Source) return Recipients;
		for (TActorIterator<ADuckPlayerCharacter> It(World); It; ++It)
		{
			if (It->IsDead() || Source->GetSquaredDistanceTo(*It) > FMath::Square(Radius)) continue;
			const auto* ASC = It->GetDuckASC();
			const auto* Stats = ASC ? ASC->GetSet<UDuckAttributeSet>() : nullptr;
			if (Stats && (Stats->GetHealth() < Stats->GetMaxHealth() || Stats->GetShield() < ASC->GetTemporaryShieldCap()))
			{
				Recipients.Add(*It);
			}
		}
		return Recipients;
	}
}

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

	const int32 Earned = FMath::Max(1, FMath::RoundToInt(Amount * Mult));
	Gold += Earned;
	if (auto* PS = Cast<ADuckPlayerState>(GetOwner()))
	{
		PS->RunStats.GoldEarned += Earned;
		PS->ReportFeat(EDuckFeat::GoldHeld, Gold);
	}
	OnInventoryChanged.Broadcast();
}

bool UDuckInventoryComponent::SpendGold(int32 Amount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Amount < 0 || Gold < Amount) return false;
	Gold -= Amount;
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
	Gold = 0;
	WeaponUpgradeLevel = 0;
	ActiveItem = nullptr;
	ReapplyEquipmentEffects();
	ResetActiveItemCooldown();
}

UDuckItemData* UDuckInventoryComponent::SetActiveItem(UDuckItemData* Item)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Item || Item->Category != EDuckItemCategory::Consumable) return nullptr;

	// The cooldown belongs to the slot, so swapping items never refreshes it
	UDuckItemData* Replaced = ActiveItem;
	ActiveItem = Item;
	if (auto* PS = Cast<ADuckPlayerState>(GetOwner())) PS->AnnounceLoot(Item->ItemId, false);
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

	if (ActiveItem->ItemId == TEXT("ElixirMending"))
	{
		return ActiveItem->ConsumableHealAmount > 0.f &&
			!ElixirRecipients(GetWorld(), ASC->GetAvatarActor(), ActiveItem->ActiveEffectRadius).IsEmpty();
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
	if (!World || !PlayerChar || PlayerChar->IsDead()) return false;
	const float Magnitude = ActiveItem->ActiveEffectMagnitude;
	const float Proc = FMath::Max(0.f, ActiveItem->ActiveProcCoefficient);
	const FVector Origin = PlayerChar->GetActorLocation();

	switch (ActiveItem->ActiveEffect)
	{
	case EDuckActiveItemEffect::StormcallerBolts:
	{
		auto Candidates = EquipmentTargets(World, Origin, ActiveItem->ActiveEffectRadius);
		if (Candidates.IsEmpty()) return false;
		Candidates.Sort([Origin](const AActor& A, const AActor& B)
		{
			return FVector::DistSquared(Origin, A.GetActorLocation()) < FVector::DistSquared(Origin, B.GetActorLocation());
		});
		const int32 MaxStrikes = FMath::Min(5, Candidates.Num());
		const FLinearColor StormCol(0.28f, 0.90f, 1.0f, 1.f);

		PlayerChar->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.40f, StormCol);
		PlayerChar->MulticastSpawnVfx(Origin, StormCol, 30.f, 340.f, 0.38f, EDuckVfxShape::ShockwaveRing);

		for (int32 i = 0; i < MaxStrikes; ++i)
		{
			AActor* Target = Candidates[i];
			if (!IsValid(Target)) continue;
			const FVector TargetLoc = Target->GetActorLocation();
			PlayerChar->MulticastSpawnBeam(TargetLoc + FVector(0.f, 0.f, 1500.f), TargetLoc + FVector(0.f, 0.f, 40.f), StormCol, 28.f, 0.36f);
			PlayerChar->MulticastSpawnNiagara(TargetLoc + FVector(0.f, 0.f, 40.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.15f);
			ASC->ApplyDamageToTarget(Target, 0.f, Magnitude / MaxStrikes, DuckTags::Damage_Lightning, Proc, PlayerChar, nullptr);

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
		break;
	}

	case EDuckActiveItemEffect::JadeAegisMirror:
	{
		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 3.0f, 1.0f);
		const float Radius = ActiveItem->ActiveEffectRadius;
		const FLinearColor Jade(0.18f, 0.96f, 0.62f);
		int32 Absorbed = 0;
		for (TActorIterator<ADuckProjectile> It(World); It; ++It)
		{
			if (It->bFriendlyToPlayers || Cast<ADuckBossPylon>(It->GetOwner()) || FVector::DistSquared(Origin, It->GetActorLocation()) > FMath::Square(Radius)) continue;
			if (Absorbed < 5) PlayerChar->MulticastSpawnBeam(It->GetActorLocation(), Origin, Jade, 20.f, 0.22f);
			++Absorbed;
			It->Destroy();
		}

		PlayerChar->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.38f, Jade);
		PlayerChar->MulticastSpawnVfx(Origin, Jade, 35.f, Radius, 0.44f, EDuckVfxShape::ShockwaveRing);
		PlayerChar->MulticastSpawnNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), 1.35f);
		for (AActor* Target : EquipmentTargets(World, Origin, Radius))
		{
			if (!IsValid(Target)) continue;
			if (ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target); Enemy && !Enemy->IsBoss())
			{
				const FVector PushDir = (Target->GetActorLocation() - Origin).GetSafeNormal2D();
				Enemy->LaunchCharacter(PushDir * 900.f + FVector::UpVector * 280.f, true, true);
			}
			ASC->ApplyDamageToTarget(Target, 0.f, Magnitude + FMath::Min(Absorbed, 5), DuckTags::Damage_Arcane, Proc, PlayerChar);
		}
		PlayerChar->ClientPunchCamera(FVector::DownVector, 15.f, 0.16f, 3.0f);
		break;
	}

	case EDuckActiveItemEffect::GalewingSurge:
	{
		PlayerChar->RefillDashCharges();
		const FVector Fwd = PlayerChar->GetActorForwardVector().GetSafeNormal2D();
		PlayerChar->LaunchCharacter(Fwd * 1120.f + FVector::UpVector * 480.f, true, true);

		const FLinearColor Gale(0.40f, 1.0f, 0.85f);
		const float Reach = ActiveItem->ActiveEffectRadius;
		const FVector End = Origin + Fwd * Reach;
		PlayerChar->MulticastPlayAnimAction(EDuckAnimAction::DashRoll, 0.34f, Gale);
		PlayerChar->MulticastSpawnNiagara(Origin, Fwd.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.35f);
		PlayerChar->MulticastSpawnBeam(Origin, End, Gale, 55.f, 0.35f);
		PlayerChar->ClientPunchCamera(-Fwd, 12.f, 0.14f, 6.0f);

		constexpr float Width = 230.f;
		for (AActor* Target : EquipmentTargets(World, Origin, Reach + Width))
		{
			if (!IsValid(Target)) continue;
			const FVector Offset = Target->GetActorLocation() - Origin;
			const float Along = FVector::DotProduct(Offset, Fwd);
			if (Along < 0.f || Along > Reach || (Offset - Along * Fwd).SizeSquared() > Width * Width) continue;
			PlayerChar->MulticastSpawnVfx(Target->GetActorLocation(), Gale, 22.f, 210.f, 0.42f, EDuckVfxShape::PillarBeam);
			if (ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target); Enemy && !Enemy->IsBoss())
			{
				Enemy->LaunchCharacter(Fwd * 450.f + FVector::UpVector * 720.f, true, true);
			}
			ASC->ApplyDamageToTarget(Target, 0.f, Magnitude, DuckTags::Damage_Physical, Proc, PlayerChar);
		}
		break;
	}

	case EDuckActiveItemEffect::CinderFirestorm:
	{
		World->GetTimerManager().ClearTimer(FirestormTimerHandle);
		FirestormRadius = ActiveItem->ActiveEffectRadius;
		FirestormOrigin = Origin;
		FirestormCaster = PlayerChar;
		const ADuckGameState* GS = World->GetGameState<ADuckGameState>();
		FirestormStage = GS ? GS->StageIndex : 0;
		FirestormRemainingTicks = 6;
		TriggerFirestormPulse(Magnitude, Proc);
		if (FirestormRemainingTicks > 0)
		{
			const FTimerDelegate Pulse = FTimerDelegate::CreateUObject(this, &UDuckInventoryComponent::TriggerFirestormPulse, Magnitude, Proc);
			World->GetTimerManager().SetTimer(FirestormTimerHandle, Pulse, 0.50f, true);
		}
		break;
	}

	case EDuckActiveItemEffect::StandardBuff:
		if (ActiveItem->ItemId == TEXT("ElixirMending"))
		{
			const FLinearColor Mist(0.26f, 1.f, 0.72f);
			PlayerChar->MulticastSpawnVfx(Origin, Mist, 20.f, ActiveItem->ActiveEffectRadius, 0.6f, EDuckVfxShape::ShockwaveRing);
			for (ADuckPlayerCharacter* Ally : ElixirRecipients(World, PlayerChar, ActiveItem->ActiveEffectRadius))
			{
				UDuckAbilitySystemComponent* AllyASC = Ally->GetDuckASC();
				const UDuckAttributeSet* Stats = AllyASC->GetSet<UDuckAttributeSet>();
				const float Missing = FMath::Max(0.f, Stats->GetMaxHealth() - Stats->GetHealth());
				AllyASC->ApplyHealToSelf(ActiveItem->ConsumableHealAmount);
				AllyASC->GrantTemporaryShield(ActiveItem->ConsumableHealAmount * AllyASC->GetHealingScale() - Missing);
				if (Ally != PlayerChar) PlayerChar->MulticastSpawnBeam(Origin, Ally->GetActorLocation(), Mist, 14.f, 0.42f);
				PlayerChar->MulticastSpawnVfx(Ally->GetActorLocation(), Mist, 16.f, 115.f, 0.52f, EDuckVfxShape::PillarBeam);
			}
		}
		else if (ActiveItem->ItemId == TEXT("BerserkTonic"))
		{
			PlayerChar->MulticastSpawnVfx(Origin, FLinearColor(1.f, 0.14f, 0.04f), 20.f, 210.f, 0.38f, EDuckVfxShape::PillarBeam);
			PlayerChar->ClientPunchCamera(FVector::DownVector, 10.f, 0.16f, 5.f);
		}
		break;
	}

	if (ActiveItem->ConsumableHealAmount > 0.f && ActiveItem->ItemId != TEXT("ElixirMending"))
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

void UDuckInventoryComponent::TriggerFirestormPulse(float FirestormAttackMultiplier, float FirestormProc)
{
	UWorld* World = GetWorld();
	UDuckAbilitySystemComponent* ASC = GetOwnerASC();
	ADuckPlayerCharacter* PlayerChar = ASC ? Cast<ADuckPlayerCharacter>(ASC->GetAvatarActor()) : nullptr;

	const ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	if (!World || !PlayerChar || FirestormCaster.Get() != PlayerChar || PlayerChar->IsDead() ||
		(GS && GS->StageIndex != FirestormStage) || FirestormRemainingTicks <= 0)
	{
		if (World)
		{
			World->GetTimerManager().ClearTimer(FirestormTimerHandle);
		}
		FirestormRemainingTicks = 0;
		return;
	}

	FirestormRemainingTicks--;
	const FVector Origin = FirestormOrigin;
	const FLinearColor SolarCol(1.0f, 0.42f, 0.08f, 1.f);

	PlayerChar->MulticastSpawnVfx(Origin, SolarCol, 32.f, FirestormRadius, 0.42f, EDuckVfxShape::ShockwaveRing);
	const bool bBigBurst = FirestormRemainingTicks == 0;
	PlayerChar->MulticastSpawnNiagara(
		Origin + FVector(0.f, 0.f, 20.f),
		FRotator::ZeroRotator,
		FName(bBigBurst ? TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact") : TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")),
		bBigBurst ? 1.55f : 0.65f);

	for (AActor* Target : EquipmentTargets(World, Origin, FirestormRadius))
	{
		if (!IsValid(Target)) continue;
		if (!bBigBurst)
		{
			if (ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target); Enemy && !Enemy->IsBoss())
			{
				const FVector Pull = (Origin - Enemy->GetActorLocation()).GetClampedToMaxSize2D(300.f);
				Enemy->LaunchCharacter(FVector(Pull.X * 2.f, Pull.Y * 2.f, 140.f), true, true);
			}
		}
		ASC->ApplyDamageToTarget(Target, 0.f, FirestormAttackMultiplier * (bBigBurst ? 3.f : 1.f), DuckTags::Damage_Fire, FirestormProc, PlayerChar);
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
	if (auto* PS = Cast<ADuckPlayerState>(GetOwner())) PS->AnnounceLoot(EquippedWeaponId, false);
	WeaponUpgradeLevel = FMath::Max(0, InUpgradeLevel);
	ReapplyEquipmentEffects();
	OnInventoryChanged.Broadcast();
}

int32 UDuckInventoryComponent::GetWeaponUpgradeGoldCost() const
{
	const UWorld* World = GetWorld();
	const ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	const float Threat = GS ? FMath::Max(1.f, GS->ThreatLevel) : 1.f;
	return DuckScaling::ComputeWeaponUpgradeCost(75, WeaponUpgradeLevel, Threat);
}

bool UDuckInventoryComponent::UpgradeEquippedWeapon()
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !EquippedWeapon) return false;

	const int32 GoldCost = GetWeaponUpgradeGoldCost();
	if (Gold < GoldCost)
	{
		return false;
	}

	Gold -= GoldCost;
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

	// Replacing an HP modifier should not briefly lower the Barrier cap.
	FScopedAggregatorOnDirtyBatch Batch;
	if (WeaponEffectHandle.IsValid())
	{
		ASC->RemoveActiveGameplayEffect(WeaponEffectHandle);
		WeaponEffectHandle.Invalidate();
	}

	if (EquippedWeapon)
	{
		FDuckStatBonus Total = EquippedWeapon->EquipStatBonus;
		const float Lvl = static_cast<float>(WeaponUpgradeLevel);
		const FDuckStatBonus& PerLvl = EquippedWeapon->PerUpgradeLevelBonus;
		Total.MaxHealth += PerLvl.MaxHealth * Lvl;
		Total.MaxShield += PerLvl.MaxShield * Lvl;
		Total.AttackPower += PerLvl.AttackPower * Lvl;
		Total.AttackSpeed += PerLvl.AttackSpeed * Lvl;
		Total.CritChance += PerLvl.CritChance * Lvl;
		Total.CritMultiplier += PerLvl.CritMultiplier * Lvl;
		Total.MoveSpeed += PerLvl.MoveSpeed * Lvl;
		Total.CooldownReduction += PerLvl.CooldownReduction * Lvl;
		Total.LifeSteal += PerLvl.LifeSteal * Lvl;
		Total.GoldMultiplier += PerLvl.GoldMultiplier * Lvl;
		Total.BonusJumps += PerLvl.BonusJumps * Lvl;

		WeaponEffectHandle = ASC->ApplyStatBonusesEffect(Total, 1.0f, -1.f);
	}
}
