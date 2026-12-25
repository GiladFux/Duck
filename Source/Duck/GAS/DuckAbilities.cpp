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
	constexpr float BloomPoolScale = 0.42f;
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
		if (World->LineTraceSingleByObjectType(
			GroundHit,
			DesiredLoc + FVector(0.f, 0.f, 650.f),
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
// HERO 1 (Strider -> RICOCHET) PRIMARY: SCATTERBURST
// ============================================================
UGA_DuckProjectileAttack::UGA_DuckProjectileAttack()
{
	AbilityDisplayName = FText::FromString(TEXT("Scatterburst"));
	AbilityHudLabel = FText::FromString(TEXT("Scatter"));
	AbilityDescription = FText::FromString(TEXT("Fire {Count} pellets for {Damage} AP each. Pause 0.9 s between shots to fire one piercing slug instead. Back attacks and cloaked shots always crit."));
	ProcCoefficient = 0.2f;
	SecondaryProcCoefficient = 1.f;
	ProcDetail = FText::FromString(TEXT("{Proc} per pellet, {Proc2} for the slug"));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.42f;
	bScaleCooldownWithAttackSpeed = true;
	AttackPowerScale = 0.42f;
	ProjectileSpeed = 3400.f;
	ProjectileCount = 5;
	SpreadDegrees = 11.f;
	PierceCount = 0;
	ExplosionRadius = 0.f;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(1.0f, 0.76f, 0.22f, 1.f);
}

void UGA_DuckProjectileAttack::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Count"), FMath::Max(1, ProjectileCount));
	Args.Add(TEXT("Pierce"), PierceCount);
}

TArray<FDuckDamagePart> UGA_DuckProjectileAttack::GetDamageParts(float DurationScale) const
{
	const int32 Count = FMath::Max(1, ProjectileCount);
	return {
		{.Label = TEXT("Pellets"), .Scales = {AttackPowerScale}, .Count = Count, .SplitVolley = FMath::Min(Count, 3)},
		{.Label = TEXT("Slug"), .Scales = {AttackPowerScale * Count}, .SplitVolley = 1}};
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
	if (Avatar && Avatar->HasAuthority() && Avatar->GetWorld())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc);
		const FRotator BaseRot = AimDir.Rotation();

		AActor* InitialHomingTarget = bHoming ? FindAimedCombatTarget(Avatar->GetWorld(), StartLoc, AimDir, 2600.f, 0.65f) : nullptr;
		const int32 Pellets = FMath::Max(1, ProjectileCount);
		UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Avatar);

		ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Avatar);
		const bool bIsScatterburst = (GetClass() == UGA_DuckProjectileAttack::StaticClass());
		const double Now = Avatar->GetWorld()->GetTimeSeconds();
		const bool bSlug = bIsScatterburst && LastScatterTime >= 0. && Now - LastScatterTime >= .90;
		LastScatterTime = Now;
		const int32 SafeProjectileCount = bSlug ? 1 : Pellets;
		const float DamagePerShot = AttackPowerScale * (bSlug ? Pellets : 1);
		const bool bCloakOrQueuedCrit = PlayerChar && (PlayerChar->IsStealthCloaked() || PlayerChar->ConsumeGuaranteedNextCrit());

		// Clamp volley attenuation to <= 3 so multi-pellet Scatterburst retains BriarMirror SplitCount >= 2 for synergy parity
		const int32 StampVolleySize = FMath::Min(SafeProjectileCount, 3);

		for (int32 i = 0; i < SafeProjectileCount; ++i)
		{
			float YawOffset = 0.f;
			float PitchOffset = 0.f;
			if (SafeProjectileCount > 1)
			{
				const float Step = SpreadDegrees / FMath::Max(1, SafeProjectileCount - 1);
				YawOffset = -SpreadDegrees * 0.5f + Step * i;
				// Subtle diamond stagger on outer/inner pellets for crisp shotgun silhouette
				PitchOffset = (i % 2 == 0) ? 0.8f : -0.8f;
			}
			const FRotator ShotRot = BaseRot + FRotator(PitchOffset, YawOffset, 0.f);
			const FTransform SpawnTransform(ShotRot, StartLoc);

			if (ADuckProjectile* Proj = Avatar->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
				ADuckProjectile::StaticClass(), SpawnTransform, Avatar, Cast<APawn>(Avatar),
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				const FLinearColor PelletCol = (bSlug || (bIsScatterburst && i % 2 == 1))
					? FLinearColor(0.22f, 0.94f, 1.0f, 1.f)
					: AbilityAccentColor;

				Proj->ConfigureProjectile(
					Avatar,
					0.f,
					DamagePerShot,
					bSlug ? ProjectileSpeed * 1.65f : ProjectileSpeed,
					PelletCol,
					true,
					ElementTag,
					bSlug ? SecondaryProcCoefficient : ProcCoefficient,
					PierceCount + (bSlug ? 3 : 0),
					ExplosionRadius,
					InitialHomingTarget);

				if (bIsScatterburst)
				{
					Proj->VisualStyle = EDuckProjectileStyle::CrystalShard;
					Proj->VisualScale = bSlug ? 1.7f : 0.92f;
					Proj->bBackstabCrit = true;
					Proj->bGuaranteedCrit = bCloakOrQueuedCrit;
				}
				if (bHoming)
				{
					Proj->HomingTurnRate = HomingStrength;
				}
				if (RelicComp)
				{
					RelicComp->StampRangedProjectile(Proj, StampVolleySize);
				}
				Proj->FinishSpawning(SpawnTransform);
			}
		}

		if (RelicComp && AbilityInputTag == DuckTags::Ability_Primary)
		{
			RelicComp->NotifyPrimaryAttackFired(StartLoc, AimDir, false, DamagePerShot * SafeProjectileCount, nullptr);
			RelicComp->SetSuppressNextAbilityUsedOrbital(true);
		}

		if (ADuckCharacterBase* Char = GetDuckCharacter())
		{
			Char->MulticastPlayAnimAction(EDuckAnimAction::RangedShot, 0.22f, AbilityAccentColor);
			Char->MulticastMuzzleFlash(StartLoc, BaseRot, (bSlug || bCloakOrQueuedCrit) ? FLinearColor(0.24f, 0.96f, 1.0f, 1.f) : AbilityAccentColor, 0.56f);
			if (PlayerChar)
			{
				PlayerChar->ClientPunchCamera(-AimDir, bSlug ? 16.f : 9.5f, 0.12f, bSlug ? -2.6f : -1.6f);
			}
		}

		BroadcastAbilityUsedEvent();
	}

	if (ADuckCharacterBase* Char = GetDuckCharacter())
	{
		Char->PlayAttackPulseWithSound(AbilityAccentColor, TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast"), 0.64f, 0.05f);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 1 (Strider -> RICOCHET) SECONDARY: RICOCHET GLAIVE
// ============================================================
UGA_DuckChronoRail::UGA_DuckChronoRail()
{
	AbilityDisplayName = FText::FromString(TEXT("Ricochet Glaive"));
	AbilityHudLabel = FText::FromString(TEXT("Glaive"));
	AbilityDescription = FText::FromString(TEXT("Throw a spinning neon-cyan chakram for {Damage} AP that ricochets up to {Bounces} times within 11.5 m, gaining +{Ramp} compounding damage per bounce."));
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

void UGA_DuckChronoRail::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Bounces"), GlaiveBounces);
	Args.Add(TEXT("Ramp"), FText::AsPercent(GlaiveBounceRamp));
}

TArray<FDuckDamagePart> UGA_DuckChronoRail::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("First foe"), .Scales = {AttackPowerScale}, .SplitVolley = 1},
		{.Label = TEXT("Last bounce"), .Scales = {AttackPowerScale * FMath::Pow(1.f + GlaiveBounceRamp, static_cast<float>(GlaiveBounces))}}};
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
		const bool bForceCrit = PlayerChar && (PlayerChar->IsStealthCloaked() || PlayerChar->ConsumeGuaranteedNextCrit());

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
			Glaive->RemainingBounces = GlaiveBounces;
			Glaive->BounceRange = Reach(GlaiveBounceRange);
			Glaive->BounceDamageRamp = GlaiveBounceRamp;
			Glaive->HomingTurnRate = HomingStrength;
			Glaive->bGuaranteedCrit = bForceCrit;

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
	AbilityDescription = FText::FromString(TEXT("Punch for 110%, 120%, then 195% AP. Gain {Barrier} barrier per hit. The second punch reels in smaller foes for a launching uppercut."));
	ProcCoefficient = 1.f;
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.36f;
	bScaleCooldownWithAttackSpeed = true;
	AbilityAccentColor = FLinearColor(1.0f, 0.56f, 0.14f, 1.f);
}

