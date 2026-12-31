#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Core/DuckAchievements.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UI/DuckCollectionCatalog.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

// Photographs the collection, skin picker and achievement toast, and checks that nothing locked gives itself away in text.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckCollectionUITest, "Duck.CollectionUI",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FCollectionUIState
	{
		int32 Step = 0;
		bool bShoot = false;
		double WaitUntil = 0.0;
		FString Directory;
		FString Shot;
	};

	UWorld* FindCollectionUIWorld()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && Context.WorldType == EWorldType::Game) return Context.World();
		}
		return nullptr;
	}

	/** Enough runs with this result to reach any target. */
	void ReportRuns(UDuckProfileSubsystem* Profile, int32 Runs, EDuckFeat Feat, int32 Value, FName ClassId, int32 Param = 0)
	{
		for (int32 I = 0; I < Runs; ++I)
		{
			FDuckFeatReport Report;
			Report.Run = FGuid::NewGuid();
			Report.Feat = Feat;
			Report.ClassId = ClassId;
			Report.Param = Param;
			Report.Value = Value;
			Profile->Report(Report);
		}
	}

	/** No drawn string may contain the name or text of something locked. */
	void CheckSecrets(FAutomationTestBase* Test, ADuckHUD* HUD, const FString& Shot)
	{
		if (!HUD->DrawnTextForTest.IsSet()) return;
		const FString Drawn = FString::Join(HUD->DrawnTextForTest.GetValue(), TEXT("\n"));
		HUD->DrawnTextForTest.Reset();
		Test->TestFalse(Shot + TEXT(" drew some text"), Drawn.IsEmpty());
		Test->TestFalse(Shot + TEXT(" cuts no text short"), Drawn.Contains(TEXT("…")));
		if (Shot == TEXT("10-achievements-open"))
		{
			for (const TCHAR* Needed : { TEXT("1,840 of 3,000"), TEXT("Counts across all runs"), TEXT("Counts different runs") }) Test->TestTrue(FString(TEXT("Shown: ")) + Needed, Drawn.Contains(Needed));
		}
		auto Hidden = [&](const FString& Secret)
		{
			if (!Secret.IsEmpty()) Test->TestFalse(FString::Printf(TEXT("%s gives away \"%s\""), *Shot, *Secret), Drawn.Contains(Secret, ESearchCase::CaseSensitive));
		};
		for (int32 Tab = 0; Tab < DuckCollection::NumTabs; ++Tab)
		{
			for (const auto& Entry : DuckCollection::GetEntries(HUD, Tab))
			{
				if (Entry.bFound) continue;
				if (Entry.Skin) { Hidden(Entry.Skin->DisplayName); Hidden(Entry.Skin->Flavor.Left(14)); }
				if (Entry.Relic) { Hidden(Entry.Relic->DisplayName.ToString()); Hidden(Entry.Relic->Description.ToString().Left(20)); }
				if (Entry.Item) { Hidden(Entry.Item->DisplayName.ToString()); Hidden(Entry.Item->Description.ToString().Left(20)); }
			}
		}
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckCollectionUIStep, FAutomationTestBase*, Test, TSharedRef<FCollectionUIState>, State);

