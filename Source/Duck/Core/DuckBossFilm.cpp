#include "Core/DuckBossFilm.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckCrowKing.h"
#include "Camera/CameraComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Sound/SoundBase.h"
#include "Stage/DuckWorldBuilder.h"

// Places are from the middle of the arena, on the floor. The party comes in at -X, the throne stands at +X.
namespace DuckBossFilmScene
{
	TAutoConsoleVariable<int32> ShowFilm(TEXT("Duck.BossFilm"), 1,
		TEXT("The film of the last boss's entrance. 0 never, 1 in the game but not in automated tests, 2 always."));

	constexpr int32 BirdCount = 18;
	constexpr double SitX = ADuckWorldBuilder::ThroneX + 20.;	// His feet, in front of the seat
	constexpr double JumpX = 4010.;
	const FVector FightPlace(300., 0., 0.);		// Where the game puts the real one
	const FLinearColor Violet(.46f, .16f, .92f);

	float FilmEase(float From, float To, float Time)
	{
		const float X = FMath::Clamp((Time - From) / (To - From), 0.f, 1.f);
		return X * X * (3.f - 2.f * X);
	}

	/** Height of the steps of the throne and of the hall below his feet (SM_Arena_Throne, SM_Arena_HallSteps) */
	double StepHeight(double X)
	{
		static constexpr double Steps[][2] = {{4290., 200.}, {4190., 172.}, {4070., 144.}, {4020., 114.}, {3860., 76.}, {3700., 38.}};
		for (const auto& Step : Steps) if (X > Step[0]) return Step[1];
		return 0.;
	}
}

ADuckBossFilm::ADuckBossFilm()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->bConstrainAspectRatio = false;
	// The same body as in the fight. This film belongs to one machine, so nothing of it is sent.
	Crow = CreateDefaultSubobject<UDuckCrowBody>(TEXT("Crow"));
	Crow->SetIsReplicated(false);
	Crow->SetupAttachment(RootComponent);
	Key = CreateDefaultSubobject<UPointLightComponent>(TEXT("Key"));
	Rim = CreateDefaultSubobject<UPointLightComponent>(TEXT("Rim"));
	for (UPointLightComponent* Light : {Key.Get(), Rim.Get()})
	{
		Light->SetupAttachment(RootComponent);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->bUseInverseSquaredFalloff = false;
		Light->LightFalloffExponent = 2.f;
		Light->SetAttenuationRadius(1100.f);
	}
	Key->SetLightColor(FLinearColor(.78f, .72f, 1.f));
	Rim->SetLightColor(FLinearColor(1.f, .22f, .30f));
}

bool ADuckBossFilm::IsWanted()
{
	const int32 Wanted = DuckBossFilmScene::ShowFilm.GetValueOnGameThread();
	return Wanted > 1 || (Wanted == 1 && !GIsAutomationTesting);
}

void ADuckBossFilm::Begin(ADuckPlayerController* InViewer, float Since)
{
	using namespace DuckBossFilmScene;
	Viewer = InViewer;
	const TActorIterator<ADuckWorldBuilder> Found(GetWorld());
	if (!Found || !InViewer) return;
	Land = *Found;
	Floor = Land->BossArenaCenter - FVector(0., 0., 140.);
	Time = Since;
	Crow->SetStage(1);
	Crow->Strike(uint8(ECrowPose::Sit), 0.f);
	auto* Body = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_Crow_Bird.SM_Crow_Bird"));
	auto* Wing = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_Crow_BirdWing.SM_Crow_BirdWing"));
	for (int32 I = 0; I < BirdCount * 3; ++I)
	{
		auto* Mesh = NewObject<UStaticMeshComponent>(this);
		Mesh->SetStaticMesh(I % 3 ? Wing : Body);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		Mesh->SetupAttachment(RootComponent);
		Mesh->RegisterComponent();
		Birds.Add(Mesh);
	}
	HidePortal(true);
	InViewer->SetViewTarget(this);
	Sound(TEXT("SFX_GaleCast"), .8f, .5f);
	Sound(TEXT("SFX_BellToll"), .7f, .55f);
	PoseCrow(0.f);
	PoseBirds();
	PoseCamera();
}

