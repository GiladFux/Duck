// Everything about the end of a run that is not drawing: counting, the server's snapshot, and when each player's screen opens and closes.
#include "Core/DuckRunSummary.h"
#include "Boss/DuckBossCharacter.h"
#include "Camera/CameraActor.h"
#include "Character/DuckCharacterClassData.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckSkins.h"
#include "Enemies/DuckEnemyData.h"
#include "EngineUtils.h"

// ---------------------------------------------------------------- Counting

void ADuckPlayerState::RecordDamage(const AActor* Target, float Lost, FName Relic)
{
	const auto* Enemy = Cast<ADuckEnemyCharacter>(Target);
	if (Lost <= 0.f || !Enemy || Enemy->IsIllusion()) return;
	RunStats.DamageDealt += Lost;
	RunStats.BiggestHit = FMath::Max(RunStats.BiggestHit, Lost);
	if (Enemy->IsBoss()) RunStats.BossDamage += Lost;
	if (!Relic.IsNone()) RelicDamage.FindOrAdd(Relic) += Lost;
}

// ---------------------------------------------------------------- Server snapshot

namespace
{
	constexpr int32 MaxSummaryRows = 6;		// A full party and two who left

	FDuckRunSummaryRow MakeRow(const ADuckPlayerState& Player)
	{
		FDuckRunSummaryRow Row;
		Row.PlayerId = Player.GetPlayerId();
		Row.Name = Player.GetPlayerName();
		if (const auto* Class = Player.GetSelectedClass()) Row.ClassId = Class->ClassId;
		if (const FDuckSkinDef* Skin = Player.GetSkin()) Row.SkinId = Skin->SkinId;
		Row.Level = Player.GetRunLevel();
		Row.Stats = Player.RunStats;
		for (const auto& [Relic, Damage] : Player.RelicDamage)
		{
			if (Damage <= Row.BestRelicDamage) continue;
			Row.BestRelic = Relic;
			Row.BestRelicDamage = Damage;
		}
		return Row;
	}
}

void ADuckGameMode::NoteBlow(const AActor* Killer)
{
	const auto* Enemy = Cast<ADuckEnemyCharacter>(Killer);
	const auto* GS = GetGameState<ADuckGameState>();
	LastBlow = !Enemy || !GS ? FString()
		: Enemy->IsA<ADuckBossCharacter>() ? ADuckBossCharacter::GetStageBossTitle(GS->StageIndex)
		: Enemy->EnemyData ? Enemy->EnemyData->DisplayName.ToString() : FString();
}

void ADuckGameMode::RecordLeaver(const ADuckPlayerState* Leaving)
{
	const auto* GS = GetGameState<ADuckGameState>();
	if (!Leaving || !GS || bSandbox || !IsRunInProgress() || GS->StagePhase == EDuckStagePhase::TeamWipe || Leaving->IsChoosingChampion()) return;
	const FDuckRunStats& Did = Leaving->RunStats;
	if (Did.DamageDealt <= 0.f && Did.Kills + Did.Revives + Did.Chests + Did.Events == 0) return;
	Leavers.Add_GetRef(MakeRow(*Leaving)).bLeft = true;
}

void ADuckGameMode::FinishRun(bool bVictory)
{
	auto* GS = GetGameState<ADuckGameState>();
	if (!GS || bSandbox) return;
	FDuckRunSummary Run;
	Run.Serial = GS->LastRun.Serial + 1;
	Run.bVictory = bVictory;
	Run.Stage = GS->StageIndex;
	Run.Difficulty = GS->Difficulty;
	Run.Seconds = GS->RunElapsedSeconds;
	if (!bVictory) Run.EndedBy = LastBlow;

	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It) It->CountFeat(EDuckFeat::RunsFinished);

	auto ByDamage = [](const FDuckRunSummaryRow& A, const FDuckRunSummaryRow& B) { return A.Stats.DamageDealt > B.Stats.DamageDealt; };
	for (const APlayerState* Member : GS->PlayerArray)
	{
		const auto* Player = Cast<ADuckPlayerState>(Member);
		if (!Player || Player->IsInactive() || Player->IsOnlyASpectator() || Player->IsChoosingChampion()) continue;
		// The state of someone who just left can outlive their connection for a moment.
		if (Leavers.ContainsByPredicate([Player](const FDuckRunSummaryRow& Row) { return Row.PlayerId == Player->GetPlayerId(); })) continue;
		Run.Rows.Add(MakeRow(*Player));
	}
	// Everyone still here gets a row. Leavers share what room is left.
	Leavers.StableSort(ByDamage);
	for (const FDuckRunSummaryRow& Row : Leavers) if (Run.Rows.Num() < MaxSummaryRows) Run.Rows.Add(Row);
	Run.Rows.StableSort(ByDamage);
	GS->LastRun = MoveTemp(Run);
	GS->ForceNetUpdate();
}

void ADuckGameMode::ClearRunSummary()
{
	Leavers.Reset();
	LastBlow.Reset();
	if (auto* GS = GetGameState<ADuckGameState>())
	{
		const int32 Serial = GS->LastRun.Serial;
		GS->LastRun = FDuckRunSummary();
		GS->LastRun.Serial = Serial;
	}
}

