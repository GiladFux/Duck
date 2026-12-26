#include "Character/DuckCharacterBase.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Core/DuckCommsComponent.h"
#include "Core/DuckGameState.h"
#include "Core/DuckTelemetrySubsystem.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "UI/DuckHUD.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

ADuckCharacterBase::ADuckCharacterBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	GetCapsuleComponent()->InitCapsuleSize(42.f, 92.f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); // Never shove a player's camera forward

	StylizedRigRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StylizedRigRoot"));
	StylizedRigRoot->SetupAttachment(GetCapsuleComponent());
	StylizedRigRoot->SetRelativeLocation(FVector(0.f, 0.f, -92.f));

	WeaponPivot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponPivot"));
	WeaponPivot->SetupAttachment(StylizedRigRoot);
	WeaponPivot->SetRelativeLocation(WeaponBasePivotOffset);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BodyMesh"));
	BodyMesh->SetupAttachment(StylizedRigRoot);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetRelativeLocation(FVector(0.f, 0.f, 62.f));
	BodyMesh->SetRelativeScale3D(FVector(0.68f, 0.52f, 1.05f));
	if (CylMesh.Succeeded()) BodyMesh->SetStaticMesh(CylMesh.Object);

	HeadMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadMesh"));
	HeadMesh->SetupAttachment(StylizedRigRoot);
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	HeadMesh->SetRelativeLocation(FVector(0.f, 0.f, 138.f));
	HeadMesh->SetRelativeScale3D(FVector(0.56f, 0.56f, 0.56f));
	if (SphereMesh.Succeeded()) HeadMesh->SetStaticMesh(SphereMesh.Object);

	VisorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VisorMesh"));
	VisorMesh->SetupAttachment(HeadMesh);
	VisorMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VisorMesh->SetRelativeLocation(FVector(32.f, 0.f, 4.f));
	VisorMesh->SetRelativeScale3D(FVector(0.32f, 0.68f, 0.24f));
	if (CubeMesh.Succeeded()) VisorMesh->SetStaticMesh(CubeMesh.Object);

	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetupAttachment(WeaponPivot);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetRelativeLocation(FVector::ZeroVector);
	WeaponMesh->SetRelativeScale3D(FVector::OneVector);
	WeaponMesh->SetVisibility(false);

	CustomStylizedMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CustomStylizedMesh"));
	CustomStylizedMesh->SetupAttachment(StylizedRigRoot);
	CustomStylizedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CustomStylizedMesh->SetVisibility(false);

	AnimPartL1 = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AnimPartL1"));
	AnimPartL1->SetupAttachment(StylizedRigRoot);
	AnimPartL1->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AnimPartL1->SetGenerateOverlapEvents(false);
	AnimPartL1->SetVisibility(false);

	AnimPartR1 = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AnimPartR1"));
	AnimPartR1->SetupAttachment(StylizedRigRoot);
	AnimPartR1->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AnimPartR1->SetGenerateOverlapEvents(false);
	AnimPartR1->SetVisibility(false);

	AnimPartL2 = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AnimPartL2"));
	AnimPartL2->SetupAttachment(StylizedRigRoot);
	AnimPartL2->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AnimPartL2->SetGenerateOverlapEvents(false);
	AnimPartL2->SetVisibility(false);

	AnimPartR2 = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AnimPartR2"));
	AnimPartR2->SetupAttachment(StylizedRigRoot);
	AnimPartR2->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AnimPartR2->SetGenerateOverlapEvents(false);
	AnimPartR2->SetVisibility(false);

	CombatJuice = CreateDefaultSubobject<UDuckCombatJuiceComponent>(TEXT("CombatJuice"));
	CombatJuice->SetVisualRigRoot(StylizedRigRoot);
}

UAbilitySystemComponent* ADuckCharacterBase::GetAbilitySystemComponent() const
{
	return GetDuckASC();
}

bool ADuckCharacterBase::IsDead() const
{
	if (const UDuckAbilitySystemComponent* ASC = GetDuckASC())
	{
		return ASC->HasMatchingGameplayTag(DuckTags::State_Dead) || ASC->HasMatchingGameplayTag(DuckTags::State_Downed);
	}
	return false;
}

void ADuckCharacterBase::BuildStylizedMaterials()
{
	if (BodyMID && AccentMID) return;

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
	if (!BaseMat)
	{
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	if (BaseMat)
	{
		BodyMID = UMaterialInstanceDynamic::Create(BaseMat, this);
		AccentMID = UMaterialInstanceDynamic::Create(BaseMat, this);
		if (BodyMesh && BodyMID) BodyMesh->SetMaterial(0, BodyMID);
		if (HeadMesh && BodyMID) HeadMesh->SetMaterial(0, BodyMID);
		if (VisorMesh && AccentMID) VisorMesh->SetMaterial(0, AccentMID);
		// NEVER overwrite WeaponMesh materials with AccentMID so imported sculpted weapon multi-materials stay intact!
	}
}

void ADuckCharacterBase::SetStylizedColors(FLinearColor PrimaryColor, FLinearColor AccentColor)
{
	StoredPrimaryColor = PrimaryColor;
	StoredAccentColor = AccentColor;
	BuildStylizedMaterials();

	if (BodyMID)
	{
		BodyMID->SetVectorParameterValue(TEXT("Color"), PrimaryColor);
		BodyMID->SetVectorParameterValue(TEXT("BaseColor"), PrimaryColor);
		BodyMID->SetVectorParameterValue(TEXT("EmissiveColor"), PrimaryColor * 0.25f);
	}
	if (AccentMID)
	{
		AccentMID->SetVectorParameterValue(TEXT("Color"), AccentColor * 2.2f);
		AccentMID->SetVectorParameterValue(TEXT("BaseColor"), AccentColor);
		AccentMID->SetVectorParameterValue(TEXT("EmissiveColor"), AccentColor * 3.5f);
	}
}

void ADuckCharacterBase::PlayHitFlash(FLinearColor FlashColor)
{
	BuildStylizedMaterials();
	HitFlashTimer = HitFlashDuration;
	if (BodyMID)
	{
		BodyMID->SetScalarParameterValue(TEXT("HitFlash"), 1.0f);
		BodyMID->SetVectorParameterValue(TEXT("Color"), FlashColor * 2.6f);
		BodyMID->SetVectorParameterValue(TEXT("EmissiveColor"), FlashColor * 4.2f);
	}
	for (UMaterialInstanceDynamic* CustomMID : CustomMeshMIDs)
	{
		if (CustomMID)
		{
			CustomMID->SetScalarParameterValue(TEXT("HitFlash"), 1.0f);
			CustomMID->SetVectorParameterValue(TEXT("HitFlashColor"), FlashColor);
		}
	}
}

void ADuckCharacterBase::PlayAttackPulse(FLinearColor PulseColor)
{
	PlayAttackPulseWithSound(PulseColor, TEXT("/Game/Duck/Audio/SFX_AttackSwing.SFX_AttackSwing"), 0.72f, 0.10f);
}

void ADuckCharacterBase::PlayAttackPulseWithSound(FLinearColor PulseColor, const TCHAR* SoundPath, float Volume, float PitchJitter)
{
	AttackPulseTimer = 0.16f;
	if (AccentMID)
	{
		AccentMID->SetVectorParameterValue(TEXT("EmissiveColor"), PulseColor * 6.0f);
	}
	if (CombatJuice)
	{
		CombatJuice->TriggerSquashStretch(FVector(1.14f, 0.92f, 1.05f), 18.f);
		if (SoundPath) CombatJuice->PlayStylizedSfxByPath(SoundPath, GetActorLocation(), Volume, 1.f, PitchJitter);
	}
}

void ADuckCharacterBase::SetShine(float Strength, const FLinearColor& Color)
{
	const bool bShow = Strength > 0.02f;
	if (!bShow && !bShining) return;
	bShining = bShow;
	if (!ShineMID)
	{
		ShineMID = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield")), this);
		if (!ShineMID) return;
		ShineMID->SetScalarParameterValue(TEXT("PulseSpeed"), 6.f);
		ShineMID->SetScalarParameterValue(TEXT("RimPower"), 2.f);
	}
	ShineMID->SetVectorParameterValue(TEXT("ShieldColor"), Color);
	ShineMID->SetScalarParameterValue(TEXT("OpacityScale"), Strength * 2.2f);
	for (UStaticMeshComponent* Part : {BodyMesh.Get(), HeadMesh.Get(), VisorMesh.Get(), WeaponMesh.Get(), CustomStylizedMesh.Get(), AnimPartL1.Get(), AnimPartR1.Get(), AnimPartL2.Get(), AnimPartR2.Get()})
	{
		if (Part) Part->SetOverlayMaterial(bShow ? ShineMID.Get() : nullptr);
	}
}

void ADuckCharacterBase::PlaySpellImpact(const FVector& Location, bool bBurst)
{
	// A fan of bolts can land in the same frame. Keep one chime per caster.
	const double Now = GetWorld()->GetTimeSeconds();
	if (!CombatJuice || Now < NextSpellImpactSoundTime) return;

	const APlayerController* Listener = GetWorld()->GetFirstPlayerController();
	if (!Listener) return;
	FVector Eye;
	FRotator View;
	Listener->GetPlayerViewPoint(Eye, View);
	const float Gain = FMath::Clamp((3600.f - FVector::Distance(Eye, Location)) / 2700.f, 0.0, 1.0);
	if (Gain <= 0.f) return;

	NextSpellImpactSoundTime = Now + 0.095;
	CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_RuneBreak.SFX_RuneBreak"), Location,
		Gain * (bBurst ? 0.47f : 0.32f), bBurst ? 0.81f : 1.f, 0.055f);
}

void ADuckCharacterBase::RebuildCustomMeshMIDs()
{
	CustomMeshMIDs.Reset();

	UStaticMeshComponent* MeshComps[] = {
		CustomStylizedMesh.Get(),
		AnimPartL1.Get(),
		AnimPartR1.Get(),
		AnimPartL2.Get(),
		AnimPartR2.Get()
	};

	for (UStaticMeshComponent* Comp : MeshComps)
	{
		if (!Comp || !Comp->GetStaticMesh() || !Comp->IsVisible())
		{
			continue;
		}
		const int32 NumMats = Comp->GetNumMaterials();
		for (int32 SlotIdx = 0; SlotIdx < NumMats; ++SlotIdx)
		{
			UMaterialInstanceDynamic* SlotMID = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(SlotIdx));
			if (!SlotMID)
			{
				SlotMID = Comp->CreateAndSetMaterialInstanceDynamic(SlotIdx);
			}
			if (SlotMID)
			{
				SlotMID->SetScalarParameterValue(TEXT("HitFlash"), 0.0f);
				CustomMeshMIDs.AddUnique(SlotMID);
			}
		}
	}
}

void ADuckCharacterBase::ClearArticulatedParts()
{
	if (AnimPartL1) AnimPartL1->SetVisibility(false);
	if (AnimPartR1) AnimPartR1->SetVisibility(false);
	if (AnimPartL2) AnimPartL2->SetVisibility(false);
	if (AnimPartR2) AnimPartR2->SetVisibility(false);
	bHasPartL1 = false;
	bHasPartR1 = false;
	bHasPartL2 = false;
	bHasPartR2 = false;
	RebuildCustomMeshMIDs();
}

const UStaticMesh* ADuckCharacterBase::GetSculptedMesh() const
{
	return CustomStylizedMesh ? CustomStylizedMesh->GetStaticMesh() : nullptr;
}

bool ADuckCharacterBase::TryApplyCustomMesh(const FString& MeshAssetPath, float UniformScale)
{
	if (!CustomStylizedMesh || MeshAssetPath.IsEmpty())
	{
		return false;
	}

	if (UStaticMesh* LoadedMesh = LoadObject<UStaticMesh>(nullptr, *MeshAssetPath))
	{
		CustomStylizedMesh->EmptyOverrideMaterials();
		CustomStylizedMesh->SetStaticMesh(LoadedMesh);
		CustomStylizedMesh->SetRelativeScale3D(FVector(UniformScale));
		CustomStylizedMesh->SetVisibility(true);

		// Create per-slot MIDs preserving imported materials across body + articulated limbs
		RebuildCustomMeshMIDs();

		if (BodyMesh) BodyMesh->SetVisibility(false);
		if (HeadMesh) HeadMesh->SetVisibility(false);
		if (VisorMesh) VisorMesh->SetVisibility(false);
		// Hide WeaponMesh by default (eliminates stray floating white bars on enemies & boss core artifact)
		if (WeaponMesh)
		{
			WeaponMesh->SetVisibility(false);
		}
		return true;
	}
	return false;
}

