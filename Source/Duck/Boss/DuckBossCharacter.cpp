#include "Boss/DuckBossCharacter.h"
#include "Core/DuckCampaign.h"
#include "Boss/DuckBossPylon.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameState.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckProgression.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckWorldBuilder.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

namespace DuckBoss
{
	constexpr float QuakeRadius = 1650.f;
	constexpr float CalderaReach = 655.f;
	constexpr float FloorOffset = 140.f;

	EDuckBossForm FormForStage(int32 Stage)
	{
		static constexpr EDuckBossForm Campaign[] = {
			EDuckBossForm::PrismWarden, EDuckBossForm::GlacierRook, EDuckBossForm::Eclipse,
			EDuckBossForm::Caldera, EDuckBossForm::Malcor
		};
		return Campaign[DuckCampaign::Stage(Stage) - 1];
	}

	EDuckVfxGroundTheme GroundThemeForForm(EDuckBossForm BossForm)
	{
		switch (BossForm)
		{
		case EDuckBossForm::GlacierRook: return EDuckVfxGroundTheme::Frost;
		case EDuckBossForm::Eclipse:     return EDuckVfxGroundTheme::Void;
		case EDuckBossForm::Caldera:     return EDuckVfxGroundTheme::Seismic;
		case EDuckBossForm::Malcor:      return EDuckVfxGroundTheme::Lightning;
		case EDuckBossForm::PrismWarden:
		default:                         return EDuckVfxGroundTheme::Solar;
		}
	}

	EDuckHazardVisualStyle RefineBossHazardStyle(
		EDuckBossForm BossForm,
		EDuckHazardVisualStyle RequestedStyle,
		FGameplayTag Element,
		float ActiveDuration)
	{
		EDuckHazardVisualStyle Resolved = RequestedStyle;
		switch (BossForm)
		{
		case EDuckBossForm::GlacierRook:
			if (Resolved == EDuckHazardVisualStyle::GroundSpike ||
				Resolved == EDuckHazardVisualStyle::LingeringPool ||
				Resolved == EDuckHazardVisualStyle::Standard ||
				Resolved == EDuckHazardVisualStyle::SkyStrike)
			{
				Resolved = EDuckHazardVisualStyle::FrostCrystalField;
			}
			break;

		case EDuckBossForm::Eclipse:
			if (Resolved == EDuckHazardVisualStyle::GroundSpike ||
				Resolved == EDuckHazardVisualStyle::LingeringPool ||
				Resolved == EDuckHazardVisualStyle::SkyStrike ||
				Resolved == EDuckHazardVisualStyle::Standard)
			{
				Resolved = EDuckHazardVisualStyle::VoidStarSeal;
			}
			break;

		case EDuckBossForm::Caldera:
			if (Resolved == EDuckHazardVisualStyle::LingeringPool)
			{
				Resolved = EDuckHazardVisualStyle::BlazingMagmaPool;
			}
			else if (Resolved == EDuckHazardVisualStyle::Standard)
			{
				Resolved = ActiveDuration > 0.3f
					? EDuckHazardVisualStyle::BlazingMagmaPool
					: EDuckHazardVisualStyle::GroundSpike;
			}
			break;

		case EDuckBossForm::Malcor:
			if (Resolved == EDuckHazardVisualStyle::SkyStrike ||
				Resolved == EDuckHazardVisualStyle::LingeringPool ||
				Resolved == EDuckHazardVisualStyle::Standard)
			{
				Resolved = (Element == DuckTags::Damage_Arcane)
					? EDuckHazardVisualStyle::VoidStarSeal
					: EDuckHazardVisualStyle::SkyLightningStrike;
			}
			else if (Resolved == EDuckHazardVisualStyle::GroundSpike)
			{
				Resolved = EDuckHazardVisualStyle::VoidStarSeal;
			}
			break;

		case EDuckBossForm::PrismWarden:
			if (Resolved == EDuckHazardVisualStyle::LingeringPool)
			{
				Resolved = EDuckHazardVisualStyle::VoidStarSeal;
			}
			else if (Resolved == EDuckHazardVisualStyle::Standard)
			{
				Resolved = EDuckHazardVisualStyle::GroundSpike;
			}
			break;

		default:
			break;
		}
		return Resolved;
	}
}

FString ADuckBossCharacter::GetStageBossTitle(int32 StageIndex)
{
	const TCHAR* DefaultTitle;
	switch (DuckBoss::FormForStage(StageIndex))
	{
	case EDuckBossForm::GlacierRook: DefaultTitle = TEXT("THE GLACIER ROOK"); break;
	case EDuckBossForm::Malcor: DefaultTitle = TEXT("MALCOR, THE CROW KING"); break;
	case EDuckBossForm::Eclipse: DefaultTitle = TEXT("VEIL OF THE ECLIPSE"); break;
	case EDuckBossForm::Caldera: DefaultTitle = TEXT("THE CALDERA KING"); break;
	default: DefaultTitle = TEXT("THE PRISM WARDEN"); break;
	}
	return DuckBalance::BossText(StageIndex, TEXT("DisplayName"), DefaultTitle);
}

FString ADuckBossCharacter::GetStageBossHint(int32 StageIndex)
{
	const TCHAR* DefaultHint;
	switch (DuckBoss::FormForStage(StageIndex))
	{
	case EDuckBossForm::GlacierRook: DefaultHint = TEXT("Dodge through the gap in the freezing front"); break;
	case EDuckBossForm::Malcor: DefaultHint = TEXT("Dash past the lightning ring before the center strikes"); break;
	case EDuckBossForm::Eclipse: DefaultHint = TEXT("Follow the blink and escape the star seals"); break;
	case EDuckBossForm::Caldera: DefaultHint = TEXT("Jump the quake or climb to high ground"); break;
	default: DefaultHint = TEXT("Shelter behind ruins and shatter the pylons"); break;
	}
	return DuckBalance::BossText(StageIndex, TEXT("Description"), DefaultHint);
}

bool ADuckBossCharacter::IsHeavyPunisher() const
{
	return Form == EDuckBossForm::PrismWarden || Form == EDuckBossForm::GlacierRook || Form == EDuckBossForm::Caldera;
}

bool ADuckBossCharacter::IsFastSkirmisher() const
{
	return Form == EDuckBossForm::Eclipse || Form == EDuckBossForm::Malcor;
}

FGameplayTag ADuckBossCharacter::GetBossElementTag() const
{
	switch (Form)
	{
	case EDuckBossForm::GlacierRook: return DuckTags::Damage_Frost;
	case EDuckBossForm::Caldera: return DuckTags::Damage_Fire;
	case EDuckBossForm::Malcor: return DuckTags::Damage_Lightning;
	default: return DuckTags::Damage_Arcane;
	}
}

FLinearColor ADuckBossCharacter::GetSpellColor() const
{
	switch (Form)
	{
	case EDuckBossForm::GlacierRook: return FLinearColor(.42f, .95f, 1.f);
	case EDuckBossForm::Malcor: return FLinearColor(.98f, .58f, .06f);
	case EDuckBossForm::Eclipse: return FLinearColor(.67f, .13f, 1.f);
	case EDuckBossForm::Caldera: return FLinearColor(1.f, .17f, .025f);
	default: return FLinearColor(.09f, .82f, 1.f);
	}
}

float ADuckBossCharacter::GetRayWindup() const
{
	switch (Form)
	{
	case EDuckBossForm::Malcor: return 0.62f - 0.04f * (BossPhase - 1);
	case EDuckBossForm::Eclipse: return 0.66f - 0.04f * (BossPhase - 1);
	case EDuckBossForm::GlacierRook: return 0.80f - 0.05f * (BossPhase - 1);
	default: return 0.85f - 0.05f * (BossPhase - 1);
	}
}

ADuckBossCharacter::ADuckBossCharacter()
{
	bIsBoss = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	DisplayTitle = TEXT("THE PRISM WARDEN");

	BarrierDomeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BarrierDomeMesh"));
	BarrierDomeMesh->SetupAttachment(RootComponent);
	BarrierDomeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BarrierDomeMesh->SetRelativeScale3D(FVector(3.4f));
	BarrierDomeMesh->SetVisibility(false);
	BarrierDomeMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		BarrierDomeMesh->SetStaticMesh(SphereMesh.Object);
	}
}

void ADuckBossCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckBossCharacter, Form);
	DOREPLIFETIME(ADuckBossCharacter, Move);
	DOREPLIFETIME(ADuckBossCharacter, GimmickState);
	DOREPLIFETIME(ADuckBossCharacter, BossPhase);
	DOREPLIFETIME(ADuckBossCharacter, RemainingActivePylons);
}

void ADuckBossCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority()) OnRep_Form();
	OnRep_GimmickState();

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BaseMat && BarrierDomeMesh)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			const FLinearColor ShieldCol(0.20f, 0.92f, 1.0f, 1.f);
			MID->SetVectorParameterValue(TEXT("ShieldColor"), ShieldCol);
			MID->SetScalarParameterValue(TEXT("OpacityScale"), 0.85f);
			MID->SetScalarParameterValue(TEXT("PulseSpeed"), 2.6f);
			MID->SetScalarParameterValue(TEXT("RimPower"), 2.6f);
			// Fallback parameters in case M_DuckEmissive / BasicShapeMaterial was loaded
			MID->SetVectorParameterValue(TEXT("Color"), ShieldCol);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), ShieldCol * 2.2f);
			MID->SetScalarParameterValue(TEXT("Opacity"), 0.28f);
			BarrierDomeMesh->SetMaterial(0, MID);
		}
	}
}

void ADuckBossCharacter::OnRep_Form()
{
	ClearArticulatedParts();
	SetStylizedColors(FLinearColor(.14f, .08f, .19f), GetSpellColor());
	switch (Form)
	{
	case EDuckBossForm::GlacierRook:
	{
		SetActorScale3D(FVector(2.45f));
		LocomotionGait = EDuckLocomotionGait::BehemothStomp;
		constexpr float RookMeshScale = 0.56f;
		const bool bHasCustomRook = TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossGlacierRook.SM_BossGlacierRook"), RookMeshScale);
		if (!bHasCustomRook)
		{
			TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_EnemyTengu.SM_EnemyTengu"), 1.f);
		}
		if (!bHasCustomRook || !SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_Rook_ShieldL.SM_Rook_ShieldL"),
			FVector(62.f, -102.f, 162.f) * RookMeshScale, FRotator::ZeroRotator, RookMeshScale))
		{
			SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_Sentinel_ShieldL.SM_Sentinel_ShieldL"),
				FVector(44.f, -72.f, 118.f), FRotator::ZeroRotator, 0.96f);
		}
		if (!bHasCustomRook || !SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_Rook_ShieldR.SM_Rook_ShieldR"),
			FVector(62.f, 102.f, 162.f) * RookMeshScale, FRotator::ZeroRotator, RookMeshScale))
		{
			SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_Sentinel_ShieldR.SM_Sentinel_ShieldR"),
				FVector(44.f, 72.f, 118.f), FRotator::ZeroRotator, 0.96f);
		}
		break;
	}
	case EDuckBossForm::Malcor:
	{
		SetActorScale3D(FVector(2.20f));
		LocomotionGait = EDuckLocomotionGait::TenguSkim;
		constexpr float MalcorMeshScale = 0.63f;
		const bool bHasCustomMalcor = TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossMalcor.SM_BossMalcor"), MalcorMeshScale);
		if (!bHasCustomMalcor)
		{
			TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_EnemyTengu.SM_EnemyTengu"), 1.f);
		}
		if (!bHasCustomMalcor || !SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Malcor_WingL.SM_Malcor_WingL"),
			FVector(-20.f, -32.f, 224.f) * MalcorMeshScale, FRotator::ZeroRotator, MalcorMeshScale))
		{
			SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Tengu_WingL.SM_Tengu_WingL"),
				FVector(-18.f, -28.f, 138.f), FRotator::ZeroRotator, 1.28f);
		}
		if (!bHasCustomMalcor || !SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Malcor_WingR.SM_Malcor_WingR"),
			FVector(-20.f, 32.f, 224.f) * MalcorMeshScale, FRotator::ZeroRotator, MalcorMeshScale))
		{
			SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Tengu_WingR.SM_Tengu_WingR"),
				FVector(-18.f, 28.f, 138.f), FRotator::ZeroRotator, 1.28f);
		}
		if (!bHasCustomMalcor)
		{
			SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_EliteHaloCrown.SM_EliteHaloCrown"),
				FVector(0.f, 0.f, 216.f), FRotator::ZeroRotator, 1.4f);
		}
		SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_PortalRuneRing.SM_PortalRuneRing"),
			FVector(-76.f, 0.f, 142.f), FRotator::ZeroRotator, 0.68f);
		break;
	}
	case EDuckBossForm::PrismWarden:
		SetActorScale3D(FVector(2.35f));
		LocomotionGait = EDuckLocomotionGait::BehemothStomp;
		TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossDuck.SM_BossDuck"), .55f);
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_PortalRuneRing.SM_PortalRuneRing"),
			FVector(-70, 0, 124), FRotator::ZeroRotator, .59f);
		break;
	case EDuckBossForm::Eclipse:
		SetActorScale3D(FVector(1.32f));
		LocomotionGait = EDuckLocomotionGait::OracleLevitate;
		TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossEclipse.SM_BossEclipse"), .76f);
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Weaver_RingOuter.SM_Weaver_RingOuter"),
			FVector(-10, 0, 118), FRotator::ZeroRotator, 1.08f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Weaver_RingInner.SM_Weaver_RingInner"),
			FVector(-10, 0, 118), FRotator::ZeroRotator, 1.22f);
		for (UStaticMeshComponent* Jewel : {AnimPartL2.Get(), AnimPartR2.Get()})
		{
			SetArticulatedPartMesh(Jewel, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt"),
				FVector(0, 0, 120), FRotator(90, 0, 0), .81f);
		}
		break;
	case EDuckBossForm::Caldera:
		SetActorScale3D(FVector(2.75f));
		LocomotionGait = EDuckLocomotionGait::BehemothStomp;
		TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossCaldera.SM_BossCaldera"), .364f);
		SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_Caldera_Fist.SM_Caldera_Fist"),
			FVector(0, -148, 287) * .364f, FRotator::ZeroRotator, .364f);
		SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_Caldera_Fist.SM_Caldera_Fist"),
			FVector(0, 148, 287) * .364f, FRotator::ZeroRotator, .364f);
		break;
	}
}

