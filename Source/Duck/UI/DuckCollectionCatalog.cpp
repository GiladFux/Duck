#include "UI/DuckCollectionCatalog.h"
#include "Character/DuckCharacterClassData.h"
#include "Core/DuckAchievements.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"

namespace DuckCollection
{
	TArray<FEntry> GetEntries(const UObject* WorldContext, int32 Tab)
	{
		TArray<FEntry> List;
		const auto* Profile = UDuckProfileSubsystem::Get(WorldContext);
		const auto* Registry = UDuckContentRegistry::Get(WorldContext);
		if (!Profile || !Registry) return List;
		auto Add = [&](FName Id, bool bFound) -> FEntry&
		{
			FEntry& Entry = List.AddDefaulted_GetRef();
			Entry.Id = Id;
			Entry.bFound = bFound;
			Entry.bUnseen = Profile->IsUnseen(Id);
			return Entry;
		};
		auto FoundFirst = [&](auto RarityOf)
		{
			List.StableSort([&](const FEntry& A, const FEntry& B)
			{
				if (A.bFound != B.bFound) return A.bFound;
				return A.bFound && RarityOf(A) < RarityOf(B);
			});
		};
		switch (Tab)
		{
		case Champions:
			for (const FDuckSkinDef& Skin : DuckSkins::GetAll()) Add(Skin.SkinId, Profile->IsSkinUnlocked(Skin.SkinId)).Skin = &Skin;
			break;
		case Relics:
			for (const UDuckRelicData* Relic : Registry->GetAllRelics()) if (Relic) Add(Relic->RelicId, Profile->IsDiscovered(Relic)).Relic = Relic;
			for (const UDuckRelicData* Relic : Registry->GetSacrifices()) if (Relic) Add(Relic->RelicId, Profile->IsDiscovered(Relic)).Relic = Relic;
			// Sacrifices only feed the altar, so they close the row of found relics.
			FoundFirst([](const FEntry& E) { return int32(E.Relic->Rarity) + (E.Relic->IsSacrifice() ? 100 : 0); });
			break;
		case Equipment:
			// Weapons belong to their champions and never drop.
			for (const UDuckItemData* Item : Registry->GetAllItems())
			{
				if (Item && Item->Category == EDuckItemCategory::Consumable) Add(Item->ItemId, Profile->IsDiscovered(Item)).Item = Item;
			}
			FoundFirst([](const FEntry& E) { return int32(E.Item->Rarity); });
			break;
		case Achievements:
			for (const FDuckAchievementDef& Def : DuckAchievements::GetAll()) Add(Def.Id, Profile->IsAchieved(Def.Id)).Achievement = &Def;
			break;
		default: break;
		}
		return List;
	}

	int32 GetColumns(int32 Tab)
	{
		static constexpr int32 Columns[NumTabs] = { 4, 8, 3, 1 };
		return Columns[FMath::Clamp(Tab, 0, NumTabs - 1)];
	}

	void OpenTab(ADuckPlayerController& PC, int32 Tab)
	{
		PC.CollectionTab = (Tab + NumTabs) % NumTabs;
		PC.CollectionIndex = 0;
	}

	void Close(ADuckPlayerController& PC)
	{
		PC.OpenMainMenu();
		PC.HoveredMainMenuIndex = 2;
	}

	void FocusSkin(ADuckPlayerController& PC, FName SkinId)
	{
		PC.FocusedSkinId = SkinId;
		auto* Profile = UDuckProfileSubsystem::Get(&PC);
		const FDuckSkinDef* Skin = DuckSkins::Find(SkinId);
		if (Profile && Skin && Profile->GetEquippedSkin(Skin->ClassId) != SkinId) PC.EquipSkin(SkinId);
	}

	void CycleSkin(ADuckPlayerController& PC, int32 Step)
	{
		const auto* Registry = UDuckContentRegistry::Get(&PC);
		const UDuckCharacterClassData* Hero = Registry ? Registry->GetClassByIndex(PC.SelectedMenuClassIndex) : nullptr;
		const TArray<const FDuckSkinDef*> Skins = Hero ? DuckSkins::GetForClass(Hero->ClassId) : TArray<const FDuckSkinDef*>();
		if (Skins.Num() < 2) return;
		const int32 Current = FMath::Max(0, Skins.Find(GetFocusedSkin(PC, Hero->ClassId)));
		FocusSkin(PC, Skins[(Current + Step + Skins.Num()) % Skins.Num()]->SkinId);
	}

	const FDuckSkinDef* GetFocusedSkin(const ADuckPlayerController& PC, FName ClassId)
	{
		const FDuckSkinDef* Focus = DuckSkins::Find(PC.FocusedSkinId);
		if (Focus && Focus->ClassId == ClassId) return Focus;
		const auto* Profile = UDuckProfileSubsystem::Get(&PC);
		return DuckSkins::Resolve(ClassId, Profile ? Profile->GetEquippedSkin(ClassId) : ClassId);
	}
}