bool ADuckCharacterBase::SetArticulatedPartMesh(UStaticMeshComponent* PartComp, const FString& MeshPath, FVector InOffset, FRotator InRestRot, float InScale)
{
	if (!PartComp)
	{
		return false;
	}

	auto AssignPartMeta = [&](bool bActive)
	{
		if (PartComp == AnimPartL1)
		{
			PartL1Offset = InOffset;
			PartL1RestRot = InRestRot;
			PartL1BaseScale = InScale;
			bHasPartL1 = bActive;
		}
		else if (PartComp == AnimPartR1)
		{
			PartR1Offset = InOffset;
			PartR1RestRot = InRestRot;
			PartR1BaseScale = InScale;
			bHasPartR1 = bActive;
		}
		else if (PartComp == AnimPartL2)
		{
			PartL2Offset = InOffset;
			PartL2RestRot = InRestRot;
			PartL2BaseScale = InScale;
			bHasPartL2 = bActive;
		}
		else if (PartComp == AnimPartR2)
		{
			PartR2Offset = InOffset;
			PartR2RestRot = InRestRot;
			PartR2BaseScale = InScale;
			bHasPartR2 = bActive;
		}
	};

	if (MeshPath.IsEmpty())
	{
		PartComp->SetVisibility(false);
		AssignPartMeta(false);
		RebuildCustomMeshMIDs();
		return false;
	}

	if (UStaticMesh* LoadedMesh = LoadObject<UStaticMesh>(nullptr, *MeshPath))
	{
		PartComp->EmptyOverrideMaterials();
		PartComp->SetStaticMesh(LoadedMesh);
		PartComp->SetRelativeLocation(InOffset);
		PartComp->SetRelativeRotation(InRestRot);
		PartComp->SetRelativeScale3D(FVector(InScale));
		PartComp->SetVisibility(true);
		AssignPartMeta(true);

		RebuildCustomMeshMIDs();
		return true;
	}

	PartComp->SetVisibility(false);
	AssignPartMeta(false);
	RebuildCustomMeshMIDs();
	return false;
}

bool ADuckCharacterBase::SetCustomWeaponMesh(const FString& MeshPath, FVector InPivotOffset, FRotator RestRot, float Scale)
{
	if (!WeaponMesh || !WeaponPivot)
	{
		return false;
	}

	bHasWeaponMuzzle = false;

	if (MeshPath.IsEmpty())
	{
		WeaponMesh->SetVisibility(false);
		bHasCustomWeapon = false;
		return false;
	}

	if (UStaticMesh* LoadedWeapon = LoadObject<UStaticMesh>(nullptr, *MeshPath))
	{
		WeaponBasePivotOffset = InPivotOffset;
		WeaponBaseRestRot = RestRot;
		WeaponPivot->SetRelativeLocation(WeaponBasePivotOffset);
		WeaponPivot->SetRelativeRotation(FRotator::ZeroRotator);

		WeaponMesh->EmptyOverrideMaterials();
		WeaponMesh->SetStaticMesh(LoadedWeapon);
		WeaponMesh->SetRelativeLocation(FVector::ZeroVector);
		WeaponMesh->SetRelativeRotation(WeaponBaseRestRot);
		WeaponMesh->SetRelativeScale3D(FVector(Scale));
		WeaponMesh->SetVisibility(true);
		bHasCustomWeapon = true;
		return true;
	}

	// Graceful fallback if mesh not imported yet: hide instead of showing a white cube
	WeaponMesh->SetVisibility(false);
	bHasCustomWeapon = false;
	return false;
}

void ADuckCharacterBase::SetWeaponMuzzle(const FVector& InMuzzleOffset)
{
	WeaponMuzzleOffset = InMuzzleOffset;
	bHasWeaponMuzzle = true;
}

bool ADuckCharacterBase::GetWeaponMuzzleLocation(FVector& OutLocation) const
{
	if (!bHasCustomWeapon || !bHasWeaponMuzzle || !WeaponMesh)
	{
		return false;
	}

	// Shots must not follow the body animation (dash spin, cast, bob), so rebuild the pose without it:
	// actor transform + weapon mount + aim pitch
	const FRotator AimPitch(FRotator::NormalizeAxis(GetControlRotation().Pitch), 0.f, 0.f);
	const FVector MuzzleFromPivot = WeaponMesh->GetRelativeTransform().TransformPosition(WeaponMuzzleOffset);
	const FVector RigOrigin(0.f, 0.f, -92.f);
	OutLocation = GetActorTransform().TransformPosition(RigOrigin + WeaponBasePivotOffset + AimPitch.RotateVector(MuzzleFromPivot));
	return true;
}

void ADuckCharacterBase::TriggerLandingDip()
{
	LandingDipTimer = 0.20f;
}

void ADuckCharacterBase::PlayLocalAnimAction(EDuckAnimAction Action, float Duration, FLinearColor AccentColor)
{
	// Do not override DeathFall with minor hit reactions
	if (ActiveAnimAction == EDuckAnimAction::DeathFall && Action != EDuckAnimAction::DeathFall)
	{
		return;
	}

	ActiveAnimAction = Action;
	AnimElapsed = 0.f;
	AnimDuration = FMath::Max(0.08f, Duration);
	AnimAccentColor = AccentColor;
	bTriggeredActionImpact = false;
	if (Action == EDuckAnimAction::EnemyTelegraph && CombatJuice)
	{
		if (LocomotionGait == EDuckLocomotionGait::JackalBound)
		{
			// A soft inhale from the jackal. The fiery thump is kept for the landing.
			UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast"), GetActorLocation(), .30f, .62f, .05f);
		}
		else if (LocomotionGait == EDuckLocomotionGait::MothFlutter)
		{
			CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast"), GetActorLocation(), .42f, 1.25f, .04f);
		}
	}
}

void ADuckCharacterBase::TurnRigAround(const FQuat& Turn, const FVector& Center, FVector& RigLoc, FRotator& RigRot)
{
	// The rig may already lean, which moves its middle.
	const FVector Middle = RigRot.RotateVector(Center);
	RigLoc += Middle - Turn.RotateVector(Middle);
	RigRot = (Turn * RigRot.Quaternion()).Rotator();
}

void ADuckCharacterBase::PlayEmote(EDuckEmote Emote)
{
	if (ActiveAnimAction != EDuckAnimAction::None) return;
	EmotePose = static_cast<uint8>(Emote);
	EmoteTime = 0.f;
}

void ADuckCharacterBase::MulticastPlayAnimAction_Implementation(EDuckAnimAction Action, float Duration, FLinearColor AccentColor)
{
	PlayLocalAnimAction(Action, Duration, AccentColor);
}

void ADuckCharacterBase::MulticastPlayItemReceive_Implementation(FVector PickupOrigin, FLinearColor RarityColor)
{
	PlayLocalAnimAction(EDuckAnimAction::ItemReceive, 0.65f, RarityColor);

	if (UWorld* World = GetWorld())
	{
		ADuckVfxBurst::SpawnSpiritOrbAbsorption(World, PickupOrigin, this, RarityColor, 0.45f);
	}
	if (CombatJuice)
	{
		CombatJuice->TriggerSquashStretch(FVector(0.90f, 0.90f, 1.18f), 12.f);
		CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup"), GetActorLocation(), 0.90f, 1.05f, 0.04f);
	}
}

void ADuckCharacterBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (HasAuthority())
	{
		const UDuckAttributeSet* Stats = GetDuckAttributeSet();
		if (Stats && Stats->GetShield() > 0.f && !IsDead())
		{
			const ADuckGameState* State = GetWorld()->GetGameState<ADuckGameState>();
			UDuckAbilitySystemComponent* ASC = GetDuckASC();
			if (ASC && State && State->StagePhase != EDuckStagePhase::MainMenu)
			{
				// Use world time so hit-stop on this character cannot prolong the barrier.
				const float Decay = Stats->GetMaxHealth() * 0.05f * GetWorld()->GetDeltaSeconds();
				ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), FMath::Max(0.f, Stats->GetShield() - Decay));
			}
		}
	}

	GaitAnimTime += DeltaTime;

	const FVector Vel = GetVelocity();
	const float Speed2D = Vel.Size2D();
	const bool bFalling = GetCharacterMovement() && GetCharacterMovement()->IsFalling();

	if (!bPrevYawInitialized)
	{
		PrevActorYaw = GetActorRotation().Yaw;
		bPrevYawInitialized = true;
	}
	const float CurrentYaw = GetActorRotation().Yaw;
	const float YawDelta = FMath::FindDeltaAngleDegrees(PrevActorYaw, CurrentYaw);
	PrevActorYaw = CurrentYaw;
	const float YawRate = (DeltaTime > KINDA_SMALL_NUMBER) ? (YawDelta / DeltaTime) : 0.f;

	// Base procedural locomotion & articulated limb transforms
	FVector RigLoc(0.f, 0.f, -92.f);
	FRotator RigRot = FRotator::ZeroRotator;
	FVector WepLoc = WeaponBasePivotOffset;
	FRotator WepRot = FRotator::ZeroRotator;

	FVector PartL1Loc = PartL1Offset;
	FRotator PartL1Rot = PartL1RestRot;
	FVector PartL1Scale(PartL1BaseScale);

	FVector PartR1Loc = PartR1Offset;
	FRotator PartR1Rot = PartR1RestRot;
	FVector PartR1Scale(PartR1BaseScale);

	FVector PartL2Loc = PartL2Offset;
	FRotator PartL2Rot = PartL2RestRot;

	FVector PartR2Loc = PartR2Offset;
	FRotator PartR2Rot = PartR2RestRot;

	const float RawMoveAlpha = FMath::Clamp(Speed2D / 220.f, 0.f, 1.f);
	SmoothedMoveAlpha = FMath::FInterpTo(SmoothedMoveAlpha, bFalling ? 0.f : RawMoveAlpha, DeltaTime, 12.f);

	const bool bSurging = IsGaitSurging();
	const bool bIsHeroRig = HasHeroRig();

	if (ActiveAnimAction != EDuckAnimAction::DeathFall)
	{
		const float ForwardSpeed = FVector::DotProduct(Vel, GetActorForwardVector());
		const float RightSpeed = FVector::DotProduct(Vel, GetActorRightVector());

		// Forward sprint lean & strafe/turn banking roll
		const float MaxLeanDeg = (LocomotionGait == EDuckLocomotionGait::HeroBiped) ? 11.f
			: ((LocomotionGait == EDuckLocomotionGait::OracleLevitate) ? 12.f : 10.f);
		const float TargetForwardLean = -FMath::Clamp(ForwardSpeed / 640.f, -0.45f, 1.0f) * MaxLeanDeg + GetExtraForwardLeanDegrees();
		const float TargetBankRoll = FMath::Clamp((RightSpeed / 640.f) * 12.f + (YawRate / 220.f) * 8.f, -15.f, 15.f);
		SmoothedForwardLean = FMath::FInterpTo(SmoothedForwardLean, TargetForwardLean, DeltaTime, 12.f);
		SmoothedBankRoll = FMath::FInterpTo(SmoothedBankRoll, TargetBankRoll, DeltaTime, 12.f);

		RigRot.Pitch += SmoothedForwardLean;
		RigRot.Roll += SmoothedBankRoll;

		IdleBreathPhase += DeltaTime * 2.4f;
		const float Breath = FMath::Sin(IdleBreathPhase);

		switch (LocomotionGait)
		{
		case EDuckLocomotionGait::HeroBiped:
		{
			if (bFalling)
			{
				// Airborne rise/fall pitch, wide flared fluttering wings, and gracefully tucked feet
				const float AirPitch = FMath::Clamp(Vel.Z / 620.f, -1.f, 1.f) * 11.f;
				RigRot.Pitch += AirPitch;
				WepLoc.Z += FMath::Clamp(-Vel.Z / 650.f, -0.4f, 0.6f) * 12.f;

				PartL1Rot.Pitch += -22.f;
				PartR1Rot.Pitch += -22.f;
				PartL1Loc.Z += 6.f;
				PartR1Loc.Z += 6.f;

				const float WingFlutter = FMath::Sin(GaitAnimTime * 16.f) * 6.f;
				PartL2Rot.Roll += -48.f - WingFlutter;
				PartR2Rot.Roll += 48.f + WingFlutter;
				PartL2Rot.Pitch += FMath::Clamp(-Vel.Z / 600.f, -0.5f, 0.8f) * 14.f;
				PartR2Rot.Pitch += FMath::Clamp(-Vel.Z / 600.f, -0.5f, 0.8f) * 14.f;
			}
			else
			{
				if (Speed2D > 25.f)
				{
					WalkBobPhase += DeltaTime * FMath::Clamp(Speed2D / 44.f, 5.5f, 16.5f);
				}

				const float SinL = FMath::Sin(WalkBobPhase);
				const float CosL = FMath::Cos(WalkBobPhase);
				const float SinR = -SinL;
				const float CosR = -CosL;
				const float MoveW = SmoothedMoveAlpha;
				const float IdleW = 1.f - MoveW;

				// Double-frequency torso cadence: lowest -5 uu at heel-strike, highest +7 uu at mid-stance
				const float StrideLiftAlpha = 0.5f - 0.5f * FMath::Cos(WalkBobPhase * 2.f);
				RigLoc.Z += FMath::Lerp(-5.f, 7.f, StrideLiftAlpha) * MoveW;
				// Hip weight shift over planted foot (±7 deg roll, subtle counter-yaw)
				RigRot.Roll += SinL * 7.f * MoveW;
				RigRot.Yaw += SinL * 4.5f * MoveW;

				// Idle breathing + gentle wing sway when standing still
				RigLoc.Z += Breath * 2.2f * IdleW;
				RigRot.Roll += FMath::Sin(IdleBreathPhase * 0.5f) * 1.6f * IdleW;

				// Weapon carry rhythm
				WepLoc.Z += (FMath::Sin(WalkBobPhase * 2.f) * 3.2f) * MoveW + (Breath * 1.8f) * IdleW;
				WepRot.Pitch += (SinL * 4.f) * MoveW + (Breath * 1.5f) * IdleW;

				// Align foot-stride swing vector with local movement direction so strafing & backpedaling step naturally!
				FVector2D LocalMoveDir(1.f, 0.f);
				if (Speed2D > 25.f)
				{
					LocalMoveDir = FVector2D(ForwardSpeed, RightSpeed).GetSafeNormal();
				}

				// Articulated Left Foot (Swing vs Stance Phase)
				const float LeftStride = (SinL > 0.f ? 22.f : 18.f) * SinL * MoveW;
				PartL1Loc.X += LocalMoveDir.X * LeftStride;
				PartL1Loc.Y += LocalMoveDir.Y * LeftStride * 0.80f;
				if (SinL > 0.f)
				{
					PartL1Loc.Z += FMath::Max(0.f, CosL) * 16.f * MoveW;
					PartL1Rot.Pitch += LocalMoveDir.X * SinL * 38.f * MoveW;
					PartL1Rot.Roll -= LocalMoveDir.Y * SinL * 22.f * MoveW;
				}
				else
				{
					PartL1Rot.Pitch += LocalMoveDir.X * SinL * 26.f * MoveW;
					PartL1Rot.Roll -= LocalMoveDir.Y * SinL * 14.f * MoveW;
				}

				// Articulated Right Foot (mirrored WalkBobPhase + PI)
				const float RightStride = (SinR > 0.f ? 22.f : 18.f) * SinR * MoveW;
				PartR1Loc.X += LocalMoveDir.X * RightStride;
				PartR1Loc.Y += LocalMoveDir.Y * RightStride * 0.80f;
				if (SinR > 0.f)
				{
					PartR1Loc.Z += FMath::Max(0.f, CosR) * 16.f * MoveW;
					PartR1Rot.Pitch += LocalMoveDir.X * SinR * 38.f * MoveW;
					PartR1Rot.Roll -= LocalMoveDir.Y * SinR * 22.f * MoveW;
				}
				else
				{
					PartR1Rot.Pitch += LocalMoveDir.X * SinR * 26.f * MoveW;
					PartR1Rot.Roll -= LocalMoveDir.Y * SinR * 14.f * MoveW;
				}

				// Counter-phase wing pump while running + gentle breathing wing sway at idle
				PartL2Rot.Pitch += (-SinL * 26.f) * MoveW + (Breath * 2.5f) * IdleW;
				PartL2Rot.Roll += (-8.f - FMath::Abs(SinL) * 12.f) * MoveW + (-3.f - Breath * 3.5f) * IdleW;

				PartR2Rot.Pitch += (-SinR * 26.f) * MoveW + (Breath * 2.5f) * IdleW;
				PartR2Rot.Roll += (8.f + FMath::Abs(SinR) * 12.f) * MoveW + (3.f + Breath * 3.5f) * IdleW;

				// Crisp footstep dust puffs on every half-cycle heel strike while moving grounded
				const int32 CurrentHalfCycle = FMath::FloorToInt(WalkBobPhase / PI);
				if (CurrentHalfCycle != LastFootstepHalfCycle)
				{
					LastFootstepHalfCycle = CurrentHalfCycle;
					if (Speed2D > 160.f && (bHasPartL1 || bHasPartR1))
					{
						const bool bLeftPlanted = (CurrentHalfCycle % 2 == 0);
						UStaticMeshComponent* PlantedFoot = bLeftPlanted ? AnimPartL1.Get() : AnimPartR1.Get();
						FVector DustLoc = PlantedFoot && PlantedFoot->IsVisible()
							? PlantedFoot->GetComponentLocation()
							: (GetActorLocation() + GetActorRightVector() * (bLeftPlanted ? -22.f : 22.f));
						DustLoc.Z = GetActorLocation().Z - 88.f;
						ADuckVfxBurst::SpawnNiagaraEffect(
							GetWorld(),
							TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"),
							DustLoc,
							FRotator::ZeroRotator,
							FVector(0.55f));
					}
				}
			}
			break;
		}

		case EDuckLocomotionGait::PredatorStalk:
		{
			// Rift Stalker: rapid low hunched hunting gallop + counter-slashing scythe-claws
			const float MoveW = SmoothedMoveAlpha;
			const float IdleW = 1.f - MoveW;

			RigRot.Pitch -= 15.f * (0.45f + 0.55f * MoveW);

			if (!bFalling && Speed2D > 25.f)
			{
				WalkBobPhase += DeltaTime * FMath::Clamp(Speed2D / 32.f, 9.f, 22.f);
			}

			const float SinP = FMath::Sin(WalkBobPhase);
			const float CosP = FMath::Cos(WalkBobPhase);

			// Snappy bounding stride
			RigLoc.Z += FMath::Abs(SinP) * 14.f * MoveW + Breath * 2.5f * IdleW;
			RigRot.Roll += SinP * 8.f * MoveW;
			RigRot.Yaw += SinP * 9.f * MoveW;

			// Alternating predator scythe-claw slashes
			const float IdleTwitch = FMath::Sin(GaitAnimTime * 3.4f) * 7.f * IdleW;
			PartL1Rot.Pitch += SinP * 42.f * MoveW + IdleTwitch;
			PartL1Rot.Yaw += CosP * 22.f * MoveW;
			PartL1Loc.X += SinP * 10.f * MoveW;

			PartR1Rot.Pitch += -SinP * 42.f * MoveW - IdleTwitch;
			PartR1Rot.Yaw += -CosP * 22.f * MoveW;
			PartR1Loc.X += -SinP * 10.f * MoveW;
			break;
		}

		case EDuckLocomotionGait::SeraphHover:
		{
			// Jade Seraph: weightless serpentine hover + rhythmic spirit-wing beats (2.2x faster on telegraph)
			RigLoc.Z += 26.f + FMath::Sin(GaitAnimTime * 2.6f) * 11.f;
			RigRot.Yaw += FMath::Sin(GaitAnimTime * 2.2f) * 9.f;
			RigRot.Roll += FMath::Cos(GaitAnimTime * 2.2f) * 9.f;

			const float BeatRate = bSurging ? (4.5f * 2.2f) : 4.5f;
			WingBeatPhase += DeltaTime * BeatRate;
			const float Flap = FMath::Sin(WingBeatPhase);
			const float FlapLag = FMath::Cos(WingBeatPhase);

			PartL1Rot.Roll += -Flap * 28.f;
			PartL1Rot.Pitch += FlapLag * 16.f;

			PartR1Rot.Roll += Flap * 28.f;
			PartR1Rot.Pitch += FlapLag * 16.f;
			break;
		}

		case EDuckLocomotionGait::BehemothStomp:
		{
			// Obsidian Behemoth: heavy thunderous lumbering walk + ground dust + grinding bronze wheel-halo
			const float MoveW = SmoothedMoveAlpha;
			const float IdleW = 1.f - MoveW;

			if (!bFalling && Speed2D > 25.f)
			{
				WalkBobPhase += DeltaTime * FMath::Clamp(Speed2D / 62.f, 3.2f, 10.5f);
			}

			const float SinB = FMath::Sin(WalkBobPhase);
			const float StompWave = 0.5f - 0.5f * FMath::Cos(WalkBobPhase * 2.f);

			RigLoc.Z += FMath::Lerp(-9.f, 4.f, StompWave) * MoveW + Breath * 2.0f * IdleW;
			RigRot.Roll += SinB * 11.f * MoveW;
			RigRot.Yaw += SinB * 6.f * MoveW;

			// Heavy ground dust on every stomping step
			const int32 CurrentHalfCycle = FMath::FloorToInt(WalkBobPhase / PI);
			if (CurrentHalfCycle != LastFootstepHalfCycle)
			{
				LastFootstepHalfCycle = CurrentHalfCycle;
				if (!bFalling && Speed2D > 80.f)
				{
					const float SideSign = (CurrentHalfCycle % 2 == 0) ? -1.f : 1.f;
					const FVector StompLoc = GetActorLocation()
						+ GetActorRightVector() * (SideSign * 38.f)
						- FVector(0.f, 0.f, 88.f);
					ADuckVfxBurst::SpawnNiagaraEffect(
						GetWorld(),
						TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"),
						StompLoc,
						FRotator::ZeroRotator,
						FVector(1.35f));
				}
			}

			// Continuously rotating dorsal bronze wheel-halo on AnimPartL1
			HaloSpinAngle = FMath::Fmod(HaloSpinAngle + DeltaTime * (bSurging ? 260.f : 42.f), 360.f);
			PartL1Rot.Roll += HaloSpinAngle;
			if (bSurging)
			{
				const float HaloPulse = 1.0f + 0.14f * FMath::Abs(FMath::Sin(GaitAnimTime * 16.f));
				PartL1Scale = FVector(PartL1BaseScale * HaloPulse);
			}
			// The boulder on AnimPartR1 shows only while it is being lifted.
			PartR1Scale = FVector::ZeroVector;
			break;
		}

		case EDuckLocomotionGait::OracleLevitate:
		{
			if (bIsHeroRig)
			{
				// In Character Select, let the showcase choreography own Solaris's exact framing and wing pose.
				if (ShowcaseClass.IsNone())
				{
					// Solaris: serene astral levitation with tucked feet and radiant floating wings
					const float FloatWave = FMath::Sin(GaitAnimTime * 2.3f);
					const float WingWave = FMath::Sin(GaitAnimTime * 3.1f);
					RigLoc.Z += 26.f + FloatWave * 10.f;
					RigRot.Pitch -= 11.f * SmoothedMoveAlpha;
					RigRot.Roll += FMath::Cos(GaitAnimTime * 1.7f) * 4.5f;

					PartL1Loc.Z += 7.f;
					PartR1Loc.Z += 5.f;
					PartL1Rot.Pitch -= 24.f + FloatWave * 5.f;
					PartR1Rot.Pitch -= 28.f - FloatWave * 5.f;

					PartL2Rot.Roll -= 26.f + WingWave * 10.f;
					PartR2Rot.Roll += 26.f + WingWave * 10.f;
					PartL2Rot.Pitch += FloatWave * 6.f;
					PartR2Rot.Pitch += FloatWave * 6.f;

					WepLoc.Z += FloatWave * 3.5f;
					WepRot.Pitch += FloatWave * 2.5f;
				}
			}
			else
			{
				// Void Oracle / Eclipse Boss: eerie silent levitation + dual tilted gyroscopic runic rings
				RigLoc.Z += 36.f + FMath::Sin(GaitAnimTime * 1.9f) * 14.f;
				RigRot.Pitch -= 12.f * SmoothedMoveAlpha;

				const float RingSpeed = bSurging ? (52.f * 4.5f) : 52.f;
				OracleOuterYaw = FMath::Fmod(OracleOuterYaw + DeltaTime * RingSpeed, 360.f);
				OracleOuterRoll = FMath::Fmod(OracleOuterRoll + DeltaTime * RingSpeed * 0.7f, 360.f);
				OracleInnerYaw = FMath::Fmod(OracleInnerYaw + DeltaTime * RingSpeed * 1.35f, 360.f);
				OracleInnerRoll = FMath::Fmod(OracleInnerRoll + DeltaTime * RingSpeed * 0.9f, 360.f);

				PartL1Rot.Pitch += 22.f;
				PartL1Rot.Yaw += OracleOuterYaw;
				PartL1Rot.Roll += OracleOuterRoll;

				PartR1Rot.Pitch -= 26.f;
				PartR1Rot.Yaw -= OracleInnerYaw;
				PartR1Rot.Roll += OracleInnerRoll;
			}
			break;
		}

		case EDuckLocomotionGait::WraithFloat:
		{
			// Ashen Wraith: eerie swaying levitation + pendulum swinging chain-lanterns
			const float Sway = FMath::Sin(GaitAnimTime * 2.1f);
			const float SwayCos = FMath::Cos(GaitAnimTime * 1.7f);
			RigLoc.Z += 28.f + FMath::Sin(GaitAnimTime * 2.5f) * 12.f;
			RigRot.Roll += SwayCos * 7.5f;
			RigRot.Yaw += Sway * 6.5f;
			RigRot.Pitch -= 8.f * SmoothedMoveAlpha;

			// Pendulum lantern swing on AnimPartL1 / AnimPartR1
			const float LanternSwing = FMath::Sin(GaitAnimTime * 3.2f) * (12.f + 10.f * SmoothedMoveAlpha);
			const float LanternBob = FMath::Cos(GaitAnimTime * 3.2f) * 6.f;
			PartL1Loc.Z += LanternBob;
			PartL1Rot.Pitch += LanternSwing - 14.f * SmoothedMoveAlpha;
			PartL1Rot.Roll += Sway * 10.f;

			PartR1Loc.Z -= LanternBob;
			PartR1Rot.Pitch += -LanternSwing - 14.f * SmoothedMoveAlpha;
			PartR1Rot.Roll -= Sway * 10.f;
			break;
		}

		case EDuckLocomotionGait::SentinelMarch:
		{
			// Stone Sentinel: heavy rhythmic stone stomp + orbiting floating jade shields
			const float MoveW = SmoothedMoveAlpha;
			const float IdleW = 1.f - MoveW;
			if (!bFalling && Speed2D > 25.f)
			{
				WalkBobPhase += DeltaTime * FMath::Clamp(Speed2D / 64.f, 3.0f, 9.5f);
			}

			const float SinS = FMath::Sin(WalkBobPhase);
			const float StompWave = 0.5f - 0.5f * FMath::Cos(WalkBobPhase * 2.f);
			RigLoc.Z += FMath::Lerp(-8.f, 4.f, StompWave) * MoveW + Breath * 1.8f * IdleW;
			RigRot.Roll += SinS * 9.5f * MoveW;
			RigRot.Yaw += SinS * 5.f * MoveW;

			// Heavy stone footstep dust on half-cycles
			const int32 CurrentHalfCycle = FMath::FloorToInt(WalkBobPhase / PI);
			if (CurrentHalfCycle != LastFootstepHalfCycle)
			{
				LastFootstepHalfCycle = CurrentHalfCycle;
				if (!bFalling && Speed2D > 75.f)
				{
					const float SideSign = (CurrentHalfCycle % 2 == 0) ? -1.f : 1.f;
					const FVector StompLoc = GetActorLocation() + GetActorRightVector() * (SideSign * 34.f) - FVector(0.f, 0.f, 88.f);
					ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"), StompLoc, FRotator::ZeroRotator, FVector(1.2f));
				}
			}

			// Orbiting floating jade shields on AnimPartL1 / AnimPartR1
			// Integrate the orbit so changing speed cannot pop the shields across the body.
			WingBeatPhase += DeltaTime * (bSurging ? 5.2f : 2.1f);
			const float Orbit = WingBeatPhase;
			PartL1Loc.X += FMath::Cos(Orbit) * 14.f;
			PartL1Loc.Z += FMath::Sin(Orbit * 1.3f) * 12.f;
			PartL1Rot.Yaw += FMath::Sin(Orbit) * 14.f;
			PartL1Rot.Roll -= 8.f + FMath::Cos(Orbit) * 6.f;

			PartR1Loc.X -= FMath::Cos(Orbit) * 14.f;
			PartR1Loc.Z += FMath::Sin(Orbit * 1.3f + PI) * 12.f;
			PartR1Rot.Yaw -= FMath::Sin(Orbit) * 14.f;
			PartR1Rot.Roll += 8.f + FMath::Cos(Orbit) * 6.f;
			break;
		}

		case EDuckLocomotionGait::TenguSkim:
		{
			// Storm Tengu: low banking predatory glide + fast rhythmic thunder-wing beats
			const float MoveW = SmoothedMoveAlpha;
			RigLoc.Z += 20.f + FMath::Sin(GaitAnimTime * 3.6f) * 8.f;
			RigRot.Pitch -= 16.f * (0.4f + 0.6f * MoveW);
			RigRot.Roll += FMath::Sin(GaitAnimTime * 2.8f) * 8.f;

			const float BeatRate = bSurging ? 14.5f : (6.8f + 3.2f * MoveW);
			WingBeatPhase += DeltaTime * BeatRate;
			const float Flap = FMath::Sin(WingBeatPhase);
			const float FlapLag = FMath::Cos(WingBeatPhase);

			PartL1Rot.Roll += -Flap * 34.f - 10.f * MoveW;
			PartL1Rot.Pitch += FlapLag * 18.f;

			PartR1Rot.Roll += Flap * 34.f + 10.f * MoveW;
			PartR1Rot.Pitch += FlapLag * 18.f;
			break;
		}
		case EDuckLocomotionGait::MothFlutter:
		{
			// The short downstroke leads a delayed lift of the thorax. Fold
			// the wings back as speed increases and open them to cast.
			WingBeatPhase += DeltaTime * (bSurging ? 19.f : 10.4f + 3.1f * SmoothedMoveAlpha);
			const float Beat = FMath::Sin(WingBeatPhase + .25f * FMath::Sin(WingBeatPhase));
			const float Lag = FMath::Cos(WingBeatPhase);
			const float Sweep = 11.f + 42.f * Beat;
			const float Fold = 14.f * SmoothedMoveAlpha + 8.f * Lag;
			RigLoc.Z += 32.f + 7.f * Breath + 4.f * Lag;
			RigLoc.Y += 7.f * FMath::Sin(GaitAnimTime * 1.75f);
			RigRot.Pitch += 4.f * Beat;
			PartL1Rot += FRotator(11.f * Lag, -Fold, Sweep);
			PartR1Rot += FRotator(11.f * Lag, Fold, -Sweep);
			break;
		}
		case EDuckLocomotionGait::JackalBound:
		{
			// Drive gait by travel so slows and haste preserve paw cadence.
			const float Move = SmoothedMoveAlpha;
			if (!bFalling) WalkBobPhase += Speed2D * DeltaTime * (2.f * PI / 204.f);
			const float Bounce = FMath::Sin(2.f * WalkBobPhase);
			RigLoc.Z += (Bounce * 4.5f - 4.f) * Move + 1.3f * Breath * (1.f - Move);
			RigRot.Pitch *= .35f;
			RigRot.Pitch += 4.f * Move * FMath::Cos(WalkBobPhase);
			RigRot.Roll *= .5f;
			if (bFalling)
			{
				const float Rise = FMath::Clamp(static_cast<float>(Vel.Z) / 310.f, -1.f, 1.f);
				RigRot.Pitch += Rise * 13.f;
				PartL1Rot.Pitch += 38.f - 22.f * Rise;
				PartR1Rot.Pitch += 31.f - 22.f * Rise;
				PartL2Rot.Pitch -= 30.f + 18.f * Rise;
				PartR2Rot.Pitch -= 35.f + 18.f * Rise;
			}
			else
			{
				// Opposite diagonal pairs. Lift the paw only on recovery.
				auto StepPaw = [&](float Phase, FVector& Pos, FRotator& Rot)
				{
					Rot.Pitch += 37.f * Move * FMath::Sin(Phase);
					Pos.Z += Move * (13.f * FMath::Max(0.f, FMath::Cos(Phase)) - 3.f * Bounce);
				};
				StepPaw(WalkBobPhase, PartL1Loc, PartL1Rot);
				StepPaw(WalkBobPhase + PI, PartR1Loc, PartR1Rot);
				StepPaw(WalkBobPhase + PI - .3f, PartL2Loc, PartL2Rot);
				StepPaw(WalkBobPhase - .3f, PartR2Loc, PartR2Rot);
			}
			break;
		}
		case EDuckLocomotionGait::BeetleCrawl:
		{
			// A low scuttle behind an upright mirror. The mirror drops and the shell opens for the whole attack.
			const float Move = SmoothedMoveAlpha;
			if (!bFalling) WalkBobPhase += Speed2D * DeltaTime * (2.f * PI / 92.f);
			RigLoc.Z += 3.f * FMath::Abs(FMath::Sin(WalkBobPhase)) * Move + 1.2f * Breath * (1.f - Move);
			RigRot.Pitch *= .25f;
			RigRot.Roll = RigRot.Roll * .4f + 2.6f * Move * FMath::Sin(WalkBobPhase);
			RigRot.Yaw += 2.4f * Move * FMath::Cos(WalkBobPhase);
			const bool bOpen = ActiveAnimAction == EDuckAnimAction::EnemyTelegraph || ActiveAnimAction == EDuckAnimAction::EnemyRecover;
			ShellOpen = FMath::FInterpTo(ShellOpen, bOpen ? 1.f : 0.f, DeltaTime, bOpen ? 11.f : 6.f);
			const float Quiver = 4.f * ShellOpen * FMath::Sin(GaitAnimTime * 31.f);
			PartL1Rot += FRotator(-46.f - Quiver, 40.f, -14.f) * ShellOpen;
			PartR1Rot += FRotator(-46.f + Quiver, -40.f, 14.f) * ShellOpen;
			PartL2Rot.Pitch -= 80.f * ShellOpen;
			break;
		}
		case EDuckLocomotionGait::BellSway:
		{
			// Hops from foot to foot, so the whole bell swings.
			const float Move = SmoothedMoveAlpha;
			if (!bFalling) WalkBobPhase += Speed2D * DeltaTime * (2.f * PI / 176.f);
			const float Swing = FMath::Sin(WalkBobPhase);
			RigLoc.Z += 9.f * FMath::Abs(Swing) * Move + 1.6f * Breath * (1.f - Move);
			RigRot.Pitch *= .5f;
			RigRot.Pitch += 5.f * Move * FMath::Cos(2.f * WalkBobPhase);
			RigRot.Roll += 10.f * Swing * Move + 3.f * (1.f - Move) * FMath::Sin(GaitAnimTime * 1.7f);
			break;
		}
		case EDuckLocomotionGait::BallRoll:
		{
			// Rolls over its own middle. It comes to rest face up front before the fuse burns down.
			constexpr float Radius = 50.f;
			WalkBobPhase += Speed2D * DeltaTime / (Radius * FMath::Max(.1, GetActorScale3D().X));
			if (Speed2D < 40.f || bSurging)
			{
				WalkBobPhase = FMath::FInterpTo(WalkBobPhase, 2.f * PI * FMath::RoundToFloat(WalkBobPhase / (2.f * PI)), DeltaTime, 13.f);
			}
			float Swell = 1.f + .025f * Breath;
			if (ActiveAnimAction == EDuckAnimAction::EnemyTelegraph)
			{
				const float Fuse = FMath::Clamp(AnimElapsed / FMath::Max(.01f, AnimDuration), 0.f, 1.f);
				Swell = 1.f + .5f * Fuse * Fuse + .06f * Fuse * FMath::Sin(AnimElapsed * (18.f + 40.f * Fuse));
			}
			StylizedRigRoot->SetRelativeScale3D(FVector(Swell));
			RigRot = FRotator(-FMath::RadiansToDegrees(FMath::Fmod(WalkBobPhase, 2.f * PI)), 0.f, 0.f);
			const FVector Core(0.f, 0.f, Radius * Swell);
			RigLoc += Core - RigRot.RotateVector(Core);
			RigLoc.Z += 5.f * SmoothedMoveAlpha * FMath::Abs(FMath::Sin(WalkBobPhase * .5f));
			break;
		}
		}

		// Landing crouch dip (-16 uu)
		if (LandingDipTimer > 0.f)
		{
			LandingDipTimer = FMath::Max(0.f, LandingDipTimer - DeltaTime);
			const float LandAlpha = 1.f - (LandingDipTimer / 0.20f);
			const float DipCurve = FMath::Sin(LandAlpha * PI);
			RigLoc.Z -= 16.f * DipCurve;
			RigRot.Pitch -= 7.f * DipCurve;
		}
	}

	// Subclass additive animations (e.g. Boss windups)
	{
		FVector ExtraLoc = FVector::ZeroVector;
		FRotator ExtraRot = FRotator::ZeroRotator;
		GetAdditionalRigAnimOffset(DeltaTime, ExtraLoc, ExtraRot);
		RigLoc += ExtraLoc;
		RigRot += ExtraRot;
	}

	// The grip is the third spine point of the imported right wing, in local cm.
	// Keep the handle on the same bracer in selection and in play. Apply authored
	// strike and recoil translations afterwards so they still have their full reach.
	auto BracerGrip = [&]()
	{
		return PartR2Loc + PartR2Rot.RotateVector(FVector(-14.f, 21.f, -5.f));
	};
	if ((LocomotionGait == EDuckLocomotionGait::HeroBiped || bIsHeroRig) && bHasCustomWeapon && bHasPartR2)
	{
		PartR2Rot.Yaw = -78.f;
		PartR2Rot.Roll = -4.f - 2.f * FMath::Sin(IdleBreathPhase);
		WepLoc = BracerGrip();
	}

	AddMovePose(DeltaTime, RigLoc, RigRot, WepLoc, WepRot, PartL2Rot, PartR2Rot);

	// Layered procedural combat & world action curves
	if (ActiveAnimAction != EDuckAnimAction::None)
	{
		AnimElapsed += DeltaTime;
		const float Alpha = FMath::Clamp(AnimElapsed / FMath::Max(0.05f, AnimDuration), 0.f, 1.f);

		switch (ActiveAnimAction)
		{
		case EDuckAnimAction::MeleeSwing1:
		{
			// Right-to-left horizontal cleave: windup right -> whip across left -> spring recovery
			const float WingSweep = FMath::Sin(Alpha * PI);
			if (LocomotionGait == EDuckLocomotionGait::HeroBiped)
			{
				PartL2Rot.Roll -= 28.f * WingSweep;
				PartL2Rot.Pitch -= 24.f * WingSweep;
				PartR2Rot.Roll += 34.f * WingSweep;
				PartR2Rot.Pitch += 18.f * WingSweep;
			}

			if (Alpha < 0.22f)
			{
				const float T = Alpha / 0.22f;
				const float Ease = FMath::InterpEaseOut(0.f, 1.f, T, 2.f);
				RigRot.Yaw += 38.f * Ease;
				RigRot.Pitch += 6.f * Ease;
				WepLoc += FVector(-12.f, 20.f, 8.f) * Ease;
				WepRot += FRotator(14.f, 70.f, 12.f) * Ease;
			}
			else if (Alpha < 0.54f)
			{
				const float T = (Alpha - 0.22f) / 0.32f;
				const float Whip = FMath::InterpEaseOut(0.f, 1.f, T, 3.f);
				RigRot.Yaw += FMath::Lerp(38.f, -46.f, Whip);
				RigRot.Pitch += FMath::Lerp(6.f, -12.f, Whip);
				RigLoc.X += 18.f * FMath::Sin(Whip * PI);
				WepLoc += FMath::Lerp(FVector(-12.f, 20.f, 8.f), FVector(34.f, -34.f, 2.f), Whip);
				WepRot += FMath::Lerp(FRotator(14.f, 70.f, 12.f), FRotator(-10.f, -110.f, -24.f), Whip);
			}
			else
			{
				const float T = (Alpha - 0.54f) / 0.46f;
				const float Back = 1.f - FMath::SmoothStep(0.f, 1.f, T);
				RigRot.Yaw += -46.f * Back;
				RigRot.Pitch += -12.f * Back;
				WepLoc += FVector(34.f, -34.f, 2.f) * Back;
				WepRot += FRotator(-10.f, -110.f, -24.f) * Back;
			}
			break;
		}
		case EDuckAnimAction::MeleeSwing2:
		{
			// Left-to-right upward diagonal reverse cleave
			const float WingSweep = FMath::Sin(Alpha * PI);
			if (LocomotionGait == EDuckLocomotionGait::HeroBiped)
			{
				PartL2Rot.Roll -= 34.f * WingSweep;
				PartL2Rot.Pitch += 18.f * WingSweep;
				PartR2Rot.Roll += 28.f * WingSweep;
				PartR2Rot.Pitch -= 24.f * WingSweep;
			}

			if (Alpha < 0.22f)
			{
				const float T = Alpha / 0.22f;
				const float Ease = FMath::InterpEaseOut(0.f, 1.f, T, 2.f);
				RigRot.Yaw += -42.f * Ease;
				RigRot.Pitch += -10.f * Ease;
				WepLoc += FVector(-8.f, -30.f, -16.f) * Ease;
				WepRot += FRotator(-36.f, -96.f, 26.f) * Ease;
			}
			else if (Alpha < 0.54f)
			{
				const float T = (Alpha - 0.22f) / 0.32f;
				const float Whip = FMath::InterpEaseOut(0.f, 1.f, T, 3.f);
				RigRot.Yaw += FMath::Lerp(-42.f, 48.f, Whip);
				RigRot.Pitch += FMath::Lerp(-10.f, 10.f, Whip);
				RigLoc.Z += 10.f * FMath::Sin(Whip * PI);
				WepLoc += FMath::Lerp(FVector(-8.f, -30.f, -16.f), FVector(32.f, 26.f, 28.f), Whip);
				WepRot += FMath::Lerp(FRotator(-36.f, -96.f, 26.f), FRotator(42.f, 88.f, -22.f), Whip);
			}
			else
			{
				const float T = (Alpha - 0.54f) / 0.46f;
				const float Back = 1.f - FMath::SmoothStep(0.f, 1.f, T);
				RigRot.Yaw += 48.f * Back;
				RigRot.Pitch += 10.f * Back;
				WepLoc += FVector(32.f, 26.f, 28.f) * Back;
				WepRot += FRotator(42.f, 88.f, -22.f) * Back;
			}
			break;
		}
		case EDuckAnimAction::MeleeSwing3:
		{
			// Heavy Overhead Finisher: rise & overhead lift -> crashing downward slam -> grounded recovery
			if (Alpha < 0.32f)
			{
				const float T = Alpha / 0.32f;
				const float Lift = FMath::SmoothStep(0.f, 1.f, T);
				RigLoc.Z += 18.f * Lift;
				RigRot.Pitch += 16.f * Lift;
				WepLoc += FVector(-6.f, -14.f, 54.f) * Lift;
				WepRot += FRotator(115.f, -18.f, 0.f) * Lift;
				if (LocomotionGait == EDuckLocomotionGait::HeroBiped)
				{
					PartL2Rot.Roll -= 38.f * Lift;
					PartR2Rot.Roll += 38.f * Lift;
					PartL2Rot.Pitch += 24.f * Lift;
					PartR2Rot.Pitch += 24.f * Lift;
				}
			}
			else if (Alpha < 0.56f)
			{
				const float T = (Alpha - 0.32f) / 0.24f;
				const float Crash = FMath::InterpEaseIn(0.f, 1.f, T, 2.5f);
				RigLoc.Z += FMath::Lerp(18.f, -20.f, Crash);
				RigRot.Pitch += FMath::Lerp(16.f, -24.f, Crash);
				WepLoc += FMath::Lerp(FVector(-6.f, -14.f, 54.f), FVector(46.f, -10.f, -24.f), Crash);
				WepRot += FMath::Lerp(FRotator(115.f, -18.f, 0.f), FRotator(-82.f, -14.f, 0.f), Crash);
				if (LocomotionGait == EDuckLocomotionGait::HeroBiped)
				{
					PartL2Rot.Roll += FMath::Lerp(-38.f, -14.f, Crash);
					PartR2Rot.Roll += FMath::Lerp(38.f, 14.f, Crash);
					PartL2Rot.Pitch += FMath::Lerp(24.f, -38.f, Crash);
					PartR2Rot.Pitch += FMath::Lerp(24.f, -38.f, Crash);
				}

				if (!bTriggeredActionImpact && T >= 0.72f)
				{
					bTriggeredActionImpact = true;
					if (CombatJuice)
					{
						CombatJuice->TriggerSquashStretch(FVector(1.24f, 1.24f, 0.76f), 14.f);
					}
				}
			}
			else
			{
				const float T = (Alpha - 0.56f) / 0.44f;
				const float Back = 1.f - FMath::SmoothStep(0.f, 1.f, T);
				RigLoc.Z += -20.f * Back;
				RigRot.Pitch += -24.f * Back;
				WepLoc += FVector(46.f, -10.f, -24.f) * Back;
				WepRot += FRotator(-82.f, -14.f, 0.f) * Back;
				if (LocomotionGait == EDuckLocomotionGait::HeroBiped)
				{
					PartL2Rot.Pitch -= 38.f * Back;
					PartR2Rot.Pitch -= 38.f * Back;
				}
			}
			break;
		}
		case EDuckAnimAction::RangedShot:
		{
			const float Kick = FMath::Pow(1.f - Alpha, 1.8f);
			// Guns kick less so the barrel stays on the bolt's line
			WepLoc.X -= (bHasWeaponMuzzle ? 10.f : 22.f) * Kick;
			WepLoc.Z += (bHasWeaponMuzzle ? 2.f : 4.f) * Kick;
			WepRot.Pitch += (bHasWeaponMuzzle ? 5.f : 14.f) * Kick;
			RigRot.Pitch += 5.5f * Kick;
			RigRot.Yaw += 5.f * Kick;
			break;
		}
		case EDuckAnimAction::DashRoll:
		{
			const float DiveCurve = FMath::Sin(Alpha * PI);
			RigRot.Pitch -= 34.f * DiveCurve;
			RigRot.Yaw += Alpha * 360.f;
			RigLoc.Z -= 14.f * DiveCurve;
			WepLoc += FVector(-14.f, 10.f, -6.f) * DiveCurve;
			if (LocomotionGait == EDuckLocomotionGait::HeroBiped || bIsHeroRig)
			{
				PartL2Rot.Roll -= 32.f * DiveCurve;
				PartR2Rot.Roll += 32.f * DiveCurve;
				PartL2Rot.Pitch -= 36.f * DiveCurve;
				PartR2Rot.Pitch -= 36.f * DiveCurve;
			}
			break;
		}
		case EDuckAnimAction::HeroRoll:
		{
			// One somersault along the way the duck moves, turning around the belly
			const FVector Along = GetActorQuat().UnrotateVector(GetVelocity().IsNearlyZero(50.f) ? GetActorForwardVector() : GetVelocity().GetSafeNormal2D());
			const FQuat Turn(FVector::CrossProduct(FVector::UpVector, Along).GetSafeNormal(), FMath::SmoothStep(0.f, 1.f, Alpha) * UE_TWO_PI);
			TurnRigAround(Turn, FVector(0.f, 0.f, 52.f), RigLoc, RigRot);
			const float Tuck = FMath::Sin(Alpha * PI);
			RigLoc.Z -= 26.f * Tuck;
			PartL2Rot.Roll += 34.f * Tuck;
			PartR2Rot.Roll -= 34.f * Tuck;
			WepLoc += FVector(-10.f, -18.f, -8.f) * Tuck;
			break;
		}
		case EDuckAnimAction::AbilityCast:
		{
			if (Alpha < 0.35f)
			{
				const float T = FMath::SmoothStep(0.f, 1.f, Alpha / 0.35f);
				RigLoc.Z -= 18.f * T;
				RigRot.Pitch -= 14.f * T;
				WepLoc.Z -= 8.f * T;
			}
			else
			{
				const float T = (Alpha - 0.35f) / 0.65f;
				const float Burst = FMath::Sin(T * PI);
				RigLoc.Z += 16.f * Burst;
				RigRot.Pitch += 12.f * Burst;
				WepLoc.Z += 28.f * Burst;
				WepRot.Pitch += 42.f * Burst;
				if (LocomotionGait == EDuckLocomotionGait::HeroBiped || bIsHeroRig)
				{
					PartL2Rot.Roll -= 38.f * Burst;
					PartR2Rot.Roll += 38.f * Burst;
				}
			}
			break;
		}
		case EDuckAnimAction::LeapSlamAir:
		{
			if (Alpha < 0.72f)
			{
				const float T = Alpha / 0.72f;
				RigRot.Pitch -= T * 360.f;
				WepLoc += FVector(-6.f, -8.f, 44.f);
				WepRot.Pitch += 95.f;
			}
			else
			{
				const float T = (Alpha - 0.72f) / 0.28f;
				RigRot.Pitch -= 28.f * T;
				WepLoc += FVector(38.f, -8.f, -18.f) * T;
				WepRot.Pitch -= 80.f * T;
			}
			break;
		}
		case EDuckAnimAction::ItemReceive:
		{
			const float Arch = FMath::Sin(Alpha * PI);
			RigLoc.Z += 24.f * Arch;
			RigRot.Pitch += 12.f * Arch;
			WepLoc += FVector(10.f, -8.f, 48.f) * Arch;
			WepRot.Pitch += 78.f * Arch;
			if (LocomotionGait == EDuckLocomotionGait::HeroBiped || bIsHeroRig)
			{
				PartL2Rot.Roll -= 42.f * Arch;
				PartR2Rot.Roll += 42.f * Arch;
				PartL2Rot.Pitch += 18.f * Arch;
				PartR2Rot.Pitch += 18.f * Arch;
			}

			// Soft golden rim pulse on custom character materials during triumph pose
			if (HitFlashTimer <= 0.f)
			{
				const float RimGlow = 0.42f * Arch;
				for (UMaterialInstanceDynamic* CustomMID : CustomMeshMIDs)
				{
					if (CustomMID)
					{
						CustomMID->SetScalarParameterValue(TEXT("HitFlash"), RimGlow);
						CustomMID->SetVectorParameterValue(TEXT("HitFlashColor"), FLinearColor(1.0f, 0.85f, 0.32f, 1.f));
					}
				}
			}
			break;
		}
		case EDuckAnimAction::EnemyTelegraph:
		{
			const float Charge = FMath::SmoothStep(0.f, .6f, Alpha) * (1.f - FMath::SmoothStep(.78f, 1.f, Alpha));
			const float Tremor = FMath::Sin(AnimElapsed * 38.f) * 1.5f * Charge;
			RigLoc.Z -= 14.f * Charge;
			RigRot.Pitch += 18.f * Charge;
			RigRot.Roll += Tremor;

			if (LocomotionGait == EDuckLocomotionGait::JackalBound)
			{
				RigLoc.X -= 15.f * Charge;
				RigRot.Pitch -= 24.f * Charge;
				PartL1Rot.Pitch += 33.f * Charge;
				PartR1Rot.Pitch += 33.f * Charge;
				PartL2Rot.Pitch -= 32.f * Charge;
				PartR2Rot.Pitch -= 32.f * Charge;
			}
			else if (LocomotionGait == EDuckLocomotionGait::MothFlutter)
			{
				RigLoc.Z += 48.f * Charge;
				PartL1Rot.Roll = FMath::Lerp(PartL1Rot.Roll, 54., double(Charge));
				PartR1Rot.Roll = FMath::Lerp(PartR1Rot.Roll, -54., double(Charge));
			}
			else if (LocomotionGait == EDuckLocomotionGait::PredatorStalk)
			{
				// Rift Stalker: flare scythe-claws wide open, then snap violently inward on strike!
				if (Alpha < 0.65f)
				{
					const float FlareT = FMath::InterpEaseOut(0.f, 1.f, Alpha / 0.65f, 2.f);
					PartL1Rot.Yaw -= 44.f * FlareT;
					PartL1Rot.Roll -= 28.f * FlareT;
					PartL1Rot.Pitch += 34.f * FlareT;

					PartR1Rot.Yaw += 44.f * FlareT;
					PartR1Rot.Roll += 28.f * FlareT;
					PartR1Rot.Pitch += 34.f * FlareT;
				}
				else
				{
					const float SnapT = FMath::InterpEaseIn(0.f, 1.f, (Alpha - 0.65f) / 0.35f, 2.5f);
					PartL1Rot.Yaw += FMath::Lerp(-44.f, 38.f, SnapT);
					PartL1Rot.Roll += FMath::Lerp(-28.f, 16.f, SnapT);
					PartL1Rot.Pitch += FMath::Lerp(34.f, -52.f, SnapT);
					PartL1Loc.X += 18.f * SnapT;

					PartR1Rot.Yaw += FMath::Lerp(44.f, -38.f, SnapT);
					PartR1Rot.Roll += FMath::Lerp(28.f, -16.f, SnapT);
					PartR1Rot.Pitch += FMath::Lerp(34.f, -52.f, SnapT);
					PartR1Loc.X += 18.f * SnapT;
				}
			}
			else if (LocomotionGait == EDuckLocomotionGait::SeraphHover)
			{
				// Spirit wings flare back as venom charges
				PartL1Rot.Yaw -= 18.f * Charge;
				PartR1Rot.Yaw += 18.f * Charge;
			}
			else if (LocomotionGait == EDuckLocomotionGait::WraithFloat)
			{
				// Chain-lanterns flare outward and upward as molten bolts gather
				PartL1Loc.Y -= 26.f * Charge;
				PartL1Loc.Z += 22.f * Charge;
				PartL1Rot.Roll -= 28.f * Charge;

				PartR1Loc.Y += 26.f * Charge;
				PartR1Loc.Z += 22.f * Charge;
				PartR1Rot.Roll += 28.f * Charge;
			}
			else if (LocomotionGait == EDuckLocomotionGait::SentinelMarch)
			{
				// Jade shields pull back on wind-up, then slam violently forward on shockwave!
				if (Alpha < 0.70f)
				{
					const float PullT = FMath::SmoothStep(0.f, 1.f, Alpha / 0.70f);
					PartL1Loc.X -= 22.f * PullT;
					PartL1Loc.Y -= 18.f * PullT;
					PartL1Loc.Z += 24.f * PullT;
					PartR1Loc.X -= 22.f * PullT;
					PartR1Loc.Y += 18.f * PullT;
					PartR1Loc.Z += 24.f * PullT;
				}
				else
				{
					const float SlamT = FMath::InterpEaseIn(0.f, 1.f, (Alpha - 0.70f) / 0.30f, 2.2f);
					PartL1Loc.X += FMath::Lerp(-22.f, 52.f, SlamT);
					PartL1Loc.Z += FMath::Lerp(24.f, -28.f, SlamT);
					PartR1Loc.X += FMath::Lerp(-22.f, 52.f, SlamT);
					PartR1Loc.Z += FMath::Lerp(24.f, -28.f, SlamT);
				}
			}
			else if (LocomotionGait == EDuckLocomotionGait::TenguSkim)
			{
				// Thunder-wings fold tightly backward into a razor lightning dive!
				PartL1Rot.Yaw -= 46.f * Charge;
				PartL1Rot.Roll -= 32.f * Charge;
				PartR1Rot.Yaw += 46.f * Charge;
				PartR1Rot.Roll += 32.f * Charge;
				RigRot.Pitch -= 22.f * Charge;
			}
			else if (LocomotionGait == EDuckLocomotionGait::BellSway)
			{
				// Swings wider and wider until it strikes.
				const float Heave = FMath::SmoothStep(0.f, .9f, Alpha);
				RigLoc.Z += 14.f * Charge + 10.f * Heave;
				RigRot.Pitch += -18.f * Charge + 27.f * Heave * FMath::Cos(PI * 5.f * Alpha);
			}
			else if (LocomotionGait == EDuckLocomotionGait::BallRoll)
			{
				// The gait already swells it. Only the shiver is left over.
				RigLoc += FVector(0.f, 2.f * Tremor, 14.f * Charge);
				RigRot.Pitch -= 18.f * Charge;
			}
			break;
		}
		case EDuckAnimAction::EnemyThrowWindup:
		{
			const float Rear = FMath::SmoothStep(0.f, .7f, Alpha);
			const float Shake = FMath::Sin(AnimElapsed * 46.f) * Rear;
			if (LocomotionGait == EDuckLocomotionGait::BehemothStomp)
			{
				// Rears up on its hind legs and lifts a boulder over its head.
				RigLoc += FVector(-26.f, 0.f, 16.f) * Rear;
				RigRot.Pitch += 34.f * Rear;
				PartR1Loc.Z += 46.f * Rear;
				PartR1Rot.Yaw += 150.f * Alpha;
				PartR1Scale = FVector(PartR1BaseScale * FMath::InterpEaseOut(0.f, 1.f, FMath::Min(1.f, Alpha / .6f), 2.f));
			}
			else
			{
				// The borer stays above ground, leans far back with its claws spread and shakes.
				RigLoc += FVector(-24.f, 0.f, 12.f) * Rear;
				RigRot.Pitch += 40.f * Rear;
				RigRot.Roll += 3.5f * Shake;
				PartL1Rot += FRotator(58.f, -62.f, -34.f) * Rear;
				PartR1Rot += FRotator(58.f, 62.f, 34.f) * Rear;
				PartL1Loc.Y -= 14.f * Rear;
				PartR1Loc.Y += 14.f * Rear;
			}
			break;
		}
		case EDuckAnimAction::EnemyThrowRelease:
		{
			// Whips forward from the raised pose, then settles.
			const float Whip = FMath::Clamp(Alpha / .22f, 0.f, 1.f);
			const float Settle = 1.f - FMath::SmoothStep(.35f, 1.f, Alpha);
			RigLoc.X += FMath::Lerp(-25.f, 26.f, Whip) * Settle;
			RigRot.Pitch += FMath::Lerp(36.f, -26.f, Whip) * Settle;
			if (LocomotionGait != EDuckLocomotionGait::BehemothStomp)
			{
				PartL1Rot += FRotator(58.f, -62.f, -34.f) * (1.f - Whip);
				PartR1Rot += FRotator(58.f, 62.f, 34.f) * (1.f - Whip);
			}
			break;
		}
		case EDuckAnimAction::EnemyRecover:
		{
			const float Settle = 1.f - FMath::SmoothStep(0.f, 1.f, Alpha);
			if (LocomotionGait == EDuckLocomotionGait::PredatorStalk)
			{
				RigLoc.X += 13.f * FMath::Sin(PI * Alpha);
				PartL1Rot += FRotator(-52.f, 38.f, 16.f) * Settle;
				PartR1Rot += FRotator(-52.f, -38.f, -16.f) * Settle;
				PartL1Loc.X += 18.f * Settle;
				PartR1Loc.X += 18.f * Settle;
			}
			else if (LocomotionGait == EDuckLocomotionGait::JackalBound)
			{
				const float Absorb = FMath::Sin(PI * FMath::Sqrt(Alpha));
				RigLoc.Z -= 13.f * Absorb;
				RigRot.Pitch -= 9.f * Absorb;
				PartL1Rot.Pitch += 39.f * Absorb;
				PartR1Rot.Pitch += 39.f * Absorb;
			}
			else
			{
				RigLoc.X -= 16.f * Settle;
				RigRot.Pitch -= 12.f * Settle;
				PartL1Rot.Yaw -= 24.f * Settle;
				PartR1Rot.Yaw += 24.f * Settle;
			}
			break;
		}
		case EDuckAnimAction::HitStagger:
		{
			const float Flinch = FMath::Sin(Alpha * PI);
			RigLoc.X -= 18.f * Flinch;
			RigRot.Pitch += 20.f * Flinch;
			RigRot.Roll += 12.f * Flinch;
			break;
		}
		case EDuckAnimAction::DeathFall:
		{
			if (LocomotionGait == EDuckLocomotionGait::BallRoll)
			{
				// It bursts instead of falling over.
				const float Burst = Alpha < .22f ? 1.f + 2.f * Alpha : 1.44f - 6.f * (Alpha - .22f);
				StylizedRigRoot->SetRelativeScale3D(FVector(FMath::Max(.01f, Burst)));
				break;
			}
			const float EaseFall = FMath::Clamp(Alpha * Alpha, 0.f, 1.f);
			RigLoc.Z = -92.f + 16.f * FMath::Sin(Alpha * PI) - 24.f * EaseFall;
			RigRot.Pitch = -86.f * EaseFall;
			RigRot.Roll = 44.f * EaseFall;
			break;
		}
		default:
			break;
		}

		if (Alpha >= 1.f && ActiveAnimAction != EDuckAnimAction::DeathFall)
		{
			if (ActiveAnimAction == EDuckAnimAction::ItemReceive && HitFlashTimer <= 0.f)
			{
				for (UMaterialInstanceDynamic* CustomMID : CustomMeshMIDs)
				{
					if (CustomMID) CustomMID->SetScalarParameterValue(TEXT("HitFlash"), 0.0f);
				}
			}
			ActiveAnimAction = EDuckAnimAction::None;
		}
	}

	if (EmoteTime >= 0.f)
	{
		EmoteTime += DeltaTime;
		if (EmoteTime >= EmoteDuration || ActiveAnimAction != EDuckAnimAction::None || !ShowcaseClass.IsNone()) EmoteTime = -1.f;
	}
	if (EmoteTime >= 0.f)
	{
		// The weapon stays in the right wing, so the left one does most of the talking.
		const float T = EmoteTime;
		const float W = FMath::SmoothStep(0.f, 0.16f, T) * (1.f - FMath::SmoothStep(EmoteDuration - 0.3f, EmoteDuration, T));
		const float Feet = W * (1.f - SmoothedMoveAlpha);
		switch (static_cast<EDuckEmote>(EmotePose))
		{
		case EDuckEmote::Quack:
		{
			// Two calls, beak up
			const float Call = FMath::Square(FMath::Sin(PI * FMath::Min(T / 0.55f, 2.f)));
			RigRot.Pitch += 20.f * Call * W;
			RigLoc.Z += 7.f * Call * W;
			PartL2Rot.Roll += 46.f * Call * W;
			break;
		}
		case EDuckEmote::Wave:
			RigRot.Roll += 7.f * W;
			PartL2Loc += FVector(6.f, -9.f, 12.f) * W;	// Clear of cloaks and armour
			PartL2Rot.Yaw += 48.f * W;
			PartL2Rot.Roll += (62.f + 26.f * FMath::Sin(T * 13.f)) * W;
			break;
		case EDuckEmote::Dance:
		{
			const float Beat = FMath::Sin(T * 9.f);
			const float Hop = FMath::Abs(FMath::Cos(T * 9.f));
			RigRot.Yaw += 30.f * Beat * W;
			RigRot.Roll += 13.f * Beat * W;
			RigLoc.Z += 13.f * Hop * W;
			RigLoc.Y += 9.f * Beat * W;
			PartL2Rot.Yaw += 40.f * W;
			PartL2Rot.Roll += (42.f + 34.f * Beat) * W;
			PartL1Rot.Pitch += 26.f * FMath::Max(0.f, Beat) * Feet;
			PartR1Rot.Pitch += 26.f * FMath::Max(0.f, -Beat) * Feet;
			PartL1Loc.Z += 9.f * FMath::Max(0.f, Beat) * Feet;
			PartR1Loc.Z += 9.f * FMath::Max(0.f, -Beat) * Feet;
			break;
		}
		case EDuckEmote::Laugh:
			RigRot.Pitch += (15.f + 5.f * FMath::Sin(T * 24.f)) * W;
			RigLoc.Z += 4.f * FMath::Abs(FMath::Sin(T * 12.f)) * W;
			PartL2Rot.Yaw += 100.f * W;	// Holding its belly
			PartL2Rot.Roll += 9.f * FMath::Sin(T * 24.f) * W;
			break;
		case EDuckEmote::Cry:
			// Head down with small sobs, wing to the face
			RigRot.Pitch -= (24.f + 3.f * FMath::Sin(T * 11.f)) * W;
			RigLoc.Z -= (6.f - 2.5f * FMath::Abs(FMath::Sin(T * 5.5f))) * W;
			PartL2Loc += FVector(12.f, -6.f, 10.f) * W;
			PartL2Rot.Yaw += 112.f * W;
			PartL2Rot.Roll += (44.f + 5.f * FMath::Sin(T * 11.f)) * W;
			break;
		case EDuckEmote::Angry:
		{
			const float Stomp = FMath::Sin(T * 12.f);
			RigRot.Pitch -= 11.f * W;
			RigRot.Yaw += 8.f * FMath::Sin(T * 25.f) * W;
			RigLoc.Z -= 5.f * FMath::Abs(Stomp) * W;
			PartL2Rot.Yaw += 30.f * W;
			PartL2Rot.Roll += (34.f + 12.f * FMath::Sin(T * 25.f)) * W;
			PartL1Loc.Z += 15.f * FMath::Max(0.f, Stomp) * Feet;
			PartR1Loc.Z += 15.f * FMath::Max(0.f, -Stomp) * Feet;
			break;
		}
		case EDuckEmote::ThumbsUp:
		{
			const float Nod = FMath::Square(FMath::Sin(PI * FMath::Min(T / 0.45f, 2.f)));
			RigRot.Pitch -= 13.f * Nod * W;
			PartL2Loc += FVector(12.f, -10.f, 10.f) * W;
			PartL2Rot.Yaw += 88.f * W;
			PartL2Rot.Roll += 58.f * W;
			break;
		}
		case EDuckEmote::Heart:
			RigRot.Roll += 11.f * FMath::Sin(T * 6.6f) * W;
			RigRot.Pitch += 7.f * W;
			RigLoc.Z += 8.f * FMath::Abs(FMath::Sin(T * 6.6f)) * W;
			PartL2Loc += FVector(6.f, -9.f, 12.f) * W;
			PartL2Rot.Yaw += 56.f * W;
			PartL2Rot.Roll += (74.f + 10.f * FMath::Sin(T * 6.6f)) * W;
			break;
		default:
			break;
		}
	}

	// Selection choreography is local to the visual rig. Capsule movement,
	// ability state and the replicated combat animation channel stay untouched.
	const bool bShowcase = !ShowcaseClass.IsNone() && (LocomotionGait == EDuckLocomotionGait::HeroBiped || bIsHeroRig);
	if (bShowcase)
	{
		const float T = ShowcaseProgress;
		const float Turn = 1.f - FMath::SmoothStep(0.f, 0.74f, T);
		const float Flourish = FMath::Sin(PI * T);
		const float Settle = FMath::Sin(PI * FMath::SmoothStep(0.48f, 1.f, T));
		float Spread = 0.f;
		float Lift = 0.f;
		RigRot.Roll = 0.f; // Ignore locomotion banking when the camera cuts.
		if (ShowcaseClass == TEXT("Strider"))
		{
			// RICOCHET: Swagger hop + sleek 360 quickdraw spin into crisp aim-down-sights!
			const float Hop = FMath::Sin(PI * FMath::SmoothStep(0.f, 0.46f, T));
			const float SpinT = 1.f - FMath::SmoothStep(0.14f, 0.72f, T);
			const float Quickdraw = FMath::SmoothStep(0.62f, 0.92f, T);
			RigLoc += FVector(-46.f * Turn, 0.f, 22.f * Hop);
			RigRot.Yaw += 360.f * SpinT - 8.f * Quickdraw;
			RigRot.Pitch -= 10.f * Hop;
			PartL1Rot.Pitch += 34.f * Hop;
			PartR1Rot.Pitch -= 36.f * Hop;
			WepRot = FRotator(6.f + 22.f * Settle, 68.f - 42.f * Turn, -12.f * Hop);
			Lift = 20.f * Settle + 10.f * Quickdraw;
			Spread = 42.f * Hop + 14.f * Quickdraw;
		}
		else if (ShowcaseClass == TEXT("PyreSeer"))
		{
			// SOLARIS: Weightless astral hover rise with tucked feet, radiant unfurled wings, and lofty upright scepter!
			const float Rise = FMath::SmoothStep(0.f, 0.68f, T);
			RigLoc.Z += 4.f + 16.f * Flourish + 4.f * Rise;
			RigRot.Yaw -= 165.f * Turn;
			RigRot.Pitch += 6.f * Flourish;
			PartL1Rot.Pitch -= 30.f * (0.4f + 0.6f * Flourish);
			PartR1Rot.Pitch -= 34.f * (0.4f + 0.6f * Flourish);
			WepRot = FRotator(-6.f - 10.f * Flourish, 12.f + 92.f * Turn, 10.f + 12.f * Flourish);
			Lift = 16.f * Flourish + 6.f * Rise;
			Spread = 52.f * Flourish + 14.f * Rise;
		}
		else if (ShowcaseClass == TEXT("UmbraBlade"))
		{
			// VEX: Low crouched reaper dash-in + blistering 540 phantom spin into razor guard!
			const float SpinT = 1.f - FMath::SmoothStep(0.f, 0.68f, T);
			const float Crouch = FMath::Sin(PI * FMath::SmoothStep(0.f, 0.52f, T));
			RigLoc += FVector(-64.f * Turn, 0.f, -12.f * Crouch + 10.f * Settle);
			RigRot.Yaw += 540.f * SpinT - 18.f * Settle;
			RigRot.Pitch -= 16.f * Crouch + 6.f * Settle;
			PartL1Rot.Pitch += 24.f * Crouch;
			PartR1Rot.Pitch -= 24.f * Crouch;
			WepRot = FRotator(28.f - 44.f * Flourish, 56.f + 28.f * Flourish, 14.f * Crouch);
			Lift = 12.f * Settle;
			Spread = 38.f * Flourish;
		}
		else if (ShowcaseClass == TEXT("VerdantWarden"))
		{
			// BRAMBLE: Deep feral predator crouch -> springing pounce forward -> savage chest-high beast roar!
			const float Crouch = FMath::Sin(PI * FMath::SmoothStep(0.f, 0.34f, T));
			const float Pounce = FMath::Sin(PI * FMath::SmoothStep(0.24f, 0.64f, T));
			const float Roar = FMath::Sin(PI * FMath::SmoothStep(0.56f, 1.f, T));
			RigLoc += FVector(-48.f * Turn, 0.f, -14.f * Crouch + 26.f * Pounce);
			RigRot.Yaw += 44.f * Turn;
			RigRot.Pitch += -18.f * Crouch - 10.f * Pounce + 18.f * Roar;
			PartL1Rot.Pitch += 32.f * Pounce;
			PartR1Rot.Pitch -= 26.f * Pounce;
			WepRot = FRotator(-8.f - 18.f * Crouch + 14.f * Roar, 12.f - 26.f * Turn, 10.f + 14.f * Roar);
			Lift = 24.f * Roar + 14.f * Pounce;
			Spread = 22.f * Pounce + 46.f * Roar;
		}
		else
		{
			// IRONBEAK: Heavy mech drop-in stomp + hydraulic knuckle-crack flex!
			const float Land = FMath::SmoothStep(0.f, 0.34f, T);
			const float StompDip = FMath::Sin(PI * FMath::SmoothStep(0.26f, 0.56f, T));
			const float KnuckleCrack = FMath::Sin(PI * 2.f * FMath::SmoothStep(0.52f, 0.94f, T));
			RigLoc.Z += 34.f * (1.f - Land) - 11.f * StompDip;
			RigRot.Yaw += -48.f * Turn + 14.f * KnuckleCrack;
			RigRot.Pitch += -14.f * StompDip + 8.f * Settle;
			WepRot = FRotator(48.f + 16.f * Settle - 24.f * Turn, 50.f + 40.f * Turn + 18.f * KnuckleCrack, -10.f);
			Lift = 18.f * Settle + 14.f * FMath::Abs(KnuckleCrack);
			Spread = 50.f * (1.f - Land) + 26.f * FMath::Abs(KnuckleCrack);
		}
		PartL2Rot.Roll -= Spread;
		// Track the bracer on the articulated wing throughout the entrance.
		PartR2Rot = FRotator(0.f, -78.f, -4.f - Lift - 2.f * FMath::Sin(IdleBreathPhase));
		WepLoc = BracerGrip();
	}

	if (StylizedRigRoot)
	{
		StylizedRigRoot->SetRelativeLocation(RigLoc);
		StylizedRigRoot->SetRelativeRotation(RigRot);
	}
	if (WeaponPivot)
	{
		FQuat WepQuat = WepRot.Quaternion();
		if (bShowcase)
		{
			// The display pose replaces each item's gameplay rest rotation.
			WepQuat = WepQuat * WeaponBaseRestRot.Quaternion().Inverse();
		}
		else if (bHasWeaponMuzzle)
		{
			// Keep the barrel on the aim line (cancelling body lean/bob) except while a full-body action owns the pose
			const bool bCanAim = (ActiveAnimAction == EDuckAnimAction::None || ActiveAnimAction == EDuckAnimAction::RangedShot);
			GunAimAlpha = FMath::FInterpTo(GunAimAlpha, bCanAim ? 1.f : 0.f, DeltaTime, 14.f);

			const FQuat AimQuat = FRotator(FRotator::NormalizeAxis(GetBaseAimRotation().Pitch), 0.f, 0.f).Quaternion();
			const FQuat AimedQuat = RigRot.Quaternion().Inverse() * AimQuat * WepQuat;
			WepQuat = FQuat::Slerp(WepQuat, AimedQuat, GunAimAlpha);

		}
		WeaponPivot->SetRelativeLocation(WepLoc);
		WeaponPivot->SetRelativeRotation(WepQuat);
	}
	if (AnimPartL1 && bHasPartL1)
	{
		AnimPartL1->SetRelativeLocation(PartL1Loc);
		AnimPartL1->SetRelativeRotation(PartL1Rot);
		AnimPartL1->SetRelativeScale3D(PartL1Scale);
	}
	if (AnimPartR1 && bHasPartR1)
	{
		AnimPartR1->SetRelativeLocation(PartR1Loc);
		AnimPartR1->SetRelativeRotation(PartR1Rot);
		AnimPartR1->SetRelativeScale3D(PartR1Scale);
	}
	if (AnimPartL2 && bHasPartL2)
	{
		AnimPartL2->SetRelativeLocation(PartL2Loc);
		AnimPartL2->SetRelativeRotation(PartL2Rot);
	}
	if (AnimPartR2 && bHasPartR2)
	{
		AnimPartR2->SetRelativeLocation(PartR2Loc);
		AnimPartR2->SetRelativeRotation(PartR2Rot);
	}

	// Hit flash fade (0.09s molten gold-white)
	if (HitFlashTimer > 0.f)
	{
		HitFlashTimer = FMath::Max(0.f, HitFlashTimer - DeltaTime);
		const float FlashAlpha = FMath::Clamp(HitFlashTimer / HitFlashDuration, 0.f, 1.f);

		if (BodyMID)
		{
			BodyMID->SetScalarParameterValue(TEXT("HitFlash"), FlashAlpha);
			if (HitFlashTimer <= 0.f)
			{
				BodyMID->SetVectorParameterValue(TEXT("Color"), StoredPrimaryColor);
				BodyMID->SetVectorParameterValue(TEXT("EmissiveColor"), StoredPrimaryColor * 0.25f);
			}
		}
		for (UMaterialInstanceDynamic* CustomMID : CustomMeshMIDs)
		{
			if (CustomMID)
			{
				CustomMID->SetScalarParameterValue(TEXT("HitFlash"), FlashAlpha);
			}
		}
	}

	if (AttackPulseTimer > 0.f)
	{
		AttackPulseTimer -= DeltaTime;
		if (AttackPulseTimer <= 0.f && AccentMID)
		{
			AccentMID->SetVectorParameterValue(TEXT("EmissiveColor"), StoredAccentColor * 3.5f);
		}
	}
}

