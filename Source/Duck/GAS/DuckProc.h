#pragma once

#include "CoreMinimal.h"

/** Tooltip line, for example "Proc coefficient: 0.3 per pellet". */
inline FString DuckProcNumber(float Coefficient) { return FString::SanitizeFloat(Coefficient, 0); }
inline FString DuckProcLine(const FString& Value) { return TEXT("Proc coefficient: ") + Value; }

/** Relics that already took part in a chain of effects. None of them can trigger from it again. */
using FDuckProcChain = TArray<FName, TInlineAllocator<4>>;

/**
 * How strongly a hit triggers on-hit and on-crit effects.
 * Every such effect multiplies its chance by Coefficient: 1 = normal, 0 = never.
 */
struct FDuckProcInfo
{
	float Coefficient = 1.f;
	FDuckProcChain Chain;
	/** The relic that dealt this hit, when that is not simply the last one in Chain. */
	FName Source;
	/** The hero's own left-click attack, not a shot a relic added to it. */
	bool bMainAttack = false;

	FName GetSource() const { return !Source.IsNone() || Chain.IsEmpty() ? Source : Chain.Last(); }

	/** Dealt by a relic, not by the hero's own attack or ability. A shot that Kingfisher Beak carries on is still the hero's. */
	bool IsRelicDamage() const
	{
		const FName Relic = GetSource();
		return !Relic.IsNone() && Relic != TEXT("KingfisherBeak");
	}

	bool Roll(FName RelicId) const
	{
		return !Chain.Contains(RelicId) && Roll();
	}
	bool Roll() const { return Coefficient > 0.f && (Coefficient >= 1.f || FMath::FRand() < Coefficient); }

	/** The hit dealt by an effect of RelicId that this hit triggered. */
	FDuckProcInfo Next(FName RelicId, float InCoefficient) const
	{
		FDuckProcInfo Result{InCoefficient, Chain, RelicId};
		Result.Chain.AddUnique(RelicId);
		return Result;
	}
};