void ADuckBossCharacter::AnimateRegalia(float DeltaTime)
{
	if (Form == EDuckBossForm::Eclipse)
	{
		const bool bFastOrbit = Move == EDuckBossMove::Moonstep || Move == EDuckBossMove::EclipseVolley ||
			Move == EDuckBossMove::AstralCollapse || Move == EDuckBossMove::Sweep;
		OrbitAngle = FMath::Fmod(OrbitAngle + DeltaTime * (bFastOrbit ? 6.5f : 2.1f), 2.f * PI);
		const FVector Offset(149.f * FMath::Cos(OrbitAngle), 149.f * FMath::Sin(OrbitAngle),
			42.f * FMath::Cos(2.f * OrbitAngle));
		if (AnimPartL2 && bHasPartL2) AnimPartL2->SetRelativeLocation(FVector(0, 0, 115) + Offset);
		if (AnimPartR2 && bHasPartR2) AnimPartR2->SetRelativeLocation(FVector(0, 0, 115) - Offset);
	}
	else if (Form == EDuckBossForm::Caldera)
	{
		const bool bRaised = Move == EDuckBossMove::Airborne || Move == EDuckBossMove::Quake ||
			Move == EDuckBossMove::MagmaFissures || Move == EDuckBossMove::MeteorShower || Move == EDuckBossMove::Sweep;
		FistLift = FMath::FInterpTo(FistLift, bRaised ? 1.f : 0.f, DeltaTime, bRaised ? 5.5f : 24.f);
		const float Swing = 23.f * FMath::Sin(WalkBobPhase) * SmoothedMoveAlpha * (1.f - FistLift);
		if (AnimPartL2 && bHasPartL2) AnimPartL2->SetRelativeRotation(FRotator(16.f + 113.f * FistLift + Swing, -19.f, 0.f));
		if (AnimPartR2 && bHasPartR2) AnimPartR2->SetRelativeRotation(FRotator(16.f + 113.f * FistLift - Swing, 19.f, 0.f));
	}
	else if (Form == EDuckBossForm::GlacierRook)
	{
		const bool bThrust = Move == EDuckBossMove::Rush;
		const bool bRaise = Move == EDuckBossMove::Sweep || Move == EDuckBossMove::RushImpact ||
			Move == EDuckBossMove::GroundSpikes || Move == EDuckBossMove::BlizzardZones || Move == EDuckBossMove::IceFront;
		RegaliaPoseAlpha = FMath::FInterpTo(RegaliaPoseAlpha, bThrust ? 1.f : 0.f, DeltaTime, 14.f);
		RegaliaAltAlpha = FMath::FInterpTo(RegaliaAltAlpha, bRaise ? 1.f : 0.f, DeltaTime, 9.f);
		const float WalkSway = 10.f * FMath::Sin(WalkBobPhase) * SmoothedMoveAlpha * (1.f - FMath::Max(RegaliaPoseAlpha, RegaliaAltAlpha));
		if (AnimPartL2 && bHasPartL2)
		{
			const FVector Loc = PartL2Offset + FVector(46.f * RegaliaPoseAlpha - 12.f * RegaliaAltAlpha,
				28.f * RegaliaPoseAlpha - 18.f * RegaliaAltAlpha,
				48.f * RegaliaAltAlpha - 6.f * RegaliaPoseAlpha);
			const FRotator Rot = PartL2RestRot + FRotator(42.f * RegaliaAltAlpha + WalkSway,
				30.f * RegaliaPoseAlpha - 14.f * RegaliaAltAlpha,
				-16.f * RegaliaAltAlpha);
			AnimPartL2->SetRelativeLocation(Loc);
			AnimPartL2->SetRelativeRotation(Rot);
		}
		if (AnimPartR2 && bHasPartR2)
		{
			const FVector Loc = PartR2Offset + FVector(46.f * RegaliaPoseAlpha - 12.f * RegaliaAltAlpha,
				-28.f * RegaliaPoseAlpha + 18.f * RegaliaAltAlpha,
				48.f * RegaliaAltAlpha - 6.f * RegaliaPoseAlpha);
			const FRotator Rot = PartR2RestRot + FRotator(42.f * RegaliaAltAlpha - WalkSway,
				-30.f * RegaliaPoseAlpha + 14.f * RegaliaAltAlpha,
				16.f * RegaliaAltAlpha);
			AnimPartR2->SetRelativeLocation(Loc);
			AnimPartR2->SetRelativeRotation(Rot);
		}
	}
	else if (Form == EDuckBossForm::Malcor)
	{
		const bool bDive = Move == EDuckBossMove::Rush;
		const bool bCast = Move == EDuckBossMove::Nightfall || Move == EDuckBossMove::FeatherBarrage ||
			Move == EDuckBossMove::CrowRifts || Move == EDuckBossMove::SovereignGale ||
			Move == EDuckBossMove::PrismRays || Move == EDuckBossMove::Sweep;
		RegaliaPoseAlpha = FMath::FInterpTo(RegaliaPoseAlpha, bDive ? 1.f : 0.f, DeltaTime, 12.f);
		RegaliaAltAlpha = FMath::FInterpTo(RegaliaAltAlpha, bCast ? 1.f : 0.f, DeltaTime, 8.f);

		if (AnimPartL1 && bHasPartL1)
		{
			FRotator Rot = AnimPartL1->GetRelativeRotation();
			Rot.Yaw += -52.f * RegaliaPoseAlpha + 18.f * RegaliaAltAlpha;
			Rot.Roll += -28.f * RegaliaPoseAlpha + 38.f * RegaliaAltAlpha;
			Rot.Pitch += 22.f * RegaliaAltAlpha - 14.f * RegaliaPoseAlpha;
			AnimPartL1->SetRelativeRotation(Rot);
		}
		if (AnimPartR1 && bHasPartR1)
		{
			FRotator Rot = AnimPartR1->GetRelativeRotation();
			Rot.Yaw += 52.f * RegaliaPoseAlpha - 18.f * RegaliaAltAlpha;
			Rot.Roll += 28.f * RegaliaPoseAlpha - 38.f * RegaliaAltAlpha;
			Rot.Pitch += 22.f * RegaliaAltAlpha - 14.f * RegaliaPoseAlpha;
			AnimPartR1->SetRelativeRotation(Rot);
		}
		if (AnimPartR2 && bHasPartR2)
		{
			const float HaloSpeed = (bCast || bDive || BossPhase >= 3) ? 230.f : 58.f;
			HaloRoll = FMath::Fmod(HaloRoll + DeltaTime * HaloSpeed, 360.f);
			AnimPartR2->SetRelativeRotation(FRotator(0.f, 0.f, HaloRoll));
		}
	}
}

void ADuckBossCharacter::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter, const TArray<ADuckBossPylon*>& InPylons)
{
	if (!HasAuthority() || !AttributeSet) return;

	ArenaCenter = InArenaCenter;
	Form = DuckBoss::FormForStage(StageIndex);
	OnRep_Form();
	Move = EDuckBossMove::Pursue;
	MoveTimer = 1.0f;
	MoveSubStep = 0;
	MoveSubStepsTotal = 0;
	CounterCooldown = 1.2f;
	AttackIndex = 0;

	const double FloorZ = ArenaCenter.Z - DuckBoss::FloorOffset;
	SetActorLocation(FVector(GetActorLocation().X, GetActorLocation().Y,
		FloorZ + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
	MulticastSpawnVfx(GetCharacterMovement()->GetActorFeetLocation(), GetSpellColor(), 80.f, 650.f, .72f, EDuckVfxShape::ShockwaveRing);
	ArenaPylons.Empty();
	for (ADuckBossPylon* P : InPylons)
	{
		if (P)
		{
			ArenaPylons.Add(P);
			P->OnPylonDestroyed.RemoveAll(this);
			P->OnPylonDestroyed.AddUObject(this, &ADuckBossCharacter::HandlePylonShattered);
			P->DeactivatePylon();
		}
	}

	float DefaultHP = 1580.f;
	float DefaultAP = 28.f;
	float DefaultSpeed = 580.f;
	switch (Form)
	{
	case EDuckBossForm::GlacierRook: DefaultHP = 1780.f; DefaultAP = 30.f; DefaultSpeed = 560.f; break;
	case EDuckBossForm::Eclipse:     DefaultHP = 1760.f; DefaultAP = 30.f; DefaultSpeed = 840.f; break;
	case EDuckBossForm::Caldera:     DefaultHP = 2320.f; DefaultAP = 34.f; DefaultSpeed = 540.f; break;
	case EDuckBossForm::Malcor:      DefaultHP = 2680.f; DefaultAP = 36.f; DefaultSpeed = 900.f; break;
	default:                         DefaultHP = 1580.f; DefaultAP = 28.f; DefaultSpeed = 580.f; break;
	}

	const float SafeThreat = FMath::Max(1.f, ThreatLevel);
	const int32 PartySize = DuckParty::Size(GetWorld());
	BossHealthScale = DuckScaling::ComputeBossHealthMult(SafeThreat, PartySize) * DuckParty::BossHealthMult(PartySize);
	const float BaseHP = DuckBalance::BossValue(StageIndex, TEXT("BaseHealth"), DefaultHP);
	const float MaxHP = FMath::RoundToFloat(BaseHP * BossHealthScale);
	AttributeSet->InitMaxHealth(MaxHP);
	AttributeSet->InitHealth(MaxHP);
	const float BaseAttack = DuckBalance::BossValue(StageIndex, TEXT("BaseAttackPower"), DefaultAP);
	AttributeSet->InitAttackPower(BaseAttack * DuckScaling::ComputeBossDamageMult(SafeThreat, PartySize) * DuckParty::BossDamageMult(PartySize));
	const float Speed = FMath::RoundToFloat(DuckBalance::BossValue(StageIndex, TEXT("MoveSpeed"), DefaultSpeed) * DuckScaling::ComputeBossMoveSpeedMult(SafeThreat));
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute(), Speed);
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (Form == EDuckBossForm::Caldera)
	{
		GetCharacterMovement()->GravityScale = 4.8f;
		GetCharacterMovement()->AirControl = 0.f;
	}

	DisplayTitle = FString::Printf(TEXT("%s — STAGE %d"), *GetStageBossTitle(StageIndex), StageIndex);
	BossPhase = 1;
	GimmickState = EDuckBossGimmickState::ActiveCombat;
	bTriggeredPhase2 = false;
	bTriggeredPhase3 = false;

	SyncBossStateToGameState();
}

void ADuckBossCharacter::OnRep_GimmickState()
{
	if (BarrierDomeMesh)
	{
		BarrierDomeMesh->SetVisibility(GimmickState == EDuckBossGimmickState::PylonBarrierPhase);
	}
}

void ADuckBossCharacter::MulticastPlayBossSfx_Implementation(FName SfxAssetPath, float Volume, float Pitch)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || SfxAssetPath.IsNone())
	{
		return;
	}
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *SfxAssetPath.ToString()))
	{
		UGameplayStatics::PlaySoundAtLocation(World, Sound, GetActorLocation(), Volume, Pitch);
	}
}

void ADuckBossCharacter::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	Super::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);

	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent) return;

	if (Form != EDuckBossForm::PrismWarden)
	{
		const float HP = GetHealthPercent();
		const float Phase3Threshold = (Form == EDuckBossForm::Malcor) ? 0.35f : 0.30f;
		const int32 Phase = HP <= Phase3Threshold ? 3 : (HP <= 0.65f ? 2 : 1);
		if (Phase > BossPhase)
		{
			BossPhase = Phase;
			MulticastSpawnVfx(GetCharacterMovement()->GetActorFeetLocation(), GetSpellColor(), 90.f, 780.f, .52f, EDuckVfxShape::ShockwaveRing);
			MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_PylonShatter.SFX_PylonShatter"), .85f, .82f);
		}
		return;
	}

	// Clamp boss HP cleanly at 65% / 30% on phase transition hits so massive burst never skips Phase 2 or Phase 3 crystals
	if (GimmickState == EDuckBossGimmickState::ActiveCombat)
	{
		const float MaxHP = AttributeSet->GetMaxHealth();
		const float HPFrac = GetHealthPercent();
		if (!bTriggeredPhase2 && HPFrac <= 0.65f)
		{
			const float ClampedHP = FMath::Max(1.f, MaxHP * 0.65f);
			AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), ClampedHP);
			bTriggeredPhase2 = true;
			BossPhase = 2;
			StartPylonBarrierPhase(2);
		}
		else if (!bTriggeredPhase3 && HPFrac <= 0.30f)
		{
			const float ClampedHP = FMath::Max(1.f, MaxHP * 0.30f);
			AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), ClampedHP);
			bTriggeredPhase3 = true;
			BossPhase = 3;
			StartPylonBarrierPhase(3);
		}
	}
}

void ADuckBossCharacter::StartPylonBarrierPhase(int32 NumPylonsToActivate)
{
	if (!HasAuthority()) return;

	GimmickState = EDuckBossGimmickState::PylonBarrierPhase;
	OnRep_GimmickState();

	Move = EDuckBossMove::Pursue;
	MoveTimer = .55f;
	MoveSubStep = 0;
	MoveSubStepsTotal = 0;
	AttackIndex = 0;
	GetCharacterMovement()->StopMovementImmediately();
	SetActorLocation(ArenaCenter + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - DuckBoss::FloorOffset + 3.f), false, nullptr, ETeleportType::TeleportPhysics);
	MulticastSpawnVfx(GetActorLocation(), FLinearColor(0.25f, 0.95f, 1.0f, 1.f), 60.f, 700.f, 0.6f, EDuckVfxShape::ShockwaveRing);
	MulticastPlayBossSfx(FName(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph")), 1.0f, 0.96f);

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_BossShattered, 0);
	}

	RemainingActivePylons = 0;
	const float PylonHP = 180.f * BossHealthScale;
	for (int32 i = 0; i < ArenaPylons.Num() && RemainingActivePylons < NumPylonsToActivate; ++i)
	{
		if (ADuckBossPylon* Pylon = ArenaPylons[i].Get())
		{
			Pylon->ActivatePylon(this, PylonHP);
			RemainingActivePylons++;
		}
	}
	if (RemainingActivePylons == 0)
	{
		// Nothing to shatter, so the barrier could never fall
		EnterShatteredWindow();
		return;
	}

	SyncBossStateToGameState();
}

void ADuckBossCharacter::HandlePylonShattered(ADuckBossPylon* Pylon)
{
	if (!HasAuthority() || GimmickState != EDuckBossGimmickState::PylonBarrierPhase) return;

	RemainingActivePylons = FMath::Max(0, RemainingActivePylons - 1);
	if (RemainingActivePylons == 0)
	{
		EnterShatteredWindow();
	}
	else
	{
		SyncBossStateToGameState();
	}
}

