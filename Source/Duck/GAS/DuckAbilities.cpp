#include "GAS/DuckAbilities.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckTurretActor.h"
#include "Combat/DuckVfxBurst.h"
#include "Character/DuckCharacterBase.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemGlobals.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/OverlapResult.h"
#include "TimerManager.h"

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

		for (int32 i = 0; i < FMath::Max(1, ProjectileCount); ++i)
		{
			float YawOffset = 0.f;
			if (ProjectileCount > 1)
			{
				const float Step = SpreadDegrees / FMath::Max(1, ProjectileCount - 1);
				YawOffset = -SpreadDegrees * 0.5f + Step * i;
			}
			const FRotator ShotRot = BaseRot + FRotator(0.f, YawOffset, 0.f);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

			if (ADuckProjectile* Proj = Avatar->GetWorld()->SpawnActor<ADuckProjectile>(StartLoc, ShotRot, Params))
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
					nullptr);
			}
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
		Char->PlayAttackPulse(AbilityAccentColor);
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
	StaminaCost = 15.f;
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
					if (!Target->IsA<ADuckEnemyCharacter>() && !Target->IsA<ADuckBossPylon>()) continue;

					HitSet.Add(Target);
					bHitAnyTarget = true;
					ASC->ApplyDamageToTarget(Target, 0.f, Scale, DuckTags::Damage_Physical, 1.0f, Char, nullptr);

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
// UGA_DuckDash
// ============================================================
UGA_DuckDash::UGA_DuckDash()
{
	AbilityDisplayName = FText::FromString(TEXT("Phase Dash"));
	AbilityHudLabel = FText::FromString(TEXT("Dash"));
	AbilityDescription = FText::FromString(TEXT("Dash in your movement direction, briefly becoming invulnerable."));
	ShortKeyLabel = TEXT("SHIFT");
	AbilityInputTag = DuckTags::Ability_Utility;
	CooldownTag = DuckTags::Cooldown_Utility;
	BaseCooldown = 2.6f;
	StaminaCost = 20.f;
	AbilityAccentColor = FLinearColor(0.35f, 1.0f, 0.85f, 1.f);
}

void UGA_DuckDash::ActivateAbility(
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
		FVector DashDir = Char->GetLastMovementInputVector();
		if (DashDir.IsNearlyZero())
		{
			DashDir = Char->GetActorForwardVector();
		}
		DashDir = FVector(DashDir.X, DashDir.Y, 0.f).GetSafeNormal();

		Char->LaunchCharacter(DashDir * DashImpulse + FVector(0.f, 0.f, 140.f), true, false);
		if (Char->HasAuthority())
		{
			Char->MulticastPlayAnimAction(EDuckAnimAction::DashRoll, 0.34f, AbilityAccentColor);
			Char->MulticastSpawnNiagara(Char->GetActorLocation(), DashDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.0f);
			if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
			{
				PlayerChar->ClientPunchCamera(-DashDir, 10.f, 0.14f, 10.f);
			}
		}

		if (Char->HasAuthority() && ASC)
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, InvulnDuration, 1.0f);

			FGameplayEventData DodgePayload;
			DodgePayload.EventTag = DuckTags::Event_Combat_OnDodge;
			DodgePayload.Instigator = Char;
			DodgePayload.Target = Char;
			UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Char, DuckTags::Event_Combat_OnDodge, DodgePayload);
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
	AbilityDescription = FText::FromString(TEXT("Release a shockwave for {Damage} attack power that knocks back and stuns nearby enemies. Grants you {Shield} shield."));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 4.5f;
	StaminaCost = 20.f;
	AbilityAccentColor = FLinearColor(1.0f, 0.78f, 0.15f, 1.f);
}

void UGA_DuckAoEBlast::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Shield"), FMath::RoundToInt(ShieldAmount));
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
					if (!Target->IsA<ADuckEnemyCharacter>() && !Target->IsA<ADuckBossPylon>()) continue;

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
	StaminaCost = 25.f;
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
		const FVector FlatDir = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();

		Char->LaunchCharacter(FlatDir * 1100.f + FVector(0.f, 0.f, 680.f), true, true);
		if (Char->HasAuthority())
		{
			Char->MulticastPlayAnimAction(EDuckAnimAction::LeapSlamAir, 0.58f, AbilityAccentColor);
			Char->MulticastSpawnNiagara(Char->GetActorLocation(), FlatDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.25f);
		}

		if (Char->HasAuthority())
		{
			if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
			{
				ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 0.65f, 1.0f);
			}
			Char->GetWorldTimerManager().SetTimer(SlamTimerHandle, this, &UGA_DuckLeapSlam::ExecuteSlamImpact, 0.58f, false);
			BroadcastAbilityUsedEvent();
			return;
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckLeapSlam::ExecuteSlamImpact()
{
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
				if (!Target->IsA<ADuckEnemyCharacter>() && !Target->IsA<ADuckBossPylon>()) continue;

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
	StaminaCost = 20.f;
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
