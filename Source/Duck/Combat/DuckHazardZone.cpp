#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Stage/DuckWorldBuilder.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "AbilitySystemGlobals.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"

ADuckHazardZone::ADuckHazardZone()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	TelegraphDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TelegraphDisc"));
	SetRootComponent(TelegraphDisc);
	TelegraphDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TelegraphDisc->SetCastShadow(false);

	InnerFillDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InnerFillDisc"));
	InnerFillDisc->SetupAttachment(TelegraphDisc);
	InnerFillDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InnerFillDisc->SetCastShadow(false);
	InnerFillDisc->SetRelativeLocation(FVector(0.f, 0.f, 2.f));
	InnerFillDisc->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneMesh.Succeeded())
	{
		TelegraphDisc->SetStaticMesh(PlaneMesh.Object);
		InnerFillDisc->SetStaticMesh(PlaneMesh.Object);
	}

	ElementTag = DuckTags::Damage_Fire;
}

void ADuckHazardZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckHazardZone, Radius);
	DOREPLIFETIME(ADuckHazardZone, TelegraphDuration);
	DOREPLIFETIME(ADuckHazardZone, ActiveDuration);
	DOREPLIFETIME(ADuckHazardZone, VisualStyle);
	DOREPLIFETIME(ADuckHazardZone, ZoneColor);
	DOREPLIFETIME(ADuckHazardZone, bFriendlyFrost);
	DOREPLIFETIME(ADuckHazardZone, bElementalTrail);
}

int32 ADuckHazardZone::CountActiveFriendlyTrails(UWorld* World)
{
	if (!World) return 0;
	int32 Count = 0;
	for (TActorIterator<ADuckHazardZone> It(World); It; ++It)
	{
		if (IsValid(*It) && !It->IsActorBeingDestroyed() && It->bElementalTrail)
		{
			++Count;
		}
	}
	return Count;
}

void ADuckHazardZone::ConfigureElementalTrail(
	AActor* InInstigator,
	float InRadius,
	float InActiveDuration,
	float InDamage,
	FLinearColor InColor,
	FGameplayTag InElementTag,
	uint8 InElementFlags,
	float InChillDuration,
	float InReactionBonus)
{
	bElementalTrail = true;
	TrailElementFlags = InElementFlags;
	TrailChillDuration = InChillDuration;
	TrailReactionBonus = InReactionBonus;
	const bool bShouldChill = (InElementFlags & DuckSynergyElement::Frost) != 0 || InChillDuration > 0.f;
	ConfigureHazard(
		InInstigator,
		InRadius,
		0.05f,
		InActiveDuration,
		InDamage,
		false,
		true,
		InColor,
		InElementTag,
		bShouldChill);
}

void ADuckHazardZone::ConfigureHazard(
	AActor* InInstigator,
	float InRadius,
	float InTelegraphDuration,
	float InActiveDuration,
	float InDamage,
	bool bInDamagesPlayers,
	bool bInDamagesEnemies,
	FLinearColor InColor,
	FGameplayTag InElementTag,
	bool bInChill)
{
	SetInstigator(Cast<APawn>(InInstigator));
	SetOwner(InInstigator);
	Radius = InRadius;
	TelegraphDuration = InTelegraphDuration;
	ActiveDuration = InActiveDuration;
	DamageAmount = InDamage;
	bDamagesPlayers = bInDamagesPlayers;
	bDamagesEnemies = bInDamagesEnemies;
	ZoneColor = InColor;
	ElementTag = InElementTag.IsValid() ? InElementTag : DuckTags::Damage_Fire;
	bApplyChillSlow = bInChill;
	bFriendlyFrost = bDamagesEnemies && !bDamagesPlayers && ElementTag == DuckTags::Damage_Frost;

	// The server usually configures after spawn. Clients receive these values before BeginPlay.
	if (HasActorBegunPlay())
	{
		RefreshZoneVisuals();
	}
}

void ADuckHazardZone::ConfigureBossStyle(
	EDuckHazardVisualStyle InVisualStyle,
	bool bInKnockbackOnDetonate,
	float InKnockbackStrength)
{
	VisualStyle = InVisualStyle;
	bKnockbackOnDetonate = bInKnockbackOnDetonate;
	KnockbackStrength = FMath::Max(0.f, InKnockbackStrength);
	if (HasActorBegunPlay())
	{
		RefreshZoneVisuals();
	}
}