void ADuckBossCharacter::EnterShatteredWindow()
{
	Move = EDuckBossMove::Pursue;
	MoveTimer = .55f;
	MoveSubStep = 0;
	MoveSubStepsTotal = 0;
	GimmickState = EDuckBossGimmickState::ShatteredVulnerable;
	ShatteredTimer = 6.5f;
	OnRep_GimmickState();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 0);
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_BossShattered, 1);
	}

	MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.0f, 0.85f, 0.15f, 1.f), 80.f, 820.f, 0.7f, EDuckVfxShape::ShockwaveRing);
	SyncBossStateToGameState();
}

void ADuckBossCharacter::GetAdditionalRigAnimOffset(float DeltaTime, FVector& OutLocOffset, FRotator& OutRotOffset) const
{
	if (GimmickState == EDuckBossGimmickState::PylonBarrierPhase)
	{
		// Smooth ominous levitation during Impervious Barrier Phase
		OutLocOffset.Z += 46.f + FMath::Sin(BossAnimTime * 2.2f) * 16.f;
		OutRotOffset.Pitch += FMath::Sin(BossAnimTime * 1.4f) * 4.f;
		OutRotOffset.Roll += FMath::Cos(BossAnimTime * 1.1f) * 4.5f;
	}
	else if (GimmickState == EDuckBossGimmickState::ShatteredVulnerable)
	{
		// Slumped forward stagger kneel with tremor during +50% damage vulnerable window
		OutLocOffset.Z -= 28.f;
		OutRotOffset.Pitch -= 24.f;
		OutRotOffset.Roll += FMath::Sin(BossAnimTime * 34.f) * 3.5f;
		OutRotOffset.Yaw += FMath::Cos(BossAnimTime * 28.f) * 2.5f;
	}
	else if (Move == EDuckBossMove::Moonstep || Move == EDuckBossMove::AstralCollapse)
	{
		OutLocOffset.Z += 22.f;
		OutRotOffset.Roll += 11.f * FMath::Sin(OrbitAngle);
	}
	else if (Move == EDuckBossMove::Airborne)
	{
		OutRotOffset.Pitch += FMath::Clamp(GetVelocity().Z / 105., -22., 22.);
	}
	else if (Move == EDuckBossMove::Quake || Move == EDuckBossMove::MagmaFissures || Move == EDuckBossMove::MeteorShower)
	{
		OutRotOffset.Pitch += 10.f * FistLift;
		OutRotOffset.Yaw += 2.f * FMath::Sin(BossAnimTime * 29.f);
	}
	else if (Move == EDuckBossMove::Rush)
	{
		OutRotOffset.Pitch -= 18.f;
	}
	else if (Move == EDuckBossMove::PulseWaves || Move == EDuckBossMove::SovereignGale)
	{
		OutLocOffset.Z += 16.f;
	}
}

ADuckPlayerCharacter* ADuckBossCharacter::FindNearestLivingPlayer() const
{
	if (!GetWorld()) return nullptr;
	ADuckPlayerCharacter* Target = nullptr;
	double BestDistance = UE_DOUBLE_BIG_NUMBER;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const double Distance = FVector::DistSquared(GetActorLocation(), It->GetActorLocation());
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Target = *It;
		}
	}
	return Target;
}

ADuckPlayerCharacter* ADuckBossCharacter::GetFocusTarget() const
{
	ADuckPlayerCharacter* Focus = FocusTarget.Get();
	return Focus && !Focus->IsDead() ? Focus : FindNearestLivingPlayer();
}

void ADuckBossCharacter::AdvanceFocus()
{
	// Whoever stands closest would otherwise draw every cast. Take turns, and hold
	// one target for a whole move so its tell stays readable.
	TArray<ADuckPlayerCharacter*, TInlineAllocator<4>> Living;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead()) Living.Add(*It);
	}
	if (Living.Num() < 2)
	{
		FocusTarget.Reset();
		return;
	}
	const int32 Current = Living.IndexOfByKey(FocusTarget.Get());
	FocusTarget = Current == INDEX_NONE ? FindNearestLivingPlayer() : Living[(Current + 1) % Living.Num()];
}

FVector ADuckBossCharacter::PredictTargetLocation(const ADuckPlayerCharacter* Target, float ProjectileSpeed, float LeadFraction) const
{
	if (!Target) return LockedTarget;
	const FVector TargetLoc = Target->GetActorLocation();
	const double Dist2D = FVector::Dist2D(GetActorLocation(), TargetLoc);
	const float FlightTime = FMath::Clamp(static_cast<float>(Dist2D) / FMath::Max(450.f, ProjectileSpeed), 0.f, 1.15f);
	FVector Vel2D = Target->GetVelocity();
	Vel2D.Z = 0.f;
	FVector Predicted = TargetLoc + Vel2D * (FlightTime * FMath::Clamp(LeadFraction, 0.f, 1.f));
	const FVector FromCenter = Predicted - ArenaCenter;
	const double MaxR = ADuckWorldBuilder::BossFloorRadius - 240.0;
	if (FromCenter.Size2D() > MaxR)
	{
		const FVector Clamped2D = FromCenter.GetSafeNormal2D() * MaxR;
		Predicted.X = ArenaCenter.X + Clamped2D.X;
		Predicted.Y = ArenaCenter.Y + Clamped2D.Y;
	}
	Predicted.Z = TargetLoc.Z;
	return Predicted;
}

bool ADuckBossCharacter::ProjectToBossFloor(const FVector& Point, FVector& OutFloorPoint) const
{
	if (!GetWorld()) return false;
	if (FVector::Dist2D(Point, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 80.f) return false;
	FHitResult Floor;
	if (!GetWorld()->LineTraceSingleByObjectType(Floor, Point + FVector::UpVector * 420.f,
		Point - FVector::UpVector * 1800.f, FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		return false;
	}
	if (Floor.ImpactNormal.Z < 0.70f || Floor.ImpactPoint.Z < ArenaCenter.Z - 320.f) return false;
	OutFloorPoint = Floor.ImpactPoint;
	return true;
}

ADuckHazardZone* ADuckBossCharacter::SpawnBossHazard(
	const FVector& FloorPoint,
	float Radius,
	float Delay,
	float ActiveDuration,
	float DamageScale,
	EDuckHazardVisualStyle Style,
	FGameplayTag Element,
	bool bChill,
	bool bKnockback,
	float KnockbackStrength,
	FName SfxPath,
	float SfxPitch)
{
	if (!GetWorld() || !AttributeSet) return nullptr;
	const FTransform Pose(FRotator::ZeroRotator, FloorPoint);
	ADuckHazardZone* Seal = GetWorld()->SpawnActorDeferred<ADuckHazardZone>(
		ADuckHazardZone::StaticClass(), Pose, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Seal) return nullptr;

	Seal->ConfigureHazard(
		this,
		Radius,
		Delay,
		ActiveDuration,
		AttributeSet->GetAttackPower() * DamageScale,
		true,
		false,
		GetSpellColor(),
		Element,
		bChill);
	const EDuckHazardVisualStyle RefinedStyle = DuckBoss::RefineBossHazardStyle(Form, Style, Element, ActiveDuration);
	Seal->ConfigureBossStyle(RefinedStyle, bKnockback, KnockbackStrength);
	Seal->BlastSound = SfxPath;
	Seal->BlastVolume = 0.85f;
	Seal->BlastPitch = SfxPitch;
	Seal->FinishSpawning(Pose);
	return Seal;
}

ADuckProjectile* ADuckBossCharacter::SpawnBossProjectile(
	const FVector& Origin,
	const FRotator& Rot,
	float Speed,
	float DamageScale,
	FGameplayTag Element,
	EDuckProjectileStyle Style,
	float VisualScale,
	float CurveRate,
	float Accel,
	float CurveFade,
	float HitRadius,
	bool bChill,
	AActor* Homing,
	float HomingRate,
	float HomingMaxDur)
{
	if (!GetWorld()) return nullptr;
	const FTransform Pose(Rot, Origin);
	ADuckProjectile* Bolt = GetWorld()->SpawnActorDeferred<ADuckProjectile>(
		ADuckProjectile::StaticClass(), Pose, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Bolt) return nullptr;

	Bolt->MovementComp->bInitialVelocityInLocalSpace = false;
	Bolt->ConfigureProjectile(this, 0.f, DamageScale, Speed, GetSpellColor(), false, Element, 0.f);
	Bolt->ConfigureBossTrajectory(
		Style,
		VisualScale,
		CurveRate,
		Accel,
		CurveFade,
		HitRadius,
		bChill,
		Homing,
		HomingRate,
		HomingMaxDur,
		FMath::Max(Speed * 1.4f, 3200.f));
	Bolt->SetLifeSpan(4.2f);
	Bolt->FinishSpawning(Pose);
	return Bolt;
}

void ADuckBossCharacter::Tick(float DeltaTime)
{
	BossAnimTime += DeltaTime;
	Super::Tick(DeltaTime);
	if (IsDead()) return;
	if (GetNetMode() != NM_DedicatedServer) AnimateRegalia(DeltaTime);
	if (!HasAuthority()) return;

	if (GetActorLocation().Z < ADuckWorldBuilder::FallRescueZ)
	{
		GetCharacterMovement()->StopMovementImmediately();
		SetActorLocation(ArenaCenter + FVector::UpVector * 170.f, false, nullptr, ETeleportType::TeleportPhysics);
		Move = EDuckBossMove::Pursue;
		MoveTimer = 0.8f;
		MoveSubStep = 0;
		MoveSubStepsTotal = 0;
	}

	if (GimmickState == EDuckBossGimmickState::ShatteredVulnerable)
	{
		ShatteredTimer -= DeltaTime;
		if (ShatteredTimer <= 0.f)
		{
			GimmickState = EDuckBossGimmickState::ActiveCombat;
			OnRep_GimmickState();
			AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_BossShattered, 0);
			if (!bTriggeredPhase3 && GetHealthPercent() <= .3f)
			{
				bTriggeredPhase3 = true;
				BossPhase = 3;
				StartPylonBarrierPhase(3);
			}
		}
		SyncBossStateToGameState();
		return;
	}

	CounterCooldown -= DeltaTime;
	MoveTimer -= DeltaTime;
	if (Move == EDuckBossMove::Rush)
	{
		TickRushMove(DeltaTime);
		SyncBossStateToGameState();
		return;
	}
	// Ground warnings disappear on stun. Never release an invisible swing.
	if ((Move == EDuckBossMove::Sweep || Move == EDuckBossMove::RushImpact) &&
		AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		Move = EDuckBossMove::Recover;
		MoveTimer = .45f;
		MoveSubStep = 0;
		MoveSubStepsTotal = 0;
	}
	if (Move == EDuckBossMove::Pursue)
	{
		ADuckPlayerCharacter* Target = GetFocusTarget();
		if (Target)
		{
			const FVector Delta = Target->GetActorLocation() - GetActorLocation();
			const FVector Forward = Delta.GetSafeNormal2D();
			const float TurnRate = IsFastSkirmisher() ? 12.f : 7.5f;
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), Forward.Rotation(), DeltaTime, TurnRate));
			const bool bGrounded = GetCharacterMovement()->IsMovingOnGround();
			const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
			// Anyone crowding the boss provokes the counter, whoever it is chasing.
			ADuckPlayerCharacter* Closest = FindNearestLivingPlayer();
			const FVector VictimFeet = Closest->GetCharacterMovement()->GetActorFeetLocation();

			const float CloseTriggerRadius =
				Form == EDuckBossForm::Caldera ? 540.f :
				Form == EDuckBossForm::GlacierRook ? 480.f :
				Form == EDuckBossForm::PrismWarden ? 460.f : 450.f;

			if (CounterCooldown <= 0.f && bGrounded && GimmickState == EDuckBossGimmickState::ActiveCombat &&
				FVector::Dist2D(Feet, VictimFeet) < CloseTriggerRadius && FMath::Abs(Feet.Z - VictimFeet.Z) < 155.f &&
				!AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned) &&
				!GetWorld()->LineTraceTestByObjectType(Feet + FVector::UpVector * 90.f,
					Closest->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				CounterTarget = Closest;
				FocusTarget = Closest;
				CounterCooldown = IsFastSkirmisher()
					? (2.0f - 0.35f * BossPhase)
					: (2.5f - 0.35f * BossPhase);
				WindupSweep(false);
			}
			else if (MoveTimer <= 0.f && bGrounded)
			{
				StartMove(Target);
			}
			else if (GimmickState == EDuckBossGimmickState::ActiveCombat)
			{
				FVector Approach = Forward;
				const double Dist2D = Delta.Size2D();
				if (IsFastSkirmisher())
				{
					const FVector Side = FVector(-Forward.Y, Forward.X, 0.f) * ((AttackIndex % 2 == 0) ? 1.f : -1.f);
					if (Dist2D < 700.f)
					{
						// Actively backpedal + flank-kite when players rush in, while staying off arena cliffs.
						const FVector RetreatProbe = GetActorLocation() - Forward * 340.f;
						const bool bNearEdge = FVector::Dist2D(RetreatProbe, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 520.f;
						Approach = bNearEdge
							? (Side * 0.92f + (ArenaCenter - GetActorLocation()).GetSafeNormal2D() * 0.40f).GetSafeNormal2D()
							: (-Forward * 0.82f + Side * 0.72f).GetSafeNormal2D();
					}
					else if (Dist2D < 1550.f)
					{
						Approach = (Side * 0.90f + Forward * 0.25f).GetSafeNormal2D();
					}
					else
					{
						Approach = (Forward * 0.86f + Side * 0.48f).GetSafeNormal2D();
					}
				}
				else
				{
					const double StopDist = Form == EDuckBossForm::Caldera ? 460.0
						: (Form == EDuckBossForm::GlacierRook ? 410.0 : 390.0);
					if (Dist2D <= StopDist)
					{
						Approach = FVector::ZeroVector;
					}
				}
				if (ADuckEnemyAIController* AI = Cast<ADuckEnemyAIController>(GetController()))
				{
					Approach = AI->GetSteeredDirection(DeltaTime, Target->GetActorLocation(), Approach);
				}
				if (!Approach.IsNearlyZero()) AddMovementInput(Approach, 1.f);
			}
		}
	}
	else if (Move == EDuckBossMove::Recover)
	{
		if (MoveTimer <= 0.f)
		{
			Move = EDuckBossMove::Pursue;
			AdvanceFocus();
			if (GimmickState == EDuckBossGimmickState::PylonBarrierPhase)
			{
				MoveTimer = 0.30f;
			}
			else if (IsFastSkirmisher())
			{
				MoveTimer = FMath::Max(0.18f, 0.36f - 0.07f * (BossPhase - 1));
				if (Form == EDuckBossForm::Malcor && BossPhase >= 3)
				{
					MoveTimer *= 0.75f;
				}
			}
			else
			{
				MoveTimer = FMath::Max(0.28f, 0.52f - 0.08f * (BossPhase - 1));
			}
		}
	}
	else if (MoveTimer <= 0.f && Move != EDuckBossMove::Airborne)
	{
		ReleaseMove();
	}
	SyncBossStateToGameState();
}

