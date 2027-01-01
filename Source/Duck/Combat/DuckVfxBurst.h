#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckVfxBurst.generated.h"

UENUM(BlueprintType)
enum class EDuckVfxShape : uint8
{
	SphereBurst,
	ShockwaveRing,
	BeamArc,
	PillarBeam,
	SlashArc,
	SpiritOrb,
	GroundWarning, // Fixed-size circle on the ground that fills up until the attack lands. No smoke, no sound.
	ImpactWave     // The attack itself: a low dome of force rolling outward with debris along its edge
};

UENUM(BlueprintType)
enum class EDuckVfxGroundTheme : uint8
{
	Seismic,    // M_VfxSeismicFissure (StoneSentinel slam, RiftBorer burrow, EmberJackal pounce, Caldera quake)
	Frost,      // M_VfxFrostShatter   (Stage 2 Frost attacks, GlacierRook)
	Lightning,  // M_VfxLightningSigil (StormTengu dive, Malcor)
	Void,       // M_VfxVoidSeal       (Eclipse, HexWeaver, MoonMoth)
	Solar       // M_VfxSkyTarget      (Solar strikes)
};

UCLASS()
class DUCK_API ADuckVfxBurst : public AActor
{
	GENERATED_BODY()

public:
	ADuckVfxBurst();

	virtual void Tick(float DeltaTime) override;

	/** A ground warning that moves along with its owner. */
	void FollowOwner(float Radius) { FollowRadius = Radius; }

	/** Null-safe helper to spawn any Niagara system asset by path (e.g. /Game/Duck/VFX/NS_HitImpact.NS_HitImpact) */
	static void SpawnNiagaraEffect(
		UWorld* World,
		const TCHAR* SystemAssetPath,
		const FVector& Location,
		const FRotator& Rotation = FRotator::ZeroRotator,
		const FVector& Scale = FVector::OneVector);

	/** Colored Niagara spawn helper with graceful fallback if an elemental Niagara asset is not imported yet */
	static void SpawnColoredNiagaraEffect(
		UWorld* World,
		const TCHAR* SystemAssetPath,
		const FVector& Location,
		const FRotator& Rotation,
		const FVector& Scale,
		FLinearColor Color,
		const TCHAR* FallbackAssetPath = TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"));

	/** Small gun flash pointing along Rotation: a short bright streak plus arcane motes */
	static void SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FRotator& Rotation, FLinearColor Color, float Scale);

	UFUNCTION(BlueprintCallable, Category = "Duck|VFX")
	static ADuckVfxBurst* SpawnBurst(
		UWorld* World,
		const FVector& Location,
		FLinearColor Color,
		float StartRadius = 20.f,
		float EndRadius = 180.f,
		float Duration = 0.35f,
		EDuckVfxShape Shape = EDuckVfxShape::SphereBurst,
		EDuckVfxGroundTheme GroundTheme = EDuckVfxGroundTheme::Seismic);

	UFUNCTION(BlueprintCallable, Category = "Duck|VFX")
	static ADuckVfxBurst* SpawnSlashArc(
		UWorld* World,
		const FVector& Location,
		const FRotator& Orientation,
		FLinearColor Color,
		float Radius = 190.f,
		float Duration = 0.22f,
		bool bReverseSweep = false);

	UFUNCTION(BlueprintCallable, Category = "Duck|VFX")
	static ADuckVfxBurst* SpawnBeam(
		UWorld* World,
		const FVector& Start,
		const FVector& End,
		FLinearColor Color,
		float Thickness = 12.f,
		float Duration = 0.25f);

	/** Spawns a jagged multi-segment electric lightning arc between Start and End */
	UFUNCTION(BlueprintCallable, Category = "Duck|VFX")
	static void SpawnLightningArc(
		UWorld* World,
		const FVector& Start,
		const FVector& End,
		FLinearColor Color,
		float Thickness = 14.f,
		float Duration = 0.24f,
		int32 Segments = 5);

	/** Spirals a glowing spirit orb from PickupOrigin into TargetActor's chest, firing NS_ItemReceive on arrival */
	UFUNCTION(BlueprintCallable, Category = "Duck|VFX")
	static ADuckVfxBurst* SpawnSpiritOrbAbsorption(
		UWorld* World,
		const FVector& PickupOrigin,
		AActor* TargetActor,
		FLinearColor Color,
		float Duration = 0.45f);

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> MeshComp;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DynMat;

	EDuckVfxShape VfxShape = EDuckVfxShape::SphereBurst;
	EDuckVfxGroundTheme GroundTheme = EDuckVfxGroundTheme::Seismic;
	float StartScale = 0.2f;
	float EndScale = 2.0f;
	float LifeDuration = 0.35f;
	float Elapsed = 0.f;
	float BeamLength = 100.f;
	float BeamWidth = 0.15f;
	FRotator SlashBaseRot = FRotator::ZeroRotator;
	float SlashSweepDegrees = 75.f;
	float WaveHeight = 1.f;
	float FollowRadius = 0.f;
	FLinearColor BaseColor = FLinearColor::White;
	FLinearColor SecondaryColor = FLinearColor::White;
	bool bUsingCustomGroundMat = false;

	FVector OrbStartLoc = FVector::ZeroVector;
	TWeakObjectPtr<AActor> OrbTargetActor;
	bool bOrbArrived = false;

	void InitVisual(FLinearColor Color, EDuckVfxShape InShape, EDuckVfxGroundTheme InGroundTheme = EDuckVfxGroundTheme::Seismic);
};