void ADuckBossFilm::Retire()
{
	HidePortal(false);
	SetActorTickEnabled(false);
	// The real one stands in his place from now on. The view still blends from here to the hero.
	Crow->SetVisibility(false, true);
	Key->SetVisibility(false);
	Rim->SetVisibility(false);
	for (UStaticMeshComponent* Bird : Birds) Bird->SetVisibility(false);
	SetLifeSpan(1.5f);
}

void ADuckBossFilm::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Viewer.IsValid() || !Land.IsValid()) return;
	if (Viewer->GetViewTarget() != this) Viewer->SetViewTarget(this);
	Time += DeltaTime;
	Shake = FMath::Max(0.f, Shake - DeltaTime * 1.7f);
	PoseCrow(DeltaTime);
	PoseBirds();
	PoseCamera();
}

FVector ADuckBossFilm::CrowPlace() const
{
	using namespace DuckBossFilmScene;
	if (Time < DiveShot)
	{
		const double X = FMath::Lerp(SitX, JumpX, FMath::Clamp((Time - Walks) / (Jumps - Walks), 0.f, 1.f));
		// One foot is down at each step, so the body sinks between two of them.
		const double Z = .25 * (StepHeight(X - 60.) + StepHeight(X - 20.) + StepHeight(X + 20.) + StepHeight(X + 60.));
		const double Up = FMath::Max(0.f, Time - Jumps - .3f);
		return FVector(X - 900. * Up, 0., Z + 2600. * Up);
	}
	const double Fall = FMath::Square(FMath::Clamp((Time - DiveShot) / (Lands - DiveShot), 0.f, 1.f));
	return FMath::Lerp(FVector(1750., 0., 1500.), FightPlace, Fall);
}

void ADuckBossFilm::PoseCrow(float DeltaTime)
{
	using namespace DuckBossFilmScene;
	const FVector Place = Floor + CrowPlace();
	Crow->SetWorldLocationAndRotation(Place, FRotator(0., 180., 0.));
	auto Stomp = [this](const FVector& At, float Power)
	{
		Shake = FMath::Max(Shake, Power);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"), At + FVector(0., 0., 10.), FRotator::ZeroRotator, FVector(2.5f));
		Sound(TEXT("SFX_StoneSlam"), .35f + .4f * Power, 1.05f - .3f * Power);
	};
	if (Passed(1.6f, DeltaTime)) Sound(TEXT("SFX_TenguScreech"), .25f, .7f);
	if (Passed(Wakes - .2f, DeltaTime)) Crow->Strike(uint8(ECrowPose::Sit), .2f);
	if (Passed(Wakes, DeltaTime))
	{
		Shake = .35f;
		Sound(TEXT("SFX_HexBlast"), .8f, .55f);
		Sound(TEXT("SFX_BellToll"), .8f, .42f);
	}
	if (Passed(Rises, DeltaTime))
	{
		Crow->Strike(uint8(ECrowPose::Rise), .95f);
		Sound(TEXT("SFX_ShadowCast"), .8f, .6f);
	}
	if (Passed(Walks, DeltaTime)) Crow->Strike(uint8(ECrowPose::Roam));
	for (float At = Walks + .35f; At < Jumps - .1f; At += .55f) if (Passed(At, DeltaTime)) Stomp(Place, .42f);
	if (Passed(Jumps, DeltaTime)) Crow->Strike(uint8(ECrowPose::TakeOff), .28f);
	if (Passed(Jumps + .3f, DeltaTime))
	{
		Shake = .5f;
		ADuckVfxBurst::SpawnBurst(GetWorld(), Place, Violet, 90.f, 700.f, .5f, EDuckVfxShape::ShockwaveRing);
		Sound(TEXT("SFX_DashWhoosh"), 1.f, .55f);
	}
	// Already at full speed in the first picture of the dive
	if (Passed(DiveShot, DeltaTime))
	{
		Crow->Strike(uint8(ECrowPose::Dive), .01f);
		Sound(TEXT("SFX_TenguDive"), 1.f, .6f);
	}
	if (Passed(Lands, DeltaTime))
	{
		Crow->Strike(uint8(ECrowPose::DiveLand));
		Stomp(Place, 1.f);
		ADuckVfxBurst::SpawnBurst(GetWorld(), Place + FVector(0., 0., 30.), Violet, 120.f, 1500.f, .7f, EDuckVfxShape::ShockwaveRing);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_VoidImplosionBurst.NS_VoidImplosionBurst"), Place + FVector(0., 0., 120.), FRotator::ZeroRotator, FVector(3.f));
		Sound(TEXT("SFX_RealmLand"), 1.f, .7f);
	}
	if (Passed(Roars - .5f, DeltaTime)) Crow->Strike(uint8(ECrowPose::Roar), .5f);
	if (Passed(Roars, DeltaTime))
	{
		Shake = 1.1f;
		ADuckVfxBurst::SpawnBurst(GetWorld(), Place + FVector(0., 0., 200.), FLinearColor(1.f, .12f, .2f), 150.f, 1300.f, .6f, EDuckVfxShape::ShockwaveRing);
		Sound(TEXT("SFX_TenguScreech"), 1.f, .5f);
		Sound(TEXT("SFX_DuckQuack"), .8f, .3f);
	}
	if (Time > Roars && Time < Roars + 1.1f) Shake = FMath::Max(Shake, .55f);
}

