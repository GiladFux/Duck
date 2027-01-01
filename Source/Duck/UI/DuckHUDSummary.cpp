// The end of a run: one roomy page alone, one column per player in a party. Draws the server's snapshot and nothing else.
#include "UI/DuckHUDMenuSpace.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Core/DuckSkins.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckStageThemeData.h"

namespace
{
	const FLinearColor LabelInk = Reed();
	const FLinearColor FallenRed = SRGB(246, 132, 114);

	/** bShort for narrow columns */
	FString Amount(double Value, bool bShort = false)
	{
		if (Value >= 1e9) return FString::Printf(TEXT("%.2fB"), Value / 1e9);
		if (Value >= (bShort ? 1e6 : 1e7)) return FString::Printf(TEXT("%.2fM"), Value / 1e6);
		return FText::AsNumber(FMath::RoundToInt64(Value)).ToString();
	}

	FString Clock(float Seconds)
	{
		const int32 All = FMath::Max(0, FMath::FloorToInt(Seconds));
		return All >= 3600 ? FString::Printf(TEXT("%d:%02d:%02d"), All / 3600, All / 60 % 60, All % 60) : FString::Printf(TEXT("%d:%02d"), All / 60, All % 60);
	}

	FString ChampionOf(const FDuckRunSummaryRow& Row)
	{
		const FDuckSkinDef* Default = DuckSkins::Find(Row.ClassId);
		return Default ? Default->DisplayName : FString(TEXT("Duck"));
	}

	struct FStatLine
	{
		const TCHAR* Label;
		double (*Read)(const FDuckRunStats&);
		bool bPraise;	// The party's best is worth marking
	};
	const FStatLine PartyLines[] = {
		{ TEXT("Boss damage"), [](const FDuckRunStats& R) { return double(R.BossDamage); }, true },
		{ TEXT("Biggest hit"), [](const FDuckRunStats& R) { return double(R.BiggestHit); }, true },
		{ TEXT("Kills"), [](const FDuckRunStats& R) { return double(R.Kills); }, true },
		{ TEXT("Elite kills"), [](const FDuckRunStats& R) { return double(R.Elites); }, true },
		{ TEXT("Damage taken"), [](const FDuckRunStats& R) { return double(R.DamageTaken); }, false },
		{ TEXT("Times downed"), [](const FDuckRunStats& R) { return double(R.Downs); }, false },
		{ TEXT("Revives"), [](const FDuckRunStats& R) { return double(R.Revives); }, true },
		{ TEXT("Chests"), [](const FDuckRunStats& R) { return double(R.Chests); }, true },
		{ TEXT("Gold earned"), [](const FDuckRunStats& R) { return double(R.GoldEarned); }, false },
		{ TEXT("Events won"), [](const FDuckRunStats& R) { return double(R.Events); }, true },
	};

	/** The rows leading a stat. Empty when nobody did any of it or when everyone did the same. */
	TArray<int32> Leaders(const TArray<FDuckRunSummaryRow>& Rows, double (*Read)(const FDuckRunStats&))
	{
		double Best = 0.;
		for (const auto& Row : Rows) Best = FMath::Max(Best, Read(Row.Stats));
		TArray<int32> Out;
		for (int32 I = 0; I < Rows.Num() && Best >= 0.5; ++I) if (Read(Rows[I].Stats) >= Best) Out.Add(I);
		if (Out.Num() == Rows.Num()) Out.Reset();
		return Out;
	}

	/** One short honour at most for each player, the weightiest first. */
	TArray<const TCHAR*> PickAwards(const TArray<FDuckRunSummaryRow>& Rows)
	{
		static const FStatLine Honours[] = {
			{ TEXT("Most damage"), [](const FDuckRunStats& R) { return double(R.DamageDealt); } },
			{ TEXT("Boss slayer"), [](const FDuckRunStats& R) { return double(R.BossDamage); } },
			{ TEXT("Lifesaver"), [](const FDuckRunStats& R) { return double(R.Revives); } },
			{ TEXT("Most kills"), [](const FDuckRunStats& R) { return double(R.Kills); } },
			{ TEXT("Elite hunter"), [](const FDuckRunStats& R) { return double(R.Elites); } },
			{ TEXT("Biggest hit"), [](const FDuckRunStats& R) { return double(R.BiggestHit); } },
			{ TEXT("Event champion"), [](const FDuckRunStats& R) { return double(R.Events); } },
			{ TEXT("Treasure hunter"), [](const FDuckRunStats& R) { return double(R.Chests); } },
		};
		TArray<const TCHAR*> Out;
		Out.Init(nullptr, Rows.Num());
		for (const FStatLine& Honour : Honours)
		{
			for (const int32 I : Leaders(Rows, Honour.Read))
			{
				if (Out[I]) continue;
				Out[I] = Honour.Label;
				break;
			}
		}
		return Out;
	}
}

