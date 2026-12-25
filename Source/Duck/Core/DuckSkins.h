#pragma once

#include "CoreMinimal.h"
#include "DuckTypes.h"

/** A cosmetic look for one champion. Skins never change stats. */
struct DUCK_API FDuckSkinDef
{
	FName SkinId;			// "<ClassId>" for the default look, "<ClassId>_<Name>" otherwise
	FName ClassId;
	FString DisplayName;
	FString Flavor;
	EDuckRarity Rarity = EDuckRarity::Common;
	FName AchievementId;	// None = owned from the start
	FLinearColor Primary = FLinearColor::White;	// Menu tint and hit-flash base
	FLinearColor Accent = FLinearColor::White;

	bool IsDefault() const { return AchievementId.IsNone(); }
	FString GetMeshPath() const;
	FString GetPortraitPath() const;
};

namespace DuckSkins
{
	/** Grouped by champion, default first, then by rising rarity. */
	DUCK_API const TArray<FDuckSkinDef>& GetAll();
	DUCK_API const FDuckSkinDef* Find(FName SkinId);
	DUCK_API TArray<const FDuckSkinDef*> GetForClass(FName ClassId);
	/** SkinId when it belongs to ClassId, otherwise that champion's default. Null only for an unknown champion. */
	DUCK_API const FDuckSkinDef* Resolve(FName ClassId, FName SkinId);
}
