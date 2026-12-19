#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckContentRegistry.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckLootChest::ADuckLootChest()
{
	PrimaryActorTick.bCanEverTick = true;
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

	LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
	LidHinge->SetupAttachment(InteractSphere);
	LidHinge->SetRelativeLocation(FVector(-37.f, 0.f, 56.f));

	LidMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LidMesh"));
	LidMesh->SetupAttachment(LidHinge);
	LidMesh->SetRelativeLocation(FVector(37.f, 0.f, 14.f));
	LidMesh->SetRelativeScale3D(FVector(1.10f, 0.76f, 0.22f));

	RarityBeamMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RarityBeamMesh"));
	RarityBeamMesh->SetupAttachment(InteractSphere);
	RarityBeamMesh->SetRelativeLocation(FVector(0.f, 0.f, 120.f));
	RarityBeamMesh->SetRelativeScale3D(FVector(0.14f, 0.14f, 2.2f));
	RarityBeamMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RarityBeamMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeMesh.Succeeded())
	{
		BaseMesh->SetStaticMesh(CubeMesh.Object);
		LidMesh->SetStaticMesh(CubeMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded())
	{
		RarityBeamMesh->SetStaticMesh(CylMesh.Object);
	}
}

void ADuckLootChest::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckLootChest, GoldCost);
	DOREPLIFETIME(ADuckLootChest, bGuaranteedRareOrBetter);
	DOREPLIFETIME_CONDITION(ADuckLootChest, bEquipmentChest, COND_InitialOnly);
	DOREPLIFETIME(ADuckLootChest, bIsOpened);
}

