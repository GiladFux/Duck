#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckEnemyAIController.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckWorldBuilder.h"
#include "AbilitySystemGlobals.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "World/DuckLootPickup.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlayerState.h"
#include "Character/DuckPlayerCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"

namespace DuckEnemyPartMounts
{
	static const FVector SwarmerClawLOffset(34.f, -30.f, 102.9f);
	static const FVector SwarmerClawROffset(34.f, 30.f, 102.9f);
	static const FVector SpitterWingLOffset(-14.f, -16.f, 145.f);
	static const FVector SpitterWingROffset(-14.f, 16.f, 145.f);
	static const FVector ChargerHaloOffset(-58.f, 0.f, 188.f);
	static const FVector WeaverRingOffset(-10.f, 0.f, 148.f);
	static const FVector WraithLanternLOffset(18.f, -52.f, 148.f);
	static const FVector WraithLanternROffset(18.f, 52.f, 148.f);
	static const FVector SentinelShieldLOffset(22.f, -72.f, 138.f);
	static const FVector SentinelShieldROffset(22.f, 72.f, 138.f);
	static const FVector TenguWingLOffset(-16.f, -26.f, 136.f);
	static const FVector TenguWingROffset(-16.f, 26.f, 136.f);
	static constexpr float EliteCrownBaseZ = 255.f;
}

ADuckEnemyCharacter::ADuckEnemyCharacter()
{
	AIControllerClass = ADuckEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	AbilitySystemComponent = CreateDefaultSubobject<UDuckAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

	AttributeSet = CreateDefaultSubobject<UDuckAttributeSet>(TEXT("AttributeSet"));

	EliteCrownMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EliteCrownMesh"));
	EliteCrownMesh->SetupAttachment(StylizedRigRoot);
	EliteCrownMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EliteCrownMesh->SetRelativeLocation(FVector(0.f, 0.f, DuckEnemyPartMounts::EliteCrownBaseZ));
	EliteCrownMesh->SetRelativeScale3D(FVector(1.0f));
	EliteCrownMesh->SetVisibility(false);

	AmbientAuraComp = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AmbientAuraComp"));
	AmbientAuraComp->SetupAttachment(StylizedRigRoot);
	AmbientAuraComp->SetRelativeLocation(FVector(0.f, 0.f, 92.f));
	AmbientAuraComp->bAutoActivate = false;

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 540.f, 0.f);
	bUseControllerRotationYaw = false;
}

void ADuckEnemyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckEnemyCharacter, EnemyId);
	DOREPLIFETIME(ADuckEnemyCharacter, EliteAffix);
	DOREPLIFETIME(ADuckEnemyCharacter, DisplayTitle);
}

void ADuckEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (!bIsBoss)
	{
		// The controller steers facing separately from travel to support strafing.
		GetCharacterMovement()->bOrientRotationToMovement = false;
		// A pack entering together should breathe, blink and step out of phase.
		const float Phase = FMath::FRandRange(0.f, 2.f * PI);
		GaitAnimTime = IdleBreathPhase = WingBeatPhase = WalkBobPhase = Phase;
		LastFootstepHalfCycle = FMath::FloorToInt(WalkBobPhase / PI);
		SpawnSettleTime = 0.48f;
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
		BindMoveSpeedAttribute(AbilitySystemComponent);
	}

	if (HasAuthority() && AttributeSet)
	{
		AttributeSet->OnDamageTaken.AddUObject(this, &ADuckEnemyCharacter::HandleDamageTaken);
		AttributeSet->OnOutOfHealth.AddUObject(this, &ADuckEnemyCharacter::HandleEnemyDeath);
	}

	RefreshEnemyVisuals();
}

