#include "GAS/DuckAbilities.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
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

	bool IsValidCombatTarget(const AActor* Actor)
	{
		if (!IsValid(Actor)) return false;
		if (const ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Actor))
		{
			return !Enemy->IsDead() && !Enemy->IsBurrowed();
		}
		if (const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Actor))
		{
			return Pylon->IsPylonActive();
		}
		return false;
	}

	bool IsTargetDeadOrInactive(const AActor* Actor)
	{
		if (!IsValid(Actor)) return true;
		if (const ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Actor))
		{
			if (Enemy->IsDead()) return true;
			if (const UDuckAttributeSet* AS = Enemy->GetDuckAttributeSet())
			{
				return AS->GetHealth() <= 0.f;
			}
			return false;
		}
		if (const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Actor))
		{
			return !Pylon->IsPylonActive();
		}
		return true;
	}

	// Shares of Attack Power, used by the hits and by the Alt details.
	constexpr float KnuckleScales[] = {1.10f, 1.20f, 1.95f};
	constexpr float ReaveScales[] = {0.95f, 1.10f, 1.65f};
	constexpr float AcidPoolScale = 0.55f;
	constexpr float OmnislashSideRatio = 0.85f;

	float GetCharacterAttackPower(const UDuckAbilitySystemComponent* ASC, float Fallback = 25.f)
	{
		if (ASC)
		{
			if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
			{
				return FMath::Max(1.f, AS->GetAttackPower());
			}
		}
		return Fallback;
	}

	FVector ResolveDashDirection(ADuckPlayerCharacter* Char, const FVector& AimFallbackDir)
	{
		if (!Char || !Char->GetCharacterMovement()) return FVector::ForwardVector;
		FVector Dir = Char->GetPendingMovementInputVector().GetSafeNormal2D();
		if (Dir.IsNearlyZero())
		{
			Dir = Char->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
		}
		if (Dir.IsNearlyZero())
		{
			Dir = AimFallbackDir.GetSafeNormal2D();
		}
		if (Dir.IsNearlyZero())
		{
			Dir = Char->GetActorForwardVector().GetSafeNormal2D();
		}
		return Dir.IsNearlyZero() ? FVector::ForwardVector : Dir;
	}

	// How far the hero can teleport along Direction. Slides up slopes, stops at walls and never ends inside something.
	FVector FindTeleportPoint(const ADuckPlayerCharacter& Char, FVector Direction, float Distance)
	{
		const UCharacterMovementComponent& Move = *Char.GetCharacterMovement();
		float Radius, HalfHeight;
		Char.GetCapsuleComponent()->GetScaledCapsuleSize(Radius, HalfHeight);
		// Looking down while standing still means straight ahead.
		if (Move.IsMovingOnGround() && Direction.Z < 0.) Direction = Direction.GetSafeNormal2D();
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(&Char);
		const FCollisionShape Body = FCollisionShape::MakeCapsule(Radius * 0.9f, HalfHeight * 0.9f);
		FVector Here = Char.GetActorLocation();
		for (int32 Step = 0; Step < 4 && Distance > 5.f; ++Step)
		{
			FHitResult Hit;
			if (!Char.GetWorld()->SweepSingleByObjectType(Hit, Here, Here + Direction * Distance, FQuat::Identity,
				FCollisionObjectQueryParams(ECC_WorldStatic), Body, Query))
			{
				return Here + Direction * Distance;
			}
			if (Hit.bStartPenetrating) break;
			Here = Hit.Location + Hit.ImpactNormal * 2.f;
			Distance -= Hit.Distance;
			if (Hit.ImpactNormal.Z < Move.GetWalkableFloorZ()) break;
			Direction = FVector::VectorPlaneProject(Direction, Hit.ImpactNormal).GetSafeNormal();
		}
		return Here;
	}

	// A swing steps forward, but swinging again and again in the air must not add up to flight.
	float LungeSpeed(const ADuckCharacterBase* Char, const FVector& Direction, float Wanted)
	{
		constexpr float Limit = 900.f;
		return FMath::Clamp(Limit - FVector::DotProduct(Char->GetVelocity(), Direction), 0.f, Wanted);
	}

	void EmitDodgeCombatEvent(ADuckPlayerCharacter* Char)
	{
		if (!Char || !Char->HasAuthority()) return;
		FGameplayEventData DodgePayload;
		DodgePayload.EventTag = DuckTags::Event_Combat_OnDodge;
		DodgePayload.Instigator = Char;
		DodgePayload.Target = Char;
		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Char, DuckTags::Event_Combat_OnDodge, DodgePayload);
		if (UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char))
		{
			RelicComp->SetSuppressNextAbilityUsedOrbital(true);
		}
	}

	AActor* FindAimedCombatTarget(UWorld* World, const FVector& StartLoc, const FVector& AimDir, float MaxRange, float MinDot = 0.65f, const TArray<AActor*>* Claimed = nullptr)
	{
		if (!World) return nullptr;
		AActor* Best = nullptr;
		float BestScore = FLT_MAX;

		auto EvaluateCandidate = [&](AActor* Cand)
		{
			if (Claimed && Claimed->Contains(Cand)) return;
			const FVector Delta = (Cand->GetActorLocation() + FVector(0.f, 0.f, 50.f)) - StartLoc;
			const float Dist = Delta.Size();
			if (Dist > MaxRange || Dist < 10.f) return;
			const float Dot = FVector::DotProduct(Delta / Dist, AimDir);
			if (Dot < MinDot) return;
			const float Score = Dist * (1.28f - Dot);
			if (Score < BestScore && (!Claimed || !World->LineTraceTestByObjectType(StartLoc, Cand->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))))
			{
				BestScore = Score;
				Best = Cand;
			}
		};

		for (TActorIterator<ADuckBossPylon> It(World); It; ++It)
		{
			if (*It && (*It)->IsPylonActive()) EvaluateCandidate(*It);
		}
		for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
		{
			if (*It && !(*It)->IsDead() && !(*It)->IsBurrowed()) EvaluateCandidate(*It);
		}
		return Best;
	}

	FVector ResolveAimedGroundPoint(UWorld* World, AActor* IgnoredActor, const FVector& StartLoc, const FVector& AimDir, float MaxRange, float FallbackDist)
	{
		if (!World) return StartLoc + AimDir * FallbackDist;

		const FVector TraceEnd = StartLoc + AimDir * MaxRange;
		FCollisionQueryParams Params;
		if (IgnoredActor) Params.AddIgnoredActor(IgnoredActor);

		TArray<FHitResult> PawnHits;
		if (World->LineTraceMultiByObjectType(PawnHits, StartLoc, TraceEnd, FCollisionObjectQueryParams(ECC_Pawn), Params))
		{
			for (const FHitResult& PH : PawnHits)
			{
				if (IsValidCombatTarget(PH.GetActor()))
				{
					return PH.GetActor()->GetActorLocation();
				}
			}
		}

		FHitResult WorldHit;
		if (World->LineTraceSingleByObjectType(WorldHit, StartLoc, TraceEnd, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			return WorldHit.ImpactPoint;
		}

		const FVector FlatAim = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		const FVector BaseOrigin = IgnoredActor ? IgnoredActor->GetActorLocation() : StartLoc;
		return BaseOrigin + (FlatAim.IsNearlyZero() ? FVector::ForwardVector : FlatAim) * FMath::Min(MaxRange, FallbackDist);
	}

	FVector FindTerrainSafePoint(UWorld* World, ADuckCharacterBase* Char, const FVector& DesiredLoc, const FVector& FallbackLoc)
	{
		if (!World || !Char) return FallbackLoc;

		const float CapHH = Char->GetCapsuleComponent() ? Char->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Char);

		FVector OutLoc = DesiredLoc;
		FHitResult GroundHit;
		// Inside a cave the ground is below the roof, not on top of it.
		FHitResult Roof;
		const FVector Eye = Char->GetActorLocation();
		const float Above = World->LineTraceSingleByObjectType(Roof, Eye, Eye + FVector(0.f, 0.f, 750.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params)
			? FMath::Max(60.f, Roof.Distance - 100.f) : 650.f;
		if (World->LineTraceSingleByObjectType(
			GroundHit,
			DesiredLoc + FVector(0.f, 0.f, Above),
			DesiredLoc - FVector(0.f, 0.f, 900.f),
			FCollisionObjectQueryParams(ECC_WorldStatic),
			Params))
		{
			if (GroundHit.ImpactPoint.Z >= ADuckWorldBuilder::MinLandZ)
			{
				OutLoc.Z = GroundHit.ImpactPoint.Z + CapHH + 6.f;
				return OutLoc;
			}
		}
		return FallbackLoc;
	}
}

// ============================================================
// HERO 1 (Strider -> RICOCHET) PRIMARY: LONGSHOT REVOLVER
// ============================================================
UGA_DuckProjectileAttack::UGA_DuckProjectileAttack()
{
	AbilityDisplayName = FText::FromString(TEXT("Longshot Revolver"));
	AbilityHudLabel = FText::FromString(TEXT("Revolver"));
	AbilityDescription = FText::FromString(TEXT("Fire one heavy round for {Damage} AP. After a Gunslinger Roll, the next shot fans the hammer instead: {Shots} rounds of {FanDamage} AP each. Hits from behind always crit."));
	ProcCoefficient = 1.f;
	SecondaryProcCoefficient = 0.4f;
	ProcDetail = FText::FromString(TEXT("{Proc} per shot, {Proc2} per fanned round"));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.8f;
	bScaleCooldownWithAttackSpeed = true;
	AttackPowerScale = 1.6f;
	ProjectileSpeed = 8500.f;
	ProjectileCount = 1;
	SpreadDegrees = 0.f;
	PierceCount = 0;
	ExplosionRadius = 0.f;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(1.0f, 0.76f, 0.22f, 1.f);
}

void UGA_DuckProjectileAttack::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Shots"), RollShotCount);
	Args.Add(TEXT("FanDamage"), FText::AsPercent(AttackPowerScale * RollShotRatio));
}

TArray<FDuckDamagePart> UGA_DuckProjectileAttack::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Shot"), .Scales = {AttackPowerScale}, .SplitVolley = 1},
		{.Label = TEXT("After a roll"), .Scales = {AttackPowerScale * RollShotRatio}, .Count = RollShotCount, .SplitVolley = 3}};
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

	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	const int32 FanShots = Char ? Char->GetRollShots() : 0;
	if (Char && Char->HasAuthority() && Char->GetWorld())
	{
		Char->LoadRollShots(0);
		FireRound(*Char, FanShots, true);
		if (FanShots > 1)
		{
			// The timer belongs to the hero. This ability is over long before the cylinder is empty.
			Char->GetWorldTimerManager().SetTimer(FanTimer, FTimerDelegate::CreateWeakLambda(Char,
				[this, WeakThis = TWeakObjectPtr<UGA_DuckProjectileAttack>(this), Char, Left = FanShots - 1]() mutable
				{
					if (!WeakThis.IsValid() || Char->IsDead() || Left <= 0) return;
					FireRound(*Char, RollShotCount, false);
					if (--Left <= 0) Char->GetWorldTimerManager().ClearTimer(FanTimer);
				}), FanInterval, true);
		}
		BroadcastAbilityUsedEvent();
	}

	if (Char)
	{
		Char->PlayAttackPulseWithSound(AbilityAccentColor, TEXT("/Game/Duck/Audio/SFX_RevolverShot.SFX_RevolverShot"), 0.85f, 0.04f);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckProjectileAttack::FireRound(ADuckPlayerCharacter& Char, int32 FanShots, bool bFirst)
{
	const bool bFan = FanShots > 0;
	const float Damage = AttackPowerScale * (bFan ? RollShotRatio : 1.f);
	FVector StartLoc;
	const FVector AimDir = GetAimDirection(StartLoc);
	FRotator ShotRot = AimDir.Rotation();
	if (bFan && !bFirst) ShotRot += FRotator(FMath::FRandRange(-0.9f, 0.9f), FMath::FRandRange(-0.9f, 0.9f), 0.f);
	const FTransform SpawnTransform(ShotRot, StartLoc);
	UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(&Char);

	if (ADuckProjectile* Round = Char.GetWorld()->SpawnActorDeferred<ADuckProjectile>(
		ADuckProjectile::StaticClass(), SpawnTransform, &Char, &Char, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Round->ConfigureProjectile(&Char, 0.f, Damage, ProjectileSpeed, AbilityAccentColor, true, ElementTag,
			bFan ? SecondaryProcCoefficient : ProcCoefficient, PierceCount, ExplosionRadius, nullptr);
		Round->bMainAttack = true;
		Round->VisualStyle = EDuckProjectileStyle::CrystalShard;
		Round->VisualScale = bFan ? 1.05f : 1.6f;
		Round->bBackstabCrit = true;
		if (RelicComp) RelicComp->StampRangedProjectile(Round, bFan ? 3 : 1);
		Round->FinishSpawning(SpawnTransform);
	}

	if (RelicComp && bFirst)
	{
		RelicComp->NotifyPrimaryAttackFired(StartLoc, AimDir, false, Damage * FMath::Max(1, FanShots), nullptr);
		RelicComp->SetSuppressNextAbilityUsedOrbital(true);
	}

	Char.MulticastPlayAnimAction(EDuckAnimAction::RangedShot, bFan ? FanInterval : 0.34f, AbilityAccentColor);
	Char.MulticastMuzzleFlash(StartLoc, ShotRot, AbilityAccentColor, bFan ? 0.55f : 0.95f);
	Char.ClientPunchCamera(-AimDir, bFan ? 7.f : 17.f, bFan ? 0.07f : 0.15f, bFan ? -1.4f : -3.2f);
	if (!bFirst)
	{
		Char.MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_RevolverShot.SFX_RevolverShot")), StartLoc, 0.6f, FMath::FRandRange(1.12f, 1.22f));
	}
}

// ============================================================
// HERO 1 (Strider -> RICOCHET) SECONDARY: RICOCHET GLAIVE
// ============================================================
UGA_DuckChronoRail::UGA_DuckChronoRail()
{
	AbilityDisplayName = FText::FromString(TEXT("Ricochet Glaive"));
	AbilityHudLabel = FText::FromString(TEXT("Glaive"));
	AbilityDescription = FText::FromString(TEXT("Throw a spinning neon-cyan chakram for {Damage} AP that bounces between foes within 11.5 m, up to {Bounces} times. Every bounce hits {Ramp} harder. A longer effect duration adds bounces."));
	ProcCoefficient = 0.5f;
	ProcDetail = FText::FromString(TEXT("{Proc} per bounce"));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 3.8f;
	bScaleCooldownWithAttackSpeed = false;
	AttackPowerScale = 1.45f;
	ProjectileSpeed = 2400.f;
	ProjectileCount = 1;
	SpreadDegrees = 0.f;
	PierceCount = 0;
	ExplosionRadius = 0.f;
	bHoming = true;
	HomingStrength = 5.5f;
	ElementTag = DuckTags::Damage_Lightning;
	AbilityAccentColor = FLinearColor(0.16f, 0.96f, 1.0f, 1.f);
}

void UGA_DuckChronoRail::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Bounces"), GetBounces(DurationScale));
	Args.Add(TEXT("Ramp"), FText::AsPercent(GlaiveBounceRamp));
}

TArray<FDuckDamagePart> UGA_DuckChronoRail::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("First foe"), .Scales = {AttackPowerScale}, .SplitVolley = 1},
		{.Label = TEXT("Last bounce"), .Scales = {AttackPowerScale * FMath::Pow(1.f + GlaiveBounceRamp, static_cast<float>(GetBounces(DurationScale)))}}};
}

