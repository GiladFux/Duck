#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckEclipseVeil.h"
#include "Boss/DuckBossCharacter.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckMiniboss.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

namespace
{
	struct FVeilSet
	{
		TWeakObjectPtr<UDuckVeilBody> Veil;
		TWeakObjectPtr<ACameraActor> Camera;
		TWeakObjectPtr<AActor> Other;
		FVector Floor = FVector::ZeroVector;
	};

	UWorld* VeilWorld(FAutomationTestBase& Test, FString& Output)
	{
		UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		const auto* State = World ? World->GetGameState<ADuckGameState>() : nullptr;
		FString Run;
		FGuid Id;
		if (GIsEditor || !World || World->GetNetMode() != NM_Standalone || !State || State->StagePhase != EDuckStagePhase::MainMenu ||
			!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
		{
			Test.AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
			return nullptr;
		}
		Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
		IFileManager::Get().MakeDirectory(*Output, true);
		return World;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckVeilLooksTest, "Duck.Boss.LooksVeil",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Checks that every part of the Veil is there, and takes pictures: four sides beside a hero and a miniboss, then every pose. */
bool FDuckVeilLooksTest::RunTest(const FString& Parameters)
{
	FString Output;
	UWorld* World = VeilWorld(*this, Output);
	if (!World) return false;
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	TSharedRef<FVeilSet> Set = MakeShared<FVeilSet>();
	auto Step = [](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto Look = [=](const FVector& From, const FVector& At, float Fov)
	{
		if (!Set->Camera.IsValid()) return;
		Set->Camera->SetActorLocationAndRotation(Set->Floor + From, (At - From).Rotation());
		Set->Camera->GetCameraComponent()->SetFieldOfView(Fov);
	};
	auto Shoot = [=](const FString& Name) { FScreenshotRequest::RequestScreenshot(Output / Name + TEXT(".png"), false, false); };

	Mode->StartSinglePlayerRun(0);
	Step(1.f, [=]() { Mode->StartStage(3); });
	Step(1.5f, [=]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		Mode->ActivateBossPortal();
	});
	Step(4.f, [=, this]()
	{
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) It->Destroy();
		const FVector Center = Mode->GetWorldBuilder()->BossArenaCenter;
		FHitResult Hit;
		if (!TestTrue(TEXT("The arena has a floor"), World->LineTraceSingleByObjectType(Hit, Center, Center - FVector(0., 0., 900.), FCollisionObjectQueryParams(ECC_WorldStatic)))) return;
		Set->Floor = Hit.ImpactPoint;
		auto* Actor = World->SpawnActor<AActor>();
		auto* Veil = NewObject<UDuckVeilBody>(Actor);
		Veil->SetMobility(EComponentMobility::Movable);
		Actor->SetRootComponent(Veil);
		Veil->RegisterComponent();
		Actor->SetActorLocation(Set->Floor);
		Set->Veil = Veil;
		int32 Triangles = 0;
		for (const USceneComponent* Child : Veil->GetAttachChildren()) if (const auto* Part = Cast<UStaticMeshComponent>(Child))
		{
			if (!TestNotNull(TEXT("A part has its mesh"), Part->GetStaticMesh().Get())) continue;
			Triangles += Part->GetStaticMesh()->GetNumTriangles(0);
			TestFalse(Part->GetStaticMesh()->GetName() + TEXT(" has no collision"), Part->IsCollisionEnabled());
		}
		UE_LOG(LogTemp, Display, TEXT("VEIL body: %d triangles"), Triangles);
		TestTrue(TEXT("Triangles of a boss"), Triangles > 3000 && Triangles < 20000);

		UDuckEnemyData* const* Found = UDuckContentRegistry::Get(World)->GetAllEnemies().FindByPredicate([](const UDuckEnemyData* Enemy) { return Enemy && Enemy->BehaviorType == EDuckEnemyBehavior::MoonbladeMantis; });
		if (UDuckEnemyData* Data = Found ? *Found : nullptr)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Other = World->SpawnActorDeferred<ADuckEnemyCharacter>(ADuckMiniboss::ClassFor(Data), FTransform(Set->Floor + FVector(0., 430., 110.)), nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
			Other->AutoPossessAI = EAutoPossessAI::Disabled;
			Other->InitializeEnemy(Data, 1.f);
			Other->FinishSpawning(FTransform(Set->Floor + FVector(0., 430., 110.)));
			Set->Other = Other;
		}
		Set->Camera = World->SpawnActor<ACameraActor>();
		Set->Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		APawn* Hero = PC->GetPawn();
		Hero->SetActorLocationAndRotation(Set->Floor + FVector(0., -360., 96.), FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
		PC->GetHUD()->bShowHUD = false;
		PC->SetViewTarget(Set->Camera.Get());
	});
	const TPair<const TCHAR*, FVector> Sides[] = {{TEXT("1-front"), FVector(1250., 0., 280.)}, {TEXT("2-left"), FVector(500., -1200., 280.)}, {TEXT("3-back"), FVector(-1250., 0., 330.)}, {TEXT("4-right"), FVector(500., 1200., 280.)}};
	for (const auto& Side : Sides)
	{
		Step(.6f, [=]() { Look(Side.Value, FVector(0., 0., 225.), 50.f); });
		Step(.5f, [=]() { Shoot(Side.Key); });
	}
	Step(.5f, [=]()
	{
		if (Set->Other.IsValid()) Set->Other->Destroy();
		PC->GetPawn()->SetActorLocation(Set->Floor + FVector(-900., -1500., 96.), false, nullptr, ETeleportType::TeleportPhysics);
		Look(FVector(380., 240., 420.), FVector(10., 0., 365.), 42.f);
	});
	Step(.5f, [=]() { Shoot(TEXT("5-face")); });

	// Each attack at the full wind-up, at the blow and after it
	struct FShot { const TCHAR* Name; EVeilPose Pose; float Duration; float At[3]; };
	static const FShot Shots[] = {
		{TEXT("SunHigh"), EVeilPose::SunHigh, 1.6f, {.5f, 1.35f, 1.62f}}, {TEXT("MoonLow"), EVeilPose::MoonLow, 1.6f, {.5f, 1.35f, 1.62f}}, {TEXT("SunSweep"), EVeilPose::SunSweep, .8f, {.65f, .8f, .93f}},
		{TEXT("MoonSweep"), EVeilPose::MoonSweep, .8f, {.65f, .8f, .93f}}, {TEXT("SunCall"), EVeilPose::SunCall, .8f, {.7f, .84f, -1.f}}, {TEXT("MoonCall"), EVeilPose::MoonCall, .8f, {.7f, .84f, -1.f}},
		{TEXT("Whirl"), EVeilPose::Whirl, .65f, {.5f, .72f, .95f}}, {TEXT("Call"), EVeilPose::Call, .9f, {.55f, 1.1f, -1.f}}, {TEXT("Worn"), EVeilPose::Worn, 0.f, {.9f, -1.f, -1.f}},
		{TEXT("Death"), EVeilPose::Death, 2.4f, {.4f, 1.2f, 2.2f}}
	};
	Step(.1f, [=]() { Look(FVector(1000., -640., 360.), FVector(30., 0., 240.), 56.f); });
	for (const FShot& Shot : Shots)
	{
		float Last = 0.f;
		Step(.35f, [=]() { if (Set->Veil.IsValid()) Set->Veil->Strike(0); });
		Step(.3f, [=]() { if (Set->Veil.IsValid()) Set->Veil->Strike(uint8(Shot.Pose), Shot.Duration); });
		for (int32 I = 0; I < 3 && Shot.At[I] > 0.f; ++I)
		{
			// A picture stalls the game, so wait for the time of the pose.
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
			{
				if (!Set->Veil.IsValid() || Set->Veil->GetPoseTime() < Shot.At[I] - .012f) return false;
				Shoot(FString::Printf(TEXT("pose-%s-%d"), Shot.Name, I));
				return true;
			}));
		}
	}
	// Walks and runs past the camera
	for (const float Speed : {320.f, 950.f})
	{
		Step(.4f, [=]() { if (Set->Veil.IsValid()) Set->Veil->Strike(0); });
		TSharedRef<float> Age = MakeShared<float>(0.f);
		TSharedRef<int32> Taken = MakeShared<int32>(0);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
		{
			if (!Set->Veil.IsValid()) return true;
			*Age += World->GetDeltaSeconds();
			AActor* Actor = Set->Veil->GetOwner();
			Actor->SetActorLocationAndRotation(Set->Floor + FVector(-1300. + *Age * Speed, 0., 0.), FRotator::ZeroRotator);
			Look(FVector(-1300. + *Age * Speed + 320., -950., 260.), FVector(-1300. + *Age * Speed, 0., 215.), 54.f);
			if (*Age > .7f + .13f * *Taken && *Taken < 4) Shoot(FString::Printf(TEXT("%s-%d"), Speed > 500.f ? TEXT("run") : TEXT("walk"), (*Taken)++));
			return *Age > 1.9f;
		}));
	}
	Step(.5f, []() {});
	return true;
}

#endif
