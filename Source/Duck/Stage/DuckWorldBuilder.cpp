#include "Stage/DuckWorldBuilder.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckBossPylon.h"
#include "World/DuckLootChest.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckRiskShrine.h"
#include "World/DuckLootPickup.h"
#include "Core/DuckContentRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/PlayerStart.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"
#include "Engine/OverlapResult.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

namespace DuckStageLandmarks
{
	// 8 Sculpted Landmark Clearings (EXACT match to Blender SM_StageTerrain, in UU = meters * 100)
	static const FVector2D Clearings[8] = {
		FVector2D(-5800.f, -4800.f), // 0: Bamboo Hollow
		FVector2D(-1600.f,  1000.f), // 1: Sunken Temple Courtyard
		FVector2D(  800.f,  7400.f), // 2: Mist-Crag Overlook
		FVector2D( 6400.f,  5000.f), // 3: Broken Pagoda Terrace
		FVector2D( 7800.f, -1600.f), // 4: Obsidian Ridge
		FVector2D(-1400.f, -7600.f), // 5: Weeping Cliff Shrine
		FVector2D(-6800.f,  4600.f), // 6: Highland Sanctuary
		FVector2D( 5000.f, -6600.f)  // 7: Basalt Cove Flats
	};
	static constexpr int32 NumClearings = 8;
}

ADuckWorldBuilder::ADuckWorldBuilder()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	TreesISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("TreesISM"));
	TreesISM->SetupAttachment(Root);
	TreesISM->SetCollisionObjectType(ECC_WorldStatic);
	TreesISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	TreesISM->SetCollisionResponseToAllChannels(ECR_Block);
	TreesISM->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	RocksISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RocksISM"));
	RocksISM->SetupAttachment(Root);
	RocksISM->SetCollisionObjectType(ECC_WorldStatic);
	RocksISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	RocksISM->SetCollisionResponseToAllChannels(ECR_Block);

	PillarsISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("PillarsISM"));
	PillarsISM->SetupAttachment(Root);
	PillarsISM->SetCollisionObjectType(ECC_WorldStatic);
	PillarsISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PillarsISM->SetCollisionResponseToAllChannels(ECR_Block);
	PillarsISM->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	GrassISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GrassISM"));
	GrassISM->SetupAttachment(Root);
	GrassISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GrassISM->SetCastShadow(false);
}

void ADuckWorldBuilder::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckWorldBuilder, StageSpawnCenter);
	DOREPLIFETIME(ADuckWorldBuilder, StageLayoutSeed);
}

void ADuckWorldBuilder::BeginPlay()
{
	Super::BeginPlay();
	BuildWorldIfNeeded();

	if (!HasAuthority() && StageLayoutSeed != 0)
	{
		FVector2D DummySpawn, DummyPortal;
		FRotator DummyPortalRot;
		int32 DummySpawnIdx = 0, DummyPortalIdx = 0;
		FRandomStream DummyRng;
		RebuildFoliageFromSeed(StageLayoutSeed, DummySpawn, DummyPortal, DummyPortalRot, DummySpawnIdx, DummyPortalIdx, DummyRng);
	}
}

void ADuckWorldBuilder::OnRep_StageLayoutSeed()
{
	BuildWorldIfNeeded();
	if (StageLayoutSeed != 0)
	{
		FVector2D DummySpawn, DummyPortal;
		FRotator DummyPortalRot;
		int32 DummySpawnIdx = 0, DummyPortalIdx = 0;
		FRandomStream DummyRng;
		RebuildFoliageFromSeed(StageLayoutSeed, DummySpawn, DummyPortal, DummyPortalRot, DummySpawnIdx, DummyPortalIdx, DummyRng);
	}
}

float ADuckWorldBuilder::SampleGroundZ(const FVector2D& XY, float FallbackZ) const
{
	if (!GetWorld())
	{
		return FallbackZ;
	}

	const FVector TraceStart(XY.X, XY.Y, FallbackZ + 3800.f);
	const FVector TraceEnd(XY.X, XY.Y, FallbackZ - 1800.f);

	// Only the terrain this actor built counts as ground: not scattered trees/rocks/pillars, chests, or the portal
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DuckSampleGroundZ), true);
	QueryParams.AddIgnoredComponent(TreesISM.Get());
	QueryParams.AddIgnoredComponent(RocksISM.Get());
	QueryParams.AddIgnoredComponent(PillarsISM.Get());

	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, TraceStart, TraceEnd, FCollisionObjectQueryParams(ECC_WorldStatic), QueryParams);
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor() == this)
		{
			return Hit.ImpactPoint.Z;
		}
	}
	return FallbackZ;
}

