#include "Core/DuckProgression.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void FDuckProgression::Load()
{
	const FString Path = FPaths::ProjectConfigDir() / TEXT("Balance/Progression.ini");
	FString Contents;
	if (!FFileHelper::LoadFileToString(Contents, *Path))
	{
		UE_LOG(LogTemp, Warning, TEXT("Duck: missing %s, using default progression."), *Path);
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
	Experience(TEXT("XPIncreasePerLevel"), XPIncreasePerLevel);
	Growth(TEXT("MaxHealthPercent"), MaxHealthPercent);
	Growth(TEXT("AttackPowerPercent"), AttackPowerPercent);
	Growth(TEXT("StartingRegenPerSecond"), StartingRegenPerSecond);
	Growth(TEXT("RegenPerLevel"), RegenPerLevel);
}
