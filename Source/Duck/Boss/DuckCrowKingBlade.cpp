#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowKingShared.h"
#include "Boss/DuckCrowSpell.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"
#include "EngineUtils.h"

/** The two attacks of phases 1 and 2 that everyone should see come in turn, with one or two smaller ones between them. */
ECrowAttack ADuckCrowKing::PickGrand()
{
	static constexpr ECrowAttack First[] = {ECrowAttack::Reaper, ECrowAttack::Web};
	static constexpr ECrowAttack Second[] = {ECrowAttack::Maelstrom, ECrowAttack::Nightfall, ECrowAttack::Reaper};
	if (GrandPhase != BossPhase)
	{
		// The first phase opens with his blade, the second with the storm.
		GrandPhase = BossPhase;
		GrandTurn = 0;
		SmallLeft = BossPhase == 1 ? 1 : 0;
	}
	if (SmallLeft-- > 0) return ECrowAttack::None;
	SmallLeft = GrandTurn > 1 && FMath::FRand() < .3f ? 2 : 1;
	const TConstArrayView<ECrowAttack> Turns = BossPhase == 1 ? MakeArrayView(First) : MakeArrayView(Second);
	if (int32(Turns[GrandTurn % Turns.Num()]) == LastAttack) ++GrandTurn;
	return Turns[GrandTurn++ % Turns.Num()];
}

bool ADuckCrowKing::BeginBlade(ECrowAttack Next, ADuckPlayerCharacter& Target)
{
	switch (Next)
	{
	case ECrowAttack::Reaper: return BeginReaper();
	case ECrowAttack::Web: return BeginWeb();
	case ECrowAttack::Maelstrom: return BeginMaelstrom();
	case ECrowAttack::Nightfall: return BeginNightfall();
	default: return false;
	}
}

void ADuckCrowKing::SetArmed(bool bNow)
{
	if (bArmed == bNow) return;
	bArmed = bNow;
	Body->SetStage(uint8(BossPhase) | (bNow ? 0 : UDuckCrowBody::Unarmed));
	ForceNetUpdate();
}

ADuckCrowSpell* ADuckCrowKing::Conjure(EDuckCrowSpell Kind, const FVector& Place, TFunctionRef<void(ADuckCrowSpell&)> Setup)
{
	EndSpell(0.f);
	Spell = ADuckCrowSpell::Begin(*this, Kind, Place, Setup);
	return Spell.Get();
}

void ADuckCrowKing::EndSpell(float Fade)
{
	if (!Spell.IsValid()) return;
	if (Fade <= 0.f) { Spell->Destroy(); Spell.Reset(); return; }
	Spell->bOver = true;
	Spell->SetLifeSpan(Fade);
	Spell->ForceNetUpdate();
}

// ---------------------------------------------------------------- Reaper

/** A curve of four points from one place to another that goes right through a third, swinging to one side first and to the other after. */
static TArray<FVector> Through(const FVector& From, const FVector& Middle, const FVector& To, double Swing)
{
	const FVector Sum = (Middle * 8. - From - To) / 3.;
	const FVector Ahead = (To - From).GetSafeNormal2D(), Side(-Ahead.Y, Ahead.X, 0.);
	return {From, Sum * .5 + Side * Swing, Sum * .5 - Side * Swing, To};
}

