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

	// Carved Slate & Warm Burnished Brass: faceted stone surfaces and warm brass accents that harmonize across all five biomes.
	inline FLinearColor PondShade(float A = 0.94f)       { return SRGB(14, 13, 18, A); }      // Deep warm slate-night scrim
	inline FLinearColor Bottle(float A = 0.95f)          { return SRGB(29, 27, 35, A); }      // Primary carved slate-stone surface
	inline FLinearColor BottleLit(float A = 1.f)         { return SRGB(43, 40, 52, A); }      // Elevated header / raised plaque
	inline FLinearColor Plank(float A = 1.f)             { return SRGB(54, 50, 64, A); }      // Interactive idle button surface
	inline FLinearColor Hollow(float A = 1.f)            { return SRGB(16, 15, 21, A); }      // Recessed wells, tracks, sockets
	inline FLinearColor NeckRing(float A = 1.f)          { return SRGB(244, 236, 218, A); }   // Warm ivory-parchment focus highlight
	inline FLinearColor Feather(float A = 1.f)           { return SRGB(249, 245, 236, A); }   // Crisp warm parchment primary text
	inline FLinearColor Reed(float A = 1.f)              { return SRGB(192, 185, 174, A); }   // Warm sandstone secondary text, >7:1 on Bottle
	inline FLinearColor Faded(float A = 1.f)             { return SRGB(132, 126, 122, A); }   // Muted pewter disabled text
	inline FLinearColor Bill(float A = 1.f)              { return SRGB(238, 162, 38, A); }    // Burnished duck-bill amber-gold CTA / active
	inline FLinearColor BillLit(float A = 1.f)           { return SRGB(255, 198, 76, A); }    // Bright honey-gold highlight & XP/gold
	inline FLinearColor Bark(float A = 1.f)              { return SRGB(34, 20, 10, A); }      // Deep roasted espresso ink on amber/ivory
	inline FLinearColor Chestnut(float A = 1.f)          { return SRGB(92, 28, 34, A); }      // Forged garnet-crimson boss/defeat header
	inline FLinearColor Leaf(float A = 1.f)              { return SRGB(78, 206, 118, A); }    // Vibrant emerald-jade health/ready
	inline FLinearColor Danger(float A = 1.f)            { return SRGB(234, 82, 62, A); }     // Crisp vermilion danger
	inline FLinearColor Speculum(float A = 1.f)          { return SRGB(88, 182, 248, A); }    // Clear cerulean barrier/party
	inline FLinearColor Crimson(float A = 1.f)           { return SRGB(214, 56, 54, A); }     // Rich ruby-crimson boss health fill
	inline FLinearColor Violet(float A = 1.f)            { return SRGB(184, 132, 244, A); }
	inline FLinearColor CritYellow(float A = 1.f)        { return SRGB(255, 212, 92, A); }
	inline FLinearColor Seam(float A = 1.f)              { return SRGB(72, 67, 84, A); }      // Crisp warm stone bevel & divider
	inline FLinearColor BrassRule(float A = 1.f)         { return SRGB(218, 166, 74, A); }    // Burnished brass rule & subtle trim
	inline FLinearColor OutlineInk(float A = 1.f)        { return SRGB(11, 10, 15, A); }      // Deep warm charcoal text outline & crease

	inline FLinearColor DifficultyInk(EDuckDifficulty Difficulty)
	{
		return Difficulty == EDuckDifficulty::Easy ? Leaf() : Difficulty == EDuckDifficulty::Hard ? SRGB(248, 122, 98) : BillLit();
	}

	inline FLinearColor GetRichRarityColor(EDuckRarity Rarity, float A = 1.f)
	{
		switch (Rarity)
		{
		case EDuckRarity::Common:    return SRGB(214, 212, 208, A);
		case EDuckRarity::Rare:      return SRGB(102, 188, 255, A);
		case EDuckRarity::Epic:      return SRGB(198, 142, 252, A);
		case EDuckRarity::Legendary: return BillLit(A);
		default:                     return Feather(A);
		}
	}

	/** A bright rarity or ability colour mixed into deep carved slate so icons pop cleanly over it */
	inline FLinearColor SlotPaint(const FLinearColor& C, float A = 1.f)
	{
		return FLinearColor(C.R * .24f + .018f, C.G * .24f + .016f, C.B * .24f + .022f, A);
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
