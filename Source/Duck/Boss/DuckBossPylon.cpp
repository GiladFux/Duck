#include "Boss/DuckBossPylon.h"
#include "Boss/DuckBossCharacter.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Combat/DuckVfxBurst.h"
#include "UI/DuckHUD.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"

ADuckBossPylon::ADuckBossPylon()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	PedestalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalMesh"));
	SetRootComponent(PedestalMesh);
	PedestalMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PedestalMesh->SetCollisionObjectType(ECC_Pawn);
	PedestalMesh->SetCollisionResponseToAllChannels(ECR_Block);
	PedestalMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	PedestalMesh->SetRelativeScale3D(FVector(1.3f, 1.3f, 0.9f));

	CrystalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrystalMesh"));
	CrystalMesh->SetupAttachment(PedestalMesh);
	CrystalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrystalMesh->SetCollisionObjectType(ECC_Pawn);
	CrystalMesh->SetCollisionResponseToAllChannels(ECR_Overlap);
	CrystalMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, 190.f));
	CrystalMesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 2.2f));
	CrystalMesh->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded()) PedestalMesh->SetStaticMesh(CylMesh.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded()) CrystalMesh->SetStaticMesh(ConeMesh.Object);

	AbilitySystemComponent = CreateDefaultSubobject<UDuckAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	AttributeSet = CreateDefaultSubobject<UDuckAttributeSet>(TEXT("AttributeSet"));
}

void ADuckBossPylon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckBossPylon, bIsPylonActive);
	DOREPLIFETIME(ADuckBossPylon, bWasShattered);
	DOREPLIFETIME(ADuckBossPylon, LinkedBoss);
}

UAbilitySystemComponent* ADuckBossPylon::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void ADuckBossPylon::BuildPylonMIDs()
{
	PedestalMIDs.Reset();
	CrystalMID = nullptr;
	FloatingCrystalMID = nullptr;

	if (PedestalMesh)
	{
		if (bUsingCustomMesh)
		{
			const int32 NumMats = PedestalMesh->GetNumMaterials();
			for (int32 SlotIdx = 0; SlotIdx < NumMats; ++SlotIdx)
			{
				UMaterialInstanceDynamic* SlotMID = Cast<UMaterialInstanceDynamic>(PedestalMesh->GetMaterial(SlotIdx));
				if (!SlotMID)
				{
					SlotMID = PedestalMesh->CreateAndSetMaterialInstanceDynamic(SlotIdx);
				}
				if (SlotMID)
				{
					SlotMID->SetScalarParameterValue(TEXT("HitFlash"), 0.0f);
					PedestalMIDs.Add(SlotMID);
				}
			}
			// Slot 1 on SM_BossPylon is MI_PylonCrystal; fall back to slot 0 if single-slot
			if (PedestalMIDs.Num() > 1)
			{
				CrystalMID = PedestalMIDs[1];
			}
			else if (PedestalMIDs.Num() > 0)
			{
				CrystalMID = PedestalMIDs[0];
			}
		}
		else
		{
			UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
			if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (BaseMat)
			{
				if (UMaterialInstanceDynamic* PedMID = UMaterialInstanceDynamic::Create(BaseMat, this))
				{
					PedMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.18f, 0.24f, 1.f));
					PedMID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.16f, 0.18f, 0.24f, 1.f));
					PedMID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.05f, 0.06f, 0.1f, 1.f));
					PedestalMesh->SetMaterial(0, PedMID);
					PedestalMIDs.Add(PedMID);
				}
			}
		}
	}

	if (CrystalMesh)
	{
		UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (EmissiveMat)
		{
			FloatingCrystalMID = UMaterialInstanceDynamic::Create(EmissiveMat, this);
			if (FloatingCrystalMID)
			{
				CrystalMesh->SetMaterial(0, FloatingCrystalMID);
				if (!CrystalMID)
				{
					CrystalMID = FloatingCrystalMID;
				}
			}
		}
	}
}