bool ADuckCrowKing::BeginReaper()
{
	constexpr float Windup = .72f;
	// Whoever is too close gets some room first.
	After(0.f, [this]()
	{
		const ADuckPlayerCharacter* Target = Aim();
		if (!Target || FVector::Dist2D(Feet(), Target->GetActorLocation()) > 620.) return;
		Strike(ECrowPose::Hop);
		Cry(TEXT("SFX_DashWhoosh"), .9f, .7f);
		const FRotator Was = GetActorRotation();
		if (Dash(Feet() - GetActorForwardVector() * 460., 0.f, 2100.f, 0.f, 0.f)) SetActorRotation(Was);
	});
	After(.26f, [this]()
	{
		const ADuckPlayerCharacter* Target = Aim();
		if (!Target) { FinishAttack(); return; }
		const FVector Hero = Lead(*Target, .15f), Way = (Hero - Feet()).GetSafeNormal2D(UE_SMALL_NUMBER, GetActorForwardVector());
		const double Hand = FMath::RandBool() ? 1. : -1.;
		// Beyond the hero, but inside the hall with its whole circle
		FVector End = Hero + Way.RotateAngleAxis(-14. * Hand, FVector::UpVector) * 820.;
		const FVector FromMiddle = End - ArenaCenter;
		if (FromMiddle.Size2D() > 4900.) End = ArenaCenter + FromMiddle.GetSafeNormal2D() * 4900.;
		End.Z = Hero.Z;
		const TArray<FVector> Curve = Through(Feet(), Hero, End, -520. * Hand);
		Strike(ECrowPose::Hurl, Windup);
		Cry(TEXT("SFX_BossTelegraph"), .8f, .8f);
		auto* Scythe = Conjure(EDuckCrowSpell::Scythe, Feet(), [&](ADuckCrowSpell& It)
		{
			for (const FVector& Point : Curve) It.Points.Add(Point);
			It.Delay = Windup;
			It.Pace = BossPhase == 1 ? 2300.f : 2650.f;
			It.Hand = float(Hand);
		});
		const float Turns = Windup + Scythe->OutSeconds(), Returns = Scythe->ReturnTime();
		const float Start = GetAttackTime();
		After(Start + Windup, [this]()
		{
			SetArmed(false);
			Cry(TEXT("SFX_ScytheThrow"), .6f, 1.2f);
		});
		// His blade is busy, he is not: waves to jump while it circles. Not when he has to catch.
		for (float At = Start + Windup + .22f; At < Start + Returns - .1f; At += BossPhase == 1 ? 1.25f : 1.05f) Pound(At);
		After(Start + Turns, [this, Hand]()
		{
			if (!Spell.IsValid()) return;
			// From here it knows where the heroes went.
			const ADuckPlayerCharacter* Prey = GetFocusTarget();
			const FVector From = Spell->GetLoopEnd(), Home = Feet();
			FVector Middle = Prey ? Lead(*Prey, .35f) : (From + Home) * .5;
			// A hero beside or behind him does not bend the way home into a knot.
			const FVector Line = Home - From;
			const double Share = FVector::DotProduct(Middle - From, Line.GetSafeNormal2D()) / FMath::Max(1., Line.Size2D());
			if (Share < .15 || Share > .85) Middle = From + Line * .5 + (Middle - (From + Line * .5)).GetClampedToMaxSize2D(500.);
			Middle.Z = Home.Z;
			Spell->ComeBack(Through(From, Middle, Home, -430. * Hand));
			MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ScytheThrow.SFX_ScytheThrow"), From, 1.1f, .85f);
			const float Arrives = GetAttackTime() + Spell->ReturnTime() + Spell->BackSeconds() - Spell->GetAge();
			const float Reach = FMath::Min(Spell->BackSeconds(), .8f);
			After(Arrives - Reach, [this, Reach]()
			{
				if (!Spell.IsValid()) return;
				FaceNow(Spell->GetBlade(Spell->GetAge()));
				Strike(ECrowPose::Snatch, Reach);
				Cry(TEXT("SFX_DuckQuack"), .6f, .8f);
			});
			After(Arrives, [this]()
			{
				SetArmed(true);
				EndSpell(0.f);
				Cry(TEXT("SFX_ShieldClap"), .75f);
				MulticastSpawnVfx(Feet() + FVector(0., 0., 180.), GetSpellColor(), 40.f, 240.f, .25f, EDuckVfxShape::SphereBurst);
			});
			// Its weight pulls him round and down on his knee.
			After(Arrives + .5f, [this]() { Strike(ECrowPose::Worn); FinishAttack(Breath(1.35f)); });
		});
	});
	return true;
}

/** Both wings into the floor: whoever hugs him is thrown back, everyone else has to jump what runs out from there. */
void ADuckCrowKing::Pound(float At)
{
	constexpr float Windup = .5f, Reach = 330.f;
	After(At, [=, this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::Clap, Windup);
		WarnFan(Feet(), GetActorForwardVector(), Reach, 180.f, Windup);
		Cry(TEXT("SFX_DuckQuack"), .5f, .8f);
	});
	After(At + Windup, [=, this]()
	{
		Cry(TEXT("SFX_StoneSlam"), 1.f, .9f);
		HitFan(Feet(), GetActorForwardVector(), Reach, 180.f, 190.f, .55f, 750.f);
		Shockwave(Feet(), Reach, 2000.f, 1050.f, .5f);
	});
}