void ADuckCharacterBase::ApplyEffectiveMoveSpeed(float BaseMoveSpeed)
{
	if (GetCharacterMovement())
	{
		GetCharacterMovement()->MaxWalkSpeed = BaseMoveSpeed;
	}
}

void ADuckCharacterBase::BindMoveSpeedAttribute(UDuckAbilitySystemComponent* ASC)
{
	if (!ASC) return;

	if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
	{
		ApplyEffectiveMoveSpeed(AS->GetMoveSpeed());
	}

	ASC->GetGameplayAttributeValueChangeDelegate(UDuckAttributeSet::GetMoveSpeedAttribute()).AddLambda(
		[WeakThis = TWeakObjectPtr<ADuckCharacterBase>(this)](const FOnAttributeChangeData& Data)
		{
			if (WeakThis.IsValid())
			{
				WeakThis->ApplyEffectiveMoveSpeed(Data.NewValue);
			}
		});
}

void ADuckCharacterBase::MulticastSpawnVfx_Implementation(
	FVector Location,
	FLinearColor Color,
	float StartRadius,
	float EndRadius,
	float Duration,
	EDuckVfxShape Shape)
{
	ADuckVfxBurst* Burst = ADuckVfxBurst::SpawnBurst(GetWorld(), Location, Color, StartRadius, EndRadius, Duration, Shape);
	// Tied to the attacker, so a cancelled attack does not leave its warning behind.
	if (Burst && Shape == EDuckVfxShape::GroundWarning) Burst->SetOwner(this);
}

