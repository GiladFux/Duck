#include "Stage/DuckWorldBuilder.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckBossPylon.h"
#include "World/DuckLootChest.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckRiskShrine.h"
#include "World/DuckLootPickup.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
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
	// 8 Sculpted Landmark Clearings (EXACT 1.8x match to Blender build_wukong_world_assets.py, in UU = meters * 100)
	static const FVector2D Clearings[8] = {
		FVector2D(-10440.f,  -8640.f), // 0: Bamboo Hollow
		FVector2D( -2880.f,   1800.f), // 1: Sunken Temple Courtyard
		FVector2D(  1440.f,  13320.f), // 2: Mist-Crag Overlook
		FVector2D( 11520.f,   9000.f), // 3: Broken Pagoda Terrace
		FVector2D( 14040.f,  -2880.f), // 4: Obsidian Ridge
		FVector2D( -2520.f, -13680.f), // 5: Weeping Cliff Shrine
		FVector2D(-12240.f,   8280.f), // 6: Highland Sanctuary
		FVector2D(  9000.f, -11880.f)  // 7: Basalt Cove Flats
	};
	static constexpr int32 NumClearings = 8;
}

ADuckWorldBuilder::ADuckWorldBuilder()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	auto SetupSolidISM = [&](const TCHAR* CompName, bool bIgnoreCamera) -> UInstancedStaticMeshComponent*
	{
		UInstancedStaticMeshComponent* ISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(CompName);
		ISM->SetupAttachment(Root);
		ISM->SetCollisionObjectType(ECC_WorldStatic);
		ISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		ISM->SetCollisionResponseToAllChannels(ECR_Block);
		if (bIgnoreCamera)
		{
			ISM->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
		return ISM;
	};

	TreesISM = SetupSolidISM(TEXT("TreesISM"), true);
	GoldenTreesISM = SetupSolidISM(TEXT("GoldenTreesISM"), true);
	RocksISM = SetupSolidISM(TEXT("RocksISM"), true);
	PillarsISM = SetupSolidISM(TEXT("PillarsISM"), true);
	RuinsArchISM = SetupSolidISM(TEXT("RuinsArchISM"), true);
	WatchtowersISM = SetupSolidISM(TEXT("WatchtowersISM"), true);
	BraziersISM = SetupSolidISM(TEXT("BraziersISM"), true);
	MonumentsISM = SetupSolidISM(TEXT("MonumentsISM"), true);

	GrassISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("GrassISM"));
	GrassISM->SetupAttachment(Root);
	GrassISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GrassISM->SetCastShadow(false);

	WildflowersISM = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("WildflowersISM"));
	WildflowersISM->SetupAttachment(Root);
	WildflowersISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WildflowersISM->SetCastShadow(false);

	GreatTreeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("GreatTreeMesh"));
	GreatTreeMesh->SetupAttachment(Root);
	GreatTreeMesh->SetCollisionObjectType(ECC_WorldStatic);
	GreatTreeMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	GreatTreeMesh->SetCollisionResponseToAllChannels(ECR_Block);
	GreatTreeMesh->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);

	GreatTreeLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GreatTreeLight"));
	GreatTreeLight->SetupAttachment(Root);
	GreatTreeLight->SetLightColor(FLinearColor(1.0f, 0.78f, 0.35f));
	GreatTreeLight->SetAttenuationRadius(4500.f);
	GreatTreeLight->SetIntensity(65000.f);
	GreatTreeLight->SetCastShadows(false);

	GreatTreeMotes = CreateDefaultSubobject<UNiagaraComponent>(TEXT("GreatTreeMotes"));
	GreatTreeMotes->SetupAttachment(Root);
	GreatTreeMotes->bAutoActivate = false;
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
	if (GetNetMode() != NM_DedicatedServer)
	{
		// Screen-space shafts streak across silhouettes as the camera moves. Let
		// the sun scatter through the volumetric fog once, with a softer penumbra.
		for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
		{
			UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(It->GetLightComponent());
			if (!Sun || !Sun->IsUsedAsAtmosphereSunLight()) continue;
			Sun->SetEnableLightShaftBloom(false);
			Sun->SetEnableLightShaftOcclusion(false);
			Sun->SetVolumetricScatteringIntensity(0.78f);
			Sun->SetLightSourceAngle(1.15f);
		}
		for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
		{
			if (UExponentialHeightFogComponent* Fog = It->GetComponent())
			{
				// Keep the combat space clear and separate the far ridges from the canopy.
				Fog->SetFogDensity(0.0085f);
				Fog->SetStartDistance(2000.f);
				Fog->SetVolumetricFogScatteringDistribution(0.32f);
			}
		}
	}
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
	FVector DummyNormal = FVector::UpVector;
	return SampleGroundZWithNormal(XY, FallbackZ, DummyNormal);
}

float ADuckWorldBuilder::SampleGroundZWithNormal(const FVector2D& XY, float FallbackZ, FVector& OutNormal) const
{
	OutNormal = FVector::UpVector;
	if (!GetWorld())
	{
		return FallbackZ;
	}

	const FVector TraceStart(XY.X, XY.Y, FallbackZ + 5000.f);
	const FVector TraceEnd(XY.X, XY.Y, FallbackZ - 2400.f);

	// Only the terrain this actor built counts as ground: never scattered trees, rocks, pillars, ruins, or grass
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(DuckSampleGroundZ), true);
	QueryParams.AddIgnoredComponent(TreesISM.Get());
	QueryParams.AddIgnoredComponent(GoldenTreesISM.Get());
	QueryParams.AddIgnoredComponent(RocksISM.Get());
	QueryParams.AddIgnoredComponent(PillarsISM.Get());
	QueryParams.AddIgnoredComponent(RuinsArchISM.Get());
	QueryParams.AddIgnoredComponent(WatchtowersISM.Get());
	QueryParams.AddIgnoredComponent(BraziersISM.Get());
	QueryParams.AddIgnoredComponent(MonumentsISM.Get());
	QueryParams.AddIgnoredComponent(GrassISM.Get());
	QueryParams.AddIgnoredComponent(WildflowersISM.Get());
	QueryParams.AddIgnoredComponent(GreatTreeMesh.Get());

	TArray<FHitResult> Hits;
	GetWorld()->LineTraceMultiByObjectType(Hits, TraceStart, TraceEnd, FCollisionObjectQueryParams(ECC_WorldStatic), QueryParams);
	for (const FHitResult& Hit : Hits)
	{
		if (Hit.GetActor() == this)
		{
			OutNormal = Hit.ImpactNormal;
			return Hit.ImpactPoint.Z;
		}
	}
	return FallbackZ;
}

FVector ADuckWorldBuilder::GetIslandEntryPoint(const FVector& Loc) const
{
	return IsNearBossArena(Loc) ? BossArenaCenter + FVector(-1950.f, 0.f, -25.f) : StageSpawnCenter;
}

