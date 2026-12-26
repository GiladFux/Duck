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

	using namespace DuckScaling;

	// 1. The Risk of Rain 2 difficulty coefficient, worked out by hand for normal difficulty.
	const float Early = ComputeThreatLevel(1, 0.f);
	const float Late = ComputeThreatLevel(5, 1500.f);
	TestEqual(TEXT("A solo run starts at 1"), Early, 1.f, .001f);
	TestEqual(TEXT("Four players start at 1.9"), ComputeThreatLevel(1, 0.f, 4), 1.9f, .001f);
	TestEqual(TEXT("Ten minutes solo"), ComputeThreatLevel(1, 600.f), 2.012f, .001f);
	TestEqual(TEXT("Time adds the same every minute"), ComputeThreatLevel(1, 1200.f) - ComputeThreatLevel(1, 600.f), 1.012f, .001f);
	TestEqual(TEXT("A stage multiplies by 1.15"), ComputeThreatLevel(3, 600.f), 2.012f * 1.15f * 1.15f, .001f);
	TestEqual(TEXT("Stage 5 at 25 minutes solo"), Late, 6.174f, .01f);
	TestEqual(TEXT("Stage 5 at 25 minutes with four"), ComputeThreatLevel(5, 1500.f, 4), 9.162f, .01f);

	// Difficulty only changes how fast threat climbs. Normal is every number above.
	for (const float Seconds : { 0.f, 61.f, 600.f, 1500.f })
	{
		for (int32 P = 1; P <= DuckParty::MaxPlayers; ++P)
		{
			TestTrue(TEXT("Normal is the default"), ComputeThreatLevel(3, Seconds, P, EDuckDifficulty::Normal) == ComputeThreatLevel(3, Seconds, P));
		}
	}
	TestEqual(TEXT("Easy starts at 1"), ComputeThreatLevel(1, 0.f, 1, EDuckDifficulty::Easy), 1.f, .001f);
	TestEqual(TEXT("Hard starts at 1.9 with four"), ComputeThreatLevel(1, 0.f, 4, EDuckDifficulty::Hard), 1.9f, .001f);
	TestEqual(TEXT("Ten minutes on Easy"), ComputeThreatLevel(1, 600.f, 1, EDuckDifficulty::Easy), 1.506f, .001f);
	TestEqual(TEXT("Ten minutes on Hard"), ComputeThreatLevel(1, 600.f, 1, EDuckDifficulty::Hard), 2.518f, .001f);
	auto Rules = [&](EDuckDifficulty Difficulty, float Time, float Damage, float Regen, float Minibosses)
	{
		const FDuckDifficultyRules& Got = DifficultyRules(Difficulty);
		TestEqual(FString(DifficultyName(Difficulty)) + TEXT(" time"), Got.TimeScale, Time);
		TestEqual(FString(DifficultyName(Difficulty)) + TEXT(" damage taken"), Got.DamageTaken, Damage);
		TestEqual(FString(DifficultyName(Difficulty)) + TEXT(" regen"), Got.Regen, Regen);
		TestEqual(FString(DifficultyName(Difficulty)) + TEXT(" minibosses"), Got.MinibossRate, Minibosses);
	};
	Rules(EDuckDifficulty::Easy, .5f, .7f, 1.5f, .7f);
	Rules(EDuckDifficulty::Normal, 1.f, 1.f, 1.f, 1.f);
	Rules(EDuckDifficulty::Hard, 1.5f, 1.2f, .6f, 1.4f);
	TestTrue(TEXT("An unknown difficulty plays as Normal"), &DifficultyRules(EDuckDifficulty(9)) == &DifficultyRules(EDuckDifficulty::Normal));

	// 2. Enemy levels
	for (int32 P = 1; P <= DuckParty::MaxPlayers; ++P)
	{
		TestEqual(TEXT("Enemies start at level 1"), ComputeEnemyLevel(ComputeThreatLevel(1, 0.f, P), P), 1);
		TestEqual(TEXT("The HUD starts at 1"), ClimbedThreat(StartThreat(P), P), 1.f, .001f);
	}
	TestEqual(TEXT("Late enemy level solo"), ComputeEnemyLevel(Late), 16);
	TestEqual(TEXT("Late enemy level with four"), ComputeEnemyLevel(ComputeThreatLevel(5, 1500.f, 4), 4), 23);
	TestEqual(TEXT("Levels stop at 99"), ComputeEnemyLevel(5000.f), 99);
	TestEqual(TEXT("30% health per level"), ComputeEnemyHealthMult(Late, false), 5.5f, .01f);
	TestEqual(TEXT("20% damage per level"), ComputeEnemyDamageMult(Late, false), 4.f, .01f);
	TestEqual(TEXT("Bosses use the same levels"), ComputeBossHealthMult(Late), 5.5f, .01f);
	TestEqual(TEXT("Enemies keep their speed"), ComputeEnemyMoveSpeedMult(Late, false), 1.f);
	TestEqual(TEXT("Enemies keep their attack rate"), ComputeEnemyAttackCooldownScale(Late), 1.f);

	// 3. Economy
	const FDuckProgression XP;
	TestEqual(TEXT("XP of the first kill"), XP.KillXP(false, false, 1.f), 2);
	TestEqual(TEXT("A party starts with the same"), XP.KillXP(false, false, ClimbedThreat(StartThreat(4), 4)), 2);
	TestEqual(TEXT("XP of an elite at threat 4"), XP.KillXP(false, true, 4.f), 160);
	TestEqual(TEXT("XP of a late boss"), XP.KillXP(true, false, 9.f), 9720);
	TestEqual(TEXT("First chest price"), ComputeChestCost(45, Early), 45);
	TestEqual(TEXT("Late chest price"), ComputeChestCost(45, Late), RoundToGoldStep(45.f * FMath::Pow(Late, 1.25f)));
	TestTrue(TEXT("Chests cost more with a party"), ComputeChestCost(45, StartThreat(4)) == 100);
	TestEqual(TEXT("Gold follows threat"), ComputeGoldReward(100, Late, false), FMath::RoundToInt(100.f * Late * Get().GoldGain));
	TestEqual(TEXT("Half of the old gold"), ComputeGoldReward(100, Early, false), 50);
	TestEqual(TEXT("Early enemies drop half their gold"), EnemyGoldShare(1.f), .5f, .001f);
	TestEqual(TEXT("Later all of it"), EnemyGoldShare(3.5f), 1.f, .001f);
	TestEqual(TEXT("First weapon upgrade"), ComputeWeaponUpgradeCost(75, 0, Early), 75);
	TestTrue(TEXT("Repeat upgrades cost more"), ComputeWeaponUpgradeCost(75, 2, Early) > ComputeWeaponUpgradeCost(75, 1, Early));
	TestEqual(TEXT("First relic forge"), ComputeAnvilCost(135, Early, 0, Get().AnvilUseStepBase), 135);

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

			GS->ThreatLevel = Early;
			ADuckLootChest* TestChest = World->SpawnActor<ADuckLootChest>(FVector(0.f, 0.f, 500.f), FRotator::ZeroRotator, Params);
			ADuckCraftingStation* TestAnvil = World->SpawnActor<ADuckCraftingStation>(FVector(300.f, 0.f, 500.f), FRotator::ZeroRotator, Params);
			if (TestNotNull(TEXT("Live chest spawned"), TestChest) && TestNotNull(TEXT("Live anvil spawned"), TestAnvil))
			{
				TestAnvil->SetStationAction(EDuckStationAction::ForgeRandomRelic);
				const int32 ChestEarly = TestChest->GoldCost;
				const int32 AnvilEarly = TestAnvil->GetCurrentGoldCost();

				GS->ThreatLevel = Late;
				TestChest->RefreshScaledGoldCost();
				const int32 ChestLate = TestChest->GoldCost;
				const int32 AnvilLate = TestAnvil->GetCurrentGoldCost();

				TestTrue(TEXT("Live chest cost follows threat"), ChestLate > ChestEarly * 9);
				TestTrue(TEXT("Live anvil cost follows threat"), AnvilLate > AnvilEarly * 9);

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
					EarlyEnemy->InitializeEnemy(Sample, Early, EDuckEliteAffix::None, 1);
					LateEnemy->InitializeEnemy(Sample, Late, EDuckEliteAffix::None, 5);
					TestEqual(TEXT("Live late enemy health"), LateEnemy->AttributeSet->GetMaxHealth(), EarlyEnemy->AttributeSet->GetMaxHealth() * 5.5f, 2.f);
					TestEqual(TEXT("Live late enemy attack"), LateEnemy->AttributeSet->GetAttackPower(), EarlyEnemy->AttributeSet->GetAttackPower() * 4.f, .1f);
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