void ADuckCharacterBase::MulticastSpawnThemedWarning_Implementation(
	FVector Location,
	FLinearColor Color,
	float Radius,
	float Duration,
	EDuckVfxGroundTheme Theme)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	ADuckVfxBurst* Burst = ADuckVfxBurst::SpawnBurst(GetWorld(), Location, Color, Radius, Radius, Duration, EDuckVfxShape::GroundWarning, Theme);
	// Tied to the attacker, so a cancelled attack does not leave its warning behind.
	if (Burst) Burst->SetOwner(this);
}

void ADuckCharacterBase::MulticastSpawnSlashArc_Implementation(
	FVector Location,
	FRotator Orientation,
	FLinearColor Color,
	float Radius,
	float Duration,
	bool bReverseSweep)
{
	ADuckVfxBurst::SpawnSlashArc(GetWorld(), Location, Orientation, Color, Radius, Duration, bReverseSweep);
}

void ADuckCharacterBase::MulticastSpawnNiagara_Implementation(
	FVector Location,
	FRotator Rotation,
	FName SystemAssetPath,
	float Scale)
{
	if (!SystemAssetPath.IsNone())
	{
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), *SystemAssetPath.ToString(), Location, Rotation, FVector(Scale));
	}
}

void ADuckCharacterBase::MulticastSpawnColoredNiagara_Implementation(
	FVector Location,
	FRotator Rotation,
	FName SystemAssetPath,
	float Scale,
	FLinearColor Color)
{
	if (!SystemAssetPath.IsNone())
	{
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			*SystemAssetPath.ToString(),
			Location,
			Rotation,
			FVector(Scale),
			Color,
			TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion"));
	}
}

