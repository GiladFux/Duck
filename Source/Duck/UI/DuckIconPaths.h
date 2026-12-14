#pragma once

#include "CoreTypes.h"

class UDuckItemData;
class UDuckRelicData;

namespace DuckIconPaths
{
	// Borrowed object paths. Null data returns nullptr.
	DUCK_API const TCHAR* ForItem(const UDuckItemData* Item);
	DUCK_API const TCHAR* ForRelic(const UDuckRelicData* Relic);
}