void ADuckBossPylon::BeginPlay()
{
	Super::BeginPlay();

	// Swap primitive cylinder+cone to imported Blender SM_BossPylon (preserving multi-material slots)
	if (UStaticMesh* CustomPylon = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_BossPylon.SM_BossPylon")))
	{
		bUsingCustomMesh = true;
		PedestalMesh->SetStaticMesh(CustomPylon);
		PedestalMesh->SetRelativeScale3D(FVector(1.05f));

		if (CrystalMesh)
		{
			// Energy core spire floating above the pylon apex (~323cm) to signal Active vs Shattered state
			CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, 340.f));
			CrystalMesh->SetRelativeScale3D(FVector(0.38f, 0.38f, 1.05f));
		}
	}

	BuildPylonMIDs();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	}

	if (HasAuthority() && AttributeSet)
	{
		AttributeSet->OnOutOfHealth.AddUObject(this, &ADuckBossPylon::HandlePylonOutOfHealth);
		AttributeSet->OnDamageTaken.AddUObject(this, &ADuckBossPylon::HandlePylonDamaged);
	}

	RefreshVisuals();
}

void ADuckBossPylon::ActivatePylon(ADuckBossCharacter* InBoss, float MaxHP)
{
	if (!HasAuthority()) return;

	LinkedBoss = InBoss;
	bWasShattered = false;
	bIsPylonActive = true;

	if (AttributeSet)
	{
		AttributeSet->InitMaxHealth(MaxHP);
		AttributeSet->InitArmor(0.f);
	}

	if (AbilitySystemComponent)
	{
		// Through the ASC, not InitHealth: only that clears the "already died" flag, without which a re-used pylon ignores all damage
		AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), MaxHP);
		// Counts are set, not added, so repeated (de)activation cannot stack them
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 0);
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Dead, 0);
	}

	RefreshVisuals();
}

void ADuckBossPylon::DeactivatePylon()
{
	if (!HasAuthority()) return;

	bIsPylonActive = false;
	bWasShattered = false;
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	}
	RefreshVisuals();
}

void ADuckBossPylon::OnRep_PylonState()
{
	RefreshVisuals();
}

