#include "Core/DuckProgression.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	FDuckScalingConfig GCachedScaling;
	bool bScalingLoaded = false;

	void LoadScalingFromConfig(const FConfigFile& Config, FDuckScalingConfig& Out)
	{
		Out = FDuckScalingConfig{};
		auto ReadFloat = [&](const TCHAR* Key, float& Value, float MinVal, float MaxVal = 100.f)
		{
			float Number = 0.f;
			if (Config.GetFloat(TEXT("Scaling"), Key, Number) && FMath::IsFinite(Number) && Number >= MinVal && Number <= MaxVal)
			{
				Value = Number;
			}
		};

		ReadFloat(TEXT("StageThreatBase"), Out.StageThreatBase, 1.01f, 5.f);
		ReadFloat(TEXT("TimeThreatPerMinute"), Out.TimeThreatPerMinute, 1.005f, 3.f);
		ReadFloat(TEXT("ChestCostExponent"), Out.ChestCostExponent, 0.25f, 4.f);
		ReadFloat(TEXT("AnvilCostExponent"), Out.AnvilCostExponent, 0.25f, 4.f);
		ReadFloat(TEXT("WeaponUpgradeStepBase"), Out.WeaponUpgradeStepBase, 1.05f, 4.f);
		ReadFloat(TEXT("AnvilUseStepBase"), Out.AnvilUseStepBase, 1.05f, 4.f);

		ReadFloat(TEXT("DamageToPlayersMultiplier"), Out.DamageToPlayersMultiplier, 0.f, 10.f);
		ReadFloat(TEXT("EnemyHealthExponent"), Out.EnemyHealthExponent, 0.25f, 4.f);
		ReadFloat(TEXT("EnemyDamageExponent"), Out.EnemyDamageExponent, 0.15f, 4.f);
		ReadFloat(TEXT("EnemyEliteHealthMultiplier"), Out.EnemyEliteHealthMultiplier, 1.0f, 10.f);
		ReadFloat(TEXT("EnemyEliteDamageMultiplier"), Out.EnemyEliteDamageMultiplier, 1.0f, 10.f);
		ReadFloat(TEXT("EnemyMoveSpeedLogSlope"), Out.EnemyMoveSpeedLogSlope, 0.f, 2.f);
		ReadFloat(TEXT("EnemyMoveSpeedMaxBonus"), Out.EnemyMoveSpeedMaxBonus, 0.f, 2.f);
		ReadFloat(TEXT("EnemyAttackRateLogSlope"), Out.EnemyAttackRateLogSlope, 0.f, 2.f);
		ReadFloat(TEXT("EnemyAttackRateMaxBonus"), Out.EnemyAttackRateMaxBonus, 0.f, 2.f);

		ReadFloat(TEXT("BossHealthExponent"), Out.BossHealthExponent, 0.25f, 4.f);
		ReadFloat(TEXT("BossDamageExponent"), Out.BossDamageExponent, 0.15f, 4.f);
		ReadFloat(TEXT("BossMoveSpeedLogSlope"), Out.BossMoveSpeedLogSlope, 0.f, 2.f);
		ReadFloat(TEXT("BossMoveSpeedMaxBonus"), Out.BossMoveSpeedMaxBonus, 0.f, 2.f);

		ReadFloat(TEXT("EnemyGoldExponent"), Out.EnemyGoldExponent, 0.f, 3.f);

		auto PartyFloat = [&](const TCHAR* Key, float& Value, float MaxVal)
		{
			float Number = 0.f;
			if (Config.GetFloat(TEXT("Party"), Key, Number) && FMath::IsFinite(Number) && Number >= 0.f && Number <= MaxVal) Value = Number;
		};
		auto PartyInt = [&](const TCHAR* Key, int32& Value, int32 MaxVal)
		{
			int32 Number = 0;
			if (Config.GetInt(TEXT("Party"), Key, Number) && Number >= 0 && Number <= MaxVal) Value = Number;
		};
		FDuckPartyConfig& Party = Out.Party;
		PartyFloat(TEXT("EnemyHealthPerPlayer"), Party.EnemyHealthPerPlayer, 5.f);
		PartyFloat(TEXT("EnemyDamagePerPlayer"), Party.EnemyDamagePerPlayer, 2.f);
		PartyFloat(TEXT("BossHealthPerPlayer"), Party.BossHealthPerPlayer, 5.f);
		PartyFloat(TEXT("BossDamagePerPlayer"), Party.BossDamagePerPlayer, 2.f);
		PartyFloat(TEXT("DirectorIncomePerPlayer"), Party.DirectorIncomePerPlayer, 5.f);
		PartyFloat(TEXT("ChestsPerPlayer"), Party.ChestsPerPlayer, 0.5f);
		PartyFloat(TEXT("GoldShareFalloff"), Party.GoldShareFalloff, 5.f);
		PartyFloat(TEXT("LateJoinRelicFraction"), Party.LateJoinRelicFraction, 1.f);
		PartyInt(TEXT("RoamingEnemiesPerPlayer"), Party.RoamingEnemiesPerPlayer, 20);
		PartyInt(TEXT("ActiveEnemyCapPerPlayer"), Party.ActiveEnemyCapPerPlayer, 20);
		// The ceilings on placed rewards are what the smallest stage can hold.
		PartyInt(TEXT("VaultsPerPlayer"), Party.VaultsPerPlayer, 3);
		PartyInt(TEXT("ShrinesPerPlayer"), Party.ShrinesPerPlayer, 1);
		PartyInt(TEXT("ShrineGuardsPerPlayer"), Party.ShrineGuardsPerPlayer, 4);
		PartyInt(TEXT("RewardRelicsPerPlayer"), Party.RewardRelicsPerPlayer, 4);
	}
}