/** Threads shoot out of the nearest feathers that still stand, straight through each hero. Breaking feathers ends it. */
void ADuckCrowKing::Lash(float At, float Heat, int32 Most, bool bOnlyOutside)
{
	After(At, [=, this]()
	{
		struct FThread { TWeakObjectPtr<ADuckCrowRoad> Feather; FVector From, To; };
		TArray<FThread> Threads;
		for (const ADuckPlayerCharacter* Player : LivingPlayers())
		{
			const FVector Foot = Player->GetCharacterMovement()->GetActorFeetLocation();
			if (bOnlyOutside)
			{
				if (!Spell.IsValid() || Spell->Kind != EDuckCrowSpell::Web || Spell->Points.Num() < 5) return;
				bool bInside = true;
				for (int32 I = 0; I < 5; ++I)
				{
					const FVector A = Spell->Points[I], Side = FVector(Spell->Points[(I + 1) % 5]) - A;
					bInside &= Side.X * (Foot.Y - A.Y) - Side.Y * (Foot.X - A.X) > 0.;
				}
				if (bInside) continue;
			}
			TArray<ADuckCrowRoad*> Near = GetRoads().FilterByPredicate([&](const ADuckCrowRoad* Road) { const double Far = FVector::Dist2D(Road->GetFloor(), Foot); return Far > 120. && Far < 2400.; });
			Near.Sort([&](const ADuckCrowRoad& A, const ADuckCrowRoad& B) { return FVector::Dist2D(A.GetFloor(), Foot) < FVector::Dist2D(B.GetFloor(), Foot); });
			for (int32 I = 0; I < FMath::Min(Most, Near.Num()); ++I)
			{
				const FVector From = Near[I]->GetFloor(), Way = (Lead(*Player, .12f) - From).GetSafeNormal2D();
				Threads.Add({Near[I], From, From + Way * (FVector::Dist2D(From, Foot) + 700.)});
				WarnLane(From, Threads.Last().To, ADuckCrowSpell::StrokeWidth, Heat);
			}
		}
		if (Threads.IsEmpty()) return;
		Cry(TEXT("SFX_ShadowCast"), 1.5f, .6f);
		After(GetAttackTime() + Heat, [this, Threads]()
		{
			for (const FThread& Thread : Threads)
			{
				if (!Thread.Feather.IsValid() || !Thread.Feather->IsStanding()) continue;
				MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc"), (Thread.From + Thread.To) * .5, .8f, 1.3f);
				MulticastSpawnVfx(Thread.To, GetSpellColor(), 30.f, 200.f, .25f, EDuckVfxShape::SphereBurst);
				HitLane(Thread.From, Thread.To, ADuckCrowSpell::StrokeWidth, 190.f, .5f, 0.f);
				if (IsDead()) return;
			}
		});
	});
}

/** A claw for whoever hugs him */
void ADuckCrowKing::Rake(float At)
{
	constexpr float Windup = .55f, Reach = 340.f, Angle = 75.f;
	After(At, [=, this]()
	{
		const ADuckPlayerCharacter* Near = nullptr;
		for (const ADuckPlayerCharacter* Player : LivingPlayers())
			if (GetHorizontalDistanceTo(Player) < 330. && (!Near || GetHorizontalDistanceTo(Player) < GetHorizontalDistanceTo(Near))) Near = Player;
		if (!Near) return;
		FaceNow(Near->GetActorLocation());
		Strike(ECrowPose::Claw, Windup);
		WarnFan(Feet(), GetActorForwardVector(), Reach, Angle, Windup);
		After(GetAttackTime() + Windup, [=, this]()
		{
			Cry(TEXT("SFX_ClawSwipe"), .7f);
			HitFan(Feet(), GetActorForwardVector(), Reach, Angle, 190.f, .55f, 650.f);
		});
	});
}

// ---------------------------------------------------------------- Web

