#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckProjectile.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "InputKeyEventArgs.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"

// Checks what is counted, who it is credited to and what survives a reset, then walks every way in and out of the summary screen.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckRunSummaryTest, "Duck.RunSummary",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FRunSummaryState
	{
		int32 Step = 0;
		int32 Serial = 0;
		bool bShoot = false;
		double WaitUntil = 0.0;
		FString Directory;
		FString Shot;
		TArray<TWeakObjectPtr<ADuckPlayerState>> Mates;
	};

	UWorld* FindRunSummaryWorld()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World() && Context.WorldType == EWorldType::Game) return Context.World();
		}
		return nullptr;
	}

	FDuckRunStats MakeStats(float Damage, float Boss, float Hit, float Taken, int32 Kills, int32 Elites, int32 Chests, int32 Gold, int32 Revives, int32 Downs, int32 Events)
	{
		FDuckRunStats Out;
		Out.DamageDealt = Damage; Out.BossDamage = Boss; Out.BiggestHit = Hit; Out.DamageTaken = Taken;
		Out.Kills = Kills; Out.Elites = Elites; Out.Chests = Chests; Out.GoldEarned = Gold;
		Out.Revives = Revives; Out.Downs = Downs; Out.Events = Events;
		return Out;
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckRunSummaryStep, FAutomationTestBase*, Test, TSharedRef<FRunSummaryState>, State);

