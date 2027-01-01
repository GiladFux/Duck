#include "DuckGiantBout.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Boss/DuckDuelBoss.h"
#include "Core/DuckBossFilm.h"
#include "Core/DuckPlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckBossFilmTest, "Duck.Boss.Film",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Malcor's entrance: watched to the end, then skipped. He is out of the fight while it runs, and fights afterwards. */
bool FDuckBossFilmTest::RunTest(const FString& Parameters)
{
	namespace Bout = DuckGiantBout;
	UWorld* World = Bout::GiantArenaWorld(*this);
	FString Run;
	if (!World || !FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run)) return false;
	auto* PC = CastChecked<ADuckPlayerController>(World->GetFirstPlayerController());
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* GS = World->GetGameState<ADuckGameState>();
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IConsoleVariable* Show = IConsoleManager::Get().FindConsoleVariable(TEXT("Duck.BossFilm"));
	if (!TestNotNull(TEXT("The film can be switched on"), Show)) return false;
	auto FindKing = [World]() -> ADuckDuelBoss*
	{
		for (TActorIterator<ADuckDuelBoss> It(World); It; ++It) if (!It->IsDead()) return *It;
		return nullptr;
	};
	auto Step = [this](float Delay, TFunction<void()> Work) { ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay)); };
	auto WaitFor = [this](const TCHAR* What, float Timeout, TFunction<bool()> Ready)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Ready = MoveTemp(Ready)]() { return Ready(); }, [this, What]() { AddError(FString(TEXT("Timed out: ")) + What); return true; }, Timeout));
	};
	auto Key = [PC](const FKey& Which, bool bDown) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); };
	auto Fights = [=, this](const FString& Where)
	{
		const ADuckDuelBoss* King = FindKing();
		TestTrue(Where + TEXT("he stands in the hall"), King && !King->IsHeld() && !King->IsBurrowed());
		TestTrue(Where + TEXT("he can be hurt"), King && !King->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
		TestFalse(Where + TEXT("the hero has the controls"), PC->IsPanelOpen());
		TestTrue(Where + TEXT("the view is back"), PC->GetViewTarget() == PC->GetPawn());
	};

	Mode->StartSinglePlayerRun(0);
	Step(2.f, [=, this]()
	{
		Show->Set(2);
		Mode->StartStage(5);
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ActivateBossPortal();
	});
	WaitFor(TEXT("the film"), 6.f, [=]() { return PC->GetBossFilm() != nullptr; });
	Step(.2f, [=, this]()
	{
		const ADuckDuelBoss* King = FindKing();
		TestTrue(TEXT("The real one waits out of sight"), King && King->IsHeld() && King->IsBurrowed() && King->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
		TestTrue(TEXT("The film has the controls"), PC->IsPanelOpen() && PC->GetViewTarget() == PC->GetBossFilm());
	});
	for (const float At : {1.2f, 2.8f, 4.3f, 5.6f, 6.9f, 7.4f, 8.4f, 9.5f, 10.25f, 10.9f, 11.3f, 11.6f, 12.4f, 13.1f, 14.f})
	{
		WaitFor(TEXT("a picture of the film"), 20.f, [=]() { return !PC->GetBossFilm() || PC->GetBossFilm()->GetTime() >= At; });
		Step(0.f, [=]() { FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("film-%04.1f.png"), At), true, false); });
	}
	Step(0.f, [=, this]() { TestTrue(TEXT("He stays hidden to the end"), FindKing() && FindKing()->IsHeld() && FindKing()->IsBurrowed()); });
	WaitFor(TEXT("the end of the film"), 10.f, [=]() { return !PC->GetBossFilm(); });
	Step(.1f, [=]() { FScreenshotRequest::RequestScreenshot(Output / TEXT("film-after-0.png"), true, false); });
	Step(.75f, [=]() { Fights(TEXT("Watched: ")); FScreenshotRequest::RequestScreenshot(Output / TEXT("film-after-1.png"), true, false); });
	Step(1.6f, [=, this]() { TestTrue(TEXT("Watched: he attacks"), FindKing() && FindKing()->GetAttack() != 0); });

	Step(.5f, [=]()
	{
		Mode->StartStage(5);
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ActivateBossPortal();
	});
	WaitFor(TEXT("the second film"), 6.f, [=]() { return PC->GetBossFilm() && PC->GetBossFilm()->GetTime() > .8f; });
	Step(0.f, [=]() { Key(EKeys::SpaceBar, true); });
	WaitFor(TEXT("the skip"), 2.f, [=]() { return !PC->GetBossFilm(); });
	Step(0.f, [=, this]() { Key(EKeys::SpaceBar, false); TestTrue(TEXT("Skipped: nobody waits"), GS->BossFilmServerTime <= 0.f); });
	Step(1.f, [=]() { Fights(TEXT("Skipped: ")); Show->Set(1); });
	return true;
}

#endif