void ADuckCharacterBase::MulticastWorldSfx_Implementation(FName SoundPath, FVector Location, float Volume, float Pitch)
{
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), SoundPath.ToString(), Location, Volume, Pitch);
}

void ADuckCharacterBase::MulticastMuzzleFlash_Implementation(FVector Location, FRotator Rotation, FLinearColor Color, float Scale)
{
	ADuckVfxBurst::SpawnMuzzleFlash(GetWorld(), Location, Rotation, Color, Scale);
}

void ADuckCharacterBase::MulticastSpawnBeam_Implementation(
	FVector Start,
	FVector End,
	FLinearColor Color,
	float Thickness,
	float Duration)
{
	ADuckVfxBurst::SpawnBeam(GetWorld(), Start, End, Color, Thickness, Duration);
}

void ADuckCharacterBase::MulticastSpawnLightningArc_Implementation(
	FVector Start,
	FVector End,
	FLinearColor Color,
	float Thickness,
	float Duration)
{
	ADuckVfxBurst::SpawnLightningArc(GetWorld(), Start, End, Color, Thickness, Duration, 5);
}

void ADuckCharacterBase::MulticastDamageNumber_Implementation(FVector WorldLoc, float Damage, bool bIsCrit, bool bIsHeal)
{
	if (!bIsHeal)
	{
		// Molten gold-white hit flash (incandescent gold-crimson on crits) for 0.09s
		PlayHitFlash(bIsCrit
			? FLinearColor(1.0f, 0.48f, 0.16f, 1.f)
			: FLinearColor(1.0f, 0.78f, 0.32f, 1.f));

		ADuckVfxBurst::SpawnNiagaraEffect(
			GetWorld(),
			bIsCrit ? TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion") : TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"),
			WorldLoc);

		if (CombatJuice)
		{
			CombatJuice->TriggerSquashStretch(
				bIsCrit ? FVector(1.30f, 1.30f, 0.72f) : FVector(1.18f, 1.18f, 0.84f),
				15.f);
			// Asymmetric Wukong victim hitstop: 0.052s crit / 0.024s light hit
			CombatJuice->TriggerAsymmetricHitstop(bIsCrit, false);
			if (bIsCrit)
			{
				CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact"), WorldLoc, 0.95f, 1.0f, 0.06f);
			}
			else
			{
				CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_HitImpact.SFX_HitImpact"), WorldLoc, 0.80f, 1.0f, 0.10f);
			}
		}
	}

	if (HasAuthority())
	{
		if (UDuckTelemetrySubsystem* Telemetry = UDuckTelemetrySubsystem::Get(this))
		{
			Telemetry->RecordCombatEvent(bIsHeal ? TEXT("Heal") : TEXT("Damage"), GetName(), Damage, bIsCrit, bIsHeal);
		}
	}

	if (UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* PC = It->Get())
			{
				if (PC->IsLocalController())
				{
					if (ADuckHUD* HUD = Cast<ADuckHUD>(PC->GetHUD()))
					{
						FDuckDamageFeedback Feedback;
						Feedback.WorldLocation = WorldLoc;
						Feedback.Amount = Damage;
						Feedback.bIsCritical = bIsCrit;
						Feedback.bIsHeal = bIsHeal;
						Feedback.Color = bIsHeal
							? FLinearColor(0.22f, 1.0f, 0.45f, 1.f)
							: (bIsCrit ? FLinearColor(1.0f, 0.86f, 0.12f, 1.f) : FLinearColor(1.0f, 0.96f, 0.9f, 1.f));
						HUD->AddDamageFeedback(Feedback);
					}
				}
			}
		}
	}
}
