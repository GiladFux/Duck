#include "World/DuckRiskShrine.h"
#include "World/DuckLootPickup.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckParty.h"
#include "Core/DuckContentRegistry.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckRiskShrine::ADuckRiskShrine()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(180.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	ObeliskMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ObeliskMesh"));
	ObeliskMesh->SetupAttachment(InteractSphere);
	ObeliskMesh->SetRelativeLocation(FVector(0.f, 0.f, 140.f));
	ObeliskMesh->SetRelativeScale3D(FVector(0.65f, 0.65f, 2.8f));

	DangerAuraMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DangerAuraMesh"));
	DangerAuraMesh->SetupAttachment(InteractSphere);
	DangerAuraMesh->SetRelativeLocation(FVector(0.f, 0.f, 5.f));
	DangerAuraMesh->SetRelativeScale3D(FVector(2.8f, 2.8f, 0.06f));
	DangerAuraMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DangerAuraMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded()) ObeliskMesh->SetStaticMesh(ConeMesh.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded()) DangerAuraMesh->SetStaticMesh(CylMesh.Object);
}

void ADuckRiskShrine::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckRiskShrine, bActivated);
	DOREPLIFETIME(ADuckRiskShrine, bCleared);
}

void ADuckRiskShrine::BeginPlay()
{
	Super::BeginPlay();

	// Swap primitive cone to imported Blender SM_RiskShrine (preserving multi-material slots)
	if (UStaticMesh* CustomShrine = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_RiskShrine.SM_RiskShrine")))
	{
		ObeliskMesh->SetStaticMesh(CustomShrine);
		ObeliskMesh->SetRelativeLocation(FVector::ZeroVector);
		ObeliskMesh->SetRelativeScale3D(FVector(1.05f));
	}
	else
	{
		UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
		if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (BaseMat)
		{
			if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
			{
				MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.95f, 0.14f, 0.25f, 1.f));
				MID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.95f, 0.14f, 0.25f, 1.f));
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(2.8f, 0.25f, 0.45f, 1.f));
				ObeliskMesh->SetMaterial(0, MID);
			}
		}
	}

	// Crimson glowing danger aura disc around the shrine base
	if (DangerAuraMesh)
	{
		UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		if (!EmissiveMat) EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (EmissiveMat)
		{
			if (UMaterialInstanceDynamic* AuraMID = UMaterialInstanceDynamic::Create(EmissiveMat, this))
			{
				AuraMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.12f, 0.22f, 1.f));
				AuraMID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(3.6f, 0.28f, 0.42f, 1.f));
				AuraMID->SetScalarParameterValue(TEXT("PulseSpeed"), 3.0f);
				DangerAuraMesh->SetMaterial(0, AuraMID);
			}
		}
	}
}

bool ADuckRiskShrine::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return !bActivated && Interactor && !Interactor->IsDead();
}

FText ADuckRiskShrine::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return FText::FromString(TEXT("[E] Blood Shrine · Summon Elites"));
}

void ADuckRiskShrine::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !CanInteract_Implementation(Interactor)) return;

	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		SpawnedEnemies = GM->SpawnShrineAmbush(GetActorLocation());
		bActivated = !SpawnedEnemies.IsEmpty();
		if (bActivated)
		{
			Interactor->MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.f, 0.15f, 0.28f, 1.f), 30.f, 520.f, 0.6f, EDuckVfxShape::ShockwaveRing);
		}
	}
}

void ADuckRiskShrine::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (DangerAuraMesh)
	{
		if (bCleared)
		{
			DangerAuraMesh->SetVisibility(false);
		}
		else
		{
			AuraPulseTime += DeltaTime * (bActivated ? 5.5f : 2.4f);
			const float Pulse = 2.75f + FMath::Sin(AuraPulseTime) * (bActivated ? 0.35f : 0.18f);
			DangerAuraMesh->SetRelativeScale3D(FVector(Pulse, Pulse, 0.06f));
		}
	}

	if (!HasAuthority() || !bActivated || bCleared) return;

	bool bAnyAlive = false;
	for (const TWeakObjectPtr<ADuckEnemyCharacter>& WeakEnemy : SpawnedEnemies)
	{
		if (WeakEnemy.IsValid() && !WeakEnemy->IsDead())
		{
			bAnyAlive = true;
			break;
		}
	}

	if (!bAnyAlive)
	{
		// Reset combat also removes guardians. In sandbox the shrine is a
		// repeatable source of elites, without rewards for clearing the pack.
		if (const auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>(); Mode && Mode->IsSandbox())
		{
			SpawnedEnemies.Reset();
			bActivated = false;
			return;
		}
		bCleared = true;
		if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const int32 Relics = DuckParty::RewardRelics(2, DuckParty::Size(GetWorld()));
			for (int32 i = 0; i < Relics; ++i)
			{
				// Two drop side by side. More ring the shrine so each can be taken on its own.
				const FVector Offset = Relics == 2 ? FVector(i * 60.f - 30.f, 0.f, 120.f)
					: FRotator(0.f, i * 360.f / Relics, 0.f).Vector() * 190.f + FVector(0.f, 0.f, 120.f);
				if (UDuckRelicData* Relic = Reg->GetRandomRelic(true))
				{
					if (ADuckLootPickup* Pickup = GetWorld()->SpawnActor<ADuckLootPickup>(GetActorLocation() + Offset, FRotator::ZeroRotator, Params))
					{
						Pickup->InitAsRelic(Relic);
					}
				}
			}
			if (ADuckLootPickup* BonusGold = GetWorld()->SpawnActor<ADuckLootPickup>(GetActorLocation() + FVector(0.f, 50.f, 120.f), FRotator::ZeroRotator, Params))
			{
				BonusGold->InitAsGold(60);
			}
		}
	}
}