FVector ADuckWorldBuilder::GetIslandEntryPoint(const FVector& Loc) const
{
	return IsNearBossArena(Loc) ? BossArenaCenter + FVector(-1150.f, 0.f, 40.f) : StageSpawnCenter;
}

bool ADuckWorldBuilder::IsSafeStandingSpot(const FVector& FeetLoc) const
{
	constexpr float ArenaFloorRadius = 2050.f;
	if (FeetLoc.Z < MinLandZ || (IsNearBossArena(FeetLoc) && FVector::Dist2D(FeetLoc, BossArenaCenter) > ArenaFloorRadius))
	{
		return false;
	}

	// Keep a few steps away from any drop
	constexpr int32 NumProbes = 8;
	constexpr float ProbeRadius = 300.f;
	constexpr float MaxDrop = 200.f;
	for (int32 i = 0; i < NumProbes; ++i)
	{
		const FVector Probe = FeetLoc + FRotator(0.f, i * 360.f / NumProbes, 0.f).Vector() * ProbeRadius;
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(
			Hit,
			Probe + FVector(0.f, 0.f, MaxDrop),
			Probe - FVector(0.f, 0.f, MaxDrop),
			FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			return false;
		}
	}
	return true;
}

bool ADuckWorldBuilder::IsClearOfFoliage(const FVector& GroundLoc, float Radius) const
{
	// Simple shapes catch the inside of boulders; the visible meshes catch roots, which have no walking collision
	for (const bool bTraceComplex : { false, true })
	{
		TArray<FOverlapResult> Overlaps;
		GetWorld()->OverlapMultiByObjectType(
			Overlaps,
			GroundLoc + FVector(0.f, 0.f, Radius),
			FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic),
			FCollisionShape::MakeSphere(Radius),
			FCollisionQueryParams(SCENE_QUERY_STAT(DuckClearOfFoliage), bTraceComplex));

		for (const FOverlapResult& Overlap : Overlaps)
		{
			const UPrimitiveComponent* Comp = Overlap.GetComponent();
			if (Comp && (Comp == TreesISM || Comp == RocksISM || Comp == PillarsISM))
			{
				return false;
			}
		}
	}
	return true;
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

	Comp->SetNetAddressable();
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

	Comp->SetNetAddressable();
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

		Comp->SetNetAddressable();
		Comp->RegisterComponent();
		Comp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
		Comp->SetWorldLocationAndRotation(WorldLoc, Rot);
		Comp->SetWorldScale3D(Scale);

		// Preserve all imported Blender multi-material slots (do NOT overwrite slot 0!)
		return Comp;
	}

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

	Comp->SetNetAddressable();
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

void ADuckWorldBuilder::ConfigureBiomeISMs()
{
	if (TreesISM && !TreesISM->GetStaticMesh())
	{
		UStaticMesh* TreeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_StylizedTree.SM_StylizedTree"));
		if (!TreeMesh) TreeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		if (TreeMesh) TreesISM->SetStaticMesh(TreeMesh);
	}
	if (RocksISM && !RocksISM->GetStaticMesh())
	{
		UStaticMesh* RockMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock"));
		if (!RockMesh) RockMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		if (RockMesh) RocksISM->SetStaticMesh(RockMesh);
	}
	if (PillarsISM && !PillarsISM->GetStaticMesh())
	{
		UStaticMesh* PillarMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"));
		if (!PillarMesh) PillarMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		if (PillarMesh) PillarsISM->SetStaticMesh(PillarMesh);
	}
	if (GrassISM && !GrassISM->GetStaticMesh())
	{
		UStaticMesh* GrassMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_GrassClump.SM_GrassClump"));
		if (!GrassMesh) GrassMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		if (GrassMesh) GrassISM->SetStaticMesh(GrassMesh);
		GrassISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GrassISM->SetCastShadow(false);
	}
}

void ADuckWorldBuilder::BuildWorldIfNeeded()
{
	if (bGeometryBuilt) return;
	bGeometryBuilt = true;

	static constexpr const TCHAR* MeshStageTerrain   = TEXT("/Game/Duck/Meshes/SM_StageTerrain.SM_StageTerrain");
	static constexpr const TCHAR* MeshBossTerrain    = TEXT("/Game/Duck/Meshes/SM_BossTerrain.SM_BossTerrain");
	static constexpr const TCHAR* MeshDistantIslands = TEXT("/Game/Duck/Meshes/SM_DistantIslands.SM_DistantIslands");
	static constexpr const TCHAR* MeshRock           = TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock");
	static constexpr const TCHAR* MeshPillar         = TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar");

#if WITH_EDITOR
	// The editor builds meshes in the background on first use, and they have no collision until that finishes.
	// Wait for the solid ones, otherwise SampleGroundZ misses the terrain and everyone spawns under the map.
	TArray<UStaticMesh*> SolidMeshes;
	for (const TCHAR* Path : { MeshStageTerrain, MeshBossTerrain, MeshRock, MeshPillar, TEXT("/Game/Duck/Meshes/SM_StylizedTree.SM_StylizedTree") })
	{
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path))
		{
			SolidMeshes.Add(Mesh);
		}
	}
	FStaticMeshCompilingManager::Get().FinishCompilation(SolidMeshes);
