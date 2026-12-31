#pragma once

#include "CoreMinimal.h"
#include "DuckTypes.h"

/** Palette and easing shared by the HUD's drawing files. Internal to UI. */
namespace DuckHudHelpers
{
	/** The colour as a painting program shows it. Canvas wants linear light. */
	inline FLinearColor SRGB(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor Out = FLinearColor::FromSRGBColor(FColor(R, G, B, 255));
		Out.A = A;
		return Out;
	}

	/** "PRISM RAYS" becomes "Prism rays"; mixed-case text stays as it is */
	inline FString SentenceCase(const FString& Text)
	{
		const FString Clean = Text.TrimStartAndEnd();
		return Clean.Equals(Clean.ToUpper(), ESearchCase::CaseSensitive) ? Clean.Left(1) + Clean.Mid(1).ToLower() : Clean;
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

	// Painted like a wooden decoy: a mallard's bottle-green head, white neck ring, brown breast and orange bill.
	// Orange is only for what is chosen, what you can press now, and gold. Flat paint: no gradients, hairlines or ornaments.
	inline FLinearColor PondShade(float A = 0.96f)       { return SRGB(9, 32, 29, A); }       // Behind windows, over the world
	inline FLinearColor Bottle(float A = 0.96f)          { return SRGB(22, 66, 57, A); }      // Boards
	inline FLinearColor BottleLit(float A = 1.f)         { return SRGB(33, 94, 79, A); }      // Heads and raised boards
	inline FLinearColor Plank(float A = 1.f)             { return SRGB(52, 122, 103, A); }    // Buttons, white text 4.8:1
	inline FLinearColor Hollow(float A = 1.f)            { return SRGB(12, 43, 37, A); }      // Carved out: slots, tracks, fields
	inline FLinearColor NeckRing(float A = 1.f)          { return SRGB(244, 246, 238, A); }   // The white ring under a head
	inline FLinearColor Feather(float A = 1.f)           { return SRGB(246, 248, 242, A); }   // Text
	inline FLinearColor Reed(float A = 1.f)              { return SRGB(178, 205, 192, A); }   // Second text, 6:1 on Bottle
	inline FLinearColor Faded(float A = 1.f)             { return SRGB(128, 162, 148, A); }   // Switched off, 3.8:1 on Bottle
	inline FLinearColor Bill(float A = 1.f)              { return SRGB(240, 156, 34, A); }
	inline FLinearColor BillLit(float A = 1.f)           { return SRGB(255, 190, 66, A); }
	inline FLinearColor Bark(float A = 1.f)              { return SRGB(46, 26, 12, A); }      // Text on Bill and NeckRing
	inline FLinearColor Chestnut(float A = 1.f)          { return SRGB(104, 54, 36, A); }     // Boards of bosses and enemies
	inline FLinearColor Leaf(float A = 1.f)              { return SRGB(134, 214, 84, A); }    // Health, done, ready
	inline FLinearColor Danger(float A = 1.f)            { return SRGB(232, 88, 64, A); }
	inline FLinearColor Speculum(float A = 1.f)          { return SRGB(116, 184, 246, A); }   // The blue wing patch: barrier and party
	inline FLinearColor Crimson(float A = 1.f)           { return SRGB(214, 62, 48, A); }
	inline FLinearColor Violet(float A = 1.f)            { return SRGB(186, 134, 240, A); }
	inline FLinearColor CritYellow(float A = 1.f)        { return SRGB(255, 208, 90, A); }
	inline FLinearColor Seam(float A = 1.f)              { return SRGB(46, 112, 96, A); }     // Lines between things on Bottle

	inline FLinearColor DifficultyInk(EDuckDifficulty Difficulty)
	{
		return Difficulty == EDuckDifficulty::Easy ? Leaf() : Difficulty == EDuckDifficulty::Hard ? SRGB(255, 138, 108) : BillLit();
	}

	inline FLinearColor GetRichRarityColor(EDuckRarity Rarity, float A = 1.f)
	{
		switch (Rarity)
		{
		case EDuckRarity::Common:    return SRGB(206, 218, 212, A);
		case EDuckRarity::Rare:      return SRGB(116, 186, 250, A);
		case EDuckRarity::Epic:      return SRGB(200, 146, 250, A);
		case EDuckRarity::Legendary: return SRGB(255, 190, 66, A);
		default:                     return Feather(A);
		}
	}

	/** A bright rarity or ability colour as flat paint for a slot, dark enough for the icon on it */
	inline FLinearColor SlotPaint(const FLinearColor& C, float A = 1.f)
	{
		return FLinearColor(C.R * .30f + .008f, C.G * .30f + .012f, C.B * .30f + .010f, A);
	}

	inline float Luminance(const FLinearColor& C) { return C.R * .2126f + C.G * .7152f + C.B * .0722f; }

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