void UGA_DuckChronoRail::ActivateAbility(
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
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, 2600.f);
		const FRotator BaseRot = AimDir.Rotation();
		AActor* InitialTarget = FindAimedCombatTarget(Char->GetWorld(), StartLoc, AimDir, Reach(2400.f), 0.60f);

		ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char);
		const FTransform SpawnTransform(BaseRot, StartLoc);
		if (ADuckProjectile* Glaive = Char->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
			ADuckProjectile::StaticClass(), SpawnTransform, Char, Char,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Glaive->ConfigureProjectile(
				Char,
				0.f,
				AttackPowerScale,
				ProjectileSpeed,
				AbilityAccentColor,
				true,
				DuckTags::Damage_Lightning,
				ProcCoefficient,
				0,
				0.f,
				InitialTarget);

			Glaive->VisualStyle = EDuckProjectileStyle::CrescentWave;
			Glaive->VisualScale = 1.25f;
			Glaive->bSpinHorizontal = true;
			Glaive->RemainingBounces = GetBounces(UDuckRelicComponent::GetDurationScale(Char));
			Glaive->BounceRange = Reach(GlaiveBounceRange);
			Glaive->BounceDamageRamp = GlaiveBounceRamp;
			Glaive->HomingTurnRate = HomingStrength;

			if (UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char))
			{
				RelicComp->StampRangedProjectile(Glaive, 1);
			}
			Glaive->FinishSpawning(SpawnTransform);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::RangedShot, 0.28f, AbilityAccentColor);
		Char->MulticastMuzzleFlash(StartLoc, BaseRot, AbilityAccentColor, 0.55f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_EnergyWaveSlash.SFX_EnergyWaveSlash")), StartLoc, 0.80f, 1.18f);
		if (PlayerChar)
		{
			PlayerChar->ClientPunchCamera(-AimDir, 10.f, 0.13f, -1.5f);
		}
		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 0 (Aegis -> IRONBEAK) PRIMARY: ROCKET KNUCKLE
// ============================================================
UGA_DuckMeleeCombo::UGA_DuckMeleeCombo()
{
	AbilityDisplayName = FText::FromString(TEXT("Rocket Knuckle"));
	AbilityHudLabel = FText::FromString(TEXT("Knuckle"));
	AbilityDescription = FText::FromString(TEXT("Punch for 110%, 120%, then 195% AP. The second punch reels in smaller foes for a launching uppercut."));
	ProcCoefficient = 1.f;
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.36f;
	bScaleCooldownWithAttackSpeed = true;
	AbilityAccentColor = FLinearColor(1.0f, 0.56f, 0.14f, 1.f);
}

void UGA_DuckMeleeCombo::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(BaseAttackScale));
	Args.Add(TEXT("FinisherBonus"), FText::AsPercent(FinisherDamageMultiplier - 1.f));
}

TArray<FDuckDamagePart> UGA_DuckMeleeCombo::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Punches"), .Scales = TArray<float>(KnuckleScales, 3), .SplitVolley = FDuckDamagePart::MeleeHit}};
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
	if (Char && Char->GetWorld())
	{
		const double Now = Char->GetWorld()->GetTimeSeconds();
		ComboStep = (Now - LastSwingTime < 1.30) ? ((ComboStep + 1) % 3) : 0;
		LastSwingTime = Now;

		const bool bFinisher = (ComboStep == 2);
		const float Scale = KnuckleScales[ComboStep];
		const float Radius = Reach(bFinisher ? ShockConeRadius : (ComboStep == 1 ? CleaveRadius * 1.35f : CleaveRadius));
		const FLinearColor Color = bFinisher ? FLinearColor(1.0f, 0.78f, 0.16f, 1.f) : AbilityAccentColor;

		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		const FVector FlatDir = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		const FVector SafeDir = FlatDir.IsNearlyZero() ? Char->GetActorForwardVector().GetSafeNormal2D() : FlatDir;
		const FVector CleaveCenter = Char->GetActorLocation() + SafeDir * Reach(bFinisher ? 185.f : CleaveForwardOffset) + FVector(0.f, 0.f, 20.f);

		// Heavy hydraulic piston lunge
		Char->LaunchCharacter(SafeDir * LungeSpeed(Char, SafeDir, bFinisher ? 560.f : 290.f), false, false);
		Char->PlayAttackPulse(Color);

		if (Char->HasAuthority())
		{
			const EDuckAnimAction SwingAction = (ComboStep == 0)
				? EDuckAnimAction::MeleeSwing1
				: (ComboStep == 1 ? EDuckAnimAction::MeleeSwing2 : EDuckAnimAction::MeleeSwing3);
			const float SwingDur = bFinisher ? 0.44f : 0.32f;
			Char->MulticastPlayAnimAction(SwingAction, SwingDur, Color);

			const float SlashRoll = (ComboStep == 0) ? -10.f : (ComboStep == 1 ? 18.f : 84.f);
			const FRotator SlashRot(0.f, SafeDir.Rotation().Yaw, SlashRoll);
			const FVector SlashOrigin = Char->GetActorLocation() + SafeDir * 68.f + FVector(0.f, 0.f, bFinisher ? 34.f : 18.f);
			Char->MulticastSpawnSlashArc(SlashOrigin, SlashRot, Color, Radius, bFinisher ? 0.28f : 0.20f, ComboStep == 1);

			if (bFinisher)
			{
				Char->MulticastSpawnVfx(CleaveCenter, Color, 32.f, Radius * 1.15f, 0.36f, EDuckVfxShape::ShockwaveRing);
				Char->MulticastSpawnNiagara(CleaveCenter, SlashRot, FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.35f);
				Char->MulticastSpawnNiagara(CleaveCenter, SlashRot, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.20f);
				Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam")), CleaveCenter, 0.85f, 1.08f);
			}
		}

		if (Char->HasAuthority() && ASC)
		{
			UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char);
			const FDuckSynergyProfile Relics = RelicComp ? RelicComp->GetSynergyProfile() : FDuckSynergyProfile{};
			if (RelicComp)
			{
				const FVector WaveOrigin = Char->GetActorLocation() + SafeDir * 64.f + FVector(0.f, 0.f, 32.f);
				RelicComp->NotifyPrimaryAttackFired(WaveOrigin, SafeDir, true, Scale, nullptr);
				RelicComp->SetSuppressNextAbilityUsedOrbital(true);
			}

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
					if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;

					if (Char->GetWorld()->LineTraceTestByObjectType(Char->GetActorLocation(), Target->GetActorLocation(),
						FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
					HitSet.Add(Target);
					bHitAnyTarget = true;
					ASC->ApplyDamageToTarget(Target, 0.f, Scale, DuckTags::Damage_Physical, ProcCoefficient, Char, nullptr, nullptr, NAME_None, true);
					if (RelicComp) RelicComp->NotifyMeleeHit(Target, Scale, ProcCoefficient);

					if (ComboStep == 1)
					{
						auto* Foe = Cast<ADuckEnemyCharacter>(Target);
						if (Foe && !Foe->IsDead() && !Foe->IsBoss())
						{
							const FVector Hook = Char->GetActorLocation() + SafeDir * 155.f;
							const FVector Pull = Hook - Foe->GetActorLocation();
							const FVector Force = Pull.GetSafeNormal2D() * FMath::Min(Pull.Size2D() * 4., 950.);
							Foe->LaunchCharacter(Force + FVector(0,0,115), true, true);
							Char->MulticastSpawnBeam(Hook, Foe->GetActorLocation(), Color, 10.f, .18f);
						}
					}
					else if (bFinisher)
					{
						if (ADuckEnemyCharacter* EnemyTarget = Cast<ADuckEnemyCharacter>(Target))
						{
							if (!EnemyTarget->IsBoss())
							{
								const FVector PushDir = (Target->GetActorLocation() - Char->GetActorLocation()).GetSafeNormal2D();
								const FVector LaunchDir = PushDir.IsNearlyZero() ? SafeDir : PushDir;
								EnemyTarget->LaunchCharacter(LaunchDir * 780.f + FVector(0.f, 0.f, 300.f), false, false);
							}
						}
					}
				}
			}

			if (bHitAnyTarget)
			{
				if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
				{
					Juice->TriggerAsymmetricHitstop(bFinisher, true);
				}
				if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
				{
					PlayerChar->ClientPunchCamera(SafeDir, bFinisher ? 24.f : 12.f, bFinisher ? 0.22f : 0.12f, bFinisher ? -4.2f : -1.6f);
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
// BASE UTILITY: UGA_DuckDash (2-charge pool & OnDodge contract)
// ============================================================
UGA_DuckDash::UGA_DuckDash()
{
	AbilityDisplayName = FText::FromString(TEXT("Phase Dash"));
	AbilityHudLabel = FText::FromString(TEXT("Dash"));
	AbilityDescription = FText::FromString(TEXT("Dash in your movement direction with brief invulnerability. Holds up to 2 charges (2.0s recharge each)."));
	ShortKeyLabel = TEXT("SHIFT");
	AbilityInputTag = DuckTags::Ability_Utility;
	CooldownTag = DuckTags::Cooldown_Utility;
	BaseCooldown = 0.25f;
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

	const FVector DashDir = ResolveDashDirection(Char, Char->GetActorForwardVector());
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
			EmitDodgeCombatEvent(Char);
			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 0 (IRONBEAK) SHIFT: OVERDRIVE PILEBUNKER
// ============================================================
UGA_DuckOverdrivePilebunker::UGA_DuckOverdrivePilebunker()
{
	AbilityDisplayName = FText::FromString(TEXT("Overdrive Pilebunker"));
	AbilityHudLabel = FText::FromString(TEXT("Bunker"));
	AbilityDescription = FText::FromString(TEXT("Ram through foes for {Damage} AP and a 1 s stun. In the air it adds to the speed you already have. Jump during the dash while holding {Key} to flip up and dive, hitting everyone you touch for {Dive} AP."));
	ProcCoefficient = 1.f;
	DashSpeed = 3050.f;
	DashDuration = 0.24f;
	InvulnDuration = 0.42f;
	AbilityAccentColor = FLinearColor(1.0f, 0.62f, 0.14f, 1.f);
}

void UGA_DuckOverdrivePilebunker::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(BaseDamageScale));
	Args.Add(TEXT("Dive"), FText::AsPercent(ADuckPlayerCharacter::DiveDamageScale));
	Args.Add(TEXT("Key"), FText::FromString(ShortKeyLabel));
}

TArray<FDuckDamagePart> UGA_DuckOverdrivePilebunker::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Ram"), .Scales = {BaseDamageScale}}, {.Label = TEXT("Dive"), .Scales = {ADuckPlayerCharacter::DiveDamageScale}}};
}

void UGA_DuckOverdrivePilebunker::ActivateAbility(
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

	FVector DummyStart;
	const FVector AimDir = GetAimDirection(DummyStart);
	const FVector DashDir = ResolveDashDirection(Char, AimDir);
	UDuckPlayerMovement* Movement = Char->GetDuckMovement();
	if (Movement->IsFalling())
	{
		Movement->StartBurst(DashDir, DashSpeed, DashDuration);
		Char->LastDashDirection = DashDir;
		if (Char->IsLocallyControlled())
		{
			Char->PunchCamera(-DashDir, 9.f, 0.12f, 6.f);
			UDuckCombatJuiceComponent::PlayWorldSfx(Char->GetWorld(), TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"), Char->GetActorLocation(), 0.85f, 0.92f, 0.04f);
		}
	}
	else
	{
		Char->BeginPhaseDash(DashDir, DashSpeed, DashDuration);
	}
	Movement->AllowDive(DashDuration + 0.3f);

	if (Char->HasAuthority())
	{
		CleanupPilebunkerTimer();
		Char->ConsumeDashCharge();

		PilebunkerHitActors.Reset();
		PilebunkerPrevLoc = Char->GetActorLocation();
		PilebunkerDir = DashDir;
		PilebunkerElapsed = 0.f;

		const FLinearColor ChargeCol = AbilityAccentColor;

		Char->MulticastPlayAnimAction(EDuckAnimAction::DashRoll, DashDuration + 0.08f, ChargeCol);
		Char->MulticastSpawnNiagara(Char->GetActorLocation(), DashDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.25f);
		Char->MulticastSpawnColoredNiagara(Char->GetActorLocation(), DashDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst")), 1.0f, ChargeCol);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc")), Char->GetActorLocation(), 0.90f, 0.95f);
		Char->ClientPunchCamera(DashDir, 14.f, 0.18f, 5.5f);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, DashDuration, 1.0f);
			EmitDodgeCombatEvent(Char);
			BroadcastAbilityUsedEvent();
		}

		// Immediate sweep + server multi-tick sweep along the full jet-charge path
		TickPilebunkerSweep();
		Char->GetWorldTimerManager().SetTimer(PilebunkerTimerHandle, this, &UGA_DuckOverdrivePilebunker::TickPilebunkerSweep, 0.03f, true);
		return;
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckOverdrivePilebunker::TickPilebunkerSweep()
{
	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (!IsActive() || !Char || !Char->HasAuthority() || !Char->GetWorld() || !ASC || Char->IsDead())
	{
		CleanupPilebunkerTimer();
		if (IsActive())
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		}
		return;
	}

	const FVector CurLoc = Char->GetActorLocation();
	const FLinearColor ArcCol(1.0f, 0.72f, 0.18f, 1.f);

	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Char);

	TArray<AActor*> NewlyHit;
	TArray<FHitResult> SweepHits;
	if (Char->GetWorld()->SweepMultiByObjectType(
		SweepHits,
		PilebunkerPrevLoc,
		CurLoc + PilebunkerDir * 65.f,
		FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn),
		FCollisionShape::MakeSphere(Reach(SweepRadius)),
		Params))
	{
		for (const FHitResult& Hit : SweepHits)
		{
			AActor* Target = Hit.GetActor();
			if (!Target || PilebunkerHitActors.Contains(Target) || !IsValidCombatTarget(Target)) continue;
			PilebunkerHitActors.Add(Target);
			NewlyHit.Add(Target);
		}
	}

	TArray<FOverlapResult> Overlaps;
	if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, CurLoc, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Reach(SweepRadius)), Params))
	{
		for (const FOverlapResult& Res : Overlaps)
		{
			AActor* Target = Res.GetActor();
			if (!Target || PilebunkerHitActors.Contains(Target) || !IsValidCombatTarget(Target)) continue;
			PilebunkerHitActors.Add(Target);
			NewlyHit.Add(Target);
		}
	}

	const FVector SideVec = FVector::CrossProduct(FVector::UpVector, PilebunkerDir).GetSafeNormal2D();
	for (AActor* Target : NewlyHit)
	{
		ASC->ApplyDamageToTarget(Target, 0.f, BaseDamageScale, DuckTags::Damage_Lightning, ProcCoefficient, Char, nullptr);

		const FVector ImpactLoc = Target->GetActorLocation() + FVector(0.f, 0.f, 45.f);
		Char->MulticastSpawnColoredNiagara(ImpactLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst")), 1.10f, ArcCol);
		Char->MulticastSpawnLightningArc(CurLoc + FVector(0.f, 0.f, 40.f), ImpactLoc, ArcCol, 13.f, 0.28f);
		if (ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target))
		{
			if (!Enemy->IsBoss())
			{
				const float SideSign = (FVector::DotProduct(Target->GetActorLocation() - CurLoc, SideVec) >= 0.f) ? 1.f : -1.f;
				const FVector KnockDir = (SideVec * SideSign * 0.75f + PilebunkerDir * 0.65f).GetSafeNormal2D();
				Enemy->LaunchCharacter(KnockDir * 820.f + FVector(0.f, 0.f, 300.f), false, false);
				if (UDuckAbilitySystemComponent* TargetASC = Enemy->GetDuckASC())
				{
					TargetASC->ApplyTimedTagEffect(DuckTags::State_Stunned, StunDuration * UDuckRelicComponent::GetDurationScale(Char), 0.1f);
				}
			}
		}
	}

	if (NewlyHit.Num() > 0)
	{
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam")), CurLoc, 0.90f, 1.0f);
		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->TriggerAsymmetricHitstop(false, true);
		}
	}

	PilebunkerPrevLoc = CurLoc;
	PilebunkerElapsed += 0.03f;
	if (PilebunkerElapsed >= DashDuration)
	{
		CleanupPilebunkerTimer();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_DuckOverdrivePilebunker::CleanupPilebunkerTimer()
{
	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		Char->GetWorldTimerManager().ClearTimer(PilebunkerTimerHandle);
	}
	PilebunkerHitActors.Reset();
}

