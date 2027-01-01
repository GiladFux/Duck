#include "Combat/DuckVfxBurst.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Character/DuckCharacterBase.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"

/** The auras and motes loop for ever. Played as a burst they have to be told to stop, or every one of them stays
	until the game is closed. Unreal cannot tell which effects loop, so the long fight in DuckCoopTest.cpp tries them all. */
static void EndLoopingBurst(UNiagaraComponent* Burst)
{
	const FString Name = Burst && Burst->GetAsset() ? Burst->GetAsset()->GetName() : FString();
	if (!Name.Contains(TEXT("Aura")) && !Name.Contains(TEXT("Ambient")) && !Name.Contains(TEXT("Motes"))) return;
	FTimerHandle Handle;
	Burst->GetWorld()->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(Burst, [Burst]() { Burst->Deactivate(); }),
		Name.Contains(TEXT("Motes")) ? 12.f : 1.1f, false);
}

static UMaterialInterface* LoadDuckEmissiveFallback()
{
	UMaterialInterface* CustomMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (CustomMat) return CustomMat;
	return LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
}

static const TCHAR* GetGroundThemeMaterialPath(EDuckVfxGroundTheme Theme)
{
	switch (Theme)
	{
	case EDuckVfxGroundTheme::Frost:     return TEXT("/Game/Duck/VFX/M_VfxFrostShatter.M_VfxFrostShatter");
	case EDuckVfxGroundTheme::Lightning: return TEXT("/Game/Duck/VFX/M_VfxLightningSigil.M_VfxLightningSigil");
	case EDuckVfxGroundTheme::Void:      return TEXT("/Game/Duck/VFX/M_VfxVoidSeal.M_VfxVoidSeal");
	case EDuckVfxGroundTheme::Solar:     return TEXT("/Game/Duck/VFX/M_VfxSkyTarget.M_VfxSkyTarget");
	case EDuckVfxGroundTheme::Seismic:
	default:                             return TEXT("/Game/Duck/VFX/M_VfxSeismicFissure.M_VfxSeismicFissure");
	}
}

static FLinearColor ComputeVfxSecondaryColor(const FLinearColor& Primary, EDuckVfxShape Shape, EDuckVfxGroundTheme Theme)
{
	if (Shape == EDuckVfxShape::ShockwaveRing)
	{
		return FMath::Lerp(Primary, FLinearColor(1.0f, 0.96f, 0.86f, 1.f), 0.55f);
	}
	switch (Theme)
	{
	case EDuckVfxGroundTheme::Frost:
		return FLinearColor(0.84f, 0.97f, 1.0f, 1.f);
	case EDuckVfxGroundTheme::Lightning:
		return FLinearColor(0.86f, 0.97f, 1.0f, 1.f);
	case EDuckVfxGroundTheme::Void:
		return FLinearColor(0.95f, 0.78f, 1.0f, 1.f);
	case EDuckVfxGroundTheme::Solar:
		return FLinearColor(1.0f, 0.94f, 0.58f, 1.f);
	case EDuckVfxGroundTheme::Seismic:
	default:
		return FMath::Lerp(Primary, FLinearColor(1.0f, 0.86f, 0.40f, 1.f), 0.55f);
	}
}

