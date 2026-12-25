#include "Character/DuckCharacterClassData.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckEnding.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Canvas.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"
#include "UI/DuckHudPanel.h"

using namespace DuckHudHelpers;

bool ADuckHUD::DrawEnding(ADuckPlayerController* PC, ADuckPlayerState* PS)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const ADuckEnding* Film = PC->GetEnding();
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	if (!Film)
	{
		// The fight fades to black just before the first shot.
		const float Left = GS && GS->EndingServerTime > 0.f && GS->StagePhase == EDuckStagePhase::StageCleared
			? GS->EndingServerTime - GS->GetServerWorldTimeSeconds() : 0.f;
		if (Left > 0.f && Left < 0.3f) DrawRect(FLinearColor(0.f, 0.f, 0.f, 1.f - Left / 0.3f), 0.f, 0.f, W, H);
		return false;
	}
	if (PC->IsWinScreenOpen())
	{
		DrawWinScreen(PC, PS);
		return true;
	}

	const float Time = Film->GetTime();
	const float S = FMath::Min(W / 1280.f, H / 720.f);
	auto Shade = [&](const FLinearColor& Ink, float Alpha)
	{
		if (Alpha > 0.f) DrawRect(WithAlpha(Ink, FMath::Min(Alpha, 1.f)), 0.f, 0.f, W, H);
	};
	Shade(FLinearColor::Black, 1.f - Time / 0.45f);
	// Shot changes hide behind a short dip to black, and the dawn arrives as a flash of light.
	Shade(FLinearColor::Black, 1.f - FMath::Abs(Time - ADuckEnding::CageShot) / 0.22f);
	const FLinearColor Light(1.f, 0.93f, 0.76f);
	if (Time > ADuckEnding::CageBreaks) Shade(Light, 0.6f * (1.f - (Time - ADuckEnding::CageBreaks) / 0.5f));
	const float ToDawn = Time - ADuckEnding::DawnShot;
	Shade(Light, ToDawn < 0.f ? 1.f + ToDawn / 0.45f : 1.f - ToDawn / 1.1f);

	const float Bar = 84.f * S * EaseOutCubic(Time / 0.5f);
	DrawRect(FLinearColor::Black, 0.f, 0.f, W, Bar);
	DrawRect(FLinearColor::Black, 0.f, H - Bar, W, Bar);

	struct FLine { float From, To; const TCHAR* Title; const TCHAR* Text; };
	const FLine Lines[] = {
		{0.6f, ADuckEnding::CageShot - 0.3f, TEXT("MALCOR HAS FALLEN"), TEXT("The crow king's reign is over.")},
		{ADuckEnding::CageBreaks + 0.4f, ADuckEnding::DawnShot - 0.4f, TEXT(""), TEXT("Without his curse, the cage breaks.")},
		{ADuckEnding::DawnShot + 0.8f, ADuckEnding::Length - 0.1f, TEXT("THE GOLDEN EGG IS FREE"), TEXT("Morning returns to the ponds, and every duck in the land wakes up.")}};
	for (const FLine& Line : Lines)
	{
		const float Alpha = FMath::Min((Time - Line.From) / 0.5f, (Line.To - Time) / 0.4f);
		if (Alpha <= 0.f) continue;
		const float A = FMath::Min(Alpha, 1.f);
		const bool bTitle = Line.Title[0] != 0;
		if (bTitle) DrawCombatLabel(Line.Title, BurnishedGold(A), W * 0.5f, H - 146.f * S, W * 0.9f, 38.f * S, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
		DrawCombatLabel(Line.Text, ParchmentIvory(A), W * 0.5f, H - (bTitle ? 103.f : 112.f) * S, W * 0.9f, 20.f * S, EDuckTextAlign::Center, EDuckTextStyle::MenuSerif);
	}

	const float X = W - 40.f * S, Y = H - 42.f * S;
	DrawCombatLabel(TEXT("Hold [Space] to skip"), MutedStone(Film->SkipHold > 0.f ? 1.f : 0.75f), X, Y, 300.f * S, 15.f * S, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
	if (Film->SkipHold > 0.f) DrawRect(BurnishedGold(), X - 160.f * S, Y + 14.f * S, 160.f * S * Film->SkipHold, 3.f * S);
	return true;
}

void ADuckHUD::DrawWinScreen(ADuckPlayerController* PC, ADuckPlayerState* PS)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const auto* Relics = PS ? PS->GetRelicComponent() : nullptr;
	if (!GS || !Relics || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now - HavenLastDraw > 0.25)
	{
		HavenFocus = 0;
		HavenButtons.Reset();
	}
	HavenLastDraw = Now;

	TArray<const ADuckPlayerState*> Party;
	for (const APlayerState* Member : GS->PlayerArray)
	{
		if (const auto* Duck = Cast<ADuckPlayerState>(Member)) Party.Add(Duck);
	}
	const bool bParty = Party.Num() > 1;
	const bool bMayEnd = !PC->IsInParty() || PC->IsPartyHost();
	const float PartyH = bParty ? 34.f + 34.f * Party.Num() : 0.f;

	int32 Held = 0;
	for (const FDuckRelicEntry& Entry : Relics->Relics.Entries) Held += Entry.Relic ? Entry.StackCount : 0;
	constexpr int32 Columns = 16;
	const int32 Kinds = Relics->Relics.Entries.Num();
	const int32 Rows = FMath::Clamp(FMath::DivideAndRoundUp(Kinds, Columns), 0, 3);
	const float RelicH = Rows ? 14.f + 54.f * Rows : 0.f;

	FHavenPanel Panel(*this, PC, 940.f, 330.f + PartyH + RelicH, 0.25f);
	const float Mid = Panel.W * 0.5f;
	const int32 Loop = 1 + (GS->StageIndex - 1) / DuckCampaign::Length;
	Panel.Label(TEXT("VICTORY"), Mid, 50.f, 880.f, 46.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
	Panel.Label(Loop > 1 ? FString::Printf(TEXT("Loop %d complete. Malcor has fallen once more, and the Golden Egg is free."), Loop) :
		FString(TEXT("Malcor has fallen, and the Golden Egg is free.")), Mid, 92.f, 880.f, 18.f, ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::MenuSerif);
	DrawInkRule(Panel.X + 24.f * Panel.S, Panel.Y + 116.f * Panel.S, (Panel.W - 48.f) * Panel.S, AgedGold(0.7f));

	const int32 Seconds = FMath::RoundToInt(PC->GetEndingRunTime());
	const TPair<const TCHAR*, FString> Cards[] = {
		{TEXT("RUN TIME"), Seconds >= 3600 ? FString::Printf(TEXT("%d:%02d:%02d"), Seconds / 3600, Seconds / 60 % 60, Seconds % 60) : FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60)},
		{TEXT("STAGE"), FString::FromInt(GS->StageIndex)},
		{TEXT("LEVEL"), FString::FromInt(PS->GetRunLevel())},
		{TEXT("FOES DEFEATED"), FString::FromInt(PS->GetKills())},
		{TEXT("RELICS"), FString::FromInt(Held)}};
	constexpr float CardW = 168.f, Step = 178.f;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Cards); ++I)
	{
		const float L = Mid - 0.5f * (Step * UE_ARRAY_COUNT(Cards) - 10.f) + I * Step;
		Panel.Rect(L, 132.f, CardW, 82.f, InkRecessed(0.9f));
		Panel.Rect(L, 132.f, CardW, 2.f, AgedGold(0.8f));
		Panel.Label(Cards[I].Value, L + CardW * 0.5f, 164.f, CardW - 12.f, 30.f, ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::HudNumeric);
		Panel.Label(Cards[I].Key, L + CardW * 0.5f, 197.f, CardW - 12.f, 12.f, MutedStone(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	}

	float T = 228.f;
	if (Rows)
	{
		const int32 Shown = FMath::Min(Kinds, Rows * Columns);
		for (int32 I = 0; I < Shown; ++I)
		{
			const FDuckRelicEntry& Entry = Relics->Relics.Entries[I];
			if (!Entry.Relic) continue;
			const int32 InRow = FMath::Min(Columns, Shown - I / Columns * Columns);
			const float L = Mid - InRow * 27.f + (I % Columns) * 54.f;
			const float Top = T + I / Columns * 54.f;
			DrawRelicIconOrEmblem(Entry.Relic, Panel.X + L * Panel.S, Panel.Y + Top * Panel.S, 48.f * Panel.S);
			if (Entry.StackCount > 1) Panel.Label(FString::Printf(TEXT("x%d"), Entry.StackCount), L + 47.f, Top + 40.f, 44.f, 12.f, ParchmentIvory(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		}
		T += RelicH;
	}
	if (bParty)
	{
		const float L = 60.f, R = Panel.W - 60.f;
		Panel.Label(TEXT("PARTY"), L, T + 12.f, 300.f, 14.f, AgedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		Panel.Label(TEXT("LEVEL"), R - 170.f, T + 12.f, 100.f, 12.f, MutedStone(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		Panel.Label(TEXT("FOES DEFEATED"), R, T + 12.f, 140.f, 12.f, MutedStone(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		T += 28.f;
		for (const ADuckPlayerState* Member : Party)
		{
			const auto* Class = Member->GetSelectedClass();
			Panel.Rect(L - 10.f, T, R - L + 20.f, 30.f, Member == PS ? AgedGold(0.16f) : InkRecessed(0.6f));
			Panel.Label(Member->GetPlayerName(), L, T + 15.f, 300.f, 16.f, ParchmentIvory());
			if (Class) Panel.Label(Class->DisplayName.ToString(), L + 330.f, T + 15.f, 240.f, 15.f, MutedStone());
			Panel.Label(FString::FromInt(Member->GetRunLevel()), R - 170.f, T + 15.f, 100.f, 16.f, ParchmentIvory(), EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
			Panel.Label(FString::FromInt(Member->GetKills()), R, T + 15.f, 100.f, 16.f, ParchmentIvory(), EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
			T += 34.f;
		}
		T += 6.f;
	}

	const float ButtonT = Panel.H - 88.f;
	if (Panel.Button(bMayEnd ? Mid - 290.f : Mid - 140.f, ButtonT, 280.f, 46.f, TEXT("Keep going"), true, true))
	{
		PC->CloseWinScreen();
		return;
	}
	if (bMayEnd && Panel.Button(Mid + 10.f, ButtonT, 280.f, 46.f, TEXT("End the run here"), true))
	{
		PC->CloseWinScreen();
		PC->ServerReturnToMainMenu();
		return;
	}
	Panel.Label(FString::Printf(TEXT("Keep going: take your loot, visit Duck Haven and start loop %d against stronger foes.%s"), Loop + 1,
		bMayEnd ? TEXT("") : TEXT(" The host can end the run.")), Mid, Panel.H - 22.f, 890.f, 14.f, MutedStone(), EDuckTextAlign::Center);
}