void UGA_DuckMeleeCombo::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(BaseAttackScale));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(ScrapBarrierPerHit));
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
		Char->LaunchCharacter(SafeDir * (bFinisher ? 560.f : 290.f), false, false);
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
					ASC->ApplyDamageToTarget(Target, 0.f, Scale, DuckTags::Damage_Physical, ProcCoefficient, Char, nullptr);
					if (RelicComp) RelicComp->NotifyMeleeHit(Target, Scale, ProcCoefficient);

					// Signature Mechanic (Scrap Barrier): +12 Barrier per enemy hit!
					ASC->GrantTemporaryShield(ScrapBarrierPerHit);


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
	AbilityDescription = FText::FromString(TEXT("Blazing armored jet-charge plowing through foes for {Damage} AP Lightning ({Empowered} AP within 1.5s of Tether Hook!), stunning for 1.0s. Uses Dash charges."));
	ProcCoefficient = 1.f;
	DashSpeed = 3050.f;
	DashDuration = 0.24f;
	InvulnDuration = 0.42f;
	AbilityAccentColor = FLinearColor(1.0f, 0.62f, 0.14f, 1.f);
}

void UGA_DuckOverdrivePilebunker::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(BaseDamageScale));
	Args.Add(TEXT("Empowered"), FText::AsPercent(GrappleEmpoweredScale));
}

TArray<FDuckDamagePart> UGA_DuckOverdrivePilebunker::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Ram"), .Scales = {BaseDamageScale}}, {.Label = TEXT("Ram after Tether Hook"), .Scales = {GrappleEmpoweredScale}}};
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
	Char->BeginPhaseDash(DashDir, DashSpeed, DashDuration);

	if (Char->HasAuthority())
	{
		CleanupPilebunkerTimer();
		Char->ConsumeDashCharge();

		bActiveEmpowered = Char->HasRecentGrappleMomentum(1.5f);
		ActiveDamageScale = bActiveEmpowered ? GrappleEmpoweredScale : BaseDamageScale;
		PilebunkerHitActors.Reset();
		PilebunkerPrevLoc = Char->GetActorLocation();
		PilebunkerDir = DashDir;
		PilebunkerElapsed = 0.f;

		const FLinearColor ChargeCol = bActiveEmpowered
			? FLinearColor(0.22f, 0.94f, 1.0f, 1.f)
			: AbilityAccentColor;

		Char->MulticastPlayAnimAction(EDuckAnimAction::DashRoll, DashDuration + 0.08f, ChargeCol);
		Char->MulticastSpawnNiagara(Char->GetActorLocation(), DashDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), bActiveEmpowered ? 1.55f : 1.25f);
		Char->MulticastSpawnColoredNiagara(Char->GetActorLocation(), DashDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst")), bActiveEmpowered ? 1.4f : 1.0f, ChargeCol);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc")), Char->GetActorLocation(), 0.90f, bActiveEmpowered ? 1.18f : 0.95f);
		Char->ClientPunchCamera(DashDir, bActiveEmpowered ? 22.f : 14.f, 0.18f, bActiveEmpowered ? 9.0f : 5.5f);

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
	const FLinearColor ArcCol = bActiveEmpowered
		? FLinearColor(0.24f, 0.95f, 1.0f, 1.f)
		: FLinearColor(1.0f, 0.72f, 0.18f, 1.f);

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
		ASC->ApplyDamageToTarget(Target, 0.f, ActiveDamageScale, DuckTags::Damage_Lightning, ProcCoefficient, Char, nullptr);

		const FVector ImpactLoc = Target->GetActorLocation() + FVector(0.f, 0.f, 45.f);
		Char->MulticastSpawnColoredNiagara(ImpactLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst")), bActiveEmpowered ? 1.45f : 1.10f, ArcCol);
		Char->MulticastSpawnLightningArc(CurLoc + FVector(0.f, 0.f, 40.f), ImpactLoc, ArcCol, bActiveEmpowered ? 18.f : 13.f, 0.28f);
		if (bActiveEmpowered)
		{
			Char->MulticastSpawnVfx(ImpactLoc, ArcCol, 28.f, 280.f, 0.34f, EDuckVfxShape::ShockwaveRing);
		}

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
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam")), CurLoc, 0.90f, bActiveEmpowered ? 1.15f : 1.0f);
		if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
		{
			Juice->TriggerAsymmetricHitstop(bActiveEmpowered, true);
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
// HERO 1 (RICOCHET) SHIFT: SMOKEBOMB VANISH
// ============================================================
UGA_DuckSmokebombVanish::UGA_DuckSmokebombVanish()
{
	AbilityDisplayName = FText::FromString(TEXT("Smokebomb Vanish"));
	AbilityHudLabel = FText::FromString(TEXT("Smoke"));
	AbilityDescription = FText::FromString(TEXT("Detonate a 4.8 m Flash-Smoke Bomb ({Damage} AP + 1.2s stun), vault cleanly, and enter {Cloak}s Shadow-Cloak (+45% Move Speed & guaranteed crit on next attack). Uses Dash charges."));
	ProcCoefficient = 0.f;
	DashSpeed = 2350.f;
	DashDuration = 0.16f;
	InvulnDuration = 0.40f;
	AbilityAccentColor = FLinearColor(0.24f, 0.92f, 1.0f, 1.f);
}

void UGA_DuckSmokebombVanish::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(SmokeDamageScale));
	Args.Add(TEXT("Cloak"), FMath::RoundToInt(CloakDuration));
}

