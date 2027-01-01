// The end of a run: one roomy page alone, one line per player in a party with the full table behind Details. Draws the server's snapshot and nothing else.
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
	U.Text(Run.bVictory ? TEXT("You won") : TEXT("You fell"), Left, 38.f, 50.f, 520.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	U.Text(Run.bVictory ? FString(TEXT("Malcor is beaten and the Egg is home")) : Run.EndedBy.IsEmpty() ? FString(TEXT("The run ends here")) : TEXT("The last blow came from ") + Run.EndedBy,
		Left, 85.f, 17.f, 520.f, Feather());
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
	const int32 SelfId = Self ? Self->GetPlayerId() : INDEX_NONE;
	const bool bClick = Age > 0.6f && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	if (Age < 0.3f) bSummaryDetails = false;
	if (Run.Rows.Num() == 1) DrawSoloSummary(U, Run.Rows[0], Count);
	else
	{
		if (bSummaryDetails) DrawPartyDetails(U, Run, SelfId);
		else DrawPartySummary(U, Run, SelfId, Count);
	}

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
		U.Text(Run.bVictory ? TEXT("Enter to continue") : TEXT("Arrows and Enter to choose, Esc for options"), Left, 646.f, 14.5f, 400.f, Reed());
	}

	constexpr float ButtonW = 236.f;
	constexpr float ButtonH = 42.f;
	constexpr float ButtonY = 625.f;
	const float FirstX = Right - Actions.Num() * (ButtonW + 14.f) + 14.f;
	const FVector2D Mouse(U.MX, U.MY);
	const bool bMoved = !Mouse.Equals(SummaryMouse, 0.5);
	SummaryMouse = Mouse;
	if (Run.Rows.Num() > 1)
	{
		constexpr float W = 178.f;
		const float X = FirstX - W - 14.f;
		const bool bOver = U.Over(X, ButtonY, W, ButtonH);
		U.Button(bSummaryDetails ? TEXT("[E] Overview") : TEXT("[E] Details"), X, ButtonY, W, ButtonH, 18.f, false, bOver);
		if ((bOver && bClick) || (Age > 0.6f && (PC->WasInputKeyJustPressed(EKeys::E) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Top)))) bSummaryDetails = !bSummaryDetails;
	}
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
	constexpr float Top = 130.f;
	const FDuckRunStats& Stats = Row.Stats;

	// The hero
	constexpr float HeroX = 48.f, HeroW = 330.f;
	U.Portrait(GetPortraitForSkin(DuckSkins::Resolve(Row.ClassId, Row.SkinId)), HeroX + 4.f, Top + 4.f, HeroW - 8.f, BrassRule(), FLinearColor::White, 4.f);
	U.Text(ChampionOf(Row), HeroX, Top + 366.f, 40.f, HeroW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	U.Text(FString::Printf(TEXT("Level %d"), Row.Level), HeroX, Top + 407.f, 20.f, HeroW, Feather());
	U.Text(Stats.Elites > 0 ? FString::Printf(TEXT("%s kills, %s of them elite"), *Amount(Stats.Kills), *Amount(Stats.Elites)) : Amount(Stats.Kills) + TEXT(" kills"),
		HeroX, Top + 436.f, 18.f, HeroW, LabelInk);

	// The damage, and the relic that did the most of it
	constexpr float X = 430.f, W = 1160.f - X;
	U.Text(TEXT("Damage dealt"), X, Top + 12.f, 19.f, W, LabelInk);
	U.Text(Amount(Stats.DamageDealt * Count), X, Top + 72.f, 88.f, W, BillLit(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);

	constexpr float RelicT = Top + 148.f, Icon = 128.f, TX = X + Icon + 26.f, TW = X + W - TX;
	const auto* Registry = UDuckContentRegistry::Get(this);
	const UDuckRelicData* Relic = Registry && !Row.BestRelic.IsNone() ? Registry->FindRelic(Row.BestRelic) : nullptr;
	U.Fill(BrassRule(0.5f), X, RelicT - 12.f, W, 1.5f);
	if (Relic)
	{
		DrawRelicIconOrEmblem(Relic, U.X + X * U.S, U.Y + (RelicT + 8.f) * U.S, Icon * U.S);
		U.Text(TEXT("Best relic"), TX, RelicT + 20.f, 16.f, TW, LabelInk);
		U.Text(Relic->DisplayName.ToString(), TX, RelicT + 52.f, 34.f, TW, GetRichRarityColor(Relic->Rarity), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		const float Share = Stats.DamageDealt > 0.f ? Row.BestRelicDamage / Stats.DamageDealt : 0.f;
		const FString Number = Amount(Row.BestRelicDamage * Count);
		U.Text(Number, TX, RelicT + 91.f, 24.f, TW * 0.4f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(Share >= 0.01f ? FString::Printf(TEXT("damage, %d%% of yours"), FMath::RoundToInt(Share * 100.f)) : FString(TEXT("damage")),
			TX + FMath::Min(TW * 0.4f, U.Width(Number, 24.f, EDuckTextStyle::SectionHeader)) + 10.f, RelicT + 92.f, 17.f, TW * 0.55f, LabelInk);
		DrawProgressBar(U.X + TX * U.S, U.Y + (RelicT + 116.f) * U.S, TW * U.S, 14.f * U.S, FMath::Clamp(Share * Count, 0.f, 1.f), Bill(), PondShade(1.f), TEXT(""), 0);
	}
	else
	{
		U.Text(TEXT("Best relic"), X, RelicT + 30.f, 16.f, W, LabelInk);
		U.Text(TEXT("None this time"), X, RelicT + 64.f, 34.f, W, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		U.Text(TEXT("No relic dealt damage."), X, RelicT + 100.f, 17.f, W, LabelInk);
	}

	// Six more numbers, three to a line
	constexpr float StatsT = RelicT + 160.f;
	U.Fill(BrassRule(0.5f), X, StatsT - 4.f, W, 1.5f);
	const TPair<const TCHAR*, FString> Facts[] = {
		{ TEXT("Boss damage"), Amount(Stats.BossDamage) }, { TEXT("Biggest hit"), Amount(Stats.BiggestHit) }, { TEXT("Damage taken"), Amount(Stats.DamageTaken) },
		{ TEXT("Gold earned"), Amount(Stats.GoldEarned) }, { TEXT("Chests opened"), Amount(Stats.Chests) }, { TEXT("Events won"), Amount(Stats.Events) },
	};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Facts); ++I)
	{
		constexpr float CellW = W / 3.f;
		const float In = Arrive(HashCombineFast(0x50F0u, I), 0.24f, I * 0.02f);
		if (In <= 0.f) continue;
		const float CX = X + (I % 3) * CellW + (1.f - In) * 14.f, CY = StatsT + 28.f + (I / 3) * 78.f;
		U.Text(Facts[I].Value, CX, CY, 32.f, CellW - 20.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		U.Text(Facts[I].Key, CX, CY + 31.f, 16.f, CellW - 20.f, LabelInk);
	}
}

void ADuckHUD::DrawPartySummary(const FMenuSpace& U, const FDuckRunSummary& Run, int32 SelfId, float Count)
{
	// One line for each player, the most damage first: who, how much, what for, with which relic.
	constexpr float Top = 120.f, Left = 48.f, W = 1112.f, StripH = 84.f, Bottom = 612.f;
	const auto& Rows = Run.Rows;
	const FDuckRunSummaryRow* Self = Rows.FindByPredicate([SelfId](const FDuckRunSummaryRow& Row) { return Row.PlayerId == SelfId; });
	const float RowH = FMath::Min(122.f, (Bottom - Top - (Self ? StripH : 0.f)) / Rows.Num());
	const float H = RowH - 8.f;
	const auto Awards = PickAwards(Rows);
	const auto* Registry = UDuckContentRegistry::Get(this);
	double Total = 0., Most = 1.;
	for (const auto& Row : Rows)
	{
		Total += Row.Stats.DamageDealt;
		Most = FMath::Max(Most, double(Row.Stats.DamageDealt));
	}
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const FDuckRunSummaryRow& Row = Rows[I];
		const bool bSelf = &Row == Self;
		const float In = Arrive(HashCombineFast(0x9A27u, I), 0.24f, I * 0.03f);
		if (In <= 0.f) continue;
		const float X = Left + (1.f - In) * 20.f;
		const float Y = Top + I * RowH;
		const float Mid = Y + H * 0.5f;
		const float Big = FMath::Clamp(H * 0.52f, 30.f, 42.f);
		U.Board(bSelf ? Plank() : Hollow(0.72f), X, Y, W, H, bSelf ? 3.f : 0.f);

		// Who
		const float Face = H - 14.f;
		U.Portrait(GetPortraitForSkin(DuckSkins::Resolve(Row.ClassId, Row.SkinId)), X + 18.f, Y + 6.f, Face, bSelf ? Bill() : BrassRule(0.85f), Row.bLeft ? SRGB(120, 120, 128) : FLinearColor::White, 2.f);
		const float NameX = X + 18.f + Face + 16.f;
		const float NameW = X + 318.f - NameX;
		U.Name(CleanPlayerName(Row.Name), NameX, Mid - 12.f, 23.f, NameW, Feather(), EDuckTextStyle::SectionHeader);
		U.Text(Row.bLeft ? ChampionOf(Row) + TEXT(", left early") : FString::Printf(TEXT("%s, level %d"), *ChampionOf(Row), Row.Level), NameX, Mid + 14.f, 15.f, NameW, Row.bLeft ? FallenRed : LabelInk);

		// How much. The bar compares the players, the number beside it is the share of everything.
		constexpr float DamageX = 336.f, DamageW = 372.f;
		const double Damage = Row.Stats.DamageDealt;
		const float Share = Total > 0. ? float(Damage / Total) : 0.f;
		const FString Percent = Damage > 0. && Share < 0.01f ? FString(TEXT("<1%")) : FString::Printf(TEXT("%d%%"), FMath::RoundToInt(Share * 100.f));
		U.Text(Percent, X + DamageX + 92.f, Mid - 2.f, Big, 92.f, BillLit(), EDuckTextAlign::Right, EDuckTextStyle::HeroTitle);
		const float BarX = X + DamageX + 110.f, BarW = DamageW - 110.f;
		U.Text(Amount(Damage * Count), BarX, Mid - 11.f, 20.f, BarW - 70.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(TEXT("damage"), BarX + BarW, Mid - 10.f, 14.f, 66.f, LabelInk, EDuckTextAlign::Right);
		DrawProgressBar(U.X + BarX * U.S, U.Y + (Mid + 6.f) * U.S, BarW * U.S, 12.f * U.S, FMath::Clamp(float(Damage / Most) * Count, 0.f, 1.f), bSelf ? BillLit() : Bill(0.8f), PondShade(1.f), TEXT(""), 0);

		// What for
		if (Awards[I])
		{
			U.Board(Bill(), X + 722.f, Mid - 16.f, 150.f, 31.f);
			U.Text(Awards[I], X + 797.f, Mid - 0.5f, 15.5f, 142.f, Bark(), EDuckTextAlign::Center);
		}

		// With what
		const UDuckRelicData* Relic = Registry && !Row.BestRelic.IsNone() ? Registry->FindRelic(Row.BestRelic) : nullptr;
		const float Icon = FMath::Min(H - 14.f, 54.f);
		const float RelicX = X + 884.f;
		if (Relic)
		{
			DrawRelicIconOrEmblem(Relic, U.X + RelicX * U.S, U.Y + (Mid - Icon * 0.5f - 1.f) * U.S, Icon * U.S);
			const float TX = RelicX + Icon + 12.f, TW = X + W - 14.f - TX;
			U.Text(Relic->DisplayName.ToString(), TX, Mid - 11.f, 17.f, TW, GetRichRarityColor(Relic->Rarity), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(Amount(Row.BestRelicDamage, true) + TEXT(" damage"), TX, Mid + 12.f, 14.5f, TW, Feather());
		}
		else U.Text(TEXT("No relic dealt damage"), RelicX, Mid, 15.f, 210.f, LabelInk);
	}
	if (!Self) return;

	// Your own six
	const FDuckRunStats& Stats = Self->Stats;
	const TPair<const TCHAR*, FString> Facts[] = {
		{ TEXT("Boss damage"), Amount(Stats.BossDamage, true) }, { TEXT("Biggest hit"), Amount(Stats.BiggestHit) }, { TEXT("Kills"), Amount(Stats.Kills) },
		{ TEXT("Damage taken"), Amount(Stats.DamageTaken) }, { TEXT("Revives"), Amount(Stats.Revives) }, { TEXT("Gold earned"), Amount(Stats.GoldEarned) },
	};
	constexpr float HeadW = 118.f, CellW = (W - HeadW) / UE_ARRAY_COUNT(Facts);
	const float StripT = Top + Rows.Num() * RowH + (Bottom - StripH - Top - Rows.Num() * RowH) * 0.5f;
	U.Text(TEXT("Your run"), Left + 6.f, StripT + StripH * 0.5f, 21.f, HeadW - 12.f, BillLit(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	for (int32 I = 0; I < UE_ARRAY_COUNT(Facts); ++I)
	{
		const float X = Left + HeadW + 14.f + I * CellW;
		U.Fill(BrassRule(0.4f), X - 14.f, StripT + 12.f, 1.5f, StripH - 24.f);
		U.Text(Facts[I].Value, X + 6.f, StripT + 30.f, 28.f, CellW - 30.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		U.Text(Facts[I].Key, X + 6.f, StripT + 61.f, 15.f, CellW - 30.f, LabelInk);
	}
}

void ADuckHUD::DrawPartyDetails(const FMenuSpace& U, const FDuckRunSummary& Run, int32 SelfId)
{
	// The whole table, one column per player. The best of a line is lit.
	constexpr float Top = 126.f, Left = 48.f, W = 1112.f, LabelW = 180.f, HeadH = 62.f, LineH = 41.f;
	const auto& Rows = Run.Rows;
	const float ColW = FMath::Min(230.f, (W - LabelW) / Rows.Num());
	for (int32 I = 0; I < Rows.Num(); ++I)
	{
		const float X = Left + LabelW + I * ColW;
		const bool bSelf = Rows[I].PlayerId == SelfId;
		if (bSelf) U.Board(Plank(), X, Top - 4.f, ColW, HeadH + UE_ARRAY_COUNT(PartyLines) * LineH + 8.f);
		U.Portrait(GetPortraitForSkin(DuckSkins::Resolve(Rows[I].ClassId, Rows[I].SkinId)), X + 12.f, Top + 6.f, 44.f, bSelf ? Bill() : BrassRule(0.85f), FLinearColor::White, 2.f);
		U.Name(CleanPlayerName(Rows[I].Name), X + 68.f, Top + 28.f, 18.f, ColW - 78.f, Feather(), EDuckTextStyle::SectionHeader);
	}
	for (int32 Line = 0; Line < UE_ARRAY_COUNT(PartyLines); ++Line)
	{
		const float In = Arrive(HashCombineFast(0xDE71u, Line), 0.22f, Line * 0.016f);
		if (In <= 0.f) continue;
		const float Y = Top + HeadH + Line * LineH;
		const float Slide = (1.f - In) * 16.f;
		U.Fill(Seam(0.7f), Left, Y, W, 1.f);
		U.Text(PartyLines[Line].Label, Left + 4.f + Slide, Y + LineH * 0.5f, 17.f, LabelW - 12.f, LabelInk);
		const TArray<int32> Best = PartyLines[Line].bPraise ? Leaders(Rows, PartyLines[Line].Read) : TArray<int32>();
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			const double Value = PartyLines[Line].Read(Rows[I].Stats);
			const bool bBest = Best.Contains(I);
			U.Text(Amount(Value, Rows.Num() > 4), Left + LabelW + I * ColW + 12.f + Slide, Y + LineH * 0.5f, bBest ? 21.f : 18.f, ColW - 20.f,
				bBest ? BillLit() : Value > 0. ? Feather() : Faded(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		}
	}
}
