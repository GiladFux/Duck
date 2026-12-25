#include "World/DuckReviveTotem.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Items/DuckInventoryComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckReviveTotem::ADuckReviveTotem()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;	// Teammates get a marker to it from anywhere

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(200.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	TotemMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TotemMesh"));
	TotemMesh->SetupAttachment(InteractSphere);
	TotemMesh->SetRelativeLocation(FVector(0.f, 0.f, 70.f));
	TotemMesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 1.4f));

	BeaconMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BeaconMesh"));
	BeaconMesh->SetupAttachment(InteractSphere);
	BeaconMesh->SetRelativeLocation(FVector(0.f, 0.f, 450.f));
	BeaconMesh->SetRelativeScale3D(FVector(0.14f, 0.14f, 9.0f));
	BeaconMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BeaconMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded())
	{
		TotemMesh->SetStaticMesh(CylMesh.Object);
		BeaconMesh->SetStaticMesh(CylMesh.Object);
	}
}

void ADuckReviveTotem::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckReviveTotem, DownedPlayerName);
	DOREPLIFETIME(ADuckReviveTotem, ReviveGoldCost);
}

void ADuckReviveTotem::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
		const float Threat = GS ? FMath::Max(1.f, GS->ThreatLevel) : 1.f;
		ReviveGoldCost = DuckScaling::ComputeReviveCost(25, Threat);
	}

	// Swap primitive cylinder to imported Blender SM_ReviveTotem (preserving multi-material slots)
	if (UStaticMesh* CustomTotem = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_ReviveTotem.SM_ReviveTotem")))
	{
		bUsingCustomMesh = true;
		TotemMesh->SetStaticMesh(CustomTotem);
		TotemMesh->SetRelativeLocation(FVector::ZeroVector);
		TotemMesh->SetRelativeScale3D(FVector(0.95f));
	}

	UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (EmissiveMat)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(EmissiveMat, this))
		{
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.18f, 0.92f, 1.0f, 1.f));
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.35f, 3.0f, 3.8f, 1.f));
			MID->SetScalarParameterValue(TEXT("PulseSpeed"), 2.8f);
			if (!bUsingCustomMesh && TotemMesh)
			{
				TotemMesh->SetMaterial(0, MID);
			}
			if (BeaconMesh)
			{
				BeaconMesh->SetMaterial(0, MID);
			}
		}
	}
}

void ADuckReviveTotem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	PulseTime += DeltaTime;
	if (!bUsingCustomMesh && TotemMesh)
	{
		TotemMesh->AddLocalRotation(FRotator(0.f, 75.f * DeltaTime, 0.f));
	}
	if (BeaconMesh)
	{
		const float Width = 0.14f + FMath::Sin(PulseTime * 3.8f) * 0.03f;
		BeaconMesh->SetRelativeScale3D(FVector(Width, Width, 9.0f));
	}
}

void ADuckReviveTotem::BindToDownedPlayer(ADuckPlayerCharacter* InPlayer)
{
	DownedPlayer = InPlayer;
	if (InPlayer && InPlayer->GetPlayerState())
	{
		DownedPlayerName = InPlayer->GetPlayerState()->GetPlayerName();
	}
	else
	{
		DownedPlayerName = TEXT("Teammate");
	}
}

bool ADuckReviveTotem::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	// Only the server knows who is bound here.
	if (HasAuthority() && (!DownedPlayer.IsValid() || !DownedPlayer->IsDead())) return false;
	return Interactor && !Interactor->IsDead() && Interactor != DownedPlayer.Get();
}

FText ADuckReviveTotem::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	const ADuckPlayerState* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	const UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	// Interact charges nothing when the helper can't cover it, so a poor party is never stuck.
	if (Inv && Inv->Gold < ReviveGoldCost)
	{
		return FText::FromString(FString::Printf(TEXT("[E] Revive %s · Free (you have under %d Gold)"), *DownedPlayerName, ReviveGoldCost));
	}
	return FText::FromString(FString::Printf(TEXT("[E] Revive %s · %d Gold"), *DownedPlayerName, ReviveGoldCost));
}

void ADuckReviveTotem::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	// A second helper in the same frame must not pay for a teammate already on their feet.
	if (!HasAuthority() || IsActorBeingDestroyed() || !CanInteract_Implementation(Interactor) ||
		!DownedPlayer.IsValid() || !DownedPlayer->IsDead()) return;

	if (ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>())
	{
		++PS->RunStats.Revives;
		if (PS->GetInventoryComponent() && PS->GetInventoryComponent()->Gold >= ReviveGoldCost)
		{
			PS->GetInventoryComponent()->SpendGold(ReviveGoldCost);
		}
	}

	DownedPlayer->ReviveAtLocation(GetActorLocation());
	Destroy();
}
