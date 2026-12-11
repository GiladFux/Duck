#include "Boss/DuckBossPortal.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckGameMode.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckBossPortal::ADuckBossPortal()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(260.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	// Sculpted stone portal gateway (min_z = 0.0, preserves imported materials)
	PortalArchMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalArchMesh"));
	PortalArchMesh->SetupAttachment(InteractSphere);
	PortalArchMesh->SetRelativeLocation(FVector::ZeroVector);
	PortalArchMesh->SetRelativeScale3D(FVector::OneVector);
	PortalArchMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PortalArchMesh->SetCollisionResponseToAllChannels(ECR_Block);
	PortalArchMesh->SetVisibility(false);

	// Legacy fallback pillar meshes (hidden automatically when SM_BossPortalArch loads)
	ArchLeftMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArchLeftMesh"));
	ArchLeftMesh->SetupAttachment(InteractSphere);
	ArchLeftMesh->SetRelativeLocation(FVector(0.f, -155.f, 180.f));
	ArchLeftMesh->SetRelativeScale3D(FVector(0.65f, 0.65f, 3.6f));

	ArchRightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArchRightMesh"));
	ArchRightMesh->SetupAttachment(InteractSphere);
	ArchRightMesh->SetRelativeLocation(FVector(0.f, 155.f, 180.f));
	ArchRightMesh->SetRelativeScale3D(FVector(0.65f, 0.65f, 3.6f));

	// Vertical centered swirling vortex disc inside the arch (front & back facing for clean double-sided visibility)
	PortalCoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalCoreMesh"));
	PortalCoreMesh->SetupAttachment(InteractSphere);
	PortalCoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PortalCoreMesh->SetCastShadow(false);
	PortalCoreMesh->SetRelativeLocation(FVector(2.f, 0.f, 195.f));
	PortalCoreMesh->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
	PortalCoreMesh->SetRelativeScale3D(FVector(2.8f, 2.3f, 1.f));

	PortalCoreBackMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalCoreBackMesh"));
	PortalCoreBackMesh->SetupAttachment(InteractSphere);
	PortalCoreBackMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PortalCoreBackMesh->SetCastShadow(false);
	PortalCoreBackMesh->SetRelativeLocation(FVector(-2.f, 0.f, 195.f));
	PortalCoreBackMesh->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
	PortalCoreBackMesh->SetRelativeScale3D(FVector(2.8f, 2.3f, 1.f));

	// Subtle slender translucent sky beacon
	SkyBeaconMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SkyBeaconMesh"));
	SkyBeaconMesh->SetupAttachment(InteractSphere);
	SkyBeaconMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyBeaconMesh->SetCastShadow(false);
	SkyBeaconMesh->SetRelativeLocation(FVector(0.f, 0.f, 1150.f));
	SkyBeaconMesh->SetRelativeScale3D(FVector(0.14f, 0.14f, 18.f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		ArchLeftMesh->SetStaticMesh(CubeMesh.Object);
		ArchRightMesh->SetStaticMesh(CubeMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneMesh.Succeeded())
	{
		PortalCoreMesh->SetStaticMesh(PlaneMesh.Object);
		PortalCoreBackMesh->SetStaticMesh(PlaneMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded())
	{
		SkyBeaconMesh->SetStaticMesh(CylMesh.Object);
	}
}

void ADuckBossPortal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckBossPortal, PortalMode);
	DOREPLIFETIME(ADuckBossPortal, bPortalActive);
}

void ADuckBossPortal::BeginPlay()
{
	Super::BeginPlay();
	RefreshVisuals();
}

void ADuckBossPortal::SetPortalActive(bool bActive)
{
	bPortalActive = bActive;
	RefreshVisuals();
}

void ADuckBossPortal::OnRep_PortalState()
{
	RefreshVisuals();
}