TArray<FDuckDamagePart> UGA_DuckSmokebombVanish::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Blast"), .Scales = {SmokeDamageScale}}};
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

	const FVector TakeoffLoc = Char->GetActorLocation();
	const FVector DashDir = ResolveDashDirection(Char, Char->GetActorForwardVector());
	Char->BeginPhaseDash(DashDir, DashSpeed, DashDuration);

	if (Char->HasAuthority() && Char->GetWorld())
	{
		Char->ConsumeDashCharge();
		Char->ActivateStealthCloak(CloakDuration * UDuckRelicComponent::GetDurationScale(Char));
		Char->MulticastPlayAnimAction(EDuckAnimAction::DashRoll, DashDuration + 0.08f, AbilityAccentColor);
		Char->MulticastSpawnVfx(TakeoffLoc, FLinearColor(0.32f, 0.88f, 1.0f, 1.f), 32.f, Reach(SmokeRadius), 0.44f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnColoredNiagara(TakeoffLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), 1.25f, FLinearColor(0.30f, 0.86f, 1.0f, 1.f));
		Char->MulticastSpawnNiagara(TakeoffLoc, DashDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.35f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_MoonBlast.SFX_MoonBlast")), TakeoffLoc, 0.85f, 1.18f);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, DashDuration, 1.0f);

			// Flash-Smoke detonation at takeoff: 85% AP + 1.2s stun on non-boss foes
			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(Char);
			if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, TakeoffLoc, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Reach(SmokeRadius)), QParams))
			{
				TSet<AActor*> HitSet;
				for (const FOverlapResult& Res : Overlaps)
				{
					AActor* Target = Res.GetActor();
					if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;
					HitSet.Add(Target);
					ASC->ApplyDamageToTarget(Target, 0.f, SmokeDamageScale, DuckTags::Damage_Arcane, ProcCoefficient, Char, nullptr);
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
	AbilityDescription = FText::FromString(TEXT("Detonate a 4.4 m solar thruster blast beneath you ({Damage} AP Fire + knockback), rocketing skyward with 0.45s invulnerability and 2.2s low-gravity hover. Uses Dash charges."));
	ProcCoefficient = 0.f;
	DashSpeed = 950.f;
	DashDuration = 0.25f;
	InvulnDuration = 0.45f;
	AbilityAccentColor = FLinearColor(1.0f, 0.58f, 0.16f, 1.f);
}

void UGA_DuckIonAscent::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(BlastDamageScale));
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

	const FVector TakeoffLoc = Char->GetActorLocation();
	const FVector MoveDir = ResolveDashDirection(Char, Char->GetActorForwardVector());
	Char->LastDashDirection = MoveDir;

	// Rocket Solaris skyward with low-gravity hover so she rains spells from above
	Char->LaunchCharacter(MoveDir * ForwardVelocity + FVector(0.f, 0.f, UpwardVelocity), true, true);
	Char->ActivateLowGravityHover(HoverDuration * UDuckRelicComponent::GetDurationScale(Char));
	if (Char->IsLocallyControlled())
	{
		Char->PunchCamera(FVector::UpVector, 14.f, 0.16f, 6.0f);
	}

	if (Char->HasAuthority() && Char->GetWorld())
	{
		Char->ConsumeDashCharge();
		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.42f, AbilityAccentColor);
		Char->MulticastSpawnVfx(TakeoffLoc, AbilityAccentColor, 34.f, Reach(BlastRadius), 0.44f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnColoredNiagara(TakeoffLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst")), 1.30f, AbilityAccentColor);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst")), TakeoffLoc, 0.92f, 1.06f);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
			ASC->ApplyTimedTagEffect(DuckTags::State_Dashing, 0.30f, 1.0f);

			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams QParams;
			QParams.AddIgnoredActor(Char);
			if (Char->GetWorld()->OverlapMultiByChannel(Overlaps, TakeoffLoc, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(Reach(BlastRadius)), QParams))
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
							const FVector Push = (Target->GetActorLocation() - TakeoffLoc).GetSafeNormal2D();
							Enemy->LaunchCharacter((Push.IsNearlyZero() ? MoveDir : Push) * 780.f + FVector(0.f, 0.f, 280.f), false, false);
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
	AbilityDisplayName = FText::FromString(TEXT("Phantom Chain-Dash"));
	AbilityHudLabel = FText::FromString(TEXT("Phantom"));
	AbilityDescription = FText::FromString(TEXT("Warp 10.5 m through shadow with 0.42s invulnerability, slicing every foe along the path for {Damage} AP. Hitting any foe restores 1 Dash charge (up to 2 resets per 4s)."));
	ProcCoefficient = 0.5f;
	DashSpeed = 3200.f;
	DashDuration = 0.14f;
	InvulnDuration = 0.42f;
	AbilityAccentColor = FLinearColor(0.76f, 0.28f, 1.0f, 1.f);
}

void UGA_DuckPhantomChainDash::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(SliceDamageScale));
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

	FVector DummyStart;
	const FVector AimDir = GetAimDirection(DummyStart);
	const FVector WarpDir = ResolveDashDirection(Char, AimDir);
	Char->LastDashDirection = WarpDir;

	if (Char->IsLocallyControlled())
	{
		Char->PunchCamera(WarpDir, 14.f, 0.15f, 7.5f);
	}

	if (Char->HasAuthority() && Char->GetWorld())
	{
		Char->ConsumeDashCharge();

		const FVector Origin = Char->GetActorLocation();
		const float CapR = Char->GetCapsuleComponent() ? Char->GetCapsuleComponent()->GetScaledCapsuleRadius() : 42.f;
		const float CapHH = Char->GetCapsuleComponent() ? Char->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 88.f;
		FVector DestLoc = Origin + WarpDir * WarpDistance;

		FCollisionQueryParams SweepParams;
		SweepParams.AddIgnoredActor(Char);
		FHitResult WallHit;
		if (Char->GetWorld()->SweepSingleByObjectType(
			WallHit,
			Origin + FVector(0.f, 0.f, 36.f),
			DestLoc + FVector(0.f, 0.f, 36.f),
			FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic),
			FCollisionShape::MakeCapsule(CapR, CapHH * 0.85f),
			SweepParams))
		{
			DestLoc = WallHit.Location - WarpDir * 35.f;
		}
		DestLoc = FindTerrainSafePoint(Char->GetWorld(), Char, DestLoc, Origin);

		Char->SetActorLocation(DestLoc, false, nullptr, ETeleportType::TeleportPhysics);
		if (UCharacterMovementComponent* MoveComp = Char->GetCharacterMovement())
		{
			MoveComp->Velocity.Z = FMath::Max(MoveComp->Velocity.Z, 0.0);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::MeleeSwing2, 0.28f, AbilityAccentColor);
		Char->MulticastSpawnNiagara(Origin, WarpDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.25f);
		Char->MulticastSpawnBeam(Origin + FVector(0.f, 0.f, 24.f), DestLoc + FVector(0.f, 0.f, 24.f), AbilityAccentColor, 22.f, 0.34f);
		Char->MulticastSpawnBeam(Origin + FVector(0.f, 0.f, 24.f), DestLoc + FVector(0.f, 0.f, 24.f), FLinearColor(0.95f, 0.88f, 1.0f, 1.f), 8.f, 0.22f);
		Char->MulticastSpawnSlashArc(DestLoc + FVector(0.f, 0.f, 20.f), FRotator(0.f, WarpDir.Rotation().Yaw, -14.f), AbilityAccentColor, Reach(240.f), 0.22f, false);
		Char->MulticastSpawnNiagara(DestLoc, WarpDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.15f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast")), DestLoc, 0.86f, 1.16f);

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
	AbilityDescription = FText::FromString(TEXT("Bound forward in a predatory parabolic leap with 0.50s invulnerability, slamming down for {Damage} AP Acid (4.6 m), 0.9s stun, and a 3.5s corrosive pool. Uses Dash charges."));
	ProcCoefficient = 0.f;
	DashSpeed = 1250.f;
	DashDuration = 0.45f;
	InvulnDuration = 0.50f;
	AbilityAccentColor = FLinearColor(0.42f, 0.98f, 0.30f, 1.f);
}

