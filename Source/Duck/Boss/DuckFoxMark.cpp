#include "Boss/DuckFoxMark.h"
#include "Boss/DuckDuelBoss.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckGameState.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

namespace
{
	const FLinearColor Amber(1.f, .055f, .012f);
	const FLinearColor BlueWhite(.45f, .78f, 1.f);
	const FLinearColor MoonGold(.95f, .86f, .68f);
	constexpr float MarkStep = 150.f;
	constexpr int32 RingPieces = 56;
	constexpr float StageLightIntensity = 7.5f;
}

ADuckFoxMark::ADuckFoxMark()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	auto Add = [this](const TCHAR* Name)
	{
		auto* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		return Mesh;
	};
	Outline = Add(TEXT("Outline"));
	Fill = Add(TEXT("Fill"));
	Flames = Add(TEXT("Flames"));
}

void ADuckFoxMark::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckFoxMark, Shape, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckFoxMark, Length, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckFoxMark, Width, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckFoxMark, Duration, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckFoxMark, Hold, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckFoxMark, Goal, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckFoxMark, StartTime, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckFoxMark, Tint, COND_InitialOnly);
}

ADuckFoxMark* ADuckFoxMark::Begin(AActor& Caster, const FVector& Place, const FRotator& Facing, EDuckFoxMarkShape InShape)
{
	UWorld* World = Caster.GetWorld();
	auto* Mark = World->SpawnActorDeferred<ADuckFoxMark>(StaticClass(), FTransform(Facing, Place), &Caster, Cast<APawn>(&Caster), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Mark->Shape = InShape;
	Mark->StartTime = World->GetTimeSeconds();
	if (const auto* Boss = Cast<ADuckDuelBoss>(&Caster)) Mark->Tint = Boss->GetMarkColor().ToFColor(true);
	return Mark;
}

ADuckFoxMark* ADuckFoxMark::Finish(float LifeSeconds)
{
	SetLifeSpan(LifeSeconds);
	FinishSpawning(GetActorTransform());
	return this;
}

ADuckFoxMark* ADuckFoxMark::Lane(AActor& Caster, const FVector& From, const FVector& To, float HalfWidth, float Windup)
{
	auto* Mark = Begin(Caster, From, FRotator(0.f, (To - From).Rotation().Yaw, 0.f), EDuckFoxMarkShape::Lane);
	Mark->Length = FVector::Dist2D(From, To);
	Mark->Width = HalfWidth;
	Mark->Duration = Windup;
	return Mark->Finish(Windup + .12f);
}

ADuckFoxMark* ADuckFoxMark::Fan(AActor& Caster, const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Windup)
{
	auto* Mark = Begin(Caster, Center, FRotator(0.f, Facing.Rotation().Yaw, 0.f), EDuckFoxMarkShape::Fan);
	Mark->Length = Radius;
	Mark->Width = HalfAngle;
	Mark->Duration = Windup;
	return Mark->Finish(Windup + .12f);
}

ADuckFoxMark* ADuckFoxMark::Wave(AActor& Caster, const FVector& Center, float From, float To, float Seconds)
{
	auto* Mark = Begin(Caster, Center, FRotator::ZeroRotator, EDuckFoxMarkShape::Wave);
	Mark->Length = To;
	Mark->Width = From;
	Mark->Duration = Seconds;
	return Mark->Finish(Seconds + .1f);
}

ADuckFoxMark* ADuckFoxMark::FireRing(AActor& Caster, const FVector& Center, const FVector& InGoal, float From, float To, float Closing, float Holding)
{
	auto* Mark = Begin(Caster, Center, FRotator::ZeroRotator, EDuckFoxMarkShape::FireRing);
	Mark->Length = To;
	Mark->Width = From;
	Mark->Duration = Closing;
	Mark->Hold = Holding;
	Mark->Goal = InGoal;
	return Mark->Finish(Closing + Holding);
}

ADuckFoxMark* ADuckFoxMark::Stage(AActor& Caster, const FVector& Center, float Radius, float Seconds)
{
	auto* Mark = Begin(Caster, Center, FRotator::ZeroRotator, EDuckFoxMarkShape::Stage);
	Mark->Length = Radius;
	Mark->Duration = Seconds;
	return Mark->Finish(Seconds);
}

float ADuckFoxMark::GetAge() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return FMath::Max(0.f, float((State && !HasAuthority() ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - StartTime));
}

float ADuckFoxMark::GetRadius() const
{
	return IsRing() ? FMath::Lerp(Width, Length, FMath::Clamp(GetAge() / Duration, 0.f, 1.f)) : Length;
}

FVector ADuckFoxMark::GetCenter() const
{
	if (Shape != EDuckFoxMarkShape::FireRing) return GetActorLocation();
	return FMath::Lerp(GetActorLocation(), FVector(Goal), FMath::Clamp((GetAge() - Duration) / FMath::Max(.1f, Hold), 0.f, 1.f));
}

void ADuckFoxMark::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}
	UStaticMesh* Bar = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UStaticMesh* Flame = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_Shot_Wisp.SM_Shot_Wisp"));
	Outline->SetStaticMesh(Bar);
	Fill->SetStaticMesh(Bar);
	Flames->SetStaticMesh(Flame ? Flame : Bar);
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")))
	{
		Glow = UMaterialInstanceDynamic::Create(Base, this);
		for (UInstancedStaticMeshComponent* Mesh : {Outline.Get(), Fill.Get(), Flames.Get()})
		{
			for (int32 Slot = 0; Slot < FMath::Max(1, Mesh->GetNumMaterials()); ++Slot) Mesh->SetMaterial(Slot, Glow);
		}
	}
	if (Shape == EDuckFoxMarkShape::Lane)
	{
		const int32 Pieces = FMath::Max(1, FMath::CeilToInt(Length / MarkStep));
		for (int32 I = 0; I < Pieces; ++I) Floors.Add(FloorAt(GetActorLocation() + GetActorForwardVector() * (I + .5f) * Length / Pieces));
	}
	else if (Shape == EDuckFoxMarkShape::Stage)
	{
		StageDisc = NewObject<UStaticMeshComponent>(this, TEXT("StageDisc"), RF_Transient);
		StageDisc->SetMobility(EComponentMobility::Movable);
		StageDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		StageDisc->SetGenerateOverlapEvents(false);
		StageDisc->SetCanEverAffectNavigation(false);
		StageDisc->SetCastShadow(false);
		StageDisc->SetReceivesDecals(false);
		StageDisc->SetRelativeLocation(FVector(0., 0., 2.));
		StageDisc->SetRelativeScale3D(FVector(Length / 50.f, Length / 50.f, .01f));
		if (UStaticMesh* DiscMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")))
		{
			StageDisc->SetStaticMesh(DiscMesh);
		}
		UMaterialInterface* LitBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
		if (!LitBase) LitBase = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (LitBase)
		{
			if (UMaterialInstanceDynamic* StageMat = UMaterialInstanceDynamic::Create(LitBase, this))
			{
				const FLinearColor Parchment(.19f, .16f, .14f, 1.f);
				StageMat->SetVectorParameterValue(TEXT("Color"), Parchment);
				StageMat->SetVectorParameterValue(TEXT("BaseColor"), Parchment);
				StageMat->SetVectorParameterValue(TEXT("AccentColor"), Parchment);
				StageMat->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor::Black);
				StageMat->SetScalarParameterValue(TEXT("EmissiveIntensity"), 0.f);
				StageMat->SetScalarParameterValue(TEXT("Roughness"), .92f);
				StageMat->SetScalarParameterValue(TEXT("Metallic"), 0.f);
				StageMat->SetScalarParameterValue(TEXT("HitFlash"), 0.f);
				StageMat->SetScalarParameterValue(TEXT("DetailAlbedoStrength"), 0.f);
				StageMat->SetScalarParameterValue(TEXT("DetailNormalStrength"), 0.f);
				StageMat->SetScalarParameterValue(TEXT("DetailRoughnessStrength"), 0.f);
				StageDisc->SetMaterial(0, StageMat);
			}
		}
		StageDisc->SetupAttachment(RootComponent);
		StageDisc->RegisterComponent();

		StageLight = NewObject<USpotLightComponent>(this, TEXT("StageLight"), RF_Transient);
		StageLight->SetMobility(EComponentMobility::Movable);
		StageLight->SetRelativeLocation(FVector(0., 0., 2600.));
		StageLight->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
		StageLight->SetOuterConeAngle(44.f);
		StageLight->SetInnerConeAngle(34.f);
		StageLight->SetAttenuationRadius(4600.f);
		StageLight->SetCastShadows(true);
		StageLight->bUseInverseSquaredFalloff = false;
		StageLight->LightFalloffExponent = 1.6f;
		StageLight->SetIntensityUnits(ELightUnits::Unitless);
		StageLight->SetLightColor(FLinearColor(1.f, .90f, .74f));
		StageLight->SetIntensity(StageLightIntensity);
		StageLight->SetupAttachment(RootComponent);
		StageLight->RegisterComponent();
	}
	Draw();
}