void UGA_DuckOverdrivePilebunker::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	CleanupPilebunkerTimer();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================
// HERO 1 (RICOCHET) SHIFT: GUNSLINGER ROLL
// ============================================================
UGA_DuckSmokebombVanish::UGA_DuckSmokebombVanish()
{
	AbilityDisplayName = FText::FromString(TEXT("Gunslinger Roll"));
	AbilityHudLabel = FText::FromString(TEXT("Roll"));
	AbilityDescription = FText::FromString(TEXT("Roll {Meters} m, invulnerable for {Safe}s, and load the cylinder: your next left click fires {Shots} rounds. Uses Dash charges."));
	DashSpeed = 2150.f;
	DashDuration = 0.28f;
	InvulnDuration = 0.35f;
	AbilityAccentColor = FLinearColor(1.0f, 0.70f, 0.24f, 1.f);
}

void UGA_DuckSmokebombVanish::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Meters"), FMath::RoundToInt(DashSpeed * DashDuration / 100.f));
	Args.Add(TEXT("Safe"), FText::AsNumber(InvulnDuration));
	Args.Add(TEXT("Shots"), UGA_DuckProjectileAttack::RollShotCount);
}

void UGA_DuckSmokebombVanish::ActivateAbility(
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

	const FVector DashDir = ResolveDashDirection(Char, Char->GetActorForwardVector());
	Char->BeginPhaseDash(DashDir, DashSpeed, DashDuration);

	if (Char->HasAuthority() && Char->GetWorld())
	{
		Char->ConsumeDashCharge();
		Char->LoadRollShots(UGA_DuckProjectileAttack::RollShotCount);
		Char->MulticastPlayAnimAction(EDuckAnimAction::HeroRoll, DashDuration + 0.12f, AbilityAccentColor);
		Char->MulticastSpawnNiagara(Char->GetActorLocation(), DashDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.1f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_RevolverReload.SFX_RevolverReload")), Char->GetActorLocation(), 0.8f, 1.f);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, DashDuration, 1.0f);
			EmitDodgeCombatEvent(Char);
			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 2 (SOLARIS) SHIFT: ION ASCENT
// ============================================================
UGA_DuckIonAscent::UGA_DuckIonAscent()
{
	AbilityDisplayName = FText::FromString(TEXT("Ion Ascent"));
	AbilityHudLabel = FText::FromString(TEXT("Ascent"));
	AbilityDescription = FText::FromString(TEXT("Shoot a sun bolt below you that explodes for {Damage} AP and bounces you high into the air, invulnerable for {Safe}s. Hold Space on the way down to hover. Uses Dash charges."));
	ProcCoefficient = 0.f;
	DashDuration = 0.25f;
	InvulnDuration = 0.45f;
	AbilityAccentColor = FLinearColor(1.0f, 0.58f, 0.16f, 1.f);
}

void UGA_DuckIonAscent::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(BlastDamageScale));
	Args.Add(TEXT("Safe"), FText::AsNumber(InvulnDuration));
}

TArray<FDuckDamagePart> UGA_DuckIonAscent::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Blast"), .Scales = {BlastDamageScale}}};
}

void UGA_DuckIonAscent::ActivateAbility(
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

	const FVector From = Char->GetActorLocation();
	const FVector Input = Char->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
	Char->LastDashDirection = Input.IsNearlyZero() ? Char->GetActorForwardVector() : Input;

	// Straight up, plus a nudge toward where the player is steering. Speed from before is kept.
	Char->LaunchPredicted(Input * SteerVelocity + FVector(0.f, 0.f, UpwardVelocity), false, true);
	if (Char->IsLocallyControlled())
	{
		Char->PunchCamera(FVector::UpVector, 14.f, 0.16f, 6.0f);
	}

	if (Char->HasAuthority() && Char->GetWorld())
	{
		Char->ConsumeDashCharge();

		// High above the ground the bolt bursts on its own, close enough to still carry the hero.
		FVector Burst = From - FVector(0.f, 0.f, BoltReach);
		FHitResult Ground;
		FCollisionQueryParams GroundParams;
		GroundParams.AddIgnoredActor(Char);
		if (Char->GetWorld()->LineTraceSingleByObjectType(Ground, From, Burst, FCollisionObjectQueryParams(ECC_WorldStatic), GroundParams))
		{
			Burst = Ground.ImpactPoint + FVector(0.f, 0.f, 30.f);
		}
		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.42f, AbilityAccentColor);
		Char->MulticastSpawnBeam(From, Burst, AbilityAccentColor, 30.f, 0.26f);
		Char->MulticastSpawnBeam(From, Burst, FLinearColor(1.f, 0.96f, 0.82f, 1.f), 12.f, 0.18f);
		Char->MulticastSpawnVfx(Burst, AbilityAccentColor, 34.f, Reach(BlastRadius), 0.44f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnColoredNiagara(Burst, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst")), 1.30f, AbilityAccentColor);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_SunBolt.SFX_SunBolt")), Burst, 0.92f, 1.f);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, 0.30f, 1.0f);

			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(Char);
			if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, Burst, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Reach(BlastRadius)), QParams))
			{
				TSet<AActor*> HitSet;
				for (const FOverlapResult& Res : Overlaps)
				{
					AActor* Target = Res.GetActor();
					if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;
					HitSet.Add(Target);
					ASC->ApplyDamageToTarget(Target, 0.f, BlastDamageScale, DuckTags::Damage_Fire, ProcCoefficient, Char, nullptr);
					if (ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target))
					{
						if (!Enemy->IsBoss())
						{
							const FVector Push = (Target->GetActorLocation() - Burst).GetSafeNormal2D();
							Enemy->LaunchCharacter(Push * 780.f + FVector(0.f, 0.f, 280.f), false, false);
						}
					}
				}
			}

			EmitDodgeCombatEvent(Char);
			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 3 (VEX) SHIFT: PHANTOM CHAIN-DASH
// ============================================================
UGA_DuckPhantomChainDash::UGA_DuckPhantomChainDash()
{
	AbilityDisplayName = FText::FromString(TEXT("Phantom Step"));
	AbilityHudLabel = FText::FromString(TEXT("Phantom"));
	AbilityDescription = FText::FromString(TEXT("Teleport {Meters} m toward your crosshair, also upward. Walls stop you. Foes on the way take {Damage} AP, and hitting one restores a Dash charge (up to twice in 4s). Invulnerable for {Safe}s. Uses Dash charges."));
	ProcCoefficient = 0.5f;
	InvulnDuration = 0.42f;
	AbilityAccentColor = FLinearColor(0.76f, 0.28f, 1.0f, 1.f);
}

void UGA_DuckPhantomChainDash::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(SliceDamageScale));
	Args.Add(TEXT("Meters"), FText::AsNumber(WarpDistance / 100.f));
	Args.Add(TEXT("Safe"), FText::AsNumber(InvulnDuration));
}

TArray<FDuckDamagePart> UGA_DuckPhantomChainDash::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Slice"), .Scales = {SliceDamageScale}}};
}

void UGA_DuckPhantomChainDash::ActivateAbility(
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

	// The owner and the server both teleport, so the step feels instant with any ping.
	const FVector Origin = Char->GetActorLocation();
	const FVector DestLoc = FindTeleportPoint(*Char, Char->GetControlRotation().Vector(), Reach(WarpDistance));
	const FVector WarpDir = (DestLoc - Origin).GetSafeNormal(UE_SMALL_NUMBER, Char->GetActorForwardVector());
	Char->LastDashDirection = WarpDir;
	Char->GetDuckMovement()->TrustOwner(0.4f);
	Char->TeleportTo(DestLoc, Char->GetActorRotation(), false, true);
	Char->GetCharacterMovement()->Velocity.Z = FMath::Max(Char->GetCharacterMovement()->Velocity.Z, 0.0);

	if (Char->IsLocallyControlled())
	{
		Char->PunchCamera(WarpDir, 14.f, 0.15f, 7.5f);
	}

	if (Char->HasAuthority() && Char->GetWorld())
	{
		Char->ConsumeDashCharge();
		FCollisionQueryParams SweepParams;
		SweepParams.AddIgnoredActor(Char);

		Char->MulticastPlayAnimAction(EDuckAnimAction::MeleeSwing2, 0.28f, AbilityAccentColor);
		Char->MulticastSpawnNiagara(Origin, WarpDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.25f);
		Char->MulticastSpawnBeam(Origin + FVector(0.f, 0.f, 24.f), DestLoc + FVector(0.f, 0.f, 24.f), AbilityAccentColor, 22.f, 0.34f);
		Char->MulticastSpawnBeam(Origin + FVector(0.f, 0.f, 24.f), DestLoc + FVector(0.f, 0.f, 24.f), FLinearColor(0.95f, 0.88f, 1.0f, 1.f), 8.f, 0.22f);
		Char->MulticastSpawnSlashArc(DestLoc + FVector(0.f, 0.f, 20.f), FRotator(0.f, WarpDir.Rotation().Yaw, -14.f), AbilityAccentColor, Reach(240.f), 0.22f, false);
		Char->MulticastSpawnNiagara(DestLoc, WarpDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.15f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_PhantomStep.SFX_PhantomStep")), DestLoc, 0.86f, 1.f);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, 0.18f, 1.0f);

			bool bHitAnyEnemy = false;
			TArray<FHitResult> LineHits;
			if (Char->GetWorld()->SweepMultiByObjectType(
				LineHits,
				Origin,
				DestLoc,
				FQuat::Identity,
				FCollisionObjectQueryParams(ECC_Pawn),
				FCollisionShape::MakeSphere(Reach(SliceRadius)),
				SweepParams))
			{
				TSet<AActor*> HitSet;
				for (const FHitResult& Hit : LineHits)
				{
					AActor* Target = Hit.GetActor();
					if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;
					HitSet.Add(Target);
					bHitAnyEnemy = true;
					ASC->ApplyDamageToTarget(Target, 0.f, SliceDamageScale, DuckTags::Damage_Arcane, ProcCoefficient, Char, &Hit);
				}
			}

			// Signature Mechanic (Chain Reset): hitting at least 1 enemy restores 1 dash charge (max 2 resets per 4s)
			if (bHitAnyEnemy && Char->TryConsumePhantomChainReset())
			{
				Char->MulticastSpawnVfx(DestLoc, FLinearColor(0.94f, 0.86f, 1.0f, 1.f), 18.f, 200.f, 0.30f, EDuckVfxShape::ShockwaveRing);
				Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime")), DestLoc, 0.72f, 1.32f);
			}

			EmitDodgeCombatEvent(Char);
			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 4 (BRAMBLE) SHIFT: FERAL SPORE-LEAP
// ============================================================
UGA_DuckFeralSporeLeap::UGA_DuckFeralSporeLeap()
{
	AbilityDisplayName = FText::FromString(TEXT("Feral Spore-Leap"));
	AbilityHudLabel = FText::FromString(TEXT("Leap"));
	AbilityDescription = FText::FromString(TEXT("Leap forward, invulnerable for 0.5s, and slam down for {Damage} AP within 4.6 m. The slam stuns for 0.9s and leaves a pool of acid for 3.5s. Uses Dash charges."));
	ProcCoefficient = 0.f;
	InvulnDuration = 0.50f;
	AbilityAccentColor = FLinearColor(0.42f, 0.98f, 0.30f, 1.f);
}

void UGA_DuckFeralSporeLeap::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(SlamDamageScale));
}

TArray<FDuckDamagePart> UGA_DuckFeralSporeLeap::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Slam"), .Scales = {SlamDamageScale}}, {.Label = TEXT("Acid"), .Scales = {AcidPoolScale}, .Suffix = TEXT(" every 0.5s")}};
}

