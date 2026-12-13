#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckWorldBuilder.generated.h"

class ADuckBossPortal;
class ADuckBossPylon;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UNiagaraComponent;

/**
 * Generates or locates the Stage Island + Dedicated Boss Arena layout.
 * Works both on empty/default maps (procedurally builds stylized low-poly islands, ruins,
 * instanced biome scatter, chests, shrines, boss portal, and isolated Boss Arena with 3 Pylons)
 * AND respects designer-placed actors if present!
 */
UCLASS()
class DUCK_API ADuckWorldBuilder : public AActor
{
	GENERATED_BODY()

public:
	ADuckWorldBuilder();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stage")
	FVector StageSpawnCenter = FVector(0.f, 0.f, 140.f);

	UPROPERTY(BlueprintReadOnly, Category = "Stage")
	FVector GreatTreeLocation = FVector(1440.f, -15400.f, 0.f);

	UPROPERTY(BlueprintReadOnly, Category = "Stage")
	FVector SpawnArchLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Stage")
	FRotator SpawnFacingRotation = FRotator::ZeroRotator;

	UPROPERTY(BlueprintReadOnly, Category = "BossArena")
	FVector BossArenaCenter = FVector(78000.f, 0.f, 140.f);

	UPROPERTY(ReplicatedUsing = OnRep_StageLayoutSeed, BlueprintReadOnly, Category = "Stage")
	int32 StageLayoutSeed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Stage")
	TObjectPtr<ADuckBossPortal> StageBossPortal;

	UPROPERTY(BlueprintReadOnly, Category = "BossArena")
	TObjectPtr<ADuckBossPortal> NextStagePortal;

	UPROPERTY(BlueprintReadOnly, Category = "BossArena")
	TArray<TObjectPtr<ADuckBossPylon>> BossPylons;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> TreesISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> GoldenTreesISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> RocksISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> PillarsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> RuinsArchISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> WatchtowersISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> BraziersISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> MonumentsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> GrassISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> WildflowersISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Landmark")
	TObjectPtr<UStaticMeshComponent> GreatTreeMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Landmark")
	TObjectPtr<UPointLightComponent> GreatTreeLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Landmark")
	TObjectPtr<UNiagaraComponent> GreatTreeMotes;

	UFUNCTION(BlueprintCallable, Category = "Stage")
	float GetPlayableStageRadius() const { return 17500.f; }

	/** Anything below this has fallen off an island. Well under the ocean surface (Z -520). */
	static constexpr float FallRescueZ = -800.f;

	/** Ground lower than this is cliff or shoreline, not playable land */
	static constexpr float MinLandZ = -200.f;

	static constexpr float BossFloorRadius = 5700.f;

	bool IsNearBossArena(const FVector& Loc) const { return Loc.X > BossArenaCenter.X * 0.5f; }

	/** Where the party enters whichever island is nearest to Loc */
	FVector GetIslandEntryPoint(const FVector& Loc) const;

	/** True if a character can be put back here: level land around it, and inside the arena walls */
	bool IsSafeStandingSpot(const FVector& FeetLoc) const;

	void BuildWorldIfNeeded();
	void GenerateStageLayout(int32 StageIndex, int32 NewSeed);
	void PopulateStageInteractables(int32 StageIndex);

	/** Traces vertically downward against WorldStatic terrain to snap props, interactables, and spawns onto rolling hills */
	float SampleGroundZ(const FVector2D& XY, float FallbackZ = 0.f) const;

	/** Same as SampleGroundZ, also returning the terrain surface normal (ignoring all scattered foliage ISMs) */
	float SampleGroundZWithNormal(const FVector2D& XY, float FallbackZ, FVector& OutNormal) const;

	/** True if no scattered tree, rock, or pillar is within Radius of a spot on the ground */
	bool IsClearOfFoliage(const FVector& GroundLoc, float Radius) const;

protected:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> RiftHalo;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> FallingLeaves;

	UPROPERTY()
	TArray<TObjectPtr<UPointLightComponent>> GateLights;

	TArray<TWeakObjectPtr<AActor>> DynamicStageActors;
	bool bGeometryBuilt = false;

	UFUNCTION()
	void OnRep_StageLayoutSeed();

	void ConfigureBiomeISMs();
	void BuildSanctumPerimeter();
	void PlaceHighlandRewards(FRandomStream& Stream, int32 StageIndex);
	void RebuildFoliageFromSeed(int32 Seed, FVector2D& OutSpawnXY, FVector2D& OutPortalXY, FRotator& OutPortalRot, int32& OutSpawnLandmarkIdx, int32& OutPortalLandmarkIdx, FRandomStream& OutRng);

	UStaticMeshComponent* AddWorldBlock(
		const FName& Name,
		const FVector& WorldLoc,
		const FVector& Scale,
		const FRotator& Rot,
		FLinearColor Color,
		bool bEmissive = false,
		const TCHAR* MeshPath = TEXT("/Engine/BasicShapes/Cube.Cube"));

	UStaticMeshComponent* AddGroundSurface(
		const FName& Name,
		const FVector& WorldLoc,
		const FVector& Scale,
		const FRotator& Rot,
		FLinearColor BaseColor,
		FLinearColor SecondaryColor,
		const TCHAR* MeshPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	/** Places an imported Blender mesh while preserving its multi-material slots; falls back to basic shape if missing */
	UStaticMeshComponent* AddStylizedProp(
		const FName& Name,
		const FVector& WorldLoc,
		const FVector& Scale,
		const FRotator& Rot,
		const TCHAR* CustomMeshPath,
		const TCHAR* FallbackMeshPath,
		FLinearColor FallbackColor,
		bool bEnableCollision = true);

	/** Adds an invisible collision-only boundary blocker */
	UStaticMeshComponent* AddInvisibleBlocker(
		const FName& Name,
		const FVector& WorldLoc,
		const FVector& Scale,
		const FRotator& Rot);
};
