#include "World/DuckLootPickup.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

ADuckLootPickup::ADuckLootPickup()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(95.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	CoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CoreMesh"));
	CoreMesh->SetupAttachment(InteractSphere);
	CoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CoreMesh->SetRelativeScale3D(FVector(0.35f));

	RarityBeamMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RarityBeamMesh"));
	RarityBeamMesh->SetupAttachment(InteractSphere);
	RarityBeamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RarityBeamMesh->SetRelativeLocation(FVector(0.f, 0.f, 180.f));
	RarityBeamMesh->SetRelativeScale3D(FVector(0.08f, 0.08f, 3.6f));
	RarityBeamMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded()) CoreMesh->SetStaticMesh(CubeMesh.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded()) RarityBeamMesh->SetStaticMesh(CylMesh.Object);
}

void ADuckLootPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckLootPickup, PickupKind);
	DOREPLIFETIME(ADuckLootPickup, Amount);
	DOREPLIFETIME(ADuckLootPickup, ItemData);
	DOREPLIFETIME(ADuckLootPickup, RelicData);
}

void ADuckLootPickup::BeginPlay()
{
	Super::BeginPlay();
	BaseLocation = GetActorLocation();
	LaunchVelocity = FVector(FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(-180.f, 180.f), FMath::FRandRange(280.f, 420.f));
	RefreshVisuals();
}

void ADuckLootPickup::OnRep_PickupData()
{
	RefreshVisuals();
}

void ADuckLootPickup::InitAsGold(int32 InGold)
{
	PickupKind = EDuckPickupKind::Gold;
	Amount = FMath::Max(1, InGold);
	RefreshVisuals();
}

void ADuckLootPickup::InitAsRiftShard(int32 InShards)
{
	PickupKind = EDuckPickupKind::RiftShard;
	Amount = FMath::Max(1, InShards);
	RefreshVisuals();
}

void ADuckLootPickup::InitAsNormalItem(UDuckItemData* InItem, int32 InQty)
{
	PickupKind = EDuckPickupKind::NormalItem;
	ItemData = InItem;
	Amount = FMath::Max(1, InQty);
	RefreshVisuals();
}

void ADuckLootPickup::InitAsRelic(UDuckRelicData* InRelic)
{
	PickupKind = EDuckPickupKind::Relic;
	RelicData = InRelic;
	Amount = 1;
	RefreshVisuals();
}

void ADuckLootPickup::RefreshVisuals()
{
	FLinearColor Color = FLinearColor(1.0f, 0.84f, 0.14f, 1.f);
	bool bShowBeam = true;

	switch (PickupKind)
	{
	case EDuckPickupKind::Gold:
		Color = FLinearColor(1.0f, 0.82f, 0.12f, 1.f);
		CoreMesh->SetRelativeScale3D(FVector(0.24f));
		bShowBeam = false;
		break;
	case EDuckPickupKind::RiftShard:
		Color = FLinearColor(0.85f, 0.28f, 1.0f, 1.f);
		CoreMesh->SetRelativeScale3D(FVector(0.26f, 0.26f, 0.48f));
		bShowBeam = true;
		break;
	case EDuckPickupKind::NormalItem:
		Color = ItemData ? DuckColors::GetRarityColor(ItemData->Rarity) : FLinearColor::White;
		CoreMesh->SetRelativeScale3D(FVector(0.42f, 0.42f, 0.34f));
		bShowBeam = true;
		break;
	case EDuckPickupKind::Relic:
		Color = RelicData ? DuckColors::GetRarityColor(RelicData->Rarity) : FLinearColor(0.25f, 0.9f, 1.f, 1.f);
		CoreMesh->SetRelativeScale3D(FVector(0.38f));
		bShowBeam = true;
		break;
	}

	RarityBeamMesh->SetVisibility(bShowBeam);

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!BaseMat)
	{
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (BaseMat)
	{
		if (UMaterialInstanceDynamic* CoreMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			CoreMID->SetVectorParameterValue(TEXT("Color"), Color * 2.5f);
			CoreMID->SetVectorParameterValue(TEXT("BaseColor"), Color);
			CoreMID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * 4.5f);
			CoreMesh->SetMaterial(0, CoreMID);
		}
		if (UMaterialInstanceDynamic* BeamMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			BeamMID->SetVectorParameterValue(TEXT("Color"), Color * 1.4f);
			BeamMID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * 2.6f);
			RarityBeamMesh->SetMaterial(0, BeamMID);
		}
	}
}