void UGA_DuckFeralSporeLeap::ActivateAbility(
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

	FVector DummyStart;
	const FVector AimDir = GetAimDirection(DummyStart);
	const FVector LeapDir = ResolveDashDirection(Char, AimDir);
	Char->LastDashDirection = LeapDir;

	// Parabolic monster leap
	Char->LaunchPredicted(LeapDir * LeapForwardSpeed + FVector(0.f, 0.f, LeapUpSpeed), true, true);

	if (Char->HasAuthority() && Char->GetWorld())
	{
		CleanupLeapBindings();
		bSlamExecuted = false;
		LeapStartTime = Char->GetWorld()->GetTimeSeconds();

		Char->ConsumeDashCharge();
		Char->MulticastPlayAnimAction(EDuckAnimAction::LeapSlamAir, 0.68f, AbilityAccentColor);
		Char->MulticastSpawnNiagara(Char->GetActorLocation(), LeapDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.25f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_JumpPop.SFX_JumpPop")), Char->GetActorLocation(), 0.90f, 0.78f);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, 0.45f, 1.0f);
			EmitDodgeCombatEvent(Char);
			BroadcastAbilityUsedEvent();
		}

		LandedDelegateHandle = Char->OnPlayerLanded.AddUObject(this, &UGA_DuckFeralSporeLeap::HandleLeapLanded);
		Char->GetWorldTimerManager().SetTimer(SafetySlamTimerHandle, this, &UGA_DuckFeralSporeLeap::ExecuteSporeSlam, 0.95f, false);
		return;
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckFeralSporeLeap::HandleLeapLanded(const FHitResult& Hit)
{
	if (bSlamExecuted) return;
	ADuckCharacterBase* Char = GetDuckCharacter();
	const double Now = (Char && Char->GetWorld()) ? Char->GetWorld()->GetTimeSeconds() : LeapStartTime + 1.0;
	if ((Now - LeapStartTime) < 0.12)
	{
		return;
	}
	ExecuteSporeSlam();
}

void UGA_DuckFeralSporeLeap::ExecuteSporeSlam()
{
	if (bSlamExecuted) return;
	bSlamExecuted = true;
	CleanupLeapBindings();

	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && ASC && Char->GetWorld() && !Char->IsDead())
	{
		const FVector Origin = Char->GetActorLocation();
		const float AP = GetCharacterAttackPower(ASC, 25.f);

		Char->MulticastSpawnVfx(Origin, AbilityAccentColor, 36.f, Reach(SlamRadius), 0.44f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnColoredNiagara(Origin, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), 1.40f, AbilityAccentColor);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam")), Origin, 0.95f, 0.92f);
		Char->ClientPunchCamera(FVector::DownVector, 22.f, 0.22f, -3.5f);
		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->TriggerSquashStretch(FVector(1.26f, 1.26f, 0.74f), 14.f);
		}

		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QParams;
		QParams.AddIgnoredActor(Char);
		if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, Origin, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Reach(SlamRadius)), QParams))
		{
			TSet<AActor*> HitSet;
			for (const FOverlapResult& Res : Overlaps)
			{
				AActor* Target = Res.GetActor();
				if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;
				HitSet.Add(Target);
				ASC->ApplyDamageToTarget(Target, 0.f, SlamDamageScale, DuckTags::Damage_Arcane, ProcCoefficient, Char, nullptr);
				if (ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target))
				{
					if (!Enemy->IsBoss())
					{
						if (UDuckAbilitySystemComponent* TargetASC = Enemy->GetDuckASC())
						{
							TargetASC->ApplyTimedTagEffect(DuckTags::State_Stunned, StunDuration * UDuckRelicComponent::GetDurationScale(Char), 0.1f);
						}
					}
				}
			}
		}

		// Spawn 3.5s corrosive bio-acid pool on landing
		FActorSpawnParameters PoolParams;
		PoolParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* AcidPool = Char->GetWorld()->SpawnActor<ADuckHazardZone>(Origin, FRotator::ZeroRotator, PoolParams))
		{
			AcidPool->VisualStyle = EDuckHazardVisualStyle::SporeCausticPool;
			AcidPool->TickDamageRatio = 1.0f;
			AcidPool->ConfigureHazard(
				Char,
				Reach(320.f),
				0.05f,
				PoolDuration * UDuckRelicComponent::GetDurationScale(Char),
				AP * AcidPoolScale,
				false,
				true,
				FLinearColor(0.32f, 0.98f, 0.34f, 1.f),
				DuckTags::Damage_Arcane,
				true);
		}
	}

	if (IsActive())
	{
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_DuckFeralSporeLeap::CleanupLeapBindings()
{
	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		Char->GetWorldTimerManager().ClearTimer(SafetySlamTimerHandle);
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

void UGA_DuckFeralSporeLeap::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	CleanupLeapBindings();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================
// HERO 0 (Aegis -> IRONBEAK) SECONDARY: TETHER HOOK
// ============================================================
UGA_DuckAoEBlast::UGA_DuckAoEBlast()
{
	AbilityDisplayName = FText::FromString(TEXT("Tether Hook"));
	AbilityHudLabel = FText::FromString(TEXT("Hook"));
	AbilityDescription = FText::FromString(TEXT("Hook terrain or a foe up to {Range} m away and fly towards it in an arc. Look around to bend the flight. Let go of {Key} to release and keep your speed, or it lets go after {Seconds} s. A hooked foe takes {Damage} AP. Gain {Barrier} barrier. A miss costs nothing."));
	ProcCoefficient = 1.f;
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 4.2f;
	AbilityAccentColor = FLinearColor(0.22f, 0.92f, 1.0f, 1.f);
}

void UGA_DuckAoEBlast::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(ShieldAmount));
	Args.Add(TEXT("Range"), FMath::RoundToInt(GrappleRange / 100.f));
	Args.Add(TEXT("Seconds"), FMath::RoundToInt(UDuckPlayerMovement::HookSeconds));
	Args.Add(TEXT("Key"), FText::FromString(ShortKeyLabel));
}

TArray<FDuckDamagePart> UGA_DuckAoEBlast::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Hook"), .Scales = {AttackPowerScale}}};
}

bool UGA_DuckAoEBlast::FindAnchor(const ADuckPlayerCharacter* Char, const FVector& Start, const FVector& AimDir, FVector& OutAnchor, AActor*& OutFoe) const
{
	const FVector End = Start + AimDir * Reach(GrappleRange);
	OutAnchor = End;
	OutFoe = nullptr;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(Char);

	FHitResult Wall;
	const bool bWall = Char->GetWorld()->LineTraceSingleByObjectType(Wall, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Params);

	// A foe near the crosshair is caught before the wall behind it.
	TArray<FHitResult> Bodies;
	Char->GetWorld()->SweepMultiByObjectType(Bodies, Start, bWall ? FVector(Wall.ImpactPoint) : End, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(85.f), Params);
	for (const FHitResult& Body : Bodies)
	{
		if (!IsValidCombatTarget(Body.GetActor())) continue;
		OutFoe = Body.GetActor();
		OutAnchor = OutFoe->GetActorLocation() + FVector(0.f, 0.f, 55.f);
		return true;
	}
	if (bWall) OutAnchor = Wall.ImpactPoint;
	return bWall;
}

void UGA_DuckAoEBlast::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	if (!Char || !Char->GetWorld())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	FVector StartLoc, Anchor;
	AActor* Foe = nullptr;
	const FVector AimDir = GetAimDirection(StartLoc, Reach(GrappleRange));
	const FLinearColor Plasma(0.20f, 0.94f, 1.0f, 1.f);
	if (!FindAnchor(Char, StartLoc, AimDir, Anchor, Foe))
	{
		// Nothing to hold on to: the hook snaps back and is ready again.
		if (Char->HasAuthority())
		{
			Char->MulticastSpawnBeam(StartLoc, StartLoc + AimDir * 1500.f, Plasma, 7.f, 0.16f);
			Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_HookFire.SFX_HookFire")), StartLoc, 0.45f, 0.72f);
		}
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UDuckPlayerMovement* Movement = Char->GetDuckMovement();
	Movement->StartHook(Anchor, Foe);
	MoveEndedHandle = Movement->OnMoveEnded.AddUObject(this, &UGA_DuckAoEBlast::HandleMoveEnded);
	if (Char->IsLocallyControlled()) Char->PunchCamera(AimDir, 12.f, 0.14f, 5.f);

	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char->HasAuthority() && ASC)
	{
		Char->MulticastSpawnVfx(Anchor, Plasma, 18.f, 130.f, 0.28f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_HookFire.SFX_HookFire")), StartLoc, 0.9f, 1.f);
		if (Foe) ASC->ApplyDamageToTarget(Foe, 0.f, AttackPowerScale, DuckTags::Damage_Lightning, ProcCoefficient, Char, nullptr);
		ASC->GrantTemporaryShield(ShieldAmount);
		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 0.45f, 1.0f);
		BroadcastAbilityUsedEvent();
	}
}

void UGA_DuckAoEBlast::HandleMoveEnded(EDuckMove Ended)
{
	// The owner and the server each end their own half.
	if (Ended == EDuckMove::Hook && IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}

void UGA_DuckAoEBlast::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter()))
	{
		UDuckPlayerMovement* Movement = Char->GetDuckMovement();
		Movement->OnMoveEnded.Remove(MoveEndedHandle);
		if (MoveEndedHandle.IsValid() && Movement->GetMove() == EDuckMove::Hook) Movement->StopMove();
	}
	MoveEndedHandle.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================
// HERO 0 (Aegis -> IRONBEAK) SPECIAL: COMET PUNCH
// ============================================================
UGA_DuckLeapSlam::UGA_DuckLeapSlam()
{
	AbilityDisplayName = FText::FromString(TEXT("Comet Punch"));
	AbilityHudLabel = FText::FromString(TEXT("Punch"));
	AbilityDescription = FText::FromString(TEXT("Only in the air. All your speed turns to where you look while you wind up for up to {Charge} s. Release {Key} early to punch sooner, at no loss. The punch flies where you look and hits everyone on the way for {Weak} to {Strong} AP. Jump to cancel."));
	ProcCoefficient = 1.f;
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 8.0f;
	AbilityAccentColor = FLinearColor(1.0f, 0.56f, 0.12f, 1.f);
}

void UGA_DuckLeapSlam::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Weak"), FText::AsPercent(WeakestScale));
	Args.Add(TEXT("Strong"), FText::AsPercent(StrongestScale));
	Args.Add(TEXT("Charge"), FMath::RoundToInt(UDuckPlayerMovement::PunchChargeSeconds));
	Args.Add(TEXT("Key"), FText::FromString(ShortKeyLabel));
}

TArray<FDuckDamagePart> UGA_DuckLeapSlam::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Weakest punch"), .Scales = {WeakestScale}}, {.Label = TEXT("Strongest punch"), .Scales = {StrongestScale}}};
}

bool UGA_DuckLeapSlam::CanActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags,
	FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags)) return false;
	const ADuckPlayerCharacter* Char = ActorInfo ? Cast<ADuckPlayerCharacter>(ActorInfo->AvatarActor.Get()) : nullptr;
	if (!Char) return false;
	// The server may hear about the punch a moment before it hears about the jump, so there the owner is believed.
	return Char->GetCharacterMovement()->IsFalling() || (Char->HasAuthority() && !Char->IsLocallyControlled());
}

void UGA_DuckLeapSlam::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	if (!Char || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, true, true);
		return;
	}

	UDuckPlayerMovement* Movement = Char->GetDuckMovement();
	Movement->StartPunchCharge();
	MoveEndedHandle = Movement->OnMoveEnded.AddUObject(this, &UGA_DuckLeapSlam::HandleMoveEnded);
	Struck.Reset();
	bThrown = false;

	if (!Char->HasAuthority())
	{
		Char->ServerConfirmPunch(Movement->GetPunchScore());
		return;
	}
	if (!Char->IsLocallyControlled()) Char->ApplyConfirmedPunch();
	Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_PunchCharge.SFX_PunchCharge")), Char->GetActorLocation(), 0.85f, 1.f);
	Char->GetWorldTimerManager().SetTimer(StrikeTimer, this, &UGA_DuckLeapSlam::TickPunch, 0.02f, true);
	BroadcastAbilityUsedEvent();
}

void UGA_DuckLeapSlam::TickPunch()
{
	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	if (!Char || Char->GetDuckMovement()->GetMove() != EDuckMove::Punch) return;
	const FVector Here = Char->GetActorLocation();
	const FVector Flight = Char->GetDuckMovement()->GetPunchDirection();
	if (!bThrown)
	{
		bThrown = true;
		StrikeFrom = Here;
		const float Score = Char->GetDuckMovement()->GetPunchScore();
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_PunchThrow.SFX_PunchThrow")), Here, FMath::Lerp(0.7f, 1.f, Score), FMath::Lerp(1.15f, 0.88f, Score));
		Char->MulticastSpawnColoredNiagara(Here, Flight.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), FMath::Lerp(0.8f, 1.7f, Score), AbilityAccentColor);
		Char->ClientPunchCamera(-Flight, FMath::Lerp(12.f, 26.f, Score), 0.2f, FMath::Lerp(4.f, 12.f, Score));
	}
	Strike(*Char);
}

void UGA_DuckLeapSlam::Strike(ADuckPlayerCharacter& Char)
{
	const FVector Flight = Char.GetDuckMovement()->GetPunchDirection();
	const FVector Here = Char.GetActorLocation();
	const float Score = Char.GetDuckMovement()->GetPunchScore();
	const int32 Hits = Char.StrikeAlong(StrikeFrom, Here + Flight * 70.f, Reach(PunchRadius), FMath::Lerp(WeakestScale, StrongestScale, Score), ProcCoefficient, Struck,
		Flight.GetSafeNormal2D() * FMath::Lerp(700.f, 1500.f, Score) + FVector(0.f, 0.f, 330.f));
	if (Hits > 0) Char.ClientPunchCamera(Flight, FMath::Lerp(14.f, 26.f, Score), 0.2f, -3.f);
	StrikeFrom = Here;
}

