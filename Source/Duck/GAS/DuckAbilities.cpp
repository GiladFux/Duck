#include "GAS/DuckAbilities.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckTurretActor.h"
#include "Combat/DuckVfxBurst.h"
#include "Character/DuckCharacterBase.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Items/DuckRelicComponent.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Stage/DuckWorldBuilder.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemGlobals.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace
{
	UDuckRelicComponent* FindPlayerRelicComponent(AActor* Avatar)
	{
		if (const ADuckPlayerCharacter* Player = Cast<ADuckPlayerCharacter>(Avatar))
		{
			if (const ADuckPlayerState* PS = Player->GetPlayerState<ADuckPlayerState>())
			{
				return PS->GetRelicComponent();
			}
		}
		return nullptr;
	}
}

// ============================================================
// UGA_DuckProjectileAttack
// ============================================================
UGA_DuckProjectileAttack::UGA_DuckProjectileAttack()
{
	AbilityDisplayName = FText::FromString(TEXT("Arcane Bolt"));
	AbilityHudLabel = FText::FromString(TEXT("Bolt"));
	AbilityDescription = FText::FromString(TEXT("Fire a fast arcane bolt for {Damage} attack power. Fire rate scales with Attack Speed."));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.24f;
	bScaleCooldownWithAttackSpeed = true;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(0.18f, 0.90f, 1.0f, 1.f);
}

void UGA_DuckProjectileAttack::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Count"), FMath::Max(1, ProjectileCount));
	Args.Add(TEXT("Pierce"), PierceCount);
}

void UGA_DuckProjectileAttack::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (Avatar && Avatar->HasAuthority())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		const FRotator BaseRot = AimDir.Rotation();

		AActor* InitialHomingTarget = nullptr;
		if (bHoming && Avatar->GetWorld())
		{
			float BestScore = FLT_MAX;
			auto EvaluateCandidate = [&](AActor* Cand)
			{
				const FVector Delta = (Cand->GetActorLocation() + FVector(0.f, 0.f, 50.f)) - StartLoc;
				const float Dist = Delta.Size();
				if (Dist > 2600.f || Dist < 10.f) return;
				const float Dot = FVector::DotProduct(Delta / Dist, AimDir);
				if (Dot < 0.65f) return;
				// Prefer targets closest to crosshair ray
				const float Score = Dist * (1.25f - Dot);
				if (Score < BestScore)
				{
					BestScore = Score;
					InitialHomingTarget = Cand;
				}
			};

			for (TActorIterator<ADuckBossPylon> It(Avatar->GetWorld()); It; ++It)
			{
				if (*It && (*It)->IsPylonActive()) EvaluateCandidate(*It);
			}
			for (TActorIterator<ADuckEnemyCharacter> It(Avatar->GetWorld()); It; ++It)
			{
				if (*It && !(*It)->IsDead() && !It->IsBurrowed()) EvaluateCandidate(*It);
			}
		}

		const int32 SafeProjectileCount = FMath::Max(1, ProjectileCount);
		UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Avatar);
		for (int32 i = 0; i < SafeProjectileCount; ++i)
		{
			float YawOffset = 0.f;
			if (SafeProjectileCount > 1)
			{
				const float Step = SpreadDegrees / FMath::Max(1, SafeProjectileCount - 1);
				YawOffset = -SpreadDegrees * 0.5f + Step * i;
			}
			const FRotator ShotRot = BaseRot + FRotator(0.f, YawOffset, 0.f);
			const FTransform SpawnTransform(ShotRot, StartLoc);

			if (ADuckProjectile* Proj = Avatar->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
				ADuckProjectile::StaticClass(), SpawnTransform, Avatar, Cast<APawn>(Avatar),
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Proj->ConfigureProjectile(
					Avatar,
					0.f,
					AttackPowerScale,
					ProjectileSpeed,
					AbilityAccentColor,
					true,
					ElementTag,
					ProcCoefficient,
					PierceCount,
					ExplosionRadius,
					InitialHomingTarget);
				if (bHoming)
				{
					Proj->HomingTurnRate = HomingStrength;
				}
				if (RelicComp)
				{
					RelicComp->StampRangedProjectile(Proj, SafeProjectileCount);
				}
				Proj->FinishSpawning(SpawnTransform);
			}
		}

		if (RelicComp && AbilityInputTag == DuckTags::Ability_Primary)
		{
			RelicComp->NotifyPrimaryAttackFired(StartLoc, AimDir, false, AttackPowerScale, nullptr);
			RelicComp->SetSuppressNextAbilityUsedOrbital(true);
		}

		if (ADuckCharacterBase* Char = GetDuckCharacter())
		{
			Char->MulticastPlayAnimAction(EDuckAnimAction::RangedShot, 0.18f, AbilityAccentColor);
			Char->MulticastMuzzleFlash(StartLoc, BaseRot, AbilityAccentColor, ProjectileCount > 1 ? 0.5f : 0.28f);
			if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
			{
				const bool bHeavyRail = (ProjectileCount > 1 || ExplosionRadius > 10.f);
				PlayerChar->ClientPunchCamera(-AimDir, bHeavyRail ? 12.f : 4.5f, bHeavyRail ? 0.14f : 0.08f, bHeavyRail ? -2.2f : -0.6f);
			}
		}

		BroadcastAbilityUsedEvent();
	}

	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		// Play once per cast, even when the spell creates several bolts.
		const TCHAR* CastSound = TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast");
		if (IsA<UGA_DuckFirebolt>())
		{
			CastSound = TEXT("/Game/Duck/Audio/SFX_EmberCast.SFX_EmberCast");
		}
		else if (IsA<UGA_DuckThornLance>())
		{
			CastSound = TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast");
		}
		else if (IsA<UGA_DuckShadowFan>())
		{
			CastSound = TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast");
		}
		Char->PlayAttackPulseWithSound(AbilityAccentColor, CastSound, 0.56f, 0.035f);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// UGA_DuckChronoRail
