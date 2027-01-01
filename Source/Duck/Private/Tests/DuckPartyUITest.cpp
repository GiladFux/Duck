#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "Stage/DuckStageEvents.h"
#include "InputKeyEventArgs.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

// Stands three fake teammates up in one process and photographs every party screen. Networking is covered by Duck.CoopQA.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckPartyUITest, "Duck.PartyUI",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FPartyUIState
	{
		int32 Step = 0;
		bool bShoot = false;
		double WaitUntil = 0.0;
		float Before = 0.f;
		FString Directory;
		FString Shot;
		TArray<TWeakObjectPtr<ADuckPlayerState>> Mates;
		TArray<TWeakObjectPtr<ADuckPlayerCharacter>> Bodies;
	};

	UWorld* FindPartyUIWorld()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && Context.WorldType == EWorldType::Game) return Context.World();
		}
		return nullptr;
	}

	FDuckFoundGame FoundGame(const TCHAR* Host, int32 Players, int32 Stage, int32 Ping)
	{
		FDuckFoundGame Game;
		Game.HostName = Host;
		Game.Address = FString::Printf(TEXT("192.168.1.%d:7777"), 20 + Ping);
		Game.Players = Players;
		Game.StageIndex = Stage;
		Game.PingMs = Ping;
		return Game;
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckPartyUIStep, FAutomationTestBase*, Test, TSharedRef<FPartyUIState>, State);

