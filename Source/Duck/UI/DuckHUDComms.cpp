// Pings in the world, emote bubbles and the emote wheel. Everything shown comes from the players' comms components.
#include "UI/DuckHUDMenuSpace.h"
#include "Core/DuckCommsComponent.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Character/DuckPlayerCharacter.h"

namespace DuckCommsHud
{
	struct FPingLook { const TCHAR* Icon; const TCHAR* Glyph; FLinearColor Color; };

	static const FPingLook& PingLook(EDuckPing Kind)
	{
		static const FPingLook Looks[] = {
			{ TEXT("Go"), TEXT("+"), SRGB(232, 222, 200) },
			{ TEXT("Danger"), TEXT("!"), SRGB(255, 122, 66) },
			{ TEXT("Loot"), TEXT("$"), SRGB(255, 208, 90) },
			{ TEXT("Interact"), TEXT("?"), SRGB(112, 200, 244) },
			{ TEXT("Help"), TEXT("!"), SRGB(255, 104, 88) } };
		return Looks[static_cast<uint8>(Kind)];
	}

	static FString IconPath(const TCHAR* Group, const TCHAR* Name)
	{
		return FString::Printf(TEXT("/Game/Duck/Textures/UI/T_UI_%s_%s.T_UI_%s_%s"), Group, Name, Group, Name);
	}

	static FString EmoteIcon(EDuckEmote Emote)
	{
		static const TCHAR* Names[] = { TEXT("Quack"), TEXT("Wave"), TEXT("Dance"), TEXT("Laugh"), TEXT("Cry"), TEXT("Angry"), TEXT("ThumbsUp"), TEXT("Heart") };
		return IconPath(TEXT("Emote"), Names[static_cast<uint8>(Emote)]);
	}

	/** In quickly, out at the end */
	static float Fade(float Age, float Life, float Out) { return FMath::Clamp((Life - Age) / Out, 0.f, 1.f); }
}

using namespace DuckCommsHud;

void ADuckHUD::DrawComms(ADuckPlayerController* PC)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!PC || !GS || GS->StagePhase == EDuckStagePhase::TeamWipe) return;
	for (const APlayerState* Player : GS->PlayerArray)
	{
		const auto* Sender = Cast<ADuckPlayerState>(Player);
		const auto* Comms = Sender ? Sender->GetComms() : nullptr;
		if (!Comms || Sender->IsInactive()) continue;
		const float PingAge = Comms->GetPingAge();
		if (const FDuckPing* Ping = Comms->GetPing(); Ping && PingAge < UDuckCommsComponent::PingSeconds) DrawPing(PC, Sender, *Ping, PingAge);
		float Age = 0.f;
		if (const EDuckEmote Emote = Comms->GetEmote(Age); Emote != EDuckEmote::MAX) DrawEmoteBubble(PC, Sender, Emote, Age);
	}
}