// ============================================================
UGA_DuckChronoRail::UGA_DuckChronoRail()
{
	AbilityDisplayName = FText::FromString(TEXT("Chrono-Rail"));
	AbilityHudLabel = FText::FromString(TEXT("Rail"));
	AbilityDescription = FText::FromString(TEXT("Fire a {Count}-bolt lightning volley. Each bolt deals {Damage} attack power, explodes on impact and pierces up to {Pierce} enemies."));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 3.2f;
	bScaleCooldownWithAttackSpeed = false;
	AttackPowerScale = 2.4f;
	ProjectileSpeed = 4200.f;
	ProjectileCount = 3;
	SpreadDegrees = 10.f;
	PierceCount = 4;
	ExplosionRadius = 150.f;
	ProcCoefficient = 1.0f;
	ElementTag = DuckTags::Damage_Lightning;
	AbilityAccentColor = FLinearColor(0.68f, 0.35f, 1.0f, 1.f);
}

// ============================================================
// UGA_DuckMeleeCombo
// ============================================================
UGA_DuckMeleeCombo::UGA_DuckMeleeCombo()
{
	AbilityDisplayName = FText::FromString(TEXT("Storm Cleave"));
	AbilityHudLabel = FText::FromString(TEXT("Cleave"));
	AbilityDescription = FText::FromString(TEXT("Swing a 3-hit sweeping combo for {Damage} attack power per hit. The third hit is wider, deals {FinisherBonus} more damage and launches enemies."));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.38f;
	bScaleCooldownWithAttackSpeed = true;
	AbilityAccentColor = FLinearColor(1.0f, 0.65f, 0.15f, 1.f);
}

void UGA_DuckMeleeCombo::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(BaseAttackScale));
	Args.Add(TEXT("FinisherBonus"), FText::AsPercent(FinisherDamageMultiplier - 1.f));
}

void UGA_DuckMeleeCombo::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char)
	{
		const double Now = Char->GetWorld()->GetTimeSeconds();
		ComboStep = (Now - LastSwingTime < 1.25) ? ((ComboStep + 1) % 3) : 0;
		LastSwingTime = Now;

		const bool bFinisher = (ComboStep == 2);
		const float Scale = BaseAttackScale * (bFinisher ? FinisherDamageMultiplier : 1.0f);
		const float Radius = CleaveRadius * (bFinisher ? 1.35f : 1.0f);
		const FLinearColor Color = bFinisher ? FLinearColor(1.0f, 0.88f, 0.25f, 1.f) : AbilityAccentColor;

		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		const FVector FlatDir = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		const FVector CleaveCenter = Char->GetActorLocation() + FlatDir * CleaveForwardOffset + FVector(0.f, 0.f, 20.f);

		// Small forward lunge for responsive combat feel
		Char->LaunchCharacter(FlatDir * (bFinisher ? 520.f : 260.f), false, false);
		Char->PlayAttackPulse(Color);

		if (Char->HasAuthority())
		{
			const EDuckAnimAction SwingAction = (ComboStep == 0)
				? EDuckAnimAction::MeleeSwing1
				: (ComboStep == 1 ? EDuckAnimAction::MeleeSwing2 : EDuckAnimAction::MeleeSwing3);
			const float SwingDur = bFinisher ? 0.46f : 0.34f;
			Char->MulticastPlayAnimAction(SwingAction, SwingDur, Color);

			// Aligned curved melee blade arcs:
			// Swing 1: horizontal right-to-left | Swing 2: upward diagonal reverse | Swing 3: vertical heavy overhead slam + shockwave
			const float SlashRoll = (ComboStep == 0) ? -12.f : (ComboStep == 1 ? 28.f : 86.f);
			const bool bReverseSweep = (ComboStep == 1);
			const FRotator SlashRot(0.f, FlatDir.Rotation().Yaw, SlashRoll);
			const FVector SlashOrigin = Char->GetActorLocation() + FlatDir * 64.f + FVector(0.f, 0.f, bFinisher ? 32.f : 16.f);
			Char->MulticastSpawnSlashArc(SlashOrigin, SlashRot, Color, Radius, bFinisher ? 0.28f : 0.22f, bReverseSweep);
			if (bFinisher)
			{
				Char->MulticastSpawnVfx(CleaveCenter, Color, 28.f, Radius * 1.15f, 0.34f, EDuckVfxShape::ShockwaveRing);
				Char->MulticastSpawnNiagara(CleaveCenter, SlashRot, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.15f);
			}
		}

		if (Char->HasAuthority() && ASC)
		{
			UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char);
			const FDuckSynergyProfile SynProfile = RelicComp ? RelicComp->GetSynergyProfile() : FDuckSynergyProfile{};
			const float BaseAP = ASC->GetSet<UDuckAttributeSet>() ? ASC->GetSet<UDuckAttributeSet>()->GetAttackPower() : 25.f;

			bool bHitAnyTarget = false;
			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(Char);

			if (Char->GetWorld()->OverlapMultiByChannel(
				Overlaps,
				CleaveCenter,
				FQuat::Identity,
				ECC_Pawn,
				FCollisionShape::MakeSphere(Radius),
				QParams))
			{
				TSet<AActor*> HitSet;
				for (const FOverlapResult& Res : Overlaps)
				{
					AActor* Target = Res.GetActor();
					if (!Target || HitSet.Contains(Target)) continue;
					const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
					if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

					HitSet.Add(Target);
					bHitAnyTarget = true;
					ASC->ApplyDamageToTarget(Target, 0.f, Scale, DuckTags::Damage_Physical, 1.0f, Char, nullptr);

					if (SynProfile.ElementFlags != DuckSynergyElement::None)
					{
						if (ADuckEnemyCharacter* EnemyTarget = Cast<ADuckEnemyCharacter>(Target))
						{
							EnemyTarget->ApplyElementalSynergy(Char, ASC, SynProfile.ElementFlags, BaseAP, SynProfile.ChillDuration, SynProfile.ReactionDamageBonus);
						}
					}

					if (bFinisher)
					{
						if (ACharacter* TargetChar = Cast<ACharacter>(Target))
						{
							const FVector PushDir = (Target->GetActorLocation() - Char->GetActorLocation()).GetSafeNormal2D();
							TargetChar->LaunchCharacter(PushDir * 600.f + FVector(0.f, 0.f, 220.f), false, false);
						}
					}
				}
			}

			if (RelicComp)
			{
				const FVector WaveOrigin = Char->GetActorLocation() + FlatDir * 64.f + FVector(0.f, 0.f, 32.f);
				RelicComp->NotifyPrimaryAttackFired(WaveOrigin, FlatDir, true, Scale, nullptr);
				RelicComp->SetSuppressNextAbilityUsedOrbital(true);
			}

			if (bHitAnyTarget)
			{
				// Attacker-side asymmetric Wukong hitstop (0.036s finisher / 0.018s light)
				if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
				{
					Juice->TriggerAsymmetricHitstop(bFinisher, true);
				}
				if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
				{
					PlayerChar->ClientPunchCamera(FlatDir, bFinisher ? 22.f : 11.f, bFinisher ? 0.22f : 0.12f, bFinisher ? -4.0f : -1.5f);
				}
			}
			else if (bFinisher)
			{
				if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
				{
					PlayerChar->ClientPunchCamera(FVector::DownVector, 13.f, 0.14f, -2.0f);
				}
			}

			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// UGA_DuckDash (2 charges, predicted directional burst)
// ============================================================
UGA_DuckDash::UGA_DuckDash()
{
	AbilityDisplayName = FText::FromString(TEXT("Phase Dash"));
	AbilityHudLabel = FText::FromString(TEXT("Dash"));
	AbilityDescription = FText::FromString(TEXT("Dash in your movement direction with brief invulnerability. Holds up to 2 charges (2.0s recharge each)."));
	ShortKeyLabel = TEXT("SHIFT");
	AbilityInputTag = DuckTags::Ability_Utility;
	CooldownTag = DuckTags::Cooldown_Utility;
	BaseCooldown = 0.25f; // Anti-spam lockout; real limit is the 2-charge pool on ADuckPlayerCharacter
	AbilityAccentColor = FLinearColor(0.35f, 1.0f, 0.85f, 1.f);
}

bool UGA_DuckDash::CheckCooldown(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (ActorInfo && ActorInfo->AvatarActor.IsValid())
	{
		if (const ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(ActorInfo->AvatarActor.Get()))
		{
			if (PlayerChar->GetDashCharges() <= 0)
			{
				return false;
			}
		}
	}
	return Super::CheckCooldown(Handle, ActorInfo, OptionalRelevantTags);
}

void UGA_DuckDash::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	if (!Char || !Char->GetCharacterMovement() || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	// At input time a new direction may be pending. The server instead receives
	// movement acceleration for remote players, not their local input vector.
	FVector DashDir = Char->GetPendingMovementInputVector().GetSafeNormal2D();
	if (DashDir.IsNearlyZero())
	{
		DashDir = Char->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
	}
	if (DashDir.IsNearlyZero())
	{
		DashDir = Char->GetActorForwardVector().GetSafeNormal2D();
	}
	Char->BeginPhaseDash(DashDir, DashSpeed, DashDuration);

	if (Char->HasAuthority())
	{
		Char->ConsumeDashCharge();
		Char->MulticastPlayAnimAction(EDuckAnimAction::DashRoll, DashDuration + 0.05f, AbilityAccentColor);
		const FVector Kickoff = Char->GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 24.f - DashDir * 12.f;
		Char->MulticastSpawnNiagara(Kickoff, DashDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.0f);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, DashDuration, 1.0f);

			FGameplayEventData DodgePayload;
			DodgePayload.EventTag = DuckTags::Event_Combat_OnDodge;
			DodgePayload.Instigator = Char;
			DodgePayload.Target = Char;
			UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Char, DuckTags::Event_Combat_OnDodge, DodgePayload);
			if (UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char))
			{
				RelicComp->SetSuppressNextAbilityUsedOrbital(true);
			}
			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// UGA_DuckAoEBlast