float ADuckFoxMark::FloorAt(const FVector& Place) const
{
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByObjectType(Hit, Place + FVector(0., 0., 160.), Place - FVector(0., 0., 260.), FCollisionObjectQueryParams(ECC_WorldStatic))
		? Hit.ImpactPoint.Z : Place.Z;
}

void ADuckFoxMark::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Seen += DeltaTime;
	Draw();
}

void ADuckFoxMark::Put(UInstancedStaticMeshComponent* Mesh, int32& Used, const FVector& Place, const FRotator& Turn, const FVector& Scale) const
{
	const FTransform Pose(Turn, Place, Scale);
	if (Used < Mesh->GetInstanceCount()) Mesh->UpdateInstanceTransform(Used, Pose, true, false, true);
	else Mesh->AddInstance(Pose, true);
	++Used;
}

void ADuckFoxMark::Draw()
{
	const float Done = FMath::Clamp(GetAge() / FMath::Max(KINDA_SMALL_NUMBER, Duration), 0.f, 1.f);
	if (Glow && Shape != EDuckFoxMarkShape::Stage)
	{
		// Turns white-hot in the last moments, whatever the shape.
		const float Heat = Shape == EDuckFoxMarkShape::Lane || Shape == EDuckFoxMarkShape::Fan ? FMath::Clamp((Done - .7f) / .25f, 0.f, 1.f) : 0.f;
		const FLinearColor Color = FMath::Lerp(Tint.A ? FLinearColor::FromSRGBColor(Tint) : Amber, BlueWhite, Heat);
		Glow->SetVectorParameterValue(TEXT("Color"), Color);
		Glow->SetVectorParameterValue(TEXT("EmissiveColor"), Color * FMath::Lerp(1.6f, 4.5f, Heat));
	}

	int32 Lines = 0, Bars = 0, Fires = 0;
	const FVector Middle = GetCenter();
	const FRotator Facing = GetActorRotation();
	const float Radius = GetRadius();
	if (Shape == EDuckFoxMarkShape::Lane)
	{
		const FVector Ahead = Facing.Vector();
		const FVector Side(-Ahead.Y, Ahead.X, 0.);
		const float Piece = Length / Floors.Num();
		for (int32 I = 0; I < Floors.Num(); ++I)
		{
			FVector Place = Middle + Ahead * (I + .5f) * Piece;
			Place.Z = Floors[I] + 5.;
			for (float Edge : {-1.f, 1.f}) Put(Outline, Lines, Place + Side * Edge * Width, Facing, FVector(Piece / 100.f, .09f, .05f));
			const bool bLit = (I + .5f) / Floors.Num() <= Done;
			Put(Fill, Bars, Place, Facing, bLit ? FVector(.16f, Width * .012f, .03f) : FVector(.05f, Width * .003f, .02f));
		}
	}
	else if (Shape == EDuckFoxMarkShape::Fan)
	{
		const bool bWhole = Width >= 180.f;
		auto Arc = [&](UInstancedStaticMeshComponent* Mesh, int32& Used, float At, float Thick)
		{
			const int32 Pieces = FMath::Max(6, FMath::RoundToInt(Width / 4.f));
			const float Turn = 2.f * Width / Pieces;
			for (int32 I = 0; I < Pieces; ++I)
			{
				const FRotator Way(0.f, Facing.Yaw - Width + (I + .5f) * Turn, 0.f);
				Put(Mesh, Used, Middle + Way.Vector() * At + FVector(0., 0., 6.), Way + FRotator(0.f, 90.f, 0.f),
					FVector(2.f * At * FMath::Tan(FMath::DegreesToRadians(Turn * .5f)) / 100.f + .02f, Thick, .05f));
			}
		};
		Arc(Outline, Lines, Radius, .1f);
		if (!bWhole)
		{
			for (float Edge : {-1.f, 1.f})
			{
				const FRotator Way(0.f, Facing.Yaw + Edge * Width, 0.f);
				Put(Outline, Lines, Middle + Way.Vector() * Radius * .5f + FVector(0., 0., 6.), Way, FVector(Radius / 100.f, .09f, .05f));
			}
		}
		Arc(Fill, Bars, FMath::Max(20.f, Radius * Done), .05f + .1f * Done);
	}
	else if (Shape == EDuckFoxMarkShape::Stage)
	{
		const float Rise = FMath::Clamp(.25f + Seen / .25f, 0.f, 1.f);
		if (Glow)
		{
			Glow->SetVectorParameterValue(TEXT("Color"), MoonGold);
			Glow->SetVectorParameterValue(TEXT("EmissiveColor"), MoonGold * (1.15f * Rise));
		}
		if (StageLight)
		{
			StageLight->SetIntensity(StageLightIntensity * Rise);
		}
		const float Gap = 2.f * PI * Radius / RingPieces;
		for (int32 I = 0; I < RingPieces; ++I)
		{
			const FRotator Way(0.f, 360.f * I / RingPieces, 0.f);
			const FVector Place = Middle + Way.Vector() * Radius;
			Put(Outline, Lines, Place + FVector(0., 0., 5.), Way + FRotator(0.f, 90.f, 0.f), FVector(Gap / 100.f + .03f, .16f, .05f));
		}
	}
	else
	{
		// Flames lean and flicker, each out of step with the next.
		const bool bWall = Shape == EDuckFoxMarkShape::FireRing;
		const float RiseIn = bWall ? .35f : .14f;
		const float FadeOut = bWall ? .3f : .12f;
		const float Rise = FMath::Clamp(Seen / RiseIn, 0.f, 1.f) * FMath::Clamp((Duration + Hold + .1f - GetAge()) / FadeOut, 0.f, 1.f);
		for (int32 I = 0; I < RingPieces; ++I)
		{
			const FRotator Way(0.f, 360.f * I / RingPieces, 0.f);
			const FVector Place = Middle + Way.Vector() * Radius;
			const float Flick = .8f + .2f * FMath::Sin(Seen * 13.f + I * 2.4f);
			const float Gap = 2.f * PI * Radius / RingPieces;
			const float Fat = FMath::Clamp(Gap / 42.f, .8f, 4.2f);
			const float Tall = (bWall ? 3.8f : 1.5f) * Flick * Rise;
			Put(Flames, Fires, Place + FVector(0., 0., bWall ? 42. : 22.), FRotator(-90.f, Way.Yaw, 0.f), FVector(FMath::Max(.05f, Tall), Fat, Fat));
			Put(Outline, Lines, Place + FVector(0., 0., 5.), Way + FRotator(0.f, 90.f, 0.f), FVector(Gap / 100.f + .03f, .14f, .05f));
		}
	}
	for (UInstancedStaticMeshComponent* Mesh : {Outline.Get(), Fill.Get(), Flames.Get()}) Mesh->MarkRenderStateDirty();
}
