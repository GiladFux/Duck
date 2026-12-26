#include "World/DuckCraftingStation.h"
#include "World/DuckLootPickup.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Items/DuckInventoryComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckCraftingStation::ADuckCraftingStation()
{
	bReplicates = true;
	SetNetCullDistanceSquared(FMath::Square(30000.f));	// In view across a wide valley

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
	AnvilBaseMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	CrystalCoreMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrystalCoreMesh"));
	CrystalCoreMesh->SetupAttachment(InteractSphere);
	CrystalCoreMesh->SetRelativeLocation(FVector(0.f, 0.f, 130.f));
	CrystalCoreMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.85f));
	CrystalCoreMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrystalCoreMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded()) AnvilBaseMesh->SetStaticMesh(CylMesh.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded()) CrystalCoreMesh->SetStaticMesh(ConeMesh.Object);
}

void ADuckCraftingStation::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckCraftingStation, StationAction);
	DOREPLIFETIME(ADuckCraftingStation, ForgeUseCount);
}

FLinearColor ADuckCraftingStation::GetActionGlowColor(EDuckStationAction Action)
{
	switch (Action)
	{
	case EDuckStationAction::CraftHealthPotion:
		return FLinearColor(0.2f, 0.95f, 0.45f, 1.f);
	case EDuckStationAction::ForgeRandomRelic:
		return FLinearColor(0.75f, 0.30f, 1.0f, 1.f);
	case EDuckStationAction::UpgradeWeapon:
	default:
		return FLinearColor(1.0f, 0.55f, 0.12f, 1.f);
	}
}

void ADuckCraftingStation::SetStationAction(EDuckStationAction NewAction)
{
	if (!HasAuthority())
	{
		return;
	}
	StationAction = NewAction;
	UpdateStationVisuals();
}

void ADuckCraftingStation::OnRep_StationAction()
{
	UpdateStationVisuals();
}

void ADuckCraftingStation::UpdateStationVisuals()
{
	if (!CrystalCoreMesh)
	{
		return;
	}

	if (!CrystalCoreMID)
	{
		UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
		if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (EmissiveMat)
		{
			CrystalCoreMID = UMaterialInstanceDynamic::Create(EmissiveMat, this);
			if (CrystalCoreMID)
			{
				CrystalCoreMesh->SetMaterial(0, CrystalCoreMID);
			}
		}
	}

	if (CrystalCoreMID)
	{
		const FLinearColor GlowColor = GetActionGlowColor(StationAction);
		CrystalCoreMID->SetVectorParameterValue(TEXT("Color"), GlowColor * 2.f);
		CrystalCoreMID->SetVectorParameterValue(TEXT("BaseColor"), GlowColor);
		CrystalCoreMID->SetVectorParameterValue(TEXT("EmissiveColor"), GlowColor * 4.2f);
		CrystalCoreMID->SetScalarParameterValue(TEXT("PulseSpeed"), 2.4f);
	}
}

void ADuckCraftingStation::BeginPlay()
{
	Super::BeginPlay();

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

	UpdateStationVisuals();
}

bool ADuckCraftingStation::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return Interactor && !Interactor->IsDead();
}

int32 ADuckCraftingStation::GetCurrentGoldCost(const ADuckPlayerCharacter* Interactor) const
{
	const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	const float Threat = GS ? FMath::Max(1.f, GS->ThreatLevel) : 1.f;
	switch (StationAction)
	{
	case EDuckStationAction::CraftHealthPotion:
		return DuckScaling::ComputeAnvilCost(PotionCraftGoldCost, Threat, ForgeUseCount, 1.25f);
	case EDuckStationAction::ForgeRandomRelic:
		return DuckScaling::ComputeAnvilCost(RelicForgeGoldCost, Threat, ForgeUseCount, DuckScaling::Get().AnvilUseStepBase);
	case EDuckStationAction::UpgradeWeapon:
	default:
	{
		const ADuckPlayerState* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
		const UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
		return Inv ? Inv->GetWeaponUpgradeGoldCost() : DuckScaling::ComputeWeaponUpgradeCost(75, 0, Threat);
	}
	}
}

int32 ADuckCraftingStation::GetInteractCost_Implementation() const
{
	return GetCurrentGoldCost(nullptr);
}