// ============================================================
UGA_DuckAoEBlast::UGA_DuckAoEBlast()
{
	AbilityDisplayName = FText::FromString(TEXT("Aegis Shockwave"));
	AbilityHudLabel = FText::FromString(TEXT("Shock"));
	AbilityDescription = FText::FromString(TEXT("Release a shockwave for {Damage} attack power that knocks back and stuns nearby enemies. Grants you {Barrier} barrier."));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 4.5f;
	AbilityAccentColor = FLinearColor(1.0f, 0.78f, 0.15f, 1.f);
}

void UGA_DuckAoEBlast::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(ShieldAmount));
}

void UGA_DuckAoEBlast::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char)
	{
		const FVector Origin = Char->GetActorLocation();
		if (Char->HasAuthority())
		{
			Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.38f, AbilityAccentColor);
			Char->MulticastSpawnVfx(Origin, AbilityAccentColor, 35.f, BlastRadius, 0.42f, EDuckVfxShape::ShockwaveRing);
			Char->MulticastSpawnNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.15f);
			if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
			{
				PlayerChar->ClientPunchCamera(FVector::DownVector, 18.f, 0.20f, -3.5f);
			}
		}

		if (Char->HasAuthority() && ASC)
		{
			// Grant defensive barrier on cast
			ASC->GrantTemporaryShield(ShieldAmount);

			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(Char);

			if (Char->GetWorld()->OverlapMultiByChannel(
				Overlaps,
				Origin,
				FQuat::Identity,
				ECC_Pawn,
				FCollisionShape::MakeSphere(BlastRadius),
				QParams))
			{
				TSet<AActor*> HitSet;
				for (const FOverlapResult& Res : Overlaps)
				{
					AActor* Target = Res.GetActor();
					if (!Target || HitSet.Contains(Target)) continue;
					const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
					if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

					HitSet.Add(Target);
					ASC->ApplyDamageToTarget(Target, 0.f, AttackPowerScale, DuckTags::Damage_Lightning, 1.0f, Char, nullptr);

					if (ACharacter* TargetChar = Cast<ACharacter>(Target))
					{
						const FVector Push = (Target->GetActorLocation() - Origin).GetSafeNormal2D();
						TargetChar->LaunchCharacter(Push * KnockbackStrength + FVector(0.f, 0.f, 340.f), false, false);
					}
					if (UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target)))
					{
						TargetASC->ApplyTimedTagEffect(DuckTags::State_Stunned, StunDuration, 0.1f);
					}
				}
			}

			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// UGA_DuckLeapSlam
