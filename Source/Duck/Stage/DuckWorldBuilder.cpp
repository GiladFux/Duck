#include "Stage/DuckWorldBuilder.h"
#include "Stage/DuckPathfinder.h"
#include "Haven/DuckHaven.h"
#include "Core/DuckParty.h"
#include "Core/DuckCampaign.h"
#include "ProceduralMeshComponent.h"
#include "Boss/DuckBossPortal.h"
#include "World/DuckCraftingStation.h"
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
#include "Core/DuckGameState.h"
#include "Misc/PackageName.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

#include "Stage/DuckHighlandPaths.h"
#include "Stage/DuckRegion.h"

namespace
{
	ADuckCraftingStation* SpawnSanctumForge(ADuckWorldBuilder* Builder)
	{
		UWorld* World = Builder ? Builder->GetWorld() : nullptr;
		if (!World || !Builder->HasAuthority()) return nullptr;

		// Offset safely to the southern flank of the Eastern Exit Apse so it never
		// blocks the central boss lane or NextStagePortal (+3600, 0), while staying
		// lit by the eastern chandelier and processional braziers.
		const float BossFloorTopZ = Builder->BossArenaCenter.Z - 140.f;
		const FVector2D ForgeXY(Builder->BossArenaCenter.X + 3750.f, Builder->BossArenaCenter.Y - 820.f);
		const float ForgeZ = Builder->SampleGroundZ(ForgeXY, BossFloorTopZ);
		const FVector2D FaceTarget(Builder->BossArenaCenter.X + 3150.f, Builder->BossArenaCenter.Y);
		const FRotator Facing = FVector(FaceTarget - ForgeXY, 0.).Rotation();
		const FTransform Pose(Facing, FVector(ForgeXY.X, ForgeXY.Y, ForgeZ));

		ADuckCraftingStation* Forge = World->SpawnActorDeferred<ADuckCraftingStation>(
			ADuckCraftingStation::StaticClass(),
			Pose,
			nullptr,
			nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Forge) return nullptr;

		Forge->StationAction = EDuckStationAction::UpgradeWeapon;
		Forge->FinishSpawning(Pose);
		return Forge;
	}
}

ADuckWorldBuilder::ADuckWorldBuilder()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	// Only while the arena changes
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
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

	FallingLeaves = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("FallingLeaves"));
	FallingLeaves->SetupAttachment(Root);
	FallingLeaves->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FallingLeaves->SetCastShadow(false);
	FallingLeaves->SetCullDistances(3600, 5200);
	FallingLeaves->SetBoundsScale(1.55f);

	for (int32 I = 0; I < 2; ++I)
	{
		UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(
			*FString::Printf(TEXT("GateLamp%d"), I));
		Light->SetupAttachment(Root);
		Light->SetCastShadows(false);
		Light->SetAttenuationRadius(440.f);
		Light->SetLightColor(FLinearColor(1.f, .38f, .095f));
		Light->SetIntensity(3900.f);
		Light->SetSourceRadius(26.f);
		GateLights.Add(Light);
	}

	RiftHalo = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RiftHalo"));
	RiftHalo->SetupAttachment(Root);
	RiftHalo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RiftHalo->SetCastShadow(false);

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
	DOREPLIFETIME(ADuckWorldBuilder, Chapter);
	DOREPLIFETIME(ADuckWorldBuilder, bWild);
	DOREPLIFETIME(ADuckWorldBuilder, ArenaAct);
	DOREPLIFETIME(ADuckWorldBuilder, ArenaActTime);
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
			Sun->SetVolumetricScatteringIntensity(1.18f);
			Sun->SetLightSourceAngle(1.6f);
		}
		for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
		{
			if (UExponentialHeightFogComponent* Fog = It->GetComponent())
			{
				// Keep the combat space clear and separate the far ridges from the canopy.
				Fog->SetFogDensity(0.029f);
				Fog->SetFogHeightFalloff(.39f);
				Fog->SetVolumetricFog(true);
				Fog->SetVolumetricFogDistance(11500.f);
				Fog->SetVolumetricFogExtinctionScale(1.25f);
				Fog->SetStartDistance(850.f);
				Fog->SetVolumetricFogScatteringDistribution(0.32f);
			}
		}
	}
	BuildWorldIfNeeded();

	if (!HasAuthority()) OnRep_StageLayoutSeed();
}

void ADuckWorldBuilder::OnRep_StageLayoutSeed()
{
	BuildWorldIfNeeded();
	if (StageLayoutSeed != 0 && (AppliedSeed != StageLayoutSeed || AppliedChapter != Chapter || bAppliedWild != bWild))
	{
		AppliedSeed = StageLayoutSeed;
		AppliedChapter = Chapter;
		bAppliedWild = bWild;
		FVector2D DummySpawn, DummyPortal;
		FRotator DummyPortalRot;
		int32 DummySpawnIdx = 0, DummyPortalIdx = 0;
		FRandomStream DummyRng;
		RebuildFoliageFromSeed(StageLayoutSeed, DummySpawn, DummyPortal, DummyPortalRot, DummySpawnIdx, DummyPortalIdx, DummyRng);
	}
}

TArray<float> ADuckWorldBuilder::MeasureLand() const
{
	TArray<float> Heights;
	for (int32 I = 0; I < LandPoints; ++I)
	{
		Heights.Add(SampleGroundZ(FVector2D(I % 16 - 7.5, I / 16 - 7.5) * 2100., -99999.f));
	}
	return Heights;
}

float ADuckWorldBuilder::SampleGroundZ(const FVector2D& XY, float FallbackZ) const
{
	FVector DummyNormal = FVector::UpVector;
	return SampleGroundZWithNormal(XY, FallbackZ, DummyNormal);
}

float ADuckWorldBuilder::SampleFloorZ(const FVector& Place, float FallbackZ) const
{
	const FVector2D XY(Place);
	if (FVector Normal; Region && Region->Rock) return SampleNearZ(Place, FallbackZ, Normal);
	const float Ground = SampleGroundZ(XY, FallbackZ);
	double Deck;
	return Region && !IsNearBossArena(Place) && Region->FindDeck(XY, Place.Z, 60., Deck) ? FMath::Max(Ground, float(Deck)) : Ground;
}

float ADuckWorldBuilder::SampleNearZ(const FVector& Place, float FallbackZ, FVector& OutNormal) const
{
	if (!Region || !Region->Rock || IsNearBossArena(Place)) return SampleGroundZWithNormal(FVector2D(Place), FallbackZ, OutNormal);
	float Z = FallbackZ;
	OutNormal = FVector::UpVector;
	return Region->SampleNear(Place, Z, OutNormal) ? Z : FallbackZ;
}