void UGA_DuckFeralSporeLeap::AddDescriptionArguments(FFormatNamedArguments& Args) const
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
	Char->LaunchCharacter(LeapDir * LeapForwardSpeed + FVector(0.f, 0.f, LeapUpSpeed), true, true);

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
	AbilityHudLabel = FText::FromString(TEXT("Grapple"));
	AbilityDescription = FText::FromString(TEXT("Fire a 24 m Plasma Tether Hook at Thunder Pylons, foes, or terrain to slingshot through the air with +{Barrier} Barrier, 0.45s invulnerability, and 1.5s Grapple Momentum (empowers Pilebunker to 400% AP)."));
	ProcCoefficient = 1.f;
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 4.2f;
	ShieldAmount = 25.f;
	AbilityAccentColor = FLinearColor(0.22f, 0.92f, 1.0f, 1.f);
}

void UGA_DuckAoEBlast::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(ShieldAmount));
}

TArray<FDuckDamagePart> UGA_DuckAoEBlast::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Hook"), .Scales = {AttackPowerScale}}};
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

	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetDuckCharacter());
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (Char && Char->HasAuthority() && ASC && Char->GetWorld())
	{
		FVector StartLoc;
		const float HookRange = Reach(GrappleRange);
		const FVector AimDir = GetAimDirection(StartLoc, HookRange);
		const FVector TraceEnd = StartLoc + AimDir * HookRange;
		const FVector CharLoc = Char->GetActorLocation();

		bool bFoundAnchor = false;
		bool bSmallGroundedEnemy = false;
		FVector AnchorPoint = StartLoc + AimDir * 1400.f;
		AActor* HookedCombatActor = nullptr;

		// 1. Highest priority: Ironbeak's active hovering Thunder Pylons near the crosshair!
		float BestPylonScore = FLT_MAX;
		for (TActorIterator<ADuckTurretActor> It(Char->GetWorld()); It; ++It)
		{
			ADuckTurretActor* Pylon = *It;
			if (!Pylon || !Pylon->IsThunderPylon()) continue;
			const FVector PylonAnchor = Pylon->GetActorLocation() + FVector(0.f, 0.f, 90.f);
			const FVector Delta = PylonAnchor - StartLoc;
			const float Dist = Delta.Size();
			if (Dist < 120.f || Dist > HookRange) continue;
			const float Dot = FVector::DotProduct(Delta / Dist, AimDir);
			const float PerpDist = FVector::CrossProduct(Delta, AimDir).Size();
			if (Dot > 0.72f && PerpDist <= 280.f)
			{
				const float Score = PerpDist + Dist * 0.15f;
				if (Score < BestPylonScore)
				{
					BestPylonScore = Score;
					AnchorPoint = PylonAnchor;
					bFoundAnchor = true;
				}
			}
		}

		// 2. Next priority: Enemies, Bosses, or Boss Pylons along the crosshair sweep
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Char);
		if (!bFoundAnchor)
		{
			TArray<FHitResult> PawnHits;
			if (Char->GetWorld()->SweepMultiByObjectType(
				PawnHits,
				StartLoc,
				TraceEnd,
				FQuat::Identity,
				FCollisionObjectQueryParams(ECC_Pawn),
				FCollisionShape::MakeSphere(95.f),
				Params))
			{
				for (const FHitResult& PH : PawnHits)
				{
					AActor* Target = PH.GetActor();
					if (!IsValidCombatTarget(Target)) continue;
					HookedCombatActor = Target;
					AnchorPoint = Target->GetActorLocation() + FVector(0.f, 0.f, 55.f);
					bFoundAnchor = true;

					const ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target);
					const bool bGrounded = Char->GetCharacterMovement() && !Char->GetCharacterMovement()->IsFalling();
					const float DistToTarget = FVector::Dist(CharLoc, AnchorPoint);
					bSmallGroundedEnemy = (Enemy && !Enemy->IsBoss() && bGrounded && DistToTarget <= Reach(EnemyCloseRange));
					break;
				}
			}
		}

		// 3. Solid terrain, walls, or pillars
		if (!bFoundAnchor)
		{
			FHitResult WorldHit;
			if (Char->GetWorld()->LineTraceSingleByObjectType(WorldHit, StartLoc, TraceEnd, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
			{
				AnchorPoint = WorldHit.ImpactPoint;
				bFoundAnchor = true;
			}
		}

		// Spawn visible glowing Plasma Grapple Line + anchor burst
		const FLinearColor PlasmaCyan(0.20f, 0.94f, 1.0f, 1.f);
		Char->MulticastSpawnBeam(StartLoc, AnchorPoint, PlasmaCyan, 16.f, 0.40f);
		Char->MulticastSpawnLightningArc(StartLoc, AnchorPoint, FLinearColor(1.0f, 0.72f, 0.22f, 1.f), 11.f, 0.30f);
		Char->MulticastSpawnVfx(AnchorPoint, PlasmaCyan, 22.f, 155.f, 0.32f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.32f, PlasmaCyan);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc")), StartLoc, 0.88f, 1.15f);

		if (HookedCombatActor)
		{
			ASC->ApplyDamageToTarget(HookedCombatActor, 0.f, AttackPowerScale, DuckTags::Damage_Lightning, ProcCoefficient, Char, nullptr);
		}

		const FVector ToAnchor = (AnchorPoint - CharLoc).GetSafeNormal();
		const FVector LaunchDir = ToAnchor.IsNearlyZero() ? AimDir : ToAnchor;

		if (bFoundAnchor)
		{
			if (bSmallGroundedEnemy)
			{
				// Close grounded non-boss enemy: crisp horizontal-arc grapple launch
				Char->LaunchCharacter(LaunchDir * 2100.f + FVector(0.f, 0.f, 340.f), true, true);
			}
			else
			{
				// Thunder Pylon, Boss, terrain/pillar, or airborne grapple: high-altitude slingshot!
				Char->LaunchCharacter(LaunchDir * 2300.f + FVector(0.f, 0.f, 420.f), true, true);
			}
			ASC->GrantTemporaryShield(ShieldAmount);
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 0.45f, 1.0f);
			Char->MarkGrappleSlingshot();
			Char->ClientPunchCamera(LaunchDir, 18.f, 0.20f, 6.5f);
		}
		else
		{
			// Open sky fallback tug so the press always feels responsive
			Char->LaunchCharacter(AimDir * 1350.f + FVector(0.f, 0.f, 280.f), true, true);
			ASC->GrantTemporaryShield(ShieldAmount * 0.6f);
			Char->ClientPunchCamera(AimDir, 10.f, 0.14f, 3.5f);
		}

		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 0 (Aegis -> IRONBEAK) SPECIAL: THUNDER PYLON
// ============================================================
UGA_DuckLeapSlam::UGA_DuckLeapSlam()
{
	AbilityDisplayName = FText::FromString(TEXT("Thunder Pylon"));
	AbilityHudLabel = FText::FromString(TEXT("Pylon"));
	AbilityDescription = FText::FromString(TEXT("Launch a hovering Magnetic Tesla Pylon 9.5 m ahead for 12s, zapping up to 5 foes within 15 m for {Damage} AP Lightning every 0.45s. Serves as a midair Tether Hook anchor."));
	ProcCoefficient = 0.2f;
	ProcDetail = FText::FromString(TEXT("{Proc} per zap"));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 12.0f;
	AbilityAccentColor = FLinearColor(0.18f, 0.90f, 1.0f, 1.f);
}

void UGA_DuckLeapSlam::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
}

