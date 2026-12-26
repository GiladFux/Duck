#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckFoxRigComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckFoxLooksTest, "Duck.FoxLooks",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FFoxStage
	{
		TWeakObjectPtr<UDuckFoxRigComponent> Fox[3];
		TWeakObjectPtr<ACameraActor> Camera;
		FVector Floor = FVector::ZeroVector;
		FVector LastPaw[4];
		bool bWasDown[4] = {};
		int32 Smooth = 0;
		int32 Frames = 0, Standing = 0;
		double Skating = 0., Lowest = 0., Highest = 0.;
		double Cost = 0.;
	};

	TArray<UStaticMeshComponent*> PartsOf(const UDuckFoxRigComponent* Fox, const TCHAR* Name)
	{
		TArray<UStaticMeshComponent*> Out;
		if (Fox) for (USceneComponent* Child : Fox->GetAttachChildren())
			if (auto* Part = Cast<UStaticMeshComponent>(Child); Part && Part->GetStaticMesh() && Part->GetStaticMesh()->GetName().Contains(Name)) Out.Add(Part);
		return Out;
	}
}

/** Checks that every part of the fox is there and that her paws hold the ground, and takes pictures of every pose. */
bool FDuckFoxLooksTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	FString Run;
	FGuid Id;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone ||
		World->GetPackage()->GetName() != TEXT("/Game/Duck/Maps/L_DuckArena") ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* State = World->GetGameState<ADuckGameState>();
	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	if (!Mode || !State || !PC || State->StagePhase != EDuckStagePhase::MainMenu) return false;
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);
	TSharedRef<FFoxStage> Set = MakeShared<FFoxStage>();

	auto Step = [this](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	// Runs every frame for some seconds, with the time since its start
	auto During = [this](float Seconds, TFunction<void(float)> Work)
	{
		TSharedRef<double> Start = MakeShared<double>(-1.);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
		{
			const double Now = GEngine->GameViewport->GetWorld()->GetTimeSeconds();
			if (*Start < 0.) *Start = Now;
			Work(float(Now - *Start));
			return Now - *Start >= Seconds;
		}));
	};
	auto Shoot = [=](const FString& Name)
	{
		FScreenshotRequest::RequestScreenshot(Output / Name + TEXT(".png"), false, false);
	};
	// Eye and target in the space of the first fox
	auto Look = [=](FVector From, FVector At, float Fov = 60.f)
	{
		if (!Set->Camera.IsValid() || !Set->Fox[0].IsValid()) return;
		const FTransform Pose = Set->Fox[0]->GetComponentTransform();
		const FVector Eye = Pose.TransformPosition(From);
		Set->Camera->SetActorLocationAndRotation(Eye, (Pose.TransformPosition(At) - Eye).Rotation());
		Set->Camera->GetCameraComponent()->SetFieldOfView(Fov);
	};
	auto Stand = [=](int32 Fox, FVector Offset, float Yaw = 180.f)
	{
		if (Set->Fox[Fox].IsValid()) Set->Fox[Fox]->GetOwner()->SetActorLocationAndRotation(Set->Floor + Offset, FRotator(0.f, Yaw, 0.f));
	};
	const FVector Quarter(880., 620., 330.), Side(0., 1080., 300.), Front(1150., 0., 300.), Back(-1050., -560., 460.), Middle(-40., 0., 230.);

	Mode->StartSinglePlayerRun(0);
	Step(1.5f, [=]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		Mode->ActivateBossPortal();
	});
	Step(3.f, [=, this]()
	{
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) It->Destroy();
		const FVector Center = Mode->GetWorldBuilder()->BossArenaCenter;
		FHitResult Hit;
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(PC->GetPawn());
		const FVector Spot = Center + FVector(0., 0., 60.);
		if (!TestTrue(TEXT("The arena has a floor"), World->LineTraceSingleByChannel(Hit, Spot, Spot - FVector(0., 0., 900.), ECC_WorldStatic, Query))) return;
		Set->Floor = Hit.ImpactPoint;
		for (auto& Fox : Set->Fox)
		{
			auto* Actor = World->SpawnActor<AActor>();
			auto* Rig = NewObject<UDuckFoxRigComponent>(Actor);
			Rig->SetMobility(EComponentMobility::Movable);
			Actor->SetRootComponent(Rig);
			Rig->RegisterComponent();
			Fox = Rig;
		}
		Set->Camera = World->SpawnActor<ACameraActor>();
		Set->Camera->GetCameraComponent()->bConstrainAspectRatio = false;
		Stand(0, FVector::ZeroVector);
		Stand(1, FVector(0., 6000., -4000.));
		Stand(2, FVector(0., 6000., -4000.));
		Set->Fox[1]->SetMirage(true);
		Set->Fox[2]->SetMirage(true);
		APawn* Hero = PC->GetPawn();
		Hero->SetActorLocation(Set->Floor + FVector(-1500., 350., 120.), false, nullptr, ETeleportType::TeleportPhysics);
		PC->GetHUD()->bShowHUD = false;
		PC->SetViewTarget(Set->Camera.Get());
		Look(Quarter, Middle);

		int32 Parts = 0;
		for (const USceneComponent* Child : Set->Fox[0]->GetAttachChildren())
		{
			const auto* Part = Cast<UStaticMeshComponent>(Child);
			if (!Part) continue;
			++Parts;
			if (!TestNotNull(FString::Printf(TEXT("Part %d has its mesh"), Parts), Part->GetStaticMesh().Get())) continue;
			TestFalse(Part->GetStaticMesh()->GetName() + TEXT(" has no collision"), Part->IsCollisionEnabled());
			for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
				TestTrue(Part->GetStaticMesh()->GetName() + TEXT(" has its material"),
					Part->GetMaterial(Slot) && Part->GetMaterial(Slot)->GetMaterial()->GetPathName().StartsWith(TEXT("/Game/Duck/Materials/Fox/")));
		}
		TestEqual(TEXT("The fox is complete"), Parts, 57);
	});

	auto Paws = [=](bool bCount)
	{
		const auto Found = PartsOf(Set->Fox[0].Get(), TEXT("_Paw"));
		if (Found.Num() != 4) return;
		// A stalled frame can be longer than a whole step, so it says nothing about sliding.
		Set->Smooth = World->GetDeltaSeconds() < 0.05f ? Set->Smooth + 1 : 0;
		const bool bJudge = bCount && Set->Smooth > 8;
		double Least = 1000.;
		int32 Still = 0;
		for (int32 Leg = 0; Leg < 4; ++Leg)
		{
			const bool bFront = Found[Leg]->GetStaticMesh()->GetName().Contains(TEXT("Front"));
			// The toes in the space of the paw
			const FVector Toe = Found[Leg]->GetComponentTransform().TransformPosition(bFront ? FVector(12., 0., -52.) : FVector(18., 0., -76.));
			const double Moved = FVector::Dist(Toe, Set->LastPaw[Leg]);
			Set->LastPaw[Leg] = Toe;
			const double High = Toe.Z - Set->Floor.Z;
			Least = FMath::Min(Least, High);
			const bool bDown = High < 0.5;
			Still += bDown;
			if (bJudge && bDown && Set->bWasDown[Leg]) Set->Skating = FMath::Max(Set->Skating, Moved);
			Set->bWasDown[Leg] = bDown;
		}
		if (!bJudge) return;
		++Set->Frames;
		Set->Standing += Still;
		Set->Lowest = FMath::Min(Set->Lowest, Least);
		Set->Highest = FMath::Max(Set->Highest, Least);
	};
	auto Walk = [=, this](const TCHAR* Name, float Pace, float Seconds, bool bGallop)
	{
		// Judged first, because a picture stalls the game. Then four moments of the stride.
		TSharedRef<int32> Taken = MakeShared<int32>(0);
		Step(0.05f, [=]()
		{
			Set->Fox[0]->SetPose(EDuckFoxPose::Prowl);
			Stand(0, FVector(Pace * Seconds * 0.5, 0., 0.));
			Set->Frames = Set->Standing = 0;
			Set->Skating = Set->Lowest = Set->Highest = 0.;
			*Taken = 0;
		});
		During(Seconds, [=](float T)
		{
			// The rig ticks after this, so look at the paws before moving her.
			Paws(T > 0.5f && T < Seconds - 1.f);
			Stand(0, FVector(Pace * (Seconds * 0.5 - T), 0., 0.));
			Look({250., 1150., 260.}, {0., 0., 200.});
			if (T > Seconds - 0.8f + *Taken * 0.17f && *Taken < 4) Shoot(FString::Printf(TEXT("%s-%d"), Name, (*Taken)++));
		});
		Step(0.f, [=, this]()
		{
			AddInfo(FString::Printf(TEXT("%s: %d frames, %.2f paws down, worst slide %.1f cm in a frame, lowest paw between %.1f and %.1f cm"),
				Name, Set->Frames, double(Set->Standing) / FMath::Max(1, Set->Frames), Set->Skating, Set->Lowest, Set->Highest));
			TestTrue(FString::Printf(TEXT("%s: enough frames to judge (%d)"), Name, Set->Frames), Set->Frames > 20);
			TestTrue(FString::Printf(TEXT("%s: paws on the ground do not skate (%.1f cm)"), Name, Set->Skating), Set->Skating < 3.);
			TestTrue(FString::Printf(TEXT("%s: paws do not sink in (%.1f cm)"), Name, Set->Lowest), Set->Lowest > -2.);
			if (!bGallop) TestTrue(FString::Printf(TEXT("%s: a paw is always down (%.1f cm)"), Name, Set->Highest), Set->Highest < 6.);
		});
	};
	struct FShot { const TCHAR* Name; float At; };
	auto Act = [=](EDuckFoxPose Pose, float Duration, FVector From, FVector At, std::initializer_list<FShot> Shots)
	{
		Step(0.6f, [=]()
		{
			Stand(0, FVector::ZeroVector);
			Look(From, At);
			Set->Fox[0]->SetPose(Pose, Duration);
		});
		float Last = 0.f;
		for (const FShot& Shot : Shots)
		{
			Step(FMath::Max(0.01f, Shot.At - Last), [=, Name = FString(Shot.Name)]() { Shoot(Name); });
			Last = Shot.At;
		}
		Step(0.05f, [=]() { Set->Fox[0]->SetPose(EDuckFoxPose::Prowl); });
	};

	// Standing, all round
	Step(1.f, [=]() { Shoot(TEXT("01-quarter")); });
	auto Still = [&](const TCHAR* Name, FVector From, FVector At, float Fov = 60.f)
	{
		Step(0.1f, [=]() { Look(From, At, Fov); });
		Step(0.35f, [=]() { Shoot(Name); });
	};
	Still(TEXT("01-side"), Side, Middle);
	Still(TEXT("01-front"), Front, Middle);
	Still(TEXT("01-back"), Back, Middle);
	Still(TEXT("01-face"), {560., 170., 390.}, {190., 0., 335.}, 45.f);
	Still(TEXT("01-feet"), {430., 420., 120.}, {0., 0., 80.}, 50.f);
	Still(TEXT("01-30m"), {2900., 700., 260.}, Middle, 75.f);
	Walk(TEXT("02-walk"), 260.f, 4.f, false);
	Walk(TEXT("02-trot"), 520.f, 3.4f, false);
	Walk(TEXT("02-gallop"), 1000.f, 3.f, true);

	Act(EDuckFoxPose::Crouch, 0.8f, Quarter, Middle, {{TEXT("03-crouch"), 0.7f}});
	Act(EDuckFoxPose::Dash, 0.f, Side, Middle, {{TEXT("04-dash"), 0.35f}});
	// A real dash, to see the tails stream behind her
	Step(0.3f, [=]() { Set->Fox[0]->SetPose(EDuckFoxPose::Dash); });
	During(0.55f, [=](float T)
	{
		Stand(0, FVector(900. - 3400. * T, 0., 0.));
		Look({300., 1150., 300.}, {-120., 0., 200.});
	});
	Step(0.f, [=]() { Shoot(TEXT("04-dash-real")); });
	Step(0.4f, [=]() { Stand(0, FVector::ZeroVector); Set->Fox[0]->SetPose(EDuckFoxPose::Leap); Look({300., 1300., 420.}, {-60., 0., 300.}); });
	TSharedRef<int32> Air = MakeShared<int32>(0);
	During(1.0f, [=](float T)
	{
		const double High = 4. * 420. * T * (1. - T);
		Stand(0, FVector(500. - 900. * T, 0., High));
		if (Set->Camera.IsValid()) Look({300., 1300., 420. - High * 0.6}, {-60., 0., 260.});
		if ((*Air == 0 && T > 0.25f) || (*Air == 1 && T > 0.82f)) Shoot((*Air)++ ? TEXT("05-leap-down") : TEXT("05-leap-up"));
	});
	Act(EDuckFoxPose::Land, 0.65f, Quarter, Middle, {{TEXT("06-land"), 0.10f}});
	for (const bool bLeft : {true, false})
	{
		Act(bLeft ? EDuckFoxPose::SwipeLeft : EDuckFoxPose::SwipeRight, 0.6f, Front, Middle,
			{{bLeft ? TEXT("07-swipe-left-1") : TEXT("08-swipe-right-1"), 0.42f}, {bLeft ? TEXT("07-swipe-left-2") : TEXT("08-swipe-right-2"), 0.62f}});
	}
	Act(EDuckFoxPose::TailSlam, 1.f, {900., 800., 420.}, Middle, {{TEXT("09-slam-1"), 0.74f}, {TEXT("09-slam-2"), 1.1f}});
	Act(EDuckFoxPose::TailSlam, 1.f, {200., 0., 1500.}, {-100., 0., 0.}, {{TEXT("09-slam-3"), 1.05f}});
	Step(0.1f, [=]() { Set->Fox[0]->SetLitTails(9); });
	Act(EDuckFoxPose::TailFan, 0.f, Front + FVector(150., 0., 60.), {0., 0., 300.}, {{TEXT("10-fan"), 1.5f}});
	Act(EDuckFoxPose::TailFan, 0.f, {1000., 700., 420.}, {0., 0., 300.}, {{TEXT("10-fan-side"), 1.2f}});
	Step(0.1f, [=]() { Set->Fox[0]->SetLitTails(6); });
	Act(EDuckFoxPose::Howl, 0.8f, Quarter, {0., 0., 290.}, {{TEXT("11-howl-1"), 0.32f}, {TEXT("11-howl-2"), 1.2f}});
	Act(EDuckFoxPose::Vanish, 0.8f, Quarter, Middle, {{TEXT("12-vanish-1"), 0.4f}, {TEXT("12-vanish-2"), 0.58f}, {TEXT("12-vanish-3"), 0.70f}});
	Act(EDuckFoxPose::Tired, 0.f, Quarter, Middle, {{TEXT("13-tired"), 1.3f}});
	Step(0.7f, [=]() { Look(Quarter, Middle); Set->Fox[0]->FlashHit(); });
	Step(0.02f, [=]() { Shoot(TEXT("14-hit")); });

	// The real one between two illusions
	Step(0.3f, [=]()
	{
		Stand(1, FVector(150., -520., 0.));
		Stand(2, FVector(150., 520., 0.));
		for (auto& Fox : Set->Fox) { Fox->SetLitTails(6); Fox->SetPose(EDuckFoxPose::Crouch, 0.9f); }
		Look({1350., 260., 420.}, {0., 0., 220.}, 70.f);
	});
	Step(0.8f, [=]() { Shoot(TEXT("15-mirages")); });
	Step(0.1f, [=]() { for (auto& Fox : Set->Fox) Fox->SetPose(EDuckFoxPose::Prowl); });
	During(1.f, [=, this](float T)
	{
		Set->Cost = 0.;
		for (auto& Fox : Set->Fox)
		{
			const double Start = FPlatformTime::Seconds();
			Fox->TickComponent(0.0001f, LEVELTICK_All, &Fox->PrimaryComponentTick);
			Set->Cost += (FPlatformTime::Seconds() - Start) * 1000. / 3.;
		}
	});
	Step(0.1f, [=, this]()
	{
		AddInfo(FString::Printf(TEXT("One fox costs %.3f ms of game thread a frame"), Set->Cost));
		Stand(1, FVector(0., 6000., -4000.));
		Set->Fox[2]->SetVisibilityAlpha(0.5f);
		Stand(2, FVector(100., 0., 0.));
		Stand(0, FVector(0., 6000., -4000.));
		if (Set->Camera.IsValid())
		{
			const FVector Eye = Set->Floor + FVector(-700., -460., 330.);
			Set->Camera->SetActorLocationAndRotation(Eye, (Set->Floor + FVector(0., 0., 230.) - Eye).Rotation());
		}
	});
	Step(0.6f, [=]() { Shoot(TEXT("16-half-visible")); });
	Step(0.1f, [=, this]() { Set->Fox[2]->SetVisibilityAlpha(0.f); });
	Step(0.2f, [=, this]()
	{
		for (const auto* Part : PartsOf(Set->Fox[2].Get(), TEXT("SM_Fox"))) TestFalse(TEXT("A hidden fox draws nothing"), Part->IsVisible());
		const FVector Mouth = Set->Fox[0]->GetComponentTransform().InverseTransformPosition(Set->Fox[0]->GetMouth());
		TestTrue(FString::Printf(TEXT("The mouth is at the front (%s)"), *Mouth.ToCompactString()), Mouth.X > 200. && FMath::Abs(Mouth.Y) < 220.);
		for (int32 Tail = 0; Tail < 9; ++Tail)
			TestTrue(TEXT("Tail tips are behind her"), Set->Fox[0]->GetComponentTransform().InverseTransformPosition(Set->Fox[0]->GetTailTip(Tail)).X < -200.);
	});
	Act(EDuckFoxPose::Death, 0.f, {700., 900., 420.}, {0., 0., 120.}, {{TEXT("17-death-1"), 0.40f}, {TEXT("17-death-2"), 1.9f}, {TEXT("17-death-3"), 3.3f}});
	Step(0.4f, []() {});
	return true;
}
#endif
