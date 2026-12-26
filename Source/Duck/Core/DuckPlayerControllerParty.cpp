#include "Core/DuckPlayerController.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlaytestSettings.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSessionSubsystem.h"
#include "Camera/CameraActor.h"
#include "Engine/NetDriver.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "InputKeyEventArgs.h"
#include "Sound/SoundBase.h"

namespace
{
	enum EPartyRow { RowHost, RowName, RowAddress, RowJoin, RowRefresh, RowBack };
}

// ---------------------------------------------------------------- State

bool ADuckPlayerController::IsInParty() const
{
	// Net mode already reads as client while a join is pending, so ask for a live connection.
	return GetWorld() && GetWorld()->GetNetDriver() != nullptr;
}

bool ADuckPlayerController::IsPartyHost() const
{
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	return IsInParty() && PS && PS->IsPartyHost();
}

bool ADuckPlayerController::IsInLobby() const
{
	const auto* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	return IsInParty() && GS && GS->StagePhase == EDuckStagePhase::MainMenu;
}

bool ADuckPlayerController::IsChoosingChampion() const
{
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	return IsInParty() && PS && PS->IsChoosingChampion();
}

bool ADuckPlayerController::IsLocalReady() const
{
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	return PS && PS->IsReady();
}

bool ADuckPlayerController::CanStartRun() const
{
	if (!IsPartyHost() || !IsInLobby()) return false;
	for (const APlayerState* Member : GetWorld()->GetGameState()->PlayerArray)
	{
		const auto* PS = Cast<ADuckPlayerState>(Member);
		if (PS && !PS->IsPartyHost() && !PS->IsReady()) return false;
	}
	return true;
}

bool ADuckPlayerController::MayCommandRun() const
{
	// Runs on the server, where only the host's controller is local.
	return !IsInParty() || IsLocalController();
}

bool ADuckPlayerController::MayChooseDifficulty() const
{
	const auto* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	return GS && GS->StagePhase == EDuckStagePhase::MainMenu && (!IsInParty() || IsPartyHost());
}

void ADuckPlayerController::ServerSetDifficulty_Implementation(EDuckDifficulty NewDifficulty)
{
	if (!MayCommandRun() || !MayChooseDifficulty() || NewDifficulty > EDuckDifficulty::Hard) return;
	auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	GS->Difficulty = NewDifficulty;
	GS->ForceNetUpdate();
}

