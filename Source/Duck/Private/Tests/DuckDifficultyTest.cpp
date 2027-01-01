#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/NetDriver.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

// Easy, Normal and Hard from the menu to the end of a run. The numbers alone are in Duck.Scaling, two real players in Duck.CoopQA.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckDifficultyTest, "Duck.Difficulty",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FDifficultyTestState
	{
		int32 Step = 0;
		bool bShoot = false;
		double WaitUntil = 0.0;
		FString Directory;
		FString Shot;
	};

	UWorld* FindDifficultyTestWorld()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && Context.WorldType == EWorldType::Game) return Context.World();
		}
		return nullptr;
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckDifficultyStep, FAutomationTestBase*, Test, TSharedRef<FDifficultyTestState>, State);

bool FDuckDifficultyStep::Update()
{
	UWorld* World = FindDifficultyTestWorld();
	ADuckGameMode* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	ADuckPlayerController* PC = World ? Cast<ADuckPlayerController>(World->GetFirstPlayerController()) : nullptr;
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	ADuckHUD* HUD = PC ? Cast<ADuckHUD>(PC->GetHUD()) : nullptr;
	if (!Mode || !GS || !PS || !HUD) return false;

	const double Now = FPlatformTime::Seconds();
	if (State->WaitUntil == 0.0) State->WaitUntil = Now + 4.0;
	if (Now < State->WaitUntil) return false;
	if (State->bShoot)
	{
		State->bShoot = false;
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(State->Directory, State->Shot + TEXT(".png")), true, false);
		State->WaitUntil = Now + 0.5;
		return false;
	}
	auto Next = [&](double Wait) { ++State->Step; State->WaitUntil = FPlatformTime::Seconds() + Wait; return false; };
	auto Shoot = [&](const TCHAR* Name, double Settle = 0.6)
	{
		State->Shot = Name;
		State->bShoot = true;
		return Next(Settle);
	};
	auto Tap = [&](const FKey& Key)
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
	};
	auto Is = [&](const TCHAR* What, EDuckDifficulty Want) { Test->TestEqual(What, FString(DuckScaling::DifficultyName(GS->Difficulty)), FString(DuckScaling::DifficultyName(Want))); };

	switch (State->Step)
	{
	case 0:
	{
		Is(TEXT("Tests start on Normal"), EDuckDifficulty::Normal);
		{
			// Remembered with the other options. The player's own pick goes back into the file at once.
			PC->LoadOptions();
			const EDuckDifficulty Own = PC->OptionDifficulty;
			PC->OptionDifficulty = EDuckDifficulty::Hard;
			PC->SaveOptions();
			PC->OptionDifficulty = EDuckDifficulty::Normal;
			PC->LoadOptions();
			Test->TestTrue(TEXT("The choice is remembered"), PC->OptionDifficulty == EDuckDifficulty::Hard);
			GConfig->SetInt(TEXT("Duck.Options"), TEXT("Difficulty"), 7, GGameUserSettingsIni);
			PC->LoadOptions();
			Test->TestTrue(TEXT("A broken value reads as Normal"), PC->OptionDifficulty == EDuckDifficulty::Normal);
			PC->OptionDifficulty = Own;
			PC->SaveOptions();
		}
		Is(TEXT("Loading the options changes nothing by itself"), EDuckDifficulty::Normal);
		PC->OpenCharacterSelect();
		Test->TestTrue(TEXT("A solo player may choose"), PC->MayChooseDifficulty());
		return Shoot(TEXT("01-select-normal"), 2.0);
	}
	case 1:
		Test->TestTrue(TEXT("The champion screen offers a difficulty"), bool(HUD->GetDifficultyRectForTest().bIsValid));
		HUD->DrawnTextForTest = TArray<FString>();
		Tap(EKeys::G);
		return Shoot(TEXT("02-select-hard"));
	case 2:
		Is(TEXT("G goes from Normal to Hard"), EDuckDifficulty::Hard);
		Test->TestTrue(TEXT("The screen describes Hard"), HUD->DrawnTextForTest.IsSet() && HUD->DrawnTextForTest->Contains(ADuckHUD::DescribeDifficulty(EDuckDifficulty::Hard)));
		HUD->DrawnTextForTest.Reset();
		Tap(EKeys::Gamepad_FaceButton_Top);
		return Shoot(TEXT("03-select-easy"));
	case 3:
	{
		Is(TEXT("Pad Y goes from Hard to Easy"), EDuckDifficulty::Easy);
		PC->ServerSetDifficulty(EDuckDifficulty(9));
		Is(TEXT("The server refuses unknown values"), EDuckDifficulty::Easy);

		// Listening makes this a party for a moment.
		FURL Listen;
		Listen.Port = 17977;
		if (Test->TestTrue(TEXT("Stand-in party"), World->Listen(Listen)))
		{
			const bool bWasHost = PS->IsPartyHost();
			PS->SetPartyHost(true);
			Test->TestTrue(TEXT("The host may choose"), PC->IsInParty() && PC->MayChooseDifficulty());
			PC->ChooseDifficulty(EDuckDifficulty::Normal);
			Is(TEXT("The host's choice counts"), EDuckDifficulty::Normal);
			auto* Guest = World->SpawnActor<ADuckPlayerController>();
			Test->TestFalse(TEXT("The guest is remote"), Guest->IsLocalController());
			Test->TestFalse(TEXT("A guest may not choose"), Guest->MayChooseDifficulty());
			Guest->ServerSetDifficulty_Implementation(EDuckDifficulty::Hard);
			Is(TEXT("The server refuses a guest"), EDuckDifficulty::Normal);
			Guest->Destroy();
			PS->SetPartyHost(false);
			PC->ChooseDifficulty(EDuckDifficulty::Hard);
			Is(TEXT("Without the host's role nothing changes"), EDuckDifficulty::Normal);
			PS->SetPartyHost(bWasHost);
			GEngine->ShutdownWorldNetDriver(World);
			Test->TestFalse(TEXT("The party is over"), PC->IsInParty());
		}

		PC->ChooseDifficulty(EDuckDifficulty::Easy);
		Test->TestTrue(TEXT("The sandbox opens"), Mode->StartSandbox(0));
		Is(TEXT("The sandbox plays on Normal"), EDuckDifficulty::Normal);
		PC->ServerSetDifficulty(EDuckDifficulty::Hard);
		Is(TEXT("The sandbox stays on Normal"), EDuckDifficulty::Normal);
		Mode->ReturnToMainMenu();
		Is(TEXT("The menu keeps the choice after the sandbox"), EDuckDifficulty::Easy);
		PC->ChooseDifficulty(EDuckDifficulty::Hard);
		Mode->StartSinglePlayerRun(0);
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		return Next(4.5);	// Heroes start a stage invulnerable
	}
	case 4:
	{
		Is(TEXT("The run uses the choice"), EDuckDifficulty::Hard);
		Test->TestFalse(TEXT("Nobody may choose during a run"), PC->MayChooseDifficulty());
		PC->ChooseDifficulty(EDuckDifficulty::Easy);
		PC->ServerSetDifficulty(EDuckDifficulty::Easy);
		Is(TEXT("The server refuses a change during a run"), EDuckDifficulty::Hard);

		auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		auto* ASC = PS->GetDuckASC();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Foe = World->SpawnActor<ADuckEnemyCharacter>(Hero->GetActorLocation() + FVector(600.f, 0.f, 50.f), FRotator::ZeroRotator, Params);
		auto Hurt = [&](UDuckAbilitySystemComponent* From, AActor* Target)
		{
			auto* TargetASC = Target == Hero ? ASC : Foe->GetDuckASC();
			TargetASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), 0.f);
			TargetASC->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 1000.f);
			TargetASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 1000.f);
			From->ApplyDamageToTarget(Target, 200.f, 0.f, DuckTags::Damage_Physical, 0.f);
			return 1000.f - TargetASC->GetNumericAttribute(UDuckAttributeSet::GetHealthAttribute());
		};
		ASC->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), 0.f);
		GS->Difficulty = EDuckDifficulty::Normal;
		const float Hit = Hurt(Foe->GetDuckASC(), Hero);
		const float Weather = Hurt(ASC, Hero);
		const float Dealt = Hurt(ASC, Foe);
		const float Regen = PS->GetHealthRegenPerSecond();
		Test->TestTrue(TEXT("Hits land"), Hit > 0.f && Weather > 0.f && Dealt > 0.f && Regen > 0.f);
		const TTuple<EDuckDifficulty, float, float> Rows[] = { { EDuckDifficulty::Easy, 0.7f, 1.5f }, { EDuckDifficulty::Hard, 1.2f, 0.6f } };
		for (const auto& [Difficulty, Taken, Heal] : Rows)
		{
			GS->Difficulty = Difficulty;
			const FString Name = DuckScaling::DifficultyName(Difficulty);
			Test->TestEqual(Name + TEXT(": damage from enemies"), Hurt(Foe->GetDuckASC(), Hero), Hit * Taken, 0.05f);
			Test->TestEqual(Name + TEXT(": damage from hazards"), Hurt(ASC, Hero), Weather * Taken, 0.05f);
			Test->TestEqual(Name + TEXT(": damage to enemies stays"), Hurt(ASC, Foe), Dealt, 0.05f);
			Test->TestEqual(Name + TEXT(": regen"), PS->GetHealthRegenPerSecond(), Regen * Heal, 0.001f);
		}
		Foe->Destroy();
		GS->RunElapsedSeconds = 600.f;
		return Shoot(TEXT("04-run-hard"));
	}
	case 5:
		Test->TestEqual(TEXT("Threat climbs at the run's pace"), GS->ThreatLevel, DuckScaling::ComputeThreatLevel(1, GS->RunElapsedSeconds, 1, EDuckDifficulty::Hard), 0.001f);
		Mode->RestartRun();
		Is(TEXT("Rising again keeps the difficulty"), EDuckDifficulty::Hard);
		Mode->StartStage(6);
		Is(TEXT("So does the second loop"), EDuckDifficulty::Hard);
		return Next(1.0);
	case 6:
		CastChecked<ADuckPlayerCharacter>(PC->GetPawn())->EnterDownedState(nullptr);
		return Shoot(TEXT("05-summary-hard"), 5.0);
	case 7:
		Test->TestTrue(TEXT("The summary opened"), PC->ActiveMenuScreen == EDuckMenuScreen::RunSummary);
		Test->TestTrue(TEXT("The summary keeps the difficulty"), GS->LastRun.Difficulty == EDuckDifficulty::Hard);
		Mode->ReturnToMainMenu();
		Is(TEXT("The menu starts from the last choice"), EDuckDifficulty::Hard);
		Test->TestTrue(TEXT("It can be changed again"), PC->MayChooseDifficulty());
		return Next(0.5);
	default:
		return true;
	}
}

bool FDuckDifficultyTest::RunTest(const FString& Parameters)
{
	TSharedRef<FDifficultyTestState> State = MakeShared<FDifficultyTestState>();
	FVector2D Size(1280.f, 720.f);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	State->Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("DuckQA/difficulty/%dx%d"), int32(Size.X), int32(Size.Y)));
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	ADD_LATENT_AUTOMATION_COMMAND(FDuckDifficultyStep(this, State));
	return true;
}

#endif