// ============================================================
UGA_DuckLeapSlam::UGA_DuckLeapSlam()
{
	AbilityDisplayName = FText::FromString(TEXT("Skybreaker Slam"));
	AbilityHudLabel = FText::FromString(TEXT("Slam"));
	AbilityDescription = FText::FromString(TEXT("Leap forward and slam the ground for {Damage} attack power in a large area. You are invulnerable during the leap."));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 8.5f;
	AbilityAccentColor = FLinearColor(1.0f, 0.35f, 0.12f, 1.f);
}

void UGA_DuckLeapSlam::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
}

void UGA_DuckLeapSlam::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	if (Char)
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		PendingSlamDir = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		bSlamImpactExecuted = false;
		LeapStartTime = Char->GetWorld() ? Char->GetWorld()->GetTimeSeconds() : 0.0;

		Char->LaunchCharacter(PendingSlamDir * 1050.f + FVector(0.f, 0.f, 700.f), true, true);
		if (Char->HasAuthority())
		{
			Char->MulticastPlayAnimAction(EDuckAnimAction::LeapSlamAir, 0.72f, AbilityAccentColor);
			Char->MulticastSpawnNiagara(Char->GetActorLocation(), PendingSlamDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.25f);
		}

		if (Char->HasAuthority())
		{
			if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
			{
				ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 1.05f, 1.0f);
			}

			// Bind to actual Landed event + fast downward plunge after apex + 1.05s fallback safety timer
			if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
			{
				LandedDelegateHandle = PlayerChar->OnPlayerLanded.AddUObject(this, &UGA_DuckLeapSlam::HandlePlayerLanded);
			}
			Char->GetWorldTimerManager().SetTimer(ApexPlungeTimerHandle, this, &UGA_DuckLeapSlam::TriggerApexPlunge, 0.26f, false);
			Char->GetWorldTimerManager().SetTimer(SlamTimerHandle, this, &UGA_DuckLeapSlam::ExecuteSlamImpact, 1.05f, false);
			BroadcastAbilityUsedEvent();
			return;
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckLeapSlam::TriggerApexPlunge()
{
	if (bSlamImpactExecuted) return;
	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		if (Char->GetCharacterMovement() && Char->GetCharacterMovement()->IsFalling())
		{
			Char->LaunchCharacter(PendingSlamDir * 460.f + FVector(0.f, 0.f, -1350.f), false, true);
		}
	}
}

void UGA_DuckLeapSlam::HandlePlayerLanded(const FHitResult& Hit)
{
	if (bSlamImpactExecuted) return;
	ADuckCharacterBase* Char = GetDuckCharacter();
	const double Now = (Char && Char->GetWorld()) ? Char->GetWorld()->GetTimeSeconds() : LeapStartTime + 1.0;
	if ((Now - LeapStartTime) < 0.10)
	{
		return;
	}
	ExecuteSlamImpact();
}

void UGA_DuckLeapSlam::CleanupLeapSlamBindings()
{
	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		Char->GetWorldTimerManager().ClearTimer(ApexPlungeTimerHandle);
		Char->GetWorldTimerManager().ClearTimer(SlamTimerHandle);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			if (LandedDelegateHandle.IsValid())
			{
				PlayerChar->OnPlayerLanded.Remove(LandedDelegateHandle);
				LandedDelegateHandle.Reset();
			}
		}
	}
}

void UGA_DuckLeapSlam::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	CleanupLeapSlamBindings();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_DuckLeapSlam::ExecuteSlamImpact()
{
	if (bSlamImpactExecuted) return;
	bSlamImpactExecuted = true;
	CleanupLeapSlamBindings();

	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && ASC)
	{
		const FVector Origin = Char->GetActorLocation();
		Char->MulticastSpawnVfx(Origin, AbilityAccentColor, 40.f, SlamRadius, 0.48f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.35f);
		Char->MulticastSpawnNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact")), 1.15f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(FVector::DownVector, 28.f, 0.28f, -4.5f);
		}
		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->TriggerSquashStretch(FVector(1.28f, 1.28f, 0.72f), 14.f);
		}

		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QParams;
		QParams.AddIgnoredActor(Char);

		if (Char->GetWorld()->OverlapMultiByChannel(
			Overlaps,
			Origin,
			FQuat::Identity,
			ECC_Pawn,
			FCollisionShape::MakeSphere(SlamRadius),
			QParams))
		{
			TSet<AActor*> HitSet;
			for (const FOverlapResult& Res : Overlaps)
			{
				AActor* Target = Res.GetActor();
				if (!Target || HitSet.Contains(Target)) continue;
				const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
				if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

				HitSet.Add(Target);
				ASC->ApplyDamageToTarget(Target, 0.f, AttackPowerScale, DuckTags::Damage_Fire, 1.0f, Char, nullptr);

				if (ACharacter* TargetChar = Cast<ACharacter>(Target))
				{
					const FVector Push = (Target->GetActorLocation() - Origin).GetSafeNormal2D();
					TargetChar->LaunchCharacter(Push * 750.f + FVector(0.f, 0.f, 450.f), false, false);
				}
			}
		}
	}

	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

// ============================================================
// UGA_DuckDeployTurret
// ============================================================
UGA_DuckDeployTurret::UGA_DuckDeployTurret()
{
	AbilityDisplayName = FText::FromString(TEXT("Rift Sentinel"));
	AbilityHudLabel = FText::FromString(TEXT("Sentinel"));
	AbilityDescription = FText::FromString(TEXT("Deploy a crystal turret that fires at nearby enemies for {Damage} attack power per shot. Lasts {Duration} seconds."));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 11.0f;
	AbilityAccentColor = FLinearColor(0.20f, 0.95f, 1.0f, 1.f);
}

void UGA_DuckDeployTurret::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	const ADuckTurretActor* Turret = GetDefault<ADuckTurretActor>();
	Args.Add(TEXT("Damage"), FText::AsPercent(Turret->AttackPowerScale));
	Args.Add(TEXT("Duration"), FMath::RoundToInt(Turret->Lifetime));
}