void ADuckHUD::DrawRunSummary(ADuckPlayerController* PC)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!PC || !GS || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f || GS->LastRun.Rows.IsEmpty()) return;
	const FDuckRunSummary& Run = GS->LastRun;

	constexpr float PanelW = 1208.f;
	constexpr float PanelH = 684.f;
	constexpr float Left = 48.f;
	constexpr float Right = PanelW - 48.f;
	const float Age = float(FPlatformTime::Seconds() - PC->SummaryOpenedAt);
	const float Rise = 1.f - EaseOutCubic(Age / 0.35f);
	const float Count = EaseOutCubic((Age - 0.1f) / 0.9f);	// Totals count up as the page arrives
	const float S = FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 720.f);
	const FMenuSpace U(*this, (Canvas->ClipX - PanelW * S) * 0.5f, (Canvas->ClipY - PanelH * S) * 0.5f + Rise * 26.f * S, S, PC);
	// A lost run gets a chestnut head, a won one the drake's green.
	DrawRect(PondShade(0.62f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawMallardBoard(U.X, U.Y, PanelW * S, PanelH * S, 106.f * S, Run.bVictory ? BottleLit() : Chestnut(), Bottle(0.985f));

	// --- Header ---
	U.Text(Run.bVictory ? TEXT("You won") : TEXT("You fell"), Left, 40.f, 40.f, 520.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	U.Text(Run.bVictory ? FString(TEXT("Malcor is beaten and the Egg is home")) : Run.EndedBy.IsEmpty() ? FString(TEXT("The run ends here")) : TEXT("The last blow came from ") + Run.EndedBy,
		Left, 78.f, 17.f, 520.f, Feather());
	const auto* Registry = UDuckContentRegistry::Get(this);
	const UDuckStageThemeData* Theme = Registry ? Registry->GetThemeForStage(Run.Stage) : nullptr;
	float FactX = Right;
	auto Fact = [&](const TCHAR* Label, const FString& Value, FLinearColor Ink)
	{
		const float W = FMath::Clamp(FMath::Max(U.Width(Value, 23.f, EDuckTextStyle::SectionHeader), U.Width(Label, 14.f)), 60.f, 300.f);
		U.Text(Label, FactX, 36.f, 14.f, W + 1.f, Feather(0.85f), EDuckTextAlign::Right);
		U.Text(Value, FactX, 64.f, 23.f, W + 1.f, Ink, EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
		FactX -= W + 36.f;
	};
	Fact(TEXT("Time"), Clock(Run.Seconds), Feather());
	Fact(TEXT("Stage"), Theme ? FString::Printf(TEXT("%d, %s"), Run.Stage, *Theme->DisplayName.ToString()) : FString::FromInt(Run.Stage), Feather());
	Fact(TEXT("Difficulty"), DuckScaling::DifficultyName(Run.Difficulty), Feather());

	const auto* Self = PC->GetPlayerState<ADuckPlayerState>();
	if (Run.Rows.Num() == 1) DrawSoloSummary(U, Run.Rows[0], Count);
	else DrawPartySummary(U, Run, Self ? Self->GetPlayerId() : INDEX_NONE, Count);

	// --- Footer ---
	const bool bGuest = IsPartyGuest();
	const auto Actions = ADuckPlayerController::GetSummaryActions(Run.bVictory, PartyView.bInParty, PartyView.bHost);
	if (bGuest && !Run.bVictory)
	{
		U.Pulse(Left + 24.f, 646.f, GetWorld()->GetRealTimeSeconds(), 5.f);
		U.Text(TEXT("Waiting for the host"), Left + 58.f, 646.f, 17.f, 400.f, Feather());
	}
	else
	{
		U.Text(Run.bVictory ? TEXT("Enter to continue") : TEXT("Left and Right to choose, Enter to confirm, Esc for options"), Left, 646.f, 14.5f, 480.f, Reed());
	}

	constexpr float ButtonW = 236.f;
	constexpr float ButtonH = 42.f;
	constexpr float ButtonY = 625.f;
	const float FirstX = Right - Actions.Num() * (ButtonW + 14.f) + 14.f;
	const FVector2D Mouse(U.MX, U.MY);
	const bool bMoved = !Mouse.Equals(SummaryMouse, 0.5);
	SummaryMouse = Mouse;
	const bool bClick = Age > 0.6f && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	for (int32 I = 0; I < Actions.Num(); ++I)
	{
		const float X = FirstX + I * (ButtonW + 14.f);
		const bool bOver = U.Over(X, ButtonY, ButtonW, ButtonH);
		if (bOver && bMoved) PC->SummaryFocus = I;
		const bool bLit = PC->SummaryFocus == I;
		FString Label;
		switch (Actions[I])
		{
		case EDuckSummaryAction::RiseAgain: Label = TEXT("Try again [F6]"); break;
		case EDuckSummaryAction::MainMenu: Label = PartyView.bInParty ? TEXT("To lobby [Home]") : TEXT("Main menu [Home]"); break;
		case EDuckSummaryAction::LeaveParty: Label = TEXT("Leave party"); break;
		case EDuckSummaryAction::Close: Label = Run.bVictory ? TEXT("Continue") : TEXT("Hide"); break;
		}
		U.Button(Label, X, ButtonY, ButtonW, ButtonH, 18.f, bLit, bOver);
		if (bOver && bClick)
		{
			PC->ActivateSummaryAction(Actions[I]);
			return;
		}
	}
}

void ADuckHUD::DrawSoloSummary(const FMenuSpace& U, const FDuckRunSummaryRow& Row, float Count)
{
	constexpr float Top = 126.f;
	constexpr float H = 482.f;
	const FDuckRunStats& Stats = Row.Stats;
	const FDuckSkinDef* Skin = DuckSkins::Resolve(Row.ClassId, Row.SkinId);
	auto Card = [&](float X, float W) { U.Board(Hollow(0.8f), X, Top, W, H); };

	// The hero
	constexpr float HeroX = 48.f;
	constexpr float HeroW = 316.f;
	constexpr float HeroIn = HeroX + 20.f;
	Card(HeroX, HeroW);
	U.Portrait(GetPortraitForSkin(Skin), HeroIn, Top + 20.f, HeroW - 40.f, BrassRule(), FLinearColor::White, 4.f);
	U.Text(ChampionOf(Row), HeroIn, Top + 332.f, 34.f, HeroW - 40.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	U.Text(FString::Printf(TEXT("Level %d"), Row.Level), HeroIn, Top + 372.f, 20.f, HeroW - 40.f, Feather());
	U.Text(Stats.Elites > 0 ? FString::Printf(TEXT("%s kills, %s of them elite"), *Amount(Stats.Kills), *Amount(Stats.Elites)) : Amount(Stats.Kills) + TEXT(" kills"),
		HeroIn, Top + 402.f, 18.f, HeroW - 40.f, LabelInk);

	// The numbers
	constexpr float MidX = 382.f;
	constexpr float MidW = 432.f;
	constexpr float MidIn = MidX + 28.f;
	constexpr float MidRight = MidX + MidW - 28.f;
	Card(MidX, MidW);
	U.Text(TEXT("Damage dealt"), MidIn, Top + 36.f, 18.f, MidW - 56.f, LabelInk);
	U.Text(Amount(Stats.DamageDealt * Count), MidIn, Top + 86.f, 60.f, MidW - 56.f, BillLit(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	const TPair<const TCHAR*, FString> Facts[] = {
		{ TEXT("Boss damage"), Amount(Stats.BossDamage) }, { TEXT("Biggest hit"), Amount(Stats.BiggestHit) },
		{ TEXT("Damage taken"), Amount(Stats.DamageTaken) }, { TEXT("Gold earned"), Amount(Stats.GoldEarned) },
		{ TEXT("Chests opened"), Amount(Stats.Chests) }, { TEXT("Events won"), Amount(Stats.Events) },
	};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Facts); ++I)
	{
		const float CY = Top + 168.f + I * 52.f;
		U.Fill(Seam(0.7f), MidIn, CY - 27.f, MidRight - MidIn, 2.f);
		U.Text(Facts[I].Key, MidIn, CY, 18.f, 200.f, LabelInk);
		U.Text(Facts[I].Value, MidRight, CY, 24.f, 170.f, Feather(), EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
	}

	// The relic that did the most
	constexpr float RelicX = 832.f;
	constexpr float RelicW = 328.f;
	constexpr float RelicIn = RelicX + 28.f;
	constexpr float RelicRoom = RelicW - 56.f;
	constexpr float Icon = 172.f;
	const auto* Registry = UDuckContentRegistry::Get(this);
	const UDuckRelicData* Relic = Registry && !Row.BestRelic.IsNone() ? Registry->FindRelic(Row.BestRelic) : nullptr;
	Card(RelicX, RelicW);
	U.Text(TEXT("Best relic"), RelicIn, Top + 36.f, 18.f, RelicRoom, LabelInk);
	if (!Relic)
	{
		U.Text(TEXT("None this time"), RelicIn, Top + 82.f, 26.f, RelicRoom, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Paragraph(TEXT("No relic dealt damage."), RelicIn, Top + 116.f, 16.f, 21.f, RelicRoom, 2, LabelInk);
		return;
	}
	DrawRelicIconOrEmblem(Relic, U.X + RelicIn * U.S, U.Y + (Top + 64.f) * U.S, Icon * U.S);
	U.Text(Relic->DisplayName.ToString(), RelicIn, Top + 268.f, 28.f, RelicRoom, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Text(DuckColors::GetRarityName(Relic->Rarity), RelicIn, Top + 300.f, 16.f, RelicRoom, GetRichRarityColor(Relic->Rarity));
	U.Text(Amount(Row.BestRelicDamage * Count), RelicIn, Top + 358.f, 38.f, RelicRoom, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	const float Share = Stats.DamageDealt > 0.f ? Row.BestRelicDamage / Stats.DamageDealt : 0.f;
	U.Text(Share >= 0.01f ? FString::Printf(TEXT("damage, %d%% of the total"), FMath::RoundToInt(Share * 100.f)) : FString(TEXT("damage")), RelicIn, Top + 396.f, 16.f, RelicRoom, LabelInk);
	DrawProgressBar(U.X + RelicIn * U.S, U.Y + (Top + 424.f) * U.S, RelicRoom * U.S, 12.f * U.S, FMath::Clamp(Share * Count, 0.f, 1.f), Bill(), PondShade(1.f), TEXT(""), 0);
}

void ADuckHUD::DrawPartySummary(const FMenuSpace& U, const FDuckRunSummary& Run, int32 SelfId, float Count)
{
	constexpr float Top = 122.f;
	constexpr float H = 492.f;
	constexpr float Gap = 14.f;
	constexpr float Room = 1112.f;
	const auto& Rows = Run.Rows;
	const float W = FMath::Min(330.f, (Room - Gap * (Rows.Num() - 1)) / Rows.Num());
	const float FirstX = 48.f + (Room - W * Rows.Num() - Gap * (Rows.Num() - 1)) * 0.5f;
	const float Pad = W > 200.f ? 14.f : 10.f;
	const bool bNarrow = W <= 200.f;
	// One size for every label, whatever the column's width
	const float LabelPt = FMath::Min(14.5f, 14.5f * (W - Pad * 2.f) * 0.56f / U.Width(TEXT("Times downed"), 14.5f));
	const float Face = W > 200.f ? 74.f : 54.f;
	const auto Awards = PickAwards(Rows);
	const auto* Registry = UDuckContentRegistry::Get(this);

	double Total = 0.;
	for (const auto& Row : Rows) Total += Row.Stats.DamageDealt;
	TArray<int32> Best[UE_ARRAY_COUNT(PartyLines)];
	for (int32 Line = 0; Line < UE_ARRAY_COUNT(PartyLines); ++Line) if (PartyLines[Line].bPraise) Best[Line] = Leaders(Rows, PartyLines[Line].Read);

	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const FDuckRunSummaryRow& Row = Rows[I];
		const FDuckSkinDef* Skin = DuckSkins::Resolve(Row.ClassId, Row.SkinId);
		const bool bSelf = Row.PlayerId == SelfId;
		const float X = FirstX + I * (W + Gap);
		const float InX = X + Pad;
		const float InW = W - Pad * 2.f;

		U.Board(bSelf ? BottleLit() : Hollow(0.84f), X, Top, W, H, bSelf ? 4.f : 0.f);
		if (bSelf) U.Fill(BrassRule(0.90f), X + 12.f, Top + 2.f, W - 24.f, 2.5f);

		// Who
		U.Portrait(GetPortraitForSkin(Skin), InX, Top + 14.f, Face, bSelf ? Bill() : BrassRule(0.85f), Row.bLeft ? SRGB(120, 120, 128) : FLinearColor::White);
		const float NameX = InX + Face + 11.f;
		const float NameW = InW - Face - 11.f;
		U.Name(CleanPlayerName(Row.Name), NameX, Top + 27.f, 19.f, NameW, Feather(), EDuckTextStyle::SectionHeader);
		U.Text(ChampionOf(Row), NameX, Top + 51.f, 15.f, NameW, LabelInk);
		U.Text(Row.bLeft ? FString(TEXT("Left early")) : FString::Printf(TEXT("Level %d"), Row.Level), NameX, Top + 72.f, 15.f, NameW, Row.bLeft ? FallenRed : LabelInk);

		// What they led in
		if (Awards[I])
		{
			U.Board(Bill(), InX, Top + 97.f, InW, 26.f);
			U.Text(Awards[I], X + W * 0.5f, Top + 110.f, 15.f, InW - 12.f, Bark(), EDuckTextAlign::Center);
		}

		// Damage and the share of it
		const double Damage = Row.Stats.DamageDealt;
		const float Share = Total > 0. ? float(Damage / Total) : 0.f;
		U.Text(TEXT("Damage"), InX, Top + 139.f, 14.f, InW * 0.6f, LabelInk);
		U.Text(Damage > 0. && Share < 0.01f ? FString(TEXT("<1%")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Share * 100.f)), InX + InW, Top + 139.f, 15.f, InW * 0.35f, Feather(), EDuckTextAlign::Right);
		U.Text(Amount(Damage * Count), InX, Top + 168.f, 30.f, InW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		DrawProgressBar(U.X + InX * U.S, U.Y + (Top + 191.f) * U.S, InW * U.S, 11.f * U.S, FMath::Clamp(Share * Count, 0.f, 1.f), Bill(), PondShade(1.f), TEXT(""), 0);

		// Everything else
		for (int32 Line = 0; Line < UE_ARRAY_COUNT(PartyLines); ++Line)
		{
			const float CY = Top + 219.f + Line * 20.f;
			if (Line % 2 == 0) U.Fill(PondShade(0.28f), X + 6.f, CY - 10.f, W - 12.f, 20.f);
			const bool bBest = Best[Line].Contains(I);
			const double Value = PartyLines[Line].Read(Row.Stats);
			U.Text(PartyLines[Line].Label, InX, CY, LabelPt, InW * 0.58f, LabelInk);
			U.Text(Amount(Value, bNarrow), InX + InW, CY, bNarrow ? 14.f : 15.5f, InW * 0.41f, bBest ? BillLit() : Value > 0. ? Feather() : Faded(), EDuckTextAlign::Right,
				bBest ? EDuckTextStyle::SectionHeader : EDuckTextStyle::MenuText);
		}

		// Best relic
		constexpr float RelicY = Top + 418.f;
		constexpr float Icon = 50.f;
		const UDuckRelicData* Relic = Registry && !Row.BestRelic.IsNone() ? Registry->FindRelic(Row.BestRelic) : nullptr;
		const FLinearColor RelicTint = Relic ? GetRichRarityColor(Relic->Rarity) : Reed();
		U.Board(PondShade(0.62f), X + 6.f, RelicY, W - 12.f, 66.f);
		const float TextX = InX + Icon + 13.f;
		const float TextW = X + W - 14.f - TextX;
		if (Relic)
		{
			DrawRelicIconOrEmblem(Relic, U.X + (InX + 2.f) * U.S, U.Y + (RelicY + 9.f) * U.S, Icon * U.S);
			U.Text(TEXT("Best relic"), TextX, RelicY + 13.f, 13.f, TextW, LabelInk);
			U.Text(Relic->DisplayName.ToString(), TextX, RelicY + 33.f, 16.f, TextW, RelicTint, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(Amount(Row.BestRelicDamage, bNarrow) + TEXT(" damage"), TextX, RelicY + 54.f, 14.5f, TextW, Feather());
		}
		else
		{
			U.Text(TEXT("Best relic"), InX, RelicY + 23.f, 13.f, InW, LabelInk);
			U.Text(bNarrow ? TEXT("None") : TEXT("None dealt damage"), InX, RelicY + 45.f, 14.5f, InW, Feather());
		}
	}
}
