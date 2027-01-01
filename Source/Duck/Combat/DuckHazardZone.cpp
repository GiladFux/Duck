#include "Combat/DuckHazardZone.h"
#include "Items/DuckRelicComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Stage/DuckWorldBuilder.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "AbilitySystemGlobals.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"

namespace
{
	const TCHAR* GetHazardGroundMaterialPath(EDuckHazardVisualStyle Style)
	{
		switch (Style)
		{
		case EDuckHazardVisualStyle::GravitySingularity: return TEXT("/Game/Duck/VFX/M_VfxGravityWell.M_VfxGravityWell");
		case EDuckHazardVisualStyle::SporeCausticPool:   return TEXT("/Game/Duck/VFX/M_VfxSporePool.M_VfxSporePool");
		case EDuckHazardVisualStyle::AcidPool:           return TEXT("/Game/Duck/VFX/M_VfxAcidPool.M_VfxAcidPool");
		case EDuckHazardVisualStyle::SkyStrike:          return TEXT("/Game/Duck/VFX/M_VfxSkyTarget.M_VfxSkyTarget");
		case EDuckHazardVisualStyle::SkyLightningStrike: return TEXT("/Game/Duck/VFX/M_VfxLightningSigil.M_VfxLightningSigil");
		case EDuckHazardVisualStyle::FrostCrystalField:  return TEXT("/Game/Duck/VFX/M_VfxFrostShatter.M_VfxFrostShatter");
		case EDuckHazardVisualStyle::HealingLotus:
		case EDuckHazardVisualStyle::VoidStarSeal:       return TEXT("/Game/Duck/VFX/M_VfxVoidSeal.M_VfxVoidSeal");
		case EDuckHazardVisualStyle::BlazingMagmaPool:   return TEXT("/Game/Duck/VFX/M_VfxMagmaPool.M_VfxMagmaPool");
		case EDuckHazardVisualStyle::GroundSpike:
		default:                                         return TEXT("/Game/Duck/VFX/M_VfxSeismicFissure.M_VfxSeismicFissure");
		}
	}

	const TCHAR* GetHazardPropMeshPath(EDuckHazardVisualStyle Style)
	{
		switch (Style)
		{
		case EDuckHazardVisualStyle::GravitySingularity: return TEXT("/Game/Duck/Meshes/SM_VfxSingularity.SM_VfxSingularity");
		case EDuckHazardVisualStyle::SporeCausticPool:   return TEXT("/Game/Duck/Meshes/SM_VfxMushroomCluster.SM_VfxMushroomCluster");
		case EDuckHazardVisualStyle::SkyStrike:          return TEXT("/Game/Duck/Meshes/SM_VfxMeteorRock.SM_VfxMeteorRock");
		case EDuckHazardVisualStyle::SkyLightningStrike: return TEXT("/Game/Duck/Meshes/SM_VfxLightningSpear.SM_VfxLightningSpear");
		case EDuckHazardVisualStyle::FrostCrystalField:  return TEXT("/Game/Duck/Meshes/SM_VfxIceSpikes.SM_VfxIceSpikes");
		case EDuckHazardVisualStyle::VoidStarSeal:       return TEXT("/Game/Duck/Meshes/SM_VfxVoidSpire.SM_VfxVoidSpire");
		case EDuckHazardVisualStyle::HealingLotus:       return TEXT("/Game/Duck/Meshes/SM_Loot_LotusWard.SM_Loot_LotusWard");
		case EDuckHazardVisualStyle::AcidPool:           return TEXT("");
		case EDuckHazardVisualStyle::GroundSpike:
		case EDuckHazardVisualStyle::BlazingMagmaPool:
		default:                                         return TEXT("/Game/Duck/Meshes/SM_VfxEarthSpikes.SM_VfxEarthSpikes");
		}
	}

	FLinearColor ComputeHazardSecondaryColor(EDuckHazardVisualStyle Style, const FLinearColor& Primary)
	{
		switch (Style)
		{
		case EDuckHazardVisualStyle::GravitySingularity:
			return FLinearColor(1.0f, 0.78f, 0.36f, 1.f); // Star-gold accretion rim against cosmic violet core
		case EDuckHazardVisualStyle::SporeCausticPool:
			return FLinearColor(0.72f, 1.0f, 0.48f, 1.f); // Bioluminescent mint-gold spore glow
		case EDuckHazardVisualStyle::SkyStrike:
			return FLinearColor(1.0f, 0.94f, 0.56f, 1.f); // Radiant white-gold solar flare
		case EDuckHazardVisualStyle::SkyLightningStrike:
			return FLinearColor(0.86f, 0.97f, 1.0f, 1.f); // Electric white-cyan core
		case EDuckHazardVisualStyle::FrostCrystalField:
			return FLinearColor(0.84f, 0.97f, 1.0f, 1.f); // Crisp glacial ice white
		case EDuckHazardVisualStyle::VoidStarSeal:
			return FLinearColor(0.95f, 0.80f, 1.0f, 1.f); // Pale astral lavender-silver
		case EDuckHazardVisualStyle::AcidPool:
			return FLinearColor(0.93f, 1.0f, 0.42f, 1.f); // Pale froth
		case EDuckHazardVisualStyle::HealingLotus:
			return FLinearColor(1.0f, 0.62f, 0.78f, 1.f); // Petal pink
		case EDuckHazardVisualStyle::BlazingMagmaPool:
			return FLinearColor(1.0f, 0.82f, 0.22f, 1.f); // Incandescent yellow-gold magma veins
		case EDuckHazardVisualStyle::GroundSpike:
		default:
			return FMath::Lerp(Primary, FLinearColor(1.0f, 0.86f, 0.42f, 1.f), 0.55f);
		}
	}

	bool StyleUsesClimaxWindow(EDuckHazardVisualStyle Style)
	{
		return Style == EDuckHazardVisualStyle::GroundSpike ||
			Style == EDuckHazardVisualStyle::FrostCrystalField ||
			Style == EDuckHazardVisualStyle::SkyLightningStrike ||
			Style == EDuckHazardVisualStyle::VoidStarSeal;
	}
}

ADuckHazardZone::ADuckHazardZone()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	SetRootComponent(SceneRoot);

	TelegraphDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TelegraphDisc"));
	TelegraphDisc->SetupAttachment(SceneRoot);
	TelegraphDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TelegraphDisc->SetCastShadow(false);
	TelegraphDisc->SetGenerateOverlapEvents(false);

	InnerFillDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InnerFillDisc"));
	InnerFillDisc->SetupAttachment(SceneRoot);
	InnerFillDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InnerFillDisc->SetCastShadow(false);
	InnerFillDisc->SetGenerateOverlapEvents(false);
	InnerFillDisc->SetRelativeLocation(FVector(0.f, 0.f, 2.f));
	InnerFillDisc->SetVisibility(false);

	PropVfxMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PropVfxMesh"));
	PropVfxMesh->SetupAttachment(SceneRoot);
	PropVfxMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PropVfxMesh->SetCastShadow(false);
	PropVfxMesh->SetGenerateOverlapEvents(false);
	PropVfxMesh->SetVisibility(false);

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
	DOREPLIFETIME(ADuckHazardZone, bGravityPull);
	DOREPLIFETIME(ADuckHazardZone, bHealsAllies);
	DOREPLIFETIME(ADuckHazardZone, ElementTag);
}

