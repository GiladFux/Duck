#pragma once

#include "CoreTypes.h"

class UDuckItemData;
class UDuckRelicData;

namespace DuckIconPaths
{
	// A pink and black question-mark block, so a forgotten icon or model is easy to spot.
	inline constexpr const TCHAR* Missing = TEXT("/Game/Duck/Textures/Icons/T_Icon_Missing.T_Icon_Missing");

	// Borrowed object paths. Null data returns nullptr, unknown data returns Missing.
	DUCK_API const TCHAR* ForItem(const UDuckItemData* Item);
	DUCK_API const TCHAR* ForRelic(const UDuckRelicData* Relic);
}