bool ADuckWorldBuilder::IsSafeStandingSpot(const FVector& FeetLoc) const
{
	constexpr float ArenaFloorRadius = BossFloorRadius - 120.f;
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
			if (Comp && (
				Comp == TreesISM ||
				Comp == GoldenTreesISM ||
				Comp == RocksISM ||
				Comp == PillarsISM ||
				Comp == RuinsArchISM ||
				Comp == WatchtowersISM ||
				Comp == BraziersISM ||
				Comp == MonumentsISM ||
				Comp == GreatTreeMesh))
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
	auto AssignMesh = [](UInstancedStaticMeshComponent* ISM, const TCHAR* PrimaryPath, const TCHAR* FallbackPath)
	{
		if (!ISM || ISM->GetStaticMesh()) return;
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, PrimaryPath);
		if (!Mesh && FallbackPath)
		{
			Mesh = LoadObject<UStaticMesh>(nullptr, FallbackPath);
		}
		if (Mesh)
		{
			ISM->SetStaticMesh(Mesh);
		}
	};

	AssignMesh(TreesISM, TEXT("/Game/Duck/Meshes/SM_StylizedTree.SM_StylizedTree"), TEXT("/Engine/BasicShapes/Cone.Cone"));
	AssignMesh(GoldenTreesISM, TEXT("/Game/Duck/Meshes/SM_GoldenTree.SM_GoldenTree"), TEXT("/Game/Duck/Meshes/SM_StylizedTree.SM_StylizedTree"));
	AssignMesh(RocksISM, TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock"), TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	AssignMesh(PillarsISM, TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	AssignMesh(RuinsArchISM, TEXT("/Game/Duck/Meshes/SM_EldenRuinsArch.SM_EldenRuinsArch"), TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"));
	AssignMesh(WatchtowersISM, TEXT("/Game/Duck/Meshes/SM_EldenWatchtower.SM_EldenWatchtower"), TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"));
	AssignMesh(BraziersISM, TEXT("/Game/Duck/Meshes/SM_GraceBrazier.SM_GraceBrazier"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	AssignMesh(MonumentsISM, TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument"), TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"));
	AssignMesh(GrassISM, TEXT("/Game/Duck/Meshes/SM_GrassClump.SM_GrassClump"), TEXT("/Engine/BasicShapes/Cone.Cone"));
	AssignMesh(WildflowersISM, TEXT("/Game/Duck/Meshes/SM_WildflowerPatch.SM_WildflowerPatch"), TEXT("/Game/Duck/Meshes/SM_GrassClump.SM_GrassClump"));

	// Distant canopy motion is sub-pixel and needlessly invalidates virtual shadow maps.
	if (TreesISM) TreesISM->SetWorldPositionOffsetDisableDistance(13500);
	if (GoldenTreesISM) GoldenTreesISM->SetWorldPositionOffsetDisableDistance(13500);
	if (GrassISM)
	{
		GrassISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GrassISM->SetCastShadow(false);
		GrassISM->SetCullDistances(8000, 10500);
		GrassISM->SetWorldPositionOffsetDisableDistance(6000);
	}
	if (WildflowersISM)
	{
		WildflowersISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WildflowersISM->SetCastShadow(false);
		WildflowersISM->SetCullDistances(11000, 14500);
		WildflowersISM->SetWorldPositionOffsetDisableDistance(7500);
	}

	if (GreatTreeMesh && !GreatTreeMesh->GetStaticMesh())
	{
		UStaticMesh* GreatMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_EldenGreatTree.SM_EldenGreatTree"));
		if (!GreatMesh) GreatMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_GoldenTree.SM_GoldenTree"));
		if (GreatMesh)
		{
			GreatTreeMesh->SetStaticMesh(GreatMesh);
		}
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
	static constexpr const TCHAR* MeshRuinsArch      = TEXT("/Game/Duck/Meshes/SM_EldenRuinsArch.SM_EldenRuinsArch");
	static constexpr const TCHAR* MeshPier = TEXT("/Game/Duck/Meshes/SM_SanctumPier.SM_SanctumPier");
	static constexpr const TCHAR* MeshBrazier        = TEXT("/Game/Duck/Meshes/SM_GraceBrazier.SM_GraceBrazier");

#if WITH_EDITOR
	// The editor builds meshes in the background on first use, and they have no collision until that finishes.
	// Wait for the solid ones, otherwise SampleGroundZ misses the terrain and everyone spawns under the map.
	TArray<UStaticMesh*> SolidMeshes;
	for (const TCHAR* Path : {
		MeshStageTerrain,
		MeshBossTerrain,
		MeshPier,
		MeshRock,
		MeshPillar,
		MeshRuinsArch,
		MeshBrazier,
		TEXT("/Game/Duck/Meshes/SM_StylizedTree.SM_StylizedTree"),
		TEXT("/Game/Duck/Meshes/SM_GoldenTree.SM_GoldenTree"),
		TEXT("/Game/Duck/Meshes/SM_EldenGreatTree.SM_EldenGreatTree"),
		TEXT("/Game/Duck/Meshes/SM_EldenWatchtower.SM_EldenWatchtower"),
		TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument") })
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
			FVector(390.f, 390.f, 1.f),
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

	// Vast stylized Ocean Water Plane spanning Stage 1, Boss Arena (X = 78000), and Horizon
	if (UStaticMesh* PlaneMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")))
	{
		if (UStaticMeshComponent* OceanComp = NewObject<UStaticMeshComponent>(this, TEXT("StylizedOceanPlane")))
		{
			OceanComp->SetStaticMesh(PlaneMesh);
			OceanComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			OceanComp->SetCastShadow(false);
			OceanComp->RegisterComponent();
			OceanComp->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			OceanComp->SetWorldLocationAndRotation(FVector(BossArenaCenter.X * 0.5f, 0.f, -520.f), FRotator::ZeroRotator);
			OceanComp->SetWorldScale3D(FVector(4400.f, 4400.f, 1.f));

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
	// 2. DEDICATED BOSS ARENA ISLAND (Sunken Sanctum)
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
			// The source mesh has a 22 m flat disc. Keep the rune grooves shallow.
			const float FloorScale = BossFloorRadius / 2200.f;
			BossTerrainComp->SetWorldScale3D(FVector(FloorScale, FloorScale, 1.f));
			bHasBossTerrainMesh = true;
		}
	}

	if (!bHasBossTerrainMesh)
	{
		AddGroundSurface(
			TEXT("BossFloorMain"),
			FVector(BossArenaCenter.X, BossArenaCenter.Y, BossFloorTopZ - 50.f),
			FVector(BossFloorRadius / 48.f, BossFloorRadius / 48.f, 1.f),
			FRotator::ZeroRotator,
			FLinearColor(0.11f, 0.09f, 0.19f, 1.f),
			FLinearColor(0.21f, 0.14f, 0.35f, 1.f));
	}

	// Distant 360-degree mountain horizon around Boss Island (scaled to 0.58f so karst ring stays clear of Stage Island!)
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
			BossHorizon->SetWorldScale3D(FVector(0.58f, 0.58f, 0.58f));
		}
	}

	// =========================================================================
	// 3. BOSS ARENA RIM ARCHITECTURE (COHESIVE RUINS & BASALT CRAGS, NO PRIMITIVES)
	// =========================================================================
	const UStaticMesh* BossArchMesh = LoadObject<UStaticMesh>(nullptr, MeshRuinsArch);
	const float BossArchYawOffset = (BossArchMesh && BossArchMesh->GetBoundingBox().GetSize().X > BossArchMesh->GetBoundingBox().GetSize().Y) ? 90.f : 0.f;

	constexpr int32 RimCount = 32;
	for (int32 i = 0; i < RimCount; ++i)
	{
		const float Angle = (2.f * PI / RimCount) * i;
		const float YawDeg = FMath::RadiansToDegrees(Angle) + 180.f;
		const float R = BossFloorRadius - 130.f;
		const FVector2D RimXY(
			BossArenaCenter.X + FMath::Cos(Angle) * R,
			BossArenaCenter.Y + FMath::Sin(Angle) * R);
		const float RimZ = SampleGroundZ(RimXY, BossFloorTopZ);
		const FVector RimPos(RimXY.X, RimXY.Y, RimZ - 14.f);

		if (i % 4 == 0)
		{
			// Sculpted gothic-mythic ruined arch framing the cardinal sanctuaries of the Boss Arena
			if (UStaticMeshComponent* ArchComp = AddStylizedProp(
				*FString::Printf(TEXT("BossRimArch_%d"), i),
				RimPos,
				FVector(1.05f, 1.05f, 1.10f),
				FRotator(0.f, YawDeg + BossArchYawOffset, 0.f),
				MeshRuinsArch,
				MeshPillar,
				FLinearColor(0.18f, 0.16f, 0.24f, 1.f),
				true))
			{
				ArchComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			}
		}
		else if (i % 2 == 0)
		{
			// Weathered ancient stone pillar + Site-of-Grace brazier accent
			if (UStaticMeshComponent* PillarComp = AddStylizedProp(
				*FString::Printf(TEXT("BossRimPillar_%d"), i),
				RimPos,
				FVector(1.65f, 1.65f, 1.95f),
				FRotator(0.f, YawDeg, 0.f),
				MeshPillar,
				TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
				FLinearColor(0.16f, 0.14f, 0.28f, 1.f),
				true))
			{
				PillarComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			}

			const FVector InwardDir = (BossArenaCenter - RimPos).GetSafeNormal2D();
			const FVector BrazierPos = RimPos + InwardDir * 220.f;
			const float BrazierZ = SampleGroundZ(FVector2D(BrazierPos.X, BrazierPos.Y), BossFloorTopZ);
			if (UStaticMeshComponent* BrazierComp = AddStylizedProp(
				*FString::Printf(TEXT("BossRimBrazier_%d"), i),
				FVector(BrazierPos.X, BrazierPos.Y, BrazierZ - 6.f),
				FVector(1.05f, 1.05f, 1.05f),
				FRotator(0.f, YawDeg, 0.f),
				MeshBrazier,
				TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
				FLinearColor(0.95f, 0.72f, 0.25f, 1.f),
				true))
			{
				BrazierComp->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			}
		}
		else
		{
			// Naturalistic sculpted basalt boulder crag + flanking nested rock
			if (UStaticMeshComponent* MainRock = AddStylizedProp(
				*FString::Printf(TEXT("BossRimRock_%d"), i),
				RimPos,
				FVector(2.35f, 2.10f, 2.45f),
				FRotator(0.f, YawDeg + 90.f, 0.f),
				MeshRock,
				TEXT("/Engine/BasicShapes/Sphere.Sphere"),
				FLinearColor(0.14f, 0.13f, 0.24f, 1.f),
				true))
			{
				MainRock->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			}

			const FVector Tangent(-FMath::Sin(Angle), FMath::Cos(Angle), 0.f);
			const FVector FlankPos = RimPos + Tangent * 250.f;
			const float FlankZ = SampleGroundZ(FVector2D(FlankPos.X, FlankPos.Y), BossFloorTopZ);
			if (UStaticMeshComponent* FlankRock = AddStylizedProp(
				*FString::Printf(TEXT("BossRimRockFlank_%d"), i),
				FVector(FlankPos.X, FlankPos.Y, FlankZ - 20.f),
				FVector(1.35f, 1.25f, 1.40f),
				FRotator(4.f, YawDeg + 35.f, -3.f),
				MeshRock,
				TEXT("/Engine/BasicShapes/Sphere.Sphere"),
				FLinearColor(0.14f, 0.13f, 0.24f, 1.f),
				true))
			{
				FlankRock->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			}
		}

		// Invisible containment ring behind rim so players & boss stay inside Boss Arena
		const float BlockerR = BossFloorRadius + 60.f;
		const FVector BlockerPos(
			BossArenaCenter.X + FMath::Cos(Angle) * BlockerR,
			BossArenaCenter.Y + FMath::Sin(Angle) * BlockerR,
			BossFloorTopZ + 1000.f);
		AddInvisibleBlocker(
			*FString::Printf(TEXT("BossWallCollision_%d"), i),
			BlockerPos,
			FVector(1.2f, 2.f * BlockerR * FMath::Tan(PI / RimCount) / 100.f + 0.8f, 22.f),
			FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f));
	}

	// Two broken cloisters flank the dueling circle. The east-west axis stays
	// clear for the party entrance, boss, and exit. All cover blocks spell traces.
	constexpr const TCHAR* Tower = TEXT("/Game/Duck/Meshes/SM_EldenWatchtower.SM_EldenWatchtower");
	constexpr const TCHAR* Monument = TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument");
	const FVector FloorCenter(BossArenaCenter.X, BossArenaCenter.Y, BossFloorTopZ);
	int32 RuinIndex = 0;
	auto Ruin = [&](const TCHAR* Mesh, FVector Offset, FVector Scale, float Yaw = 0.f)
	{
		AddStylizedProp(*FString::Printf(TEXT("Sanctum_%d"), RuinIndex++), FloorCenter + Offset, Scale,
			FRotator(0.f, Yaw, 0.f), Mesh, MeshPillar, FLinearColor(.18f, .17f, .21f));
	};
	for (float Side : {-1.f, 1.f})
	{
		// Each 95 cm rise fits a normal jump. The gaps can be crossed at walking
		// speed or skipped with a dash. Both ends step down into the ground lane.
		for (int32 I = -5; I <= 5; ++I)
		{
			const float Height = 95.f * FMath::Min(6 - FMath::Abs(I), 4);
			const float Y = Side * (3260.f + 100.f * FMath::Cos(I * 1.35f));
			const float Width = I == 0 ? 1.85f : 1.05f;
			Ruin(MeshPier, FVector(I * 530.f, Y, -10.f), FVector(1.f, Width, (Height + 10.f) / 101.f));
		}
		Ruin(MeshRuinsArch, FVector(0.f, Side * 4090.f, -6.f), FVector(1.15f), 90.f);
		Ruin(Tower, FVector(Side * 1960.f, Side * 4310.f, -12.f), FVector(1.16f), Side * 36.f);
		Ruin(Monument, FVector(-Side * 1930.f, Side * 4310.f, -7.f), FVector(1.24f), -Side * 58.f);
		// Off-axis cover leaves clear approaches to the three pylons. The
		// shorter corner stones give another way to avoid ground quakes.
		for (float End : {-1.f, 1.f})
		{
			Ruin(MeshPillar, FVector(End * 1280.f, Side * 1680.f, -8.f),
				FVector(1.9f, 1.9f, Side == End ? 1.84f : 1.13f), End * 17.f);
			Ruin(MeshPier, FVector(End * 2110.f, Side * 2020.f, -7.f), FVector(.93f, .94f, 1.12f), Side * 24.f);
			Ruin(MeshRuinsArch, FVector(End * 3420.f, Side * 1770.f, -12.f), FVector(.93f), -End * Side * 32.f);
			Ruin(MeshBrazier, FVector(End * 2990.f, Side * 1320.f, -8.f), FVector(.82f));
			Ruin(MeshRock, FVector(End * 4020.f, Side * 2710.f, -40.f), FVector(3.6f, 3.2f, 4.8f), End * 45.f);
			Ruin(MeshRock, FVector(End * 4390.f, Side * 2450.f, -30.f), FVector(2.4f, 2.6f, 2.2f), Side * 64.f);
		}
		// Beyond the combat boundary, clustered basalt peaks break up the horizon.
		for (int32 I = -3; I <= 3; ++I)
		{
			const float X = I * 720.f;
			Ruin(MeshRock, FVector(X, Side * (6290.f - FMath::Abs(X) * .15f), -150.f),
				FVector(4.1f, 4.9f, 8.f + 4.f * FMath::Sin(I * 1.6f + Side)), I * 47.f);
		}
	}

	ConfigureBiomeISMs();

	// =========================================================================
	// 3B. HERO LANDMARK: 42m GOLDEN GREAT-TREE ON THE NORTHERN HIGHLAND BLUFF
	// =========================================================================
	{
		const FVector2D GreatTreeXY(1440.f, 15400.f);
		const float GreatTreeGroundZ = SampleGroundZ(GreatTreeXY, 0.f);
		GreatTreeLocation = FVector(GreatTreeXY.X, GreatTreeXY.Y, GreatTreeGroundZ - 120.f);

		if (GreatTreeMesh)
		{
			GreatTreeMesh->SetWorldLocationAndRotation(GreatTreeLocation, FRotator(0.f, -24.f, 0.f));
			GreatTreeMesh->SetWorldScale3D(FVector(1.0f));
			GreatTreeMesh->SetNetAddressable();
		}
		if (GreatTreeLight)
		{
			GreatTreeLight->SetWorldLocation(GreatTreeLocation + FVector(0.f, 0.f, 1550.f));
			GreatTreeLight->SetLightColor(FLinearColor(1.0f, 0.78f, 0.35f));
			GreatTreeLight->SetAttenuationRadius(4500.f);
			GreatTreeLight->SetIntensity(65000.f);
		}
		if (GreatTreeMotes)
		{
			GreatTreeMotes->SetWorldLocation(GreatTreeLocation + FVector(0.f, 0.f, 1650.f));
			if (UNiagaraSystem* MotesSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_WorldGoldenMotes.NS_WorldGoldenMotes")))
			{
				GreatTreeMotes->SetAsset(MotesSys);
				GreatTreeMotes->Activate(true);
			}
		}
	}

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

		// Next Stage Portal inside Boss Arena (inactive until the current boss is defeated)
		const FVector2D NextPortalXY(BossArenaCenter.X + 3600.f, BossArenaCenter.Y);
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
				BossArenaCenter.X + FMath::Cos(Angle) * 2250.f,
				BossArenaCenter.Y + FMath::Sin(Angle) * 2250.f);
			const float PylonZ = SampleGroundZ(PylonXY, BossFloorTopZ);
			if (ADuckBossPylon* Pylon = GetWorld()->SpawnActor<ADuckBossPylon>(FVector(PylonXY.X, PylonXY.Y, PylonZ), FRotator::ZeroRotator, Params))
			{
				BossPylons.Add(Pylon);
			}
		}

		// Avoid redundant double GenerateStageLayout when ADuckGameMode::BeginPlay handles StartStage(1)
		if (StageLayoutSeed == 0 && (!GetWorld() || !GetWorld()->GetAuthGameMode<ADuckGameMode>()))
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

	const FVector2D GreatTreeXY(1440.f, 15400.f);
	const float GreatTreeGroundZ = SampleGroundZ(GreatTreeXY, 0.f);
	GreatTreeLocation = FVector(GreatTreeXY.X, GreatTreeXY.Y, GreatTreeGroundZ - 120.f);

	// 1. Scenic Player Spawn Landmark (prefer southern/mid clearings with sweeping vista toward Great-Tree)
	static const int32 SpawnPool[5] = { 0, 5, 7, 4, 6 };
	OutSpawnLandmarkIdx = SpawnPool[OutRng.RandRange(0, 4)];
	const FVector2D SpawnJitter(OutRng.FRandRange(-160.f, 160.f), OutRng.FRandRange(-160.f, 160.f));
	OutSpawnXY = DuckStageLandmarks::Clearings[OutSpawnLandmarkIdx] + SpawnJitter;

	// 2. Unique Distant Boss Portal (Teleporter): Dist2D >= 17000 uu (fallback: max-distance landmark)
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
		if (Dist >= 17000.f)
		{
			DistantCandidates.Add(i);
		}
	}

	OutPortalLandmarkIdx = (DistantCandidates.Num() > 0)
		? DistantCandidates[OutRng.RandRange(0, DistantCandidates.Num() - 1)]
		: FurthestIdx;
	OutPortalXY = DuckStageLandmarks::Clearings[OutPortalLandmarkIdx];

	const float SpawnGroundZ = SampleGroundZ(OutSpawnXY, 0.f);
	const FVector2D ToCenter2D = (-OutSpawnXY).GetSafeNormal();
	const FVector2D ToGreatTree2D = (GreatTreeXY - OutSpawnXY).GetSafeNormal();
	const FVector2D SpawnSight2D = (ToGreatTree2D * 0.62f + ToCenter2D * 0.38f).GetSafeNormal();
	const FVector SpawnSightDir(SpawnSight2D.X, SpawnSight2D.Y, 0.f);
	SpawnFacingRotation = SpawnSightDir.IsNearlyZero() ? FRotator::ZeroRotator : SpawnSightDir.Rotation();

	const float PortalGroundZ = SampleGroundZ(OutPortalXY, 0.f);
	const FVector PortalPos(OutPortalXY.X, OutPortalXY.Y, PortalGroundZ);
	const FVector PortalToCenter = (FVector(0.f, 0.f, PortalGroundZ) - PortalPos).GetSafeNormal2D();
	OutPortalRot = PortalToCenter.IsNearlyZero() ? FRotator(0.f, 180.f, 0.f) : PortalToCenter.Rotation();

	// 3. Clear ALL Biome & Architecture ISMs (Deterministic across Server & Clients)
	if (TreesISM) TreesISM->ClearInstances();
	if (GoldenTreesISM) GoldenTreesISM->ClearInstances();
	if (RocksISM) RocksISM->ClearInstances();
	if (PillarsISM) PillarsISM->ClearInstances();
	if (RuinsArchISM) RuinsArchISM->ClearInstances();
	if (WatchtowersISM) WatchtowersISM->ClearInstances();
	if (BraziersISM) BraziersISM->ClearInstances();
	if (MonumentsISM) MonumentsISM->ClearInstances();
	if (GrassISM) GrassISM->ClearInstances();
	if (WildflowersISM) WildflowersISM->ClearInstances();

	// Auto-detect arch mesh orientation so walk-through opening always aligns with PathForward
	float ArchWalkYawOffset = 0.f;
	if (RuinsArchISM && RuinsArchISM->GetStaticMesh())
	{
		const FVector ArchSize = RuinsArchISM->GetStaticMesh()->GetBoundingBox().GetSize();
		if (ArchSize.X > ArchSize.Y)
		{
			ArchWalkYawOffset = 90.f;
		}
	}

	auto IsInsideAnyClearing = [&](const FVector2D& XY, float ClearingRadius) -> bool
	{
		const float RadSq = ClearingRadius * ClearingRadius;
		for (int32 c = 0; c < DuckStageLandmarks::NumClearings; ++c)
		{
			if (FVector2D::DistSquared(XY, DuckStageLandmarks::Clearings[c]) < RadSq)
			{
				return true;
			}
		}
		return false;
	};

	auto IsValidScatterXY = [&](const FVector2D& XY, float& OutGroundZ, FVector& OutNormal, float MinFromSpawn = 1150.f, float MinFromPortal = 1250.f) -> bool
	{
		if (XY.Size() > 17200.f) return false;
		if (FVector2D::Distance(XY, OutSpawnXY) < MinFromSpawn) return false;
		if (FVector2D::Distance(XY, OutPortalXY) < MinFromPortal) return false;
		OutGroundZ = SampleGroundZWithNormal(XY, -500.f, OutNormal);
		return (OutGroundZ >= -180.f);
	};

	// Spatial tracking (X, Y, Scale or Radius) — unified tree separation across BOTH TreesISM & GoldenTreesISM!
	TArray<FVector> PlacedTrees;      // X, Y, Scale
	TArray<FVector> PlacedRocks;      // X, Y, Scale
	TArray<FVector> PlacedStructures; // X, Y, ClearanceRadius

	auto IsClearOfStructures = [&](const FVector2D& XY, float ExtraPad) -> bool
	{
		for (const FVector& S : PlacedStructures)
		{
			const float MinR = S.Z + ExtraPad;
			const float DX = XY.X - S.X;
			const float DY = XY.Y - S.Y;
			if ((DX * DX + DY * DY) < (MinR * MinR))
			{
				return false;
			}
		}
		return true;
	};

	auto IsClearOfAllTrees = [&](const FVector2D& XY, float CandidateScale) -> bool
	{
		for (const FVector& Other : PlacedTrees)
		{
			const float MinSep = (CandidateScale + Other.Z) * 320.f;
			const float DX = XY.X - Other.X;
			const float DY = XY.Y - Other.Y;
			if ((DX * DX + DY * DY) < (MinSep * MinSep))
			{
				return false;
			}
		}
		return true;
	};

	auto PlaceArch = [&](const FVector2D& XY, float WalkThroughYaw, float Scale = 1.0f, float SinkZ = 18.f) -> bool
	{
		if (!RuinsArchISM || XY.Size() > 16800.f) return false;
		FVector Normal = FVector::UpVector;
		const float GZ = SampleGroundZWithNormal(XY, -500.f, Normal);
		if (GZ < -180.f || Normal.Z < 0.72f) return false;
		RuinsArchISM->AddInstance(FTransform(
			FRotator(0.f, WalkThroughYaw + ArchWalkYawOffset, 0.f),
			FVector(XY.X, XY.Y, GZ - SinkZ),
			FVector(Scale)), true);
		PlacedStructures.Add(FVector(XY.X, XY.Y, 560.f * Scale));
		return true;
	};

	auto PlaceBrazier = [&](const FVector2D& XY, float YawDeg, float Scale = 1.0f) -> bool
	{
		if (!BraziersISM || XY.Size() > 16900.f) return false;
		FVector Normal = FVector::UpVector;
		const float GZ = SampleGroundZWithNormal(XY, -500.f, Normal);
		if (GZ < -180.f || Normal.Z < 0.72f) return false;
		BraziersISM->AddInstance(FTransform(
			FRotator(0.f, YawDeg, 0.f),
			FVector(XY.X, XY.Y, GZ - 8.f),
			FVector(Scale)), true);
		PlacedStructures.Add(FVector(XY.X, XY.Y, 175.f * Scale));
		return true;
	};

	auto PlaceMonument = [&](const FVector2D& XY, float YawDeg, float Scale = 1.0f) -> bool
	{
		if (!MonumentsISM || XY.Size() > 16800.f) return false;
		FVector Normal = FVector::UpVector;
		const float GZ = SampleGroundZWithNormal(XY, -500.f, Normal);
		if (GZ < -180.f || Normal.Z < 0.75f) return false;
		MonumentsISM->AddInstance(FTransform(
			FRotator(0.f, YawDeg, 0.f),
			FVector(XY.X, XY.Y, GZ - 14.f),
			FVector(Scale)), true);
		PlacedStructures.Add(FVector(XY.X, XY.Y, 340.f * Scale));
		return true;
	};

	auto PlaceWatchtower = [&](const FVector2D& XY, float YawDeg, float Scale = 1.0f) -> bool
	{
		if (!WatchtowersISM || XY.Size() > 16700.f) return false;
		FVector Normal = FVector::UpVector;
		const float GZ = SampleGroundZWithNormal(XY, -500.f, Normal);
		if (GZ < -180.f || Normal.Z < 0.72f) return false;
		WatchtowersISM->AddInstance(FTransform(
			FRotator(0.f, YawDeg, 0.f),
			FVector(XY.X, XY.Y, GZ - 26.f),
			FVector(Scale)), true);
		PlacedStructures.Add(FVector(XY.X, XY.Y, 540.f * Scale));
		return true;
	};

	auto PlacePillar = [&](const FVector2D& XY, float YawDeg, float ScaleXY, float ScaleZ) -> bool
	{
		if (!PillarsISM || XY.Size() > 16900.f) return false;
		FVector Normal = FVector::UpVector;
		const float GZ = SampleGroundZWithNormal(XY, -500.f, Normal);
		if (GZ < -180.f || Normal.Z < 0.75f) return false;
		PillarsISM->AddInstance(FTransform(
			FRotator(OutRng.FRandRange(-2.5f, 2.5f), YawDeg, OutRng.FRandRange(-2.5f, 2.5f)),
			FVector(XY.X, XY.Y, GZ - 14.f),
			FVector(ScaleXY, ScaleXY, ScaleZ)), true);
		PlacedStructures.Add(FVector(XY.X, XY.Y, 220.f * ScaleXY));
		return true;
	};

	// The broad patch meshes need to follow the hillside at their roots. Keep a little
	// upward bias so blades on steep slopes still grow towards the sky.
	auto GroundCoverRotation = [](const FVector& Normal)
	{
		return FQuat::FindBetweenNormals(FVector::UpVector, (Normal + FVector::UpVector * 0.12).GetSafeNormal());
	};

	auto PlaceWildflowerCluster = [&](const FVector2D& CenterXY, int32 ClumpCount, float SpreadMin, float SpreadMax, float MinScale = 0.85f, float MaxScale = 1.45f)
	{
		if (!WildflowersISM) return;
		for (int32 c = 0; c < ClumpCount; ++c)
		{
			const float Ang = OutRng.FRandRange(0.f, 2.f * PI);
			const float Dist = (c == 0) ? OutRng.FRandRange(0.f, SpreadMin) : OutRng.FRandRange(SpreadMin, SpreadMax);
			const FVector2D FlowerXY = CenterXY + FVector2D(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist);
			if (FlowerXY.Size() > 17100.f) continue;
			FVector Normal = FVector::UpVector;
			const float GZ = SampleGroundZWithNormal(FlowerXY, -500.f, Normal);
			if (GZ < -175.f || Normal.Z < 0.74f) continue;
			const float Sc = OutRng.FRandRange(MinScale, MaxScale);
			FTransform Patch(
				FRotator(OutRng.FRandRange(-1.f, 1.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-1.f, 1.f)),
				FVector(FlowerXY.X, FlowerXY.Y, GZ - 7.f),
				FVector(Sc, Sc, Sc * OutRng.FRandRange(0.60f, 0.92f)));
			Patch.SetRotation(GroundCoverRotation(Normal) * Patch.GetRotation());
			WildflowersISM->AddInstance(Patch, true);
		}
	};

	auto TryPlaceUnifiedTree = [&](UInstancedStaticMeshComponent* TargetISM, const FVector2D& TreeXY, float MinScale, float MaxScale, bool bAllowNearClearing) -> bool
	{
		if (!TargetISM || TreeXY.Size() > 17000.f) return false;
		if (FVector2D::Distance(TreeXY, OutSpawnXY) < 1100.f) return false;
		if (FVector2D::Distance(TreeXY, OutPortalXY) < 1200.f) return false;
		if (!bAllowNearClearing && IsInsideAnyClearing(TreeXY, 980.f)) return false;

		// Keep 2200 uu around the Golden Great-Tree free of dark pines!
		if (TargetISM == TreesISM && FVector2D::Distance(TreeXY, GreatTreeXY) < 2200.f)
		{
			return false;
		}
		if (FVector2D::Distance(TreeXY, GreatTreeXY) < 1050.f)
		{
			return false;
		}

		float GroundZ = 0.f;
		FVector Normal = FVector::UpVector;
		GroundZ = SampleGroundZWithNormal(TreeXY, -500.f, Normal);
		if (GroundZ < -180.f || Normal.Z < 0.79f) return false;

		const float Scale = OutRng.FRandRange(MinScale, MaxScale);
		if (!IsClearOfAllTrees(TreeXY, Scale)) return false;
		if (!IsClearOfStructures(TreeXY, 260.f * Scale)) return false;

		TargetISM->AddInstance(FTransform(
			FRotator(OutRng.FRandRange(-3.f, 3.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-3.f, 3.f)),
			FVector(TreeXY.X, TreeXY.Y, GroundZ - 16.f),
			FVector(Scale, Scale, Scale * OutRng.FRandRange(0.92f, 1.14f))), true);
		PlacedTrees.Add(FVector(TreeXY.X, TreeXY.Y, Scale));
		return true;
	};

	// Keep Great-Tree trunk footprint reserved
	PlacedStructures.Add(FVector(GreatTreeXY.X, GreatTreeXY.Y, 950.f));

	// =========================================================================
	// 3A. SPAWN SANCTUARY (Welcoming Archway + Twin Braziers + Golden Tree Ring)
	// =========================================================================
	{
		const FVector2D Right2D(-SpawnSight2D.Y, SpawnSight2D.X);
		const FVector2D ArchXY = OutSpawnXY + SpawnSight2D * 850.f;
		const float ArchZ = SampleGroundZ(ArchXY, SpawnGroundZ);
		SpawnArchLocation = FVector(ArchXY.X, ArchXY.Y, ArchZ);

		PlaceArch(ArchXY, SpawnFacingRotation.Yaw, 1.05f, 18.f);

		// Twin flanking Site-of-Grace Braziers beside the welcoming sanctuary arch
		PlaceBrazier(ArchXY + Right2D * 360.f - SpawnSight2D * 80.f, SpawnFacingRotation.Yaw - 15.f, 1.05f);
		PlaceBrazier(ArchXY - Right2D * 360.f - SpawnSight2D * 80.f, SpawnFacingRotation.Yaw + 15.f, 1.05f);

		// Serene ring of Golden Trees framing the Spawn Sanctuary outer rim (R = 1250..1650)
		for (int32 i = 0; i < 8; ++i)
		{
			const float BaseAng = SpawnFacingRotation.Yaw * (PI / 180.f) + (2.f * PI / 8.f) * i + OutRng.FRandRange(-0.18f, 0.18f);
			// Keep the immediate front arch sightline clear!
			const FVector2D Dir(FMath::Cos(BaseAng), FMath::Sin(BaseAng));
			if (FVector2D::DotProduct(Dir, SpawnSight2D) > 0.82f) continue;

			const float R = OutRng.FRandRange(1250.f, 1650.f);
			TryPlaceUnifiedTree(GoldenTreesISM, OutSpawnXY + Dir * R, 1.0f, 1.45f, true);
		}

		// Warm meadow wildflowers ringing the sanctuary
		for (int32 i = 0; i < 10; ++i)
		{
			const float Ang = (2.f * PI / 10.f) * i + OutRng.FRandRange(-0.2f, 0.2f);
			const float R = OutRng.FRandRange(520.f, 1380.f);
			PlaceWildflowerCluster(OutSpawnXY + FVector2D(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R), OutRng.RandRange(4, 6), 60.f, 240.f, 0.9f, 1.4f);
		}
	}

	// =========================================================================
	// 3B. BOSS RIFT CLEARING (Ceremonial Colonnade: 2 Angled Arches + 4 Braziers)
	// =========================================================================
	{
		const FVector PortalFwd = OutPortalRot.Vector().GetSafeNormal2D();
		const FVector2D PortalFwd2D(PortalFwd.X, PortalFwd.Y);
		const FVector2D PortalRight2D(-PortalFwd2D.Y, PortalFwd2D.X);

		// Two ceremonial angled ruins arches framing the approach to the Boss Rift
		PlaceArch(OutPortalXY + PortalFwd2D * 680.f + PortalRight2D * 340.f, OutPortalRot.Yaw - 22.f, 1.0f, 18.f);
		PlaceArch(OutPortalXY + PortalFwd2D * 680.f - PortalRight2D * 340.f, OutPortalRot.Yaw + 22.f, 1.0f, 18.f);

		// Four glowing Grace Braziers lining the ceremonial processional
		for (int32 Row = 0; Row < 2; ++Row)
		{
			const float FwdDist = (Row == 0) ? 380.f : 940.f;
			const float LatDist = (Row == 0) ? 340.f : 420.f;
			PlaceBrazier(OutPortalXY + PortalFwd2D * FwdDist + PortalRight2D * LatDist, OutPortalRot.Yaw, 1.08f);
			PlaceBrazier(OutPortalXY + PortalFwd2D * FwdDist - PortalRight2D * LatDist, OutPortalRot.Yaw, 1.08f);
		}

		// Two weathered guardian monolith pillars behind/flanking the portal
		PlacePillar(OutPortalXY - PortalFwd2D * 220.f + PortalRight2D * 480.f, OutPortalRot.Yaw + 15.f, 1.38f, 1.62f);
		PlacePillar(OutPortalXY - PortalFwd2D * 220.f - PortalRight2D * 480.f, OutPortalRot.Yaw - 15.f, 1.38f, 1.62f);
	}

	// =========================================================================
	// 3C. 6 EXPLORATION LANDMARKS (Alternating RUINED SANCTUMS & WATCHTOWERS)
	// =========================================================================
	int32 ExploreCount = 0;
	for (int32 c = 0; c < DuckStageLandmarks::NumClearings; ++c)
	{
		if (c == OutSpawnLandmarkIdx || c == OutPortalLandmarkIdx) continue;
		const FVector2D ClearingXY = DuckStageLandmarks::Clearings[c];
		const FVector2D RadialOut2D = ClearingXY.IsNearlyZero() ? FVector2D(1.f, 0.f) : ClearingXY.GetSafeNormal();
		const FVector2D RadialIn2D = -RadialOut2D;
		const FVector2D Tangent2D(-RadialOut2D.Y, RadialOut2D.X);

		// Clearing 2 (right beneath the Great-Tree) is always a Ruined Sanctum
		const bool bIsRuinedSanctum = (c == 2) || (ExploreCount % 2 == 0);
		ExploreCount++;

		if (bIsRuinedSanctum)
		{
			// RUINED SANCTUM: Central Elden Monument + 2-3 inward-facing Ruins Arches + 2 Braziers + broken Pillars + bordering Golden Trees
			const float MonYaw = FMath::RadiansToDegrees(FMath::Atan2(RadialIn2D.Y, RadialIn2D.X));
			PlaceMonument(ClearingXY, MonYaw, 1.05f);

			const int32 NumArcs = OutRng.RandRange(2, 3);
			const float StartAng = OutRng.FRandRange(0.f, 2.f * PI);
			for (int32 a = 0; a < NumArcs; ++a)
			{
				const float Ang = StartAng + (2.f * PI / NumArcs) * a + OutRng.FRandRange(-0.18f, 0.18f);
				const float R = OutRng.FRandRange(750.f, 900.f);
				const FVector2D ArchXY = ClearingXY + FVector2D(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R);
				const float InwardYaw = FMath::RadiansToDegrees(Ang) + 180.f;
				PlaceArch(ArchXY, InwardYaw, OutRng.FRandRange(0.92f, 1.06f), 18.f);
			}

			// Twin sanctuary braziers flanking the monument
			PlaceBrazier(ClearingXY + Tangent2D * 340.f + RadialIn2D * 180.f, MonYaw, 1.0f);
			PlaceBrazier(ClearingXY - Tangent2D * 340.f + RadialIn2D * 180.f, MonYaw, 1.0f);

			// 2-3 weathered ruin pillars on outer sanctum perimeter
			const int32 PillarCount = OutRng.RandRange(2, 3);
			for (int32 p = 0; p < PillarCount; ++p)
			{
				const float PAng = StartAng + (PI / NumArcs) + (2.f * PI / PillarCount) * p;
				const float PR = OutRng.FRandRange(860.f, 1180.f);
				PlacePillar(ClearingXY + FVector2D(FMath::Cos(PAng) * PR, FMath::Sin(PAng) * PR), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(1.15f, 1.48f), OutRng.FRandRange(1.18f, 1.68f));
			}

			// Bordering Golden Trees around sanctum
			for (int32 g = 0; g < 5; ++g)
			{
				const float GAng = (2.f * PI / 5.f) * g + OutRng.FRandRange(-0.25f, 0.25f);
				const float GR = OutRng.FRandRange(1250.f, 1680.f);
				TryPlaceUnifiedTree(GoldenTreesISM, ClearingXY + FVector2D(FMath::Cos(GAng) * GR, FMath::Sin(GAng) * GR), 0.95f, 1.45f, true);
			}
			PlaceWildflowerCluster(ClearingXY + RadialIn2D * 520.f, 7, 140.f, 480.f, 0.95f, 1.45f);
		}
		else
		{
			// HIGHLAND WATCHTOWER: Crumbling watchtower toward vista rim + Ruins Arch gateway + 2 Braziers + basalt cliff crag
			const FVector2D TowerXY = ClearingXY + RadialOut2D * 650.f;
			const float TowerYaw = FMath::RadiansToDegrees(FMath::Atan2(RadialIn2D.Y, RadialIn2D.X));
			PlaceWatchtower(TowerXY, TowerYaw, 1.04f);

			// Gateway arch on the inward approach
			const FVector2D GateXY = ClearingXY + RadialIn2D * 720.f;
			PlaceArch(GateXY, TowerYaw, 1.0f, 18.f);

			// Twin braziers lighting the watchtower approach
			PlaceBrazier(ClearingXY + Tangent2D * 320.f - RadialIn2D * 120.f, TowerYaw, 1.0f);
			PlaceBrazier(ClearingXY - Tangent2D * 320.f - RadialIn2D * 120.f, TowerYaw, 1.0f);

			// Clustered basalt cliff crag beside the watchtower
			if (RocksISM)
			{
				const FVector2D CragBase = TowerXY + Tangent2D * 520.f;
				FVector CragN = FVector::UpVector;
				const float CragZ = SampleGroundZWithNormal(CragBase, -500.f, CragN);
				if (CragZ >= -180.f)
				{
					const float MainSc = OutRng.FRandRange(1.75f, 2.25f);
					RocksISM->AddInstance(FTransform(
						FRotator(OutRng.FRandRange(-8.f, 8.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-8.f, 8.f)),
						FVector(CragBase.X, CragBase.Y, CragZ - 28.f),
						FVector(MainSc, MainSc * 0.92f, MainSc * 1.15f)), true);
					PlacedRocks.Add(FVector(CragBase.X, CragBase.Y, MainSc));

					for (int32 r = 0; r < 3; ++r)
					{
						const float RAng = (2.f * PI / 3.f) * r + OutRng.FRandRange(-0.35f, 0.35f);
						const float RDist = OutRng.FRandRange(200.f, 320.f);
						const FVector2D SubXY = CragBase + FVector2D(FMath::Cos(RAng) * RDist, FMath::Sin(RAng) * RDist);
						const float SubZ = SampleGroundZ(SubXY, CragZ);
						if (SubZ >= -180.f)
						{
							const float SubSc = OutRng.FRandRange(0.75f, 1.15f);
							RocksISM->AddInstance(FTransform(
								FRotator(OutRng.FRandRange(-10.f, 10.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-10.f, 10.f)),
								FVector(SubXY.X, SubXY.Y, SubZ - 20.f),
								FVector(SubSc, SubSc * 1.08f, SubSc * 0.90f)), true);
							PlacedRocks.Add(FVector(SubXY.X, SubXY.Y, SubSc));
						}
					}
				}
			}
			PlaceWildflowerCluster(ClearingXY - Tangent2D * 420.f, 6, 120.f, 420.f, 0.9f, 1.35f);
		}
	}

	// =========================================================================
	// 3D. ROADSIDE GUIDANCE OF GRACE & SPANNING ROAD GATEWAYS
	// =========================================================================
	TArray<FVector2D> RoadAnchorPoints;
	auto PopulateRoadSightline = [&](const FVector2D& StartXY, const FVector2D& EndXY, bool bAddMidGateway)
	{
		const float TotalDist = FVector2D::Distance(StartXY, EndXY);
		if (TotalDist < 2800.f) return;

		const FVector2D Dir = (EndXY - StartXY) / TotalDist;
		const FVector2D Perp(-Dir.Y, Dir.X);
		const float PathYaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));

		// Subtle spaced Site-of-Grace braziers every ~2600..3200 uu offset to alternating sides
		int32 SideSign = 1;
		for (float D = 2500.f; D < TotalDist - 2200.f; D += OutRng.FRandRange(2600.f, 3200.f))
		{
			const FVector2D MidPt = StartXY + Dir * D;
			RoadAnchorPoints.Add(MidPt);
			const FVector2D WaystoneXY = MidPt + Perp * (260.f * SideSign);
			SideSign = -SideSign;
			if (!IsInsideAnyClearing(WaystoneXY, 1050.f) && IsClearOfStructures(WaystoneXY, 320.f))
			{
				PlaceBrazier(WaystoneXY, PathYaw + (SideSign > 0 ? 90.f : -90.f), 0.96f);
				PlaceWildflowerCluster(WaystoneXY, 4, 80.f, 220.f, 0.85f, 1.25f);
			}
		}

		// Dramatic spanning Ruins Arch gateway oriented perpendicular to the road so players sprint right through!
		if (bAddMidGateway && TotalDist > 5200.f)
		{
			const FVector2D GateXY = FMath::Lerp(StartXY, EndXY, OutRng.FRandRange(0.42f, 0.58f));
			if (!IsInsideAnyClearing(GateXY, 1150.f) && IsClearOfStructures(GateXY, 500.f))
			{
				PlaceArch(GateXY, PathYaw, 1.02f, 18.f);
				RoadAnchorPoints.Add(GateXY);
			}
		}
	};

	const FVector2D IslandCenterXY(0.f, 0.f);
	PopulateRoadSightline(OutSpawnXY, IslandCenterXY, true);
	PopulateRoadSightline(IslandCenterXY, OutPortalXY, true);
	PopulateRoadSightline(IslandCenterXY, GreatTreeXY, true);

	// =========================================================================
	// 3E. GOLDEN GREAT-TREE SACRED GROVE + MIXED WOODLANDS (UNIFIED TREE SEPARATION!)
	// =========================================================================
	// Sacred golden tree ring around the Great-Tree (R=1150..2150 uu) + wildflower meadow
	int32 GoldenTreeCount = GoldenTreesISM ? GoldenTreesISM->GetInstanceCount() : 0;
	if (GoldenTreesISM)
	{
		for (int32 i = 0; i < 14; ++i)
		{
			const float Ang = (2.f * PI / 14.f) * i + OutRng.FRandRange(-0.18f, 0.18f);
			const float R = OutRng.FRandRange(1180.f, 2150.f);
			if (TryPlaceUnifiedTree(GoldenTreesISM, GreatTreeXY + FVector2D(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R), 1.05f, 1.55f, true))
			{
				GoldenTreeCount++;
			}
		}

		// Golden groves hugging roads, northern Great-Tree highlands, and sunlit ridges (target ~75-95 total)
		const int32 TargetGoldenTrees = OutRng.RandRange(75, 95);
		for (const FVector2D& RoadPt : RoadAnchorPoints)
		{
			if (GoldenTreeCount >= TargetGoldenTrees) break;
			const int32 Flanking = OutRng.RandRange(2, 4);
			for (int32 f = 0; f < Flanking && GoldenTreeCount < TargetGoldenTrees; ++f)
			{
				const float Ang = OutRng.FRandRange(0.f, 2.f * PI);
				const float Dist = OutRng.FRandRange(620.f, 1650.f);
				if (TryPlaceUnifiedTree(GoldenTreesISM, RoadPt + FVector2D(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist), 0.92f, 1.55f, false))
				{
					GoldenTreeCount++;
				}
			}
		}

		// Northern Altus highland golden groves
		for (int32 Attempt = 0; Attempt < 900 && GoldenTreeCount < TargetGoldenTrees; ++Attempt)
		{
			const float Ang = OutRng.FRandRange(0.f, 2.f * PI);
			const float Rad = FMath::Lerp(1800.f, 16000.f, FMath::Sqrt(OutRng.FRand()));
			FVector2D CandidateXY(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
			// Bias golden trees toward northern highlands & sunlit central valleys
			if (CandidateXY.Y < -2500.f && OutRng.FRand() < 0.65f) continue;
			if (TryPlaceUnifiedTree(GoldenTreesISM, CandidateXY, 0.90f, 1.62f, false))
			{
				GoldenTreeCount++;
			}
		}
	}

	// Ancient Dark Pines (TreesISM): ~130-155 forming dramatic cliffside woodlands & shadowed ridges
	if (TreesISM)
	{
		const int32 TargetDarkTrees = OutRng.RandRange(130, 155);
		int32 DarkTreesPlaced = 0;
		const int32 NumGroves = 38;
		for (int32 g = 0; g < NumGroves && DarkTreesPlaced < TargetDarkTrees; ++g)
		{
			const float GroveAngle = (2.f * PI / NumGroves) * g + OutRng.FRandRange(-0.24f, 0.24f);
			const float GroveRadius = FMath::Lerp(3200.f, 16400.f, FMath::Sqrt(OutRng.FRandRange(0.08f, 0.98f)));
			const FVector2D GroveCenter(FMath::Cos(GroveAngle) * GroveRadius, FMath::Sin(GroveAngle) * GroveRadius);

			const int32 TreesInGrove = OutRng.RandRange(3, 5);
			for (int32 t = 0; t < TreesInGrove && DarkTreesPlaced < TargetDarkTrees; ++t)
			{
				for (int32 Retry = 0; Retry < 4; ++Retry)
				{
					const float LocalAngle = OutRng.FRandRange(0.f, 2.f * PI);
					const float LocalDist = (t == 0) ? OutRng.FRandRange(40.f, 220.f) : OutRng.FRandRange(540.f, 1380.f);
					const FVector2D TreeXY = GroveCenter + FVector2D(FMath::Cos(LocalAngle) * LocalDist, FMath::Sin(LocalAngle) * LocalDist);
					if (TryPlaceUnifiedTree(TreesISM, TreeXY, 0.95f, 1.78f, false))
					{
						DarkTreesPlaced++;
						break;
					}
				}
			}
		}

		for (int32 Attempt = 0; Attempt < 1200 && DarkTreesPlaced < TargetDarkTrees; ++Attempt)
		{
			const float Angle = OutRng.FRandRange(0.f, 2.f * PI);
			const float Radius = FMath::Lerp(2400.f, 16600.f, FMath::Sqrt(OutRng.FRand()));
			if (TryPlaceUnifiedTree(TreesISM, FVector2D(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius), 0.92f, 1.75f, false))
			{
				DarkTreesPlaced++;
			}
		}
	}

	// =========================================================================
	// 3F. NATURAL GEOLOGICAL ROCK OUTCROPS (~35-42 Hero Crags + Nested Base Rocks + Wildflowers)
	// =========================================================================
	if (RocksISM)
	{
		const int32 TargetOutcrops = OutRng.RandRange(35, 42);
		int32 OutcropsPlaced = 0;
		for (int32 Attempt = 0; Attempt < 720 && OutcropsPlaced < TargetOutcrops; ++Attempt)
		{
			const float Angle = Attempt * 2.399963f + OutRng.FRandRange(-0.28f, 0.28f);
			const float Radius = FMath::Lerp(1800.f, 16700.f, FMath::Sqrt(OutRng.FRand()));
			const FVector2D CragXY(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);

			if (IsInsideAnyClearing(CragXY, 920.f)) continue;
			if (!IsClearOfStructures(CragXY, 420.f)) continue;

			float GroundZ = 0.f;
			FVector Normal = FVector::UpVector;
			if (!IsValidScatterXY(CragXY, GroundZ, Normal)) continue;
			if (Normal.Z < 0.68f) continue;

			bool bTooClose = false;
			for (const FVector& Tree : PlacedTrees)
			{
				const float DX = CragXY.X - Tree.X;
				const float DY = CragXY.Y - Tree.Y;
				if ((DX * DX + DY * DY) < (460.f * 460.f)) { bTooClose = true; break; }
			}
			if (bTooClose) continue;

			for (const FVector& Rock : PlacedRocks)
			{
				const float DX = CragXY.X - Rock.X;
				const float DY = CragXY.Y - Rock.Y;
				if ((DX * DX + DY * DY) < (1100.f * 1100.f)) { bTooClose = true; break; }
			}
			if (bTooClose) continue;

			const float HeroScale = OutRng.FRandRange(1.50f, 2.30f);
			const FVector HeroScale3D(
				HeroScale * OutRng.FRandRange(0.92f, 1.18f),
				HeroScale * OutRng.FRandRange(0.88f, 1.14f),
				HeroScale * OutRng.FRandRange(0.90f, 1.24f));
			RocksISM->AddInstance(FTransform(
				FRotator(OutRng.FRandRange(-9.f, 9.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-9.f, 9.f)),
				FVector(CragXY.X, CragXY.Y, GroundZ - 28.f),
				HeroScale3D), true);
			PlacedRocks.Add(FVector(CragXY.X, CragXY.Y, HeroScale));
			OutcropsPlaced++;

			// 2-3 nested smaller rocks clustering naturally around the hero crag's base
			const int32 SubCount = OutRng.RandRange(2, 3);
			const float SubBaseAng = OutRng.FRandRange(0.f, 2.f * PI);
			for (int32 s = 0; s < SubCount; ++s)
			{
				const float SubAng = SubBaseAng + (2.f * PI / SubCount) * s + OutRng.FRandRange(-0.42f, 0.42f);
				const float SubDist = OutRng.FRandRange(180.f, 320.f);
				const FVector2D SubXY = CragXY + FVector2D(FMath::Cos(SubAng) * SubDist, FMath::Sin(SubAng) * SubDist);
				FVector SubN = FVector::UpVector;
				const float SubZ = SampleGroundZWithNormal(SubXY, -500.f, SubN);
				if (SubZ < -180.f) continue;

				const float SubSc = OutRng.FRandRange(0.60f, 1.10f);
				RocksISM->AddInstance(FTransform(
					FRotator(OutRng.FRandRange(-12.f, 12.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-12.f, 12.f)),
					FVector(SubXY.X, SubXY.Y, SubZ - 18.f),
					FVector(SubSc * OutRng.FRandRange(0.9f, 1.18f), SubSc * OutRng.FRandRange(0.88f, 1.15f), SubSc * OutRng.FRandRange(0.82f, 1.10f))), true);
			}

			// Wildflowers hugging the sunlit rock outcrop base
			PlaceWildflowerCluster(CragXY, OutRng.RandRange(3, 5), 220.f, 440.f, 0.85f, 1.35f);
		}
	}

	// =========================================================================
	// 3G. LUSH PAINTERLY MEADOWS (~1,100-1,400 Wildflowers + ~600 Grass Clumps in Clusters)
	// =========================================================================
	if (WildflowersISM)
	{
		const int32 TargetWildflowers = OutRng.RandRange(1100, 1400);
		// Extra golden meadow blooms around the Great-Tree bluff
		for (int32 g = 0; g < 16 && WildflowersISM->GetInstanceCount() < TargetWildflowers; ++g)
		{
			const float Ang = (2.f * PI / 16.f) * g + OutRng.FRandRange(-0.22f, 0.22f);
			const float R = OutRng.FRandRange(700.f, 2600.f);
			PlaceWildflowerCluster(GreatTreeXY + FVector2D(FMath::Cos(Ang) * R, FMath::Sin(Ang) * R), OutRng.RandRange(5, 8), 80.f, 340.f, 0.95f, 1.55f);
		}

		// Sweeping naturalistic wildflower meadow patches across rolling hills (5-8 clumps per patch)
		for (int32 Patch = 0; Patch < 320 && WildflowersISM->GetInstanceCount() < TargetWildflowers; ++Patch)
		{
			const float Frac = (Patch + 0.5f) / 260.f;
			const float Ang = Patch * 2.399963f + OutRng.FRandRange(-0.25f, 0.25f);
			const float Rad = FMath::Lerp(1000.f, 16800.f, FMath::Sqrt(FMath::Clamp(Frac, 0.01f, 1.0f))) + OutRng.FRandRange(-420.f, 420.f);
			const FVector2D PatchCenter(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);

			// Keep tight plaza centers uncluttered
			if (IsInsideAnyClearing(PatchCenter, 460.f)) continue;
			FVector PatchN = FVector::UpVector;
			const float PatchZ = SampleGroundZWithNormal(PatchCenter, -500.f, PatchN);
			if (PatchZ < -175.f || PatchN.Z < 0.76f) continue;

			const int32 Remaining = TargetWildflowers - WildflowersISM->GetInstanceCount();
			const int32 ClusterSize = FMath::Min(Remaining, OutRng.RandRange(5, 8));
			PlaceWildflowerCluster(PatchCenter, ClusterSize, 75.f, 360.f, 0.85f, 1.50f);
		}
	}

	if (GrassISM)
	{
		const int32 TargetGrass = OutRng.RandRange(580, 660);
		int32 PlacedGrass = 0;
		for (int32 Patch = 0; Patch < 180 && PlacedGrass < TargetGrass; ++Patch)
		{
			const float Frac = (Patch + 0.5f) / 150.f;
			const float Ang = Patch * 2.399963f + 1.1f + OutRng.FRandRange(-0.22f, 0.22f);
			const float Rad = FMath::Lerp(1100.f, 16900.f, FMath::Sqrt(FMath::Clamp(Frac, 0.01f, 1.0f))) + OutRng.FRandRange(-380.f, 380.f);
			const FVector2D PatchCenter(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);

			if (IsInsideAnyClearing(PatchCenter, 520.f)) continue;

			const int32 ClusterCount = FMath::Min(TargetGrass - PlacedGrass, OutRng.RandRange(5, 7));
			for (int32 c = 0; c < ClusterCount; ++c)
			{
				const float LAng = OutRng.FRandRange(0.f, 2.f * PI);
				const float LDist = OutRng.FRandRange(50.f, 340.f);
				const FVector2D GrassXY = PatchCenter + FVector2D(FMath::Cos(LAng) * LDist, FMath::Sin(LAng) * LDist);

				float GroundZ = 0.f;
				FVector Normal = FVector::UpVector;
				if (!IsValidScatterXY(GrassXY, GroundZ, Normal, 550.f, 650.f)) continue;
				if (Normal.Z < 0.72f) continue;

				const float GrassScale = OutRng.FRandRange(0.90f, 1.65f);
				FTransform Tuft(
					FRotator(OutRng.FRandRange(-3.f, 3.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-3.f, 3.f)),
					FVector(GrassXY.X, GrassXY.Y, GroundZ - 5.f),
					FVector(GrassScale, GrassScale, GrassScale * OutRng.FRandRange(0.62f, 0.95f)));
				Tuft.SetRotation(GroundCoverRotation(Normal) * Tuft.GetRotation());
				GrassISM->AddInstance(Tuft, true);
				PlacedGrass++;
			}
		}
	}

	// This layer is purely visual. Keep the layout stream intact for the subsequent
	// interactable placements, and upload the clumps together without a nav update.
	if (GrassISM && GetNetMode() != NM_DedicatedServer)
	{
		FRandomStream Meadow(Seed ^ 0x4D454144);
		TArray<FTransform> Understory;
		Understory.Reserve(PlacedTrees.Num() * 9 + 1200);
		auto ScatterTufts = [&](const FVector2D& Center, float Radius, int32 Count)
		{
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const float Angle = Meadow.FRandRange(0.f, 2.f * PI);
				const float R = Radius * FMath::Sqrt(Meadow.FRand());
				const FVector2D XY = Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * R;
				FVector Normal;
				float GroundZ;
				if (!IsValidScatterXY(XY, GroundZ, Normal, 550.f, 650.f) || Normal.Z < 0.80f) continue;

				const float Width = Meadow.FRandRange(0.85f, 1.5f);
				const float Height = Meadow.FRandRange(0.32f, 0.72f);
				const FQuat Yaw(FVector::UpVector, Meadow.FRandRange(0.f, 2.f * PI));
				Understory.Emplace(GroundCoverRotation(Normal) * Yaw, FVector(XY, GroundZ - 4.f), FVector(Width, Width, Height));
			}
		};

		// Uneven pockets at the drip line leave the trunks visible.
		for (const FVector& Tree : PlacedTrees)
		{
			const float Angle = Meadow.FRandRange(0.f, 2.f * PI);
			const FVector2D Offset = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * (260.f * Tree.Z);
			ScatterTufts(FVector2D(Tree) + Offset, 155.f, Meadow.RandRange(6, 12));
		}

		// Trace the three routes with broken verges and keep the middle open.
		for (const FVector2D& End : { OutSpawnXY, OutPortalXY, GreatTreeXY })
		{
			const FVector2D Direction = End.GetSafeNormal();
			const FVector2D Side(-Direction.Y, Direction.X);
			const float Length = End.Size();
			for (float D = 480.f; D < Length - 480.f; D += Meadow.FRandRange(160.f, 360.f))
			{
				const float SideSign = Meadow.FRand() < 0.5f ? -1.f : 1.f;
				const float Offset = Meadow.FRandRange(320.f, 560.f) * SideSign;
				ScatterTufts(Direction * D + Side * Offset, 145.f, Meadow.RandRange(5, 9));
			}
		}
		GrassISM->AddInstances(Understory, false, true, false);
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

	// Orient cleanly through the welcoming Spawn Sanctuary Archway toward the Great-Tree & interior vista
	const FRotator SpawnFacingRot = SpawnFacingRotation;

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
	// 4. RANDOMIZED INTERACTABLES (16-20 Chests, 5-6 Risk Shrines, 1 Starter Free Relic)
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
		if (XY.Size() > 16500.f) return false;
		if (FVector2D::Distance(XY, SpawnXY) < MinFromSpawn) return false;
		if (FVector2D::Distance(XY, PortalXY) < MinFromPortal) return false;
		for (const FVector2D& Used : PlacedInteractableXYs)
		{
			if (FVector2D::Distance(XY, Used) < MinSpacing) return false;
		}
		FVector Normal = FVector::UpVector;
		OutZ = SampleGroundZWithNormal(XY, -500.f, Normal);
		return (OutZ >= -180.f) && (Normal.Z >= 0.78f) && IsClearOfFoliage(FVector(XY.X, XY.Y, OutZ), 140.f);
	};

	// --- 4A. 16-20 Loot Chests (4 Rare Rift Vaults + 12-16 Standard Chests) ---
	const int32 NumChests = Rng.RandRange(16, 20);
	const int32 BaseCost = 30 + (FMath::Max(1, StageIndex) - 1) * 20;
	int32 ChestsPlaced = 0;

	// Place 1 inviting standard chest near spawn (~1050-1650 uu along exploration direction)
	for (int32 Attempt = 0; Attempt < 32 && ChestsPlaced < 1; ++Attempt)
	{
		const float AngleOffset = Rng.FRandRange(-0.95f, 0.95f);
		const FRotator DirRot = SpawnFacingRot + FRotator(0.f, FMath::RadiansToDegrees(AngleOffset), 0.f);
		const FVector Dir = DirRot.Vector();
		const float Dist = Rng.FRandRange(1050.f, 1650.f);
		const FVector2D ChestXY = SpawnXY + FVector2D(Dir.X, Dir.Y) * Dist;
		float ChestZ = 0.f;
		if (!IsSpotFreeForInteractable(ChestXY, 850.f, 1200.f, 1100.f, ChestZ)) continue;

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

	// Place chests across landmarks and open hills (first 4 after starter are Rare Rift Vaults)
	int32 RareVaultsPlaced = 0;
	for (int32 Attempt = 0; Attempt < 360 && ChestsPlaced < NumChests; ++Attempt)
	{
		FVector2D ChestXY;
		if (Attempt < DuckStageLandmarks::NumClearings * 2)
		{
			const int32 LmIdx = (Attempt + SpawnLandmarkIdx + 1) % DuckStageLandmarks::NumClearings;
			if (LmIdx == SpawnLandmarkIdx) continue;
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			const float Off = Rng.FRandRange(220.f, 740.f);
			ChestXY = DuckStageLandmarks::Clearings[LmIdx] + FVector2D(FMath::Cos(Ang) * Off, FMath::Sin(Ang) * Off);
		}
		else
		{
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			const float Rad = FMath::Lerp(1600.f, 16000.f, FMath::Sqrt(Rng.FRand()));
			ChestXY = FVector2D(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
		}

		float ChestZ = 0.f;
		if (!IsSpotFreeForInteractable(ChestXY, 1300.f, 1200.f, 1800.f, ChestZ)) continue;

		const bool bRare = (RareVaultsPlaced < 4);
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

	// --- 4B. 5-6 Risk Shrines ---
	const int32 NumShrines = Rng.RandRange(5, 6);
	int32 ShrinesPlaced = 0;
	for (int32 Attempt = 0; Attempt < 180 && ShrinesPlaced < NumShrines; ++Attempt)
	{
		FVector2D ShrineXY;
		if (Attempt < DuckStageLandmarks::NumClearings)
		{
			const int32 LmIdx = (Attempt * 2 + SpawnLandmarkIdx + 1) % DuckStageLandmarks::NumClearings;
			if (LmIdx == SpawnLandmarkIdx || LmIdx == PortalLandmarkIdx) continue;
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			ShrineXY = DuckStageLandmarks::Clearings[LmIdx] + FVector2D(FMath::Cos(Ang) * 340.f, FMath::Sin(Ang) * 340.f);
		}
		else
		{
			const float Ang = Rng.FRandRange(0.f, 2.f * PI);
			const float Rad = Rng.FRandRange(2800.f, 15500.f);
			ShrineXY = FVector2D(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
		}

		float ShrineZ = 0.f;
		if (!IsSpotFreeForInteractable(ShrineXY, 2000.f, 1400.f, 2600.f, ShrineZ)) continue;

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