void FDuckProgression::Load()
{
	const FString Path = FPaths::ProjectConfigDir() / TEXT("Balance/Progression.ini");
	FString Contents;
	if (!FFileHelper::LoadFileToString(Contents, *Path))
	{
		UE_LOG(LogTemp, Warning, TEXT("Duck: missing %s, using default progression."), *Path);
		Scaling = FDuckScalingConfig{};
		GCachedScaling = Scaling;
		bScalingLoaded = true;
		return;
	}
	FConfigFile Config;
	Config.ProcessInputFileContents(Contents, Path);
	auto Experience = [&](const TCHAR* Key, int32& Value, int32 Minimum = 0)
	{
		int32 Number;
		if (Config.GetInt(TEXT("Experience"), Key, Number) && Number >= Minimum) Value = Number;
	};
	auto Growth = [&](const TCHAR* Key, float& Value)
	{
		float Number;
		if (Config.GetFloat(TEXT("LevelGrowth"), Key, Number) && FMath::IsFinite(Number) && Number >= 0.f) Value = Number;
	};
	Experience(TEXT("EnemyXP"), EnemyXP);
	Experience(TEXT("EliteXP"), EliteXP);
	Experience(TEXT("BossXP"), BossXP);
	Experience(TEXT("FirstLevelXP"), FirstLevelXP, 1);
	float XPGrowth;
	if (Config.GetFloat(TEXT("Experience"), TEXT("XPGrowthPerLevel"), XPGrowth) && XPGrowth >= 1.01f && XPGrowth <= 10.f) XPGrowthPerLevel = XPGrowth;
	Growth(TEXT("MaxHealthPercent"), MaxHealthPercent);
	Growth(TEXT("AttackPowerPercent"), AttackPowerPercent);
	Growth(TEXT("RegenPercentPerSecond"), RegenPercentPerSecond);

	LoadScalingFromConfig(Config, Scaling);
	GCachedScaling = Scaling;
	bScalingLoaded = true;
}

int32 FDuckProgression::XPToLeave(int32 Level) const
{
	// 1.55 is stored slightly low, so halves need the small push to round up.
	return static_cast<int32>(FMath::Min<double>(MAX_int32, FMath::RoundToDouble(0.001 + FirstLevelXP * FMath::Pow(double(XPGrowthPerLevel), FMath::Max(0, Level - 1)))));
}

namespace DuckScaling
{
	const FDuckScalingConfig& Get()
	{
		if (!bScalingLoaded)
		{
			Reload();
		}
		return GCachedScaling;
	}

	void Reload()
	{
		FDuckProgression Temp;
		Temp.Load();
	}

	float ComputeThreatLevel(int32 StageIndex, float RunElapsedSeconds)
	{
		const FDuckScalingConfig& C = Get();
		const float StageSteps = static_cast<float>(FMath::Max(0, StageIndex - 1));
		const float Minutes = FMath::Max(0.f, RunElapsedSeconds) / 60.f;
		const float Raw = FMath::Pow(C.StageThreatBase, StageSteps) * FMath::Pow(C.TimeThreatPerMinute, Minutes);
		return FMath::Clamp(FMath::IsFinite(Raw) ? Raw : 1.f, 1.f, 5000.f);
	}