// Lay a flat circle along the slope underneath it, so its edge is not buried uphill or floating downhill.
static void FitToGround(const UWorld* World, const FVector& Center, float Radius, FVector& OutLocation, FRotator& OutRotation)
{
	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
	FHitResult Hit;
	OutRotation = FRotator::ZeroRotator;
	OutLocation = Center;
	if (World->LineTraceSingleByObjectType(Hit, Center + FVector(0.f, 0.f, 120.f), Center - FVector(0.f, 0.f, 420.f), Scenery))
	{
		OutLocation.Z = Hit.ImpactPoint.Z;
	}

	constexpr int32 Samples = 8;
	const float Reach = Radius * 0.85f;
	TArray<FVector, TInlineAllocator<Samples>> Rim;
	double SlopeX = 0.0, SlopeY = 0.0;
	for (int32 I = 0; I < Samples; ++I)
	{
		const FVector Offset = FRotator(0.f, I * 360.f / Samples, 0.f).Vector() * Reach;
		const FVector Top = OutLocation + Offset + FVector(0.f, 0.f, Reach * 0.6f);
		float Rise = 0.f;
		// Ignore rocks and walls standing inside the circle.
		if (World->LineTraceSingleByObjectType(Hit, Top, Top - FVector(0.f, 0.f, Reach * 1.2f), Scenery) && Hit.ImpactNormal.Z > 0.7f)
		{
			Rise = Hit.ImpactPoint.Z - OutLocation.Z;
			Rim.Add(FVector(Offset.X, Offset.Y, Rise));
		}
		SlopeX += Rise * Offset.X;
		SlopeY += Rise * Offset.Y;
	}
	const double Norm = 0.5 * Samples * Reach * Reach;
	SlopeX /= Norm;
	SlopeY /= Norm;
	float Lift = 0.f;
	for (const FVector& Point : Rim)
	{
		Lift = FMath::Max(Lift, static_cast<float>(Point.Z - SlopeX * Point.X - SlopeY * Point.Y));
	}
	OutLocation.Z += 8.f + FMath::Min(Lift, 45.f);
	OutRotation = FRotationMatrix::MakeFromZX(FVector(-SlopeX, -SlopeY, 1.0), FVector::ForwardVector).Rotator();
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

void ADuckVfxBurst::SpawnNiagaraEffect(
	UWorld* World,
	const TCHAR* SystemAssetPath,
	const FVector& Location,
	const FRotator& Rotation,
	const FVector& Scale)
{
	if (!World || !SystemAssetPath || !*SystemAssetPath)
	{
		return;
	}

	if (UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, SystemAssetPath))
	{
		EndLoopingBurst(UNiagaraFunctionLibrary::SpawnSystemAtLocation(
			World,
			System,
			Location,
			Rotation,
			Scale,
			true,
			true,
			ENCPoolMethod::AutoRelease));
	}
}

void ADuckVfxBurst::SpawnColoredNiagaraEffect(
	UWorld* World,
	const TCHAR* SystemAssetPath,
	const FVector& Location,
	const FRotator& Rotation,
	const FVector& Scale,
	FLinearColor Color,
	const TCHAR* FallbackAssetPath)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	UNiagaraSystem* System = (SystemAssetPath && *SystemAssetPath)
		? LoadObject<UNiagaraSystem>(nullptr, SystemAssetPath)
		: nullptr;
	if (!System && FallbackAssetPath && *FallbackAssetPath)
	{
		System = LoadObject<UNiagaraSystem>(nullptr, FallbackAssetPath);
	}
	if (!System)
	{
		return;
	}

	if (UNiagaraComponent* Comp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(
		World,
		System,
		Location,
		Rotation,
		Scale,
		true,
		false))
	{
		Comp->SetVariableLinearColor(FName(TEXT("Color")), Color);
		Comp->SetVariableLinearColor(FName(TEXT("TrailColor")), Color);
		Comp->Activate(true);
		EndLoopingBurst(Comp);
	}
}

void ADuckVfxBurst::SpawnMuzzleFlash(UWorld* World, const FVector& Location, const FRotator& Rotation, FLinearColor Color, float Scale)
{
	if (!World) return;

	// Keep only the fine glints for casting. The full pickup flash and trailing
	// ribbons obscure the spell core. Don't pool components with disabled emitters.
	if (UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_ArcaneBoltBurst.NS_ArcaneBoltBurst")))
	{
		if (UNiagaraComponent* Motes = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, System, Location, Rotation, FVector(Scale), true, false))
		{
			Motes->SetEmitterEnable(TEXT("ArcaneFlash"), false);
			Motes->SetEmitterEnable(TEXT("RibbonTrailFollower"), false);
			Motes->SetEmitterEnable(TEXT("Ribbon_Trail_Leader"), false);
			Motes->SetEmitterEnable(TEXT("OmnidirectionalBurst"), false);
			Motes->Activate();
		}
	}
	SpawnBeam(World, Location, Location + Rotation.Vector() * 70.f * Scale, Color, 36.f * Scale, 0.07f);
}