void ADuckEnemyCharacter::InitializeEnemy(UDuckEnemyData* InData, float ThreatLevel, EDuckEliteAffix InAffix)
{
	EnemyData = InData;
	EnemyId = InData ? InData->GetPrimaryAssetId().PrimaryAssetName : NAME_None;
	EliteAffix = InAffix;

	if (!HasAuthority() || !InData || !AttributeSet)
	{
		RefreshEnemyVisuals();
		return;
	}

	// Gentle stat curve so difficulty comes primarily from enemy archetypes, elites, and stage themes
	const float HealthMult = (1.0f + (ThreatLevel - 1.0f) * 0.22f) * (InAffix != EDuckEliteAffix::None ? 1.75f : 1.0f);
	const float DmgMult = (1.0f + (ThreatLevel - 1.0f) * 0.14f) * (InAffix != EDuckEliteAffix::None ? 1.25f : 1.0f);

	AttributeSet->InitMaxHealth(FMath::RoundToFloat(InData->BaseHealth * HealthMult));
	AttributeSet->InitHealth(AttributeSet->GetMaxHealth());
	AttributeSet->InitAttackPower(InData->BaseAttackPower * DmgMult);
	AttributeSet->InitArmor(InData->BaseArmor + (InAffix != EDuckEliteAffix::None ? 12.f : 0.f));
	AttributeSet->InitMoveSpeed(InData->MoveSpeed * (InAffix == EDuckEliteAffix::Voltaic ? 1.15f : 1.0f));
	GetCharacterMovement()->MaxWalkSpeed = AttributeSet->GetMoveSpeed();

	FString Prefix;
	switch (InAffix)
	{
	case EDuckEliteAffix::Blazing:  Prefix = TEXT("Blazing ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Blazing); break;
	case EDuckEliteAffix::Voltaic:  Prefix = TEXT("Voltaic ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Voltaic); break;
	case EDuckEliteAffix::Glacial:  Prefix = TEXT("Glacial ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Glacial); break;
	case EDuckEliteAffix::Vampiric: Prefix = TEXT("Vampiric "); AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Vampiric); break;
	default: break;
	}
	DisplayTitle = Prefix + InData->DisplayName.ToString();

	RefreshEnemyVisuals();
}

void ADuckEnemyCharacter::OnRep_EnemyConfig()
{
	if (EnemyId.IsNone()) return;
	if (const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(this))
	{
		for (UDuckEnemyData* Entry : Registry->GetAllEnemies())
		{
			if (Entry && Entry->GetPrimaryAssetId().PrimaryAssetName == EnemyId)
			{
				EnemyData = Entry;
				RefreshEnemyVisuals();
				return;
			}
		}
	}
}

void ADuckEnemyCharacter::RefreshEnemyVisuals()
{
	if (!EnemyData) return;

	const bool bIsElite = (EliteAffix != EDuckEliteAffix::None);
	const float FinalScale = EnemyData->Scale * (bIsElite ? 1.28f : 1.0f);
	SetActorScale3D(FVector(FinalScale));

	const FLinearColor Accent = bIsElite ? DuckColors::GetEliteColor(EliteAffix) : EnemyData->AccentColor;
	SetStylizedColors(EnemyData->PrimaryColor, Accent);

	FString EnemyMeshPath;
	FString AuraPath;
	ClearArticulatedParts();
	CrownBaseZ = DuckEnemyPartMounts::EliteCrownBaseZ;

	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::Swarmer:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemySwarmer.SM_EnemySwarmer");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Cinder.NS_EnemyAura_Cinder");
		LocomotionGait = EDuckLocomotionGait::PredatorStalk;
		break;
	case EDuckEnemyBehavior::Spitter:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemySpitter.SM_EnemySpitter");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Jade.NS_EnemyAura_Jade");
		LocomotionGait = EDuckLocomotionGait::SeraphHover;
		break;
	case EDuckEnemyBehavior::Charger:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyCharger.SM_EnemyCharger");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Magma.NS_EnemyAura_Magma");
		LocomotionGait = EDuckLocomotionGait::BehemothStomp;
		break;
	case EDuckEnemyBehavior::Weaver:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyWeaver.SM_EnemyWeaver");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void");
		LocomotionGait = EDuckLocomotionGait::OracleLevitate;
		break;
	case EDuckEnemyBehavior::LanternWraith:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyWraith.SM_EnemyWraith");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Cinder.NS_EnemyAura_Cinder");
		LocomotionGait = EDuckLocomotionGait::WraithFloat;
		break;
	case EDuckEnemyBehavior::TerracottaSentinel:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemySentinel.SM_EnemySentinel");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Jade.NS_EnemyAura_Jade");
		LocomotionGait = EDuckLocomotionGait::SentinelMarch;
		break;
	case EDuckEnemyBehavior::StormTengu:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyTengu.SM_EnemyTengu");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Voltaic.NS_EnemyAura_Voltaic");
		LocomotionGait = EDuckLocomotionGait::TenguSkim;
		break;
	case EDuckEnemyBehavior::EmberJackal:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyJackal.SM_EnemyJackal");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Cinder.NS_EnemyAura_Cinder");
		LocomotionGait = EDuckLocomotionGait::JackalBound;
		CrownBaseZ = 158.f;
		break;
	case EDuckEnemyBehavior::MoonMoth:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyMoth.SM_EnemyMoth");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void");
		LocomotionGait = EDuckLocomotionGait::MothFlutter;
		CrownBaseZ = 162.f;
		break;
	default:
		break;
	}
	if (!EnemyMeshPath.IsEmpty())
	{
		TryApplyCustomMesh(EnemyMeshPath, 1.0f);
	}

	// Mount creature-specific articulated limbs/wings/halos/gyro-rings/lanterns/shields
	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::Swarmer:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Swarmer_ClawL.SM_Swarmer_ClawL"), DuckEnemyPartMounts::SwarmerClawLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Swarmer_ClawR.SM_Swarmer_ClawR"), DuckEnemyPartMounts::SwarmerClawROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::Spitter:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Spitter_WingL.SM_Spitter_WingL"), DuckEnemyPartMounts::SpitterWingLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Spitter_WingR.SM_Spitter_WingR"), DuckEnemyPartMounts::SpitterWingROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::Charger:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Charger_Halo.SM_Charger_Halo"), DuckEnemyPartMounts::ChargerHaloOffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::Weaver:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Weaver_RingOuter.SM_Weaver_RingOuter"), DuckEnemyPartMounts::WeaverRingOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Weaver_RingInner.SM_Weaver_RingInner"), DuckEnemyPartMounts::WeaverRingOffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::LanternWraith:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Wraith_LanternL.SM_Wraith_LanternL"), DuckEnemyPartMounts::WraithLanternLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Wraith_LanternR.SM_Wraith_LanternR"), DuckEnemyPartMounts::WraithLanternROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::TerracottaSentinel:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Sentinel_ShieldL.SM_Sentinel_ShieldL"), DuckEnemyPartMounts::SentinelShieldLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Sentinel_ShieldR.SM_Sentinel_ShieldR"), DuckEnemyPartMounts::SentinelShieldROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::StormTengu:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Tengu_WingL.SM_Tengu_WingL"), DuckEnemyPartMounts::TenguWingLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Tengu_WingR.SM_Tengu_WingR"), DuckEnemyPartMounts::TenguWingROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::EmberJackal:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Jackal_LegFront.SM_Jackal_LegFront"), FVector(43,-20,62), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Jackal_LegFront.SM_Jackal_LegFront"), FVector(43, 20,62), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_Jackal_LegRear.SM_Jackal_LegRear"), FVector(-43,-20,62), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_Jackal_LegRear.SM_Jackal_LegRear"), FVector(-43, 20,62), FRotator::ZeroRotator, 1.f);
		break;
	case EDuckEnemyBehavior::MoonMoth:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Moth_WingL.SM_Moth_WingL"), FVector(0,-14,78), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Moth_WingR.SM_Moth_WingR"), FVector(0, 14,78), FRotator::ZeroRotator, 1.f);
		break;
	default:
		break;
	}

	// Preserve the authored stone, silk and metal. Only glowing inlays participate in charge pulses.
	LuminousSlots.Reset();
	for (UMaterialInstanceDynamic* Slot : CustomMeshMIDs)
	{
		float Intensity = 0.f;
		if (Slot && Slot->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("EmissiveIntensity")), Intensity) && Intensity > .01f)
		{
			LuminousSlots.Add(FLuminousSlot{Slot, Intensity});
			if (bIsElite) Slot->SetVectorParameterValue(TEXT("EmissiveColor"), Accent);
		}
	}

	// Reserve the dense smoke veil for elites. Ordinary enemies keep clean silhouettes in packs.
	if (!bIsElite && AmbientAuraComp) AmbientAuraComp->Deactivate();
	if (bIsElite && AmbientAuraComp && !AuraPath.IsEmpty())
	{
		UNiagaraSystem* AuraSystem = LoadObject<UNiagaraSystem>(nullptr, *AuraPath);
		if (!AuraSystem && EnemyData->BehaviorType == EDuckEnemyBehavior::StormTengu)
		{
			AuraSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void"));
		}
		if (AuraSystem)
		{
			if (AmbientAuraComp->GetAsset() != AuraSystem)
			{
				AmbientAuraComp->SetAsset(AuraSystem);
			}
			AmbientAuraComp->Activate(true);
		}
	}

	if (EliteCrownMesh)
	{
		EliteCrownMesh->SetVisibility(bIsElite);
		if (bIsElite)
		{
			if (UStaticMesh* CrownMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_EliteHaloCrown.SM_EliteHaloCrown")))
			{
				EliteCrownMesh->SetStaticMesh(CrownMesh);
				EliteCrownMesh->SetRelativeScale3D(FVector(1.0f));
			}
			else if (UStaticMesh* ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")))
			{
				EliteCrownMesh->SetStaticMesh(ConeMesh);
				EliteCrownMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.22f));
			}
			EliteCrownMesh->SetRelativeLocation(FVector(0.f, 0.f, CrownBaseZ));

			UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
			if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (BaseMat)
			{
				if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
				{
					MID->SetVectorParameterValue(TEXT("Color"), Accent * 3.f);
					MID->SetVectorParameterValue(TEXT("EmissiveColor"), Accent * 1.85f);
					const int32 NumCrownMats = FMath::Max(1, EliteCrownMesh->GetNumMaterials());
					for (int32 SlotIdx = 0; SlotIdx < NumCrownMats; ++SlotIdx)
					{
						EliteCrownMesh->SetMaterial(SlotIdx, MID);
					}
				}
			}
		}
	}
}

