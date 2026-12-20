#pragma once

#include "CoreMinimal.h"
#include "DuckTypes.h"

class UDuckContentRegistry;
class UDuckInventoryComponent;
class UDuckItemData;
class UDuckRelicComponent;
class UDuckRelicData;

namespace DuckSandbox
{
	enum class ESort : uint8 { Name, Rarity, Synergy };
	enum class ETag : uint8
	{
		Fire, Frost, Lightning, Arcane, Pierce, Bounce, Split, Homing,
		Blast, Size, Speed, Dash, Volley, Orbit, Trigger, Owned, Count
	};

	constexpr uint32 Bit(ETag Tag) { return 1u << static_cast<uint8>(Tag); }
	const TCHAR* Label(ETag Tag);
	uint32 TagsFor(const UDuckRelicData& Relic);
	FString TagLine(uint32 Tags);

	struct FChoice
	{
		FString Name;
		UDuckRelicData* Relic = nullptr;
		UDuckItemData* Item = nullptr;
		EDuckRarity Rarity = EDuckRarity::Common;
		uint32 Tags = 0;
		int32 SearchScore = 0;
	};

	struct FFilter
	{
		FString Query;
		uint32 Tags = 0;
		ESort Sort = ESort::Name;
		bool bMatchAll = false;

		int32 EvaluateSearch(const FChoice& Choice, const FString& NormalizedQuery, const TArray<FString>& Words) const;
		bool Matches(const FChoice& Choice, const TArray<FString>& Words) const;
		bool Before(const FChoice& A, const FChoice& B) const;
	};

	TArray<FChoice> BuildChoices(
		const UDuckContentRegistry& Registry,
		const UDuckRelicComponent* Relics,
		int32 Tab,
		const FFilter& Filter,
		const UDuckInventoryComponent* Inv = nullptr);
}
