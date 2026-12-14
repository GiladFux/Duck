#pragma once

#include "CoreMinimal.h"

class UDuckContentRegistry;

namespace DuckBalance
{
	void Apply(const UDuckContentRegistry& Registry);
	float BossValue(int32 StageIndex, const TCHAR* Key, float Default);
	FString BossText(int32 StageIndex, const TCHAR* Key, const FString& Default);
#if WITH_EDITOR
	DUCK_API void RestoreEditorValues();
#endif
}
