#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Canvas.h"
#include "GAS/DuckAttributeSet.h"
#include "Haven/DuckHaven.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Sound/SoundBase.h"

using namespace DuckHudHelpers;

/** A centered window in a 720p design space, with buttons for the mouse and the gamepad */
struct ADuckHUD::FHavenPanel
{
	ADuckHUD& Hud;
	ADuckPlayerController* PC;
	float S, X, Y, W, H, MX = 0.f, MY = 0.f;
	bool bMouse, bClick, bAltClick;
	TArray<FBox2D> Buttons;

	FHavenPanel(ADuckHUD& InHud, ADuckPlayerController* InPC, float InW, float InH) : Hud(InHud), PC(InPC), W(InW), H(InH)
	{
		const FVector2D Screen(Hud.Canvas->ClipX, Hud.Canvas->ClipY);
		S = static_cast<float>(FMath::Min(Screen.X / 1280., Screen.Y / 720.));
		X = (static_cast<float>(Screen.X) - W * S) * 0.5f;
		Y = (static_cast<float>(Screen.Y) - H * S) * 0.5f;
		bMouse = PC->GetMousePosition(MX, MY);
		MX = (MX - X) / S;
		MY = (MY - Y) / S;
		bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
		bAltClick = PC->WasInputKeyJustPressed(EKeys::RightMouseButton);
		if (bClick || bAltClick || PC->WasInputKeyJustPressed(EKeys::MouseX) || PC->WasInputKeyJustPressed(EKeys::MouseY)) Hud.bHavenGamepad = false;

		const struct { FKey Key; FVector2D Direction; } Steps[] = {
			{EKeys::Gamepad_DPad_Left, FVector2D(-1., 0.)}, {EKeys::Gamepad_DPad_Right, FVector2D(1., 0.)},
			{EKeys::Gamepad_DPad_Up, FVector2D(0., -1.)}, {EKeys::Gamepad_DPad_Down, FVector2D(0., 1.)}};
		for (const auto& Step : Steps)
		{
			if (PC->WasInputKeyJustPressed(Step.Key)) MoveFocus(Step.Direction);
		}
		if (PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom))
		{
			bClick = Hud.bHavenGamepad;
			Hud.bHavenGamepad = true;
		}