float ADuckWorldBuilder::SampleGroundZWithNormal(const FVector2D& XY, float FallbackZ, FVector& OutNormal) const
{
	OutNormal = FVector::UpVector;
	if (!GetWorld())
	{
		return FallbackZ;
	}

	if (Region && XY.X < BossArenaCenter.X * .5)
	{
		// The height field is the mesh, triangle for triangle, and never sees a cave roof
		float Z = FallbackZ;
		return Region->SampleGround(XY, Z, OutNormal) ? Z : FallbackZ;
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
	for (const TWeakObjectPtr<UStaticMeshComponent>& SceneryRef : ChapterScenery)
	{
		if (const UStaticMeshComponent* Comp = SceneryRef.Get())
		{
			QueryParams.AddIgnoredComponent(Comp);
		}
	}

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

bool ADuckWorldBuilder::IsReachable(const FVector2D& XY) const
{
	if (Region) return Region->IsReachable(XY);
	return XY.Size() <= GetPlayableStageRadius() && SampleGroundZ(XY, -1000.f) >= MinLandZ;
}

bool ADuckWorldBuilder::IsReachable(const FVector& Feet) const
{
	return Region ? Region->IsReachable(Feet) : IsReachable(FVector2D(Feet));
}

FVector ADuckWorldBuilder::GetIslandEntryPoint(const FVector& Loc) const
{
	if (ADuckHaven::IsNear(Loc)) return ADuckHaven::GetEntry();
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
	// Whoever stands on a bridge or an island is not in its way
	double Floor;
	const bool bOnDeck = Region && Region->FindDeck(FVector2D(GroundLoc), GroundLoc.Z, 60., Floor) && FMath::Abs(Floor - GroundLoc.Z) < 60.;
	// Inside a big rock nothing touches its skin, but it lies overhead
	if (Region)
	{
		FCollisionQueryParams Inside(SCENE_QUERY_STAT(DuckInsideRock), true);
		for (const UPrimitiveComponent* Land : {static_cast<UPrimitiveComponent*>(LandscapeMesh), static_cast<UPrimitiveComponent*>(CaveMesh), static_cast<UPrimitiveComponent*>(DeckMesh)}) if (Land) Inside.AddIgnoredComponent(Land);
		FHitResult Over;
		if (GetWorld()->LineTraceSingleByObjectType(Over, GroundLoc + FVector(0., 0., FMath::Clamp(Region->Headroom(GroundLoc) - 100., 200., Region->Rock ? 3600. : 1800.)), GroundLoc + FVector(0.f, 0.f, 20.f), FCollisionObjectQueryParams(ECC_WorldStatic), Inside)
			&& Over.GetActor() == this && Over.GetComponent() && Over.GetComponent()->GetName().StartsWith(TEXT("ChISM"))) return false;
	}
	// Check both the solid hulls and the visible mesh, including protruding roots.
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
				Comp == GreatTreeMesh ||
				(Comp->GetOwner() == this && Comp != StageFloor.Get() && Comp != LandscapeMesh.Get() && Comp != ArenaFloor.Get() && !(bOnDeck && Comp == DeckMesh.Get()))))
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

UStaticMesh* ADuckWorldBuilder::LoadOptionalMesh(const TCHAR* ObjectPath)
{
	if (!ObjectPath || !*ObjectPath) return nullptr;
	FString PackagePath(ObjectPath);
	int32 DotIdx = INDEX_NONE;
	if (PackagePath.FindLastChar(TEXT('.'), DotIdx))
	{
		PackagePath.LeftInline(DotIdx);
	}
	if (!FPackageName::DoesPackageExist(PackagePath)) return nullptr;
	return LoadObject<UStaticMesh>(nullptr, ObjectPath);
}

UMaterialInterface* ADuckWorldBuilder::LoadOptionalMaterial(const TCHAR* ObjectPath)
{
	if (!ObjectPath || !*ObjectPath) return nullptr;
	FString PackagePath(ObjectPath);
	int32 DotIdx = INDEX_NONE;
	if (PackagePath.FindLastChar(TEXT('.'), DotIdx))
	{
		PackagePath.LeftInline(DotIdx);
	}
	if (!FPackageName::DoesPackageExist(PackagePath)) return nullptr;
	return LoadObject<UMaterialInterface>(nullptr, ObjectPath);
}

UInstancedStaticMeshComponent* ADuckWorldBuilder::CreateChapterISM(
	const FName& Name,
	const TCHAR* PrimaryMeshPath,
	const TCHAR* FallbackMeshPath,
	bool bSolidCollision,
	bool bIgnoreCamera,
	bool bCastShadow,
	const TCHAR* OverrideMatPath,
	const TCHAR* OverrideMatSlot1Path)
{
	UStaticMesh* Mesh = LoadOptionalMesh(PrimaryMeshPath);
	if (!Mesh && FallbackMeshPath)
	{
		Mesh = LoadOptionalMesh(FallbackMeshPath);
	}
	if (!Mesh) return nullptr;

	UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, Name);
	if (!ISM) return nullptr;

	ISM->SetStaticMesh(Mesh);
	ISM->SetCollisionObjectType(ECC_WorldStatic);
	if (bSolidCollision)
	{
		ISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		ISM->SetCollisionResponseToAllChannels(ECR_Block);
		if (bIgnoreCamera)
		{
			ISM->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
		ISM->SetNetAddressable();
	}
	else
	{
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	ISM->SetCastShadow(bCastShadow);
	ISM->RegisterComponent();
	ISM->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);

	if (GetNetMode() != NM_DedicatedServer && (OverrideMatPath || OverrideMatSlot1Path))
	{
		UMaterialInterface* Mat0 = LoadOptionalMaterial(OverrideMatPath);
		UMaterialInterface* Mat1 = LoadOptionalMaterial(OverrideMatSlot1Path);
		const int32 NumMats = ISM->GetNumMaterials();
		for (int32 Slot = 0; Slot < NumMats; ++Slot)
		{
			if (Slot == 1 && Mat1)
			{
				ISM->SetMaterial(Slot, Mat1);
			}
			else if (Mat0)
			{
				ISM->SetMaterial(Slot, Mat0);
			}
		}
	}

	ChapterScenery.Add(ISM);
	return ISM;
}

UPointLightComponent* ADuckWorldBuilder::AddChapterPointLight(
	const FName& Name,
	const FVector& WorldLoc,
	FLinearColor Color,
	float Intensity,
	float AttenuationRadius)
{
	if (GetNetMode() == NM_DedicatedServer) return nullptr;
	UPointLightComponent* Light = NewObject<UPointLightComponent>(this, Name);
	if (!Light) return nullptr;
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetLightColor(Color);
	Light->SetIntensity(Intensity);
	Light->SetAttenuationRadius(AttenuationRadius);
	Light->SetCastShadows(false);
	Light->SetSourceRadius(34.f);
	Light->RegisterComponent();
	Light->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Light->SetWorldLocation(WorldLoc);
	ChapterLights.Add(Light);
	return Light;
}

void ADuckWorldBuilder::ApplyChapterBiomeMeshes()
{
	if (!TreesISM) return;
	const TCHAR* PrimaryTree = (Chapter == 2)
		? TEXT("/Game/Duck/Meshes/SM_SnowPine.SM_SnowPine")
		: TEXT("/Game/Duck/Meshes/SM_BlackPine.SM_BlackPine");
	UStaticMesh* TargetMesh = LoadOptionalMesh(PrimaryTree);
	if (!TargetMesh) TargetMesh = LoadOptionalMesh(TEXT("/Game/Duck/Meshes/SM_BlackPine.SM_BlackPine"));
	if (!TargetMesh) TargetMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (TargetMesh && TreesISM->GetStaticMesh() != TargetMesh)
	{
		TreesISM->SetStaticMesh(TargetMesh);
		TreesISM->EmptyOverrideMaterials();
	}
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
	if (UStaticMesh* CustomMesh = LoadOptionalMesh(CustomMeshPath))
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

	ApplyChapterBiomeMeshes();
	AssignMesh(GoldenTreesISM, TEXT("/Game/Duck/Meshes/SM_AmberMaple.SM_AmberMaple"), TEXT("/Game/Duck/Meshes/SM_BlackPine.SM_BlackPine"));
	AssignMesh(RocksISM, TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock"), TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	AssignMesh(PillarsISM, TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	AssignMesh(RuinsArchISM, TEXT("/Game/Duck/Meshes/SM_AbbeyGate.SM_AbbeyGate"), TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"));
	AssignMesh(WatchtowersISM, TEXT("/Game/Duck/Meshes/SM_Belfry.SM_Belfry"), TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"));
	AssignMesh(BraziersISM, TEXT("/Game/Duck/Meshes/SM_Votive.SM_Votive"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	AssignMesh(MonumentsISM, TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument"), TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar"));
	AssignMesh(FallingLeaves, TEXT("/Game/Duck/Meshes/SM_LeafDrift.SM_LeafDrift"), nullptr);
	AssignMesh(GrassISM, TEXT("/Game/Duck/Meshes/SM_Sedge.SM_Sedge"), TEXT("/Engine/BasicShapes/Cone.Cone"));
	AssignMesh(WildflowersISM, TEXT("/Game/Duck/Meshes/SM_WildflowerPatch.SM_WildflowerPatch"), TEXT("/Game/Duck/Meshes/SM_Sedge.SM_Sedge"));

	// Distant canopy motion is sub-pixel and needlessly invalidates virtual shadow maps.
	if (TreesISM) TreesISM->SetWorldPositionOffsetDisableDistance(13500);
	if (GoldenTreesISM) GoldenTreesISM->SetWorldPositionOffsetDisableDistance(13500);
	if (GrassISM)
	{
		GrassISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		GrassISM->SetCastShadow(false);
		GrassISM->SetCullDistances(5600, 7900);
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
		UStaticMesh* GreatMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_Heartwood.SM_Heartwood"));
		if (!GreatMesh) GreatMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_AmberMaple.SM_AmberMaple"));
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
	static constexpr const TCHAR* MeshDistantIslands = TEXT("/Game/Duck/Meshes/SM_MistRange.SM_MistRange");
	static constexpr const TCHAR* MeshRock           = TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock");
	static constexpr const TCHAR* MeshPillar         = TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar");
	static constexpr const TCHAR* MeshRuinsArch      = TEXT("/Game/Duck/Meshes/SM_AbbeyGate.SM_AbbeyGate");
	static constexpr const TCHAR* MeshPier = TEXT("/Game/Duck/Meshes/SM_SanctumPier.SM_SanctumPier");
	static constexpr const TCHAR* MeshBrazier        = TEXT("/Game/Duck/Meshes/SM_Votive.SM_Votive");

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
		TEXT("/Game/Duck/Meshes/SM_BlackPine.SM_BlackPine"),
		TEXT("/Game/Duck/Meshes/SM_AmberMaple.SM_AmberMaple"),
		TEXT("/Game/Duck/Meshes/SM_Heartwood.SM_Heartwood"),
		TEXT("/Game/Duck/Meshes/SM_Belfry.SM_Belfry"),
		TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument"),
		TEXT("/Game/Duck/Meshes/SM_GlacierArch.SM_GlacierArch"),
		TEXT("/Game/Duck/Meshes/SM_GlacierSpire.SM_GlacierSpire"),
		TEXT("/Game/Duck/Meshes/SM_FrozenFloe.SM_FrozenFloe"),
		TEXT("/Game/Duck/Meshes/SM_SnowPine.SM_SnowPine"),
		TEXT("/Game/Duck/Meshes/SM_MoonArch.SM_MoonArch"),
		TEXT("/Game/Duck/Meshes/SM_MoonObelisk.SM_MoonObelisk"),
		TEXT("/Game/Duck/Meshes/SM_MoonBridgePier.SM_MoonBridgePier"),
		TEXT("/Game/Duck/Meshes/SM_CragPeak.SM_CragPeak"),
		TEXT("/Game/Duck/Meshes/SM_BasaltCluster.SM_BasaltCluster"),
		TEXT("/Game/Duck/Meshes/SM_CalderaGate.SM_CalderaGate"),
		TEXT("/Game/Duck/Meshes/SM_VolcanicVent.SM_VolcanicVent"),
		TEXT("/Game/Duck/Meshes/SM_SpireButtress.SM_SpireButtress"),
		TEXT("/Game/Duck/Meshes/SM_SpireGate.SM_SpireGate"),
		TEXT("/Game/Duck/Meshes/SM_CrowThrone.SM_CrowThrone"),
		TEXT("/Game/Duck/Meshes/SM_Arena_GardenFloor.SM_Arena_GardenFloor"),
		TEXT("/Game/Duck/Meshes/SM_Arena_Lantern.SM_Arena_Lantern"),
		TEXT("/Game/Duck/Meshes/SM_Arena_GardenRocks.SM_Arena_GardenRocks"),
		TEXT("/Game/Duck/Meshes/SM_Arena_TeaDeck.SM_Arena_TeaDeck"),
		TEXT("/Game/Duck/Meshes/SM_Arena_HallFloor.SM_Arena_HallFloor"),
		TEXT("/Game/Duck/Meshes/SM_Arena_BoardFloor.SM_Arena_BoardFloor"),
		TEXT("/Game/Duck/Meshes/SM_Arena_Pawn.SM_Arena_Pawn"),
		TEXT("/Game/Duck/Meshes/SM_Arena_PawnBroken.SM_Arena_PawnBroken"),
		TEXT("/Game/Duck/Meshes/SM_Arena_IceTerrace.SM_Arena_IceTerrace"),
		TEXT("/Game/Duck/Meshes/SM_Arena_ForgeFloor.SM_Arena_ForgeFloor"),
		TEXT("/Game/Duck/Meshes/SM_Arena_ForgeIsland.SM_Arena_ForgeIsland"),
		TEXT("/Game/Duck/Meshes/SM_Arena_ForgeAnvil.SM_Arena_ForgeAnvil"),
		TEXT("/Game/Duck/Meshes/SM_Arena_HallSteps.SM_Arena_HallSteps"),
		TEXT("/Game/Duck/Meshes/SM_Arena_HallPier.SM_Arena_HallPier"),
		TEXT("/Game/Duck/Meshes/SM_Arena_ChandelierFallen.SM_Arena_ChandelierFallen") })
	{
		if (UStaticMesh* Mesh = LoadOptionalMesh(Path))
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
			StageFloor = TerrainComp;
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
		StageFloor = AddGroundSurface(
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
			HighlandsHorizon = StageHorizon;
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
			Ocean = OceanComp;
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
			ArenaFloor = BossTerrainComp;
			BossTerrainComp->SetCollisionObjectType(ECC_WorldStatic);
			BossTerrainComp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			BossTerrainComp->SetCollisionResponseToAllChannels(ECR_Block);
			BossTerrainComp->SetCastShadow(false);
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
		ArenaFloor = AddGroundSurface(
			TEXT("BossFloorMain"),
			FVector(BossArenaCenter.X, BossArenaCenter.Y, BossFloorTopZ - 50.f),
			FVector(BossFloorRadius / 48.f, BossFloorRadius / 48.f, 1.f),
			FRotator::ZeroRotator,
			FLinearColor(0.11f, 0.09f, 0.19f, 1.f),
			FLinearColor(0.21f, 0.14f, 0.35f, 1.f));
	}

	BuildSanctumPerimeter();

	// Two broken cloisters flank the dueling circle. The east-west axis stays
	// clear for the party entrance, boss, and exit. All cover blocks spell traces.
	constexpr const TCHAR* SanctumColossus = TEXT("/Game/Duck/Meshes/SM_SanctumColossusPillar.SM_SanctumColossusPillar");
	constexpr const TCHAR* SanctumBrazier = TEXT("/Game/Duck/Meshes/SM_SanctumBrazierTower.SM_SanctumBrazierTower");
	constexpr const TCHAR* Monument = TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument");
	const FVector FloorCenter(BossArenaCenter.X, BossArenaCenter.Y, BossFloorTopZ);
	int32 RuinIndex = 0;
	auto Ruin = [&](const TCHAR* Mesh, FVector Offset, FVector Scale, float Yaw = 0.f)
	{
		UStaticMeshComponent* Piece = AddStylizedProp(*FString::Printf(TEXT("Sanctum_%d"), RuinIndex++), FloorCenter + Offset, Scale,
			FRotator(0.f, Yaw, 0.f), Mesh, MeshPillar, FLinearColor(.12f, .11f, .16f));
		if (Piece) OriginalCourt.Add(Piece);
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
		Ruin(SanctumColossus, FVector(Side * 1960.f, Side * 4310.f, -12.f), FVector(0.85f, 0.85f, 0.92f), Side * 36.f);
		Ruin(Monument, FVector(-Side * 1930.f, Side * 4310.f, -7.f), FVector(1.24f), -Side * 58.f);
		// Off-axis cover leaves clear approaches to the middle. The
		// shorter corner stones give another way to avoid ground quakes.
		for (float End : {-1.f, 1.f})
		{
			Ruin(SanctumColossus, FVector(End * 1280.f, Side * 1680.f, -8.f),
				FVector(0.36f, 0.36f, Side == End ? 0.44f : 0.28f), End * 17.f);
			Ruin(MeshPier, FVector(End * 2110.f, Side * 2020.f, -7.f), FVector(.93f, .94f, 1.12f), Side * 24.f);
			Ruin(MeshRuinsArch, FVector(End * 3420.f, Side * 1770.f, -12.f), FVector(.93f), -End * Side * 32.f);
			Ruin(SanctumBrazier, FVector(End * 2990.f, Side * 1320.f, -8.f), FVector(.78f));
			Ruin(MeshRock, FVector(End * 4020.f, Side * 2710.f, -40.f), FVector(3.6f, 3.2f, 4.8f), End * 45.f);
			Ruin(MeshRock, FVector(End * 4390.f, Side * 2450.f, -30.f), FVector(2.4f, 2.6f, 2.2f), Side * 64.f);
		}

	}

	ConfigureBiomeISMs();

	// =========================================================================
	// 3B. HERO LANDMARK: 68m GOLDEN GREAT-TREE ON THE NORTHERN HIGHLAND BLUFF
	// =========================================================================
	{
		const FVector2D GreatTreeXY(1440.f, -15400.f);
		const float GreatTreeGroundZ = SampleGroundZ(GreatTreeXY, 0.f);
		GreatTreeLocation = FVector(GreatTreeXY.X, GreatTreeXY.Y, GreatTreeGroundZ - 120.f);

		if (GreatTreeMesh)
		{
			GreatTreeMesh->SetWorldLocationAndRotation(GreatTreeLocation, FRotator(0.f, -24.f, 0.f));
			GreatTreeMesh->SetWorldScale3D(FVector(1.55f, 1.55f, 1.60f));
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

		// Sanctum Upgrade Forge beside the eastern exit apse so players can spend boss Gold before advancing
		SpawnSanctumForge(this);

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
	// 3. Clear ALL Biome & Architecture ISMs (Deterministic across Server & Clients)
	if (TreesISM) TreesISM->ClearInstances();
	if (GoldenTreesISM) GoldenTreesISM->ClearInstances();
	if (RocksISM) RocksISM->ClearInstances();
	if (PillarsISM) PillarsISM->ClearInstances();
	if (RuinsArchISM) RuinsArchISM->ClearInstances();
	if (WatchtowersISM) WatchtowersISM->ClearInstances();
	if (BraziersISM) BraziersISM->ClearInstances();
	if (MonumentsISM) MonumentsISM->ClearInstances();
	FallingLeaves->ClearInstances();
	if (GrassISM) GrassISM->ClearInstances();
	if (WildflowersISM) WildflowersISM->ClearInstances();
	SetChapterGeometry();

	if (!IsClassicHighlands())
	{
		RiftHalo->SetVisibility(false);
		BuildDistricts(Seed, OutSpawnXY, OutPortalXY, OutPortalRot);
		DressChapter(0, 0);
		BuildCampaignCourt();
		return;
	}


	const FVector2D GreatTreeXY(1440.f, -15400.f);
	const float GreatTreeGroundZ = SampleGroundZ(GreatTreeXY, 0.f);
	GreatTreeLocation = FVector(GreatTreeXY.X, GreatTreeXY.Y, GreatTreeGroundZ - 120.f);
	GreatTreeMesh->SetWorldLocationAndRotation(GreatTreeLocation, FRotator(0., -24., 0.));
	GreatTreeLight->SetWorldLocation(GreatTreeLocation + FVector(0.f, 0.f, 1550.f));
	GreatTreeMotes->SetWorldLocation(GreatTreeLocation + FVector(0.f, 0.f, 1650.f));
	RiftHalo->SetVisibility(true);

	using namespace DuckStageLandmarks;
	const FJourney Journey = Journeys[Seed % UE_ARRAY_COUNT(Journeys)];
	OutSpawnLandmarkIdx = Journey.Start;
	OutPortalLandmarkIdx = Journey.Rift;
	OutSpawnXY = Clearings[Journey.Start];
	OutPortalXY = Clearings[Journey.Rift];
	const float SpawnGroundZ = SampleGroundZ(OutSpawnXY, 0.f);
	const TArray<const FRoad*> Route = RouteToRift(OutSpawnLandmarkIdx, OutPortalLandmarkIdx);
	auto Outgoing = [](const FRoad& Road, int32 From)
	{
		return (Road.At(Road.A == From ? .12 : .88) - Clearings[From]).GetSafeNormal();
	};
	// Ease the arch toward the destination, keeping the first lamp pair
	// inside the opening even when the road bends away from the rift.
	const FVector2D RiftDirection = (OutPortalXY - OutSpawnXY).GetSafeNormal();
	const FVector2D FirstLeg = Outgoing(*Route[0], OutSpawnLandmarkIdx);
	const double Turn = FMath::RadiansToDegrees(FMath::Atan2(FirstLeg ^ RiftDirection, FirstLeg | RiftDirection));
	const FVector2D SpawnSight2D = FirstLeg.GetRotated(FMath::Clamp(Turn * .45, -8., 8.));
	SpawnFacingRotation = FVector(SpawnSight2D, 0.).Rotation();
	OutPortalRot = FVector(Outgoing(*Route.Last(), OutPortalLandmarkIdx), 0.).Rotation();

	// Echo the portal wheel on the skyline. Facing the party's starting
	// court keeps the silhouette round from the first bend on every route.
	if (!RiftHalo->GetStaticMesh())
	{
		RiftHalo->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_PortalRuneRing.SM_PortalRuneRing")));
	}
	RiftHalo->SetWorldLocationAndRotation(FVector(OutPortalXY, SampleGroundZ(OutPortalXY) + 3020.f),
		FVector(-RiftDirection, 0.).Rotation());
	RiftHalo->SetWorldScale3D(FVector(6.2));

	// Use the same 24 chords per road as the terrain. Reserve both the walking
	// surface and the first long view through the arch before placing trees.
	TArray<TPair<FVector2D, FVector2D>> Segments;
	for (const FRoad& Road : Roads)
	{
		for (int32 Step = 0; Step < 24; ++Step)
		{
			Segments.Emplace(Road.At(Step / 24.), Road.At((Step + 1) / 24.));
		}
	}
	auto OnRoad = [&](const FVector2D& XY, double Radius)
	{
		for (const auto& Segment : Segments)
		{
			const FVector2D Delta = Segment.Value - Segment.Key;
			const FVector2D Offset = XY - Segment.Key;
			const double T = FMath::Clamp((Offset | Delta) / Delta.SizeSquared(), 0., 1.);
			if ((Offset - T * Delta).SizeSquared() < Radius * Radius) return true;
		}
		return false;
	};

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
	TArray<TPair<FVector2D, FVector2D>> WatchtowerDoorways;

	auto IsBlockedBySightline = [&](const FVector2D& XY, double Pad = 0.0) -> bool
	{
		// Keep the Abbey Gate opening sightline, rift halo window, and every Belfry doorway unobstructed.
		const FVector2D FromSpawn = XY - OutSpawnXY;
		const double AlongRift = FromSpawn | RiftDirection;
		if (AlongRift > 0.0 && AlongRift < 10500.0 && FMath::Abs(FromSpawn ^ RiftDirection) < 800.0 + Pad)
		{
			return true;
		}
		if ((FromSpawn | SpawnSight2D) > 0.0 && FromSpawn.Size() < 7500.0 && FMath::Abs(FromSpawn ^ SpawnSight2D) < 920.0 + Pad)
		{
			return true;
		}
		for (const auto& Door : WatchtowerDoorways)
		{
			const FVector2D FromTower = XY - Door.Key;
			const double AlongDoor = FromTower | Door.Value;
			if (AlongDoor > -250.0 && AlongDoor < 2650.0 && FMath::Abs(FromTower ^ Door.Value) < 920.0 + Pad)
			{
				return true;
			}
		}
		return false;
	};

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
			const float MinSep = (CandidateScale + Other.Z) * 265.f;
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
		const double YawRad = FMath::DegreesToRadians(static_cast<double>(YawDeg));
		WatchtowerDoorways.Emplace(XY, FVector2D(FMath::Cos(YawRad), FMath::Sin(YawRad)));
		return true;
	};

	auto PlacePillar = [&](const FVector2D& XY, float YawDeg, float ScaleXY, float ScaleZ) -> bool
	{
		if (!PillarsISM || XY.Size() > 16900.f) return false;
		FVector Normal = FVector::UpVector;
		const float GZ = SampleGroundZWithNormal(XY, -500.f, Normal);
		if (GZ < -180.f || Normal.Z < 0.75f) return false;
		PillarsISM->AddInstance(FTransform{
			FRotator{OutRng.FRandRange(-2.5f, 2.5f), YawDeg, OutRng.FRandRange(-2.5f, 2.5f)},
			FVector(XY.X, XY.Y, GZ - 14.f),
			FVector(ScaleXY, ScaleXY, ScaleZ)}, true);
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
			if (FlowerXY.Size() > 17100.f || OnRoad(FlowerXY, 325.)) continue;
			FVector Normal = FVector::UpVector;
			const float GZ = SampleGroundZWithNormal(FlowerXY, -500.f, Normal);
			if (GZ < -175.f || Normal.Z < 0.74f) continue;
			const float Sc = OutRng.FRandRange(MinScale, MaxScale);
			FTransform Patch{
				FRotator{OutRng.FRandRange(-1.f, 1.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-1.f, 1.f)},
				FVector(FlowerXY.X, FlowerXY.Y, GZ - 7.f),
				FVector(Sc, Sc, Sc * OutRng.FRandRange(0.60f, 0.92f))};
			Patch.SetRotation(GroundCoverRotation(Normal) * Patch.GetRotation());
			WildflowersISM->AddInstance(Patch, true);
		}
	};

	auto TryPlaceUnifiedTree = [&](UInstancedStaticMeshComponent* TargetISM, const FVector2D& TreeXY, float MinScale, float MaxScale, bool bAllowNearClearing) -> bool
	{
		if (!TargetISM || TreeXY.Size() > 17000.f) return false;
		if (FVector2D::Distance(TreeXY, OutSpawnXY) < 1100.f) return false;
		if (FVector2D::Distance(TreeXY, OutPortalXY) < 1200.f) return false;
		if (!bAllowNearClearing && IsInsideAnyClearing(TreeXY, 1480.f)) return false;
		if (OnRoad(TreeXY, 580.)) return false;
		if (IsBlockedBySightline(TreeXY, 0.0)) return false;

		// Keep a 1750 uu golden grove buffer around the Great-Tree free of dark pines.
		if (TargetISM == TreesISM && FVector2D::Distance(TreeXY, GreatTreeXY) < 1750.f)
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

		TargetISM->AddInstance(FTransform{
			FRotator{OutRng.FRandRange(-3.f, 3.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-3.f, 3.f)},
			FVector(TreeXY.X, TreeXY.Y, GroundZ - 16.f),
			FVector(Scale, Scale, Scale * OutRng.FRandRange(0.92f, 1.14f))}, true);
		if (TargetISM == GoldenTreesISM && GetNetMode() != NM_DedicatedServer)
		{
			FallingLeaves->AddInstance(FTransform(FRotator::ZeroRotator, FVector(TreeXY, GroundZ), FVector(Scale)), true);
		}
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

		// Light pools on the carved jambs, following the new gate on each run.
		for (int32 I = 0; I < GateLights.Num(); ++I)
		{
			const double Side = I == 0 ? -1. : 1.;
			const FVector2D Lamp = ArchXY + Right2D * (455. * Side) - SpawnSight2D * 255.;
			const bool bPlaced = PlaceBrazier(Lamp, SpawnFacingRotation.Yaw - 15. * Side, 1.05f);
			GateLights[I]->SetVisibility(bPlaced);
			GateLights[I]->SetWorldLocation(FVector(Lamp, SampleGroundZ(Lamp) + 211.f));
		}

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
	// 3B. BOSS RIFT CLEARING (Ceremonial Colonnade: Gate + 6 Braziers)
	// =========================================================================
	{
		const FVector PortalFwd = OutPortalRot.Vector().GetSafeNormal2D();
		const FVector2D PortalFwd2D(PortalFwd.X, PortalFwd.Y);
		const FVector2D PortalRight2D(-PortalFwd2D.Y, PortalFwd2D.X);

		// One tall gate and a diminishing line of fire lead into the rift.
		PlaceArch(OutPortalXY + PortalFwd2D * 1120., OutPortalRot.Yaw, 1.55f);
		for (double Side : {-1., 1.})
		{
			PlacePillar(OutPortalXY - PortalFwd2D * 320. + PortalRight2D * (780. * Side), OutPortalRot.Yaw, 3.1f, 5.6f);
			for (int32 Row = 0; Row < 3; ++Row)
			{
				PlaceBrazier(OutPortalXY + PortalFwd2D * (240. + Row * 320.) +
					PortalRight2D * (Side * (325. + Row * 44.)), OutPortalRot.Yaw, 1.3f - Row * .16f);
			}
		}
	}

	// Each site retains its role across runs. Keep the plaza center open for
	// crossroads combat and put the vault landmark against the outer bank.
	for (int32 Site = 0; Site < NumClearings; ++Site)
	{
		if (Site == OutSpawnLandmarkIdx || Site == OutPortalLandmarkIdx) continue;
		const FVector2D Center = Clearings[Site];
		const FVector2D Inward = Site == 1 ? FVector2D(1., 0.) : (Clearings[1] - Center).GetSafeNormal();
		const FVector2D Right(-Inward.Y, Inward.X);
		const float Yaw = FVector(Inward, 0.).Rotation().Yaw;
		const FVector2D Back = Center - Inward * 915.;
		if (Site == 1)
		{
			// The broken chapter house stands west of the four-way junction.
			PlaceMonument(Back, Yaw, 1.45f);
			for (double Side : {-1., 1.})
			{
				PlaceArch(Back - Inward * 820. + Right * Side * 715., Yaw, 1.27f, 55.f);
				PlacePillar(Back + Right * Side * 660., Yaw, 1.7f, Side > 0. ? 2.4f : 1.1f);
			}
		}
		else if (Site == 3 || Site == 4 || Site == 6)
		{
			// The eastern keep and its two smaller coastal signal towers.
			PlaceWatchtower(Back, Yaw, Site == 3 ? 2.05f : 1.32f);
			for (int32 I = 0; I < 4; ++I)
			{
				const FVector2D Pier = Back + Right * (540. + I * 245.) + Inward * (I * 130.);
				if (!OnRoad(Pier, 470.)) PlacePillar(Pier, Yaw, 1.65f, 2.6f - .56f * I);
			}
		}
		else
		{
			// A low memorial orchard below the canopy, taller burial stones on the coast.
			PlaceMonument(Back, Yaw, Site == 2 ? .86f : 1.28f);
			for (double Side : {-1., 1.})
			{
				for (int32 I = 0; I < 3; ++I)
				{
					const FVector2D Stone = Back + Right * Side * (500. + 235. * I) + Inward * (125. * I * I);
					if (!OnRoad(Stone, 440.)) PlacePillar(Stone, Yaw, 1.15f, (Site == 2 ? .78f : 1.65f) - I * .22f);
					PlaceWildflowerCluster(Stone, 7, 85.f, 260.f);
				}
			}
		}
	}

	// Paired flames mark the outgoing fork. Single lamps follow bends, with
	// a gold grove on the verge. Other roads remain open for exploration.
	TArray<FVector2D> RoadAnchorPoints;
	int32 From = OutSpawnLandmarkIdx;
	for (const FRoad* Road : Route)
	{
		const int32 Count = FMath::RoundToInt(FVector2D::Distance(Clearings[Road->A], Clearings[Road->B]) / 2150.);
		for (int32 Step = 1; Step < Count; ++Step)
		{
			const double T = double(Step) / Count;
			const double Sample = From == Road->A ? T : 1. - T;
			const FVector2D Mid = Road->At(Sample);
			const FVector2D Across = Road->Direction(Sample).GetRotated(90.);
			RoadAnchorPoints.Add(Mid);
			for (double Side : {-1., 1.})
			{
				if (Side < 0. && Step != 1) continue;
				const FVector2D Lamp = Mid + Across * Side * 435.;
				if (!IsClearOfStructures(Lamp, 200.f)) continue;
				PlaceBrazier(Lamp, FVector(Across, 0.).Rotation().Yaw, Step == 1 ? .92f : .67f);
				PlaceWildflowerCluster(Lamp, 4, 50.f, 180.f);
			}
		}
		From = From == Road->A ? Road->B : Road->A;
	}

	// =========================================================================
	// 3D. SCULPTED INTER-ROAD HIGHLAND CRAG RIDGES (BREAKS LONG OPEN SIGHTLINES!)
	// Placed before trees/rocks so groves naturally cluster around crag bases.
	// =========================================================================
	if (LoadOptionalMesh(TEXT("/Game/Duck/Meshes/SM_CragPeak.SM_CragPeak")))
	{
		if (UInstancedStaticMeshComponent* CragsISM = CreateChapterISM(
			*FString::Printf(TEXT("HighlandsCrags_%d"), Seed),
			TEXT("/Game/Duck/Meshes/SM_CragPeak.SM_CragPeak"),
			nullptr,
			true,
			true,
			true,
			TEXT("/Game/Duck/Materials/Campaign/MI_HighlandsCrag.MI_HighlandsCrag"),
			TEXT("/Game/Duck/Materials/Campaign/MI_HighlandsCragTop.MI_HighlandsCragTop")))
		{
			TArray<FVector2D> PlacedCrags;
			const int32 TargetCrags = OutRng.RandRange(6, 9);
			for (int32 Attempt = 0; Attempt < 360 && PlacedCrags.Num() < TargetCrags; ++Attempt)
			{
				const float Ang = Attempt * 2.399963f + OutRng.FRandRange(-0.22f, 0.22f);
				const float Rad = FMath::Lerp(2400.f, 14800.f, FMath::Sqrt(OutRng.FRand()));
				const FVector2D CragXY(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
				if (IsInsideAnyClearing(CragXY, 1850.f) || OnRoad(CragXY, 1150.)) continue;
				if (IsBlockedBySightline(CragXY, 480.0)) continue;
				if (FVector2D::Distance(CragXY, GreatTreeXY) < 2500.f) continue;
				if (!IsClearOfStructures(CragXY, 850.f)) continue;

				bool bNearCrag = false;
				for (const FVector2D& Existing : PlacedCrags)
				{
					if (FVector2D::Distance(CragXY, Existing) < 3500.f) { bNearCrag = true; break; }
				}
				if (bNearCrag) continue;

				float GroundZ = 0.f;
				FVector Normal = FVector::UpVector;
				if (!IsValidScatterXY(CragXY, GroundZ, Normal, 2200.f, 2200.f) || Normal.Z < 0.72f) continue;

				const float ScaleXY = OutRng.FRandRange(0.64f, 0.96f);
				const float ScaleZ = OutRng.FRandRange(0.56f, 0.88f);
				CragsISM->AddInstance(FTransform{
					FRotator{OutRng.FRandRange(-3.f, 3.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-3.f, 3.f)},
					FVector(CragXY.X, CragXY.Y, GroundZ - 55.f),
					FVector(ScaleXY, ScaleXY * OutRng.FRandRange(0.88f, 1.14f), ScaleZ)}, true);
				PlacedCrags.Add(CragXY);
				PlacedStructures.Add(FVector(CragXY.X, CragXY.Y, 740.f * ScaleXY));
			}
		}
	}

	// =========================================================================
	// 3E. ROADSIDE CORRIDOR FRAMING + MIXED AUTUMN WOODLANDS (LESS OPEN HIGHLANDS!)
	// Frame all 11 highland roads with alternating autumn thickets, mossy boulders,
	// and weathered ruin pillars while keeping roadbeds, clearings & sightlines open.
	// =========================================================================
	int32 GoldenTreeCount = GoldenTreesISM ? GoldenTreesISM->GetInstanceCount() : 0;
	int32 DarkTreesPlaced = 0;
	int32 OutcropsPlaced = 0;

	const int32 TargetGoldenTrees = OutRng.RandRange(105, 120);
	const int32 TargetDarkTrees = OutRng.RandRange(145, 165);
	const int32 TargetOutcrops = OutRng.RandRange(72, 84);

	auto TryPlaceRoadsideBoulder = [&](const FVector2D& CragXY, float MinHeroScale, float MaxHeroScale) -> bool
	{
		if (!RocksISM || OutcropsPlaced >= TargetOutcrops) return false;
		if (IsInsideAnyClearing(CragXY, 1480.f) || OnRoad(CragXY, 640.) || IsBlockedBySightline(CragXY, 120.0)) return false;
		if (!IsClearOfStructures(CragXY, 360.f)) return false;

		float GroundZ = 0.f;
		FVector Normal = FVector::UpVector;
		if (!IsValidScatterXY(CragXY, GroundZ, Normal)) return false;
		if (Normal.Z < 0.68f) return false;

		for (const FVector& Tree : PlacedTrees)
		{
			const float DX = CragXY.X - Tree.X;
			const float DY = CragXY.Y - Tree.Y;
			if ((DX * DX + DY * DY) < (360.f * 360.f)) return false;
		}
		for (const FVector& Rock : PlacedRocks)
		{
			const float DX = CragXY.X - Rock.X;
			const float DY = CragXY.Y - Rock.Y;
			if ((DX * DX + DY * DY) < (820.f * 820.f)) return false;
		}

		const float HeroScale = OutRng.FRandRange(MinHeroScale, MaxHeroScale);
		const FVector HeroScale3D{
			HeroScale * OutRng.FRandRange(0.92f, 1.18f),
			HeroScale * OutRng.FRandRange(0.88f, 1.14f),
			HeroScale * OutRng.FRandRange(0.90f, 1.24f)};
		RocksISM->AddInstance(FTransform{
			FRotator{OutRng.FRandRange(-9.f, 9.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-9.f, 9.f)},
			FVector(CragXY.X, CragXY.Y, GroundZ - 28.f),
			HeroScale3D}, true);
		PlacedRocks.Add(FVector(CragXY.X, CragXY.Y, HeroScale));
		OutcropsPlaced++;

		const int32 SubCount = OutRng.RandRange(2, 3);
		const float SubBaseAng = OutRng.FRandRange(0.f, 2.f * PI);
		for (int32 s = 0; s < SubCount; ++s)
		{
			const float SubAng = SubBaseAng + (2.f * PI / SubCount) * s + OutRng.FRandRange(-0.42f, 0.42f);
			const float SubDist = OutRng.FRandRange(170.f, 300.f);
			const FVector2D SubXY = CragXY + FVector2D(FMath::Cos(SubAng) * SubDist, FMath::Sin(SubAng) * SubDist);
			if (OnRoad(SubXY, 560.) || IsInsideAnyClearing(SubXY, 1420.f)) continue;
			FVector SubN = FVector::UpVector;
			const float SubZ = SampleGroundZWithNormal(SubXY, -500.f, SubN);
			if (SubZ < -180.f) continue;

			const float SubSc = OutRng.FRandRange(0.58f, 1.05f);
			RocksISM->AddInstance(FTransform{
				FRotator{OutRng.FRandRange(-12.f, 12.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-12.f, 12.f)},
				FVector(SubXY.X, SubXY.Y, SubZ - 18.f),
				FVector{SubSc * OutRng.FRandRange(0.9f, 1.18f), SubSc * OutRng.FRandRange(0.88f, 1.15f), SubSc * OutRng.FRandRange(0.82f, 1.10f)}}, true);
		}

		PlaceWildflowerCluster(CragXY, OutRng.RandRange(3, 5), 210.f, 420.f, 0.85f, 1.35f);
		return true;
	};

	// Sacred golden tree ring around the Great-Tree (R=1150..2150 uu)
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
	}

	// Roadside corridor framing along ALL 11 highland roads (680..1240 cm verge)
	for (int32 RoadIdx = 0; RoadIdx < UE_ARRAY_COUNT(Roads); ++RoadIdx)
	{
		const FRoad& Road = Roads[RoadIdx];
		for (int32 Step = 2; Step <= 10; ++Step)
		{
			const double T = Step / 12.0;
			const FVector2D Mid = Road.At(T);
			const FVector2D Dir = Road.Direction(T);
			const FVector2D Across = Dir.GetRotated(90.0);
			const float RoadYaw = FVector(Dir, 0.0).Rotation().Yaw;

			for (double Side : { -1.0, 1.0 })
			{
				const float Offset = OutRng.FRandRange(680.f, 1220.f);
				const FVector2D BankXY = Mid + Across * (Side * Offset);
				if (IsInsideAnyClearing(BankXY, 1480.f) || OnRoad(BankXY, 580.) || IsBlockedBySightline(BankXY, 80.0)) continue;

				// Alternating dense autumn maples & dark pine thickets framing the pass
				const bool bPreferGold = ((RoadIdx + Step + (Side > 0.0 ? 1 : 0)) % 3 == 0);
				if (bPreferGold && GoldenTreesISM && GoldenTreeCount < TargetGoldenTrees)
				{
					if (TryPlaceUnifiedTree(GoldenTreesISM, BankXY, 0.96f, 1.52f, false))
					{
						GoldenTreeCount++;
						const float Ahead = OutRng.FRandRange(-420.f, 420.f), Aside = OutRng.FRandRange(220.f, 460.f);
						const FVector2D Companion = BankXY + Dir * Ahead + Across * (Side * Aside);
						if (GoldenTreeCount < TargetGoldenTrees && TryPlaceUnifiedTree(GoldenTreesISM, Companion, 0.88f, 1.38f, false))
						{
							GoldenTreeCount++;
						}
					}
				}
				else if (TreesISM && DarkTreesPlaced < TargetDarkTrees)
				{
					if (TryPlaceUnifiedTree(TreesISM, BankXY, 0.96f, 1.66f, false))
					{
						DarkTreesPlaced++;
						const float Ahead = OutRng.FRandRange(-440.f, 440.f), Aside = OutRng.FRandRange(240.f, 480.f);
						const FVector2D Companion = BankXY + Dir * Ahead + Across * (Side * Aside);
						if (DarkTreesPlaced < TargetDarkTrees && TryPlaceUnifiedTree(TreesISM, Companion, 0.90f, 1.54f, false))
						{
							DarkTreesPlaced++;
						}
					}
				}

				// Mossy highland boulder walls hugging bends along the road verge
				if ((Step + RoadIdx) % 3 == 1 && OutcropsPlaced < (TargetOutcrops * 55) / 100)
				{
					const float Aside = OutRng.FRandRange(700.f, 1120.f), Ahead = OutRng.FRandRange(-280.f, 280.f);
					const FVector2D RockXY = Mid + Across * (Side * Aside) + Dir * Ahead;
					TryPlaceRoadsideBoulder(RockXY, 1.25f, 1.85f);
				}

				// Broken mossy abbey ruin pillars marking scenic roadside passes
				if ((Step == 4 || Step == 8) && ((RoadIdx + (Side > 0.0 ? 1 : 0)) % 2 == 0))
				{
					const FVector2D PillarXY = Mid + Across * (Side * OutRng.FRandRange(690.f, 960.f));
					if (!OnRoad(PillarXY, 640.) && !IsInsideAnyClearing(PillarXY, 1520.f) && !IsBlockedBySightline(PillarXY, 140.0) &&
						IsClearOfStructures(PillarXY, 460.f))
					{
						bool bClearTrees = true;
						for (const FVector& Tree : PlacedTrees)
						{
							if (FVector2D::DistSquared(PillarXY, FVector2D(Tree)) < FMath::Square(320.f)) { bClearTrees = false; break; }
						}
						if (bClearTrees)
						{
							const float Girth = OutRng.FRandRange(1.08f, 1.48f), Tall = OutRng.FRandRange(1.25f, 2.35f);
							PlacePillar(PillarXY, RoadYaw + (Side > 0.0 ? -90.f : 90.f), Girth, Tall);
						}
					}
				}
			}
		}
	}

	// Golden groves hugging lit route anchors & filling sunlit inter-road meadow wedges (~105-120 total)
	if (GoldenTreesISM)
	{
		for (const FVector2D& RoadPt : RoadAnchorPoints)
		{
			if (GoldenTreeCount >= TargetGoldenTrees) break;
			const int32 Flanking = OutRng.RandRange(2, 4);
			for (int32 f = 0; f < Flanking && GoldenTreeCount < TargetGoldenTrees; ++f)
			{
				const float Ang = OutRng.FRandRange(0.f, 2.f * PI);
				const float Dist = OutRng.FRandRange(640.f, 1650.f);
				if (TryPlaceUnifiedTree(GoldenTreesISM, RoadPt + FVector2D(FMath::Cos(Ang) * Dist, FMath::Sin(Ang) * Dist), 0.92f, 1.55f, false))
				{
					GoldenTreeCount++;
				}
			}
		}

		// Northern highland golden groves first, then inter-road autumn wedges across the island
		for (int32 Attempt = 0; Attempt < 1400 && GoldenTreeCount < TargetGoldenTrees; ++Attempt)
		{
			const float Ang = OutRng.FRandRange(0.f, 2.f * PI);
			const float Rad = FMath::Lerp(1600.f, 16200.f, FMath::Sqrt(OutRng.FRand()));
			const FVector2D CandidateXY(FMath::Cos(Ang) * Rad, FMath::Sin(Ang) * Rad);
			if (Attempt < 650 && CandidateXY.Y > -1800.f) continue;
			if (TryPlaceUnifiedTree(GoldenTreesISM, CandidateXY, 0.90f, 1.60f, false))
			{
				GoldenTreeCount++;
			}
		}
	}

	// Ancient Dark Pines (TreesISM): ~145-165 forming enclosed inter-road woodlands & ridge walls
	if (TreesISM)
	{
		const int32 NumGroves = 52;
		for (int32 g = 0; g < NumGroves && DarkTreesPlaced < TargetDarkTrees; ++g)
		{
			const float GroveAngle = (2.f * PI / NumGroves) * g + OutRng.FRandRange(-0.24f, 0.24f);
			const float GroveRadius = FMath::Lerp(1800.f, 16400.f, FMath::Sqrt(OutRng.FRandRange(0.04f, 0.98f)));
			const FVector2D GroveCenter(FMath::Cos(GroveAngle) * GroveRadius, FMath::Sin(GroveAngle) * GroveRadius);

			const int32 TreesInGrove = OutRng.RandRange(3, 6);
			for (int32 t = 0; t < TreesInGrove && DarkTreesPlaced < TargetDarkTrees; ++t)
			{
				for (int32 Retry = 0; Retry < 4; ++Retry)
				{
					const float LocalAngle = OutRng.FRandRange(0.f, 2.f * PI);
					const float LocalDist = (t == 0) ? OutRng.FRandRange(40.f, 200.f) : OutRng.FRandRange(440.f, 1240.f);
					const FVector2D TreeXY = GroveCenter + FVector2D(FMath::Cos(LocalAngle) * LocalDist, FMath::Sin(LocalAngle) * LocalDist);
					if (TryPlaceUnifiedTree(TreesISM, TreeXY, 0.95f, 1.76f, false))
					{
						DarkTreesPlaced++;
						break;
					}
				}
			}
		}

		for (int32 Attempt = 0; Attempt < 1600 && DarkTreesPlaced < TargetDarkTrees; ++Attempt)
		{
			const float Angle = OutRng.FRandRange(0.f, 2.f * PI);
			const float Radius = FMath::Lerp(1600.f, 16600.f, FMath::Sqrt(OutRng.FRand()));
			if (TryPlaceUnifiedTree(TreesISM, FVector2D(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius), 0.92f, 1.74f, false))
			{
				DarkTreesPlaced++;
			}
		}
	}

	// =========================================================================
	// 3F. NATURAL GEOLOGICAL ROCK OUTCROPS (~72-84 Hero Crags + Nested Base Rocks + Wildflowers)
	// =========================================================================
	if (RocksISM)
	{
		for (int32 Attempt = 0; Attempt < 1300 && OutcropsPlaced < TargetOutcrops; ++Attempt)
		{
			const float Angle = Attempt * 2.399963f + OutRng.FRandRange(-0.28f, 0.28f);
			const float Radius = FMath::Lerp(1700.f, 16700.f, FMath::Sqrt(OutRng.FRand()));
			const FVector2D CragXY(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius);
			TryPlaceRoadsideBoulder(CragXY, 1.45f, 2.25f);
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
				if (OnRoad(GrassXY, 350.) || !IsValidScatterXY(GrassXY, GroundZ, Normal, 550.f, 650.f)) continue;
				if (Normal.Z < 0.72f) continue;

				const float GrassScale = OutRng.FRandRange(0.90f, 1.65f);
				FTransform Tuft{
					FRotator{OutRng.FRandRange(-3.f, 3.f), OutRng.FRandRange(0.f, 360.f), OutRng.FRandRange(-3.f, 3.f)},
					FVector(GrassXY.X, GrassXY.Y, GroundZ - 5.f),
					FVector(GrassScale, GrassScale, GrassScale * OutRng.FRandRange(0.62f, 0.95f))};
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
		Understory.Reserve(18000);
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

		// A jittered meadow carpet fills the gaps between the old clumps.
		// Leave bare soil at gates, on paths and on steep exposed stone.
		for (int32 X = -73; X <= 73; ++X)
		{
			for (int32 Y = -73; Y <= 73; ++Y)
			{
				const FVector2D XY{X * 232. + Meadow.FRandRange(-100.f, 100.f),
					Y * 232. + Meadow.FRandRange(-100.f, 100.f)};
				if (XY.SizeSquared() > FMath::Square(16900.) || IsInsideAnyClearing(XY, 1490.f) || OnRoad(XY, 390.)) continue;
				FVector Normal;
				float Z;
				if (!IsValidScatterXY(XY, Z, Normal) || Normal.Z < .90) continue;
				const float Growth = .55f + .19f * FMath::Sin(XY.X * .003 + XY.Y * .001)
					+ .16f * FMath::Cos(XY.Y * .005);
				const float Width = Meadow.FRandRange(1.12f, 1.64f);
				const FQuat TuftYaw(FVector::UpVector, Meadow.FRandRange(0.f, 2.f * PI));
				Understory.Emplace(GroundCoverRotation(Normal) * TuftYaw, FVector(XY, Z - 6.),
					FVector(Width, Width, Growth * Meadow.FRandRange(.8f, 1.23f)));
			}
		}

		// Uneven pockets at the drip line leave the trunks visible.
		for (const FVector& Tree : PlacedTrees)
		{
			const float Angle = Meadow.FRandRange(0.f, 2.f * PI);
			const FVector2D Offset = FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * (260.f * Tree.Z);
			ScatterTufts(FVector2D(Tree) + Offset, 155.f, Meadow.RandRange(6, 12));
		}

		// Broken grass verges follow the bends on every trail.
		for (const FRoad& Road : Roads)
		{
			for (int32 Step = 3; Step < 38; ++Step)
			{
				const double T = Step / 40.;
				const double Side = Meadow.FRand() < .5f ? -1. : 1.;
				const FVector2D Edge = Road.At(T) + Road.Direction(T).GetRotated(90.) * (Side * 495.);
				if (!IsInsideAnyClearing(Edge, 1450.f)) ScatterTufts(Edge, 125.f, Meadow.RandRange(3, 6));
			}
		}
		GrassISM->AddInstances(Understory, false, true, false);
	}
	DressChapter(Journey.Start, Journey.Rift);
	BuildCampaignCourt();
}

void ADuckWorldBuilder::GenerateStageLayout(int32 StageIndex, int32 NewSeed)
{
	// Replay any authored journey of the original Highlands independently of the campaign.
	AssembleLayout(StageIndex, NewSeed, 0);
}

void ADuckWorldBuilder::AssembleLayout(int32 StageIndex, int32 NewSeed, uint8 InChapter)
{
	BuildWorldIfNeeded();

	// Encode the opening choice in the replicated seed. Clients need no
	// ordering guarantee between stage index and layout replication.
	using namespace DuckStageLandmarks;
	int32 CleanSeed = FMath::Max(NewSeed & MAX_int32, 1);
	if (InChapter != 0) CleanSeed = PickLayoutSeed(CleanSeed);
	else if (StageIndex == 1)
	{
		const int32 Slot = CleanSeed % UE_ARRAY_COUNT(Journeys);
		CleanSeed += Slot % OpeningCount - Slot;
		if (CleanSeed == 0) CleanSeed = UE_ARRAY_COUNT(Journeys);
	}
	StageLayoutSeed = CleanSeed;
	Chapter = InChapter;
	ArenaAct = 0;
	ArenaActTime = 0.f;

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

	// Clean stale Highland Forges before rebuilding stage interactables;
	// preserve the single Sanctum Boss Arena Forge (cleaning any duplicates).
	bool bHasSanctumForge = false;
	TArray<ADuckCraftingStation*> StationsToDestroy;
	for (TActorIterator<ADuckCraftingStation> It(GetWorld()); It; ++It)
	{
		ADuckCraftingStation* Station = *It;
		if (!Station) continue;
		if (IsNearBossArena(Station->GetActorLocation()))
		{
			if (!bHasSanctumForge)
			{
				bHasSanctumForge = true;
			}
			else
			{
				StationsToDestroy.Add(Station);
			}
		}
		else
		{
			StationsToDestroy.Add(Station);
		}
	}
	for (ADuckCraftingStation* Station : StationsToDestroy)
	{
		Station->Destroy();
	}
	if (!bHasSanctumForge)
	{
		SpawnSanctumForge(this);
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

	// Its movement is not replicated: a client who still knows the old rift would keep seeing it there
	if (IsValid(StageBossPortal) && FVector::DistSquared(StageBossPortal->GetActorLocation(), PortalPos) > 1.)
	{
		StageBossPortal->Destroy();
		StageBossPortal = nullptr;
	}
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
		StageBossPortal->SetChapter(Chapter);
		StageBossPortal->SetPortalActive(true);
	}
	PlaceLoopPortal(PortalPos, PortalRot);
	if (NextStagePortal)
	{
		NextStagePortal->SetChapter(Chapter);
		NextStagePortal->SetPortalActive(false);
	}

	RewardStream = Rng;
	RewardStage = StageIndex;
	PlaceStageRewards();
}

void ADuckWorldBuilder::PlaceLoopPortal(const FVector& PortalPos, const FRotator& PortalRot)
{
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS || !DuckCampaign::IsFinale(GS->StageIndex))
	{
		if (IsValid(LoopPortal)) LoopPortal->Destroy();
		LoopPortal = nullptr;
		return;
	}

	// Beside the boss rift, on the side with the flattest and emptiest ground
	const FVector Forward = PortalRot.Vector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckLoopPortal), false, StageBossPortal);
	Query.AddIgnoredActor(LoopPortal);
	FVector Best = PortalPos + Right * 760.;
	double BestScore = MAX_dbl;
	for (const double Side : {760., -760., 860., -860., 960., -960.})
	{
		for (const double Ahead : {180., 0., 420.})
		{
			FVector Spot = PortalPos + Right * Side + Forward * Ahead;
			Spot.Z = SampleGroundZ(FVector2D(Spot), PortalPos.Z - 4000.f);
			double Score = 4. * FMath::Abs(Spot.Z - PortalPos.Z) + 0.1 * (FMath::Abs(Side) - 760.) + 0.05 * FMath::Abs(Ahead - 180.);
			for (const FVector& Edge : {Right * 190., Right * -190., Forward * 260.})
			{
				Score += 3. * FMath::Abs(SampleGroundZ(FVector2D(Spot + Edge), PortalPos.Z - 4000.f) - Spot.Z);
			}
			if (GetWorld()->OverlapAnyTestByChannel(Spot + FVector(0., 0., 230.), PortalRot.Quaternion(), ECC_Pawn,
				FCollisionShape::MakeBox(FVector(170., 210., 170.)), Query)) Score += 500.;
			if (Score < BestScore)
			{
				BestScore = Score;
				Best = Spot;
			}
		}
	}

	if (IsValid(LoopPortal) && FVector::DistSquared(LoopPortal->GetActorLocation(), Best) > 1.)
	{
		LoopPortal->Destroy();
		LoopPortal = nullptr;
	}
	if (!IsValid(LoopPortal))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		LoopPortal = GetWorld()->SpawnActor<ADuckBossPortal>(Best, PortalRot, Params);
	}
	else
	{
		LoopPortal->SetActorLocationAndRotation(Best, PortalRot, false, nullptr, ETeleportType::TeleportPhysics);
	}
	if (!LoopPortal) return;
	LoopPortal->PortalMode = EDuckPortalMode::LoopWithoutBoss;
	LoopPortal->SetChapter(Chapter);
	LoopPortal->SetPortalActive(true);
}

