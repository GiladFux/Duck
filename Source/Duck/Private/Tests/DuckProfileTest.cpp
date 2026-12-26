#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "Misc/PackageName.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckProfileTest, "Duck.Profile",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FDuckProfileState
	{
		int32 Step = 0;
		double ReadyAt = 0.0;
		double Timeout = FPlatformTime::Seconds() + 60.0;
		int32 Unlocks = 0;
		int32 Gold = 0;
		int32 Total = 0;
		FGuid Run;
		FString Slot = TEXT("DuckProfileTest_") + FGuid::NewGuid().ToString();
	};

	const FDuckAchievementDef& Feat(FName Id) { return *DuckAchievements::Find(Id); }

	/** What a server sends: the value a counter has reached in its run. */
	void SendFeat(UDuckProfileSubsystem& Profile, const FGuid& Run, EDuckFeat Kind, int32 Value, FName ClassId, int32 Param = 0, int32 Session = 1)
	{
		FDuckFeatReport Report;
		Report.Run = Run;
		Report.Session = Session;
		Report.Feat = Kind;
		Report.ClassId = ClassId;
		Report.Param = Param;
		Report.Value = Value;
		Profile.Report(Report);
	}

	/** The user's rule: a normal run, however good, never completes an achievement. */
	void TestNoneInOneRun(FAutomationTestBase& Test)
	{
		Test.TestEqual(TEXT("Achievements"), DuckAchievements::GetAll().Num(), 21);
		for (const FDuckAchievementDef& Def : DuckAchievements::GetAll())
		{
			const bool bSeveralRuns = Def.PerRun > 0 ? Def.Target >= 2 : Def.Target > DuckAchievements::GetNormalRunMax(Def.Feat, Def.Param);
			Test.TestTrue(Def.Id.ToString() + TEXT(" needs more than one normal run"), bSeveralRuns);
			Test.TestTrue(Def.Id.ToString() + TEXT(" tells its amounts"), !Def.Description.Contains(TEXT("{")) &&
				Def.Description.Contains(FText::AsNumber(Def.Target).ToString()) && (Def.PerRun <= 0 || Def.Description.Contains(FText::AsNumber(Def.PerRun).ToString())));
			Test.TestTrue(Def.Id.ToString() + TEXT(" tells whether runs add up"), Def.Description.Contains(TEXT("in total")) != Def.Description.Contains(TEXT("in one run")) ||
				(Def.PerRun > 0 && Def.Description.Contains(TEXT("different runs"))));
		}
	}

	/** The best normal run anyone could have, as every champion at once, unlocks nothing. */
	void TestPerfectRun(FAutomationTestBase& Test, UDuckProfileSubsystem& Profile, FDuckProfileState& State)
	{
		using F = EDuckFeat;
		const FGuid Run = FGuid::NewGuid();
		const FName Heroes[] = { "Aegis", "Strider", "PyreSeer", "UmbraBlade", "VerdantWarden" };
		for (int32 I = 0; I < UE_ARRAY_COUNT(Heroes); ++I)
		{
			// Champions share the general achievements, so only one of them gets the whole haul in one run.
			const FGuid Own = I == 0 ? Run : FGuid::NewGuid();
			Profile.UseSlot(FString());
			for (int32 Chapter = 1; Chapter <= 5; ++Chapter)
			{
				for (const F Kind : { F::DefeatCommander, F::HardCommander, F::FlawlessCommander, F::PartyCommander }) SendFeat(Profile, Own, Kind, 1, Heroes[I], Chapter);
				SendFeat(Profile, Own, F::VisitHaven, 1, NAME_None, Chapter, 0);
			}
			for (const F Kind : { F::Kills, F::Elites, F::Minibosses, F::Chests, F::GoldEarned }) SendFeat(Profile, Own, Kind, DuckAchievements::GetNormalRunMax(Kind, 0), Heroes[I]);
			for (const F Kind : { F::Crits, F::RelicKinds, F::MultiKill, F::ReachStage }) SendFeat(Profile, Own, Kind, 100000, Heroes[I]);
			for (const FDuckAchievementDef& Def : DuckAchievements::GetAll()) Test.TestFalse(Def.Id.ToString() + TEXT(" stays open after a perfect run"), Profile.IsAchieved(Def.Id));
		}
		Test.TestEqual(TEXT("A perfect run raises no toast"), State.Unlocks, 0);
	}

	void TestRules(FAutomationTestBase& Test, UDuckProfileSubsystem& Profile, const UDuckContentRegistry& Registry, FDuckProfileState& State)
	{
		using F = EDuckFeat;
		// Every reward must point both ways, or a skin could never be earned.
		for (const FDuckSkinDef& Skin : DuckSkins::GetAll())
		{
			const FDuckAchievementDef* Def = Skin.IsDefault() ? nullptr : DuckAchievements::Find(Skin.AchievementId);
			Test.TestTrue(Skin.SkinId.ToString() + TEXT(" is earnable"), Skin.IsDefault() || (Def && Def->SkinId == Skin.SkinId && Def->ClassId == Skin.ClassId));
			Test.TestEqual(Skin.SkinId.ToString() + TEXT(" starts locked unless default"), Profile.IsSkinUnlocked(Skin.SkinId), Skin.IsDefault());
		}
		Test.TestFalse(TEXT("Locked skin refused"), Profile.EquipSkin("Aegis_Frostforged"));
		Test.TestFalse(TEXT("Unknown skin refused"), Profile.EquipSkin("Aegis_Nonsense"));
		Test.TestEqual(TEXT("Default worn"), Profile.GetEquippedSkin("Aegis"), FName("Aegis"));

		// Commanders: the right champion and chapter, once per run
		const int32 Rooks = Feat("Aegis_Rook").Target;
		SendFeat(Profile, FGuid::NewGuid(), F::DefeatCommander, 1, "Strider", 2);
		SendFeat(Profile, FGuid::NewGuid(), F::DefeatCommander, 1, "Aegis", 3);
		Test.TestEqual(TEXT("Wrong champion or chapter"), Profile.GetProgress("Aegis_Rook"), 0);
		for (int32 I = 1; I <= Rooks; ++I)
		{
			const FGuid Run = FGuid::NewGuid();
			SendFeat(Profile, Run, F::DefeatCommander, 1, "Aegis", 2);
			SendFeat(Profile, Run, F::DefeatCommander, 1, "Aegis", 2);
			Test.TestTrue(TEXT("Each run adds one Rook"), Profile.GetProgress("Aegis_Rook") == I && Profile.IsAchieved("Aegis_Rook") == (I == Rooks));
		}
		Test.TestTrue(TEXT("Rook skin"), Profile.IsSkinUnlocked("Aegis_Frostforged"));
		Test.TestEqual(TEXT("One unlock event"), State.Unlocks, 1);
		Test.TestEqual(TEXT("Any-commander total"), Profile.GetStat(F::DefeatCommander), Rooks + 2);
		Test.TestTrue(TEXT("Badges"), Profile.IsUnseen("Aegis_Rook") && Profile.IsUnseen("Aegis_Frostforged"));
		Profile.MarkSeen("Aegis_Rook");
		Test.TestFalse(TEXT("Badge cleared"), Profile.IsUnseen("Aegis_Rook"));

		// Totals over two runs. Repeats, late copies and a second session never count twice.
		const FGuid First = FGuid::NewGuid(), Second = FGuid::NewGuid();
		SendFeat(Profile, First, F::Kills, 100, "VerdantWarden");
		SendFeat(Profile, First, F::Kills, 250, "VerdantWarden");
		SendFeat(Profile, First, F::Kills, 250, "VerdantWarden");
		SendFeat(Profile, First, F::Kills, 100, "VerdantWarden");
		Test.TestEqual(TEXT("One run counts its final value"), Profile.GetProgress("VerdantWarden_Kills"), 250);
		SendFeat(Profile, Second, F::Kills, 90, "VerdantWarden");
		SendFeat(Profile, First, F::Kills, 250, "VerdantWarden");
		Test.TestEqual(TEXT("A second run adds up"), Profile.GetProgress("VerdantWarden_Kills"), 340);
		SendFeat(Profile, Second, F::Kills, 10, "VerdantWarden", 0, 2);
		Test.TestEqual(TEXT("Rejoining starts a fresh counter on top"), Profile.GetProgress("VerdantWarden_Kills"), 350);
		SendFeat(Profile, Second, F::Kills, 40, "Aegis");
		Test.TestTrue(TEXT("Champions keep their own totals"), Profile.GetProgress("VerdantWarden_Kills") == 350 && Profile.GetStat(F::Kills, "Aegis") == 40 && Profile.GetStat(F::Kills) == 390);
		SendFeat(Profile, Second, F::VisitHaven, 1, NAME_None, 1, 0);
		SendFeat(Profile, Second, F::VisitHaven, 1, NAME_None, 1, 0);
		SendFeat(Profile, Second, F::VisitHaven, 1, NAME_None, 2, 0);
		Test.TestEqual(TEXT("The same visit counts once"), Profile.GetProgress("Haven"), 2);

		// Runs that reached an amount: not a sum, and each run once even after rejoining
		const FDuckAchievementDef& Crits = Feat("Strider_Crits");
		for (int32 I = 0; I < 4; ++I) SendFeat(Profile, FGuid::NewGuid(), F::Crits, Crits.PerRun - 1, "Strider");
		Test.TestEqual(TEXT("Runs just short count for nothing"), Profile.GetProgress("Strider_Crits"), 0);
		for (int32 I = 1; I <= Crits.Target; ++I)
		{
			const FGuid Run = FGuid::NewGuid();
			SendFeat(Profile, Run, F::Crits, Crits.PerRun, "Strider");
			SendFeat(Profile, Run, F::Crits, Crits.PerRun * 5, "Strider");
			SendFeat(Profile, Run, F::Crits, Crits.PerRun, "Strider", 0, 2);
			Test.TestTrue(TEXT("Each good run counts once"), Profile.GetProgress("Strider_Crits") == I && Profile.IsAchieved("Strider_Crits") == (I == Crits.Target));
		}

		// Best in one run
		SendFeat(Profile, First, F::ReachStage, 7, "Aegis");
		SendFeat(Profile, Second, F::ReachStage, 5, "Strider");
		Test.TestTrue(TEXT("The furthest stage is not a sum"), Profile.GetStat(F::ReachStage) == 7 && Profile.GetStat(F::ReachStage, "Strider") == 5);
		const FDuckAchievementDef& Loop = Feat("Loop");
		Test.TestEqual(TEXT("Short runs never add up to a long one"), Profile.GetProgress("Loop"), 0);
		for (int32 I = 1; I <= Loop.Target; ++I)
		{
			const FGuid Run = FGuid::NewGuid();
			for (int32 Stage = 1; Stage <= Loop.PerRun * 3; ++Stage) SendFeat(Profile, Run, F::ReachStage, Stage, "Aegis");
			Test.TestTrue(TEXT("However far it goes, a run counts once"), Profile.GetProgress("Loop") == I && Profile.IsAchieved("Loop") == (I == Loop.Target));
		}

		const auto& Relics = Registry.GetAllRelics();
		if (!Test.TestTrue(TEXT("Enough relics"), Relics.Num() > 1)) return;
		Profile.Discover(Relics[0]);
		Test.TestTrue(TEXT("Discovery"), Profile.IsDiscovered(Relics[0]) && !Profile.IsDiscovered(Relics[1]));
	}

	/** A profile from before totals: what was earned stays, best values of one run do not pass for totals. */
	void TestOldSave(FAutomationTestBase& Test, UDuckProfileSubsystem& Profile, FDuckProfileState& State)
	{
		auto* Old = NewObject<UDuckProfileSave>();
		Old->Version = 0;
		Old->Achieved = { "Aegis_Crown", "Curious" };
		Old->EquippedSkins.Add("Aegis", "Aegis_CalderaTitan");
		for (const FDuckAchievementDef& Def : DuckAchievements::GetAll()) Old->Progress.Add(Def.Id, 1000000);
		TArray<uint8> Body;
		UGameplayStatics::SaveGameToMemory(Old, Body);
		const uint32 Header[2] = { 0x4B435544, FCrc::MemCrc32(Body.GetData(), Body.Num()) };
		TArray<uint8> File(reinterpret_cast<const uint8*>(Header), sizeof(Header));
		File.Append(Body);
		const FString OldSlot = State.Slot + TEXT("_Old");
		UGameplayStatics::SaveDataToSlot(File, OldSlot, 0);

		const int32 Before = State.Unlocks;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			// The second pass reads the upgraded file.
			Profile.UseSlot(OldSlot);
			Test.TestTrue(TEXT("Old unlocks and skin stay"), Profile.IsAchieved("Aegis_Crown") && Profile.IsAchieved("Curious") && Profile.GetEquippedSkin("Aegis") == "Aegis_CalderaTitan");
			Test.TestEqual(TEXT("The furthest stage stays on record"), Profile.GetStat(EDuckFeat::ReachStage), 1000000);
			for (const FDuckAchievementDef& Def : DuckAchievements::GetAll())
			{
				if (Def.Id == FName("Aegis_Crown") || Def.Id == FName("Curious")) continue;
				Test.TestTrue(Def.Id.ToString() + TEXT(" starts from zero"), !Profile.IsAchieved(Def.Id) && Profile.GetProgress(Def.Id) == 0);
			}
		}
		Test.TestEqual(TEXT("Loading unlocks nothing"), State.Unlocks, Before);
		Profile.UseSlot(FString());
		UGameplayStatics::DeleteGameInSlot(OldSlot, 0);
	}

	void TestSaving(FAutomationTestBase& Test, UDuckProfileSubsystem& Profile, const UDuckContentRegistry& Registry, const FString& Slot)
	{
		Test.TestTrue(TEXT("Earned skin equips"), Profile.EquipSkin("Aegis_Frostforged"));
		const FGuid Run = FGuid::NewGuid();
		SendFeat(Profile, Run, EDuckFeat::Chests, 30, "Aegis");
		Profile.UseSlot(FString());
		Test.TestFalse(TEXT("Memory profile is empty"), Profile.IsAchieved("Aegis_Rook"));
		Profile.UseSlot(Slot);
		Test.TestTrue(TEXT("Round trip"), Profile.IsAchieved("Aegis_Rook") && Profile.GetEquippedSkin("Aegis") == "Aegis_Frostforged" &&
			Profile.IsDiscovered(Registry.GetAllRelics()[0]) && Profile.IsUnseen("Aegis_Frostforged") && !Profile.IsUnseen("Aegis_Rook"));
		SendFeat(Profile, Run, EDuckFeat::Chests, 30, "Aegis");
		Test.TestEqual(TEXT("Loading mid-run counts nothing twice"), Profile.GetProgress("Aegis_Chests"), 30);
		SendFeat(Profile, Run, EDuckFeat::Chests, 32, "Aegis");
		Test.TestEqual(TEXT("And the run goes on"), Profile.GetProgress("Aegis_Chests"), 32);

		Profile.UseSlot(FString());
		TArray<uint8> File;
		UGameplayStatics::LoadDataFromSlot(File, Slot, 0);
		const TArray<uint8> Good = File;
		File.SetNum(File.Num() / 2);
		UGameplayStatics::SaveDataToSlot(File, Slot, 0);
		Test.AddExpectedMessagePlain(TEXT("is unreadable"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 1);
		Profile.UseSlot(Slot);
		Test.TestTrue(TEXT("Damaged save starts fresh"), !Profile.IsAchieved("Aegis_Rook") && Profile.GetEquippedSkin("Aegis") == "Aegis");
		Profile.UseSlot(FString());
		UGameplayStatics::SaveDataToSlot(Good, Slot, 0);
		Profile.UseSlot(Slot);
	}

	bool Wears(const ADuckPlayerCharacter* Hero, const FDuckSkinDef& Skin)
	{
		const FString Path = FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Skin.GetMeshPath()))
			? Skin.GetMeshPath() : DuckSkins::Find(Skin.ClassId)->GetMeshPath();
		bool bFound = false;
		Hero->ForEachComponent<UStaticMeshComponent>(false, [&](const UStaticMeshComponent* Part)
		{
			bFound |= Part->IsVisible() && Part->GetStaticMesh() && Part->GetStaticMesh()->GetPathName() == Path;
		});
		return bFound;
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckProfileCommand, FAutomationTestBase*, Test, TSharedRef<FDuckProfileState>, State);