		Hud.DrawRect(InkDeep(0.6f), 0.f, 0.f, static_cast<float>(Screen.X), static_cast<float>(Screen.Y));
		Hud.DrawOrnatePanel(X, Y, W * S, H * S, AgedGold());
	}

	~FHavenPanel()
	{
		Hud.HavenButtons = MoveTemp(Buttons);
		Hud.HavenFocus = FMath::Clamp(Hud.HavenFocus, 0, FMath::Max(0, Hud.HavenButtons.Num() - 1));
	}

	void MoveFocus(const FVector2D& Direction)
	{
		// The first press only shows where the focus is.
		if (Hud.bHavenGamepad && Hud.HavenButtons.IsValidIndex(Hud.HavenFocus))
		{
			const FVector2D From = Hud.HavenButtons[Hud.HavenFocus].GetCenter();
			double Best = MAX_dbl;
			for (int32 I = 0; I < Hud.HavenButtons.Num(); ++I)
			{
				const FVector2D To = Hud.HavenButtons[I].GetCenter() - From;
				const double Along = To | Direction;
				// Anything mostly to the side only counts when nothing lies ahead.
				const double Aside = FMath::Abs(To ^ Direction);
				const double Score = Along + 2.5 * Aside + (Aside > 1.2 * Along ? 10000. : 0.);
				if (Along > 1. && Score < Best)
				{
					Best = Score;
					Hud.HavenFocus = I;
				}
			}
		}
		Hud.bHavenGamepad = true;
	}

	/** Registers a clickable area and reports whether the mouse or the gamepad is on it */
	bool Hot(float L, float T, float BoxW, float BoxH)
	{
		const int32 Index = Buttons.Emplace(FVector2D(L, T), FVector2D(L + BoxW, T + BoxH));
		if (Hud.bHavenGamepad) return Hud.HavenFocus == Index;
		return bMouse && MX >= L && MX < L + BoxW && MY >= T && MY < T + BoxH;
	}

	void Rect(float L, float T, float BoxW, float BoxH, const FLinearColor& Ink)
	{
		Hud.DrawRect(Ink, X + L * S, Y + T * S, BoxW * S, BoxH * S);
	}

	void Frame(float L, float T, float BoxW, float BoxH, const FLinearColor& Ink, float Line = 2.f)
	{
		Rect(L, T, BoxW, Line, Ink);
		Rect(L, T + BoxH - Line, BoxW, Line, Ink);
		Rect(L, T, Line, BoxH, Ink);
		Rect(L + BoxW - Line, T, Line, BoxH, Ink);
	}

	void Label(const FString& Text, float L, float CenterY, float MaxW, float Size, const FLinearColor& Tint,
		EDuckTextAlign Align = EDuckTextAlign::Left, EDuckTextStyle Style = EDuckTextStyle::BodyReadable)
	{
		Hud.DrawCombatLabel(Text, Tint, X + L * S, Y + CenterY * S, MaxW * S, Size * S, Align, Style);
	}

	bool Button(float L, float T, float BoxW, float BoxH, const FString& Text, bool bEnabled, bool bActive = false)
	{
		const bool bHot = Hot(L, T, BoxW, BoxH) && bEnabled;
		Rect(L, T, BoxW, BoxH, bHot ? BurnishedGold(0.28f) : bActive ? AgedGold(0.17f) : IronRim(bEnabled ? 0.7f : 0.3f));
		Rect(L, T + BoxH - 2.f, BoxW, 2.f, bHot || bActive ? BurnishedGold() : WeatheredSlate(0.45f));
		Label(Text, L + BoxW * 0.5f, T + BoxH * 0.5f, BoxW - 12.f, 15.f,
			!bEnabled ? MutedStone(0.6f) : bHot || bActive ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		return bHot && bClick;
	}
};

static void PlayHavenSfx(const UObject* Context, const TCHAR* Path, float Volume, float Pitch)
{
	UDuckMusicSubsystem::PlayScaledSfx2D(Context, LoadObject<USoundBase>(nullptr, Path), Volume, Pitch);
}