FText ADuckCraftingStation::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	ADuckPlayerState* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	const int32 GoldCost = GetCurrentGoldCost(Interactor);

	if (StationAction == EDuckStationAction::UpgradeWeapon)
	{
		const int32 NextLevel = Inv ? (Inv->WeaponUpgradeLevel + 1) : 1;
		if (!Inv || Inv->Gold >= GoldCost)
		{
			return FText::FromString(FString::Printf(
				TEXT("[E] Rift Forge \u00b7 Upgrade Weapon (+%d) \u00b7 %d Gold"),
				NextLevel, GoldCost));
		}
		return FText::FromString(FString::Printf(
			TEXT("[E] Rift Forge (+%d) \u00b7 Need %d Gold (Have %d)"),
			NextLevel, GoldCost, Inv->Gold));
	}
	if (StationAction == EDuckStationAction::CraftHealthPotion)
	{
		if (!Inv || Inv->Gold >= GoldCost)
		{
			return FText::FromString(FString::Printf(
				TEXT("[E] Brew Elixir of Mending \u00b7 %d Gold"), GoldCost));
		}
		return FText::FromString(FString::Printf(
			TEXT("[E] Brew Elixir \u00b7 Need %d Gold (Have %d)"), GoldCost, Inv->Gold));
	}

	if (!Inv || Inv->Gold >= GoldCost)
	{
		return FText::FromString(FString::Printf(
			TEXT("[E] Rift Anvil \u00b7 Forge Rare+ Relic \u00b7 %d Gold"),
			GoldCost));
	}
	return FText::FromString(FString::Printf(
		TEXT("[E] Rift Anvil \u00b7 Need %d Gold (Have %d)"),
		GoldCost, Inv->Gold));
}

void ADuckCraftingStation::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !CanInteract_Implementation(Interactor)) return;

	ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	if (!Inv) return;

	bool bSuccess = false;
	const int32 GoldCost = GetCurrentGoldCost(Interactor);
	const FLinearColor VfxColor = GetActionGlowColor(StationAction);
	const FVector ForgeOrigin = GetActorLocation() + FVector(0.f, 0.f, 110.f);

	if (StationAction == EDuckStationAction::UpgradeWeapon)
	{
		bSuccess = Inv->UpgradeEquippedWeapon();
	}
	else if (StationAction == EDuckStationAction::CraftHealthPotion)
	{
		UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
		UDuckItemData* Potion = Reg ? Reg->GetHealthPotionItem() : nullptr;
		if (Potion && Inv->SpendGold(GoldCost))
		{
			Inv->SetActiveItem(Potion);
			++ForgeUseCount;
			bSuccess = true;
		}
	}
	else if (StationAction == EDuckStationAction::ForgeRandomRelic)
	{
		UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
		UDuckRelicData* Relic = Reg ? Reg->GetRandomRelic(true) : nullptr;
		if (Relic && Inv->Gold >= GoldCost)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ADuckLootPickup* Pickup = GetWorld()->SpawnActor<ADuckLootPickup>(GetActorLocation() + FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator, Params))
			{
				if (Inv->SpendGold(GoldCost))
				{
					Pickup->InitAsRelic(Relic);
					const FVector TowardPlayer = (Interactor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
					Pickup->SetLaunchVelocity(TowardPlayer * 220.f + FVector(0.f, 0.f, 420.f));
					++ForgeUseCount;
					bSuccess = true;
				}
				else
				{
					Pickup->Destroy();
				}
			}
		}
	}

	if (bSuccess)
	{
		Interactor->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.28f, VfxColor);
		Interactor->MulticastSpawnVfx(ForgeOrigin, VfxColor, 22.f, 250.f, 0.44f, EDuckVfxShape::ShockwaveRing);
		Interactor->MulticastSpawnNiagara(ForgeOrigin + FVector(0.f, 0.f, 15.f), FRotator::ZeroRotator,
			FName(TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive")), 1.15f);

		if (StationAction == EDuckStationAction::UpgradeWeapon)
		{
			Interactor->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact")), ForgeOrigin, 0.88f, 1.12f);
			Interactor->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")), ForgeOrigin, 0.82f, 1.06f);
			Interactor->ClientPunchCamera(FVector::DownVector, 7.f, 0.12f, 1.8f);
		}
		else if (StationAction == EDuckStationAction::ForgeRandomRelic)
		{
			Interactor->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast")), ForgeOrigin, 0.92f, 1.0f);
			Interactor->ClientPunchCamera(FVector::DownVector, 6.f, 0.12f, 1.5f);
		}
		else
		{
			Interactor->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")), ForgeOrigin, 0.85f, 1.0f);
		}
	}
	else if (UWorld* World = GetWorld())
	{
		const double Now = World->GetTimeSeconds();
		if (Now - LastRefuseFeedbackTime >= 0.45)
		{
			LastRefuseFeedbackTime = Now;
			Interactor->MulticastSpawnVfx(GetActorLocation() + FVector(0.f, 0.f, 165.f),
				FLinearColor(0.85f, 0.22f, 0.18f, 1.f), 14.f, 75.f, 0.24f, EDuckVfxShape::ShockwaveRing);
			Interactor->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam")),
				ForgeOrigin, 0.45f, 0.68f);
		}
	}
}
