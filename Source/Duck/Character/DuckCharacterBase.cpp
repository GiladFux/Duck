#include "Character/DuckCharacterBase.h"
#include "Combat/DuckCombatJuiceComponent.h"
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

ADuckCharacterBase::ADuckCharacterBase()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	GetCapsuleComponent()->InitCapsuleSize(42.f, 92.f);

	StylizedRigRoot = CreateDefaultSubobject<USceneComponent>(TEXT("StylizedRigRoot"));
	StylizedRigRoot->SetupAttachment(GetCapsuleComponent());
	StylizedRigRoot->SetRelativeLocation(FVector(0.f, 0.f, -92.f));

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
	WeaponMesh->SetupAttachment(StylizedRigRoot);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetRelativeLocation(FVector(46.f, 34.f, 92.f));
	WeaponMesh->SetRelativeScale3D(FVector(0.75f, 0.14f, 0.16f));
	if (CubeMesh.Succeeded()) WeaponMesh->SetStaticMesh(CubeMesh.Object);

	CustomStylizedMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CustomStylizedMesh"));
	CustomStylizedMesh->SetupAttachment(StylizedRigRoot);
	CustomStylizedMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CustomStylizedMesh->SetVisibility(false);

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
		if (WeaponMesh && AccentMID) WeaponMesh->SetMaterial(0, AccentMID);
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
		BodyMID->SetVectorParameterValue(TEXT("Color"), FlashColor * 3.0f);
		BodyMID->SetVectorParameterValue(TEXT("EmissiveColor"), FlashColor * 4.5f);
	}
	for (UMaterialInstanceDynamic* CustomMID : CustomMeshMIDs)
	{
		if (CustomMID)
		{
			CustomMID->SetScalarParameterValue(TEXT("HitFlash"), 1.0f);
		}
	}
}

void ADuckCharacterBase::PlayAttackPulse(FLinearColor PulseColor)
{
	AttackPulseTimer = 0.18f;
	if (AccentMID)
	{
		AccentMID->SetVectorParameterValue(TEXT("EmissiveColor"), PulseColor * 6.0f);
	}
	if (CombatJuice)
	{
		CombatJuice->TriggerSquashStretch(FVector(1.16f, 0.90f, 1.06f), 18.f);
		CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_AttackSwing.SFX_AttackSwing"), GetActorLocation(), 0.7f, 1.0f, 0.10f);
	}
}

bool ADuckCharacterBase::TryApplyCustomMesh(const FString& MeshAssetPath, float UniformScale)
{
	if (!CustomStylizedMesh || MeshAssetPath.IsEmpty())
	{
		return false;
	}

	if (UStaticMesh* LoadedMesh = LoadObject<UStaticMesh>(nullptr, *MeshAssetPath))
	{
		CustomStylizedMesh->SetStaticMesh(LoadedMesh);
		CustomStylizedMesh->SetRelativeScale3D(FVector(UniformScale));
		CustomStylizedMesh->SetVisibility(true);

		// Create per-slot MIDs preserving imported materials so HitFlash scalar parameter can be driven cleanly
		CustomMeshMIDs.Reset();
		const int32 NumMats = CustomStylizedMesh->GetNumMaterials();
		for (int32 SlotIdx = 0; SlotIdx < NumMats; ++SlotIdx)
		{
			if (UMaterialInstanceDynamic* SlotMID = CustomStylizedMesh->CreateAndSetMaterialInstanceDynamic(SlotIdx))
			{
				SlotMID->SetScalarParameterValue(TEXT("HitFlash"), 0.0f);
				CustomMeshMIDs.Add(SlotMID);
			}
		}

		if (BodyMesh) BodyMesh->SetVisibility(false);
		if (HeadMesh) HeadMesh->SetVisibility(false);
		if (VisorMesh) VisorMesh->SetVisibility(false);
		return true;
	}
	return false;
}