/** Five feathers in a circle, so placed that the first stroke of the star goes through the hero. Those that stand in the right place already are used. */
bool ADuckCrowKing::BeginWeb()
{
	constexpr double Wide = 760.;
	constexpr float Windup = .55f;
	After(0.f, [this]()
	{
		ADuckPlayerCharacter* Target = Aim();
		if (!Target) { FinishAttack(); return; }
		const FVector Hero = Target->GetCharacterMovement()->GetActorFeetLocation();
		const TArray<ADuckCrowRoad*> Standing = GetRoads();
		TArray<FVector> Best;
		TArray<ADuckCrowRoad*> BestUsed;
		int32 Most = -1;
		// A true star first. Near a wall a bent one will do.
		for (int32 Try = 0; Try < 24 && (Try < 12 || Most <= 0); ++Try)
		{
			const double Turned = Try * 30. + FMath::FRandRange(0., 30.);
			// The middle of the stroke from the first feather to the third lies this far from the middle of the star.
			const FVector Middle = Hero - FRotator(0., Turned + 72., 0.).Vector() * Wide * FMath::Cos(FMath::DegreesToRadians(72.));
			TArray<FVector> Spots;
			TArray<ADuckCrowRoad*> Used;
			bool bFits = true;
			for (int32 I = 0; I < 5 && bFits; ++I)
			{
				const FVector Wanted = Middle + FRotator(0., Turned + 72. * I, 0.).Vector() * Wide;
				ADuckCrowRoad* Old = nullptr;
				for (ADuckCrowRoad* Road : Standing) if (!Used.Contains(Road) && FVector::Dist2D(Road->GetFloor(), Wanted) < 130.) Old = Road;
				FVector Floor;
				if (Old) Floor = Old->GetFloor();
				else bFits = FindRoom(Wanted, Floor) && FVector::Dist2D(Floor, Wanted) < (Try < 12 ? 20. : 150.);
				Spots.Add(Floor);
				Used.Add(Old);
			}
			const int32 Score = bFits ? 1 + Used.FilterByPredicate([](const ADuckCrowRoad* Road) { return Road != nullptr; }).Num() : 0;
			if (Score <= FMath::Max(0, Most)) continue;
			Most = Score;
			Best = Spots;
			BestUsed = Used;
		}
		if (Most <= 0) { FinishAttack(); return; }
		WebFeathers.Init(nullptr, 5);
		for (int32 I = 0; I < 5; ++I) WebFeathers[I] = BestUsed[I];
		// Room for the new ones. Feathers outside the star go first.
		for (ADuckCrowRoad* Road : Standing) if (!BestUsed.Contains(Road)) Road->Break();
		Roads.RemoveAll([](const auto& Road) { return !Road.IsValid() || !Road->IsStanding(); });
		Strike(ECrowPose::Conduct, Windup);
		Cry(TEXT("SFX_BossTelegraph"), 1.4f, .8f);
		for (const FVector& Spot : Best) WarnFan(Spot, FVector::ForwardVector, 75.f, 180.f, Windup + .25f);
		const float Start = GetAttackTime();
		After(Start + Windup, [=, this]()
		{
			// They rain from above, points down.
			const FVector Sky = Hero + FVector(0., 0., 1500.);
			TArray<FVector> Goals;
			for (int32 I = 0; I < 5; ++I) if (!WebFeathers[I].IsValid()) Goals.Add(Best[I] + FVector(0., 0., 25.));
			if (!Goals.IsEmpty()) Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Darts, Sky, Goals, float(FVector::Dist(Sky, Goals[0])) / .25f));
			Cry(TEXT("SFX_ShardFan"), .8f);
		});
		After(Start + Windup + .27f, [=, this]()
		{
			FVector Middle = FVector::ZeroVector;
			for (int32 I = 0; I < 5; ++I)
			{
				Middle += Best[I] / 5.;
				if (WebFeathers[I].IsValid()) continue;
				WebFeathers[I] = ADuckCrowRoad::Plant(*this, Best[I], float((Hero - Best[I]).Rotation().Yaw));
				Roads.Add(WebFeathers[I]);
			}
			MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_RubbleHit.SFX_RubbleHit"), Middle, 1.f, 1.2f);
			Conjure(EDuckCrowSpell::Web, Middle, [&](ADuckCrowSpell& It) { for (const FVector& Spot : Best) It.Points.Add(Spot); });
			// He plucks the threads, one hand after the other.
			Strike(ECrowPose::Conduct);
			const float From = GetAttackTime();
			Cry(TEXT("SFX_ShadowCast"), 1.3f, .8f);
			for (int32 I = 0; I < ADuckCrowSpell::Strokes; ++I) After(From + ADuckCrowSpell::SnapTime(I), [this, I]()
			{
				FVector A, B;
				if (!Spell.IsValid() || !Spell->GetStroke(I, A, B)) return;
				MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc"), (A + B) * .5, .7f, .9f + .12f * I);
			});
			// Whoever has left the star is hunted by its feathers, in the same rhythm.
			for (int32 I = 0; I < ADuckCrowSpell::Strokes; ++I) Lash(From + ADuckCrowSpell::SnapTime(I) - ADuckCrowSpell::StrokeHeat + .06f, ADuckCrowSpell::StrokeHeat, 1, true);
			After(From + ADuckCrowSpell::NooseStart, [this]()
			{
				// He takes the fence in both hands, and pulls.
				Strike(ECrowPose::Pull, ADuckCrowSpell::NooseWarn);
				Cry(TEXT("SFX_DuckQuack"), .5f, 1.1f);
			});
			After(From + ADuckCrowSpell::NooseStart + ADuckCrowSpell::NooseWarn, [this, Middle]() 
			{
				MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"), Middle, 1.2f, .7f);
				// Inward goes the fence, outward a wave: both have to be jumped.
				Shockwave(Middle, 800.f, 2800.f, 1000.f, .5f);
			});
			After(From + ADuckCrowSpell::WebSeconds, [this, Middle]()
			{
				MulticastSpawnVfx(Middle + FVector(0., 0., 40.), GetSpellColor(), 30.f, 260.f, .3f, EDuckVfxShape::SphereBurst);
				EndSpell(0.f);
				Strike(ECrowPose::Worn);
				FinishAttack(Breath(1.1f));
			});
		});
	});
	return true;
}