void ADuckBossCharacter::StartMove(ADuckPlayerCharacter* Target)
{
	using EMove = EDuckBossMove;
	MoveSubStep = 0;
	MoveSubStepsTotal = 0;

	// Stage 1 Prism Warden: while shielded in PylonBarrierPhase, pressure pylon hunters with Sky Lances & Prism Rays!
	if (Form == EDuckBossForm::PrismWarden && GimmickState == EDuckBossGimmickState::PylonBarrierPhase)
	{
		Move = (AttackIndex % 2 == 0) ? EMove::Starfall : EMove::PrismRays;
	}
	else
	{
		// Index 0 for PrismWarden MUST remain PrismRays (opening signature & Duck.BossPressure contract).
		static constexpr EMove Warden[]  = { EMove::PrismRays, EMove::PulseWaves, EMove::SpiralBarrage, EMove::Starfall };
		static constexpr EMove Rook[]    = { EMove::IceFront, EMove::FrostCrescents, EMove::GroundSpikes, EMove::BlizzardZones, EMove::PrismRays };
		static constexpr EMove Eclipse[] = { EMove::Moonstep, EMove::EclipseVolley, EMove::Starfall, EMove::AstralCollapse, EMove::PrismRays };
		static constexpr EMove Caldera[] = { EMove::Vault, EMove::MagmaFissures, EMove::MoltenCleavers, EMove::MeteorShower, EMove::Quake };
		static constexpr EMove King[]    = { EMove::Nightfall, EMove::FeatherBarrage, EMove::CrowRifts, EMove::SovereignGale, EMove::Moonstep, EMove::PrismRays };

		switch (Form)
		{
		case EDuckBossForm::GlacierRook: Move = Rook[AttackIndex % UE_ARRAY_COUNT(Rook)]; break;
		case EDuckBossForm::Malcor:      Move = King[AttackIndex % UE_ARRAY_COUNT(King)]; break;
		case EDuckBossForm::Eclipse:     Move = Eclipse[AttackIndex % UE_ARRAY_COUNT(Eclipse)]; break;
		case EDuckBossForm::Caldera:     Move = Caldera[AttackIndex % UE_ARRAY_COUNT(Caldera)]; break;
		default:                         Move = Warden[AttackIndex % UE_ARRAY_COUNT(Warden)]; break;
		}
	}

	++AttackIndex;
	LockedTarget = Target->GetActorLocation();
	GetCharacterMovement()->StopMovementImmediately();

	// Late-phase gap-closer rush for Glacier Rook and Malcor at mid-range
	if ((Move == EMove::FrostCrescents || Move == EMove::FeatherBarrage) && BossPhase >= 2 &&
		(AttackIndex % 3 == 0) &&
		FVector::Dist2D(GetActorLocation(), LockedTarget) > 580.f &&
		FVector::Dist2D(GetActorLocation(), LockedTarget) < 1550.f &&
		!GetWorld()->LineTraceTestByObjectType(GetActorLocation(), LockedTarget, FCollisionObjectQueryParams(ECC_WorldStatic)) &&
		BeginRushMove())
	{
		CounterCooldown = 2.4f;
		return;
	}

	const float CadenceMult = (Form == EDuckBossForm::Malcor && BossPhase >= 3) ? 0.78f : 1.0f;
	MoveTimer = (IsFastSkirmisher() ? 0.48f : 0.62f) - 0.05f * (BossPhase - 1);

	switch (Move)
	{
	case EMove::PrismRays:
		MoveTimer = GetRayWindup() * CadenceMult;
		LockRays();
		break;
	case EMove::Quake:
		BeginQuake(GetCharacterMovement()->GetActorFeetLocation());
		return;
	case EMove::IceFront:
	case EMove::Nightfall:
		DrawStorm();
		break;
	case EMove::Starfall:
		DrawSigils();
		break;
	case EMove::PulseWaves:
		MoveSubStepsTotal = 3;
		MoveTimer = 0.58f - 0.04f * (BossPhase - 1);
		SpellAnchor = GetCharacterMovement()->GetActorFeetLocation();
		MulticastSpawnThemedWarning(SpellAnchor, GetSpellColor(), 520.f, MoveTimer, DuckBoss::GroundThemeForForm(Form));
		break;
	case EMove::SpiralBarrage:
		MoveSubStepsTotal = (BossPhase >= 2) ? 3 : 2;
		MoveTimer = 0.50f - 0.04f * (BossPhase - 1);
		break;
	case EMove::GroundSpikes:
		MoveSubStepsTotal = 5 + BossPhase;
		MoveTimer = 0.40f;
		SpellAnchor = GetCharacterMovement()->GetActorFeetLocation();
		break;
	case EMove::FrostCrescents:
		MoveTimer = 0.48f - 0.04f * (BossPhase - 1);
		break;
	case EMove::BlizzardZones:
		MoveTimer = 0.50f - 0.04f * (BossPhase - 1);
		break;
	case EMove::Moonstep:
		MoveSubStepsTotal = (Form == EDuckBossForm::Eclipse) ? BossPhase : (BossPhase >= 3 ? 2 : 1);
		MoveTimer = 0.38f * CadenceMult;
		break;
	case EMove::EclipseVolley:
		MoveTimer = 0.46f - 0.03f * (BossPhase - 1);
		break;
	case EMove::AstralCollapse:
		CastAstralCollapse();
		MoveTimer = 0.56f;
		break;
	case EMove::MagmaFissures:
		MoveTimer = 0.60f - 0.04f * (BossPhase - 1);
		break;
	case EMove::MeteorShower:
		MoveTimer = 0.50f - 0.04f * (BossPhase - 1);
		break;
	case EMove::MoltenCleavers:
		MoveTimer = 0.54f - 0.04f * (BossPhase - 1);
		break;
	case EMove::FeatherBarrage:
		MoveTimer = (0.44f - 0.04f * (BossPhase - 1)) * CadenceMult;
		break;
	case EMove::CrowRifts:
		MoveTimer = (0.46f - 0.04f * (BossPhase - 1)) * CadenceMult;
		break;
	case EMove::SovereignGale:
		MoveSubStepsTotal = 2;
		MoveTimer = (0.48f - 0.04f * (BossPhase - 1)) * CadenceMult;
		SpellAnchor = GetCharacterMovement()->GetActorFeetLocation();
		MulticastSpawnThemedWarning(SpellAnchor, GetSpellColor(), 720.f, MoveTimer, DuckBoss::GroundThemeForForm(Form));
		break;
	case EMove::Vault:
	{
		// Land short of the player so the camera can still see both fists.
		// At point blank, vault backward instead of landing on the player.
		const FVector Delta = LockedTarget - GetActorLocation();
		const double Travel = FMath::Clamp(Delta.Size2D() - DuckBoss::CalderaReach, -440., 3700.);
		FVector Aim = GetCharacterMovement()->GetActorFeetLocation() + Delta.GetSafeNormal2D() * Travel;
		if (FVector::Dist2D(Aim, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 350.f)
		{
			Aim = GetCharacterMovement()->GetActorFeetLocation();
		}
		FHitResult Floor;
		if (GetWorld()->LineTraceSingleByObjectType(Floor, Aim + FVector::UpVector * 480.f,
			Aim - FVector::UpVector * 1800.f, FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			Aim.Z = Floor.ImpactPoint.Z;
		}
		LockedTarget = Aim;
		MoveTimer = 0.62f - 0.05f * (BossPhase - 1);
		MulticastSpawnVfx(LockedTarget, GetSpellColor(), 30.f, 440.f, MoveTimer + 1.f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	default:
		break;
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph"), .8f, 1.06f - .07f * BossPhase);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
	ForceNetUpdate();
}

void ADuckBossCharacter::WindupSweep(bool bLanding)
{
	GetCharacterMovement()->StopMovementImmediately();
	Move = bLanding ? EDuckBossMove::RushImpact : EDuckBossMove::Sweep;
	MoveSubStep = 0;
	MoveSubStepsTotal = 0;
	LockedTarget = GetCharacterMovement()->GetActorFeetLocation();

	if (bLanding)
	{
		SweepRadius = (Form == EDuckBossForm::GlacierRook) ? 415.f : (Form == EDuckBossForm::Malcor ? 405.f : 380.f);
		MoveTimer = 0.50f - 0.045f * (BossPhase - 1);
	}
	else
	{
		switch (Form)
		{
		case EDuckBossForm::Caldera:     SweepRadius = 540.f; MoveTimer = 0.56f - 0.05f * (BossPhase - 1); break;
		case EDuckBossForm::GlacierRook: SweepRadius = 510.f; MoveTimer = 0.56f - 0.05f * (BossPhase - 1); break;
		case EDuckBossForm::PrismWarden: SweepRadius = 465.f; MoveTimer = 0.56f - 0.05f * (BossPhase - 1); break;
		case EDuckBossForm::Malcor:      SweepRadius = 480.f; MoveTimer = 0.45f - 0.035f * (BossPhase - 1); break;
		case EDuckBossForm::Eclipse:
		default:                         SweepRadius = 440.f; MoveTimer = 0.42f - 0.03f * (BossPhase - 1); break;
		}
	}

	MulticastSpawnThemedWarning(LockedTarget, GetSpellColor(), SweepRadius, MoveTimer, DuckBoss::GroundThemeForForm(Form));
	MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph"), .88f, 1.22f);
	ForceNetUpdate();
}

bool ADuckBossCharacter::ResolveSweep()
{
	const bool bLanding = Move == EDuckBossMove::RushImpact;
	const FVector Center = LockedTarget + FVector::UpVector * 85.f;
	MulticastSpawnVfx(LockedTarget, GetSpellColor(), 35.f, SweepRadius, .26f, EDuckVfxShape::ShockwaveRing);
	if (IsHeavyPunisher())
	{
		MulticastSpawnVfx(LockedTarget, GetSpellColor(), 45.f, SweepRadius, .30f, EDuckVfxShape::ImpactWave);
	}
	MulticastSpawnSlashArc(Center, GetActorRotation(), GetSpellColor(), SweepRadius, .26f, bLanding);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact"), .92f, .78f);

	const FGameplayTag Element = GetBossElementTag();
	const float DamageScale = IsHeavyPunisher()
		? (bLanding ? 1.08f : 1.05f)
		: (bLanding ? 1.02f : (Form == EDuckBossForm::Malcor ? 0.95f : 0.90f));
	const float KnockbackSpeed =
		Form == EDuckBossForm::Caldera ? 1150.f :
		Form == EDuckBossForm::GlacierRook ? 980.f :
		Form == EDuckBossForm::PrismWarden ? 880.f :
		Form == EDuckBossForm::Malcor ? 820.f : 640.f;
	const float KnockbackLift = IsHeavyPunisher() ? 270.f : 210.f;

	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const FVector Feet = It->GetCharacterMovement()->GetActorFeetLocation();
		if (FVector::Dist2D(Feet, LockedTarget) > SweepRadius || FMath::Abs(Feet.Z - LockedTarget.Z) > 98.f) continue;
		if (GetWorld()->LineTraceTestByObjectType(Center, It->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;

		AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, DamageScale, Element, 0.f, this);

		if (Form == EDuckBossForm::GlacierRook)
		{
			if (UDuckAbilitySystemComponent* VictimASC = It->GetDuckASC())
			{
				VictimASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
				VictimASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.2f, 0.55f);
			}
		}

		if (!It->IsDead())
		{
			FVector PushDir = (It->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
			if (PushDir.IsNearlyZero())
			{
				PushDir = GetActorForwardVector().GetSafeNormal2D();
			}
			It->LaunchCharacter(PushDir * KnockbackSpeed + FVector(0.f, 0.f, KnockbackLift), true, true);
			It->ClientPunchCamera(PushDir, 6.5f, 0.14f);
		}
	}

	// Punish face-tanking with a lingering denial moat/trap at the boss's departure/impact spot.
	if (!bLanding)
	{
		FVector MoatFloor = LockedTarget;
		ProjectToBossFloor(LockedTarget, MoatFloor);
		if (Form == EDuckBossForm::PrismWarden)
		{
			// Keep moat <= 420 cm so escaping to 750 cm remains completely safe.
			SpawnBossHazard(MoatFloor, 420.f, 0.22f, 3.0f, 0.52f, EDuckHazardVisualStyle::LingeringPool,
				DuckTags::Damage_Arcane, false, false, 0.f, NAME_None, 1.f);
		}
		else if (Form == EDuckBossForm::GlacierRook)
		{
			SpawnBossHazard(MoatFloor, 460.f, 0.22f, 4.0f, 0.55f, EDuckHazardVisualStyle::LingeringPool,
				DuckTags::Damage_Frost, true, false, 0.f, TEXT("/Game/Duck/Audio/SFX_FrostShatter.SFX_FrostShatter"), 0.85f);
		}
		else if (Form == EDuckBossForm::Caldera)
		{
			SpawnBossHazard(MoatFloor, 480.f, 0.22f, 4.5f, 0.62f, EDuckHazardVisualStyle::LingeringPool,
				DuckTags::Damage_Fire, false, false, 0.f, TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst"), 0.82f);
		}
		else if (Form == EDuckBossForm::Eclipse)
		{
			SpawnBossHazard(MoatFloor, 340.f, 0.20f, 3.4f, 0.55f, EDuckHazardVisualStyle::LingeringPool,
				DuckTags::Damage_Arcane, true, false, 0.f, TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast"), 1.05f);
		}
		else if (Form == EDuckBossForm::Malcor)
		{
			SpawnBossHazard(MoatFloor, 380.f, 0.20f, 3.5f, 0.58f, EDuckHazardVisualStyle::LingeringPool,
				DuckTags::Damage_Lightning, false, false, 0.f, TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc"), 1.0f);
		}
	}

	// Follow-up chain after close-range counter!
	auto* Victim = CounterTarget.Get();
	if (bLanding || !Victim || Victim->IsDead() || IsDead() || GimmickState != EDuckBossGimmickState::ActiveCombat) return false;
	LockedTarget = Victim->GetActorLocation();

	if (Form == EDuckBossForm::PrismWarden)
	{
		// Prism Warden ALWAYS chains sweep -> Prism Rays (verified by Duck.BossPressure).
		Move = EDuckBossMove::PrismRays;
		MoveTimer = GetRayWindup();
		LockRays();
		MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
		ForceNetUpdate();
		return true;
	}
	if (Form == EDuckBossForm::Caldera)
	{
		BeginQuake(GetCharacterMovement()->GetActorFeetLocation());
		return true;
	}
	if (Form == EDuckBossForm::Eclipse)
	{
		Blink(1080.f);
		LockedTarget = Victim->GetActorLocation();
		if (AttackIndex % 2 == 0)
		{
			Move = EDuckBossMove::EclipseVolley;
			MoveTimer = 0.44f - 0.03f * (BossPhase - 1);
		}
		else
		{
			Move = EDuckBossMove::PrismRays;
			MoveTimer = GetRayWindup();
			LockRays();
		}
		++AttackIndex;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
		ForceNetUpdate();
		return true;
	}
	if (Form == EDuckBossForm::GlacierRook)
	{
		const bool bTryRush = (AttackIndex % 2 == 0);
		++AttackIndex;
		if (bTryRush && BeginRushMove())
		{
			return true;
		}
		Move = EDuckBossMove::GroundSpikes;
		MoveSubStep = 0;
		MoveSubStepsTotal = 5 + BossPhase;
		SpellAnchor = GetCharacterMovement()->GetActorFeetLocation();
		MoveTimer = 0.38f;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
		ForceNetUpdate();
		return true;
	}
	if (Form == EDuckBossForm::Malcor)
	{
		const bool bTryRush = (AttackIndex % 2 == 0);
		++AttackIndex;
		if (bTryRush && BeginRushMove())
		{
			return true;
		}
		Blink(1100.f);
		LockedTarget = Victim->GetActorLocation();
		Move = EDuckBossMove::FeatherBarrage;
		MoveTimer = 0.44f - 0.04f * (BossPhase - 1);
		MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
		ForceNetUpdate();
		return true;
	}

	return BeginRushMove();
}

bool ADuckBossCharacter::BeginRushMove()
{
	// The shield charge and royal dive commit to a direction. Contact itself deals no
	// damage. The second ring is anchored at the actual stop, including blocked rushes.
	const FVector Delta = LockedTarget - GetActorLocation();
	const FVector Direction = Delta.GetSafeNormal2D();
	if (Direction.IsNearlyZero()) return false;
	const double Range = Form == EDuckBossForm::Malcor ? 1500. : 1080.;
	RushEnd = GetActorLocation() + Direction * FMath::Min(Delta.Size2D() + 180., Range);
	if (FVector::Dist2D(RushEnd, ArenaCenter) >= ADuckWorldBuilder::BossFloorRadius - 300.) return false;
	FHitResult Floor;
	if (!GetWorld()->LineTraceSingleByObjectType(Floor, RushEnd, RushEnd - FVector::UpVector * 600.f,
		FCollisionObjectQueryParams(ECC_WorldStatic)) || Floor.ImpactNormal.Z < .8f ||
		FMath::Abs(Floor.ImpactPoint.Z - GetCharacterMovement()->GetActorFeetLocation().Z) > 55.f) return false;
	Move = EDuckBossMove::Rush;
	MoveTimer = 0.34f;
	RushLastWakeLoc = GetActorLocation();
	SetActorRotation(Direction.Rotation());
	MulticastSpawnBeam(GetActorLocation(), RushEnd, GetSpellColor(), 20.f, MoveTimer);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"), .95f, .74f);
	ForceNetUpdate();
	return true;
}

void ADuckBossCharacter::TickRushMove(float DeltaTime)
{
	if (!GetCharacterMovement()->IsMovingOnGround() ||
		AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		Move = EDuckBossMove::Recover;
		MoveTimer = .42f;
		return;
	}
	const FVector Here = GetActorLocation();
	const float Speed = Form == EDuckBossForm::Malcor ? 5000.f : 3800.f;
	FVector Next = FMath::VInterpConstantTo(Here, RushEnd, DeltaTime, Speed);
	Next.Z = Here.Z;
	FHitResult Block;
	SetActorLocation(Next, true, &Block);

	// Glacier Rook leaves chilling frost pools along its shield rush wake!
	if (Form == EDuckBossForm::GlacierRook && FVector::Dist2D(GetActorLocation(), RushLastWakeLoc) >= 290.f)
	{
		RushLastWakeLoc = GetActorLocation();
		FVector WakeFloor;
		if (ProjectToBossFloor(GetCharacterMovement()->GetActorFeetLocation(), WakeFloor))
		{
			SpawnBossHazard(WakeFloor, 210.f, 0.18f, 3.2f, 0.50f, EDuckHazardVisualStyle::LingeringPool,
				DuckTags::Damage_Frost, true, false, 0.f, NAME_None, 1.f);
		}
	}

	if (Block.bBlockingHit || MoveTimer <= 0.f || FVector::Dist2D(GetActorLocation(), RushEnd) < 2.f)
	{
		WindupSweep(true);
	}
}

void ADuckBossCharacter::ReleaseMove()
{
	switch (Move)
	{
	case EDuckBossMove::Sweep:
	case EDuckBossMove::RushImpact:
		if (ResolveSweep()) return;
		break;
	case EDuckBossMove::PrismRays:
		FireRays();
		break;
	case EDuckBossMove::Moonstep:
	{
		ADuckPlayerCharacter* LiveTarget = GetFocusTarget();
		if (LiveTarget) LockedTarget = LiveTarget->GetActorLocation();

		if (Form == EDuckBossForm::Malcor && BossPhase >= 3)
		{
			if (MoveSubStep == 0)
			{
				Blink(1060.f);
				// Phase 3 Malcor chain: Blink -> Sky Lightning Strikes -> Feather Fan -> Cross Prism Rays!
				if (LiveTarget)
				{
					const FVector LeadLoc = PredictTargetLocation(LiveTarget, 1200.f, 0.65f);
					const FVector Dir = LiveTarget->GetVelocity().GetSafeNormal2D();
					const FVector StepDir = Dir.IsNearlyZero() ? (LeadLoc - GetActorLocation()).GetSafeNormal2D() : Dir;
					for (int32 I = 0; I < 3; ++I)
					{
						FVector StrikeFloor;
						if (ProjectToBossFloor(LeadLoc + StepDir * (I * 280.f), StrikeFloor))
						{
							SpawnBossHazard(StrikeFloor, 245.f, 0.78f + I * 0.14f, 0.f, 0.92f,
								EDuckHazardVisualStyle::SkyStrike, DuckTags::Damage_Lightning, false, false, 0.f,
								TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc"), 1.05f);
						}
					}
				}
				++MoveSubStep;
				MoveTimer = 0.34f;
				return;
			}
			else
			{
				FireFeatherBarrage(false);
				if (LiveTarget) LockedTarget = LiveTarget->GetActorLocation();
				Move = EDuckBossMove::PrismRays;
				MoveSubStep = 0;
				MoveSubStepsTotal = 0;
				MoveTimer = GetRayWindup() * 0.85f;
				LockRays();
				MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
				ForceNetUpdate();
				return;
			}
		}

		// Veil of the Eclipse (or Phase 1/2 Malcor): flank blink + slash wave + fast shadow darts
		Blink(Form == EDuckBossForm::Eclipse ? 1020.f : 980.f);
		const FVector ArrivalFeet = GetCharacterMovement()->GetActorFeetLocation();
		MulticastSpawnSlashArc(ArrivalFeet + FVector::UpVector * 85.f, GetActorRotation(), GetSpellColor(), 360.f, 0.24f, MoveSubStep % 2 == 1);
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead()) continue;
			if (FVector::Dist2D(It->GetCharacterMovement()->GetActorFeetLocation(), ArrivalFeet) <= 360.f &&
				FMath::Abs(It->GetCharacterMovement()->GetActorFeetLocation().Z - ArrivalFeet.Z) <= 95.f)
			{
				AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 0.76f, GetBossElementTag(), 0.f, this);
			}
		}

		if (LiveTarget)
		{
			const FVector AimLoc = PredictTargetLocation(LiveTarget, 1750.f, 0.65f);
			const FVector Origin = ArrivalFeet + FVector::UpVector * 90.f;
			const float BaseYaw = (AimLoc - Origin).Rotation().Yaw;
			for (int32 I = -1; I <= 1; ++I)
			{
				const FRotator ShotRot(0.f, BaseYaw + I * 12.f, 0.f);
				SpawnBossProjectile(
					Origin + ShotRot.Vector() * (GetCapsuleComponent()->GetScaledCapsuleRadius() + 22.f),
					ShotRot,
					1750.f,
					0.74f,
					GetBossElementTag(),
					EDuckProjectileStyle::CrystalShard,
					1.12f);
			}
		}

		++MoveSubStep;
		if (MoveSubStep < MoveSubStepsTotal)
		{
			MoveTimer = 0.42f;
			return;
		}
		break;
	}
	case EDuckBossMove::Vault:
	{
		// Solve the arc for a one second flight. CharacterMovement resolves
		// intervening terrain, so the actual contact point anchors the quake.
		Move = EDuckBossMove::Airborne;
		FVector Velocity = LockedTarget - GetCharacterMovement()->GetActorFeetLocation();
		Velocity.Z -= .5f * GetCharacterMovement()->GetGravityZ();
		LaunchCharacter(Velocity, true, true);
		MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"), .95f, .66f);
		MulticastSpawnNiagara(GetCharacterMovement()->GetActorFeetLocation(), FRotator::ZeroRotator,
			TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst"), 2.f);
		return;
	}
	case EDuckBossMove::Quake:
		ApplyQuake();
		++MoveSubStep;
		if (MoveSubStep < MoveSubStepsTotal)
		{
			MoveTimer = 0.52f;
			MulticastSpawnThemedWarning(LockedTarget, GetSpellColor(), DuckBoss::QuakeRadius, MoveTimer, DuckBoss::GroundThemeForForm(Form));
			MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph"), .82f, .72f + 0.08f * MoveSubStep);
			return;
		}
		break;
	case EDuckBossMove::BoltNova:
		FireRadialBoltVolley(5 + BossPhase * 2, (LockedTarget - GetActorLocation()).Rotation().Yaw);
		break;
	case EDuckBossMove::PulseWaves:
		FirePulseWaveBeat(MoveSubStep);
		++MoveSubStep;
		if (MoveSubStep < MoveSubStepsTotal)
		{
			MoveTimer = 0.38f;
			const float NextRadius = (MoveSubStep == 1) ? 980.f : 1480.f;
			MulticastSpawnThemedWarning(SpellAnchor, GetSpellColor(), NextRadius, MoveTimer, DuckBoss::GroundThemeForForm(Form));
			return;
		}
		break;
	case EDuckBossMove::SpiralBarrage:
		FireSpiralBarrageBeat(MoveSubStep);
		++MoveSubStep;
		if (MoveSubStep < MoveSubStepsTotal)
		{
			MoveTimer = 0.30f;
			return;
		}
		break;
	case EDuckBossMove::GroundSpikes:
		FireGroundSpikeStep(MoveSubStep);
		++MoveSubStep;
		if (MoveSubStep < MoveSubStepsTotal)
		{
			MoveTimer = 0.16f;
			return;
		}
		break;
	case EDuckBossMove::IceFront:
	{
		// Finish Ice Front with a rolling glacial jumpable shockwave!
		const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
		MulticastSpawnVfx(Feet, GetSpellColor(), 60.f, 1180.f, 0.40f, EDuckVfxShape::ImpactWave);
		MulticastSpawnVfx(Feet, GetSpellColor(), 50.f, 1180.f, 0.42f, EDuckVfxShape::ShockwaveRing);
		MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_FrostShatter.SFX_FrostShatter"), .9f, .80f);
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead()) continue;
			const FVector VictimFeet = It->GetCharacterMovement()->GetActorFeetLocation();
			if (FVector::Dist2D(VictimFeet, Feet) > 1180.f || FMath::Abs(VictimFeet.Z - Feet.Z) > 68.f) continue;
			if (GetWorld()->LineTraceTestByObjectType(Feet + FVector::UpVector * 85.f, It->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
			AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 0.90f, DuckTags::Damage_Frost, 0.f, this);
			if (UDuckAbilitySystemComponent* VictimASC = It->GetDuckASC())
			{
				VictimASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
				VictimASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.0f, 0.58f);
			}
		}
		break;
	}
	case EDuckBossMove::FrostCrescents:
		FireFrostCrescents();
		break;
	case EDuckBossMove::BlizzardZones:
		SpawnBlizzardZones();
		break;
	case EDuckBossMove::EclipseVolley:
		FireEclipseVolley();
		break;
	case EDuckBossMove::AstralCollapse:
	{
		// Chain straight into fast aimed Prism Rays while eclipse sky pillars detonate into gravity wells!
		if (ADuckPlayerCharacter* LiveTarget = GetFocusTarget())
		{
			LockedTarget = LiveTarget->GetActorLocation();
		}
		Move = EDuckBossMove::PrismRays;
		MoveSubStep = 0;
		MoveSubStepsTotal = 0;
		MoveTimer = GetRayWindup();
		LockRays();
		MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
		ForceNetUpdate();
		return;
	}
	case EDuckBossMove::MagmaFissures:
		CastMagmaFissures();
		break;
	case EDuckBossMove::MeteorShower:
		CastMeteorShower();
		break;
	case EDuckBossMove::MoltenCleavers:
		FireMoltenCleavers();
		break;
	case EDuckBossMove::FeatherBarrage:
		FireFeatherBarrage(true);
		break;
	case EDuckBossMove::CrowRifts:
		CastCrowRifts();
		break;
	case EDuckBossMove::SovereignGale:
		FireSovereignGaleBeat(MoveSubStep);
		++MoveSubStep;
		if (MoveSubStep < MoveSubStepsTotal)
		{
			MoveTimer = 0.42f;
			MulticastSpawnThemedWarning(SpellAnchor, GetSpellColor(), 1320.f, MoveTimer, DuckBoss::GroundThemeForForm(Form));
			return;
		}
		break;
	default:
		break;
	}

	if (IsFastSkirmisher())
	{
		MoveTimer = (Move == EDuckBossMove::RushImpact) ? 0.46f : (0.28f - 0.04f * (BossPhase - 1));
		if (Form == EDuckBossForm::Malcor && BossPhase >= 3)
		{
			MoveTimer *= 0.75f;
		}
	}
	else
	{
		MoveTimer = (Move == EDuckBossMove::Quake || Move == EDuckBossMove::RushImpact)
			? (0.58f - 0.05f * (BossPhase - 1))
			: (0.40f - 0.05f * (BossPhase - 1));
	}
	MoveTimer = FMath::Max(0.18f, MoveTimer);
	MoveSubStep = 0;
	MoveSubStepsTotal = 0;
	Move = EDuckBossMove::Recover;
	MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, .38f, GetSpellColor());
}

void ADuckBossCharacter::LockRays()
{
	// Lock endpoints *once*. Ruins truncate both the tell and the damaging pulse.
	RayStart = GetActorLocation() + FVector::UpVector * 34.f;
	const FVector Aim = (LockedTarget - RayStart).GetSafeNormal();
	RayEnds.Reset();

	auto AddRay = [&](float YawDegrees)
	{
		const FVector End = RayStart + Aim.RotateAngleAxis(YawDegrees, FVector::UpVector) * 11800.f;
		FHitResult Hit;
		const bool bCovered = GetWorld()->LineTraceSingleByObjectType(Hit, RayStart, End, FCollisionObjectQueryParams(ECC_WorldStatic));
		RayEnds.Add(bCovered ? FVector(Hit.ImpactPoint) : End);
	};

	if (Form == EDuckBossForm::PrismWarden)
	{
		// 3 / 5 / 7 rays across Phases 1 / 2 / 3!
		const int32 SideCount = FMath::Clamp(BossPhase, 1, 3);
		const float Spread = (BossPhase == 1) ? 19.f : (BossPhase == 2 ? 15.f : 12.5f);
		for (int32 I = -SideCount; I <= SideCount; ++I) AddRay(I * Spread);
	}
	else if (Form == EDuckBossForm::Malcor)
	{
		const int32 SideCount = (BossPhase >= 2) ? 2 : 1;
		for (int32 I = -SideCount; I <= SideCount; ++I) AddRay(I * 12.f);
		if (BossPhase >= 3)
		{
			// Sovereign Cross Prism Rays!
			AddRay(-45.f);
			AddRay(45.f);
		}
	}
	else
	{
		const int32 SideCount = (BossPhase >= 2 && Form == EDuckBossForm::Eclipse) || BossPhase >= 3 ? 2 : 1;
		const float Spread = (Form == EDuckBossForm::Eclipse) ? 11.f : 14.f;
		for (int32 I = -SideCount; I <= SideCount; ++I) AddRay(I * Spread);
	}

	MulticastPrismRays(RayStart, RayEnds, false, MoveTimer);
}

void ADuckBossCharacter::MulticastPrismRays_Implementation(FVector Origin, const TArray<FVector>& Ends, bool bRelease, float WindupDuration)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const FLinearColor Color = bRelease ? GetSpellColor() * 3.f : FLinearColor(1.5f, .28f, .14f);
	const float BeamDur = bRelease ? 0.36f : FMath::Max(0.15f, WindupDuration);
	for (const FVector& End : Ends)
	{
		ADuckVfxBurst::SpawnBeam(GetWorld(), Origin, End, Color, bRelease ? 72.f : 21.f, BeamDur);
		if (bRelease)
		{
			ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"), End);
		}
	}
}

void ADuckBossCharacter::FireRays()
{
	MulticastPrismRays(RayStart, RayEnds, true, 0.36f);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_RuneBreak.SFX_RuneBreak"), .95f, .72f);
	const FGameplayTag Element = GetBossElementTag();
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const UCapsuleComponent* Capsule = It->GetCapsuleComponent();
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const FVector Axis = FVector::UpVector * (Capsule->GetScaledCapsuleHalfHeight() - Radius);
		const FVector Center = It->GetActorLocation();
		for (const FVector& End : RayEnds)
		{
			FVector OnRay, OnCapsule;
			FMath::SegmentDistToSegmentSafe(RayStart, End, Center - Axis, Center + Axis, OnRay, OnCapsule);
			if (FVector::DistSquared(OnRay, OnCapsule) > FMath::Square(Radius + 36.0)) continue;
			if (GetWorld()->LineTraceTestByObjectType(RayStart, OnCapsule, FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
			AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 1.28f, Element, 0.f, this);
			break; // Overlapping rays never hit a player twice in a single cast.
		}
	}
}

void ADuckBossCharacter::Blink(float PreferredDistance)
{
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FCollisionShape Body = GetCapsuleComponent()->GetCollisionShape();
	const FVector OldLocation = GetActorLocation();
	const float AngleSign = (MoveSubStep % 2 == 0) ? 1.f : -1.f;
	const float Angle = (OldLocation - LockedTarget).Rotation().Yaw + AngleSign * (BossPhase == 1 ? 98.f : 138.f);
	for (int32 I = 0; I < 12; ++I)
	{
		FVector Candidate = LockedTarget + FRotator(0, Angle + 30.f * I, 0).Vector() * PreferredDistance;
		if (FVector::Dist2D(Candidate, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 560.f) continue;
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByObjectType(Floor, Candidate + FVector::UpVector * 420.f,
			Candidate - FVector::UpVector * 1800.f, FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		if (Floor.ImpactNormal.Z < .82f || Floor.ImpactPoint.Z < ArenaCenter.Z - 280.f) continue;
		Candidate.Z = Floor.ImpactPoint.Z + HalfHeight + 5.f;
		if (GetWorld()->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_Pawn, Body,
			FCollisionQueryParams(SCENE_QUERY_STAT(EclipseBlink), false, this))) continue;
		if (GetWorld()->LineTraceTestByObjectType(Candidate, LockedTarget, FCollisionObjectQueryParams(ECC_WorldStatic))) continue;

		SetActorLocationAndRotation(Candidate, (LockedTarget - Candidate).GetSafeNormal2D().Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
		MulticastSpawnBeam(OldLocation, Candidate, GetSpellColor(), 24.f, .32f);
		MulticastSpawnVfx(Floor.ImpactPoint, GetSpellColor(), 25.f, 470.f, .45f, EDuckVfxShape::ShockwaveRing);
		MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast"), 1.f, .86f);
		ForceNetUpdate();
		return;
	}
}

void ADuckBossCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!HasAuthority() || IsDead() || Move != EDuckBossMove::Airborne) return;
	GetCharacterMovement()->StopMovementImmediately();
	MulticastSpawnNiagara(Hit.ImpactPoint, FRotator::ZeroRotator, TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), 1.6f);
	MulticastSpawnVfx(Hit.ImpactPoint, GetSpellColor(), 40.f, 420.f, 0.34f, EDuckVfxShape::ImpactWave);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		if (FVector::Dist2D(It->GetCharacterMovement()->GetActorFeetLocation(), Hit.ImpactPoint) <= 380.f)
		{
			AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 0.95f, DuckTags::Damage_Fire, 0.f, this);
			const FVector Push = (It->GetActorLocation() - Hit.ImpactPoint).GetSafeNormal2D();
			if (!It->IsDead())
			{
				It->LaunchCharacter(Push * 820.f + FVector(0.f, 0.f, 260.f), true, true);
			}
		}
	}
	BeginQuake(Hit.ImpactPoint);
}