void ADuckEnemyCharacter::UpdateOrnaments(float DeltaTime)
{
	LightUpdateIn -= DeltaTime;
	if (LightUpdateIn > 0.f || LuminousSlots.IsEmpty()) return;

	const bool bCharging = ActiveAnimAction == EDuckAnimAction::EnemyTelegraph;
	LightUpdateIn = bCharging ? .033f : .10f;
	const float Charge = bCharging ? FMath::SmoothStep(0.f, AnimDuration * .82f, AnimElapsed) : 0.f;
	const float Pulse = .83f + .14f * FMath::Sin(GaitAnimTime * 2.3f) + 1.55f * Charge;
	for (const FLuminousSlot& Slot : LuminousSlots)
	{
		if (UMaterialInstanceDynamic* Mat = Slot.Material.Get())
		{
			Mat->SetScalarParameterValue(TEXT("EmissiveIntensity"), Slot.Intensity * Pulse);
		}
	}
}

void ADuckEnemyCharacter::GetAdditionalRigAnimOffset(float DeltaTime, FVector& OutLocOffset, FRotator& OutRotOffset) const
{
	// A short settle on arrival and a small turn while watching the player.
	const float Entry = FMath::Clamp(SpawnSettleTime / .48f, 0.f, 1.f);
	const bool bHover = LocomotionGait == EDuckLocomotionGait::MothFlutter ||
		LocomotionGait == EDuckLocomotionGait::WraithFloat || LocomotionGait == EDuckLocomotionGait::SeraphHover ||
		LocomotionGait == EDuckLocomotionGait::OracleLevitate || LocomotionGait == EDuckLocomotionGait::TenguSkim;
	OutLocOffset.Z += Entry * (bHover ? 34.f : -8.f);
	OutRotOffset.Pitch -= 10.f * Entry;
	if (ActiveAnimAction == EDuckAnimAction::None)
	{
		const float Rest = 1.f - SmoothedMoveAlpha;
		OutRotOffset.Yaw += Rest * (4.f * FMath::Sin(GaitAnimTime * 1.4f) + 2.f * FMath::Sin(GaitAnimTime * 3.3f));
		OutRotOffset.Pitch += Rest * FMath::Sin(IdleBreathPhase + .65f) * 2.f;
	}
}

bool ADuckEnemyCharacter::IsAttackCommitted() const
{
	return WindupTime > 0.f || RecoveryTime > 0.f || bPouncing || bChargingNow || bSentinelSlamming || bTenguDiving;
}

void ADuckEnemyCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Client + Server visual animation: floating rotating Elite Halo Crown & death aura fade
	if (IsDead())
	{
		if (AmbientAuraComp && AmbientAuraComp->IsActive())
		{
			AmbientAuraComp->Deactivate();
		}
		return;
	}

	if (EliteCrownMesh && EliteCrownMesh->IsVisible())
	{
		CrownAnimTime += DeltaTime;
		FRotator CrownRot = EliteCrownMesh->GetRelativeRotation();
		CrownRot.Yaw = FMath::Fmod(CrownRot.Yaw + DeltaTime * 55.f, 360.f);
		EliteCrownMesh->SetRelativeRotation(CrownRot);
		EliteCrownMesh->SetRelativeLocation(FVector(
			0.f,
			0.f,
			CrownBaseZ + FMath::Sin(CrownAnimTime * 2.8f) * 8.f));
	}

	if (!bIsBoss && EnemyData && GetNetMode() != NM_DedicatedServer)
	{
		SpawnSettleTime = FMath::Max(0.f, SpawnSettleTime - DeltaTime);
		UpdateOrnaments(DeltaTime);
	}

	if (!HasAuthority()) return;

	// Fell off the island: just remove it, so it stops counting as alive and drops nothing. The boss returns to its arena instead.
	if (!bIsBoss && GetActorLocation().Z < ADuckWorldBuilder::FallRescueZ)
	{
		Destroy();
		return;
	}

	RecoveryTime = FMath::Max(0.f, RecoveryTime - DeltaTime);
	if (WindupTime > 0.f)
	{
		WindupTime = FMath::Max(0.f, WindupTime - DeltaTime);
		if (WindupTime == 0.f)
		{
			ADuckPlayerCharacter* Target = Cast<ADuckPlayerCharacter>(WindupTarget.Get());
			if (Target && !Target->IsDead() && !AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
			{
				ReleaseAttack(Target, StrikePoint);
			}
			WindupTarget.Reset();
		}
	}

	// Obsidian Behemoth smoldering cinder wake after charge launch
	if (ChargeWakeTimer > 0.f)
	{
		ChargeWakeTimer = FMath::Max(0.f, ChargeWakeTimer - DeltaTime);
		ChargeWakeTickAccum += DeltaTime;
		if (ChargeWakeTickAccum >= 0.14f)
		{
			ChargeWakeTickAccum = 0.f;
			const FVector WakeLoc = GetActorLocation() - FVector(0.f, 0.f, 82.f);
			MulticastSpawnNiagara(WakeLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), 0.95f);
			MulticastSpawnNiagara(WakeLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), 1.25f);
		}
	}

	if (WraithBlinkCooldown > 0.f)
	{
		WraithBlinkCooldown = FMath::Max(0.f, WraithBlinkCooldown - DeltaTime);
	}

	// Terracotta Sentinel telegraphed Jade Earth-Slam resolution (0.65s wind-up -> 380 uu shockwave + 1.4x AP + knockback)
	if (bSentinelSlamming)
	{
		SentinelSlamTimer -= DeltaTime;
		if (SentinelSlamTimer <= 0.f)
		{
			bSentinelSlamming = false;
			RecoveryTime = 0.45f;
			const FVector SlamOrigin = GetActorLocation();
			const FLinearColor JadeCol(0.18f, 0.96f, 0.58f, 1.f);
			MulticastSpawnVfx(SlamOrigin - FVector(0.f, 0.f, 70.f), JadeCol, 35.f, 380.f, 0.42f, EDuckVfxShape::ShockwaveRing);
			MulticastSpawnNiagara(SlamOrigin - FVector(0.f, 0.f, 70.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), 1.25f);
			PlayAttackPulse(JadeCol);

			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(this);
			if (GetWorld()->OverlapMultiByChannel(Overlaps, SlamOrigin, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(380.f), Params))
			{
				TSet<AActor*> HitPlayers;
				for (const FOverlapResult& Res : Overlaps)
				{
					ADuckPlayerCharacter* Player = Cast<ADuckPlayerCharacter>(Res.GetActor());
					if (!Player || Player->IsDead() || HitPlayers.Contains(Player)) continue;
					HitPlayers.Add(Player);
					AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.4f, DuckTags::Damage_Physical, 0.f, this, nullptr);
					const FVector PushDir = (Player->GetActorLocation() - SlamOrigin).GetSafeNormal2D();
					Player->LaunchCharacter(PushDir * 720.f + FVector(0.f, 0.f, 290.f), false, false);
				}
			}
		}
	}

	// Storm Tengu telegraphed Lightning Dive-Slash resolution (0.38s telegraph -> 1450 launch + radial voltaic slash burst 1.3x AP)
	if (bTenguDiving)
	{
		TenguTelegraphTimer -= DeltaTime;
		if (TenguTelegraphTimer <= 0.f)
		{
			bTenguDiving = false;
			RecoveryTime = 0.48f;
			const FLinearColor VoltaicCol(0.25f, 0.88f, 1.0f, 1.f);
			LaunchCharacter(PendingDiveDir * 1450.f + FVector(0.f, 0.f, 110.f), true, false);
			const FVector SlashCenter = GetActorLocation() + PendingDiveDir * 140.f;
			MulticastSpawnSlashArc(SlashCenter + FVector(0.f, 0.f, 40.f), PendingDiveDir.Rotation(), VoltaicCol, 240.f, 0.26f, FMath::RandBool());
			MulticastSpawnVfx(SlashCenter, VoltaicCol, 25.f, 280.f, 0.34f, EDuckVfxShape::ShockwaveRing);
			MulticastSpawnNiagara(SlashCenter, PendingDiveDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.25f);
			PlayAttackPulse(VoltaicCol);

			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(this);
			if (GetWorld()->OverlapMultiByChannel(Overlaps, SlashCenter, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(280.f), Params))
			{
				TSet<AActor*> HitPlayers;
				for (const FOverlapResult& Res : Overlaps)
				{
					ADuckPlayerCharacter* Player = Cast<ADuckPlayerCharacter>(Res.GetActor());
					if (!Player || Player->IsDead() || HitPlayers.Contains(Player)) continue;
					HitPlayers.Add(Player);
					AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.3f, DuckTags::Damage_Lightning, 0.f, this, nullptr);
					Player->LaunchCharacter(PendingDiveDir * 520.f + FVector(0.f, 0.f, 220.f), false, false);
				}
			}
		}
	}

	// Charger telegraph & bull-rush resolution
	if (bChargingNow)
	{
		ChargerTelegraphTimer -= DeltaTime;
		if (ChargerTelegraphTimer <= 0.f)
		{
			bChargingNow = false;
			RecoveryTime = 0.62f;
			ChargeWakeTimer = 0.55f;
			ChargeWakeTickAccum = 0.f;
			LaunchCharacter(PendingChargeDir * 1550.f + FVector(0.f, 0.f, 120.f), true, false);
			MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.f, 0.35f, 0.1f, 1.f), 30.f, 220.f, 0.3f, EDuckVfxShape::ShockwaveRing);
			MulticastSpawnNiagara(GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact")), 0.85f);
			MulticastSpawnNiagara(GetActorLocation() - FVector(0.f, 0.f, 75.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), 1.15f);

			// Impact check along charge
			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(this);
			if (GetWorld()->OverlapMultiByChannel(Overlaps, GetActorLocation() + PendingChargeDir * 180.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(260.f), Params))
			{
				for (const FOverlapResult& Res : Overlaps)
				{
					if (ADuckPlayerCharacter* Player = Cast<ADuckPlayerCharacter>(Res.GetActor()))
					{
						AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.55f, DuckTags::Damage_Physical, 0.f, this, nullptr);
						Player->LaunchCharacter(PendingChargeDir * 800.f + FVector(0.f, 0.f, 320.f), false, false);
					}
				}
			}
		}
	}

	// Elite Affix passive world behaviors (mechanical difficulty!)
	if (EliteAffix != EDuckEliteAffix::None)
	{
		AffixTickTimer += DeltaTime;
		if (AffixTickTimer >= 2.8f)
		{
			AffixTickTimer = 0.f;
			if (EliteAffix == EDuckEliteAffix::Blazing)
			{
				// Drop burning trail zone behind Blazing Elite
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (ADuckHazardZone* FireZone = GetWorld()->SpawnActor<ADuckHazardZone>(GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
				{
					FireZone->ConfigureHazard(this, 160.f, 0.4f, 3.0f, 14.f, true, false, DuckColors::GetEliteColor(EDuckEliteAffix::Blazing), DuckTags::Damage_Fire);
				}
			}
			else if (EliteAffix == EDuckEliteAffix::Voltaic)
			{
				// Emit radial shock ring
				MulticastSpawnVfx(GetActorLocation(), DuckColors::GetEliteColor(EDuckEliteAffix::Voltaic), 25.f, 320.f, 0.35f, EDuckVfxShape::ShockwaveRing);
				for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
				{
					if (*It && !(*It)->IsDead() && FVector::Dist(GetActorLocation(), (*It)->GetActorLocation()) < 320.f)
					{
						AbilitySystemComponent->ApplyDamageToTarget(*It, 12.f, 0.35f, DuckTags::Damage_Lightning, 0.f, this, nullptr);
					}
				}
			}
			else if (EliteAffix == EDuckEliteAffix::Vampiric)
			{
				// Empower nearby allies with barrier
				MulticastSpawnVfx(GetActorLocation(), DuckColors::GetEliteColor(EDuckEliteAffix::Vampiric), 25.f, 380.f, 0.4f, EDuckVfxShape::ShockwaveRing);
				for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
				{
					if (*It && !(*It)->IsDead() && FVector::Dist(GetActorLocation(), (*It)->GetActorLocation()) < 450.f)
					{
						(*It)->GetDuckASC()->GrantTemporaryShield(25.f);
					}
				}
			}
		}
	}
}

void ADuckEnemyCharacter::PerformPrimaryEnemyAction(AActor* Target)
{
	if (!HasAuthority() || !Target || !EnemyData || IsDead() || IsAttackCommitted()) return;

	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		return;
	}

	// Commit the attack direction before the release frame. Sidestepping the
	// initial pose dodges the strike even if the caster is still tracking a player.
	StrikePoint = Target->GetActorLocation();
	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::Swarmer: WindupTime = .40f; break;
	case EDuckEnemyBehavior::Spitter: WindupTime = .45f; break;
	case EDuckEnemyBehavior::LanternWraith: WindupTime = .56f; break;
	case EDuckEnemyBehavior::EmberJackal:
		WindupTime = .48f;
		MulticastSpawnVfx(StrikePoint, EnemyData->AccentColor, 40.f, 195.f, WindupTime + .59f, EDuckVfxShape::ShockwaveRing);
		break;
	default: break;
	}
	if (WindupTime > 0.f)
	{
		WindupTarget = Target;
		GetCharacterMovement()->StopMovementImmediately();
		SetActorRotation((StrikePoint - GetActorLocation()).GetSafeNormal2D().Rotation());
		MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, WindupTime, EnemyData->AccentColor);
		return;
	}
	ReleaseAttack(Target, StrikePoint);
}