void ADuckHUD::DrawPing(const ADuckPlayerController* PC, const ADuckPlayerState* Sender, const FDuckPing& Ping, float Age)
{
	const float S = GetCombatHudScale();
	const FPingLook& Look = PingLook(Ping.Kind);
	const FVector Point = IsValid(Ping.Target) ? UDuckCommsComponent::GetPingAnchor(Ping.Target) : FVector(Ping.Location);
	FVector Eye;
	FRotator CamRot;
	PC->GetPlayerViewPoint(Eye, CamRot);
	const auto* Watched = PartyView.SpectateTarget.Get();
	const APawn* Viewer = Watched ? static_cast<const APawn*>(Watched) : PC->GetPawn();
	const int32 Meters = FMath::Max(1, FMath::RoundToInt(FVector::Dist(Viewer ? Viewer->GetActorLocation() : Eye, IsValid(Ping.Target) ? Ping.Target->GetActorLocation() : Point) / 100.));

	// Two short lines: what it is, then who says so and how far away.
	const bool bOwn = Sender == PC->PlayerState;
	const FLinearColor Tint = GetPlayerColor(Sender);
	const FString Distance = FString::Printf(TEXT("%dm"), Meters);
	const FString Who = bOwn ? Distance : CleanPlayerName(Sender->GetPlayerName()) + TEXT("  ·  ") + Distance;
	const float Pt = FMath::Max(13.f, 14.f * S);
	const float LineH = Pt * 1.42f;
	const float NameW = Ping.Name.IsEmpty() ? 0.f : FMath::Min(230.f * S, float(MeasureStyledText(Ping.Name, EDuckTextStyle::MenuSerif, Pt * 1.08f / CachedUiScale).X));
	const float WhoW = MeasureStyledText(Who, EDuckTextStyle::BadgeCompact, Pt / CachedUiScale).X;
	const float TextW = FMath::Max(NameW, WhoW) + 2.f;
	const float TextH = LineH * (Ping.Name.IsEmpty() ? 1.f : 2.f);

	const float MarginTop = GetWorld()->GetGameState<ADuckGameState>()->bBossActive ? 128.f : 84.f * S;
	const float MaxY = Canvas->ClipY - 176.f * S;
	const float Pop = EaseOutBack(Age / 0.28f);
	float Alpha = Fade(Age, UDuckCommsComponent::PingSeconds, 0.45f);

	const float R = 27.f * S;	// Half height of the pin's lozenge
	auto Pin = [&](float CX, float CY, float Scale)
	{
		const FMenuSpace U(*this, CX, CY, Scale * S);
		if (Age < 0.7f)
		{
			// One ring runs out from a fresh ping.
			const float Out = 27.f + 34.f * EaseOutCubic(Age / 0.7f);
			U.SolidDiamond(WithAlpha(Look.Color, 0.34f * (1.f - Age / 0.7f)), 0.f, 0.f, Out, Out);
		}
		U.SolidDiamond(SRGB(0, 0, 0, 0.5f * Alpha), 0.f, 2.f, 30.f, 30.f);
		U.SolidDiamond(WithAlpha(Look.Color, Alpha), 0.f, 0.f, 27.f, 27.f);
		U.SolidDiamond(FMath::Lerp(InkDeep(Alpha), WithAlpha(Look.Color, Alpha), 0.16f), 0.f, 0.f, 24.f, 24.f);
		if (UTexture2D* Icon = LoadCachedTexture(IconPath(TEXT("Ping"), Look.Icon)))
		{
			DrawTexture(Icon, CX - 15.f * Scale * S, CY - 15.f * Scale * S, 30.f * Scale * S, 30.f * Scale * S, 0.f, 0.f, 1.f, 1.f, FLinearColor(1.f, 1.f, 1.f, Alpha));
		}
		else U.Text(Look.Glyph, 0.f, 0.f, 19.f, 26.f, WithAlpha(Look.Color, Alpha), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	};
	auto Lines = [&](float X, float Top, EDuckTextAlign Align)
	{
		float CY = Top + LineH * 0.5f;
		if (!Ping.Name.IsEmpty())
		{
			DrawCombatLabel(Ping.Name, ParchmentIvory(Alpha), X, CY, TextW, Pt * 1.08f, Align);
			CY += LineH;
		}
		DrawCombatLabel(Who, WithAlpha(Tint, Alpha), X, CY, TextW, Pt, Align, EDuckTextStyle::BadgeCompact);
	};

	const FVector To = (Point - Eye).GetSafeNormal();
	const float Facing = FVector::DotProduct(To, CamRot.Vector());
	const FVector Proj = Project(Point);
	const float TipGap = 9.f * S;
	const float UnitH = TextH + 6.f * S + 2.f * R;
	const float UnitW = FMath::Max(TextW + 20.f * S, 2.f * R);
	if (Facing > 0.05f && Proj.Z > 0.f && Proj.X >= 30.f * S && Proj.X <= Canvas->ClipX - 30.f * S && Proj.Y - UnitH - TipGap >= 24.f * S && Proj.Y <= MaxY)
	{
		// Do not cover the crosshair for longer than it takes to read.
		const float FromCenter = FVector2D::Distance(FVector2D(Proj.X, Proj.Y - R), FVector2D(Canvas->ClipX, Canvas->ClipY) * 0.5);
		if (Age > 0.9f) Alpha *= FMath::GetMappedRangeValueClamped(FVector2D(50.f * S, 110.f * S), FVector2D(0.5f, 1.f), FromCenter);

		const float PX = FMath::Clamp(float(Proj.X), UnitW * 0.5f + 8.f, Canvas->ClipX - UnitW * 0.5f - 8.f);
		const float Wanted = Proj.Y - TipGap - UnitH * 0.5f;
		const float CY = PlaceMarker(PX, Wanted, UnitW, UnitH, MaxY, true);
		const float Top = CY - UnitH * 0.5f;
		DrawTaperedInkRibbon(PX - UnitW * 0.5f - 18.f * S, Top - 2.f * S, UnitW + 36.f * S, TextH + 4.f * S, InkDeep(0.72f * Alpha), 14);
		Lines(PX, Top, EDuckTextAlign::Center);
		const float PinY = Top + UnitH - R;
		if (FMath::Abs(CY - Wanted) < 4.f)
		{
			// The pointer touches the marked spot.
			const FMenuSpace U(*this, Proj.X, Proj.Y, S);
			FCanvasTriangleItem Tip(FVector2D(Proj.X - 6.f * S, Proj.Y - TipGap - 3.f * S), FVector2D(Proj.X + 6.f * S, Proj.Y - TipGap - 3.f * S), FVector2D(Proj.X, Proj.Y), GWhiteTexture);
			Tip.SetColor(WithAlpha(Look.Color, Alpha));
			Tip.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Tip);
		}
		Pin(Proj.X, PinY, Pop);
		return;
	}

	// Out of view: a card on the edge of the screen, with an arrow.
	const FRotationMatrix Axes(CamRot);
	FVector2D Dir(FVector::DotProduct(To, Axes.GetUnitAxis(EAxis::Y)), -FVector::DotProduct(To, Axes.GetUnitAxis(EAxis::Z)));
	if (Facing <= 0.05f) Dir = FVector2D(Dir.X >= 0.f ? 1.f : -1.f, FMath::Clamp(Dir.Y, -0.25, 0.25));
	Dir = Dir.IsNearlyZero() ? FVector2D(1.f, 0.f) : Dir.GetSafeNormal();
	const float CardH = FMath::Max(TextH + 10.f * S, 46.f * S);
	const float CardW = TextW + 66.f * S;
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.47f);
	const float HalfW = Center.X - CardW * 0.5f - 24.f * S;
	const float Reach = FMath::Min(
		FMath::Abs(Dir.X) > KINDA_SMALL_NUMBER ? HalfW / FMath::Abs(Dir.X) : 1e6,
		FMath::Abs(Dir.Y) > KINDA_SMALL_NUMBER ? (Dir.Y < 0.f ? Center.Y - MarginTop - CardH * 0.5f : MaxY - CardH * 0.5f - Center.Y) / FMath::Abs(Dir.Y) : 1e6);
	const float AX = Center.X + Dir.X * Reach;
	const float AY = PlaceMarker(AX, Center.Y + Dir.Y * Reach, CardW + 22.f * S, CardH + 8.f * S, MaxY);
	const FMenuSpace U(*this, AX - CardW * 0.5f, AY - CardH * 0.5f, 1.f);
	U.Down(InkPanel(0.90f * Alpha), InkDeep(0.92f * Alpha), 0.f, 0.f, CardW, CardH);
	U.Frame(WithAlpha(Look.Color, 0.85f * Alpha), 0.f, 0.f, CardW, CardH, 1.2f);
	Pin(U.X + 29.f * S, AY, 0.78f * Pop);
	Lines(U.X + 55.f * S, AY - TextH * 0.5f, EDuckTextAlign::Left);

	const bool bSideways = FMath::Abs(Dir.X) * CardH > FMath::Abs(Dir.Y) * CardW || FMath::Abs(Dir.X) > 0.7f;
	const FVector2D Aim = bSideways ? FVector2D(FMath::Sign(Dir.X), 0.) : FVector2D(0., FMath::Sign(Dir.Y));
	const FVector2D Edge = FVector2D(AX, AY) + FVector2D(Aim.X * (CardW * 0.5f + 4.f * S), Aim.Y * (CardH * 0.5f + 4.f * S));
	const FVector2D Across(-Aim.Y, Aim.X);
	FCanvasTriangleItem Arrow(Edge + Across * 8.f * S, Edge - Across * 8.f * S, Edge + Aim * 10.f * S, GWhiteTexture);
	Arrow.SetColor(WithAlpha(Look.Color, Alpha));
	Arrow.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Arrow);
}

