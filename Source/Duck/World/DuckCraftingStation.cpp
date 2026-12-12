#include "World/DuckCraftingStation.h"
#include "World/DuckLootPickup.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckContentRegistry.h"
#include "Items/DuckInventoryComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

ADuckCraftingStation::ADuckCraftingStation()
{
	bReplicates = true;

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(170.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	AnvilBaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("AnvilBaseMesh"));
	AnvilBaseMesh->SetupAttachment(InteractSphere);
	AnvilBaseMesh->SetRelativeLocation(FVector(0.f, 0.f, 45.f));
	AnvilBaseMesh->SetRelativeScale3D(FVector(1.2f, 1.2f, 0.8f));

	CrystalCoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrystalCoreMesh"));
	CrystalCoreMesh->SetupAttachment(InteractSphere);
	CrystalCoreMesh->SetRelativeLocation(FVector(0.f, 0.f, 130.f));
	CrystalCoreMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.85f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded()) AnvilBaseMesh->SetStaticMesh(CylMesh.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded()) CrystalCoreMesh->SetStaticMesh(ConeMesh.Object);
}

void ADuckCraftingStation::BeginPlay()
{
	Super::BeginPlay();

	FLinearColor GlowColor = FLinearColor(1.0f, 0.55f, 0.12f, 1.f);
	if (StationAction == EDuckStationAction::CraftHealthPotion) GlowColor = FLinearColor(0.2f, 0.95f, 0.45f, 1.f);
	else if (StationAction == EDuckStationAction::ForgeRandomRelic) GlowColor = FLinearColor(0.75f, 0.30f, 1.0f, 1.f);

	// Swap primitive cylinder to imported Blender SM_CraftingStation (preserving multi-material slots)
	bool bUsingCustomMesh = false;
	if (UStaticMesh* CustomForge = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_CraftingStation.SM_CraftingStation")))
	{
		bUsingCustomMesh = true;
		AnvilBaseMesh->SetStaticMesh(CustomForge);
		AnvilBaseMesh->SetRelativeLocation(FVector::ZeroVector);
		AnvilBaseMesh->SetRelativeScale3D(FVector(1.08f));

		if (CrystalCoreMesh)
		{
			// Sleek glowing action-indicator crystal hovering above the forge
			CrystalCoreMesh->SetRelativeLocation(FVector(0.f, 0.f, 185.f));
			CrystalCoreMesh->SetRelativeScale3D(FVector(0.26f, 0.26f, 0.52f));
			CrystalCoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}

	if (!bUsingCustomMesh)
	{
		UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
		if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (BaseMat)
		{
			if (UMaterialInstanceDynamic* BaseMID = UMaterialInstanceDynamic::Create(BaseMat, this))
			{
				BaseMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.18f, 0.20f, 0.26f, 1.f));
				BaseMID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.18f, 0.20f, 0.26f, 1.f));
				AnvilBaseMesh->SetMaterial(0, BaseMID);
			}
		}
	}

	if (CrystalCoreMesh)
	{
		UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
		if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (EmissiveMat)
		{
			if (UMaterialInstanceDynamic* CoreMID = UMaterialInstanceDynamic::Create(EmissiveMat, this))
			{
				CoreMID->SetVectorParameterValue(TEXT("Color"), GlowColor * 2.f);
				CoreMID->SetVectorParameterValue(TEXT("BaseColor"), GlowColor);
				CoreMID->SetVectorParameterValue(TEXT("EmissiveColor"), GlowColor * 4.2f);
				CoreMID->SetScalarParameterValue(TEXT("PulseSpeed"), 2.4f);
				CrystalCoreMesh->SetMaterial(0, CoreMID);
			}
		}
	}
}

bool ADuckCraftingStation::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return Interactor && !Interactor->IsDead();
}

int32 ADuckCraftingStation::GetInteractCost_Implementation() const
{
	switch (StationAction)
	{
	case EDuckStationAction::CraftHealthPotion: return 30;
	case EDuckStationAction::ForgeRandomRelic:  return 65;
	case EDuckStationAction::UpgradeWeapon:
	default: return 45;
	}
}

FText ADuckCraftingStation::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	ADuckPlayerState* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;

	if (StationAction == EDuckStationAction::UpgradeWeapon)
	{
		const int32 GoldCost = Inv ? Inv->GetWeaponUpgradeGoldCost() : 45;
		const int32 ShardCost = Inv ? Inv->GetWeaponUpgradeShardCost() : 1;
		return FText::FromString(FString::Printf(TEXT("[E] Upgrade Weapon (+1) — %d Gold, %d Shard"), GoldCost, ShardCost));
	}
	if (StationAction == EDuckStationAction::CraftHealthPotion)
	{
		return FText::FromString(TEXT("[E] Brew Elixir of Mending — 30 Gold"));
	}
	return FText::FromString(TEXT("[E] Forge Rift Relic — 65 Gold, 1 Shard"));
}

void ADuckCraftingStation::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !Interactor) return;

	ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	if (!Inv) return;

	bool bSuccess = false;
	FLinearColor VfxColor = FLinearColor(1.f, 0.65f, 0.15f, 1.f);

	if (StationAction == EDuckStationAction::UpgradeWeapon)
	{
		bSuccess = Inv->UpgradeEquippedWeapon();
	}
	else if (StationAction == EDuckStationAction::CraftHealthPotion)
	{
		if (Inv->SpendGold(30))
		{
			if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
			{
				Inv->SetActiveItem(Reg->GetHealthPotionItem());
				bSuccess = true;
				VfxColor = FLinearColor(0.25f, 1.0f, 0.45f, 1.f);
			}
		}
	}
	else if (StationAction == EDuckStationAction::ForgeRandomRelic)
	{
		if (Inv->Gold >= 65 && Inv->RiftShards >= 1)
		{
			Inv->SpendGold(65);
			Inv->SpendRiftShards(1);
			if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
			{
				if (UDuckRelicData* Relic = Reg->GetRandomRelic(true))
				{
					FActorSpawnParameters Params;
					Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					if (ADuckLootPickup* Pickup = GetWorld()->SpawnActor<ADuckLootPickup>(GetActorLocation() + FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator, Params))
					{
						Pickup->InitAsRelic(Relic);
					}
					bSuccess = true;
					VfxColor = FLinearColor(0.75f, 0.30f, 1.0f, 1.f);
				}
			}
		}
	}

	if (bSuccess)
	{
		Interactor->MulticastSpawnVfx(GetActorLocation() + FVector(0.f, 0.f, 100.f), VfxColor, 20.f, 220.f, 0.4f, EDuckVfxShape::ShockwaveRing);
	}
}