void UGA_DuckLeapSlam::HandleMoveEnded(EDuckMove Ended)
{
	if (Ended != EDuckMove::Punch && Ended != EDuckMove::PunchCharge) return;
	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	// The last stretch of the flight, up to where it stopped
	if (Char && Char->HasAuthority() && bThrown) Strike(*Char);
	if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}

void UGA_DuckLeapSlam::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter()))
	{
		Char->GetWorldTimerManager().ClearTimer(StrikeTimer);
		UDuckPlayerMovement* Movement = Char->GetDuckMovement();
		Movement->OnMoveEnded.Remove(MoveEndedHandle);
		if (MoveEndedHandle.IsValid() && (Movement->GetMove() == EDuckMove::Punch || Movement->GetMove() == EDuckMove::PunchCharge)) Movement->StopMove();
	}
	MoveEndedHandle.Reset();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================
// HERO 1 (Strider -> RICOCHET) SPECIAL: DEADEYE MARK
// ============================================================
UGA_DuckDeployTurret::UGA_DuckDeployTurret()
{
	AbilityDisplayName = FText::FromString(TEXT("Deadeye Mark"));
	AbilityHudLabel = FText::FromString(TEXT("Deadeye"));
	AbilityDescription = FText::FromString(TEXT("Shoot the first foe in line within 55 m for {Damage} AP, plus up to {Exec} AP the more HP it is missing. Always crits. A kill makes Deadeye Mark ready again."));
	ProcCoefficient = 1.f;
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 9.0f;
	AbilityAccentColor = FLinearColor(1.0f, 0.78f, 0.16f, 1.f);
}

void UGA_DuckDeployTurret::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(BaseDamageScale));
	Args.Add(TEXT("Exec"), FText::AsPercent(MaxMissingHpBonusScale));
}

TArray<FDuckDamagePart> UGA_DuckDeployTurret::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Beam"), .Scales = {BaseDamageScale}, .BonusCrit = 1.f},
		{.Label = TEXT("Nearly dead foe"), .Scales = {BaseDamageScale + MaxMissingHpBonusScale}, .BonusCrit = 1.f}};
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

	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && ASC && Char->GetWorld())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, Reach(BeamRange));
		FVector BeamEnd = StartLoc + AimDir * Reach(BeamRange);

		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Char);

		FHitResult WallHit;
		if (Char->GetWorld()->LineTraceSingleByObjectType(WallHit, StartLoc, BeamEnd, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			BeamEnd = WallHit.ImpactPoint;
		}

		FDuckStatBonus GuaranteedCrit;
		GuaranteedCrit.CritChance = 1.0f;
		const FActiveGameplayEffectHandle CritHandle = ASC->ApplyStatBonusesEffect(GuaranteedCrit, 1.0f, -1.f);

		bool bGotKill = false;
		bool bHitAny = false;
		TArray<FHitResult> PiercedHits;
		if (Char->GetWorld()->SweepMultiByObjectType(
			PiercedHits,
			StartLoc,
			BeamEnd,
			FQuat::Identity,
			FCollisionObjectQueryParams(ECC_Pawn),
			FCollisionShape::MakeSphere(62.f),
			Params))
		{
			// The shot stops in the first foe. Kingfisher Beak carries it further.
			const UDuckRelicComponent* Relics = FindPlayerRelicComponent(Char);
			const int32 MaxFoes = 1 + (Relics ? Relics->GetSynergyProfile().PierceCount : 0);
			PiercedHits.Sort([](const FHitResult& A, const FHitResult& B) { return A.Distance < B.Distance; });
			TSet<AActor*> HitSet;
			for (const FHitResult& Hit : PiercedHits)
			{
				AActor* Target = Hit.GetActor();
				if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;
				HitSet.Add(Target);
				bHitAny = true;
				if (HitSet.Num() >= MaxFoes) BeamEnd = StartLoc + AimDir * FVector::DotProduct(Target->GetActorLocation() - StartLoc, AimDir);

				const bool bWasAlive = !IsTargetDeadOrInactive(Target);
				float MissingHpFrac = 0.f;
				if (const ADuckCharacterBase* TargetChar = Cast<ADuckCharacterBase>(Target))
				{
					if (const UDuckAttributeSet* TargetAS = TargetChar->GetDuckAttributeSet())
					{
						const float MaxHP = FMath::Max(1.f, TargetAS->GetMaxHealth());
						MissingHpFrac = FMath::Clamp(1.f - (TargetAS->GetHealth() / MaxHP), 0.f, 1.f);
					}
				}
				const float FinalScale = BaseDamageScale + (MissingHpFrac * MaxMissingHpBonusScale);

				ASC->ApplyDamageToTarget(Target, 0.f, FinalScale, DuckTags::Damage_Lightning, ProcCoefficient, Char, &Hit);
				Char->MulticastSpawnNiagara(Target->GetActorLocation() + FVector(0.f, 0.f, 45.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.35f);

				if (bWasAlive && IsTargetDeadOrInactive(Target))
				{
					bGotKill = true;
				}
				if (HitSet.Num() >= MaxFoes) break;
			}
		}

		if (CritHandle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(CritHandle);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::RangedShot, 0.36f, AbilityAccentColor);
		Char->MulticastSpawnBeam(StartLoc, BeamEnd, FLinearColor(1.0f, 0.78f, 0.16f, 1.f), 26.f, 0.38f);
		Char->MulticastSpawnBeam(StartLoc, BeamEnd, FLinearColor(1.0f, 0.98f, 0.88f, 1.f), 10.f, 0.24f);
		Char->MulticastSpawnNiagara(BeamEnd, AimDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.25f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_DeadeyeShot.SFX_DeadeyeShot")), StartLoc, 1.0f, 1.f);
		Char->ClientPunchCamera(-AimDir, 24.f, 0.22f, -4.5f);
		if (bHitAny)
		{
			if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
			{
				Juice->TriggerAsymmetricHitstop(true, true);
			}
		}

		// Lights Out: a kill makes this shot, and only this shot, ready again.
		if (bGotKill)
		{
			ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(CooldownTag));
			Char->MulticastSpawnVfx(Char->GetActorLocation(), FLinearColor(1.0f, 0.88f, 0.18f, 1.f), 24.f, 340.f, 0.44f, EDuckVfxShape::ShockwaveRing);
			Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime")), Char->GetActorLocation(), 0.95f, 1.26f);
		}

		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 2 (PyreSeer -> SOLARIS) PRIMARY: TRI-STAR SALVO
// ============================================================
UGA_DuckFirebolt::UGA_DuckFirebolt()
{
	AbilityDisplayName = FText::FromString(TEXT("Tri-Star Salvo"));
	AbilityHudLabel = FText::FromString(TEXT("Salvo"));
	AbilityDescription = FText::FromString(TEXT("Fire {Count} burning stars for {Damage} AP each. They meet at your crosshair and burst in a 1.6 m blast. Upgrading your staff widens the blast."));
	ProcCoefficient = 0.3f;
	ProcDetail = FText::FromString(TEXT("{Proc} per star"));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.38f;
	bScaleCooldownWithAttackSpeed = true;
	AttackPowerScale = 0.35f;
	ProjectileSpeed = 2600.f;
	ProjectileCount = 3;
	SpreadDegrees = 7.f;
	ExplosionRadius = 160.f;
	ElementTag = DuckTags::Damage_Fire;
	AbilityAccentColor = FLinearColor(1.0f, 0.50f, 0.14f, 1.f);
}

void UGA_DuckFirebolt::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Count"), ProjectileCount);
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
}

TArray<FDuckDamagePart> UGA_DuckFirebolt::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Stars"), .Scales = {AttackPowerScale}, .Count = ProjectileCount, .SplitVolley = ProjectileCount}};
}

void UGA_DuckFirebolt::ActivateAbility(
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
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, 3200.f);
		const FRotator BaseRot = AimDir.Rotation();
		const float Blast = ExplosionRadius * (1.f + GetWeaponBonus(&FDuckStatBonus::PrimaryBlast));
		UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char);

		for (int32 I = 0; I < ProjectileCount; ++I)
		{
			// The outer stars leave to the sides and bend back in.
			const float Side = ProjectileCount > 1 ? 2.f * I / (ProjectileCount - 1) - 1.f : 0.f;
			const FTransform SpawnTransform(BaseRot + FRotator(0.f, Side * SpreadDegrees * 0.5f, 0.f), StartLoc);
			if (ADuckProjectile* Star = Char->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
				ADuckProjectile::StaticClass(), SpawnTransform, Char, Char, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Star->ConfigureProjectile(Char, 0.f, AttackPowerScale, ProjectileSpeed,
					I % 2 ? FLinearColor(1.0f, 0.74f, 0.24f, 1.f) : AbilityAccentColor, true, ElementTag, ProcCoefficient, 0, Blast, nullptr);
				Star->bMainAttack = true;
				Star->VisualStyle = EDuckProjectileStyle::PrismOrb;
				Star->VisualScale = 0.96f;
				Star->LateralCurveRate = Side * -SpreadDegrees;
				Star->CurveFadeDuration = 1.f;
				if (RelicComp) RelicComp->StampRangedProjectile(Star, ProjectileCount);
				Star->FinishSpawning(SpawnTransform);
			}
		}

		if (RelicComp)
		{
			RelicComp->NotifyPrimaryAttackFired(StartLoc, AimDir, false, AttackPowerScale * ProjectileCount, nullptr);
			RelicComp->SetSuppressNextAbilityUsedOrbital(true);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::RangedShot, 0.22f, AbilityAccentColor);
		Char->MulticastMuzzleFlash(StartLoc, BaseRot, AbilityAccentColor, .52f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-AimDir, 6.5f, 0.10f, -0.9f);
		}
		BroadcastAbilityUsedEvent();
	}

	if (Char)
	{
		Char->PlayAttackPulseWithSound(AbilityAccentColor, TEXT("/Game/Duck/Audio/SFX_StarSalvo.SFX_StarSalvo"), 0.58f, 0.05f);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 2 (PyreSeer -> SOLARIS) SECONDARY: SINGULARITY WELL
// ============================================================
UGA_DuckSolarEruption::UGA_DuckSolarEruption()
{
	AbilityDisplayName = FText::FromString(TEXT("Singularity Well"));
	AbilityHudLabel = FText::FromString(TEXT("Gravity"));
	AbilityDescription = FText::FromString(TEXT("Cast a 5.6 m Black Hole Vortex for 3.8s that pulls foes inward while pulsing {Damage} AP Arcane every 0.45s, culminating in a {Implosion} AP implosion."));
	ProcCoefficient = 0.f;
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 6.5f;
	MaxCastRange = 2200.f;
	EruptionRadius = 560.f;
	TelegraphDuration = 0.25f;
	AttackPowerScale = 0.65f;
	AbilityAccentColor = FLinearColor(0.56f, 0.20f, 1.0f, 1.f);
}

void UGA_DuckSolarEruption::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Implosion"), FText::AsPercent(FinalImplosionScale));
}

TArray<FDuckDamagePart> UGA_DuckSolarEruption::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Pulse"), .Scales = {AttackPowerScale}, .Suffix = FString::Printf(TEXT(" every %ss"), *FString::SanitizeFloat(PulseInterval, 0))},
		{.Label = TEXT("Implosion"), .Scales = {FinalImplosionScale}}};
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
		const FVector AimDir = GetAimDirection(StartLoc, Reach(MaxCastRange));
		const FVector TargetLoc = ResolveAimedGroundPoint(Char->GetWorld(), Char, StartLoc, AimDir, Reach(MaxCastRange), 1450.f);
		const float AP = GetCharacterAttackPower(ASC, 32.f);

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* Well = Char->GetWorld()->SpawnActor<ADuckHazardZone>(TargetLoc, FRotator::ZeroRotator, SpawnParams))
		{
			Well->ConfigureGravityWell(
				Char,
				Reach(EruptionRadius),
				TelegraphDuration,
				ActiveDuration * UDuckRelicComponent::GetDurationScale(Char),
				AP * AttackPowerScale,
				AP * FinalImplosionScale,
				GravityPullStrength,
				PulseInterval,
				AbilityAccentColor);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.38f, AbilityAccentColor);
		Char->MulticastSpawnBeam(StartLoc, TargetLoc + FVector(0.f, 0.f, 40.f), AbilityAccentColor, 14.f, 0.34f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast")), Char->GetActorLocation(), 0.84f, 1.04f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-AimDir, 10.f, 0.14f, -1.6f);
		}
		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 2 (PyreSeer -> SOLARIS) SPECIAL: STARFALL CATACLYSM
// ============================================================
UGA_DuckSupernovaRing::UGA_DuckSupernovaRing()
{
	AbilityDisplayName = FText::FromString(TEXT("Starfall Cataclysm"));
	AbilityHudLabel = FText::FromString(TEXT("Starfall"));
	AbilityDescription = FText::FromString(TEXT("Gain {Barrier} Barrier and fire a piercing beam for {Beam} AP. Then a falling star crashes near your target every {Every}s for {Time}s, dealing {Damage} AP each. A longer effect duration drops more stars."));
	ProcCoefficient = 1.f;
	SecondaryProcCoefficient = 0.f;
	ProcDetail = FText::FromString(TEXT("{Proc} for the beam, {Proc2} for the stars"));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 13.5f;
	NovaRadius = 580.f;
	AttackPowerScale = 1.75f;
	ShieldGrant = 40.f;
	AbilityAccentColor = FLinearColor(1.0f, 0.74f, 0.18f, 1.f);
}

void UGA_DuckSupernovaRing::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Beam"), FText::AsPercent(StarBeamScale));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(ShieldGrant));
	Args.Add(TEXT("Every"), FText::AsNumber(StarInterval));
	Args.Add(TEXT("Time"), FText::AsNumber(StarfallDuration * DurationScale));
}

