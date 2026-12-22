#pragma once

#include "CoreMinimal.h"

class UDuckContentRegistry;

namespace DuckBalance
{
	// Rules that do not belong to a generic stat or triggered effect.
	struct FRelicRules
	{
		// Echoing Armory. The greatsword fires every swing; other weapons every AttacksRequired attacks.
		struct
		{
			int32 AttacksRequired = 3;
			float SwordDamagePercent = 28.f;	// Of the swing's own damage
			float SwordRange = 800.f;
			float CarbineDamagePercent = 60.f;
			int32 CarbineBounces = 4;
			float CarbineBounceBonusPercent = 15.f;
			float StaffDamagePercent = 110.f;
			float StaffBlastRadius = 300.f;
			float ScytheDamagePercent = 90.f;
			float ScytheBlastRadius = 320.f;
			float ScythePullSpeed = 900.f;
			float HalberdDamagePercent = 90.f;
			int32 HalberdThorns = 3;
			float HalberdStunDuration = 0.5f;
		} Armory;
		float SealBonusPercent = 40.f;
		float SealBonusPerExtraStack = 20.f;
		float SealThresholdPercent = 35.f;
		float SealThresholdPerExtraStack = 1.f;
		float FangAttackPowerPercent = 300.f;
		float ChaliceAllyHealPercent = 75.f;
		float CrownThresholdPercent = 25.f;
		float BootMinLandingSpeed = 600.f;
		float KiteLaunchSpeed = 580.f;
		int32 LanternHits = 3;
		int32 AbacusKills = 3;
		int32 QuiverBolts = 2;
		int32 QuiverBoltsPerExtraStack = 1;
		int32 QuiverMaxBolts = 5;
	};
	const FRelicRules& RelicRules();
	void Apply(const UDuckContentRegistry& Registry);
	TConstArrayView<FName> StageEnemies(int32 StageIndex);
	float EquipmentChestFraction();
	float BossValue(int32 StageIndex, const TCHAR* Key, float Default);
	FString BossText(int32 StageIndex, const TCHAR* Key, const FString& Default);
#if WITH_EDITOR
	DUCK_API void RestoreEditorValues();
#endif
}
