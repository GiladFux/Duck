#pragma once

#include "CoreMinimal.h"

/** What an achievement measures. Every report is a best-so-far value, so progress only rises. */
enum class EDuckFeat : uint8
{
	DefeatCommander,	// Param = campaign chapter 1-5. Value 1
	FlawlessCommander,	// Beat any commander without losing health (barrier may break). Value 1
	PartyCommander,		// Beat any commander with 2+ players. Value 1
	ReachStage,			// Value = stage index
	VisitHaven,			// Value 1
	RunKills,			// Totals for one player in one run
	RunElites,
	RunCrits,
	RunChests,
	RunRelicKinds,		// Different relics carried at once
	GoldHeld,			// Gold carried at once
	MultiKill,			// Kills inside a 4 second window
	RelicsDiscovered	// Collection total, counted by the profile itself
};

struct FDuckAchievementDef
{
	FName Id;
	FString Name;
	FString Description;
	EDuckFeat Feat = EDuckFeat::RunKills;
	int32 Param = 0;		// 0 = any
	int32 Target = 1;
	FName ClassId;			// None = any champion
	FName SkinId;			// Reward. None = recognition only
};

namespace DuckAchievements
{
	/** Champion feats first (grouped by champion), then general ones. Targets can be tuned in Config/Balance/Achievements.ini. */
	DUCK_API const TArray<FDuckAchievementDef>& GetAll();
	DUCK_API const FDuckAchievementDef* Find(FName Id);
}