void ADuckEnemyCharacter::BeginPounce()
{
	constexpr float Flight = .59f;
	const FVector Delta = StrikePoint - GetActorLocation();
	FVector Velocity = Delta.GetSafeNormal2D() * FMath::Min(Delta.Size2D() / Flight, 1150.);
	Velocity.Z = FMath::Clamp(Delta.Z / Flight - .5 * GetCharacterMovement()->GetGravityZ() * Flight, 225., 460.);
	bPouncing = true;
	LaunchCharacter(Velocity, true, true);
	MulticastSpawnNiagara(GetCharacterMovement()->GetActorFeetLocation(), GetActorRotation(),
		TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst"), .68f);
}

void ADuckEnemyCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!HasAuthority() || !bPouncing) return;
	bPouncing = false;
	RecoveryTime = .54f;
	if (IsDead() || !EnemyData || AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned)) return;

	// Resolve at actual contact, so colliding with a ruin interrupts a pounce.
	const FVector Contact = Hit.ImpactPoint + FVector::UpVector * 8.f;
	MulticastSpawnVfx(Contact, EnemyData->AccentColor, 20.f, 195.f, .28f, EDuckVfxShape::ShockwaveRing);
	MulticastSpawnNiagara(Contact, GetActorRotation(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"), 1.4f);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, EnemyData->AccentColor);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Victim = *It;
		if (Victim->IsDead() || FVector::Dist2D(Contact, Victim->GetActorLocation()) > 195.f ||
			FMath::Abs(Victim->GetCharacterMovement()->GetActorFeetLocation().Z - Contact.Z) > 90.f) continue;
		if (!GetWorld()->LineTraceTestByObjectType(GetActorLocation(), Victim->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			AbilitySystemComponent->ApplyDamageToTarget(Victim, 0.f, 1.18f, DuckTags::Damage_Fire, 0.f, this, nullptr);
		}
	}
}

void ADuckEnemyCharacter::CastMoonBloom(const FVector& Center)
{
	// The two outer petals flare after the heart. Dodge through the open sides
	// of the crescent instead of running along the line of sigils.
	const FVector Forward = (Center - GetActorLocation()).GetSafeNormal2D();
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Forward);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, .91f, EnemyData->AccentColor);
	RecoveryTime = 1.16f;
	for (int32 Petal = -1; Petal <= 1; ++Petal)
	{
		const bool bHeart = Petal == 0;
		const FVector Mark = Center + Side * (Petal * 345.f) - Forward * (bHeart ? 0.f : 120.f);
		FHitResult Ground;
		if (!GetWorld()->LineTraceSingleByObjectType(Ground, Mark + FVector::UpVector * 100.f, Mark - FVector::UpVector * 540.f,
			FCollisionObjectQueryParams(ECC_WorldStatic)) || Ground.ImpactNormal.Z < .68f) continue;
		const FTransform GroundTransform(Ground.ImpactPoint);
		if (ADuckHazardZone* Bloom = GetWorld()->SpawnActorDeferred<ADuckHazardZone>(ADuckHazardZone::StaticClass(),
			GroundTransform, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			const FLinearColor Tint = bHeart ? EnemyData->AccentColor : FLinearColor(.48f, .39f, 1.f);
			// Configure before BeginPlay so the telegraph matches the visible radius and tint on the host too.
			Bloom->ConfigureHazard(this, bHeart ? 185.f : 145.f, bHeart ? .91f : 1.43f, 0.f,
				AttributeSet->GetAttackPower() * (bHeart ? 1.f : .72f), true, false, Tint, DuckTags::Damage_Arcane);
			Bloom->FinishSpawning(GroundTransform);
			MulticastSpawnBeam(GetActorLocation() + FVector::UpVector * 16.f, Ground.ImpactPoint, Tint, 5.f, .30f);
		}
	}
}