void ADuckVfxBurst::InitVisual(FLinearColor Color, EDuckVfxShape InShape, EDuckVfxGroundTheme InGroundTheme)
{
	VfxShape = InShape;
	GroundTheme = InGroundTheme;
	BaseColor = Color;
	SecondaryColor = ComputeVfxSecondaryColor(Color, InShape, InGroundTheme);
	bUsingCustomGroundMat = false;

	UStaticMesh* Mesh = nullptr;
	UMaterialInterface* BaseMat = nullptr;

	if (InShape == EDuckVfxShape::SlashArc)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxSlashArc.SM_VfxSlashArc"));
		if (!Mesh)
		{
			Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		}
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckSlashArc.M_DuckSlashArc"));
		if (!BaseMat) BaseMat = LoadDuckEmissiveFallback();
	}
	else if (InShape == EDuckVfxShape::ShockwaveRing)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_VfxShockwaveRing.M_VfxShockwaveRing"));
		if (BaseMat)
		{
			bUsingCustomGroundMat = true;
		}
		else
		{
			BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckTelegraphRing.M_DuckTelegraphRing"));
			if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
			if (!BaseMat) BaseMat = LoadDuckEmissiveFallback();
		}
	}
	else if (InShape == EDuckVfxShape::GroundWarning)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
		BaseMat = LoadObject<UMaterialInterface>(nullptr, GetGroundThemeMaterialPath(InGroundTheme));
		if (BaseMat)
		{
			bUsingCustomGroundMat = true;
		}
		else
		{
			BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckTelegraphRing.M_DuckTelegraphRing"));
			if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
			if (!BaseMat) BaseMat = LoadDuckEmissiveFallback();
		}
	}
	else if (InShape == EDuckVfxShape::ImpactWave)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
		if (!BaseMat) BaseMat = LoadDuckEmissiveFallback();
	}
	else if (InShape == EDuckVfxShape::PillarBeam || InShape == EDuckVfxShape::BeamArc)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
		if (!BaseMat) BaseMat = LoadDuckEmissiveFallback();
	}
	else if (InShape == EDuckVfxShape::SpiritOrb)
	{
		Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt"));
		if (!Mesh) Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		BaseMat = LoadDuckEmissiveFallback();
	}
	else // SphereBurst: Niagara-driven burst; hide fallback cartoon sphere cleanly
	{
		if (MeshComp) MeshComp->SetVisibility(false);
		return;
	}

	if (Mesh && MeshComp)
	{
		MeshComp->SetStaticMesh(Mesh);
	}

	if (BaseMat && MeshComp)
	{
		DynMat = UMaterialInstanceDynamic::Create(BaseMat, this);
		if (DynMat)
		{
			if (InShape == EDuckVfxShape::SlashArc)
			{
				DynMat->SetVectorParameterValue(TEXT("SlashColor"), Color);
				DynMat->SetScalarParameterValue(TEXT("FadeAlpha"), 1.0f);
				DynMat->SetScalarParameterValue(TEXT("SwipeProgress"), 0.0f);
			}
			else if (InShape == EDuckVfxShape::GroundWarning)
			{
				DynMat->SetVectorParameterValue(TEXT("RingColor"), Color);
				DynMat->SetVectorParameterValue(TEXT("SecondaryColor"), SecondaryColor);
				DynMat->SetScalarParameterValue(TEXT("FillProgress"), 0.f);
				DynMat->SetScalarParameterValue(TEXT("ZoneAge"), 0.f);
				DynMat->SetScalarParameterValue(TEXT("FadeAlpha"), 1.0f);
				DynMat->SetScalarParameterValue(TEXT("PulseSpeed"), 3.2f);
			}
			else if (InShape == EDuckVfxShape::ShockwaveRing)
			{
				DynMat->SetVectorParameterValue(TEXT("RingColor"), Color);
				DynMat->SetVectorParameterValue(TEXT("SecondaryColor"), SecondaryColor);
				DynMat->SetScalarParameterValue(TEXT("FillProgress"), 0.08f);
				DynMat->SetScalarParameterValue(TEXT("ZoneAge"), 0.f);
				DynMat->SetScalarParameterValue(TEXT("FadeAlpha"), 1.0f);
				DynMat->SetScalarParameterValue(TEXT("PulseSpeed"), 4.2f);
			}
			else
			{
				DynMat->SetVectorParameterValue(TEXT("ShieldColor"), Color);
				DynMat->SetScalarParameterValue(TEXT("OpacityScale"), InShape == EDuckVfxShape::SphereBurst ? 0.45f : 0.65f);
				DynMat->SetScalarParameterValue(TEXT("PulseSpeed"), 3.2f);
				DynMat->SetScalarParameterValue(TEXT("RimPower"), InShape == EDuckVfxShape::SphereBurst ? 2.8f : 1.6f);
			}

			// Fallback params if M_DuckEmissive was used
			DynMat->SetVectorParameterValue(TEXT("Color"), Color * 2.6f);
			DynMat->SetVectorParameterValue(TEXT("BaseColor"), Color);
			DynMat->SetVectorParameterValue(TEXT("EmissiveColor"), Color * 4.5f);
			DynMat->SetScalarParameterValue(TEXT("Opacity"), 0.75f);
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
	EDuckVfxShape Shape,
	EDuckVfxGroundTheme GroundTheme)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}

	// Trigger matching stylized Niagara particle system alongside clean translucent mesh VFX
	if (Shape == EDuckVfxShape::ShockwaveRing)
	{
		SpawnNiagaraEffect(World, TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"), Location);
	}
	else if (Shape == EDuckVfxShape::SphereBurst)
	{
		SpawnNiagaraEffect(World, TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"), Location);
		SpawnNiagaraEffect(World, TEXT("/Game/Duck/VFX/NS_ArcaneBoltBurst.NS_ArcaneBoltBurst"), Location);
		return nullptr;
	}
	else if (Shape == EDuckVfxShape::SlashArc)
	{
		return SpawnSlashArc(World, Location, FRotator::ZeroRotator, Color, EndRadius, Duration, false);
	}

	FVector SpawnLoc = Location;
	FRotator SpawnRot = FRotator::ZeroRotator;
	if (Shape == EDuckVfxShape::GroundWarning || Shape == EDuckVfxShape::ImpactWave)
	{
		FitToGround(World, Location, EndRadius, SpawnLoc, SpawnRot);
	}
	if (Shape == EDuckVfxShape::ImpactWave)
	{
		// Debris thrown up along the edge, so the reach of the hit stays readable after the flash.
		const int32 Puffs = FMath::Clamp(FMath::RoundToInt(EndRadius / 52.f), 5, 12);
		for (int32 I = 0; I < Puffs; ++I)
		{
			const FVector Out = SpawnRot.RotateVector(FRotator(0.f, (I + FMath::FRand() * .5f) * 360.f / Puffs, 0.f).Vector());
			SpawnNiagaraEffect(World, TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"), SpawnLoc + Out * EndRadius * .86f, SpawnRot, FVector(1.9f));
		}
	}
	if (Shape == EDuckVfxShape::ShockwaveRing)
	{
		// A channel trace also hits pawn capsules. Keep rings on the floor
		// even when their center is directly beneath a boss or a player.
		FHitResult GroundHit;
		FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(DuckRingGround), true);
		if (World->LineTraceSingleByObjectType(GroundHit, Location + FVector(0.f, 0.f, 180.f),
			Location - FVector(0.f, 0.f, 360.f), FCollisionObjectQueryParams(ECC_WorldStatic), TraceParams))
		{
			SpawnLoc.Z = GroundHit.ImpactPoint.Z + 8.f;
		}
		else
		{
			SpawnLoc.Z += 6.f;
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADuckVfxBurst* Burst = World->SpawnActor<ADuckVfxBurst>(SpawnLoc, SpawnRot, Params);
	if (Burst)
	{
		Burst->StartScale = StartRadius / 50.f;
		Burst->EndScale = EndRadius / 50.f;
		Burst->LifeDuration = FMath::Max(0.05f, Duration);
		Burst->InitVisual(Color, Shape, GroundTheme);

		if (Shape == EDuckVfxShape::ImpactWave)
		{
			Burst->WaveHeight = FMath::Clamp(EndRadius * 0.28f, 45.f, 95.f) / 50.f;
			Burst->SetActorScale3D(FVector(Burst->StartScale, Burst->StartScale, Burst->WaveHeight * 0.4f));
		}
		else if (Shape == EDuckVfxShape::ShockwaveRing || Shape == EDuckVfxShape::GroundWarning)
		{
			Burst->SetActorScale3D(FVector(Burst->StartScale, Burst->StartScale, 1.f));
		}
		else if (Shape == EDuckVfxShape::PillarBeam)
		{
			Burst->SetActorScale3D(FVector(Burst->StartScale * 0.55f, Burst->StartScale * 0.55f, 14.f));
		}
		else // SphereBurst: keep compact subtle translucent energy sphere
		{
			Burst->StartScale *= 0.35f;
			Burst->EndScale *= 0.48f;
			Burst->SetActorScale3D(FVector(Burst->StartScale));
		}
	}
	return Burst;
}

ADuckVfxBurst* ADuckVfxBurst::SpawnSlashArc(
	UWorld* World,
	const FVector& Location,
	const FRotator& Orientation,
	FLinearColor Color,
	float Radius,
	float Duration,
	bool bReverseSweep)
{
	if (!World)
	{
		return nullptr;
	}

	// Accompanying Niagara melee sparks
	SpawnNiagaraEffect(World, TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks"), Location, Orientation);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADuckVfxBurst* Slash = World->SpawnActor<ADuckVfxBurst>(Location, Orientation, Params);
	if (Slash)
	{
		const float ScaleFactor = FMath::Clamp(Radius / 160.f, 0.75f, 2.4f);
		Slash->StartScale = ScaleFactor * 0.82f;
		Slash->EndScale = ScaleFactor * 1.18f;
		Slash->LifeDuration = FMath::Max(0.10f, Duration);
		Slash->SlashBaseRot = Orientation;
		Slash->SlashSweepDegrees = bReverseSweep ? -76.f : 76.f;
		Slash->InitVisual(Color, EDuckVfxShape::SlashArc);

		FRotator InitRot = Orientation;
		InitRot.Yaw -= Slash->SlashSweepDegrees * 0.5f;
		Slash->SetActorRotation(InitRot);
		Slash->SetActorScale3D(FVector(Slash->StartScale, bReverseSweep ? -Slash->StartScale : Slash->StartScale, Slash->StartScale));
	}
	return Slash;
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

void ADuckVfxBurst::SpawnLightningArc(
	UWorld* World,
	const FVector& Start,
	const FVector& End,
	FLinearColor Color,
	float Thickness,
	float Duration,
	int32 Segments)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	const FVector Delta = End - Start;
	const float Dist = Delta.Size();
	if (Dist < 8.f)
	{
		return;
	}

	const int32 NumSegs = FMath::Clamp(Segments, 3, 7);
	const FVector Forward = Delta / Dist;
	FVector Side = FVector::CrossProduct(Forward, FVector::UpVector);
	if (Side.IsNearlyZero())
	{
		Side = FVector::CrossProduct(Forward, FVector::RightVector);
	}
	Side.Normalize();
	const FVector Up = FVector::CrossProduct(Side, Forward).GetSafeNormal();
	const float MaxJitter = FMath::Clamp(Dist * 0.085f, 16.f, 44.f);

	FVector PrevPoint = Start;
	for (int32 i = 1; i <= NumSegs; ++i)
	{
		FVector NextPoint = End;
		if (i < NumSegs)
		{
			const float T = static_cast<float>(i) / static_cast<float>(NumSegs);
			const float Envelope = FMath::Sin(T * PI);
			const float SideSign = (i % 2 == 0) ? 1.f : -1.f;
			const float SideOffset = SideSign * FMath::FRandRange(0.45f, 1.0f) * MaxJitter * Envelope;
			const float UpOffset = FMath::FRandRange(-0.55f, 0.55f) * MaxJitter * Envelope;
			NextPoint = FMath::Lerp(Start, End, T) + Side * SideOffset + Up * UpOffset;
		}
		SpawnBeam(World, PrevPoint, NextPoint, Color, Thickness, Duration);
		PrevPoint = NextPoint;
	}
}

ADuckVfxBurst* ADuckVfxBurst::SpawnSpiritOrbAbsorption(
	UWorld* World,
	const FVector& PickupOrigin,
	AActor* TargetActor,
	FLinearColor Color,
	float Duration)
{
	if (!World)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADuckVfxBurst* Orb = World->SpawnActor<ADuckVfxBurst>(PickupOrigin, FRotator::ZeroRotator, Params);
	if (Orb)
	{
		Orb->LifeDuration = FMath::Max(0.15f, Duration);
		Orb->OrbStartLoc = PickupOrigin + FVector(0.f, 0.f, 35.f);
		Orb->OrbTargetActor = TargetActor;
		Orb->StartScale = 0.34f;
		Orb->EndScale = 0.12f;
		Orb->InitVisual(Color, EDuckVfxShape::SpiritOrb);
		Orb->SetActorScale3D(FVector(Orb->StartScale));
	}
	return Orb;
}

void ADuckVfxBurst::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (VfxShape == EDuckVfxShape::GroundWarning)
	{
		const ADuckCharacterBase* Attacker = Cast<ADuckCharacterBase>(GetOwner());
		const UDuckAbilitySystemComponent* ASC = Attacker ? Attacker->GetDuckASC() : nullptr;
		if (!Attacker || Attacker->IsDead() || (ASC && ASC->HasMatchingGameplayTag(DuckTags::State_Stunned)))
		{
			Destroy();
			return;
		}
		if (FollowRadius > 0.f)
		{
			FVector Place;
			FRotator Slope;
			FitToGround(GetWorld(), Attacker->GetCharacterMovement()->GetActorFeetLocation(), FollowRadius, Place, Slope);
			SetActorLocationAndRotation(Place, Slope);
		}
	}

	Elapsed += DeltaTime;
	const float Alpha = FMath::Clamp(Elapsed / LifeDuration, 0.f, 1.f);
	const float Fade = 1.f - Alpha;

	if (VfxShape == EDuckVfxShape::SpiritOrb)
	{
		const FVector TargetChest = OrbTargetActor.IsValid()
			? (OrbTargetActor->GetActorLocation() + FVector(0.f, 0.f, 48.f))
			: (OrbStartLoc + FVector(0.f, 0.f, 90.f));

		const float EaseInOut = FMath::SmoothStep(0.f, 1.f, Alpha);
		const FVector BasePos = FMath::Lerp(OrbStartLoc, TargetChest, EaseInOut);
		const float SpiralRadius = 92.f * (1.f - Alpha) * FMath::Sin(Alpha * PI);
		const float SpiralAngle = Alpha * 4.5f * PI;
		const float ArcLift = FMath::Sin(Alpha * PI) * 85.f;

		const FVector NewPos = BasePos + FVector(
			FMath::Cos(SpiralAngle) * SpiralRadius,
			FMath::Sin(SpiralAngle) * SpiralRadius,
			ArcLift);
		const FVector TravelDir = (NewPos - GetActorLocation()).GetSafeNormal();
		SetActorLocation(NewPos);
		if (!TravelDir.IsNearlyZero())
		{
			SetActorRotation(TravelDir.Rotation());
		}

		const float OrbScale = FMath::Lerp(StartScale, EndScale, Alpha);
		SetActorScale3D(FVector(OrbScale));

		if (Alpha >= 1.f && !bOrbArrived)
		{
			bOrbArrived = true;
			SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"), TargetChest, FRotator::ZeroRotator, FVector(1.1f));
		}
	}
	else if (VfxShape == EDuckVfxShape::SlashArc)
	{
		// Fast snappy ease-out sweep across ~76 degrees with animated SwipeProgress 0 -> 1
		const float EaseAlpha = 1.f - FMath::Pow(1.f - Alpha, 2.2f);
		FRotator SweptRot = SlashBaseRot;
		SweptRot.Yaw += FMath::Lerp(-SlashSweepDegrees * 0.5f, SlashSweepDegrees * 0.5f, EaseAlpha);
		SetActorRotation(SweptRot);

		const float S = FMath::Lerp(StartScale, EndScale, EaseAlpha);
		const float SignY = (SlashSweepDegrees < 0.f) ? -1.f : 1.f;
		SetActorScale3D(FVector(S, S * SignY, S));

		if (DynMat)
		{
			const float FadeAlpha = FMath::Clamp(FMath::Pow(Fade, 1.15f), 0.f, 1.f);
			DynMat->SetScalarParameterValue(TEXT("SwipeProgress"), EaseAlpha);
			DynMat->SetScalarParameterValue(TEXT("FadeAlpha"), FadeAlpha);
			DynMat->SetVectorParameterValue(TEXT("SlashColor"), BaseColor);
		}
	}
	else if (VfxShape == EDuckVfxShape::BeamArc)
	{
		const float W = FMath::Lerp(BeamWidth, 0.01f, Alpha);
		SetActorScale3D(FVector(W, W, BeamLength));
	}
	else if (VfxShape == EDuckVfxShape::GroundWarning)
	{
		const float S = FMath::Lerp(StartScale, EndScale, Alpha);
		SetActorScale3D(FVector(S, S, 1.f));
		if (DynMat)
		{
			DynMat->SetScalarParameterValue(TEXT("FillProgress"), Alpha);
			DynMat->SetScalarParameterValue(TEXT("ZoneAge"), Elapsed);
			DynMat->SetScalarParameterValue(TEXT("FadeAlpha"), FMath::Clamp(Elapsed / 0.12f, 0.f, 1.f));
		}
	}
	else if (VfxShape == EDuckVfxShape::ImpactWave)
	{
		const float S = FMath::Lerp(StartScale, EndScale, 1.f - FMath::Square(Fade));
		SetActorScale3D(FVector(S, S, WaveHeight * FMath::Sin(PI * FMath::Lerp(.25f, .95f, Alpha))));
	}
	else if (VfxShape == EDuckVfxShape::ShockwaveRing)
	{
		const float S = FMath::Lerp(StartScale, EndScale, FMath::Sqrt(Alpha));
		SetActorScale3D(FVector(S, S, 1.f));
		if (DynMat)
		{
			const float SmoothFade = FMath::Clamp(FMath::Pow(Fade, 1.15f), 0.f, 1.f);
			DynMat->SetScalarParameterValue(TEXT("FillProgress"), FMath::Lerp(0.08f, 1.0f, Alpha));
			DynMat->SetScalarParameterValue(TEXT("ZoneAge"), Elapsed);
			DynMat->SetScalarParameterValue(TEXT("FadeAlpha"), SmoothFade);
			if (bUsingCustomGroundMat)
			{
				DynMat->SetVectorParameterValue(TEXT("RingColor"), BaseColor);
				DynMat->SetVectorParameterValue(TEXT("SecondaryColor"), SecondaryColor);
			}
			else
			{
				DynMat->SetVectorParameterValue(TEXT("RingColor"), BaseColor * FMath::Clamp(Fade * 1.4f, 0.f, 1.4f));
			}
		}
	}
	else if (VfxShape == EDuckVfxShape::PillarBeam)
	{
		const float S = FMath::Lerp(StartScale * 0.55f, EndScale * 0.08f, Alpha);
		SetActorScale3D(FVector(S, S, 14.f));
	}
	else
	{
		const float S = FMath::Lerp(StartScale, EndScale, FMath::Sqrt(Alpha));
		SetActorScale3D(FVector(S));
	}

	if (DynMat && VfxShape != EDuckVfxShape::SlashArc && VfxShape != EDuckVfxShape::ShockwaveRing && VfxShape != EDuckVfxShape::GroundWarning)
	{
		const float Strength = VfxShape == EDuckVfxShape::SphereBurst ? 0.45f : (VfxShape == EDuckVfxShape::ImpactWave ? 1.5f : 0.65f);
		DynMat->SetScalarParameterValue(TEXT("OpacityScale"), Fade * Strength);
		DynMat->SetVectorParameterValue(TEXT("Color"), BaseColor * (2.6f * Fade));
		DynMat->SetVectorParameterValue(TEXT("EmissiveColor"), BaseColor * (4.5f * Fade));
		DynMat->SetScalarParameterValue(TEXT("Opacity"), Fade * 0.75f);
	}

	if (Elapsed >= LifeDuration)
	{
		Destroy();
	}
}