TArray<FDuckDamagePart> UGA_DuckLeapSlam::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Zap"), .Scales = {AttackPowerScale}, .Suffix = TEXT(" every 0.45s, up to 5 foes")}};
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
	if (Char && Char->HasAuthority() && Char->GetWorld())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, Reach(DeployDistance) + 400.f);
		const FVector FlatDir = FVector(AimDir.X, AimDir.Y, 0.f).GetSafeNormal();
		const FVector Dir = FlatDir.IsNearlyZero() ? Char->GetActorForwardVector().GetSafeNormal2D() : FlatDir;

		FVector TargetXY = Char->GetActorLocation() + Dir * Reach(DeployDistance);
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Char);
		FHitResult WallHit;
		if (Char->GetWorld()->LineTraceSingleByObjectType(
			WallHit,
			Char->GetActorLocation() + FVector(0.f, 0.f, 60.f),
			TargetXY + FVector(0.f, 0.f, 60.f),
			FCollisionObjectQueryParams(ECC_WorldStatic),
			Params))
		{
			TargetXY = WallHit.ImpactPoint - Dir * 85.f;
		}

		// Sample terrain ground height and hover at +320 cm above ground
		float BaseZ = Char->GetActorLocation().Z - 85.f;
		ADuckWorldBuilder* WB = nullptr;
		if (TActorIterator<ADuckWorldBuilder> It(Char->GetWorld()); It)
		{
			WB = *It;
		}
		if (WB)
		{
			const float GroundZ = WB->SampleGroundZ(FVector2D(TargetXY.X, TargetXY.Y), BaseZ);
			if (GroundZ >= ADuckWorldBuilder::MinLandZ)
			{
				BaseZ = GroundZ;
			}
		}
		else
		{
			FHitResult GroundHit;
			if (Char->GetWorld()->LineTraceSingleByObjectType(
				GroundHit,
				TargetXY + FVector(0.f, 0.f, 700.f),
				TargetXY - FVector(0.f, 0.f, 900.f),
				FCollisionObjectQueryParams(ECC_WorldStatic),
				Params))
			{
				BaseZ = GroundHit.ImpactPoint.Z;
			}
		}

		const FVector PylonLoc(TargetXY.X, TargetXY.Y, BaseZ + HoverHeight);
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnParams.Instigator = Char;
		SpawnParams.Owner = Char;
		if (ADuckTurretActor* Pylon = Char->GetWorld()->SpawnActor<ADuckTurretActor>(PylonLoc, FRotator::ZeroRotator, SpawnParams))
		{
			Pylon->ProcCoefficient = ProcCoefficient;
			Pylon->ConfigureAsThunderPylon(UDuckRelicComponent::GetDurationScale(Char), Reach(1.f));
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.36f, AbilityAccentColor);
		Char->MulticastSpawnBeam(StartLoc, PylonLoc, AbilityAccentColor, 18.f, 0.38f);
		Char->MulticastSpawnLightningArc(StartLoc, PylonLoc, FLinearColor(0.65f, 0.96f, 1.0f, 1.f), 14.f, 0.30f);
		Char->MulticastSpawnColoredNiagara(PylonLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst")), 1.40f, AbilityAccentColor);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_PylonShatter.SFX_PylonShatter")), PylonLoc, 0.85f, 1.24f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-Dir, 12.f, 0.16f, -1.8f);
		}
		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

void UGA_DuckLeapSlam::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

// ============================================================
// HERO 1 (Strider -> RICOCHET) SPECIAL: DEADEYE MARK
// ============================================================
UGA_DuckDeployTurret::UGA_DuckDeployTurret()
{
	AbilityDisplayName = FText::FromString(TEXT("Deadeye Mark"));
	AbilityHudLabel = FText::FromString(TEXT("Deadeye"));
	AbilityDescription = FText::FromString(TEXT("Fire an instant 55 m penetrating golden rail-beam for {Damage} AP guaranteed-crit Lightning (+up to {Exec} AP by missing HP). Killing ANY foe resets all cooldowns and Dash charges."));
	ProcCoefficient = 1.f;
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 9.0f;
	AbilityAccentColor = FLinearColor(1.0f, 0.78f, 0.16f, 1.f);
}

