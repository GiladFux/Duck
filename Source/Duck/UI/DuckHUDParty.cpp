// Host/join screen, party lobby and in-run party HUD. Draws from FDuckPartyView and calls the controller; no rules live here.
#include "UI/DuckHUD.h"
#include "UI/DuckHUDMenuSpace.h"
#include "Boss/DuckBossCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckGameState.h"
#include "Core/DuckParty.h"
#include "Core/DuckProgression.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckSessionSubsystem.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"
#include "GAS/DuckAttributeSet.h"
#include "World/DuckReviveTotem.h"

using namespace DuckHudHelpers;

namespace DuckPartyHud
{
	static FLinearColor SlotColor(int32 Slot)
	{
		// Red is left out: it always means a teammate is down.
		static const FLinearColor Colors[] = {
			SRGB(240, 182, 92), SRGB(112, 196, 240), SRGB(128, 220, 158), SRGB(202, 158, 248)
		};
		return Colors[FMath::Max(0, Slot) % UE_ARRAY_COUNT(Colors)];
	}

	static FLinearColor DownedRed() { return SRGB(255, 104, 88); }

	/** Leaves the champion clear on a 720p-unit screen */
	static float LobbyRosterWidth(float PanelX) { return FMath::Clamp(PanelX * 0.26f, 172.f, 236.f); }

	static FString JoinNames(const TArray<FString>& Names)
	{
		if (Names.Num() == 0) return FString();
		if (Names.Num() == 1) return Names[0];
		if (Names.Num() > 2) return FString::Printf(TEXT("%d players"), Names.Num());
		return Names[0] + TEXT(" and ") + Names[1];
	}
}

using namespace DuckPartyHud;

FString ADuckHUD::CleanPlayerName(const FString& Raw)
{
	FString Out;
	for (const TCHAR C : Raw)
	{
		if (Out.Len() >= 16) break;
		if (C >= 32 && C != 127) Out.AppendChar(C);
	}
	Out.TrimStartAndEndInline();
	return Out.IsEmpty() ? FString(TEXT("Player")) : Out;
}

void ADuckHUD::RefreshPartyView(ADuckPlayerController* PC)
{
	MarkerRects.Reset();
	PartyFramesRect = RiftCardRect = FBox2D(ForceInit);
	PartyView = FDuckPartyView();
	if (!PC) return;

#if WITH_DEV_AUTOMATION_TESTS
	if (PartyPreview.IsSet())
	{
		PartyView = PartyPreview.GetValue();
	}
	else
#endif
	{
		PartyView.bInParty = PC->IsInParty();
		PartyView.bHost = PartyView.bInParty && PC->IsPartyHost();
		PartyView.bInLobby = PC->IsInLobby();
		PartyView.bChoosingChampion = PartyView.bInParty && PC->IsChoosingChampion();
		PartyView.bReady = PC->IsLocalReady();
		PartyView.bCanStart = PC->CanStartRun();
		PartyView.SpectateTarget = PC->GetSpectateTarget();
		if (const UDuckSessionSubsystem* Session = UDuckSessionSubsystem::Get(PC); Session && PC->ActiveMenuScreen != EDuckMenuScreen::None)
		{
			PartyView.Connection = Session->GetConnection();
			PartyView.Notice = Session->GetNotice();
			PartyView.Target = Session->GetLastAddress();
			if (PartyView.bHost) PartyView.InviteAddresses = Session->GetInviteAddresses();
			if (PC->ActiveMenuScreen == EDuckMenuScreen::Multiplayer)
			{
				PartyView.bSearching = Session->IsSearching();
				PartyView.Games = Session->GetFoundGames();
				PartyView.NameText = PC->GetTextField(EDuckTextField::PlayerName);
				PartyView.AddressText = PC->GetTextField(EDuckTextField::JoinAddress);
				PartyView.ActiveField = PC->ActiveTextField;
			}
		}
	}

	if (!PartyView.bInParty) return;
	if (const AGameStateBase* GS = GetWorld()->GetGameState())
	{
		for (APlayerState* Player : GS->PlayerArray)
		{
			ADuckPlayerState* Member = Cast<ADuckPlayerState>(Player);
			if (Member && !Member->IsInactive() && !Member->IsOnlyASpectator()) PartyView.Members.Add(Member);
		}
	}
	PartyView.Members.StableSort([](const TWeakObjectPtr<ADuckPlayerState>& A, const TWeakObjectPtr<ADuckPlayerState>& B)
	{
		if (A->IsPartyHost() != B->IsPartyHost()) return A->IsPartyHost();
		return A->GetPlayerId() < B->GetPlayerId();
	});
	if (PartyView.Members.Num() > DuckParty::MaxPlayers) PartyView.Members.SetNum(DuckParty::MaxPlayers);

	// Lay these out before anything draws, so the world markers can keep clear of them.
	const float S = GetCombatHudScale();
	if (const int32 Mates = PartyView.Members.Num() - 1; Mates > 0)
	{
		const FVector2D Corner(16.f * S, 16.f * S);
		PartyFramesRect = FBox2D(Corner, Corner + FVector2D(214.f * S, (Mates * 64.f - 8.f) * S));
	}
	if (const ADuckGameState* Run = GetWorld()->GetGameState<ADuckGameState>(); Run && Run->RiftDepartServerTime > Run->GetServerWorldTimeSeconds())
	{
		const FVector2D Corner(Canvas->ClipX * 0.5f - 215.f * S, FMath::Max(Canvas->ClipY * 0.29f, 206.f));
		RiftCardRect = FBox2D(Corner, Corner + FVector2D(430.f * S, 84.f * S));
	}
}

FLinearColor ADuckHUD::GetPlayerColor(const ADuckPlayerState* Player) const
{
	return SlotColor(PartyView.Members.IndexOfByPredicate([Player](const TWeakObjectPtr<ADuckPlayerState>& Member) { return Member.Get() == Player; }));
}

FString ADuckHUD::GetPartyWipePrompt() const
{
	return PartyView.bHost ? TEXT("Press [F6] to try again, or [Home] for the lobby") : TEXT("Waiting for the host");
}

// ============================================================================
// LEAVING
// ============================================================================

bool ADuckHUD::IsLeaveArmed(const ADuckPlayerController* PC) const
{
	return bLeaveArmed && PC && LeaveArmedScreen == PC->ActiveMenuScreen;
}

void ADuckHUD::RequestLeaveParty(ADuckPlayerController* PC)
{
	if (PartyView.bHost && PartyView.Members.Num() > 1 && !IsLeaveArmed(PC))
	{
		bLeaveArmed = true;
		LeaveArmedScreen = PC->ActiveMenuScreen;
		return;
	}
	DisarmLeave();
	PC->LeaveParty();
}

// ============================================================================
// SHARED WINDOW
// ============================================================================