EDuckHazardVisualStyle ADuckHazardZone::ResolveEffectiveVisualStyle() const
{
	if (VisualStyle != EDuckHazardVisualStyle::Standard && VisualStyle != EDuckHazardVisualStyle::LingeringPool)
	{
		return VisualStyle;
	}

	if (bGravityPull)
	{
		return EDuckHazardVisualStyle::GravitySingularity;
	}
	if (bHealsAllies)
	{
		return EDuckHazardVisualStyle::HealingLotus;
	}
	if (ElementTag == DuckTags::Damage_Frost)
	{
		return EDuckHazardVisualStyle::FrostCrystalField;
	}
	if (ElementTag == DuckTags::Damage_Lightning)
	{
		return EDuckHazardVisualStyle::SkyLightningStrike;
	}
	if (ElementTag == DuckTags::Damage_Arcane)
	{
		return EDuckHazardVisualStyle::VoidStarSeal;
	}
	if (VisualStyle == EDuckHazardVisualStyle::LingeringPool || (ActiveDuration > 0.3f && ElementTag == DuckTags::Damage_Fire))
	{
		return EDuckHazardVisualStyle::BlazingMagmaPool;
	}
	return EDuckHazardVisualStyle::GroundSpike;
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

	if (VisualStyle == EDuckHazardVisualStyle::Standard || VisualStyle == EDuckHazardVisualStyle::LingeringPool)
	{
		VisualStyle = ResolveEffectiveVisualStyle();
	}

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
	if (VisualStyle == EDuckHazardVisualStyle::Standard || VisualStyle == EDuckHazardVisualStyle::LingeringPool)
	{
		VisualStyle = ResolveEffectiveVisualStyle();
	}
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
	VisualStyle = EDuckHazardVisualStyle::GravitySingularity;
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
	float InAllyHealPerTick,
	float InAllyShieldPerTick,
	FLinearColor InColor)
{
	bHealsAllies = true;
	AllyHealPerTick = FMath::Max(0.f, InAllyHealPerTick);
	AllyShieldPerTick = FMath::Max(0.f, InAllyShieldPerTick);
	TickInterval = 0.5f;
	TickDamageRatio = 1.0f;
	VisualStyle = EDuckHazardVisualStyle::HealingLotus;
	BlastSound = FName(TEXT("/Game/Duck/Audio/SFX_FlaskBreak.SFX_FlaskBreak"));
	BlastVolume = 0.9f;
	BlastPitch = 1.f;
	ConfigureHazard(
		InInstigator,
		InRadius,
		InTelegraphDuration,
		InActiveDuration,
		0.f,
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
			const float TerrainZ = WB->SampleFloorZ(CurLoc, CurLoc.Z);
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

	if (GetNetMode() != NM_DedicatedServer)
	{
		PropBaseYaw = FMath::FRandRange(0.f, 360.f);
		PropSpinYaw = PropBaseYaw;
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
	TelegraphDisc->SetRelativeScale3D(FVector(BaseScale, BaseScale, 1.f));
	TelegraphDisc->SetVisibility(true);
	InnerFillDisc->SetRelativeScale3D(FVector(BaseScale, BaseScale, 1.f));

	const bool bSoftGroundZone = bFriendlyFrost;
	const EDuckHazardVisualStyle EffectiveStyle = ResolveEffectiveVisualStyle();
	SecondaryZoneColor = ComputeHazardSecondaryColor(EffectiveStyle, ZoneColor);
	bUsingCustomGroundMat = false;

	UMaterialInterface* TelegraphMat = nullptr;
	if (bSoftGroundZone)
	{
		TelegraphMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_FriendlyFrost.M_FriendlyFrost"));
		if (!TelegraphMat)
		{
			TelegraphMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckTelegraphRing.M_DuckTelegraphRing"));
		}
	}
	else
	{
		TelegraphMat = LoadObject<UMaterialInterface>(nullptr, GetHazardGroundMaterialPath(EffectiveStyle));
		if (TelegraphMat)
		{
			bUsingCustomGroundMat = true;
		}
		else
		{
			TelegraphMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckTelegraphRing.M_DuckTelegraphRing"));
		}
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
			OuterMID->SetVectorParameterValue(TEXT("SecondaryColor"), SecondaryZoneColor);
			if (!bSoftGroundZone)
			{
				OuterMID->SetScalarParameterValue(TEXT("FillProgress"), 0.0f);
				OuterMID->SetScalarParameterValue(TEXT("ZoneAge"), Elapsed);
				OuterMID->SetScalarParameterValue(TEXT("FadeAlpha"), 1.0f);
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
		// Fallback only if both bespoke VFX shaders and M_DuckTelegraphRing are missing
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

	if (bSoftGroundZone)
	{
		PropMIDs.Reset();
		if (PropVfxMesh)
		{
			PropVfxMesh->SetVisibility(false);
		}
	}
	else
	{
		SetupPropVfxForStyle(EffectiveStyle);
	}
}

void ADuckHazardZone::SetupPropVfxForStyle(EDuckHazardVisualStyle EffectiveStyle)
{
	if (GetNetMode() == NM_DedicatedServer || !PropVfxMesh) return;

	PropMIDs.Reset();
	PropVfxMesh->EmptyOverrideMaterials();

	const TCHAR* PropPath = GetHazardPropMeshPath(EffectiveStyle);
	UStaticMesh* PropMesh = *PropPath ? LoadObject<UStaticMesh>(nullptr, PropPath) : nullptr;
	if (!PropMesh)
	{
		PropVfxMesh->SetStaticMesh(nullptr);
		PropVfxMesh->SetVisibility(false);
		return;
	}

	PropVfxMesh->SetStaticMesh(PropMesh);

	UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_VfxPropEmissive.M_VfxPropEmissive"));
	UMaterialInterface* DarkCoreMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_VfxPropDarkCore.M_VfxPropDarkCore"));
	const int32 NumSlots = PropVfxMesh->GetNumMaterials();

	auto ApplySlotMID = [&](int32 SlotIdx, UMaterialInterface* Mat, const FLinearColor& PrimaryCol, const FLinearColor& SecondCol, float Boost)
	{
		if (!Mat || SlotIdx < 0 || SlotIdx >= NumSlots) return;
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Mat, this))
		{
			MID->SetVectorParameterValue(TEXT("RingColor"), PrimaryCol);
			MID->SetVectorParameterValue(TEXT("SecondaryColor"), SecondCol);
			MID->SetScalarParameterValue(TEXT("FillProgress"), 0.0f);
			MID->SetScalarParameterValue(TEXT("FadeAlpha"), 1.0f);
			MID->SetScalarParameterValue(TEXT("EmissiveBoost"), Boost);
			PropVfxMesh->SetMaterial(SlotIdx, MID);
			PropMIDs.Add(MID);
		}
	};

	switch (EffectiveStyle)
	{
	case EDuckHazardVisualStyle::GravitySingularity:
		// SM_VfxSingularity: [0] M_VfxDarkCore, [1] M_VfxGlowPrimary, [2] M_VfxGlowSecondary
		ApplySlotMID(0, DarkCoreMat, ZoneColor, SecondaryZoneColor, 2.6f);
		ApplySlotMID(1, EmissiveMat, ZoneColor, SecondaryZoneColor, 3.4f);
		ApplySlotMID(2, EmissiveMat, SecondaryZoneColor, ZoneColor, 2.8f);
		break;

	case EDuckHazardVisualStyle::SporeCausticPool:
		// SM_VfxMushroomCluster: preserve [0] M_VfxMushroomCap & [2] M_VfxMushroomStem; tint [1] M_VfxMushroomGlow in emerald/mint-gold!
		ApplySlotMID(1, EmissiveMat, ZoneColor, FLinearColor(0.75f, 1.0f, 0.45f, 1.f), 3.2f);
		break;

	case EDuckHazardVisualStyle::SkyStrike:
		// SM_VfxMeteorRock: preserve [0] M_VfxMeteorRock; tint [1] M_VfxGlowPrimary fiery molten glow!
		ApplySlotMID(1, EmissiveMat, ZoneColor, SecondaryZoneColor, 4.2f);
		break;

	case EDuckHazardVisualStyle::SkyLightningStrike:
		// SM_VfxLightningSpear: [0] M_VfxGlowPrimary, [1] M_VfxGlowSecondary
		ApplySlotMID(0, EmissiveMat, ZoneColor, SecondaryZoneColor, 5.0f);
		ApplySlotMID(1, EmissiveMat, SecondaryZoneColor, ZoneColor, 4.2f);
		break;

	case EDuckHazardVisualStyle::GroundSpike:
		// SM_VfxEarthSpikes: preserve [0] M_VfxStoneBody; tint [1] M_VfxGlowPrimary
		ApplySlotMID(1, EmissiveMat, ZoneColor, SecondaryZoneColor, 3.4f);
		break;

	case EDuckHazardVisualStyle::FrostCrystalField:
		// SM_VfxIceSpikes: preserve [0] M_VfxIceCore; tint [1] M_VfxGlowPrimary
		ApplySlotMID(1, EmissiveMat, ZoneColor, SecondaryZoneColor, 3.6f);
		break;

	case EDuckHazardVisualStyle::VoidStarSeal:
		// SM_VfxVoidSpire: [0] M_VfxDarkCore, [1] M_VfxGlowPrimary
		ApplySlotMID(0, DarkCoreMat, ZoneColor, SecondaryZoneColor, 2.8f);
		ApplySlotMID(1, EmissiveMat, ZoneColor, SecondaryZoneColor, 3.8f);
		break;

	case EDuckHazardVisualStyle::BlazingMagmaPool:
		// SM_VfxEarthSpikes basalt rim: preserve [0] M_VfxStoneBody; tint [1] M_VfxGlowPrimary molten orange-gold
		ApplySlotMID(1, EmissiveMat, ZoneColor, SecondaryZoneColor, 3.5f);
		break;

	default:
		break;
	}

	// Set clean frame-0 pose so props never pop at ground origin before first Tick
	const float Alpha = TelegraphDuration > 0.f ? FMath::Clamp(Elapsed / TelegraphDuration, 0.f, 1.f) : 1.f;
	UpdateAnimatedVisuals(0.f, EffectiveStyle, Alpha);
}

void ADuckHazardZone::UpdatePropMaterialParams(float FillProgress, float FadeAlpha, float EmissiveBoost)
{
	for (UMaterialInstanceDynamic* MID : PropMIDs)
	{
		if (!MID) continue;
		MID->SetScalarParameterValue(TEXT("FillProgress"), FillProgress);
		MID->SetScalarParameterValue(TEXT("FadeAlpha"), FadeAlpha);
		MID->SetScalarParameterValue(TEXT("EmissiveBoost"), EmissiveBoost);
	}
}

void ADuckHazardZone::UpdateAnimatedVisuals(float DeltaTime, EDuckHazardVisualStyle EffectiveStyle, float TelegraphAlpha)
{
	if (GetNetMode() == NM_DedicatedServer) return;

	const float TotalDuration = TelegraphDuration + ActiveDuration;
	const float TimeRemaining = FMath::Max(0.f, TotalDuration - Elapsed);
	const bool bHasLingering = ActiveDuration > 0.05f;

	// 1. Update ground shader parameters
	float GroundFill = TelegraphAlpha;
	float GroundFade = 1.0f;
	if (!bHasDetonated)
	{
		GroundFill = TelegraphAlpha;
		GroundFade = FMath::Clamp(Elapsed / 0.14f, 0.15f, 1.0f);
	}
	else if (bInClimax)
	{
		GroundFill = 1.0f;
		GroundFade = FMath::Clamp(1.0f - (ClimaxElapsed / ClimaxVisualDuration), 0.f, 1.f);
	}
	else if (bHasLingering)
	{
		GroundFill = 0.70f + 0.16f * FMath::Sin(Elapsed * 6.2f);
		if (EffectiveStyle == EDuckHazardVisualStyle::GravitySingularity && TimeRemaining < 0.35f)
		{
			GroundFill = FMath::Lerp(GroundFill, 1.0f, 1.f - TimeRemaining / 0.35f);
			GroundFade = 1.0f;
		}
		else if (TimeRemaining < 0.45f)
		{
			GroundFade = FMath::Clamp(TimeRemaining / 0.45f, 0.f, 1.f);
		}
	}

	if (OuterMID)
	{
		OuterMID->SetScalarParameterValue(TEXT("FillProgress"), GroundFill);
		OuterMID->SetScalarParameterValue(TEXT("ZoneAge"), Elapsed);
		OuterMID->SetScalarParameterValue(TEXT("FadeAlpha"), GroundFade);
		if (!bUsingCustomGroundMat)
		{
			OuterMID->SetVectorParameterValue(TEXT("RingColor"), ZoneColor * GroundFade);
		}
	}

	// 2. Style-specific crackling pre-strike sky arcs & periodic active Niagara particles
	if (DeltaTime > 0.f && GetWorld())
	{
		if (EffectiveStyle == EDuckHazardVisualStyle::SkyLightningStrike && !bHasDetonated)
		{
			const FVector Origin = GetActorLocation();
			if (!bLightningPreview1Fired && TelegraphAlpha >= 0.66f)
			{
				bLightningPreview1Fired = true;
				const FVector SkyOffset(FMath::FRandRange(-160.f, 160.f), FMath::FRandRange(-160.f, 160.f), 1800.f);
				ADuckVfxBurst::SpawnLightningArc(GetWorld(), Origin + SkyOffset, Origin + FVector(0.f, 0.f, 20.f), ZoneColor * 2.0f, 10.f, 0.18f, 6);
			}
			if (!bLightningPreview2Fired && TelegraphAlpha >= 0.84f)
			{
				bLightningPreview2Fired = true;
				const FVector SkyOffset(FMath::FRandRange(-120.f, 120.f), FMath::FRandRange(-120.f, 120.f), 1800.f);
				ADuckVfxBurst::SpawnLightningArc(GetWorld(), Origin + SkyOffset, Origin + FVector(0.f, 0.f, 20.f), FLinearColor(0.92f, 0.98f, 1.f, 1.f) * 2.4f, 13.f, 0.16f, 6);
			}
		}

		if (bHasDetonated && !bInClimax && bHasLingering)
		{
			PoolPulseTimer += DeltaTime;
			const FVector Origin = GetActorLocation();
			switch (EffectiveStyle)
			{
			case EDuckHazardVisualStyle::GravitySingularity:
				if (PoolPulseTimer >= 0.65f)
				{
					PoolPulseTimer -= 0.65f;
					ADuckVfxBurst::SpawnColoredNiagaraEffect(
						GetWorld(),
						TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void"),
						Origin + FVector(0.f, 0.f, 70.f),
						FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f),
						FVector(FMath::Clamp(Radius / 240.f, 0.8f, 1.7f)),
						ZoneColor,
						TEXT("/Game/Duck/VFX/NS_VoidImplosionBurst.NS_VoidImplosionBurst"));
				}
				break;

			case EDuckHazardVisualStyle::SporeCausticPool:
				if (PoolPulseTimer >= 1.1f)
				{
					PoolPulseTimer -= 1.1f;
					ADuckVfxBurst::SpawnColoredNiagaraEffect(
						GetWorld(),
						TEXT("/Game/Duck/VFX/NS_EnemyAura_Jade.NS_EnemyAura_Jade"),
						Origin + FVector(0.f, 0.f, 20.f),
						FRotator::ZeroRotator,
						FVector(0.72f),
						ZoneColor);
				}
				break;

			case EDuckHazardVisualStyle::HealingLotus:
				if (PoolPulseTimer >= 0.5f)
				{
					// One ring for every heal, so the rhythm can be seen
					PoolPulseTimer -= 0.5f;
					ADuckVfxBurst::SpawnBurst(GetWorld(), Origin + FVector(0.f, 0.f, 16.f), ZoneColor, 30.f, Radius * 0.95f, 0.45f, EDuckVfxShape::ShockwaveRing);
					ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"),
						Origin + FVector(0.f, 0.f, 60.f), FRotator::ZeroRotator, FVector(0.55f), ZoneColor);
				}
				break;

			case EDuckHazardVisualStyle::AcidPool:
				if (PoolPulseTimer >= 0.34f)
				{
					// A bubble bursts somewhere in the pool.
					PoolPulseTimer -= 0.34f;
					const FVector Out = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();
					ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"),
						Origin + Out * (FMath::FRandRange(0.1f, 0.7f) * Radius) + FVector(0.f, 0.f, 12.f), FRotator(90.f, 0.f, 0.f), FVector(0.5f), ZoneColor);
				}
				break;

			case EDuckHazardVisualStyle::BlazingMagmaPool:
			case EDuckHazardVisualStyle::SkyStrike:
				if (PoolPulseTimer >= 0.95f)
				{
					PoolPulseTimer -= 0.95f;
					const float RandAng = FMath::FRandRange(0.f, TWO_PI);
					const float RandDist = FMath::FRandRange(0.15f, 0.72f) * Radius;
					const FVector EmberLoc = Origin + FVector(FMath::Cos(RandAng) * RandDist, FMath::Sin(RandAng) * RandDist, 14.f);
					ADuckVfxBurst::SpawnColoredNiagaraEffect(
						GetWorld(),
						TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst"),
						EmberLoc,
						FRotator::ZeroRotator,
						FVector(0.52f),
						ZoneColor,
						TEXT("/Game/Duck/VFX/NS_EnemyAura_Magma.NS_EnemyAura_Magma"));
				}
				break;

			case EDuckHazardVisualStyle::FrostCrystalField:
				if (PoolPulseTimer >= 1.0f)
				{
					PoolPulseTimer -= 1.0f;
					ADuckVfxBurst::SpawnColoredNiagaraEffect(
						GetWorld(),
						TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst"),
						Origin + FVector(0.f, 0.f, 18.f),
						FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f),
						FVector(FMath::Clamp(Radius / 420.f, 0.45f, 0.95f)),
						ZoneColor);
				}
				break;

			case EDuckHazardVisualStyle::SkyLightningStrike:
				if (PoolPulseTimer >= 0.85f)
				{
					PoolPulseTimer -= 0.85f;
					const FVector ArcJitter(FMath::FRandRange(-Radius * 0.45f, Radius * 0.45f), FMath::FRandRange(-Radius * 0.45f, Radius * 0.45f), 0.f);
					ADuckVfxBurst::SpawnLightningArc(GetWorld(), Origin + ArcJitter + FVector(0.f, 0.f, 620.f), Origin + ArcJitter + FVector(0.f, 0.f, 16.f), ZoneColor * 1.8f, 8.f, 0.14f, 5);
					ADuckVfxBurst::SpawnColoredNiagaraEffect(
						GetWorld(),
						TEXT("/Game/Duck/VFX/NS_EnemyAura_Voltaic.NS_EnemyAura_Voltaic"),
						Origin + FVector(0.f, 0.f, 20.f),
						FRotator::ZeroRotator,
						FVector(0.65f),
						ZoneColor);
				}
				break;

			case EDuckHazardVisualStyle::VoidStarSeal:
				if (PoolPulseTimer >= 0.95f)
				{
					PoolPulseTimer -= 0.95f;
					ADuckVfxBurst::SpawnColoredNiagaraEffect(
						GetWorld(),
						TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void"),
						Origin + FVector(0.f, 0.f, 36.f),
						FRotator::ZeroRotator,
						FVector(0.75f),
						ZoneColor);
				}
				break;

			default:
				break;
			}
		}
	}

	// 3. Animate 3D VFX prop mesh
	if (!PropVfxMesh || !PropVfxMesh->GetStaticMesh()) return;

	constexpr float GroundBaseZ = -6.f;

	switch (EffectiveStyle)
	{
	case EDuckHazardVisualStyle::GravitySingularity:
	{
		PropVfxMesh->SetVisibility(true);
		const float BaseScale = FMath::Clamp(Radius / 195.f, 0.72f, 1.75f);
		float PopMult = 1.0f;
		if (Elapsed < 0.25f)
		{
			const float T = FMath::Clamp(Elapsed / 0.25f, 0.f, 1.f);
			PopMult = FMath::Lerp(0.08f, 1.0f, 1.f - FMath::Pow(1.f - T, 3.f)) + 0.16f * FMath::Sin(T * PI);
		}
		float CollapseAlpha = 0.f;
		if (bHasLingering && TimeRemaining < 0.35f)
		{
			CollapseAlpha = FMath::Clamp(1.f - (TimeRemaining / 0.35f), 0.f, 1.f);
		}
		const float CollapseScale = FMath::Lerp(1.0f, 0.45f, CollapseAlpha * CollapseAlpha);
		const float SpinSpeed = FMath::Lerp(115.f, 380.f, CollapseAlpha);
		PropSpinYaw += SpinSpeed * DeltaTime;
		const float Pitch = 14.f * FMath::Sin(Elapsed * 1.9f);
		const float Roll = 12.f * FMath::Cos(Elapsed * 1.5f);
		const float HoverZ = 10.f * FMath::Sin(Elapsed * 2.4f);

		PropVfxMesh->SetRelativeLocation(FVector(0.f, 0.f, HoverZ));
		PropVfxMesh->SetRelativeRotation(FRotator(Pitch, PropSpinYaw, Roll));
		PropVfxMesh->SetRelativeScale3D(FVector(BaseScale * PopMult * CollapseScale));
		UpdatePropMaterialParams(GroundFill, 1.0f, FMath::Lerp(1.65f, 4.2f, CollapseAlpha));
		break;
	}

	case EDuckHazardVisualStyle::HealingLotus:
	{
		// The flower grows out of the broken flask, turns slowly and closes again at the end.
		PropVfxMesh->SetVisibility(true);
		const float Open = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Elapsed / 0.45f, 0.f, 1.f), 3.f);
		const float Close = bHasLingering ? FMath::Clamp(TimeRemaining / 0.45f, 0.f, 1.f) : 1.f;
		const float Size = PropVfxMesh->GetStaticMesh() ? 0.42f * Radius / FMath::Max(1.f, PropVfxMesh->GetStaticMesh()->GetBounds().SphereRadius) : 1.f;
		PropSpinYaw += 26.f * DeltaTime;
		PropVfxMesh->SetRelativeLocation(FVector(0.f, 0.f, GroundBaseZ + 14.f + 7.f * FMath::Sin(Elapsed * 2.1f)));
		PropVfxMesh->SetRelativeRotation(FRotator(0.f, PropSpinYaw, 0.f));
		PropVfxMesh->SetRelativeScale3D(FVector(Size * FMath::Max(0.03f, Open * Close)));
		break;
	}

	case EDuckHazardVisualStyle::SporeCausticPool:
	{
		PropVfxMesh->SetVisibility(true);
		const float XYScale = FMath::Clamp(Radius / 106.f, 0.72f, 3.8f);
		const float BaseHeightScale = FMath::Clamp(Radius / 245.f, 0.70f, 1.40f);
		float ZMult = 1.0f;
		float XYMult = 1.0f;

		if (Elapsed < 0.38f)
		{
			const float T = FMath::Clamp(Elapsed / 0.38f, 0.f, 1.f);
			if (T < 0.65f)
			{
				const float S = T / 0.65f;
				ZMult = FMath::Lerp(0.02f, 1.18f, 1.f - FMath::Pow(1.f - S, 2.5f));
			}
			else
			{
				const float S = (T - 0.65f) / 0.35f;
				ZMult = FMath::Lerp(1.18f, 1.0f, FMath::SmoothStep(0.f, 1.f, S));
			}
		}
		else
		{
			ZMult = 1.0f + 0.06f * FMath::Sin(Elapsed * 3.2f);
		}

		if (bHasLingering && TimeRemaining < 0.45f)
		{
			const float WiltT = FMath::Clamp(TimeRemaining / 0.45f, 0.f, 1.f);
			ZMult = FMath::Lerp(0.05f, ZMult, WiltT * WiltT);
			XYMult = FMath::Lerp(0.84f, 1.0f, WiltT);
		}

		const float YawSway = PropBaseYaw + 3.5f * FMath::Sin(Elapsed * 1.8f);
		PropVfxMesh->SetRelativeLocation(FVector(0.f, 0.f, GroundBaseZ));
		PropVfxMesh->SetRelativeRotation(FRotator(0.f, YawSway, 0.f));
		PropVfxMesh->SetRelativeScale3D(FVector(XYScale * XYMult, XYScale * XYMult, BaseHeightScale * ZMult));
		UpdatePropMaterialParams(GroundFill, GroundFade, 2.8f + 0.8f * FMath::Sin(Elapsed * 4.0f));
		break;
	}

	case EDuckHazardVisualStyle::SkyStrike:
	{
		if (!bHasDetonated)
		{
			PropVfxMesh->SetVisibility(true);
			const float MeteorScale = FMath::Clamp(Radius / 135.f, 0.95f, 2.2f);
			const float FallZ = FMath::Lerp(1350.f, 20.f, FMath::Pow(TelegraphAlpha, 1.35f));
			const float StreakX = (1.f - TelegraphAlpha) * 280.f;
			PropTumblePitch += 280.f * DeltaTime;
			PropSpinYaw += 190.f * DeltaTime;
			PropVfxMesh->SetRelativeLocation(FVector(StreakX, 0.f, FallZ));
			PropVfxMesh->SetRelativeRotation(FRotator(PropTumblePitch, PropSpinYaw, PropTumblePitch * 0.45f));
			PropVfxMesh->SetRelativeScale3D(FVector(MeteorScale));
			UpdatePropMaterialParams(TelegraphAlpha, 1.0f, FMath::Lerp(2.4f, 4.8f, TelegraphAlpha));
		}
		else
		{
			PropVfxMesh->SetVisibility(false);
		}
		break;
	}

	case EDuckHazardVisualStyle::SkyLightningStrike:
	{
		if (!bHasDetonated)
		{
			PropVfxMesh->SetVisibility(false);
		}
		else
		{
			const float SpearTime = bInClimax ? ClimaxElapsed : FMath::Max(0.f, Elapsed - TelegraphDuration);
			constexpr float SpearFlashDuration = 0.38f;
			if (SpearTime < SpearFlashDuration)
			{
				PropVfxMesh->SetVisibility(true);
				const float FadeT = FMath::Clamp(1.f - (SpearTime / SpearFlashDuration), 0.f, 1.f);
				const float BaseXY = FMath::Clamp(Radius / 160.f, 0.85f, 2.2f);
				const float XY = BaseXY * FMath::Lerp(0.32f, 1.15f, FMath::Sqrt(FadeT));
				const float ZScale = 1.25f * FMath::Lerp(0.85f, 1.32f, FadeT);
				const float Jitter = (SpearTime < 0.14f) ? 6.f : 0.f;
				PropVfxMesh->SetRelativeLocation(FVector(
					Jitter > 0.f ? FMath::FRandRange(-Jitter, Jitter) : 0.f,
					Jitter > 0.f ? FMath::FRandRange(-Jitter, Jitter) : 0.f,
					GroundBaseZ));
				PropVfxMesh->SetRelativeRotation(FRotator(0.f, PropBaseYaw, 0.f));
				PropVfxMesh->SetRelativeScale3D(FVector(XY, XY, ZScale));
				UpdatePropMaterialParams(1.0f, FadeT, FMath::Lerp(2.2f, 8.8f, FadeT * FadeT));
			}
			else
			{
				PropVfxMesh->SetVisibility(false);
			}
		}
		break;
	}

	case EDuckHazardVisualStyle::GroundSpike:
	{
		PropVfxMesh->SetVisibility(true);
		const float XYScale = FMath::Clamp(Radius / 95.f, 0.8f, 3.2f);
		const float BaseHeightScale = FMath::Clamp(Radius / 185.f, 0.85f, 1.9f);
		float ZMult = 0.04f;
		float Jitter = 0.f;
		float Boost = 3.2f;

		if (!bHasDetonated)
		{
			ZMult = FMath::Lerp(0.04f, 0.14f, TelegraphAlpha);
			Jitter = (0.25f + 0.75f * TelegraphAlpha) * 4.f;
			Boost = FMath::Lerp(2.0f, 4.2f, TelegraphAlpha);
		}
		else if (bInClimax)
		{
			if (ClimaxElapsed < 0.09f)
			{
				const float T = ClimaxElapsed / 0.09f;
				ZMult = FMath::Lerp(0.14f, 1.25f, 1.f - FMath::Pow(1.f - T, 2.4f));
				Jitter = 3.5f;
				Boost = 6.5f;
			}
			else if (ClimaxElapsed < 0.25f)
			{
				ZMult = 1.25f;
				Jitter = 1.5f;
				Boost = 4.6f;
			}
			else
			{
				const float T = FMath::Clamp((ClimaxElapsed - 0.25f) / FMath::Max(0.01f, ClimaxVisualDuration - 0.25f), 0.f, 1.f);
				ZMult = FMath::Lerp(1.25f, 0.02f, T * T);
				Boost = FMath::Lerp(4.2f, 1.2f, T);
			}
		}
		else
		{
			const float PostTime = FMath::Max(0.f, Elapsed - TelegraphDuration);
			if (PostTime < 0.09f)
			{
				ZMult = FMath::Lerp(0.14f, 1.25f, PostTime / 0.09f);
				Boost = 6.0f;
			}
			else if (PostTime < 0.26f)
			{
				ZMult = FMath::Lerp(1.25f, 1.0f, (PostTime - 0.09f) / 0.17f);
			}
			else
			{
				ZMult = 1.0f;
			}
			if (bHasLingering && TimeRemaining < 0.35f)
			{
				ZMult = FMath::Lerp(0.02f, ZMult, FMath::Clamp(TimeRemaining / 0.35f, 0.f, 1.f));
			}
		}

		PropVfxMesh->SetRelativeLocation(FVector(
			Jitter > 0.f ? FMath::FRandRange(-Jitter, Jitter) : 0.f,
			Jitter > 0.f ? FMath::FRandRange(-Jitter, Jitter) : 0.f,
			GroundBaseZ));
		PropVfxMesh->SetRelativeRotation(FRotator(0.f, PropBaseYaw, 0.f));
		PropVfxMesh->SetRelativeScale3D(FVector(XYScale, XYScale, BaseHeightScale * ZMult));
		UpdatePropMaterialParams(GroundFill, GroundFade, Boost);
		break;
	}

	case EDuckHazardVisualStyle::FrostCrystalField:
	{
		PropVfxMesh->SetVisibility(true);
		const float XYScale = FMath::Clamp(Radius / 95.f, 0.8f, 3.4f);
		const float BaseHeightScale = FMath::Clamp(Radius / 185.f, 0.85f, 1.9f);
		float ZMult = 0.04f;
		float Boost = 3.4f;

		if (!bHasDetonated)
		{
			ZMult = FMath::Lerp(0.04f, 0.22f, TelegraphAlpha);
			Boost = FMath::Lerp(2.2f, 4.4f, TelegraphAlpha);
		}
		else if (bInClimax)
		{
			if (ClimaxElapsed < 0.09f)
			{
				const float T = ClimaxElapsed / 0.09f;
				ZMult = FMath::Lerp(0.22f, 1.25f, 1.f - FMath::Pow(1.f - T, 2.5f));
				Boost = 6.8f;
			}
			else if (ClimaxElapsed < 0.24f)
			{
				ZMult = 1.25f;
				Boost = 4.8f;
			}
			else
			{
				const float T = FMath::Clamp((ClimaxElapsed - 0.24f) / FMath::Max(0.01f, ClimaxVisualDuration - 0.24f), 0.f, 1.f);
				ZMult = FMath::Lerp(1.25f, 0.02f, T * T);
				Boost = FMath::Lerp(4.2f, 1.2f, T);
			}
		}
		else
		{
			const float PostTime = FMath::Max(0.f, Elapsed - TelegraphDuration);
			if (PostTime < 0.10f)
			{
				ZMult = FMath::Lerp(0.22f, 1.25f, PostTime / 0.10f);
				Boost = 6.2f;
			}
			else if (PostTime < 0.30f)
			{
				ZMult = FMath::Lerp(1.25f, 1.0f, (PostTime - 0.10f) / 0.20f);
			}
			else
			{
				ZMult = 1.0f + 0.04f * FMath::Sin(Elapsed * 4.2f);
			}
			if (bHasLingering && TimeRemaining < 0.45f)
			{
				ZMult = FMath::Lerp(0.02f, ZMult, FMath::Clamp(TimeRemaining / 0.45f, 0.f, 1.f));
			}
		}

		PropVfxMesh->SetRelativeLocation(FVector(0.f, 0.f, GroundBaseZ));
		PropVfxMesh->SetRelativeRotation(FRotator(0.f, PropBaseYaw, 0.f));
		PropVfxMesh->SetRelativeScale3D(FVector(XYScale, XYScale, BaseHeightScale * ZMult));
		UpdatePropMaterialParams(GroundFill, GroundFade, Boost);
		break;
	}

	case EDuckHazardVisualStyle::VoidStarSeal:
	{
		PropVfxMesh->SetVisibility(true);
		const float BaseScale = FMath::Clamp(Radius / 165.f, 0.85f, 2.2f);
		float SpireZ = 35.f;
		float ScaleMult = 1.0f;
		float PropFade = 1.0f;
		float Boost = 3.8f;

		if (!bHasDetonated)
		{
			SpireZ = FMath::Lerp(280.f, 35.f, FMath::Pow(TelegraphAlpha, 1.35f));
			PropSpinYaw += (90.f + 360.f * TelegraphAlpha) * DeltaTime;
			ScaleMult = FMath::Lerp(0.68f, 1.0f, TelegraphAlpha);
			Boost = FMath::Lerp(2.4f, 5.2f, TelegraphAlpha);
		}
		else if (bInClimax)
		{
			const float T = FMath::Clamp(ClimaxElapsed / ClimaxVisualDuration, 0.f, 1.f);
			SpireZ = FMath::Lerp(35.f, 0.f, FMath::Clamp(ClimaxElapsed / 0.07f, 0.f, 1.f));
			PropSpinYaw += 480.f * DeltaTime;
			if (ClimaxElapsed < 0.14f)
			{
				const float FlashT = ClimaxElapsed / 0.14f;
				ScaleMult = FMath::Lerp(1.0f, 1.24f, 1.f - FMath::Pow(1.f - FlashT, 2.f));
			}
			else
			{
				const float ShrinkT = FMath::Clamp((ClimaxElapsed - 0.14f) / FMath::Max(0.01f, ClimaxVisualDuration - 0.14f), 0.f, 1.f);
				ScaleMult = FMath::Lerp(1.24f, 0.03f, ShrinkT * ShrinkT);
			}
			PropFade = FMath::Clamp(1.f - T, 0.f, 1.f);
			Boost = FMath::Lerp(7.4f, 1.5f, T);
		}
		else
		{
			PropSpinYaw += 165.f * DeltaTime;
			SpireZ = 18.f + 12.f * FMath::Sin(Elapsed * 3.0f);
			PropFade = GroundFade;
			if (bHasLingering && TimeRemaining < 0.45f)
			{
				const float DissolveT = 1.f - FMath::Clamp(TimeRemaining / 0.45f, 0.f, 1.f);
				SpireZ += DissolveT * 110.f;
				ScaleMult = FMath::Lerp(1.0f, 0.03f, DissolveT * DissolveT);
			}
		}

		PropVfxMesh->SetRelativeLocation(FVector(0.f, 0.f, SpireZ));
		PropVfxMesh->SetRelativeRotation(FRotator(0.f, PropSpinYaw, 0.f));
		PropVfxMesh->SetRelativeScale3D(FVector(BaseScale * ScaleMult));
		UpdatePropMaterialParams(GroundFill, PropFade, Boost);
		break;
	}

	case EDuckHazardVisualStyle::BlazingMagmaPool:
	{
		// Keep the molten obsidian-crust & lava-river ground shader completely unobstructed.
		PropVfxMesh->SetVisibility(false);
		break;
	}

	default:
		PropVfxMesh->SetVisibility(false);
		break;
	}
}

