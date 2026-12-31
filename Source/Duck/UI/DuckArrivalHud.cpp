#include "CanvasItem.h"
#include "Core/DuckArrival.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Engine/Canvas.h"
#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"

using namespace DuckHudHelpers;

// The inside of a rift: painted rings that rush past, in the light of the realm it belongs to.
void ADuckHUD::DrawRiftTunnel(float Open)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (Open >= 1.f || !GS) return;
	FLinearColor Light, Accent;
	ADuckArrival::GetRealmColors(*GS, Light, Accent);
	auto Paint = [](const FLinearColor& Ink, float Strength)
	{
		const float Top = FMath::Max3(Ink.R, Ink.G, Ink.B);
		return WithAlpha(Ink * (Strength / FMath::Max(0.01f, Top)), 1.f);
	};
	const FLinearColor Bands[] = {Paint(Light, 0.022f), Paint(Light, 0.07f), Paint(Light, 0.034f), Paint(Light, 0.16f)};
	const FLinearColor Rim = Paint(FMath::Lerp(Accent, FLinearColor::White, 0.25f), 0.9f);

	const float Time = GetWorld()->GetRealTimeSeconds();
	const FVector2D Mid(Canvas->ClipX * 0.5, Canvas->ClipY * 0.5);
	const float Reach = float(Mid.Size()) * 1.12f;
	const float Hole = Reach * 1.1f * FMath::Square(FMath::Clamp(Open, 0.f, 1.f));
	constexpr int32 Sides = 56, Rings = 17;
	constexpr float Shrink = 0.7f;
	const float Run = Time * 2.6f;
	const int32 Whole = FMath::FloorToInt(Run);

	// Each ring keeps its own colour and its own wobble while it grows.
	auto Edge = [&](int32 Ring, float Angle)
	{
		const int32 Id = Ring + Whole;
		const float Radius = Reach * 1.35f * FMath::Pow(Shrink, Ring - 1 - (Run - Whole));
		return Radius * (1.f + 0.055f * FMath::Sin(3.f * Angle + Id * 1.9f + Time * 1.3f) + 0.035f * FMath::Sin(5.f * Angle - Id * 2.7f));
	};
	auto Gap = [&](float Angle) { return Hole * (1.f + 0.05f * FMath::Sin(4.f * Angle + Time * 5.f) + 0.03f * FMath::Sin(7.f * Angle - Time * 4.f)); };

	FCanvasTriangleItem Item(Mid, Mid, Mid, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	FCanvasUVTri Face = Item.TriangleList[0];
	Item.TriangleList.Reset();
	auto Band = [&](TFunctionRef<float(float)> Inner, TFunctionRef<float(float)> Outer, const FLinearColor& Ink)
	{
		Face.V0_Color = Face.V1_Color = Face.V2_Color = Ink;
		for (int32 I = 0; I < Sides; ++I)
		{
			const float A = UE_TWO_PI * I / Sides, B = UE_TWO_PI * (I + 1) / Sides;
			const float InA = Inner(A), InB = Inner(B), OutA = Outer(A), OutB = Outer(B);
			if (OutA <= InA && OutB <= InB) continue;
			const FVector2D WayA(FMath::Cos(A), FMath::Sin(A)), WayB(FMath::Cos(B), FMath::Sin(B));
			const FVector2D Corners[] = {Mid + WayA * InA, Mid + WayB * InB, Mid + WayA * FMath::Max(InA, OutA), Mid + WayB * FMath::Max(InB, OutB)};
			for (const int32 First : {0, 1})
			{
				Face.V0_Pos = Corners[First];
				Face.V1_Pos = Corners[First + 1];
				Face.V2_Pos = Corners[First + 2];
				if (First) Swap(Face.V1_Pos, Face.V2_Pos);
				Item.TriangleList.Add(Face);
			}
		}
	};
	for (int32 Ring = 0; Ring < Rings; ++Ring)
	{
		const int32 Id = Ring + Whole;
		Band([&](float Angle) { return FMath::Max(Gap(Angle), Ring + 1 < Rings ? Edge(Ring + 1, Angle) : 0.f); },
			[&](float Angle) { return Edge(Ring, Angle); }, Bands[Id % 4]);
		// A thin stroke of light on every fourth ring
		if (Id % 4 == 3) Band([&](float Angle) { return FMath::Max(Gap(Angle), Edge(Ring, Angle) * 0.955f); }, [&](float Angle) { return Edge(Ring, Angle); }, Rim);
	}
	if (Hole > 1.f) Band([&](float Angle) { return Gap(Angle); }, [&](float Angle) { return Gap(Angle) * 1.035f + 5.f * CachedUiScale; }, Rim);
	if (!Item.TriangleList.IsEmpty()) Canvas->DrawItem(Item);
}