void ADuckHUD::DrawHavenPanel(ADuckPlayerController* PC, ADuckPlayerState* PS)
{
	if (!PS || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;
	const double Now = GetWorld()->GetTimeSeconds();
	const bool bOpened = Now - HavenLastDraw > 0.25;
	HavenLastDraw = Now;
	if (bOpened)
	{
		HavenFocus = 0;
		HavenButtons.Reset();
		AltarGiven.Reset();
		AltarChosen.Reset();
		for (float& Shown : HavenShown) Shown = -1.f;
	}

	const bool bAltar = *PC->HavenPanel == EDuckHavenStation::Altar;
	FHavenPanel Panel(*this, PC, bAltar ? 1200.f : 1000.f, bAltar ? 660.f : 500.f);
	Panel.Label(ADuckHavenStation::GetTitle(*PC->HavenPanel), 30.f, 42.f, 520.f, 28.f, BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	DrawInkRule(Panel.X + 24.f * Panel.S, Panel.Y + 74.f * Panel.S, (Panel.W - 48.f) * Panel.S, AgedGold(0.7f));
	if (bAltar) DrawHavenAltar(Panel, PS);
	else DrawHavenStats(Panel, PS);
	if (Panel.Button(Panel.W - 146.f, 22.f, 120.f, 40.f, FString::Printf(TEXT("[%s] Close"), *PC->GetBoundKeyLabel(EDuckBindableAction::Interact)), true))
	{
		PC->CloseHavenPanel();
	}
}

void ADuckHUD::DrawHavenStats(FHavenPanel& Panel, ADuckPlayerState* PS)
{
	UDuckHavenComponent* Haven = PS->GetHaven();
	const auto* Attributes = PS->GetDuckAttributeSet();
	const double Now = GetWorld()->GetTimeSeconds();
	const float Delta = GetWorld()->GetDeltaSeconds();
	const float S = Panel.S;

	Panel.Label(FString::Printf(TEXT("%d Duck Power"), Haven->DuckPower), Panel.W - 176.f, 42.f, 260.f, 24.f, CelestialAzure(),
		EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
	Panel.Label(FString::Printf(TEXT("Each Duck Power adds %g%% of your base stat at level %d. Your percentage bonuses multiply it."),
		DuckBalance::RewardRules().StatPercent, PS->GetRunLevel()), Panel.W * 0.5f, 100.f, 900.f, 16.f, ParchmentIvory(0.88f), EDuckTextAlign::Center);

	struct FCard { const TCHAR* Name; const TCHAR* Unit; FLinearColor Color; float Value; };
	const FCard Cards[] = {
		{TEXT("Health"), TEXT("HP"), JadeVital(), Attributes->GetMaxHealth()},
		{TEXT("Attack Power"), TEXT("AP"), CinnabarRed(), Attributes->GetAttackPower()},
		{TEXT("Move Speed"), TEXT("MS"), CelestialAzure(), Attributes->GetMoveSpeed()},
	};
	static_assert(UE_ARRAY_COUNT(Cards) == UDuckHavenComponent::NumStats);
	for (int32 I = 0; I < UE_ARRAY_COUNT(Cards); ++I)
	{
		const FCard& Card = Cards[I];
		if (HavenShown[I] < 0.f)
		{
			HavenShown[I] = Card.Value;
			HavenBonusSeen[I] = Haven->Bonus[I];
			HavenBoughtAt[I] = -10.;
		}
		if (Haven->Bonus[I] > HavenBonusSeen[I] + KINDA_SMALL_NUMBER)
		{
			HavenGained[I] = Haven->Bonus[I] - HavenBonusSeen[I];
			HavenBoughtAt[I] = Now;
			PlayHavenSfx(this, TEXT("/Game/Duck/Audio/SFX_SynergyTrigger.SFX_SynergyTrigger"), 0.6f, 0.95f + 0.1f * I);
		}
		HavenBonusSeen[I] = Haven->Bonus[I];
		HavenShown[I] = FMath::FInterpTo(HavenShown[I], Card.Value, Delta, 9.f);
		if (FMath::Abs(HavenShown[I] - Card.Value) < 0.06f) HavenShown[I] = Card.Value;

		// The card pops up a little and settles, while a ring of light runs outward.
		constexpr float Duration = 0.75f;
		const float Time = static_cast<float>(Now - HavenBoughtAt[I]);
		const float Glow = Time < Duration ? 1.f - Time / Duration : 0.f;
		const float Lift = Time < 0.24f ? 9.f * FMath::Sin(Time / 0.24f * UE_PI) : 0.f;
		constexpr float CardW = 300.f, CardH = 334.f;
		const float L = 30.f + I * 320.f;
		const float T = 130.f - Lift;
		Panel.Rect(L, T, CardW, CardH, InkRecessed(0.92f));
		Panel.Rect(L, T, CardW, CardH, WithAlpha(Card.Color, 0.07f + 0.32f * Glow * Glow));
		Panel.Rect(L, T, CardW, 3.f, Card.Color);
		if (Glow > 0.f)
		{
			const float Grow = 16.f * EaseOutCubic(Time / Duration);
			Panel.Frame(L - Grow, T - Grow, CardW + Grow * 2.f, CardH + Grow * 2.f, WithAlpha(Card.Color, Glow), 3.f);
			for (int32 Spark = 0; Spark < 14; ++Spark)
			{
				const float Angle = Spark * UE_TWO_PI / 14.f + I;
				const float Reach = (60.f + 14.f * (Spark % 5)) * EaseOutCubic(Time / Duration);
				const float Size = 6.f * Glow;
				Panel.Rect(L + CardW * 0.5f + FMath::Cos(Angle) * Reach * 1.5f - Size * 0.5f, T + 104.f + FMath::Sin(Angle) * Reach - Size * 0.5f,
					Size, Size, WithAlpha(FMath::Lerp(Card.Color, BurnishedGold(), 0.5f), Glow));
			}
		}

		const float Mid = L + CardW * 0.5f;
		Panel.Label(FString(Card.Name).ToUpper(), Mid, T + 34.f, CardW - 20.f, 17.f, Card.Color, EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		const bool bWhole = I != 1;
		const FString Value = bWhole ? FString::Printf(TEXT("%.0f"), HavenShown[I]) : FString::Printf(TEXT("%.1f"), HavenShown[I]);
		Panel.Label(Value, Mid, T + 104.f, CardW - 20.f, 46.f + 12.f * Glow, FMath::Lerp(ParchmentIvory(), BurnishedGold(), Glow),
			EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
		if (Glow > 0.f)
		{
			Panel.Label(FString::Printf(TEXT("+%.1f"), HavenGained[I]), L + CardW - 24.f, T + 96.f - 52.f * EaseOutCubic(Time / Duration), 90.f, 22.f,
				WithAlpha(BurnishedGold(), FMath::Min(1.f, Glow * 2.f)), EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
		}
		Panel.Label(FString::Printf(TEXT("+%.1f %s for 1 Duck Power"), Haven->Gain[I], Card.Unit), Mid, T + 168.f, CardW - 20.f, 17.f, ParchmentIvory(), EDuckTextAlign::Center);
		Panel.Label(FString::Printf(TEXT("Bought so far: +%.1f %s"), Haven->Bonus[I], Card.Unit), Mid, T + 198.f, CardW - 20.f, 14.f, MutedStone(), EDuckTextAlign::Center);

		const auto Stat = static_cast<EDuckHavenStat>(I);
		const float ButtonT = T + 238.f;
		if (Panel.Button(L + 14.f, ButtonT, 84.f, 44.f, TEXT("+1"), Haven->DuckPower >= 1)) Haven->ServerBuyStat(Stat, 1);
		if (Panel.Button(L + 108.f, ButtonT, 84.f, 44.f, TEXT("+5"), Haven->DuckPower >= 5)) Haven->ServerBuyStat(Stat, 5);
		if (Panel.Button(L + 202.f, ButtonT, 84.f, 44.f, TEXT("All"), Haven->DuckPower >= 1)) Haven->ServerBuyStat(Stat, Haven->DuckPower);
		if (Haven->DuckPower > 0)
		{
			Panel.Label(FString::Printf(TEXT("All: +%.1f %s"), Haven->Gain[I] * Haven->DuckPower, Card.Unit), Mid, T + 306.f, CardW - 20.f, 13.f, MutedStone(), EDuckTextAlign::Center);
		}
	}
	if (Haven->DuckPower == 0)
	{
		Panel.Label(FString::Printf(TEXT("You have no Duck Power left. Leftover gold becomes 1 Duck Power per %d gold when a stage ends."), Haven->ChestPrice),
			Panel.W * 0.5f, 482.f, 900.f, 14.f, MutedStone(), EDuckTextAlign::Center);
	}
}

void ADuckHUD::DrawHavenAltar(FHavenPanel& Panel, ADuckPlayerState* PS)
{
	UDuckHavenComponent* Haven = PS->GetHaven();
	const auto* Registry = UDuckContentRegistry::Get(this);
	const auto* Relics = PS->GetRelicComponent();
	const auto& Rules = DuckBalance::RewardRules();
	if (!Registry) return;
	const float S = Panel.S;

	Panel.Label(FString::Printf(TEXT("Give %d relics of one rarity, or 1 Sacrifice, and choose %d others. Once per rarity on each visit."),
		Rules.AltarItemsGiven, Rules.AltarItemsChosen), 30.f, 98.f, 1140.f, 16.f, ParchmentIvory(0.88f));
	for (int32 I = 0; I <= static_cast<int32>(EDuckRarity::Legendary); ++I)
	{
		const auto Tier = static_cast<EDuckRarity>(I);
		const bool bUsed = Haven->HasUsedAltar(Tier);
		const float L = 30.f + I * 288.f;
		if (Panel.Button(L, 118.f, 276.f, 44.f, DuckColors::GetRarityName(Tier) + (bUsed ? TEXT("  (used)") : TEXT("")), true, AltarTier == Tier) && AltarTier != Tier)
		{
			AltarTier = Tier;
			AltarGiven.Reset();
			AltarChosen.Reset();
		}
		Panel.Rect(L, 118.f, 5.f, 44.f, GetRichRarityColor(Tier, bUsed ? 0.3f : 1.f));
	}

	const UDuckRelicData* Token = Registry->GetSacrifice(AltarTier);
	const bool bUsed = Haven->HasUsedAltar(AltarTier);
	auto CountOf = [](const TArray<FName>& Ids, FName Id) { return Ids.FilterByPredicate([Id](FName Other) { return Other == Id; }).Num(); };
	// The server may have taken relics since the last frame.
	AltarGiven.RemoveAll([&](FName Id) { return bUsed || CountOf(AltarGiven, Id) > Relics->GetRelicStacksById(Id); });
	const bool bTokenGiven = Token && AltarGiven.Contains(Token->RelicId);
	const int32 Needed = bTokenGiven ? 1 : Rules.AltarItemsGiven;

	const UDuckRelicData* Hovered = nullptr;
	constexpr int32 Columns = 6;
	constexpr float Cell = 90.f, Tile = 82.f, GridT = 212.f;
	auto DrawTile = [&](const UDuckRelicData* Relic, float GridL, int32 Slot, int32 Picked, const FString& Count, bool bDim)
	{
		const float L = GridL + (Slot % Columns) * Cell;
		const float T = GridT + (Slot / Columns) * Cell;
		const bool bHot = Panel.Hot(L, T, Tile, Tile);
		const FLinearColor Tint = GetRichRarityColor(Relic->Rarity);
		Panel.Rect(L, T, Tile, Tile, Picked ? WithAlpha(Tint, 0.34f) : bHot ? AgedGold(0.24f) : IronRim(0.45f));
		DrawRelicIconOrEmblem(Relic, Panel.X + (L + 11.f) * S, Panel.Y + (T + 6.f) * S, 60.f * S);
		if (bDim) Panel.Rect(L, T, Tile, Tile, InkDeep(0.55f));
		if (Picked || bHot) Panel.Frame(L, T, Tile, Tile, Picked ? BurnishedGold() : AgedGold(0.8f));
		if (!Count.IsEmpty()) Panel.Label(Count, L + Tile - 6.f, T + Tile - 11.f, 60.f, 14.f, Picked ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		if (bHot) Hovered = Relic;
		return bHot;
	};

	// --- Left: what the player gives ---
	Panel.Label(FString::Printf(TEXT("GIVE  %d / %d"), AltarGiven.Num(), Needed), 30.f, 188.f, 400.f, 18.f,
		AltarGiven.Num() == Needed ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	int32 Slot = 0;
	auto DrawHeld = [&](const UDuckRelicData* Relic, int32 Held)
	{
		const FName Id = Relic->RelicId;
		const int32 Picked = CountOf(AltarGiven, Id);
		const bool bHot = DrawTile(Relic, 30.f, Slot++, Picked, FString::Printf(TEXT("%d/%d"), Picked, Held), bUsed);
		if (!bHot || bUsed) return;
		if (Panel.bAltClick) AltarGiven.RemoveSingle(Id);
		if (!Panel.bClick) return;
		if (Relic == Token)
		{
			if (Picked) AltarGiven.Reset();
			else AltarGiven = {Id};
		}
		else
		{
			if (bTokenGiven) AltarGiven.Reset();
			if (Picked < Held && AltarGiven.Num() < Rules.AltarItemsGiven) AltarGiven.Add(Id);
			else AltarGiven.Remove(Id);
		}
	};
	const int32 Tokens = Relics->GetRelicStacks(Token);
	if (Token && Tokens > 0) DrawHeld(Token, Tokens);
	for (const FDuckRelicEntry& Entry : Relics->Relics.Entries)
	{
		if (Entry.Relic && Entry.Relic != Token && Entry.Relic->Rarity == AltarTier && Entry.StackCount > 0) DrawHeld(Entry.Relic, Entry.StackCount);
	}
	if (Slot == 0)
	{
		Panel.Label(FString::Printf(TEXT("You have no %s relics."), *DuckColors::GetRarityName(AltarTier)), 30.f, 250.f, 520.f, 16.f, MutedStone());
	}

	// --- Right: what the player gets ---
	const TArray<UDuckRelicData*> Rewards = Haven->GetAltarRewards(AltarTier, AltarGiven);
	AltarChosen.RemoveAll([&](FName Id) { return bUsed || !Rewards.ContainsByPredicate([Id](const UDuckRelicData* Relic) { return Relic->RelicId == Id; }); });
	Panel.Label(FString::Printf(TEXT("CHOOSE  %d / %d"), AltarChosen.Num(), Rules.AltarItemsChosen), 632.f, 188.f, 400.f, 18.f,
		AltarChosen.Num() == Rules.AltarItemsChosen ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	for (int32 I = 0; I < Rewards.Num(); ++I)
	{
		const FName Id = Rewards[I]->RelicId;
		const int32 Picked = CountOf(AltarChosen, Id);
		const bool bHot = DrawTile(Rewards[I], 632.f, I, Picked, Picked ? FString::Printf(TEXT("x%d"), Picked) : FString(), bUsed);
		if (!bHot || bUsed) continue;
		if (Panel.bAltClick) AltarChosen.RemoveSingle(Id);
		if (!Panel.bClick) continue;
		if (AltarChosen.Num() < Rules.AltarItemsChosen) AltarChosen.Add(Id);
		else if (Picked) AltarChosen.Remove(Id);
		else
		{
			AltarChosen.RemoveAt(0);
			AltarChosen.Add(Id);
		}
	}

	// --- Bottom: details and the button ---
	Panel.Rect(30.f, 576.f, 880.f, 62.f, InkRecessed(0.9f));
	if (Hovered)
	{
		const int32 Held = Relics->GetRelicStacks(Hovered);
		Panel.Label(Hovered->DisplayName.ToString() + (Held ? FString::Printf(TEXT("  (you have %d)"), Held) : FString()), 44.f, 592.f, 850.f, 16.f, GetRichRarityColor(Hovered->Rarity));
		const TArray<FString> Lines = WrapStyledText(Hovered->GetTooltipText(), 850.f * S, EDuckTextStyle::BodyReadable, 14.f * S / CachedUiScale);
		for (int32 I = 0; I < FMath::Min(2, Lines.Num()); ++I) Panel.Label(Lines[I], 44.f, 610.f + 16.f * I, 856.f, 14.f, ParchmentIvory(0.9f));
	}
	else
	{
		Panel.Label(bUsed ? FString::Printf(TEXT("You already used the %s altar on this visit."), *DuckColors::GetRarityName(AltarTier))
			: FString(TEXT("Click a relic to add it. Right click takes it back.")), 44.f, 607.f, 850.f, 15.f, MutedStone());
	}
	const bool bValid = !bUsed && AltarGiven.Num() == Needed && AltarChosen.Num() == Rules.AltarItemsChosen;
	if (Panel.Button(926.f, 576.f, 244.f, 62.f, TEXT("SACRIFICE"), bValid, bValid))
	{
		PlayHavenSfx(this, TEXT("/Game/Duck/Audio/SFX_ShrineActivate.SFX_ShrineActivate"), 0.7f, 1.1f);
		Haven->ServerSacrifice(AltarTier, AltarGiven, AltarChosen);
		AltarGiven.Reset();
		AltarChosen.Reset();
	}
}

void ADuckHUD::DrawHavenStatus(ADuckPlayerState* PS)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!PS || !GS || GS->StagePhase != EDuckStagePhase::Haven)
	{
		HavenArrival = -1.;
		return;
	}
	const UDuckHavenComponent* Haven = PS->GetHaven();
	const double Now = GetWorld()->GetTimeSeconds();
	const float S = GetCombatHudScale();
	const float Mid = Canvas->ClipX * 0.5f;
	if (HavenArrival < 0.) HavenArrival = Now;
	if (Haven->RacePhase != RacePhaseSeen)
	{
		RacePhaseSeen = Haven->RacePhase;
		RaceResultAt = Now;
	}

	// The gold runs down while the Duck Power counts up.
	const float Age = static_cast<float>(Now - HavenArrival);
	constexpr float Shown = 6.5f;
	if (Haven->ConvertedPower > 0 && Age < Shown && Haven->RacePhase == EDuckRacePhase::Idle)
	{
		const float Alpha = FMath::Min(EaseOutCubic(Age / 0.35f), FMath::Clamp((Shown - Age) / 0.5f, 0.f, 1.f));
		const float Count = EaseOutCubic((Age - 0.7f) / 1.5f);
		const float W = 600.f * S, H = 78.f * S, Y = Canvas->ClipY * 0.30f;
		DrawTaperedInkRibbon(Mid - W * 0.5f, Y, W, H, InkDeep(0.85f * Alpha), 14);
		DrawInkRule(Mid - W * 0.36f, Y, W * 0.72f, BurnishedGold(Alpha), true);
		DrawCombatLabel(FString::Printf(TEXT("%d Gold"), FMath::RoundToInt(Haven->ConvertedGold * (1.f - Count))), BurnishedGold(Alpha),
			Mid - 34.f * S, Y + 32.f * S, 170.f * S, 23.f * S, EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
		DrawCombatLabel(TEXT(">"), ParchmentIvory(Alpha), Mid, Y + 32.f * S, 30.f * S, 20.f * S, EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		const float Pop = Count > 0.f && Count < 1.f ? 3.f * FMath::Sin(Count * UE_PI) : 0.f;
		DrawCombatLabel(FString::Printf(TEXT("%d Duck Power"), FMath::RoundToInt(Haven->ConvertedPower * Count)), CelestialAzure(Alpha),
			Mid + 34.f * S, Y + 32.f * S, 190.f * S, (23.f + Pop) * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		DrawCombatLabel(FString::Printf(TEXT("%d gold each, the price of a chest"), Haven->ChestPrice), MutedStone(Alpha),
			Mid, Y + 60.f * S, W * 0.7f, 13.f * S, EDuckTextAlign::Center);
	}

	const auto& Tiers = DuckBalance::RewardRules().Race;
	const float Top = 22.f * S;
	const bool bRunning = Haven->RacePhase == EDuckRacePhase::Running;
	if (bRunning || Haven->RacePhase == EDuckRacePhase::Ready)
	{
		const float Clock = Haven->GetRaceClock();
		const float W = 590.f * S;
		DrawTaperedInkRibbon(Mid - W * 0.5f, Top, W, 112.f * S, InkDeep(0.8f), 14);
		DrawCombatLabel(bRunning ? FString::Printf(TEXT("%.1f"), Clock) : FString(TEXT("Run to start the clock")), ParchmentIvory(),
			Mid, Top + 30.f * S, W * 0.7f, (bRunning ? 38.f : 22.f) * S, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
		DrawCombatLabel(FString::Printf(TEXT("Gate %d / %d"), FMath::Max(0, Haven->NextGate - 1), ADuckHaven::NumGates), MutedStone(),
			Mid, Top + 60.f * S, W * 0.5f, 14.f * S, EDuckTextAlign::Center);

		// The slowest reward is on the left. Rewards that are out of reach go dark one by one.
		const auto* Current = DuckBalance::RewardRules().RaceReward(Clock);
		const float Cell = 90.f * S;
		for (int32 I = 0; I < Tiers.Num(); ++I)
		{
			const float X = Mid + (I - (Tiers.Num() - 1) * 0.5f) * Cell;
			const bool bLost = Clock > Tiers[I].Seconds;
			const bool bNow = Current == &Tiers[I];
			const FLinearColor Tint = bLost ? WeatheredSlate(0.45f) : bNow ? BurnishedGold() : ParchmentIvory(0.8f);
			DrawRect(bNow ? AgedGold(0.25f) : InkRecessed(0.5f), X - Cell * 0.47f, Top + 74.f * S, Cell * 0.94f, 36.f * S);
			DrawCombatLabel(FString::Printf(TEXT("%g s"), Tiers[I].Seconds), Tint, X, Top + 84.f * S, Cell * 0.9f, 13.f * S, EDuckTextAlign::Center);
			DrawCombatLabel(FString::Printf(TEXT("%d DP"), Tiers[I].DuckPower) + (Tiers[I].Relics ? FString::Printf(TEXT(" +%d"), Tiers[I].Relics) : FString()),
				Tint, X, Top + 100.f * S, Cell * 0.9f, 13.f * S, EDuckTextAlign::Center);
		}
		return;
	}

	const float ResultAge = static_cast<float>(Now - RaceResultAt);
	if (ResultAge < 7.f && (Haven->RacePhase == EDuckRacePhase::Finished || Haven->RacePhase == EDuckRacePhase::TooSlow))
	{
		const bool bWon = Haven->RacePhase == EDuckRacePhase::Finished;
		const float Alpha = FMath::Min(ResultAge / 0.2f, FMath::Clamp((7.f - ResultAge) / 0.5f, 0.f, 1.f));
		const float Size = FMath::Lerp(1.3f, 1.f, EaseOutCubic(ResultAge / 0.3f));
		const float W = 560.f * S;
		const float Y = Canvas->ClipY * 0.29f;
		DrawTaperedInkRibbon(Mid - W * 0.5f, Y, W, 104.f * S, InkDeep(0.85f * Alpha), 14);
		DrawCombatLabel(bWon ? FString::Printf(TEXT("FINISHED IN %.2f s"), Haven->RaceTime) : FString(TEXT("TOO SLOW")),
			bWon ? BurnishedGold(Alpha) : CinnabarRed(Alpha), Mid, Y + 32.f * S, W * 0.9f, 30.f * S * Size, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
		FString Detail = FString::Printf(TEXT("Finish within %g seconds. Use the race board to try again."), Tiers.IsEmpty() ? 0.f : Tiers[0].Seconds);
		if (bWon)
		{
			Detail = FString::Printf(TEXT("+%d Duck Power"), Haven->RacePowerWon);
			if (Haven->RaceRelicsWon > 0) Detail += FString::Printf(TEXT("  and %d %s"), Haven->RaceRelicsWon, Haven->RaceRelicsWon == 1 ? TEXT("relic") : TEXT("relics"));
		}
		DrawCombatLabel(Detail, ParchmentIvory(Alpha), Mid, Y + 64.f * S, W * 0.9f, 17.f * S, EDuckTextAlign::Center);
		const float Left = UDuckHavenComponent::ReturnDelay - ResultAge;
		if (Left > 0.f)
		{
			DrawCombatLabel(FString::Printf(TEXT("Back to the garden in %d"), FMath::CeilToInt(Left)), MutedStone(Alpha),
				Mid, Y + 86.f * S, W * 0.9f, 14.f * S, EDuckTextAlign::Center);
		}
	}
}
