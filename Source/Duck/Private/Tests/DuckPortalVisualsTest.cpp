#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckCommsComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/Material.h"
#include "NiagaraComponent.h"
#include "Stage/DuckStageThemeData.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckPortalVisualsTest, "Duck.PortalVisuals",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Checks that the rifts of a stage stay unmarked, that the gate has all its art, and takes pictures of every state. */
bool FDuckPortalVisualsTest::RunTest(const FString& Parameters)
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
	const auto* Registry = UDuckContentRegistry::Get(World);
	if (!Mode || !State || !PC || !Registry || State->StagePhase != EDuckStagePhase::MainMenu) return false;
	const ADuckWorldBuilder* Land = Mode->GetWorldBuilder();
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);

	auto Step = [this](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto GetHero = [PC]() { return CastChecked<ADuckPlayerCharacter>(PC->GetPawn()); };
	TSharedRef<TWeakObjectPtr<ACameraActor>> Camera = MakeShared<TWeakObjectPtr<ACameraActor>>();
	using FPick = TFunction<ADuckBossPortal*()>;
	// Looks from a spot given in the space of the gate, and takes a picture without the HUD.
	auto Picture = [&](const FString& Name, FPick Pick, FVector From, FVector At, float Wait = 0.7f)
	{
		Step(0.05f, [=]()
		{
			const ADuckBossPortal* Rift = Pick();
			if (!Rift) return;
			if (!Camera->IsValid())
			{
				*Camera = World->SpawnActor<ACameraActor>();
				(*Camera)->GetCameraComponent()->SetFieldOfView(75.f);
				(*Camera)->GetCameraComponent()->bConstrainAspectRatio = false;
			}
			const FTransform Pose = Rift->GetActorTransform();
			FVector Eye = Pose.TransformPosition(From);
			Eye.Z = FMath::Max(Eye.Z, double(Land->SampleGroundZ(FVector2D(Eye), Eye.Z)) + 150.);
			(*Camera)->SetActorLocationAndRotation(Eye, (Pose.TransformPosition(At) - Eye).Rotation());
			GetHero()->SetActorHiddenInGame(true);
			PC->GetHUD()->bShowHUD = false;
			PC->SetViewTarget(Camera->Get());
		});
		const FString Path = Output / Name + TEXT(".png");
		Step(Wait, [Path]() { FScreenshotRequest::RequestScreenshot(Path, false, false); });
	};
	auto CheckArt = [=, this](const ADuckBossPortal* Rift, EDuckRiftLook Look, const TCHAR* Name)
	{
		if (!TestNotNull(FString::Printf(TEXT("%s exists"), Name), Rift)) return;
		TestTrue(FString::Printf(TEXT("%s has the look of its place"), Name), Rift->Look == Look);
		int32 Parts = 0;
		Rift->ForEachComponent<UStaticMeshComponent>(false, [&](const UStaticMeshComponent* Part)
		{
			++Parts;
			const UStaticMesh* Mesh = Part->GetStaticMesh();
			const FString Label = FString::Printf(TEXT("%s: %s"), Name, *Part->GetName());
			if (!TestNotNull(Label + TEXT(" has its mesh"), Mesh)) return;
			TestTrue(Label + TEXT(" is no engine shape"), Mesh->GetPathName().StartsWith(TEXT("/Game/Duck/Meshes/SM_Rift")));
			for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
			{
				const UMaterialInterface* Finish = Part->GetMaterial(Slot);
				TestTrue(FString::Printf(TEXT("%s slot %d has its material"), *Label, Slot),
					Finish && Finish->GetMaterial()->GetPathName().StartsWith(TEXT("/Game/Duck/Materials/")));
			}
		});
		TestEqual(FString(Name) + TEXT(" is complete"), Parts, 9);
		TestNotNull(FString(Name) + TEXT(" has motes"), Rift->AmbientVfxComp->GetAsset());
	};
	// Nothing the land adds may stand in the way in, on either side, and its rocks, roots and columns are as solid as they look.
	auto CheckDress = [=, this](const ADuckBossPortal* Rift, const TCHAR* Name)
	{
		if (!Rift) return;
		const FTransform Pose = Rift->GateMesh->GetComponentTransform();
		auto Hits = [&](const FVector& From, const FVector& To)
		{
			FHitResult Hit;
			return Rift->DressMesh->LineTraceComponent(Hit, Pose.TransformPosition(From), Pose.TransformPosition(To), FCollisionQueryParams());
		};
		int32 Blocked = 0, Solid = 0;
		for (double Y = -200.; Y <= 200.; Y += 20.)
		{
			for (double Z = 30.; Z <= 500.; Z += 30.)
			{
				Blocked += Hits({800., Y, Z}, {60., Y, Z}) + Hits({-800., Y, Z}, {-60., Y, Z});
			}
		}
		for (double X = -140.; X <= 140.; X += 20.) Solid += Hits({X, 800., 60.}, {X, 0., 60.}) + Hits({X, -800., 60.}, {X, 0., 60.});
		TestEqual(FString(Name) + TEXT(": the way in is free"), Blocked, 0);
		TestTrue(FString(Name) + TEXT(": what stands beside the ring is solid"), Solid > 0);
	};
	auto CheckOpen = [=, this](const ADuckBossPortal* Rift, bool bOpen, const TCHAR* Name)
	{
		if (!Rift) return;
		TestEqual(FString(Name) + TEXT(": the surface shows only while open"), Rift->SurfaceMesh->IsVisible(), bOpen);
		TestEqual(FString(Name) + TEXT(": the light shines only while open"), Rift->RiftLight->IsVisible(), bOpen);
		TestTrue(FString(Name) + TEXT(": the stone gate always stands"), Rift->GateMesh->IsVisible() && Rift->GateMesh->IsCollisionEnabled());
		TestEqual(FString(Name) + TEXT(": only the way out has a beacon"), Rift->BeamMesh->IsVisible(), bOpen && Rift->PortalMode == EDuckPortalMode::AdvanceNextStage);
	};

	const FPick Boss = [=]() { return Land->StageBossPortal.Get(); };
	const FPick Loop = [=]() { return Land->LoopPortal.Get(); };
	const FPick Exit = [=]() { return Land->NextStagePortal.Get(); };
	const FVector Middle(0., 0., 320.);

	Mode->StartSinglePlayerRun(0);
	Step(2.f, [=, this]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		ADuckBossPortal* Rift = Boss();
		CheckArt(Rift, EDuckRiftLook::Highlands, TEXT("Boss rift"));
		CheckArt(Exit(), EDuckRiftLook::Highlands, TEXT("Exit"));
		if (!Rift) return;
		CheckDress(Rift, TEXT("Boss rift"));
		TestTrue(TEXT("The stage is being explored"), State->StagePhase == EDuckStagePhase::Exploring && Rift->bPortalActive);
		CheckOpen(Rift, true, TEXT("Boss rift"));
		CheckOpen(Exit(), false, TEXT("Exit before the boss"));
		TestTrue(TEXT("The boss rift has to be found"), Rift->IsHiddenRift());
		TestNull(TEXT("Nothing marks the boss rift"), ADuckHUD::FindCompassTarget(World));
		TestTrue(TEXT("Its light ends within 45 m"), Rift->RiftLight->MaxDrawDistance > 0.f && Rift->RiftLight->MaxDrawDistance <= 4500.f);
		TestTrue(TEXT("Its corona ends within 45 m"), Rift->CoronaFront->LDMaxDrawDistance > 0.f && Rift->CoronaFront->LDMaxDrawDistance <= 4500.f);
		for (int32 Stage = 1; Stage <= 5; ++Stage)
		{
			const auto* Theme = Registry->GetThemeForStage(Stage);
			TestTrue(FString::Printf(TEXT("Stage %d tells players to search"), Stage), Theme && Theme->Description.ToString().Contains(TEXT("hidden rift")));
		}

		// The ring blocks, its opening is free, and the dais is a gentle ramp instead of a wall.
		const FTransform Pose = Rift->GetActorTransform();
		auto Trace = [&](const FVector& From, const FVector& To, FHitResult& Hit)
		{
			return Rift->GateMesh->LineTraceComponent(Hit, Pose.TransformPosition(From), Pose.TransformPosition(To), FCollisionQueryParams());
		};
		FHitResult Hit;
		TestFalse(TEXT("The opening is free"), Trace({600., 0., 330.}, {-600., 0., 330.}, Hit));
		TestTrue(TEXT("The ring is solid"), Trace({600., 0., 592.}, {-600., 0., 592.}, Hit));
		double Last = 0.;
		for (double X = 360.; X >= 180.; X -= 20.)
		{
			if (!TestTrue(FString::Printf(TEXT("The dais is solid at %.0f"), X), Trace({X, 0., 400.}, {X, 0., -60.}, Hit))) break;
			const double Height = Pose.InverseTransformPosition(Hit.ImpactPoint).Z;
			TestTrue(FString::Printf(TEXT("The dais rises gently at %.0f (%.0f cm)"), X, Height), Height >= Last - 0.5 && Height - Last < 14. && Height < 60.);
			Last = Height;
		}
	});

	// Stands where nothing blocks the view: tries the wanted spot first, then turns around the gate.
	auto Clear = [&](const FString& Name, FPick Pick, FVector From, FVector At, float Wait = 0.7f)
	{
		Picture(Name, Pick, From, At, 0.05f);
		Step(0.05f, [=]()
		{
			const ADuckBossPortal* Rift = Pick();
			if (!Rift || !Camera->IsValid()) return;
			const FTransform Pose = Rift->GetActorTransform();
			for (const double Turn : {0., 15., -15., 30., -30., 45., -45., 60., -60., 80., -80.})
			{
				FVector Eye = Pose.TransformPosition(From.RotateAngleAxis(Turn, FVector::UpVector));
				Eye.Z = double(Land->SampleGroundZ(FVector2D(Eye), Eye.Z)) + From.Z;
				if (!Rift->IsInSight(Eye, nullptr)) continue;
				(*Camera)->SetActorLocationAndRotation(Eye, (Pose.TransformPosition(At) - Eye).Rotation());
				break;
			}
		});
		const FString Path = Output / Name + TEXT(".png");
		Step(Wait, [Path]() { FScreenshotRequest::RequestScreenshot(Path, false, false); });
	};

	// Highlands, by day
	Clear(TEXT("s1-far"), Boss, {3400., 500., 330.}, Middle, 2.f);
	Clear(TEXT("s1-near"), Boss, {980., 180., 210.}, Middle);
	Clear(TEXT("s1-side"), Boss, {560., 820., 260.}, Middle);
	Picture(TEXT("s1-back"), Boss, {-900., 380., 260.}, Middle);
	Picture(TEXT("s1-close"), Boss, {430., 260., 190.}, {0., 120., 200.});
	Picture(TEXT("s1-60m"), Boss, {5800., -900., 260.}, Middle);
	auto Surge = [&](FPick Pick, const TCHAR* Name)
	{
		// The gate alone, without starting the journey
		Step(0.1f, [=]() { if (auto* Rift = Pick()) Rift->PlayActivationSurge(); });
		for (int32 Shot = 0; Shot < 3; ++Shot)
		{
			const FString Path = Output / FString::Printf(TEXT("%s-%d.png"), Name, Shot);
			Step(Shot ? 0.45f : 0.2f, [Path]() { FScreenshotRequest::RequestScreenshot(Path, false, false); });
		}
	};
	Picture(TEXT("2-before-surge"), Boss, {900., 300., 230.}, Middle);
	Surge(Boss, TEXT("2-surge"));
	Step(2.8f, [=]() { if (auto* Rift = Boss()) Rift->SetPortalActive(false); });
	Picture(TEXT("3-closing"), Boss, {900., 300., 230.}, Middle, 0.25f);
	Step(1.4f, [=, this]() { CheckOpen(Boss(), false, TEXT("Closed boss rift")); });
	Picture(TEXT("3-closed"), Boss, {900., 300., 230.}, Middle);

	// What a player sees: the name only from near by and never through a wall
	Step(0.2f, [=, this]()
	{
		ADuckBossPortal* Rift = Boss();
		if (!Rift) return;
		Rift->SetPortalActive(true);
		auto* Hero = GetHero();
		FVector Spot = Rift->GetActorTransform().TransformPosition(FVector(850., 0., 0.));
		Spot.Z = Land->SampleGroundZ(FVector2D(Spot), Spot.Z) + 115.;
		Hero->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
		Hero->SetActorHiddenInGame(false);
		PC->SetViewTarget(Hero);
		PC->SetControlRotation(FRotator(4.f, (Rift->GetActorLocation() - Spot).Rotation().Yaw, 0.f));
		PC->GetHUD()->bShowHUD = true;
	});
	Step(0.8f, [=, this]()
	{
		const ADuckBossPortal* Rift = Boss();
		if (!Rift) return;
		FVector Eye;
		FRotator Look;
		PC->GetPlayerViewPoint(Eye, Look);
		TestTrue(TEXT("The rift in front of the hero is in sight"), Rift->IsInSight(Eye, GetHero()));
		auto* Wall = World->SpawnActor<AActor>();
		auto* Block = NewObject<UBoxComponent>(Wall);
		Wall->SetRootComponent(Block);
		Block->SetBoxExtent(FVector(20., 900., 900.));
		Block->SetCollisionProfileName(TEXT("BlockAll"));
		Block->RegisterComponent();
		const FVector Between = 0.5 * (Eye + Rift->GetRiftCenter());
		Wall->SetActorLocationAndRotation(Between, (Rift->GetRiftCenter() - Eye).Rotation());
		TestFalse(TEXT("A wall hides the rift and its name"), Rift->IsInSight(Eye, GetHero()));
		Wall->Destroy();
		EDuckPing Kind;
		FString Name;
		TestTrue(TEXT("A rift that was found can be pinged"), UDuckCommsComponent::Classify(Rift, Kind, Name) && Name.Contains(TEXT("Rift")));
	});
	Step(0.2f, [Path = Output / TEXT("4-player-view.png")]() { FScreenshotRequest::RequestScreenshot(Path, true, false); });

	// Every other stage, and the way out of each boss arena
	auto ShowExit = [&](int32 Stage)
	{
		Step(0.3f, [=, this]()
		{
			State->StagePhase = EDuckStagePhase::StageCleared;
			if (auto* Rift = Exit()) Rift->SetPortalActive(true);
			TestTrue(TEXT("The way out is marked"), Exit() && ADuckHUD::FindCompassTarget(World) == Exit());
		});
		Step(1.8f, [=, this]() { CheckOpen(Exit(), true, TEXT("Exit after the boss")); });
		Picture(FString::Printf(TEXT("s%d-exit"), Stage), Exit, {1000., 200., 230.}, Middle, 1.2f);
		Picture(FString::Printf(TEXT("s%d-exit-far"), Stage), Exit, {3200., 900., 500.}, {0., 0., 700.});
	};
	ShowExit(1);
	for (int32 Stage = 2; Stage <= 5; ++Stage)
	{
		Step(0.4f, [=]() { Mode->StartStage(Stage); });
		Step(2.5f, [=, this]()
		{
			Mode->ThreatDirector->SetDirectorPaused(true);
			Mode->ThreatDirector->ClearAllNonBossEnemies();
			const EDuckRiftLook Look = static_cast<EDuckRiftLook>(Stage - 1);
			CheckArt(Boss(), Look, *FString::Printf(TEXT("Stage %d rift"), Stage));
			CheckArt(Exit(), Look, *FString::Printf(TEXT("Stage %d exit"), Stage));
			CheckDress(Boss(), *FString::Printf(TEXT("Stage %d rift"), Stage));
			CheckOpen(Boss(), true, *FString::Printf(TEXT("Stage %d rift"), Stage));
			TestNull(TEXT("Nothing marks the rifts of a stage"), ADuckHUD::FindCompassTarget(World));
			if (Stage < 5) return;
			CheckArt(Loop(), Look, TEXT("Loop rift"));
			CheckDress(Loop(), TEXT("Loop rift"));
			CheckOpen(Loop(), true, TEXT("Loop rift"));
		});
		const FString Name = FString::Printf(TEXT("s%d"), Stage);
		Clear(Name + TEXT("-far"), Boss, {3400., 500., 330.}, Middle, 2.f);
		Clear(Name + TEXT("-near"), Boss, {980., 180., 210.}, Middle);
		Clear(Name + TEXT("-side"), Boss, {560., 820., 260.}, Middle);
		Picture(Name + TEXT("-close"), Boss, {430., 260., 190.}, {0., 120., 200.});
		if (Stage == 5)
		{
			Picture(TEXT("s5-pair"), Boss, {1500., 0., 420.}, {0., 0., 280.});
			Picture(TEXT("s5-loop"), Loop, {800., -250., 230.}, {0., 0., 270.});
			Picture(TEXT("s5-before-surge"), Boss, {1100., 200., 300.}, Middle);
			Surge(Boss, TEXT("s5-surge"));
			Picture(TEXT("s5-60m"), Boss, {5900., 300., 600.}, Middle);
		}
		ShowExit(Stage);
	}
	Picture(TEXT("s5-exit-before-surge"), Exit, {1100., 200., 300.}, Middle);
	Surge(Exit, TEXT("s5-exit-surge"));

	// A visit to Duck Haven
	Step(0.3f, [=]() { Mode->AdvanceToNextStage(); });
	Step(2.f, [=, this]()
	{
		const ADuckBossPortal* Way = nullptr;
		for (TActorIterator<ADuckBossPortal> It(World); It; ++It) if (It->PortalMode == EDuckPortalMode::LeaveHaven) Way = *It;
		CheckArt(Way, EDuckRiftLook::Haven, TEXT("Haven rift"));
		CheckDress(Way, TEXT("Haven rift"));
		TestTrue(TEXT("The way out of Duck Haven is marked"), Way && ADuckHUD::FindCompassTarget(World) == Way);
	});
	const FPick Haven = [=]() -> ADuckBossPortal*
	{
		for (TActorIterator<ADuckBossPortal> It(World); It; ++It) if (It->PortalMode == EDuckPortalMode::LeaveHaven) return *It;
		return nullptr;
	};
	Picture(TEXT("haven-front"), Haven, {800., -120., 230.}, {0., 0., 260.}, 1.2f);
	Picture(TEXT("haven-high"), Haven, {1100., -900., 900.}, {0., 0., 150.});
	Step(0.6f, []() {});
	return true;
}
#endif