TArray<FDuckDamagePart> UGA_DuckSupernovaRing::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Beam"), .Scales = {StarBeamScale}},
		{.Label = TEXT("Falling stars"), .Scales = {AttackPowerScale}, .Count = GetStarCount(DurationScale)}};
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
	if (Char && Char->HasAuthority() && ASC && Char->GetWorld())
	{
		CleanupStarfallTimer();

		// 1. Grant +40 Barrier
		ASC->GrantTemporaryShield(ShieldGrant);
		CachedStarfallAP = GetCharacterAttackPower(ASC, 32.f);

		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, Reach(3800.f));
		StarfallCenter = ResolveAimedGroundPoint(Char->GetWorld(), Char, StartLoc, AimDir, Reach(2400.f), 1200.f);

		// 2. Fire piercing Solar Star-Beam (210% AP Fire) along aim direction
		FVector BeamEnd = StartLoc + AimDir * Reach(3800.f);
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Char);
		FHitResult WallHit;
		if (Char->GetWorld()->LineTraceSingleByObjectType(WallHit, StartLoc, BeamEnd, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
		{
			BeamEnd = WallHit.ImpactPoint;
		}

		TArray<FHitResult> BeamHits;
		if (Char->GetWorld()->SweepMultiByObjectType(
			BeamHits,
			StartLoc,
			BeamEnd,
			FQuat::Identity,
			FCollisionObjectQueryParams(ECC_Pawn),
			FCollisionShape::MakeSphere(92.f),
			Params))
		{
			TSet<AActor*> HitSet;
			for (const FHitResult& Hit : BeamHits)
			{
				AActor* Target = Hit.GetActor();
				if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;
				HitSet.Add(Target);
				ASC->ApplyDamageToTarget(Target, 0.f, StarBeamScale, DuckTags::Damage_Fire, ProcCoefficient, Char, &Hit);
			}
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.50f, AbilityAccentColor);
		Char->MulticastSpawnBeam(StartLoc, BeamEnd, FLinearColor(1.0f, 0.78f, 0.22f, 1.f), 32.f, 0.44f);
		Char->MulticastSpawnBeam(StartLoc, BeamEnd, FLinearColor(1.0f, 0.98f, 0.90f, 1.f), 12.f, 0.30f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst")), Char->GetActorLocation(), 0.96f, 0.92f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-AimDir, 20.f, 0.22f, 4.0f);
		}

		BroadcastAbilityUsedEvent();

		// 3. A longer starfall keeps its pace and drops more stars.
		MeteorsSpawned = 0;
		StarfallMeteors = GetStarCount(UDuckRelicComponent::GetDurationScale(Char));
		SpawnNextStarMeteor();
		if (MeteorsSpawned < StarfallMeteors)
		{
			Char->GetWorldTimerManager().SetTimer(StarfallTimerHandle, this, &UGA_DuckSupernovaRing::SpawnNextStarMeteor, StarInterval, true);
			return;
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckSupernovaRing::SpawnNextStarMeteor()
{
	ADuckCharacterBase* Char = GetDuckCharacter();
	if (!IsActive() || !Char || !Char->HasAuthority() || !Char->GetWorld() || Char->IsDead())
	{
		CleanupStarfallTimer();
		if (IsActive())
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		}
		return;
	}

	const int32 Idx = MeteorsSpawned++;
	// Golden-angle spiral around StarfallCenter with gentle enemy snapping so meteors crush packs
	const float AngleRad = Idx * 2.3999632f;
	const float RingDist = (Idx == 0) ? 0.f : FMath::Lerp(180.f, Reach(NovaRadius), static_cast<float>(Idx) / static_cast<float>(FMath::Max(1, StarfallMeteors - 1)));
	FVector DropLoc = StarfallCenter + FVector(FMath::Cos(AngleRad) * RingDist, FMath::Sin(AngleRad) * RingDist, 0.f);

	// Snap odd meteors toward a nearby living enemy inside the cataclysm zone
	if (Idx % 2 == 1)
	{
		TArray<AActor*> NearbyTargets;
		const float ZoneRadSq = FMath::Square(Reach(NovaRadius) + 150.f);
		for (TActorIterator<ADuckEnemyCharacter> It(Char->GetWorld()); It; ++It)
		{
			ADuckEnemyCharacter* Enemy = *It;
			if (!Enemy || Enemy->IsDead() || Enemy->IsBurrowed()) continue;
			if ((StarfallCenter - Enemy->GetActorLocation()).SizeSquared2D() <= ZoneRadSq)
			{
				NearbyTargets.Add(Enemy);
			}
		}
		if (NearbyTargets.Num() > 0)
		{
			DropLoc = NearbyTargets[Idx % NearbyTargets.Num()]->GetActorLocation();
		}
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADuckHazardZone* Meteor = Char->GetWorld()->SpawnActor<ADuckHazardZone>(DropLoc, FRotator::ZeroRotator, SpawnParams))
	{
		Meteor->BlastSound = FName(TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst"));
		Meteor->BlastVolume = 0.72f;
		Meteor->BlastPitch = FMath::FRandRange(0.92f, 1.12f);
		Meteor->ConfigureHazard(
			Char,
			Reach(MeteorRadius),
			0.42f,
			0.f,
			CachedStarfallAP * AttackPowerScale,
			false,
			true,
			FLinearColor(1.0f, 0.72f, 0.18f, 1.f),
			DuckTags::Damage_Fire);
		Meteor->ConfigureBossStyle(EDuckHazardVisualStyle::SkyStrike, false, 0.f);
	}

	if (MeteorsSpawned >= StarfallMeteors)
	{
		CleanupStarfallTimer();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_DuckSupernovaRing::CleanupStarfallTimer()
{
	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		Char->GetWorldTimerManager().ClearTimer(StarfallTimerHandle);
	}
}

void UGA_DuckSupernovaRing::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	CleanupStarfallTimer();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================
// HERO 3 (UmbraBlade -> VEX) PRIMARY: REAPER'S REAVE
// ============================================================
UGA_DuckShadowFlurry::UGA_DuckShadowFlurry()
{
	AbilityDisplayName = FText::FromString(TEXT("Reaper's Reave"));
	AbilityHudLabel = FText::FromString(TEXT("Reave"));
	AbilityDescription = FText::FromString(TEXT("Reave for 95%, 110%, then 165% AP (+{Crit} crit). Spin on hit 3, leech {Leech} HP per foe and fire a {Wave} AP wave. Hold back to leap away on the spin."));
	ProcCoefficient = 0.6f;
	SecondaryProcCoefficient = 0.3f;
	ProcDetail = FText::FromString(TEXT("{Proc} per swing, {Proc2} for the wave"));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.34f;
	bScaleCooldownWithAttackSpeed = true;
	StrikeRadius = 295.f;
	ForwardOffset = 155.f;
	BonusCritChance = 0.15f;
	AbilityAccentColor = FLinearColor(0.68f, 0.22f, 1.0f, 1.f);
}

void UGA_DuckShadowFlurry::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Crit"), FText::AsPercent(BonusCritChance));
	Args.Add(TEXT("Wave"), FText::AsPercent(FinisherWaveScale));
	Args.Add(TEXT("Leech"), FMath::RoundToInt(FinisherLeechPerHit));
}

TArray<FDuckDamagePart> UGA_DuckShadowFlurry::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Swings"), .Scales = TArray<float>(ReaveScales, 3), .SplitVolley = FDuckDamagePart::MeleeHit, .BonusCrit = BonusCritChance},
		{.Label = TEXT("Wave"), .Scales = {FinisherWaveScale}, .SplitVolley = 1}};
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
	if (Char && Char->GetWorld())
	{
		const double Now = Char->GetWorld()->GetTimeSeconds();
		ComboStep = (Now - LastSwingTime < 1.20) ? ((ComboStep + 1) % 3) : 0;
		LastSwingTime = Now;

		const bool bFinisher = (ComboStep == 2);
		const float Scale = ReaveScales[ComboStep];
		const float Radius = Reach(StrikeRadius * (bFinisher ? 1.14f : 1.0f));
		const FLinearColor Color = bFinisher ? FLinearColor(0.88f, 0.56f, 1.0f, 1.f) : AbilityAccentColor;

		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		const FVector FlatDir = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		const FVector SafeDir = FlatDir.IsNearlyZero() ? Char->GetActorForwardVector().GetSafeNormal2D() : FlatDir;
		const FVector StrikeCenter = Char->GetActorLocation() + SafeDir * (bFinisher ? 0.f : Reach(ForwardOffset)) + FVector(0.f, 0.f, 20.f);

		const FVector Input = Char->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D();
		if (bFinisher && FVector::DotProduct(Input, SafeDir) < -.45f)
		{
			Char->LaunchCharacter(-SafeDir * 1060.f + FVector(0,0,200), true, true);
		}
		else
		{
			Char->LaunchCharacter(SafeDir * LungeSpeed(Char, SafeDir, bFinisher ? 490.f : 310.f), false, false);
		}
		Char->PlayAttackPulse(Color);

		if (Char->HasAuthority())
		{
			const EDuckAnimAction SwingAction = (ComboStep == 0)
				? EDuckAnimAction::MeleeSwing1
				: (ComboStep == 1 ? EDuckAnimAction::MeleeSwing2 : EDuckAnimAction::MeleeSwing3);
			Char->MulticastPlayAnimAction(SwingAction, bFinisher ? 0.34f : 0.24f, Color);

			const float SlashRoll = (ComboStep == 0) ? -18.f : (ComboStep == 1 ? 22.f : 0.f);
			const FRotator SlashRot(0.f, SafeDir.Rotation().Yaw, SlashRoll);
			const FVector SlashOrigin = Char->GetActorLocation() + SafeDir * 64.f + FVector(0.f, 0.f, 22.f);
			Char->MulticastSpawnSlashArc(SlashOrigin, SlashRot, Color, Radius, bFinisher ? 0.26f : 0.18f, ComboStep == 1);
			if (bFinisher)
			{
				Char->MulticastSpawnSlashArc(StrikeCenter - SafeDir * 64.f, FRotator(0.f, SafeDir.Rotation().Yaw + 180.f, 0.f), FLinearColor(0.94f, 0.90f, 1.0f, 1.f), Radius * 0.96f, 0.24f, true);
			}
		}

		if (Char->HasAuthority() && ASC)
		{
			UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char);
			const FDuckSynergyProfile Relics = RelicComp ? RelicComp->GetSynergyProfile() : FDuckSynergyProfile{};
			if (RelicComp)
			{
				const FVector WaveOrigin = Char->GetActorLocation() + SafeDir * 64.f + FVector(0.f, 0.f, 28.f);
				RelicComp->NotifyPrimaryAttackFired(WaveOrigin, SafeDir, true, Scale, nullptr);
				RelicComp->SetSuppressNextAbilityUsedOrbital(true);
			}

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
					if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;

					if (Char->GetWorld()->LineTraceTestByObjectType(Char->GetActorLocation(), Target->GetActorLocation(),
						FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
					HitSet.Add(Target);
					bHitAnyTarget = true;
					ASC->ApplyDamageToTarget(Target, 0.f, Scale, DuckTags::Damage_Physical, ProcCoefficient, Char, nullptr, nullptr, NAME_None, true);
					if (RelicComp) RelicComp->NotifyMeleeHit(Target, Scale, ProcCoefficient);

					if (bFinisher)
					{
						// Hit 3 Soul-Leech: +6 HP per enemy hit
						ASC->ApplyHealToSelf(FinisherLeechPerHit);
					}

				}
			}

			if (CritHandle.IsValid())
			{
				ASC->RemoveActiveGameplayEffect(CritHandle);
			}

			// Hit 3 releases a short-range piercing violet Crescent Wave (110% AP, 1900 cm/s, LifeSpan = 0.55s)
			if (bFinisher)
			{
				const FVector WaveSpawn = Char->GetActorLocation() + SafeDir * 72.f + FVector(0.f, 0.f, 26.f);
				// Crescents always fly at the crosshair.
				const auto* Aimer = Cast<ADuckPlayerCharacter>(Char);
				const FVector WaveDir = Aimer ? Aimer->GetAimDirectionFromPoint(WaveSpawn) : SafeDir;
				const FTransform WaveTransform(WaveDir.Rotation(), WaveSpawn);
				if (ADuckProjectile* Crescent = Char->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
					ADuckProjectile::StaticClass(), WaveTransform, Char, Char,
					ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
				{
					Crescent->InitialLifeSpan = 0.55f;
					Crescent->ConfigureProjectile(
						Char,
						0.f,
						FinisherWaveScale,
						1900.f,
						FLinearColor(0.76f, 0.30f, 1.0f, 1.f),
						true,
						DuckTags::Damage_Arcane,
						SecondaryProcCoefficient,
						5,
						0.f,
						nullptr);
					Crescent->bMainAttack = true;
					Crescent->VisualStyle = EDuckProjectileStyle::CrescentWave;
					Crescent->VisualScale = 1.15f;
					Crescent->BioLeechHeal = FinisherLeechPerHit;
					Crescent->BioLeechChilledHeal = FinisherLeechPerHit;
					if (RelicComp)
					{
						RelicComp->StampRangedProjectile(Crescent, 1);
					}
					Crescent->FinishSpawning(WaveTransform);
				}
				Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_EnergyWaveSlash.SFX_EnergyWaveSlash")), WaveSpawn, 0.72f, 1.22f);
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
					PlayerChar->ClientPunchCamera(SafeDir, bFinisher ? 16.f : 8.f, bFinisher ? 0.16f : 0.09f, bFinisher ? -2.6f : -0.9f);
				}
			}

			BroadcastAbilityUsedEvent();
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 3 (UmbraBlade -> VEX) SECONDARY: WHIRLING SCYTHE
// ============================================================
UGA_DuckShadowFan::UGA_DuckShadowFan()
{
	AbilityDisplayName = FText::FromString(TEXT("Whirling Scythe"));
	AbilityHudLabel = FText::FromString(TEXT("Whirl"));
	AbilityDescription = FText::FromString(TEXT("Throw a spinning scythe that hunts down foes on its own. It cuts everything within {Radius} m for {Damage} AP every {Every}s for {Time}s, then flies back to you."));
	ProcCoefficient = 0.5f;
	ProcDetail = FText::FromString(TEXT("{Proc} per cut"));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 5.0f;
	bScaleCooldownWithAttackSpeed = false;
	AttackPowerScale = 0.9f;
	ProjectileSpeed = 2250.f;
	ProjectileCount = 1;
	SpreadDegrees = 0.f;
	PierceCount = 0;
	ExplosionRadius = 0.f;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(0.74f, 0.26f, 1.0f, 1.f);
}

void UGA_DuckShadowFan::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Radius"), FText::AsNumber(CutRadius / 100.f));
	Args.Add(TEXT("Every"), FText::AsNumber(CutInterval));
	Args.Add(TEXT("Time"), FText::AsNumber(HuntDuration * DurationScale));
}

TArray<FDuckDamagePart> UGA_DuckShadowFan::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Cuts"), .Scales = {AttackPowerScale}, .Count = FMath::Max(1, FMath::CeilToInt(HuntDuration * DurationScale / CutInterval - 0.02f))}};
}

void UGA_DuckShadowFan::ActivateAbility(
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
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, 1600.f);
		const FTransform SpawnTransform(AimDir.Rotation(), StartLoc);
		if (ADuckProjectile* Scythe = Char->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
			ADuckProjectile::StaticClass(), SpawnTransform, Char, Char, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Scythe->ConfigureProjectile(Char, 0.f, AttackPowerScale, ProjectileSpeed, AbilityAccentColor, true, ElementTag, ProcCoefficient);
			// Flying longer before it hunts is what sends the scythe further.
			Scythe->ConfigureHuntingScythe(Reach(OutwardTime), HuntDuration * UDuckRelicComponent::GetDurationScale(Char),
				CutInterval, AttackPowerScale, Reach(CutRadius), Reach(SeekRange));
			Scythe->FinishSpawning(SpawnTransform);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::MeleeSwing1, 0.34f, AbilityAccentColor);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_ScytheThrow.SFX_ScytheThrow")), StartLoc, 0.88f, 1.f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(AimDir, 12.f, 0.14f, 2.2f);
		}
		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 3 (UmbraBlade -> VEX) SPECIAL: EVISCERATE OMNISLASH
