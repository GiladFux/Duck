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
	PillarBeam
};

UCLASS()
class DUCK_API ADuckVfxBurst : public AActor
{
	GENERATED_BODY()

public:
	ADuckVfxBurst();

	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Duck|VFX")
	static ADuckVfxBurst* SpawnBurst(
		UWorld* World,
		const FVector& Location,
		FLinearColor Color,
		float StartRadius = 20.f,
		float EndRadius = 180.f,
		float Duration = 0.35f,
		EDuckVfxShape Shape = EDuckVfxShape::SphereBurst);

	UFUNCTION(BlueprintCallable, Category = "Duck|VFX")
	static ADuckVfxBurst* SpawnBeam(
		UWorld* World,
		const FVector& Start,
		const FVector& End,
		FLinearColor Color,
		float Thickness = 12.f,
		float Duration = 0.25f);

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> MeshComp;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DynMat;

	EDuckVfxShape VfxShape = EDuckVfxShape::SphereBurst;
	float StartScale = 0.2f;
	float EndScale = 2.0f;
	float LifeDuration = 0.35f;
	float Elapsed = 0.f;
	float BeamLength = 100.f;
	float BeamWidth = 0.15f;
	FLinearColor BaseColor = FLinearColor::White;

	void InitVisual(FLinearColor Color, EDuckVfxShape InShape);
};
