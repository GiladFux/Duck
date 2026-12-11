#include "Stage/DuckWorldBuilder.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckBossPylon.h"
#include "World/DuckLootChest.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckRiskShrine.h"
#include "World/DuckLootPickup.h"
#include "Core/DuckContentRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"

ADuckWorldBuilder::ADuckWorldBuilder()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
}

UStaticMeshComponent* ADuckWorldBuilder::AddWorldBlock(
	const FName& Name,
	const FVector& WorldLoc,
	const FVector& Scale,
	const FRotator& Rot,
	FLinearColor Color,
	bool bEmissive,
	const TCHAR* MeshPath)
{
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
	if (!Comp) return nullptr;

	Comp->RegisterComponent();
	Comp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Comp->SetWorldLocationAndRotation(WorldLoc, Rot);
	Comp->SetWorldScale3D(Scale);
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Comp->SetCollisionResponseToAllChannels(ECR_Block);

	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
	{
		Comp->SetStaticMesh(Mesh);
	}

	const TCHAR* MatPath = bEmissive
		? TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")
		: TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized");
	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, MatPath);
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	if (BaseMat)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			MID->SetVectorParameterValue(TEXT("Color"), bEmissive ? Color * 2.5f : Color);
			MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), bEmissive ? Color * 4.0f : FLinearColor::Black);
			Comp->SetMaterial(0, MID);
		}
	}
	return Comp;
}