// ============================================================
UGA_DuckEclipseBlink::UGA_DuckEclipseBlink()
{
	AbilityDisplayName = FText::FromString(TEXT("Eviscerate Omnislash"));
	AbilityHudLabel = FText::FromString(TEXT("Slash"));
	AbilityDescription = FText::FromString(TEXT("Strike a foe within 15 m every {Every}s for {Time}s, teleporting between them. Each strike deals {PerStrike} AP and always crits. You cannot be hurt meanwhile. A longer effect duration adds strikes."));
	ProcCoefficient = 0.3f;
	SecondaryProcCoefficient = 0.f;
	ProcDetail = FText::FromString(TEXT("{Proc} for each strike, {Proc2} for foes beside it"));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 12.5f;
	BlinkDistance = 1500.f;
	NovaRadius = 210.f;
	AttackPowerScale = 0.95f;
	AbilityAccentColor = FLinearColor(0.82f, 0.30f, 1.0f, 1.f);
}

void UGA_DuckEclipseBlink::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("PerStrike"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Every"), FText::AsNumber(StrikeInterval));
	Args.Add(TEXT("Time"), FText::AsNumber(SlashDuration * DurationScale));
}

TArray<FDuckDamagePart> UGA_DuckEclipseBlink::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Strikes"), .Scales = {AttackPowerScale}, .Count = GetStrikeCount(DurationScale), .BonusCrit = 1.f},
		{.Label = TEXT("Foes beside it"), .Scales = {AttackPowerScale * OmnislashSideRatio}, .BonusCrit = 1.f}};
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
		CleanupOmnislashTimer();

		FVector StartLoc;
		const float BlinkRange = Reach(BlinkDistance);
		const FVector AimDir = GetAimDirection(StartLoc, BlinkRange);
		const FVector Origin = Char->GetActorLocation();
		SafeReturnOrigin = Origin;

		// Lock onto aimed target first, otherwise nearest combat target within 1500 cm
		AActor* LockedTarget = FindAimedCombatTarget(Char->GetWorld(), StartLoc, AimDir, BlinkRange, 0.50f);
		if (!LockedTarget)
		{
			float BestDistSq = FMath::Square(BlinkRange);
			for (TActorIterator<ADuckBossPylon> It(Char->GetWorld()); It; ++It)
			{
				if (*It && (*It)->IsPylonActive())
				{
					const float D2 = FVector::DistSquared(Origin, (*It)->GetActorLocation());
					if (D2 < BestDistSq) { BestDistSq = D2; LockedTarget = *It; }
				}
			}
			for (TActorIterator<ADuckEnemyCharacter> It(Char->GetWorld()); It; ++It)
			{
				if (*It && !(*It)->IsDead() && !(*It)->IsBurrowed())
				{
					const float D2 = FVector::DistSquared(Origin, (*It)->GetActorLocation());
					if (D2 < BestDistSq) { BestDistSq = D2; LockedTarget = *It; }
				}
			}
		}

		PrimaryTarget = LockedTarget;
		const FVector FlatAim = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		OmnislashAnchor = LockedTarget
			? LockedTarget->GetActorLocation()
			: (Origin + (FlatAim.IsNearlyZero() ? Char->GetActorForwardVector().GetSafeNormal2D() : FlatAim) * 450.f);

		StrikesRemaining = GetStrikeCount(UDuckRelicComponent::GetDurationScale(Char));
		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, StrikesRemaining * StrikeInterval + SafeAfter, 1.0f);
		StrikeIndex = 0;

		BroadcastAbilityUsedEvent();

		ExecuteNextOmnislashStrike();
		if (StrikesRemaining > 0 && IsActive())
		{
			Char->GetWorldTimerManager().SetTimer(OmnislashTimerHandle, this, &UGA_DuckEclipseBlink::ExecuteNextOmnislashStrike, StrikeInterval, true);
			return;
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckEclipseBlink::ExecuteNextOmnislashStrike()
{
	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (!IsActive() || !Char || !Char->HasAuthority() || !ASC || !Char->GetWorld() || Char->IsDead())
	{
		CleanupOmnislashTimer();
		if (IsActive())
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		}
		return;
	}

	// Collect live targets around OmnislashAnchor (1500 cm arena search)
	TArray<AActor*> LiveTargets;
	const float SearchSq = FMath::Square(Reach(BlinkDistance));
	for (TActorIterator<ADuckBossPylon> It(Char->GetWorld()); It; ++It)
	{
		if (*It && (*It)->IsPylonActive() && FVector::DistSquared(OmnislashAnchor, (*It)->GetActorLocation()) <= SearchSq)
		{
			LiveTargets.Add(*It);
		}
	}
	for (TActorIterator<ADuckEnemyCharacter> It(Char->GetWorld()); It; ++It)
	{
		if (*It && !(*It)->IsDead() && !(*It)->IsBurrowed() && FVector::DistSquared(OmnislashAnchor, (*It)->GetActorLocation()) <= SearchSq)
		{
			LiveTargets.Add(*It);
		}
	}

	AActor* StrikeTarget = nullptr;
	if (LiveTargets.Num() > 0)
	{
		if (StrikeIndex == 0 && PrimaryTarget.IsValid() && IsValidCombatTarget(PrimaryTarget.Get()))
		{
			StrikeTarget = PrimaryTarget.Get();
		}
		else
		{
			StrikeTarget = LiveTargets[StrikeIndex % LiveTargets.Num()];
		}
		OmnislashAnchor = StrikeTarget->GetActorLocation();
	}

	const FVector PrevLoc = Char->GetActorLocation();
	const float Angle = StrikeIndex * 2.3999632f; // Golden-angle crisscross around target
	const FVector FlankOffset(FMath::Cos(Angle) * 145.f, FMath::Sin(Angle) * 145.f, 0.f);
	const FVector DesiredPos = FindTerrainSafePoint(Char->GetWorld(), Char, OmnislashAnchor + FlankOffset, SafeReturnOrigin);
	const FVector ToAnchor = (OmnislashAnchor - DesiredPos).GetSafeNormal2D();

	Char->SetActorLocation(DesiredPos, false, nullptr, ETeleportType::TeleportPhysics);
	if (!ToAnchor.IsNearlyZero())
	{
		Char->SetActorRotation(ToAnchor.Rotation());
	}

	const bool bFinalStrike = (StrikesRemaining <= 1);
	const FVector SlashCenter = StrikeTarget ? (StrikeTarget->GetActorLocation() + FVector(0.f, 0.f, 36.f)) : (OmnislashAnchor + FVector(0.f, 0.f, 36.f));
	const FLinearColor Violet(0.80f, 0.28f, 1.0f, 1.f);
	const FLinearColor Silver(0.95f, 0.92f, 1.0f, 1.f);

	const EDuckAnimAction SwingAnim = (StrikeIndex % 3 == 0) ? EDuckAnimAction::MeleeSwing1 : ((StrikeIndex % 3 == 1) ? EDuckAnimAction::MeleeSwing2 : EDuckAnimAction::MeleeSwing3);
	Char->MulticastPlayAnimAction(SwingAnim, StrikeInterval + 0.08f, Violet);
	Char->MulticastSpawnBeam(PrevLoc + FVector(0.f, 0.f, 32.f), DesiredPos + FVector(0.f, 0.f, 32.f), Violet, 18.f, 0.28f);
	Char->MulticastSpawnBeam(PrevLoc + FVector(0.f, 0.f, 32.f), SlashCenter, Silver, 10.f, 0.22f);
	Char->MulticastSpawnSlashArc(SlashCenter, FRotator(0.f, FMath::RadiansToDegrees(Angle), (StrikeIndex % 2 == 0) ? 28.f : -32.f), Violet, Reach(NovaRadius) * 1.15f, 0.22f, StrikeIndex % 2 == 1);
	Char->MulticastSpawnSlashArc(SlashCenter, FRotator(0.f, FMath::RadiansToDegrees(Angle) + 90.f, -24.f), Silver, Reach(NovaRadius), 0.20f, StrikeIndex % 2 == 0);
	Char->MulticastSpawnNiagara(SlashCenter, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.10f);
	Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_AttackSwing.SFX_AttackSwing")), SlashCenter, 0.85f, 1.12f + StrikeIndex * 0.06f);

	// Guaranteed-crit strike (95% AP) hitting primary target + close cleave
	FDuckStatBonus GuaranteedCrit;
	GuaranteedCrit.CritChance = 1.0f;
	const FActiveGameplayEffectHandle CritHandle = ASC->ApplyStatBonusesEffect(GuaranteedCrit, 1.0f, -1.f);

	TSet<AActor*> HitSet;
	if (StrikeTarget)
	{
		HitSet.Add(StrikeTarget);
		ASC->ApplyDamageToTarget(StrikeTarget, 0.f, AttackPowerScale, DuckTags::Damage_Arcane, ProcCoefficient, Char, nullptr);
	}
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams QParams;
	QParams.AddIgnoredActor(Char);
	if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, SlashCenter, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Reach(NovaRadius)), QParams))
	{
		for (const FOverlapResult& Res : Overlaps)
		{
			AActor* Cand = Res.GetActor();
			if (!Cand || HitSet.Contains(Cand) || !IsValidCombatTarget(Cand)) continue;
			HitSet.Add(Cand);
			ASC->ApplyDamageToTarget(Cand, 0.f, AttackPowerScale * OmnislashSideRatio, DuckTags::Damage_Arcane, SecondaryProcCoefficient, Char, nullptr);
		}
	}

	if (CritHandle.IsValid())
	{
		ASC->RemoveActiveGameplayEffect(CritHandle);
	}

	if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
	{
		PlayerChar->ClientPunchCamera(ToAnchor.IsNearlyZero() ? FVector::ForwardVector : ToAnchor, bFinalStrike ? 20.f : 9.f, bFinalStrike ? 0.20f : 0.09f, bFinalStrike ? 6.0f : 1.5f);
	}

	++StrikeIndex;
	--StrikesRemaining;

	if (StrikesRemaining <= 0)
	{
		Char->MulticastSpawnVfx(SlashCenter, Violet, 34.f, 340.f, 0.36f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnNiagara(SlashCenter, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.35f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact")), SlashCenter, 0.95f, 1.20f);
		CleanupOmnislashTimer();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_DuckEclipseBlink::CleanupOmnislashTimer()
{
	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		Char->GetWorldTimerManager().ClearTimer(OmnislashTimerHandle);
	}
	PrimaryTarget.Reset();
}

void UGA_DuckEclipseBlink::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	CleanupOmnislashTimer();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================
// HERO 4 (VerdantWarden -> BRAMBLE) PRIMARY: VENOM SPORE-VOLLEY
// ============================================================
UGA_DuckThornLance::UGA_DuckThornLance()
{
	AbilityDisplayName = FText::FromString(TEXT("Venom Spore-Volley"));
	AbilityHudLabel = FText::FromString(TEXT("Venom"));
	AbilityDescription = FText::FromString(TEXT("Spit {Count} homing spores for {Damage} AP each. They spread across foes or swarm a lone target. Hits slow and heal {Heal} HP, or {BlightHeal} HP against slowed foes."));
	ProcCoefficient = 0.25f;
	ProcDetail = FText::FromString(TEXT("{Proc} per spore"));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	// Four spores instead of three: weaker and slower shots with the same damage per second.
	BaseCooldown = 0.4f;
	bScaleCooldownWithAttackSpeed = true;
	AttackPowerScale = 0.4f;
	ProjectileSpeed = 2100.f;
	ProjectileCount = 4;
	SpreadDegrees = 12.f;
	ExplosionRadius = 120.f;
	bHoming = true;
	HomingStrength = 3.5f;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(0.32f, 0.96f, 0.36f, 1.f);
}

void UGA_DuckThornLance::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Count"), FMath::Max(1, ProjectileCount));
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Heal"), FMath::RoundToInt(BioLeechHeal));
	Args.Add(TEXT("BlightHeal"), FMath::RoundToInt(BioLeechBlightedHeal));
}

TArray<FDuckDamagePart> UGA_DuckThornLance::GetDamageParts(float DurationScale) const
{
	const int32 Count = FMath::Max(1, ProjectileCount);
	return {{.Label = TEXT("Spores"), .Scales = {AttackPowerScale}, .Count = Count, .SplitVolley = Count}};
}

void UGA_DuckThornLance::ActivateAbility(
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
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, 2600.f);
		const FRotator BaseRot = AimDir.Rotation();
		TArray<AActor*> Claimed;
		AActor* InitialTarget = FindAimedCombatTarget(Char->GetWorld(), StartLoc, AimDir, Reach(2400.f), 0.62f, &Claimed);
		if (InitialTarget) Claimed.Add(InitialTarget);
		UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char);
		const int32 Count = FMath::Max(1, ProjectileCount);

		for (int32 i = 0; i < Count; ++i)
		{
			const float Step = (Count > 1) ? (SpreadDegrees / static_cast<float>(Count - 1)) : 0.f;
			const float YawOff = (Count > 1) ? (-SpreadDegrees * 0.5f + Step * i) : 0.f;
			AActor* Focus = InitialTarget;
			if (i != Count / 2 && InitialTarget)
			{
				const FVector SideAim = AimDir.RotateAngleAxis(YawOff * 3.f, FVector::UpVector);
				if (AActor* Other = FindAimedCombatTarget(Char->GetWorld(), StartLoc, SideAim, Reach(2400.f), .76f, &Claimed))
				{
					Focus = Other;
					Claimed.Add(Other);
				}
			}
			const FRotator Direction = Focus ? (Focus->GetActorLocation()-StartLoc).Rotation() : BaseRot;
			const FRotator ShotRot = Direction + FRotator(i == Count/2 ? 0.f : 7.f, YawOff * 1.6f, 0.f);
			const FTransform SpawnTransform(ShotRot, StartLoc);

			if (ADuckProjectile* Glob = Char->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
				ADuckProjectile::StaticClass(), SpawnTransform, Char, Char,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				const FLinearColor GlobCol = (i == 1)
					? FLinearColor(0.68f, 1.0f, 0.24f, 1.f)
					: AbilityAccentColor;

				Glob->ConfigureProjectile(
					Char,
					0.f,
					AttackPowerScale,
					ProjectileSpeed,
					GlobCol,
					true,
					ElementTag,
					ProcCoefficient,
					0,
					ExplosionRadius,
					Focus);

				Glob->bMainAttack = true;
				Glob->VisualStyle = EDuckProjectileStyle::PrismOrb;
				Glob->VisualScale = 0.84f;
				Glob->HomingTurnRate = HomingStrength;
				Glob->bChillOnHit = true;
				Glob->BioLeechHeal = BioLeechHeal;
				Glob->BioLeechChilledHeal = BioLeechBlightedHeal;

				if (RelicComp)
				{
					RelicComp->StampRangedProjectile(Glob, Count);
				}
				Glob->FinishSpawning(SpawnTransform);
			}
		}

		if (RelicComp)
		{
			RelicComp->NotifyPrimaryAttackFired(StartLoc, AimDir, false, AttackPowerScale * Count, nullptr);
			RelicComp->SetSuppressNextAbilityUsedOrbital(true);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::RangedShot, 0.22f, AbilityAccentColor);
		Char->MulticastMuzzleFlash(StartLoc, BaseRot, AbilityAccentColor, 0.48f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-AimDir, 6.f, 0.10f, -0.8f);
		}
		BroadcastAbilityUsedEvent();
	}

	if (Char)
	{
		Char->PlayAttackPulseWithSound(AbilityAccentColor, TEXT("/Game/Duck/Audio/SFX_SporeSpit.SFX_SporeSpit"), 0.58f, 0.06f);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 4 (VerdantWarden -> BRAMBLE) SECONDARY: LOTUS FLASK
// ============================================================
UGA_DuckGaleCyclone::UGA_DuckGaleCyclone()
{
	AbilityDisplayName = FText::FromString(TEXT("Lotus Flask"));
	AbilityHudLabel = FText::FromString(TEXT("Flask"));
	AbilityDescription = FText::FromString(TEXT("Throw a flask that breaks where it lands. Allies in the {Radius} m bloom instantly gain {FirstHeal} max HP and {FirstBarrier} Barrier, then {Heal} HP and {Barrier} Barrier every 0.5s for {Time}s. Foes inside take {Damage} AP every 0.5s and are slowed."));
	ProcCoefficient = 0.f;
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 5.8f;
	AbilityAccentColor = FLinearColor(1.0f, 0.76f, 0.40f, 1.f);
}

void UGA_DuckGaleCyclone::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Radius"), FText::AsNumber(BloomRadius / 100.f));
	Args.Add(TEXT("FirstHeal"), FText::AsPercent(FirstHeal));
	Args.Add(TEXT("FirstBarrier"), FText::AsPercent(FirstBarrier));
	Args.Add(TEXT("Heal"), FText::AsPercent(HealPerTick));
	Args.Add(TEXT("Barrier"), FText::AsPercent(BarrierPerTick));
	Args.Add(TEXT("Time"), FText::AsNumber(BloomDuration * DurationScale));
}