void ADuckBossFilm::PoseBirds()
{
	using namespace DuckBossFilmScene;
	for (int32 I = 0; I < Birds.Num() / 3; ++I)
	{
		// A spread that looks random and is the same on every screen
		const double A = FMath::Frac(I * .618034), B = FMath::Frac(I * .754878 + .31), C = FMath::Frac(I * .56984 + .63);
		auto At = [&](float T)
		{
			const double Turn = 2. * UE_PI * A + T * (.55 + .5 * B);
			// They circle the cage, gather round him when he wakes, and fly apart where he lands.
			const double Close = FilmEase(Wakes, Wakes + 1.2f, T);
			const double Wide = FMath::Lerp(560. + 620. * C, 330. + 330. * C, Close);
			FVector Spot = FVector(ADuckWorldBuilder::ThroneX - 250., 0., FMath::Lerp(620. + 700. * B, 480. + 420. * B, Close)) + FVector(FMath::Cos(Turn) * Wide * .8, FMath::Sin(Turn) * Wide, 40. * FMath::Sin(T * 2. + 9. * B));
			if (T < DiveShot) return Spot + FVector(-700., 0., 1100.) * FMath::Square(FMath::Max(0.f, T - Jumps));
			const FVector Trail = FMath::Lerp(FVector(1750., 0., 1500.), FightPlace + FVector(0., 0., 200.), FMath::Min(1., FMath::Square((T - DiveShot) / (Lands - DiveShot)) * .95)) +
				FVector(420. * B + 120., (A - .5) * 560., 260. * C);
			const double Out = FMath::Max(0.f, T - Lands);
			return Trail + FVector(FMath::Cos(Turn) * 900., FMath::Sin(Turn) * 1300., 420. + 300. * B) * Out * 1.1;
		};
		const FVector Here = At(Time), Ahead = At(Time + .03f);
		const FQuat Way = (Ahead - Here).Rotation().Quaternion();
		const double Big = 1.25 + .7 * C;
		Birds[I * 3]->SetWorldTransform(FTransform(Way, Floor + Here, FVector(Big)));
		const double Flap = 18. + 46. * FMath::Sin(Time * (11. + 4. * B) + 7. * A);
		for (const int32 Side : {1, -1})
		{
			const FQuat Beat(FVector::ForwardVector, FMath::DegreesToRadians(Flap * Side));
			Birds[I * 3 + (Side > 0 ? 1 : 2)]->SetWorldTransform(FTransform(Way * Beat, Floor + Here + Way.RotateVector(FVector(0., 6. * Side, 6.)) * Big, FVector(Big, Big * Side, Big)));
		}
	}
}