void ADuckEnemyCharacter::ReleaseAttack(AActor* Target, FVector AimPoint)
{
	const FVector MyLoc = GetActorLocation();
	const FVector TargetLoc = AimPoint;
	const FVector DirToTarget = (TargetLoc - MyLoc).GetSafeNormal();

	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::EmberJackal:
		BeginPounce();
		break;
	case EDuckEnemyBehavior::MoonMoth:
		CastMoonBloom(TargetLoc);
		break;
	case EDuckEnemyBehavior::Swarmer:
	{
		// Rift Stalker: predatory lunge with blazing crimson-amber SlashArc + cinder sparks!
		const FVector FlatDir = FVector(DirToTarget.X, DirToTarget.Y, 0.f).GetSafeNormal();
		const FLinearColor StalkerSlashColor(1.0f, 0.34f, 0.12f, 1.f);
		RecoveryTime = .30f;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, EnemyData->AccentColor);
		LaunchCharacter(FlatDir * 520.f + FVector(0.f, 0.f, 180.f), false, false);
		MulticastSpawnSlashArc(MyLoc + FlatDir * 95.f + FVector(0.f, 0.f, 45.f), FlatDir.Rotation(), StalkerSlashColor, 175.f, 0.24f, FMath::RandBool());
		MulticastSpawnNiagara(MyLoc + FlatDir * 85.f + FVector(0.f, 0.f, 45.f), FlatDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), 0.90f);
		PlayAttackPulse(EnemyData->AccentColor);
		const FVector ToVictim = Target->GetActorLocation() - MyLoc;
		if (ToVictim.Size() <= EnemyData->AttackRange + 45.f && FVector::DotProduct(FlatDir, ToVictim.GetSafeNormal2D()) > .35f &&
			!GetWorld()->LineTraceTestByObjectType(MyLoc, Target->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			AbilitySystemComponent->ApplyDamageToTarget(Target, 0.f, 1.0f, DuckTags::Damage_Physical, 0.f, this, nullptr);
			if (EliteAffix == EDuckEliteAffix::Glacial)
			{
				if (UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target)))
				{
					TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.2f, 0.6f);
				}
			}
		}
		break;
	}

	case EDuckEnemyBehavior::Spitter:
	{
		// Jade Seraph: luminous jade-emerald twin-burst (main fast bolt + slight offset arcane venom orb when Elite) + emerald muzzle sparks!
		const FVector Muzzle = MyLoc + DirToTarget * 75.f + FVector(0.f, 0.f, 55.f);
		const FLinearColor JadeColor(0.22f, 1.0f, 0.56f, 1.f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckProjectile* Proj = GetWorld()->SpawnActor<ADuckProjectile>(Muzzle, DirToTarget.Rotation(), Params))
		{
			Proj->ConfigureProjectile(
				this,
				0.f,
				1.0f,
				1500.f,
				JadeColor,
				false,
				DuckTags::Damage_Arcane,
				0.f);
		}
		if (EliteAffix != EDuckEliteAffix::None)
		{
			const FRotator OffsetRot = DirToTarget.Rotation() + FRotator(0.f, 8.f, 0.f);
			const FVector SideMuzzle = Muzzle + GetActorRightVector() * 28.f;
			if (ADuckProjectile* VenomOrb = GetWorld()->SpawnActor<ADuckProjectile>(SideMuzzle, OffsetRot, Params))
			{
				VenomOrb->ConfigureProjectile(
					this,
					0.f,
					0.75f,
					1280.f,
					FLinearColor(0.45f, 1.0f, 0.28f, 1.f),
					false,
					DuckTags::Damage_Arcane,
					0.f);
			}
		}
		MulticastSpawnNiagara(Muzzle, DirToTarget.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 0.90f);
		RecoveryTime = .26f;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, JadeColor);
		PlayAttackPulse(JadeColor);
		break;
	}

	case EDuckEnemyBehavior::Charger:
	{
		if (!bChargingNow)
		{
			bChargingNow = true;
			ChargerTelegraphTimer = 0.72f;
			PendingChargeDir = FVector(DirToTarget.X, DirToTarget.Y, 0.f).GetSafeNormal();
			MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, 0.70f, FLinearColor(1.f, 0.25f, 0.12f, 1.f));
			// Visible telegraph beam showing exact charge lane!
			MulticastSpawnBeam(MyLoc + FVector(0.f, 0.f, 35.f), MyLoc + PendingChargeDir * 780.f + FVector(0.f, 0.f, 35.f), FLinearColor(1.f, 0.15f, 0.1f, 1.f), 26.f, 0.7f);
		}
		break;
	}

	case EDuckEnemyBehavior::Weaver:
	{
		// Void Oracle: eerie vertical violet-gold ritual sky-pillar beam + delayed arcane ground eruption!
		MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, 0.55f, FLinearColor(0.75f, 0.22f, 1.0f, 1.f));
		const FVector CenserLoc = MyLoc + FVector(0.f, 0.f, 115.f);
		MulticastSpawnBeam(CenserLoc, CenserLoc + FVector(0.f, 0.f, 1600.f), FLinearColor(0.82f, 0.45f, 1.0f, 1.f), 34.f, 0.65f);
		MulticastSpawnBeam(CenserLoc, CenserLoc + FVector(0.f, 0.f, 1450.f), FLinearColor(1.0f, 0.82f, 0.35f, 1.f), 12.f, 0.55f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* Eruption = GetWorld()->SpawnActor<ADuckHazardZone>(TargetLoc - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
		{
			Eruption->ConfigureHazard(
				this,
				230.f,
				1.25f,
				0.f,
				AttributeSet ? AttributeSet->GetAttackPower() * 1.45f : 26.f,
				true,
				false,
				FLinearColor(0.75f, 0.22f, 1.0f, 1.f),
				DuckTags::Damage_Arcane);
		}
		PlayAttackPulse(FLinearColor(0.75f, 0.22f, 1.0f, 1.f));
		break;
	}

	case EDuckEnemyBehavior::LanternWraith:
	{
		// Ashen Wraith: 3-bolt spread fan (-14, 0, +14 deg) of molten-gold projectiles!
		const FLinearColor MoltenGold(1.0f, 0.72f, 0.16f, 1.f);
		const FVector Muzzle = MyLoc + DirToTarget * 72.f + FVector(0.f, 0.f, 70.f);
		const FRotator BaseRot = DirToTarget.Rotation();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		constexpr float FanAngles[3] = { -14.f, 0.f, 14.f };
		for (int32 i = 0; i < 3; ++i)
		{
			const FRotator ShotRot = BaseRot + FRotator(0.f, FanAngles[i], 0.f);
			if (ADuckProjectile* Bolt = GetWorld()->SpawnActor<ADuckProjectile>(Muzzle, ShotRot, Params))
			{
				Bolt->ConfigureProjectile(
					this,
					0.f,
					0.85f,
					1420.f,
					MoltenGold,
					false,
					DuckTags::Damage_Fire,
					0.f);
			}
		}
		RecoveryTime = .34f;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, MoltenGold);
		MulticastSpawnNiagara(Muzzle, BaseRot, FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), 0.95f);
		PlayAttackPulse(MoltenGold);
		break;
	}

	case EDuckEnemyBehavior::TerracottaSentinel:
	{
		if (!bSentinelSlamming)
		{
			bSentinelSlamming = true;
			SentinelSlamTimer = 0.65f;
			SentinelAttackCounter++;

			const FLinearColor JadeCol(0.18f, 0.96f, 0.58f, 1.f);
			MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, 0.65f, JadeCol);
			MulticastSpawnVfx(MyLoc - FVector(0.f, 0.f, 75.f), JadeCol, 60.f, 380.f, 0.65f, EDuckVfxShape::ShockwaveRing);

			// Every 2nd attack pulses a +35 Jade Shield Bolster to nearby allies within 650 uu!
			if (SentinelAttackCounter % 2 == 0)
			{
				MulticastSpawnVfx(MyLoc + FVector(0.f, 0.f, 40.f), FLinearColor(0.28f, 1.0f, 0.72f, 1.f), 40.f, 650.f, 0.45f, EDuckVfxShape::ShockwaveRing);
				for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
				{
					ADuckEnemyCharacter* Ally = *It;
					if (!Ally || Ally->IsDead() || Ally->IsBoss()) continue;
					if (FVector::Dist(MyLoc, Ally->GetActorLocation()) <= 650.f)
					{
						if (UDuckAbilitySystemComponent* AllyASC = Ally->GetDuckASC())
						{
							AllyASC->GrantTemporaryShield(35.f);
						}
						if (Ally != this)
						{
							MulticastSpawnBeam(MyLoc + FVector(0.f, 0.f, 120.f), Ally->GetActorLocation() + FVector(0.f, 0.f, 80.f), JadeCol, 12.f, 0.35f);
						}
					}
				}
			}
		}
		break;
	}

	case EDuckEnemyBehavior::StormTengu:
	{
		if (!bTenguDiving)
		{
			bTenguDiving = true;
			TenguTelegraphTimer = 0.38f;
			PendingDiveDir = FVector(DirToTarget.X, DirToTarget.Y, 0.f).GetSafeNormal();
			const FLinearColor VoltaicCol(0.25f, 0.88f, 1.0f, 1.f);
			MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, 0.38f, VoltaicCol);
			MulticastSpawnBeam(MyLoc + FVector(0.f, 0.f, 55.f), MyLoc + PendingDiveDir * 560.f + FVector(0.f, 0.f, 55.f), VoltaicCol, 18.f, 0.38f);
		}
		break;
	}
	}
}