void ADuckHazardZone::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	Elapsed += DeltaTime;
	const bool bSoftGroundZone = bFriendlyFrost;
	const EDuckHazardVisualStyle EffectiveStyle = ResolveEffectiveVisualStyle();

	if (bSoftGroundZone && OuterMID)
	{
		const float Lifetime = FMath::Max(TelegraphDuration + ActiveDuration, UE_SMALL_NUMBER);
		OuterMID->SetScalarParameterValue(TEXT("FrostAge"), FMath::Min(Elapsed / Lifetime, 1.f));
	}

	if (!bHasDetonated)
	{
		const float Alpha = TelegraphDuration > 0.f ? FMath::Clamp(Elapsed / TelegraphDuration, 0.f, 1.f) : 1.f;
		if (!bSoftGroundZone && GetNetMode() != NM_DedicatedServer)
		{
			UpdateAnimatedVisuals(DeltaTime, EffectiveStyle, Alpha);
		}

		if (Elapsed >= TelegraphDuration)
		{
			bHasDetonated = true;
			PoolPulseTimer = 0.f;
			const bool bInstantZone = ActiveDuration <= 0.05f;
			const bool bPlayClimax = bInstantZone && !bSoftGroundZone && StyleUsesClimaxWindow(EffectiveStyle);

			if (HasAuthority())
			{
				TriggerImpactDamage(DamageAmount, true);
				MulticastDetonateVfx(BlastSound, BlastVolume, BlastPitch);
				if (bInstantZone)
				{
					if (bPlayClimax)
					{
						bInClimax = true;
						ClimaxElapsed = 0.f;
						if (GetNetMode() == NM_DedicatedServer)
						{
							SetActorTickEnabled(false);
						}
						else
						{
							UpdateAnimatedVisuals(0.f, EffectiveStyle, 1.f);
						}
						SetLifeSpan(0.65f);
					}
					else
					{
						// Destroying right away would drop the multicast before it reaches joined players.
						SetActorHiddenInGame(true);
						SetActorTickEnabled(false);
						SetLifeSpan(0.6f);
					}
				}
			}
			else if (bInstantZone)
			{
				if (bPlayClimax)
				{
					bInClimax = true;
					ClimaxElapsed = 0.f;
					UpdateAnimatedVisuals(0.f, EffectiveStyle, 1.f);
				}
				else
				{
					if (TelegraphDisc) TelegraphDisc->SetVisibility(false);
					if (PropVfxMesh) PropVfxMesh->SetVisibility(false);
				}
			}
		}
	}
	else
	{
		if (bInClimax)
		{
			ClimaxElapsed += DeltaTime;
			if (GetNetMode() != NM_DedicatedServer)
			{
				UpdateAnimatedVisuals(DeltaTime, EffectiveStyle, 1.f);
				if (ClimaxElapsed >= ClimaxVisualDuration)
				{
					if (TelegraphDisc) TelegraphDisc->SetVisibility(false);
					if (PropVfxMesh) PropVfxMesh->SetVisibility(false);
					SetActorTickEnabled(false);
				}
			}
			return;
		}

		if (GetNetMode() != NM_DedicatedServer && ActiveDuration > 0.05f && !bSoftGroundZone)
		{
			UpdateAnimatedVisuals(DeltaTime, EffectiveStyle, 1.f);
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
					const bool bFirst = bInitialDetonation && (AllyFirstHeal > 0.f || AllyFirstShield > 0.f);
					AllyASC->ReceiveSupport(GetInstigator(), bFirst ? AllyFirstHeal : AllyHealPerTick, bFirst ? AllyFirstShield : AllyShieldPerTick);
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
		const bool bIsEnemy = Actor->IsA<ADuckEnemyCharacter>();
		if ((bIsPlayer && !bDamagesPlayers) || (bIsEnemy && !bDamagesEnemies) || (!bIsPlayer && !bIsEnemy))
		{
			continue;
		}
		if (!bInitialDetonation && bIsPlayer && ActiveDuration > 0.05f &&
			FMath::Abs(Actor->GetActorLocation().Z - GetActorLocation().Z) > 165.f)
		{
			continue;
		}
		if (const auto* Enemy = bGroundedOnly ? Cast<ADuckEnemyCharacter>(Actor) : nullptr; Enemy && Enemy->IsAirborne())
		{
			continue;
		}

		HitSet.Add(Actor);

		UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor));

		// A healing bloom only slows them.
		if (SourceASC && Amount > 0.f)
		{
			SourceASC->ApplyDamageToTarget(Actor, bAttackPowerDamage ? 0.f : Amount, bAttackPowerDamage ? Amount : 0.f, ElementTag,
				Proc.Coefficient, this, nullptr, &Proc.Chain);
		}
		else if (TargetASC && Amount > 0.f)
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

		if (bApplyChillSlow && TargetASC)
		{
			TargetASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
			TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, ChillDuration * UDuckRelicComponent::GetDurationScale(GetInstigator()), ChillSpeedMultiplier);
		}
	}
}