void ADuckHUD::DrawWindow(float X, float Y, float S, float PanelW, float PanelH, float HeadH)
{
	DrawRect(PondShade(0.62f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawMallardBoard(X, Y, PanelW * S, PanelH * S, HeadH * S, BottleLit(), Bottle(0.985f));
}

void ADuckHUD::DrawTitleNotice(float Left, float Top, float Bottom, float Width, float Scale)
{
	if (PartyView.Notice.IsEmpty()) return;
	const FMenuSpace U(*this, 0.f, 0.f, Scale);
	U.Board(Chestnut(0.95f), Left, Top, Width, Bottom - Top);
	const float LineH = (Bottom - Top - 8.f) * 0.5f;
	const bool bTwo = WrapStyledText(PartyView.Notice.Left(120), (Width - 32.f) * Scale, EDuckTextStyle::MenuText, 15.f * Scale / CachedUiScale).Num() > 1;
	U.Paragraph(PartyView.Notice.Left(120), Left + 16.f, (Top + Bottom) * 0.5f - (bTwo ? LineH * 0.5f : 0.f), 15.f, LineH, Width - 32.f, 2, Feather());
}

// ============================================================================
// HOST OR JOIN
// ============================================================================

void ADuckHUD::DrawMultiplayerScreen(ADuckPlayerController* PC)
{
	if (!PC || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	constexpr float PanelW = 1040.f;
	constexpr float PanelH = 660.f;
	constexpr float LeftX = 52.f;
	constexpr float LeftW = 384.f;
	constexpr float RightX = 484.f;
	constexpr float RightW = PanelW - 52.f - RightX;
	const float S = FMath::Min3(Canvas->ClipX / 1100.f, Canvas->ClipY / 720.f, 2.f);
	FMenuSpace U(*this, (Canvas->ClipX - PanelW * S) * 0.5f, (Canvas->ClipY - PanelH * S) * 0.5f, S, PC);
	const float Time = GetWorld()->GetRealTimeSeconds();
	const bool bBusy = PartyView.Connection == EDuckConnection::StartingHost || PartyView.Connection == EDuckConnection::Joining;
	const bool bMouseClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const bool bClick = bMouseClick && !bBusy;
	const FVector2D Mouse(U.MX, U.MY);
	const bool bPointing = U.bMouse && !bBusy && (bClick || Mouse != LastMainMenuMouse);
	LastMainMenuMouse = Mouse;

	DrawWindow(U.X, U.Y, S, PanelW, PanelH, 82.f);
	U.Text(TEXT("Play together"), LeftX, 44.f, 32.f, 700.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);

	int32 Clicked = INDEX_NONE;
	// The pointer only takes focus when it moves, so arrow keys and a gamepad are not fought by a resting mouse.
	auto Row = [&](int32 Index, float X, float Y, float W, float H)
	{
		if (bPointing && U.Over(X, Y, W, H))
		{
			PC->FocusedMultiplayerRow = Index;
			if (bClick) Clicked = Index;
		}
		return PC->FocusedMultiplayerRow == Index;
	};
	auto Button = [&](int32 Index, const TCHAR* Label, float X, float Y, float W, float H, float Size, bool bDim = false)
	{
		const bool bFocus = Row(Index, X, Y, W, H);
		U.Button(Label, X, Y, W, H, Size, false, bFocus, !bDim || bFocus);
	};
	auto Field = [&](int32 Index, EDuckTextField Type, const FString& Value, const TCHAR* Placeholder, const TCHAR* IdleHint, float X, float Y, float W, float H)
	{
		const bool bFocus = Row(Index, X, Y, W, H);
		const bool bEditing = PartyView.ActiveField == Type;
		if (bEditing || bFocus) U.Focus(X, Y, W, H);
		U.Board(bEditing ? PondShade(1.f) : Hollow(), X, Y, W, H);
		const float CY = Y + H * 0.5f;
		const float HintW = bEditing || Value.IsEmpty() ? 0.f : U.Width(IdleHint, 13.f) + 12.f;
		const float Room = W - 30.f - HintW;
		// Keep the end in view, where the caret is.
		FString Shown = Value.Right(64);
		while (Shown.Len() > 1 && U.Width(Shown, 18.f) > Room) Shown.RightChopInline(1);
		U.Text(Shown, X + 14.f, CY, 18.f, Room, Feather());
		if (Value.IsEmpty()) U.Text(Placeholder, X + (bEditing ? 20.f : 14.f), CY, 17.f, W - 30.f, Faded());
		if (bEditing && FMath::Frac(Time * 1.1f) < 0.6f)
		{
			U.Fill(BillLit(), X + 15.f + (Shown.IsEmpty() ? 0.f : U.Width(Shown, 18.f)), CY - 11.f, 2.f, 22.f);
		}
		if (HintW > 0.f) U.Text(IdleHint, X + W - 12.f, CY, 13.f, HintW, bFocus ? BillLit() : Reed(), EDuckTextAlign::Right);
	};

	// --- Left: who you are, then the two ways to play ---
	U.Caption(TEXT("Your name"), LeftX, 112.f, LeftW);
	Field(1, EDuckTextField::PlayerName, PartyView.NameText, TEXT("Enter a name"), TEXT("Change"), LeftX, 128.f, LeftW, 40.f);

	{
		constexpr float Y = 190.f;
		constexpr float H = 124.f;
		const bool bFocus = Row(0, LeftX, Y, LeftW, H);
		if (bFocus) U.Focus(LeftX, Y, LeftW, H);
		U.Board(Bill(), LeftX, Y, LeftW, H, 6.f);
		U.Text(TEXT("Host a game"), LeftX + 24.f, Y + 45.f, 34.f, LeftW - 48.f, Bark(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		U.Text(TEXT("Friends join you, up to 4 players"), LeftX + 24.f, Y + 86.f, 17.f, LeftW - 48.f, Bark());
	}

	U.Caption(TEXT("Join by address"), LeftX, 346.f, LeftW);
	Field(2, EDuckTextField::JoinAddress, PartyView.AddressText, TEXT("192.168.1.20:7777"), TEXT(""), LeftX, 362.f, LeftW - 116.f, 44.f);
	Button(3, TEXT("Join"), LeftX + LeftW - 104.f, 362.f, 104.f, 44.f, 19.f, PartyView.AddressText.IsEmpty());
	U.Text(PartyView.ActiveField == EDuckTextField::JoinAddress ? TEXT("Ctrl+V to paste, Enter to join") : TEXT("The host's lobby shows the address to type or paste"),
		LeftX, 426.f, 14.f, LeftW, Reed());

	// --- Right: games on this network ---
	U.Caption(TEXT("Games nearby"), RightX, 112.f, 220.f);
	if (PartyView.bSearching)
	{
		U.Text(TEXT("Searching"), RightX + RightW - 178.f, 112.f, 14.f, 120.f, Reed(), EDuckTextAlign::Right);
		U.Pulse(RightX + RightW - 148.f, 112.f, Time, 4.f);
	}
	Button(4, TEXT("Refresh"), RightX + RightW - 112.f, 97.f, 112.f, 30.f, 14.f);

	constexpr float ListY = 138.f;
	constexpr float RowH = 60.f;
	constexpr float RowPitch = 68.f;
	constexpr int32 Visible = 5;
	const int32 Count = PartyView.Games.Num();
	const int32 First = ADuckPlayerController::FirstFoundGameRow;
	const int32 FocusedGame = PC->FocusedMultiplayerRow - First;
	const int32 MaxOffset = FMath::Max(0, Count - Visible);
	if (FocusedGame >= 0 && FocusedGame < Count) GameListOffset = FMath::Clamp(GameListOffset, FocusedGame - Visible + 1, FocusedGame);
	if (!bBusy && U.Over(RightX, ListY, RightW, Visible * RowPitch))
	{
		const int32 Wheel = PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1 : PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? -1 : 0;
		if (Wheel != 0)
		{
			GameListOffset += Wheel;
			// Carry focus along, or the line above would scroll straight back.
			if (FocusedGame >= 0) PC->FocusedMultiplayerRow = First + FMath::Clamp(FocusedGame, FMath::Clamp(GameListOffset, 0, MaxOffset), FMath::Clamp(GameListOffset, 0, MaxOffset) + Visible - 1);
		}
	}
	GameListOffset = FMath::Clamp(GameListOffset, 0, MaxOffset);

	for (int32 I = GameListOffset; I < FMath::Min(Count, GameListOffset + Visible); ++I)
	{
		const FDuckFoundGame& Game = PartyView.Games[I];
		const float Y = ListY + (I - GameListOffset) * RowPitch;
		const float CY = Y + RowH * 0.5f;
		const bool bFull = Game.IsFull();
		const bool bFocus = Row(First + I, RightX, Y, RightW, RowH);
		const FLinearColor Ink = bFull ? Faded() : Feather();
		if (bFocus) U.Focus(RightX, Y, RightW, RowH);
		U.Board(bFull ? Hollow(0.8f) : BottleLit(), RightX, Y, RightW, RowH, bFull ? 0.f : 3.f);
		U.Name(CleanPlayerName(Game.HostName), RightX + 20.f, CY - 11.f, 19.f, 236.f, Ink, EDuckTextStyle::SectionHeader);
		U.Text(Game.StageIndex > 0 ? FString::Printf(TEXT("Stage %d"), Game.StageIndex) : FString(TEXT("In lobby")), RightX + 20.f, CY + 14.f, 14.f, 160.f,
			bFull ? Faded() : Reed());

		const int32 Slots = FMath::Clamp(Game.MaxPlayers, 1, DuckParty::MaxPlayers);
		const float PipX = RightX + 276.f;
		for (int32 Pip = 0; Pip < Slots; ++Pip)
		{
			const bool bTaken = Pip < Game.Players;
			U.Disc(!bTaken ? Hollow() : bFull ? Faded() : NeckRing(), PipX + Pip * 17.f, CY - 11.f, 6.f, 6.f, 20);
		}
		U.Text(FString::Printf(TEXT("%d of %d"), Game.Players, Game.MaxPlayers), PipX - 5.f, CY + 14.f, 14.f, 90.f, Ink);
		U.Text(FString::Printf(TEXT("%d ms"), FMath::Clamp(Game.PingMs, 0, 999)), RightX + 404.f, CY, 14.f, 64.f, bFull ? Faded() : Reed(), EDuckTextAlign::Right);
		U.Text(bFull ? TEXT("Full") : TEXT("Join"), RightX + RightW - 18.f, CY, 18.f, 70.f, bFull ? Faded() : BillLit(), EDuckTextAlign::Right);
	}
	if (Count > Visible)
	{
		const float TrackH = Visible * RowPitch - 8.f;
		U.Fill(Hollow(), RightX + RightW + 8.f, ListY, 5.f, TrackH);
		U.Fill(Reed(), RightX + RightW + 8.f, ListY + TrackH * GameListOffset / Count, 5.f, TrackH * Visible / Count);
	}
	if (Count == 0)
	{
		const float H = Visible * RowPitch - 8.f;
		const float CX = RightX + RightW * 0.5f;
		U.Board(Hollow(0.8f), RightX, ListY, RightW, H);
		if (PartyView.bSearching) U.Pulse(CX, ListY + 116.f, Time, 9.f);
		U.Text(PartyView.bSearching ? TEXT("Looking for games") : TEXT("No games nearby yet"), CX, ListY + 164.f, 24.f, RightW - 60.f, Feather(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		U.Text(TEXT("Games on your network appear here on their own."), CX, ListY + 208.f, 15.f, RightW - 50.f, Reed(), EDuckTextAlign::Center);
		U.Text(TEXT("Ask a friend to host, or host one yourself."), CX, ListY + 232.f, 15.f, RightW - 50.f, Reed(), EDuckTextAlign::Center);
	}

	// --- Footer: what went wrong, how to reach friends elsewhere, and the way out ---
	if (!PartyView.Notice.IsEmpty())
	{
		U.Board(Chestnut(), LeftX, 498.f, PanelW - 2.f * LeftX, 40.f);
		U.Text(PartyView.Notice.Left(140), LeftX + 18.f, 518.f, 16.f, PanelW - 2.f * LeftX - 36.f, Feather());
	}
	U.Paragraph(TEXT("To play over the internet, the host forwards UDP port 7777, or everyone uses the same VPN, such as Tailscale."),
		LeftX, 604.f, 15.f, 21.f, 620.f, 2, Reed());
	Button(5, TEXT("Back"), PanelW - LeftX - 180.f, 594.f, 180.f, 42.f, 18.f);

	if (bBusy)
	{
		DrawConnectingCard(PC, U, bMouseClick);
		return;
	}
	if (!bClick) return;
	if (Clicked == 1 || Clicked == 2)
	{
		const EDuckTextField Type = Clicked == 1 ? EDuckTextField::PlayerName : EDuckTextField::JoinAddress;
		if (PC->ActiveTextField != Type)
		{
			if (PC->ActiveTextField != EDuckTextField::None) PC->EndTextEdit(true);
			PC->BeginTextEdit(Type);
		}
		return;
	}
	// A click anywhere else keeps what was typed.
	if (PC->ActiveTextField != EDuckTextField::None) PC->EndTextEdit(true);
	if (Clicked != INDEX_NONE) PC->ActivateMultiplayerRow(Clicked);
}

void ADuckHUD::DrawConnectingCard(ADuckPlayerController* PC, FMenuSpace& U, bool bClick)
{
	const bool bJoining = PartyView.Connection == EDuckConnection::Joining;
	constexpr float W = 540.f;
	constexpr float X = 520.f - W * 0.5f;
	constexpr float Y = 206.f;
	const float H = bJoining ? 238.f : 178.f;
	DrawRect(PondShade(0.76f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawMallardBoard(U.X + X * U.S, U.Y + Y * U.S, W * U.S, H * U.S, 62.f * U.S, BottleLit(), Bottle(1.f));
	U.Text(bJoining ? TEXT("Joining") : TEXT("Opening your game"), 520.f, Y + 32.f, 26.f, W - 60.f, Feather(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);

	FString Target = TEXT("Your lobby is almost ready");
	if (bJoining)
	{
		Target = PartyView.Target.Left(64);
		for (const FDuckFoundGame& Game : PartyView.Games)
		{
			if (Game.Address == PartyView.Target) Target = FString::Printf(TEXT("%s at %s"), *CleanPlayerName(Game.HostName), *Target);
		}
	}
	U.Text(Target, 520.f, Y + 94.f, 17.f, W - 60.f, Feather(), EDuckTextAlign::Center);
	U.Pulse(520.f, Y + 134.f, GetWorld()->GetRealTimeSeconds(), 8.f);
	if (!bJoining) return;

	constexpr float BtnW = 190.f;
	const float BtnX = 520.f - BtnW * 0.5f;
	const float BtnY = Y + H - 62.f;
	const bool bHover = U.Over(BtnX, BtnY, BtnW, 40.f);
	U.Button(TEXT("Cancel"), BtnX, BtnY, BtnW, 40.f, 18.f, false, bHover);
	if (bHover && bClick)
	{
		if (UDuckSessionSubsystem* Session = UDuckSessionSubsystem::Get(PC)) Session->CancelJoin();
	}
}

// ============================================================================
// LOBBY ROSTER ON THE CHAMPION SCREEN
// ============================================================================

void ADuckHUD::DrawChampionBackdrop(const UDuckCharacterClassData* Hero, float S, float PanelX)
{
	// A late joiner has no pawn yet, so a painting stands in for the live champion.
	const FMenuSpace U(*this, 0.f, 0.f, S);
	U.Fill(Hollow(1.f), 0.f, 0.f, Canvas->ClipX / S, 720.f);
	const float RosterRight = 18.f + LobbyRosterWidth(PanelX);
	const float PaintingRight = PanelX - SkinPickerWidth;
	const float Side = FMath::Clamp(PaintingRight - RosterRight - 44.f, 120.f, 384.f);
	U.Portrait(GetEquippedPortrait(Hero), (PaintingRight + RosterRight - Side) * 0.5f, 290.f - Side * 0.5f, Side, NeckRing(), FLinearColor::White, 6.f);
}

bool ADuckHUD::DrawPartyLobby(ADuckPlayerController* PC, float S, float PanelX, float Left, float Right)
{
	FMenuSpace U(*this, 0.f, 0.f, S, PC);
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const ADuckPlayerState* Self = PC->GetPlayerState<ADuckPlayerState>();
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	const double Now = FPlatformTime::Seconds();
	const float Time = GetWorld()->GetRealTimeSeconds();
	const bool bLobby = !PartyView.bChoosingChampion;
	const int32 Size = PartyView.Members.Num();

	// --- Roster: a narrow column left of the champion, above the portrait strip ---
	const float X = 18.f;
	const float W = LobbyRosterWidth(PanelX);
	constexpr float SlotH = 74.f;
	constexpr float Pitch = 81.f;
	constexpr float FirstY = 100.f;
	U.Board(Bottle(0.92f), X, 70.f, W, 28.f);
	U.Text(FString::Printf(TEXT("%d of %d players"), Size, DuckParty::MaxPlayers), X + 11.f, 84.f, 15.f, W - 20.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);

	TArray<FString> NotReady;
	for (int32 Slot = 0; Slot < DuckParty::MaxPlayers; ++Slot)
	{
		const float Y = FirstY + Slot * Pitch;
		const ADuckPlayerState* Member = PartyView.Members.IsValidIndex(Slot) ? PartyView.Members[Slot].Get() : nullptr;
		if (!Member)
		{
			U.Board(PondShade(0.62f), X, Y, W, SlotH);
			U.Text(TEXT("Room for a friend"), X + 14.f, Y + SlotH * 0.5f, 15.f, W - 28.f, Reed());
			continue;
		}

		const FString Name = CleanPlayerName(Member->GetPlayerName());
		const bool bSelf = Member == Self;
		const bool bHost = Member->IsPartyHost();
		const UDuckCharacterClassData* Cls = Member->GetSelectedClass();
		const FLinearColor Tint = SlotColor(Slot);
		FString State = TEXT("Choosing");
		FLinearColor StateColor = Reed();
		if (bHost && bLobby) { State = TEXT("Host"); StateColor = Feather(); }
		else if (bLobby && Member->IsReady()) { State = TEXT("Ready"); StateColor = Leaf(); }
		else if (!bLobby && !Member->IsChoosingChampion())
		{
			State = FString::Printf(TEXT("Level %d"), Member->GetRunLevel());
			StateColor = Speculum();
		}
		if (bLobby && !bHost && !Member->IsReady()) NotReady.Add(Name);

		U.Board(bSelf ? BottleLit(0.96f) : Bottle(0.94f), X, Y, W, SlotH, 3.f);
		U.Portrait(GetPortraitForPlayer(Member), X + 11.f, Y + 9.f, 54.f, Tint);
		const float TX = X + 74.f;
		const float YouW = bSelf ? 40.f : 0.f;
		U.Name(Name, TX, Y + 18.f, 16.f, W - 82.f - YouW, Feather(), EDuckTextStyle::SectionHeader);
		if (bSelf) U.Text(TEXT("You"), X + W - 11.f, Y + 18.f, 13.f, YouW, Reed(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		U.Text(Cls ? Cls->DisplayName.ToString() : FString(TEXT("No champion")), TX, Y + 37.f, 14.f, W - 84.f, Reed());
		U.Text(State, TX, Y + 56.f, 14.f, W - 84.f, StateColor, EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
	}

	// --- Below the roster: how friends get in ---
	const float InviteY = FirstY + 4.f * Pitch;
	if (bLobby && PartyView.bHost)
	{
		const bool bAlternate = PartyView.InviteAddresses.Num() > 1;
		const float H = bAlternate ? 100.f : 82.f;
		const FString Address = PartyView.InviteAddresses.Num() > 0 ? PartyView.InviteAddresses[0] : FString();
		U.Board(Bottle(0.94f), X, InviteY, W, H, 3.f);
		U.Text(TEXT("Friends join at"), X + 11.f, InviteY + 16.f, 13.f, W - 20.f, Reed());
		U.Text(Address.IsEmpty() ? FString(TEXT("Finding your address")) : Address, X + 11.f, InviteY + 37.f, 17.f, W - 22.f, Feather());
		if (bAlternate) U.Text(TEXT("or ") + PartyView.InviteAddresses[1], X + 11.f, InviteY + 57.f, 13.5f, W - 22.f, Reed());
		if (!Address.IsEmpty())
		{
			const bool bFeedback = Now < CopiedUntil;
			const float BY = InviteY + H - 30.f;
			const bool bHover = U.Over(X + 9.f, BY, W - 18.f, 23.f);
			U.Button(!bFeedback ? TEXT("Copy") : bCopyWorked ? TEXT("Copied") : TEXT("Copying failed"), X + 9.f, BY, W - 18.f, 23.f, 13.f, false, bHover);
			if (bHover && bClick)
			{
				const UDuckSessionSubsystem* Session = UDuckSessionSubsystem::Get(PC);
				bCopyWorked = Session && Session->CopyInviteAddress();
				CopiedUntil = Now + 1.8;
				return true;
			}
		}
	}

	// What the party size does to the run, straight from the shared scaling rules.
	FString Info;
	if (!bLobby)
	{
		Info = GS && GS->StagePhase == EDuckStagePhase::TeamWipe
			? FString(TEXT("The party has fallen. You can drop in once the host rises again."))
			: FString::Printf(TEXT("Stage %d is under way on %s. Pick a champion and drop in."), GS ? GS->StageIndex : 1, DuckScaling::DifficultyName(GS ? GS->Difficulty : EDuckDifficulty::Normal));
	}
	else if (Size <= 1)
	{
		Info = TEXT("Every friend who joins makes the run harder, and the loot richer.");
	}
	else
	{
		Info = FString::Printf(TEXT("With %d players: threat +%d%%, boss health +%d%%, chests +%d%%, shared gold"), Size,
			FMath::RoundToInt((DuckScaling::StartThreat(Size) - 1.f) * 100.f),
			FMath::RoundToInt((DuckParty::BossHealthMult(Size) - 1.f) * 100.f),
			FMath::RoundToInt(DuckParty::Get().ChestsPerPlayer * (Size - 1) * 100.f));
	}
	const float InfoLeft = X + W + 20.f;
	const float InfoW = PanelX - 24.f - InfoLeft;
	// The lobby shares this ribbon with the difficulty's description.
	U.Board(Bottle(0.92f), InfoLeft, bLobby ? 503.f : 509.f, InfoW, bLobby ? 40.f : 28.f);
	U.Text(Info, InfoLeft + InfoW * 0.5f, bLobby ? 532.f : 522.5f, 14.5f, InfoW - 16.f, Feather(0.95f), EDuckTextAlign::Center);

	// --- Actions ---
	const float InnerW = Right - Left;
	auto Action = [&](float AX, float Width, const FString& Label, const FString& Note, bool bPrimary, bool bEnabled)
	{
		const bool bHover = bEnabled && U.Over(AX, 634.f, Width, 58.f);
		const float CX = AX + Width * 0.5f;
		const FLinearColor Ink = ButtonInk(bPrimary, bEnabled);
		DrawButtonBoard(AX * S, 634.f * S, Width * S, 58.f * S, bPrimary, bHover, bEnabled);
		U.Text(Label, CX, Note.IsEmpty() ? 660.f : 652.f, bPrimary ? 22.f : 17.f, Width - 20.f, bEnabled ? Ink : Reed(), EDuckTextAlign::Center,
			bPrimary ? EDuckTextStyle::SectionHeader : EDuckTextStyle::MenuText);
		if (!Note.IsEmpty()) U.Text(Note, CX, 675.f, 13.f, Width - 12.f, bEnabled ? Ink : Reed(), EDuckTextAlign::Center);
		return bHover && bClick;
	};

	const float SideW = InnerW * 0.32f;
	const float MainW = InnerW * 0.65f;
	if (IsLeaveArmed(PC))
	{
		if (Action(Left, SideW, TEXT("Cancel"), FString(), false, true))
		{
			DisarmLeave();
			return true;
		}
		if (Action(Right - MainW, MainW, TEXT("End game"), TEXT("This closes the party for everyone"), true, true))
		{
			RequestLeaveParty(PC);
			return true;
		}
		return false;
	}
	if (bLobby && PartyView.bHost)
	{
		// The host's test map shares the place of the leave button
		auto Small = [&](float Y, const TCHAR* Label, bool bEnabled)
		{
			const bool bHover = bEnabled && U.Over(Left, Y, SideW, 27.f);
			U.Button(Label, Left, Y, SideW, 27.f, 14.f, false, bHover, bEnabled);
			return bHover && bClick;
		};
		if (Small(634.f, TEXT("Leave"), true))
		{
			RequestLeaveParty(PC);
			return true;
		}
		if (Small(665.f, TEXT("[R] Old maps (test)"), PartyView.bCanStart))
		{
			PC->EmbarkOldMaps();
			return true;
		}
	}
	else if (Action(Left, SideW, TEXT("Leave"), FString(), false, true))
	{
		RequestLeaveParty(PC);
		return true;
	}

	FString Label, Note;
	bool bEnabled = true;
	if (!bLobby)
	{
		Label = TEXT("Join the run");
	}
	else if (PartyView.bHost)
	{
		Label = TEXT("Start");
		bEnabled = PartyView.bCanStart;
		if (!bEnabled) Note = NotReady.Num() > 0 ? FString::Printf(TEXT("Waiting for %s"), *JoinNames(NotReady)) : FString(TEXT("Waiting for the party"));
		else if (Size > 1) Note = TEXT("Everyone is ready");
		else Note = TEXT("Friends can also join later");
	}
	else
	{
		Label = PartyView.bReady ? TEXT("Not ready") : TEXT("Ready");
		Note = PartyView.bReady ? TEXT("You are ready. Waiting for the host") : TEXT("Tells the host you can start");
	}
	if (Action(Right - MainW, MainW, Label, Note, !PartyView.bReady || PartyView.bHost || !bLobby, bEnabled))
	{
		PC->ConfirmChampion();
		return true;
	}
	return false;
}

FString ADuckHUD::DescribeDifficulty(EDuckDifficulty Difficulty)
{
	const FDuckDifficultyRules& Rules = DuckScaling::DifficultyRules(Difficulty);
	TArray<FString> Parts;
	auto Add = [&](const TCHAR* What, float Value)
	{
		const int32 Percent = FMath::RoundToInt((Value - 1.f) * 100.f);
		if (Percent) Parts.Add(FString::Printf(TEXT("%s %+d%%"), What, Percent));
	};
	Add(TEXT("Threat growth"), Rules.TimeScale);
	Add(TEXT("damage taken"), Rules.DamageTaken);
	Add(TEXT("regen"), Rules.Regen);
	if (!FMath::IsNearlyEqual(Rules.MinibossRate, 1.f)) Parts.Add(Rules.MinibossRate > 1.f ? TEXT("more minibosses") : TEXT("fewer minibosses"));
	return Parts.IsEmpty() ? FString(TEXT("The standard challenge")) : FString::Join(Parts, TEXT(", "));
}

void ADuckHUD::DrawDifficultyPicker(ADuckPlayerController* PC, float S, float PanelX)
{
	DifficultyRect = FBox2D(ForceInit);
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS || PartyView.bChoosingChampion) return;	// A late joiner reads it in the ribbon

	const FMenuSpace U(*this, 0.f, 0.f, S, PC);
	const bool bParty = PartyView.bInParty;
	const bool bReadOnly = bParty && !PartyView.bHost;
	// Between the roster and the skins. Solo it sits under the title.
	const float RoomLeft = bParty ? 18.f + LobbyRosterWidth(PanelX) + 20.f : 24.f;
	const float RoomRight = PanelX - SkinPickerWidth - 14.f;
	const float W = FMath::Min(318.f, RoomRight - RoomLeft);
	const float Mid = FMath::Clamp(bParty ? (RoomLeft + RoomRight) * 0.5f : Canvas->ClipX / S * 0.31f, RoomLeft + W * 0.5f, RoomRight - W * 0.5f);
	const float X = Mid - W * 0.5f;
	const float RibbonMid = bParty ? (RoomLeft + PanelX - 24.f) * 0.5f : Mid;
	const float RibbonW = 2.f * FMath::Min(RibbonMid - RoomLeft, PanelX - 24.f - RibbonMid);
	constexpr float Y = 446.f;
	constexpr float H = 54.f;
	constexpr float ButtonY = Y + 23.f;
	constexpr float ButtonH = 26.f;
	U.Board(Bottle(0.92f), X, Y, W, H);
	U.Text(bReadOnly ? TEXT("Difficulty, chosen by the host") : TEXT("Difficulty, [G] or gamepad Y"), Mid, Y + 11.f, 13.f, W - 16.f, Feather(), EDuckTextAlign::Center);

	EDuckDifficulty Shown = GS->Difficulty;
	const float Pitch = (W - 8.f) / 3.f;
	for (int32 I = 0; I <= int32(EDuckDifficulty::Hard); ++I)
	{
		const auto Choice = EDuckDifficulty(I);
		const float BX = X + 6.f + I * Pitch;
		const float BW = Pitch - 4.f;
		const bool bPicked = Choice == GS->Difficulty;
		const bool bOver = U.Over(BX, ButtonY, BW, ButtonH);
		const bool bLit = bOver && !bReadOnly;
		if (bOver) Shown = Choice;
		U.Button(DuckScaling::DifficultyName(Choice), BX, ButtonY, BW, ButtonH, 14.f, bPicked, bLit, bPicked || !bReadOnly);
		if (bLit && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) PC->ChooseDifficulty(Choice);
	}
	DifficultyRect = FBox2D(FVector2D(X, Y) * S, FVector2D(X + W, Y + H) * S);

	if (!bParty) U.Board(Bottle(0.92f), RibbonMid - RibbonW * 0.5f, 508.f, RibbonW, 29.f);
	U.Text(DescribeDifficulty(Shown), RibbonMid, bParty ? 514.f : 522.5f, 14.5f, RibbonW - 16.f, DifficultyInk(Shown), EDuckTextAlign::Center);
}

// ============================================================================
// IN-RUN: TEAMMATE FRAMES (TOP LEFT)
// ============================================================================

void ADuckHUD::DrawPartyFrames()
{
	const FBox2D Rect = PartyFramesRect;
	if (!Rect.bIsValid) return;
	const APlayerController* PC = GetOwningPlayerController();
	const ADuckPlayerState* Self = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	const FMenuSpace U(*this, Rect.Min.X, Rect.Min.Y, GetCombatHudScale());
	const float Pulse = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.5f);
	constexpr float W = 214.f;
	constexpr float H = 56.f;

	int32 Row = 0;
	for (int32 Slot = 0; Slot < PartyView.Members.Num(); ++Slot)
	{
		const ADuckPlayerState* Member = PartyView.Members[Slot].Get();
		if (!Member || Member == Self || Row >= DuckParty::MaxPlayers - 1) continue;
		const float Y = 64.f * Row++;
		const bool bChoosing = Member->IsChoosingChampion();
		const bool bDowned = Member->IsDowned() && !bChoosing;
		const FLinearColor Tint = bDowned ? DownedRed() : SlotColor(Slot);

		U.Board(bDowned ? FMath::Lerp(Chestnut(), Crimson(), 0.35f * Pulse) : Bottle(0.9f), 0.f, Y, W, H, 3.f);
		U.Portrait(GetPortraitForPlayer(Member), 9.f, Y + 5.f, 43.f, Tint,
			bDowned ? SRGB(168, 92, 86) : bChoosing ? SRGB(120, 122, 130) : FLinearColor::White);

		constexpr float TX = 62.f;
		constexpr float BarW = W - TX - 10.f;
		U.Name(CleanPlayerName(Member->GetPlayerName()), TX, Y + 17.f, 15.f, BarW - 44.f, Feather());
		if (!bChoosing)
		{
			U.Text(FString::Printf(TEXT("Lv %d"), Member->GetRunLevel()), TX + BarW, Y + 17.f, 13.f, 40.f, Reed(), EDuckTextAlign::Right);
		}
		const UDuckAttributeSet* Stats = Member->GetDuckAttributeSet();
		if (bChoosing || !Stats)
		{
			U.Text(TEXT("Choosing a champion"), TX, Y + 39.f, 13.f, BarW, Reed());
			continue;
		}
		if (bDowned)
		{
			U.Text(TEXT("Down, revive them"), TX, Y + 38.f, 14.f, BarW, Feather());
			continue;
		}

		// Health and barrier share one track, as on the player's own vitals.
		const float MaxHP = FMath::Max(1.f, Stats->GetMaxHealth());
		const float HP = FMath::Clamp(Stats->GetHealth(), 0.f, MaxHP);
		const float Shield = FMath::Max(0.f, Stats->GetShield());
		const bool bLow = HP < MaxHP * 0.3f;
		const float Unit = BarW / (MaxHP + Shield);
		const float BarY = Y + 34.f;
		constexpr float BarH = 11.f;
		if (bLow) U.Fill(WithAlpha(DownedRed(), 0.55f + 0.45f * Pulse), TX - 1.5f, BarY - 1.5f, BarW + 3.f, BarH + 3.f);
		U.Fill(Hollow(1.f), TX, BarY, BarW, BarH);
		const FLinearColor Health = bLow ? Danger() : Leaf();
		if (HP > 0.f) U.Fill(Health, TX, BarY, HP * Unit, BarH);
		if (Shield > 0.f) U.Fill(Speculum(), TX + HP * Unit, BarY, Shield * Unit, BarH);
	}
}

// ============================================================================
// IN-RUN: MARKERS OVER TEAMMATES AND REVIVE TOTEMS
// ============================================================================

float ADuckHUD::PlaceMarker(float X, float Y, float W, float H, float MaxY, bool bUpFirst)
{
	const float Pad = 6.f;
	auto BoxAt = [&](float CY) { return FBox2D(FVector2D(X - W * 0.5f, CY - H * 0.5f), FVector2D(X + W * 0.5f, CY + H * 0.5f)); };
	auto Blocker = [&](const FBox2D& Box) -> const FBox2D*
	{
		for (const FBox2D& Taken : MarkerRects)
		{
			if (Taken.Intersect(Box)) return &Taken;
		}
		return nullptr;
	};
	if (MarkerRects.Num() == 0)
	{
		if (PartyFramesRect.bIsValid) MarkerRects.Add(PartyFramesRect.ExpandBy(4.f));
		if (RiftCardRect.bIsValid) MarkerRects.Add(RiftCardRect);
		MarkerRects.Add(GetStageCardRect().ExpandBy(4.f));
		if (EventCardRect.bIsValid) MarkerRects.Add(EventCardRect.ExpandBy(4.f));
	}

	float Best = Y;
	for (float Direction : { bUpFirst ? -1.f : 1.f, bUpFirst ? 1.f : -1.f })
	{
		float CY = Y;
		bool bClear = false;
		for (int32 Try = 0; Try < 8; ++Try)
		{
			const FBox2D* Hit = Blocker(BoxAt(CY));
			if (!Hit) { bClear = true; break; }
			CY = Direction > 0.f ? Hit->Max.Y + H * 0.5f + Pad : Hit->Min.Y - H * 0.5f - Pad;
		}
		if (bClear && CY <= MaxY && CY >= H * 0.5f)
		{
			Best = CY;
			break;
		}
	}
	MarkerRects.Add(BoxAt(Best));
	return Best;
}

void ADuckHUD::DrawTeammateMarkers()
{
	const APlayerController* PC = GetOwningPlayerController();
	const ADuckPlayerState* Self = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!Self || !PartyView.bInParty || PartyView.Members.Num() < 2) return;
	if (const ADuckGameState* Run = GetWorld()->GetGameState<ADuckGameState>(); Run && Run->StagePhase == EDuckStagePhase::TeamWipe) return;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector Forward = CamRot.Vector();
	const FVector RightAxis = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Y);
	const FVector UpAxis = FRotationMatrix(CamRot).GetUnitAxis(EAxis::Z);
	const ADuckPlayerCharacter* Watched = PartyView.SpectateTarget.Get();
	const APawn* Viewer = Watched ? static_cast<const APawn*>(Watched) : PC->GetPawn();
	const FVector From = Viewer ? Viewer->GetActorLocation() : CamLoc;
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();

	const float S = GetCombatHudScale();
	const float Pt = FMath::Max(13.f, 14.f * S);
	const float PillH = Pt * 1.75f;
	const float MarginTop = GS && GS->bBossActive ? 128.f : 84.f * S;
	const float MaxY = Canvas->ClipY - 176.f * S;
	const float Pulse = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.5f);

	auto Marker = [&](const FVector& Point, const FVector& Ground, const FString& FullName, FLinearColor Tint, bool bDowned)
	{
		const FString Name = FullName.Len() > 12 ? FullName.Left(11) + TEXT("…") : FullName;
		const int32 Meters = FMath::Max(1, FMath::RoundToInt(FVector::Dist(From, Ground) / 100.f));
		const FVector To = (Point - CamLoc).GetSafeNormal();
		const float Facing = FVector::DotProduct(To, Forward);
		const FVector Proj = Project(Point);
		const FLinearColor Ink = bDowned ? FMath::Lerp(Tint, Feather(), 0.35f * Pulse) : Tint;

		if (Facing > 0.05f && Proj.Z > 0.f && Proj.X >= 40.f && Proj.X <= Canvas->ClipX - 40.f && Proj.Y >= MarginTop && Proj.Y <= MaxY)
		{
			// An arrowhead points down at the teammate. The name joins it up close, the distance farther away.
			const float PX = Proj.X;
			const float PY = Proj.Y;
			if (RiftCardRect.bIsValid && RiftCardRect.IsInside(FVector2D(PX, PY))) return;
			const float R = (bDowned ? 9.f + 2.f * Pulse : 6.f) * S;
			DrawPointer(FVector2D(PX, PY), FVector2D(0.f, 1.f), R * 1.4f, Ink);
			const FString Label = bDowned ? FString::Printf(TEXT("Revive %s  %d m"), *Name, Meters)
				: Meters <= 25 ? Name : FString::Printf(TEXT("%d m"), Meters);
			const float LabelW = MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, Pt / CachedUiScale).X;
			// Friends often stand together, so stack their labels upward.
			const float WantedY = PY - R * 1.4f - PillH * 0.5f - 4.f * S;
			const float LabelY = PlaceMarker(PX, WantedY, LabelW + 16.f * S, PillH, MaxY, true);
			// Pushed far from its arrowhead, a label no longer says whose it is.
			if (FMath::Abs(LabelY - WantedY) > PillH * 2.5f) return;
			DrawBoard(PX - LabelW * 0.5f - 9.f * S, LabelY - PillH * 0.5f, LabelW + 18.f * S, PillH, bDowned ? Chestnut(0.92f) : Bottle(0.72f));
			DrawCombatLabel(Label, Ink, PX, LabelY, LabelW + 2.f, Pt, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			return;
		}

		FVector2D Dir(FVector::DotProduct(To, RightAxis), -FVector::DotProduct(To, UpAxis));
		if (Facing <= 0.05f)
		{
			// Behind the camera: slide to a side edge instead of the middle of the screen.
			Dir = FVector2D(Dir.X >= 0.f ? 1.f : -1.f, FMath::Clamp(Dir.Y, -0.25, 0.25));
		}
		Dir = Dir.IsNearlyZero() ? FVector2D(1.f, 0.f) : Dir.GetSafeNormal();

		const FString Label = bDowned ? FString::Printf(TEXT("Revive %s  %d m"), *Name, Meters) : FString::Printf(TEXT("%s  %d m"), *Name, Meters);
		const float LabelW = MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, Pt / CachedUiScale).X;
		const float PillW = LabelW + 28.f * S;
		const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.47f);
		const float HalfW = Center.X - PillW * 0.5f - 26.f * S;
		const float Reach = FMath::Min(
			FMath::Abs(Dir.X) > KINDA_SMALL_NUMBER ? HalfW / FMath::Abs(Dir.X) : 1e6,
			FMath::Abs(Dir.Y) > KINDA_SMALL_NUMBER ? (Dir.Y < 0.f ? Center.Y - MarginTop : MaxY - Center.Y) / FMath::Abs(Dir.Y) : 1e6);
		const float AX = Center.X + Dir.X * Reach;
		const float AY = PlaceMarker(AX, Center.Y + Dir.Y * Reach, PillW + 24.f * S, PillH + 8.f * S, MaxY);

		DrawBoard(AX - PillW * 0.5f, AY - PillH * 0.5f, PillW, PillH, bDowned ? Chestnut(0.95f) : Bottle(0.9f));
		DrawCombatLabel(Label, Ink, AX, AY, LabelW + 2.f, Pt, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);

		// The arrow sits on the pill's side edge, or above/below it when the way is mostly vertical.
		const bool bSideways = FMath::Abs(Dir.X) * PillH > FMath::Abs(Dir.Y) * PillW || FMath::Abs(Dir.X) > 0.7f;
		const FVector2D Aim = bSideways ? FVector2D(FMath::Sign(Dir.X), 0.0) : FVector2D(0.0, FMath::Sign(Dir.Y));
		DrawPointer(FVector2D(AX, AY) + FVector2D(Aim.X * (PillW * 0.5f + 12.f * S), Aim.Y * (PillH * 0.5f + 12.f * S)), Aim, 10.f * S, Ink);
	};

	TArray<const ADuckReviveTotem*> Totems;
	for (TActorIterator<ADuckReviveTotem> It(GetWorld()); It; ++It) Totems.Add(*It);
	if (Self->IsDowned())
	{
		// Nobody can revive themselves, so skip one totem carrying our own name.
		const int32 Own = Totems.IndexOfByPredicate([&](const ADuckReviveTotem* Totem) { return Totem->DownedPlayerName == Self->GetPlayerName(); });
		if (Own != INDEX_NONE) Totems.RemoveAt(Own);
	}

	// Place revive markers first so they keep the best spot.
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		for (int32 Slot = 0; Slot < PartyView.Members.Num(); ++Slot)
		{
			const ADuckPlayerState* Member = PartyView.Members[Slot].Get();
			if (!Member || Member == Self || Member->IsChoosingChampion() || Member->IsDowned() != (Pass == 0)) continue;
			const FString Name = CleanPlayerName(Member->GetPlayerName());
			const APawn* Pawn = Member->GetPawn();
			if (Pass == 0)
			{
				const int32 Found = Totems.IndexOfByPredicate([&](const ADuckReviveTotem* Totem) { return Totem->DownedPlayerName == Member->GetPlayerName(); });
				const AActor* Spot = Found != INDEX_NONE ? static_cast<const AActor*>(Totems[Found]) : Pawn;
				if (Found != INDEX_NONE) Totems.RemoveAt(Found);
				if (Spot) Marker(Spot->GetActorLocation() + FVector::UpVector * 230.f, Spot->GetActorLocation(), Name, DownedRed(), true);
			}
			else if (Pawn && Pawn != Watched)
			{
				const FVector At = Pawn->GetActorLocation();
				Marker(At + FVector::UpVector * (125.f * Pawn->GetActorScale3D().Z), At, Name, SlotColor(Slot), false);
			}
		}
		// The stage's own totem, once someone needs it
		if (Pass > 0 || ADuckTotemPole::GetFallen(GetWorld()).IsEmpty()) continue;
		for (TActorIterator<ADuckTotemPole> It(GetWorld()); It; ++It)
		{
			if (!It->IsUsed()) Marker(It->GetActorLocation() + FVector::UpVector * 380.f, It->GetActorLocation(), TEXT("at totem"), SRGB(120, 232, 190), true);
		}
	}
}

// ============================================================================
// IN-RUN: SHARED RIFT COUNTDOWN AND SPECTATING
// ============================================================================

void ADuckHUD::DrawRiftCountdown()
{
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS || !RiftCardRect.bIsValid)
	{
		RiftCountdownSpan = 0.f;
		return;
	}
	const float Remaining = FMath::Max(0.f, GS->RiftDepartServerTime - GS->GetServerWorldTimeSeconds());
	RiftCountdownSpan = FMath::Max(RiftCountdownSpan, Remaining);

	const float S = GetCombatHudScale();
	constexpr float W = 430.f;
	constexpr float H = 84.f;
	const FMenuSpace U(*this, RiftCardRect.Min.X, RiftCardRect.Min.Y, S);
	// Only the boss rift changes the phase before it leaves.
	const bool bToHaven = GS->StagePhase != EDuckStagePhase::PortalCountdown;
	const FLinearColor Accent = bToHaven ? Leaf() : BillLit();
	const float Beat = 1.f - FMath::Frac(Remaining);
	const FString Name = GS->RiftOpenedBy.IsEmpty() ? FString(TEXT("Your party")) : CleanPlayerName(GS->RiftOpenedBy);

	U.Board(bToHaven ? Bottle(0.94f) : Chestnut(0.94f), 0.f, 0.f, W, H, 4.f);
	// The numeral swells on each second.
	U.Text(FString::FromInt(FMath::CeilToInt(Remaining)), 58.f, 37.f, 42.f + 7.f * FMath::Square(1.f - Beat), 70.f, Accent, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
	U.Text(bToHaven ? TEXT("Off to Duck Haven") : TEXT("Into the boss arena"), 112.f, 25.f, 21.f, W - 132.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Text(FString::Printf(TEXT("%s opened the rift. Everyone travels."), *Name), 112.f, 50.f, 14.5f, W - 132.f, Feather());

	const float Left = Remaining / FMath::Max(RiftCountdownSpan, 0.1f);
	U.Fill(PondShade(0.5f), 20.f, H - 14.f, W - 40.f, 5.f);
	U.Fill(Accent, 20.f, H - 14.f, (W - 40.f) * Left, 5.f);
}

void ADuckHUD::DrawSpectateBar()
{
	const ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const ADuckPlayerCharacter* Target = PartyView.SpectateTarget.Get();
	if (!PC || !PartyView.bInParty || !Target) return;
	const ADuckPlayerState* Watched = Target->GetPlayerState<ADuckPlayerState>();
	int32 Living = 0;
	for (const auto& Member : PartyView.Members)
	{
		if (Member.IsValid() && Member.Get() != PC->PlayerState && Member->GetPawn() && !Member->IsDowned() && !Member->IsChoosingChampion()) ++Living;
	}

	const float S = GetCombatHudScale();
	constexpr float W = 600.f;
	constexpr float H = 78.f;
	const int32 Slot = PartyView.Members.IndexOfByPredicate([Watched](const TWeakObjectPtr<ADuckPlayerState>& M) { return M.Get() == Watched; });
	const FMenuSpace U(*this, Canvas->ClipX * 0.5f - W * 0.5f * S, GetAbilityDockTopY() - (H + 26.f) * S, S);
	U.Board(Bottle(0.92f), 60.f, 0.f, W - 120.f, H, 4.f);

	const FString Name = Watched ? CleanPlayerName(Watched->GetPlayerName()) : FString(TEXT("Teammate"));
	const FString Lead = TEXT("Watching  ");
	const float LeadW = U.Width(Lead, 20.f);
	const float NameW = FMath::Min(U.Width(Name, 20.f, EDuckTextStyle::SectionHeader), 260.f);
	const float X = W * 0.5f - (LeadW + NameW) * 0.5f;
	U.Text(Lead, X, 25.f, 20.f, LeadW, Feather());
	U.Name(Name, X + LeadW, 25.f, 20.f, 260.f, SlotColor(Slot), EDuckTextStyle::SectionHeader);
	U.Text(Living > 1
		? FString::Printf(TEXT("[%s] next, [%s] previous. A teammate can revive you."),
			*PC->GetBoundKeyLabel(EDuckBindableAction::Primary), *PC->GetBoundKeyLabel(EDuckBindableAction::Secondary))
		: FString(TEXT("They can revive you at your totem")),
		W * 0.5f, 53.f, 14.f, W - 150.f, Reed(), EDuckTextAlign::Center);
}