#endif

	// =========================================================================
	// 1. SCULPTED 2.25x OPEN-WORLD STAGE ISLAND + OCEAN + HORIZON MOUNTAINS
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
			// Players stand on it: without a stable net name, clients cannot resolve their movement base and drop corrections
			TerrainComp->SetNetAddressable();
			TerrainComp->RegisterComponent();
			TerrainComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			TerrainComp->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
			TerrainComp->SetWorldScale3D(FVector::OneVector);
			bHasStageTerrainMesh = true;
		}
	}

	if (!bHasStageTerrainMesh)
	{
		AddGroundSurface(
			TEXT("StageFloorMain"),
			FVector(0.f, 0.f, -50.f),
			FVector(216.f, 216.f, 1.f),
			FRotator::ZeroRotator,
			FLinearColor(0.18f, 0.44f, 0.27f, 1.f),
			FLinearColor(0.10f, 0.28f, 0.20f, 1.f));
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
			StageHorizon->SetWorldLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
			StageHorizon->SetWorldScale3D(FVector::OneVector);
		}
	}

	// Vast stylized Ocean Water Plane spanning Stage 1, Boss Arena (X = 42000), and Horizon
	if (UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		if (UStaticMeshComponent* OceanComp = NewObject<UStaticMeshComponent>(this, TEXT("StylizedOceanPlane")))
		{
			OceanComp->SetStaticMesh(PlaneMesh);
			OceanComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			OceanComp->SetCastShadow(false);
			OceanComp->RegisterComponent();
			OceanComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			OceanComp->SetWorldLocationAndRotation(FVector(21000.f, 0.f, -520.f), FRotator::ZeroRotator);
			OceanComp->SetWorldScale3D(FVector(2600.f, 2600.f, 1.f));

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
	// 2. DEDICATED BOSS ARENA ISLAND (Sculpted Obsidian Sanctum at X = 42000)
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
			BossTerrainComp->SetNetAddressable();
			BossTerrainComp->RegisterComponent();
			BossTerrainComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			BossTerrainComp->SetWorldLocationAndRotation(BossArenaCenter + FVector(0.f, 0.f, -140.f), FRotator::ZeroRotator);
			BossTerrainComp->SetWorldScale3D(FVector::OneVector);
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

	// =========================================================================
	// 3. BOSS ARENA RIM ARCHITECTURE + INVISIBLE CONTAINMENT RING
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

	ConfigureBiomeISMs();

	// =========================================================================
	// 4. AUTHORITY: BOSS ARENA ACTORS + CLEANUP ANY LEVEL-PLACED FORGE ANVILS
	// =========================================================================
	if (HasAuthority())
	{
		// Destroy any level-placed Forge Anvils (ADuckCraftingStation)
		TArray<ADuckCraftingStation*> StationsToDestroy;
		for (TActorIterator<ADuckCraftingStation> It(GetWorld()); It; ++It)
		{
			if (*It) StationsToDestroy.Add(*It);
		}
		for (ADuckCraftingStation* Station : StationsToDestroy)
		{
			Station->Destroy();
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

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

		// Ensure PIE always initializes a fresh unique seeded layout if none set yet
		if (StageLayoutSeed == 0)
		{
			const uint32 RawSeed = static_cast<uint32>(FPlatformTime::Cycles()) ^ (static_cast<uint32>(FMath::Rand()) << 7) ^ 2654435761u;
			const int32 InitialSeed = (RawSeed == 0) ? 1337 : static_cast<int32>(RawSeed & 0x7FFFFFFFu);
			GenerateStageLayout(1, InitialSeed);
		}
	}
}

void ADuckWorldBuilder::RebuildFoliageFromSeed(
	int32 Seed,
	FVector2D& OutSpawnXY,
	FVector2D& OutPortalXY,
	FRotator& OutPortalRot,
	int32& OutSpawnLandmarkIdx,
	int32& OutPortalLandmarkIdx,
	FRandomStream& OutRng)
{
	ConfigureBiomeISMs();

	OutRng.Initialize(Seed);

	// 1. Unique Player Spawn Landmark + Jitter
	OutSpawnLandmarkIdx = OutRng.RandRange(0, DuckStageLandmarks::NumClearings - 1);
	const FVector2D SpawnJitter(OutRng.FRandRange(-220.f, 220.f), OutRng.FRandRange(-220.f, 220.f));
	OutSpawnXY = DuckStageLandmarks::Clearings[OutSpawnLandmarkIdx] + SpawnJitter;

	// 2. Unique Distant Boss Portal (Teleporter): Dist2D >= 9500 uu (fallback: max-distance landmark)
	TArray<int32> DistantCandidates;
	int32 FurthestIdx = (OutSpawnLandmarkIdx + 4) % DuckStageLandmarks::NumClearings;
	float FurthestDist = -1.f;
	for (int32 i = 0; i < DuckStageLandmarks::NumClearings; ++i)
	{
		if (i == OutSpawnLandmarkIdx) continue;
		const float Dist = FVector2D::Distance(DuckStageLandmarks::Clearings[i], OutSpawnXY);
		if (Dist > FurthestDist)
		{
			FurthestDist = Dist;
			FurthestIdx = i;
		}
		if (Dist >= 9500.f)
		{
			DistantCandidates.Add(i);
		}
	}

	OutPortalLandmarkIdx = (DistantCandidates.Num() > 0)
		? DistantCandidates[OutRng.RandRange(0, DistantCandidates.Num() - 1)]
		: FurthestIdx;
	OutPortalXY = DuckStageLandmarks::Clearings[OutPortalLandmarkIdx];

	const float PortalGroundZ = SampleGroundZ(OutPortalXY, 0.f);
	const FVector PortalPos(OutPortalXY.X, OutPortalXY.Y, PortalGroundZ);
	const FVector PortalToCenter = (FVector(0.f, 0.f, PortalGroundZ) - PortalPos).GetSafeNormal2D();
	OutPortalRot = PortalToCenter.IsNearlyZero() ? FRotator(0.f, 180.f, 0.f) : PortalToCenter.Rotation();

	// 3. Clear & Scatter Instanced Biome Foliage (Deterministic across Server & Clients!)
	if (TreesISM) TreesISM->ClearInstances();
	if (RocksISM) RocksISM->ClearInstances();
	if (PillarsISM) PillarsISM->ClearInstances();
	if (GrassISM) GrassISM->ClearInstances();

	auto IsValidScatterXY = [&](const FVector2D& XY, float& OutGroundZ) -> bool
	{
		if (XY.Size() > 9300.f) return false;
		if (FVector2D::Distance(XY, OutSpawnXY) < 950.f) return false;
		if (FVector2D::Distance(XY, OutPortalXY) < 1100.f) return false;
		OutGroundZ = SampleGroundZ(XY, -500.f);
		return (OutGroundZ >= -220.f);
	};

	// --- 3A. Two Guardian Monoliths flanking the Boss Portal (±460 uu lateral, 320 uu forward) ---
	if (PillarsISM)
	{
		const FVector PortalForward = OutPortalRot.Vector().GetSafeNormal2D();
		const FVector PortalRight = FVector::CrossProduct(FVector::UpVector, PortalForward).GetSafeNormal2D();
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const FVector MonolithWorld = PortalPos + PortalForward * 320.f + PortalRight * (460.f * Side);
			const float MonolithZ = SampleGroundZ(FVector2D(MonolithWorld.X, MonolithWorld.Y), PortalGroundZ);
			const FTransform MonolithXform(
				FRotator(0.f, OutPortalRot.Yaw + (Side > 0 ? 15.f : -15.f), 0.f),
				FVector(MonolithWorld.X, MonolithWorld.Y, MonolithZ - 14.f),
				FVector(1.38f, 1.38f, 1.62f));
			PillarsISM->AddInstance(MonolithXform, true);
		}
	}

	// --- 3B. 85-110 Stylized Trees in Clustered Groves (Scale 0.9 - 1.75) ---
	if (TreesISM)
	{
		const int32 TargetTrees = OutRng.RandRange(88, 108);
		int32 PlacedTrees = 0;
		const int32 NumGroves = 28;
		for (int32 g = 0; g < NumGroves && PlacedTrees < TargetTrees; ++g)
		{
			const float GroveAngle = (2.f * PI / NumGroves) * g + OutRng.FRandRange(-0.22f, 0.22f);
			const float GroveRadius = FMath::Lerp(1450.f, 8750.f, FMath::Sqrt(OutRng.FRandRange(0.06f, 0.98f)));
			const FVector2D GroveCenter(FMath::Cos(GroveAngle) * GroveRadius, FMath::Sin(GroveAngle) * GroveRadius);

			const int32 TreesInGrove = OutRng.RandRange(3, 5);
			for (int32 t = 0; t < TreesInGrove && PlacedTrees < TargetTrees; ++t)
			{
				const float LocalAngle = OutRng.FRandRange(0.f, 2.f * PI);
				const float LocalDist = (t == 0) ? OutRng.FRandRange(30.f, 140.f) : OutRng.FRandRange(220.f, 620.f);
				const FVector2D TreeXY = GroveCenter + FVector2D(FMath::Cos(LocalAngle) * LocalDist, FMath::Sin(LocalAngle) * LocalDist);

				float GroundZ = 0.f;
				if (!IsValidScatterXY(TreeXY, GroundZ)) continue;

				const float Scale = OutRng.FRandRange(0.90f, 1.75f);
				const FTransform TreeXform(
					FRotator(OutRng.FRandRange(-3.f, 3.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-3.f, 3.f)),
					FVector(TreeXY.X, TreeXY.Y, GroundZ - 16.f),
					FVector(Scale, Scale, Scale * OutRng.FRandRange(0.92f, 1.14f)));
				TreesISM->AddInstance(TreeXform, true);
				PlacedTrees++;
			}
		}

		// Top up if grove rejection left us short of 85
		for (int32 Attempt = 0; Attempt < 160 && PlacedTrees < TargetTrees; ++Attempt)
		{
			const float Angle = OutRng.FRandRange(0.f, 2.f * PI);
			const float Radius = FMath::Lerp(1200.f, 8900.f, FMath::Sqrt(OutRng.FRand()));
			const FVector2D TreeXY(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);
			float GroundZ = 0.f;
			if (!IsValidScatterXY(TreeXY, GroundZ)) continue;

			const float Scale = OutRng.FRandRange(0.90f, 1.75f);
			TreesISM->AddInstance(FTransform(
				FRotator(OutRng.FRandRange(-3.f, 3.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-3.f, 3.f)),
				FVector(TreeXY.X, TreeXY.Y, GroundZ - 16.f),
				FVector(Scale, Scale, Scale * OutRng.FRandRange(0.92f, 1.14f))), true);
			PlacedTrees++;
		}
	}

	// --- 3C. 55-70 Boulders & Crags (Scale 1.1 - 2.4) ---
	if (RocksISM)
	{
		const int32 TargetRocks = OutRng.RandRange(56, 68);
		int32 PlacedRocks = 0;
		for (int32 Attempt = 0; Attempt < 220 && PlacedRocks < TargetRocks; ++Attempt)
		{
			const float Angle = Attempt * 2.399963f + OutRng.FRandRange(-0.25f, 0.25f);
			const float Radius = FMath::Lerp(1100.f, 9100.f, FMath::Sqrt(OutRng.FRand()));
			const FVector2D RockXY(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);

			float GroundZ = 0.f;
			if (!IsValidScatterXY(RockXY, GroundZ)) continue;

			const float BaseScale = OutRng.FRandRange(1.10f, 2.40f);
			const FVector RockScale(
				BaseScale * OutRng.FRandRange(0.90f, 1.18f),
				BaseScale * OutRng.FRandRange(0.88f, 1.15f),
				BaseScale * OutRng.FRandRange(0.82f, 1.16f));
			RocksISM->AddInstance(FTransform(
				FRotator(OutRng.FRandRange(-6.f, 6.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-6.f, 6.f)),
				FVector(RockXY.X, RockXY.Y, GroundZ - 24.f),
				RockScale), true);
			PlacedRocks++;
		}
	}

	// --- 3D. 18-24 Ancient Ruin Pillars Framing Landmarks & Scenic Paths ---
	if (PillarsISM)
	{
		const int32 TargetPillars = OutRng.RandRange(18, 24);
		int32 PlacedPillars = 0;

		// Frame each non-spawn, non-portal landmark with 2-3 weathered ruin pillars around its perimeter
		for (int32 i = 0; i < DuckStageLandmarks::NumClearings && PlacedPillars < TargetPillars; ++i)
		{
			if (i == OutSpawnLandmarkIdx || i == OutPortalLandmarkIdx) continue;
			const FVector2D& Clearing = DuckStageLandmarks::Clearings[i];
			const int32 PairCount = OutRng.RandRange(2, 3);
			for (int32 p = 0; p < PairCount && PlacedPillars < TargetPillars; ++p)
			{
				const float Angle = OutRng.FRandRange(0.f, 2.f * PI);
				const float OffsetR = OutRng.FRandRange(540.f, 920.f);
				const FVector2D PillarXY = Clearing + FVector2D(FMath::Cos(Angle) * OffsetR, FMath::Sin(Angle) * OffsetR);
				float GroundZ = 0.f;
				if (!IsValidScatterXY(PillarXY, GroundZ)) continue;

				const float ScaleXY = OutRng.FRandRange(1.15f, 1.55f);
				const float ScaleZ = OutRng.FRandRange(1.22f, 1.78f);
				PillarsISM->AddInstance(FTransform(
					FRotator(OutRng.FRandRange(-2.f, 2.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-2.f, 2.f)),
					FVector(PillarXY.X, PillarXY.Y, GroundZ - 14.f),
					FVector(ScaleXY, ScaleXY, ScaleZ)), true);
				PlacedPillars++;
			}
		}

		// Scatter remaining ancient ruins along scenic mid-island ridges
		for (int32 Attempt = 0; Attempt < 80 && PlacedPillars < TargetPillars; ++Attempt)
		{
			const float Angle = OutRng.FRandRange(0.f, 2.f * PI);
			const float Radius = OutRng.FRandRange(1300.f, 8400.f);
			const FVector2D PillarXY(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);
			float GroundZ = 0.f;
			if (!IsValidScatterXY(PillarXY, GroundZ)) continue;

			const float ScaleXY = OutRng.FRandRange(1.12f, 1.48f);
			const float ScaleZ = OutRng.FRandRange(1.20f, 1.65f);
			PillarsISM->AddInstance(FTransform(
				FRotator(0.f, OutRng.FRandRange(0.f, 360.f), 0.f),
				FVector(PillarXY.X, PillarXY.Y, GroundZ - 14.f),
				FVector(ScaleXY, ScaleXY, ScaleZ)), true);
			PlacedPillars++;
		}
	}

	// --- 3E. 340-400 Grass & Fern Clumps (NoCollision, CastShadow = false) ---
	if (GrassISM)
	{
		const int32 TargetGrass = OutRng.RandRange(345, 395);
		int32 PlacedGrass = 0;
		for (int32 Attempt = 0; Attempt < 760 && PlacedGrass < TargetGrass; ++Attempt)
		{
			const float Frac = (Attempt + 0.5f) / 620.f;
			const float Angle = Attempt * 2.399963f + OutRng.FRandRange(-0.20f, 0.20f);
			const float Radius = FMath::Lerp(650.f, 9150.f, FMath::Sqrt(FMath::Clamp(Frac, 0.01f, 1.0f))) + OutRng.FRandRange(-240.f, 240.f);
			const FVector2D GrassXY(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);

			float GroundZ = 0.f;
			if (!IsValidScatterXY(GrassXY, GroundZ)) continue;

			const float GrassScale = OutRng.FRandRange(0.85f, 1.65f);
			GrassISM->AddInstance(FTransform(
				FRotator(OutRng.FRandRange(-5.f, 5.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-5.f, 5.f)),
				FVector(GrassXY.X, GrassXY.Y, GroundZ - 6.f),
				FVector(GrassScale, GrassScale, GrassScale * OutRng.FRandRange(0.88f, 1.22f))), true);
			PlacedGrass++;
		}
	}
}

void ADuckWorldBuilder::GenerateStageLayout(int32 StageIndex, int32 NewSeed)
{
	BuildWorldIfNeeded();

	const int32 CleanSeed = (NewSeed == 0) ? 1337 : FMath::Abs(NewSeed);
	StageLayoutSeed = CleanSeed;

	FVector2D SpawnXY = FVector2D::ZeroVector;
	FVector2D PortalXY = FVector2D(2450.f, 0.f);
	FRotator PortalRot = FRotator(0.f, 180.f, 0.f);
	int32 SpawnLandmarkIdx = 0;
	int32 PortalLandmarkIdx = 4;
	FRandomStream Rng;

	RebuildFoliageFromSeed(CleanSeed, SpawnXY, PortalXY, PortalRot, SpawnLandmarkIdx, PortalLandmarkIdx, Rng);

	// Snap StageSpawnCenter onto terrain
	const float SpawnGroundZ = SampleGroundZ(SpawnXY, 0.f);
	StageSpawnCenter = FVector(SpawnXY.X, SpawnXY.Y, SpawnGroundZ + 115.f);

	if (!HasAuthority())
	{
		return;
	}

	// Ensure no level-placed Forge Anvils survive
	TArray<ADuckCraftingStation*> StationsToDestroy;
	for (TActorIterator<ADuckCraftingStation> It(GetWorld()); It; ++It)
	{
		if (*It) StationsToDestroy.Add(*It);
	}
	for (ADuckCraftingStation* Station : StationsToDestroy)
	{
		Station->Destroy();
	}

	// Orient inward toward island center vista
	const FVector SpawnToCenter = (FVector(0.f, 0.f, SpawnGroundZ) - FVector(SpawnXY.X, SpawnXY.Y, SpawnGroundZ)).GetSafeNormal2D();
	const FRotator SpawnFacingRot = SpawnToCenter.IsNearlyZero() ? FRotator::ZeroRotator : SpawnToCenter.Rotation();

	// Move any APlayerStart to StageSpawnCenter facing inward
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		if (APlayerStart* StartActor = *It)
		{
			if (USceneComponent* Root = StartActor->GetRootComponent())
			{
				Root->SetMobility(EComponentMobility::Movable);
			}
			StartActor->SetActorLocationAndRotation(StageSpawnCenter, SpawnFacingRot);
		}
	}

	// Move or spawn Stage Boss Portal (Teleporter) at distant landmark facing inward
	const float PortalGroundZ = SampleGroundZ(PortalXY, 0.f);
	const FVector PortalPos(PortalXY.X, PortalXY.Y, PortalGroundZ);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	if (!StageBossPortal || !IsValid(StageBossPortal))
	{
		StageBossPortal = GetWorld()->SpawnActor<ADuckBossPortal>(PortalPos, PortalRot, Params);
	}
	else
	{
		StageBossPortal->SetActorLocationAndRotation(PortalPos, PortalRot, false, nullptr, ETeleportType::TeleportPhysics);
	}

	if (StageBossPortal)
	{
		StageBossPortal->PortalMode = EDuckPortalMode::EnterBossArena;
		StageBossPortal->SetPortalActive(true);
	}
	if (NextStagePortal)
	{
		NextStagePortal->SetPortalActive(false);
	}

	// =========================================================================
	// 4. RANDOMIZED INTERACTABLES (10-12 Chests, 3-4 Risk Shrines, 1 Starter Free Relic)
	// =========================================================================
	for (const TWeakObjectPtr<AActor>& WeakActor : DynamicStageActors)
	{
		if (WeakActor.IsValid())
		{
			WeakActor->Destroy();
		}
	}
	DynamicStageActors.Empty();

	// Uncollected loot never carries over. Boss loot is safe until here: only entering the rift or a restart gets us here
	for (TActorIterator<ADuckLootPickup> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}

	TArray<FVector2D> PlacedInteractableXYs;

	auto IsSpotFreeForInteractable = [&](const FVector2D& XY, float MinFromSpawn, float MinFromPortal, float MinSpacing, float& OutZ) -> bool
	{
		if (XY.Size() > 8900.f) return false;
		if (FVector2D::Distance(XY, SpawnXY) < MinFromSpawn) return false;
		if (FVector2D::Distance(XY, PortalXY) < MinFromPortal) return false;
		for (const FVector2D& Used : PlacedInteractableXYs)
		{
			if (FVector2D::Distance(XY, Used) < MinSpacing) return false;
		}
		OutZ = SampleGroundZ(XY, -500.f);
		return (OutZ >= -200.f) && IsClearOfFoliage(FVector(XY.X, XY.Y, OutZ), 130.f);
	};

	// --- 4A. 10-12 Loot Chests (3 Rare Rift Vaults + 7-9 Standard Chests) ---
	const int32 NumChests = Rng.RandRange(10, 12);
	const int32 BaseCost = 30 + (FMath::Max(1, StageIndex) - 1) * 20;
	int32 ChestsPlaced = 0;

	// Place 1 inviting standard chest near spawn (~1050-1550 uu along exploration direction)
	for (int32 Attempt = 0; Attempt < 24 && ChestsPlaced < 1; ++Attempt)
	{
		const float AngleOffset = Rng.FRandRange(-0.95f, 0.95f);
		const FRotator DirRot = SpawnFacingRot + FRotator(0.f, FMath::RadiansToDegrees(AngleOffset), 0.f);
		const FVector Dir = DirRot.Vector();
		const float Dist = Rng.FRandRange(1050.f, 1550.f);
		const FVector2D ChestXY = SpawnXY + FVector2D(Dir.X, Dir.Y) * Dist;
		float ChestZ = 0.f;
		if (!IsSpotFreeForInteractable(ChestXY, 850.f, 1100.f, 900.f, ChestZ)) continue;

		const FRotator FaceSpawn = (FVector(SpawnXY.X, SpawnXY.Y, ChestZ) - FVector(ChestXY.X, ChestXY.Y, ChestZ)).GetSafeNormal2D().Rotation();
		if (ADuckLootChest* Chest = GetWorld()->SpawnActor<ADuckLootChest>(FVector(ChestXY.X, ChestXY.Y, ChestZ), FaceSpawn, Params))
		{
			Chest->bGuaranteedRareOrBetter = false;
			Chest->GoldCost = BaseCost;
			DynamicStageActors.Add(Chest);
			PlacedInteractableXYs.Add(ChestXY);
			ChestsPlaced++;
		}
	}

	// Place chests across landmarks and open hills (first 3 after starter are Rare Rift Vaults)
	int32 RareVaultsPlaced = 0;
	for (int32 Attempt = 0; Attempt < 180 && ChestsPlaced < NumChests; ++Attempt)
	{
		FVector2D ChestXY;
		if (Attempt < DuckStageLandmarks::NumClearings * 2)
		{
			const int32 LmIdx = (Attempt + SpawnLandmarkIdx + 1) % DuckStageLandmarks::NumClearings;
			if (LmIdx == SpawnLandmarkIdx) continue;
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			const float Off = Rng.FRandRange(220.f, 680.f);
			ChestXY = DuckStageLandmarks::Clearings[LmIdx] + FVector2D(FMath::Cos(Ang) * Off, FMath::Sin(Ang) * Off);
		}
		else
		{
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			const float Rad = FMath::Lerp(1100.f, 8600.f, FMath::Sqrt(Rng.FRand()));
			ChestXY = FVector2D(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
		}

		float ChestZ = 0.f;
		if (!IsSpotFreeForInteractable(ChestXY, 1100.f, 1000.f, 1250.f, ChestZ)) continue;

		const bool bRare = (RareVaultsPlaced < 3);
		const FRotator ChestRot(0.f, Rng.FRandRange(0.f, 360.f), 0.f);
		if (ADuckLootChest* Chest = GetWorld()->SpawnActor<ADuckLootChest>(FVector(ChestXY.X, ChestXY.Y, ChestZ), ChestRot, Params))
		{
			Chest->bGuaranteedRareOrBetter = bRare;
			Chest->GoldCost = bRare ? (BaseCost + 20) : BaseCost;
			DynamicStageActors.Add(Chest);
			PlacedInteractableXYs.Add(ChestXY);
			ChestsPlaced++;
			if (bRare) RareVaultsPlaced++;
		}
	}

	// --- 4B. 3-4 Risk Shrines ---
	const int32 NumShrines = Rng.RandRange(3, 4);
	int32 ShrinesPlaced = 0;
	for (int32 Attempt = 0; Attempt < 90 && ShrinesPlaced < NumShrines; ++Attempt)
	{
		FVector2D ShrineXY;
		if (Attempt < DuckStageLandmarks::NumClearings)
		{
			const int32 LmIdx = (Attempt * 2 + SpawnLandmarkIdx + 1) % DuckStageLandmarks::NumClearings;
			if (LmIdx == SpawnLandmarkIdx || LmIdx == PortalLandmarkIdx) continue;
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			ShrineXY = DuckStageLandmarks::Clearings[LmIdx] + FVector2D(FMath::Cos(Ang) * 320.f, FMath::Sin(Ang) * 320.f);
		}
		else
		{
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			const float Rad = Rng.FRandRange(2200.f, 8200.f);
			ShrineXY = FVector2D(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
		}

		float ShrineZ = 0.f;
		if (!IsSpotFreeForInteractable(ShrineXY, 1700.f, 1200.f, 1800.f, ShrineZ)) continue;

		if (ADuckRiskShrine* Shrine = GetWorld()->SpawnActor<ADuckRiskShrine>(FVector(ShrineXY.X, ShrineXY.Y, ShrineZ), FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Params))
		{
			DynamicStageActors.Add(Shrine);
			PlacedInteractableXYs.Add(ShrineXY);
			ShrinesPlaced++;
		}
	}

	// --- 4C. 1 Starter Free Relic placed 420 uu ahead of StageSpawnCenter along inward sightline ---
	if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
	{
		if (UDuckRelicData* StarterRelic = Reg->GetRandomRelic(false))
		{
			const FVector SightlineDir = SpawnFacingRot.Vector().GetSafeNormal2D();
			const FVector2D RelicXY = SpawnXY + FVector2D(SightlineDir.X, SightlineDir.Y) * 420.f;
			const float RelicZ = SampleGroundZ(RelicXY, SpawnGroundZ);
			if (ADuckLootPickup* FreeRelic = GetWorld()->SpawnActor<ADuckLootPickup>(FVector(RelicXY.X, RelicXY.Y, RelicZ + 12.f), FRotator::ZeroRotator, Params))
			{
				FreeRelic->InitAsRelic(StarterRelic);
				FreeRelic->SetLaunchVelocity(FVector(0.f, 0.f, 120.f));
				DynamicStageActors.Add(FreeRelic);
			}
		}
	}
}

void ADuckWorldBuilder::PopulateStageInteractables(int32 StageIndex)
{
	if (!HasAuthority()) return;

	const uint32 RawSeed = static_cast<uint32>(FPlatformTime::Cycles())
		^ (static_cast<uint32>(FMath::Rand()) << 7)
		^ (static_cast<uint32>(FMath::Max(1, StageIndex)) * 2654435761u);
	const int32 FreshSeed = (RawSeed == 0) ? 1337 : static_cast<int32>(RawSeed & 0x7FFFFFFFu);
	GenerateStageLayout(StageIndex, FreshSeed);
}