void ADuckBossCharacter::BeginQuake(const FVector& Point)
{
	Move = EDuckBossMove::Quake;
	MoveSubStep = 0;
	MoveSubStepsTotal = (BossPhase >= 3) ? 3 : 2;
	MoveTimer = .76f - .06f * (BossPhase - 1);
	LockedTarget = Point;
	MulticastSpawnThemedWarning(Point, GetSpellColor(), DuckBoss::QuakeRadius, MoveTimer, DuckBoss::GroundThemeForForm(Form));
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph"), .95f, .66f);
	ForceNetUpdate();
}

void ADuckBossCharacter::ApplyQuake()
{
	MulticastSpawnVfx(LockedTarget, GetSpellColor(), 60.f, DuckBoss::QuakeRadius, .42f, EDuckVfxShape::ImpactWave);
	MulticastSpawnVfx(LockedTarget, GetSpellColor(), 60.f, DuckBoss::QuakeRadius, .42f, EDuckVfxShape::ShockwaveRing);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam"), .98f, .68f + 0.06f * MoveSubStep);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const FVector Feet = It->GetCharacterMovement()->GetActorFeetLocation();
		if (FVector::Dist2D(Feet, LockedTarget) > DuckBoss::QuakeRadius) continue;
		if (GetWorld()->LineTraceTestByObjectType(LockedTarget + FVector::UpVector * 85.f,
			It->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		It->ClientPunchCamera(FVector::UpVector, 6.5f, .14f);
		if (FMath::Abs(Feet.Z - LockedTarget.Z) > 68.f) continue;
		AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 1.12f, DuckTags::Damage_Fire, 0.f, this);
	}
}