void ADuckBossPylon::RefreshVisuals()
{
	if (PedestalMIDs.Num() == 0 && !FloatingCrystalMID)
	{
		BuildPylonMIDs();
	}

	FLinearColor BaseCol;
	FLinearColor EmissiveCol;
	float EmissiveIntensity = 0.05f;
	float PulseSpeed = 0.f;

	if (bIsPylonActive)
	{
		// Rich saturated deep cyan so crystal facets read vividly without clipping to pure white
		BaseCol = FLinearColor(0.04f, 0.65f, 0.95f, 1.f);
		EmissiveCol = FLinearColor(0.06f, 0.78f, 1.0f, 1.f);
		EmissiveIntensity = 2.2f;
		PulseSpeed = 4.0f;
	}
	else if (bWasShattered)
	{
		BaseCol = FLinearColor(0.04f, 0.04f, 0.06f, 1.f);
		EmissiveCol = FLinearColor(0.01f, 0.015f, 0.025f, 1.f);
		EmissiveIntensity = 0.01f;
		PulseSpeed = 0.f;
	}
	else
	{
		BaseCol = FLinearColor(0.14f, 0.16f, 0.20f, 1.f);
		EmissiveCol = FLinearColor(0.05f, 0.10f, 0.14f, 1.f);
		EmissiveIntensity = 0.05f;
		PulseSpeed = 0.f;
	}

	if (bUsingCustomMesh)
	{
		if (bIsPylonActive)
		{
			BasePedestalScale = FVector(1.08f);
		}
		else if (bWasShattered)
		{
			// Subtly sunken broken pedestal silhouette vs dormant intact pedestal
			BasePedestalScale = FVector(0.96f, 0.96f, 0.72f);
		}
		else
		{
			BasePedestalScale = FVector(0.98f, 0.98f, 0.90f);
		}
	}
	else
	{
		BasePedestalScale = bWasShattered ? FVector(1.3f, 1.3f, 0.65f) : FVector(1.3f, 1.3f, 0.9f);
	}

	if (PedestalMesh)
	{
		PedestalMesh->SetRelativeScale3D(BasePedestalScale * CurrentPunchScale);
	}

	if (CrystalMID)
	{
		CrystalMID->SetVectorParameterValue(TEXT("BaseColor"), BaseCol);
		CrystalMID->SetVectorParameterValue(TEXT("Color"), BaseCol * (bIsPylonActive ? 1.15f : 1.0f));
		CrystalMID->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveCol);
		CrystalMID->SetScalarParameterValue(TEXT("EmissiveIntensity"), EmissiveIntensity);
		CrystalMID->SetScalarParameterValue(TEXT("PulseSpeed"), PulseSpeed);
	}

	if (FloatingCrystalMID)
	{
		FloatingCrystalMID->SetVectorParameterValue(TEXT("BaseColor"), BaseCol);
		FloatingCrystalMID->SetVectorParameterValue(TEXT("Color"), BaseCol * (bIsPylonActive ? 1.35f : 0.4f));
		FloatingCrystalMID->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveCol * EmissiveIntensity);
		FloatingCrystalMID->SetScalarParameterValue(TEXT("EmissiveIntensity"), EmissiveIntensity);
		FloatingCrystalMID->SetScalarParameterValue(TEXT("PulseSpeed"), PulseSpeed);
	}

	if (CrystalMesh)
	{
		CrystalMesh->SetVisibility(bIsPylonActive);
		if (bIsPylonActive)
		{
			CrystalMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			CrystalMesh->SetCollisionObjectType(ECC_Pawn);
			CrystalMesh->SetCollisionResponseToAllChannels(ECR_Overlap);
			CrystalMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
		else
		{
			CrystalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
}

void ADuckBossPylon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Decay hit-flash and squash/shake punch smoothly
	if (HitFlashTimer > 0.f)
	{
		HitFlashTimer = FMath::Max(0.f, HitFlashTimer - DeltaTime);
		const float FlashAlpha = FMath::Clamp(HitFlashTimer / HitFlashDuration, 0.f, 1.f);
		for (UMaterialInstanceDynamic* MID : PedestalMIDs)
		{
			if (MID) MID->SetScalarParameterValue(TEXT("HitFlash"), FlashAlpha);
		}
		if (FloatingCrystalMID)
		{
			FloatingCrystalMID->SetScalarParameterValue(TEXT("HitFlash"), FlashAlpha);
		}
	}

	if (!CurrentPunchScale.Equals(FVector::OneVector, 0.002f))
	{
		CurrentPunchScale = FMath::VInterpTo(CurrentPunchScale, FVector::OneVector, DeltaTime, 18.f);
	}

	if (!bIsPylonActive)
	{
		if (PedestalMesh)
		{
			PedestalMesh->SetRelativeScale3D(BasePedestalScale * CurrentPunchScale);
		}
		return;
	}

	SpinTime += DeltaTime;
	const float PulseScale = 1.0f + FMath::Sin(SpinTime * 4.5f) * 0.03f;
	if (PedestalMesh)
	{
		PedestalMesh->SetRelativeScale3D(BasePedestalScale * CurrentPunchScale * FVector(PulseScale, PulseScale, 1.0f + (PulseScale - 1.f) * 0.6f));
	}

	const float BaseCrystalZ = bUsingCustomMesh ? 340.f : 190.f;
	if (CrystalMesh)
	{
		CrystalMesh->AddLocalRotation(FRotator(0.f, 155.f * DeltaTime, 0.f));
		CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseCrystalZ + FMath::Sin(SpinTime * 4.f) * 20.f));
		const float CrystalBaseXY = bUsingCustomMesh ? 0.38f : 0.7f;
		const float CrystalBaseZ = bUsingCustomMesh ? 1.05f : 2.2f;
		const float CrystalPulse = 1.0f + FMath::Sin(SpinTime * 6.f) * 0.08f;
		CrystalMesh->SetRelativeScale3D(FVector(CrystalBaseXY * CrystalPulse, CrystalBaseXY * CrystalPulse, CrystalBaseZ * CrystalPulse));
	}

	// Render continuous glowing cyan tether beam from active pylon apex to the Prism Warden's center (Z + 180)
	BeamTimer += DeltaTime;
	if (BeamTimer >= 0.20f && LinkedBoss.IsValid())
	{
		BeamTimer = 0.f;
		ADuckVfxBurst::SpawnBeam(
			GetWorld(),
			GetActorLocation() + FVector(0.f, 0.f, bUsingCustomMesh ? 330.f : 210.f),
			LinkedBoss->GetActorLocation() + FVector(0.f, 0.f, 180.f),
			FLinearColor(0.06f, 0.82f, 1.0f, 1.f),
			28.f,
			0.26f);
	}
}

float ADuckBossPylon::GetHealthPercent() const
{
	if (AttributeSet && AttributeSet->GetMaxHealth() > 0.f)
	{
		return FMath::Clamp(AttributeSet->GetHealth() / AttributeSet->GetMaxHealth(), 0.f, 1.f);
	}
	return 0.f;
}