bool FDuckCollectionUIStep::Update()
{
	UWorld* World = FindCollectionUIWorld();
	ADuckGameMode* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	ADuckPlayerController* PC = World ? Cast<ADuckPlayerController>(World->GetFirstPlayerController()) : nullptr;
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	ADuckHUD* HUD = PC ? Cast<ADuckHUD>(PC->GetHUD()) : nullptr;
	auto* Profile = World ? UDuckProfileSubsystem::Get(World) : nullptr;
	const auto* Registry = World ? UDuckContentRegistry::Get(World) : nullptr;
	if (!Mode || !GS || !PS || !HUD || !Profile || !Registry) return false;

	const double Now = FPlatformTime::Seconds();
	if (State->WaitUntil == 0.0) State->WaitUntil = Now + 4.0;
	if (Now < State->WaitUntil) return false;
	if (State->bShoot)
	{
		State->bShoot = false;
		HUD->DrawnTextForTest = TArray<FString>();
		FScreenshotRequest::RequestScreenshot(FPaths::Combine(State->Directory, State->Shot + TEXT(".png")), true, false);
		State->WaitUntil = Now + 0.4;
		return false;
	}
	// In a run the world may name loot that is lying about.
	if (PC->ActiveMenuScreen != EDuckMenuScreen::None) CheckSecrets(Test, HUD, State->Shot);
	HUD->DrawnTextForTest.Reset();
	auto Shoot = [&](const TCHAR* Name, double Settle = 0.3)
	{
		State->Shot = Name;
		State->bShoot = true;
		State->WaitUntil = Now + Settle;
		++State->Step;
		return false;
	};
	// Real key events, so the controller's own menu handling is what moves the focus.
	auto Press = [&](const FKey& Key)
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
		State->WaitUntil = Now + 0.25;
		++State->Step;
		return false;
	};
	auto Focus = [&](int32 Tab, bool bFound, int32 Skip = 0)
	{
		DuckCollection::OpenTab(*PC, Tab);
		const auto Entries = DuckCollection::GetEntries(PC, Tab);
		for (int32 I = 0; I < Entries.Num(); ++I) if (Entries[I].bFound == bFound && Skip-- == 0) { PC->CollectionIndex = I; return; }
		Test->AddError(FString::Printf(TEXT("Tab %d has nothing to focus"), Tab));
	};

	FDuckPartyView View;
	View.InviteAddresses = { TEXT("192.168.1.20:7777"), TEXT("100.101.7.12:7777") };
	View.bInParty = View.bHost = View.bInLobby = true;

	switch (State->Step)
	{
	case 0:
	{
		Test->TestEqual(TEXT("Every champion has four skins"), DuckSkins::GetAll().Num(), Registry->GetAllClasses().Num() * DuckCollection::GetColumns(DuckCollection::Champions));
		// Every third relic and item, plus five achievements; two more stay half done.
		int32 I = 0;
		for (const UDuckRelicData* Relic : Registry->GetAllRelics()) if (I++ % 3 == 0) Profile->Discover(Relic);
		Profile->Discover(Registry->GetSacrifice(EDuckRarity::Common));
		I = 0;
		for (const UDuckItemData* Item : Registry->GetAllItems()) if (Item->Category == EDuckItemCategory::Consumable && I++ % 2 == 0) Profile->Discover(Item);
		ReportRuns(Profile, 3, EDuckFeat::DefeatCommander, 1, "Aegis", 2);
		ReportRuns(Profile, 5, EDuckFeat::HardCommander, 1, "Aegis", 5);
		ReportRuns(Profile, 6, EDuckFeat::MultiKill, 12, "PyreSeer");
		ReportRuns(Profile, 25, EDuckFeat::VisitHaven, 1, NAME_None, 1);
		ReportRuns(Profile, 1, EDuckFeat::Chests, 340, "Aegis");
		ReportRuns(Profile, 1, EDuckFeat::GoldEarned, 212640, "Strider");
		ReportRuns(Profile, 1, EDuckFeat::FlawlessCommander, 4, "UmbraBlade", 1);
		ReportRuns(Profile, 1, EDuckFeat::Kills, 1840, "VerdantWarden");
		Test->TestTrue(TEXT("Unlocks are marked as new"), Profile->HasUnseen());
		Test->TestTrue(TEXT("An unlock raises a toast"), HUD->IsToastShownForTest());
		PC->OpenMainMenu();
		PC->HoveredMainMenuIndex = 1;
		return Press(EKeys::Down);
	}
	case 1:
		Test->TestEqual(TEXT("Down moves to COLLECTION"), PC->HoveredMainMenuIndex, 2);
		return Shoot(TEXT("01-title-toast"), 0.5);
	case 2:
	{
		View = FDuckPartyView();
		View.Notice = TEXT("The host closed the game. Ask for a new invite to join again.");
		HUD->PartyPreview = View;
		return Shoot(TEXT("02-title-notice"));
	}
	case 3:
		HUD->PartyPreview.Reset();
		return Press(EKeys::Enter);
	case 4:
		Test->TestTrue(TEXT("Enter opens COLLECTION"), PC->ActiveMenuScreen == EDuckMenuScreen::Collection);
		Test->TestTrue(TEXT("Frostforged can be worn"), PC->EquipSkin("Aegis_Frostforged"));
		Test->TestFalse(TEXT("Deep Diver is still locked"), PC->EquipSkin("Aegis_DeepDiver"));
		return Press(EKeys::Right);
	case 5:
		Test->TestEqual(TEXT("Right moves along the skins"), PC->CollectionIndex, 1);
		return Shoot(TEXT("03-champions-owned"));
	case 6:
		HUD->ClearToastsForTest();
		Test->TestFalse(TEXT("Focusing a skin clears its NEW mark"), Profile->IsUnseen("Aegis_Frostforged"));
		PC->CollectionIndex = 2;
		return Shoot(TEXT("04-champions-locked"));
	case 7: Focus(DuckCollection::Relics, true, 9); return Shoot(TEXT("05-relics-found"));
	case 8: Focus(DuckCollection::Relics, false, 4); return Shoot(TEXT("06-relics-locked"));
	case 9: Focus(DuckCollection::Equipment, true, 1); return Shoot(TEXT("07-equipment-found"));
	case 10: Focus(DuckCollection::Equipment, false); return Shoot(TEXT("08-equipment-locked"));
	case 11: PC->ToggleShowAll(); Focus(DuckCollection::Champions, true, 15); return Shoot(TEXT("17-dev-unlocked"));
	case 12: PC->ToggleShowAll(); Focus(DuckCollection::Achievements, true); return Shoot(TEXT("09-achievements-done"));
	case 13: Focus(DuckCollection::Achievements, false, 12); return Shoot(TEXT("10-achievements-open"));
	case 14:
		DuckCollection::Close(*PC);
		Test->TestTrue(TEXT("BACK returns to COLLECTION on the title"), PC->ActiveMenuScreen == EDuckMenuScreen::MainMenu && PC->HoveredMainMenuIndex == 2);
		PC->SelectedMenuClassIndex = 0;
		PC->OpenCharacterSelect();
		return Shoot(TEXT("11-select-owned"), 1.6);
	case 15:
		DuckCollection::CycleSkin(*PC, 1);
		Test->TestTrue(TEXT("Down rests on the locked skin"), PC->FocusedSkinId == FName("Aegis_DeepDiver"));
		Test->TestTrue(TEXT("Looking at a locked skin changes nothing"), Profile->GetEquippedSkin("Aegis") == FName("Aegis_Frostforged"));
		return Shoot(TEXT("12-select-locked"));
	case 16:
		DuckCollection::CycleSkin(*PC, 1);
		Test->TestTrue(TEXT("Down wears an owned skin at once"), Profile->GetEquippedSkin("Aegis") == FName("Aegis_CalderaTitan"));
		PC->PreviewMenuClass(3);
		return Shoot(TEXT("13-select-vex"), 1.4);
	case 17:
		Test->TestTrue(TEXT("Changing champion drops the skin focus"), PC->FocusedSkinId.IsNone());
		// The longest rule and the largest numbers, in the narrowest place
		PC->FocusedSkinId = "UmbraBlade_SnowFox";
		return Shoot(TEXT("18-select-long-rule"));
	case 18:
		PC->PreviewMenuClass(1);
		PC->FocusedSkinId = "Strider_Corsair";
		return Shoot(TEXT("19-select-large-numbers"), 1.4);
	case 19:
	{
		const TCHAR* Names[] = { TEXT("Mira"), TEXT("Ash") };
		const FName Skins[] = { "Aegis_CalderaTitan", "PyreSeer_Tidecaller" };
		PS->SetPlayerName(TEXT("Gilad"));
		PS->SetPartyHost(true);
		for (int32 I = 0; I < 2; ++I)
		{
			ADuckPlayerState* Mate = World->SpawnActor<ADuckPlayerState>();
			Mate->SetPlayerName(Names[I]);
			Mate->SetPlayerId(9000 + I);
			Mate->SelectCharacterClass(Registry->GetClassByIndex(I * 2));
			Mate->SetSkin(Skins[I]);
			Mate->SetReady(I == 0);
		}
		HUD->PartyPreview = View;
		PC->PreviewMenuClass(4);
		return Shoot(TEXT("14-lobby"), 1.4);
	}
	case 20:
		PC->PreviewMenuClass(0);
		PS->SetReady(true);
		DuckCollection::FocusSkin(*PC, "Aegis_Frostforged");
		Test->TestTrue(TEXT("A new skin keeps the player ready"), PS->IsReady());
		PS->SetReady(false);
		View.bInLobby = false;
		View.bChoosingChampion = true;
		HUD->PartyPreview = View;
		return Shoot(TEXT("15-late-join"), 1.0);
	case 21:
		HUD->PartyPreview.Reset();
		PS->SetPartyHost(false);
		Mode->StartSinglePlayerRun(0);
		Mode->ThreatDirector->SetDirectorPaused(true);
		GS->BannerExpireServerTime = 0.f;
		GS->UpdateBossHudState(true, TEXT("Sorrel, the Nine-Tailed Fox"), TEXT("Leave the lane"), 0.62f, false);
		HUD->EnqueueRelicReveal(Registry->GetAllRelics()[0], 1);
		ReportRuns(Profile, 1, EDuckFeat::Minibosses, 10000, "UmbraBlade");
		return Shoot(TEXT("16-run-toast"), 1.2);
	default:
		return true;
	}
}

bool FDuckCollectionUITest::RunTest(const FString& Parameters)
{
	TSharedRef<FCollectionUIState> State = MakeShared<FCollectionUIState>();
	FVector2D Size(1280.f, 720.f);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	State->Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("DuckQA/collection-ui/%dx%d"), int32(Size.X), int32(Size.Y)));
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	ADD_LATENT_AUTOMATION_COMMAND(FDuckCollectionUIStep(this, State));
	return true;
}

#endif
