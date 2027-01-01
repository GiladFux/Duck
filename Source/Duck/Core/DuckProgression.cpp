#include "Core/DuckProgression.h"
#include "Core/DuckGameState.h"
#include "Engine/World.h"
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
		ReadFloat(TEXT("ThreatPerMinute"), Out.ThreatPerMinute, 0.f, 5.f);
		ReadFloat(TEXT("TimePlayerExponent"), Out.TimePlayerExponent, 0.f, 2.f);
		ReadFloat(TEXT("StartThreatPerPlayer"), Out.StartThreatPerPlayer, 0.f, 5.f);
		ReadFloat(TEXT("ThreatPerEnemyLevel"), Out.ThreatPerEnemyLevel, 0.01f, 100.f);
		ReadFloat(TEXT("EnemyLevelCap"), Out.EnemyLevelCap, 1.f, 9999.f);
		ReadFloat(TEXT("EnemyHealthPerLevel"), Out.EnemyHealthPerLevel, 0.f, 5.f);
		ReadFloat(TEXT("EnemyDamagePerLevel"), Out.EnemyDamagePerLevel, 0.f, 5.f);
		ReadFloat(TEXT("ChestCostExponent"), Out.ChestCostExponent, 0.25f, 4.f);
		ReadFloat(TEXT("AnvilCostExponent"), Out.AnvilCostExponent, 0.25f, 4.f);
		ReadFloat(TEXT("WeaponUpgradeStepBase"), Out.WeaponUpgradeStepBase, 1.05f, 4.f);
		ReadFloat(TEXT("AnvilUseStepBase"), Out.AnvilUseStepBase, 1.05f, 4.f);

		ReadFloat(TEXT("DamageToPlayersMultiplier"), Out.DamageToPlayersMultiplier, 0.f, 10.f);
		ReadFloat(TEXT("EnemyEliteHealthMultiplier"), Out.EnemyEliteHealthMultiplier, 1.0f, 10.f);
		ReadFloat(TEXT("EnemyEliteDamageMultiplier"), Out.EnemyEliteDamageMultiplier, 1.0f, 10.f);
		ReadFloat(TEXT("EnemyMoveSpeedLogSlope"), Out.EnemyMoveSpeedLogSlope, 0.f, 2.f);
		ReadFloat(TEXT("EnemyMoveSpeedMaxBonus"), Out.EnemyMoveSpeedMaxBonus, 0.f, 2.f);
		ReadFloat(TEXT("EnemyAttackRateLogSlope"), Out.EnemyAttackRateLogSlope, 0.f, 2.f);
		ReadFloat(TEXT("EnemyAttackRateMaxBonus"), Out.EnemyAttackRateMaxBonus, 0.f, 2.f);

		ReadFloat(TEXT("BossMoveSpeedLogSlope"), Out.BossMoveSpeedLogSlope, 0.f, 2.f);
		ReadFloat(TEXT("BossMoveSpeedMaxBonus"), Out.BossMoveSpeedMaxBonus, 0.f, 2.f);

		ReadFloat(TEXT("EnemyGoldExponent"), Out.EnemyGoldExponent, 0.f, 3.f);
		ReadFloat(TEXT("GoldGain"), Out.GoldGain, 0.f, 10.f);
		ReadFloat(TEXT("EarlyGoldShare"), Out.EarlyGoldShare, 0.f, 1.f);
		ReadFloat(TEXT("FullGoldThreat"), Out.FullGoldThreat, 1.f, 100.f);

		auto Awareness = [&](const TCHAR* Key, float& Value, float MaxVal)
		{
			float Number = 0.f;
			if (Config.GetFloat(TEXT("Awareness"), Key, Number) && FMath::IsFinite(Number) && Number >= 0.f && Number <= MaxVal) Value = Number;
		};
		Awareness(TEXT("NoticeDistance"), Out.EnemyNoticeDistance, 100000.f);
		Awareness(TEXT("HearDistance"), Out.EnemyHearDistance, 100000.f);
		Awareness(TEXT("ForgetDistance"), Out.EnemyForgetDistance, 100000.f);
		Awareness(TEXT("ForgetSeconds"), Out.EnemyForgetSeconds, 600.f);
		Awareness(TEXT("StrollSpeed"), Out.EnemyStrollSpeed, 1.f);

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

		static_assert(int32(EDuckDifficulty::Hard) + 1 == UE_ARRAY_COUNT(FDuckScalingConfig::Difficulties));
		for (int32 I = 0; I < UE_ARRAY_COUNT(Out.Difficulties); ++I)
		{
			const FString Section = FString(TEXT("Difficulty.")) + DuckScaling::DifficultyName(EDuckDifficulty(I));
			auto Rule = [&](const TCHAR* Key, float& Value, float MinVal, float MaxVal)
			{
				float Number = 0.f;
				if (Config.GetFloat(*Section, Key, Number) && FMath::IsFinite(Number) && Number >= MinVal && Number <= MaxVal) Value = Number;
			};
			FDuckDifficultyRules& Rules = Out.Difficulties[I];
			Rule(TEXT("TimeScale"), Rules.TimeScale, 0.f, 5.f);
			Rule(TEXT("DamageTaken"), Rules.DamageTaken, 0.f, 10.f);
			Rule(TEXT("Regen"), Rules.Regen, 0.f, 10.f);
			Rule(TEXT("MinibossRate"), Rules.MinibossRate, 0.05f, 10.f);
		}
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
	float XPExponent;
	if (Config.GetFloat(TEXT("Experience"), TEXT("XPThreatExponent"), XPExponent) && XPExponent >= 0.f && XPExponent <= 6.f) XPThreatExponent = XPExponent;
	float XPGrowth;
	if (Config.GetFloat(TEXT("Experience"), TEXT("XPGrowthPerLevel"), XPGrowth) && XPGrowth >= 1.01f && XPGrowth <= 10.f) XPGrowthPerLevel = XPGrowth;
	Growth(TEXT("MaxHealthPercent"), MaxHealthPercent);
	Growth(TEXT("AttackPowerPercent"), AttackPowerPercent);
	Growth(TEXT("RegenPercentPerSecond"), RegenPercentPerSecond);
	Growth(TEXT("RegenPerSecond"), RegenPerSecond);

	LoadScalingFromConfig(Config, Scaling);
	GCachedScaling = Scaling;
	bScalingLoaded = true;
}