bool ADuckEnemyCharacter::TryWraithMistyBlink(AActor* ThreatTarget)
{
	if (!HasAuthority() || !ThreatTarget || IsDead() || WraithBlinkCooldown > 0.f)
	{
		return false;
	}
	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		return false;
	}

	WraithBlinkCooldown = 4.5f;
	const FVector OldLoc = GetActorLocation();
	const FVector AwayDir = (OldLoc - ThreatTarget->GetActorLocation()).GetSafeNormal2D();
	const FVector RightDir = FVector::CrossProduct(FVector::UpVector, AwayDir).GetSafeNormal2D();
	const float SideSign = FMath::RandBool() ? 1.f : -1.f;
	const FVector BlinkDir = (AwayDir * 0.65f + RightDir * (0.76f * SideSign)).GetSafeNormal2D();
	FVector DestLoc = OldLoc + BlinkDir * 650.f;

	// Snap destination onto valid terrain so wraith never blinks below the island or into a tree trunk
	ADuckWorldBuilder* WorldBuilder = nullptr;
	if (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It)
	{
		WorldBuilder = *It;
	}
	if (WorldBuilder)
	{
		const float MaxRad = WorldBuilder->GetPlayableStageRadius() - 250.f;
		const float Radial = FVector2D(DestLoc.X, DestLoc.Y).Size();
		if (Radial > MaxRad)
		{
			DestLoc.X *= (MaxRad / Radial);
			DestLoc.Y *= (MaxRad / Radial);
		}
		const float TerrainZ = WorldBuilder->SampleGroundZ(FVector2D(DestLoc.X, DestLoc.Y), OldLoc.Z - 95.f);
		if (TerrainZ < ADuckWorldBuilder::MinLandZ)
		{
			return false;
		}
		DestLoc.Z = TerrainZ + 98.f;
	}

	MulticastSpawnNiagara(OldLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.1f);
	SetActorLocation(DestLoc, false, nullptr, ETeleportType::TeleportPhysics);
	MulticastSpawnNiagara(DestLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.1f);
	MulticastSpawnVfx(DestLoc, FLinearColor(1.0f, 0.72f, 0.16f, 1.f), 20.f, 140.f, 0.28f, EDuckVfxShape::ShockwaveRing);
	return true;
}

