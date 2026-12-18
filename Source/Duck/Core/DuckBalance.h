#pragma once

#include "CoreMinimal.h"

class UDuckContentRegistry;

namespace DuckBalance
{
	void Apply(const UDuckContentRegistry& Registry);
	TConstArrayView<FName> StageEnemies(int32 StageIndex);
	float EquipmentChestFraction();
	float BossValue(int32 StageIndex, const TCHAR* Key, float Default);
	FString BossText(int32 StageIndex, const TCHAR* Key, const FString& Default);
#if WITH_EDITOR
	DUCK_API void RestoreEditorValues();
#endif
}