// ---------------------------------------------------------------- Maelstrom

bool ADuckCrowKing::BeginMaelstrom()
{
	constexpr float Squat = .35f, Climb = .8f, Starts = .45f;
	After(0.f, [this]()
	{
		FaceNow(ArenaCenter);
		Strike(ECrowPose::TakeOff, Squat);
		Cry(TEXT("SFX_BossTelegraph"), .9f);
	});
	After(Squat, [this]()
	{
		Strike(ECrowPose::Fly);
		Cry(TEXT("SFX_GaleCast"), .8f);
		Glide(*this, FVector(ArenaCenter.X, ArenaCenter.Y, FloorZ() + 340.), Climb, ECrowGlide::Air);
	});
	After(Starts, [this]()
	{
		const ADuckPlayerCharacter* Target = GetFocusTarget();
		const FVector Middle(ArenaCenter.X, ArenaCenter.Y, FloorZ());
		const FVector To = Target ? Target->GetActorLocation() - Middle : FVector::ForwardVector;
		Conjure(EDuckCrowSpell::Storm, Middle, [&](ADuckCrowSpell& It)
		{
			It.Hand = FMath::RandBool() ? 1.f : -1.f;
			// His prey begins in the middle of a gap.
			const double Own = FMath::Atan2(To.Y, To.X) + UE_PI / ADuckCrowSpell::Arms;
			It.SawAngle = float(FMath::Atan2(To.Y, To.X) + UE_PI * .5);
			It.Orbit = float(FMath::Clamp(To.Size2D(), 480., 1900.));
			It.Angle = float(Own) + It.Hand * float(FMath::Max(0., To.Size2D() - ADuckCrowSpell::StormEye)) * .00028f;
		});
		Cry(TEXT("SFX_DuckQuack"), .42f, 1.3f);
	});
	After(Starts + .5f, [this]()
	{
		// His own blade is one of the three.
		SetArmed(false);
		Cry(TEXT("SFX_ScytheThrow"), .6f, 1.2f);
	});
	After(Squat + Climb + .05f, [this]() { Aim(); Strike(ECrowPose::Conduct); });
	for (float Gust : {ADuckCrowSpell::StormRise, 3.f, 6.1f, 7.5f}) After(Starts + Gust, [this]() { Cry(TEXT("SFX_GaleCast"), .6f, .9f); });
	After(Starts + ADuckCrowSpell::TurnSign, [this]()
	{
		// Both wings against the wind: everything stands still, then it comes the other way.
		Aim();
		Strike(ECrowPose::Clap, ADuckCrowSpell::TurnBack - ADuckCrowSpell::TurnSign);
		Cry(TEXT("SFX_TenguScreech"), .6f, 1.2f);
		MulticastSpawnVfx(FVector(ArenaCenter.X, ArenaCenter.Y, FloorZ() + 30.), GetSpellColor(), 100.f, 1500.f, .8f, EDuckVfxShape::ShockwaveRing);
	});
	After(Starts + ADuckCrowSpell::TurnBack + .5f, [this]() { Strike(ECrowPose::Conduct); });
	After(Starts + ADuckCrowSpell::StormSeconds, [this]()
	{
		// The crows leave him, and he drops like a stone.
		SetArmed(true);
		EndSpell(.35f);
		FVector Floor;
		if (!FindRoom(FVector(ArenaCenter.X, ArenaCenter.Y, FloorZ()), Floor)) Floor = FVector(ArenaCenter.X, ArenaCenter.Y, FloorZ());
		Glide(*this, Floor, .4f, ECrowGlide::Air);
		Strike(ECrowPose::Tumble);
		Cry(TEXT("SFX_DuckQuack"), .7f);
	});
	After(Starts + ADuckCrowSpell::StormSeconds + .43f, [this]()
	{
		Land();
		Cry(TEXT("SFX_StoneSlam"), 1.3f, .9f);
		MulticastSpawnVfx(Feet() + FVector(0., 0., 20.), GetSpellColor(), 60.f, 300.f, .35f, EDuckVfxShape::ShockwaveRing);
		FinishAttack(Breath(2.3f));
	});
	return true;
}

