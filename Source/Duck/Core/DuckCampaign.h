#pragma once

#include "CoreMinimal.h"

namespace DuckCampaign
{
	constexpr int32 Length = 5;

	// Only presentation and encounter selection wrap. Threat and rewards keep climbing.
	constexpr int32 Stage(int32 RunStage)
	{
		return RunStage > 0 ? 1 + (RunStage - 1) % Length : 1;
	}

	constexpr bool IsFinale(int32 RunStage)
	{
		return Stage(RunStage) == Length;
	}
}
