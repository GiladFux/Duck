#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckWorldBuilder.generated.h"

class ADuckBossPortal;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UStaticMesh;
class UMaterialInterface;
class UPointLightComponent;
class UNiagaraComponent;
class UProceduralMeshComponent;
class UDuckLandscapeMesh;
struct FDuckRegion;
struct FDuckArena;
struct FDuckArenaPart;
struct FDuckSky;
namespace DuckDressing { struct FDresser; }

/**
 * Generates or locates the Stage Island + Dedicated Boss Arena layout.
 * Works both on empty/default maps (procedurally builds stylized low-poly islands, ruins,
 * instanced biome scatter, chests, shrines, boss portal, and isolated Boss Arena)
 * AND respects designer-placed actors if present!
 */
UCLASS()
class DUCK_API ADuckWorldBuilder : public AActor
{
	GENERATED_BODY()

	friend struct DuckDressing::FDresser;

public:
	ADuckWorldBuilder();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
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
	/** The map with this layout is up on this computer. */
	bool IsShowing(int32 Seed) const { return StageLayoutSeed == Seed && (HasAuthority() || AppliedSeed == Seed); }
	static constexpr int32 LandPoints = 256;
	/** Ground heights all over the map. Every computer builds the land itself, so guests send theirs to be compared. */
	TArray<float> MeasureLand() const;

	UPROPERTY(BlueprintReadOnly, Category = "Stage")
	TObjectPtr<ADuckBossPortal> StageBossPortal;

	/** The way around the last boss. Only the last stage has one. */
	UPROPERTY(BlueprintReadOnly, Category = "Stage")
	TObjectPtr<ADuckBossPortal> LoopPortal;

	/** Closes every rift that leads out of the stage itself */
	void CloseStageRifts();

	UPROPERTY(BlueprintReadOnly, Category = "BossArena")
	TObjectPtr<ADuckBossPortal> NextStagePortal;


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
	float GetPlayableStageRadius() const { return IsClassicHighlands() ? 17500.f : 26500.f; }

	/** No further out than a map can reach. The land of a campaign stage may fill its square to the corners. */
	bool IsOnStage(const FVector2D& XY, double Inset = 0.) const { return (IsClassicHighlands() ? XY.Size() : XY.GetAbsMax()) <= GetPlayableStageRadius() - Inset; }

	/** Region 0 is the original hand-made Highlands. Only GenerateStageLayout (older tests) still builds it. */
	bool IsClassicHighlands() const { return Chapter == 0; }

	/** Ground a hero can walk to from the spawn, not mountain tops, ledges or anything beyond a chasm */
	bool IsReachable(const FVector2D& XY) const;
	/** The same for the floor at this height: a made-up land has halls below other ground */
	bool IsReachable(const FVector& Feet) const;

	/** Anything below this has fallen off an island. Well under the ocean surface (Z -520). */
	static constexpr float FallRescueZ = -800.f;

	/** Ground lower than this is cliff or shoreline, not playable land */
	static constexpr float MinLandZ = -200.f;

	static constexpr float BossFloorRadius = 5700.f;

	/** Server. The boss of the stage turns its arena into the next act. */
	void SetArenaAct(uint8 Act);
	uint8 GetArenaAct() const { return ArenaAct; }
	/** Moves the arena into the current act, or jumps to the end of the change for whoever joins late */
	void ShowArenaAct(bool bAtOnce);
	/** Light and sky of the arena at this moment. False if this stage has none of its own. */
	bool GetArenaSky(FDuckSky& Out) const;
	/** Feet of a hero in lava or in the storm wall of the current act. The same on every machine. */
	bool IsArenaDeadly(const FVector& Feet) const;
	/** Within this distance from the middle the arena of the current act is safe */
	float GetArenaRadius() const;
	/** Fixed during each act so a mark cannot change sides between warning and impact. */
	static constexpr double LightPoolRadius = 1520.;
	TArray<FVector> GetLightPools() const;
	bool IsInLight(const FVector& Point) const;
	/** Stage 5. Feet of a boss on top of each pier, above the heads of the heroes. */
	TArray<FVector> GetPerches() const;
	bool IsNearBossArena(const FVector& Loc) const { return Loc.X > BossArenaCenter.X * 0.5f; }