void ADuckBossCharacter::FirePulseWaveBeat(int32 BeatIndex)
{
	static constexpr float InnerRadii[3] = { 0.f, 440.f, 900.f };
	static constexpr float OuterRadii[3] = { 520.f, 980.f, 1480.f };
	const int32 Idx = FMath::Clamp(BeatIndex, 0, 2);
	const float InnerR = InnerRadii[Idx];
	const float OuterR = OuterRadii[Idx];

	if (Idx == 0)
	{
		MulticastSpawnVfx(SpellAnchor, GetSpellColor(), 50.f, OuterR, 0.34f, EDuckVfxShape::ImpactWave);
	}
	MulticastSpawnVfx(SpellAnchor, GetSpellColor(), FMath::Max(45.f, InnerR), OuterR, 0.36f, EDuckVfxShape::ShockwaveRing);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact"), 0.88f, 0.90f + 0.10f * Idx);

	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const FVector Feet = It->GetCharacterMovement()->GetActorFeetLocation();
		const double Dist = FVector::Dist2D(Feet, SpellAnchor);
		if (Dist < InnerR || Dist > OuterR) continue;
		if (GetWorld()->LineTraceTestByObjectType(SpellAnchor + FVector::UpVector * 85.f,
			It->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		It->ClientPunchCamera(FVector::UpVector, 4.5f, 0.11f);
		if (FMath::Abs(Feet.Z - SpellAnchor.Z) > 68.f) continue;
		AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 0.88f + 0.05f * Idx, DuckTags::Damage_Arcane, 0.f, this);
	}
}

void ADuckBossCharacter::FireSpiralBarrageBeat(int32 BeatIndex)
{
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 90.f;
	const int32 BoltCount = 8 + BossPhase * 2;
	const float Step = 360.f / FMath::Max(1, BoltCount);
	const float BaseYaw = (LockedTarget - GetActorLocation()).Rotation().Yaw + ((BeatIndex % 2 == 0) ? 18.f : -18.f) * (BeatIndex + 1);
	const float Speed = 1450.f + 70.f * BossPhase;
	const float CurveRate = (BossPhase >= 2) ? ((BeatIndex % 2 == 0) ? 28.f : -28.f) : 0.f;
	const float SpawnOffset = GetCapsuleComponent()->GetScaledCapsuleRadius() + 22.f;

	for (int32 I = 0; I < BoltCount; ++I)
	{
		const FRotator Rot(0.f, BaseYaw + I * Step, 0.f);
		SpawnBossProjectile(
			Origin + Rot.Vector() * SpawnOffset,
			Rot,
			Speed,
			0.85f,
			DuckTags::Damage_Arcane,
			EDuckProjectileStyle::CrystalShard,
			1.18f,
			CurveRate,
			0.f,
			CurveRate != 0.f ? 0.72f : 0.f);
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast"), 0.85f, 0.92f + 0.08f * BeatIndex);
}

void ADuckBossCharacter::FireGroundSpikeStep(int32 StepIndex)
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector AimLoc = Target ? PredictTargetLocation(Target, 1600.f, 0.45f) : LockedTarget;
	FVector StepDir = (AimLoc - SpellAnchor).GetSafeNormal2D();
	if (StepDir.IsNearlyZero()) StepDir = GetActorForwardVector().GetSafeNormal2D();

	const float Advance = FMath::Clamp(static_cast<float>(FVector::Dist2D(SpellAnchor, AimLoc)), 240.f, 340.f);
	SpellAnchor += StepDir * Advance;

	FVector FloorPoint;
	if (ProjectToBossFloor(SpellAnchor, FloorPoint))
	{
		SpellAnchor = FloorPoint;
		SpawnBossHazard(
			FloorPoint,
			220.f,
			0.62f,
			BossPhase >= 3 ? 1.5f : 0.f,
			0.92f,
			EDuckHazardVisualStyle::GroundSpike,
			DuckTags::Damage_Frost,
			true,
			true,
			520.f,
			TEXT("/Game/Duck/Audio/SFX_FrostShatter.SFX_FrostShatter"),
			0.92f + 0.03f * StepIndex);
	}
}

void ADuckBossCharacter::FireFrostCrescents()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector AimLoc = Target ? PredictTargetLocation(Target, 1500.f, 0.65f) : LockedTarget;
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 90.f;
	const float BaseYaw = (AimLoc - Origin).Rotation().Yaw;
	const int32 Count = 3 + BossPhase * 2;
	const float HalfFan = (BossPhase == 1) ? 34.f : (BossPhase == 2 ? 44.f : 52.f);
	const float SpawnOffset = GetCapsuleComponent()->GetScaledCapsuleRadius() + 24.f;

	for (int32 I = 0; I < Count; ++I)
	{
		const float Alpha = (Count > 1) ? (static_cast<float>(I) / static_cast<float>(Count - 1)) : 0.5f;
		const float YawOff = FMath::Lerp(-HalfFan, HalfFan, Alpha);
		const FRotator Rot(0.f, BaseYaw + YawOff, 0.f);
		float Curve = 0.f;
		if (BossPhase >= 2 && FMath::Abs(YawOff) > 12.f)
		{
			Curve = (YawOff < 0.f) ? 30.f : -30.f;
		}
		SpawnBossProjectile(
			Origin + Rot.Vector() * SpawnOffset,
			Rot,
			1500.f,
			0.90f,
			DuckTags::Damage_Frost,
			EDuckProjectileStyle::CrescentWave,
			1.36f,
			Curve,
			0.f,
			Curve != 0.f ? 0.65f : 0.f,
			34.f,
			true);
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_EnergyWaveSlash.SFX_EnergyWaveSlash"), 0.90f, 0.82f);
}

