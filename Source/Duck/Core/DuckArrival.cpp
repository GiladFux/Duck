#include "Core/DuckArrival.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"

namespace DuckArrivalScene
{
	TAutoConsoleVariable<int32> Show(TEXT("Duck.Arrival"), 1,
		TEXT("The short film when a party enters a realm. 0 never, 1 in the game but not in automated tests, 2 always."));

	/** Height of the rift above the landing place, and its size compared with a gate */
	constexpr double RiftHeight = 1900.;
	constexpr double RiftScale = 2.6;
	constexpr double GateMiddle = 330.;
	/** Seconds between two ducks of a party */
	constexpr float Stagger = 0.14f;

	float ArrivalEase(float From, float To, float At) { return FMath::SmoothStep(From, To, At); }
}

ADuckArrival::ADuckArrival()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->bConstrainAspectRatio = false;
	Camera->SetFieldOfView(78.f);

	Rift = CreateDefaultSubobject<USceneComponent>(TEXT("Rift"));
	Rift->SetupAttachment(RootComponent);
	struct FPart { const TCHAR* Name; FVector Place; float Turn; };
	const FVector Low(0., 0., -DuckArrivalScene::GateMiddle);
	for (const FPart& Part : {FPart{TEXT("Surface"), Low, 0.f}, FPart{TEXT("CoronaFront"), Low, 0.f}, FPart{TEXT("CoronaBack"), Low, 180.f},
		FPart{TEXT("OuterRing"), FVector(30., 0., 0.), 0.f}, FPart{TEXT("InnerRing"), FVector(40., 0., 0.), 0.f}})
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Part.Name);
		Mesh->SetupAttachment(Rift);
		Mesh->SetRelativeLocationAndRotation(Part.Place, FRotator(0.f, Part.Turn, 0.f));
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		RiftParts.Add(Mesh);
	}
}

bool ADuckArrival::IsWanted()
{
	const int32 Wanted = DuckArrivalScene::Show.GetValueOnGameThread();
	return Wanted > 1 || (Wanted == 1 && !GIsAutomationTesting);
}

void ADuckArrival::GetRealmColors(const ADuckGameState& State, FLinearColor& OutColor, FLinearColor& OutAccent)
{
	const bool bHaven = State.StagePhase == EDuckStagePhase::Haven;
	const auto Look = bHaven ? EDuckRiftLook::Haven : static_cast<EDuckRiftLook>(DuckCampaign::Stage(State.StageIndex) - 1);
	ADuckBossPortal::GetRiftColors(EDuckPortalMode::EnterBossArena, Look, OutColor, OutAccent);
}

void ADuckArrival::Begin(ADuckPlayerController* InViewer)
{
	Viewer = InViewer;
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const auto* Hero = InViewer ? Cast<ADuckPlayerCharacter>(InViewer->GetPawn()) : nullptr;
	if (!GS || !Hero) return;
	GetRealmColors(*GS, Color, Accent);
	Start = Hero->GetActorLocation();
	PickPlaces(FRotator(0., InViewer->GetControlRotation().Yaw, 0.).Vector());

	const TCHAR* Models[] = {TEXT("SM_RiftSurface"), TEXT("SM_RiftCorona"), TEXT("SM_RiftCorona"), TEXT("SM_RiftRingOuter"), TEXT("SM_RiftRingInner")};
	for (int32 I = 0; I < RiftParts.Num(); ++I)
	{
		auto* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), Models[I], Models[I]));
		RiftParts[I]->SetStaticMesh(Mesh);
		if (!Mesh) continue;
		if (I < 3)
		{
			UMaterialInstanceDynamic* Paint = RiftParts[I]->CreateDynamicMaterialInstance(0, RiftParts[I]->GetMaterial(0));
			if (!Paint) continue;
			Paint->SetVectorParameterValue(TEXT("PortalColor"), Color);
			Paint->SetVectorParameterValue(TEXT("AccentColor"), Accent);
			Paint->SetScalarParameterValue(TEXT("HideFar"), 0.f);
			RiftPaint.Add(Paint);
		}
		else RiftParts[I]->SetCustomPrimitiveDataVector4(0, FVector4(Color.R, Color.G, Color.B, 1.f));
	}
	Rift->SetWorldLocationAndRotation(RiftPlace, FRotationMatrix::MakeFromX(HighEye - RiftPlace).Rotator());

	// The same lens as the hero's, so that nothing jumps when they take over
	if (const auto* Lens = Hero->FindComponentByClass<UCameraComponent>())
	{
		Camera->PostProcessSettings = Lens->PostProcessSettings;
		Camera->PostProcessBlendWeight = Lens->PostProcessBlendWeight;
	}
	Sound(TEXT("/Game/Duck/Audio/SFX_RealmFall.SFX_RealmFall"), 0.9f);
	PoseRift(0.f);
	PoseHeroes(0.f);
	PoseCamera();
	InViewer->SetViewTarget(this);
}