	/** Where the party enters whichever island is nearest to Loc */
	FVector GetIslandEntryPoint(const FVector& Loc) const;

	/** True if a character can be put back here: level land around it, and inside the arena walls */
	bool IsSafeStandingSpot(const FVector& FeetLoc) const;

	// Patrols use these same crossings as the geometry and reward system.
	TConstArrayView<FIntPoint> GetSpans() const { return Spans; }
	TConstArrayView<FVector> GetDistricts() const { return Districts; }
	const FDuckRegion* GetRegion() const { return Region.Get(); }
	FVector FollowDistricts(FVector Origin, FVector Target, FVector Desired) const;
	void BuildWorldIfNeeded();
	/** bInWild makes the map up instead of taking a drawn one */
	void GenerateCampaignLayout(int32 StageIndex, int32 NewSeed, bool bInWild = false);
	bool IsWild() const { return bWild; }
	void RefreshDawnCage();

	/** Break 0..1 throws the bars of the cage apart, Freed 0..1 brings the Golden Egg down from the throne. */
	void PoseDawnCage(float Break, float Freed);
	/** Both from the middle of the arena */
	static FVector GetCagePlace() { return FVector(4710., 0., 1000.); }
	/** Middle of the throne of the crow king, from the middle of his arena. Its foot rest is 2 m above the floor. */
	static constexpr double ThroneX = 4550.;
	static FVector GetFreePlace() { return FVector(3340., 0., 640.); }
	void GenerateStageLayout(int32 StageIndex, int32 NewSeed);
	void PopulateStageInteractables(int32 StageIndex);

	/** Places the current layout's rewards again if the party has changed size since. Server only. */
	void RefreshRewardsForParty();

	/** Traces vertically downward against WorldStatic terrain to snap props, interactables, and spawns onto rolling hills */
	float SampleGroundZ(const FVector2D& XY, float FallbackZ = 0.f) const;

	/** The floor under a place: an island, a bridge, or the ground if there is none */
	float SampleFloorZ(const FVector& Place, float FallbackZ = 0.f) const;

	/** The floor closest to the height of Place. Whoever looks for a spot around somebody wants this one, and not the
	 *  land on top of his cave. The same as the ground where there is only one floor. */
	float SampleNearZ(const FVector& Place, float FallbackZ, FVector& OutNormal) const;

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

	UPROPERTY(ReplicatedUsing = OnRep_StageLayoutSeed)
	uint8 Chapter = 1;
	/** The map is made up from the seed, not drawn by hand */
	UPROPERTY(ReplicatedUsing = OnRep_StageLayoutSeed)
	bool bWild = false;
	/** How far the boss has changed its arena. 0 is the start. */
	UPROPERTY(ReplicatedUsing = OnRep_ArenaAct)
	uint8 ArenaAct = 0;
	/** Server time at which the current act began. Every machine plays the change by this clock. */
	UPROPERTY(Replicated)
	float ArenaActTime = 0.f;
	UFUNCTION()
	void OnRep_ArenaAct();
	/** What stands in the arena of this stage and how it moves (DuckArenas.cpp). Null while nothing is built. */
	TSharedPtr<FDuckArena> Arena;
	/** Stages with an arena of their own instead of the old round court */
	static bool HasOwnArena(int32 InChapter) { return InChapter >= 1 && InChapter <= 5; }
	void BuildArena();
	void BuildShrineGarden();
	void BuildFrozenKeep();
	void BuildMoonDial();
	void ShowMoonDial();
	TWeakObjectPtr<UProceduralMeshComponent> MoonDial;
	void BuildLavaForge();
	void BuildCrowHall();
	/** A sound for everybody and a shake for the hero of this screen */
	void ArenaSound(const TCHAR* Sound, float Volume, float Pitch, float Shake = 0.f) const;
	/** A parameter of the paint of a piece that follows the acts */
	void PaintArenaPiece(FDuckArenaPart* Part, int32 Slot, const TCHAR* Name, TConstArrayView<float> Values);
	void ClearArena();
	void PoseArena(float Since);
	/** Nobody stays inside a piece that has just become solid. Server only. */
	void FreeFromPiece(const UStaticMeshComponent& Piece);
	float GetArenaClock() const;
	/** Offset from the middle of the floor. Pieces that never stop anybody are left out on a server without a screen. */
	FDuckArenaPart* PlaceArenaPiece(const TCHAR* Mesh, const FVector& Offset, float Yaw = 0.f, const FVector& Scale = FVector::OneVector, bool bSolid = false, bool bEverSolid = false);
	void PlaceArenaLamp(const FVector& Offset, const FLinearColor& Color, float Radius, TConstArrayView<float> Power);
	int32 AppliedSeed = 0;
	uint8 AppliedChapter = 0;
	bool bAppliedWild = false;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> LandscapeMesh;

