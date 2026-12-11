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

float ADuckWorldBuilder::SampleGroundZ(const FVector2D& XY, float FallbackZ) const
{
	if (!GetWorld())
	{
		return FallbackZ;
	}

	const FVector TraceStart(XY.X, XY.Y, FallbackZ + 2500.f);
	const FVector TraceEnd(XY.X, XY.Y, FallbackZ - 1500.f);

	FHitResult Hit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DuckSampleGroundZ), true);
	if (GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
	{
		return Hit.ImpactPoint.Z;
	}
	return FallbackZ;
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
	Comp->SetCollisionObjectType(ECC_WorldStatic);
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
			if (bEmissive)
			{
				MID->SetScalarParameterValue(TEXT("PulseSpeed"), 2.2f);
			}
			Comp->SetMaterial(0, MID);
		}
	}
	return Comp;
}

UStaticMeshComponent* ADuckWorldBuilder::AddGroundSurface(
	const FName& Name,
	const FVector& WorldLoc,
	const FVector& Scale,
	const FRotator& Rot,
	FLinearColor BaseColor,
	FLinearColor SecondaryColor,
	const TCHAR* MeshPath)
{
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
	if (!Comp) return nullptr;

	Comp->RegisterComponent();
	Comp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Comp->SetWorldLocationAndRotation(WorldLoc, Rot);
	Comp->SetWorldScale3D(Scale);
	Comp->SetCollisionObjectType(ECC_WorldStatic);
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Comp->SetCollisionResponseToAllChannels(ECR_Block);

	if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath))
	{
		Comp->SetStaticMesh(Mesh);
	}

	UMaterialInterface* GroundMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylizedGround.M_DuckStylizedGround"));
	if (!GroundMat)
	{
		GroundMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
	}
	if (!GroundMat)
	{
		GroundMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}

	if (GroundMat)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(GroundMat, this))
		{
			MID->SetVectorParameterValue(TEXT("Color"), BaseColor);
			MID->SetVectorParameterValue(TEXT("BaseColor"), BaseColor);
			MID->SetVectorParameterValue(TEXT("SecondaryColor"), SecondaryColor);
			MID->SetVectorParameterValue(TEXT("AccentColor"), SecondaryColor);
			MID->SetScalarParameterValue(TEXT("Roughness"), 0.86f);
			Comp->SetMaterial(0, MID);
		}
	}
	return Comp;
}

UStaticMeshComponent* ADuckWorldBuilder::AddStylizedProp(
	const FName& Name,
	const FVector& WorldLoc,
	const FVector& Scale,
	const FRotator& Rot,
	const TCHAR* CustomMeshPath,
	const TCHAR* FallbackMeshPath,
	FLinearColor FallbackColor,
	bool bEnableCollision)
{
	if (UStaticMesh* CustomMesh = LoadObject<UStaticMesh>(nullptr, CustomMeshPath))
	{
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
		if (!Comp) return nullptr;

		Comp->SetStaticMesh(CustomMesh);
		Comp->SetCollisionObjectType(ECC_WorldStatic);
		if (bEnableCollision)
		{
			Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Comp->SetCollisionResponseToAllChannels(ECR_Block);
		}
		else
		{
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}

		Comp->RegisterComponent();
		Comp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
		Comp->SetWorldLocationAndRotation(WorldLoc, Rot);
		Comp->SetWorldScale3D(Scale);

		// Preserve all imported Blender multi-material slots (do NOT overwrite slot 0!)
		return Comp;
	}

	// Clean fallback if Blender mesh is not yet present
	UStaticMeshComponent* Fallback = AddWorldBlock(Name, WorldLoc, Scale, Rot, FallbackColor, false, FallbackMeshPath);
	if (Fallback && !bEnableCollision)
	{
		Fallback->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	return Fallback;
}

UStaticMeshComponent* ADuckWorldBuilder::AddInvisibleBlocker(
	const FName& Name,
	const FVector& WorldLoc,
	const FVector& Scale,
	const FRotator& Rot)
{
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, Name);
	if (!Comp) return nullptr;

	Comp->RegisterComponent();
	Comp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Comp->SetWorldLocationAndRotation(WorldLoc, Rot);
	Comp->SetWorldScale3D(Scale);
	if (UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Comp->SetStaticMesh(CubeMesh);
	}
	Comp->SetCollisionObjectType(ECC_WorldStatic);
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Comp->SetCollisionResponseToAllChannels(ECR_Block);
	Comp->SetVisibility(false);
	Comp->SetHiddenInGame(true);
	Comp->SetCastShadow(false);
	return Comp;
}

