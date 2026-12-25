#pragma once

#include "CoreMinimal.h"

class ADuckPlayerController;
class UDuckItemData;
class UDuckRelicData;
struct FDuckAchievementDef;
struct FDuckSkinDef;

/** What the collection screen lists. Shared by its drawing and its keyboard and gamepad control. */
namespace DuckCollection
{
	enum ETab : int32 { Champions, Relics, Equipment, Achievements, NumTabs };

	struct FEntry
	{
		const FDuckSkinDef* Skin = nullptr;
		const UDuckRelicData* Relic = nullptr;
		const UDuckItemData* Item = nullptr;
		const FDuckAchievementDef* Achievement = nullptr;
		FName Id;
		bool bFound = false;
		bool bUnseen = false;
	};

	/** Relics and equipment: found ones by rarity, then the rest in one block, so a lock's place says nothing about what it hides. */
	TArray<FEntry> GetEntries(const UObject* WorldContext, int32 Tab);
	int32 GetColumns(int32 Tab);

	void OpenTab(ADuckPlayerController& PC, int32 Tab);
	void Close(ADuckPlayerController& PC);

	/** Champion screen: wears an owned skin at once and only looks at a locked one. */
	void FocusSkin(ADuckPlayerController& PC, FName SkinId);
	void CycleSkin(ADuckPlayerController& PC, int32 Step);
	/** The skin in focus for a champion: the one last looked at, otherwise the equipped one. */
	const FDuckSkinDef* GetFocusedSkin(const ADuckPlayerController& PC, FName ClassId);
}
