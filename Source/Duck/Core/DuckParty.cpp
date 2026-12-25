#include "Core/DuckParty.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Engine/World.h"

namespace DuckParty
{
	static int32 Extra(int32 Players) { return FMath::Clamp(Players, 1, MaxPlayers) - 1; }

	const FDuckPartyConfig& Get() { return DuckScaling::Get().Party; }

	int32 Size(const UWorld* World)
	{
		const ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
		return GS ? FMath::Clamp(GS->PartySize, 1, MaxPlayers) : 1;
	}

	float EnemyHealthMult(int32 Players) { return 1.f + Get().EnemyHealthPerPlayer * Extra(Players); }
	float EnemyDamageMult(int32 Players) { return 1.f + Get().EnemyDamagePerPlayer * Extra(Players); }
	float BossHealthMult(int32 Players) { return 1.f + Get().BossHealthPerPlayer * Extra(Players); }
	float BossDamageMult(int32 Players) { return 1.f + Get().BossDamagePerPlayer * Extra(Players); }
	float DirectorIncomeMult(int32 Players) { return 1.f + Get().DirectorIncomePerPlayer * Extra(Players); }
	int32 ExtraRoamingEnemies(int32 Players) { return Get().RoamingEnemiesPerPlayer * Extra(Players); }
	int32 ExtraActiveEnemies(int32 Players) { return Get().ActiveEnemyCapPerPlayer * Extra(Players); }

	int32 ChestCount(int32 SoloCount, int32 Players) { return FMath::RoundToInt(SoloCount * (1.f + Get().ChestsPerPlayer * Extra(Players))); }
	int32 VaultCount(int32 SoloCount, int32 Players) { return SoloCount + Get().VaultsPerPlayer * Extra(Players); }
	int32 ShrineCount(int32 SoloCount, int32 Players) { return SoloCount + Get().ShrinesPerPlayer * Extra(Players); }
	int32 ShrineGuards(int32 SoloCount, int32 Players) { return SoloCount + Get().ShrineGuardsPerPlayer * Extra(Players); }
	int32 RewardRelics(int32 SoloCount, int32 Players) { return SoloCount + Get().RewardRelicsPerPlayer * Extra(Players); }

	int32 GoldPerMember(int32 Amount, int32 Players)
	{
		return Amount <= 0 ? 0 : FMath::Max(1, FMath::RoundToInt(Amount / (1.f + Get().GoldShareFalloff * Extra(Players))));
	}
}