void UGA_DuckDeployTurret::AddDescriptionArguments(FFormatNamedArguments& Args) const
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

		// Consume queued stealth crit if present; Deadeye itself always crits
		Char->ConsumeGuaranteedNextCrit();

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
			TSet<AActor*> HitSet;
			for (const FHitResult& Hit : PiercedHits)
			{
				AActor* Target = Hit.GetActor();
				if (!Target || HitSet.Contains(Target) || !IsValidCombatTarget(Target)) continue;
				HitSet.Add(Target);
				bHitAny = true;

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
			}
		}

		if (CritHandle.IsValid())
		{
			ASC->RemoveActiveGameplayEffect(CritHandle);
		}

		// Thick penetrating golden-amber Rail-Beam + white incandescent core
		Char->MulticastPlayAnimAction(EDuckAnimAction::RangedShot, 0.36f, AbilityAccentColor);
		Char->MulticastSpawnBeam(StartLoc, BeamEnd, FLinearColor(1.0f, 0.78f, 0.16f, 1.f), 26.f, 0.38f);
		Char->MulticastSpawnBeam(StartLoc, BeamEnd, FLinearColor(1.0f, 0.98f, 0.88f, 1.f), 10.f, 0.24f);
		Char->MulticastSpawnNiagara(BeamEnd, AimDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.25f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact")), StartLoc, 1.0f, 1.14f);
		Char->ClientPunchCamera(-AimDir, 24.f, 0.22f, -4.5f);
		if (bHitAny)
		{
			if (UDuckCombatJuiceComponent* Juice = Char->GetCombatJuice())
			{
				Juice->TriggerAsymmetricHitstop(true, true);
			}
		}

		// Signature Mechanic (Lights Out Kill Reset): clear ALL ability cooldown tags + refill ALL dash charges!
		if (bGotKill)
		{
			FGameplayTagContainer CooldownsToClear;
			CooldownsToClear.AddTag(DuckTags::Cooldown_Primary);
			CooldownsToClear.AddTag(DuckTags::Cooldown_Secondary);
			CooldownsToClear.AddTag(DuckTags::Cooldown_Utility);
			CooldownsToClear.AddTag(DuckTags::Cooldown_Special);
			ASC->RemoveActiveEffectsWithGrantedTags(CooldownsToClear);
			Char->RefillDashCharges();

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
	AbilityDescription = FText::FromString(TEXT("Alternate fire and frost volleys for {TotalDamage} AP. Frost slows foes. Every fourth cast condenses into a piercing frost comet with a 3 m blast."));
	ProcCoefficient = 0.3f;
	SecondaryProcCoefficient = 1.f;
	ProcDetail = FText::FromString(TEXT("{Proc} per star, {Proc2} for the comet"));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.38f;
	bScaleCooldownWithAttackSpeed = true;
	AttackPowerScale = 0.35f;
	ProjectileSpeed = 2350.f;
	ProjectileCount = 3;
	SpreadDegrees = 28.f;
	ExplosionRadius = 160.f;
	ElementTag = DuckTags::Damage_Fire;
	AbilityAccentColor = FLinearColor(1.0f, 0.50f, 0.14f, 1.f);
}

void UGA_DuckFirebolt::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("TotalDamage"), FText::AsPercent(AttackPowerScale * FMath::Max(1, ProjectileCount)));
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
}

TArray<FDuckDamagePart> UGA_DuckFirebolt::GetDamageParts(float DurationScale) const
{
	const int32 Count = FMath::Max(1, ProjectileCount);
	return {
		{.Label = TEXT("Stars"), .Scales = {AttackPowerScale * Count / 3.f}, .Count = 3, .SplitVolley = 3},
		{.Label = TEXT("Comet"), .Scales = {AttackPowerScale * Count}, .SplitVolley = 1}};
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

	const bool bFrostSalvo = SalvoStep % 2 == 1;
	const bool bComet = SalvoStep == 3;
	SalvoStep = (SalvoStep + 1) % 4;

	const FLinearColor SalvoCol = bFrostSalvo
		? FLinearColor(0.24f, 0.88f, 1.0f, 1.f)
		: FLinearColor(1.0f, 0.48f, 0.12f, 1.f);
	const FGameplayTag SalvoElem = bFrostSalvo ? DuckTags::Damage_Frost : DuckTags::Damage_Fire;

	ADuckCharacterBase* Char = GetDuckCharacter();
	if (Char && Char->HasAuthority() && Char->GetWorld())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, 3200.f);
		const FRotator BaseRot = AimDir.Rotation();
		UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char);

		// 3 curving astral orbs: left pincer, straight center, right pincer converging onto the crosshair!
		static constexpr float YawOffsets[3] = {-14.f, 0.f, 14.f};
		static constexpr float CurveRates[3] = {28.f, 0.f, -28.f};

		const int32 Stars = bComet ? 1 : 3;
		const float SalvoDamage = AttackPowerScale * FMath::Max(1, ProjectileCount);
		for (int32 i = 0; i < Stars; ++i)
		{
			const FRotator ShotRot = BaseRot + FRotator(0.f, bComet ? 0.f : YawOffsets[i], 0.f);
			const FTransform SpawnTransform(ShotRot, StartLoc);

			if (ADuckProjectile* Orb = Char->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
				ADuckProjectile::StaticClass(), SpawnTransform, Char, Char,
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Orb->ConfigureProjectile(
					Char,
					0.f,
					SalvoDamage / Stars,
					bComet ? 3600.f : ProjectileSpeed,
					SalvoCol,
					true,
					SalvoElem,
					bComet ? SecondaryProcCoefficient : ProcCoefficient,
					bComet ? 2 : 0,
					bComet ? 300.f : ExplosionRadius,
					nullptr);

				Orb->VisualStyle = bComet ? EDuckProjectileStyle::CrystalShard : EDuckProjectileStyle::PrismOrb;
				Orb->VisualScale = bComet ? 2.1f : 0.96f;
				Orb->LateralCurveRate = bComet ? 0.f : CurveRates[i];
				Orb->CurveFadeDuration = 0.55f;
				if (bFrostSalvo)
				{
					Orb->ChillDuration = FMath::Max(Orb->ChillDuration, 2.2f * UDuckRelicComponent::GetDurationScale(Char));
				}

				if (RelicComp)
				{
					RelicComp->StampRangedProjectile(Orb, Stars);
				}
				Orb->FinishSpawning(SpawnTransform);
			}
		}

		if (RelicComp)
		{
			RelicComp->NotifyPrimaryAttackFired(StartLoc, AimDir, false, SalvoDamage, nullptr);
			RelicComp->SetSuppressNextAbilityUsedOrbital(true);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::RangedShot, 0.22f, SalvoCol);
		Char->MulticastMuzzleFlash(StartLoc, BaseRot, SalvoCol, bComet ? .94f : .52f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-AimDir, 6.5f, 0.10f, -0.9f);
		}
		BroadcastAbilityUsedEvent();
	}

	if (Char)
	{
		const TCHAR* SoundPath = bFrostSalvo
			? TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast")
			: TEXT("/Game/Duck/Audio/SFX_EmberCast.SFX_EmberCast");
		Char->PlayAttackPulseWithSound(SalvoCol, SoundPath, 0.58f, 0.05f);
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

void UGA_DuckSolarEruption::AddDescriptionArguments(FFormatNamedArguments& Args) const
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
	AbilityDescription = FText::FromString(TEXT("Gain +{Barrier} Barrier, fire a piercing {Beam} AP Solar Star-Beam, and call down 8 staggered Sky-Strike Star-Meteors ({Damage} AP Fire each) around your target point."));
	ProcCoefficient = 1.f;
	SecondaryProcCoefficient = 0.f;
	ProcDetail = FText::FromString(TEXT("{Proc} for the beam, {Proc2} for the meteors"));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 13.5f;
	NovaRadius = 580.f;
	AttackPowerScale = 1.75f;
	ShieldGrant = 40.f;
	BuffDuration = 1.8f;
	AbilityAccentColor = FLinearColor(1.0f, 0.74f, 0.18f, 1.f);
}

void UGA_DuckSupernovaRing::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Beam"), FText::AsPercent(StarBeamScale));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(ShieldGrant));
}

