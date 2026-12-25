#pragma once

#include "CoreMinimal.h"
#include "Core/DuckParty.h"

struct FDuckScalingConfig
{
	// ThreatLevel(Stage, Minutes) = StageThreatBase^(Stage - 1) * TimeThreatPerMinute^Minutes
	float StageThreatBase = 1.52f;
	float TimeThreatPerMinute = 1.12f;

	// Economy exponents applied to ThreatLevel
	float ChestCostExponent = 1.35f;
	float AnvilCostExponent = 1.38f;
	float WeaponUpgradeStepBase = 1.70f;
	float AnvilUseStepBase = 1.60f;

	// Enemy & Boss exponential power curves
	float DamageToPlayersMultiplier = 0.75f;
	float EnemyHealthExponent = 1.14f;
	float EnemyDamageExponent = 0.72f;
	float EnemyEliteHealthMultiplier = 2.50f;
	float EnemyEliteDamageMultiplier = 1.55f;
	float EnemyMoveSpeedLogSlope = 0.16f;
	float EnemyMoveSpeedMaxBonus = 0.45f;
	float EnemyAttackRateLogSlope = 0.24f;
	float EnemyAttackRateMaxBonus = 0.75f;

	float BossHealthExponent = 1.10f;
	float BossDamageExponent = 0.74f;
	float BossMoveSpeedLogSlope = 0.09f;
	float BossMoveSpeedMaxBonus = 0.24f;

	// Enemy gold lags behind chest/anvil exponent so kills-per-chest escalates with time & floors
	float EnemyGoldExponent = 0.80f;

	FDuckPartyConfig Party;
};

struct FDuckProgression
{
	int32 EnemyXP = 10;
	int32 EliteXP = 25;
	int32 BossXP = 100;
	int32 FirstLevelXP = 50;
	float XPGrowthPerLevel = 1.55f;
	float MaxHealthPercent = 15.f;
	float AttackPowerPercent = 10.f;
	float RegenPercentPerSecond = 1.5f;	// Of maximum health
	FDuckScalingConfig Scaling;

	void Load();
	/** XP from Level to the next. Every step costs XPGrowthPerLevel times the one before. */
	int32 XPToLeave(int32 Level) const;
};

namespace DuckScaling
{
	DUCK_API const FDuckScalingConfig& Get();
	DUCK_API void Reload();

	DUCK_API float ComputeThreatLevel(int32 StageIndex, float RunElapsedSeconds);
	DUCK_API int32 RoundToGoldStep(float RawGold);
	DUCK_API int32 ComputeChestCost(int32 BaseGoldCost, float ThreatLevel);
	DUCK_API int32 ComputeAnvilCost(int32 BaseGoldCost, float ThreatLevel, int32 Uses, float StepBase);
	DUCK_API int32 ComputeWeaponUpgradeCost(int32 BaseGoldCost, int32 UpgradeLevel, float ThreatLevel);
	DUCK_API int32 ComputeReviveCost(int32 BaseGoldCost, float ThreatLevel);

	DUCK_API float ComputeEnemyHealthMult(float ThreatLevel, bool bIsElite);
	DUCK_API float ComputeEnemyDamageMult(float ThreatLevel, bool bIsElite);
	DUCK_API float ComputeEnemyMoveSpeedMult(float ThreatLevel, bool bVoltaic);
	DUCK_API float ComputeEnemyAttackCooldownScale(float ThreatLevel);

	DUCK_API float ComputeBossHealthMult(float ThreatLevel);
	DUCK_API float ComputeBossDamageMult(float ThreatLevel);
	DUCK_API float ComputeBossMoveSpeedMult(float ThreatLevel);

	DUCK_API int32 ComputeGoldReward(int32 BaseGold, float ThreatLevel, bool bIsElite);
}