void UGA_DuckDeployTurret::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	if (Char && Char->HasAuthority())
	{
		const FVector SpawnLoc = Char->GetActorLocation() + Char->GetActorForwardVector() * 180.f;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		Params.Instigator = Char;
		Params.Owner = Char;
		Char->GetWorld()->SpawnActor<ADuckTurretActor>(SpawnLoc, FRotator::ZeroRotator, Params);
		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.36f, AbilityAccentColor);
		Char->MulticastSpawnNiagara(SpawnLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ArcaneBoltBurst.NS_ArcaneBoltBurst")), 1.0f);
		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// 1. UGA_DuckFirebolt (Pyre Seer Primary — Explosive Ember Bolt)
// ============================================================
UGA_DuckFirebolt::UGA_DuckFirebolt()
{
	AbilityDisplayName = FText::FromString(TEXT("Ember Firebolt"));
	AbilityHudLabel = FText::FromString(TEXT("Ember"));
	AbilityDescription = FText::FromString(TEXT("Hurl a blazing ember bolt that explodes on impact for {Damage} attack power in a fiery splash."));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.32f;
	bScaleCooldownWithAttackSpeed = true;
	AttackPowerScale = 0.95f;
	ProjectileSpeed = 2100.f;
	ProjectileCount = 1;
	ExplosionRadius = 240.f;
	ProcCoefficient = 0.90f;
	ElementTag = DuckTags::Damage_Fire;
	AbilityAccentColor = FLinearColor(1.0f, 0.44f, 0.12f, 1.f);
}

// ============================================================
// 2. UGA_DuckSolarEruption (Pyre Seer Secondary — Aimed Volcanic Pillar)
// ============================================================
UGA_DuckSolarEruption::UGA_DuckSolarEruption()
{
	AbilityDisplayName = FText::FromString(TEXT("Solar Eruption"));
	AbilityHudLabel = FText::FromString(TEXT("Erupt"));
	AbilityDescription = FText::FromString(TEXT("Call down a fast volcanic pillar at your aim point, erupting after 0.55s for {Damage} attack power."));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 5.5f;
	AbilityAccentColor = FLinearColor(1.0f, 0.56f, 0.14f, 1.f);
}

void UGA_DuckSolarEruption::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
}

void UGA_DuckSolarEruption::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && Char->GetWorld())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, MaxCastRange);
		const FVector TraceEnd = StartLoc + AimDir * MaxCastRange;

		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Char);

		FVector TargetLoc = TraceEnd;
		bool bFoundPoint = false;

		// Prefer aimed enemy or active boss pylon first
		TArray<FHitResult> PawnHits;
		if (Char->GetWorld()->LineTraceMultiByObjectType(PawnHits, StartLoc, TraceEnd, FCollisionObjectQueryParams(ECC_Pawn), Params))
		{
			for (const FHitResult& PH : PawnHits)
			{
				const ADuckEnemyCharacter* E = Cast<ADuckEnemyCharacter>(PH.GetActor());
				const ADuckBossPylon* P = Cast<ADuckBossPylon>(PH.GetActor());
				if ((E && !E->IsDead()) || (P && P->IsPylonActive()))
				{
					TargetLoc = PH.GetActor()->GetActorLocation();
					bFoundPoint = true;
					break;
				}
			}
		}

		// Otherwise snap to aimed terrain / WorldStatic surface
		if (!bFoundPoint)
		{
			FHitResult WorldHit;
			if (Char->GetWorld()->LineTraceSingleByObjectType(WorldHit, StartLoc, TraceEnd, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
			{
				TargetLoc = WorldHit.ImpactPoint;
				bFoundPoint = true;
			}
			else
			{
				// Project maximum cast point down to ground
				const FVector FlatEnd = Char->GetActorLocation() + FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal() * FMath::Min(MaxCastRange, 1400.f);
				TargetLoc = FlatEnd;
			}
		}

		float AttackPower = 30.f;
		if (ASC)
		{
			if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
			{
				AttackPower = FMath::Max(1.f, AS->GetAttackPower());
			}
		}

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* Pillar = Char->GetWorld()->SpawnActor<ADuckHazardZone>(TargetLoc, FRotator::ZeroRotator, SpawnParams))
		{
			Pillar->ConfigureHazard(
				Char,
				EruptionRadius,
				TelegraphDuration,
				0.f,
				AttackPower * AttackPowerScale,
				false, // never damages allies
				true,  // damages enemies & active pylons
				AbilityAccentColor,
				DuckTags::Damage_Fire);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.36f, AbilityAccentColor);
		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_ShrineActivate.SFX_ShrineActivate"), Char->GetActorLocation(), 0.78f, 1.15f, 0.08f);
		}
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-AimDir, 8.f, 0.12f, -1.2f);
		}

		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// 3. UGA_DuckSupernovaRing (Pyre Seer Special — Blazing Firestorm + Shield + Haste)
// ============================================================
UGA_DuckSupernovaRing::UGA_DuckSupernovaRing()
{
	AbilityDisplayName = FText::FromString(TEXT("Supernova Ring"));
	AbilityHudLabel = FText::FromString(TEXT("Nova"));
	AbilityDescription = FText::FromString(TEXT("Detonate a {Radius}m solar firestorm for {Damage} attack power with knockback, gaining +{Barrier} Barrier and +25% Attack & Move Speed for 5s."));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 14.0f;
	AbilityAccentColor = FLinearColor(1.0f, 0.68f, 0.18f, 1.f);
}

void UGA_DuckSupernovaRing::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(ShieldGrant));
	Args.Add(TEXT("Radius"), FMath::RoundToInt(NovaRadius / 100.f));
}