// ---------------------------------------------------------------- Nightfall

bool ADuckCrowKing::BeginNightfall()
{
	constexpr float Fold = .5f;
	After(0.f, [this]()
	{
		Aim();
		Strike(ECrowPose::Vanish, Fold);
		Cry(TEXT("SFX_ShadowCast"), .6f);
	});
	After(.1f, [this]()
	{
		NightPrey = GetFocusTarget();
		Conjure(EDuckCrowSpell::Night, Feet(), [](ADuckCrowSpell& It) { It.Grown = -1.f; });
	});
	After(Fold, [this]() { Ascend(); });
	float End = Fold + .2f;
	End = Crash(End, 1.1f, .7f, false);
	End = Crash(End + .5f, .8f, .62f, false);
	End = Crash(End + .5f, .65f, .57f, false);
	End = Crash(End + .5f, .55f, .55f, true);
	After(End + .05f, [this]()
	{
		// The blade is in the floor up to its barbs. He tears at it.
		EndSpell(.5f);
		Strike(ECrowPose::Stuck);
		FinishAttack(Breath(2.4f));
	});
	return true;
}

/** Up and out of sight */
void ADuckCrowKing::Ascend()
{
	Cry(TEXT("SFX_TenguDive"), 1.4f, .8f);
	MulticastSpawnVfx(Feet() + FVector(0., 0., 20.), GetSpellColor(), 60.f, 420.f, .35f, EDuckVfxShape::ShockwaveRing);
	Glide(*this, Feet() + FVector(0., 0., 1900.), .3f, ECrowGlide::Air);
	After(GetAttackTime() + .28f, [this]() { Body->SetGone(true); });
}