void ADuckBossCharacter::SpawnBlizzardZones()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector Focus = Target ? Target->GetCharacterMovement()->GetActorFeetLocation() : LockedTarget;
	const FVector Forward = (Focus - GetActorLocation()).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward.IsNearlyZero() ? FVector::ForwardVector : Forward);
	const int32 Count = (BossPhase >= 2) ? 3 : 2;
	const FVector Offsets[3] = {
		Side * 420.f + Forward * 180.f,
		-Side * 420.f + Forward * 180.f,
		Forward * -260.f
	};

	for (int32 I = 0; I < Count; ++I)
	{
		FVector FloorPt;
		if (ProjectToBossFloor(Focus + Offsets[I], FloorPt))
		{
			SpawnBossHazard(
				FloorPt,
				390.f,
				0.90f,
				4.5f,
				0.68f,
				EDuckHazardVisualStyle::LingeringPool,
				DuckTags::Damage_Frost,
				true,
				false,
				0.f,
				TEXT("/Game/Duck/Audio/SFX_FrostShatter.SFX_FrostShatter"),
				0.84f);
		}
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast"), 0.90f, 0.78f);
}

void ADuckBossCharacter::FireEclipseVolley()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector AimLoc = Target ? PredictTargetLocation(Target, 1620.f, 0.72f) : LockedTarget;
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 90.f;
	const float BaseYaw = (AimLoc - Origin).Rotation().Yaw;
	const float SpawnOffset = GetCapsuleComponent()->GetScaledCapsuleRadius() + 24.f;

	// Pincer curving CrescentWave blades converging on predicted path!
	static constexpr float PincerYaws[4] = { -38.f, -24.f, 24.f, 38.f };
	static constexpr float PincerCurves[4] = { 56.f, 44.f, -44.f, -56.f };
	for (int32 I = 0; I < 4; ++I)
	{
		const FRotator Rot(0.f, BaseYaw + PincerYaws[I], 0.f);
		SpawnBossProjectile(
			Origin + Rot.Vector() * SpawnOffset,
			Rot,
			1620.f,
			0.90f,
			DuckTags::Damage_Arcane,
			EDuckProjectileStyle::CrescentWave,
			1.26f,
			PincerCurves[I],
			0.f,
			0.65f,
			32.f,
			true);
	}
	if (BossPhase >= 3)
	{
		const FRotator CenterRot(0.f, BaseYaw, 0.f);
		SpawnBossProjectile(
			Origin + CenterRot.Vector() * SpawnOffset,
			CenterRot,
			1900.f,
			0.92f,
			DuckTags::Damage_Arcane,
			EDuckProjectileStyle::CrystalShard,
			1.20f);
	}

	// Gentle-homing PrismOrb void spheres (dash cleanly breaks homing after 1.5s)!
	const int32 OrbCount = (BossPhase >= 3) ? 3 : 2;
	for (int32 I = 0; I < OrbCount; ++I)
	{
		const float OrbYawOffset = (OrbCount == 2) ? (I == 0 ? -48.f : 48.f) : (I == 0 ? -52.f : (I == 1 ? 0.f : 52.f));
		const FRotator OrbRot(0.f, BaseYaw + OrbYawOffset, 0.f);
		SpawnBossProjectile(
			Origin + OrbRot.Vector() * SpawnOffset + FVector::UpVector * 20.f,
			OrbRot,
			1550.f,
			0.86f,
			DuckTags::Damage_Arcane,
			EDuckProjectileStyle::PrismOrb,
			1.24f,
			0.f,
			0.f,
			0.f,
			24.f,
			true,
			Target,
			3.0f,
			1.5f);
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast"), 0.95f, 1.08f);
}

void ADuckBossCharacter::CastAstralCollapse()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector Focus = Target ? PredictTargetLocation(Target, 1100.f, 0.65f) : LockedTarget;
	const int32 PillarCount = FMath::Clamp(2 + BossPhase, 3, 5);
	const float RingRadius = 380.f;
	const float BaseYaw = (Focus - GetActorLocation()).Rotation().Yaw;

	for (int32 I = 0; I < PillarCount; ++I)
	{
		const FVector Offset = (I == 0)
			? FVector::ZeroVector
			: FRotator(0.f, BaseYaw + (360.f * (I - 1) / FMath::Max(1, PillarCount - 1)), 0.f).Vector() * RingRadius;
		FVector FloorPt;
		if (ProjectToBossFloor(Focus + Offset, FloorPt))
		{
			SpawnBossHazard(
				FloorPt,
				290.f,
				0.88f + I * 0.14f,
				4.0f,
				0.90f,
				EDuckHazardVisualStyle::SkyStrike,
				DuckTags::Damage_Arcane,
				true,
				false,
				0.f,
				TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast"),
				0.95f + 0.04f * I);
		}
	}
}

void ADuckBossCharacter::CastMagmaFissures()
{
	const FVector OriginFeet = GetCharacterMovement()->GetActorFeetLocation();
	const FVector AimDir = (LockedTarget - OriginFeet).GetSafeNormal2D();
	const float BaseYaw = AimDir.IsNearlyZero() ? GetActorRotation().Yaw : AimDir.Rotation().Yaw;
	const int32 LineCount = FMath::Clamp(3 + BossPhase, 4, 6);

	MulticastSpawnVfx(OriginFeet, GetSpellColor(), 45.f, 460.f, 0.34f, EDuckVfxShape::ImpactWave);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam"), 0.96f, 0.70f);

	for (int32 Line = 0; Line < LineCount; ++Line)
	{
		const FVector RayDir = FRotator(0.f, BaseYaw + (360.f * Line / LineCount), 0.f).Vector();
		for (int32 Step = 0; Step < 4; ++Step)
		{
			const FVector Probe = OriginFeet + RayDir * (380.f + Step * 360.f);
			FVector FloorPt;
			if (ProjectToBossFloor(Probe, FloorPt))
			{
				SpawnBossHazard(
					FloorPt,
					215.f,
					0.58f + Step * 0.22f,
					BossPhase >= 2 ? 1.8f : 0.f,
					0.95f,
					EDuckHazardVisualStyle::GroundSpike,
					DuckTags::Damage_Fire,
					false,
					true,
					650.f,
					TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst"),
					0.88f + 0.04f * Step);
			}
		}
	}
}

void ADuckBossCharacter::CastMeteorShower()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector TargetLoc = Target ? Target->GetCharacterMovement()->GetActorFeetLocation() : LockedTarget;
	const FVector VelDir = (Target && !Target->GetVelocity().IsNearlyZero())
		? Target->GetVelocity().GetSafeNormal2D()
		: (TargetLoc - GetActorLocation()).GetSafeNormal2D();
	const FVector Forward = VelDir.IsNearlyZero() ? GetActorForwardVector().GetSafeNormal2D() : VelDir;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	const int32 MeteorCount = FMath::Clamp(4 + BossPhase * 2, 6, 10);

	for (int32 I = 0; I < MeteorCount; ++I)
	{
		const float LeadDist = (I * 230.f) - 180.f;
		const float Lateral = (I == 0) ? 0.f : ((I % 2 == 0 ? 1.f : -1.f) * (180.f + (I / 2) * 140.f));
		FVector FloorPt;
		if (ProjectToBossFloor(TargetLoc + Forward * LeadDist + Right * Lateral, FloorPt))
		{
			SpawnBossHazard(
				FloorPt,
				285.f,
				0.88f + I * 0.18f,
				3.5f,
				0.92f,
				EDuckHazardVisualStyle::SkyStrike,
				DuckTags::Damage_Fire,
				false,
				false,
				0.f,
				TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst"),
				0.84f);
		}
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_EmberCast.SFX_EmberCast"), 0.92f, 0.76f);
}

void ADuckBossCharacter::FireMoltenCleavers()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector AimLoc = Target ? PredictTargetLocation(Target, 1450.f, 0.55f) : LockedTarget;
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 92.f;
	const float BaseYaw = (AimLoc - Origin).Rotation().Yaw;
	const int32 Count = 3 + BossPhase * 2;
	const float HalfFan = (BossPhase == 1) ? 38.f : (BossPhase == 2 ? 48.f : 56.f);
	const float SpawnOffset = GetCapsuleComponent()->GetScaledCapsuleRadius() + 26.f;

	for (int32 I = 0; I < Count; ++I)
	{
		const float Alpha = (Count > 1) ? (static_cast<float>(I) / static_cast<float>(Count - 1)) : 0.5f;
		const float YawOff = FMath::Lerp(-HalfFan, HalfFan, Alpha);
		const FRotator Rot(0.f, BaseYaw + YawOff, 0.f);
		SpawnBossProjectile(
			Origin + Rot.Vector() * SpawnOffset,
			Rot,
			1050.f,
			0.96f,
			DuckTags::Damage_Fire,
			EDuckProjectileStyle::CrescentWave,
			1.55f,
			0.f,
			650.f,
			0.f,
			38.f,
			false);
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst"), 0.95f, 0.78f);
}

void ADuckBossCharacter::FireFeatherBarrage(bool bIncludeOrbs)
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector AimLoc = Target ? PredictTargetLocation(Target, 1850.f, 0.75f) : LockedTarget;
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 90.f;
	const float BaseYaw = (AimLoc - Origin).Rotation().Yaw;
	const int32 BladeCount = FMath::Clamp(4 + BossPhase, 5, 7);
	const float HalfFan = 32.f + 6.f * BossPhase;
	const float SpawnOffset = GetCapsuleComponent()->GetScaledCapsuleRadius() + 24.f;

	for (int32 I = 0; I < BladeCount; ++I)
	{
		const float Alpha = (BladeCount > 1) ? (static_cast<float>(I) / static_cast<float>(BladeCount - 1)) : 0.5f;
		const float YawOff = FMath::Lerp(-HalfFan, HalfFan, Alpha);
		const FRotator Rot(0.f, BaseYaw + YawOff, 0.f);
		const float Curve = (FMath::Abs(YawOff) > 14.f) ? (YawOff < 0.f ? 26.f : -26.f) : 0.f;
		SpawnBossProjectile(
			Origin + Rot.Vector() * SpawnOffset,
			Rot,
			1850.f,
			0.92f,
			DuckTags::Damage_Lightning,
			EDuckProjectileStyle::CrescentWave,
			1.30f,
			Curve,
			0.f,
			Curve != 0.f ? 0.58f : 0.f,
			32.f,
			false);
	}

	if (bIncludeOrbs)
	{
		const int32 OrbCount = (BossPhase >= 2) ? 3 : 2;
		for (int32 I = 0; I < OrbCount; ++I)
		{
			const float OrbYaw = (OrbCount == 2) ? (I == 0 ? -42.f : 42.f) : (I == 0 ? -46.f : (I == 1 ? 0.f : 46.f));
			const float InitCurve = (OrbYaw < 0.f) ? 45.f : (OrbYaw > 0.f ? -45.f : 0.f);
			const FRotator OrbRot(0.f, BaseYaw + OrbYaw, 0.f);
			SpawnBossProjectile(
				Origin + OrbRot.Vector() * SpawnOffset + FVector::UpVector * 22.f,
				OrbRot,
				1580.f,
				0.88f,
				DuckTags::Damage_Lightning,
				EDuckProjectileStyle::PrismOrb,
				1.26f,
				InitCurve,
				0.f,
				InitCurve != 0.f ? 0.45f : 0.f,
				24.f,
				false,
				Target,
				2.8f,
				1.6f);
		}
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_EnergyWaveSlash.SFX_EnergyWaveSlash"), 0.92f, 1.12f);
}

void ADuckBossCharacter::CastCrowRifts()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector OriginFeet = GetCharacterMovement()->GetActorFeetLocation();
	const FVector AimLoc = Target ? PredictTargetLocation(Target, 1400.f, 0.65f) : LockedTarget;
	const FVector Forward = (AimLoc - OriginFeet).GetSafeNormal2D();
	const FVector Dir = Forward.IsNearlyZero() ? GetActorForwardVector().GetSafeNormal2D() : Forward;
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir);
	const int32 Pairs = FMath::Clamp(4 + BossPhase, 5, 7);
	const double DistToAim = FMath::Clamp(FVector::Dist2D(OriginFeet, AimLoc), 650.0, 2200.0);

	for (int32 SideIdx = 0; SideIdx < 2; ++SideIdx)
	{
		const float Sign = (SideIdx == 0) ? -1.f : 1.f;
		const FVector StartFlank = OriginFeet + Right * (Sign * 520.f) + Dir * 140.f;
		const FVector ConvergeEnd = OriginFeet + Dir * (DistToAim + 460.f) - Right * (Sign * 140.f);
		for (int32 I = 0; I < Pairs; ++I)
		{
			const float T = static_cast<float>(I) / static_cast<float>(FMath::Max(1, Pairs - 1));
			const FVector Probe = FMath::Lerp(StartFlank, ConvergeEnd, T);
			FVector FloorPt;
			if (ProjectToBossFloor(Probe, FloorPt))
			{
				SpawnBossHazard(
					FloorPt,
					215.f,
					0.72f + I * 0.14f,
					0.f,
					0.92f,
					EDuckHazardVisualStyle::GroundSpike,
					DuckTags::Damage_Lightning,
					false,
					true,
					550.f,
					TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc"),
					0.96f + 0.04f * I);
			}
		}
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast"), 0.92f, 0.90f);
}

