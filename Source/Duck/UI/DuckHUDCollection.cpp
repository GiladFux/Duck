// Collection screen, champion skin picker and achievement toast. Everything comes from this machine's profile.
// Locked and undiscovered things must never reach a draw call with their name, art, rarity or effect.
#include "UI/DuckHUDMenuSpace.h"
#include "UI/DuckCollectionCatalog.h"
#include "Character/DuckCharacterClassData.h"
#include "Core/DuckAchievements.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Misc/PackageName.h"
#include "Sound/SoundBase.h"

namespace
{
	const FLinearColor DoneGreen = SRGB(128, 232, 164);
	const FLinearColor BodyInk = SRGB(214, 204, 184);

	FString ChampionName(FName ClassId)
	{
		const FDuckSkinDef* Default = DuckSkins::Find(ClassId);
		return Default ? Default->DisplayName : FString();
	}

	const UDuckCharacterClassData* FindChampion(const UObject* WorldContext, FName ClassId)
	{
		const auto* Registry = UDuckContentRegistry::Get(WorldContext);
		if (!Registry) return nullptr;
		for (const UDuckCharacterClassData* Cls : Registry->GetAllClasses()) if (Cls && Cls->ClassId == ClassId) return Cls;
		return nullptr;
	}
}

struct ADuckHUD::FCollectionView
{
	DuckCollection::FEntry Shown;
};

// ============================================================================
// PORTRAITS
// ============================================================================

UTexture2D* ADuckHUD::GetPortraitForSkin(const FDuckSkinDef* Skin)
{
	if (!Skin) return GetPortraitForClass(nullptr);
	const FString Path = Skin->GetPortraitPath();
	if (const TObjectPtr<UTexture2D>* Known = CachedTextures.Find(Path)) return Known->Get();
	UTexture2D* Portrait = FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)) ? LoadCachedTexture(Path) : nullptr;
	if (!Portrait) Portrait = Skin->IsDefault() ? GetPortraitForClass(nullptr) : GetPortraitForSkin(DuckSkins::Find(Skin->ClassId));
	CachedTextures.Add(Path, Portrait);
	return Portrait;
}

UTexture2D* ADuckHUD::GetPortraitForPlayer(const ADuckPlayerState* Player)
{
	const FDuckSkinDef* Skin = Player ? Player->GetSkin() : nullptr;
	return Skin ? GetPortraitForSkin(Skin) : GetPortraitForClass(Player ? Player->GetSelectedClass() : nullptr);
}

UTexture2D* ADuckHUD::GetEquippedPortrait(const UDuckCharacterClassData* Cls)
{
	const auto* Profile = UDuckProfileSubsystem::Get(this);
	const FDuckSkinDef* Skin = Profile && Cls ? DuckSkins::Find(Profile->GetEquippedSkin(Cls->ClassId)) : nullptr;
	return Skin ? GetPortraitForSkin(Skin) : GetPortraitForClass(Cls);
}

// ============================================================================
// COLLECTION SCREEN
// ============================================================================

