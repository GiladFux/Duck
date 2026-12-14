#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Stage/DuckWorldBuilder.h"
#include "GAS/DuckAbilitySystemComponent.h"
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
	DOREPLIFETIME(ADuckHazardZone, ZoneColor);
	DOREPLIFETIME(ADuckHazardZone, bFriendlyFrost);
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

void ADuckHazardZone::RefreshZoneVisuals()
{
	if (GetNetMode() == NM_DedicatedServer) return;

	const float BaseScale = Radius / 50.f;
	TelegraphDisc->SetWorldScale3D(FVector(BaseScale, BaseScale, 1.f));

	UMaterialInterface* TelegraphMat = bFriendlyFrost
		? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_FriendlyFrost.M_FriendlyFrost"))
		: LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckTelegraphRing.M_DuckTelegraphRing"));
	if (TelegraphMat)
	{
		if (!OuterMID || OuterMID->Parent != TelegraphMat)
		{
			OuterMID = UMaterialInstanceDynamic::Create(TelegraphMat, this);
		}
		if (OuterMID)
		{
			OuterMID->SetVectorParameterValue(TEXT("RingColor"), ZoneColor);
			if (!bFriendlyFrost)
			{
				OuterMID->SetScalarParameterValue(TEXT("FillProgress"), 0.0f);
				OuterMID->SetScalarParameterValue(TEXT("PulseSpeed"), 3.2f);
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
	if (bFriendlyFrost && OuterMID)
	{
		const float Lifetime = FMath::Max(TelegraphDuration + ActiveDuration, UE_SMALL_NUMBER);
		OuterMID->SetScalarParameterValue(TEXT("FrostAge"), FMath::Min(Elapsed / Lifetime, 1.f));
	}

	if (!bHasDetonated)
	{
		const float Alpha = TelegraphDuration > 0.f ? FMath::Clamp(Elapsed / TelegraphDuration, 0.f, 1.f) : 1.f;
		if (OuterMID && !bFriendlyFrost)
		{
			OuterMID->SetScalarParameterValue(TEXT("FillProgress"), Alpha);
		}

		if (Elapsed >= TelegraphDuration)
		{
			bHasDetonated = true;
			if (HasAuthority())
			{
				TriggerImpactDamage(DamageAmount);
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
	else if (HasAuthority())
	{
		TickDamageTimer += DeltaTime;
		if (TickDamageTimer >= 0.5f)
		{
			TickDamageTimer = 0.f;
			TriggerImpactDamage(DamageAmount * 0.45f);
		}

		if (Elapsed >= TelegraphDuration + ActiveDuration)
		{
			Destroy();
		}
	}
}

void ADuckHazardZone::TriggerImpactDamage(float Amount)
{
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

		HitSet.Add(Actor);

		UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor));

		if (SourceASC)
		{
			SourceASC->ApplyDamageToTarget(Actor, Amount, 0.f, ElementTag, 0.25f, this, nullptr);
		}
		else if (TargetASC)
		{
			// Environmental hazard (e.g. Meteor Storm / Lightning Tempest) self-applies damage through GAS
			TargetASC->ApplyDamageToTarget(Actor, Amount, 0.f, ElementTag, 0.f, this, nullptr);
		}

		if (bApplyChillSlow && TargetASC)
		{
			TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.5f, 0.55f);
		}
	}
}

void ADuckHazardZone::MulticastDetonateVfx_Implementation(FName Sound, float Volume, float Pitch)
{
	const FVector ImpactLoc = GetActorLocation() + FVector(0.f, 0.f, 10.f);
	if (!Sound.IsNone())
	{
		UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), Sound.ToString(), ImpactLoc, Volume, Pitch);
	}
	// The ice itself blooms on activation. Reserve the explosion and warning ring for other attacks.
	if (bFriendlyFrost) return;
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), ImpactLoc);
	ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 20.f, Radius * 1.08f, 0.36f, EDuckVfxShape::ShockwaveRing);
}