void ADuckHUD::DrawRealmTravel(ADuckPlayerController* PC, float DeltaTime)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS || !PC || PC->ActiveMenuScreen != EDuckMenuScreen::None) return;
	const float Now = GS->GetServerWorldTimeSeconds();
	// Another place opens up, on the clock of this screen: the trip itself may have cost it a moment.
	if (GS->Travel.Arrive != SeenRealm)
	{
		SeenRealm = GS->Travel.Arrive;
		RealmAge = !GS->Travel.bFilm && SeenRealm > 0.f && Now - SeenRealm < 3.f ? 0.f : 10.f;
	}
	if (PC->IsArrivalDue())
	{
		DrawRiftTunnel(0.f);
		return;
	}
	if (RealmAge < 0.75f)
	{
		DrawRiftTunnel(EaseOutCubic(FMath::Max(0.f, RealmAge - 0.1f) / 0.65f));
		RealmAge += FMath::Min(DeltaTime, 0.05f);
	}
	// It closes just before the party leaves, and stays closed until the next place is there.
	const float Left = GS->Travel.Leave - Now;
	if (GS->Travel.Leave > 0.f && Left < ADuckArrival::LeaveSeconds && Left > -2.f)
	{
		DrawRiftTunnel(FMath::Max(0.f, Left - 0.08f) / (ADuckArrival::LeaveSeconds - 0.08f));
	}
}

bool ADuckHUD::DrawArrival(ADuckPlayerController* PC)
{
	const ADuckArrival* Film = PC->GetArrival();
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!Film || !GS) return false;
	const float Time = Film->GetTime();
	const float W = Canvas->ClipX, H = Canvas->ClipY, S = FMath::Min(W / 1280.f, H / 720.f);

	// The name of the realm on a painted board that swings up from below. It makes room as soon as the player can move.
	const float Up = EaseOutCubic((Time - 0.75f) / 0.3f) * (1.f - FMath::Square(FMath::Clamp((Time - ADuckArrival::LandAt - 0.05f) / 0.25f, 0.f, 1.f)));
	if (Up > 0.f)
	{
		const FString Stage = FString::Printf(TEXT("Stage %d"), GS->StageIndex);
		const float TitleW = MeasureStyledText(GS->ActiveThemeName, EDuckTextStyle::HeroTitle, 46.f * S / CachedUiScale).X;
		const float BoardW = FMath::Max(420.f * S, TitleW + 110.f * S), BoardH = 122.f * S;
		const float X = (W - BoardW) * 0.5f, Y = H - (BoardH + 46.f * S) * Up;
		DrawMallardBoard(X, Y, BoardW, BoardH, 38.f * S, BottleLit(), Bottle(0.95f));
		DrawCombatLabel(Stage, BillLit(), W * 0.5f, Y + 19.f * S, BoardW - 40.f * S, 20.f * S, EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		DrawCombatLabel(GS->ActiveThemeName, Feather(), W * 0.5f, Y + 80.f * S, BoardW - 40.f * S, 46.f * S, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
	}
	DrawRiftTunnel(FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp((Time - 0.3f) / 0.6f, 0.f, 1.f), 2.f));
	if (Time > 0.5f && !Film->HasLanded())
	{
		DrawCombatLabel(TEXT("[Space] Skip"), Feather(0.85f), W - 36.f * S, H - 34.f * S, 200.f * S, 15.f * S, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
	}
	return Up > 0.f || !Film->HasLanded();
}