void ADuckBossCharacter::FireSovereignGaleBeat(int32 BeatIndex)
{
	const float InnerR = (BeatIndex == 0) ? 0.f : 640.f;
	const float OuterR = (BeatIndex == 0) ? 720.f : 1320.f;

	if (BeatIndex == 0)
	{
		MulticastSpawnVfx(SpellAnchor, GetSpellColor(), 60.f, OuterR, 0.34f, EDuckVfxShape::ImpactWave);
	}
	MulticastSpawnVfx(SpellAnchor, GetSpellColor(), FMath::Max(50.f, InnerR), OuterR, 0.38f, EDuckVfxShape::ShockwaveRing);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast"), 0.95f, 0.85f + 0.15f * BeatIndex);

	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const FVector Feet = It->GetCharacterMovement()->GetActorFeetLocation();
		const double Dist = FVector::Dist2D(Feet, SpellAnchor);
		if (Dist < InnerR || Dist > OuterR) continue;
		if (GetWorld()->LineTraceTestByObjectType(SpellAnchor + FVector::UpVector * 85.f,
			It->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		It->ClientPunchCamera(FVector::UpVector, 5.f, 0.12f);
		if (FMath::Abs(Feet.Z - SpellAnchor.Z) > 68.f) continue;
		AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 0.90f + 0.05f * BeatIndex, DuckTags::Damage_Lightning, 0.f, this);
	}

	// Follow each gale pulse with aimed sweeping crescent wind-blades!
	ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector AimLoc = Target ? PredictTargetLocation(Target, 1750.f, 0.65f) : LockedTarget;
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 90.f;
	const float BaseYaw = (AimLoc - Origin).Rotation().Yaw;
	const int32 WaveCount = (BeatIndex == 0) ? 3 : 5;
	const float HalfFan = (BeatIndex == 0) ? 22.f : 36.f;
	const float SpawnOffset = GetCapsuleComponent()->GetScaledCapsuleRadius() + 24.f;
	for (int32 I = 0; I < WaveCount; ++I)
	{
		const float Alpha = (WaveCount > 1) ? (static_cast<float>(I) / static_cast<float>(WaveCount - 1)) : 0.5f;
		const FRotator Rot(0.f, BaseYaw + FMath::Lerp(-HalfFan, HalfFan, Alpha), 0.f);
		SpawnBossProjectile(
			Origin + Rot.Vector() * SpawnOffset,
			Rot,
			BeatIndex == 0 ? 1700.f : 1550.f,
			0.88f,
			DuckTags::Damage_Lightning,
			EDuckProjectileStyle::CrescentWave,
			1.32f,
			0.f,
			BeatIndex == 0 ? 0.f : 550.f,
			0.f,
			32.f,
			false);
	}
}

void ADuckBossCharacter::DrawStorm()
{
	const bool bIce = Move == EDuckBossMove::IceFront;
	auto Mark = [&](const FVector& Point, float Radius, float Delay, float ActiveDur, float DmgScale, EDuckHazardVisualStyle Style, bool bKnockback, float KnockbackStr)
	{
		FVector FloorPt;
		if (!ProjectToBossFloor(Point, FloorPt)) return;
		MoveTimer = FMath::Max(MoveTimer, Delay);
		SpawnBossHazard(
			FloorPt,
			Radius,
			Delay,
			ActiveDur,
			DmgScale,
			Style,
			bIce ? DuckTags::Damage_Frost : DuckTags::Damage_Lightning,
			bIce,
			bKnockback,
			KnockbackStr,
			bIce ? TEXT("/Game/Duck/Audio/SFX_FrostShatter.SFX_FrostShatter") : TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc"),
			bIce ? 0.90f : 1.02f);
	};

	const FVector Forward = (LockedTarget - GetActorLocation()).GetSafeNormal2D();
	const FVector Across = FVector::CrossProduct(FVector::UpVector, Forward.IsNearlyZero() ? FVector::ForwardVector : Forward);
	if (bIce)
	{
		// Advancing frost barrier rows with a readable shifting safe lane.
		const int32 BaseGap = (AttackIndex % 4 == 1) ? -1 : 1;
		for (int32 Row = 0; Row <= BossPhase; ++Row)
		{
			const int32 Gap = (BossPhase >= 2 && Row % 2 == 1) ? 0 : BaseGap;
			for (int32 Lane = -2; Lane <= 2; ++Lane)
			{
				if (Lane == Gap) continue;
				Mark(LockedTarget + Across * (Lane * 455.f) + Forward * (Row * 465.f),
					228.f, 1.02f + Row * .32f, 0.f, 0.88f, EDuckHazardVisualStyle::GroundSpike, false, 0.f);
			}
		}
	}
	else
	{
		// Malcor Nightfall: tighter lightning cage of SkyStrike bolts leaving electrified storm zones + massive center sky-pillar!
		const int32 Count = 8 + BossPhase;
		const float RingDelay = 1.04f - 0.08f * BossPhase;
		for (int32 I = 0; I < Count; ++I)
		{
			Mark(LockedTarget + Forward.RotateAngleAxis(360.f * I / Count, FVector::UpVector) * 540.f,
				205.f, RingDelay, 3.2f, 0.86f, EDuckHazardVisualStyle::SkyStrike, false, 0.f);
		}
		Mark(LockedTarget, 390.f, 1.66f - 0.08f * BossPhase, 0.f, 1.15f, EDuckHazardVisualStyle::SkyStrike, true, 780.f);
	}
}

void ADuckBossCharacter::DrawSigils()
{
	const bool bShadow = Form == EDuckBossForm::Eclipse;
	const bool bWarden = Form == EDuckBossForm::PrismWarden;
	const bool bFire = Form == EDuckBossForm::Caldera;

	// Every player is marked. Teammates standing together share seals, so a
	// group is never hit several times by the same cast.
	TArray<FVector> Seals;
	int32 SealsFromOthers = 0;
	auto IsShared = [&](const FVector& Point)
	{
		for (int32 I = 0; I < SealsFromOthers; ++I)
		{
			if (FVector::Dist2D(Seals[I], Point) < 210.) return true;
		}
		Seals.Add(Point);
		return false;
	};

	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		SealsFromOthers = Seals.Num();
		const FVector Feet = It->GetCharacterMovement()->GetActorFeetLocation();
		const FVector VelDir = It->GetVelocity().GetSafeNormal2D();
		const FVector EscapeDir = VelDir.IsNearlyZero() ? (Feet - GetActorLocation()).GetSafeNormal2D() : VelDir;
		const FVector Right = FVector::CrossProduct(FVector::UpVector, EscapeDir.IsNearlyZero() ? FVector::ForwardVector : EscapeDir);

		if (bShadow)
		{
			// Veil of the Eclipse: fast staggered X-shaped / converging pincer lines of GroundSpike violet seals!
			const int32 ArmSteps = 2 + BossPhase;
			for (int32 Step = 0; Step < ArmSteps; ++Step)
			{
				const float Dist = (Step == 0) ? 0.f : (Step * 330.f);
				const float Delay = 0.82f + Step * 0.14f;
				const int32 Branches = (Step == 0) ? 1 : 4;
				for (int32 B = 0; B < Branches; ++B)
				{
					FVector Dir = FVector::ZeroVector;
					if (Step > 0)
					{
						const float FwdSign = (B < 2) ? 1.f : -1.f;
						const float SideSign = (B % 2 == 0) ? 1.f : -1.f;
						Dir = (EscapeDir * FwdSign + Right * SideSign).GetSafeNormal2D();
					}
					FVector FloorPt;
					if (ProjectToBossFloor(Feet + Dir * Dist, FloorPt) && !IsShared(FloorPt))
					{
						MoveTimer = FMath::Max(MoveTimer, Delay);
						SpawnBossHazard(FloorPt, 225.f, Delay, 0.f, 0.94f, EDuckHazardVisualStyle::GroundSpike,
							DuckTags::Damage_Arcane, false, false, 0.f, TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast"), 1.06f);
					}
				}
			}
		}
		else if (bWarden)
		{
			// Prism Warden: predictive line of golden SkyStrike lances along the player's movement vector!
			const int32 LanceCount = 3 + BossPhase;
			const float LeadStep = 340.f;
			for (int32 I = 0; I < LanceCount; ++I)
			{
				const FVector Probe = Feet + EscapeDir * (I * LeadStep);
				FVector FloorPt;
				if (ProjectToBossFloor(Probe, FloorPt) && !IsShared(FloorPt))
				{
					const float Delay = 0.92f + I * 0.16f;
					MoveTimer = FMath::Max(MoveTimer, Delay);
					SpawnBossHazard(FloorPt, 245.f, Delay, BossPhase >= 2 ? 2.0f : 0.f, 0.96f,
						EDuckHazardVisualStyle::SkyStrike, DuckTags::Damage_Arcane, false, false, 0.f,
						TEXT("/Game/Duck/Audio/SFX_RuneBreak.SFX_RuneBreak"), 0.92f + 0.04f * I);
				}
			}
		}
		else
		{
			const int32 Extra = BossPhase;
			for (int32 I = 0; I <= Extra; ++I)
			{
				FVector FloorPt;
				if (ProjectToBossFloor(Feet + EscapeDir * (I * 440.f), FloorPt) && !IsShared(FloorPt))
				{
					const float Delay = 1.08f + I * 0.17f;
					MoveTimer = FMath::Max(MoveTimer, Delay);
					SpawnBossHazard(FloorPt, bFire ? 305.f : 245.f, Delay, bFire ? 2.5f : 0.f, 0.95f,
						EDuckHazardVisualStyle::SkyStrike, GetBossElementTag(), false, false, 0.f, NAME_None, 1.f);
				}
			}
		}
	}
}

void ADuckBossCharacter::FireRadialBoltVolley(int32 BoltCount, float AngleOffset)
{
	// Fire at player height so shots can actually cross the deck and be jumped.
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 90.f;
	const float Step = 360.f / FMath::Max(1, BoltCount);
	const float SpawnOffset = GetCapsuleComponent()->GetScaledCapsuleRadius() + 21.f;
	for (int32 I = 0; I < BoltCount; ++I)
	{
		const FRotator Rot(0.f, AngleOffset + I * Step, 0.f);
		SpawnBossProjectile(
			Origin + Rot.Vector() * SpawnOffset,
			Rot,
			1280.f + 75.f * BossPhase,
			0.88f,
			GetBossElementTag(),
			EDuckProjectileStyle::Bolt,
			1.10f);
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast"), .85f, .71f);
}

void ADuckBossCharacter::SyncBossStateToGameState()
{
	if (ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>())
	{
		FString GimmickHint;
		const bool bBarrier = GimmickState == EDuckBossGimmickState::PylonBarrierPhase;
		if (GimmickState == EDuckBossGimmickState::ShatteredVulnerable)
		{
			GimmickHint = FString::Printf(TEXT("SHATTERED! +50%% DAMAGE (%.1fs)"), ShatteredTimer);
		}
		else
		{
			const TCHAR* Tell = TEXT("");
			switch (Move)
			{
			case EDuckBossMove::Sweep:          Tell = TEXT("SWEEP  ·  JUMP OR DASH OUT"); break;
			case EDuckBossMove::Rush:           Tell = TEXT("RUSH  ·  SIDESTEP"); break;
			case EDuckBossMove::RushImpact:     Tell = TEXT("SLAM  ·  LEAVE THE RING"); break;
			case EDuckBossMove::PrismRays:      Tell = TEXT("PRISM RAYS  ·  TAKE COVER"); break;
			case EDuckBossMove::BoltNova:       Tell = TEXT("NOVA  ·  JUMP THE BOLTS"); break;
			case EDuckBossMove::IceFront:       Tell = TEXT("ICE FRONT  ·  FIND THE GAP"); break;
			case EDuckBossMove::Nightfall:      Tell = TEXT("NIGHTFALL  ·  DASH OUT OF THE RING"); break;
			case EDuckBossMove::Starfall:       Tell = TEXT("STARFALL  ·  LEAVE THE SEALS"); break;
			case EDuckBossMove::Moonstep:       Tell = TEXT("MOONSTEP  ·  WATCH THE FLANKS"); break;
			case EDuckBossMove::Vault:
			case EDuckBossMove::Airborne:       Tell = TEXT("SKYFALL  ·  MOVE AWAY"); break;
			case EDuckBossMove::Quake:          Tell = TEXT("QUAKE  ·  JUMP OR CLIMB"); break;
			case EDuckBossMove::PulseWaves:     Tell = TEXT("PULSE WAVES  ·  JUMP THE RINGS"); break;
			case EDuckBossMove::SpiralBarrage:  Tell = TEXT("SPIRAL BARRAGE  ·  WEAVE THE SHARDS"); break;
			case EDuckBossMove::GroundSpikes:   Tell = TEXT("PERMAFROST SPIKES  ·  KEEP MOVING"); break;
			case EDuckBossMove::FrostCrescents: Tell = TEXT("FROST CRESCENTS  ·  DODGE THE ARC"); break;
			case EDuckBossMove::BlizzardZones:  Tell = TEXT("BLIZZARD ZONES  ·  REPOSITION"); break;
			case EDuckBossMove::EclipseVolley:  Tell = TEXT("ECLIPSE VOLLEY  ·  DASH THE PINCER"); break;
			case EDuckBossMove::AstralCollapse: Tell = TEXT("ASTRAL COLLAPSE  ·  LEAVE THE PILLARS"); break;
			case EDuckBossMove::MagmaFissures:  Tell = TEXT("MAGMA FISSURES  ·  STEP BETWEEN CRACKS"); break;
			case EDuckBossMove::MeteorShower:   Tell = TEXT("METEOR SHOWER  ·  OUTRUN THE SKY"); break;
			case EDuckBossMove::MoltenCleavers: Tell = TEXT("MOLTEN CLEAVERS  ·  DODGE THE WAVES"); break;
			case EDuckBossMove::FeatherBarrage: Tell = TEXT("FEATHER BARRAGE  ·  STRAFE THE ORBS"); break;
			case EDuckBossMove::CrowRifts:      Tell = TEXT("CROW RIFTS  ·  ESCAPE THE CONVERGENCE"); break;
			case EDuckBossMove::SovereignGale:  Tell = TEXT("SOVEREIGN GALE  ·  JUMP THE STORM"); break;
			case EDuckBossMove::Recover:        Tell = TEXT("RECOVERING"); break;
			default: break;
			}
			GimmickHint = bBarrier ? FString::Printf(TEXT("BREAK PYLONS (%d)"), RemainingActivePylons)
				: FString::Printf(TEXT("PHASE %d"), BossPhase);
			if (*Tell) GimmickHint += FString::Printf(TEXT("  —  %s"), Tell);
		}

		GS->UpdateBossHudState(true, DisplayTitle, GimmickHint, GetHealthPercent(), bBarrier);
	}
}

void ADuckBossCharacter::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;

	// Delayed casts must never detonate under the party while they collect loot.
	for (TActorIterator<ADuckHazardZone> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}
	for (TActorIterator<ADuckProjectile> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}

	for (const TWeakObjectPtr<ADuckBossPylon>& WeakP : ArenaPylons)
	{
		if (ADuckBossPylon* P = WeakP.Get())
		{
			P->DeactivatePylon();
		}
	}

	if (ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>())
	{
		GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);
	}

	MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.0f, 0.85f, 0.2f, 1.f), 80.f, 950.f, 0.85f, EDuckVfxShape::ShockwaveRing);

	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->OnBossDefeated(GetActorLocation());
	}

	Super::HandleEnemyDeath(KillerActor, Causer, KillingDamage);
}