/** His shadow finds a hero, grows, holds still, and he falls out of the dark onto it. */
float ADuckCrowKing::Crash(float At, float Hunt, float Notice, bool bLast)
{
	constexpr float Fall = .2f;
	After(At, [=, this]()
	{
		if (!Spell.IsValid()) return;
		// Another hero each time, if there is one
		const TArray<ADuckPlayerCharacter*> Heroes = LivingPlayers();
		if (Heroes.IsEmpty()) return;
		const int32 Was = Heroes.IndexOfByKey(NightPrey.Get());
		NightPrey = Heroes[(Was + 1) % Heroes.Num()];
		Spell->Spot = NightPrey->GetCharacterMovement()->GetActorFeetLocation() + -NightPrey->GetVelocity().GetSafeNormal2D(1., -GetActorForwardVector()) * 420.;
		Spell->Grown = 0.f;
		NightHunt = Hunt;
		Spell->ForceNetUpdate();
		MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack"), Spell->Spot, .9f, .55f);
	});
	After(At + Hunt, [=, this]()
	{
		if (!Spell.IsValid()) return;
		NightHunt = 0.f;
		FVector Floor;
		if (!FindRoom(Spell->Spot, Floor)) Floor = Spell->Spot;
		Spell->Spot = Floor;
		Spell->Grown = 1.f;
		Spell->ForceNetUpdate();
		SwoopEnd = Floor;
		WarnFan(Floor, FVector::ForwardVector, ADuckCrowSpell::ShadowRadius, 180.f, Notice);
		MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_TenguScreech.SFX_TenguScreech"), Floor, 1.f, .7f);
	});
	After(At + Hunt + Notice - Fall, [this]()
	{
		SetActorLocation(SwoopEnd + FVector(0., 0., UDuckCrowBody::HalfHeight + 1500.), false, nullptr, ETeleportType::TeleportPhysics);
		if (NightPrey.IsValid()) FaceNow(NightPrey->GetActorLocation());
		Strike(ECrowPose::Chop, Fall);
		Body->SetGone(false);
		Glide(*this, SwoopEnd, Fall, ECrowGlide::Air);
		Cry(TEXT("SFX_TenguDive"), .8f);
	});
	After(At + Hunt + Notice, [=, this]()
	{
		if (Spell.IsValid()) { Spell->Grown = -1.f; Spell->ForceNetUpdate(); }
		Glides.Reset();
		SetActorLocation(SwoopEnd + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.), false, nullptr, ETeleportType::TeleportPhysics);
		Land();
		Cry(TEXT("SFX_StoneSlam"), .8f, 1.3f);
		MulticastSpawnVfx(SwoopEnd + FVector(0., 0., 20.), GetSpellColor(), 80.f, 520.f, .4f, EDuckVfxShape::ImpactWave);
		HitFan(SwoopEnd, GetActorForwardVector(), ADuckCrowSpell::ShadowRadius, 180.f, 260.f, .9f, 700.f);
		if (IsDead()) return;
		// One crash is one blow: the wave spares whoever he has just landed on.
		for (ADuckPlayerCharacter* Player : LivingPlayers())
			if (FVector::Dist2D(Player->GetActorLocation(), SwoopEnd) < ADuckCrowSpell::ShadowRadius + 25.) Player->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Invulnerable, .5f, 1.f);
		// From under his feet, so that whoever has just leapt out of the ring sees it come
		Shockwave(SwoopEnd, 40.f, bLast ? 1900.f : 1500.f, 1000.f, .5f, .08f);
	});
	if (!bLast)
	{
		After(At + Hunt + Notice + .22f, [this]() { Strike(ECrowPose::Vanish, .26f); });
		After(At + Hunt + Notice + .48f, [this]() { Ascend(); });
	}
	return At + Hunt + Notice;
}

void ADuckCrowKing::TickBlade(float DeltaTime)
{
	if (!Spell.IsValid()) return;
	if (Spell->Kind == EDuckCrowSpell::Web) for (int32 I = 0; I < WebFeathers.Num(); ++I)
	{
		if (Spell->Broken & 1 << I || (WebFeathers[I].IsValid() && WebFeathers[I]->IsStanding())) continue;
		Spell->Broken |= 1 << I;
		Spell->ForceNetUpdate();
	}
	if (Spell->Kind == EDuckCrowSpell::Night)
	{
		if (NightHunt > 0.f && NightPrey.IsValid() && !NightPrey->IsDead())
		{
			// Quick when it is far, and always a little behind whoever keeps running
			const FVector Prey = NightPrey->GetCharacterMovement()->GetActorFeetLocation();
			FVector Next = FMath::VInterpTo(FVector(Spell->Spot), Prey, DeltaTime, 4.2f), Floor;
			if (FindFloor(Next, Floor)) Next = Floor;
			Spell->Spot = Next;
			Spell->Grown = FMath::Min(.95f, Spell->Grown + DeltaTime / NightHunt);
		}
		return;
	}
	if (Spell->Kind == EDuckCrowSpell::Storm)
	{
		// The scythes creep to the circle on which the nearest hero runs.
		double Nearest = 1.e9;
		for (const ADuckPlayerCharacter* Player : LivingPlayers()) Nearest = FMath::Min(Nearest, FVector::Dist2D(Player->GetActorLocation(), Spell->GetActorLocation()));
		if (Nearest < 1.e8) Spell->Orbit = FMath::FInterpConstantTo(Spell->Orbit, float(FMath::Clamp(Nearest, 480., 1900.)), DeltaTime, ADuckCrowSpell::SawCreep);
	}
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const float Damage = Spell->Touch(*Player);
		if (Damage > 0.f)
		{
			// Away from the blow, never into the next one
			FVector Push = (Player->GetActorLocation() - Spell->GetActorLocation()).GetSafeNormal2D() * (Spell->Kind == EDuckCrowSpell::Web ? 0. : 330.);
			if (Spell->Kind == EDuckCrowSpell::Scythe) Push = (Player->GetActorLocation() - Spell->GetBlade(Spell->GetAge())).GetSafeNormal2D() * 450.;
			Hurt(*Player, Damage, Push.IsZero() ? Push : Push + FVector(0., 0., 220.));
		}
		if (IsDead() || !Spell.IsValid()) return;
	}
}

