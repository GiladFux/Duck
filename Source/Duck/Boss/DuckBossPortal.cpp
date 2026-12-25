#include "Boss/DuckBossPortal.h"
#include "Core/DuckCampaign.h"
#include "Boss/DuckBossCharacter.h"
#include "Core/DuckGameState.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerState.h"
#include "Haven/DuckHavenComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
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

	FloatingRingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FloatingRingMesh"));
	FloatingRingMesh->SetupAttachment(InteractSphere);
	FloatingRingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FloatingRingMesh->SetCastShadow(false);
	FloatingRingMesh->SetRelativeLocation(FVector(0.f, 0.f, 305.f));
	FloatingRingMesh->SetRelativeScale3D(FVector::OneVector);
	FloatingRingMesh->SetVisibility(false);

	AmbientVfxComp = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AmbientVfxComp"));
	AmbientVfxComp->SetupAttachment(InteractSphere);
	AmbientVfxComp->SetRelativeLocation(FVector(0.f, 0.f, 210.f));
	AmbientVfxComp->bAutoActivate = false;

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

	// Floating sculpted rune ring inside the portal arch
	if (FloatingRingMesh)
	{
		if (UStaticMesh* RingMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_PortalRuneRing.SM_PortalRuneRing")))
		{
			FloatingRingMesh->SetStaticMesh(RingMesh);
			FloatingRingMesh->SetVisibility(bPortalActive);
		}
		else
		{
			FloatingRingMesh->SetVisibility(false);
		}
	}

	// Ambient Niagara rift particles
	if (AmbientVfxComp)
	{
		if (UNiagaraSystem* AmbientSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_PortalAmbient.NS_PortalAmbient")))
		{
			if (AmbientVfxComp->GetAsset() != AmbientSys)
			{
				AmbientVfxComp->SetAsset(AmbientSys);
			}
			if (bPortalActive)
			{
				AmbientVfxComp->Activate(true);
			}
			else
			{
				AmbientVfxComp->Deactivate();
			}
		}
	}

	// Swirling translucent portal vortex material
	UMaterialInterface* VortexMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckPortalVortex.M_DuckPortalVortex"));
	if (!VortexMat) VortexMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
	if (!VortexMat) VortexMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (VortexMat)
	{
		VortexMID = UMaterialInstanceDynamic::Create(VortexMat, this);
		if (VortexMID)
		{
			VortexMID->SetVectorParameterValue(TEXT("PortalColor"), CoreColor);
			VortexMID->SetScalarParameterValue(TEXT("SpinSpeed"), 1.85f);
			VortexMID->SetScalarParameterValue(TEXT("Intensity"), 1.25f);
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

void ADuckBossPortal::MulticastPlayActivationSurge_Implementation()
{
	ActivationSurgeTimer = 2.2f;
	ADuckVfxBurst::SpawnNiagaraEffect(
		GetWorld(),
		TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"),
		GetActorLocation() + FVector(0.f, 0.f, 180.f),
		GetActorRotation(),
		FVector(1.45f));
}

void ADuckBossPortal::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	const bool bSurging = (ActivationSurgeTimer > 0.f);
	if (bSurging)
	{
		ActivationSurgeTimer = FMath::Max(0.f, ActivationSurgeTimer - DeltaTime);
	}

	if (!bPortalActive && !bSurging) return;

	PulseTime += DeltaTime;
	const float SurgeAlpha = bSurging ? FMath::Clamp(ActivationSurgeTimer / 2.2f, 0.f, 1.f) : 0.f;
	const float SpinMult = 1.0f + 3.0f * SurgeAlpha;

	const float Pulse = 1.0f + FMath::Sin(PulseTime * (3.0f * SpinMult)) * (0.04f + 0.08f * SurgeAlpha);
	const FVector CoreScale(2.8f * Pulse, 2.3f * Pulse, 1.f);
	if (PortalCoreMesh) PortalCoreMesh->SetRelativeScale3D(CoreScale);
	if (PortalCoreBackMesh) PortalCoreBackMesh->SetRelativeScale3D(CoreScale);

	if (FloatingRingMesh && FloatingRingMesh->IsVisible())
	{
		FloatingRingMesh->AddLocalRotation(FRotator(0.f, -55.f * SpinMult * DeltaTime, 22.f * SpinMult * DeltaTime));
		const float RingZ = 305.f + FMath::Sin(PulseTime * 2.2f) * 14.f;
		FloatingRingMesh->SetRelativeLocation(FVector(0.f, 0.f, RingZ));
	}

	if (VortexMID)
	{
		VortexMID->SetScalarParameterValue(TEXT("SpinSpeed"), FMath::Lerp(1.85f, 7.4f, SurgeAlpha));
		VortexMID->SetScalarParameterValue(TEXT("Intensity"), FMath::Lerp(1.25f, 4.2f, SurgeAlpha));
	}
}

bool ADuckBossPortal::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	// One player opens the rift for the whole party. Nobody can restart its countdown.
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	return bPortalActive && Interactor && !Interactor->IsDead() && (!GS || GS->RiftDepartServerTime <= 0.f);
}

FText ADuckBossPortal::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	if (PortalMode == EDuckPortalMode::EnterBossArena)
	{
		const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
		return FText::FromString(FString::Printf(TEXT("[E] Challenge %s"),
			*ADuckBossCharacter::GetStageBossTitle(GS ? GS->StageIndex : 1)));
	}
	if (PortalMode == EDuckPortalMode::AdvanceNextStage) return FText::FromString(TEXT("[E] Enter Duck Haven"));
	if (PortalMode == EDuckPortalMode::LoopWithoutBoss) return FText::FromString(TEXT("[E] Skip Malcor and start the next loop"));

	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	const FString Next = GS && DuckCampaign::Stage(GS->StageIndex) == DuckCampaign::Length
		? FString(TEXT("Loop to Highlands")) : FString::Printf(TEXT("Go to stage %d"), GS ? GS->StageIndex + 1 : 1);
	int32 Ready = 0, Total = 0;
	UDuckHavenComponent::CountReady(GS, Ready, Total);
	const auto* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (Total <= 1) return FText::FromString(TEXT("[E] ") + Next);
	return FText::FromString(FString::Printf(TEXT("[E] %s \u00b7 %d/%d ready"),
		PS && PS->GetHaven()->bReady ? TEXT("Wait here longer") : *Next, Ready, Total));
}

void ADuckBossPortal::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !CanInteract_Implementation(Interactor)) return;

	MulticastPlayActivationSurge();

	if (PortalMode == EDuckPortalMode::LeaveHaven)
	{
		// The game mode starts the next stage once everyone is ready.
		if (auto* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr)
		{
			PS->GetHaven()->bReady = !PS->GetHaven()->bReady;
		}
	}
	else if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->SetRiftOpener(Interactor);
		if (PortalMode == EDuckPortalMode::EnterBossArena)
		{
			GM->ActivateBossPortal();
		}
		else if (PortalMode == EDuckPortalMode::LoopWithoutBoss)
		{
			GM->LoopWithoutBoss();
		}
		else
		{
			GM->AdvanceToNextStage();
		}
	}
}