void ADuckCharacterBase::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Procedural snappy walk bob & weapon recoil animation
	const float Speed2D = GetVelocity().Size2D();
	if (StylizedRigRoot)
	{
		if (Speed2D > 40.f && !GetCharacterMovement()->IsFalling())
		{
			WalkBobPhase += DeltaTime * FMath::Clamp(Speed2D / 45.f, 6.f, 18.f);
			const float BobZ = FMath::Abs(FMath::Sin(WalkBobPhase)) * 10.f;
			const float TiltRoll = FMath::Sin(WalkBobPhase) * 5.f;
			StylizedRigRoot->SetRelativeLocation(FVector(0.f, 0.f, -92.f + BobZ));
			StylizedRigRoot->SetRelativeRotation(FRotator(0.f, 0.f, TiltRoll));
		}
		else
		{
			const FVector CurLoc = StylizedRigRoot->GetRelativeLocation();
			StylizedRigRoot->SetRelativeLocation(FMath::VInterpTo(CurLoc, FVector(0.f, 0.f, -92.f), DeltaTime, 12.f));
			StylizedRigRoot->SetRelativeRotation(FMath::RInterpTo(StylizedRigRoot->GetRelativeRotation(), FRotator::ZeroRotator, DeltaTime, 12.f));
		}
	}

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

	if (AttackPulseTimer > 0.f && WeaponMesh)
	{
		AttackPulseTimer -= DeltaTime;
		const float Kick = FMath::Max(0.f, AttackPulseTimer / 0.18f);
		WeaponMesh->SetRelativeLocation(FVector(46.f + Kick * 28.f, 34.f, 92.f));
		if (AttackPulseTimer <= 0.f && AccentMID)
		{
			AccentMID->SetVectorParameterValue(TEXT("EmissiveColor"), StoredAccentColor * 3.5f);
		}
	}
}

void ADuckCharacterBase::BindMoveSpeedAttribute(UDuckAbilitySystemComponent* ASC)
{
	if (!ASC) return;

	if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
	{
		GetCharacterMovement()->MaxWalkSpeed = AS->GetMoveSpeed();
	}

	ASC->GetGameplayAttributeValueChangeDelegate(UDuckAttributeSet::GetMoveSpeedAttribute()).AddLambda(
		[WeakThis = TWeakObjectPtr<ADuckCharacterBase>(this)](const FOnAttributeChangeData& Data)
		{
			if (WeakThis.IsValid() && WeakThis->GetCharacterMovement())
			{
				WeakThis->GetCharacterMovement()->MaxWalkSpeed = Data.NewValue;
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
	ADuckVfxBurst::SpawnBurst(GetWorld(), Location, Color, StartRadius, EndRadius, Duration, Shape);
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

void ADuckCharacterBase::MulticastSpawnBeam_Implementation(
	FVector Start,
	FVector End,
	FLinearColor Color,
	float Thickness,
	float Duration)
{
	ADuckVfxBurst::SpawnBeam(GetWorld(), Start, End, Color, Thickness, Duration);
}

void ADuckCharacterBase::MulticastDamageNumber_Implementation(FVector WorldLoc, float Damage, bool bIsCrit, bool bIsHeal)
{
	if (!bIsHeal)
	{
		PlayHitFlash(bIsCrit ? FLinearColor(1.0f, 0.85f, 0.15f, 1.f) : FLinearColor(1.0f, 0.25f, 0.2f, 1.f));
		ADuckVfxBurst::SpawnNiagaraEffect(
			GetWorld(),
			bIsCrit ? TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion") : TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"),
			WorldLoc);
		if (CombatJuice)
		{
			CombatJuice->TriggerSquashStretch(
				bIsCrit ? FVector(1.30f, 1.30f, 0.72f) : FVector(1.18f, 1.18f, 0.84f),
				15.f);
			if (bIsCrit)
			{
				CombatJuice->TriggerActorHitstop(0.040f, 0.08f);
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