TArray<FDuckDamagePart> UGA_DuckSupernovaRing::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Beam"), .Scales = {StarBeamScale}},
		{.Label = TEXT("Meteors"), .Scales = {AttackPowerScale}, .Count = FMath::Max(1, FMath::RoundToInt(MeteorCount * DurationScale))}};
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

		// 3. Call down 8 staggered Sky-Strike Star-Meteors over 1.8s
		// A longer starfall keeps its pace and drops more meteors.
		MeteorsSpawned = 0;
		StarfallMeteors = FMath::Max(1, FMath::RoundToInt(MeteorCount * UDuckRelicComponent::GetDurationScale(Char)));
		SpawnNextStarMeteor();
		if (MeteorsSpawned < StarfallMeteors)
		{
			const float Interval = BuffDuration / FMath::Max(1, MeteorCount);
			Char->GetWorldTimerManager().SetTimer(StarfallTimerHandle, this, &UGA_DuckSupernovaRing::SpawnNextStarMeteor, Interval, true);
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
	ProcCoefficient = 0.8f;
	SecondaryProcCoefficient = 0.3f;
	ProcDetail = FText::FromString(TEXT("{Proc} per swing, {Proc2} for the wave"));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.28f;
	bScaleCooldownWithAttackSpeed = true;
	StrikeRadius = 295.f;
	ForwardOffset = 155.f;
	BonusCritChance = 0.15f;
	AbilityAccentColor = FLinearColor(0.68f, 0.22f, 1.0f, 1.f);
}

void UGA_DuckShadowFlurry::AddDescriptionArguments(FFormatNamedArguments& Args) const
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
			Char->LaunchCharacter(SafeDir * (bFinisher ? 490.f : 310.f), false, false);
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
					ASC->ApplyDamageToTarget(Target, 0.f, Scale, DuckTags::Damage_Physical, ProcCoefficient, Char, nullptr);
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
	AbilityDescription = FText::FromString(TEXT("Hurl a giant Boomerang Void-Scythe 12.5 m forward ({Damage} AP) that hovers shredding foes ({Saw} AP every 0.22s for 1.15s), then flies back slicing everything in its path."));
	ProcCoefficient = 0.5f;
	SecondaryProcCoefficient = 0.f;
	ProcDetail = FText::FromString(TEXT("{Proc} for the throw, {Proc2} while it hovers"));
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 5.0f;
	bScaleCooldownWithAttackSpeed = false;
	AttackPowerScale = 1.15f;
	ProjectileSpeed = 2250.f;
	ProjectileCount = 1;
	SpreadDegrees = 0.f;
	PierceCount = 0;
	ExplosionRadius = 0.f;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(0.74f, 0.26f, 1.0f, 1.f);
}

void UGA_DuckShadowFan::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Saw"), FText::AsPercent(SawDamageScale));
}

TArray<FDuckDamagePart> UGA_DuckShadowFan::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Throw"), .Scales = {AttackPowerScale}, .SplitVolley = 1},
		{.Label = TEXT("Hovering"), .Scales = {SawDamageScale}, .Suffix = FString::Printf(TEXT(" every %ss"), *FString::SanitizeFloat(SawTickInterval, 0))}};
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
		const FRotator ThrowRot = AimDir.Rotation();
		const FTransform SpawnTransform(ThrowRot, StartLoc);

		if (ADuckProjectile* Scythe = Char->GetWorld()->SpawnActorDeferred<ADuckProjectile>(
			ADuckProjectile::StaticClass(), SpawnTransform, Char, Char,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			Scythe->ConfigureProjectile(
				Char,
				0.f,
				AttackPowerScale,
				ProjectileSpeed,
				AbilityAccentColor,
				true,
				DuckTags::Damage_Arcane,
				ProcCoefficient,
				0,
				0.f,
				nullptr);

			Scythe->VisualStyle = EDuckProjectileStyle::CrescentWave;
			Scythe->VisualScale = 1.65f;
			Scythe->SawProcCoefficient = SecondaryProcCoefficient;
			// Flying longer before it hovers is what sends the scythe further.
			Scythe->ConfigureBoomerang(Reach(ReturnDelay), HoverDuration * UDuckRelicComponent::GetDurationScale(Char), SawTickInterval, SawDamageScale, Reach(SawRadius), 2400.f);

			if (UDuckRelicComponent* RelicComp = FindPlayerRelicComponent(Char))
			{
				RelicComp->StampRangedProjectile(Scythe, 1);
			}
			Scythe->FinishSpawning(SpawnTransform);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::MeleeSwing1, 0.34f, AbilityAccentColor);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast")), StartLoc, 0.88f, 1.04f);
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
	AbilityDescription = FText::FromString(TEXT("Become invulnerable for 1.45s and chain 7 rapid teleporting shadow strikes ({PerStrike} AP guaranteed-crit each, {Total} AP total) darting across foes within 15 m."));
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
	InvulnDuration = 1.45f;
	AbilityAccentColor = FLinearColor(0.82f, 0.30f, 1.0f, 1.f);
}

void UGA_DuckEclipseBlink::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("PerStrike"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Total"), FText::AsPercent(AttackPowerScale * StrikeCount));
}

TArray<FDuckDamagePart> UGA_DuckEclipseBlink::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Strikes"), .Scales = {AttackPowerScale}, .Count = FMath::Max(1, StrikeCount), .BonusCrit = 1.f},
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

		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, InvulnDuration, 1.0f);
		StrikesRemaining = FMath::Max(1, StrikeCount);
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
	AbilityDescription = FText::FromString(TEXT("Spit {Count} homing spores ({Damage} AP each). They spread across foes or swarm a lone target. Hits slow and heal {Heal} HP, or {BlightHeal} HP against slowed foes."));
	ProcCoefficient = 0.3f;
	ProcDetail = FText::FromString(TEXT("{Proc} per spore"));
	ShortKeyLabel = TEXT("LMB");
	AbilityInputTag = DuckTags::Ability_Primary;
	CooldownTag = DuckTags::Cooldown_Primary;
	BaseCooldown = 0.36f;
	bScaleCooldownWithAttackSpeed = true;
	AttackPowerScale = 0.48f;
	ProjectileSpeed = 2100.f;
	ProjectileCount = 3;
	SpreadDegrees = 12.f;
	ExplosionRadius = 120.f;
	bHoming = true;
	HomingStrength = 3.5f;
	ElementTag = DuckTags::Damage_Arcane;
	AbilityAccentColor = FLinearColor(0.32f, 0.96f, 0.36f, 1.f);
}

void UGA_DuckThornLance::AddDescriptionArguments(FFormatNamedArguments& Args) const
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
		Char->PlayAttackPulseWithSound(AbilityAccentColor, TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast"), 0.58f, 0.06f);
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 4 (VerdantWarden -> BRAMBLE) SECONDARY: CAUSTIC MORTAR
// ============================================================
UGA_DuckGaleCyclone::UGA_DuckGaleCyclone()
{
	AbilityDisplayName = FText::FromString(TEXT("Caustic Mortar"));
	AbilityHudLabel = FText::FromString(TEXT("Mortar"));
	AbilityDescription = FText::FromString(TEXT("Launch a Bio-Spore Mortar (19 m range) detonating into a 5.5s dual pool (4.4 m) that dissolves foes ({Damage} AP + Blight slow) while restoring +{Heal} HP and +{Barrier} Barrier to allies every 0.5s."));
	ProcCoefficient = 0.f;
	ShortKeyLabel = TEXT("RMB");
	AbilityInputTag = DuckTags::Ability_Secondary;
	CooldownTag = DuckTags::Cooldown_Secondary;
	BaseCooldown = 5.8f;
	CycloneRadius = 440.f;
	AttackPowerScale = 0.75f;
	HealAmount = 14.f;
	AbilityAccentColor = FLinearColor(0.30f, 0.98f, 0.40f, 1.f);
}

void UGA_DuckGaleCyclone::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(AttackPowerScale));
	Args.Add(TEXT("Heal"), FMath::RoundToInt(HealAmount));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(AllyShieldPerTick));
}