void ADuckHazardZone::ConfigureGravityWell(
	AActor* InInstigator,
	float InRadius,
	float InTelegraphDuration,
	float InActiveDuration,
	float InPulseDamage,
	float InFinalImplosionDamage,
	float InPullStrength,
	float InPulseInterval,
	FLinearColor InColor)
{
	bGravityPull = true;
	GravityPullStrength = FMath::Max(100.f, InPullStrength);
	TickInterval = FMath::Max(0.15f, InPulseInterval);
	TickDamageRatio = 1.0f;
	FinalImplosionDamage = FMath::Max(0.f, InFinalImplosionDamage);
	VisualStyle = EDuckHazardVisualStyle::LingeringPool;
	BlastSound = FName(TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast"));
	BlastVolume = 0.85f;
	BlastPitch = 0.92f;
	ConfigureHazard(
		InInstigator,
		InRadius,
		InTelegraphDuration,
		InActiveDuration,
		InPulseDamage,
		false,
		true,
		InColor,
		DuckTags::Damage_Arcane,
		false);
}

void ADuckHazardZone::ConfigureHealingToxicPool(
	AActor* InInstigator,
	float InRadius,
	float InTelegraphDuration,
	float InActiveDuration,
	float InEnemyDamagePerTick,
	float InAllyHealPerTick,
	float InAllyShieldPerTick,
	FLinearColor InColor)
{
	bHealsAllies = true;
	AllyHealPerTick = FMath::Max(0.f, InAllyHealPerTick);
	AllyShieldPerTick = FMath::Max(0.f, InAllyShieldPerTick);
	TickInterval = 0.5f;
	TickDamageRatio = 1.0f;
	VisualStyle = EDuckHazardVisualStyle::LingeringPool;
	BlastSound = FName(TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast"));
	BlastVolume = 0.78f;
	BlastPitch = 0.88f;
	ConfigureHazard(
		InInstigator,
		InRadius,
		InTelegraphDuration,
		InActiveDuration,
		InEnemyDamagePerTick,
		false,
		true,
		InColor,
		DuckTags::Damage_Arcane,
		true);
}

void ADuckHazardZone::BeginPlay()
{
	Super::BeginPlay();

	// Snap telegraph plane cleanly onto undulating terrain (ignoring trees/rocks/pillars via WorldBuilder!)
	if (GetWorld())
	{
		const FVector CurLoc = GetActorLocation();
		ADuckWorldBuilder* WB = nullptr;
		if (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It)
		{
			WB = *It;
		}

		if (WB)
		{
			const float TerrainZ = WB->SampleGroundZ(FVector2D(CurLoc.X, CurLoc.Y), CurLoc.Z);
			SetActorLocation(FVector(CurLoc.X, CurLoc.Y, TerrainZ + 6.f));
		}
		else
		{
			FHitResult GroundHit;
			FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(DuckHazardGround), true);
			TraceParams.AddIgnoredActor(this);
			if (GetWorld()->LineTraceSingleByChannel(GroundHit, CurLoc + FVector(0.f, 0.f, 600.f), CurLoc - FVector(0.f, 0.f, 600.f), ECC_WorldStatic, TraceParams))
			{
				SetActorLocation(FVector(CurLoc.X, CurLoc.Y, GroundHit.ImpactPoint.Z + 6.f));
			}
			else
			{
				SetActorLocation(CurLoc + FVector(0.f, 0.f, 6.f));
			}
		}
	}

	RefreshZoneVisuals();
}

void ADuckHazardZone::OnRep_ZoneVisuals()
{
	if (HasActorBegunPlay())
	{
		RefreshZoneVisuals();
	}
}

void ADuckHazardZone::RefreshZoneVisuals()
{
	if (GetNetMode() == NM_DedicatedServer) return;

	const float BaseScale = Radius / 50.f;
	TelegraphDisc->SetWorldScale3D(FVector(BaseScale, BaseScale, 1.f));

	const bool bSoftGroundZone = bFriendlyFrost || bElementalTrail;
	UMaterialInterface* TelegraphMat = bSoftGroundZone
		? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_FriendlyFrost.M_FriendlyFrost"))
		: LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckTelegraphRing.M_DuckTelegraphRing"));
	if (!TelegraphMat && bSoftGroundZone)
	{
		TelegraphMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckTelegraphRing.M_DuckTelegraphRing"));
	}
	if (TelegraphMat)
	{
		if (!OuterMID || OuterMID->Parent != TelegraphMat)
		{
			OuterMID = UMaterialInstanceDynamic::Create(TelegraphMat, this);
		}
		if (OuterMID)
		{
			OuterMID->SetVectorParameterValue(TEXT("RingColor"), ZoneColor);
			if (!bSoftGroundZone)
			{
				OuterMID->SetScalarParameterValue(TEXT("FillProgress"), 0.0f);
				OuterMID->SetScalarParameterValue(TEXT("PulseSpeed"), 3.2f);
			}
			else
			{
				OuterMID->SetScalarParameterValue(TEXT("FrostAge"), 0.0f);
				OuterMID->SetScalarParameterValue(TEXT("FillProgress"), 0.35f);
			}
			TelegraphDisc->SetMaterial(0, OuterMID);
		}
		InnerFillDisc->SetVisibility(false);
	}
	else
	{
		// Fallback only if M_DuckTelegraphRing is missing
		UMaterialInterface* FallbackMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		if (!FallbackMat) FallbackMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (FallbackMat)
		{
			OuterMID = UMaterialInstanceDynamic::Create(FallbackMat, this);
			if (OuterMID)
			{
				OuterMID->SetVectorParameterValue(TEXT("Color"), ZoneColor * 0.8f);
				OuterMID->SetVectorParameterValue(TEXT("EmissiveColor"), ZoneColor * 2.0f);
				TelegraphDisc->SetMaterial(0, OuterMID);
			}
		}
	}
}

void ADuckHazardZone::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	Elapsed += DeltaTime;
	const bool bSoftGroundZone = bFriendlyFrost || bElementalTrail;
	if (bSoftGroundZone && OuterMID)
	{
		const float Lifetime = FMath::Max(TelegraphDuration + ActiveDuration, UE_SMALL_NUMBER);
		OuterMID->SetScalarParameterValue(TEXT("FrostAge"), FMath::Min(Elapsed / Lifetime, 1.f));
	}

	if (!bHasDetonated)
	{
		const float Alpha = TelegraphDuration > 0.f ? FMath::Clamp(Elapsed / TelegraphDuration, 0.f, 1.f) : 1.f;
		if (OuterMID && !bSoftGroundZone)
		{
			OuterMID->SetScalarParameterValue(TEXT("FillProgress"), Alpha);
		}

		if (Elapsed >= TelegraphDuration)
		{
			bHasDetonated = true;
			PoolPulseTimer = 0.f;
			if (HasAuthority())
			{
				TriggerImpactDamage(DamageAmount, true);
				MulticastDetonateVfx(BlastSound, BlastVolume, BlastPitch);
				if (ActiveDuration <= 0.05f)
				{
					// Destroying right away would drop the multicast before it reaches joined players.
					SetActorHiddenInGame(true);
					SetActorTickEnabled(false);
					SetLifeSpan(0.6f);
				}
			}
		}
	}
	else
	{
		if (GetNetMode() != NM_DedicatedServer && ActiveDuration > 0.05f && !bSoftGroundZone)
		{
			if (OuterMID)
			{
				const float HotFill = 0.66f + 0.16f * FMath::Sin(Elapsed * 7.5f);
				OuterMID->SetScalarParameterValue(TEXT("FillProgress"), HotFill);
			}
			if (VisualStyle == EDuckHazardVisualStyle::LingeringPool || ActiveDuration >= 1.5f)
			{
				PoolPulseTimer += DeltaTime;
				if (PoolPulseTimer >= 0.85f)
				{
					PoolPulseTimer -= 0.85f;
					const FVector PulseLoc = GetActorLocation() + FVector(0.f, 0.f, 6.f);
					ADuckVfxBurst::SpawnBurst(GetWorld(), PulseLoc, ZoneColor * 0.9f, Radius * 0.25f, Radius * 1.04f, 0.42f, EDuckVfxShape::ShockwaveRing);
				}
			}
		}

		if (HasAuthority())
		{
			if (bGravityPull)
			{
				GravityPullTimer += DeltaTime;
				if (GravityPullTimer >= 0.16f)
				{
					GravityPullTimer = 0.f;
					PullEnemiesInward();
				}
			}

			TickDamageTimer += DeltaTime;
			const float SafeTickInterval = FMath::Max(0.15f, TickInterval);
			if (TickDamageTimer >= SafeTickInterval)
			{
				TickDamageTimer -= SafeTickInterval;
				TriggerImpactDamage(DamageAmount * TickDamageRatio, false);
			}

			if (Elapsed >= TelegraphDuration + ActiveDuration)
			{
				if (FinalImplosionDamage > 0.f && !bFinalImplosionDone)
				{
					bFinalImplosionDone = true;
					TriggerImpactDamage(FinalImplosionDamage, false);
					MulticastFinalImplosionVfx();
					SetActorHiddenInGame(true);
					SetActorTickEnabled(false);
					SetLifeSpan(0.6f);
					return;
				}
				Destroy();
			}
		}
	}
}

