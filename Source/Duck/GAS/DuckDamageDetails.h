#pragma once

#include "CoreMinimal.h"

class ADuckPlayerState;
class UDuckGameplayAbility;
class UDuckItemData;
class UDuckRelicData;

/** One kind of hit an ability deals. Damage is in shares of Attack Power, like the ability's own damage call. */
struct FDuckDamagePart
{
	FString Label;
	TArray<float> Scales;		// One entry per combo step
	int32 Count = 1;
	int32 SplitVolley = 0;		// Briar Mirror: 0 = cannot split, MeleeHit = extra slash, otherwise the number of shots fired together
	float BonusCrit = 0.f;		// Added to the crit chance. 1 = always crits, NoCrit = never does
	FString Suffix;

	static constexpr int32 MeleeHit = -1;
	static constexpr float NoCrit = -1.f;
};

/** Text lines shown while Alt is held: current damage with the player's stats and relics, then the proc coefficient. */
namespace DuckDetails
{
	/** Damage of one hit against a target without damage marks, rounded like the real hit. Iron Knuckle leaves relic hits alone. */
	DUCK_API float HitDamage(const ADuckPlayerState* PS, float Scale, float FlatDamage = 0.f, bool bCrit = false, bool bFromRelic = false);

	DUCK_API TArray<FString> ForAbility(const UDuckGameplayAbility* Ability, const ADuckPlayerState* PS);
	/** A relic the player does not hold is shown as if they had one copy. */
	DUCK_API TArray<FString> ForRelic(const UDuckRelicData* Relic, const ADuckPlayerState* PS);
	DUCK_API TArray<FString> ForItem(const UDuckItemData* Item, const ADuckPlayerState* PS);
}
