#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"
#include "UI/DuckHudPanel.h"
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
	FHavenPanel Panel(*this, PC, bAltar ? 1200.f : 1040.f, bAltar ? 680.f : 540.f, 74.f);
	Panel.Label(ADuckHavenStation::GetTitle(*PC->HavenPanel), 30.f, 40.f, 520.f, 30.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	if (bAltar) DrawHavenAltar(Panel, PS);
	else DrawHavenStats(Panel, PS);
	if (Panel.Button(Panel.W - 146.f, 18.f, 120.f, 40.f, FString::Printf(TEXT("[%s] Close"), *PC->GetBoundKeyLabel(EDuckBindableAction::Interact)), true))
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

	Panel.Label(FString::Printf(TEXT("%d Duck Power"), Haven->DuckPower), Panel.W - 176.f, 39.f, 300.f, 32.f, Speculum(),
		EDuckTextAlign::Right, EDuckTextStyle::HeroTitle);
	Panel.Label(Haven->DuckPower > 0 ? FString(TEXT("Spend Duck Power on a stat. It lasts for the whole run."))
		: FString::Printf(TEXT("You have no Duck Power left. When a stage ends, every %d gold you have left becomes 1."), Haven->ChestPrice), 30.f, 101.f, 980.f, 18.f, Feather());

	struct FCard { const TCHAR* Name; const TCHAR* Unit; FLinearColor Color; float Value; };
	const FCard Cards[] = {
		{TEXT("Health"), TEXT("HP"), Leaf(), Attributes->GetMaxHealth()},
		{TEXT("Attack Power"), TEXT("AP"), Danger(), Attributes->GetAttackPower()},
		{TEXT("Move Speed"), TEXT("speed"), Speculum(), Attributes->GetMoveSpeed()},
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

		// The card pops up a little and settles, while chips of paint fly off.
		constexpr float Duration = 0.75f;
		const float Time = static_cast<float>(Now - HavenBoughtAt[I]);
		const float Glow = Time < Duration ? 1.f - Time / Duration : 0.f;
		const float Lift = Time < 0.24f ? 9.f * FMath::Sin(Time / 0.24f * UE_PI) : 0.f;
		const float In = Enter(HashCombineFast(0xF0A7u, I), 0.24f, I * 0.03f);
		constexpr float CardW = 314.f, CardH = 356.f;
		const float L = 30.f + I * 333.f;
		const float T = 128.f - Lift + (1.f - In) * 18.f;
		Panel.Board(L, T, CardW, CardH, FMath::Lerp(BottleLit(), SlotPaint(Card.Color), 0.8f * Glow), 5.f);
		Panel.Rect(L + 12.f, T + 2.f, CardW - 24.f, 3.f, WithAlpha(Card.Color, 0.88f));
		if (Glow > 0.f)
		{
			for (int32 Spark = 0; Spark < 14; ++Spark)
			{
				const float Angle = Spark * UE_TWO_PI / 14.f + I;
				const float Reach = (60.f + 14.f * (Spark % 5)) * EaseOutCubic(Time / Duration);
				const float Size = 6.f * Glow;
				Panel.Rect(L + CardW * 0.5f + FMath::Cos(Angle) * Reach * 1.5f - Size * 0.5f, T + 104.f + FMath::Sin(Angle) * Reach - Size * 0.5f,
					Size, Size, WithAlpha(FMath::Lerp(Card.Color, BillLit(), 0.5f), Glow));
			}
		}

		const float TextL = L + 20.f;
		const float TextW = CardW - 40.f;
		Panel.Label(Card.Name, TextL, T + 32.f, TextW, 23.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		const FString Number = I == 1 ? FString::Printf(TEXT("%.1f"), HavenShown[I]) : FString::Printf(TEXT("%.0f"), HavenShown[I]);
		Panel.Label(Number, TextL, T + 92.f, TextW, 62.f + 10.f * Glow, FMath::Lerp(Feather(), BillLit(), Glow),
			EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		if (Glow > 0.f)
		{
			Panel.Label(FString::Printf(TEXT("+%.1f"), HavenGained[I]), L + CardW - 24.f, T + 92.f - 52.f * EaseOutCubic(Time / Duration), 90.f, 24.f,
				WithAlpha(BillLit(), FMath::Min(1.f, Glow * 2.f)), EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
		}
		else if (Haven->Bonus[I] > 0.05f) Panel.Label(FString::Printf(TEXT("+%.1f bought"), Haven->Bonus[I]), L + CardW - 20.f, T + 34.f, 130.f, 15.f, Leaf(), EDuckTextAlign::Right);

		// Three offers: the price on the left, what you get for it on the right.
		const auto Stat = static_cast<EDuckHavenStat>(I);
		const int32 All = FMath::Max(0, Haven->DuckPower);
		const int32 Prices[] = {1, 5, All};
		for (int32 Offer = 0; Offer < UE_ARRAY_COUNT(Prices); ++Offer)
		{
			constexpr float OfferH = 58.f;
			const float OL = L + 14.f, OW = CardW - 28.f;
			const float OT = T + 146.f + Offer * 67.f;
			const int32 Price = Prices[Offer];
			const bool bCan = Price > 0 && All >= Price;
			const bool bHot = Panel.Hot(OL, OT, OW, OfferH) && bCan;
			DrawButtonBoard(Panel.X + OL * S, Panel.Y + OT * S, OW * S, OfferH * S, false, bHot, bCan);
			const float CY = OT + OfferH * 0.46f;
			Panel.Label(Offer == 2 ? FString::Printf(TEXT("All %d"), All) : FString::Printf(TEXT("Pay %d"), Price), OL + 16.f, CY, 116.f, 20.f, bCan ? Speculum() : Faded(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			Panel.Label((Haven->Gain[I] * Price >= 100.f ? FString::Printf(TEXT("+%.0f %s"), Haven->Gain[I] * Price, Card.Unit) : FString::Printf(TEXT("+%.1f %s"), Haven->Gain[I] * Price, Card.Unit)), OL + OW - 16.f, CY, 142.f, 23.f, bCan ? Feather() : Faded(), EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
			if (bHot && Panel.bClick) Haven->ServerBuyStat(Stat, Price);
		}
	}
	Panel.Label(FString::Printf(TEXT("One Duck Power is %g%% of your base stat at level %d. Your percentage bonuses multiply it."),
		DuckBalance::RewardRules().StatPercent, PS->GetRunLevel()), 30.f, 509.f, 980.f, 15.f, Reed());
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
		Rules.AltarItemsGiven, Rules.AltarItemsChosen), 30.f, 97.f, 1140.f, 17.f, Feather());
	for (int32 I = 0; I <= static_cast<int32>(EDuckRarity::Legendary); ++I)
	{
		const auto Tier = static_cast<EDuckRarity>(I);
		const bool bUsed = Haven->HasUsedAltar(Tier);
		const float L = 30.f + I * 288.f;
		if (Panel.Button(L, 118.f, 276.f, 44.f, DuckColors::GetRarityName(Tier) + (bUsed ? TEXT(" (used)") : TEXT("")), true, AltarTier == Tier) && AltarTier != Tier)
		{
			AltarTier = Tier;
			AltarGiven.Reset();
			AltarChosen.Reset();
		}
		Panel.Board(L + 12.f, 129.f, 18.f, 18.f, GetRichRarityColor(Tier, bUsed ? 0.3f : 1.f));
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
	constexpr float Cell = 92.f, Tile = 84.f, GridT = 218.f;
	auto DrawTile = [&](const UDuckRelicData* Relic, float GridL, int32 Slot, int32 Picked, const FString& Count, bool bDim)
	{
		const float L = GridL + (Slot % Columns) * Cell;
		const float T = GridT + (Slot / Columns) * Cell;
		const uint32 Key = HashCombineFast(HashCombineFast(GetTypeHash(Relic->RelicId), 0xA17Au), GridL > 300.f);
		const float Pop = Ease(Key, Picked ? 1.f : 0.f);
		const bool bHot = Panel.Hot(L, T, Tile, Tile);
		if (bHot) Panel.Focus(L, T, Tile, Tile);
		Panel.Board(L, T, Tile, Tile, FMath::Lerp(Hollow(0.8f), Bill(), Pop));
		DrawRelicIconOrEmblem(Relic, Panel.X + (L + 11.f) * S, Panel.Y + (T + 5.f) * S, 62.f * S);
		if (bDim) Panel.Rect(L, T, Tile, Tile, PondShade(0.55f));
		if (!Count.IsEmpty()) Panel.Label(Count, L + Tile - 6.f, T + Tile - 11.f, 60.f, 14.f, ButtonInk(Picked > 0), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		if (bHot) Hovered = Relic;
		return bHot;
	};

	// --- Left: what the player gives ---
	Panel.Label(FString::Printf(TEXT("Give %d of %d"), AltarGiven.Num(), Needed), 30.f, 191.f, 400.f, 25.f,
		AltarGiven.Num() == Needed ? BillLit() : Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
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
		Panel.Label(FString::Printf(TEXT("You have no %s relics."), *DuckColors::GetRarityName(AltarTier)), 30.f, 250.f, 520.f, 16.f, Reed());
	}

	// --- Right: what the player gets ---
	const TArray<UDuckRelicData*> Rewards = Haven->GetAltarRewards(AltarTier, AltarGiven);
	AltarChosen.RemoveAll([&](FName Id) { return bUsed || !Rewards.ContainsByPredicate([Id](const UDuckRelicData* Relic) { return Relic->RelicId == Id; }); });
	Panel.Label(FString::Printf(TEXT("Choose %d of %d"), AltarChosen.Num(), Rules.AltarItemsChosen), 632.f, 191.f, 400.f, 25.f,
		AltarChosen.Num() == Rules.AltarItemsChosen ? BillLit() : Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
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
	constexpr float FootT = 552.f, FootH = 106.f, FootW = 880.f;
	Panel.Board(30.f, FootT, FootW, FootH, Hollow(0.8f));
	if (Hovered)
	{
		const int32 Held = Relics->GetRelicStacks(Hovered);
		DrawRelicIconOrEmblem(Hovered, Panel.X + 44.f * S, Panel.Y + (FootT + 13.f) * S, 80.f * S);
		Panel.Label(Hovered->DisplayName.ToString(), 142.f, FootT + 23.f, 560.f, 24.f, GetRichRarityColor(Hovered->Rarity), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		if (Held) Panel.Label(FString::Printf(TEXT("You have %d"), Held), 30.f + FootW - 16.f, FootT + 23.f, 150.f, 16.f, Reed(), EDuckTextAlign::Right);
		const TArray<FString> Details = GetDetailLines(nullptr, Hovered, nullptr);
		const bool bDetails = !Details.IsEmpty() && WantsDetails();
		const FString Words = bDetails ? FString::Join(Details, TEXT("   ")) : Hovered->Description.ToString() + (Details.IsEmpty() ? TEXT("") : TEXT(" (Hold Alt for damage details)"));
		constexpr float WordsW = FootW - 128.f;
		float Size = 17.f;
		TArray<FString> Lines;
		for (; ; Size -= 1.f)
		{
			Lines = WrapStyledText(Words, WordsW * S, EDuckTextStyle::BodyReadable, Size * S / CachedUiScale);
			if (Lines.Num() * Size * 1.28f <= FootH - 48.f || Size <= 13.f) break;
		}
		for (int32 I = 0; I < Lines.Num(); ++I) Panel.Label(Lines[I], 142.f, FootT + 43.f + (I + 0.5f) * Size * 1.28f, WordsW, Size, bDetails ? BillLit() : Feather());
	}
	else
	{
		Panel.Label(bUsed ? FString::Printf(TEXT("You already used the %s altar on this visit."), *DuckColors::GetRarityName(AltarTier))
			: FString(TEXT("Click a relic to add it. Right click takes it back.")), 50.f, FootT + FootH * 0.5f, FootW - 40.f, 18.f, Reed());
	}
	const bool bValid = !bUsed && AltarGiven.Num() == Needed && AltarChosen.Num() == Rules.AltarItemsChosen;
	if (Panel.Button(926.f, FootT, 244.f, FootH, TEXT("Sacrifice"), bValid, bValid))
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
		DrawBoard(Mid - W * 0.5f, Y, W, H, Bottle(0.92f * Alpha));
		DrawCombatLabel(FString::Printf(TEXT("%d gold"), FMath::RoundToInt(Haven->ConvertedGold * (1.f - Count))), BillLit(Alpha),
			Mid - 34.f * S, Y + 32.f * S, 170.f * S, 23.f * S, EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
		DrawPointer(FVector2D(Mid + 7.f * S, Y + 32.f * S), FVector2D(1.f, 0.f), 14.f * S, Feather(Alpha));
		const float Pop = Count > 0.f && Count < 1.f ? 3.f * FMath::Sin(Count * UE_PI) : 0.f;
		DrawCombatLabel(FString::Printf(TEXT("%d Duck Power"), FMath::RoundToInt(Haven->ConvertedPower * Count)), Speculum(Alpha),
			Mid + 34.f * S, Y + 32.f * S, 190.f * S, (23.f + Pop) * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		DrawCombatLabel(FString::Printf(TEXT("%d gold each, the price of a chest"), Haven->ChestPrice), Reed(Alpha),
			Mid, Y + 60.f * S, W * 0.7f, 13.f * S, EDuckTextAlign::Center);
	}

	const auto& Tiers = DuckBalance::RewardRules().Race;
	const float Top = 22.f * S;
	const bool bRunning = Haven->RacePhase == EDuckRacePhase::Running;
	if (Haven->IsRacing())
	{
		const float Clock = Haven->GetRaceClock();
		const float W = 590.f * S;
		DrawBoard(Mid - W * 0.5f, Top, W, 116.f * S, Bottle(0.92f), 4.f * S);
		DrawCombatLabel(bRunning ? FString::Printf(TEXT("%.1f"), Clock) : FString(TEXT("Run to start the clock")), Feather(),
			Mid, Top + 30.f * S, W * 0.7f, (bRunning ? 38.f : 22.f) * S, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
		FString Progress = FString::Printf(TEXT("Section %d of %d"), FMath::Max(1, Haven->NextGate), ADuckHaven::NumSections);
		if (Haven->RaceFalls > 0) Progress += FString::Printf(TEXT(", %d %s"), Haven->RaceFalls, Haven->RaceFalls == 1 ? TEXT("fall") : TEXT("falls"));
		DrawCombatLabel(Progress, Reed(), Mid, Top + 60.f * S, W * 0.7f, 14.f * S, EDuckTextAlign::Center);

		const auto* DuckPC = Cast<ADuckPlayerController>(GetOwningPlayerController());
		const FString Key = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Interact) : TEXT("E");
		const float HintY = Top + 134.f * S, HintW = 420.f * S;
		DrawBoard(Mid - HintW * 0.5f, HintY - 13.f * S, HintW, 26.f * S, Bottle(0.86f));
		if (Haven->LeaveHold > 0.f) DrawProgressBar(Mid - HintW * 0.4f, HintY + 8.f * S, HintW * 0.8f, 4.f * S, Haven->LeaveHold, BillLit(), Hollow(0.85f), TEXT(""), 0);
		DrawCombatLabel(FString::Printf(TEXT("A fall takes you back to the last gate. Hold [%s] to leave"), *Key), Feather(),
			Mid, HintY, HintW * 0.95f, 13.f * S, EDuckTextAlign::Center);

		// The slowest reward is on the left. Rewards that are out of reach go dark one by one.
		const auto* Current = DuckBalance::RewardRules().RaceReward(Clock);
		const float Cell = 90.f * S;
		for (int32 I = 0; I < Tiers.Num(); ++I)
		{
			const float X = Mid + (I - (Tiers.Num() - 1) * 0.5f) * Cell;
			const bool bLost = Clock > Tiers[I].Seconds;
			const bool bNow = Current == &Tiers[I];
			const FLinearColor Tint = bLost ? Faded(0.6f) : bNow ? Bark() : Feather();
			DrawBoard(X - Cell * 0.47f, Top + 74.f * S, Cell * 0.94f, 36.f * S, bNow ? Bill() : bLost ? Hollow(0.7f) : BottleLit(), bNow ? 2.5f * S : 0.f);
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
		DrawBoard(Mid - W * 0.5f, Y, W, 104.f * S, bWon ? Bottle(0.92f * Alpha) : Chestnut(0.92f * Alpha));
		DrawCombatLabel(Haven->RaceTime > 0.f ? FString::Printf(TEXT("Finished in %.2f s"), Haven->RaceTime) : FString(TEXT("Out of time")),
			bWon ? BillLit(Alpha) : Feather(Alpha), Mid, Y + 32.f * S, W * 0.9f, 30.f * S * Size, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
		FString Detail = FString::Printf(TEXT("No reward. Finish within %g seconds. You can try again."), Tiers.IsEmpty() ? 0.f : Tiers[0].Seconds);
		if (bWon)
		{
			Detail = FString::Printf(TEXT("+%d Duck Power"), Haven->RacePowerWon);
			if (Haven->RaceRelicsWon > 0) Detail += FString::Printf(TEXT(" and %d %s"), Haven->RaceRelicsWon, Haven->RaceRelicsWon == 1 ? TEXT("relic") : TEXT("relics"));
		}
		DrawCombatLabel(Detail, Feather(Alpha), Mid, Y + 64.f * S, W * 0.9f, 17.f * S, EDuckTextAlign::Center);
		const float Left = UDuckHavenComponent::ReturnDelay - ResultAge;
		if (Left > 0.f)
		{
			DrawCombatLabel(FString::Printf(TEXT("Back to the garden in %d"), FMath::CeilToInt(Left)), Reed(Alpha),
				Mid, Y + 86.f * S, W * 0.9f, 14.f * S, EDuckTextAlign::Center);
		}
	}
}
