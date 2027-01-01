#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckBossPortal.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckEnding.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "InputKeyEventArgs.h"
#include "Items/DuckRelicComponent.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckEndingTest, "Duck.Ending",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Loops past the last boss once, then beats him, watches the film, keeps playing, and beats him again to skip it and end the run. */
bool FDuckEndingTest::RunTest(const FString& Parameters)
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

	Mode->StartSinglePlayerRun(0);

	// --- The way around the last boss ---
	Step(0.5f, [=, this]()
	{
		TestNull(TEXT("Only the last stage has a loop rift"), Land->LoopPortal.Get());
		Mode->StartStage(5);
	});
	Step(1.2f, [=, this]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		ADuckBossPortal* Loop = Land->LoopPortal;
		ADuckBossPortal* Boss = Land->StageBossPortal;
		if (!TestTrue(TEXT("The last stage has both rifts"), Loop && Boss && Loop->bPortalActive && Boss->bPortalActive)) return;
		const double Apart = FVector::Dist2D(Loop->GetActorLocation(), Boss->GetActorLocation());
		TestTrue(FString::Printf(TEXT("The rifts are side by side (%.0f cm)"), Apart), Apart > 560. && Apart < 1100.);
		TestTrue(TEXT("Both rifts are on the same level"), FMath::Abs(Loop->GetActorLocation().Z - Boss->GetActorLocation().Z) < 120.);
		const FVector Middle = 0.5 * (Loop->GetActorLocation() + Boss->GetActorLocation());
		const FVector Back = Boss->GetActorForwardVector() * 1150.;
		FVector Spot = Middle + Back;
		Spot.Z = Land->SampleGroundZ(FVector2D(Spot), Middle.Z) + 115.f;
		const FRotator Aim(-4.f, (Middle - Spot).Rotation().Yaw, 0.f);
		GetHero()->SetActorLocationAndRotation(Spot, FRotator(0.f, Aim.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(Aim);
	});
	Shot(1.f, TEXT("rifts"));
	Step(0.4f, [=, this]()
	{
		ADuckBossPortal* Loop = Land->LoopPortal;
		if (!Loop) return;
		GetHero()->SetActorLocation(Loop->GetActorLocation() + Loop->GetActorForwardVector() * 200. + FVector(0., 0., 115.), false, nullptr, ETeleportType::TeleportPhysics);
	});
	Shot(0.6f, TEXT("loop-prompt"));
	Step(0.3f, [=, this]()
	{
		if (!Land->LoopPortal) return;
		TestTrue(TEXT("The loop rift says what it does"), IDuckInteractableInterface::Execute_GetInteractPrompt(Land->LoopPortal, GetHero()).ToString().Contains(TEXT("Skip Malcor")));
		IDuckInteractableInterface::Execute_Interact(Land->LoopPortal, GetHero());
		TestTrue(TEXT("The loop rift leads to Duck Haven"), State->StagePhase == EDuckStagePhase::Haven && State->StageIndex == 5);
		TestTrue(TEXT("Nobody fought the boss"), !TActorIterator<ADuckBossCharacter>(World) && !PC->GetEnding());
		TestFalse(TEXT("Both rifts closed"), Land->LoopPortal->bPortalActive || Land->StageBossPortal->bPortalActive);
	});
	Step(0.5f, [=, this]()
	{
		Mode->AdvanceToNextStage();
		TestEqual(TEXT("The next loop starts"), State->StageIndex, 6);
		TestTrue(TEXT("The new loop is being explored"), State->StagePhase == EDuckStagePhase::Exploring);
		TestFalse(TEXT("Stage six has no loop rift"), IsValid(Land->LoopPortal));
	});

	// --- Beating him ---
	auto BeatMalcor = [=, this](int32 Stage)
	{
		Step(0.6f, [=]()
		{
			Mode->StartStage(Stage);
			Mode->ThreatDirector->SetDirectorPaused(true);
			Mode->ActivateBossPortal();
		});
		WaitFor(TEXT("the boss fight"), 6.f, [=]() { return State->StagePhase == EDuckStagePhase::BossFight; });
		Step(1.2f, []() {});
		// Dealt as real damage, so the boss dies the way he does in a run. No blow skips a phase, so each phase takes one.
		WaitFor(TEXT("his death"), 30.f, [=]()
		{
			for (TActorIterator<ADuckBossCharacter> It(World); It; ++It)
			{
				if (It->IsDead() || It->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable)) continue;
				It->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), 0.f);
				GetHero()->GetDuckASC()->ApplyDamageToTarget(*It, 1.e7f, 1.f, DuckTags::Damage_Arcane, 0.f, GetHero(), nullptr);
			}
			return State->StagePhase == EDuckStagePhase::StageCleared;
		});
		Step(0.f, [=, this]()
		{
			TestTrue(TEXT("The stage is won"), State->StagePhase == EDuckStagePhase::StageCleared && State->EndingServerTime > 0.f);
			TestTrue(TEXT("Winners cannot be hurt"), GetHero()->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
		});
		WaitFor(TEXT("the ending"), 3.f, [=]() { return PC->GetEnding() != nullptr; });
	};
	Step(0.1f, [=]()
	{
		int32 Given = 0;
		for (UDuckRelicData* Relic : Registry->GetAllRelics())
		{
			if (Given < 21) PC->GetPlayerState<ADuckPlayerState>()->GetRelicComponent()->AddRelic(Relic, 1 + Given % 4);
			++Given;
		}
	});
	BeatMalcor(5);
	for (const float Moment : {0.9f, 1.7f, 2.3f, 3.1f, 4.4f, 5.2f, 6.6f, 7.9f, 9.3f, 11.6f})
	{
		WaitFor(TEXT("a moment of the film"), 8.f, [=]() { return PC->GetEnding() && PC->GetEnding()->GetTime() >= Moment; });
		Shot(0.f, FString::Printf(TEXT("film-%04.1f"), Moment));
	}
	Step(0.05f, [=, this]()
	{
		TestTrue(TEXT("Controls are off during the film"), PC->IsPanelOpen() && !PC->IsWinScreenOpen());
		const double FromEgg = FVector::Dist2D(GetHero()->GetActorLocation(), Land->BossArenaCenter + ADuckEnding::GetPartyPlace());
		TestTrue(FString::Printf(TEXT("The hero stands before the egg (%.0f cm)"), FromEgg), FromEgg < 250.);
	});
	WaitFor(TEXT("the win screen"), 4.f, [=]() { return PC->IsWinScreenOpen(); });
	Shot(0.4f, TEXT("win-screen"));
	Step(0.3f, [=]() { Key(EKeys::Escape, true); });
	Step(0.05f, [=]() { Key(EKeys::Escape, false); });
	Shot(1.f, TEXT("after-film"));
	Step(0.1f, [=, this]()
	{
		TestTrue(TEXT("The hero is back in control"), !PC->IsPanelOpen() && PC->ActiveMenuScreen == EDuckMenuScreen::None && PC->GetViewTarget() == PC->GetPawn());
		TestFalse(TEXT("The hero is visible again"), PC->HiddenActors.Contains(PC->GetPawn()));
		TestTrue(TEXT("The run goes on"), State->StagePhase == EDuckStagePhase::StageCleared && Land->NextStagePortal->bPortalActive);
		Mode->AdvanceToNextStage();
		TestTrue(TEXT("On to Duck Haven"), State->StagePhase == EDuckStagePhase::Haven && State->EndingServerTime == 0.f);
	});

	// --- Skipping it and going home ---
	BeatMalcor(10);
	Step(0.5f, [=]() { Key(EKeys::SpaceBar, true); });
	Step(0.35f, [=, this]() { TestFalse(TEXT("A short press does not skip"), PC->IsWinScreenOpen()); });
	WaitFor(TEXT("the skip"), 3.f, [=]() { return PC->IsWinScreenOpen(); });
	Step(0.1f, [=, this]()
	{
		Key(EKeys::SpaceBar, false);
		TestTrue(TEXT("Skipping leads to the last picture"), PC->GetEnding() && PC->GetEnding()->IsFinished());
	});
	Shot(0.5f, TEXT("win-screen-skipped"));
	Step(0.3f, [=]() { PC->CloseWinScreen(); PC->ServerReturnToMainMenu(); });
	WaitFor(TEXT("the run summary"), 4.f, [=]() { return PC->ActiveMenuScreen == EDuckMenuScreen::RunSummary; });
	Shot(1.5f, TEXT("run-summary"));
	Step(0.3f, [=]() { Key(EKeys::Enter, true); });
	Step(0.05f, [=]() { Key(EKeys::Enter, false); });
	Step(0.8f, [=, this]()
	{
		TestTrue(TEXT("Back on the title screen"), State->StagePhase == EDuckStagePhase::MainMenu && PC->ActiveMenuScreen == EDuckMenuScreen::MainMenu);
		TestTrue(TEXT("No ending is left over"), !PC->GetEnding() && !PC->IsWinScreenOpen() && State->EndingServerTime == 0.f);
	});
	Shot(0.8f, TEXT("title"));
	Step(0.5f, []() {});
	return true;
}
#endif
