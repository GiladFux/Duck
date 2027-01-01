#pragma once

#include "CoreMinimal.h"

/** Places shared by the champion screen's pieces, in its 720p units. Internal to UI. */
namespace DuckMenuKit
{
	// The board beneath the duck: skins on top, champions below
	constexpr float ShelfX = 18.f;
	constexpr float ShelfY = 474.f;
	constexpr float ShelfBottom = 706.f;
	constexpr float SkinsH = 86.f;
	inline float ShelfWidth(float PanelX) { return PanelX - ShelfX - 14.f; }

	// The board about the duck: difficulty, then the big button, then quiet links
	constexpr float DifficultyY = 472.f;
	constexpr float ActionY = 610.f;
	constexpr float ActionH = 58.f;
	constexpr float LinkY = 687.f;

	/** Column of players left of the duck */
	constexpr float PlayersY = 92.f;
	inline float PlayersWidth(float PanelX) { return FMath::Clamp(PanelX * 0.32f, 172.f, 250.f); }

	inline uint32 Key(const TCHAR* Name, int32 Index = 0) { return HashCombineFast(GetTypeHash(FStringView(Name)), GetTypeHash(Index)); }
}
