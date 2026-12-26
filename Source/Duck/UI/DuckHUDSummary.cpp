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
	const FLinearColor LabelInk = SRGB(196, 187, 168);
	const FLinearColor FallenRed = SRGB(238, 112, 94);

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
			{ TEXT("MOST DAMAGE"), [](const FDuckRunStats& R) { return double(R.DamageDealt); } },
			{ TEXT("BOSS SLAYER"), [](const FDuckRunStats& R) { return double(R.BossDamage); } },
			{ TEXT("LIFESAVER"), [](const FDuckRunStats& R) { return double(R.Revives); } },
			{ TEXT("MOST KILLS"), [](const FDuckRunStats& R) { return double(R.Kills); } },
			{ TEXT("ELITE HUNTER"), [](const FDuckRunStats& R) { return double(R.Elites); } },
			{ TEXT("BIGGEST HIT"), [](const FDuckRunStats& R) { return double(R.BiggestHit); } },
			{ TEXT("EVENT CHAMPION"), [](const FDuckRunStats& R) { return double(R.Events); } },
			{ TEXT("TREASURE HUNTER"), [](const FDuckRunStats& R) { return double(R.Chests); } },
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
	DrawEngravedPanel(U.X, U.Y, S, PanelW, PanelH);

	// --- Header ---
	const FLinearColor Mood = Run.bVictory ? BurnishedGold() : FallenRed;
	U.Down(WithAlpha(Mood, 0.13f), WithAlpha(Mood, 0.f), 14.f, 14.f, PanelW - 28.f, 88.f);
	U.Text(Run.bVictory ? TEXT("D A W N   R E S T O R E D") : TEXT("F A L L E N"), Left, 42.f, 32.f, 560.f, Mood, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Text(Run.bVictory ? FString(TEXT("Malcor is beaten and the Egg is home")) : Run.EndedBy.IsEmpty() ? FString(TEXT("The run ends here")) : TEXT("The last blow came from ") + Run.EndedBy,
		Left, 82.f, 17.f, 560.f, ParchmentIvory());
	const auto* Registry = UDuckContentRegistry::Get(this);
	const UDuckStageThemeData* Theme = Registry ? Registry->GetThemeForStage(Run.Stage) : nullptr;
	float FactX = Right;
	auto Fact = [&](const TCHAR* Label, const FString& Value, FLinearColor Ink)
	{
		const float W = FMath::Clamp(FMath::Max(U.Width(Value, 23.f, EDuckTextStyle::SectionHeader), U.Width(Label, 13.f, EDuckTextStyle::BadgeCompact)), 60.f, 300.f);
		U.Text(Label, FactX, 42.f, 13.f, W + 1.f, MutedStone(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		U.Text(Value, FactX, 70.f, 23.f, W + 1.f, Ink, EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
		FactX -= W + 22.f;
		U.Fill(AgedGold(0.3f), FactX, 36.f, 1.f, 46.f);
		FactX -= 22.f;
	};
	Fact(TEXT("TIME"), Clock(Run.Seconds), ParchmentIvory());
	Fact(TEXT("STAGE"), Theme ? FString::Printf(TEXT("%d  ·  %s"), Run.Stage, *Theme->DisplayName.ToString()) : FString::FromInt(Run.Stage), ParchmentIvory());
	Fact(TEXT("DIFFICULTY"), DuckScaling::DifficultyName(Run.Difficulty), DifficultyInk(Run.Difficulty));
	U.Divider(Left, 106.f, Right - Left);

	const auto* Self = PC->GetPlayerState<ADuckPlayerState>();
	if (Run.Rows.Num() == 1) DrawSoloSummary(U, Run.Rows[0], Count);
	else DrawPartySummary(U, Run, Self ? Self->GetPlayerId() : INDEX_NONE, Count);

	// --- Footer ---
	const bool bGuest = IsPartyGuest();
	const auto Actions = ADuckPlayerController::GetSummaryActions(Run.bVictory, PartyView.bInParty, PartyView.bHost);
	U.Divider(Left, 623.f, Right - Left);
	if (bGuest && !Run.bVictory)
	{
		U.Pulse(Left + 24.f, 649.f, GetWorld()->GetRealTimeSeconds(), 5.f);
		U.Text(TEXT("Waiting for the host"), Left + 58.f, 649.f, 17.f, 400.f, ParchmentIvory());
	}
	else
	{
		U.Text(Run.bVictory ? TEXT("Enter to continue") : TEXT("Left and Right to choose, Enter to confirm, Esc for options"), Left, 649.f, 14.5f, 480.f, MutedStone());
	}

	constexpr float ButtonW = 236.f;
	constexpr float ButtonH = 34.f;
	constexpr float ButtonY = 632.f;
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
		case EDuckSummaryAction::RiseAgain: Label = TEXT("RISE AGAIN  [F6]"); break;
		case EDuckSummaryAction::MainMenu: Label = PartyView.bInParty ? TEXT("TO LOBBY  [Home]") : TEXT("MAIN MENU  [Home]"); break;
		case EDuckSummaryAction::LeaveParty: Label = TEXT("LEAVE PARTY"); break;
		case EDuckSummaryAction::Close: Label = Run.bVictory ? TEXT("CONTINUE") : TEXT("HIDE"); break;
		}
		U.Down(bLit ? AgedGold(0.24f) : InkPanel(0.90f), bLit ? AgedGold(0.46f) : InkRecessed(0.92f), X, ButtonY, ButtonW, ButtonH);
		U.Frame(bLit ? BurnishedGold() : AgedGold(0.50f), X, ButtonY, ButtonW, ButtonH, bLit ? 1.8f : 1.f);
		if (bLit) for (float Side : { 16.f, ButtonW - 16.f }) U.SolidDiamond(BurnishedGold(), X + Side, ButtonY + ButtonH * 0.5f, 4.f, 6.f);
		U.Text(Label, X + ButtonW * 0.5f, ButtonY + ButtonH * 0.5f, 18.f, ButtonW - 52.f, bLit ? SRGB(255, 236, 190) : ParchmentIvory(), EDuckTextAlign::Center);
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
	auto Card = [&](float X, float W, FLinearColor Tint)
	{
		U.Down(SRGB(26, 26, 32, 0.96f), InkRecessed(0.94f), X, Top, W, H);
		U.Down(WithAlpha(Tint, 0.15f), WithAlpha(Tint, 0.f), X, Top, W, 240.f);
		U.Frame(AgedGold(0.45f), X, Top, W, H);
	};

	// The hero
	constexpr float HeroX = 48.f;
	constexpr float HeroW = 316.f;
	constexpr float HeroMid = HeroX + HeroW * 0.5f;
	Card(HeroX, HeroW, Skin ? Skin->Primary : AgedGold());
	U.Portrait(GetPortraitForSkin(Skin), HeroX + 18.f, Top + 18.f, HeroW - 36.f, BurnishedGold());
	U.Text(ChampionOf(Row), HeroMid, Top + 332.f, 30.f, HeroW - 40.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	U.Text(FString::Printf(TEXT("Level %d"), Row.Level), HeroMid, Top + 370.f, 19.f, HeroW - 40.f, ParchmentIvory(), EDuckTextAlign::Center);
	U.Divider(HeroX + 40.f, Top + 396.f, HeroW - 80.f);
	U.Text(Amount(Stats.Kills), HeroMid, Top + 424.f, 32.f, HeroW - 40.f, ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	U.Text(Stats.Elites > 0 ? FString::Printf(TEXT("kills, %s of them elite"), *Amount(Stats.Elites)) : FString(TEXT("kills")), HeroMid, Top + 460.f, 15.f, HeroW - 40.f, LabelInk, EDuckTextAlign::Center);

	// The numbers
	constexpr float MidX = 382.f;
	constexpr float MidW = 432.f;
	constexpr float MidC = MidX + MidW * 0.5f;
	Card(MidX, MidW, AgedGold());
	U.Text(TEXT("DAMAGE DEALT"), MidC, Top + 32.f, 14.f, MidW - 40.f, LabelInk, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	U.Text(Amount(Stats.DamageDealt * Count), MidC, Top + 84.f, 58.f, MidW - 48.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	U.Divider(MidX + 40.f, Top + 134.f, MidW - 80.f);
	const TPair<const TCHAR*, FString> Tiles[] = {
		{ TEXT("Boss damage"), Amount(Stats.BossDamage) }, { TEXT("Biggest hit"), Amount(Stats.BiggestHit) },
		{ TEXT("Damage taken"), Amount(Stats.DamageTaken) }, { TEXT("Gold earned"), Amount(Stats.GoldEarned) },
		{ TEXT("Chests opened"), Amount(Stats.Chests) }, { TEXT("Events won"), Amount(Stats.Events) },
	};
	constexpr float TileW = (MidW - 48.f) * 0.5f;
	constexpr float TileH = 98.f;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Tiles); ++I)
	{
		const float X = MidX + 18.f + (I % 2) * (TileW + 12.f);
		const float Y = Top + 154.f + (I / 2) * (TileH + 9.f);
		U.Down(InkPanel(0.85f), InkRecessed(0.9f), X, Y, TileW, TileH);
		U.Frame(AgedGold(0.26f), X, Y, TileW, TileH);
		U.Text(Tiles[I].Value, X + TileW * 0.5f, Y + 37.f, 29.f, TileW - 20.f, ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		U.Text(Tiles[I].Key, X + TileW * 0.5f, Y + 75.f, 15.5f, TileW - 20.f, LabelInk, EDuckTextAlign::Center);
	}

	// The relic that did the most
	constexpr float RelicX = 832.f;
	constexpr float RelicW = 328.f;
	constexpr float RelicMid = RelicX + RelicW * 0.5f;
	constexpr float Icon = 172.f;
	const auto* Registry = UDuckContentRegistry::Get(this);
	const UDuckRelicData* Relic = Registry && !Row.BestRelic.IsNone() ? Registry->FindRelic(Row.BestRelic) : nullptr;
	const FLinearColor Tint = Relic ? GetRichRarityColor(Relic->Rarity) : MutedStone();
	Card(RelicX, RelicW, Tint);
	U.Text(TEXT("BEST RELIC"), RelicMid, Top + 32.f, 14.f, RelicW - 40.f, LabelInk, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	if (!Relic)
	{
		U.Diamond(SRGB(110, 114, 126), RelicMid, Top + 150.f, 34.f, 48.f, 1.6f);
		U.SolidDiamond(SRGB(58, 62, 74), RelicMid, Top + 150.f, 16.f, 24.f);
		U.Text(TEXT("None this time"), RelicMid, Top + 246.f, 22.f, RelicW - 40.f, ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		U.Paragraph(TEXT("No relic dealt damage."), RelicMid, Top + 280.f, 16.f, 21.f, RelicW - 60.f, 2, LabelInk, EDuckTextAlign::Center);
		return;
	}
	DrawRelicIconOrEmblem(Relic, U.X + (RelicMid - Icon * 0.5f) * U.S, U.Y + (Top + 58.f) * U.S, Icon * U.S);
	U.Text(Relic->DisplayName.ToString(), RelicMid, Top + 260.f, 27.f, RelicW - 36.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	U.Text(DuckColors::GetRarityName(Relic->Rarity).ToUpper(), RelicMid, Top + 293.f, 14.f, RelicW - 40.f, Tint, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	U.Divider(RelicX + 40.f, Top + 320.f, RelicW - 80.f);
	U.Text(Amount(Row.BestRelicDamage * Count), RelicMid, Top + 360.f, 38.f, RelicW - 40.f, ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	const float Share = Stats.DamageDealt > 0.f ? Row.BestRelicDamage / Stats.DamageDealt : 0.f;
	U.Text(Share >= 0.01f ? FString::Printf(TEXT("damage, %d%% of the total"), FMath::RoundToInt(Share * 100.f)) : FString(TEXT("damage")), RelicMid, Top + 402.f, 15.5f, RelicW - 40.f, LabelInk, EDuckTextAlign::Center);
	U.Fill(AgedGold(0.5f), RelicX + 40.f, Top + 428.f, RelicW - 80.f, 10.f);
	U.Fill(InkRecessed(1.f), RelicX + 41.f, Top + 429.f, RelicW - 82.f, 8.f);
	U.Down(Tint, ScaleRGB(Tint, 0.55f, 1.f), RelicX + 41.f, Top + 429.f, (RelicW - 82.f) * FMath::Clamp(Share * Count, 0.f, 1.f), 8.f);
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
		const FLinearColor Tint = Skin ? Skin->Primary : AgedGold();

		U.Down(SRGB(27, 27, 33, 0.97f), InkRecessed(0.95f), X, Top, W, H);
		if (!Row.bLeft) U.Down(WithAlpha(Tint, 0.17f), WithAlpha(Tint, 0.f), X, Top, W, 130.f);
		U.Frame(bSelf ? BurnishedGold() : AgedGold(0.38f), X, Top, W, H, bSelf ? 1.8f : 1.f);

		// Who
		U.Portrait(GetPortraitForSkin(Skin), InX, Top + 14.f, Face, bSelf ? BurnishedGold() : AgedGold(0.7f), Row.bLeft ? SRGB(120, 120, 128) : FLinearColor::White);
		const float NameX = InX + Face + 11.f;
		const float NameW = InW - Face - 11.f;
		U.Name(CleanPlayerName(Row.Name), NameX, Top + 27.f, 19.f, NameW, bSelf ? BurnishedGold() : ParchmentIvory(), EDuckTextStyle::SectionHeader);
		U.Text(ChampionOf(Row), NameX, Top + 51.f, 15.f, NameW, LabelInk);
		U.Text(Row.bLeft ? FString(TEXT("Left early")) : FString::Printf(TEXT("Level %d"), Row.Level), NameX, Top + 72.f, 15.f, NameW, Row.bLeft ? FallenRed : LabelInk);

		// What they led in
		if (Awards[I])
		{
			U.Across(AgedGold(0.10f), AgedGold(0.40f), X + 1.f, Top + 98.f, W * 0.5f, 25.f);
			U.Across(AgedGold(0.40f), AgedGold(0.10f), X + 1.f + W * 0.5f, Top + 98.f, W * 0.5f - 2.f, 25.f);
			const float AwardW = FMath::Min(InW - 28.f, U.Width(Awards[I], 14.5f, EDuckTextStyle::BadgeCompact));
			for (float Side : { -1.f, 1.f }) U.SolidDiamond(BurnishedGold(), X + W * 0.5f + Side * (AwardW * 0.5f + 11.f), Top + 110.5f, 3.5f, 5.5f);
			U.Text(Awards[I], X + W * 0.5f, Top + 110.5f, 14.5f, InW - 28.f, SRGB(255, 236, 190), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		}
		else U.Fill(AgedGold(0.22f), InX, Top + 110.f, InW, 1.f);

		// Damage and the share of it
		const double Damage = Row.Stats.DamageDealt;
		const float Share = Total > 0. ? float(Damage / Total) : 0.f;
		U.Text(TEXT("DAMAGE"), InX, Top + 139.f, 13.f, InW * 0.6f, LabelInk, EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
		U.Text(Damage > 0. && Share < 0.01f ? FString(TEXT("<1%")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Share * 100.f)), InX + InW, Top + 139.f, 15.f, InW * 0.35f, ParchmentIvory(), EDuckTextAlign::Right);
		U.Text(Amount(Damage * Count), InX, Top + 168.f, 30.f, InW, BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Fill(AgedGold(0.5f), InX, Top + 193.f, InW, 9.f);
		U.Fill(InkRecessed(1.f), InX + 1.f, Top + 194.f, InW - 2.f, 7.f);
		U.Down(BurnishedGold(), AgedGold(), InX + 1.f, Top + 194.f, (InW - 2.f) * Share * Count, 7.f);

		// Everything else
		for (int32 Line = 0; Line < UE_ARRAY_COUNT(PartyLines); ++Line)
		{
			const float CY = Top + 219.f + Line * 20.f;
			if (Line % 2 == 0) U.Fill(SRGB(255, 240, 210, 0.035f), X + 6.f, CY - 10.f, W - 12.f, 20.f);
			const bool bBest = Best[Line].Contains(I);
			const double Value = PartyLines[Line].Read(Row.Stats);
			U.Text(PartyLines[Line].Label, InX, CY, LabelPt, InW * 0.58f, LabelInk);
			U.Text(Amount(Value, bNarrow), InX + InW, CY, bNarrow ? 14.f : 15.5f, InW * 0.41f, bBest ? BurnishedGold() : Value > 0. ? ParchmentIvory() : WeatheredSlate(), EDuckTextAlign::Right,
				bBest ? EDuckTextStyle::SectionHeader : EDuckTextStyle::MenuSerif);
		}

		// Best relic
		constexpr float RelicY = Top + 418.f;
		constexpr float Icon = 50.f;
		const UDuckRelicData* Relic = Registry && !Row.BestRelic.IsNone() ? Registry->FindRelic(Row.BestRelic) : nullptr;
		const FLinearColor RelicTint = Relic ? GetRichRarityColor(Relic->Rarity) : MutedStone();
		U.Across(WithAlpha(RelicTint, 0.20f), WithAlpha(RelicTint, 0.02f), X + 6.f, RelicY, W - 12.f, 68.f);
		U.Frame(WithAlpha(RelicTint, 0.45f), X + 6.f, RelicY, W - 12.f, 68.f);
		const float TextX = InX + Icon + 13.f;
		const float TextW = X + W - 14.f - TextX;
		if (Relic)
		{
			DrawRelicIconOrEmblem(Relic, U.X + (InX + 2.f) * U.S, U.Y + (RelicY + 9.f) * U.S, Icon * U.S);
			U.Text(TEXT("BEST RELIC"), TextX, RelicY + 13.f, 13.f, TextW, LabelInk, EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
			U.Text(Relic->DisplayName.ToString(), TextX, RelicY + 33.f, 16.f, TextW, RelicTint, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(Amount(Row.BestRelicDamage, bNarrow) + TEXT(" damage"), TextX, RelicY + 54.f, 14.5f, TextW, ParchmentIvory());
		}
		else
		{
			U.Diamond(SRGB(110, 114, 126), InX + 27.f, RelicY + 34.f, 13.f, 19.f, 1.4f);
			U.Text(TEXT("BEST RELIC"), TextX, RelicY + 23.f, 13.f, TextW, LabelInk, EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
			U.Text(bNarrow ? TEXT("None") : TEXT("None dealt damage"), TextX, RelicY + 45.f, 14.5f, TextW, MutedStone());
		}
	}
}