void ADuckWorldBuilder::BuildWorldIfNeeded()
{
	if (bGeometryBuilt) return;
	bGeometryBuilt = true;

	static constexpr const TCHAR* MeshStageTerrain    = TEXT("/Game/Duck/Meshes/SM_StageTerrain.SM_StageTerrain");
	static constexpr const TCHAR* MeshBossTerrain     = TEXT("/Game/Duck/Meshes/SM_BossTerrain.SM_BossTerrain");
	static constexpr const TCHAR* MeshDistantIslands  = TEXT("/Game/Duck/Meshes/SM_DistantIslands.SM_DistantIslands");
	static constexpr const TCHAR* MeshRock            = TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock");
	static constexpr const TCHAR* MeshPillar          = TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar");
	static constexpr const TCHAR* MeshTree            = TEXT("/Game/Duck/Meshes/SM_StylizedTree.SM_StylizedTree");
	static constexpr const TCHAR* MeshGrassClump      = TEXT("/Game/Duck/Meshes/SM_GrassClump.SM_GrassClump");

	// =========================================================================
	// 1. SCULPTED OPEN-WORLD STAGE ISLAND + OCEAN + DISTANT HORIZON MOUNTAINS
	// =========================================================================
	bool bHasStageTerrainMesh = false;
	if (UStaticMesh* StageTerrain = LoadObject<UStaticMesh>(nullptr, MeshStageTerrain))
	{
		if (UStaticMeshComponent* TerrainComp = NewObject<UStaticMeshComponent>(this, TEXT("StageTerrainMesh")))
		{
			TerrainComp->SetStaticMesh(StageTerrain);
			TerrainComp->SetCollisionObjectType(ECC_WorldStatic);
			TerrainComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			TerrainComp->SetCollisionResponseToAllChannels(ECR_Block);
			TerrainComp->RegisterComponent();
			TerrainComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			TerrainComp->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
			TerrainComp->SetWorldScale3D(FVector::OneVector);
			// Preserves all 4 imported terrain materials
			bHasStageTerrainMesh = true;
		}
	}

	if (!bHasStageTerrainMesh)
	{
		// Fallback stylized cylinder island if SM_StageTerrain is not yet imported
		AddGroundSurface(
			TEXT("StageFloorMain"),
			FVector(0.f, 0.f, -50.f),
			FVector(96.f, 96.f, 1.f),
			FRotator::ZeroRotator,
			FLinearColor(0.18f, 0.44f, 0.27f, 1.f),
			FLinearColor(0.10f, 0.28f, 0.20f, 1.f));

		AddGroundSurface(
			TEXT("StageCenterPlaza"),
			FVector(0.f, 0.f, -2.f),
			FVector(16.f, 16.f, 0.14f),
			FRotator::ZeroRotator,
			FLinearColor(0.48f, 0.44f, 0.37f, 1.f),
			FLinearColor(0.28f, 0.30f, 0.36f, 1.f));
	}

	// Distant 360-degree mountain islands vista around Stage 1
	if (UStaticMesh* HorizonMesh = LoadObject<UStaticMesh>(nullptr, MeshDistantIslands))
	{
		if (UStaticMeshComponent* StageHorizon = NewObject<UStaticMeshComponent>(this, TEXT("StageDistantIslands")))
		{
			StageHorizon->SetStaticMesh(HorizonMesh);
			StageHorizon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			StageHorizon->SetCastShadow(false);
			StageHorizon->RegisterComponent();
			StageHorizon->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			StageHorizon->SetWorldLocationAndRotation(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator);
			StageHorizon->SetWorldScale3D(FVector::OneVector);
		}
	}

	// Vast stylized Ocean Water Plane spanning Stage 1, Boss Arena, and Horizon
	if (UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		if (UStaticMeshComponent* OceanComp = NewObject<UStaticMeshComponent>(this, TEXT("StylizedOceanPlane")))
		{
			OceanComp->SetStaticMesh(PlaneMesh);
			OceanComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			OceanComp->SetCastShadow(false);
			OceanComp->RegisterComponent();
			OceanComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			OceanComp->SetWorldLocationAndRotation(FVector(8000.f, 0.f, -420.f), FRotator::ZeroRotator);
			OceanComp->SetWorldScale3D(FVector(1200.f, 1200.f, 1.f));

			UMaterialInterface* WaterMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylizedWater.M_DuckStylizedWater"));
			if (!WaterMat) WaterMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
			if (!WaterMat) WaterMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (WaterMat)
			{
				if (UMaterialInstanceDynamic* WaterMID = UMaterialInstanceDynamic::Create(WaterMat, this))
				{
					WaterMID->SetVectorParameterValue(TEXT("DeepColor"), FLinearColor(0.03f, 0.20f, 0.36f, 1.f));
					WaterMID->SetVectorParameterValue(TEXT("ShallowColor"), FLinearColor(0.08f, 0.58f, 0.68f, 1.f));
					WaterMID->SetScalarParameterValue(TEXT("WaveSpeed"), 0.72f);
					WaterMID->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.06f, 0.42f, 0.56f, 1.f));
					OceanComp->SetMaterial(0, WaterMID);
				}
			}
		}
	}

	// =========================================================================
	// 2. DEDICATED BOSS ARENA ISLAND (Sculpted Obsidian Sanctum at X = 16000)
	// =========================================================================
	const float BossFloorTopZ = BossArenaCenter.Z - 140.f;
	bool bHasBossTerrainMesh = false;

	if (UStaticMesh* BossTerrain = LoadObject<UStaticMesh>(nullptr, MeshBossTerrain))
	{
		if (UStaticMeshComponent* BossTerrainComp = NewObject<UStaticMeshComponent>(this, TEXT("BossTerrainMesh")))
		{
			BossTerrainComp->SetStaticMesh(BossTerrain);
			BossTerrainComp->SetCollisionObjectType(ECC_WorldStatic);
			BossTerrainComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			BossTerrainComp->SetCollisionResponseToAllChannels(ECR_Block);
			BossTerrainComp->RegisterComponent();
			BossTerrainComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			BossTerrainComp->SetWorldLocationAndRotation(BossArenaCenter + FVector(0.f, 0.f, -140.f), FRotator::ZeroRotator);
			BossTerrainComp->SetWorldScale3D(FVector::OneVector);
			// Preserves all 3 imported boss-island materials
			bHasBossTerrainMesh = true;
		}
	}

	if (!bHasBossTerrainMesh)
	{
		AddGroundSurface(
			TEXT("BossFloorMain"),
			FVector(BossArenaCenter.X, BossArenaCenter.Y, BossFloorTopZ - 50.f),
			FVector(56.f, 56.f, 1.f),
			FRotator::ZeroRotator,
			FLinearColor(0.11f, 0.09f, 0.19f, 1.f),
			FLinearColor(0.21f, 0.14f, 0.35f, 1.f));
	}

	// Distant 360-degree mountain horizon around Boss Island too
	if (UStaticMesh* HorizonMesh = LoadObject<UStaticMesh>(nullptr, MeshDistantIslands))
	{
		if (UStaticMeshComponent* BossHorizon = NewObject<UStaticMeshComponent>(this, TEXT("BossDistantIslands")))
		{
			BossHorizon->SetStaticMesh(HorizonMesh);
			BossHorizon->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			BossHorizon->SetCastShadow(false);
			BossHorizon->RegisterComponent();
			BossHorizon->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			BossHorizon->SetWorldLocationAndRotation(BossArenaCenter + FVector(0.f, 0.f, -140.f), FRotator(0.f, 52.f, 0.f));
			BossHorizon->SetWorldScale3D(FVector(1.05f, 1.05f, 1.15f));
		}
	}

	// Snap StageSpawnCenter cleanly onto the sculpted center plaza
	StageSpawnCenter.Z = SampleGroundZ(FVector2D(StageSpawnCenter.X, StageSpawnCenter.Y), 0.f) + 115.f;

	// =========================================================================
	// 3. ORGANIC OPEN-WORLD BIOME SCATTERING ON STAGE 1 (Snapped to Terrain Z!)
	// =========================================================================
	// Deterministic RNG so terrain landmarks are cohesive and never block spawn/portal lanes
	FRandomStream BiomeRng(42077);

	auto IsInPortalCorridor = [](const FVector2D& XY) -> bool
	{
		// Leave a scenic open avenue from spawn toward the Stage Boss Portal at (2450, 0)
		return (XY.X > 1000.f && XY.X < 3100.f && FMath::Abs(XY.Y) < 420.f);
	};

	// --- 3A. 27 Stylized Trees in 9 Lush Groves (outer meadows & hillsides, R >= 1450) ---
	const TArray<FVector2D> GroveCenters = {
		FVector2D(1550.f,  1550.f),
		FVector2D(2900.f,  1700.f),
		FVector2D( 350.f,  2950.f),
		FVector2D(-1650.f, 2400.f),
		FVector2D(-3100.f, 1100.f),
		FVector2D(-2950.f, -1250.f),
		FVector2D(-1500.f, -2450.f),
		FVector2D( 550.f,  -2850.f),
		FVector2D(2550.f,  -1850.f)
	};

	int32 TreeCounter = 0;
	for (int32 g = 0; g < GroveCenters.Num(); ++g)
	{
		const FVector2D& Center = GroveCenters[g];
		for (int32 t = 0; t < 3; ++t)
		{
			const float LocalAngle = (2.f * PI / 3.f) * t + BiomeRng.FRandRange(-0.35f, 0.35f);
			const float LocalDist = (t == 0) ? BiomeRng.FRandRange(40.f, 120.f) : BiomeRng.FRandRange(220.f, 460.f);
			FVector2D TreeXY = Center + FVector2D(FMath::Cos(LocalAngle) * LocalDist, FMath::Sin(LocalAngle) * LocalDist);

			// Keep center plaza (R < 1200) and portal avenue clear
			if (TreeXY.Size() < 1280.f || IsInPortalCorridor(TreeXY))
			{
				continue;
			}

			const float GroundZ = SampleGroundZ(TreeXY, 0.f);
			if (GroundZ < -320.f) continue; // Avoid cliff drop-off skirt

			const float Scale = BiomeRng.FRandRange(0.88f, 1.52f);
			const float Yaw = BiomeRng.FRandRange(0.f, 360.f);
			const float Pitch = BiomeRng.FRandRange(-2.5f, 2.5f);
			const float Roll = BiomeRng.FRandRange(-2.5f, 2.5f);

			AddStylizedProp(
				*FString::Printf(TEXT("StageGroveTree_%d"), TreeCounter++),
				FVector(TreeXY.X, TreeXY.Y, GroundZ - 12.f),
				FVector(Scale, Scale, Scale * BiomeRng.FRandRange(0.95f, 1.12f)),
				FRotator(Pitch, Yaw, Roll),
				MeshTree,
				TEXT("/Engine/BasicShapes/Cone.Cone"),
				FLinearColor(0.18f, 0.52f, 0.28f, 1.f),
				true);
		}
	}

	// --- 3B. 18 Varied Island Rocks & Cliff Outcrops (well clear of PlayerStart: R >= 1400) ---
	const TArray<FVector2D> RockPositions = {
		FVector2D(1580.f,  1120.f),
		FVector2D(2350.f,  2350.f),
		FVector2D(1100.f,  2650.f),
		FVector2D(-520.f,  2480.f),
		FVector2D(-1750.f, 1650.f),
		FVector2D(-2700.f, 2150.f),
		FVector2D(-3550.f,  350.f),
		FVector2D(-2250.f,  320.f),
		FVector2D(-3400.f, -850.f),
		FVector2D(-2200.f, -1550.f),
		FVector2D(-1380.f, -1620.f),
		FVector2D(-620.f,  -2680.f),
		FVector2D( 920.f,  -2250.f),
		FVector2D(1850.f,  -2650.f),
		FVector2D(1520.f,  -1220.f),
		FVector2D(3250.f,  -1180.f),
		FVector2D(3480.f,   960.f),
		FVector2D(3620.f,  -320.f)
	};

	for (int32 i = 0; i < RockPositions.Num(); ++i)
	{
		const FVector2D& RockXY = RockPositions[i];
		const float GroundZ = SampleGroundZ(RockXY, 0.f);
		if (GroundZ < -340.f) continue;

		const float BaseScale = BiomeRng.FRandRange(1.05f, 1.85f);
		const FVector RockScale(
			BaseScale * BiomeRng.FRandRange(0.92f, 1.18f),
			BaseScale * BiomeRng.FRandRange(0.90f, 1.15f),
			BaseScale * BiomeRng.FRandRange(0.85f, 1.12f));

		AddStylizedProp(
			*FString::Printf(TEXT("StageBoulder_%d"), i),
			FVector(RockXY.X, RockXY.Y, GroundZ - 20.f),
			RockScale,
			FRotator(BiomeRng.FRandRange(-4.f, 4.f), BiomeRng.FRandRange(0.f, 360.f), BiomeRng.FRandRange(-4.f, 4.f)),
			MeshRock,
			TEXT("/Engine/BasicShapes/Sphere.Sphere"),
			FLinearColor(0.28f, 0.31f, 0.36f, 1.f),
			true);
	}

	// --- 3C. 9 Ancient Ruin Pillars Framing Pathways & Landmarks ---
	struct FRuinPlacement
	{
		FVector2D XY;
		float ScaleXY;
		float ScaleZ;
		float Yaw;
		bool bHasCrystal;
	};

	const TArray<FRuinPlacement> RuinPillars = {
		// Flanking the Boss Portal ceremonial approach
		{ FVector2D(1950.f,  460.f), 1.30f, 1.50f,  195.f, true  },
		{ FVector2D(1950.f, -460.f), 1.30f, 1.50f,  165.f, true  },
		// North hilltop landmark pair
		{ FVector2D( -260.f, 2050.f), 1.45f, 1.65f,  15.f, true  },
		{ FVector2D(  260.f, 2120.f), 1.18f, 1.25f, 340.f, false },
		// West ancient sanctuary vista
		{ FVector2D(-2100.f,  980.f), 1.35f, 1.45f,  42.f, false },
		{ FVector2D(-2150.f, -920.f), 1.25f, 1.30f, 130.f, false },
		// South ridge landmarks
		{ FVector2D( -240.f, -2080.f), 1.40f, 1.58f, 200.f, false },
		{ FVector2D( 1380.f, -1580.f), 1.15f, 1.22f, 305.f, false },
		// Northeast overlook ruin
		{ FVector2D( 1360.f,  1680.f), 1.20f, 1.35f,  68.f, false }
	};

	for (int32 i = 0; i < RuinPillars.Num(); ++i)
	{
		const FRuinPlacement& RP = RuinPillars[i];
		const float GroundZ = SampleGroundZ(RP.XY, 0.f);
		if (GroundZ < -320.f) continue;

		const FVector BasePos(RP.XY.X, RP.XY.Y, GroundZ - 12.f);
		AddStylizedProp(
			*FString::Printf(TEXT("StageRuinPillar_%d"), i),
			BasePos,
			FVector(RP.ScaleXY, RP.ScaleXY, RP.ScaleZ),
			FRotator(0.f, RP.Yaw, 0.f),
			MeshPillar,
			TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
			FLinearColor(0.32f, 0.34f, 0.40f, 1.f),
			true);

		if (RP.bHasCrystal)
		{
			const float CrystalZ = 308.f * RP.ScaleZ + 48.f;
			AddWorldBlock(
				*FString::Printf(TEXT("StageCrystal_%d"), i),
				BasePos + FVector(0.f, 0.f, CrystalZ),
				FVector(0.55f, 0.55f, 1.25f),
				FRotator(0.f, RP.Yaw, 0.f),
				FLinearColor(0.22f, 0.88f, 1.0f, 1.f),
				true,
				TEXT("/Engine/BasicShapes/Cone.Cone"));
		}
	}

	// --- 3D. 42 Stylized Grass & Wildflower Tufts (NoCollision, dotting rolling hills) ---
	int32 GrassPlaced = 0;
	for (int32 Attempt = 0; Attempt < 64 && GrassPlaced < 42; ++Attempt)
	{
		// Golden-angle spiral distribution for natural, even meadow coverage
		const float Frac = (Attempt + 0.5f) / 48.f;
		const float Angle = Attempt * 2.399963f + BiomeRng.FRandRange(-0.18f, 0.18f);
		const float Radius = FMath::Lerp(920.f, 3850.f, FMath::Sqrt(FMath::Clamp(Frac, 0.f, 1.f))) + BiomeRng.FRandRange(-120.f, 120.f);
		const FVector2D GrassXY(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);

		if (GrassXY.Size() < 860.f) continue;

		const float GroundZ = SampleGroundZ(GrassXY, 0.f);
		if (GroundZ < -260.f) continue;

		const float GrassScale = BiomeRng.FRandRange(0.92f, 1.48f);
		UStaticMeshComponent* GrassComp = AddStylizedProp(
			*FString::Printf(TEXT("StageGrassClump_%d"), GrassPlaced++),
			FVector(GrassXY.X, GrassXY.Y, GroundZ - 4.f),
			FVector(GrassScale, GrassScale, GrassScale * BiomeRng.FRandRange(0.90f, 1.18f)),
			FRotator(BiomeRng.FRandRange(-3.f, 3.f), BiomeRng.FRandRange(0.f, 360.f), BiomeRng.FRandRange(-3.f, 3.f)),
			MeshGrassClump,
			TEXT("/Engine/BasicShapes/Cone.Cone"),
			FLinearColor(0.24f, 0.62f, 0.28f, 1.f),
			false);
		if (GrassComp)
		{
			GrassComp->SetCastShadow(false);
		}
	}

	// =========================================================================
	// 4. BOSS ARENA RIM ARCHITECTURE + INVISIBLE CONTAINMENT RING
	// =========================================================================
	for (int32 i = 0; i < 16; ++i)
	{
		const float Angle = (2.f * PI / 16.f) * i;
		const float YawDeg = FMath::RadiansToDegrees(Angle) + 180.f;
		const float R = 2160.f;
		const FVector2D RimXY(
			BossArenaCenter.X + FMath::Cos(Angle) * R,
			BossArenaCenter.Y + FMath::Sin(Angle) * R);
		const float RimZ = SampleGroundZ(RimXY, BossFloorTopZ);
		const FVector RimPos(RimXY.X, RimXY.Y, RimZ - 14.f);

		if (i % 2 == 0)
		{
			AddStylizedProp(
				*FString::Printf(TEXT("BossRimPillar_%d"), i),
				RimPos,
				FVector(1.75f, 1.75f, 2.05f),
				FRotator(0.f, YawDeg, 0.f),
				MeshPillar,
				TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
				FLinearColor(0.16f, 0.14f, 0.28f, 1.f),
				true);

			AddWorldBlock(
				*FString::Printf(TEXT("BossRimCrystal_%d"), i),
				RimPos + FVector(0.f, 0.f, 308.f * 2.05f + 55.f),
				FVector(0.70f, 0.70f, 1.55f),
				FRotator(0.f, YawDeg, 0.f),
				(i % 4 == 0) ? FLinearColor(0.25f, 0.90f, 1.0f, 1.f) : FLinearColor(0.76f, 0.28f, 1.0f, 1.f),
				true,
				TEXT("/Engine/BasicShapes/Cone.Cone"));
		}
		else
		{
			AddStylizedProp(
				*FString::Printf(TEXT("BossRimRock_%d"), i),
				RimPos,
				FVector(2.25f, 2.05f, 2.40f),
				FRotator(0.f, YawDeg + 90.f, 0.f),
				MeshRock,
				TEXT("/Engine/BasicShapes/Sphere.Sphere"),
				FLinearColor(0.14f, 0.13f, 0.24f, 1.f),
				true);
		}

		// Invisible containment ring behind rim so players & boss stay inside Boss Arena
		const float BlockerR = 2280.f;
		const FVector BlockerPos(
			BossArenaCenter.X + FMath::Cos(Angle) * BlockerR,
			BossArenaCenter.Y + FMath::Sin(Angle) * BlockerR,
			BossFloorTopZ + 300.f);
		AddInvisibleBlocker(
			*FString::Printf(TEXT("BossWallCollision_%d"), i),
			BlockerPos,
			FVector(1.2f, 9.6f, 6.2f),
			FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f));
	}

	// =========================================================================
	// 5. SPAWN BOSS ARENA PYLONS, PORTALS & HUB STATIONS (Authority only, Terrain-Snapped)
	// =========================================================================
	if (HasAuthority())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// Stage Boss Portal (scenic overlook east of center plaza, snapped to terrain)
		const FVector2D StagePortalXY(2450.f, 0.f);
		const float StagePortalZ = SampleGroundZ(StagePortalXY, 0.f);
		StageBossPortal = GetWorld()->SpawnActor<ADuckBossPortal>(
			FVector(StagePortalXY.X, StagePortalXY.Y, StagePortalZ),
			FRotator(0.f, 180.f, 0.f),
			Params);
		if (StageBossPortal)
		{
			StageBossPortal->PortalMode = EDuckPortalMode::EnterBossArena;
			StageBossPortal->SetPortalActive(true);
		}

		// Next Stage Portal inside Boss Arena (inactive until Prism Warden is defeated)
		const FVector2D NextPortalXY(BossArenaCenter.X + 1450.f, BossArenaCenter.Y);
		const float NextPortalZ = SampleGroundZ(NextPortalXY, BossFloorTopZ);
		NextStagePortal = GetWorld()->SpawnActor<ADuckBossPortal>(
			FVector(NextPortalXY.X, NextPortalXY.Y, NextPortalZ),
			FRotator(0.f, 180.f, 0.f),
			Params);
		if (NextStagePortal)
		{
			NextStagePortal->PortalMode = EDuckPortalMode::AdvanceNextStage;
			NextStagePortal->SetPortalActive(false);
		}

		// 3 Destructible Resonance Pylons in Boss Arena (terrain-snapped)
		BossPylons.Empty();
		for (int32 i = 0; i < 3; ++i)
		{
			const float Angle = (2.f * PI / 3.f) * i + PI / 6.f;
			const FVector2D PylonXY(
				BossArenaCenter.X + FMath::Cos(Angle) * 1250.f,
				BossArenaCenter.Y + FMath::Sin(Angle) * 1250.f);
			const float PylonZ = SampleGroundZ(PylonXY, BossFloorTopZ);
			if (ADuckBossPylon* Pylon = GetWorld()->SpawnActor<ADuckBossPylon>(FVector(PylonXY.X, PylonXY.Y, PylonZ), FRotator::ZeroRotator, Params))
			{
				BossPylons.Add(Pylon);
			}
		}

		// Stage Hub Crafting / Upgrade Stations around central plaza (terrain-snapped)
		auto SpawnStationAt = [&](const FVector2D& XY, EDuckStationAction Action)
		{
			const float Z = SampleGroundZ(XY, 0.f);
			if (ADuckCraftingStation* Station = GetWorld()->SpawnActor<ADuckCraftingStation>(FVector(XY.X, XY.Y, Z), FRotator::ZeroRotator, Params))
			{
				Station->StationAction = Action;
			}
		};
		SpawnStationAt(FVector2D(-480.f, -380.f), EDuckStationAction::UpgradeWeapon);
		SpawnStationAt(FVector2D(-480.f,  380.f), EDuckStationAction::CraftHealthPotion);
		SpawnStationAt(FVector2D(-700.f,    0.f), EDuckStationAction::ForgeRandomRelic);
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

	// Spawn 6 Loot Chests (2 Rare Rift Vaults + 4 Standard Chests) snapped to terrain hills
	const int32 BaseCost = 30 + (StageIndex - 1) * 20;
	for (int32 i = 0; i < 6; ++i)
	{
		const float Angle = (2.f * PI / 6.f) * i + FMath::FRandRange(-0.2f, 0.2f);
		const float Dist = FMath::FRandRange(1200.f, 2650.f);
		const FVector2D ChestXY(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist);
		const float ChestZ = SampleGroundZ(ChestXY, 0.f);

		if (ADuckLootChest* Chest = GetWorld()->SpawnActor<ADuckLootChest>(
			FVector(ChestXY.X, ChestXY.Y, ChestZ),
			FRotator(0.f, FMath::RadiansToDegrees(Angle) + 180.f, 0.f),
			Params))
		{
			const bool bRare = (i == 1 || i == 4);
			Chest->bGuaranteedRareOrBetter = bRare;
			Chest->GoldCost = bRare ? BaseCost * 2 : BaseCost;
			DynamicStageActors.Add(Chest);
		}
	}

	// Spawn 2 Risk/Reward Challenge Shrines snapped to terrain hills
	const TArray<FVector2D> ShrineLocs = { FVector2D(920.f, 1680.f), FVector2D(-1580.f, -1520.f) };
	for (const FVector2D& XY : ShrineLocs)
	{
		const float ShrineZ = SampleGroundZ(XY, 0.f);
		if (ADuckRiskShrine* Shrine = GetWorld()->SpawnActor<ADuckRiskShrine>(FVector(XY.X, XY.Y, ShrineZ), FRotator::ZeroRotator, Params))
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
				const FVector2D RelicXY(360.f, 0.f);
				const float RelicZ = SampleGroundZ(RelicXY, 0.f);
				if (ADuckLootPickup* FreeRelic = GetWorld()->SpawnActor<ADuckLootPickup>(FVector(RelicXY.X, RelicXY.Y, RelicZ), FRotator::ZeroRotator, Params))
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
