#include "UI/DuckHUDMenuSpace.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "World/DuckEventSites.h"

namespace
{
	struct FEventLook { const TCHAR* Icon; FLinearColor Tint; };

	FEventLook EventLook(EDuckStageEvent Type)
	{
		switch (Type)
		{
		case EDuckStageEvent::CursedTrove: return {TEXT("CursedTrove"), SRGB(198, 134, 255)};
		case EDuckStageEvent::RivalDuck: return {TEXT("RivalDuck"), SRGB(255, 142, 74)};
		default: return {TEXT("Trial"), SRGB(255, 206, 96)};
		}
	}

	FString EventClock(float Seconds)
	{
		const int32 Whole = FMath::Max(0, FMath::CeilToInt(Seconds));
		return FString::Printf(TEXT("%d:%02d"), Whole / 60, Whole % 60);
	}
}

void ADuckHUD::DrawStageEvent()
{
	EventCardRect = FBox2D(ForceInit);
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const auto* PC = GetOwningPlayerController();
	if (!GS || !PC || GS->StagePhase != EDuckStagePhase::Exploring) return;
	const double Time = GetWorld()->GetTimeSeconds();
	const FDuckEventHud& Event = GS->Event;
	const APawn* Viewer = PartyView.SpectateTarget.IsValid() ? static_cast<const APawn*>(PartyView.SpectateTarget.Get()) : PC->GetPawn();
	const FVector Eye = Viewer ? Viewer->GetActorLocation() : PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;

	const uint8 StateNow = Event.Type == EDuckStageEvent::None ? 0 : static_cast<uint8>(Event.State);
	if (StateNow != EventStateSeen)
	{
		EventStateSeen = StateNow;
		EventChangedAt = Time;
		EventCountSeen = Event.Count;
	}
	if (Event.Count > EventCountSeen) EventCountAt = Time;
	EventCountSeen = Event.Count;

	// --- Markers ---
	const bool bActive = StateNow == static_cast<uint8>(EDuckEventState::Active);
	if (bActive && Event.Marker)
	{
		const bool bRival = Event.Type == EDuckStageEvent::RivalDuck;
		const FVector At = Event.Marker->GetActorLocation();
		if (bRival || FVector::Dist2D(At, Eye) > 700.)
		{
			DrawEventMarker(At + FVector(0.f, 0.f, bRival ? 215.f : 330.f), At, bRival ? TEXT("RIVAL DUCK") : TEXT("TRIAL RING"), EventLook(Event.Type).Tint);
		}
	}
	if (bActive && Event.Type == EDuckStageEvent::Trial)
	{
		const ADuckTrialFeather* Next = nullptr;
		for (TActorIterator<ADuckTrialFeather> It(GetWorld()); It; ++It)
		{
			if (!Next || FVector::DistSquared(It->GetActorLocation(), Eye) < FVector::DistSquared(Next->GetActorLocation(), Eye)) Next = *It;
		}
		if (Next) DrawEventMarker(Next->GetActorLocation() + FVector(0.f, 0.f, 170.f), Next->GetActorLocation(), TEXT("FEATHER"), EventLook(Event.Type).Tint);
	}
	const ADuckEventSite* Nearby = nullptr;
	if (!bActive)
	{
		for (TActorIterator<ADuckEventSite> It(GetWorld()); It; ++It)
		{
			const double Dist = FVector::Dist(It->GetActorLocation(), Eye);
			if (It->State != EDuckEventState::Idle || Dist > 4500.) continue;
			if (Dist > 450.) DrawEventMarker(It->GetActorLocation() + FVector(0.f, 0.f, 330.f), It->GetActorLocation(), It->Title.ToUpper(), EventLook(It->Type).Tint);
			if (Dist < 2600. && (!Nearby || Dist < FVector::Dist(Nearby->GetActorLocation(), Eye))) Nearby = *It;
		}
	}
	// A finished event keeps the card for its result.
	if (StateNow != 0) Nearby = nullptr;
	if (StateNow == 0 && !Nearby) return;

	// --- Card, in the stage card's column ---
	const EDuckStageEvent Type = Nearby ? Nearby->Type : Event.Type;
	const FEventLook Look = EventLook(Type);
	const bool bWon = Event.State == EDuckEventState::Won && !Nearby;
	const bool bLost = Event.State == EDuckEventState::Lost && !Nearby;
	const FLinearColor Tint = bWon ? SRGB(128, 232, 164) : bLost ? MutedStone() : Look.Tint;
	const FString Title = (Nearby ? Nearby->Title : Event.Title).ToUpper();
	const FString& Objective = Nearby ? Nearby->Hint : Event.Objective;
	const bool bClock = bActive && Event.EndServerTime > 0.f;
	const bool bCount = bActive && Event.Target > 0;
	const float Left = bClock ? FMath::Max(0.f, Event.EndServerTime - GS->GetServerWorldTimeSeconds()) : 0.f;
	const bool bHurry = bClock && Left <= 10.f && Type != EDuckStageEvent::CursedTrove;

	const float S = GetCombatHudScale();
	const FBox2D Stage = GetStageCardRect();
	const float LineH = FMath::Max(18.f, 17.f / S);	// Text never draws smaller than 13 px
	constexpr float W = 288.f;
	constexpr float TextX = 76.f;
	constexpr float Pt = 14.f;
	const float TextW = W - TextX - 14.f;
	const int32 Lines = FMath::Clamp(WrapStyledText(Objective, TextW * S, EDuckTextStyle::MenuSerif, FMath::Max(Pt, 13.f / S) * S / CachedUiScale).Num(), 1, 5);
	const float TextBottom = 38.f + Lines * LineH;
	const float BarY = FMath::Max(TextBottom, 66.f) + 8.f;
	const float H = (bClock || bCount ? BarY + 34.f : FMath::Max(TextBottom, 66.f) + 8.f);

	const float Age = Nearby ? 1.f : float(Time - EventChangedAt);
	const float Slide = Nearby ? 0.f : 26.f * FMath::Square(1.f - FMath::Clamp(Age / 0.35f, 0.f, 1.f));
	const FMenuSpace U(*this, Stage.Min.X + (24.f + Slide) * S, Stage.Max.Y + 10.f * S, S);
	EventCardRect = FBox2D(FVector2D(U.X - 24.f * S, U.Y), FVector2D(U.X + W * S, U.Y + H * S));

	U.Across(InkDeep(0.f), InkDeep(0.72f), -24.f, 0.f, 24.f, H);
	U.Across(InkDeep(0.72f), InkDeep(0.94f), 0.f, 0.f, W, H);
	const float Flash = Nearby ? 0.f : FMath::Clamp(1.f - Age / (bWon || bLost ? 1.1f : 0.6f), 0.f, 1.f);
	if (Flash > 0.f) U.Across(WithAlpha(Tint, 0.f), WithAlpha(Tint, 0.42f * Flash), 0.f, 0.f, W, H);
	U.Across(WithAlpha(Tint, 0.f), Tint, 0.f, 0.f, W, 1.f);
	U.Across(AgedGold(0.f), AgedGold(0.6f), 0.f, H - 1.f, W, 1.f);
	U.Down(Tint, WithAlpha(Tint, 0.2f), W - 2.f, 0.f, 2.f, H);

	// Icon in a gold frame, or a drawn sign while its texture is missing
	constexpr float IconX = 12.f, IconY = 12.f, IconW = 52.f;
	const FString IconPackage = FString(TEXT("/Game/Duck/Textures/UI/T_UI_Event_")) + Look.Icon;
	UTexture2D* Icon = nullptr;
	if (CachedTextures.Contains(IconPackage) || FPackageName::DoesPackageExist(IconPackage)) Icon = LoadCachedTexture(IconPackage);
	else CachedTextures.Add(IconPackage, nullptr);
	U.Portrait(Icon, IconX, IconY, IconW, bLost ? MutedStone() : BurnishedGold(), bLost ? FLinearColor(0.45f, 0.45f, 0.5f) : FLinearColor::White);
	if (!Icon)
	{
		U.SolidDiamond(WithAlpha(Tint, 0.28f), IconX + IconW * 0.5f, IconY + IconW * 0.5f, 19.f, 21.f);
		U.Diamond(Tint, IconX + IconW * 0.5f, IconY + IconW * 0.5f, 19.f, 21.f, 1.6f);
		U.Text(Type == EDuckStageEvent::RivalDuck ? TEXT("R") : Type == EDuckStageEvent::Trial ? TEXT("T") : TEXT("C"),
			IconX + IconW * 0.5f, IconY + IconW * 0.5f, 20.f, 30.f, ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	}

	U.Text(Title, TextX, 20.f, 16.5f, TextW, Tint, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Paragraph(Objective, TextX, 42.f, Pt, LineH, TextW, 5, ParchmentIvory(0.95f));

	if (!bClock && !bCount) return;
	const float RowY = BarY + 9.f;
	constexpr float Edge = 14.f;
	if (bCount)
	{
		const float Bump = 1.f - FMath::Clamp(float(Time - EventCountAt) / 0.4f, 0.f, 1.f);
		const TCHAR* Unit = Type == EDuckStageEvent::RivalDuck ? TEXT("chests taken") : Event.Marker ? TEXT("defeated") : TEXT("caught");
		U.Text(FString::Printf(TEXT("%d / %d"), FMath::Min(Event.Count, Event.Target), Event.Target), Edge, RowY, 16.f + 4.f * Bump, 60.f, FMath::Lerp(ParchmentIvory(), Tint, Bump), EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
		U.Text(Unit, TextX, RowY, Pt, 110.f, MutedStone());
	}
	else U.Text(TEXT("Time left"), Edge, RowY, Pt, 110.f, MutedStone());
	if (bClock)
	{
		const FLinearColor Ink = bHurry ? FMath::Lerp(SRGB(255, 104, 84), ParchmentIvory(), 0.4f * FMath::Frac(Left)) : ParchmentIvory();
		U.Text(EventClock(Left), W - Edge, RowY, bHurry ? 19.f : 17.f, 80.f, Ink, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
	}
	// Time when there is a clock, otherwise how far it has come
	const float Part = bClock ? Left / FMath::Max(1.f, Event.Duration) : float(Event.Count) / FMath::Max(1, Event.Target);
	U.Fill(InkRecessed(1.f), Edge - 1.f, BarY + 21.f, W - 2.f * Edge + 2.f, 6.f);
	U.Fill(AgedGold(0.18f), Edge, BarY + 22.f, W - 2.f * Edge, 4.f);
	U.Fill(bHurry ? SRGB(255, 104, 84) : Tint, Edge, BarY + 22.f, (W - 2.f * Edge) * FMath::Clamp(Part, 0.f, 1.f), 4.f);
}

void ADuckHUD::DrawEventMarker(const FVector& Point, const FVector& Ground, const FString& Name, FLinearColor Tint)
{
	const APlayerController* PC = GetOwningPlayerController();
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const APawn* Viewer = PartyView.SpectateTarget.IsValid() ? static_cast<const APawn*>(PartyView.SpectateTarget.Get()) : PC->GetPawn();
	const float S = GetCombatHudScale();
	const float Pt = FMath::Max(13.f, 14.f * S);
	const float PillH = Pt * 1.75f;
	const float Top = 84.f * S;
	const float Bottom = Canvas->ClipY - 176.f * S;
	const int32 Meters = FMath::Max(1, FMath::RoundToInt(FVector::Dist(Viewer ? Viewer->GetActorLocation() : Eye, Ground) / 100.f));
	const FString Label = FString::Printf(TEXT("%s  \u00b7  %dm"), *Name, Meters);
	const float LabelW = MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, Pt / CachedUiScale).X;
	const float PillW = LabelW + 28.f * S;

	const FRotationMatrix Axes(View);
	const FVector To = (Point - Eye).GetSafeNormal();
	const float Facing = FVector::DotProduct(To, Axes.GetUnitAxis(EAxis::X));
	const FVector Proj = Project(Point);
	const FVector2D Spot(Proj.X, Proj.Y);
	const bool bInView = Facing > 0.05f && Proj.Z > 0.f && Proj.X >= 60.f && Proj.X <= Canvas->ClipX - 60.f && Proj.Y >= Top && Proj.Y <= Bottom &&
		!(EventCardRect.bIsValid && EventCardRect.IsInside(Spot)) && !GetStageCardRect().IsInside(Spot);
	if (bInView)
	{
		const FMenuSpace Mark(*this, Proj.X, Proj.Y, S);
		Mark.SolidDiamond(WithAlpha(Tint, 0.35f), 0.f, 0.f, 7.f, 8.f);
		Mark.Diamond(Tint, 0.f, 0.f, 7.f, 8.f, 1.8f);
		const float X = FMath::Clamp(float(Proj.X), PillW * 0.5f + 8.f, Canvas->ClipX - PillW * 0.5f - 8.f);
		const float Y = PlaceMarker(X, Proj.Y - 12.f * S - PillH * 0.5f, PillW, PillH, Bottom, true);
		DrawTaperedInkRibbon(X - PillW * 0.5f - 10.f * S, Y - PillH * 0.5f, PillW + 20.f * S, PillH, InkDeep(0.72f), 12);
		DrawCombatLabel(Label, Tint, X, Y, LabelW + 2.f, Pt, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		return;
	}

	FVector2D Dir(FVector::DotProduct(To, Axes.GetUnitAxis(EAxis::Y)), -FVector::DotProduct(To, Axes.GetUnitAxis(EAxis::Z)));
	if (Facing <= 0.05f) Dir = FVector2D(Dir.X >= 0.f ? 1.f : -1.f, FMath::Clamp(Dir.Y, -0.25, 0.25));
	Dir = Dir.IsNearlyZero() ? FVector2D(1.f, 0.f) : Dir.GetSafeNormal();
	const FVector2D Center(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.47f);
	const float HalfW = Center.X - PillW * 0.5f - 26.f * S;
	const float Reach = FMath::Min(
		FMath::Abs(Dir.X) > KINDA_SMALL_NUMBER ? HalfW / FMath::Abs(Dir.X) : 1e6,
		FMath::Abs(Dir.Y) > KINDA_SMALL_NUMBER ? (Dir.Y < 0.f ? Center.Y - Top : Bottom - Center.Y) / FMath::Abs(Dir.Y) : 1e6);
	const float X = Center.X + Dir.X * Reach;
	const float Y = PlaceMarker(X, Center.Y + Dir.Y * Reach, PillW + 24.f * S, PillH + 8.f * S, Bottom);
	const FMenuSpace U(*this, X - PillW * 0.5f, Y - PillH * 0.5f, 1.f);
	U.Down(InkPanel(0.88f), InkDeep(0.92f), 0.f, 0.f, PillW, PillH);
	U.Frame(WithAlpha(Tint, 0.75f), 0.f, 0.f, PillW, PillH);
	DrawCombatLabel(Label, Tint, X, Y, LabelW + 2.f, Pt, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	const FVector2D Aim = FMath::Abs(Dir.X) > 0.7f ? FVector2D(FMath::Sign(Dir.X), 0.) : FVector2D(0., FMath::Sign(Dir.Y));
	const FVector2D Tip = FVector2D(X, Y) + FVector2D(Aim.X * (PillW * 0.5f + 11.f * S), Aim.Y * (PillH * 0.5f + 11.f * S));
	const FVector2D Side(-Aim.Y, Aim.X);
	for (const float Sign : {-1.f, 1.f})
	{
		const FVector2D Wing = Tip - Aim * (7.f * S) + Side * (Sign * 6.f * S);
		DrawLine(Wing.X, Wing.Y, Tip.X, Tip.Y, Tint, 2.4f * S);
	}
}