bool FDuckPartyUIStep::Update()
{
	UWorld* World = FindPartyUIWorld();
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
	auto Shoot = [&](const TCHAR* Name, double Settle = 0.4)
	{
		State->Shot = Name;
		State->bShoot = true;
		State->WaitUntil = Now + Settle;
		++State->Step;
		return false;
	};

	auto Press = [&](const FKey& Key)
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
		State->WaitUntil = Now + 0.25;
		++State->Step;
		return false;
	};

	FDuckPartyView View;
	View.NameText = TEXT("Gilad");
	View.Target = TEXT("192.168.1.32:7777");
	View.InviteAddresses = { TEXT("192.168.1.20:7777"), TEXT("100.101.7.12:7777") };
	View.bInParty = true;

	switch (State->Step)
	{
	case 0:
		Test->TestFalse(TEXT("Solo is not a party"), HUD->GetPartyView().bInParty);
		Test->TestFalse(TEXT("Solo has no party frames"), bool(HUD->GetPartyFramesRectForTest().bIsValid));
		View.bInParty = false;
		View.Notice = TEXT("The host closed the game.");
		HUD->PartyPreview = View;
		PC->HoveredMainMenuIndex = 1;
		return Shoot(TEXT("01-title"));
	case 1:
		View.bInParty = false;
		View.Games = { FoundGame(TEXT("Mira"), 2, 0, 12), FoundGame(TEXT("Old Fitzgerald X"), 3, 3, 34), FoundGame(TEXT("Ash"), 4, 1, 21) };
		View.AddressText = TEXT("192.168.1.2");
		View.ActiveField = EDuckTextField::JoinAddress;
		HUD->PartyPreview = View;
		PC->ActiveMenuScreen = EDuckMenuScreen::Multiplayer;
		PC->FocusedMultiplayerRow = ADuckPlayerController::FirstFoundGameRow;
		return Shoot(TEXT("02-join-games"));
	case 2:
		View.bInParty = false;
		View.bSearching = true;
		View.Notice = TEXT("Could not reach 192.168.1.32:7777. Check the address and that the host is in a lobby.");
		HUD->PartyPreview = View;
		PC->FocusedMultiplayerRow = 0;
		return Shoot(TEXT("03-join-empty"));
	case 3:
		View.bInParty = false;
		View.Connection = EDuckConnection::Joining;
		View.Games = { FoundGame(TEXT("Mira"), 2, 0, 12) };
		HUD->PartyPreview = View;
		return Shoot(TEXT("04-connecting"));
	case 4:
	{
		// Three teammates: ready, still choosing, and the longest name allowed plus junk.
		const TCHAR* Names[] = { TEXT("Mira"), TEXT("Ash"), TEXT("WWWWWWWWWWWWWWWWWWWWWWWW\n") };
		const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(World);
		PS->SetPlayerName(TEXT("Gilad"));
		PS->SetPartyHost(true);
		for (int32 I = 0; I < 3; ++I)
		{
			ADuckPlayerState* Mate = World->SpawnActor<ADuckPlayerState>();
			Mate->SetPlayerName(Names[I]);
			Mate->SetPlayerId(9000 + I);
			Mate->SelectCharacterClass(Registry->GetClassByIndex(I + 1));
			Mate->SetReady(I == 0);
			State->Mates.Add(Mate);
		}
		State->Mates[2]->SetIsInactive(true);
		View.bHost = View.bInLobby = true;
		HUD->PartyPreview = View;
		HUD->DrawnTextForTest = TArray<FString>();
		PC->OpenCharacterSelect();
		return Shoot(TEXT("05-lobby-host"), 2.0);
	}
	case 5:
		Test->TestEqual(TEXT("Inactive players are not listed"), HUD->GetPartyView().Members.Num(), 3);
		Test->TestTrue(TEXT("The host is listed first"), HUD->GetPartyView().Members[0].Get() == PS);
		Test->TestTrue(TEXT("The lobby offers a difficulty"), bool(HUD->GetDifficultyRectForTest().bIsValid));
		Test->TestTrue(TEXT("The host is told the key"), HUD->DrawnTextForTest.IsSet() && HUD->DrawnTextForTest->Contains(TEXT("Difficulty"))
			&& HUD->DrawnTextForTest->Contains(TEXT("G")) && HUD->DrawnTextForTest->Contains(TEXT("or gamepad Y")));
		HUD->DrawnTextForTest = TArray<FString>();
		GS->Difficulty = EDuckDifficulty::Hard;
		State->Mates[2]->SetIsInactive(false);
		State->Mates[1]->SetReady(true);
		PS->SetPartyHost(false);
		State->Mates[2]->SetPartyHost(true);
		PS->SetReady(true);
		View.bInLobby = View.bReady = true;
		HUD->PartyPreview = View;
		PC->PreviewMenuClass(3);
		return Shoot(TEXT("06-lobby-guest"), 2.0);
	case 6:
		Test->TestTrue(TEXT("Guests see the host's choice"), HUD->DrawnTextForTest.IsSet() && HUD->DrawnTextForTest->Contains(TEXT("Difficulty, chosen by the host"))
			&& HUD->DrawnTextForTest->Contains(ADuckHUD::DescribeDifficulty(EDuckDifficulty::Hard)));
		HUD->DrawnTextForTest.Reset();
		PS->SetReady(false);
		PS->SetChoosingChampion(true);
		View.bChoosingChampion = true;
		HUD->PartyPreview = View;
		return Shoot(TEXT("07-late-join"));
	case 7:
	{
		PS->SetChoosingChampion(false);
		PS->SetPartyHost(true);
		State->Mates[2]->SetPartyHost(false);
		Mode->StartSinglePlayerRun(0);
		Mode->ThreatDirector->SetDirectorPaused(true);
		APawn* Hero = PC->GetPawn();
		const FVector Ahead = Hero->GetActorForwardVector();
		const FVector Side = Hero->GetActorRightVector();
		const FVector Spots[] = { Ahead * 900.f - Side * 330.f, Ahead * 1300.f + Side * 420.f, Side * 2600.f - Ahead * 1500.f };
		for (int32 I = 0; I < 3; ++I)
		{
			State->Mates[I]->SelectCharacterClass(UDuckContentRegistry::Get(World)->GetClassByIndex(I + 1));
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			ADuckPlayerCharacter* Body = World->SpawnActor<ADuckPlayerCharacter>(Hero->GetActorLocation() + Spots[I] + FVector::UpVector * 60.f, Hero->GetActorRotation(), Params);
			Body->SetPlayerState(State->Mates[I].Get());
			Body->OnRep_PlayerState();
			Body->RefreshVisualsFromClass();
			Body->GetCharacterMovement()->DisableMovement();
			State->Bodies.Add(Body);
		}
		if (UDuckAttributeSet* Stats = State->Mates[0]->GetDuckAttributeSet())
		{
			Stats->SetHealth(Stats->GetMaxHealth() * 0.7f);
			Stats->SetShield(30.f);
		}
		if (UDuckAttributeSet* Stats = State->Mates[2]->GetDuckAttributeSet()) Stats->SetHealth(Stats->GetMaxHealth() * 0.2f);
		State->Bodies[1]->EnterDownedState(nullptr);
		View.bHost = true;
		HUD->PartyPreview = View;
		return Shoot(TEXT("08-run-banner"), 2.0);
	}
	case 8:
		GS->BannerExpireServerTime = 0.f;
		GS->UpdateBossHudState(true, TEXT("Sorrel, the Nine-Tailed Fox"), TEXT("Leave the lane"), 0.62f, false);
		return Shoot(TEXT("09-run-boss"));
	case 9:
		Test->TestTrue(TEXT("Teammate frames are shown"), bool(HUD->GetPartyFramesRectForTest().bIsValid));
		// Look away: everyone needs an edge marker, clear of the cards.
		PC->SetControlRotation(PC->GetControlRotation() + FRotator(0.f, 150.f, 0.f));
		return Shoot(TEXT("10-run-behind"), 0.8);
	case 10:
	{
		const TArray<FBox2D>& Pills = HUD->GetMarkerRectsForTest();
		for (int32 A = 0; A < Pills.Num(); ++A)
		{
			for (int32 B = A + 1; B < Pills.Num(); ++B) Test->TestFalse(TEXT("Edge markers and HUD cards overlap"), Pills[A].Intersect(Pills[B]));
		}
		Test->TestTrue(TEXT("Teammates out of view are marked"), Pills.Num() >= 5);
		PC->SetControlRotation(PC->GetControlRotation() - FRotator(0.f, 150.f, 0.f));
		GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);
		GS->RiftOpenedBy = TEXT("Mira");
		GS->RiftDepartServerTime = GS->GetServerWorldTimeSeconds() + 4.4f;
		return Shoot(TEXT("11-rift"), 0.8);
	}
	case 11:
		GS->RiftDepartServerTime = 0.f;
		// Mark the local player down without the pawn's own death handling, which would fight the fake view target.
		PS->SetIsDowned(true);
		View.SpectateTarget = State->Bodies[0];
		HUD->PartyPreview = View;
		PC->SetViewTarget(State->Bodies[0].Get());
		return Shoot(TEXT("12-spectating"), 0.8);
	case 12:
		GS->StagePhase = EDuckStagePhase::TeamWipe;
		GS->BannerTitle = TEXT("You fell");
		HUD->PartyPreview = View;
		return Shoot(TEXT("13-wipe-guest"));
	case 13:
		GS->StagePhase = EDuckStagePhase::Exploring;
		PS->SetIsDowned(false);
		PC->SetViewTarget(PC->GetPawn());
		View.bHost = true;
		HUD->PartyPreview = View;
		PC->OptionsReturnScreen = EDuckMenuScreen::None;
		PC->ActiveMenuScreen = EDuckMenuScreen::Options;
		PC->ActiveOptionsTab = 1;
		return Shoot(TEXT("14-options-host"));
	case 14:
		HUD->ArmLeaveForTest(EDuckMenuScreen::Options);
		PC->ActiveOptionsTab = 0;
		return Shoot(TEXT("15-options-confirm"));
	case 15:
		// Solo stays as it was: nothing from the party layer survives without a party.
		HUD->PartyPreview.Reset();
		PC->CloseMenusToGameplay();
		return Shoot(TEXT("16-solo-run"), 1.2);
	case 16:
		PC->bShowClassSelectOverlay = true;
		return Shoot(TEXT("17-class-menu"));
	case 17:
		PC->bShowClassSelectOverlay = false;
		PC->OpenOptionsFromMenu(EDuckMenuScreen::None);
		PC->ActiveOptionsTab = 0;
		State->Before = PC->OptionMouseSensitivity = 0.65f;
		PC->OptionInvertLook = false;
		State->WaitUntil = Now + 0.4;
		++State->Step;
		return false;
	// Options by keys alone: the first press shows the focus on the first row, then right moves the slider and Enter the switch.
	case 18: return Press(EKeys::Down);
	case 19: return Press(EKeys::Right);
	case 20:
		Test->TestEqual(TEXT("Right moves the focused slider"), PC->OptionMouseSensitivity, State->Before + 0.05f, 0.001f);
		return Press(EKeys::Gamepad_DPad_Left);
	case 21:
		Test->TestEqual(TEXT("The gamepad moves it back"), PC->OptionMouseSensitivity, State->Before, 0.001f);
		return Press(EKeys::Down);
	case 22: return Press(EKeys::Enter);
	case 23:
		Test->TestTrue(TEXT("Enter flips the focused switch"), PC->OptionInvertLook);
		return Shoot(TEXT("18-options-keys"));
	case 24: return Press(EKeys::Gamepad_FaceButton_Bottom);
	case 25:
		Test->TestFalse(TEXT("The gamepad flips it back"), PC->OptionInvertLook);
		PC->ActiveOptionsTab = 1;
		return Press(EKeys::Enter);
	case 26:
		Test->TestTrue(TEXT("Enter on a key asks for a new one"), PC->bAwaitingRebind);
		return Press(EKeys::Enter);
	case 27:
		Test->TestFalse(TEXT("The bound key does not press the row again"), PC->bAwaitingRebind);
		PC->ResetKeybindsToDefault();
		PC->CloseMenusToGameplay();
		++State->Step;
		return false;
	case 28:
	{
		// Everything at once: three teammates, a boss with an attack, an event, a message and a new relic.
		View.bHost = true;
		HUD->PartyPreview = View;
		Mode->FindComponentByClass<UDuckStageEventComponent>()->SetComponentTickEnabled(false);
		GS->Event.Type = EDuckStageEvent::Trial;
		GS->Event.State = EDuckEventState::Active;
		GS->Event.Title = TEXT("Trial Bell");
		GS->Event.Objective = TEXT("Catch the golden feathers before the time is up. Win a relic for each player.");
		GS->Event.Count = 3;
		GS->Event.Target = 8;
		GS->Event.Duration = 34.f;
		GS->Event.EndServerTime = GS->GetServerWorldTimeSeconds() + 21.f;
		GS->UpdateBossHudState(true, TEXT("Sorrel, the Nine-Tailed Fox"), TEXT("PHASE 2  —  TAIL SLAM  ·  STAND BETWEEN THE LINES"), 0.62f, false);
		GS->SetStageBanner(TEXT("A rival duck is here"), TEXT("Stop it before it leaves with your loot"), 6.f);
		HUD->EnqueueRelicReveal(UDuckContentRegistry::Get(World)->FindRelic(TEXT("GlassCrown")), 1);
		if (UDuckAttributeSet* Stats = PS->GetDuckAttributeSet()) Stats->SetShield(40.f);
		return Shoot(TEXT("19-run-full"), 1.4);
	}
	case 29:
	{
		const TArray<FBox2D>& Rects = HUD->GetMarkerRectsForTest();
		for (int32 A = 0; A < Rects.Num(); ++A)
		{
			for (int32 B = A + 1; B < Rects.Num(); ++B) Test->TestFalse(TEXT("A full battle HUD overlaps"), Rects[A].Intersect(Rects[B]));
		}
		if (UDuckAttributeSet* Stats = PS->GetDuckAttributeSet())
		{
			Stats->SetShield(0.f);
			Stats->SetHealth(Stats->GetMaxHealth() * 0.22f);
		}
		GS->UpdateBossHudState(true, TEXT("Sorrel, the Nine-Tailed Fox"), TEXT("PHASE 2  —  CATCHING HER BREATH  ·  STRIKE"), 0.48f, false);
		return Shoot(TEXT("20-run-low"), 0.2);
	}
	default:
		return true;
	}
}

bool FDuckPartyUITest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Names are cut to 16 characters"), ADuckHUD::CleanPlayerName(TEXT("ABCDEFGHIJKLMNOPQRSTUVWXYZ")), FString(TEXT("ABCDEFGHIJKLMNOP")));
	TestEqual(TEXT("Control characters are dropped"), ADuckHUD::CleanPlayerName(TEXT("  Mi\nra\t")), FString(TEXT("Mira")));
	TestEqual(TEXT("Empty names get a stand-in"), ADuckHUD::CleanPlayerName(TEXT(" \r\n ")), FString(TEXT("Player")));

	TSharedRef<FPartyUIState> State = MakeShared<FPartyUIState>();
	FVector2D Size(1280.f, 720.f);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	State->Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("DuckQA/party-ui/%dx%d"), int32(Size.X), int32(Size.Y)));
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	ADD_LATENT_AUTOMATION_COMMAND(FDuckPartyUIStep(this, State));
	return true;
}

#endif