void ADuckHUD::DrawEmoteBubble(const ADuckPlayerController* PC, const ADuckPlayerState* Sender, EDuckEmote Emote, float Age)
{
	const float S = GetCombatHudScale();
	const AActor* Body = Sender->GetComms()->GetBody();
	const bool bOwn = Sender == PC->PlayerState;
	const float Alpha = Fade(Age, UDuckCommsComponent::EmoteSeconds, 0.3f);
	const float Pop = EaseOutBack(Age / 0.26f) * (0.8f + 0.2f * Alpha);

	// Tail runs from the bubble towards the speaker.
	auto Bubble = [&](float CX, float CY, float Size, const FVector2D& Tail)
	{
		const FMenuSpace U(*this, CX, CY, Size * Pop * S);
		const FLinearColor Rim = GetPlayerColor(Sender);
		const FVector2D Side(-Tail.Y, Tail.X);
		auto Spike = [&](FLinearColor Color, double Base, double Tip, double Wide)
		{
			const FVector2D Mid(CX, CY);
			FCanvasTriangleItem Item(Mid + (Tail * Base + Side * Wide) * U.S, Mid + (Tail * Base - Side * Wide) * U.S, Mid + Tail * Tip * U.S, GWhiteTexture);
			Item.SetColor(Color);
			Item.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Item);
		};
		U.Disc(SRGB(0, 0, 0, 0.42f * Alpha), 0.f, 3.f, 37.f, 37.f, 40);
		U.Disc(WithAlpha(Rim, Alpha), 0.f, 0.f, 34.f, 34.f, 40);
		Spike(WithAlpha(Rim, Alpha), 28., 47., 11.);
		U.Disc(InkPanel(Alpha), 0.f, 0.f, 31.f, 31.f, 40);
		Spike(InkPanel(Alpha), 26., 42., 8.);
		if (UTexture2D* Icon = LoadCachedTexture(EmoteIcon(Emote)))
		{
			const float Half = 24.f * U.S;
			DrawTexture(Icon, CX - Half, CY - Half, Half * 2.f, Half * 2.f, 0.f, 0.f, 1.f, 1.f, FLinearColor(1.f, 1.f, 1.f, Alpha));
		}
		else U.Text(UDuckCommsComponent::GetEmoteName(Emote), 0.f, 0.f, 14.f, 54.f, ParchmentIvory(Alpha), EDuckTextAlign::Center);
	};

	if (Body)
	{
		const bool bHero = Body->IsA<APawn>();
		const FVector Head = Body->GetActorLocation() + FVector::UpVector * (bHero ? 105. * Body->GetActorScale3D().Z : 215.);
		const FVector Proj = Project(Head);
		if (Proj.Z > 0.f && Proj.X > 40.f * S && Proj.X < Canvas->ClipX - 40.f * S && Proj.Y > 60.f * S && Proj.Y < Canvas->ClipY - 120.f * S)
		{
			const float Size = FMath::Clamp(1500.f / float(FVector::Dist(Head, PC->PlayerCameraManager->GetCameraLocation())), 0.72f, 1.f);
			const float W = 72.f * Size * S;
			const float H = 84.f * Size * S;
			const float CY = PlaceMarker(Proj.X, FMath::Max(float(Proj.Y) - H * 0.5f, H * 0.5f + 4.f), W, H, Canvas->ClipY, true);
			Bubble(Proj.X, CY - 6.f * Size * S, Size, FVector2D(0., 1.));
			return;
		}
	}
	if (bOwn)
	{
		// Downed and watching from elsewhere: beside the spectate bar.
		if (PartyView.SpectateTarget.IsValid()) Bubble(Canvas->ClipX * 0.5f - 330.f * S, GetAbilityDockTopY() - 65.f * S, 0.8f, FVector2D(1., 0.));
		return;
	}
	// A friend out of view speaks from their party frame.
	if (!PartyFramesRect.bIsValid) return;
	int32 Row = 0;
	for (const auto& Member : PartyView.Members)
	{
		if (!Member.IsValid() || Member.Get() == PC->PlayerState) continue;
		if (Member.Get() == Sender)
		{
			Bubble(PartyFramesRect.Max.X + 42.f * S, PartyFramesRect.Min.Y + (64.f * Row + 28.f) * S, 0.76f, FVector2D(-1., 0.));
			return;
		}
		++Row;
	}
}