void ADuckBossFilm::PoseCamera()
{
	using namespace DuckBossFilmScene;
	const FVector Him = CrowPlace();
	FVector Eye, Look;
	float Lens = 60.f;
	if (Time < ThroneShot)
	{
		// Along the carpet, between the fires, toward the light
		const float A = FilmEase(-1.2f, ThroneShot + 1.f, Time);
		Eye = FMath::Lerp(FVector(-1500., -260., 620.), FVector(2150., 0., 210.), A);
		Look = FMath::Lerp(FVector(4500., 0., 1250.), FVector(4550., 0., 720.), A);
		Lens = 64.f;
	}
	else if (Time < Rises)
	{
		// Slowly nearer to the one who sits there
		const float A = FilmEase(ThroneShot - 1.f, Rises + .4f, Time);
		const float Jolt = FilmEase(Wakes - .05f, Wakes + .12f, Time);
		Eye = FMath::Lerp(FVector(3420., -330., 260.), FVector(3690., -170., 330.), FMath::Min(1.f, A * .8f + .2f * Jolt));
		Look = FVector(4590., 0., FMath::Lerp(560.f, 520.f, A));
		Lens = FMath::Lerp(50.f, 42.f, A) - 5.f * Jolt;
	}
	else if (Time < DiveShot)
	{
		// From the foot of the steps: he comes down toward the camera and grows
		const float A = FilmEase(Rises, Jumps, Time);
		Eye = FMath::Lerp(FVector(3420., 330., 70.), FVector(3150., 250., 60.), A);
		Look = FVector(Him.X, 0., Him.Z + FMath::Lerp(330., 250., A));
		Lens = 56.f;
	}
	else if (Time < FaceShot)
	{
		// Behind the ducks. He falls out of the dark in front of them.
		const float A = FilmEase(DiveShot, Lands, Time);
		Eye = FMath::Lerp(FVector(-2480., 300., 210.), FVector(-2380., 260., 190.), A);
		Look = FMath::Lerp(FVector(1000., 0., 900.), FVector(300., 0., 260.), A);
		Lens = FMath::Lerp(66.f, 50.f, A);
	}
	else
	{
		// Low before his feet, looking up
		const float A = FilmEase(FaceShot, Length, Time);
		const float Burst = FilmEase(Roars - .06f, Roars + .14f, Time);
		Eye = FightPlace + FMath::Lerp(FVector(-620., -250., 90.), FVector(-760., -150., 75.), A) + FVector(60., 0., 0.) * Burst;
		Look = FightPlace + FVector(0., 110., FMath::Lerp(190.f, 320.f, Burst));
		Lens = 66.f + 8.f * Burst;
	}
	const FVector Jitter = 13. * Shake * Shake * FVector(FMath::Sin(Time * 61.f), FMath::Sin(Time * 73.f + 1.f), FMath::Sin(Time * 89.f + 2.f));
	Camera->SetWorldLocationAndRotation(Floor + Eye + Jitter, (Look - Eye).Rotation());
	Camera->SetFieldOfView(Lens);

	// Light on his face from beside the camera, and a red edge from behind
	const FVector ToEye = (Eye - Him).GetSafeNormal2D();
	const FVector Aside(-ToEye.Y, ToEye.X, 0.);
	const float Dark = Time < Wakes ? .35f : 1.f;
	Key->SetWorldLocation(Floor + Him + ToEye * 480. + Aside * 260. + FVector(0., 0., 470.));
	Rim->SetWorldLocation(Floor + Him - ToEye * 330. - Aside * 240. + FVector(0., 0., 420.));
	Key->SetIntensity(2.2f * Dark);
	Rim->SetIntensity(7.f * Dark);
}

/** The gate to the next stage waits in front of the throne. */
void ADuckBossFilm::HidePortal(bool bHide) const
{
	if (!Viewer.IsValid()) return;
	for (TActorIterator<ADuckBossPortal> It(GetWorld()); It; ++It)
	{
		if (bHide) Viewer->HiddenActors.AddUnique(*It);
		else Viewer->HiddenActors.RemoveSwap(*It);
	}
}

void ADuckBossFilm::Sound(const TCHAR* Name, float Volume, float Pitch) const
{
	UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Duck/Audio/%s.%s"), Name, Name)), Volume, Pitch);
}