void ADuckArrival::PickPlaces(const FVector& Forward)
{
	const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
	const FCollisionShape Lens = FCollisionShape::MakeSphere(45.f);
	const FVector Chest = Start + FVector(0., 0., 60.), Up = FVector::UpVector;
	FHitResult Hit;
	// Some landings lie under an arch or an overhang.
	double Height = DuckArrivalScene::RiftHeight;
	if (GetWorld()->SweepSingleByObjectType(Hit, Chest, Chest + Up * (Height + 500.), FQuat::Identity, Solid, FCollisionShape::MakeSphere(120.f))) Height = FMath::Clamp(Hit.Distance - 420., 450., Height);

	auto IsClear = [&](const FVector& From, const FVector& To) { return !GetWorld()->SweepSingleByObjectType(Hit, From, To, FQuat::Identity, Solid, Lens); };
	bool bFound = false;
	for (const double Back : {2500., 1900., 1400., 1000., 700.})
	{
		// Behind the hero if possible, else from a side
		for (const double Turn : {0., 24., -24., 48., -48., 75., -75., 110., -110., 150., -150.})
		{
			const FVector Away = -Forward.RotateAngleAxis(Turn, Up);
			const FVector Eye = Start + Away * Back + Up * FMath::Min(Back * 0.5 + 120., Height * 0.85);
			RiftPlace = Start + Up * Height - Away * 0.12 * Back;
			if (!IsClear(Chest, Eye) || !IsClear(Eye, RiftPlace)) continue;
			HighEye = Eye;
			bFound = true;
			break;
		}
		if (bFound) break;
	}
	if (!bFound)
	{
		HighEye = Start - Forward * 420. + Up * 220.;
		RiftPlace = Start + Up * Height;
	}
	// Down along the line of sight that was just checked
	LowEye = FMath::Lerp(Chest, HighEye, FMath::Min(1., 820. / FVector::Dist(Chest, HighEye)));
}

void ADuckArrival::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Viewer.IsValid()) return;
	if (Viewer->GetViewTarget() != this) Viewer->SetViewTarget(this);
	// Building the realm took a moment. That frame must not swallow the film.
	const float Step = FMath::Min(DeltaTime, 0.05f);
	Time += Step;
	Shake = FMath::Max(0.f, Shake - Step * 2.2f);
	PoseRift(Step);
	PoseHeroes(Step);
	PoseCamera();
}

void ADuckArrival::Skip()
{
	Time = FMath::Max(Time, Length - 0.3f);
	Shake = 0.f;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It) Hide(**It, false);
}

void ADuckArrival::Retire()
{
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It) Hide(**It, false);
	SetActorTickEnabled(false);
	Rift->SetVisibility(false, true);
	SetLifeSpan(0.5f);
}

void ADuckArrival::Hide(ADuckPlayerCharacter& Hero, bool bHide) const
{
	if (!Viewer.IsValid()) return;
	if (bHide) Viewer->HiddenActors.AddUnique(&Hero);
	else Viewer->HiddenActors.RemoveSwap(&Hero);
}

void ADuckArrival::PoseRift(float DeltaTime)
{
	using namespace DuckArrivalScene;
	const float Open = ArrivalEase(0.35f, 0.8f, Time) * (1.f - ArrivalEase(LandAt - 0.1f, LandAt + 0.5f, Time));
	Rift->SetVisibility(Open > 0.01f, true);
	Rift->SetWorldScale3D(FVector(RiftScale * FMath::Max(0.05f, Open)));
	const float Surge = FMath::Clamp(1.f - FMath::Abs(Time - DropAt) / 0.35f, 0.f, 1.f);
	for (UMaterialInstanceDynamic* Paint : RiftPaint)
	{
		Paint->SetScalarParameterValue(TEXT("Open"), Open);
		Paint->SetScalarParameterValue(TEXT("Activation"), 0.6f * Surge);
		Paint->SetScalarParameterValue(TEXT("SpinPhase"), Time * 1.4f);
	}
	if (RiftParts.Num() == 5)
	{
		RiftParts[3]->AddRelativeRotation(FRotator(0.f, 0.f, DeltaTime * 80.f));
		RiftParts[4]->AddRelativeRotation(FRotator(0.f, 0.f, -DeltaTime * 130.f));
	}
	if (Passed(DropAt - 0.05f, DeltaTime))
	{
		ADuckVfxBurst::SpawnBurst(GetWorld(), RiftPlace, Accent, 200.f, 1100.f, 0.5f, EDuckVfxShape::ShockwaveRing);
	}
}