void ADuckLootPickup::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	BobTime += DeltaTime;
	if (CoreMesh)
	{
		CoreMesh->AddLocalRotation(FRotator(0.f, 110.f * DeltaTime, 0.f));
		CoreMesh->SetRelativeLocation(FVector(0.f, 0.f, 24.f + FMath::Sin(BobTime * 3.5f) * 12.f));
	}

	if (!HasAuthority()) return;

	// Simple pop-out bounce physics
	if (!bSettled)
	{
		LaunchVelocity.Z -= 980.f * DeltaTime;
		FVector NextLoc = GetActorLocation() + LaunchVelocity * DeltaTime;

		FHitResult Hit;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(this);
		if (LaunchVelocity.Z < 0.f && GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), NextLoc - FVector(0.f, 0.f, 35.f), ECC_WorldStatic, Params))
		{
			NextLoc = Hit.ImpactPoint + FVector(0.f, 0.f, 42.f);
			bSettled = true;
		}
		else if (BobTime > 1.8f)
		{
			bSettled = true;
		}
		SetActorLocation(NextLoc);
	}

	// Auto-magnetize Gold & RiftShards toward nearby living players
	if ((PickupKind == EDuckPickupKind::Gold || PickupKind == EDuckPickupKind::RiftShard) && BobTime > 0.35f)
	{
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			ADuckPlayerCharacter* Player = *It;
			if (!Player || Player->IsDead()) continue;

			const float Dist = FVector::Dist(GetActorLocation(), Player->GetActorLocation());
			if (Dist < 420.f)
			{
				const FVector Dir = (Player->GetActorLocation() - GetActorLocation()).GetSafeNormal();
				SetActorLocation(GetActorLocation() + Dir * 920.f * DeltaTime);
			}
			if (Dist < 95.f)
			{
				Interact_Implementation(Player);
				return;
			}
		}
	}
}

bool ADuckLootPickup::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return Interactor && !Interactor->IsDead();
}

FText ADuckLootPickup::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	switch (PickupKind)
	{
	case EDuckPickupKind::Gold:
		return FText::FromString(FString::Printf(TEXT("[E] Collect %d Gold"), Amount));
	case EDuckPickupKind::RiftShard:
		return FText::FromString(FString::Printf(TEXT("[E] Collect %d Rift Shard"), Amount));
	case EDuckPickupKind::NormalItem:
		return FText::FromString(FString::Printf(TEXT("[E] Pick Up %s (%s)"),
			ItemData ? *ItemData->DisplayName.ToString() : TEXT("Item"),
			ItemData ? *DuckColors::GetRarityName(ItemData->Rarity) : TEXT("")));
	case EDuckPickupKind::Relic:
		return FText::FromString(FString::Printf(TEXT("[E] Equip Relic: %s — %s"),
			RelicData ? *RelicData->DisplayName.ToString() : TEXT("Relic"),
			RelicData ? *RelicData->Description.ToString() : TEXT("")));
	default:
		return FText::FromString(TEXT("[E] Pick Up"));
	}
}

void ADuckLootPickup::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !Interactor || Interactor->IsDead()) return;

	ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	if (!PS) return;

	FLinearColor BurstColor = FLinearColor(1.f, 0.85f, 0.2f, 1.f);

	switch (PickupKind)
	{
	case EDuckPickupKind::Gold:
		if (PS->GetInventoryComponent()) PS->GetInventoryComponent()->AddGold(Amount);
		break;
	case EDuckPickupKind::RiftShard:
		if (PS->GetInventoryComponent()) PS->GetInventoryComponent()->AddRiftShards(Amount);
		BurstColor = FLinearColor(0.85f, 0.3f, 1.f, 1.f);
		break;
	case EDuckPickupKind::NormalItem:
		if (PS->GetInventoryComponent() && ItemData)
		{
			PS->GetInventoryComponent()->AddItem(ItemData, Amount);
			BurstColor = DuckColors::GetRarityColor(ItemData->Rarity);
		}
		break;
	case EDuckPickupKind::Relic:
		if (PS->GetRelicComponent() && RelicData)
		{
			PS->GetRelicComponent()->AddRelic(RelicData, 1);
			BurstColor = DuckColors::GetRarityColor(RelicData->Rarity);
		}
		break;
	}

	Interactor->MulticastSpawnVfx(GetActorLocation(), BurstColor, 15.f, 120.f, 0.25f, EDuckVfxShape::SphereBurst);
	Destroy();
}