void ADuckPlayerController::ChooseDifficulty(EDuckDifficulty NewDifficulty)
{
	if (!MayChooseDifficulty() || NewDifficulty == GetWorld()->GetGameState<ADuckGameState>()->Difficulty) return;
	ServerSetDifficulty(NewDifficulty);
	OptionDifficulty = NewDifficulty;
	if (!UDuckProfileSubsystem::IsAutomatedRun()) SaveOptions();
	if (USoundBase* ClickSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")))
	{
		UDuckMusicSubsystem::PlayScaledSfx2D(this, ClickSfx, 0.50f, 0.90f + int32(NewDifficulty) * 0.12f);
	}
}

void ADuckPlayerController::ApplySavedDifficulty()
{
	// Tests and editor playtests start on Normal, whatever was picked last.
	if (HasAuthority() && !UDuckProfileSubsystem::IsAutomatedRun() && !UDuckPlaytestSettings::GetActive()) ServerSetDifficulty(OptionDifficulty);
}

// ---------------------------------------------------------------- Menu actions

void ADuckPlayerController::OpenMultiplayer()
{
	if (IsInParty()) return;
	CancelRebind();
	ClearSoloPause();
	LeaveShowcase();
	ActiveMenuScreen = EDuckMenuScreen::Multiplayer;
	FocusedMultiplayerRow = RowHost;
	ActiveTextField = EDuckTextField::None;
	NextGameSearch = 0.;
	ApplyMenuInputMode(true);
	EnsureMenuCamera();
	if (MenuCameraActor) SetViewTarget(MenuCameraActor);
	if (const auto* Session = UDuckSessionSubsystem::Get(this); Session && TypedJoinAddress.IsEmpty()) TypedJoinAddress = Session->GetLastAddress();
}

void ADuckPlayerController::HostGame()
{
	if (auto* Session = UDuckSessionSubsystem::Get(this); Session && !IsInParty()) Session->HostGame();
}

void ADuckPlayerController::JoinFoundGame(int32 Index)
{
	auto* Session = UDuckSessionSubsystem::Get(this);
	if (!Session || !Session->GetFoundGames().IsValidIndex(Index)) return;
	const FDuckFoundGame Game = Session->GetFoundGames()[Index];
	if (Game.IsFull()) Session->SetNotice(TEXT("This party is full."));
	else Session->JoinAddress(Game.Address);
}

void ADuckPlayerController::JoinTypedAddress()
{
	if (auto* Session = UDuckSessionSubsystem::Get(this)) Session->JoinAddress(TypedJoinAddress);
}

void ADuckPlayerController::LeaveParty()
{
	if (auto* Session = UDuckSessionSubsystem::Get(this); Session && IsInParty()) Session->LeaveGame();
}

void ADuckPlayerController::ToggleReady()
{
	if (IsInLobby() && !IsPartyHost()) ServerSetReady(!IsLocalReady());
}

void ADuckPlayerController::ConfirmChampion()
{
	if (!IsInParty()) EmbarkSelectedClass();
	else if (IsChoosingChampion()) ServerConfirmLateJoin();
	else if (IsPartyHost())
	{
		if (CanStartRun()) EmbarkSelectedClass();
	}
	else ToggleReady();
}

void ADuckPlayerController::ServerSetReady_Implementation(bool bNewReady)
{
	if (auto* PS = GetPlayerState<ADuckPlayerState>(); PS && IsInLobby()) PS->SetReady(bNewReady);
}

void ADuckPlayerController::ServerConfirmLateJoin_Implementation()
{
	if (auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>()) Mode->SpawnLateJoiner(this);
}

void ADuckPlayerController::PawnLeavingGame()
{
	if (auto* Hero = Cast<ADuckPlayerCharacter>(GetPawn())) Hero->RemoveReviveTotem();
	Super::PawnLeavingGame();
}

void ADuckPlayerController::ClientReturnToMainMenuWithTextReason_Implementation(const FText& ReturnReason)
{
	if (auto* Session = UDuckSessionSubsystem::Get(this)) Session->OnPartyClosed(ReturnReason.ToString());
}

void ADuckPlayerController::ActivateMultiplayerRow(int32 Row)
{
	auto* Session = UDuckSessionSubsystem::Get(this);
	if (!Session || Session->IsBusy()) return;
	FocusedMultiplayerRow = Row;
	switch (Row)
	{
	case RowHost: HostGame(); break;
	case RowName: BeginTextEdit(EDuckTextField::PlayerName); break;
	case RowAddress: BeginTextEdit(EDuckTextField::JoinAddress); break;
	case RowJoin: JoinTypedAddress(); break;
	case RowRefresh: Session->RefreshGames(); break;
	case RowBack:
		Session->ClearNotice();
		OpenMainMenu();
		break;
	default: JoinFoundGame(Row - FirstFoundGameRow); break;
	}
}

void ADuckPlayerController::HandleMultiplayerNavigation()
{
	auto* Session = UDuckSessionSubsystem::Get(this);
	if (!Session) return;
	auto Pressed = [this](std::initializer_list<FKey> Keys)
	{
		for (const FKey& Key : Keys) if (WasInputKeyJustPressed(Key)) return true;
		return false;
	};
	const bool bBack = Pressed({ EKeys::Escape, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right });
	if (Session->IsBusy())
	{
		if (bBack) Session->CancelJoin();
		return;
	}
	// GAMES NEARBY refreshes itself while the screen is open.
	if (FPlatformTime::Seconds() >= NextGameSearch)
	{
		NextGameSearch = FPlatformTime::Seconds() + 3.;
		Session->RefreshGames();
	}

	const int32 Games = Session->GetFoundGames().Num();
	FocusedMultiplayerRow = FMath::Clamp(FocusedMultiplayerRow, 0, FirstFoundGameRow + Games - 1);
	if (bBack) { ActivateMultiplayerRow(RowBack); return; }
	if (Pressed({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom })) { ActivateMultiplayerRow(FocusedMultiplayerRow); return; }

	// Follow the screen: name, host and address run down the left, the game list down the right.
	const bool bInGames = FocusedMultiplayerRow >= FirstFoundGameRow || FocusedMultiplayerRow == RowRefresh;
	static constexpr int32 LeftColumn[] = { RowName, RowHost, RowAddress, RowJoin, RowBack };
	const int32 Step = Pressed({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }) ? 1
		: Pressed({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }) ? -1 : 0;
	if (Step && bInGames)
	{
		const int32 Slot = FocusedMultiplayerRow == RowRefresh ? 0 : FocusedMultiplayerRow - FirstFoundGameRow + 1;
		const int32 Next = Slot + Step;
		FocusedMultiplayerRow = Next <= 0 ? RowRefresh : Next > Games ? RowBack : FirstFoundGameRow + Next - 1;
	}
	else if (Step)
	{
		const int32 Slot = MakeArrayView(LeftColumn).Find(FocusedMultiplayerRow);
		FocusedMultiplayerRow = LeftColumn[(Slot + Step + UE_ARRAY_COUNT(LeftColumn)) % UE_ARRAY_COUNT(LeftColumn)];
	}
	else if (Pressed({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right }))
	{
		if (FocusedMultiplayerRow == RowAddress) FocusedMultiplayerRow = RowJoin;
		else if (!bInGames) FocusedMultiplayerRow = Games ? FirstFoundGameRow : int32(RowRefresh);
	}
	else if (Pressed({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left }))
	{
		if (FocusedMultiplayerRow == RowJoin) FocusedMultiplayerRow = RowAddress;
		else if (bInGames) FocusedMultiplayerRow = RowHost;
	}
}

// ---------------------------------------------------------------- Text entry

FString ADuckPlayerController::GetTextField(EDuckTextField Field) const
{
	if (Field != EDuckTextField::None && Field == ActiveTextField) return TextEditBuffer;
	if (Field == EDuckTextField::JoinAddress) return TypedJoinAddress;
	const auto* Session = UDuckSessionSubsystem::Get(this);
	return Field == EDuckTextField::PlayerName && Session ? Session->GetPlayerName() : FString();
}

void ADuckPlayerController::BeginTextEdit(EDuckTextField Field)
{
	TextEditBuffer = GetTextField(Field);
	ActiveTextField = Field;
}

void ADuckPlayerController::EndTextEdit(bool bCommit)
{
	const EDuckTextField Field = ActiveTextField;
	ActiveTextField = EDuckTextField::None;
	if (!bCommit) return;
	if (Field == EDuckTextField::JoinAddress) TypedJoinAddress = TextEditBuffer.TrimStartAndEnd();
	else if (Field == EDuckTextField::PlayerName)
	{
		if (auto* Session = UDuckSessionSubsystem::Get(this)) Session->SetPlayerName(TextEditBuffer);
	}
}

bool ADuckPlayerController::HandleTextFieldChar(TCHAR Typed)
{
	if (ActiveTextField == EDuckTextField::None) return false;
	const bool bAddress = ActiveTextField == EDuckTextField::JoinAddress;
	const bool bAllowed = bAddress
		? Typed < 128 && (FChar::IsAlnum(Typed) || Typed == TEXT('.') || Typed == TEXT(':') || Typed == TEXT('-'))
		: FChar::IsPrint(Typed) && !FChar::IsControl(Typed) && Typed != TEXT('|');
	if (bAllowed && TextEditBuffer.Len() < (bAddress ? 64 : 16)) TextEditBuffer.AppendChar(Typed);
	return true;
}

bool ADuckPlayerController::HandleTextFieldKey(const FInputKeyEventArgs& Params)
{
	const FKey& Key = Params.Key;
	if (ActiveTextField == EDuckTextField::None || Key.IsMouseButton() || Key.IsModifierKey() || Key.IsAxis1D() || Key.IsAxis2D()) return false;
	if (Key.IsGamepadKey())
	{
		if (Params.Event == IE_Pressed) EndTextEdit(true);
		return true;
	}
	if (Params.Event != IE_Pressed && Params.Event != IE_Repeat) return true;

	const FModifierKeysState Modifiers = FSlateApplication::Get().GetModifierKeys();
	const bool bAddress = ActiveTextField == EDuckTextField::JoinAddress;

	if (Key == EKeys::Enter)
	{
		EndTextEdit(true);
		if (bAddress) JoinTypedAddress();
	}
	else if (Key == EKeys::Tab) EndTextEdit(true);
	else if (Key == EKeys::Escape) EndTextEdit(false);
	else if (Key == EKeys::Delete || (Key == EKeys::BackSpace && Modifiers.IsControlDown())) TextEditBuffer.Reset();
	else if (Key == EKeys::BackSpace) TextEditBuffer.LeftChopInline(1, EAllowShrinking::No);
	else if (Key == EKeys::V && (Modifiers.IsControlDown() || Modifiers.IsCommandDown()))
	{
		FString Pasted;
		FPlatformApplicationMisc::ClipboardPaste(Pasted);
		if (bAddress) TextEditBuffer.Reset();	// A pasted address replaces the old one
		for (const TCHAR C : Pasted.TrimStartAndEnd().Left(64)) HandleTextFieldChar(C);
	}
	return true;
}

// ---------------------------------------------------------------- Party upkeep

void ADuckPlayerController::TickParty()
{
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!IsInParty() || !PS || !GS) return;

	// Replication and RPCs can arrive in any order while joining. Settle on the right screen.
	const bool bOptions = ActiveMenuScreen == EDuckMenuScreen::Options;
	if ((GS->StagePhase == EDuckStagePhase::MainMenu || PS->IsChoosingChampion()) && !bOptions && ActiveMenuScreen != EDuckMenuScreen::CharacterSelect &&
		ActiveMenuScreen != EDuckMenuScreen::RunSummary)
	{
		OpenCharacterSelect();
	}
	else if (GS->StagePhase != EDuckStagePhase::MainMenu && !PS->IsChoosingChampion() && ActiveMenuScreen == EDuckMenuScreen::CharacterSelect && GetPawn())
	{
		CloseMenusToGameplay();
	}

	const bool bWatch = PS->IsDowned() && GetPawn() && ActiveMenuScreen != EDuckMenuScreen::CharacterSelect && GS->StagePhase != EDuckStagePhase::TeamWipe;
	if (!bWatch)
	{
		if (SpectateTarget.IsValid() || bSpectating)
		{
			SpectateTarget.Reset();
			bSpectating = false;
			ServerWatch(nullptr);
			if (GetPawn() && ActiveMenuScreen != EDuckMenuScreen::CharacterSelect) SetViewTargetWithBlend(GetPawn(), 0.35f, VTBlend_Cubic);
		}
		return;
	}
	if (!SpectateTarget.IsValid() || SpectateTarget->IsDead())
	{
		CycleSpectateTarget(1);
	}
	else if (ActiveMenuScreen == EDuckMenuScreen::None)
	{
		if (WasInputKeyJustPressed(GetBoundKey(EDuckBindableAction::Primary)) || WasInputKeyJustPressed(EKeys::Gamepad_RightTrigger)) CycleSpectateTarget(1);
		else if (WasInputKeyJustPressed(GetBoundKey(EDuckBindableAction::Secondary)) || WasInputKeyJustPressed(EKeys::Gamepad_LeftTrigger)) CycleSpectateTarget(-1);
	}
	if (SpectateTarget.IsValid() && GetViewTarget() != SpectateTarget.Get()) SetViewTarget(SpectateTarget.Get());
}