void ADuckHazardZone::PullEnemiesInward()
{
	if (!HasAuthority() || !GetWorld()) return;

	const FVector Origin = GetActorLocation();
	const float RadSq = Radius * Radius;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		ADuckEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDead() || Enemy->IsBurrowed() || Enemy->IsBoss()) continue;
		const FVector Delta = Origin - Enemy->GetActorLocation();
		if (Delta.SizeSquared2D() > RadSq || FMath::Abs(Delta.Z) > 360.f) continue;

		const float Dist2D = Delta.Size2D();
		if (Dist2D > 45.f)
		{
			const FVector PullDir(Delta.X / Dist2D, Delta.Y / Dist2D, 0.f);
			const float PullSpeed = FMath::Min(GravityPullStrength, Dist2D * 3.2f);
			Enemy->LaunchCharacter(PullDir * PullSpeed + FVector(0.f, 0.f, 95.f), true, false);
		}
	}
}

void ADuckHazardZone::TriggerImpactDamage(float Amount, bool bInitialDetonation)
{
	if (bHealsAllies && GetWorld())
	{
		const FVector Origin = GetActorLocation();
		const float RadSq = Radius * Radius;
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			ADuckPlayerCharacter* Ally = *It;
			if (!Ally || Ally->IsDead()) continue;
			const FVector Delta = Ally->GetActorLocation() - Origin;
			if (Delta.SizeSquared2D() <= RadSq && FMath::Abs(Delta.Z) <= 260.f)
			{
				if (UDuckAbilitySystemComponent* AllyASC = Ally->GetDuckASC())
				{
					if (AllyHealPerTick > 0.f)
					{
						AllyASC->ApplyHealToSelf(AllyHealPerTick);
					}
					if (AllyShieldPerTick > 0.f)
					{
						AllyASC->GrantTemporaryShield(AllyShieldPerTick);
					}
				}
			}
		}
	}

	if (bInitialDetonation && bGravityPull)
	{
		PullEnemiesInward();
	}

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	if (!GetWorld()->OverlapMultiByChannel(
		Overlaps,
		GetActorLocation(),
		FQuat::Identity,
		ECC_Pawn,
		FCollisionShape::MakeSphere(Radius),
		Params))
	{
		return;
	}

	UDuckAbilitySystemComponent* SourceASC = Cast<UDuckAbilitySystemComponent>(
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner()));

	TSet<AActor*> HitSet;
	for (const FOverlapResult& Res : Overlaps)
	{
		AActor* Actor = Res.GetActor();
		if (!Actor || HitSet.Contains(Actor)) continue;

		const bool bIsPlayer = Actor->IsA<ADuckPlayerCharacter>();
		const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Actor);
		const bool bIsEnemy = Actor->IsA<ADuckEnemyCharacter>() || (Pylon && Pylon->IsPylonActive());
		if ((bIsPlayer && !bDamagesPlayers) || (bIsEnemy && !bDamagesEnemies) || (!bIsPlayer && !bIsEnemy))
		{
			continue;
		}
		if (!bInitialDetonation && bIsPlayer && ActiveDuration > 0.05f &&
			FMath::Abs(Actor->GetActorLocation().Z - GetActorLocation().Z) > 165.f)
		{
			continue;
		}

		HitSet.Add(Actor);

		UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor));

		if (SourceASC)
		{
			SourceASC->ApplyDamageToTarget(Actor, Amount, 0.f, ElementTag, (bFriendlyFrost || bElementalTrail) ? 0.f : 0.25f, this, nullptr);
		}
		else if (TargetASC)
		{
			// Environmental hazard (e.g. Meteor Storm / Lightning Tempest) self-applies damage through GAS
			TargetASC->ApplyDamageToTarget(Actor, Amount, 0.f, ElementTag, 0.f, this, nullptr);
		}

		if (bInitialDetonation && bKnockbackOnDetonate && KnockbackStrength > 0.f && bIsPlayer)
		{
			if (ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Actor))
			{
				if (!PlayerChar->IsDead())
				{
					FVector PushDir = (PlayerChar->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
					if (PushDir.IsNearlyZero())
					{
						PushDir = PlayerChar->GetActorForwardVector().GetSafeNormal2D();
						if (PushDir.IsNearlyZero()) PushDir = FVector::ForwardVector;
					}
					PlayerChar->LaunchCharacter(PushDir * KnockbackStrength + FVector(0.f, 0.f, 240.f), true, true);
					PlayerChar->ClientPunchCamera(PushDir, 5.5f, 0.14f);
				}
			}
		}

		if (bElementalTrail && TrailElementFlags != DuckSynergyElement::None)
		{
			if (ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Actor))
			{
				const float AP = (SourceASC && SourceASC->GetSet<UDuckAttributeSet>())
					? SourceASC->GetSet<UDuckAttributeSet>()->GetAttackPower() : 25.f;
				ADuckCharacterBase* AttackerChar = Cast<ADuckCharacterBase>(GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner());
				Enemy->ApplyElementalSynergy(AttackerChar, SourceASC, TrailElementFlags, AP, TrailChillDuration, TrailReactionBonus);
			}
		}
		else if (bApplyChillSlow && TargetASC)
		{
			TargetASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
			TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.5f, 0.55f);
		}
	}
}

