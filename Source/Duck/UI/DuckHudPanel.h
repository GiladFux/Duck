#pragma once

#include "Core/DuckPlayerController.h"
#include "Engine/Canvas.h"
#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"

/** A centered window in a 720p design space, with buttons for the mouse and the gamepad */
struct ADuckHUD::FHavenPanel
{
	ADuckHUD& Hud;
	ADuckPlayerController* PC;
	float S, X, Y, W, H, MX = 0.f, MY = 0.f;
	bool bMouse, bClick, bAltClick;
	TArray<FBox2D> Buttons;

	FHavenPanel(ADuckHUD& InHud, ADuckPlayerController* InPC, float InW, float InH, float Shade = 0.6f) : Hud(InHud), PC(InPC), W(InW), H(InH)
	{
		const FVector2D Screen(Hud.Canvas->ClipX, Hud.Canvas->ClipY);
		S = static_cast<float>(FMath::Min(Screen.X / 1280., Screen.Y / 720.));
		X = (static_cast<float>(Screen.X) - W * S) * 0.5f;
		Y = (static_cast<float>(Screen.Y) - H * S) * 0.5f;
		bMouse = PC->GetMousePosition(MX, MY);
		MX = (MX - X) / S;
		MY = (MY - Y) / S;
		bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
		bAltClick = PC->WasInputKeyJustPressed(EKeys::RightMouseButton);
		if (bClick || bAltClick || PC->WasInputKeyJustPressed(EKeys::MouseX) || PC->WasInputKeyJustPressed(EKeys::MouseY)) Hud.bHavenGamepad = false;

		const struct { FKey Key; FVector2D Direction; } Steps[] = {
			{EKeys::Gamepad_DPad_Left, FVector2D(-1., 0.)}, {EKeys::Gamepad_DPad_Right, FVector2D(1., 0.)},
			{EKeys::Gamepad_DPad_Up, FVector2D(0., -1.)}, {EKeys::Gamepad_DPad_Down, FVector2D(0., 1.)}};
		for (const auto& Step : Steps)
		{
			if (PC->WasInputKeyJustPressed(Step.Key)) MoveFocus(Step.Direction);
		}
		if (PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom))
		{
			bClick = Hud.bHavenGamepad;
			Hud.bHavenGamepad = true;
		}

		Hud.DrawRect(DuckHudHelpers::InkDeep(Shade), 0.f, 0.f, static_cast<float>(Screen.X), static_cast<float>(Screen.Y));
		Hud.DrawOrnatePanel(X, Y, W * S, H * S, DuckHudHelpers::AgedGold());
	}

	~FHavenPanel()
	{
		Hud.HavenButtons = MoveTemp(Buttons);
		Hud.HavenFocus = FMath::Clamp(Hud.HavenFocus, 0, FMath::Max(0, Hud.HavenButtons.Num() - 1));
	}

	void MoveFocus(const FVector2D& Direction)
	{
		// The first press only shows where the focus is.
		if (Hud.bHavenGamepad && Hud.HavenButtons.IsValidIndex(Hud.HavenFocus))
		{
			const FVector2D From = Hud.HavenButtons[Hud.HavenFocus].GetCenter();
			double Best = MAX_dbl;
			for (int32 I = 0; I < Hud.HavenButtons.Num(); ++I)
			{
				const FVector2D To = Hud.HavenButtons[I].GetCenter() - From;
				const double Along = To | Direction;
				// Anything mostly to the side only counts when nothing lies ahead.
				const double Aside = FMath::Abs(To ^ Direction);
				const double Score = Along + 2.5 * Aside + (Aside > 1.2 * Along ? 10000. : 0.);
				if (Along > 1. && Score < Best)
				{
					Best = Score;
					Hud.HavenFocus = I;
				}
			}
		}
		Hud.bHavenGamepad = true;
	}

	/** Registers a clickable area and reports whether the mouse or the gamepad is on it */
	bool Hot(float L, float T, float BoxW, float BoxH)
	{
		const int32 Index = Buttons.Emplace(FVector2D(L, T), FVector2D(L + BoxW, T + BoxH));
		if (Hud.bHavenGamepad) return Hud.HavenFocus == Index;
		return bMouse && MX >= L && MX < L + BoxW && MY >= T && MY < T + BoxH;
	}

	void Rect(float L, float T, float BoxW, float BoxH, const FLinearColor& Ink)
	{
		Hud.DrawRect(Ink, X + L * S, Y + T * S, BoxW * S, BoxH * S);
	}

	void Frame(float L, float T, float BoxW, float BoxH, const FLinearColor& Ink, float Line = 2.f)
	{
		Rect(L, T, BoxW, Line, Ink);
		Rect(L, T + BoxH - Line, BoxW, Line, Ink);
		Rect(L, T, Line, BoxH, Ink);
		Rect(L + BoxW - Line, T, Line, BoxH, Ink);
	}

	void Label(const FString& Text, float L, float CenterY, float MaxW, float Size, const FLinearColor& Tint,
		EDuckTextAlign Align = EDuckTextAlign::Left, EDuckTextStyle Style = EDuckTextStyle::BodyReadable)
	{
		Hud.DrawCombatLabel(Text, Tint, X + L * S, Y + CenterY * S, MaxW * S, Size * S, Align, Style);
	}

	bool Button(float L, float T, float BoxW, float BoxH, const FString& Text, bool bEnabled, bool bActive = false)
	{
		const bool bHot = Hot(L, T, BoxW, BoxH) && bEnabled;
		Rect(L, T, BoxW, BoxH, bHot ? DuckHudHelpers::BurnishedGold(0.28f) : bActive ? DuckHudHelpers::AgedGold(0.17f) : DuckHudHelpers::IronRim(bEnabled ? 0.7f : 0.3f));
		Rect(L, T + BoxH - 2.f, BoxW, 2.f, bHot || bActive ? DuckHudHelpers::BurnishedGold() : DuckHudHelpers::WeatheredSlate(0.45f));
		Label(Text, L + BoxW * 0.5f, T + BoxH * 0.5f, BoxW - 12.f, 15.f,
			!bEnabled ? DuckHudHelpers::MutedStone(0.6f) : bHot || bActive ? DuckHudHelpers::BurnishedGold() : DuckHudHelpers::ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		return bHot && bClick;
	}
};
