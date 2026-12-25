#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * Party-size scaling. Every rule that depends on how many players are in the run lives here.
 * Tuning is read from [Party] in Config/Balance/Progression.ini. A party of one always returns the solo value.
 */
struct FDuckPartyConfig
{
	// Added per player after the first, as a fraction of the solo value.
	float EnemyHealthPerPlayer = 0.35f;
	float EnemyDamagePerPlayer = 0.06f;
	float BossHealthPerPlayer = 0.80f;
	float BossDamagePerPlayer = 0.08f;
	float DirectorIncomePerPlayer = 0.45f;
	float ChestsPerPlayer = 0.50f;

	// Each member receives Gold / (1 + GoldShareFalloff * (Players - 1)).
	float GoldShareFalloff = 0.15f;

	// Whole units added per player after the first.
	int32 RoamingEnemiesPerPlayer = 6;
	int32 ActiveEnemyCapPerPlayer = 4;
	int32 VaultsPerPlayer = 1;
	int32 ShrinesPerPlayer = 1;
	int32 ShrineGuardsPerPlayer = 1;
	int32 RewardRelicsPerPlayer = 1;

	// Late joiners receive this fraction of the party's average relic count.
	float LateJoinRelicFraction = 0.60f;
};

namespace DuckParty
{
	inline constexpr int32 MaxPlayers = 4;

	DUCK_API const FDuckPartyConfig& Get();

	/** Replicated party size, 1..MaxPlayers. Safe on clients and before the game state exists. */
	DUCK_API int32 Size(const UWorld* World);

	DUCK_API float EnemyHealthMult(int32 Players);
	DUCK_API float EnemyDamageMult(int32 Players);
	DUCK_API float BossHealthMult(int32 Players);
	DUCK_API float BossDamageMult(int32 Players);
	DUCK_API float DirectorIncomeMult(int32 Players);
	DUCK_API int32 ExtraRoamingEnemies(int32 Players);
	/** Headroom added to the hard cap on living enemies. */
	DUCK_API int32 ExtraActiveEnemies(int32 Players);

	DUCK_API int32 ChestCount(int32 SoloCount, int32 Players);
	DUCK_API int32 VaultCount(int32 SoloCount, int32 Players);
	DUCK_API int32 ShrineCount(int32 SoloCount, int32 Players);
	DUCK_API int32 ShrineGuards(int32 SoloCount, int32 Players);
	/** Boss and shrine relic drops, and the free relics at each stage start. */
	DUCK_API int32 RewardRelics(int32 SoloCount, int32 Players);

	/** Gold each member receives from one drop. */
	DUCK_API int32 GoldPerMember(int32 Amount, int32 Players);
}
