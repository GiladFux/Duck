#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckContentRegistry.h"
#include "Items/DuckInventoryComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckLootChest::ADuckLootChest()
{
	bReplicates = true;

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(140.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
	BaseMesh->SetupAttachment(InteractSphere);
	BaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 35.f));
	BaseMesh->SetRelativeScale3D(FVector(1.05f, 0.72f, 0.62f));

	LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LidMesh"));
	LidMesh->SetupAttachment(InteractSphere);
	LidMesh->SetRelativeLocation(FVector(0.f, 0.f, 72.f));
	LidMesh->SetRelativeScale3D(FVector(1.10f, 0.76f, 0.22f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		BaseMesh->SetStaticMesh(CubeMesh.Object);
		LidMesh->SetStaticMesh(CubeMesh.Object);
	}
}

void ADuckLootChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckLootChest, GoldCost);
	DOREPLIFETIME(ADuckLootChest, bGuaranteedRareOrBetter);
	DOREPLIFETIME(ADuckLootChest, bIsOpened);
}

void ADuckLootChest::BeginPlay()
{
	Super::BeginPlay();

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
	if (!BaseMat)
	{
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (BaseMat)
	{
		const FLinearColor ChestBase = bGuaranteedRareOrBetter ? FLinearColor(0.28f, 0.14f, 0.55f, 1.f) : FLinearColor(0.45f, 0.28f, 0.14f, 1.f);
		const FLinearColor TrimColor = bGuaranteedRareOrBetter ? FLinearColor(0.95f, 0.55f, 1.0f, 1.f) : FLinearColor(1.0f, 0.80f, 0.22f, 1.f);

		if (UMaterialInstanceDynamic* BaseMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			BaseMID->SetVectorParameterValue(TEXT("Color"), ChestBase);
			BaseMID->SetVectorParameterValue(TEXT("BaseColor"), ChestBase);
			BaseMesh->SetMaterial(0, BaseMID);
		}
		if (UMaterialInstanceDynamic* LidMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			LidMID->SetVectorParameterValue(TEXT("Color"), TrimColor);
			LidMID->SetVectorParameterValue(TEXT("BaseColor"), TrimColor);
			LidMID->SetVectorParameterValue(TEXT("EmissiveColor"), TrimColor * 1.4f);
			LidMesh->SetMaterial(0, LidMID);
		}
	}
}

void ADuckLootChest::OnRep_Opened()
{
	if (bIsOpened && LidMesh)
	{
		LidMesh->SetRelativeLocation(FVector(-32.f, 0.f, 92.f));
		LidMesh->SetRelativeRotation(FRotator(-65.f, 0.f, 0.f));
	}
}

bool ADuckLootChest::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return !bIsOpened && Interactor && !Interactor->IsDead();
}

FText ADuckLootChest::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return FText::FromString(FString::Printf(TEXT("[E] Open %s (%d Gold)"),
		bGuaranteedRareOrBetter ? TEXT("Rift Vault") : TEXT("Loot Chest"),
		GoldCost));
}

void ADuckLootChest::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || bIsOpened || !Interactor) return;

	ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	if (!PS || !PS->GetInventoryComponent()) return;

	if (!PS->GetInventoryComponent()->SpendGold(GoldCost))
	{
		return;
	}

	bIsOpened = true;
	OnRep_Opened();

	if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector SpawnLoc = GetActorLocation() + FVector(0.f, 0.f, 95.f);

		// 72% chance for a stackable Roguelike Relic, 28% chance for a Normal Weapon/Armor/Consumable
		if (FMath::FRand() < 0.72f || bGuaranteedRareOrBetter)
		{
			if (UDuckRelicData* Relic = Reg->GetRandomRelic(bGuaranteedRareOrBetter))
			{
				if (ADuckLootPickup* Pickup = GetWorld()->SpawnActor<ADuckLootPickup>(SpawnLoc, FRotator::ZeroRotator, Params))
				{
					Pickup->InitAsRelic(Relic);
				}
			}
		}
		else
		{
			if (UDuckItemData* Item = Reg->GetRandomNormalItem())
			{
				if (ADuckLootPickup* Pickup = GetWorld()->SpawnActor<ADuckLootPickup>(SpawnLoc, FRotator::ZeroRotator, Params))
				{
					Pickup->InitAsNormalItem(Item, 1);
				}
			}
		}

		// Bonus Rift Shard from Rare Vaults
		if (bGuaranteedRareOrBetter)
		{
			if (ADuckLootPickup* Shard = GetWorld()->SpawnActor<ADuckLootPickup>(SpawnLoc + FVector(30.f, 0.f, 10.f), FRotator::ZeroRotator, Params))
			{
				Shard->InitAsRiftShard(1);
			}
		}
	}

	Interactor->MulticastSpawnVfx(GetActorLocation() + FVector(0.f, 0.f, 65.f), FLinearColor(1.f, 0.85f, 0.25f, 1.f), 20.f, 190.f, 0.35f, EDuckVfxShape::ShockwaveRing);
}
