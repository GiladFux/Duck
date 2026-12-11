#include "Combat/DuckVfxBurst.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

static UMaterialInterface* LoadDuckBaseMaterial()
{
	static TWeakObjectPtr<UMaterialInterface> CachedMat;
	if (!CachedMat.IsValid())
	{
		// Prefer custom stylized emissive material if created in Content/Duck/Materials, fallback to Engine BasicShapeMaterial
		UMaterialInterface* CustomMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		if (CustomMat)
		{
			CachedMat = CustomMat;
		}
		else
		{
			CachedMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		}
	}
	return CachedMat.Get();
}

ADuckVfxBurst::ADuckVfxBurst()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;

	MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VfxMesh"));
	SetRootComponent(MeshComp);
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetCastShadow(false);
	MeshComp->SetGenerateOverlapEvents(false);
}

void ADuckVfxBurst::InitVisual(FLinearColor Color, EDuckVfxShape InShape)
{
	VfxShape = InShape;
	BaseColor = Color;

	UStaticMesh* Mesh = nullptr;
	if (InShape == EDuckVfxShape::ShockwaveRing || InShape == EDuckVfxShape::PillarBeam || InShape == EDuckVfxShape::BeamArc)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	}
	else
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	}

	if (Mesh)
	{
		MeshComp->SetStaticMesh(Mesh);
	}

	if (UMaterialInterface* BaseMat = LoadDuckBaseMaterial())
	{
		DynMat = UMaterialInstanceDynamic::Create(BaseMat, this);
		if (DynMat)
		{
			DynMat->SetVectorParameterValue(TEXT("Color"), Color * 3.0f);
			DynMat->SetVectorParameterValue(TEXT("BaseColor"), Color);
			DynMat->SetVectorParameterValue(TEXT("EmissiveColor"), Color * 5.0f);
			DynMat->SetScalarParameterValue(TEXT("Opacity"), 0.85f);
			MeshComp->SetMaterial(0, DynMat);
		}
	}
}

ADuckVfxBurst* ADuckVfxBurst::SpawnBurst(
	UWorld* World,
	const FVector& Location,
	FLinearColor Color,
	float StartRadius,
	float EndRadius,
	float Duration,
	EDuckVfxShape Shape)
{
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADuckVfxBurst* Burst = World->SpawnActor<ADuckVfxBurst>(Location, FRotator::ZeroRotator, Params);
	if (Burst)
	{
		Burst->StartScale = StartRadius / 50.f;
		Burst->EndScale = EndRadius / 50.f;
		Burst->LifeDuration = FMath::Max(0.05f, Duration);
		Burst->InitVisual(Color, Shape);

		if (Shape == EDuckVfxShape::ShockwaveRing)
		{
			Burst->SetActorScale3D(FVector(Burst->StartScale, Burst->StartScale, 0.08f));
		}
		else if (Shape == EDuckVfxShape::PillarBeam)
		{
			Burst->SetActorScale3D(FVector(Burst->StartScale, Burst->StartScale, 18.f));
		}
		else
		{
			Burst->SetActorScale3D(FVector(Burst->StartScale));
		}
	}
	return Burst;
}

ADuckVfxBurst* ADuckVfxBurst::SpawnBeam(
	UWorld* World,
	const FVector& Start,
	const FVector& End,
	FLinearColor Color,
	float Thickness,
	float Duration)
{
	if (!World)
	{
		return nullptr;
	}

	const FVector Delta = End - Start;
	const float Dist = Delta.Size();
	if (Dist < 5.f)
	{
		return nullptr;
	}

	const FVector Mid = (Start + End) * 0.5f;
	const FQuat Rot = FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal());

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADuckVfxBurst* Beam = World->SpawnActor<ADuckVfxBurst>(Mid, Rot.Rotator(), Params);
	if (Beam)
	{
		Beam->LifeDuration = FMath::Max(0.05f, Duration);
		Beam->BeamLength = Dist / 100.f;
		Beam->BeamWidth = Thickness / 100.f;
		Beam->InitVisual(Color, EDuckVfxShape::BeamArc);
		Beam->SetActorScale3D(FVector(Beam->BeamWidth, Beam->BeamWidth, Beam->BeamLength));
	}
	return Beam;
}

void ADuckVfxBurst::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	Elapsed += DeltaTime;
	const float Alpha = FMath::Clamp(Elapsed / LifeDuration, 0.f, 1.f);

	if (VfxShape == EDuckVfxShape::BeamArc)
	{
		const float W = FMath::Lerp(BeamWidth, 0.01f, Alpha);
		SetActorScale3D(FVector(W, W, BeamLength));
	}
	else if (VfxShape == EDuckVfxShape::ShockwaveRing)
	{
		const float S = FMath::Lerp(StartScale, EndScale, FMath::Sqrt(Alpha));
		const float H = FMath::Lerp(0.18f, 0.02f, Alpha);
		SetActorScale3D(FVector(S, S, H));
	}
	else if (VfxShape == EDuckVfxShape::PillarBeam)
	{
		const float S = FMath::Lerp(StartScale, EndScale * 0.1f, Alpha);
		SetActorScale3D(FVector(S, S, 18.f));
	}
	else
	{
		const float S = FMath::Lerp(StartScale, EndScale, Alpha);
		SetActorScale3D(FVector(S));
	}

	if (DynMat)
	{
		const float Fade = 1.f - Alpha;
		DynMat->SetVectorParameterValue(TEXT("Color"), BaseColor * (3.0f * Fade));
		DynMat->SetVectorParameterValue(TEXT("EmissiveColor"), BaseColor * (5.0f * Fade));
		DynMat->SetScalarParameterValue(TEXT("Opacity"), Fade * 0.85f);
	}

	if (Elapsed >= LifeDuration)
	{
		Destroy();
	}
}
