#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckWorldBuilder.generated.h"

class ADuckBossPortal;
class ADuckBossPylon;
class UInstancedStaticMeshComponent;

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

	UPROPERTY(BlueprintReadOnly, Category = "BossArena")
	FVector BossArenaCenter = FVector(42000.f, 0.f, 140.f);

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
	TObjectPtr<UInstancedStaticMeshComponent> RocksISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> PillarsISM;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Biome")
	TObjectPtr<UInstancedStaticMeshComponent> GrassISM;

	UFUNCTION(BlueprintCallable, Category = "Stage")
	float GetPlayableStageRadius() const { return 9600.f; }

	void BuildWorldIfNeeded();
	void GenerateStageLayout(int32 StageIndex, int32 NewSeed);
	void PopulateStageInteractables(int32 StageIndex);

	/** Traces vertically downward against WorldStatic terrain to snap props, interactables, and spawns onto rolling hills */
	float SampleGroundZ(const FVector2D& XY, float FallbackZ = 0.f) const;

protected:
	TArray<TWeakObjectPtr<AActor>> DynamicStageActors;
	bool bGeometryBuilt = false;

	UFUNCTION()
	void OnRep_StageLayoutSeed();

	void ConfigureBiomeISMs();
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