void ADuckArrival::PoseHeroes(float DeltaTime)
{
	using namespace DuckArrivalScene;
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;
	const APawn* Own = Viewer.IsValid() ? Viewer->GetPawn() : nullptr;
	int32 Follower = 0;
	for (APlayerState* Player : GS->PlayerArray)
	{
		auto* Hero = Player ? Cast<ADuckPlayerCharacter>(Player->GetPawn()) : nullptr;
		if (!Hero || Hero->IsDead()) continue;
		Hero->NoteFilm();
		// Everyone sees themselves come first.
		const float Late = Hero == Own ? 0.f : Stagger * ++Follower;
		const float Air = (Time - DropAt - Late) / FallSeconds;
		Hide(*Hero, Air <= 0.f);
		if (Air >= 1.f)
		{
			if (!Passed(LandAt + Late, DeltaTime)) continue;
			Hero->LandArrival();
			const FVector Feet = Hero->GetActorLocation() - FVector(0., 0., 84.);
			ADuckVfxBurst::SpawnBurst(GetWorld(), Feet + FVector(0., 0., 48.), Accent, 60.f, 560.f, 0.55f, EDuckVfxShape::ShockwaveRing);
			ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst"), Feet, FRotator::ZeroRotator, FVector(1.3f), Color);
			ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst"), Feet, FRotator(90.f, 0.f, 0.f), FVector(2.2f));
			if (Hero == Own)
			{
				Shake = 1.f;
				Sound(TEXT("/Game/Duck/Audio/SFX_RealmLand.SFX_RealmLand"), 1.f);
			}
			else
			{
				Shake = FMath::Max(Shake, 0.4f);
				Sound(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam"), 0.35f, 1.1f + 0.08f * Follower);
			}
			continue;
		}
		if (Air <= 0.f) continue;

		// Out of the rift, then down faster and faster, head over tail. The wings catch the last bit.
		const FVector Ground = Hero->GetActorLocation();
		const FVector Offset = (RiftPlace - Ground) * FVector(1. - FMath::Sqrt(Air), 1. - FMath::Sqrt(Air), 1. - (0.2 * Air + 0.8 * Air * Air));
		const float Turn = 1.f - ArrivalEase(0.f, 0.86f, Air);
		const float Wings = ArrivalEase(0.55f, 0.8f, Air);
		Hero->PoseArrival(Offset, FRotator(-700.f * Turn, 0.f, (Follower % 2 ? -160.f : 120.f) * Turn),
			Wings * (52.f + 34.f * FMath::Sin(Time * 46.f)) + (1.f - Wings) * 28.f);
	}
}

void ADuckArrival::PoseCamera()
{
	using namespace DuckArrivalScene;
	auto* Hero = Viewer.IsValid() ? Cast<ADuckPlayerCharacter>(Viewer->GetPawn()) : nullptr;
	if (!Hero) return;
	// The wide view keeps the rift above and the land below, then follows the hero down.
	const FVector Falling = Hero->GetActorLocation() + Hero->GetArrivalOffset() + FVector(0., 0., 20.);
	const FVector Wide = FMath::Lerp(Start, RiftPlace, 0.62);
	const FVector Eye = FMath::Lerp(HighEye, LowEye, ArrivalEase(0.55f, LandAt + 0.05f, Time));
	const FVector Look = FMath::Lerp(Wide, Falling, ArrivalEase(DropAt + 0.05f, LandAt - 0.1f, Time));
	FVector Place = Eye;
	FQuat Turn = (Look - Eye).ToOrientationQuat();
	float Lens = 78.f;

	const float Glide = ArrivalEase(LandAt, Length - 0.05f, Time);
	if (Glide > 0.f)
	{
		FMinimalViewInfo View;
		Hero->CalcCamera(0.f, View);
		Place = FMath::Lerp(Place, View.Location, Glide);
		Turn = FQuat::Slerp(Turn, View.Rotation.Quaternion(), Glide);
		Lens = FMath::Lerp(Lens, View.FOV, Glide);
	}
	Place += 16. * Shake * Shake * FVector(FMath::Sin(Time * 61.f), FMath::Sin(Time * 73.f + 1.f), FMath::Sin(Time * 89.f + 2.f));
	Camera->SetWorldLocationAndRotation(Place, Turn);
	Camera->SetFieldOfView(Lens);
}

void ADuckArrival::Sound(const TCHAR* Path, float Volume, float Pitch) const
{
	UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, Path), Volume, Pitch);
}
