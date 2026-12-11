#include "World/DuckRiskShrine.h"
#include "World/DuckLootPickup.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Core/DuckGameMode.h"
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

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded()) ObeliskMesh->SetStaticMesh(ConeMesh.Object);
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

bool ADuckRiskShrine::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return !bActivated && Interactor && !Interactor->IsDead();
}

FText ADuckRiskShrine::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return FText::FromString(TEXT("[E] Challenge Shrine — Summon Elite Pack for Rare Relic"));
}

void ADuckRiskShrine::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || bActivated || !Interactor) return;

	bActivated = true;
	Interactor->MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.f, 0.15f, 0.28f, 1.f), 30.f, 520.f, 0.6f, EDuckVfxShape::ShockwaveRing);

	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		SpawnedEnemies = GM->SpawnShrineAmbush(GetActorLocation());
	}
}

void ADuckRiskShrine::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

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
		bCleared = true;
		if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			for (int32 i = 0; i < 2; ++i)
			{
				if (UDuckRelicData* Relic = Reg->GetRandomRelic(true))
				{
					if (ADuckLootPickup* Pickup = GetWorld()->SpawnActor<ADuckLootPickup>(GetActorLocation() + FVector(i * 60.f - 30.f, 0.f, 120.f), FRotator::ZeroRotator, Params))
					{
						Pickup->InitAsRelic(Relic);
					}
				}
			}
			if (ADuckLootPickup* Shard = GetWorld()->SpawnActor<ADuckLootPickup>(GetActorLocation() + FVector(0.f, 50.f, 120.f), FRotator::ZeroRotator, Params))
			{
				Shard->InitAsRiftShard(2);
			}
		}
	}
}