	/** Cave roofs and rock arches. Kept apart so that ground samples always find the floor. */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> CaveMesh;

	/** Islands, bridges and whatever else can be walked above the ground */
	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> DeckMesh;

	/** Heights, walls and reach of the current campaign map. Null on the classic Highlands. */
	TSharedPtr<FDuckRegion> Region;
	TWeakObjectPtr<UStaticMeshComponent> HighlandsHorizon;
	TWeakObjectPtr<UStaticMeshComponent> Ocean;
	TArray<FVector> Districts;
	TArray<FVector> Crossings;
	TArray<FIntPoint> Spans;
	void BuildDistricts(int32 Seed, FVector2D& Start, FVector2D& End, FRotator& Exit);
	void BuildDecks(int32 Seed);
	void DressRegion(int32 Seed);
	UDuckLandscapeMesh* AddLandscape(const FName& Name);
	static int32 PickLayoutSeed(int32 Seed);
	void BuildCampaignCourt();
	void AssembleLayout(int32 StageIndex, int32 Seed, uint8 InChapter);

	// Chapter membership for non-colliding perimeter ornaments.
	TArray<TPair<TWeakObjectPtr<UStaticMeshComponent>, uint8>> SanctumVista;
	TArray<TPair<TWeakObjectPtr<UPointLightComponent>, FLinearColor>> SanctumLights;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> ChapterScenery;
	TArray<TWeakObjectPtr<UPointLightComponent>> ChapterLights;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> CageBars;
	TArray<FTransform> CageRest;
	void PlaceLoopPortal(const FVector& PortalPos, const FRotator& PortalRot);
	TWeakObjectPtr<UStaticMeshComponent> DawnEgg;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> OriginalCourt;
	TWeakObjectPtr<UStaticMeshComponent> StageFloor;
	TWeakObjectPtr<UStaticMeshComponent> ArenaFloor;
	void SetChapterGeometry();
	void DressChapter(int32 Start, int32 Rift);
	/** Lamps along the roads of a land of rock, and what is in its halls (DuckSceneryHalls.cpp) */
	void DressRock(DuckDressing::FDresser& Dresser, const FLinearColor& Glow);
	void DressGiants(DuckDressing::FDresser& Dresser, TConstArrayView<FVector> Busy);
	void ApplyChapterBiomeMeshes();

	static UStaticMesh* LoadOptionalMesh(const TCHAR* ObjectPath);
	static UMaterialInterface* LoadOptionalMaterial(const TCHAR* ObjectPath);

	UInstancedStaticMeshComponent* CreateChapterISM(
		const FName& Name,
		const TCHAR* PrimaryMeshPath,
		const TCHAR* FallbackMeshPath,
		bool bSolidCollision,
		bool bIgnoreCamera,
		bool bCastShadow,
		const TCHAR* OverrideMatPath = nullptr,
		const TCHAR* OverrideMatSlot1Path = nullptr);

	UPointLightComponent* AddChapterPointLight(
		const FName& Name,
		const FVector& WorldLoc,
		FLinearColor Color,
		float Intensity,
		float AttenuationRadius);

	UFUNCTION()
	void OnRep_StageLayoutSeed();

	void ConfigureBiomeISMs();
	void BuildSanctumPerimeter();
	void PlaceHighlandRewards(FRandomStream& Stream, int32 StageIndex);
	void PlaceStageRewards();

	// What the current rewards were placed with.
	FRandomStream RewardStream;
	int32 RewardStage = 0;
	int32 RewardPartySize = 0;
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