// ---------------------------------------------------------------- Each player's screen

TArray<EDuckSummaryAction> ADuckPlayerController::GetSummaryActions(bool bVictory, bool bParty, bool bHost)
{
	if (bVictory) return { EDuckSummaryAction::Close };
	if (bParty && !bHost) return { EDuckSummaryAction::Close, EDuckSummaryAction::LeaveParty };
	return { EDuckSummaryAction::RiseAgain, EDuckSummaryAction::MainMenu };
}

bool ADuckPlayerController::IsSummaryCurrent() const
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	if (!GS || !PS || PS->IsChoosingChampion()) return false;
	const FDuckRunSummary& Run = GS->LastRun;
	return Run.Serial != SummaryClosed && GS->StagePhase == (Run.bVictory ? EDuckStagePhase::MainMenu : EDuckStagePhase::TeamWipe) &&
		// Someone who joined after the run has nothing to look back on.
		Run.Rows.ContainsByPredicate([PS](const FDuckRunSummaryRow& Row) { return Row.PlayerId == PS->GetPlayerId() && !Row.bLeft; });
}

void ADuckPlayerController::TickRunSummary()
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;
	const double Now = FPlatformTime::Seconds();
	const bool bWiped = GS->StagePhase == EDuckStagePhase::TeamWipe;
	if (!bWiped) WipeSeenAt = 0.;
	else if (WipeSeenAt == 0.) WipeSeenAt = Now;

	const bool bCurrent = IsSummaryCurrent();
	if (ActiveMenuScreen == EDuckMenuScreen::RunSummary)
	{
		// The host moved on, by whatever route.
		if (!bCurrent) CloseRunSummary();
		return;
	}
	if (!bCurrent) return;
	// Leave the moment of defeat alone for a bit, and never replace a screen the player opened.
	const EDuckMenuScreen Under = bWiped ? EDuckMenuScreen::None : IsInParty() ? EDuckMenuScreen::CharacterSelect : EDuckMenuScreen::MainMenu;
	if (ActiveMenuScreen != Under || (bWiped && Now - WipeSeenAt < 2.)) return;

	CancelRebind();
	ClearSoloPause();
	LeaveShowcase();
	ActiveMenuScreen = EDuckMenuScreen::RunSummary;
	SummaryFocus = 0;
	SummaryOpenedAt = Now;
	ApplyMenuInputMode(true);
	if (!bWiped)
	{
		EnsureMenuCamera();
		if (MenuCameraActor) SetViewTarget(MenuCameraActor);
	}
}

void ADuckPlayerController::CloseRunSummary()
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (GS && GS->StagePhase == EDuckStagePhase::MainMenu) OpenMainMenu();
	else CloseMenusToGameplay();
}

void ADuckPlayerController::ActivateSummaryAction(EDuckSummaryAction Action)
{
	switch (Action)
	{
	case EDuckSummaryAction::RiseAgain: ServerRestartRun(); break;
	case EDuckSummaryAction::MainMenu: ServerReturnToMainMenu(); break;
	case EDuckSummaryAction::LeaveParty: LeaveParty(); break;
	case EDuckSummaryAction::Close:
		if (const auto* GS = GetWorld()->GetGameState<ADuckGameState>()) SummaryClosed = GS->LastRun.Serial;
		CloseRunSummary();
		break;
	}
}

void ADuckPlayerController::HandleSummaryNavigation()
{
	auto Pressed = [this](std::initializer_list<FKey> Keys)
	{
		for (const FKey& Key : Keys) if (WasInputKeyJustPressed(Key)) return true;
		return false;
	};
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const auto Actions = GetSummaryActions(GS && GS->LastRun.bVictory, IsInParty(), IsPartyHost());
	if (Actions.Contains(EDuckSummaryAction::RiseAgain))
	{
		if (Pressed({ EKeys::F6 })) { ActivateSummaryAction(EDuckSummaryAction::RiseAgain); return; }
		if (Pressed({ EKeys::Home })) { ActivateSummaryAction(EDuckSummaryAction::MainMenu); return; }
	}
	// Buttons mashed during the last fight must not pick anything.
	if (FPlatformTime::Seconds() - SummaryOpenedAt < 0.6) return;

	SummaryFocus = FMath::Clamp(SummaryFocus, 0, Actions.Num() - 1);
	if (Pressed({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom })) ActivateSummaryAction(Actions[SummaryFocus]);
	else if (Pressed({ EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_Special_Right }))
	{
		// Whoever decides for the party gets the options instead, and comes back here from them.
		if (Actions.Contains(EDuckSummaryAction::Close)) ActivateSummaryAction(EDuckSummaryAction::Close);
		else OpenOptionsFromMenu(EDuckMenuScreen::None);
	}
	else if (Pressed({ EKeys::Right, EKeys::D, EKeys::Tab, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right })) SummaryFocus = (SummaryFocus + 1) % Actions.Num();
	else if (Pressed({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left })) SummaryFocus = (SummaryFocus + Actions.Num() - 1) % Actions.Num();
}