void ADuckBossPylon::MulticastPylonDamaged_Implementation(float Damage, bool bIsCrit, FVector HitLoc)
{
	HitFlashTimer = HitFlashDuration;
	CurrentPunchScale = bIsCrit ? FVector(1.18f, 1.18f, 0.84f) : FVector(1.12f, 1.12f, 0.90f);

	const FLinearColor FlashCol = bIsCrit
		? FLinearColor(1.0f, 0.85f, 0.25f, 1.f)
		: FLinearColor(0.65f, 0.98f, 1.0f, 1.f);

	for (UMaterialInstanceDynamic* MID : PedestalMIDs)
	{
		if (MID)
		{
			MID->SetScalarParameterValue(TEXT("HitFlash"), 1.0f);
			MID->SetVectorParameterValue(TEXT("HitFlashColor"), FlashCol);
		}
	}
	if (FloatingCrystalMID)
	{
		FloatingCrystalMID->SetScalarParameterValue(TEXT("HitFlash"), 1.0f);
		FloatingCrystalMID->SetVectorParameterValue(TEXT("HitFlashColor"), FlashCol);
	}
	if (PedestalMesh)
	{
		PedestalMesh->SetRelativeScale3D(BasePedestalScale * CurrentPunchScale);
	}

	UWorld* World = GetWorld();
	if (!World) return;

	ADuckVfxBurst::SpawnNiagaraEffect(World, TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"), HitLoc);

	if (World->GetNetMode() != NM_DedicatedServer)
	{
		const TCHAR* SfxPath = bIsCrit
			? TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact")
			: TEXT("/Game/Duck/Audio/SFX_HitImpact.SFX_HitImpact");
		if (USoundBase* HitSfx = LoadObject<USoundBase>(nullptr, SfxPath))
		{
			const float Pitch = FMath::FRandRange(0.92f, 1.12f) + (bIsCrit ? 0.06f : 0.f);
			UGameplayStatics::PlaySoundAtLocation(World, HitSfx, HitLoc, bIsCrit ? 0.95f : 0.80f, Pitch);
		}

		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* PC = It->Get())
			{
				if (PC->IsLocalController())
				{
					if (ADuckHUD* HUD = Cast<ADuckHUD>(PC->GetHUD()))
					{
						FDuckDamageFeedback FB;
						FB.WorldLocation = HitLoc;
						FB.Amount = Damage;
						FB.bIsCritical = bIsCrit;
						FB.Color = FLinearColor(0.3f, 0.95f, 1.0f, 1.f);
						HUD->AddDamageFeedback(FB);
					}
				}
			}
		}
	}
}

void ADuckBossPylon::MulticastPylonShattered_Implementation(FVector ShatterLoc)
{
	UWorld* World = GetWorld();
	if (!World) return;

	ADuckVfxBurst::SpawnNiagaraEffect(World, TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion"), ShatterLoc, FRotator::ZeroRotator, FVector(1.45f));
	ADuckVfxBurst::SpawnBurst(World, ShatterLoc, FLinearColor(0.3f, 1.f, 1.f, 1.f), 30.f, 420.f, 0.55f, EDuckVfxShape::ShockwaveRing);

	if (World->GetNetMode() != NM_DedicatedServer)
	{
		if (USoundBase* ShatterSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_PylonShatter.SFX_PylonShatter")))
		{
			UGameplayStatics::PlaySoundAtLocation(World, ShatterSfx, ShatterLoc, 1.0f, FMath::FRandRange(0.95f, 1.05f));
		}
	}
}

void ADuckBossPylon::HandlePylonDamaged(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLoc)
{
	if (!HasAuthority()) return;

	const FVector ResolvedLoc = HitLoc.IsNearlyZero()
		? (GetActorLocation() + FVector(0.f, 0.f, bUsingCustomMesh ? 240.f : 180.f))
		: HitLoc;
	MulticastPylonDamaged(Damage, bWasCrit, ResolvedLoc);
}

void ADuckBossPylon::HandlePylonOutOfHealth(AActor* Killer, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority() || !bIsPylonActive) return;

	bIsPylonActive = false;
	bWasShattered = true;
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	}
	RefreshVisuals();

	const FVector ShatterLoc = GetActorLocation() + FVector(0.f, 0.f, bUsingCustomMesh ? 240.f : 180.f);
	MulticastPylonShattered(ShatterLoc);
	OnPylonDestroyed.Broadcast(this);
}