void ADuckHUD::DrawCollectionScreen(ADuckPlayerController* PC)
{
	auto* Profile = UDuckProfileSubsystem::Get(this);
	if (!PC || !Profile || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	constexpr float PanelW = 1208.f;
	constexpr float PanelH = 684.f;
	constexpr float Left = 48.f;
	constexpr float Right = PanelW - 48.f;
	constexpr float Top = 126.f;
	const float S = FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 720.f);
	const FMenuSpace U(*this, (Canvas->ClipX - PanelW * S) * 0.5f, (Canvas->ClipY - PanelH * S) * 0.5f, S, PC);
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);

	// --- Header: title, overall completion, tabs ---
	const int32 Tab = FMath::Clamp(PC->CollectionTab, 0, DuckCollection::NumTabs - 1);
	TArray<DuckCollection::FEntry> Lists[DuckCollection::NumTabs];
	int32 Found[DuckCollection::NumTabs] = {};
	int32 AllFound = 0, All = 0;
	for (int32 I = 0; I < DuckCollection::NumTabs; ++I)
	{
		Lists[I] = DuckCollection::GetEntries(this, I);
		for (const auto& Entry : Lists[I]) Found[I] += Entry.bFound;
		AllFound += Found[I];
		All += Lists[I].Num();
	}

	DrawEngravedPanel(U.X, U.Y, S, PanelW, PanelH);
	U.Text(TEXT("C O L L E C T I O N"), Left, 44.f, 27.f, 480.f, BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	// Round down, so 100% means everything.
	const int32 Percent = All > 0 ? AllFound * 100 / All : 0;
	const float MeterX = Right - 220.f;
	U.Text(FString::Printf(TEXT("%d%% complete"), Percent), MeterX - 14.f, 44.f, 17.f, 200.f, ParchmentIvory(), EDuckTextAlign::Right);
	U.Fill(AgedGold(0.6f), MeterX, 38.f, 220.f, 12.f);
	U.Fill(InkRecessed(1.f), MeterX + 1.f, 39.f, 218.f, 10.f);
	if (All > 0) U.Down(BurnishedGold(), AgedGold(), MeterX + 1.f, 39.f, 218.f * AllFound / All, 10.f);

	static const TCHAR* Titles[] = { TEXT("CHAMPIONS"), TEXT("RELICS"), TEXT("EQUIPMENT"), TEXT("ACHIEVEMENTS") };
	static_assert(UE_ARRAY_COUNT(Titles) == DuckCollection::NumTabs);
	constexpr float TabsX = Left + 36.f;
	constexpr float TabW = (Right - Left - 72.f) / DuckCollection::NumTabs;
	U.Text(TEXT("Q"), Left + 14.f, 89.f, 16.f, 24.f, AgedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	U.Text(TEXT("E"), Right - 14.f, 89.f, 16.f, 24.f, AgedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	for (int32 I = 0; I < DuckCollection::NumTabs; ++I)
	{
		const float X = TabsX + I * TabW;
		const float W = TabW - 8.f;
		const bool bActive = I == Tab;
		const bool bHover = U.Over(X, 70.f, W, 38.f);
		U.Down(bActive ? AgedGold(0.10f) : InkPanel(0.80f), bActive ? AgedGold(0.32f) : InkRecessed(0.88f), X, 70.f, W, 38.f);
		U.Frame(bActive ? BurnishedGold() : AgedGold(bHover ? 0.75f : 0.34f), X, 70.f, W, 38.f, bActive ? 1.6f : 1.f);
		const FString Count = FString::Printf(TEXT("%d / %d"), Found[I], Lists[I].Num());
		const float CountW = U.Width(Count, 15.f);
		U.Text(Titles[I], X + 16.f, 89.f, 17.f, W - 48.f - CountW, bActive || bHover ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(Count, X + W - 16.f, 89.f, 15.f, CountW + 1.f, bActive ? ParchmentIvory() : MutedStone(), EDuckTextAlign::Right);
		if (Lists[I].ContainsByPredicate([](const DuckCollection::FEntry& Entry) { return Entry.bUnseen; })) U.NewDot(X + W - 2.f, 72.f);
		if (bHover && bClick && !bActive)
		{
			DuckCollection::OpenTab(*PC, I);
			return;
		}
	}

	// --- Grid ---
	const TArray<DuckCollection::FEntry>& Entries = Lists[Tab];
	const int32 Count = Entries.Num();
	const int32 Columns = DuckCollection::GetColumns(Tab);
	static constexpr float CellSizes[] = { 88.f, 70.f, 196.f, 62.f };
	static constexpr float Pitches[] = { 98.f, 80.f, 217.f, 70.f };
	static constexpr int32 RowsShown[] = { 5, 6, 2, 7 };
	const bool bChampions = Tab == DuckCollection::Champions;
	const bool bAchievements = Tab == DuckCollection::Achievements;
	const float Cell = CellSizes[Tab];
	const float CellW = bAchievements ? Right - Left - 14.f : Cell;
	const float Pitch = Pitches[Tab];
	const int32 Shown = RowsShown[Tab];
	const float GridX = bChampions ? Left + 122.f : Left;
	const float GridW = bAchievements ? CellW : Columns * Pitch;
	const int32 Rows = (Count + Columns - 1) / Columns;

	if (Count > 0) PC->CollectionIndex = FMath::Clamp(PC->CollectionIndex, 0, Count - 1);
	const FVector2D Mouse(U.MX, U.MY);
	if (Mouse != CollectionMouse)
	{
		CollectionMouse = Mouse;
		bCollectionHover = U.bMouse;
	}
	if (const int32 Focus = Tab * 1000 + PC->CollectionIndex; Focus != CollectionFocusSeen)
	{
		// Keys moved the focus: bring it into view and stop a resting pointer from hiding it.
		CollectionFocusSeen = Focus;
		bCollectionHover = false;
		const int32 Row = PC->CollectionIndex / Columns;
		CollectionScroll = FMath::Clamp(CollectionScroll, Row - Shown + 1, Row);
	}
	if (U.Over(GridX, Top, GridW, Shown * Pitch))
	{
		CollectionScroll += PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) ? 1 : PC->WasInputKeyJustPressed(EKeys::MouseScrollUp) ? -1 : 0;
	}
	CollectionScroll = FMath::Clamp(CollectionScroll, 0, FMath::Max(0, Rows - Shown));

	const int32 First = CollectionScroll * Columns;
	const int32 Last = FMath::Min(Count, First + Shown * Columns);
	auto CellAt = [&](int32 Index) { return FVector2D(GridX + (Index % Columns) * Pitch, Top + (Index / Columns - CollectionScroll) * Pitch); };
	int32 Hovered = INDEX_NONE;
	for (int32 I = First; I < Last && (bCollectionHover || bClick); ++I)
	{
		const FVector2D At = CellAt(I);
		if (U.Over(At.X, At.Y, CellW, Cell)) Hovered = I;
	}
	if (bClick && Hovered != INDEX_NONE)
	{
		// The first click picks a skin, the second one wears it.
		if (bChampions && PC->CollectionIndex == Hovered && Entries[Hovered].bFound) PC->EquipSkin(Entries[Hovered].Id);
		PC->CollectionIndex = Hovered;
		CollectionFocusSeen = Tab * 1000 + Hovered;
	}
	const int32 Pointed = Hovered != INDEX_NONE ? Hovered : PC->CollectionIndex;
	if (Entries.IsValidIndex(Pointed) && Entries[Pointed].bUnseen) Profile->MarkSeen(Entries[Pointed].Id);

	if (bChampions)
	{
		for (int32 Row = 0; Row * Columns < Count; ++Row)
		{
			const FName ClassId = Entries[Row * Columns].Skin->ClassId;
			int32 Owned = 0;
			for (int32 I = 0; I < Columns && Row * Columns + I < Count; ++I) Owned += Entries[Row * Columns + I].bFound;
			const float CY = Top + Row * Pitch + Cell * 0.5f;
			const bool bActive = PC->CollectionIndex / Columns == Row;
			U.Text(ChampionName(ClassId), Left, CY - 10.f, 19.f, 112.f, bActive ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(FString::Printf(TEXT("%d / %d skins"), Owned, Columns), Left, CY + 13.f, 14.f, 112.f, MutedStone());
		}
	}

	for (int32 I = First; I < Last; ++I)
	{
		const DuckCollection::FEntry& Entry = Entries[I];
		const float X = CellAt(I).X;
		const float Y = CellAt(I).Y;
		const bool bFocus = I == PC->CollectionIndex;
		const bool bOver = I == Hovered;
		const bool bLit = bFocus || bOver;
		if (bAchievements)
		{
			const FDuckAchievementDef& Def = *Entry.Achievement;
			const FDuckSkinDef* Reward = DuckSkins::Find(Def.SkinId);
			U.Across(bLit ? AgedGold(0.24f) : Entry.bFound ? SRGB(24, 44, 36, 0.92f) : InkPanel(0.92f), bLit ? AgedGold(0.08f) : InkRecessed(0.86f), X, Y, CellW, Cell);
			U.Frame(bLit ? BurnishedGold() : Entry.bFound ? JadeVital(0.55f) : AgedGold(0.28f), X, Y, CellW, Cell, bFocus ? 1.6f : 1.f);
			if (!Reward)
			{
				U.Diamond(Entry.bFound ? BurnishedGold() : SRGB(110, 114, 126), X + 33.f, Y + 31.f, 14.f, 19.f, 1.6f);
				U.SolidDiamond(Entry.bFound ? BurnishedGold() : SRGB(72, 78, 94), X + 33.f, Y + 31.f, 6.f, 9.f);
			}
			else if (Entry.bFound) U.Portrait(GetPortraitForSkin(Reward), X + 8.f, Y + 6.f, 50.f, GetRichRarityColor(Reward->Rarity));
			else U.LockedCard(X + 8.f, Y + 6.f, 50.f, false, true);

			U.Text(Def.Name, X + 74.f, Y + 20.f, 19.f, 510.f, Entry.bFound || bLit ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(Def.Description, X + 74.f, Y + 43.f, 15.f, 566.f, BodyInk);
			U.Progress(Profile->GetProgress(Def.Id), Def.Target, X + 660.f, Y + 21.f, 210.f, Entry.bFound);
			U.Text(DuckAchievements::GetScope(Def), X + 660.f, Y + 43.f, 14.f, 210.f, MutedStone());
			const float RewardX = X + CellW - 18.f;
			if (Reward)
			{
				U.Text(Entry.bFound ? Reward->DisplayName : FString(TEXT("Secret skin")), RewardX, Y + 20.f, 17.f, 220.f,
					Entry.bFound ? GetRichRarityColor(Reward->Rarity) : MutedStone(), EDuckTextAlign::Right);
				U.Text(TEXT("for ") + ChampionName(Reward->ClassId), RewardX, Y + 43.f, 14.5f, 220.f, BodyInk, EDuckTextAlign::Right);
			}
			else U.Text(TEXT("For the honour"), RewardX, Y + 31.f, 15.f, 220.f, MutedStone(), EDuckTextAlign::Right);
			if (Entry.bUnseen) U.NewDot(X + 1.f, Y + 1.f);
			continue;
		}

		if (!Entry.bFound) U.LockedCard(X, Y, Cell, bLit, bChampions, true);
		else if (bChampions)
		{
			U.Portrait(GetPortraitForSkin(Entry.Skin), X, Y, Cell, bLit ? BurnishedGold() : GetRichRarityColor(Entry.Skin->Rarity, 0.75f), bLit ? FLinearColor::White : SRGB(214, 208, 198));
			if (Profile->GetEquippedSkin(Entry.Skin->ClassId) == Entry.Id)
			{
				U.Fill(InkDeep(0.88f), X + 1.f, Y + Cell - 20.f, Cell - 2.f, 19.f);
				U.Text(TEXT("EQUIPPED"), X + Cell * 0.5f, Y + Cell - 10.5f, 13.f, Cell - 6.f, DoneGreen, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			}
		}
		else if (Entry.Relic) DrawRelicIconOrEmblem(Entry.Relic, U.X + X * S, U.Y + Y * S, Cell * S);
		else DrawItemEmblem(Entry.Item, U.X + X * S, U.Y + Y * S, Cell * S);
		if (bFocus) U.Frame(BurnishedGold(), X - 4.f, Y - 4.f, Cell + 8.f, Cell + 8.f, 1.6f);
		else if (bOver) U.Frame(AgedGold(0.85f), X - 3.f, Y - 3.f, Cell + 6.f, Cell + 6.f);
		if (Entry.bUnseen) U.NewDot(X + Cell - 2.f, Y + 2.f);
	}
	if (Rows > Shown)
	{
		const float TrackX = bAchievements ? Right - 5.f : GridX + GridW + 3.f;
		const float TrackH = Shown * Pitch - 8.f;
		U.Fill(AgedGold(0.18f), TrackX, Top, 4.f, TrackH);
		U.Fill(BurnishedGold(0.9f), TrackX, Top + TrackH * CollectionScroll / Rows, 4.f, TrackH * Shown / Rows);
	}

	// --- Footer ---
	U.Divider(Left, 630.f, Right - Left);
	const float BackX = Right - 140.f;
	const bool bBack = U.Over(BackX, 639.f, 140.f, 30.f);
	U.Down(bBack ? AgedGold(0.14f) : InkPanel(0.88f), bBack ? AgedGold(0.34f) : InkRecessed(0.92f), BackX, 639.f, 140.f, 30.f);
	U.Frame(bBack ? BurnishedGold() : AgedGold(0.62f), BackX, 639.f, 140.f, 30.f, bBack ? 1.6f : 1.f);
	U.Text(TEXT("BACK"), BackX + 70.f, 654.f, 17.f, 120.f, bBack ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Center);
	U.Text(bChampions ? TEXT("Arrows to browse, Enter to equip, Q and E to change tab, Esc to go back") : TEXT("Arrows to browse, Q and E to change tab, Esc to go back"),
		Left, 654.f, 14.5f, 700.f, MutedStone());
#if !UE_BUILD_SHIPPING
	const bool bShowAll = Profile->IsShowingAll();
	const float DevX = BackX - 252.f;
	const bool bDev = U.Over(DevX, 639.f, 240.f, 30.f);
	const FLinearColor DevInk = bShowAll ? DoneGreen : bDev ? BurnishedGold() : MutedStone();
	U.Fill(InkRecessed(0.92f), DevX, 639.f, 240.f, 30.f);
	U.Frame(WithAlpha(DevInk, 0.7f), DevX, 639.f, 240.f, 30.f, bDev ? 1.6f : 1.f);
	U.Text(bShowAll ? TEXT("DEV: ALL UNLOCKED [U]") : TEXT("DEV: UNLOCK ALL [U]"), DevX + 120.f, 654.f, 15.f, 224.f, DevInk, EDuckTextAlign::Center);
	if (bDev && bClick)
	{
		PC->ToggleShowAll();
		return;
	}
#endif
	if (bBack && bClick)
	{
		DuckCollection::Close(*PC);
		return;
	}

	if (bAchievements || !Entries.IsValidIndex(Pointed)) return;
	if (bChampions) DrawSkinDetail(U, PC, *Entries[Pointed].Skin, bClick);
	else DrawLootDetail(U, FCollectionView{ Entries[Pointed] }, Tab);
}

void ADuckHUD::DrawSkinDetail(const FMenuSpace& U, ADuckPlayerController* PC, const FDuckSkinDef& Skin, bool bClick)
{
	constexpr float X = 590.f;
	constexpr float Y = 126.f;
	constexpr float W = 570.f;
	constexpr float H = 480.f;
	constexpr float Side = 272.f;
	const auto* Profile = UDuckProfileSubsystem::Get(this);
	const bool bOwned = Profile->IsSkinUnlocked(Skin.SkinId);
	const bool bWorn = Profile->GetEquippedSkin(Skin.ClassId) == Skin.SkinId;
	const FString Champion = ChampionName(Skin.ClassId);

	U.Down(SRGB(26, 26, 32, 0.96f), InkRecessed(0.94f), X, Y, W, H);
	if (bOwned) U.Down(WithAlpha(Skin.Primary, 0.16f), WithAlpha(Skin.Primary, 0.f), X, Y, W, 240.f);
	U.Frame(AgedGold(0.45f), X, Y, W, H);

	if (bOwned) U.Portrait(GetPortraitForSkin(&Skin), X + 18.f, Y + 18.f, Side, GetRichRarityColor(Skin.Rarity));
	else U.LockedCard(X + 18.f, Y + 18.f, Side, false, true);

	// Beside the portrait: what it is, then how it is earned
	const float TX = X + Side + 38.f;
	const float TW = W - Side - 56.f;
	const FString Kind = !bOwned ? FString(TEXT("LOCKED SKIN")) : Skin.IsDefault() ? FString(TEXT("ORIGINAL LOOK")) : DuckColors::GetRarityName(Skin.Rarity).ToUpper() + TEXT(" SKIN");
	U.Text(Kind, TX, Y + 30.f, 14.f, TW, bOwned ? GetRichRarityColor(Skin.Rarity) : MutedStone(), EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
	U.Text(bOwned ? Skin.DisplayName : FString(TEXT("???")), TX, Y + 60.f, 29.f, TW, bOwned ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Paragraph(bOwned ? Skin.Flavor : FString::Printf(TEXT("A skin for %s. Earn it to see it."), *Champion), TX, Y + 92.f, 16.f, 21.f, TW, 4, BodyInk);

	U.Fill(AgedGold(0.35f), TX, Y + 158.f, TW, 1.f);
	if (const FDuckAchievementDef* Def = DuckAchievements::Find(Skin.AchievementId))
	{
		const bool bEarned = Profile->IsAchieved(Def->Id);
		U.Text(bEarned ? TEXT("EARNED WITH") : TEXT("HOW TO EARN IT"), TX, Y + 176.f, 13.f, 110.f, bEarned ? DoneGreen : BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
		if (!bEarned) U.Text(DuckAchievements::GetScope(*Def), TX + TW, Y + 176.f, 13.5f, TW - 116.f, MutedStone(), EDuckTextAlign::Right);
		U.Text(Def->Name, TX, Y + 199.f, 19.f, TW, ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Paragraph(Def->Description, TX, Y + 223.f, 15.f, 19.f, TW, 3, BodyInk);
		U.Progress(Profile->GetProgress(Def->Id), Def->Target, TX, Y + 283.f, TW, bEarned);
	}
	else U.Text(TEXT("Yours from the start"), TX, Y + 180.f, 16.f, TW, MutedStone());

	// Under it: the champion
	if (const UDuckCharacterClassData* Cls = FindChampion(this, Skin.ClassId))
	{
		U.Fill(AgedGold(0.25f), X + 18.f, Y + 308.f, W - 36.f, 1.f);
		const float NameW = U.Width(Champion, 20.f, EDuckTextStyle::SectionHeader);
		U.Text(Champion, X + 18.f, Y + 330.f, 20.f, 220.f, BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(Cls->RoleTitle.ToString(), X + 30.f + NameW, Y + 331.f, 16.f, W - 50.f - NameW, ParchmentIvory());
		U.Paragraph(Cls->Description.ToString(), X + 18.f, Y + 356.f, 15.f, 20.f, W - 36.f, 3, BodyInk);
	}

	const float BX = X + W * 0.5f - 130.f;
	const float BY = Y + H - 56.f;
	const bool bCan = bOwned && !bWorn;
	const bool bHover = bCan && U.Over(BX, BY, 260.f, 42.f);
	const FLinearColor Ink = bWorn ? DoneGreen : bCan ? (bHover ? SRGB(255, 236, 190) : BurnishedGold()) : MutedStone();
	U.Down(bCan ? AgedGold(bHover ? 0.30f : 0.14f) : InkPanel(0.9f), bCan ? AgedGold(bHover ? 0.52f : 0.30f) : InkRecessed(0.92f), BX, BY, 260.f, 42.f);
	U.Frame(WithAlpha(Ink, bCan ? 1.f : 0.55f), BX, BY, 260.f, 42.f, bHover ? 2.f : 1.2f);
	U.Text(bWorn ? TEXT("EQUIPPED") : bCan ? TEXT("EQUIP") : TEXT("LOCKED"), BX + 130.f, BY + 21.f, 20.f, 220.f, Ink, EDuckTextAlign::Center);
	if (bHover && bClick) PC->EquipSkin(Skin.SkinId);
}

void ADuckHUD::DrawLootDetail(const FMenuSpace& U, const FCollectionView& View, int32 Tab)
{
	constexpr float X = 712.f;
	constexpr float Y = 126.f;
	constexpr float W = 448.f;
	constexpr float H = 480.f;
	constexpr float Side = 136.f;
	constexpr float CX = X + W * 0.5f;
	const auto& Entry = View.Shown;
	U.Down(SRGB(26, 26, 32, 0.96f), InkRecessed(0.94f), X, Y, W, H);
	if (!Entry.bFound)
	{
		U.Frame(AgedGold(0.45f), X, Y, W, H);
		U.LockedCard(CX - Side * 0.5f, Y + 26.f, Side, false);
		U.Text(TEXT("???"), CX, Y + 196.f, 28.f, W - 40.f, ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		U.Text(Tab == DuckCollection::Relics ? TEXT("Undiscovered relic") : TEXT("Undiscovered equipment"), CX, Y + 226.f, 15.f, W - 40.f, MutedStone(), EDuckTextAlign::Center);
		U.Divider(X + 40.f, Y + 252.f, W - 80.f);
		U.Text(TEXT("Find it in a run"), CX, Y + 284.f, 18.f, W - 40.f, BodyInk, EDuckTextAlign::Center);
		return;
	}

	const EDuckRarity Rarity = Entry.Relic ? Entry.Relic->Rarity : Entry.Item->Rarity;
	const FLinearColor Tint = GetRichRarityColor(Rarity);
	U.Down(WithAlpha(Tint, 0.16f), WithAlpha(Tint, 0.f), X, Y, W, 230.f);
	U.Frame(AgedGold(0.45f), X, Y, W, H);
	if (Entry.Relic) DrawRelicIconOrEmblem(Entry.Relic, U.X + (CX - Side * 0.5f) * U.S, U.Y + (Y + 26.f) * U.S, Side * U.S);
	else DrawItemEmblem(Entry.Item, U.X + (CX - Side * 0.5f) * U.S, U.Y + (Y + 26.f) * U.S, Side * U.S);
	U.Text((Entry.Relic ? Entry.Relic->DisplayName : Entry.Item->DisplayName).ToString(), CX, Y + 196.f, 26.f, W - 40.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	U.Text(DuckColors::GetRarityName(Rarity).ToUpper() + (Entry.Relic ? TEXT(" RELIC") : TEXT(" EQUIPMENT")), CX, Y + 226.f, 14.f, W - 40.f, Tint, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	U.Divider(X + 40.f, Y + 252.f, W - 80.f);
	U.Paragraph(Entry.Relic ? Entry.Relic->Description.ToString() : Entry.Item->Description.ToString(), X + 26.f, Y + 280.f, 16.f, 22.f, W - 52.f, 8, ParchmentIvory(0.95f));
}

// ============================================================================
// SKIN PICKER ON THE CHAMPION SCREEN
// ============================================================================

void ADuckHUD::DrawSkinPicker(ADuckPlayerController* PC, const UDuckCharacterClassData* Hero, float S, float PanelX)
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
	constexpr float Side = 62.f;
	constexpr float Pitch = 68.f;
	constexpr float FirstY = 94.f;
	const float R = PanelX - 14.f;
	const float X = R - Side;
	U.Fill(InkDeep(0.62f), X - 7.f, FirstY - 26.f, Side + 14.f, Pitch * Skins.Num() + 26.f);
	U.Text(TEXT("SKINS"), X + Side * 0.5f, FirstY - 14.f, 14.f, Side + 8.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	for (int32 I = 0; I < Skins.Num(); ++I)
	{
		const FDuckSkinDef& Skin = *Skins[I];
		const float Y = FirstY + I * Pitch;
		const bool bOwned = Profile->IsSkinUnlocked(Skin.SkinId);
		const bool bOver = U.Over(X, Y, Side, Side);
		const bool bFocus = &Skin == Focus;
		if (bOwned) U.Portrait(GetPortraitForSkin(&Skin), X, Y, Side, bOver || bFocus ? BurnishedGold() : GetRichRarityColor(Skin.Rarity, 0.8f), bOver || bFocus ? FLinearColor::White : SRGB(200, 194, 184));
		else U.LockedCard(X, Y, Side, bOver || bFocus, true, true);
		if (bFocus)
		{
			U.Frame(BurnishedGold(), X - 3.f, Y - 3.f, Side + 6.f, Side + 6.f, 1.4f);
			U.SolidDiamond(BurnishedGold(), X - 3.f, Y + Side * 0.5f, 5.f, 8.f);
		}
		if (Skin.SkinId == Worn)
		{
			U.Fill(InkDeep(0.88f), X + 1.f, Y + Side - 18.f, Side - 2.f, 17.f);
			U.Text(TEXT("WORN"), X + Side * 0.5f, Y + Side - 9.5f, 13.f, Side - 4.f, DoneGreen, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		}
		if (Profile->IsUnseen(Skin.SkinId))
		{
			if (bOver || bFocus) Profile->MarkSeen(Skin.SkinId);
			else U.NewDot(X + Side - 2.f, Y + 2.f);
		}
		if (bOver && bClick) DuckCollection::FocusSkin(*PC, Skin.SkinId);
	}

	// Beneath the cards, beside the champion's feet
	constexpr float W = SkinPickerWidth - 14.f;
	const float IX = R - W;
	const float IY = FirstY + Pitch * Skins.Num() + 2.f;
	const float H = 502.f - IY;
	const float TX = IX + 11.f;
	constexpr float TW = W - 22.f;
	const bool bOwned = Profile->IsSkinUnlocked(Focus->SkinId);
	U.Across(InkDeep(0.90f), InkDeep(0.94f), IX, IY, W, H);
	U.Frame(AgedGold(0.45f), IX, IY, W, H);
	U.Text(bOwned ? Focus->DisplayName : FString(TEXT("???")), TX, IY + 18.f, 17.f, TW, bOwned ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	if (bOwned)
	{
		U.Text(Focus->IsDefault() ? FString(TEXT("Original look")) : DuckColors::GetRarityName(Focus->Rarity), TX, IY + 38.f, 14.f, TW, GetRichRarityColor(Focus->Rarity));
		U.Paragraph(Focus->Flavor, TX, IY + 60.f, 13.5f, 17.f, TW, 4, BodyInk);
	}
	else if (const FDuckAchievementDef* Def = DuckAchievements::Find(Focus->AchievementId))
	{
		U.Paragraph(Def->Description, TX, IY + 38.f, 13.5f, 16.f, TW, 5, BodyInk);
		U.Progress(Profile->GetProgress(Def->Id), Def->Target, TX, IY + H - 14.f, TW);
	}
}

// ============================================================================
// ACHIEVEMENT TOAST
// ============================================================================

void ADuckHUD::BeginPlay()
{
	Super::BeginPlay();
	if (auto* Profile = UDuckProfileSubsystem::Get(this)) AchievementHandle = Profile->OnAchievementUnlocked.AddUObject(this, &ADuckHUD::OnAchievementUnlocked);
}

void ADuckHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// The profile outlives every HUD.
	if (auto* Profile = UDuckProfileSubsystem::Get(this)) Profile->OnAchievementUnlocked.Remove(AchievementHandle);
	AchievementHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void ADuckHUD::OnAchievementUnlocked(const FDuckAchievementDef& Def)
{
	ToastQueue.AddUnique(Def.Id);
}

void ADuckHUD::DrawAchievementToast(ADuckPlayerController* PC)
{
	// Real time, since the title screen and options may pause the game.
	const double Now = FPlatformTime::Seconds();
	const float Delta = FMath::Min(float(Now - ToastClock), 0.1f);
	ToastClock = Now;
	if (ToastQueue.Num() == 0 || !PC || !Canvas) return;
	const bool bMenu = PC->ActiveMenuScreen != EDuckMenuScreen::None;
	// Those panels own the whole screen for a moment. The toast waits until they close.
	if (!bMenu && (PC->IsPanelOpen() || PC->bShowInventoryOverlay || PC->bShowClassSelectOverlay)) return;

	const FDuckAchievementDef* Def = DuckAchievements::Find(ToastQueue[0]);
	constexpr float Duration = 5.4f;
	if (ToastElapsed <= 0.f)
	{
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_ShrineActivate.SFX_ShrineActivate"))) UDuckMusicSubsystem::PlayScaledSfx2D(this, Sound, 0.6f, 1.25f);
	}
	ToastElapsed += FMath::Max(Delta, 0.001f);
	if (!Def || ToastElapsed >= Duration)
	{
		ToastQueue.RemoveAt(0);
		ToastElapsed = 0.f;
		return;
	}

	constexpr float W = 392.f;
	constexpr float H = 74.f;
	const float S = bMenu ? Canvas->ClipY / 720.f : GetCombatHudScale();
	const float Hidden = 1.f - EaseOutCubic(ToastElapsed / 0.35f) + EaseOutCubic((ToastElapsed - (Duration - 0.35f)) / 0.35f);
	FVector2D At;
	if (bMenu)
	{
		// Over the screen's title. On the champion screen that is left of the dossier.
		const float CX = Canvas->ClipX * (PC->ActiveMenuScreen == EDuckMenuScreen::CharacterSelect ? 0.31f : 0.5f)
			// Between the collection's title and its completion figure
			- (PC->ActiveMenuScreen == EDuckMenuScreen::Collection ? 24.f * S : 0.f);
		At = FVector2D(CX - W * 0.5f * S, FMath::Lerp(9.f, -H - 12.f, Hidden) * S);
	}
	else
	{
		// Under the stage card, clear of the boss bar and the loot banner
		const FBox2D Card = GetStageCardRect();
		At = FVector2D(Card.Max.X - W * S + Hidden * (W + 40.f) * S, Card.Max.Y + 14.f * S);
	}

	const FMenuSpace U(*this, At.X, At.Y, S);
	const FDuckSkinDef* Skin = DuckSkins::Find(Def->SkinId);
	const FLinearColor Tint = Skin ? GetRichRarityColor(Skin->Rarity) : BurnishedGold();
	U.Fill(SRGB(0, 0, 0, 0.45f), -3.f, 2.f, W + 6.f, H + 4.f);
	U.Down(SRGB(38, 34, 27, 0.98f), InkDeep(0.98f), 0.f, 0.f, W, H);
	U.Across(WithAlpha(Tint, 0.26f), WithAlpha(Tint, 0.f), 0.f, 0.f, W, H);
	U.Frame(BurnishedGold(), 0.f, 0.f, W, H, 1.4f);
	if (Skin) U.Portrait(GetPortraitForSkin(Skin), 9.f, 9.f, 56.f, Tint);
	else
	{
		U.Diamond(BurnishedGold(), 37.f, 37.f, 18.f, 25.f, 1.8f);
		U.SolidDiamond(BurnishedGold(), 37.f, 37.f, 8.f, 12.f);
	}
	constexpr float TX = 78.f;
	constexpr float TW = W - TX - 14.f;
	U.Text(TEXT("ACHIEVEMENT"), TX, 14.f, 13.f, TW, Tint, EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
	U.Text(Def->Name, TX, 35.f, 21.f, TW, ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Text(Skin ? FString::Printf(TEXT("New skin: %s for %s"), *Skin->DisplayName, *ChampionName(Skin->ClassId)) : Def->Description, TX, 58.f, 15.f, TW, BodyInk);
}
