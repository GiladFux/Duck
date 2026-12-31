#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckArrival.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckArrivalTest, "Duck.Arrival",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Enters the first realm, travels to the boss and to Duck Haven, enters the next realm and skips a film, with pictures of each. */
bool FDuckArrivalTest::RunTest(const FString& Parameters)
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
	IConsoleVariable* Show = IConsoleManager::Get().FindConsoleVariable(TEXT("Duck.Arrival"));
	if (!Mode || !State || !PC || !Show || State->StagePhase != EDuckStagePhase::MainMenu) return false;
	TestFalse(TEXT("Other tests go straight into the game"), ADuckArrival::IsWanted());
	Show->Set(2, ECVF_SetByCode);
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);

	auto GetHero = [PC]() { return CastChecked<ADuckPlayerCharacter>(PC->GetPawn()); };
	auto Step = [this](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto Shot = [&](float Delay, const FString& Name)
	{
		const FString Path = Output / Name + TEXT(".png");
		Step(Delay, [Path]() { FScreenshotRequest::RequestScreenshot(Path, true, false); });
	};
	auto Key = [PC](const FKey& Which, bool bDown) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); };
	auto WaitFor = [this](const TCHAR* What, float Timeout, TFunction<bool()> Ready)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Ready = MoveTemp(Ready)]() { return Ready(); },
			[this, What]() { AddError(FString(TEXT("Timed out: ")) + What); return true; }, Timeout));
	};
	// Pictures by the film's own clock
	auto Watch = [&](const FString& Name, TArray<float> Moments)
	{
		WaitFor(TEXT("the film of the arrival"), 20.f, [=]() { return PC->GetArrival() != nullptr; });
		Step(0.f, [=, this]()
		{
			TestTrue(TEXT("The film takes the controls"), PC->IsPanelOpen());
			TestTrue(TEXT("The hero is safe meanwhile"), GetHero()->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
		});
		for (const float Moment : Moments)
		{
			WaitFor(TEXT("a moment of the film"), 20.f, [=]() { return !PC->GetArrival() || PC->GetArrival()->GetTime() >= Moment; });
			Shot(0.f, FString::Printf(TEXT("%s-%03d"), *Name, FMath::RoundToInt(Moment * 100.f)));
		}
	};
	auto LastEye = MakeShared<FVector>(FVector::ZeroVector);
	auto CheckPlaying = [&](const TCHAR* Where)
	{
		WaitFor(TEXT("the end of the film"), 20.f, [=]() { return !PC->GetArrival(); });
		// Measured from the hero, who may be walking
		Step(0.f, [=]() { *LastEye = PC->PlayerCameraManager->GetCameraLocation() - GetHero()->GetActorLocation(); });
		Step(0.1f, [=, this]()
		{
			TestTrue(FString::Printf(TEXT("%s: the player sees through the hero's camera"), Where), PC->GetViewTarget() == GetHero());
			TestFalse(FString::Printf(TEXT("%s: the controls are back"), Where), PC->IsPanelOpen());
			TestTrue(FString::Printf(TEXT("%s: the hero is visible"), Where), !PC->HiddenActors.Contains(GetHero()) && GetHero()->GetArrivalOffset().IsZero());
			const double Jump = FVector::Dist(*LastEye, PC->PlayerCameraManager->GetCameraLocation() - GetHero()->GetActorLocation());
			TestTrue(FString::Printf(TEXT("%s: the camera is where the film left it (%.0f cm)"), Where, Jump), Jump < 60.);
			TestTrue(FString::Printf(TEXT("%s: still safe for a moment"), Where), GetHero()->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
		});
	};
	auto Peace = [=]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
	};

	// The player runs or jumps on as soon as the feet touch the ground, while the camera still glides in.
	auto LandAndGo = [&](const FString& Name, const FKey& Which, TFunction<void(const FVector&)> Check)
	{
		auto Ground = MakeShared<FVector>();
		WaitFor(TEXT("the landing"), 20.f, [=]() { return !PC->GetArrival() || PC->GetArrival()->HasLanded(); });
		Step(0.f, [=, this]()
		{
			TestTrue(TEXT("The camera is still on its way"), PC->GetArrival() != nullptr);
			TestFalse(TEXT("The controls are back on landing"), PC->IsPanelOpen());
			*Ground = GetHero()->GetActorLocation();
			Key(Which, true);
		});
		Shot(0.15f, Name + TEXT("-landed"));
		Shot(0.15f, Name + TEXT("-gliding"));
		Step(0.05f, [=, this]()
		{
			TestTrue(TEXT("The key does not cut the film short"), PC->GetArrival() != nullptr);
			Check(GetHero()->GetActorLocation() - *Ground);
			Key(Which, false);
		});
	};

	Mode->StartSinglePlayerRun(0);
	Step(0.f, Peace);
	Watch(TEXT("a-first"), {0.1f, 0.5f, 0.7f, 0.9f, 1.1f, 1.35f, 1.6f});
	LandAndGo(TEXT("a-first"), EKeys::W, [this](const FVector& Way) { TestTrue(FString::Printf(TEXT("The hero runs right after landing (%.0f cm)"), Way.Size2D()), Way.Size2D() > 120.); });
	CheckPlaying(TEXT("First realm"));
	Shot(0.2f, TEXT("a-first-play"));

	// --- To the boss: the rift closes, then opens in the arena ---
	Step(0.2f, [=]() { Mode->ActivateBossPortal(); });
	WaitFor(TEXT("the rift to close"), 6.f, [=]() { return State->Travel.Leave > 0.f && State->Travel.Leave - State->GetServerWorldTimeSeconds() < 0.35f; });
	Shot(0.f, TEXT("b-leave"));
	WaitFor(TEXT("the boss arena"), 6.f, [=]() { return State->StagePhase == EDuckStagePhase::BossFight; });
	Shot(0.2f, TEXT("b-boss-open"));
	Shot(0.8f, TEXT("b-boss"));
	Step(0.2f, [=, this]()
	{
		TestNull(TEXT("The arena has no film"), PC->GetArrival());
		TestTrue(TEXT("The rift is gone"), State->Travel.Leave == 0.f);
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) It->Destroy();
		State->StagePhase = EDuckStagePhase::StageCleared;
		Mode->AdvanceToNextStage();
		TestTrue(TEXT("The party has not left yet"), State->StagePhase == EDuckStagePhase::StageCleared);
	});
	WaitFor(TEXT("Duck Haven"), 6.f, [=]() { return State->StagePhase == EDuckStagePhase::Haven; });
	Shot(0.2f, TEXT("c-haven-open"));
	Shot(1.f, TEXT("c-haven"));

	// --- The next realm, from Duck Haven ---
	Step(0.2f, [=]() { Mode->AdvanceToNextStage(); });
	Step(0.05f, [=, this]()
	{
		Mode->AdvanceToNextStage();
		TestEqual(TEXT("Leaving twice changes nothing"), State->StageIndex, 1);
	});
	Watch(TEXT("d-second"), {0.6f, 0.95f, 1.25f, 1.55f});
	Step(0.f, [=, this]() { Peace(); TestEqual(TEXT("Exactly one stage further"), State->StageIndex, 2); });
	LandAndGo(TEXT("d-second"), EKeys::SpaceBar, [this](const FVector& Way) { TestTrue(FString::Printf(TEXT("Space jumps right after landing (%.0f cm)"), Way.Z), Way.Z > 40.); });
	CheckPlaying(TEXT("Second realm"));

	// --- Other realms, and skipping ---
	for (const int32 Stage : {3, 4, 5})
	{
		Step(0.1f, [=]() { Mode->StartStage(Stage); Peace(); });
		Watch(FString::Printf(TEXT("e-stage%d"), Stage), {0.95f, 1.4f});
		Step(0.f, [=]() { Key(EKeys::SpaceBar, true); });
		Step(0.05f, [=]() { Key(EKeys::SpaceBar, false); });
		Step(0.5f, [=, this]() { TestNull(TEXT("Space skips the film"), PC->GetArrival()); });
		CheckPlaying(TEXT("After a skip"));
	}

	// --- Trying again, and leaving in the middle of a film ---
	Step(0.2f, [=]() { Mode->RestartRun(); Peace(); });
	Watch(TEXT("f-again"), {0.8f});
	Step(0.f, [=]() { PC->ServerReturnToMainMenu(); });
	WaitFor(TEXT("the menu"), 6.f, [=]() { return PC->ActiveMenuScreen != EDuckMenuScreen::None; });
	Step(0.3f, [=, this]()
	{
		TestNull(TEXT("No film is left over in the menu"), PC->GetArrival());
		TestTrue(TEXT("No trip is left over in the menu"), State->Travel.Arrive == 0.f && State->Travel.Leave == 0.f);
	});
	Shot(0.8f, TEXT("g-menu"));
	Step(0.5f, [=]() { Show->Set(1, ECVF_SetByCode); });
	return true;
}
#endif
