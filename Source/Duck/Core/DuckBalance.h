#pragma once

#include "CoreMinimal.h"

class UDuckContentRegistry;

namespace DuckBalance
{
	// Rules that do not belong to a generic stat or triggered effect.
	struct FRelicRules
	{
		// Relative chance of each rarity, Common to Legendary. Rare-or-better rolls use the last three.
		int32 RarityChances[4] = {70, 22, 7, 1};
		// Echoing Armory. The greatsword fires every swing; other weapons every AttacksRequired attacks.
		struct
		{
			int32 AttacksRequired = 3;
			float SwordDamagePercent = 28.f;	// Of the swing's own damage
			float SwordRange = 800.f;
			float SwordProc = 0.2f;	// Proc coefficients
			float CarbineProc = 0.5f;
			float StaffProc = 0.f;
			float ScytheProc = 0.f;
			float HalberdProc = 0.3f;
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
		float CrownThresholdPercent = 40.f;
		float BootMinLandingSpeed = 600.f;
		float BootLaunchSpeed = 650.f;
		float BootMaxMomentum = 3.f;
		float BellBarrier = 15.f;
		float BellBarrierPerExtraStack = 10.f;
		float KeyBarrier = 20.f;
		float KeyBarrierPerExtraStack = 10.f;
		float KeyGold = 5.f;
		float KeyGoldPerExtraStack = 5.f;
		float CombDodgeChancePercent = 50.f;
		float CombDodgeDuration = 0.35f;
		float CombDodgeGrowthPercent = 50.f;	// Each extra copy multiplies the duration
		float EmberBurnPercent = 20.f;	// Attack Power per second inside the fire orb
		float EmberBurnPerExtraStack = 10.f;
		float KiteLaunchSpeed = 580.f;
		float LanternMarkPercent = 2.f;
		float LanternMarkPerExtraStack = 2.f;
		float LanternMarkDuration = 5.f;
		int32 AbacusKills = 10;
		int32 AbacusMaxSteps = 15;
		float CoilReach = 1200.f;
		int32 QuiverBolts = 2;
		int32 QuiverBoltsPerExtraStack = 1;
		int32 QuiverMaxBolts = 5;
	};
	const FRelicRules& RelicRules();

	// Chests, shops and Duck Haven. Set in Stages.ini [Rewards] and Haven.ini.
	struct FRewardRules
	{
		// Shares of all chests, rounded up or down at random each stage.
		float EquipmentChestFraction = 0.08f;
		float TwinChestFraction = 0.08f;
		float CursedChestFraction = 0.1f;
		float GambleChestFraction = 0.1f;
		float TwinCostPercent = 170.f;	// Of a normal chest
		float GambleCostPercent = 60.f;
		float GambleEmptyPercent = 40.f;
		float GambleDoublePercent = 20.f;
		float CursedHealthPercent = 40.f;	// Of maximum health
		float SacrificeChancePercent = 2.f;	// A relic from a chest becomes the Sacrifice of its rarity
		int32 ShopsPerStage = 2;
		int32 ShopCosts[4] = {55, 120, 240, 500};	// Gold by rarity, before the threat raises prices

		float StatPercent = 2.f;	// Of the base stat at the current level, for one Duck Power
		int32 HavenItemCost = 3;
		int32 HavenItemCount = 6;
		int32 AltarEveryStages = 2;
		int32 AltarItemsGiven = 3;
		int32 AltarItemsChosen = 2;
		int32 RaceEveryStages = 3;
		struct FRaceReward { float Seconds; int32 DuckPower; int32 Relics; };
		// Slowest first. A finish earns the last row it is fast enough for.
		TArray<FRaceReward> Race = {{30.f, 1, 0}, {25.f, 3, 0}, {20.f, 7, 0}, {15.f, 10, 1}, {10.f, 15, 2}, {5.f, 20, 3}};

		const FRaceReward* RaceReward(float Seconds) const
		{
			const FRaceReward* Best = nullptr;
			for (const FRaceReward& Row : Race)
			{
				if (Seconds <= Row.Seconds) Best = &Row;
			}
			return Best;
		}
	};
	const FRewardRules& RewardRules();
	void Apply(const UDuckContentRegistry& Registry);
	TConstArrayView<FName> StageEnemies(int32 StageIndex);
	float BossValue(int32 StageIndex, const TCHAR* Key, float Default);
	FString BossText(int32 StageIndex, const TCHAR* Key, const FString& Default);
#if WITH_EDITOR
	DUCK_API void RestoreEditorValues();
#endif
}