float ADuckEnemyCharacter::GetHealthPercent() const
{
	if (AttributeSet && AttributeSet->GetMaxHealth() > 0.f)
	{
		return FMath::Clamp(AttributeSet->GetHealth() / AttributeSet->GetMaxHealth(), 0.f, 1.f);
	}
	return 0.f;
}

void ADuckEnemyCharacter::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	MulticastDamageNumber(HitLocation, Damage, bWasCrit, false);
	if (!bIsBoss && !IsDead() && !IsAttackCommitted())
	{
		MulticastPlayAnimAction(EDuckAnimAction::HitStagger, 0.22f, FLinearColor(1.0f, 0.78f, 0.32f, 1.f));
	}
}

void ADuckEnemyCharacter::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AddLooseGameplayTag(DuckTags::State_Dead);
	}

	// Credit kill to player state
	if (ADuckPlayerCharacter* PlayerKiller = Cast<ADuckPlayerCharacter>(KillerActor))
	{
		if (ADuckPlayerState* PS = PlayerKiller->GetPlayerState<ADuckPlayerState>())
		{
			PS->AddKill();
		}
	}

	// Glacial Elite explodes into a Frost Nova on death!
	if (EliteAffix == EDuckEliteAffix::Glacial)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* FrostBomb = GetWorld()->SpawnActor<ADuckHazardZone>(GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
		{
			FrostBomb->ConfigureHazard(this, 340.f, 0.85f, 2.5f, 28.f, true, false, DuckColors::GetEliteColor(EDuckEliteAffix::Glacial), DuckTags::Damage_Frost, true);
		}
	}

	// Spawn Gold + chance for Rift Shards / Relics
	if (EnemyData && !bIsBoss)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector DropLoc = GetActorLocation() + FVector(0.f, 0.f, 40.f);
		const bool bIsElite = (EliteAffix != EDuckEliteAffix::None);

		if (ADuckLootPickup* GoldDrop = GetWorld()->SpawnActor<ADuckLootPickup>(DropLoc, FRotator::ZeroRotator, Params))
		{
			GoldDrop->InitAsGold(EnemyData->GoldReward * (bIsElite ? 3 : 1));
		}

		if (FMath::FRand() < (EnemyData->ShardDropChance * (bIsElite ? 2.5f : 1.0f)))
		{
			if (ADuckLootPickup* ShardDrop = GetWorld()->SpawnActor<ADuckLootPickup>(DropLoc + FVector(25.f, 0.f, 15.f), FRotator::ZeroRotator, Params))
			{
				ShardDrop->InitAsRiftShard(1);
			}
		}

		if (FMath::FRand() < (EnemyData->RelicDropChance * (bIsElite ? 3.5f : 1.0f)))
		{
			if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
			{
				if (UDuckRelicData* Relic = Reg->GetRandomRelic(bIsElite))
				{
					if (ADuckLootPickup* RelicDrop = GetWorld()->SpawnActor<ADuckLootPickup>(DropLoc + FVector(-25.f, 25.f, 25.f), FRotator::ZeroRotator, Params))
					{
						RelicDrop->InitAsRelic(Relic);
					}
				}
			}
		}
	}

	if (GetCharacterMovement())
	{
		GetCharacterMovement()->DisableMovement();
	}
	SetActorEnableCollision(false);
	MulticastPlayAnimAction(EDuckAnimAction::DeathFall, 0.55f, EnemyData ? EnemyData->AccentColor : FLinearColor::Red);
	MulticastSpawnVfx(GetActorLocation(), EnemyData ? EnemyData->AccentColor : FLinearColor::Red, 25.f, 180.f, 0.35f, EDuckVfxShape::SphereBurst);
	SetLifeSpan(0.58f);
}