void ADuckHazardZone::MulticastDetonateVfx_Implementation(FName Sound, float Volume, float Pitch)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const FVector ImpactLoc = GetActorLocation() + FVector(0.f, 0.f, 10.f);
	if (!Sound.IsNone())
	{
		UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), Sound.ToString(), ImpactLoc, Volume, Pitch);
	}
	// Friendly frost and elemental trails bloom softly without loud meteor detonation spam.
	if (bFriendlyFrost || bElementalTrail) return;

	switch (VisualStyle)
	{
	case EDuckHazardVisualStyle::SkyStrike:
	{
		const FVector SkyOrigin = ImpactLoc + FVector(0.f, 0.f, 2600.f);
		ADuckVfxBurst::SpawnBeam(GetWorld(), SkyOrigin, ImpactLoc, ZoneColor * 2.6f, FMath::Clamp(Radius * 0.42f, 52.f, 155.f), 0.42f);
		ADuckVfxBurst::SpawnBeam(GetWorld(), SkyOrigin, ImpactLoc, FLinearColor(1.f, 0.98f, 0.92f) * 2.4f, FMath::Clamp(Radius * 0.16f, 20.f, 52.f), 0.28f);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), ImpactLoc);
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst"),
			ImpactLoc,
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 240.f, 0.9f, 1.75f)),
			ZoneColor,
			TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"));
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 24.f, Radius * 1.15f, 0.40f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckHazardVisualStyle::GroundSpike:
	{
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 26.f, Radius * 1.08f, 0.34f, EDuckVfxShape::ImpactWave);
		ADuckVfxBurst::SpawnBeam(GetWorld(), ImpactLoc - FVector(0.f, 0.f, 20.f), ImpactLoc + FVector(0.f, 0.f, 420.f), ZoneColor * 2.2f, FMath::Clamp(Radius * 0.34f, 38.f, 108.f), 0.32f);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"), ImpactLoc);
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst"),
			ImpactLoc,
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 220.f, 0.85f, 1.55f)),
			ZoneColor,
			TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"));
		break;
	}
	case EDuckHazardVisualStyle::LingeringPool:
	{
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 22.f, Radius * 1.08f, 0.38f, EDuckVfxShape::ShockwaveRing);
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"),
			ImpactLoc,
			FRotator::ZeroRotator,
			FVector(1.1f),
			ZoneColor);
		break;
	}
	case EDuckHazardVisualStyle::Standard:
	default:
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), ImpactLoc);
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 20.f, Radius * 1.08f, 0.36f, EDuckVfxShape::ShockwaveRing);
		break;
	}
}

void ADuckHazardZone::MulticastFinalImplosionVfx_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer || !GetWorld()) return;
	const FVector ImpactLoc = GetActorLocation() + FVector(0.f, 0.f, 18.f);
	ADuckVfxBurst::SpawnColoredNiagaraEffect(
		GetWorld(),
		TEXT("/Game/Duck/VFX/NS_VoidImplosionBurst.NS_VoidImplosionBurst"),
		ImpactLoc,
		FRotator::ZeroRotator,
		FVector(FMath::Clamp(Radius / 280.f, 1.0f, 2.2f)),
		ZoneColor,
		TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion"));
	ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, Radius * 0.95f, 35.f, 0.36f, EDuckVfxShape::ShockwaveRing);
	ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, FLinearColor(0.88f, 0.55f, 1.f, 1.f), 28.f, Radius * 1.15f, 0.42f, EDuckVfxShape::ImpactWave);
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast"), ImpactLoc, 0.95f, 0.82f);
}
