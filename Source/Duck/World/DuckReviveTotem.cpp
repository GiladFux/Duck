#include "World/DuckReviveTotem.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Items/DuckInventoryComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckReviveTotem::ADuckReviveTotem()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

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

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BaseMat)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.2f, 1.0f, 0.6f, 1.f));
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.4f, 3.2f, 1.8f, 1.f));
			TotemMesh->SetMaterial(0, MID);
			BeaconMesh->SetMaterial(0, MID);
		}
	}
}

void ADuckReviveTotem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	PulseTime += DeltaTime;
	if (TotemMesh)
	{
		TotemMesh->AddLocalRotation(FRotator(0.f, 75.f * DeltaTime, 0.f));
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
	return Interactor && !Interactor->IsDead() && Interactor != DownedPlayer.Get();
}

FText ADuckReviveTotem::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return FText::FromString(FString::Printf(TEXT("[E] Revive %s (%d Gold or Free if broke)"), *DownedPlayerName, ReviveGoldCost));
}

void ADuckReviveTotem::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !Interactor || !DownedPlayer.IsValid()) return;

	if (ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>())
	{
		if (PS->GetInventoryComponent() && PS->GetInventoryComponent()->Gold >= ReviveGoldCost)
		{
			PS->GetInventoryComponent()->SpendGold(ReviveGoldCost);
		}
	}

	DownedPlayer->ReviveAtLocation(GetActorLocation());
	Destroy();
}