void ADuckLootChest::BeginPlay()
{
	Super::BeginPlay();

	const FLinearColor TrimColor = bGuaranteedRareOrBetter
		? FLinearColor(0.86f, 0.36f, 1.0f, 1.f)
		: bEquipmentChest ? FLinearColor(0.03f, 0.95f, 1.f) : FLinearColor(1.0f, 0.80f, 0.22f, 1.f);

	BaseMeshScale = bGuaranteedRareOrBetter ? 1.18f : 1.02f;

	// Prefer split hinged SM_LootChest_Base + SM_LootChest_Lid (fallback cleanly to SM_LootChest)
	UStaticMesh* SplitBase = LoadObject<UStaticMesh>(nullptr, bEquipmentChest
		? TEXT("/Game/Duck/Meshes/SM_EquipmentChest_Base.SM_EquipmentChest_Base")
		: TEXT("/Game/Duck/Meshes/SM_LootChest_Base.SM_LootChest_Base"));
	UStaticMesh* SplitLid = LoadObject<UStaticMesh>(nullptr, bEquipmentChest
		? TEXT("/Game/Duck/Meshes/SM_EquipmentChest_Lid.SM_EquipmentChest_Lid")
		: TEXT("/Game/Duck/Meshes/SM_LootChest_Lid.SM_LootChest_Lid"));

	if (SplitBase && SplitLid)
	{
		bUsingSplitCustomMesh = true;
		bUsingCustomMesh = true;
		BaseMesh->SetStaticMesh(SplitBase);
		BaseMesh->SetRelativeLocation(FVector::ZeroVector);
		BaseMesh->SetRelativeScale3D(FVector(BaseMeshScale));

		if (LidHinge)
		{
			LidHinge->SetRelativeLocation(FVector(-37.f, 0.f, 56.f) * BaseMeshScale);
			LidHinge->SetRelativeRotation(FRotator::ZeroRotator);
		}
		if (LidMesh)
		{
			LidMesh->SetStaticMesh(SplitLid);
			LidMesh->SetRelativeLocation(FVector::ZeroVector);
			LidMesh->SetRelativeRotation(FRotator::ZeroRotator);
			LidMesh->SetRelativeScale3D(FVector(BaseMeshScale));
			LidMesh->SetVisibility(true);
			LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	else if (UStaticMesh* CustomChest = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_LootChest.SM_LootChest")))
	{
		bUsingCustomMesh = true;
		bUsingSplitCustomMesh = false;
		BaseMesh->SetStaticMesh(CustomChest);
		BaseMesh->SetRelativeLocation(FVector::ZeroVector);
		BaseMesh->SetRelativeScale3D(FVector(BaseMeshScale));

		if (LidMesh)
		{
			LidMesh->SetVisibility(false);
			LidMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
	}
	else
	{
		UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
		if (!BaseMat)
		{
			BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		}
		if (BaseMat)
		{
			const FLinearColor ChestBase = bGuaranteedRareOrBetter ? FLinearColor(0.28f, 0.14f, 0.55f, 1.f) : FLinearColor(0.45f, 0.28f, 0.14f, 1.f);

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

	// Emissive rarity glow beam / beacon above the chest
	if (RarityBeamMesh)
	{
		UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (EmissiveMat)
		{
			if (UMaterialInstanceDynamic* BeamMID = UMaterialInstanceDynamic::Create(EmissiveMat, this))
			{
				BeamMID->SetVectorParameterValue(TEXT("Color"), TrimColor * 2.5f);
				BeamMID->SetVectorParameterValue(TEXT("EmissiveColor"), TrimColor * (bGuaranteedRareOrBetter ? 4.5f : 2.8f));
				BeamMID->SetScalarParameterValue(TEXT("PulseSpeed"), bGuaranteedRareOrBetter ? 3.2f : 1.8f);
				RarityBeamMesh->SetMaterial(0, BeamMID);
			}
		}
		RarityBeamMesh->SetRelativeLocation(FVector(0.f, 0.f, bGuaranteedRareOrBetter ? 170.f : 135.f));
		RarityBeamMesh->SetRelativeScale3D(bGuaranteedRareOrBetter ? FVector(0.16f, 0.16f, 3.0f) : FVector(0.10f, 0.10f, 2.0f));
		RarityBeamMesh->SetVisibility(!bIsOpened);
	}
}

void ADuckLootChest::OnRep_Opened()
{
	if (!bIsOpened) return;

	if (RarityBeamMesh)
	{
		RarityBeamMesh->SetVisibility(false);
	}

	bAnimatingOpen = true;
	OpenAnimElapsed = 0.f;

	// Light shaft VFX bursting out of the opened chest
	ADuckVfxBurst::SpawnNiagaraEffect(
		GetWorld(),
		TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"),
		GetActorLocation() + FVector(0.f, 0.f, 62.f),
		FRotator::ZeroRotator,
		FVector(bGuaranteedRareOrBetter ? 1.25f : 0.95f));
}

void ADuckLootChest::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bAnimatingOpen) return;

	constexpr float OpenAnimDuration = 0.48f;
	OpenAnimElapsed += DeltaTime;
	const float Alpha = FMath::Clamp(OpenAnimElapsed / OpenAnimDuration, 0.f, 1.f);

	// Elastic back-out curve for crisp lid pop (0 -> -108 deg)
	const float Overshoot = 1.f - FMath::Pow(1.f - Alpha, 3.f) * FMath::Cos(Alpha * PI * 1.5f);
	const float ClampedEase = FMath::Clamp(Overshoot, 0.f, 1.12f);

	// Base pop squash-and-stretch settling smoothly back to rest scale
	const float SquashWave = FMath::Sin(Alpha * PI) * (1.f - Alpha * 0.4f);
	if (BaseMesh)
	{
		const float Sx = BaseMeshScale * (1.f + 0.14f * SquashWave);
		const float Sz = BaseMeshScale * (1.f - 0.16f * SquashWave);
		if (bUsingCustomMesh)
		{
			BaseMesh->SetRelativeScale3D(FVector(Sx, Sx, Sz));
		}
	}

	if (bUsingSplitCustomMesh || !bUsingCustomMesh)
	{
		if (LidHinge)
		{
			// Positive Pitch lifts +X forward lid UP and BACKWARD around rear hinge
			LidHinge->SetRelativeRotation(FRotator(108.f * ClampedEase, 0.f, 0.f));
		}
	}
	else if (BaseMesh)
	{
		BaseMesh->SetRelativeRotation(FRotator(-8.f * Alpha, 0.f, 0.f));
	}

	if (Alpha >= 1.f)
	{
		bAnimatingOpen = false;
		if (BaseMesh && bUsingCustomMesh)
		{
			BaseMesh->SetRelativeScale3D(FVector(BaseMeshScale));
		}
		if ((bUsingSplitCustomMesh || !bUsingCustomMesh) && LidHinge)
		{
			LidHinge->SetRelativeRotation(FRotator(108.f, 0.f, 0.f));
		}
	}
}

bool ADuckLootChest::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return !bIsOpened && Interactor && !Interactor->IsDead();
}

FText ADuckLootChest::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return FText::FromString(FString::Printf(TEXT("[E] %s \u00b7 %d Gold"),
		bGuaranteedRareOrBetter ? TEXT("Rift Vault") : bEquipmentChest ? TEXT("Equipment Chest") : TEXT("Relic Chest"),
		GoldCost));
}

void ADuckLootChest::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !CanInteract_Implementation(Interactor)) return;

	ADuckPlayerState* PS = Interactor->GetPlayerState<ADuckPlayerState>();
	UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	UDuckContentRegistry* Registry = UDuckContentRegistry::Get(GetWorld());
	if (!Inv || !Registry || Inv->Gold < GoldCost) return;

	// Never charge for an empty chest or substitute a reward from the other pool.
	const bool bEquipment = bEquipmentChest && !bGuaranteedRareOrBetter;
	UDuckItemData* Equipment = bEquipment ? Registry->GetRandomActiveItem(Inv->ActiveItem) : nullptr;
	UDuckRelicData* Relic = bEquipment ? nullptr : Registry->GetRandomRelic(bGuaranteedRareOrBetter);
	if (!Equipment && !Relic) return;

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector SpawnLoc = GetActorLocation() + FVector(0.f, 0.f, 95.f);
	ADuckLootPickup* Pickup = GetWorld()->SpawnActor<ADuckLootPickup>(SpawnLoc, FRotator::ZeroRotator, Params);
	if (!Pickup) return;
	if (!Inv->SpendGold(GoldCost))
	{
		Pickup->Destroy();
		return;
	}

	bIsOpened = true;
	OnRep_Opened();
	if (auto* ASC = PS->GetDuckASC())
	{
		FGameplayEventData Event;
		Event.EventTag = DuckTags::Event_Combat_OnChestOpened;
		Event.Instigator = Interactor;
		Event.Target = this;
		ASC->HandleGameplayEvent(Event.EventTag, &Event);
	}
	const FVector TowardPlayer = (Interactor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (Equipment) Pickup->InitAsActiveItem(Equipment);
	else Pickup->InitAsRelic(Relic);
	Pickup->SetLaunchVelocity(TowardPlayer * 240.f + FVector(0.f, 0.f, 440.f));

	if (bGuaranteedRareOrBetter)
	{
		if (ADuckLootPickup* Shard = GetWorld()->SpawnActor<ADuckLootPickup>(SpawnLoc + FVector(30.f, 0.f, 10.f), FRotator::ZeroRotator, Params))
		{
			Shard->InitAsRiftShard(1);
			Shard->SetLaunchVelocity(TowardPlayer * 180.f + FVector(FMath::FRandRange(-90.f, 90.f), FMath::FRandRange(-90.f, 90.f), 470.f));
		}
	}
	const FLinearColor Burst = bEquipment ? FLinearColor(0.03f, 0.95f, 1.f) : FLinearColor(1.f, 0.85f, 0.25f);
	Interactor->MulticastSpawnVfx(GetActorLocation() + FVector(0.f, 0.f, 65.f), Burst, 20.f, 190.f, 0.35f, EDuckVfxShape::ShockwaveRing);
}