void ADuckWorldBuilder::BuildWorldIfNeeded()
{
	if (bGeometryBuilt) return;
	bGeometryBuilt = true;

	// --- 1. MAIN STAGE ISLAND (Stylized Low-Poly Floating Sanctuary) ---
	AddWorldBlock(TEXT("StageFloorMain"), FVector(0.f, 0.f, -50.f), FVector(74.f, 74.f, 1.f), FRotator::ZeroRotator, FLinearColor(0.20f, 0.42f, 0.28f, 1.f), false, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	AddWorldBlock(TEXT("StageCenterPlaza"), FVector(0.f, 0.f, -2.f), FVector(16.f, 16.f, 0.14f), FRotator::ZeroRotator, FLinearColor(0.32f, 0.34f, 0.40f, 1.f), false, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	// Stylized perimeter monoliths & glowing crystal landmarks around the Stage
	for (int32 i = 0; i < 12; ++i)
	{
		const float Angle = (2.f * PI / 12.f) * i;
		const float R = 3350.f;
		const FVector PillarPos(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, 220.f);
		const float HeightScale = (i % 2 == 0) ? 5.5f : 3.6f;
		AddWorldBlock(*FString::Printf(TEXT("StagePillar_%d"), i), PillarPos, FVector(2.2f, 2.2f, HeightScale), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FLinearColor(0.24f, 0.26f, 0.34f, 1.f));

		if (i % 3 == 0)
		{
			AddWorldBlock(*FString::Printf(TEXT("StageCrystal_%d"), i), PillarPos + FVector(0.f, 0.f, HeightScale * 65.f), FVector(1.1f, 1.1f, 2.2f), FRotator::ZeroRotator, FLinearColor(0.22f, 0.85f, 1.0f, 1.f), true, TEXT("/Engine/BasicShapes/Cone.Cone"));
		}
	}

	// Mid-ground tactical cover rocks / ruins / jump platforms
	const TArray<FVector> CoverPositions = {
		FVector(1200.f, 900.f, 80.f),
		FVector(-1250.f, 850.f, 95.f),
		FVector(1100.f, -1100.f, 85.f),
		FVector(-1300.f, -950.f, 100.f),
		FVector(0.f, 1950.f, 70.f),
		FVector(0.f, -1950.f, 70.f)
	};
	for (int32 i = 0; i < CoverPositions.Num(); ++i)
	{
		AddWorldBlock(*FString::Printf(TEXT("StageCover_%d"), i), CoverPositions[i], FVector(3.2f, 1.8f, 1.8f), FRotator(0.f, i * 38.f, 0.f), FLinearColor(0.30f, 0.33f, 0.38f, 1.f));
	}

	// --- 2. DEDICATED BOSS ARENA (Isolated Prism Sanctum at X = 16000) ---
	AddWorldBlock(TEXT("BossFloorMain"), BossArenaCenter + FVector(0.f, 0.f, -190.f), FVector(46.f, 46.f, 1.f), FRotator::ZeroRotator, FLinearColor(0.14f, 0.12f, 0.22f, 1.f), false, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	AddWorldBlock(TEXT("BossCenterSigil"), BossArenaCenter + FVector(0.f, 0.f, -138.f), FVector(12.f, 12.f, 0.1f), FRotator::ZeroRotator, FLinearColor(0.32f, 0.16f, 0.52f, 1.f), true, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	// Boss Arena Perimeter Walls & Pillars (keeps players & boss inside dramatic arena)
	for (int32 i = 0; i < 16; ++i)
	{
		const float Angle = (2.f * PI / 16.f) * i;
		const float R = 2150.f;
		const FVector WallPos = BossArenaCenter + FVector(FMath::Cos(Angle) * R, FMath::Sin(Angle) * R, 120.f);
		AddWorldBlock(*FString::Printf(TEXT("BossWall_%d"), i), WallPos, FVector(1.5f, 8.8f, 6.0f), FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f), FLinearColor(0.16f, 0.15f, 0.26f, 1.f));
	}

	// --- 3. SPAWN BOSS ARENA PYLONS & PORTALS (Authority only) ---
	if (HasAuthority())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// Stage Boss Portal (north edge of main stage)
		StageBossPortal = GetWorld()->SpawnActor<ADuckBossPortal>(FVector(2350.f, 0.f, 0.f), FRotator(0.f, 180.f, 0.f), Params);
		if (StageBossPortal)
		{
			StageBossPortal->PortalMode = EDuckPortalMode::EnterBossArena;
			StageBossPortal->SetPortalActive(true);
		}

		// Next Stage Portal inside Boss Arena (inactive until Prism Warden is defeated)
		NextStagePortal = GetWorld()->SpawnActor<ADuckBossPortal>(BossArenaCenter + FVector(1450.f, 0.f, -140.f), FRotator(0.f, 180.f, 0.f), Params);
		if (NextStagePortal)
		{
			NextStagePortal->PortalMode = EDuckPortalMode::AdvanceNextStage;
			NextStagePortal->SetPortalActive(false);
		}

		// 3 Destructible Resonance Pylons arranged in triangle around Boss Arena
		BossPylons.Empty();
		for (int32 i = 0; i < 3; ++i)
		{
			const float Angle = (2.f * PI / 3.f) * i + PI / 6.f;
			const FVector PylonLoc = BossArenaCenter + FVector(FMath::Cos(Angle) * 1250.f, FMath::Sin(Angle) * 1250.f, -95.f);
			if (ADuckBossPylon* Pylon = GetWorld()->SpawnActor<ADuckBossPylon>(PylonLoc, FRotator::ZeroRotator, Params))
			{
				BossPylons.Add(Pylon);
			}
		}

		// Stage Hub Crafting / Upgrade Stations around the central plaza
		if (ADuckCraftingStation* UpgradeAnvil = GetWorld()->SpawnActor<ADuckCraftingStation>(FVector(-480.f, -380.f, 0.f), FRotator::ZeroRotator, Params))
		{
			UpgradeAnvil->StationAction = EDuckStationAction::UpgradeWeapon;
		}
		if (ADuckCraftingStation* BrewStation = GetWorld()->SpawnActor<ADuckCraftingStation>(FVector(-480.f, 380.f, 0.f), FRotator::ZeroRotator, Params))
		{
			BrewStation->StationAction = EDuckStationAction::CraftHealthPotion;
		}
		if (ADuckCraftingStation* RelicForge = GetWorld()->SpawnActor<ADuckCraftingStation>(FVector(-700.f, 0.f, 0.f), FRotator::ZeroRotator, Params))
		{
			RelicForge->StationAction = EDuckStationAction::ForgeRandomRelic;
		}
	}
}

void ADuckWorldBuilder::PopulateStageInteractables(int32 StageIndex)
{
	if (!HasAuthority()) return;

	// Clear previous stage dynamic chests/shrines/pickups
	for (const TWeakObjectPtr<AActor>& WeakActor : DynamicStageActors)
	{
		if (WeakActor.IsValid())
		{
			WeakActor->Destroy();
		}
	}
	DynamicStageActors.Empty();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// Spawn 6 Loot Chests (2 Rare Rift Vaults + 4 Standard Chests) around the stage
	const int32 BaseCost = 30 + (StageIndex - 1) * 20;
	for (int32 i = 0; i < 6; ++i)
	{
		const float Angle = (2.f * PI / 6.f) * i + FMath::FRandRange(-0.2f, 0.2f);
		const float Dist = FMath::FRandRange(1100.f, 2400.f);
		const FVector Loc(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 5.f);

		if (ADuckLootChest* Chest = GetWorld()->SpawnActor<ADuckLootChest>(Loc, FRotator(0.f, FMath::RadiansToDegrees(Angle) + 180.f, 0.f), Params))
		{
			const bool bRare = (i == 1 || i == 4);
			Chest->bGuaranteedRareOrBetter = bRare;
			Chest->GoldCost = bRare ? BaseCost * 2 : BaseCost;
			DynamicStageActors.Add(Chest);
		}
	}

	// Spawn 2 Risk/Reward Challenge Shrines
	const TArray<FVector> ShrineLocs = { FVector(850.f, 1650.f, 0.f), FVector(-1550.f, -1550.f, 0.f) };
	for (const FVector& Loc : ShrineLocs)
	{
		if (ADuckRiskShrine* Shrine = GetWorld()->SpawnActor<ADuckRiskShrine>(Loc, FRotator::ZeroRotator, Params))
		{
			DynamicStageActors.Add(Shrine);
		}
	}

	// Spawn 1 Starter Free Relic near spawn plaza on Stage 1 so players immediately feel the roguelike hook!
	if (StageIndex == 1)
	{
		if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
		{
			if (UDuckRelicData* StarterRelic = Reg->GetRandomRelic(false))
			{
				if (ADuckLootPickup* FreeRelic = GetWorld()->SpawnActor<ADuckLootPickup>(FVector(360.f, 0.f, 45.f), FRotator::ZeroRotator, Params))
				{
					FreeRelic->InitAsRelic(StarterRelic);
					DynamicStageActors.Add(FreeRelic);
				}
			}
		}
	}

	if (StageBossPortal) StageBossPortal->SetPortalActive(true);
	if (NextStagePortal) NextStagePortal->SetPortalActive(false);
}
