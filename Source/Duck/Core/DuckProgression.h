#pragma once

#include "CoreMinimal.h"

struct FDuckProgression
{
	int32 EnemyXP = 10;
	int32 EliteXP = 25;
	int32 BossXP = 100;
	int32 FirstLevelXP = 50;
	int32 XPIncreasePerLevel = 25;
	float MaxHealthPercent = 15.f;
	float AttackPowerPercent = 10.f;
	float StartingRegenPerSecond = 1.f;
	float RegenPerLevel = 0.5f;

	void Load();
};