TArray<FDuckDamagePart> UGA_DuckGaleCyclone::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Bloom"), .Scales = {AttackPowerScale}, .Suffix = TEXT(" every 0.5s")}};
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
	if (Char && Char->HasAuthority() && Char->GetWorld())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		// A little lift, like a real throw
		const FVector ThrowDir = (AimDir + FVector(0.f, 0.f, 0.14f)).GetSafeNormal();
		const FTransform SpawnTransform(ThrowDir.Rotation(), StartLoc);
		if (ADuckProjectile* Flask = Char->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
			ADuckProjectile::StaticClass(), SpawnTransform, Char, Char, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Flask->ConfigureProjectile(Char, 0.f, 0.f, ThrowSpeed, AbilityAccentColor, true, DuckTags::Damage_Arcane, 0.f);
			Flask->ConfigureFlask(ThrowGravity, [WeakThis = TWeakObjectPtr<UGA_DuckGaleCyclone>(this), WeakChar = TWeakObjectPtr<ADuckCharacterBase>(Char)](const FVector& Where)
			{
				if (WeakThis.IsValid() && WeakChar.IsValid()) WeakThis->OpenBloom(*WeakChar, Where);
			});
			Flask->FinishSpawning(SpawnTransform);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.36f, AbilityAccentColor);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_FlaskThrow.SFX_FlaskThrow")), StartLoc, 0.85f, 1.f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-AimDir, 9.f, 0.14f, -1.2f);
		}
		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckGaleCyclone::OpenBloom(ADuckCharacterBase& Char, const FVector& Where) const
{
	// Broken on a wall or a foe, the bloom still opens on the ground below.
	FVector Ground = Where;
	FHitResult Floor;
	if (Char.GetWorld()->LineTraceSingleByObjectType(Floor, Where + FVector(0.f, 0.f, 40.f), Where - FVector(0.f, 0.f, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		Ground = Floor.ImpactPoint;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADuckHazardZone* Bloom = Char.GetWorld()->SpawnActor<ADuckHazardZone>(Ground, FRotator::ZeroRotator, Params))
	{
		Bloom->AllyFirstHeal = FirstHeal;
		Bloom->AllyFirstShield = FirstBarrier;
		Bloom->ConfigureHealingToxicPool(&Char, Reach(BloomRadius), 0.05f, BloomDuration * UDuckRelicComponent::GetDurationScale(&Char),
			GetCharacterAttackPower(Char.GetDuckASC(), 25.f) * AttackPowerScale, HealPerTick, BarrierPerTick, AbilityAccentColor);
	}
}

// ============================================================
// HERO 4 (VerdantWarden -> BRAMBLE) SPECIAL: EPIDEMIC BLOOM
// ============================================================
UGA_DuckSanctuaryTotem::UGA_DuckSanctuaryTotem()
{
	AbilityDisplayName = FText::FromString(TEXT("Epidemic Bloom"));
	AbilityHudLabel = FText::FromString(TEXT("Epidemic"));
	AbilityDescription = FText::FromString(TEXT("Heal yourself and allies within 18 m for {Heal} of max HP and give {Barrier} Barrier. A plague jumps across up to {Foes} foes, dealing {Damage} AP to each and slowing them. A longer effect duration reaches more foes."));
	ProcCoefficient = 0.3f;
	ProcDetail = FText::FromString(TEXT("{Proc} per foe"));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 20.0f;
	AbilityAccentColor = FLinearColor(0.22f, 0.98f, 0.48f, 1.f);
}

void UGA_DuckSanctuaryTotem::AddDescriptionArguments(FFormatNamedArguments& Args, float DurationScale) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(ChainDamageScale));
	Args.Add(TEXT("Heal"), FText::AsPercent(AllyHealShare));
	Args.Add(TEXT("Barrier"), FText::AsPercent(AllyBarrierShare));
	Args.Add(TEXT("Foes"), GetFoeCount(DurationScale));
}

TArray<FDuckDamagePart> UGA_DuckSanctuaryTotem::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Each foe"), .Scales = {ChainDamageScale}}};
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
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && ASC && Char->GetWorld())
	{
		CleanupEpidemicTimer();
		const FVector Origin = Char->GetActorLocation();

		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.46f, AbilityAccentColor);
		Char->MulticastSpawnVfx(Origin, AbilityAccentColor, 34.f, 420.f, 0.48f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnNiagara(Origin + FVector(0.f, 0.f, 36.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive")), 1.45f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_EpidemicBloom.SFX_EpidemicBloom")), Origin, 0.95f, 1.f);

		// 1. Heal Bramble and all living teammates around it
		const float HealRangeSq = FMath::Square(Reach(AllyHealRange));
		for (TActorIterator<ADuckPlayerCharacter> It(Char->GetWorld()); It; ++It)
		{
			ADuckPlayerCharacter* Ally = *It;
			if (!Ally || Ally->IsDead()) continue;
			if (FVector::DistSquared(Origin, Ally->GetActorLocation()) <= HealRangeSq)
			{
				if (UDuckAbilitySystemComponent* AllyASC = Ally->GetDuckASC())
				{
					AllyASC->ReceiveSupport(Char, AllyHealShare, AllyBarrierShare);
				}
				if (Ally != Char)
				{
					Char->MulticastSpawnBeam(Origin + FVector(0.f, 0.f, 45.f), Ally->GetActorLocation() + FVector(0.f, 0.f, 45.f), AbilityAccentColor, 16.f, 0.45f);
				}
				Char->MulticastSpawnVfx(Ally->GetActorLocation(), AbilityAccentColor, 20.f, 145.f, 0.42f, EDuckVfxShape::PillarBeam);
			}
		}

		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(FVector::UpVector, 15.f, 0.18f, 3.5f);
		}

		BroadcastAbilityUsedEvent();

		// 2. Find initial Contagion target within 1600 cm (preferring aimed foe, else nearest)
		FVector StartLoc;
		const float FirstRange = Reach(InitialRange);
		const FVector AimDir = GetAimDirection(StartLoc, FirstRange);
		AActor* PatientZero = FindAimedCombatTarget(Char->GetWorld(), StartLoc, AimDir, FirstRange, 0.55f);
		if (!PatientZero)
		{
			float BestDistSq = FMath::Square(FirstRange);
			for (TActorIterator<ADuckBossPylon> It(Char->GetWorld()); It; ++It)
			{
				if (*It && (*It)->IsPylonActive())
				{
					const float D2 = FVector::DistSquared(Origin, (*It)->GetActorLocation());
					if (D2 < BestDistSq) { BestDistSq = D2; PatientZero = *It; }
				}
			}
			for (TActorIterator<ADuckEnemyCharacter> It(Char->GetWorld()); It; ++It)
			{
				if (*It && !(*It)->IsDead() && !(*It)->IsBurrowed())
				{
					const float D2 = FVector::DistSquared(Origin, (*It)->GetActorLocation());
					if (D2 < BestDistSq) { BestDistSq = D2; PatientZero = *It; }
				}
			}
		}

		if (PatientZero)
		{
			EpidemicHitActors.Reset();
			EpidemicJumpsRemaining = GetFoeCount(UDuckRelicComponent::GetDurationScale(Char));
			EpidemicLastLoc = Origin + FVector(0.f, 0.f, 45.f);

			// Hit Patient Zero immediately
			EpidemicHitActors.Add(PatientZero);
			--EpidemicJumpsRemaining;
			const FVector ZeroPos = PatientZero->GetActorLocation() + FVector(0.f, 0.f, 50.f);
			Char->MulticastSpawnLightningArc(EpidemicLastLoc, ZeroPos, AbilityAccentColor, 18.f, 0.34f);
			ASC->ApplyDamageToTarget(PatientZero, 0.f, ChainDamageScale, DuckTags::Damage_Arcane, ProcCoefficient, Char, nullptr);
			if (UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(PatientZero)))
			{
				TargetASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
				TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.8f * UDuckRelicComponent::GetDurationScale(Char), 0.60f);
			}
			EpidemicLastLoc = ZeroPos;

			if (EpidemicJumpsRemaining > 0)
			{
				Char->GetWorldTimerManager().SetTimer(EpidemicTimerHandle, this, &UGA_DuckSanctuaryTotem::ExecuteNextEpidemicJump, 0.09f, true);
				return;
			}
		}
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckSanctuaryTotem::ExecuteNextEpidemicJump()
{
	ADuckCharacterBase* Char = GetDuckCharacter();
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (!IsActive() || !Char || !Char->HasAuthority() || !ASC || !Char->GetWorld() || Char->IsDead() || EpidemicJumpsRemaining <= 0)
	{
		CleanupEpidemicTimer();
		if (IsActive())
		{
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		}
		return;
	}

	AActor* NextTarget = nullptr;
	float BestDistSq = FMath::Square(Reach(ChainRange));

	for (TActorIterator<ADuckBossPylon> It(Char->GetWorld()); It; ++It)
	{
		ADuckBossPylon* Pylon = *It;
		if (!Pylon || !Pylon->IsPylonActive() || EpidemicHitActors.Contains(Pylon)) continue;
		const float D2 = FVector::DistSquared(EpidemicLastLoc, Pylon->GetActorLocation());
		if (D2 < BestDistSq) { BestDistSq = D2; NextTarget = Pylon; }
	}
	for (TActorIterator<ADuckEnemyCharacter> It(Char->GetWorld()); It; ++It)
	{
		ADuckEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDead() || Enemy->IsBurrowed() || EpidemicHitActors.Contains(Enemy)) continue;
		const float D2 = FVector::DistSquared(EpidemicLastLoc, Enemy->GetActorLocation());
		if (D2 < BestDistSq) { BestDistSq = D2; NextTarget = Enemy; }
	}

	if (!NextTarget)
	{
		CleanupEpidemicTimer();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		return;
	}

	EpidemicHitActors.Add(NextTarget);
	--EpidemicJumpsRemaining;

	const FVector TargetPos = NextTarget->GetActorLocation() + FVector(0.f, 0.f, 50.f);
	Char->MulticastSpawnLightningArc(EpidemicLastLoc, TargetPos, AbilityAccentColor, 16.f, 0.30f);
	Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc")), TargetPos, 0.56f, 0.86f);
	ASC->ApplyDamageToTarget(NextTarget, 0.f, ChainDamageScale, DuckTags::Damage_Arcane, ProcCoefficient, Char, nullptr);

	if (UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(NextTarget)))
	{
		TargetASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
		TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.8f * UDuckRelicComponent::GetDurationScale(Char), 0.60f);
	}

	EpidemicLastLoc = TargetPos;

	if (EpidemicJumpsRemaining <= 0)
	{
		CleanupEpidemicTimer();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
	}
}

void UGA_DuckSanctuaryTotem::CleanupEpidemicTimer()
{
	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		Char->GetWorldTimerManager().ClearTimer(EpidemicTimerHandle);
	}
	EpidemicHitActors.Reset();
}

void UGA_DuckSanctuaryTotem::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	CleanupEpidemicTimer();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