void UGA_DuckSupernovaRing::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && ASC)
	{
		const FVector Origin = Char->GetActorLocation();
		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.48f, AbilityAccentColor);
		Char->MulticastSpawnVfx(Origin, AbilityAccentColor, 45.f, NovaRadius, 0.48f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.50f);
		Char->MulticastSpawnNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact")), 1.15f);

		// Grant +45 Shield + +25% Attack Speed & Move Speed for 5s
		ASC->GrantTemporaryShield(ShieldGrant);
		FDuckStatBonus SolarBuff;
		SolarBuff.AttackSpeed = 0.25f;
		float BaseSpd = 640.f;
		if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
		{
			BaseSpd = AS->GetMoveSpeed();
		}
		SolarBuff.MoveSpeed = BaseSpd * 0.25f;
		ASC->ApplyStatBonusesEffect(SolarBuff, 1.0f, BuffDuration);

		bool bHitAny = false;
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QParams;
		QParams.AddIgnoredActor(Char);

		if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, Origin, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(NovaRadius), QParams))
		{
			TSet<AActor*> HitSet;
			for (const FOverlapResult& Res : Overlaps)
			{
				AActor* Target = Res.GetActor();
				if (!Target || HitSet.Contains(Target)) continue;
				const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
				if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

				HitSet.Add(Target);
				bHitAny = true;
				ASC->ApplyDamageToTarget(Target, 0.f, AttackPowerScale, DuckTags::Damage_Fire, 1.0f, Char, nullptr);

				if (ACharacter* TargetChar = Cast<ACharacter>(Target))
				{
					const FVector Push = (Target->GetActorLocation() - Origin).GetSafeNormal2D();
					TargetChar->LaunchCharacter(Push * 920.f + FVector(0.f, 0.f, 340.f), false, false);
				}
			}
		}

		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->TriggerSquashStretch(FVector(1.24f, 1.24f, 0.78f), 14.f);
			Juice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact"), Origin, 0.95f, 0.96f, 0.08f);
			if (bHitAny) Juice->TriggerAsymmetricHitstop(true, true);
		}
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(FVector::DownVector, 24.f, 0.24f, 4.5f);
		}

		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// 4. UGA_DuckShadowFlurry (Umbra Blade Primary — Fast 3-Hit Violet Combo)
// ============================================================
UGA_DuckShadowFlurry::UGA_DuckShadowFlurry()
{
	AbilityDisplayName = FText::FromString(TEXT("Shadow Flurry"));
	AbilityHudLabel = FText::FromString(TEXT("Flurry"));
	AbilityDescription = FText::FromString(TEXT("Rapid 3-hit shadow-blade combo (95% / 105% / 155% AP) with +15% bonus crit chance and agile forward lunges."));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.30f;
	bScaleCooldownWithAttackSpeed = true;
	AbilityAccentColor = FLinearColor(0.62f, 0.26f, 1.0f, 1.f);
}

void UGA_DuckShadowFlurry::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Crit"), FText::AsPercent(BonusCritChance));
}

void UGA_DuckShadowFlurry::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char)
	{
		const double Now = Char->GetWorld()->GetTimeSeconds();
		ComboStep = (Now - LastSwingTime < 1.15) ? ((ComboStep + 1) % 3) : 0;
		LastSwingTime = Now;

		const bool bFinisher = (ComboStep == 2);
		const float Scale = (ComboStep == 0) ? 0.95f : (ComboStep == 1 ? 1.05f : 1.55f);
		const float Radius = StrikeRadius * (bFinisher ? 1.25f : 1.0f);
		const FLinearColor Color = bFinisher ? FLinearColor(0.86f, 0.60f, 1.0f, 1.f) : AbilityAccentColor;

		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		const FVector FlatDir = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		const FVector StrikeCenter = Char->GetActorLocation() + FlatDir * ForwardOffset + FVector(0.f, 0.f, 20.f);

		Char->LaunchCharacter(FlatDir * (bFinisher ? 460.f : 290.f), false, false);
		Char->PlayAttackPulse(Color);

		if (Char->HasAuthority())
		{
			const EDuckAnimAction SwingAction = (ComboStep == 0)
				? EDuckAnimAction::MeleeSwing1
				: (ComboStep == 1 ? EDuckAnimAction::MeleeSwing2 : EDuckAnimAction::MeleeSwing3);
			Char->MulticastPlayAnimAction(SwingAction, bFinisher ? 0.34f : 0.24f, Color);

			const float SlashRoll = (ComboStep == 0) ? -22.f : (ComboStep == 1 ? 26.f : 82.f);
			const FRotator SlashRot(0.f, FlatDir.Rotation().Yaw, SlashRoll);
			const FVector SlashOrigin = Char->GetActorLocation() + FlatDir * 60.f + FVector(0.f, 0.f, 20.f);
			Char->MulticastSpawnSlashArc(SlashOrigin, SlashRot, Color, Radius, bFinisher ? 0.24f : 0.17f, ComboStep == 1);
			if (bFinisher)
			{
				Char->MulticastSpawnSlashArc(SlashOrigin, FRotator(0.f, FlatDir.Rotation().Yaw, -82.f), FLinearColor(0.90f, 0.92f, 1.0f, 1.f), Radius * 0.95f, 0.22f, true);
			}
		}

		if (Char->HasAuthority() && ASC)
		{
			UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char);
			const FDuckSynergyProfile SynProfile = RelicComp ? RelicComp->GetSynergyProfile() : FDuckSynergyProfile{};
			const float BaseAP = ASC->GetSet<UDuckAttributeSet>() ? ASC->GetSet<UDuckAttributeSet>()->GetAttackPower() : 25.f;

			// Scoped +15% bonus crit chance for Shadow Flurry strikes
			FDuckStatBonus FlurryCrit;
			FlurryCrit.CritChance = BonusCritChance;
			const FActiveGameplayEffectHandle CritHandle = ASC->ApplyStatBonusesEffect(FlurryCrit, 1.0f, -1.f);

			bool bHitAnyTarget = false;
			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(Char);

			if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, StrikeCenter, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Radius), QParams))
			{
				TSet<AActor*> HitSet;
				for (const FOverlapResult& Res : Overlaps)
				{
					AActor* Target = Res.GetActor();
					if (!Target || HitSet.Contains(Target)) continue;
					const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
					if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

					HitSet.Add(Target);
					bHitAnyTarget = true;
					ASC->ApplyDamageToTarget(Target, 0.f, Scale, DuckTags::Damage_Physical, 1.0f, Char, nullptr);

					if (SynProfile.ElementFlags != DuckSynergyElement::None)
					{
						if (ADuckEnemyCharacter* EnemyTarget = Cast<ADuckEnemyCharacter>(Target))
						{
							EnemyTarget->ApplyElementalSynergy(Char, ASC, SynProfile.ElementFlags, BaseAP, SynProfile.ChillDuration, SynProfile.ReactionDamageBonus);
						}
					}
				}
			}

			if (CritHandle.IsValid())
			{
				ASC->RemoveActiveGameplayEffect(CritHandle);
			}

			if (RelicComp)
			{
				const FVector WaveOrigin = Char->GetActorLocation() + FlatDir * 60.f + FVector(0.f, 0.f, 28.f);
				RelicComp->NotifyPrimaryAttackFired(WaveOrigin, FlatDir, true, Scale, nullptr);
				RelicComp->SetSuppressNextAbilityUsedOrbital(true);
			}

			if (bHitAnyTarget)
			{
				if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
				{
					Juice->TriggerAsymmetricHitstop(bFinisher, true);
					Juice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_AttackSwing.SFX_AttackSwing"), StrikeCenter, 0.72f, 1.15f + ComboStep * 0.08f, 0.05f);
				}
				if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
				{
					PlayerChar->ClientPunchCamera(FlatDir, bFinisher ? 15.f : 7.5f, bFinisher ? 0.16f : 0.09f, bFinisher ? -2.4f : -0.8f);
				}
			}

			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// 5. UGA_DuckShadowFan (Umbra Blade Secondary — 5-Dagger Piercing Fan)
