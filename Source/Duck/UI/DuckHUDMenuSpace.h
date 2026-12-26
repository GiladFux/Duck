#pragma once

#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "GlobalRenderResources.h"

// Internal to UI. Include from the HUD's drawing files only.
using namespace DuckHudHelpers;

/** Drawing in scaled design units with an offset, so lettering, ornaments and hit areas move together. */
struct ADuckHUD::FMenuSpace
{
	ADuckHUD& Hud;
	float X = 0.f;
	float Y = 0.f;
	float S = 1.f;
	float Hair = 1.f;
	float MX = -1.f;
	float MY = -1.f;
	bool bMouse = false;

	FMenuSpace(ADuckHUD& InHud, float InX, float InY, float InS, const APlayerController* PC = nullptr)
		: Hud(InHud), X(InX), Y(InY), S(InS), Hair(FMath::Max(1.f, InS))
	{
		bMouse = PC && PC->GetMousePosition(MX, MY);
		MX = (MX - X) / S;
		MY = (MY - Y) / S;
	}

	bool Over(float RX, float RY, float RW, float RH) const
	{
		return bMouse && MX >= RX && MX < RX + RW && MY >= RY && MY < RY + RH;
	}
	void Fill(FLinearColor C, float RX, float RY, float RW, float RH) const { Hud.DrawRect(C, X + RX * S, Y + RY * S, RW * S, RH * S); }
	void Down(FLinearColor A, FLinearColor B, float RX, float RY, float RW, float RH) const { Hud.DrawGradientRect(X + RX * S, Y + RY * S, RW * S, RH * S, A, B); }
	void Across(FLinearColor A, FLinearColor B, float RX, float RY, float RW, float RH) const { Hud.DrawHorizontalFadeRect(X + RX * S, Y + RY * S, RW * S, RH * S, A, B); }
	void Frame(FLinearColor C, float RX, float RY, float RW, float RH, float Weight = 1.f) const
	{
		const float T = Weight * Hair;
		Hud.DrawRect(C, X + RX * S, Y + RY * S, RW * S, T);
		Hud.DrawRect(C, X + RX * S, Y + (RY + RH) * S - T, RW * S, T);
		Hud.DrawRect(C, X + RX * S, Y + RY * S, T, RH * S);
		Hud.DrawRect(C, X + (RX + RW) * S - T, Y + RY * S, T, RH * S);
	}
	void Diamond(FLinearColor C, float CX, float CY, float RX, float RY, float Weight = 1.4f) const
	{
		// Canvas lines render opaque, so mix faint tints with the ink behind them.
		const FLinearColor Ink = FMath::Lerp(InkDeep(), WithAlpha(C, 1.f), C.A);
		for (float Side : { -1.f, 1.f })
		{
			Hud.DrawLine(X + CX * S, Y + (CY - RY) * S, X + (CX + Side * RX) * S, Y + CY * S, Ink, Weight * Hair);
			Hud.DrawLine(X + CX * S, Y + (CY + RY) * S, X + (CX + Side * RX) * S, Y + CY * S, Ink, Weight * Hair);
		}
	}
	void SolidDiamond(FLinearColor C, float CX, float CY, float RX, float RY) const
	{
		const FVector2D Mid(X + CX * S, Y + CY * S);
		const FVector2D Up(0.f, RY * S);
		const FVector2D Over(RX * S, 0.f);
		for (float Side : { -1.f, 1.f })
		{
			FCanvasTriangleItem Half(Mid - Up, Mid + Over * Side, Mid + Up, GWhiteTexture);
			Half.SetColor(C);
			Half.BlendMode = SE_BLEND_Translucent;
			Hud.Canvas->DrawItem(Half);
		}
	}
	void Divider(float RX, float CY, float RW) const
	{
		Across(AgedGold(0.f), AgedGold(0.8f), RX, CY, RW * 0.5f, 1.f);
		Across(AgedGold(0.8f), AgedGold(0.f), RX + RW * 0.5f, CY, RW * 0.5f, 1.f);
		Diamond(AgedGold(), RX + RW * 0.5f, CY, 12.f, 4.f);
		Diamond(BurnishedGold(), RX + RW * 0.5f, CY, 4.f, 6.f);
	}
	float Width(const FString& Text, float Size, EDuckTextStyle Style = EDuckTextStyle::MenuSerif) const
	{
		return Hud.MeasureStyledText(Text, Style, Size * S / Hud.CachedUiScale).X / S;
	}
	void Text(const FString& In, float TX, float CY, float Size, float MaxW, FLinearColor C, EDuckTextAlign Align = EDuckTextAlign::Left,
		EDuckTextStyle Style = EDuckTextStyle::MenuSerif) const
	{
		const float Pt = Size * S / Hud.CachedUiScale;
		const FVector2D Extent = Hud.MeasureStyledText(In, Style, Pt);
		if (Extent.X <= 0.0 || Extent.Y <= 0.0 || MaxW <= 0.f) return;
		const float Fit = FMath::Min3(1.f, MaxW * S / float(Extent.X), 1.9f * Size * S / float(Extent.Y));
		Hud.DrawStyledText(In, C, X + TX * S, Y + CY * S - Extent.Y * Fit * 0.5f, Style, Align, Pt, Fit);
	}
	/** A player's name: shrinks a little, then ends in an ellipsis so a wide one stays readable. */
	void Name(const FString& In, float TX, float CY, float Size, float MaxW, FLinearColor C, EDuckTextStyle Style = EDuckTextStyle::MenuSerif) const
	{
		FString Shown = In;
		for (int32 Keep = In.Len() - 1; Keep > 2 && Width(Shown, Size, Style) * 0.82f > MaxW; --Keep) Shown = In.Left(Keep) + TEXT("…");
		Text(Shown, TX, CY, Size, MaxW, C, EDuckTextAlign::Left, Style);
	}
	/** Small spaced caption above a block */
	void Caption(const TCHAR* Label, float TX, float CY, float MaxW) const
	{
		Text(Label, TX, CY, 14.f, MaxW, BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	}
	/** Three lozenges that light in turn while something is pending */
	void Pulse(float CX, float CY, float Time, float R) const
	{
		for (int32 I = 0; I < 3; ++I)
		{
			const float Lit = FMath::Max(0.f, FMath::Sin(Time * 4.2f - I * 0.9f));
			Diamond(BurnishedGold(0.25f + 0.75f * Lit), CX + (I - 1) * R * 3.2f, CY, R * (0.75f + 0.25f * Lit), R * (0.95f + 0.35f * Lit), 1.6f);
		}
	}
	void Portrait(UTexture2D* Tex, float RX, float RY, float Side, FLinearColor Edge, FLinearColor Tint = FLinearColor::White) const
	{
		Fill(InkRecessed(), RX, RY, Side, Side);
		if (Tex) Hud.DrawTexture(Tex, X + RX * S, Y + RY * S, Side * S, Side * S, 0.f, 0.f, 1.f, 1.f, Tint);
		Frame(Edge, RX, RY, Side, Side, 1.2f);
	}
	/** Solid circle or, with few sides, a polygon */
	void Disc(FLinearColor C, float CX, float CY, float RX, float RY, int32 Sides = 28) const
	{
		FCanvasNGonItem Item(FVector2D(X + CX * S, Y + CY * S), FVector2D(RX * S, RY * S), Sides, GWhiteTexture, C);
		Item.BlendMode = SE_BLEND_Translucent;
		Hud.Canvas->DrawItem(Item);
	}
	/** Every locked thing wears this same lock, whatever it hides. H is the full height. */
	void Padlock(float CX, float CY, float H) const
	{
		const FLinearColor Iron = SRGB(142, 146, 156);
		const float W = H * 0.72f;
		const float BodyH = H * 0.54f;
		const float BodyY = CY + H * 0.5f - BodyH;
		const float R = W * 0.31f;
		const float Weight = FMath::Max(1.6f, H * 0.09f);
		const float ArcY = CY - H * 0.5f + R + Weight * 0.5f;
		FVector2D Last(CX - R, BodyY);
		for (int32 I = 0; I <= 12; ++I)
		{
			const float A = PI * (1.f - I / 12.f);
			const FVector2D Next(CX + FMath::Cos(A) * R, ArcY - FMath::Sin(A) * R);
			Hud.DrawLine(X + Last.X * S, Y + Last.Y * S, X + Next.X * S, Y + Next.Y * S, Iron, Weight * S);
			Last = Next;
		}
		Hud.DrawLine(X + Last.X * S, Y + Last.Y * S, X + (CX + R) * S, Y + BodyY * S, Iron, Weight * S);
		Down(SRGB(150, 154, 164), SRGB(86, 90, 102), CX - W * 0.5f, BodyY, W, BodyH);
		Fill(SRGB(196, 200, 208), CX - W * 0.5f, BodyY, W, FMath::Max(1.f, H * 0.03f));
		Disc(InkRecessed(), CX, BodyY + BodyH * 0.40f, H * 0.075f, H * 0.075f, 16);
		Fill(InkRecessed(), CX - H * 0.032f, BodyY + BodyH * 0.40f, H * 0.064f, BodyH * 0.36f);
	}
	/** The same duck shape for every locked skin, so it gives nothing away */
	void Shadow(float RX, float RY, float Side) const
	{
		const FLinearColor Black = SRGB(2, 2, 4);
		const float CX = RX + Side * 0.5f;
		Disc(Black, CX, RY + Side * 0.40f, Side * 0.21f, Side * 0.22f, 36);
		Disc(Black, CX + Side * 0.20f, RY + Side * 0.45f, Side * 0.15f, Side * 0.055f, 24);
		Fill(Black, CX - Side * 0.12f, RY + Side * 0.52f, Side * 0.24f, Side * 0.18f);
		// The shoulders are the top half of an ellipse resting on the card's lower edge.
		const int32 Steps = FMath::Clamp(FMath::CeilToInt(Side * S * 0.36f), 16, 160);
		for (int32 I = 0; I < Steps; ++I)
		{
			const float Across = (I + 0.5f) / Steps * 2.f - 1.f;
			const float H = Side * 0.34f * FMath::Sqrt(1.f - Across * Across);
			Fill(Black, CX - Side * 0.36f + Side * 0.72f * I / Steps, RY + Side - H, Side * 0.72f / Steps + 1.f / S, H);
		}
	}
	/** Dark card for something locked or not found yet */
	void LockedCard(float RX, float RY, float Side, bool bFocus, bool bDuck = false, bool bLabel = false) const
	{
		Down(SRGB(30, 33, 42), SRGB(16, 18, 25), RX, RY, Side, Side);
		if (bDuck) Shadow(RX, RY, Side);
		Padlock(RX + Side * 0.5f, RY + Side * (bLabel ? 0.42f : bDuck ? 0.56f : 0.5f), FMath::Clamp(Side * 0.42f, 20.f, 74.f));
		if (bLabel) Text(TEXT("???"), RX + Side * 0.5f, RY + Side * 0.81f, FMath::Max(14.f, Side * 0.11f), Side, MutedStone(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		Frame(bFocus ? BurnishedGold() : SRGB(72, 78, 94), RX, RY, Side, Side, bFocus ? 1.8f : 1.f);
	}
	/** Unseen marker for a card's top right corner */
	void NewDot(float CX, float CY, float R = 6.f) const
	{
		Disc(InkRecessed(), CX, CY, R + 2.f, R + 2.f, 24);
		Disc(SRGB(255, 122, 74), CX, CY, R, R, 24);
	}
	/** Progress towards an achievement with its numbers on the right */
	void Progress(int32 Value, int32 Target, float RX, float CY, float RW, bool bDone = false) const
	{
		const FString Label = bDone ? FString(TEXT("Done")) : FText::AsNumber(Value).ToString() + TEXT(" / ") + FText::AsNumber(Target).ToString();
		const float LabelW = FMath::Max(48.f, Width(Label, 14.f, EDuckTextStyle::BadgeCompact) + 2.f);
		// Six-digit numbers leave no room beside them in the narrow skin picker, so the bar goes underneath.
		const bool bStacked = RW - LabelW < 44.f;
		const float LabelY = bStacked ? CY - 8.f : CY;
		if (bStacked) CY += 7.f;
		const float BarW = bStacked ? RW : RW - LabelW - 10.f;
		Fill(AgedGold(0.5f), RX, CY - 5.f, BarW, 10.f);
		Fill(InkRecessed(1.f), RX + 1.f, CY - 4.f, BarW - 2.f, 8.f);
		const float Part = bDone ? 1.f : FMath::Clamp(float(Value) / FMath::Max(1, Target), 0.f, 1.f);
		if (Part > 0.f) Down(bDone ? SRGB(128, 232, 164) : BurnishedGold(), bDone ? JadeVital() : AgedGold(), RX + 1.f, CY - 4.f, (BarW - 2.f) * Part, 8.f);
		Text(Label, RX + RW, LabelY, 14.f, FMath::Min(LabelW, RW), bDone ? SRGB(128, 232, 164) : ParchmentIvory(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
	}
	/** Wrapped copy from its first line's centre. Returns the centre of the line after it. */
	float Paragraph(const FString& In, float TX, float CY, float Size, float LineH, float MaxW, int32 MaxLines, FLinearColor C, EDuckTextAlign Align = EDuckTextAlign::Left) const
	{
		// The font never goes below 13 px, so wrap at the size that is really drawn.
		const float Real = FMath::Max(Size, 13.f / S);
		TArray<FString> Lines = Hud.WrapStyledText(In, MaxW * S, EDuckTextStyle::MenuSerif, Real * S / Hud.CachedUiScale);
		if (Lines.Num() > MaxLines)
		{
			Lines.SetNum(MaxLines);
			Lines.Last() += TEXT("…");
		}
		for (const FString& Line : Lines)
		{
			Text(Line, TX, CY, Real, MaxW, C, Align);
			CY += LineH;
		}
		return CY;
	}
};