void ADuckBossPortal::RefreshVisuals()
{
	const FLinearColor CoreColor = (PortalMode == EDuckPortalMode::EnterBossArena)
		? FLinearColor(0.76f, 0.22f, 1.0f, 1.f)
		: FLinearColor(0.18f, 1.0f, 0.62f, 1.f);

	// Prefer sculpted SM_BossPortalArch preserving its imported materials
	bool bUsingCustomArch = false;
	if (PortalArchMesh)
	{
		if (UStaticMesh* ArchMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_BossPortalArch.SM_BossPortalArch")))
		{
			PortalArchMesh->SetStaticMesh(ArchMesh);
			PortalArchMesh->SetVisibility(true);
			PortalArchMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			bUsingCustomArch = true;
		}
	}

	if (ArchLeftMesh)
	{
		ArchLeftMesh->SetVisibility(!bUsingCustomArch);
		ArchLeftMesh->SetCollisionEnabled(bUsingCustomArch ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	}
	if (ArchRightMesh)
	{
		ArchRightMesh->SetVisibility(!bUsingCustomArch);
		ArchRightMesh->SetCollisionEnabled(bUsingCustomArch ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryAndPhysics);
	}

	if (PortalCoreMesh) PortalCoreMesh->SetVisibility(bPortalActive);
	if (PortalCoreBackMesh) PortalCoreBackMesh->SetVisibility(bPortalActive);
	if (SkyBeaconMesh) SkyBeaconMesh->SetVisibility(bPortalActive);

	// Swirling translucent portal vortex material
	UMaterialInterface* VortexMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckPortalVortex.M_DuckPortalVortex"));
	if (!VortexMat) VortexMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
	if (!VortexMat) VortexMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (VortexMat)
	{
		if (UMaterialInstanceDynamic* VortexMID = UMaterialInstanceDynamic::Create(VortexMat, this))
		{
			VortexMID->SetVectorParameterValue(TEXT("PortalColor"), CoreColor);
			VortexMID->SetScalarParameterValue(TEXT("SpinSpeed"), 1.85f);
			// Fallback params
			VortexMID->SetVectorParameterValue(TEXT("ShieldColor"), CoreColor);
			VortexMID->SetVectorParameterValue(TEXT("Color"), CoreColor * 2.4f);
			VortexMID->SetVectorParameterValue(TEXT("EmissiveColor"), CoreColor * 4.0f);
			if (PortalCoreMesh) PortalCoreMesh->SetMaterial(0, VortexMID);
			if (PortalCoreBackMesh) PortalCoreBackMesh->SetMaterial(0, VortexMID);
		}
	}

	// Translucent sky shimmer beacon
	UMaterialInterface* BeaconMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
	if (!BeaconMat) BeaconMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (BeaconMat && SkyBeaconMesh)
	{
		if (UMaterialInstanceDynamic* BeaconMID = UMaterialInstanceDynamic::Create(BeaconMat, this))
		{
			BeaconMID->SetVectorParameterValue(TEXT("ShieldColor"), CoreColor);
			BeaconMID->SetScalarParameterValue(TEXT("OpacityScale"), 0.28f);
			BeaconMID->SetScalarParameterValue(TEXT("PulseSpeed"), 1.6f);
			BeaconMID->SetScalarParameterValue(TEXT("RimPower"), 1.8f);
			BeaconMID->SetVectorParameterValue(TEXT("Color"), CoreColor * 1.5f);
			BeaconMID->SetVectorParameterValue(TEXT("EmissiveColor"), CoreColor * 2.5f);
			SkyBeaconMesh->SetMaterial(0, BeaconMID);
		}
	}

	// Fallback stone material only if custom arch is missing
	if (!bUsingCustomArch)
	{
		UMaterialInterface* StoneMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
		if (!StoneMat) StoneMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (StoneMat)
		{
			if (UMaterialInstanceDynamic* StoneMID = UMaterialInstanceDynamic::Create(StoneMat, this))
			{
				StoneMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.18f, 0.18f, 0.25f, 1.f));
				StoneMID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.18f, 0.18f, 0.25f, 1.f));
				if (ArchLeftMesh) ArchLeftMesh->SetMaterial(0, StoneMID);
				if (ArchRightMesh) ArchRightMesh->SetMaterial(0, StoneMID);
			}
		}
	}
}

void ADuckBossPortal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bPortalActive) return;

	PulseTime += DeltaTime;
	const float Pulse = 1.0f + FMath::Sin(PulseTime * 3.0f) * 0.04f;
	const FVector CoreScale(2.8f * Pulse, 2.3f * Pulse, 1.f);
	if (PortalCoreMesh) PortalCoreMesh->SetRelativeScale3D(CoreScale);
	if (PortalCoreBackMesh) PortalCoreBackMesh->SetRelativeScale3D(CoreScale);
}

bool ADuckBossPortal::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return bPortalActive && Interactor && !Interactor->IsDead();
}

FText ADuckBossPortal::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	if (PortalMode == EDuckPortalMode::EnterBossArena)
	{
		return FText::FromString(TEXT("[E] Enter Boss Arena — Challenge THE PRISM WARDEN"));
	}
	return FText::FromString(TEXT("[E] Step Through Rift — Advance to Next Stage"));
}

void ADuckBossPortal::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !bPortalActive) return;

	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		if (PortalMode == EDuckPortalMode::EnterBossArena)
		{
			GM->ActivateBossPortal();
		}
		else
		{
			GM->AdvanceToNextStage();
		}
	}
}