// ============================================================
UGA_DuckShadowFan::UGA_DuckShadowFan()
{
	AbilityDisplayName = FText::FromString(TEXT("Shadow Fan"));
	AbilityHudLabel = FText::FromString(TEXT("Daggers"));
	AbilityDescription = FText::FromString(TEXT("Fan out {Count} piercing shadow daggers in a wide arc. Each dagger deals {Damage} attack power and pierces {Pierce} foes."));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 4.5f;
	bScaleCooldownWithAttackSpeed = false;
	AttackPowerScale = 0.78f;
	ProjectileSpeed = 2500.f;
	ProjectileCount = 5;
	SpreadDegrees = 36.f; // Exact -18, -9, 0, +9, +18 deg spread!
	PierceCount = 2;
	ExplosionRadius = 0.f;
	ProcCoefficient = 0.65f;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(0.68f, 0.30f, 1.0f, 1.f);
}

// ============================================================
// 6. UGA_DuckEclipseBlink (Umbra Blade Special — Shadow Blink + Crescent Slash-Nova)
// ============================================================
UGA_DuckEclipseBlink::UGA_DuckEclipseBlink()
{
	AbilityDisplayName = FText::FromString(TEXT("Eclipse Blink"));
	AbilityHudLabel = FText::FromString(TEXT("Eclipse"));
	AbilityDescription = FText::FromString(TEXT("Blink forward through shadow with 0.5s invulnerability, detonating a guaranteed-crit crescent slash-nova for {Damage} attack power on arrival."));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 12.0f;
	AbilityAccentColor = FLinearColor(0.76f, 0.34f, 1.0f, 1.f);
}

void UGA_DuckEclipseBlink::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
}

void UGA_DuckEclipseBlink::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && ASC && Char->GetWorld())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		const FVector FlatDir = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		const FVector Origin = Char->GetActorLocation();

		Char->MulticastSpawnNiagara(Origin, FlatDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.25f);
		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);

		// Safe capsule sweep forward along FlatDir stopping cleanly before solid walls
		const float CapR = Char->GetCapsuleComponent() ? Char->GetCapsuleComponent()->GetScaledCapsuleRadius() : 42.f;
		const float CapHH = Char->GetCapsuleComponent() ? Char->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
		FVector DestLoc = Origin + FlatDir * BlinkDistance;

		FCollisionQueryParams SweepParams;
		SweepParams.AddIgnoredActor(Char);
		FHitResult SweepHit;
		if (Char->GetWorld()->SweepSingleByObjectType(
			SweepHit,
			Origin + FVector(0.f, 0.f, 36.f),
			DestLoc + FVector(0.f, 0.f, 36.f),
			FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic),
			FCollisionShape::MakeCapsule(CapR, CapHH * 0.85f),
			SweepParams))
		{
			DestLoc = SweepHit.Location - FlatDir * 35.f;
		}

		// Snap arrival cleanly to terrain so blinking across hills never clips under the ground
		FHitResult GroundHit;
		if (Char->GetWorld()->LineTraceSingleByObjectType(
			GroundHit,
			DestLoc + FVector(0.f, 0.f, 650.f),
			DestLoc - FVector(0.f, 0.f, 900.f),
			FCollisionObjectQueryParams(ECC_WorldStatic),
			SweepParams))
		{
			if (GroundHit.ImpactPoint.Z >= ADuckWorldBuilder::MinLandZ)
			{
				DestLoc.Z = GroundHit.ImpactPoint.Z + CapHH + 6.f;
			}
		}

		Char->SetActorLocation(DestLoc, false, nullptr, ETeleportType::TeleportPhysics);
		Char->MulticastPlayAnimAction(EDuckAnimAction::MeleeSwing3, 0.40f, AbilityAccentColor);
		Char->MulticastSpawnNiagara(DestLoc, FlatDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.35f);
		Char->MulticastSpawnNiagara(DestLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.25f);
		Char->MulticastSpawnVfx(DestLoc, AbilityAccentColor, 36.f, NovaRadius, 0.38f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnSlashArc(DestLoc + FVector(0.f, 0.f, 24.f), FRotator(0.f, FlatDir.Rotation().Yaw, -12.f), AbilityAccentColor, NovaRadius, 0.28f, false);
		Char->MulticastSpawnSlashArc(DestLoc + FVector(0.f, 0.f, 24.f), FRotator(0.f, FlatDir.Rotation().Yaw + 180.f, 12.f), FLinearColor(0.92f, 0.94f, 1.0f, 1.f), NovaRadius * 0.92f, 0.28f, true);

		// Guaranteed-crit crescent slash-nova via temporary +100% CritChance around the damage loop
		FDuckStatBonus GuaranteedCrit;
		GuaranteedCrit.CritChance = 1.0f;
		const FActiveGameplayEffectHandle CritHandle = ASC->ApplyStatBonusesEffect(GuaranteedCrit, 1.0f, -1.f);

		bool bHitAny = false;
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QParams;
		QParams.AddIgnoredActor(Char);
		if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, DestLoc, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(NovaRadius), QParams))
		{
			TSet<AActor*> HitSet;
			for (const FOverlapResult& Res : Overlaps)
			{
				AActor* Target = Res.GetActor();
				if (!Target || HitSet.Contains(Target)) continue;
				const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
				if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

				HitSet.Add(Target);
				bHitAny = true;
				ASC->ApplyDamageToTarget(Target, 0.f, AttackPowerScale, DuckTags::Damage_Arcane, 1.0f, Char, nullptr);
			}
		}

		if (CritHandle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(CritHandle);
		}

		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact"), DestLoc, 0.95f, 1.18f, 0.06f);
			if (bHitAny) Juice->TriggerAsymmetricHitstop(true, true);
		}
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(FlatDir, 22.f, 0.22f, 7.5f);
		}

		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// 7. UGA_DuckThornLance (Verdant Warden Primary — Homing Emerald Spirit Bolts)
