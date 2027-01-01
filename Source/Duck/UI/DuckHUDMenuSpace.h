#pragma once

#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "GlobalRenderResources.h"

// Internal to UI. Include from the HUD's drawing files only.
using namespace DuckHudHelpers;

/** Drawing in scaled design units with an offset, so lettering, boards and hit areas move together. */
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
	void Board(FLinearColor C, float RX, float RY, float RW, float RH, float Depth = 0.f) const { Hud.DrawBoard(X + RX * S, Y + RY * S, RW * S, RH * S, C, Depth * S); }
	void Focus(float RX, float RY, float RW, float RH) const { Hud.DrawFocusRim(X + RX * S, Y + RY * S, RW * S, RH * S); }
	void Button(const FString& Label, float RX, float RY, float RW, float RH, float Size, bool bLit, bool bFocus = false, bool bEnabled = true) const
	{
		Hud.DrawButtonBoard(X + RX * S, Y + RY * S, RW * S, RH * S, bLit, bFocus, bEnabled);
		Text(Label, RX + RW * 0.5f, RY + RH * (bEnabled ? 0.46f : 0.5f), Size, RW - 14.f, ButtonInk(bLit, bEnabled), EDuckTextAlign::Center);
	}
	void Frame(FLinearColor C, float RX, float RY, float RW, float RH, float Weight = 1.f) const
	{
		const float T = Weight * Hair;
		Hud.DrawRect(C, X + RX * S, Y + RY * S, RW * S, T);
		Hud.DrawRect(C, X + RX * S, Y + (RY + RH) * S - T, RW * S, T);
		Hud.DrawRect(C, X + RX * S, Y + RY * S, T, RH * S);
		Hud.DrawRect(C, X + (RX + RW) * S - T, Y + RY * S, T, RH * S);
	}
	float Width(const FString& Text, float Size, EDuckTextStyle Style = EDuckTextStyle::MenuText) const
	{
		return Hud.MeasureStyledText(Text, Style, Size * S / Hud.CachedUiScale).X / S;
	}
	void Text(const FString& In, float TX, float CY, float Size, float MaxW, FLinearColor C, EDuckTextAlign Align = EDuckTextAlign::Left,
		EDuckTextStyle Style = EDuckTextStyle::MenuText) const
	{
		const float Pt = Size * S / Hud.CachedUiScale;
		const FVector2D Extent = Hud.MeasureStyledText(In, Style, Pt);
		if (Extent.X <= 0.0 || Extent.Y <= 0.0 || MaxW <= 0.f) return;
		const float Fit = FMath::Min3(1.f, MaxW * S / float(Extent.X), 1.9f * Size * S / float(Extent.Y));
		Hud.DrawStyledText(In, C, X + TX * S, Y + CY * S - Extent.Y * Fit * 0.5f, Style, Align, Pt, Fit);
	}
	/** A player's name: shrinks a little, then ends in an ellipsis so a wide one stays readable. */
	void Name(const FString& In, float TX, float CY, float Size, float MaxW, FLinearColor C, EDuckTextStyle Style = EDuckTextStyle::MenuText) const
	{
		FString Shown = In;
		for (int32 Keep = In.Len() - 1; Keep > 2 && Width(Shown, Size, Style) * 0.82f > MaxW; --Keep) Shown = In.Left(Keep) + TEXT("…");
		Text(Shown, TX, CY, Size, MaxW, C, EDuckTextAlign::Left, Style);
	}
	/** Heading above a block */
	void Caption(const TCHAR* Label, float TX, float CY, float MaxW) const
	{
		Text(Label, TX, CY, 16.f, MaxW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	}
	/** Three dots that light in turn while something is pending */
	void Pulse(float CX, float CY, float Time, float R) const
	{
		for (int32 I = 0; I < 3; ++I)
		{
			const float Lit = FMath::Max(0.f, FMath::Sin(Time * 4.2f - I * 0.9f));
			Disc(FMath::Lerp(Plank(), BillLit(), Lit), CX + (I - 1) * R * 3.2f, CY, R * (0.75f + 0.25f * Lit), R * (0.75f + 0.25f * Lit), 20);
		}
	}
	/** Arrowhead pointing left or right */
	void Arrow(FLinearColor C, float CX, float CY, float Side, float Size) const
	{
		Hud.DrawPointer(FVector2D(X + (CX + Side * Size * 0.5f) * S, Y + CY * S), FVector2D(Side, 0.f), Size * S, C);
	}
	/** Picture in a painted edge, which lies outside the given square */
	void Portrait(UTexture2D* Tex, float RX, float RY, float Side, FLinearColor Edge, FLinearColor Tint = FLinearColor::White, float Weight = 2.5f) const
	{
		Board(Edge, RX - Weight - 1.f, RY - Weight - 1.f, Side + 2.f * Weight + 2.f, Side + 2.f * Weight + 2.f);
		Fill(Hollow(), RX, RY, Side, Side);
		if (Tex) Hud.DrawTexture(Tex, X + RX * S, Y + RY * S, Side * S, Side * S, 0.f, 0.f, 1.f, 1.f, Tint);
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
		const FLinearColor Iron = Reed();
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
		Fill(Iron, CX - W * 0.5f, BodyY, W, BodyH);
		Disc(Hollow(), CX, BodyY + BodyH * 0.40f, H * 0.075f, H * 0.075f, 16);
		Fill(Hollow(), CX - H * 0.032f, BodyY + BodyH * 0.40f, H * 0.064f, BodyH * 0.36f);
	}
	/** The same duck shape for every locked skin, so it gives nothing away */
	void Shadow(float RX, float RY, float Side) const
	{
		const FLinearColor Black = PondShade(1.f);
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
		if (bFocus) Focus(RX, RY, Side, Side);
		Board(Hollow(0.94f), RX, RY, Side, Side);
		if (bDuck) Shadow(RX, RY, Side);
		Padlock(RX + Side * 0.5f, RY + Side * (bLabel ? 0.42f : bDuck ? 0.56f : 0.5f), FMath::Clamp(Side * 0.42f, 20.f, 74.f));
		if (bLabel) Text(TEXT("???"), RX + Side * 0.5f, RY + Side * 0.81f, FMath::Max(14.f, Side * 0.11f), Side, Reed(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	}
	/** Unseen marker for a card's top right corner */
	void NewDot(float CX, float CY, float R = 6.f) const
	{
		Disc(OutlineInk(0.95f), CX, CY, R + 2.2f, R + 2.2f, 24);
		Disc(BillLit(), CX, CY, R, R, 24);
	}
	/** Progress towards an achievement with its numbers on the right */
	void Progress(int32 Value, int32 Target, float RX, float CY, float RW, bool bDone = false) const
	{
		const FString Label = bDone ? FString(TEXT("Done")) : FText::AsNumber(Value).ToString() + TEXT(" of ") + FText::AsNumber(Target).ToString();
		const float LabelW = FMath::Max(48.f, Width(Label, 14.f, EDuckTextStyle::BadgeCompact) + 2.f);
		// Six-digit numbers leave no room beside them in the narrow skin picker, so the bar goes underneath.
		const bool bStacked = RW - LabelW < 44.f;
		const float LabelY = bStacked ? CY - 8.f : CY;
		if (bStacked) CY += 7.f;
		const float BarW = bStacked ? RW : RW - LabelW - 10.f;
		const float Part = bDone ? 1.f : FMath::Clamp(float(Value) / FMath::Max(1, Target), 0.f, 1.f);
		Hud.DrawProgressBar(X + RX * S, Y + (CY - 5.f) * S, BarW * S, 10.f * S, Part, bDone ? Leaf() : BillLit(), Hollow(), TEXT(""), 0);
		Text(Label, RX + RW, LabelY, 14.f, FMath::Min(LabelW, RW), bDone ? Leaf() : Feather(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
	}
	/** Wrapped copy from its first line's centre. Returns the centre of the line after it. */
	float Paragraph(const FString& In, float TX, float CY, float Size, float LineH, float MaxW, int32 MaxLines, FLinearColor C, EDuckTextAlign Align = EDuckTextAlign::Left) const
	{
		// The font never goes below 13 px, so wrap at the size that is really drawn.
		const float Real = FMath::Max(Size, 13.f / S);
		TArray<FString> Lines = Hud.WrapStyledText(In, MaxW * S, EDuckTextStyle::MenuText, Real * S / Hud.CachedUiScale);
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
