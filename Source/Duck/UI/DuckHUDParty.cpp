// Host/join screen, party lobby and in-run party HUD. Draws from FDuckPartyView and calls the controller; no rules live here.
#include "UI/DuckHUD.h"
#include "UI/DuckHUDMenuSpace.h"
#include "UI/DuckHUDMenuKit.h"
#include "UI/DuckCollectionCatalog.h"
#include "Boss/DuckBossCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckAchievements.h"
#include "Core/DuckGameState.h"
#include "Core/DuckParty.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckProgression.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckSessionSubsystem.h"
#include "Core/DuckSkins.h"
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
			SRGB(244, 184, 78), SRGB(96, 188, 250), SRGB(92, 214, 134), SRGB(196, 144, 250)
		};
		return Colors[FMath::Max(0, Slot) % UE_ARRAY_COUNT(Colors)];
	}

	static FLinearColor DownedRed() { return Danger(); }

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
		PartyFramesRect = FBox2D(Corner, Corner + FVector2D(PartyFrameWidth * S, (Mates * 64.f - 8.f) * S));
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

// ============================================================================
// PIECES SHARED BY THE MENUS
// ============================================================================

float ADuckHUD::DrawKeyCap(const FMenuSpace& U, const FString& Label, float X, float CY, float H, bool bLit)
{
	const bool bArrow = Label == TEXT("^") || Label == TEXT("v") || Label == TEXT("<") || Label == TEXT(">");
	const float Size = FMath::Max(13.5f, H * 0.58f);
	const float W = bArrow ? H : FMath::Max(H, U.Width(Label, Size, EDuckTextStyle::BadgeCompact) + 14.f);
	U.Board(bLit ? Bill() : SRGB(74, 69, 86), X, CY - H * 0.5f, W, H, 3.f);
	if (bArrow)
	{
		const FVector2D Way = Label == TEXT("^") ? FVector2D(0.f, -1.f) : Label == TEXT("v") ? FVector2D(0.f, 1.f) : Label == TEXT("<") ? FVector2D(-1.f, 0.f) : FVector2D(1.f, 0.f);
		DrawPointer(FVector2D(U.X + (X + W * 0.5f) * U.S, U.Y + (CY - 1.5f) * U.S) + Way * H * 0.2f * U.S, Way, H * 0.4f * U.S, ButtonInk(bLit));
	}
	else U.Text(Label, X + W * 0.5f, CY - 1.5f, Size, W - 6.f, ButtonInk(bLit), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	return W;
}

bool ADuckHUD::DrawQuietLink(const FMenuSpace& U, const TCHAR* Key, const TCHAR* Label, float X, float CY, bool bClick, bool bEnabled)
{
	const float TextW = U.Width(Label, 14.f);
	const float KeyW = DrawKeyCap(U, Key, X, CY, 20.f);
	const bool bOver = bEnabled && U.Over(X - 4.f, CY - 13.f, KeyW + TextW + 16.f, 26.f);
	U.Text(Label, X + KeyW + 8.f, CY, 14.f, TextW + 4.f, !bEnabled ? Faded() : bOver ? BillLit() : Reed());
	if (bOver) U.Fill(BillLit(0.8f), X + KeyW + 8.f, CY + 10.f, TextW, 1.f);
	return bOver && bClick;
}

void ADuckHUD::DrawTitleNotice(float Left, float Top, float Width, float Scale)
{
	if (PartyView.Notice.IsEmpty()) return;
	const float In = Arrive(DuckMenuKit::Key(TEXT("TitleNotice")));
	const FMenuSpace U(*this, -18.f * (1.f - In) * Scale, 0.f, Scale);	// Only a slide, like the list above it
	const FString Shown = PartyView.Notice.Left(120);
	const bool bTwo = WrapStyledText(Shown, (Width - 44.f) * Scale, EDuckTextStyle::MenuText, 17.f * Scale / CachedUiScale).Num() > 1;
	const float H = bTwo ? 62.f : 42.f;
	U.Board(Chestnut(0.95f), Left, Top, Width, H);
	U.Paragraph(Shown, Left + 22.f, Top + H * 0.5f - (bTwo ? 11.f : 0.f), 17.f, 22.f, Width - 44.f, 2, Feather());
}

// ============================================================================
// THE SKINS ON THE SHELF BENEATH THE DUCK
// ============================================================================

void ADuckHUD::DrawSkinShelf(ADuckPlayerController* PC, const UDuckCharacterClassData* Hero, float S, float PanelX)
{
	auto* Profile = UDuckProfileSubsystem::Get(this);
	const TArray<const FDuckSkinDef*> Skins = DuckSkins::GetForClass(Hero->ClassId);
	if (!Profile || Skins.Num() == 0) return;
	// Another champion starts from the skin it wears.
	if (const FDuckSkinDef* Old = DuckSkins::Find(PC->FocusedSkinId); !Old || Old->ClassId != Hero->ClassId) PC->FocusedSkinId = NAME_None;
	const FDuckSkinDef* Focus = DuckCollection::GetFocusedSkin(*PC, Hero->ClassId);
	const FName Worn = Profile->GetEquippedSkin(Hero->ClassId);

	const FMenuSpace U(*this, 0.f, 0.f, S, PC);
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const float W = DuckMenuKit::ShelfWidth(PanelX);
	const float Side = FMath::Clamp(W * 0.085f, 44.f, 60.f);
	const float Pitch = Side + 9.f;
	const float X0 = DuckMenuKit::ShelfX + 16.f;
	const float Y = DuckMenuKit::ShelfY + (DuckMenuKit::SkinsH - Side) * 0.5f;
	for (int32 I = 0; I < Skins.Num(); ++I)
	{
		const FDuckSkinDef& Skin = *Skins[I];
		const float X = X0 + I * Pitch;
		const bool bOwned = Profile->IsSkinUnlocked(Skin.SkinId);
		const bool bOver = U.Over(X - 4.f, Y - 6.f, Pitch, Side + 12.f);
		const bool bFocus = &Skin == Focus;
		if (bOwned) U.Portrait(GetPortraitForSkin(&Skin), X, Y, Side, bFocus ? Bill() : bOver ? NeckRing() : Hollow(), FLinearColor::White, bFocus ? 3.f : 1.5f);
		else U.LockedCard(X, Y, Side, bOver || bFocus, true, true);
		if (Skin.SkinId == Worn)
		{
			U.Fill(Bill(), X, Y + Side - 17.f, Side, 17.f);
			U.Text(TEXT("Worn"), X + Side * 0.5f, Y + Side - 8.5f, 13.f, Side - 4.f, Bark(), EDuckTextAlign::Center);
		}
		if (Profile->IsUnseen(Skin.SkinId))
		{
			if (bOver || bFocus) Profile->MarkSeen(Skin.SkinId);
			else U.NewDot(X + Side - 2.f, Y + 2.f);
		}
		if (bOver && bClick) DuckCollection::FocusSkin(*PC, Skin.SkinId);
	}

	// The caps stand one above the other, as up and down walk through the skins.
	const float CapX = DuckMenuKit::ShelfX + W - 16.f - 22.f;
	const float Mid = DuckMenuKit::ShelfY + DuckMenuKit::SkinsH * 0.5f;
	DrawKeyCap(U, TEXT("^"), CapX, Mid - 13.f);
	DrawKeyCap(U, TEXT("v"), CapX, Mid + 13.f);

	const int32 Shown = Skins.Find(Focus);
	const float In = Arrive(DuckMenuKit::Key(TEXT("SkinText"), HashCombineFast(GetTypeHash(Hero->ClassId), GetTypeHash(Shown))), 0.18f);
	const float TX = X0 + Skins.Num() * Pitch + 9.f + 12.f * (1.f - In);
	const float TW = CapX - 14.f - TX;
	const float TY = DuckMenuKit::ShelfY + 21.f;
	const bool bOwned = Profile->IsSkinUnlocked(Focus->SkinId);
	const FString Name = bOwned ? Focus->DisplayName : FString(TEXT("???"));
	U.Text(Name, TX, TY, 19.f, TW * 0.6f, Feather(In), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	const float NameW = FMath::Min(U.Width(Name, 19.f, EDuckTextStyle::SectionHeader), TW * 0.6f);
	if (bOwned)
	{
		U.Text(Focus->IsDefault() ? FString(TEXT("Original look")) : DuckColors::GetRarityName(Focus->Rarity), TX + NameW + 12.f, TY + 1.f, 14.f, TW - NameW - 12.f, GetRichRarityColor(Focus->Rarity, In));
		U.Paragraph(Focus->Flavor, TX, TY + 23.f, 14.f, 18.f, TW, 3, Reed(In));
	}
	else if (const FDuckAchievementDef* Def = DuckAchievements::Find(Focus->AchievementId))
	{
		U.Progress(Profile->GetProgress(Def->Id), Def->Target, TX + NameW + 16.f, TY, FMath::Min(260.f, TW - NameW - 16.f));
		U.Paragraph(Def->Description, TX, TY + 23.f, 14.f, 18.f, TW, 3, Reed(In));
	}
}

// ============================================================================
// HOST OR JOIN
// ============================================================================

void ADuckHUD::DrawMultiplayerScreen(ADuckPlayerController* PC)
{
	if (!PC || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	constexpr float PanelW = 1080.f;
	constexpr float PanelH = 660.f;
	constexpr float LeftX = 44.f;
	constexpr float LeftW = 408.f;
	constexpr float RightX = LeftX + LeftW + 40.f;
	constexpr float RightW = PanelW - LeftX - RightX;
	const float S = FMath::Min3(Canvas->ClipX / 1140.f, Canvas->ClipY / 710.f, 2.2f);
	FMenuSpace U(*this, (Canvas->ClipX - PanelW * S) * 0.5f, (Canvas->ClipY - PanelH * S) * 0.5f, S, PC);
	const float Time = GetWorld()->GetRealTimeSeconds();
	const bool bBusy = PartyView.Connection == EDuckConnection::StartingHost || PartyView.Connection == EDuckConnection::Joining;
	const bool bMouseClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const bool bClick = bMouseClick && !bBusy;
	const FVector2D Mouse(U.MX, U.MY);
	const bool bPointing = U.bMouse && !bBusy && (bClick || Mouse != LastMainMenuMouse);
	LastMainMenuMouse = Mouse;

	DrawWindow(U.X, U.Y, S, PanelW, PanelH, 82.f);
	U.Text(TEXT("Play together"), LeftX, 43.f, 36.f, 420.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);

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
	auto Button = [&](int32 Index, const TCHAR* Label, float X, float Y, float W, float H, float Size, bool bLit = false, bool bDim = false)
	{
		const bool bFocus = Row(Index, X, Y, W, H);
		U.Button(Label, X, Y, W, H, Size, bLit, bFocus, !bDim || bFocus);
	};
	auto Field = [&](int32 Index, EDuckTextField Type, const FString& Value, const TCHAR* Placeholder, const TCHAR* IdleHint, float X, float Y, float W, float H)
	{
		const bool bFocus = Row(Index, X, Y, W, H);
		const bool bEditing = PartyView.ActiveField == Type;
		if (bEditing || bFocus) U.Focus(X, Y, W, H);
		U.Board(bEditing ? PondShade(1.f) : Hollow(), X, Y, W, H);
		const float CY = Y + H * 0.5f;
		const float HintW = bEditing || Value.IsEmpty() ? 0.f : U.Width(IdleHint, 14.f) + 12.f;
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
		if (HintW > 0.f) U.Text(IdleHint, X + W - 12.f, CY, 14.f, HintW, bFocus ? BillLit() : Reed(), EDuckTextAlign::Right);
	};

	// --- Head: who you are ---
	U.Text(TEXT("Your name"), PanelW - LeftX - 292.f, 42.f, 16.f, 110.f, Reed(), EDuckTextAlign::Right);
	Field(1, EDuckTextField::PlayerName, PartyView.NameText, TEXT("Enter a name"), TEXT("Change"), PanelW - LeftX - 280.f, 22.f, 280.f, 40.f);

	// --- Left: the two ways to play, equally large ---
	constexpr float HostY = 106.f;
	constexpr float HostH = 176.f;
	constexpr float JoinY = HostY + HostH + 18.f;
	{
		const bool bFocus = Row(0, LeftX, HostY, LeftW, HostH);
		const float Glow = Ease(DuckMenuKit::Key(TEXT("HostCard")), bFocus ? 1.f : 0.f);
		if (bFocus) U.Focus(LeftX, HostY, LeftW, HostH);
		U.Board(FMath::Lerp(Bill(), BillLit(), 0.3f * Glow), LeftX, HostY, LeftW, HostH, 6.f);
		U.Text(TEXT("Host a game"), LeftX + 24.f, HostY + 40.f, 34.f, LeftW - 48.f, Bark(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		U.Text(TEXT("You start it, up to 3 friends join you."), LeftX + 24.f, HostY + 87.f, 16.f, LeftW - 48.f, Bark());
		U.Text(TEXT("Your lobby shows the address they need."), LeftX + 24.f, HostY + 111.f, 16.f, LeftW - 48.f, Bark());
		for (int32 Pip = 0; Pip < DuckParty::MaxPlayers; ++Pip) U.Disc(Pip ? Bark(0.32f) : Bark(), LeftX + 32.f + Pip * 22.f, HostY + 145.f, 7.5f, 7.5f, 24);
	}
	{
		U.Board(BottleLit(), LeftX, JoinY, LeftW, HostH, 6.f);
		U.Text(TEXT("Join a friend"), LeftX + 24.f, JoinY + 38.f, 34.f, LeftW - 48.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		Field(2, EDuckTextField::JoinAddress, PartyView.AddressText, TEXT("192.168.1.20:7777"), TEXT(""), LeftX + 24.f, JoinY + 77.f, LeftW - 156.f, 46.f);
		Button(3, TEXT("Join"), LeftX + LeftW - 122.f, JoinY + 77.f, 98.f, 46.f, 20.f, !PartyView.AddressText.IsEmpty(), PartyView.AddressText.IsEmpty());
		U.Text(PartyView.ActiveField == EDuckTextField::JoinAddress ? TEXT("Ctrl+V to paste, Enter to join") : TEXT("Type or paste the address from their lobby"),
			LeftX + 24.f, JoinY + 146.f, 15.f, LeftW - 48.f, Reed());
	}

	// --- Right: games on this network ---
	U.Text(TEXT("Games nearby"), RightX, 124.f, 25.f, 260.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	if (PartyView.bSearching)
	{
		U.Text(TEXT("Searching"), RightX + RightW - 190.f, 124.f, 14.f, 120.f, Reed(), EDuckTextAlign::Right);
		U.Pulse(RightX + RightW - 158.f, 124.f, Time, 4.f);
	}
	Button(4, TEXT("Refresh"), RightX + RightW - 116.f, 107.f, 116.f, 34.f, 15.f);

	constexpr float ListY = 152.f;
	constexpr float RowH = 62.f;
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

	// One recessed list, so an empty or short one still shows where games turn up.
	constexpr float ListH = Visible * RowPitch - 6.f;
	U.Board(Hollow(0.72f), RightX, ListY - 2.f, RightW, ListH + 4.f);
	for (int32 I = GameListOffset; I < FMath::Min(Count, GameListOffset + Visible); ++I)
	{
		const FDuckFoundGame& Game = PartyView.Games[I];
		const float Y = ListY + (I - GameListOffset) * RowPitch;
		const float CY = Y + RowH * 0.5f;
		const bool bFull = Game.IsFull();
		const bool bFocus = Row(First + I, RightX, Y, RightW, RowH);
		const float In = Arrive(HashCombineFast(DuckMenuKit::Key(TEXT("FoundGame")), GetTypeHash(Game.Address)), 0.22f, (I - GameListOffset) * 0.02f);
		const float X = RightX + 16.f * (1.f - In);
		const FLinearColor Ink = bFull ? Faded(In) : Feather(In);
		const FLinearColor Quiet = bFull ? Faded(In) : Reed(In);
		if (bFocus) U.Focus(RightX, Y, RightW, RowH);
		if (!bFull) U.Board(bFocus ? Plank(In) : BottleLit(In), RightX, Y, RightW, RowH, 3.f);
		U.Name(CleanPlayerName(Game.HostName), X + 20.f, CY - 11.f, 20.f, 232.f, Ink, EDuckTextStyle::SectionHeader);
		U.Text(Game.StageIndex > 0 ? FString::Printf(TEXT("Stage %d"), Game.StageIndex) : FString(TEXT("In lobby")), X + 20.f, CY + 14.f, 15.f, 160.f, Quiet);

		const int32 Slots = FMath::Clamp(Game.MaxPlayers, 1, DuckParty::MaxPlayers);
		const float PipX = X + 280.f;
		for (int32 Pip = 0; Pip < Slots; ++Pip)
		{
			U.Disc(Pip >= Game.Players ? Hollow(In) : bFull ? Faded(In) : NeckRing(In), PipX + Pip * 17.f, CY - 11.f, 6.f, 6.f, 20);
		}
		U.Text(FString::Printf(TEXT("%d of %d"), Game.Players, Game.MaxPlayers), PipX - 5.f, CY + 14.f, 15.f, 90.f, Ink);
		U.Text(FString::Printf(TEXT("%d ms"), FMath::Clamp(Game.PingMs, 0, 999)), X + 414.f, CY, 15.f, 64.f, Quiet, EDuckTextAlign::Right);
		U.Text(bFull ? TEXT("Full") : TEXT("Join"), RightX + RightW - 20.f, CY, 20.f, 70.f, bFull ? Faded(In) : BillLit(In), EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
	}
	if (Count > Visible)
	{
		U.Fill(Hollow(), RightX + RightW + 9.f, ListY, 6.f, ListH);
		U.Fill(Reed(), RightX + RightW + 9.f, ListY + ListH * GameListOffset / Count, 6.f, ListH * Visible / Count);
	}
	if (Count == 0)
	{
		const float CX = RightX + RightW * 0.5f;
		U.Text(PartyView.bSearching ? TEXT("Looking for games") : TEXT("No games nearby yet"), CX, ListY + 66.f, 26.f, RightW - 60.f, Feather(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		if (PartyView.bSearching) U.Pulse(CX, ListY + 104.f, Time, 7.f);
		const TCHAR* Steps[] = {
			TEXT("Ask a friend to choose \"Host a game\"."),
			TEXT("Their game appears here on your network."),
			TEXT("Or enter their address on the left.")
		};
		for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Steps)); ++I)
		{
			const float Y = ListY + 152.f + I * 46.f;
			U.Disc(BottleLit(), RightX + 46.f, Y, 15.f, 15.f, 32);
			U.Text(FString::FromInt(I + 1), RightX + 46.f, Y, 16.f, 24.f, BillLit(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
			U.Text(Steps[I], RightX + 76.f, Y, 17.f, RightW - 92.f, Feather());
		}
	}

	// --- Foot: what went wrong, how to reach friends elsewhere, and the way out ---
	if (!PartyView.Notice.IsEmpty())
	{
		const float In = Arrive(HashCombineFast(DuckMenuKit::Key(TEXT("JoinNotice")), GetTypeHash(PartyView.Notice)));
		U.Board(Chestnut(In), LeftX, 514.f, PanelW - 2.f * LeftX, 46.f);
		U.Text(PartyView.Notice.Left(140), LeftX + 24.f + 14.f * (1.f - In), 537.f, 17.f, PanelW - 2.f * LeftX - 48.f, Feather(In));
	}
	U.Text(TEXT("Playing over the internet?"), LeftX, 588.f, 16.f, 400.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Text(TEXT("Use the same VPN, such as Tailscale, or let the host forward UDP port 7777."), LeftX, 612.f, 15.f, 740.f, Reed());
	Button(5, TEXT("Back"), PanelW - LeftX - 180.f, 578.f, 180.f, 48.f, 19.f);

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
	constexpr float Mid = 540.f;
	constexpr float W = 560.f;
	constexpr float X = Mid - W * 0.5f;
	const float H = bJoining ? 262.f : 190.f;
	const float In = Arrive(DuckMenuKit::Key(TEXT("Connecting")));
	const float Y = 330.f - H * 0.5f + 16.f * (1.f - In);
	DrawRect(PondShade(0.76f * In), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawMallardBoard(U.X + X * U.S, U.Y + Y * U.S, W * U.S, H * U.S, 68.f * U.S, BottleLit(), Bottle(1.f));
	U.Text(bJoining ? TEXT("Joining") : TEXT("Opening your game"), Mid, Y + 35.f, 30.f, W - 60.f, Feather(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);

	FString Target = TEXT("Your lobby is almost ready");
	if (bJoining)
	{
		Target = PartyView.Target.Left(64);
		for (const FDuckFoundGame& Game : PartyView.Games)
		{
			if (Game.Address == PartyView.Target) Target = FString::Printf(TEXT("%s at %s"), *CleanPlayerName(Game.HostName), *Target);
		}
	}
	U.Text(Target, Mid, Y + 104.f, 19.f, W - 60.f, Feather(), EDuckTextAlign::Center);
	U.Pulse(Mid, Y + 146.f, GetWorld()->GetRealTimeSeconds(), 8.f);
	if (!bJoining) return;

	constexpr float BtnW = 200.f;
	constexpr float BtnX = Mid - BtnW * 0.5f;
	const float BtnY = 330.f + H * 0.5f - 70.f;	// Where it comes to rest
	const bool bHover = U.Over(BtnX, BtnY, BtnW, 46.f);
	U.Button(TEXT("Cancel"), BtnX, BtnY, BtnW, 46.f, 19.f, false, bHover);
	if (bHover && bClick)
	{
		if (UDuckSessionSubsystem* Session = UDuckSessionSubsystem::Get(PC)) Session->CancelJoin();
	}
}

// ============================================================================
// THE PARTY ON THE CHAMPION SCREEN
// ============================================================================

void ADuckHUD::DrawChampionBackdrop(const UDuckCharacterClassData* Hero, float S, float PanelX)
{
	// A late joiner has no pawn yet, so a painting stands in for the live champion.
	const FMenuSpace U(*this, 0.f, 0.f, S);
	U.Fill(Hollow(1.f), 0.f, 0.f, Canvas->ClipX / S, 720.f);
	const float RosterRight = DuckMenuKit::ShelfX + DuckMenuKit::PlayersWidth(PanelX);
	const float Side = FMath::Clamp(PanelX - RosterRight - 76.f, 120.f, 350.f);
	U.Portrait(GetEquippedPortrait(Hero), (PanelX - 14.f + RosterRight - Side) * 0.5f + 7.f, 266.f - Side * 0.5f, Side, NeckRing(), FLinearColor::White, 5.f);
}

bool ADuckHUD::DrawPartyLobby(ADuckPlayerController* PC, float S, float PanelX, float Left, float Right)
{
	FMenuSpace U(*this, 0.f, 0.f, S, PC);
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const ADuckPlayerState* Self = PC->GetPlayerState<ADuckPlayerState>();
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	const double Now = FPlatformTime::Seconds();
	const bool bLobby = !PartyView.bChoosingChampion;
	const int32 Size = PartyView.Members.Num();

	// --- One board: who is here, and at its foot how friends get in ---
	const float X = DuckMenuKit::ShelfX;
	const float W = DuckMenuKit::PlayersWidth(PanelX);
	constexpr float HeadH = 30.f;
	constexpr float RowH = 59.f;
	const float FirstY = DuckMenuKit::PlayersY + HeadH;
	const bool bInvite = bLobby && PartyView.bHost;
	const float ListBottom = FirstY + DuckParty::MaxPlayers * RowH;
	U.Board(Bottle(0.90f), X, DuckMenuKit::PlayersY, W, ListBottom - DuckMenuKit::PlayersY + (bInvite ? 106.f : 6.f), 4.f);
	U.Text(TEXT("Players"), X + 14.f, DuckMenuKit::PlayersY + 17.f, 17.f, W * 0.5f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Text(FString::Printf(TEXT("%d of %d"), Size, DuckParty::MaxPlayers), X + W - 14.f, DuckMenuKit::PlayersY + 17.f, 15.f, W * 0.4f, Reed(), EDuckTextAlign::Right);

	TArray<FString> NotReady;
	for (int32 Slot = 0; Slot < DuckParty::MaxPlayers; ++Slot)
	{
		const float Y = FirstY + Slot * RowH;
		const float CY = Y + RowH * 0.5f;
		U.Fill(Seam(0.7f), X + 12.f, Y, W - 24.f, 1.f / S);
		const ADuckPlayerState* Member = PartyView.Members.IsValidIndex(Slot) ? PartyView.Members[Slot].Get() : nullptr;
		if (!Member)
		{
			U.Frame(Seam(), X + 14.f, CY - 23.f, 46.f, 46.f);
			U.Text(TEXT("+"), X + 37.f, CY - 1.f, 24.f, 30.f, Faded(), EDuckTextAlign::Center);
			U.Text(TEXT("Room for a friend"), X + 72.f, CY, 15.f, W - 84.f, Reed());
			continue;
		}

		const FString Name = CleanPlayerName(Member->GetPlayerName());
		const bool bSelf = Member == Self;
		const bool bHost = Member->IsPartyHost();
		const UDuckCharacterClassData* Cls = Member->GetSelectedClass();
		FString State = TEXT("Choosing");
		FLinearColor StateColor = Reed();
		if (bHost && bLobby) { State = TEXT("Host"); StateColor = BillLit(); }
		else if (bLobby && Member->IsReady()) { State = TEXT("Ready"); StateColor = Leaf(); }
		else if (!bLobby && !Member->IsChoosingChampion())
		{
			State = FString::Printf(TEXT("Level %d"), Member->GetRunLevel());
			StateColor = Speculum();
		}
		if (bLobby && !bHost && !Member->IsReady()) NotReady.Add(Name);

		// Whoever joins slides in.
		const float In = Arrive(DuckMenuKit::Key(TEXT("LobbyMember"), Member->GetPlayerId()), 0.24f, Slot * 0.02f);
		const float PX = X + 14.f - 18.f * (1.f - In);
		if (bSelf) U.Fill(BottleLit(In), X + 3.f, Y + 1.f, W - 6.f, RowH - 1.f);
		U.Portrait(GetPortraitForPlayer(Member), PX, CY - 23.f, 46.f, SlotColor(Slot));
		const float TX = PX + 58.f;
		const float End = X + W - 14.f;
		const float YouW = bSelf ? 30.f : 0.f;
		U.Name(Name, TX, CY - 12.f, 17.f, End - TX - YouW, Feather(In), EDuckTextStyle::SectionHeader);
		if (bSelf) U.Text(TEXT("You"), End, CY - 12.f, 14.f, YouW, Reed(In), EDuckTextAlign::Right);
		// What matters first: the state, with a light in its colour. Where there is room, the champion too.
		U.Disc(StateColor, TX + 5.f, CY + 13.f, 4.5f, 4.5f, 20);
		U.Text(State, TX + 16.f, CY + 12.f, 15.f, End - TX - 16.f, WithAlpha(StateColor, In));
		const float StateEnd = TX + 16.f + U.Width(State, 15.f) + 10.f;
		if (Cls && End - StateEnd > 56.f) U.Text(Cls->DisplayName.ToString(), End, CY + 12.f, 14.f, End - StateEnd, Reed(In), EDuckTextAlign::Right);
	}

	if (bInvite)
	{
		const FString Address = PartyView.InviteAddresses.Num() > 0 ? PartyView.InviteAddresses[0] : FString();
		const bool bAlternate = PartyView.InviteAddresses.Num() > 1;
		U.Fill(BrassRule(0.6f), X + 12.f, ListBottom, W - 24.f, 1.f / S);
		U.Text(TEXT("Friends join at"), X + 14.f, ListBottom + 13.f, 14.f, W - 28.f, Reed());
		if (bAlternate) U.Text(TEXT("or ") + PartyView.InviteAddresses[1], X + 14.f, ListBottom + 57.f, 14.f, W - 28.f, Reed());
		U.Text(Address.IsEmpty() ? FString(TEXT("Finding your address")) : Address, X + 14.f, ListBottom + (bAlternate ? 35.f : 42.f), 20.f, W - 28.f, BillLit(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		if (!Address.IsEmpty())
		{
			const bool bFeedback = Now < CopiedUntil;
			const float BY = ListBottom + 70.f;
			const bool bHover = U.Over(X + 12.f, BY, W - 24.f, 30.f);
			DrawButtonBoard((X + 12.f) * S, BY * S, (W - 24.f) * S, 30.f * S, bFeedback && bCopyWorked, bHover);
			const TCHAR* Label = !bFeedback ? TEXT("Copy address") : bCopyWorked ? TEXT("Copied") : TEXT("Copying failed");
			const float LabelW = U.Width(Label, 15.f);
			const float LX = X + (W - LabelW - (bFeedback ? 0.f : 32.f)) * 0.5f;
			if (!bFeedback) DrawKeyCap(U, TEXT("C"), LX, BY + 14.f, 20.f);
			U.Text(Label, LX + (bFeedback ? 0.f : 32.f), BY + 13.5f, 15.f, LabelW + 4.f, ButtonInk(bFeedback && bCopyWorked));
			if ((bHover && bClick) || PC->WasInputKeyJustPressed(EKeys::C) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Left))
			{
				const UDuckSessionSubsystem* Session = UDuckSessionSubsystem::Get(PC);
				bCopyWorked = Session && Session->CopyInviteAddress();
				CopiedUntil = Now + 1.8;
				return true;
			}
		}
	}

	// What the party size does to the run, straight from the shared scaling rules.
	if (bLobby)
	{
		const FString Info = Size <= 1 ? FString(TEXT("Every friend who joins makes the run harder, and the loot richer."))
			: FString::Printf(TEXT("%d players: threat +%d%%, boss health +%d%%, chests +%d%%, shared gold"), Size,
				FMath::RoundToInt((DuckScaling::StartThreat(Size) - 1.f) * 100.f),
				FMath::RoundToInt((DuckParty::BossHealthMult(Size) - 1.f) * 100.f),
				FMath::RoundToInt(DuckParty::Get().ChestsPerPlayer * (Size - 1) * 100.f));
		U.Paragraph(Info, Left, DuckMenuKit::DifficultyY + 105.f, 13.f, 16.f, Right - Left, 2, Reed());
	}

	// --- Actions ---
	const float InnerW = Right - Left;
	const float SideW = InnerW * 0.26f;
	const float MainX = Left + SideW + 12.f;
	const float MainW = InnerW - SideW - 12.f;
	auto Action = [&](float AX, float Width, const FString& Label, const FString& Note, bool bPrimary, bool bEnabled)
	{
		constexpr float AY = DuckMenuKit::ActionY;
		constexpr float AH = DuckMenuKit::ActionH;
		const bool bHover = bEnabled && U.Over(AX, AY, Width, AH);
		const float CX = AX + Width * 0.5f;
		const FLinearColor Ink = ButtonInk(bPrimary, bEnabled);
		DrawButtonBoard(AX * S, AY * S, Width * S, AH * S, bPrimary, bHover, bEnabled);
		U.Text(Label, CX, AY + (Note.IsEmpty() ? 27.f : 19.f), bPrimary ? 25.f : 18.f, Width - 20.f, Ink, EDuckTextAlign::Center,
			bPrimary ? EDuckTextStyle::SectionHeader : EDuckTextStyle::MenuText);
		if (!Note.IsEmpty()) U.Text(Note, CX, AY + 41.f, 14.f, Width - 12.f, bEnabled ? Ink : Reed(), EDuckTextAlign::Center);
		return bHover && bClick;
	};

	if (IsLeaveArmed(PC))
	{
		if (Action(Left, SideW, TEXT("Cancel"), FString(), false, true))
		{
			DisarmLeave();
			return true;
		}
		if (Action(MainX, MainW, TEXT("End game"), TEXT("This closes the party for everyone"), true, true))
		{
			RequestLeaveParty(PC);
			return true;
		}
		return false;
	}
	if (Action(Left, SideW, TEXT("Leave"), FString(), false, true))
	{
		RequestLeaveParty(PC);
		return true;
	}
	if (bLobby && PartyView.bHost && DrawQuietLink(U, TEXT("R"), TEXT("Old maps (test)"), MainX, DuckMenuKit::LinkY, bClick, PartyView.bCanStart))
	{
		PC->EmbarkOldMaps();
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
	if (Action(MainX, MainW, Label, Note, !PartyView.bReady || PartyView.bHost || !bLobby, bEnabled))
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
	Add(TEXT("Threat"), Rules.TimeScale);
	Add(TEXT("damage taken"), Rules.DamageTaken);
	Add(TEXT("regen"), Rules.Regen);
	if (!FMath::IsNearlyEqual(Rules.MinibossRate, 1.f)) Parts.Add(Rules.MinibossRate > 1.f ? TEXT("more minibosses") : TEXT("fewer minibosses"));
	return Parts.IsEmpty() ? FString(TEXT("The standard challenge")) : FString::Join(Parts, TEXT(", "));
}

void ADuckHUD::DrawDifficultyPicker(ADuckPlayerController* PC, float S, float PanelX)
{
	DifficultyRect = FBox2D(ForceInit);
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;

	const FMenuSpace U(*this, 0.f, 0.f, S, PC);
	const float X = PanelX + 27.f;
	const float W = Canvas->ClipX / S - 45.f - X;
	constexpr float Y = DuckMenuKit::DifficultyY;
	if (PartyView.bChoosingChampion)
	{
		const FString Info = GS->StagePhase == EDuckStagePhase::TeamWipe
			? FString(TEXT("You can drop in once the host rises again."))
			: FString::Printf(TEXT("Stage %d is under way on %s. Pick a champion and drop in."), GS->StageIndex, DuckScaling::DifficultyName(GS->Difficulty));
		U.Text(GS->StagePhase == EDuckStagePhase::TeamWipe ? TEXT("The party has fallen") : TEXT("The run has begun"), X, Y + 26.f, 20.f, W, BillLit(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Paragraph(Info, X, Y + 54.f, 16.f, 22.f, W, 3, Feather());
		return;
	}

	const bool bReadOnly = PartyView.bInParty && !PartyView.bHost;
	U.Text(bReadOnly ? TEXT("Difficulty, chosen by the host") : TEXT("Difficulty"), X, Y + 14.f, 17.f, W * 0.7f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	if (!bReadOnly)
	{
		const float PadW = U.Width(TEXT("or gamepad Y"), 14.f);
		U.Text(TEXT("or gamepad Y"), X + W, Y + 14.f, 14.f, PadW + 2.f, Reed(), EDuckTextAlign::Right);
		DrawKeyCap(U, TEXT("G"), X + W - PadW - 36.f, Y + 14.f);
	}

	// One track with three places; the brass plate slides to the chosen one.
	constexpr float TrackY = Y + 30.f;
	constexpr float TrackH = 36.f;
	constexpr int32 Choices = int32(EDuckDifficulty::Hard) + 1;
	const float Pitch = W / Choices;
	const float Plate = Ease(DuckMenuKit::Key(TEXT("Difficulty")), float(GS->Difficulty), 0.14f);
	U.Board(Hollow(), X, TrackY, W, TrackH);
	U.Board(bReadOnly ? Reed() : Bill(), X + Plate * Pitch + 3.f, TrackY + 3.f, Pitch - 6.f, TrackH - 6.f, 3.f);
	EDuckDifficulty Shown = GS->Difficulty;
	for (int32 I = 0; I < Choices; ++I)
	{
		const auto Choice = EDuckDifficulty(I);
		const bool bOver = U.Over(X + I * Pitch, TrackY, Pitch, TrackH);
		if (bOver) Shown = Choice;
		if (bOver && !bReadOnly)
		{
			U.Focus(X + I * Pitch + 3.f, TrackY + 3.f, Pitch - 6.f, TrackH - 6.f);
			if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton)) PC->ChooseDifficulty(Choice);
		}
		const float On = 1.f - FMath::Clamp(FMath::Abs(Plate - I), 0.f, 1.f);
		U.Text(DuckScaling::DifficultyName(Choice), X + (I + 0.5f) * Pitch, TrackY + TrackH * 0.46f, 17.f, Pitch - 16.f,
			FMath::Lerp(bReadOnly ? Faded() : Feather(), Bark(), On), EDuckTextAlign::Center);
	}
	DifficultyRect = FBox2D(FVector2D(X, TrackY) * S, FVector2D(X + W, TrackY + TrackH) * S);

	const FString Effect = DescribeDifficulty(Shown);
	if (U.Width(Effect, 14.5f) * 0.7f <= W) U.Text(Effect, X, Y + 81.f, 14.5f, W, DifficultyInk(Shown));
	else U.Paragraph(Effect, X, Y + 76.f, 13.f, 15.f, W, 2, DifficultyInk(Shown));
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
	constexpr float W = PartyFrameWidth;
	constexpr float TX = 66.f;
	constexpr float BarW = W - TX - 4.f;
	DrawShade(0.f, 0.f, Rect.Max.X + 130.f * U.S, Rect.Max.Y + 90.f * U.S, .78f, 0.f, 0.f, 0.f);

	int32 Row = 0;
	for (int32 Slot = 0; Slot < PartyView.Members.Num(); ++Slot)
	{
		const ADuckPlayerState* Member = PartyView.Members[Slot].Get();
		if (!Member || Member == Self || Row >= DuckParty::MaxPlayers - 1) continue;
		const float Y = 64.f * Row++;
		const bool bChoosing = Member->IsChoosingChampion();
		const bool bDowned = Member->IsDowned() && !bChoosing;
		const FLinearColor Tint = bDowned ? DownedRed() : SlotColor(Slot);

		if (bDowned) U.Board(FMath::Lerp(Chestnut(.94f), Crimson(.94f), 0.35f * Pulse), 0.f, Y, W, 56.f);
		U.Portrait(GetPortraitForPlayer(Member), 6.f, Y + 5.f, 46.f, Tint,
			bDowned ? SRGB(168, 92, 86) : bChoosing ? SRGB(120, 122, 130) : FLinearColor::White);
		if (!bChoosing)
		{
			// The level sits on the portrait, as on the player's own badge.
			const FString Level = FString::FromInt(Member->GetRunLevel());
			const float LevelW = FMath::Max(22.f, U.Width(Level, 14.f, EDuckTextStyle::BadgeCompact) + 10.f);
			DrawPillBadge(U.X + (58.f - LevelW) * U.S, U.Y + (Y + 38.f) * U.S, LevelW * U.S, 20.f * U.S, Level, BottleLit(), Feather(), 14.f * U.S / CachedUiScale);
		}
		U.Name(CleanPlayerName(Member->GetPlayerName()), TX, Y + 17.f, 17.f, BarW, Feather());

		const UDuckAttributeSet* Stats = Member->GetDuckAttributeSet();
		if (bChoosing || !Stats)
		{
			U.Text(TEXT("Choosing a champion"), TX, Y + 40.f, 15.f, BarW, Reed());
			continue;
		}
		if (bDowned)
		{
			U.Text(TEXT("Down, revive them"), TX, Y + 40.f, 15.f, BarW, Feather());
			continue;
		}

		// Health and barrier share one track, as on the player's own vitals.
		const float MaxHP = FMath::Max(1.f, Stats->GetMaxHealth());
		const float HP = FMath::Clamp(Stats->GetHealth(), 0.f, MaxHP);
		const float Shield = FMath::Max(0.f, Stats->GetShield());
		const bool bLow = HP > 0.f && HP < MaxHP * 0.3f;
		DrawBattleBar(HashCombineFast(GetTypeHash(Member), 0x9A17u), U.X + TX * U.S, U.Y + (Y + 32.f) * U.S, BarW * U.S, 15.f * U.S,
			HP / (MaxHP + Shield), bLow ? Danger() : Leaf(), 1.f, Shield / (MaxHP + Shield), bLow ? Pulse : 0.f);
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
		if (TopBlockRect.bIsValid && !(RiftCardRect.bIsValid && RiftCardRect.Intersect(TopBlockRect))) MarkerRects.Add(TopBlockRect);
		if (LootCardRect.bIsValid) MarkerRects.Add(LootCardRect.ExpandBy(4.f));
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
	const float Pt = FMath::Max(13.f, 16.f * S);
	const float PillH = Pt * 1.75f;
	const float MarginTop = GS && GS->bBossActive ? 166.f * S : 84.f * S;
	const float MaxY = Canvas->ClipY - 176.f * S;
	const float Pulse = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 5.5f);

	auto Marker = [&](const FVector& Point, const FVector& Ground, const FString& FullName, FLinearColor Tint, bool bDowned)
	{
		const FString& Name = FullName;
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
			DrawMarkerPill(Label, Ink, PX, LabelY, LabelW + 18.f * S, PillH, Pt, bDowned);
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

		DrawMarkerPill(Label, Ink, AX, AY, PillW, PillH, Pt, bDowned);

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
			if (!It->IsUsed()) Marker(It->GetActorLocation() + FVector::UpVector * 380.f, It->GetActorLocation(), TEXT("at totem"), SRGB(96, 224, 168), true);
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
	DrawProgressBar(U.X + 20.f * S, U.Y + (H - 16.f) * S, (W - 40.f) * S, 8.f * S, Left, Accent, Hollow(0.9f), TEXT(""), 0);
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
		W * 0.5f, 54.f, 16.f, W - 150.f, Reed(), EDuckTextAlign::Center);
}
