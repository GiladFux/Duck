#include "Core/DuckEnding.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Sound/SoundBase.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckEndingScene
{
	constexpr float CrowScale = 1.386f;		// The boss in the fight: its model at 63% on a body at 220%
	const FVector CrowPlace(900., 0., 0.);
	const FLinearColor DawnGold(1.f, 0.78f, 0.30f);
	const FLinearColor CrowViolet(0.46f, 0.16f, 0.92f);

	static float Ease(float From, float To, float Time)
	{
		return FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((Time - From) / (To - From), 0.f, 1.f), 2.f);
	}

	static ADuckWorldBuilder* FindLand(UWorld* World)
	{
		TActorIterator<ADuckWorldBuilder> It(World);
		return It ? *It : nullptr;
	}
}

using namespace DuckEndingScene;

ADuckEnding::ADuckEnding()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->bConstrainAspectRatio = false;
	Camera->SetFieldOfView(58.f);

	Crow = CreateDefaultSubobject<USceneComponent>(TEXT("Crow"));
	Crow->SetupAttachment(RootComponent);
	Crow->SetRelativeScale3D(FVector(CrowScale));
	auto Part = [this](const TCHAR* Name, const FVector& Place)
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Crow);
		Mesh->SetRelativeLocation(Place);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Mesh;
	};
	CrowBody = Part(TEXT("CrowBody"), FVector::ZeroVector);
	WingL = Part(TEXT("WingL"), FVector(-20., -32., 224.));
	WingR = Part(TEXT("WingR"), FVector(-20., 32., 224.));
}

