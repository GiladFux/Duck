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

	ArchLeftMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArchLeftMesh"));
	ArchLeftMesh->SetupAttachment(InteractSphere);
	ArchLeftMesh->SetRelativeLocation(FVector(0.f, -155.f, 180.f));
	ArchLeftMesh->SetRelativeScale3D(FVector(0.65f, 0.65f, 3.6f));

	ArchRightMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ArchRightMesh"));
	ArchRightMesh->SetupAttachment(InteractSphere);
	ArchRightMesh->SetRelativeLocation(FVector(0.f, 155.f, 180.f));
	ArchRightMesh->SetRelativeScale3D(FVector(0.65f, 0.65f, 3.6f));

	PortalCoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PortalCoreMesh"));
	PortalCoreMesh->SetupAttachment(InteractSphere);
	PortalCoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PortalCoreMesh->SetRelativeLocation(FVector(0.f, 0.f, 175.f));
	PortalCoreMesh->SetRelativeScale3D(FVector(0.18f, 2.5f, 3.1f));

	SkyBeaconMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SkyBeaconMesh"));
	SkyBeaconMesh->SetupAttachment(InteractSphere);
	SkyBeaconMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SkyBeaconMesh->SetCastShadow(false);
	SkyBeaconMesh->SetRelativeLocation(FVector(0.f, 0.f, 1400.f));
	SkyBeaconMesh->SetRelativeScale3D(FVector(0.32f, 0.32f, 28.f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		ArchLeftMesh->SetStaticMesh(CubeMesh.Object);
		ArchRightMesh->SetStaticMesh(CubeMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		PortalCoreMesh->SetStaticMesh(SphereMesh.Object);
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
		? FLinearColor(0.78f, 0.20f, 1.0f, 1.f)
		: FLinearColor(0.18f, 1.0f, 0.62f, 1.f);

	PortalCoreMesh->SetVisibility(bPortalActive);
	SkyBeaconMesh->SetVisibility(bPortalActive);

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!BaseMat) return;

	if (UMaterialInstanceDynamic* StoneMID = UMaterialInstanceDynamic::Create(BaseMat, this))
	{
		StoneMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.16f, 0.24f, 1.f));
		StoneMID->SetVectorParameterValue(TEXT("EmissiveColor"), CoreColor * 0.25f);
		ArchLeftMesh->SetMaterial(0, StoneMID);
		ArchRightMesh->SetMaterial(0, StoneMID);
	}
	if (UMaterialInstanceDynamic* CoreMID = UMaterialInstanceDynamic::Create(BaseMat, this))
	{
		CoreMID->SetVectorParameterValue(TEXT("Color"), CoreColor * 3.0f);
		CoreMID->SetVectorParameterValue(TEXT("EmissiveColor"), CoreColor * 5.0f);
		PortalCoreMesh->SetMaterial(0, CoreMID);
		SkyBeaconMesh->SetMaterial(0, CoreMID);
	}
}

void ADuckBossPortal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bPortalActive) return;

	PulseTime += DeltaTime;
	const float Pulse = 1.0f + FMath::Sin(PulseTime * 3.5f) * 0.08f;
	PortalCoreMesh->SetRelativeScale3D(FVector(0.18f, 2.5f * Pulse, 3.1f * Pulse));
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
