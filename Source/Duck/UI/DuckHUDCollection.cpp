// Collection screen, champion skin picker and achievement toast. Everything comes from this machine's profile.
// Locked and undiscovered things must never reach a draw call with their name, art, rarity or effect.
#include "UI/DuckHUDMenuSpace.h"
#include "UI/DuckCollectionCatalog.h"
#include "UI/DuckSandboxCatalog.h"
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
	const FLinearColor DoneGreen = Leaf();
	const FLinearColor BodyInk = Reed();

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

	DrawWindow(U.X, U.Y, S, PanelW, PanelH, 62.f);
	U.Text(TEXT("Collection"), Left, 33.f, 32.f, 480.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	// Round down, so 100% means everything.
	const int32 Percent = All > 0 ? AllFound * 100 / All : 0;
	const float MeterX = Right - 220.f;
	U.Text(FString::Printf(TEXT("%d%% complete"), Percent), MeterX - 14.f, 33.f, 17.f, 200.f, Feather(), EDuckTextAlign::Right);
	DrawProgressBar(U.X + MeterX * S, U.Y + 26.f * S, 220.f * S, 13.f * S, All > 0 ? float(AllFound) / float(All) : 0.f, Bill(), Hollow(), TEXT(""), 0);

	static const TCHAR* Titles[] = { TEXT("Ducks"), TEXT("Relics"), TEXT("Equipment"), TEXT("Achievements") };
	static_assert(UE_ARRAY_COUNT(Titles) == DuckCollection::NumTabs);
	constexpr float TabsX = Left + 36.f;
	constexpr float TabW = (Right - Left - 72.f) / DuckCollection::NumTabs;
	U.Text(TEXT("Q"), Left + 14.f, 92.f, 16.f, 24.f, Reed(), EDuckTextAlign::Center);
	U.Text(TEXT("E"), Right - 14.f, 92.f, 16.f, 24.f, Reed(), EDuckTextAlign::Center);
	for (int32 I = 0; I < DuckCollection::NumTabs; ++I)
	{
		const float X = TabsX + I * TabW;
		const float W = TabW - 8.f;
		const bool bActive = I == Tab;
		const bool bHover = U.Over(X, 73.f, W, 40.f);
		DrawButtonBoard(U.X + X * S, U.Y + 73.f * S, W * S, 40.f * S, bActive, bHover);
		const FString Count = FString::Printf(TEXT("%d/%d"), Found[I], Lists[I].Num());
		const float CountW = U.Width(Count, 15.f);
		U.Text(Titles[I], X + 16.f, 91.f, 18.f, W - 48.f - CountW, ButtonInk(bActive), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(Count, X + W - 16.f, 91.f, 15.f, CountW + 1.f, ButtonInk(bActive), EDuckTextAlign::Right);
		if (Lists[I].ContainsByPredicate([](const DuckCollection::FEntry& Entry) { return Entry.bUnseen; })) U.NewDot(X + W - 3.f, 76.f);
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
			U.Text(ChampionName(ClassId), Left, CY - 10.f, 19.f, 112.f, bActive ? BillLit() : Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(FString::Printf(TEXT("%d of %d skins"), Owned, Columns), Left, CY + 13.f, 14.f, 112.f, Reed());
		}
	}

	for (int32 I = First; I < Last; ++I)
	{
		const DuckCollection::FEntry& Entry = Entries[I];
		const int32 RowHere = I / Columns - CollectionScroll;
		const float In = Enter(HashCombineFast(0xC011u + Tab, I), 0.22f, RowHere * 0.02f);
		if (In <= 0.f) continue;
		const float X = CellAt(I).X + (1.f - In) * 16.f;
		const float Y = CellAt(I).Y;
		const bool bFocus = I == PC->CollectionIndex;
		const bool bOver = I == Hovered;
		const bool bLit = bFocus || bOver;
		if (bAchievements)
		{
			const FDuckAchievementDef& Def = *Entry.Achievement;
			const FDuckSkinDef* Reward = DuckSkins::Find(Def.SkinId);
			if (bLit) U.Focus(X, Y, CellW, Cell);
			U.Board(Entry.bFound ? BottleLit() : bLit ? Bottle(1.f) : Hollow(0.75f), X, Y, CellW, Cell);
			if (!Reward) U.Disc(Entry.bFound ? Bill() : Bottle(1.f), X + 33.f, Y + 31.f, 17.f, 17.f, 32);
			else if (Entry.bFound) U.Portrait(GetPortraitForSkin(Reward), X + 8.f, Y + 6.f, 50.f, GetRichRarityColor(Reward->Rarity));
			else U.LockedCard(X + 8.f, Y + 6.f, 50.f, false, true);

			U.Text(Def.Name, X + 74.f, Y + 20.f, 19.f, 510.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(Def.Description, X + 74.f, Y + 43.f, 15.f, 566.f, BodyInk);
			U.Progress(Profile->GetProgress(Def.Id), Def.Target, X + 660.f, Y + 21.f, 210.f, Entry.bFound);
			U.Text(DuckAchievements::GetScope(Def), X + 660.f, Y + 43.f, 14.f, 210.f, Reed());
			const float RewardX = X + CellW - 18.f;
			if (Reward)
			{
				U.Text(Entry.bFound ? Reward->DisplayName : FString(TEXT("Secret skin")), RewardX, Y + 20.f, 17.f, 220.f,
					Entry.bFound ? GetRichRarityColor(Reward->Rarity) : Reed(), EDuckTextAlign::Right);
				U.Text(TEXT("for ") + ChampionName(Reward->ClassId), RewardX, Y + 43.f, 14.5f, 220.f, BodyInk, EDuckTextAlign::Right);
			}
			else U.Text(TEXT("No reward"), RewardX, Y + 31.f, 15.f, 220.f, Reed(), EDuckTextAlign::Right);
			if (Entry.bUnseen) U.NewDot(X + 1.f, Y + 1.f);
			continue;
		}

		if (!Entry.bFound) U.LockedCard(X, Y, Cell, bLit, bChampions, true);
		else if (bChampions)
		{
			U.Portrait(GetPortraitForSkin(Entry.Skin), X, Y, Cell, bFocus ? NeckRing() : GetRichRarityColor(Entry.Skin->Rarity), FLinearColor::White, bLit ? 4.f : 2.5f);
			if (Profile->GetEquippedSkin(Entry.Skin->ClassId) == Entry.Id)
			{
				U.Fill(Bill(), X, Y + Cell - 21.f, Cell, 21.f);
				U.Text(TEXT("Wearing"), X + Cell * 0.5f, Y + Cell - 10.5f, 13.f, Cell - 6.f, Bark(), EDuckTextAlign::Center);
			}
		}
		else
		{
			if (bLit) U.Focus(X, Y, Cell, Cell);
			if (Entry.Relic) DrawRelicIconOrEmblem(Entry.Relic, U.X + X * S, U.Y + Y * S, Cell * S);
			else DrawItemEmblem(Entry.Item, U.X + X * S, U.Y + Y * S, Cell * S);
		}
		if (Entry.bUnseen) U.NewDot(X + Cell - 2.f, Y + 2.f);
	}
	if (Rows > Shown)
	{
		const float TrackX = bAchievements ? Right - 5.f : GridX + GridW + 3.f;
		const float TrackH = Shown * Pitch - 8.f;
		U.Fill(Hollow(), TrackX, Top, 4.f, TrackH);
		U.Fill(Reed(), TrackX, Top + TrackH * CollectionScroll / Rows, 4.f, TrackH * Shown / Rows);
	}

	// --- Footer ---
	const float BackX = Right - 140.f;
	const bool bBack = U.Over(BackX, 633.f, 140.f, 38.f);
	U.Button(TEXT("Back"), BackX, 633.f, 140.f, 38.f, 17.f, false, bBack);
	// An achievement that just arrived takes this place for a moment, so that it covers nothing.
	if (ToastQueue.IsEmpty()) U.Text(bChampions ? TEXT("Arrows to browse, Enter to equip, Q and E to change tab, Esc to go back") : TEXT("Arrows to browse, Q and E to change tab, Esc to go back"),
		Left, 651.f, 14.5f, 640.f, Reed());
#if !UE_BUILD_SHIPPING
	const bool bShowAll = Profile->IsShowingAll();
	const float DevX = BackX - 252.f;
	const bool bDev = U.Over(DevX, 633.f, 240.f, 38.f);
	U.Button(bShowAll ? TEXT("[U] Test: all unlocked") : TEXT("[U] Test: unlock all"), DevX, 633.f, 240.f, 38.f, 14.f, bShowAll, bDev);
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

	U.Board(Hollow(0.8f), X, Y, W, H);
	if (bOwned) U.Portrait(GetPortraitForSkin(&Skin), X + 18.f, Y + 18.f, Side, GetRichRarityColor(Skin.Rarity));
	else U.LockedCard(X + 18.f, Y + 18.f, Side, false, true);

	// Beside the portrait: what it is, then how it is earned
	const float TX = X + Side + 38.f;
	const float TW = W - Side - 56.f;
	const FString Kind = !bOwned ? FString(TEXT("Locked skin")) : Skin.IsDefault() ? FString(TEXT("Original look")) : DuckColors::GetRarityName(Skin.Rarity) + TEXT(" skin");
	U.Text(Kind, TX, Y + 61.f, 15.f, TW, bOwned ? GetRichRarityColor(Skin.Rarity) : Reed());
	U.Text(bOwned ? Skin.DisplayName : FString(TEXT("???")), TX, Y + 32.f, 30.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Paragraph(bOwned ? Skin.Flavor : FString::Printf(TEXT("A skin for %s. Earn it to see it."), *Champion), TX, Y + 92.f, 16.f, 21.f, TW, 4, BodyInk);

	U.Fill(Seam(), TX, Y + 157.f, TW, 2.f);
	if (const FDuckAchievementDef* Def = DuckAchievements::Find(Skin.AchievementId))
	{
		const bool bEarned = Profile->IsAchieved(Def->Id);
		U.Text(bEarned ? TEXT("Earned with") : TEXT("How to earn it"), TX, Y + 176.f, 14.f, 110.f, bEarned ? DoneGreen : Reed());
		if (!bEarned) U.Text(DuckAchievements::GetScope(*Def), TX + TW, Y + 176.f, 13.5f, TW - 116.f, Reed(), EDuckTextAlign::Right);
		U.Text(Def->Name, TX, Y + 199.f, 19.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Paragraph(Def->Description, TX, Y + 223.f, 15.f, 19.f, TW, 3, BodyInk);
		U.Progress(Profile->GetProgress(Def->Id), Def->Target, TX, Y + 283.f, TW, bEarned);
	}
	else U.Text(TEXT("Yours from the start"), TX, Y + 180.f, 16.f, TW, Reed());

	// Under it: the champion
	if (const UDuckCharacterClassData* Cls = FindChampion(this, Skin.ClassId))
	{
		U.Fill(Seam(), X + 18.f, Y + 307.f, W - 36.f, 2.f);
		const float NameW = U.Width(Champion, 20.f, EDuckTextStyle::SectionHeader);
		U.Text(Champion, X + 18.f, Y + 330.f, 20.f, 220.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(Cls->RoleTitle.ToString(), X + 30.f + NameW, Y + 331.f, 16.f, W - 50.f - NameW, Reed());
		U.Paragraph(Cls->Description.ToString(), X + 18.f, Y + 356.f, 15.f, 20.f, W - 36.f, 3, Feather());
	}

	const float BX = X + 18.f;
	const float BY = Y + H - 56.f;
	const bool bCan = bOwned && !bWorn;
	const bool bHover = bCan && U.Over(BX, BY, 260.f, 42.f);
	U.Button(bWorn ? TEXT("You are wearing it") : bCan ? TEXT("Wear it") : TEXT("Locked"), BX, BY, 260.f, 42.f, 19.f, bCan, bHover, bCan);
	if (bHover && bClick) PC->EquipSkin(Skin.SkinId);
}

void ADuckHUD::DrawLootDetail(const FMenuSpace& U, const FCollectionView& View, int32 Tab)
{
	constexpr float X = 712.f, Y = 126.f, W = 448.f, H = 480.f;
	constexpr float Side = 188.f, InX = X + 28.f, InW = W - 56.f, InY = Y + 28.f;
	constexpr float TX = InX + Side + 22.f, TW = X + W - 24.f - TX;
	constexpr float NameY = InY + Side + 36.f;
	const auto& Entry = View.Shown;
	const bool bRelics = Tab == DuckCollection::Relics;
	U.Board(Hollow(0.8f), X, Y, W, H);
	if (!Entry.bFound)
	{
		U.LockedCard(InX, InY, Side, false);
		U.Text(TEXT("???"), InX, NameY, 38.f, InW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		U.Text(bRelics ? TEXT("Undiscovered relic") : TEXT("Undiscovered equipment"), InX, NameY + 35.f, 17.f, InW, Reed());
		U.Fill(BrassRule(0.5f), InX, NameY + 58.f, InW, 1.5f);
		U.Text(TEXT("How to unlock"), InX, NameY + 82.f, 16.f, InW, Reed());
		U.Paragraph(bRelics ? TEXT("Find it in a run. Chests, bosses and Duck Haven give relics.") : TEXT("Find it in a run. Equipment chests hold one each."),
			InX, NameY + 110.f, 20.f, 27.f, InW, 3, Feather());
		return;
	}

	const EDuckRarity Rarity = Entry.Relic ? Entry.Relic->Rarity : Entry.Item->Rarity;
	const FString Name = (Entry.Relic ? Entry.Relic->DisplayName : Entry.Item->DisplayName).ToString();
	const float In = Enter(HashCombineFast(GetTypeHash(Entry.Id), 0xDE7Bu), 0.18f);
	const float AX = InX + (1.f - In) * 14.f;
	if (Entry.Relic) DrawRelicIconOrEmblem(Entry.Relic, U.X + AX * U.S, U.Y + InY * U.S, Side * U.S);
	else DrawItemEmblem(Entry.Item, U.X + AX * U.S, U.Y + InY * U.S, Side * U.S);

	// Beside the picture: what kind of thing it is
	float LineY = InY + 20.f;
	auto Fact = [&](const TCHAR* Label, const FString& Value, FLinearColor Ink)
	{
		if (Value.IsEmpty()) return;
		U.Text(Label, TX, LineY, 14.f, TW, Reed());
		U.Paragraph(Value, TX, LineY + 23.f, 19.f, 23.f, TW, 2, Ink);
		LineY += 64.f;
	};
	Fact(TEXT("Rarity"), DuckColors::GetRarityName(Rarity), GetRichRarityColor(Rarity));
	if (Entry.Relic) Fact(TEXT("Synergy"), DuckSandbox::TagLine(DuckSandbox::TagsFor(*Entry.Relic)), Feather());
	else Fact(TEXT("Cooldown"), FString::Printf(TEXT("%.0f s"), Entry.Item->ActiveCooldown), Feather());

	U.Text(Name, InX, NameY, 38.f, InW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	U.Fill(BrassRule(0.5f), InX, NameY + 27.f, InW, 1.5f);
	const FString Words = (Entry.Relic ? Entry.Relic->Description : Entry.Item->Description).ToString();
	const bool bCopies = Words.Contains(TEXT("["));
	DrawExplanation(U, Words, nullptr, nullptr, nullptr, InX, NameY + 38.f, InW, Y + H - NameY - (bCopies ? 74.f : 52.f), 21.f);
	if (bCopies) U.Text(TEXT("[+] is for each extra copy. AP is Attack Power."), InX, Y + H - 22.f, 14.f, InW, Reed());
}

float ADuckHUD::Enter(uint32 Key, float Seconds, float Delay)
{
	const double Now = FPlatformTime::Seconds();
	if (Entered.Num() > 512) for (auto It = Entered.CreateIterator(); It; ++It) if (GFrameCounter - It->Value.Frame > 60) It.RemoveCurrent();
	FEntered& Mine = Entered.FindOrAdd(Key);
	if (Mine.Since == 0. || GFrameCounter - Mine.Frame > 4) Mine.Since = Now;
	Mine.Frame = GFrameCounter;
	return EaseOutCubic((float(Now - Mine.Since) - Delay) / FMath::Max(Seconds, .001f));
}

void ADuckHUD::DrawExplanation(const FMenuSpace& U, const FString& Words, const UDuckRelicData* Relic, const UDuckItemData* Item, const ADuckPlayerState* Holder,
	float TX, float Top, float W, float Room, float Size)
{
	const TArray<FString> Details = Relic || Item ? GetDetailLines(nullptr, Relic, Item, Holder) : TArray<FString>();
	const bool bDetails = !Details.IsEmpty() && WantsDetails();
	TArray<FString> Lines;
	int32 Plain = 0;
	for (Size += 1.f; Size > 13.f; )
	{
		// The font never goes below 13 px, so wrap at the size that is really drawn.
		Size = FMath::Max(Size - 1.f, 13.f);
		const float Pt = FMath::Max(Size, 13.f / U.S) * U.S / CachedUiScale;
		Lines = WrapStyledText(Words, W * U.S, EDuckTextStyle::MenuText, Pt);
		Plain = Lines.Num();
		if (bDetails) for (const FString& Line : Details) Lines.Append(WrapStyledText(Line, W * U.S, EDuckTextStyle::MenuText, Pt));
		else if (!Details.IsEmpty()) Lines.Add(TEXT("Hold Alt for damage details"));
		if (Lines.Num() * Size * 1.42f <= Room) break;
	}
	const float LineH = FMath::Min(Size * 1.42f, Room / FMath::Max(1, Lines.Num()));
	for (int32 I = 0; I < Lines.Num(); ++I)
		U.Text(Lines[I], TX, Top + (I + 0.5f) * LineH, FMath::Max(Size, 13.f / U.S), W, I < Plain ? Feather() : bDetails ? BillLit() : Reed());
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
	U.Board(Bottle(0.92f), X - 8.f, FirstY - 30.f, Side + 16.f, Pitch * Skins.Num() + 28.f);
	U.Text(TEXT("Skins"), X + Side * 0.5f, FirstY - 15.f, 15.f, Side + 8.f, Feather(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	for (int32 I = 0; I < Skins.Num(); ++I)
	{
		const FDuckSkinDef& Skin = *Skins[I];
		const float Y = FirstY + I * Pitch;
		const bool bOwned = Profile->IsSkinUnlocked(Skin.SkinId);
		const bool bOver = U.Over(X, Y, Side, Side);
		const bool bFocus = &Skin == Focus;
		if (bOwned) U.Portrait(GetPortraitForSkin(&Skin), X, Y, Side, bFocus ? Bill() : bOver ? NeckRing() : Hollow(), FLinearColor::White, bFocus ? 3.f : 1.5f);
		else U.LockedCard(X, Y, Side, bOver || bFocus, true, true);
		if (Skin.SkinId == Worn)
		{
			U.Fill(Bill(), X, Y + Side - 18.f, Side, 18.f);
			U.Text(TEXT("Worn"), X + Side * 0.5f, Y + Side - 9.f, 13.f, Side - 4.f, Bark(), EDuckTextAlign::Center);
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
	U.Board(Bottle(0.94f), IX, IY, W, H);
	U.Text(bOwned ? Focus->DisplayName : FString(TEXT("???")), TX, IY + 18.f, 17.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	if (bOwned)
	{
		U.Text(Focus->IsDefault() ? FString(TEXT("Original look")) : DuckColors::GetRarityName(Focus->Rarity), TX, IY + 38.f, 14.f, TW, GetRichRarityColor(Focus->Rarity));
		U.Paragraph(Focus->Flavor, TX, IY + 61.f, 13.5f, 18.f, TW, 4, BodyInk);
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

	// The collection's page is full: there the toast is slimmer and stands in for the key hints at its foot.
	const bool bSlim = PC->ActiveMenuScreen == EDuckMenuScreen::Collection;
	const float W = bSlim ? 560.f : 392.f;
	const float H = bSlim ? 52.f : 74.f;
	const float S = bMenu ? FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 720.f) : GetCombatHudScale();
	const float Hidden = 1.f - EaseOutCubic(ToastElapsed / 0.35f) + EaseOutCubic((ToastElapsed - (Duration - 0.35f)) / 0.35f);
	FVector2D At;
	if (bSlim)
	{
		At = FVector2D(Canvas->ClipX * 0.5f - 556.f * S, Canvas->ClipY * 0.5f + (271.f + 90.f * Hidden) * S);
	}
	else if (bMenu)
	{
		// At the top, clear of the title. On the champion screen that is left of the dossier.
		const float CX = Canvas->ClipX * (PC->ActiveMenuScreen == EDuckMenuScreen::CharacterSelect ? 0.31f : 0.5f);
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
	const FLinearColor Tint = Skin ? GetRichRarityColor(Skin->Rarity) : BillLit();
	U.Board(bSlim ? Plank() : BottleLit(0.97f), 0.f, 0.f, W, H, 4.f);
	U.Fill(BillLit(), 3.f, 8.f, 4.f, H - 20.f);
	const float Face = H - 20.f;
	if (Skin) U.Portrait(GetPortraitForSkin(Skin), 14.f, 8.f, Face, Tint);
	else U.Disc(Bill(), 14.f + Face * 0.5f, H * 0.5f - 2.f, Face * 0.4f, Face * 0.4f, 36);
	const float TX = Face + 28.f;
	const float TW = W - TX - 14.f;
	const FString Words = Skin ? FString::Printf(TEXT("New skin: %s for %s"), *Skin->DisplayName, *ChampionName(Skin->ClassId)) : Def->Description;
	if (bSlim)
	{
		U.Text(Def->Name, TX, 15.f, 19.f, TW - 110.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(TEXT("Achievement"), TX + TW, 15.f, 14.f, 104.f, BillLit(), EDuckTextAlign::Right);
		U.Text(Words, TX, 36.f, 14.5f, TW, Reed());
		return;
	}
	U.Text(TEXT("Achievement"), TX, 13.f, 13.f, TW, BillLit());
	U.Text(Def->Name, TX, 35.f, 21.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Text(Words, TX, 58.f, 15.f, TW, Reed());
}