	int32 RoundToGoldStep(float RawGold)
	{
		const double Clamped = FMath::Clamp<double>(FMath::IsFinite(RawGold) ? RawGold : 5.0, 5.0, 999995.0);
		return FMath::Max(5, static_cast<int32>(FMath::RoundToInt(Clamped / 5.0)) * 5);
	}

	int32 ComputeChestCost(int32 BaseGoldCost, float ThreatLevel)
	{
		const FDuckScalingConfig& C = Get();
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		return RoundToGoldStep(static_cast<float>(FMath::Max(5, BaseGoldCost)) * FMath::Pow(SafeThreat, C.ChestCostExponent));
	}

	int32 ComputeAnvilCost(int32 BaseGoldCost, float ThreatLevel, int32 Uses, float StepBase)
	{
		const FDuckScalingConfig& C = Get();
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		const float SafeUses = static_cast<float>(FMath::Max(0, Uses));
		const float Mult = FMath::Pow(FMath::Max(1.f, StepBase), SafeUses) * FMath::Pow(SafeThreat, C.AnvilCostExponent);
		return RoundToGoldStep(static_cast<float>(FMath::Max(5, BaseGoldCost)) * Mult);
	}

	int32 ComputeWeaponUpgradeCost(int32 BaseGoldCost, int32 UpgradeLevel, float ThreatLevel)
	{
		const FDuckScalingConfig& C = Get();
		return ComputeAnvilCost(BaseGoldCost, ThreatLevel, UpgradeLevel, C.WeaponUpgradeStepBase);
	}

	int32 ComputeReviveCost(int32 BaseGoldCost, float ThreatLevel)
	{
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		return RoundToGoldStep(static_cast<float>(FMath::Max(5, BaseGoldCost)) * FMath::Pow(SafeThreat, 0.85f));
	}

	float ComputeEnemyHealthMult(float ThreatLevel, bool bIsElite)
	{
		const FDuckScalingConfig& C = Get();
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		return FMath::Pow(SafeThreat, C.EnemyHealthExponent) * (bIsElite ? C.EnemyEliteHealthMultiplier : 1.f);
	}

	float ComputeEnemyDamageMult(float ThreatLevel, bool bIsElite)
	{
		const FDuckScalingConfig& C = Get();
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		return FMath::Pow(SafeThreat, C.EnemyDamageExponent) * (bIsElite ? C.EnemyEliteDamageMultiplier : 1.f);
	}

	float ComputeEnemyMoveSpeedMult(float ThreatLevel, bool bVoltaic)
	{
		const FDuckScalingConfig& C = Get();
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		const float Bonus = FMath::Clamp(C.EnemyMoveSpeedLogSlope * FMath::Loge(SafeThreat), 0.f, C.EnemyMoveSpeedMaxBonus);
		return (1.f + Bonus) * (bVoltaic ? 1.18f : 1.f);
	}

	float ComputeEnemyAttackCooldownScale(float ThreatLevel)
	{
		const FDuckScalingConfig& C = Get();
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		const float Bonus = FMath::Clamp(C.EnemyAttackRateLogSlope * FMath::Loge(SafeThreat), 0.f, C.EnemyAttackRateMaxBonus);
		return 1.f / (1.f + Bonus);
	}

	float ComputeBossHealthMult(float ThreatLevel)
	{
		const FDuckScalingConfig& C = Get();
		return FMath::Pow(FMath::Max(1.f, ThreatLevel), C.BossHealthExponent);
	}

	float ComputeBossDamageMult(float ThreatLevel)
	{
		const FDuckScalingConfig& C = Get();
		return FMath::Pow(FMath::Max(1.f, ThreatLevel), C.BossDamageExponent);
	}

	float ComputeBossMoveSpeedMult(float ThreatLevel)
	{
		const FDuckScalingConfig& C = Get();
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		const float Bonus = FMath::Clamp(C.BossMoveSpeedLogSlope * FMath::Loge(SafeThreat), 0.f, C.BossMoveSpeedMaxBonus);
		return 1.f + Bonus;
	}

	int32 ComputeGoldReward(int32 BaseGold, float ThreatLevel, bool bIsElite)
	{
		const FDuckScalingConfig& C = Get();
		const float SafeThreat = FMath::Max(1.f, ThreatLevel);
		const float Raw = static_cast<float>(FMath::Max(1, BaseGold)) * (bIsElite ? 3.f : 1.f) * FMath::Pow(SafeThreat, C.EnemyGoldExponent);
		return FMath::Max(1, FMath::RoundToInt(FMath::Clamp(Raw, 1.f, 250000.f)));
	}
}