bool FDuckProfileCommand::Update()
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetNetMode() == NM_Standalone) World = Context.World();
	}
	auto* Profile = UDuckProfileSubsystem::Get(World);
	auto Finish = [&]
	{
		if (Profile) Profile->UseSlot(FString());
		UGameplayStatics::DeleteGameInSlot(State->Slot, 0);
		return true;
	};
	if (FPlatformTime::Seconds() > State->Timeout)
	{
		Test->AddError(FString::Printf(TEXT("Profile test timed out at step %d"), State->Step));
		return Finish();
	}
	if (!World || World->GetTimeSeconds() < State->ReadyAt) return false;

	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	auto* GS = World->GetGameState<ADuckGameState>();
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* Registry = UDuckContentRegistry::Get(World);
	if (!Hero || !PS || !GS || !Mode || !Registry || !Profile) return false;
	auto SkinWorn = [PS] { return PS->GetSkin() ? PS->GetSkin()->SkinId : FName(); };

	switch (State->Step)
	{
	case 0:
	{
		if (GS->StagePhase != EDuckStagePhase::MainMenu) return false;
		Test->TestFalse(TEXT("Automation starts from an empty in-memory profile"), Profile->HasUnseen());
		Profile->UseSlot(State->Slot);
		Profile->OnAchievementUnlocked.AddWeakLambda(PC, [Counter = State](const FDuckAchievementDef&) { ++Counter->Unlocks; });
		TestNoneInOneRun(*Test);
		TestPerfectRun(*Test, *Profile, State.Get());
		TestOldSave(*Test, *Profile, State.Get());
		Profile->UseSlot(State->Slot);
		TestRules(*Test, *Profile, *Registry, State.Get());
		TestSaving(*Test, *Profile, *Registry, State->Slot);

		// Solo runs are their own server, so every request below has already been answered.
		PC->OpenCharacterSelect();
		PC->PreviewMenuClass(0);
		Test->TestTrue(TEXT("Equip shows at once"), PC->EquipSkin("Aegis_Frostforged") && SkinWorn() == "Aegis_Frostforged");
		Test->TestTrue(TEXT("Skin mesh or its fallback"), Wears(Hero, *PS->GetSkin()));
		Test->TestFalse(TEXT("Locked skin stays off"), PC->EquipSkin("Aegis_CalderaTitan"));
		PC->ToggleShowAll();
		Test->TestTrue(TEXT("Developer view lends a locked skin"), PC->EquipSkin("Aegis_CalderaTitan") && SkinWorn() == "Aegis_CalderaTitan");
		PC->ToggleShowAll();
		Test->TestEqual(TEXT("Leaving it restores the earned skin"), SkinWorn(), FName("Aegis_Frostforged"));
		Test->TestFalse(TEXT("Nothing stays unlocked"), PC->EquipSkin("Aegis_CalderaTitan"));
		PC->ServerSetSkin("Aegis_Nonsense");
		PC->ServerSetSkin("Strider_HighNoon");
		Test->TestEqual(TEXT("Server ignores unknown skins and other champions"), SkinWorn(), FName("Aegis_Frostforged"));
		PC->PreviewMenuClass(1);
		Test->TestEqual(TEXT("Next champion wears its own pick"), SkinWorn(), FName("Strider_HighNoon"));
		PC->PreviewMenuClass(2);
		Test->TestEqual(TEXT("Unpicked champion wears the default"), SkinWorn(), FName("PyreSeer"));
		Test->TestFalse(TEXT("Menu previews reveal no weapons"), Profile->IsDiscovered(PS->GetInventoryComponent()->EquippedWeapon));

		PC->PreviewMenuClass(0);
		PC->EmbarkSelectedClass();
		Test->TestTrue(TEXT("Run keeps the skin"), GS->StagePhase == EDuckStagePhase::Exploring && SkinWorn() == "Aegis_Frostforged");
		Test->TestTrue(TEXT("Starting weapon discovered"), Profile->IsDiscovered(PS->GetInventoryComponent()->EquippedWeapon));

		// From here on the numbers are the game's own.
		Profile->UseSlot(FString());
		PC->EmbarkSelectedClass();
		State->Run = Mode->GetRunId();

		// Kills stay with the champion that made them.
		for (int32 I = 0; I < 5; ++I) PS->AddKill(true);
		PC->ServerSelectClassByIndex(4);
		PS->AddKill();
		PC->ServerSelectClassByIndex(3);
		PS->AddKill(true);
		PS->AddKill(true);
		PS->GetInventoryComponent()->AddGold(100);
		PS->GetInventoryComponent()->SpendGold(100);
		PS->GetInventoryComponent()->AddGold(100);
		State->Gold = PS->RunStats.GoldEarned;
		State->ReadyAt = World->GetTimeSeconds() + 1.2;
		break;
	}
	case 1:
		Test->TestEqual(TEXT("Bramble's kills"), Profile->GetProgress("VerdantWarden_Kills"), 1);
		Test->TestEqual(TEXT("Vex's elites"), Profile->GetStat(EDuckFeat::Elites, "UmbraBlade"), 2);
		Test->TestEqual(TEXT("Elites of the whole flock"), Profile->GetStat(EDuckFeat::Elites), 7);
		Test->TestTrue(TEXT("Gold counts as it is earned"), State->Gold >= 200 && Profile->GetStat(EDuckFeat::GoldEarned) == State->Gold);
		GS->Difficulty = EDuckDifficulty::Hard;
		Mode->ActivateBossPortal();
		break;
	case 2:
	{
		if (GS->StagePhase != EDuckStagePhase::BossFight) return false;
		using F = EDuckFeat;
		Mode->OnBossDefeated(Hero->GetActorLocation());
		Mode->OnBossDefeated(Hero->GetActorLocation());
		Test->TestTrue(TEXT("Commander credited once"), Profile->GetProgress("FirstCommander") == 1 && Profile->GetProgress("UmbraBlade_Flawless") == 1);
		Test->TestTrue(TEXT("Hard credited, no loop"), Profile->GetStat(F::HardCommander, "UmbraBlade", 1) == 1 && Profile->GetStat(F::LoopCommander) == 0);
		Test->TestEqual(TEXT("Solo is no party"), Profile->GetProgress("Party"), 0);
		GS->Difficulty = EDuckDifficulty::Normal;

		// Rejoining during a visit reaches the same call again.
		Mode->AdvanceToNextStage();
		PS->CountHavenVisit();
		Test->TestTrue(TEXT("One Haven visit"), GS->StagePhase == EDuckStagePhase::Haven && Profile->GetProgress("Haven") == 1);

		// F6 sends what is waiting, then counts from zero on top of the total.
		PS->AddKill(true);
		Mode->RestartRun();
		Test->TestNotEqual(TEXT("F6 is another run"), Mode->GetRunId(), State->Run);
		Test->TestEqual(TEXT("Kills before F6 are kept"), Profile->GetStat(F::Elites, "UmbraBlade"), 3);
		PS->AddKill(true);
		State->ReadyAt = World->GetTimeSeconds() + 1.2;
		break;
	}
	case 3:
	{
		Test->TestEqual(TEXT("Two runs add up"), Profile->GetStat(EDuckFeat::Elites, "UmbraBlade"), 4);
		// Relics kept through F6 do not fill the new run's count.
		const auto& Relics = Registry->GetAllRelics();
		PS->GetRelicComponent()->AddRelic(Relics[0], 1);
		PS->GetRelicComponent()->AddRelic(Relics[1], 1);
		PS->GetRelicComponent()->AddRelic(Relics[1], 1);
		Mode->RestartRun();
		PS->GetRelicComponent()->AddRelic(Relics[2], 1);
		State->ReadyAt = World->GetTimeSeconds() + 1.2;
		break;
	}
	case 4:
		Test->TestEqual(TEXT("Different relics of the best run"), Profile->GetStat(EDuckFeat::RelicKinds, "UmbraBlade"), 2);
		Mode->MarkAssistedRun();
		PS->AddKill(true);
		State->ReadyAt = World->GetTimeSeconds() + 1.2;
		break;
	case 5:
		Test->TestEqual(TEXT("Debug help stops the count"), Profile->GetStat(EDuckFeat::Elites, "UmbraBlade"), 4);
		PC->EmbarkSelectedClass();
		State->Total = Profile->GetStat(EDuckFeat::Kills);
		PS->AddKill();
		PS->RouteEndPlay(EEndPlayReason::Quit);
		Test->TestEqual(TEXT("Quitting keeps the last second"), Profile->GetStat(EDuckFeat::Kills), State->Total + 1);
		return Finish();
	}
	++State->Step;
	return false;
}

bool FDuckProfileTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FDuckProfileCommand(this, MakeShared<FDuckProfileState>()));
	return true;
}

#endif