void ADuckWorldBuilder::CloseStageRifts()
{
	if (IsValid(StageBossPortal)) StageBossPortal->SetPortalActive(false);
	if (IsValid(LoopPortal)) LoopPortal->SetPortalActive(false);
}

void ADuckWorldBuilder::RefreshRewardsForParty()
{
	if (HasAuthority() && RewardStage > 0 && RewardPartySize != DuckParty::Size(GetWorld())) PlaceStageRewards();
}

void ADuckWorldBuilder::PlaceStageRewards()
{
	// =========================================================================
	// 4. RANDOMIZED INTERACTABLES (solo: 16-20 Chests, 5-6 Risk Shrines, 2 Rift Forges)
	// =========================================================================
	RewardPartySize = DuckParty::Size(GetWorld());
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

	// Placement queries connectivity on the empty map. Rebuild that cache
	// once the new stalls are in place, including on party-size changes.
	auto* Paths = UDuckPathfinder::Get(GetWorld());
	if (Paths) Paths->InvalidateObstacles();
	FRandomStream Rng = RewardStream;
	PlaceHighlandRewards(Rng, RewardStage);
	if (Paths) Paths->InvalidateObstacles();
}

void ADuckWorldBuilder::PopulateStageInteractables(int32 StageIndex)
{
	if (!HasAuthority()) return;

	const uint32 RawSeed = static_cast<uint32>(FPlatformTime::Cycles())
		^ (static_cast<uint32>(FMath::Rand()) << 7)
		^ (static_cast<uint32>(FMath::Max(1, StageIndex)) * 2654435761u);
	const int32 FreshSeed = (RawSeed == 0) ? 1337 : static_cast<int32>(RawSeed & 0x7FFFFFFFu);
	GenerateCampaignLayout(StageIndex, FreshSeed);
}