bool FDuckRunSummaryStep::Update()
{
	UWorld* World = FindRunSummaryWorld();
	ADuckGameMode* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	ADuckPlayerController* PC = World ? Cast<ADuckPlayerController>(World->GetFirstPlayerController()) : nullptr;
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	ADuckHUD* HUD = PC ? Cast<ADuckHUD>(PC->GetHUD()) : nullptr;
	const auto* Registry = World ? UDuckContentRegistry::Get(World) : nullptr;
	if (!Mode || !GS || !PS || !HUD || !Registry) return false;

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
	auto Next = [&](double Wait) { ++State->Step; State->WaitUntil = Now + Wait; return false; };
	auto Shoot = [&](const TCHAR* Name, double Settle = 1.4)
	{
		State->Shot = Name;
		State->bShoot = true;
		return Next(Settle);
	};
	auto Press = [&](const FKey& Key, double Wait = 0.4)
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
		return Next(Wait);
	};
	auto IsOn = [&](const TCHAR* What, EDuckMenuScreen Screen) { Test->TestTrue(What, PC->ActiveMenuScreen == Screen); };
	auto Same = [&](const TCHAR* What, float Got, float Want) { Test->TestEqual(What, Got, Want, 0.6f); };
	auto Down = [&]() { if (auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn())) Hero->EnterDownedState(nullptr); };
	auto StartRun = [&]()
	{
		Mode->StartSinglePlayerRun(0);
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
	};
	FDuckPartyView View;
	View.bInParty = true;

	switch (State->Step)
	{
	case 0:
		StartRun();
		return Next(1.0);
	case 1:
	{
		auto* ASC = PS->GetDuckASC();
		auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		const auto Tag = FGameplayTag(DuckTags::Damage_Physical);
		PS->GetRelicComponent()->ClearRelics();
		ASC->SetNumericAttributeBase(UDuckAttributeSet::GetCritChanceAttribute(), 0.f);
		auto Spawn = [&](float Health, float Barrier)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Foe = World->SpawnActor<ADuckEnemyCharacter>(Hero->GetActorLocation() + FVector(600.f, 0.f, 50.f), FRotator::ZeroRotator, Params);
			auto* Stats = Foe->GetDuckASC();
			Stats->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), Health);
			Stats->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Health);
			Stats->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), Barrier);
			return Foe;
		};
		const FDuckRunStats& Stats = PS->RunStats;
		Same(TEXT("A new run starts at zero"), Stats.DamageDealt + Stats.Kills + Stats.GoldEarned, 0.f);

		auto* Foe = Spawn(100.f, 40.f);
		ASC->ApplyDamageToTarget(Foe, 60.f, 0.f, Tag, 0.f);
		Same(TEXT("Barrier and health both count"), Stats.DamageDealt, 60.f);
		ASC->ApplyDamageToTarget(Foe, 5000.f, 0.f, Tag, 0.f);
		Same(TEXT("Overkill does not count"), Stats.DamageDealt, 140.f);
		Same(TEXT("The biggest hit leaves out overkill"), Stats.BiggestHit, 80.f);
		Test->TestEqual(TEXT("The kill counts once"), Stats.Kills, 1);
		ASC->ApplyDamageToTarget(Foe, 50.f, 0.f, Tag, 0.f);
		Same(TEXT("A dead foe has nothing left to lose"), Stats.DamageDealt, 140.f);
		Test->TestTrue(TEXT("Plain hits belong to no relic"), PS->RelicDamage.IsEmpty());

		// The last relic of a chain dealt the hit. An explicit source wins over the chain.
		Foe = Spawn(100000.f, 0.f);
		const FDuckProcChain Chain{ FName("VoltCoil"), FName("EmberCore") };
		ASC->ApplyDamageToTarget(Foe, 100.f, 0.f, Tag, 0.f, nullptr, nullptr, &Chain);
		ASC->ApplyDamageToTarget(Foe, 30.f, 0.f, Tag, 0.f, nullptr, nullptr, &Chain, "SoulChalice");
		Same(TEXT("The last relic in the chain gets the hit"), PS->RelicDamage.FindRef("EmberCore"), 100.f);
		Same(TEXT("Earlier relics in the chain get nothing"), PS->RelicDamage.FindRef("VoltCoil"), 0.f);
		Same(TEXT("A named source gets the hit"), PS->RelicDamage.FindRef("SoulChalice"), 30.f);
		Same(TEXT("Relic damage is part of the total"), Stats.DamageDealt, 270.f);

		// A real relic, triggered by a real hit
		const float Before = Stats.DamageDealt;
		PS->GetRelicComponent()->AddRelic(Registry->FindRelic("VoltCoil"), 1);
		Spawn(100000.f, 0.f)->SetActorLocation(Foe->GetActorLocation() + FVector(0.f, 250.f, 0.f));
		ASC->ApplyDamageToTarget(Foe, 10.f, 0.f, Tag, 1.f);
		Test->TestTrue(TEXT("Volt Coil is credited for its own shock"), PS->RelicDamage.FindRef("VoltCoil") > 1.f);
		Same(TEXT("Only the shock, not the hit that set it off"), PS->RelicDamage.FindRef("VoltCoil"), Stats.DamageDealt - Before - 10.f);

		// Two relics share one volley of prisms
		PS->GetRelicComponent()->AddRelic(Registry->FindRelic("AetherPrism"), 1);
		PS->GetRelicComponent()->AddRelic(Registry->FindRelic("SoulChalice"), 2);
		const auto Shots = PS->GetRelicComponent()->GetShotSources(&FDuckSynergyContrib::OrbitalCount, &FDuckSynergyContrib::OrbitalCountPerExtraStack);
		Test->TestEqual(TEXT("Every prism has an owner"), Shots.Num(), 5);
		Test->TestEqual(TEXT("Soul Chalice owns three of them"), Shots.FilterByPredicate([](FName Id) { return Id == FName("SoulChalice"); }).Num(), 3);
		Test->TestEqual(TEXT("Crits only launch Aether Prism's"), PS->GetRelicComponent()->GetShotSources(&FDuckSynergyContrib::OrbitalCount, &FDuckSynergyContrib::OrbitalCountPerExtraStack, true).Num(), 2);

		// Damage taken: barrier and health, never more than there was
		ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
		ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), 10.f);
		// Every hit lands as a whole number.
		const float Blow = FMath::RoundToFloat(25.f * DuckScaling::Get().DamageToPlayersMultiplier);
		Test->TestTrue(TEXT("The blow breaks the barrier and reaches health"), Blow > 10.f);
		Foe->GetDuckASC()->ApplyDamageToTarget(Hero, 25.f, 0.f, Tag, 0.f);
		Test->TestEqual(TEXT("Damage taken counts barrier and health"), Stats.DamageTaken, Blow, 0.1f);
		PS->GetInventoryComponent()->AddGold(100);
		Test->TestEqual(TEXT("Gold is counted as it is earned"), Stats.GoldEarned, PS->GetInventoryComponent()->Gold);
		PS->GetInventoryComponent()->SpendGold(50);
		Test->TestTrue(TEXT("Spending does not lower it"), Stats.GoldEarned > PS->GetInventoryComponent()->Gold);

		PS->GetRelicComponent()->AddRelic(Registry->GetAllRelics()[0], 2);
		PS->GetInventoryComponent()->SetActiveItem(Registry->GetRandomActiveItem(nullptr));
		PS->GetInventoryComponent()->WeaponUpgradeLevel = 2;
		PS->AddRunXP(4000);
		Mode->RestartRun();
		Mode->ThreatDirector->SetDirectorPaused(true);
		Test->TestTrue(TEXT("Nothing is left in the bag"), PS->GetRelicComponent()->Relics.Entries.IsEmpty() && PS->GetInventoryComponent()->Gold == 0 &&
			!PS->GetInventoryComponent()->ActiveItem && PS->GetInventoryComponent()->WeaponUpgradeLevel == 0 && PS->GetRunLevel() == 1);
		Test->TestTrue(TEXT("A restart forgets everything"), PS->RunStats.DamageDealt == 0.f && PS->RunStats.Kills == 0 && PS->RunStats.GoldEarned == 0 && PS->RelicDamage.IsEmpty());
		Test->TestTrue(TEXT("Nothing to show yet"), GS->LastRun.Rows.IsEmpty());
		return Next(1.0);
	}
	case 2:
	{
		// A quiet wipe. The enemy is real, so its name reaches the page.
		PS->RunStats = MakeStats(184230.f, 61200.f, 4210.f, 3120.f, 312, 18, 14, 2460, 0, 0, 2);
		PS->RelicDamage = { { "VoltCoil", 48210.f }, { "EmberCore", 20100.f } };
		PS->AddRunXP(4000);
		GS->RunElapsedSeconds = 1471.f;
		GS->StageIndex = 3;
		auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		auto* Foe = World->SpawnActor<ADuckEnemyCharacter>(Hero->GetActorLocation() + FVector(600.f, 0.f, 90.f), FRotator::ZeroRotator);
		if (Foe && Registry->GetAllEnemies().Num() > 0) Foe->InitializeEnemy(Registry->GetAllEnemies()[0], 1.f);
		State->Serial = GS->LastRun.Serial;
		Hero->EnterDownedState(Foe);
		const FDuckRunSummary& Run = GS->LastRun;
		Test->TestEqual(TEXT("A wipe publishes one summary"), Run.Serial, State->Serial + 1);
		if (!Test->TestEqual(TEXT("With one row"), Run.Rows.Num(), 1)) return true;
		Test->TestTrue(TEXT("The wipe is not a victory"), !Run.bVictory && Run.Stage == 3 && FMath::IsNearlyEqual(Run.Seconds, 1471.f, 0.5f));
		Test->TestTrue(TEXT("The best relic is the one with most damage"), Run.Rows[0].BestRelic == FName("VoltCoil") && Run.Rows[0].BestRelicDamage == 48210.f);
		Test->TestEqual(TEXT("Going down is counted"), Run.Rows[0].Stats.Downs, 1);
		Test->TestFalse(TEXT("The killer is named"), Run.EndedBy.IsEmpty());
		return Next(1.0);
	}
	case 3:
		IsOn(TEXT("The moment of defeat stays clear"), EDuckMenuScreen::None);
		return Next(1.8);
	case 4:
		IsOn(TEXT("Then the summary opens"), EDuckMenuScreen::RunSummary);
		return Shoot(TEXT("01-solo-wipe"));
	case 5: return Press(EKeys::Escape);
	case 6:
		IsOn(TEXT("Esc gives options"), EDuckMenuScreen::Options);
		return Press(EKeys::Escape, 1.2);
	case 7:
		IsOn(TEXT("And they lead back"), EDuckMenuScreen::RunSummary);
		Test->TestFalse(TEXT("The game is not left paused"), World->IsPaused());
		return Press(EKeys::Gamepad_DPad_Right);
	case 8:
		Test->TestEqual(TEXT("The pad moves the focus"), PC->SummaryFocus, 1);
		return Press(EKeys::F6, 1.0);
	case 9:
		Test->TestTrue(TEXT("F6 rises again from the summary"), GS->StagePhase == EDuckStagePhase::Exploring && !PS->IsDowned());
		Test->TestTrue(TEXT("At full health"), PS->GetDuckASC()->GetNumericAttribute(UDuckAttributeSet::GetHealthAttribute()) >=
			PS->GetDuckASC()->GetNumericAttribute(UDuckAttributeSet::GetMaxHealthAttribute()) - 0.5f);
		IsOn(TEXT("Rising again closes the screen"), EDuckMenuScreen::None);
		Test->TestTrue(TEXT("And clears the numbers"), GS->LastRun.Rows.IsEmpty() && PS->RunStats.Downs == 0);
		Down();
		return Press(EKeys::Home, 1.5);
	case 10:
		Test->TestTrue(TEXT("Home works before the summary shows"), GS->StagePhase == EDuckStagePhase::MainMenu);
		IsOn(TEXT("A defeat does not follow to the title"), EDuckMenuScreen::MainMenu);
		StartRun();
		Down();
		return Next(3.4);
	case 11:
		IsOn(TEXT("The next defeat has its own summary"), EDuckMenuScreen::RunSummary);
		Test->TestTrue(TEXT("A run without a relic says so"), GS->LastRun.Rows.Num() == 1 && GS->LastRun.Rows[0].BestRelic.IsNone());
		return Shoot(TEXT("02-solo-empty"));
	case 12: return Press(EKeys::Gamepad_FaceButton_Bottom, 1.0);
	case 13:
		IsOn(TEXT("The pad's A rises again"), EDuckMenuScreen::None);
		Test->TestTrue(TEXT("Back in a run"), GS->StagePhase == EDuckStagePhase::Exploring);
		// Leaving from Options in the middle of a run
		Mode->ReturnToMainMenu();
		return Next(1.0);
	case 14:
		IsOn(TEXT("Quitting shows no summary"), EDuckMenuScreen::MainMenu);
		StartRun();
		PS->RunStats = MakeStats(1284230.f, 461200.f, 24210.f, 8120.f, 947, 63, 31, 12460, 0, 0, 4);
		PS->RelicDamage = { { "TempestQuiver", 302110.f } };
		PS->AddRunXP(16000);
		GS->RunElapsedSeconds = 3912.f;
		GS->StageIndex = 5;
		GS->StagePhase = EDuckStagePhase::StageCleared;
		// A new map is built behind the title first
		return Press(EKeys::Home, 5.0);
	case 15:
		Test->TestTrue(TEXT("Home after the finale is a victory"), GS->LastRun.bVictory && GS->LastRun.Stage == 5 && GS->LastRun.Rows.Num() == 1);
		IsOn(TEXT("The victory shows on the title"), EDuckMenuScreen::RunSummary);
		return Shoot(TEXT("03-solo-victory"));
	case 16: return Press(EKeys::Enter);
	case 17:
		IsOn(TEXT("CONTINUE leads to the title"), EDuckMenuScreen::MainMenu);
		return Next(0.6);
	case 18:
	{
		IsOn(TEXT("And it stays closed"), EDuckMenuScreen::MainMenu);
		StartRun();
		PS->SetPlayerName(TEXT("Gilad"));
		PS->SetPartyHost(true);
		const TCHAR* Names[] = { TEXT("Mira"), TEXT("Ash"), TEXT("WWWWWWWWWWWWWWWW") };
		const FName Skins[] = { "Strider_HighNoon", "PyreSeer_Tidecaller", "UmbraBlade" };
		const FDuckRunStats Stats[] = {
			MakeStats(612400.f, 301500.f, 9120.f, 4210.f, 268, 21, 6, 3110, 1, 1, 1),
			MakeStats(388120.f, 92100.f, 18450.f, 2980.f, 341, 12, 9, 3110, 4, 2, 2),
			MakeStats(97310.f, 11200.f, 2210.f, 6120.f, 74, 3, 11, 1840, 0, 3, 0),
		};
		const FName Relics[] = { "EchoArmory", "EmberCore", NAME_None };
		PS->RunStats = MakeStats(702980.f, 214000.f, 7340.f, 9840.f, 325, 17, 8, 3110, 2, 0, 2);
		PS->RelicDamage = { { "HourglassPearl", 141200.f } };
		for (int32 I = 0; I < 3; ++I)
		{
			auto* Mate = World->SpawnActor<ADuckPlayerState>();
			Mate->SetPlayerName(Names[I]);
			Mate->SetPlayerId(9000 + I);
			Mate->SelectCharacterClass(Registry->GetClassByIndex(I + 1));
			Mate->SetSkin(Skins[I]);
			Mate->RunStats = Stats[I];
			if (!Relics[I].IsNone()) Mate->RelicDamage.Add(Relics[I], Stats[I].DamageDealt * 0.24f);
			State->Mates.Add(Mate);
		}
		// Joined and never picked a champion: not part of the story.
		auto* Late = World->SpawnActor<ADuckPlayerState>();
		Late->SetPlayerId(9100);
		Late->SetChoosingChampion(true);
		State->Mates.Add(Late);

		State->Mates[2]->SetPlayerName(TEXT("Wrenna"));
		Mode->RecordLeaver(State->Mates[2].Get());
		// Their state lingers for a moment after the connection ends.
		View.bHost = true;
		HUD->PartyPreview = View;
		GS->RunElapsedSeconds = 2210.f;
		GS->StageIndex = 4;
		Down();
		const auto& Rows = GS->LastRun.Rows;
		if (!Test->TestEqual(TEXT("Everyone who played has one row"), Rows.Num(), 4)) return true;
		Test->TestTrue(TEXT("Most damage comes first"), Rows[0].Name == TEXT("Gilad") && Rows[1].Name == TEXT("Mira") && Rows[2].Name == TEXT("Ash"));
		Test->TestTrue(TEXT("The leaver keeps their numbers"), Rows[3].bLeft && Rows[3].Name == TEXT("Wrenna") && Rows[3].Stats.Kills == 74);
		Test->TestTrue(TEXT("Nobody else is marked as gone"), !Rows[0].bLeft && !Rows[1].bLeft && !Rows[2].bLeft);
		Test->TestTrue(TEXT("The worn skin comes along"), Rows[1].SkinId == FName("Strider_HighNoon"));
		return Next(3.0);
	}
	case 19:
		IsOn(TEXT("The party's summary opens"), EDuckMenuScreen::RunSummary);
		return Shoot(TEXT("04-party-host"));
	case 20:
		View.bHost = false;
		HUD->PartyPreview = View;
		return Shoot(TEXT("05-party-guest"), 0.5);
	case 21:
		// What a guest's HIDE does
		PC->ActivateSummaryAction(EDuckSummaryAction::Close);
		return Next(2.6);
	case 22:
		IsOn(TEXT("A guest's summary stays hidden"), EDuckMenuScreen::None);
		Test->TestTrue(TEXT("Guests can only look away or leave"),
			ADuckPlayerController::GetSummaryActions(false, true, false) == TArray<EDuckSummaryAction>{ EDuckSummaryAction::Close, EDuckSummaryAction::LeaveParty });
		HUD->PartyPreview.Reset();
		Mode->RestartRun();
		Mode->ThreatDirector->SetDirectorPaused(true);
		// Six lines: a full party after two others left
		for (int32 I = 0; I < 2; ++I)
		{
			auto* Mate = State->Mates[I].Get();
			Mate->RunStats = MakeStats(21000.f * (I + 1), 0.f, 900.f, 400.f, 30, 1, 2, 300, 0, 0, 0);
			Mode->RecordLeaver(Mate);
			Mate->SetPlayerId(9200 + I);
			Mate->RunStats = MakeStats(12345678.f * (I + 1), 2400000.f, 99000.f, 84000.f, 1240, 160, 40, 45100, 3, 2, 5);
			Mate->RelicDamage = { { "GlacialHeart", 4400000.f } };
		}
		State->Mates[2]->RunStats = MakeStats(98000.f, 0.f, 900.f, 400.f, 30, 1, 2, 300, 0, 0, 0);
		PS->RunStats = MakeStats(402980.f, 214000.f, 7340.f, 9840.f, 325, 17, 8, 3110, 2, 0, 2);
		View.bHost = true;
		HUD->PartyPreview = View;
		Down();
		Test->TestEqual(TEXT("Four players and two leavers fit"), GS->LastRun.Rows.Num(), 6);
		return Next(3.0);
	case 23:
		return Shoot(TEXT("06-party-six"));
	case 24: return Press(EKeys::E);
	case 25: return Shoot(TEXT("07-party-details"), 0.5);
	case 26:
		HUD->PartyPreview.Reset();
		return Press(EKeys::Home, 1.2);
	case 27:
		Test->TestTrue(TEXT("Home works from the summary"), GS->StagePhase == EDuckStagePhase::MainMenu);
		IsOn(TEXT("And closes it"), EDuckMenuScreen::MainMenu);
		for (const auto& Mate : State->Mates) if (Mate.IsValid()) Mate->Destroy();
		PC->SelectedMenuClassIndex = 0;
		PC->OpenCharacterSelect();
		return Next(0.5);
	case 28:
		Test->TestTrue(TEXT("The sandbox opens"), Mode->StartSandbox(0));
		State->Serial = GS->LastRun.Serial;
		Down();
		return Next(3.2);
	case 29:
		Test->TestEqual(TEXT("The sandbox never has a summary"), GS->LastRun.Serial, State->Serial);
		IsOn(TEXT("And never shows one"), EDuckMenuScreen::None);
		Mode->ReturnToMainMenu();
		return Next(0.5);
	default:
		IsOn(TEXT("The test ends on the title"), EDuckMenuScreen::MainMenu);
		return true;
	}
}

bool FDuckRunSummaryTest::RunTest(const FString& Parameters)
{
	TSharedRef<FRunSummaryState> State = MakeShared<FRunSummaryState>();
	FVector2D Size(1280.f, 720.f);
	if (GEngine && GEngine->GameViewport) GEngine->GameViewport->GetViewportSize(Size);
	State->Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("DuckQA/run-summary/%dx%d"), int32(Size.X), int32(Size.Y)));
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	ADD_LATENT_AUTOMATION_COMMAND(FDuckRunSummaryStep(this, State));
	return true;
}

#endif
