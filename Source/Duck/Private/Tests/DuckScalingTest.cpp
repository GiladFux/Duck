#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GAS/DuckAttributeSet.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckLootChest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckScalingTest, "Duck.Scaling",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckScalingTest::RunTest(const FString& Parameters)
{
	DuckScaling::Reload();

	// 1. ThreatLevel must grow strictly exponentially in BOTH stage index and run time (accelerating slope).
	const float T_S1_0 = DuckScaling::ComputeThreatLevel(1, 0.f);
	const float T_S1_3 = DuckScaling::ComputeThreatLevel(1, 180.f);
	const float T_S1_6 = DuckScaling::ComputeThreatLevel(1, 360.f);
	const float T_S2_0 = DuckScaling::ComputeThreatLevel(2, 0.f);
	const float T_S3_0 = DuckScaling::ComputeThreatLevel(3, 0.f);
	const float T_S5_18 = DuckScaling::ComputeThreatLevel(5, 1080.f);
	const float T_S6_25s = DuckScaling::ComputeThreatLevel(6, 25.f);

	TestTrue(TEXT("Stage 1 start threat is 1.0"), FMath::IsNearlyEqual(T_S1_0, 1.f, 0.001f));
	TestTrue(TEXT("Time scaling is strictly accelerating (exponential, not linear)"),
		(T_S1_6 - T_S1_3) > (T_S1_3 - T_S1_0) * 1.15f);
	TestTrue(TEXT("Stage scaling is strictly accelerating (exponential, not linear)"),
		(T_S3_0 - T_S2_0) > (T_S2_0 - T_S1_0) * 1.25f);
	TestTrue(TEXT("Late Stage 5 (18m) threat exceeds 35x"), T_S5_18 > 35.f);
	TestTrue(TEXT("Stage 6 campaign test threshold (>5.0) holds"), T_S6_25s > 5.f);

	// 2. Chest costs grow exponentially across floors AND with elapsed time on a floor.
	const int32 Chest_S1_0 = DuckScaling::ComputeChestCost(45, T_S1_0);
	const int32 Chest_S1_3 = DuckScaling::ComputeChestCost(45, T_S1_3);
	const int32 Chest_S1_6 = DuckScaling::ComputeChestCost(45, T_S1_6);
	const int32 Chest_S3_0 = DuckScaling::ComputeChestCost(45, T_S3_0);
	const int32 Chest_S5_18 = DuckScaling::ComputeChestCost(45, T_S5_18);
	const int32 Vault_S5_18 = DuckScaling::ComputeChestCost(90, T_S5_18);

	TestEqual(TEXT("Stage 1 0:00 base chest cost is 45"), Chest_S1_0, 45);
	TestTrue(TEXT("Chest cost rises with time on floor 1"), Chest_S1_3 > Chest_S1_0 && Chest_S1_6 > Chest_S1_3);
	TestTrue(TEXT("Chest cost accelerates with time"), (Chest_S1_6 - Chest_S1_3) > (Chest_S1_3 - Chest_S1_0));
	TestTrue(TEXT("Chest cost jumps exponentially across floors"), Chest_S3_0 >= 130 && Chest_S5_18 >= 5000);
	TestTrue(TEXT("Vault stays costlier than regular chest"), Vault_S5_18 > Chest_S5_18);

	// 3. Anvil costs (Weapon Upgrade + Relic Forge) grow exponentially with floor, time, AND repeat uses.
	const int32 Wep_L0_S1 = DuckScaling::ComputeWeaponUpgradeCost(75, 0, T_S1_0);
	const int32 Wep_L1_S1 = DuckScaling::ComputeWeaponUpgradeCost(75, 1, T_S1_0);
	const int32 Wep_L2_S1 = DuckScaling::ComputeWeaponUpgradeCost(75, 2, T_S1_0);
	const int32 Wep_L3_S1 = DuckScaling::ComputeWeaponUpgradeCost(75, 3, T_S1_0);
	const int32 Wep_L0_S5 = DuckScaling::ComputeWeaponUpgradeCost(75, 0, T_S5_18);
	TestEqual(TEXT("Stage 1 +1 weapon upgrade starts at 75"), Wep_L0_S1, 75);
	TestTrue(TEXT("Weapon upgrade step cost is strictly exponential (not +35 linear)"),
		(Wep_L3_S1 - Wep_L2_S1) > (Wep_L2_S1 - Wep_L1_S1) && (Wep_L2_S1 - Wep_L1_S1) > (Wep_L1_S1 - Wep_L0_S1));
	TestTrue(TEXT("Weapon upgrade scales exponentially by floor/time too"), Wep_L0_S5 >= 10000);

	const float AnvilStep = DuckScaling::Get().AnvilUseStepBase;
	const int32 Forge_U0_S1 = DuckScaling::ComputeAnvilCost(135, T_S1_0, 0, AnvilStep);
	const int32 Forge_U1_S1 = DuckScaling::ComputeAnvilCost(135, T_S1_0, 1, AnvilStep);
	const int32 Forge_U2_S1 = DuckScaling::ComputeAnvilCost(135, T_S1_0, 2, AnvilStep);
	const int32 Forge_U0_S5 = DuckScaling::ComputeAnvilCost(135, T_S5_18, 0, AnvilStep);
	TestEqual(TEXT("Stage 1 1st relic anvil starts at 135"), Forge_U0_S1, 135);
	TestTrue(TEXT("Relic anvil per-use cost accelerates exponentially"),
		(Forge_U2_S1 - Forge_U1_S1) > (Forge_U1_S1 - Forge_U0_S1));
	TestTrue(TEXT("Relic anvil floor/time cost scales exponentially"), Forge_U0_S5 >= 18000);

	// 4. Enemy & Boss power scaling are strictly exponential, and chest cost outpaces enemy gold drops.
	const float EnHP_S1 = DuckScaling::ComputeEnemyHealthMult(T_S1_0, false);
	const float EnHP_S2 = DuckScaling::ComputeEnemyHealthMult(T_S2_0, false);
	const float EnHP_S3 = DuckScaling::ComputeEnemyHealthMult(T_S3_0, false);
	const float EnHP_S5 = DuckScaling::ComputeEnemyHealthMult(T_S5_18, false);
	const float EnDmg_S1 = DuckScaling::ComputeEnemyDamageMult(T_S1_0, false);
	const float EnDmg_S5 = DuckScaling::ComputeEnemyDamageMult(T_S5_18, false);
	const float BossHP_S5 = DuckScaling::ComputeBossHealthMult(T_S5_18);
	const float BossDmg_S5 = DuckScaling::ComputeBossDamageMult(T_S5_18);

	TestTrue(TEXT("Enemy HP curve accelerates exponentially across stages"), (EnHP_S3 - EnHP_S2) > (EnHP_S2 - EnHP_S1) * 1.4f);
	TestTrue(TEXT("Stage 5 enemy HP exceeds 55x"), EnHP_S5 > 55.f);
	TestTrue(TEXT("Stage 5 enemy damage exceeds 12x"), EnDmg_S5 > 12.f && EnDmg_S5 > EnDmg_S1);
	TestTrue(TEXT("Stage 5 boss HP & damage scale exponentially"), BossHP_S5 > 45.f && BossDmg_S5 > 12.f);
	TestTrue(TEXT("High-threat enemies move faster and attack faster"),
		DuckScaling::ComputeEnemyMoveSpeedMult(T_S5_18, false) > 1.35f &&
		DuckScaling::ComputeEnemyAttackCooldownScale(T_S5_18) < 0.62f);

	const float KillsPerChest_S1 = float(Chest_S1_0) / float(DuckScaling::ComputeGoldReward(12, T_S1_0, false));
	const float KillsPerChest_S5 = float(Chest_S5_18) / float(DuckScaling::ComputeGoldReward(12, T_S5_18, false));
	TestTrue(TEXT("Chest inflation outpaces enemy gold drops so kills-per-chest increases"),
		KillsPerChest_S5 > KillsPerChest_S1 * 6.0f);

	// 5. Live actor verification in the active standalone world (if running in -game).
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetNetMode() == NM_Standalone)
		{
			World = Context.World();
			break;
		}
	}
	if (World)
	{
		if (ADuckGameState* GS = World->GetGameState<ADuckGameState>())
		{
			const float SavedThreat = GS->ThreatLevel;
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

			GS->ThreatLevel = T_S1_0;
			ADuckLootChest* TestChest = World->SpawnActor<ADuckLootChest>(FVector(0.f, 0.f, 500.f), FRotator::ZeroRotator, Params);
			ADuckCraftingStation* TestAnvil = World->SpawnActor<ADuckCraftingStation>(FVector(300.f, 0.f, 500.f), FRotator::ZeroRotator, Params);
			if (TestNotNull(TEXT("Live chest spawned"), TestChest) && TestNotNull(TEXT("Live anvil spawned"), TestAnvil))
			{
				TestAnvil->SetStationAction(EDuckStationAction::ForgeRandomRelic);
				const int32 ChestEarly = TestChest->GoldCost;
				const int32 AnvilEarly = TestAnvil->GetCurrentGoldCost();

				GS->ThreatLevel = T_S5_18;
				TestChest->RefreshScaledGoldCost();
				const int32 ChestLate = TestChest->GoldCost;
				const int32 AnvilLate = TestAnvil->GetCurrentGoldCost();

				TestTrue(TEXT("Live chest cost refreshes exponentially with floor/time threat"), ChestLate > ChestEarly * 20);
				TestTrue(TEXT("Live anvil cost scales exponentially with floor/time threat"), AnvilLate > AnvilEarly * 20);

				TestChest->Destroy();
				TestAnvil->Destroy();
			}

			if (const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(World); Registry && !Registry->GetAllEnemies().IsEmpty())
			{
				UDuckEnemyData* Sample = Registry->GetAllEnemies()[0];
				ADuckEnemyCharacter* EarlyEnemy = World->SpawnActor<ADuckEnemyCharacter>(FVector(600.f, 0.f, 500.f), FRotator::ZeroRotator, Params);
				ADuckEnemyCharacter* LateEnemy = World->SpawnActor<ADuckEnemyCharacter>(FVector(900.f, 0.f, 500.f), FRotator::ZeroRotator, Params);
				if (EarlyEnemy && LateEnemy)
				{
					EarlyEnemy->InitializeEnemy(Sample, T_S1_0, EDuckEliteAffix::None, 1);
					LateEnemy->InitializeEnemy(Sample, T_S5_18, EDuckEliteAffix::None, 5);
					TestTrue(TEXT("Live late-stage enemy has exponentially higher HP & AP"),
						LateEnemy->AttributeSet->GetMaxHealth() > EarlyEnemy->AttributeSet->GetMaxHealth() * 14.f &&
						LateEnemy->AttributeSet->GetAttackPower() > EarlyEnemy->AttributeSet->GetAttackPower() * 5.f);
					TestTrue(TEXT("Live late-stage enemy attacks faster"),
						LateEnemy->GetEffectiveAttackCooldown() < EarlyEnemy->GetEffectiveAttackCooldown() * 0.75f);
					EarlyEnemy->Destroy();
					LateEnemy->Destroy();
				}
			}

			GS->ThreatLevel = SavedThreat;
		}
	}

	return true;
}

#endif