void ADuckHazardZone::MulticastDetonateVfx_Implementation(FName Sound, float Volume, float Pitch)
{
	if (GetNetMode() == NM_DedicatedServer || !GetWorld()) return;
	const FVector ImpactLoc = GetActorLocation() + FVector(0.f, 0.f, 10.f);
	if (!Sound.IsNone())
	{
		UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), Sound.ToString(), ImpactLoc, Volume, Pitch);
	}
	// Friendly frost blooms softly without loud meteor detonation spam.
	if (bFriendlyFrost) return;

	const EDuckHazardVisualStyle EffectiveStyle = ResolveEffectiveVisualStyle();

	// Keep remote clients frame-synced with server detonation for 3D prop eruption / vanish animations
	if (!HasAuthority() && !bHasDetonated)
	{
		bHasDetonated = true;
		Elapsed = FMath::Max(Elapsed, TelegraphDuration);
		PoolPulseTimer = 0.f;
		if (ActiveDuration <= 0.05f)
		{
			if (StyleUsesClimaxWindow(EffectiveStyle))
			{
				bInClimax = true;
				ClimaxElapsed = 0.f;
				UpdateAnimatedVisuals(0.f, EffectiveStyle, 1.f);
			}
			else
			{
				if (TelegraphDisc) TelegraphDisc->SetVisibility(false);
				if (PropVfxMesh) PropVfxMesh->SetVisibility(false);
			}
		}
		else
		{
			UpdateAnimatedVisuals(0.f, EffectiveStyle, 1.f);
		}
	}

	switch (EffectiveStyle)
	{
	case EDuckHazardVisualStyle::GravitySingularity:
	{
		// Inward cosmic singularity opening pulse
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_VoidImplosionBurst.NS_VoidImplosionBurst"),
			ImpactLoc + FVector(0.f, 0.f, 55.f),
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 320.f, 0.75f, 1.45f)),
			ZoneColor,
			TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void"));
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, Radius * 0.95f, 38.f, 0.34f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckHazardVisualStyle::SporeCausticPool:
	{
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_EnemyAura_Jade.NS_EnemyAura_Jade"),
			ImpactLoc + FVector(0.f, 0.f, 14.f),
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 240.f, 0.8f, 1.6f)),
			ZoneColor);
		break;
	}
	case EDuckHazardVisualStyle::HealingLotus:
	{
		ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst"),
			ImpactLoc + FVector(0.f, 0.f, 20.f), FRotator::ZeroRotator, FVector(0.8f), SecondaryZoneColor);
		ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"),
			ImpactLoc + FVector(0.f, 0.f, 40.f), FRotator::ZeroRotator, FVector(1.2f), ZoneColor);
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 24.f, Radius * 1.05f, 0.4f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckHazardVisualStyle::SkyStrike:
	{
		const FVector SkyOrigin = ImpactLoc + FVector(420.f, 0.f, 2200.f);
		ADuckVfxBurst::SpawnBeam(GetWorld(), SkyOrigin, ImpactLoc, ZoneColor * 2.6f, FMath::Clamp(Radius * 0.36f, 44.f, 140.f), 0.36f);
		ADuckVfxBurst::SpawnBeam(GetWorld(), SkyOrigin, ImpactLoc, FLinearColor(1.f, 0.96f, 0.84f) * 2.4f, FMath::Clamp(Radius * 0.14f, 18.f, 48.f), 0.24f);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), ImpactLoc);
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst"),
			ImpactLoc,
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 240.f, 0.85f, 1.65f)),
			ZoneColor,
			TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"));
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 24.f, Radius * 1.15f, 0.40f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckHazardVisualStyle::SkyLightningStrike:
	{
		const FVector SkyOrigin = ImpactLoc + FVector(0.f, 0.f, 2200.f);
		ADuckVfxBurst::SpawnLightningArc(GetWorld(), SkyOrigin, ImpactLoc, ZoneColor * 2.6f, FMath::Clamp(Radius * 0.14f, 22.f, 46.f), 0.32f, 7);
		ADuckVfxBurst::SpawnLightningArc(GetWorld(), SkyOrigin, ImpactLoc, FLinearColor(0.94f, 0.98f, 1.f) * 2.8f, FMath::Clamp(Radius * 0.06f, 10.f, 20.f), 0.22f, 7);
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst"),
			ImpactLoc,
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 220.f, 0.95f, 1.85f)),
			ZoneColor,
			TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"));
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 24.f, Radius * 1.12f, 0.36f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckHazardVisualStyle::FrostCrystalField:
	{
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 26.f, Radius * 1.06f, 0.34f, EDuckVfxShape::ImpactWave);
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst"),
			ImpactLoc,
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 210.f, 0.9f, 1.75f)),
			ZoneColor,
			TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"));
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 24.f, Radius * 1.10f, 0.36f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckHazardVisualStyle::VoidStarSeal:
	{
		ADuckVfxBurst::SpawnBeam(GetWorld(), ImpactLoc + FVector(0.f, 0.f, 1200.f), ImpactLoc, ZoneColor * 2.4f, FMath::Clamp(Radius * 0.28f, 34.f, 96.f), 0.32f);
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_VoidImplosionBurst.NS_VoidImplosionBurst"),
			ImpactLoc + FVector(0.f, 0.f, 20.f),
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 230.f, 0.85f, 1.65f)),
			ZoneColor,
			TEXT("/Game/Duck/VFX/NS_ArcaneBoltBurst.NS_ArcaneBoltBurst"));
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 22.f, Radius * 1.10f, 0.36f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckHazardVisualStyle::AcidPool:
	{
		// A wet splash: drops fly out low, no fire
		ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst"),
			ImpactLoc + FVector(0.f, 0.f, 18.f), FRotator::ZeroRotator, FVector(1.1f), ZoneColor);
		for (int32 I = 0; I < 6; ++I)
		{
			const FVector Out = FRotator(0.f, I * 60.f + FMath::FRandRange(-20.f, 20.f), 0.f).Vector();
			ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"),
				ImpactLoc + Out * (Radius * FMath::FRandRange(0.35f, 0.8f)), Out.Rotation(), FVector(0.8f), ZoneColor);
		}
		break;
	}
	case EDuckHazardVisualStyle::BlazingMagmaPool:
	{
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst"),
			ImpactLoc,
			FRotator::ZeroRotator,
			FVector(FMath::Clamp(Radius / 220.f, 0.85f, 1.65f)),
			ZoneColor,
			TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"));
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 24.f, Radius * 1.08f, 0.36f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	case EDuckHazardVisualStyle::GroundSpike:
	default:
	{
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 26.f, Radius * 1.08f, 0.34f, EDuckVfxShape::ImpactWave);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"), ImpactLoc);
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLoc, ZoneColor, 24.f, Radius * 1.08f, 0.36f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	}
}

void ADuckHazardZone::MulticastFinalImplosionVfx_Implementation()
{
	if (GetNetMode() == NM_DedicatedServer || !GetWorld()) return;
	if (TelegraphDisc) TelegraphDisc->SetVisibility(false);
	if (PropVfxMesh) PropVfxMesh->SetVisibility(false);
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