TArray<FDuckDamagePart> UGA_DuckGaleCyclone::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Pool"), .Scales = {AttackPowerScale}, .Suffix = TEXT(" every 0.5s")}};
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
	if (Char && Char->HasAuthority() && Char->GetWorld())
	{
		FVector StartLoc;
		const FVector AimDir = GetAimDirection(StartLoc, Reach(MaxCastRange));
		const FVector TargetLoc = ResolveAimedGroundPoint(Char->GetWorld(), Char, StartLoc, AimDir, Reach(MaxCastRange), 1300.f);
		const float AP = GetCharacterAttackPower(ASC, 25.f);

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* Pool = Char->GetWorld()->SpawnActor<ADuckHazardZone>(TargetLoc, FRotator::ZeroRotator, SpawnParams))
		{
			Pool->ConfigureHealingToxicPool(
				Char,
				Reach(CycloneRadius),
				TelegraphDelay,
				PoolDuration * UDuckRelicComponent::GetDurationScale(Char),
				AP * AttackPowerScale,
				HealAmount,
				AllyShieldPerTick,
				AbilityAccentColor);
		}

		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.36f, AbilityAccentColor);
		Char->MulticastSpawnBeam(StartLoc, TargetLoc + FVector(0.f, 0.f, 24.f), AbilityAccentColor, 14.f, 0.32f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast")), Char->GetActorLocation(), 0.85f, 0.88f);
		if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Char))
		{
			PlayerChar->ClientPunchCamera(-AimDir, 9.f, 0.14f, -1.2f);
		}
		BroadcastAbilityUsedEvent();
	}

	EndAbility(Handle, ActorInfo, ActivationInfo, true, false);
}

// ============================================================
// HERO 4 (VerdantWarden -> BRAMBLE) SPECIAL: EPIDEMIC BLOOM
// ============================================================
UGA_DuckSanctuaryTotem::UGA_DuckSanctuaryTotem()
{
	AbilityDisplayName = FText::FromString(TEXT("Epidemic Bloom"));
	AbilityHudLabel = FText::FromString(TEXT("Epidemic"));
	AbilityDescription = FText::FromString(TEXT("Burst-heal yourself and allies within 18 m (+{Heal} HP, +{Barrier} Barrier) while unleashing a Living Contagion chaining across up to 12 foes ({Damage} AP + Blight slow + corrosive spore pools)."));
	ProcCoefficient = 0.3f;
	SecondaryProcCoefficient = 0.f;
	ProcDetail = FText::FromString(TEXT("{Proc} per foe, {Proc2} for the pools"));
	ShortKeyLabel = TEXT("R");
	AbilityInputTag = DuckTags::Ability_Special;
	CooldownTag = DuckTags::Cooldown_Special;
	BaseCooldown = 14.0f;
	AbilityAccentColor = FLinearColor(0.22f, 0.98f, 0.48f, 1.f);
}

void UGA_DuckSanctuaryTotem::AddDescriptionArguments(FFormatNamedArguments& Args) const
{
	Args.Add(TEXT("Damage"), FText::AsPercent(ChainDamageScale));
	Args.Add(TEXT("Heal"), FMath::RoundToInt(AllyHealAmount));
	Args.Add(TEXT("Barrier"), FMath::RoundToInt(AllyBarrierAmount));
}

TArray<FDuckDamagePart> UGA_DuckSanctuaryTotem::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Each foe"), .Scales = {ChainDamageScale}}, {.Label = TEXT("Pools"), .Scales = {BloomPoolScale}, .Suffix = TEXT(" every 0.5s")}};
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
		CachedEpidemicAP = GetCharacterAttackPower(ASC, 25.f);

		Char->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.46f, AbilityAccentColor);
		Char->MulticastSpawnVfx(Origin, AbilityAccentColor, 34.f, 420.f, 0.48f, EDuckVfxShape::ShockwaveRing);
		Char->MulticastSpawnNiagara(Origin + FVector(0.f, 0.f, 36.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive")), 1.45f);
		Char->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime")), Origin, 0.95f, 1.02f);

		// 1. Burst-heal Bramble and all living teammates within 1800 cm (+45 HP, +35 Barrier)
		const float HealRangeSq = FMath::Square(Reach(AllyHealRange));
		for (TActorIterator<ADuckPlayerCharacter> It(Char->GetWorld()); It; ++It)
		{
			ADuckPlayerCharacter* Ally = *It;
			if (!Ally || Ally->IsDead()) continue;
			if (FVector::DistSquared(Origin, Ally->GetActorLocation()) <= HealRangeSq)
			{
				if (UDuckAbilitySystemComponent* AllyASC = Ally->GetDuckASC())
				{
					AllyASC->ApplyHealToSelf(AllyHealAmount);
					AllyASC->GrantTemporaryShield(AllyBarrierAmount);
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
			EpidemicJumpsRemaining = FMath::Max(1, MaxChainTargets);
			EpidemicPoolsSpawned = 0;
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
			FActorSpawnParameters PoolParams;
			PoolParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ADuckHazardZone* SporePool = Char->GetWorld()->SpawnActor<ADuckHazardZone>(PatientZero->GetActorLocation(), FRotator::ZeroRotator, PoolParams))
			{
				SporePool->VisualStyle = EDuckHazardVisualStyle::SporeCausticPool;
				SporePool->TickDamageRatio = 1.0f;
				SporePool->ConfigureHazard(Char, Reach(220.f), 0.05f, 2.5f, CachedEpidemicAP * BloomPoolScale, false, true, FLinearColor(0.26f, 0.98f, 0.44f, 1.f), DuckTags::Damage_Arcane, true);
				++EpidemicPoolsSpawned;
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

	// Spawn brief 2.5s corrosive spore pools under chained foes (capped at 6 pools for rock-solid framerate)
	if (EpidemicPoolsSpawned < 6)
	{
		FActorSpawnParameters PoolParams;
		PoolParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* SporePool = Char->GetWorld()->SpawnActor<ADuckHazardZone>(NextTarget->GetActorLocation(), FRotator::ZeroRotator, PoolParams))
		{
			SporePool->VisualStyle = EDuckHazardVisualStyle::SporeCausticPool;
			SporePool->TickDamageRatio = 1.0f;
			SporePool->ConfigureHazard(Char, Reach(220.f), 0.05f, 2.5f, CachedEpidemicAP * BloomPoolScale, false, true, FLinearColor(0.26f, 0.98f, 0.44f, 1.f), DuckTags::Damage_Arcane, true);
			++EpidemicPoolsSpawned;
		}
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
