#pragma once

#include "CoreMinimal.h"
#include "DuckAchievements.generated.h"

/** What a player did. The names are part of the saved profile, so never rename one. */
UENUM()
enum class EDuckFeat : uint8
{
	// Totals: add up over every run
	DefeatCommander,	// Param = campaign chapter 1-5
	FlawlessCommander,	// The same without losing health (barrier may break)
	HardCommander,		// The same on Hard
	LoopCommander,		// The same past stage five of the run
	PartyCommander,		// The same with 2+ players
	VisitHaven,			// Param = stage
	RunsFinished,		// Fell, or went home after Malcor
	Kills,
	Elites,
	Minibosses,			// Everyone in the party is credited
	Crits,
	Chests,
	GoldEarned,

	// Bests: the highest value in one run
	ReachStage,
	RelicKinds,			// Different relics collected in the run
	MultiKill,			// Kills inside a 4 second window

	Num UMETA(Hidden)
};

/** One counter of one player in one run. Values only rise during a run, so a repeated report adds nothing. */
USTRUCT()
struct FDuckFeatReport
{
	GENERATED_BODY()

	UPROPERTY() FGuid Run;
	UPROPERTY() int32 Session = 0;	// Tells apart the counters of someone who left the run and came back
	UPROPERTY() EDuckFeat Feat = EDuckFeat::Kills;
	UPROPERTY() FName ClassId;
	UPROPERTY() int32 Param = 0;
	UPROPERTY() int32 Value = 0;
};

struct FDuckAchievementDef
{
	FName Id;
	FString Name;
	FString Description;	// {0} = Target, {1} = PerRun
	EDuckFeat Feat = EDuckFeat::Kills;
	int32 Param = 0;		// 0 = any
	int32 Target = 2;
	int32 PerRun = 0;		// Above 0: Target counts the runs in which the best value got this high
	FName ClassId;			// None = any champion
	FName SkinId;			// Reward. None = recognition only
};

namespace DuckAchievements
{
	/** Champion feats first (grouped by champion), then general ones. Amounts can be tuned in Config/Balance/Achievements.ini. */
	DUCK_API const TArray<FDuckAchievementDef>& GetAll();
	DUCK_API const FDuckAchievementDef* Find(FName Id);
	DUCK_API bool IsTotal(EDuckFeat Feat);
	/** Says in a few words whether progress carries over between runs. */
	DUCK_API FString GetScope(const FDuckAchievementDef& Def);
	/**
	 * The most one player can get out of a normal run: five stages, at most six minutes of exploring each, killing and opening
	 * everything there is. Docs/SKINS.md explains the numbers. No achievement may be within reach of that.
	 */
	DUCK_API int32 GetNormalRunMax(EDuckFeat Feat, int32 Param);
}