void ADuckCrowKing::ClearBlade()
{
	EndSpell(0.f);
	SetArmed(true);
	WebFeathers.Reset();
	NightPrey.Reset();
	NightHunt = 0.f;
}

// ---------------------------------------------------------------- Three cuts

/** Falls apart into crows and is himself again at another side of his target, blade drawn. Where the ring lights up, there he comes. */
float ADuckCrowKing::Scatter(float At)
{
	constexpr float Fold = .2f, Travel = .4f;
	After(At, [this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::Gather, Fold);
		Cry(TEXT("SFX_PhantomStep"), 1.1f);
	});
	After(At + Fold, [this]()
	{
		const ADuckPlayerCharacter* Target = GetFocusTarget();
		if (!Target) return;
		const FVector Prey = Lead(*Target, .15f), Away = (Feet() - Prey).GetSafeNormal2D(UE_SMALL_NUMBER, -GetActorForwardVector());
		const double Side = FMath::RandBool() ? 1. : -1.;
		for (const double Turn : {115. * Side, -115. * Side, 165., 70. * Side, -70. * Side})
		{
			FVector Floor;
			if (!FindRoom(Prey + Away.RotateAngleAxis(Turn, FVector::UpVector) * 340., Floor) || FVector::Dist2D(Floor, Prey) < 230. || FVector::Dist2D(Floor, Prey) > 430.) continue;
			WayOut = Floor;
			const FVector From = GetActorLocation(), To = Floor + FVector(0., 0., UDuckCrowBody::HalfHeight);
			Body->SetGone(true);
			Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Stream, From, {To}, float(FMath::Max(200., FVector::Dist(From, To))) / Travel));
			MulticastSpawnVfx(From, GetSpellColor(), 60.f, 240.f, .25f, EDuckVfxShape::SphereBurst);
			MulticastSpawnVfx(Floor + FVector(0., 0., 10.), GetSpellColor(), 240.f, 60.f, Travel, EDuckVfxShape::ShockwaveRing);
			WarnFan(Floor, FVector::ForwardVector, 120.f, 180.f, Travel);
			return;
		}
	});
	After(At + Fold + Travel, [this]()
	{
		if (!Body->IsGone()) return;
		Blink(WayOut);
		Body->SetGone(false);
		Aim();
		MulticastSpawnVfx(GetActorLocation(), GetSpellColor(), 60.f, 280.f, .25f, EDuckVfxShape::SphereBurst);
	});
	return At + Fold + Travel + .02f;
}

/** Three cuts, never twice in the same rhythm: he walks into one and falls out of the air into the next. */
float ADuckCrowKing::CutDance()
{
	float End = 0.f;
	// Quicker while he is fresh, and the feathers that stand around join in.
	const float Q = BossPhase <= 2 ? .88f : 1.f;
	auto Join = [this](float At) { if (BossPhase <= 2) Lash(At, .7f, 2, false); return At; };
	switch (Dance = (Dance + FMath::RandRange(1, 2)) % 3)
	{
	case 0:
		End = Cut(Close(End, 330.), true, .5f * Q, .8f);
		End = Cut(Scatter(End + .14f), false, .5f * Q, .8f);
		return Chop(Join(Close(End + .1f, 290.)), .95f * Q);
	case 1:
		End = Cut(Close(End, 330.), true, .5f * Q, .8f);
		End = Cut(Close(End + .06f, 330.), false, .46f * Q, .8f);
		return Chop(Join(Scatter(End + .3f)), .9f * Q);
	default:
		End = Cut(Scatter(End), true, .52f * Q, .8f);
		End = Cut(Close(End + .3f, 330.), false, .48f * Q, .8f);
		return Chop(Join(Scatter(End + .14f)), .9f * Q);
	}
}
