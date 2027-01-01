#pragma once

#include "CoreMinimal.h"
#include "Core/DuckParty.h"
#include "DuckTypes.h"

/** What a difficulty changes. All 1 on Normal. Values are in [Difficulty.*] of Progression.ini. */
struct FDuckDifficultyRules
{
	float TimeScale = 1.f;		// How fast threat climbs
	float DamageTaken = 1.f;	// By players
	float Regen = 1.f;
	float MinibossRate = 1.f;
};

struct FDuckScalingConfig
{
	// The Risk of Rain 2 difficulty coefficient. Formulas are in Config/Balance/Progression.ini.
	float StageThreatBase = 1.15f;
	float ThreatPerMinute = 0.1012f;
	float TimePlayerExponent = 0.2f;
	float StartThreatPerPlayer = 0.3f;
	float ThreatPerEnemyLevel = 0.33f;
	float EnemyLevelCap = 99.f;
	float EnemyHealthPerLevel = 0.30f;
	float EnemyDamagePerLevel = 0.20f;

	// Economy exponents applied to ThreatLevel
	float ChestCostExponent = 1.25f;
	float AnvilCostExponent = 1.25f;
	float WeaponUpgradeStepBase = 1.70f;
	float AnvilUseStepBase = 1.60f;

	// Enemy and boss power
	float DamageToPlayersMultiplier = 0.75f;
	float EnemyEliteHealthMultiplier = 2.50f;
	float EnemyEliteDamageMultiplier = 1.55f;
	float EnemyMoveSpeedLogSlope = 0.f;
	float EnemyMoveSpeedMaxBonus = 0.45f;
	float EnemyAttackRateLogSlope = 0.f;
	float EnemyAttackRateMaxBonus = 0.75f;

	float BossMoveSpeedLogSlope = 0.f;
	float BossMoveSpeedMaxBonus = 0.24f;

	// Patrols stroll about until a player is this close and in view, or this close at all, or hurts one of them.
	float EnemyNoticeDistance = 2200.f;
	float EnemyHearDistance = 900.f;
	float EnemyForgetDistance = 5000.f;
	float EnemyForgetSeconds = 5.f;
	float EnemyStrollSpeed = 0.5f;	// Share of their speed

	// Below the cost exponents, so a chest takes more kills as the run goes on
	float EnemyGoldExponent = 1.f;
	// Scales every gold drop: enemies, bosses, events and risk shrines
	float GoldGain = 0.5f;
	// Early enemies drop only this share of it. It grows to all of it at FullGoldThreat, the threat shown on screen.
	float EarlyGoldShare = 0.5f;
	float FullGoldThreat = 3.f;

	FDuckPartyConfig Party;

	/** By EDuckDifficulty */
	FDuckDifficultyRules Difficulties[3] = { { 0.5f, 0.7f, 1.5f, 0.7f }, {}, { 1.5f, 1.2f, 0.6f, 1.4f } };
};

struct FDuckProgression
{
	int32 EnemyXP = 3;
	int32 EliteXP = 8;
	int32 BossXP = 60;
	float XPThreatExponent = 1.75f;
	int32 FirstLevelXP = 50;
	float XPGrowthPerLevel = 1.55f;
	float MaxHealthPercent = 30.f;
	float AttackPowerPercent = 20.f;
	float RegenPercentPerSecond = 0.75f;	// Of maximum health
	float RegenPerSecond = 1.f;				// On top, in HP
	FDuckScalingConfig Scaling;

	void Load();
	/** XP from Level to the next. Every step costs XPGrowthPerLevel times the one before. */
	int32 XPToLeave(int32 Level) const;
	/** XP of one kill. Climbed is DuckScaling::ClimbedThreat, so a party does not start with more. */
	int32 KillXP(bool bBoss, bool bElite, float Climbed) const;
};

namespace DuckScaling
{
	DUCK_API const FDuckScalingConfig& Get();
	DUCK_API void Reload();

	DUCK_API float ComputeThreatLevel(int32 StageIndex, float RunElapsedSeconds, int32 Players = 1, EDuckDifficulty Difficulty = EDuckDifficulty::Normal);
	/** An unknown value reads as Normal. */
	DUCK_API const FDuckDifficultyRules& DifficultyRules(EDuckDifficulty Difficulty);
	/** The rules of the current run. Normal without a run. */
	DUCK_API const FDuckDifficultyRules& DifficultyRules(const UWorld* World);
	DUCK_API const TCHAR* DifficultyName(EDuckDifficulty Difficulty);
	/** Threat at the start of a run: 1 when solo. */
	DUCK_API float StartThreat(int32 Players);
	/** Threat without the head start of a party. Starts at 1 for any party size. */
	DUCK_API float ClimbedThreat(float ThreatLevel, int32 Players);
	DUCK_API int32 ComputeEnemyLevel(float ThreatLevel, int32 Players = 1);
	DUCK_API int32 RoundToGoldStep(float RawGold);
	DUCK_API int32 ComputeChestCost(int32 BaseGoldCost, float ThreatLevel);
	DUCK_API int32 ComputeAnvilCost(int32 BaseGoldCost, float ThreatLevel, int32 Uses, float StepBase);
	DUCK_API int32 ComputeWeaponUpgradeCost(int32 BaseGoldCost, int32 UpgradeLevel, float ThreatLevel);
	DUCK_API int32 ComputeReviveCost(int32 BaseGoldCost, float ThreatLevel);

	DUCK_API float ComputeEnemyHealthMult(float ThreatLevel, bool bIsElite, int32 Players = 1);
	DUCK_API float ComputeEnemyDamageMult(float ThreatLevel, bool bIsElite, int32 Players = 1);
	DUCK_API float ComputeEnemyMoveSpeedMult(float ThreatLevel, bool bVoltaic);
	DUCK_API float ComputeEnemyAttackCooldownScale(float ThreatLevel);

	DUCK_API float ComputeBossHealthMult(float ThreatLevel, int32 Players = 1);
	DUCK_API float ComputeBossDamageMult(float ThreatLevel, int32 Players = 1);
	DUCK_API float ComputeBossMoveSpeedMult(float ThreatLevel);

	DUCK_API int32 ComputeGoldReward(int32 BaseGold, float ThreatLevel, bool bIsElite);
	/** Share of its gold an enemy drops. Climbed is ClimbedThreat, so a party starts with the same share. */
	DUCK_API float EnemyGoldShare(float Climbed);
}
