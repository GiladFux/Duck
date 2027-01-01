#include "Character/DuckCharacterClassData.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckEnding.h"
#include "Core/DuckBossFilm.h"
#include "Boss/DuckBossCharacter.h"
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
		{0.6f, ADuckEnding::CageShot - 0.3f, TEXT("Malcor has fallen"), TEXT("The crow king's reign is over.")},
		{ADuckEnding::CageBreaks + 0.4f, ADuckEnding::DawnShot - 0.4f, TEXT(""), TEXT("Without his curse, the cage breaks.")},
		{ADuckEnding::DawnShot + 0.8f, ADuckEnding::Length - 0.1f, TEXT("The Golden Egg is free"), TEXT("Morning returns to the ponds, and every duck in the land wakes up.")}};
	for (const FLine& Line : Lines)
	{
		const float Alpha = FMath::Min((Time - Line.From) / 0.5f, (Line.To - Time) / 0.4f);
		if (Alpha <= 0.f) continue;
		const float A = FMath::Min(Alpha, 1.f);
		// In the black bar, where nothing glows behind it
		const bool bTitle = Line.Title[0] != 0;
		if (bTitle) DrawCombatLabel(Line.Title, BillLit(A), W * 0.5f, H - 56.f * S, W * 0.6f, 34.f * S, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
		DrawCombatLabel(Line.Text, Feather(A), W * 0.5f, H - (bTitle ? 23.f : 42.f) * S, W * 0.6f, 18.f * S, EDuckTextAlign::Center, EDuckTextStyle::MenuText);
	}

	const float X = W - 40.f * S, Y = H - 42.f * S;
	DrawCombatLabel(TEXT("Hold [Space] to skip"), Reed(Film->SkipHold > 0.f ? 1.f : 0.75f), X, Y, 300.f * S, 15.f * S, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
	if (Film->SkipHold > 0.f) DrawProgressBar(X - 160.f * S, Y + 13.f * S, 160.f * S, 5.f * S, Film->SkipHold, BillLit(), Hollow(0.85f), TEXT(""), 0);
	return true;
}

bool ADuckHUD::DrawBossFilm(ADuckPlayerController* PC)
{
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float S = FMath::Min(W / 1280.f, H / 720.f);
	const ADuckBossFilm* Film = PC->GetBossFilm();
	if (!Film)
	{
		if (PC->IsWaitingForBossFilm() && PC->IsInParty())
			DrawCombatLabel(TEXT("Waiting for the others to finish watching"), Feather(), W * .5f, H * .3f, W * .7f, 20.f * S, EDuckTextAlign::Center, EDuckTextStyle::MenuText);
		return false;
	}
	const float Time = Film->GetTime();
	auto Shade = [&](const FLinearColor& Ink, float Alpha) { if (Alpha > 0.f) DrawRect(WithAlpha(Ink, FMath::Min(Alpha, 1.f)), 0.f, 0.f, W, H); };
	Shade(FLinearColor::Black, 1.f - Time / .8f);
	Shade(FLinearColor::Black, 1.f - FMath::Abs(Time - ADuckBossFilm::ThroneShot) / .2f);
	// His eyes open, and he hits the floor.
	Shade(FLinearColor(1.f, .1f, .16f), .22f * (Time > ADuckBossFilm::Wakes ? 1.f - (Time - ADuckBossFilm::Wakes) / .35f : 0.f));
	Shade(FLinearColor(.9f, .84f, 1.f), .5f * (Time > ADuckBossFilm::Lands ? 1.f - (Time - ADuckBossFilm::Lands) / .3f : 0.f));

	const float Away = FMath::Clamp((Time - ADuckBossFilm::Length + .35f) / .35f, 0.f, 1.f);
	const float Bar = 84.f * S * EaseOutCubic(Time / .5f) * (1.f - Away);
	DrawRect(FLinearColor::Black, 0.f, 0.f, W, Bar);
	DrawRect(FLinearColor::Black, 0.f, H - Bar, W, Bar);
	struct FLine { float From, To; const TCHAR* Text; };
	const FLine Lines[] = {{.8f, ADuckBossFilm::ThroneShot - .2f, TEXT("He stole the sun from the ponds and hung it over his chair.")},
		{ADuckBossFilm::Wakes + .25f, ADuckBossFilm::Rises + .6f, TEXT("Somebody has come to take it back.")}};
	for (const FLine& Line : Lines)
	{
		const float A = FMath::Min3(1.f, (Time - Line.From) / .5f, (Line.To - Time) / .4f);
		if (A > 0.f) DrawCombatLabel(Line.Text, Feather(A), W * .5f, H - 42.f * S, W * .6f, 19.f * S, EDuckTextAlign::Center, EDuckTextStyle::MenuText);
	}
	// His name, large, while he roars
	if (const float A = FMath::Min(1.f, (Time - ADuckBossFilm::Roars) / .25f) * (1.f - Away); A > 0.f)
	{
		FString Name = ADuckBossCharacter::GetStageBossTitle(5), Rank;
		if (Name.Split(TEXT(","), &Name, &Rank)) Rank.TrimStartInline();
		if (Rank.Len()) Rank[0] = FChar::ToUpper(Rank[0]);
		const float X = 92.f * S, Y = H - 212.f * S, Slide = 46.f * S * (1.f - EaseOutCubic((Time - ADuckBossFilm::Roars) / .4f));
		DrawRect(FLinearColor(1.f, .10f, .18f, A), X, Y + 48.f * S, FMath::Min(1.f, (Time - ADuckBossFilm::Roars) / .5f) * 330.f * S, 3.f * S);
		DrawCombatLabel(Name, Feather(A), X - Slide, Y, W * .6f, 76.f * S, EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		DrawCombatLabel(Rank, BillLit(A), X + Slide, Y + 74.f * S, W * .6f, 30.f * S, EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	}
	if (Away <= 0.f)
	{
		const float X = W - 40.f * S, Y = H - 42.f * S;
		DrawCombatLabel(TEXT("Hold [Space] to skip"), Reed(Film->SkipHold > 0.f ? 1.f : .75f), X, Y, 300.f * S, 15.f * S, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		if (Film->SkipHold > 0.f) DrawProgressBar(X - 160.f * S, Y + 13.f * S, 160.f * S, 5.f * S, Film->SkipHold, BillLit(), Hollow(.85f), TEXT(""), 0);
	}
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

	FHavenPanel Panel(*this, PC, 940.f, 330.f + PartyH + RelicH, 114.f, 0.25f);
	const float Mid = Panel.W * 0.5f;
	const int32 Loop = 1 + (GS->StageIndex - 1) / DuckCampaign::Length;
	Panel.Label(TEXT("You won"), 40.f, 44.f, 860.f, 46.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	Panel.Label(Loop > 1 ? FString::Printf(TEXT("Loop %d complete. Malcor has fallen once more, and the Golden Egg is free."), Loop) :
		FString(TEXT("Malcor has fallen, and the Golden Egg is free.")), 40.f, 88.f, 860.f, 18.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::MenuText);

	const int32 Seconds = FMath::RoundToInt(PC->GetEndingRunTime());
	const TPair<const TCHAR*, FString> Cards[] = {
		{TEXT("Run time"), Seconds >= 3600 ? FString::Printf(TEXT("%d:%02d:%02d"), Seconds / 3600, Seconds / 60 % 60, Seconds % 60) : FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60)},
		{TEXT("Stage"), FString::FromInt(GS->StageIndex)},
		{TEXT("Level"), FString::FromInt(PS->GetRunLevel())},
		{TEXT("Enemies beaten"), FString::FromInt(PS->GetKills())},
		{TEXT("Relics"), FString::FromInt(Held)}};
	constexpr float CardW = 168.f, Step = 178.f;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Cards); ++I)
	{
		const float L = Mid - 0.5f * (Step * UE_ARRAY_COUNT(Cards) - 10.f) + I * Step;
		Panel.Label(Cards[I].Key, L, 142.f, CardW - 12.f, 15.f, Reed());
		Panel.Label(Cards[I].Value, L, 178.f, CardW - 12.f, 36.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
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
			if (Entry.StackCount > 1) Panel.Label(FString::Printf(TEXT("x%d"), Entry.StackCount), L + 47.f, Top + 40.f, 44.f, 12.f, Feather(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		}
		T += RelicH;
	}
	if (bParty)
	{
		const float L = 60.f, R = Panel.W - 60.f;
		Panel.Label(TEXT("Party"), L, T + 12.f, 300.f, 17.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		Panel.Label(TEXT("Level"), R - 170.f, T + 12.f, 100.f, 13.f, Reed(), EDuckTextAlign::Right);
		Panel.Label(TEXT("Enemies beaten"), R, T + 12.f, 140.f, 13.f, Reed(), EDuckTextAlign::Right);
		T += 28.f;
		for (const ADuckPlayerState* Member : Party)
		{
			const auto* Class = Member->GetSelectedClass();
			Panel.Board(L - 10.f, T, R - L + 20.f, 30.f, Member == PS ? BottleLit() : Hollow(0.72f));
			Panel.Label(Member->GetPlayerName(), L, T + 15.f, 300.f, 16.f, Feather());
			if (Class) Panel.Label(Class->DisplayName.ToString(), L + 330.f, T + 15.f, 240.f, 15.f, Reed());
			Panel.Label(FString::FromInt(Member->GetRunLevel()), R - 170.f, T + 15.f, 100.f, 16.f, Feather(), EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
			Panel.Label(FString::FromInt(Member->GetKills()), R, T + 15.f, 100.f, 16.f, Feather(), EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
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
		bMayEnd ? TEXT("") : TEXT(" The host can end the run.")), Mid, Panel.H - 22.f, 890.f, 14.f, Reed(), EDuckTextAlign::Center);
}