void ADuckPlayerController::CycleSpectateTarget(int32 Step)
{
	TArray<ADuckPlayerCharacter*> Living;
	for (const APlayerState* Member : GetWorld()->GetGameState()->PlayerArray)
	{
		auto* Hero = Member ? Cast<ADuckPlayerCharacter>(Member->GetPawn()) : nullptr;
		if (Hero && Hero != GetPawn() && !Hero->IsDead()) Living.Add(Hero);
	}
	if (Living.IsEmpty())
	{
		SpectateTarget.Reset();
		return;
	}
	const int32 Current = Living.Find(SpectateTarget.Get());
	auto* Next = Living[Current == INDEX_NONE ? 0 : (Current + Step + Living.Num()) % Living.Num()];
	if (Next == SpectateTarget.Get()) return;
	SpectateTarget = Next;
	bSpectating = true;
	SetViewTarget(Next);
	ServerWatch(Next);
}

void ADuckPlayerController::ServerWatch_Implementation(ADuckPlayerCharacter* Hero)
{
	// The server replicates the area around the view target, so it has to follow the camera.
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	AActor* Target = Hero && PS && PS->IsDowned() && !Hero->IsDead() ? static_cast<AActor*>(Hero) : GetPawn();
	if (Target && !IsLocalController() && PlayerCameraManager) PlayerCameraManager->SetViewTarget(Target);
}