void ADuckEnding::Begin(ADuckPlayerController* InViewer)
{
	Viewer = InViewer;
	Land = FindLand(GetWorld());
	if (!Land.IsValid()) return;
	Court = Land->BossArenaCenter;
	Court.Z = Land->SampleGroundZ(FVector2D(Court + CrowPlace), Court.Z - 140.f);

	const auto Load = [](const TCHAR* Path) { return LoadObject<UStaticMesh>(nullptr, Path); };
	CrowBody->SetStaticMesh(Load(TEXT("/Game/Duck/Meshes/SM_BossMalcor.SM_BossMalcor")));
	WingL->SetStaticMesh(Load(TEXT("/Game/Duck/Meshes/SM_Malcor_WingL.SM_Malcor_WingL")));
	WingR->SetStaticMesh(Load(TEXT("/Game/Duck/Meshes/SM_Malcor_WingR.SM_Malcor_WingR")));
	if (UStaticMesh* Feather = Load(TEXT("/Game/Duck/Meshes/SM_CrowFeather.SM_CrowFeather")))
	{
		for (int32 I = 0; I < 26; ++I)
		{
			auto* Mesh = NewObject<UStaticMeshComponent>(this);
			Mesh->SetStaticMesh(Feather);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetVisibility(false);
			Mesh->SetupAttachment(RootComponent);
			Mesh->RegisterComponent();
			Feathers.Add(Mesh);
		}
	}

	Land->PoseDawnCage(0.f, 0.f);
	ShowParty(false);
	if (Viewer.IsValid()) Viewer->SetViewTarget(this);
	Sound(TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast"), 0.8f, 0.6f);
	PoseCrow(0.f);
	PoseCamera();
}

void ADuckEnding::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Viewer.IsValid() || !Land.IsValid()) return;
	// Being revived for the last shot hands the view back to the hero.
	if (Viewer->GetViewTarget() != this) Viewer->SetViewTarget(this);
	Time += DeltaTime;
	Shake = FMath::Max(0.f, Shake - DeltaTime * 1.8f);

	if (!bFinished)
	{
		PoseCrow(DeltaTime);

		const FVector Cage = Land->BossArenaCenter + ADuckWorldBuilder::GetCagePlace();
		if (Passed(CageShot + 0.35f, DeltaTime) || Passed(CageShot + 0.8f, DeltaTime))
		{
			Shake = 0.35f;
			ADuckVfxBurst::SpawnBurst(GetWorld(), Cage, DawnGold, 200.f, 620.f, 0.4f);
			Sound(TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast"), 0.7f, 0.8f);
		}
		if (Passed(CageBreaks, DeltaTime))
		{
			Shake = 1.f;
			ADuckVfxBurst::SpawnBurst(GetWorld(), Cage, DawnGold, 150.f, 1500.f, 0.8f, EDuckVfxShape::ShockwaveRing);
			ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion"), Cage, FRotator::ZeroRotator, FVector(5.f));
			Sound(TEXT("/Game/Duck/Audio/SFX_RuneBreak.SFX_RuneBreak"), 1.f, 0.75f);
			Sound(TEXT("/Game/Duck/Audio/SFX_FrostShatter.SFX_FrostShatter"), 0.7f, 0.7f);
		}
		if (Passed(DawnShot, DeltaTime)) BringDawn();
		Land->PoseDawnCage(FMath::Clamp((Time - CageBreaks) / 1.6f, 0.f, 1.f), Ease(CageBreaks + 0.5f, DawnShot + 1.4f, Time));
		if (Passed(DawnShot + 1.5f, DeltaTime) || Passed(DawnShot + 2.6f, DeltaTime))
		{
			// Every player's own duck hops for joy, and the others see it.
			if (auto* Hero = Cast<ADuckPlayerCharacter>(Viewer->GetPawn()); Hero && !Hero->IsDead()) Hero->DoDuckJump();
			Sound(TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack"), 0.6f, 1.1f);
		}
		if (Time >= Length) bFinished = true;
	}
	PoseCamera();
}

void ADuckEnding::Finish()
{
	if (bFinished) return;
	bFinished = true;
	if (Time < DawnShot) BringDawn();
	Time = FMath::Max(Time, Length);
	Shake = 0.f;
	Crow->SetVisibility(false, true);
	for (UStaticMeshComponent* Feather : Feathers) Feather->SetVisibility(false);
	if (Land.IsValid()) Land->PoseDawnCage(1.f, 1.f);
	PoseCamera();
}

void ADuckEnding::Retire()
{
	ShowParty(true);
	SetActorTickEnabled(false);
	// The view still blends from here to the hero.
	SetLifeSpan(1.5f);
}

void ADuckEnding::ApplyAftermath(UWorld* World)
{
	const ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return;
	UDuckStageThemeComponent::ApplyAtmosphereVisuals(World, nullptr, false, UDuckStageThemeComponent::DawnSky);
	// The title theme carries the morning.
	UDuckMusicSubsystem::SyncForPhase(World, EDuckStagePhase::Haven, GS->StageIndex);
	if (ADuckWorldBuilder* Builder = FindLand(World)) Builder->PoseDawnCage(1.f, 1.f);
}

void ADuckEnding::BringDawn()
{
	ApplyAftermath(GetWorld());
	ShowParty(true);
	Crow->SetVisibility(false, true);
	for (UStaticMeshComponent* Feather : Feathers) Feather->SetVisibility(false);
	Sound(TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime"), 0.9f, 0.85f);
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_WorldGoldenMotes.NS_WorldGoldenMotes"),
		Court + FVector(3000., 0., 300.), FRotator::ZeroRotator, FVector(2.5f));
}

void ADuckEnding::PoseCrow(float DeltaTime)
{
	if (Time >= CageShot)
	{
		// Out of sight before the cage fills the picture
		if (Time - DeltaTime < CageShot)
		{
			Crow->SetVisibility(false, true);
			for (UStaticMeshComponent* Feather : Feathers) Feather->SetVisibility(false);
		}
		return;
	}

	// He staggers with his wings thrown up, topples over backwards and comes apart in feathers.
	const float Stagger = FMath::Clamp(Time / 1.2f, 0.f, 1.f);
	const float Topple = FMath::Pow(FMath::Clamp((Time - 1.15f) / 0.85f, 0.f, 1.f), 2.4f);
	const float Fade = FMath::Clamp((Time - 2.25f) / 1.1f, 0.f, 1.f);
	const FVector Place = Court + CrowPlace;
	Crow->SetWorldLocation(Place + FVector(0., 0., 26. * Topple - 90. * Fade));
	Crow->SetWorldRotation(FQuat(FRotator(0.f, 180.f, 0.f)) *
		FQuat(FRotator(8.f * FMath::Sin(Time * 6.f) * (1.f - Topple) * Stagger + 84.f * Topple, 0.f, 5.f * FMath::Sin(Time * 9.f) * (1.f - Topple))));
	Crow->SetWorldScale3D(FVector(CrowScale) * FVector(1.f - 0.45f * Fade, 1.f - 0.25f * Fade, 1.f - 0.3f * Fade));
	const float Spread = 34.f * FMath::Sin(Stagger * UE_HALF_PI) + 9.f * FMath::Sin(Time * 13.f) * (1.f - Topple) - 58.f * Topple;
	WingL->SetRelativeRotation(FRotator(0.f, 0.f, Spread));
	WingR->SetRelativeRotation(FRotator(0.f, 0.f, -Spread));
	Crow->SetVisibility(Fade < 1.f, true);

	if (Passed(0.12f, DeltaTime) || Passed(0.65f, DeltaTime))
	{
		Shake = 0.4f;
		ADuckVfxBurst::SpawnBurst(GetWorld(), Place + FVector(-60., 0., 330.), CrowViolet, 60.f, 420.f, 0.45f);
		Sound(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact"), 0.7f, 0.7f);
	}
	if (Passed(2.f, DeltaTime))
	{
		Shake = 0.9f;
		ADuckVfxBurst::SpawnBurst(GetWorld(), Place + FVector(180., 0., 40.), CrowViolet, 120.f, 900.f, 0.7f, EDuckVfxShape::ShockwaveRing);
		Sound(TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam"), 1.f, 0.75f);
	}
	if (Passed(2.3f, DeltaTime))
	{
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_VoidImplosionBurst.NS_VoidImplosionBurst"), Place + FVector(220., 0., 120.), FRotator::ZeroRotator, FVector(3.f));
		Sound(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast"), 0.9f, 0.7f);
	}

	const float Air = Time - 1.95f;
	for (int32 I = 0; I < Feathers.Num(); ++I)
	{
		// A spread that looks random and is the same on every screen
		const float A = FMath::Frac(I * 0.618034f), B = FMath::Frac(I * 0.754878f + 0.31f), C = FMath::Frac(I * 0.569840f + 0.63f);
		Feathers[I]->SetVisibility(Air > 0.f);
		if (Air <= 0.f) continue;
		const float Rise = 1.f - FMath::Exp(-2.2f * Air);
		const FVector Way = FRotator(0., A * 360., 0.).Vector();
		Feathers[I]->SetWorldLocation(Place + FVector(330. * (B - 0.2f), 260. * (C - 0.5f), 60.) + Way * (160. + 330. * C) * Rise +
			FVector(30. * FMath::Sin(Air * 3.f + A * 9.f), 30. * FMath::Cos(Air * 2.6f + B * 9.f), (260. + 330. * B) * Rise - 70. * Air));
		Feathers[I]->SetWorldRotation(FRotator(200.f * A + 110.f * Air * (B - 0.5f), 360.f * C + 90.f * Air, 160.f * (A - 0.5f)));
		Feathers[I]->SetWorldScale3D(FVector(0.75f + 0.8f * C));
	}
}

void ADuckEnding::PoseCamera()
{
	FVector Eye, Look;
	float Lens = 58.f;
	if (Time < CageShot)
	{
		// Low in front of the king, with his throne behind him
		const float A = Ease(0.f, CageShot, Time);
		const float Down = Ease(1.3f, 2.2f, Time);
		Eye = CrowPlace + FMath::Lerp(FVector(-880., -430., 110.), FVector(-700., -560., 230.), A);
		Look = CrowPlace + FMath::Lerp(FVector(0., 0., 300.), FVector(200., 0., 110.), Down);
	}
	else if (Time < DawnShot)
	{
		const FVector Cage = ADuckWorldBuilder::GetCagePlace();
		const FVector Free = ADuckWorldBuilder::GetFreePlace();
		const float A = Ease(CageShot, DawnShot, Time);
		const float Follow = Ease(CageBreaks + 0.6f, DawnShot + 0.8f, Time);
		Eye = FMath::Lerp(FVector(2560., -980., 520.), FVector(2380., -760., 420.), A);
		Look = FMath::Lerp(Cage, Free, 0.8f * Follow);
		Lens = 50.f;
	}
	else
	{
		// Behind the ducks, looking up at the egg and the sunrise. Drifts on behind the win screen.
		const float A = 1.f - FMath::Exp(-0.35f * (Time - DawnShot));
		Eye = GetPartyPlace() + FMath::Lerp(FVector(-1280., 120., 230.), FVector(-1560., 330., 280.), A);
		Look = ADuckWorldBuilder::GetFreePlace();
		Lens = 74.f;
	}
	// Heights above are from the floor, but the cage and the egg are placed from the middle of the arena.
	const double Floor = Land.IsValid() ? Court.Z - Land->BossArenaCenter.Z : 0.;
	Eye.Z += Floor;
	if (Time < CageShot) Look.Z += Floor;
	// The ducks stand above the caption and the whole egg fits below the upper bar.
	else if (Time >= DawnShot) Look.Z = Eye.Z + 0.045 * FVector::Dist2D(Look, Eye);
	const FVector Base = Land.IsValid() ? FVector(Land->BossArenaCenter) : FVector::ZeroVector;
	const FVector Jitter = 14. * Shake * Shake * FVector(FMath::Sin(Time * 61.f), FMath::Sin(Time * 73.f + 1.f), FMath::Sin(Time * 89.f + 2.f));
	Camera->SetWorldLocationAndRotation(Base + Eye + Jitter, (Look - Eye).Rotation());
	Camera->SetFieldOfView(Lens);
}

void ADuckEnding::ShowParty(bool bShow)
{
	if (!Viewer.IsValid()) return;
	Viewer->HiddenActors.RemoveAllSwap([](const TObjectPtr<AActor>& Actor) { return Actor && Actor->IsA<ADuckPlayerCharacter>(); });
	if (bShow) return;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It) Viewer->HiddenActors.Add(*It);
}

void ADuckEnding::Sound(const TCHAR* Path, float Volume, float Pitch) const
{
	UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, Path), Volume, Pitch);
}