int32 FDuckProgression::XPToLeave(int32 Level) const
{
	// 1.55 is stored slightly low, so halves need the small push to round up.
	return static_cast<int32>(FMath::Min<double>(MAX_int32, FMath::RoundToDouble(0.001 + FirstLevelXP * FMath::Pow(double(XPGrowthPerLevel), FMath::Max(0, Level - 1)))));
}

int32 FDuckProgression::KillXP(bool bBoss, bool bElite, float Climbed) const
{
	const double Base = bBoss ? BossXP : bElite ? EliteXP : EnemyXP;
	return static_cast<int32>(FMath::Clamp(FMath::RoundToDouble(Base * FMath::Pow(FMath::Max(1., double(Climbed)), double(XPThreatExponent))), 0., 1e9));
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

	float ComputeThreatLevel(int32 StageIndex, float RunElapsedSeconds, int32 Players, EDuckDifficulty Difficulty)
	{
		const FDuckScalingConfig& C = Get();
		const float StageSteps = static_cast<float>(FMath::Max(0, StageIndex - 1));
		const float Minutes = FMath::Max(0.f, RunElapsedSeconds) / 60.f;
		const float PerMinute = C.ThreatPerMinute * FMath::Pow(float(FMath::Clamp(Players, 1, DuckParty::MaxPlayers)), C.TimePlayerExponent) * DifficultyRules(Difficulty).TimeScale;
		const float Raw = (StartThreat(Players) + Minutes * PerMinute) * FMath::Pow(C.StageThreatBase, StageSteps);
		return FMath::Clamp(FMath::IsFinite(Raw) ? Raw : 1.f, 1.f, 5000.f);
	}

	const FDuckDifficultyRules& DifficultyRules(EDuckDifficulty Difficulty)
	{
		const auto& All = Get().Difficulties;
		return All[int32(Difficulty) < UE_ARRAY_COUNT(All) ? int32(Difficulty) : int32(EDuckDifficulty::Normal)];
	}

	const FDuckDifficultyRules& DifficultyRules(const UWorld* World)
	{
		const auto* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
		return DifficultyRules(GS ? GS->Difficulty : EDuckDifficulty::Normal);
	}

	const TCHAR* DifficultyName(EDuckDifficulty Difficulty)
	{
		switch (Difficulty)
		{
		case EDuckDifficulty::Easy: return TEXT("Easy");
		case EDuckDifficulty::Hard: return TEXT("Hard");
		default: return TEXT("Normal");
		}
	}

	float StartThreat(int32 Players)
	{
		return 1.f + Get().StartThreatPerPlayer * (FMath::Clamp(Players, 1, DuckParty::MaxPlayers) - 1);
	}

	float ClimbedThreat(float ThreatLevel, int32 Players)
	{
		return FMath::Max(1.f, ThreatLevel - StartThreat(Players) + 1.f);
	}

	int32 ComputeEnemyLevel(float ThreatLevel, int32 Players)
	{
		const FDuckScalingConfig& C = Get();
		const float Levels = (ClimbedThreat(ThreatLevel, Players) - 1.f) / C.ThreatPerEnemyLevel;
		return FMath::Clamp(1 + FMath::FloorToInt(Levels + KINDA_SMALL_NUMBER), 1, FMath::RoundToInt(C.EnemyLevelCap));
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

	float ComputeEnemyHealthMult(float ThreatLevel, bool bIsElite, int32 Players)
	{
		const FDuckScalingConfig& C = Get();
		return (1.f + C.EnemyHealthPerLevel * (ComputeEnemyLevel(ThreatLevel, Players) - 1)) * (bIsElite ? C.EnemyEliteHealthMultiplier : 1.f);
	}

	float ComputeEnemyDamageMult(float ThreatLevel, bool bIsElite, int32 Players)
	{
		const FDuckScalingConfig& C = Get();
		return (1.f + C.EnemyDamagePerLevel * (ComputeEnemyLevel(ThreatLevel, Players) - 1)) * (bIsElite ? C.EnemyEliteDamageMultiplier : 1.f);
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

	float ComputeBossHealthMult(float ThreatLevel, int32 Players)
	{
		return ComputeEnemyHealthMult(ThreatLevel, false, Players);
	}

	float ComputeBossDamageMult(float ThreatLevel, int32 Players)
	{
		return ComputeEnemyDamageMult(ThreatLevel, false, Players);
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
		const float Raw = static_cast<float>(FMath::Max(1, BaseGold)) * (bIsElite ? 3.f : 1.f) * FMath::Pow(SafeThreat, C.EnemyGoldExponent) * C.GoldGain;
		return FMath::Max(1, FMath::RoundToInt(FMath::Clamp(Raw, 1.f, 250000.f)));
	}

	float EnemyGoldShare(float Climbed)
	{
		const FDuckScalingConfig& C = Get();
		const float Way = C.FullGoldThreat > 1.f ? FMath::Clamp((Climbed - 1.f) / (C.FullGoldThreat - 1.f), 0.f, 1.f) : 1.f;
		return FMath::Lerp(C.EarlyGoldShare, 1.f, Way);
	}
}
