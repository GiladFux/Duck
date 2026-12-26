#pragma once

#include "CoreMinimal.h"
#include "DuckTypes.h"

/** Palette and easing shared by the HUD's drawing files. Internal to UI. */
namespace DuckHudHelpers
{
	// Convert intended sRGB display color (0..255) into true linear space so Canvas DrawRect
	// renders rich dark-mythic obsidian/ink instead of gamma-washed grey.
	inline FLinearColor SRGB(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor Out = FLinearColor::FromSRGBColor(FColor(R, G, B, 255));
		Out.A = A;
		return Out;
	}

	inline FLinearColor WithAlpha(const FLinearColor& C, float A)
	{
		return FLinearColor(C.R, C.G, C.B, A);
	}

	inline FLinearColor ScaleRGB(const FLinearColor& C, float Mult, float A)
	{
		return FLinearColor(
			FMath::Clamp(C.R * Mult, 0.f, 4.f),
			FMath::Clamp(C.G * Mult, 0.f, 4.f),
			FMath::Clamp(C.B * Mult, 0.f, 4.f),
			A);
	}

	// --- Wukong-Inspired Dark-Mythic Ink / Parchment / Aged-Gold Palette ---
	inline FLinearColor InkDeep(float A = 0.96f)         { return SRGB(9, 10, 14, A); }       // #090A0E
	inline FLinearColor InkPanel(float A = 0.95f)        { return SRGB(17, 19, 26, A); }      // #11131A
	inline FLinearColor InkRecessed(float A = 0.98f)     { return SRGB(6, 7, 11, A); }        // #06070B
	inline FLinearColor ParchmentIvory(float A = 1.f)    { return SRGB(240, 231, 213, A); }   // #F0E7D5
	inline FLinearColor MutedStone(float A = 1.f)        { return SRGB(154, 163, 181, A); }   // #9AA3B5 (>=4.8:1)
	inline FLinearColor WeatheredSlate(float A = 1.f)    { return SRGB(111, 123, 147, A); }   // #6F7B93 (>=3.6:1)
	inline FLinearColor AgedGold(float A = 1.f)          { return SRGB(216, 182, 115, A); }   // #D8B673
	inline FLinearColor BurnishedGold(float A = 1.f)     { return SRGB(243, 213, 141, A); }   // #F3D58D
	inline FLinearColor JadeVital(float A = 1.f)         { return SRGB(60, 168, 114, A); }    // #3CA872
	inline FLinearColor CinnabarRed(float A = 1.f)       { return SRGB(201, 66, 59, A); }     // #C9423B
	inline FLinearColor CelestialAzure(float A = 1.f)    { return SRGB(79, 170, 209, A); }    // #4FAAD1
	inline FLinearColor ImperialCrimson(float A = 1.f)   { return SRGB(184, 53, 48, A); }     // #B83530
	inline FLinearColor AmethystAccent(float A = 1.f)    { return SRGB(172, 112, 232, A); }
	inline FLinearColor MoltenCritGold(float A = 1.f)    { return SRGB(255, 208, 90, A); }    // #FFD05A
	inline FLinearColor IronRim(float A = 1.f)           { return SRGB(46, 52, 66, A); }

	inline FLinearColor DifficultyInk(EDuckDifficulty Difficulty)
	{
		return Difficulty == EDuckDifficulty::Easy ? SRGB(128, 232, 164) : Difficulty == EDuckDifficulty::Hard ? SRGB(255, 132, 100) : BurnishedGold();
	}

	inline FLinearColor GetRichRarityColor(EDuckRarity Rarity, float A = 1.f)
	{
		switch (Rarity)
		{
		case EDuckRarity::Common:    return SRGB(188, 196, 210, A);
		case EDuckRarity::Rare:      return SRGB(79, 170, 238, A);
		case EDuckRarity::Epic:      return SRGB(184, 112, 244, A);
		case EDuckRarity::Legendary: return SRGB(246, 186, 68, A);
		default:                     return ParchmentIvory(A);
		}
	}

	inline float EaseOutCubic(float T)
	{
		const float Clamped = FMath::Clamp(T, 0.f, 1.f);
		return 1.f - FMath::Pow(1.f - Clamped, 3.f);
	}

	inline float EaseOutBack(float T)
	{
		const float Clamped = FMath::Clamp(T, 0.f, 1.f);
		const float C1 = 2.10f;
		const float C3 = C1 + 1.f;
		return 1.f + C3 * FMath::Pow(Clamped - 1.f, 3.f) + C1 * FMath::Pow(Clamped - 1.f, 2.f);
	}
}