void ADuckHUD::DrawEmoteWheel(const ADuckPlayerController* PC)
{
	if (!PC || !PC->IsEmoteWheelOpen()) return;
	constexpr int32 Num = UDuckCommsComponent::NumEmotes;
	constexpr float Rim = 178.f;
	constexpr float Hub = 58.f;
	const float S = GetCombatHudScale();
	const FMenuSpace U(*this, Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f - 10.f * S, S);
	const EDuckEmote Pick = PC->GetWheelEmote();
	auto At = [](double Turn, double R) { return FVector2D(FMath::Sin(Turn * UE_DOUBLE_TWO_PI) * R, -FMath::Cos(Turn * UE_DOUBLE_TWO_PI) * R); };
	auto Ring = [&](float R, FLinearColor Color, float Weight)
	{
		constexpr int32 Steps = 96;
		for (int32 I = 0; I < Steps; ++I)
		{
			const FVector2D A = At(double(I) / Steps, R);
			const FVector2D B = At(double(I + 1) / Steps, R);
			DrawLine(U.X + A.X * S, U.Y + A.Y * S, U.X + B.X * S, U.Y + B.Y * S, Color, Weight * U.Hair);
		}
	};

	U.Disc(SRGB(0, 0, 0, 0.35f), 0.f, 4.f, Rim + 10.f, Rim + 10.f, 96);
	U.Disc(InkDeep(0.88f), 0.f, 0.f, Rim, Rim, 96);
	if (Pick != EDuckEmote::MAX)
	{
		// The chosen slice glows towards the rim.
		const double Mid = double(Pick) / Num;
		constexpr int32 Steps = 14;
		constexpr int32 Bands = 6;
		for (int32 Band = 0; Band < Bands; ++Band)
		{
			const double R0 = FMath::Lerp(double(Hub), double(Rim), double(Band) / Bands);
			const double R1 = FMath::Lerp(double(Hub), double(Rim), double(Band + 1) / Bands);
			const FLinearColor Glow = AgedGold(0.10f + 0.05f * Band);
			for (int32 I = 0; I < Steps; ++I)
			{
				const double T0 = Mid + (double(I) / Steps - 0.5) / Num;
				const double T1 = Mid + (double(I + 1) / Steps - 0.5) / Num;
				const FVector2D O(U.X, U.Y);
				const FVector2D P[4] = { O + At(T0, R0) * S, O + At(T1, R0) * S, O + At(T1, R1) * S, O + At(T0, R1) * S };
				for (int32 Half = 0; Half < 2; ++Half)
				{
					FCanvasTriangleItem Item(P[0], P[1 + Half], P[2 + Half], GWhiteTexture);
					Item.SetColor(Glow);
					Item.BlendMode = SE_BLEND_Translucent;
					Canvas->DrawItem(Item);
				}
			}
		}
	}
	for (int32 I = 0; I < Num; ++I)
	{
		const FVector2D A = At((I + 0.5) / Num, Hub + 12.f);
		const FVector2D B = At((I + 0.5) / Num, Rim - 10.f);
		DrawLine(U.X + A.X * S, U.Y + A.Y * S, U.X + B.X * S, U.Y + B.Y * S, FMath::Lerp(InkDeep(1.f), AgedGold(), 0.22f), U.Hair);
	}
	Ring(Rim, AgedGold(), 2.f);
	Ring(Rim - 6.f, FMath::Lerp(InkDeep(1.f), AgedGold(), 0.4f), 1.f);
	for (int32 I = 0; I < Num; ++I)
	{
		const FVector2D Stud = At((I + 0.5) / Num, Rim);
		U.SolidDiamond(BurnishedGold(), Stud.X, Stud.Y, 5.f, 5.f);
	}

	for (int32 I = 0; I < Num; ++I)
	{
		const EDuckEmote Emote = static_cast<EDuckEmote>(I);
		const bool bPick = Emote == Pick;
		const FVector2D Spot = At(double(I) / Num, 119.);
		const float Half = bPick ? 36.f : 29.f;
		if (UTexture2D* Icon = LoadCachedTexture(EmoteIcon(Emote)))
		{
			DrawTexture(Icon, U.X + (Spot.X - Half) * S, U.Y + (Spot.Y - Half) * S, Half * 2.f * S, Half * 2.f * S, 0.f, 0.f, 1.f, 1.f,
				FLinearColor(1.f, 1.f, 1.f, bPick || Pick == EDuckEmote::MAX ? 1.f : 0.72f));
		}
		else U.Text(UDuckCommsComponent::GetEmoteName(Emote), Spot.X, Spot.Y, 15.f, 80.f, bPick ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Center);
	}

	U.Disc(InkRecessed(1.f), 0.f, 0.f, Hub, Hub, 64);
	Ring(Hub, Pick != EDuckEmote::MAX ? BurnishedGold() : AgedGold(), 1.6f);
	if (Pick != EDuckEmote::MAX)
	{
		U.Text(UDuckCommsComponent::GetEmoteName(Pick), 0.f, 0.f, 19.f, Hub * 1.75f, BurnishedGold(), EDuckTextAlign::Center);
	}
	else
	{
		U.Text(TEXT("Emote"), 0.f, -9.f, 19.f, Hub * 1.7f, ParchmentIvory(), EDuckTextAlign::Center);
		U.Text(TEXT("Pick one"), 0.f, 14.f, 14.f, Hub * 1.7f, MutedStone(), EDuckTextAlign::Center);
	}
	// A small bead shows where the pointer is.
	const FVector2D Bead = PC->GetWheelAim() * (Hub - 7.f);
	U.SolidDiamond(BurnishedGold(), Bead.X, Bead.Y, 4.f, 4.f);
}