// ============================================================
UGA_DuckThornLance::UGA_DuckThornLance()
{
	AbilityDisplayName = FText::FromString(TEXT("Thorn Lance"));
	AbilityHudLabel = FText::FromString(TEXT("Thorn"));
	AbilityDescription = FText::FromString(TEXT("Launch emerald spirit lances for {Damage} attack power that curve smoothly toward enemies and active boss pylons."));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.30f;
	bScaleCooldownWithAttackSpeed = true;
	AttackPowerScale = 0.92f;
	ProjectileSpeed = 1850.f;
	ProjectileCount = 1;
	bHoming = true;
	HomingStrength = 6.5f;
	ProcCoefficient = 1.0f;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(0.18f, 0.90f, 0.52f, 1.f);
}

// ============================================================
// 8. UGA_DuckGaleCyclone (Verdant Warden Secondary — Wind Cyclone + Self-Heal + Haste)
// ============================================================
UGA_DuckGaleCyclone::UGA_DuckGaleCyclone()
{
	AbilityDisplayName = FText::FromString(TEXT("Gale Cyclone"));
	AbilityHudLabel = FText::FromString(TEXT("Cyclone"));
	AbilityDescription = FText::FromString(TEXT("Unleash an emerald gale for {Damage} attack power with heavy knockback, restoring {Heal} HP and granting brief wind haste."));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 6.0f;
	AbilityAccentColor = FLinearColor(0.22f, 0.94f, 0.62f, 1.f);
}

void UGA_DuckGaleCyclone::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Heal"), FMath::RoundToInt(HealAmount));
}

void UGA_DuckGaleCyclone::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && ASC)
	{
		const FVector Origin = Char->GetActorLocation();
		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.38f, AbilityAccentColor);
		Char->MulticastSpawnVfx(Origin, AbilityAccentColor, 30.f, CycloneRadius, 0.44f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), 1.35f);

		// Restore +28 HP and grant brief 3s grove haste
		ASC->ApplyHealToSelf(HealAmount);
		FDuckStatBonus HasteBuff;
		HasteBuff.MoveSpeed = 125.f;
		HasteBuff.AttackSpeed = 0.20f;
		ASC->ApplyStatBonusesEffect(HasteBuff, 1.0f, 3.0f);

		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QParams;
		QParams.AddIgnoredActor(Char);

		if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, Origin, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(CycloneRadius), QParams))
		{
			TSet<AActor*> HitSet;
			for (const FOverlapResult& Res : Overlaps)
			{
				AActor* Target = Res.GetActor();
				if (!Target || HitSet.Contains(Target)) continue;
				const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
				if (!Target->IsA<ADuckEnemyCharacter>() && !(Pylon && Pylon->IsPylonActive())) continue;

				HitSet.Add(Target);
				ASC->ApplyDamageToTarget(Target, 0.f, AttackPowerScale, DuckTags::Damage_Arcane, 0.85f, Char, nullptr);

				if (ACharacter* TargetChar = Cast<ACharacter>(Target))
				{
					const FVector Push = (Target->GetActorLocation() - Origin).GetSafeNormal2D();
					TargetChar->LaunchCharacter(Push * 960.f + FVector(0.f, 0.f, 320.f), false, false);
				}
			}
		}

		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime"), Origin, 0.72f, 1.12f, 0.06f);
		}
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(FVector::UpVector, 14.f, 0.16f, 3.0f);
		}

		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// 9. UGA_DuckSanctuaryTotem (Verdant Warden Special — Emerald Sanctuary Spire)
// ============================================================
UGA_DuckSanctuaryTotem::UGA_DuckSanctuaryTotem()
{
	AbilityDisplayName = FText::FromString(TEXT("Sanctuary Spire"));
	AbilityHudLabel = FText::FromString(TEXT("Spire"));
	AbilityDescription = FText::FromString(TEXT("Summon an emerald Sanctuary Spire that zaps foes and pulses +12 HP and +10 Barrier every 1.5s to nearby allies."));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 16.0f;
	AbilityAccentColor = FLinearColor(0.20f, 0.92f, 0.56f, 1.f);
}

void UGA_DuckSanctuaryTotem::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Duration"), 15);
}

void UGA_DuckSanctuaryTotem::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	ADuckCharacterBase* Char = GetDuckCharacter();
	if (Char && Char->HasAuthority() && Char->GetWorld())
	{
		const FVector SpawnLoc = Char->GetActorLocation() + Char->GetActorForwardVector() * 190.f;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		Params.Instigator = Char;
		Params.Owner = Char;
		if (ADuckTurretActor* Spire = Char->GetWorld()->SpawnActor<ADuckTurretActor>(SpawnLoc, FRotator::ZeroRotator, Params))
		{
			Spire->ConfigureAsSanctuarySpire();
		}
		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.38f, AbilityAccentColor);
		Char->MulticastSpawnNiagara(SpawnLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive")), 1.25f);
		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime"), SpawnLoc, 0.85f, 1.04f, 0.06f);
		}
		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}
