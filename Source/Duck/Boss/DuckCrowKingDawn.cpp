#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowKingShared.h"
#include "Boss/DuckCrowSun.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"
#include "EngineUtils.h"

/** The last phase: he lives off the light of the egg. The more rays reach him, the quicker, wider and longer his attacks are. */

// ---------------------------------------------------------------- What the light does to him

float ADuckCrowKing::Fervor(float Windup) const
{
	if (BossPhase != 4) return Windup;
	static constexpr float Pace[] = {1.35f, 1.18f, 1.06f, .96f, .86f};
	// What is quick already stays as it is.
	return FMath::Max(FMath::Min(Windup, .54f), Windup * Pace[FMath::Clamp(GetRays(), 0, 4)]);
}

float ADuckCrowKing::FarCut() const { return DuckCrow::CutReach + (BossPhase == 4 ? 14.f * GetRays() : 0.f); }
float ADuckCrowKing::FarChop() const { return DuckCrow::ChopLength + (BossPhase == 4 ? 70.f * GetRays() : 0.f); }

void ADuckCrowKing::ForceRays(int32 Count)
{
	if (!HasAuthority() || !Dawn.IsValid()) return;
	Dawn->Lit = FMath::Clamp(Count, 0, ADuckCrowDawn::MostRays);
	Dawn->ForceNetUpdate();
}

/** Two great ones, then a small one. All great ones come before one comes again. Without light he has only his blade, and begs. */
ECrowAttack ADuckCrowKing::PickSun()
{
	if (GetRays() == 0)
	{
		if (++SinceSmall < 3) return ECrowAttack::None;
		SinceSmall = 0;
		return ECrowAttack::Beg;
	}
	if (SinceSmall >= 2) { SinceSmall = 0; return ECrowAttack::None; }
	if (SunDeck.IsEmpty())
	{
		SunDeck = {ECrowAttack::Sundial, ECrowAttack::Wings, ECrowAttack::Sunfall, ECrowAttack::Sunburst};
		for (int32 I = SunDeck.Num() - 1; I > 0; --I) SunDeck.Swap(I, FMath::RandRange(0, I));
		// It is drawn from the end.
		if (int32(SunDeck.Last()) == LastAttack) SunDeck.Swap(0, SunDeck.Num() - 1);
	}
	++SinceSmall;
	return SunDeck.Pop();
}

// ---------------------------------------------------------------- The attacks

bool ADuckCrowKing::BeginDawn(ECrowAttack Next, ADuckPlayerCharacter& Target)
{
	switch (Next)
	{
	case ECrowAttack::Sundial: BeginSundial(Target); return true;
	case ECrowAttack::Wings: BeginWings(Target); return true;
	case ECrowAttack::Sunfall: BeginSunfall(Target); return true;
	case ECrowAttack::Beg: BeginBeg(); return true;
	default: return false;
	}
}

/** He is the pin of a sundial. Light runs from the cage into his claw and along the floor, and turns round him. */
void ADuckCrowKing::BeginSundial(ADuckPlayerCharacter& Target)
{
	float At = 0.f;
	if (const FVector In = ArenaCenter - Feet(); In.Size2D() > 1700.)
	{
		// From the middle of the hall it reaches everybody.
		After(0.f, [this, In]()
		{
			Strike(ECrowPose::Hop);
			Cry(TEXT("SFX_DashWhoosh"), .8f, .8f);
			Dash(Feet() + In.GetSafeNormal2D() * FMath::Min(In.Size2D() - 500., 1900.), 0.f, 5200.f, 0.f, 0.f);
		});
		At = .42f;
	}
	const int32 Rays = GetRays();
	const float Turns = 205.f + 20.f * Rays;
	const float Rate = 38.f + 4.f * Rays;
	const float Over = ADuckCrowSun::DialWarn + .25f + Turns / Rate;
	After(At, [=, this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::Point, ADuckCrowSun::DialWarn);
		Cry(TEXT("SFX_ShadowCast"), .6f, 1.2f);
		const float Way = FMath::RandBool() ? 1.f : -1.f, Yaw = GetActorRotation().Yaw;
		Scorched.Reset();
		Sun = ADuckCrowSun::Begin(*this, EDuckCrowSun::Dial, Feet(), Yaw - Way * 75.f);
		Sun->Hand = Way;
		Sun->Hands = Rays >= 3 ? 2 : 1;
		Sun->SecondYaw = Yaw + Way * 165.f;
		Sun->Rate = Rate;
		Sun->End = Over;
	});
	After(At + ADuckCrowSun::DialWarn, [this]()
	{
		Cry(TEXT("SFX_GaleCast"), .55f, 1.3f);
		Cry(TEXT("SFX_ObsidianShatter"), .6f);
		MulticastSpawnVfx(Feet() + FVector(0., 0., 30.), DuckCrow::Gold, 80.f, 620.f, .4f, EDuckVfxShape::ShockwaveRing);
	});
	// Whoever only walks round him in reach of his blade has to leave its lane too.
	for (int32 I = 0; I < (Rays >= 2 ? 2 : Rays); ++I)
	{
		const float Beat = At + ADuckCrowSun::DialWarn + 1.25f + 2.15f * I, Windup = Fervor(.8f);
		After(Beat, [this, Windup]()
		{
			if (!Aim()) return;
			Strike(ECrowPose::Chop, Windup);
			WarnLane(Feet(), Feet() + GetActorForwardVector() * 720., 85.f, Windup);
			Cry(TEXT("SFX_DuckQuack"), .5f, .8f);
		});
		After(Beat + Windup, [this]()
		{
			Cry(TEXT("SFX_StoneSlam"), 1.3f, .8f);
			MulticastSpawnVfx(Feet() + GetActorForwardVector() * 380., GetSpellColor(), 50.f, 250.f, .3f, EDuckVfxShape::ShockwaveRing);
			HitLane(Feet(), Feet() + GetActorForwardVector() * 720., 85.f, 190.f, .6f, 200.f);
		});
		After(Beat + Windup + .35f, [this]() { Strike(ECrowPose::Point, .3f); });
	}
	After(At + Over, [=, this]() { Strike(ECrowPose::Worn); FinishAttack(1.7f + .2f * (4 - Rays)); });
}

/** Wings as wide as the hall. Cross under the one that is still up, cross back, and stand where both leave a gap. */
void ADuckCrowKing::BeginWings(ADuckPlayerCharacter& Target)
{
	const int32 Rays = GetRays();
	const float Grow = .4f, First = FMath::Max(1.f, Fervor(1.1f)), Second = FMath::Max(.95f, Fervor(1.05f)), Last = FMath::Max(1.05f, Fervor(1.15f));
	const float A = Grow + First, B = A + Second, C = B + .1f + Last;
	const float Way = FMath::RandBool() ? 1.f : -1.f, Reach = 1350.f + 170.f * Rays, Strip = 190.f - 8.f * Rays;
	After(0.f, [=, this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::Sweep, .8f);
		Cry(TEXT("SFX_GaleCast"), .45f, 1.3f);
		Cry(TEXT("SFX_DuckQuack"), .4f, 1.3f);
		Shut.Reset();
		Sun = ADuckCrowSun::Begin(*this, EDuckCrowSun::Wings, Feet(), GetActorRotation().Yaw);
		Sun->Hand = Way;
		Sun->Reach = Reach;
		Sun->Strip = Strip;
		Sun->Beats = FVector(A, B, C);
		Sun->ShutYaw = GetActorRotation().Yaw;
		Sun->End = C + .45f;
	});
	for (int32 I = 0; I < 2; ++I)
	{
		const float Beat = I ? B : A, Windup = I ? Second : First, Side = I ? -Way : Way;
		auto Half = [=, this](FVector& From, FVector& To)
		{
			const FVector Middle = Feet() + GetActorRightVector() * Side * (Reach * .5 - ADuckCrowSun::WingOver * .5);
			From = Middle - GetActorForwardVector() * ADuckCrowSun::WingBack;
			To = Middle + GetActorForwardVector() * Reach;
			return float(Reach * .5 + ADuckCrowSun::WingOver * .5);
		};
		After(Beat - Windup, [=, this]()
		{
			FVector From, To;
			const float Wide = Half(From, To);
			WarnLane(From, To, Wide, Windup);
			Cry(TEXT("SFX_BossTelegraph"), I ? 1.15f : .95f, .9f);
		});
		After(Beat - .5f, [this, Side]() { Strike(Side > 0.f ? ECrowPose::CutRight : ECrowPose::CutLeft, .5f); });
		After(Beat, [=, this]()
		{
			FVector From, To;
			const float Wide = Half(From, To);
			Cry(TEXT("SFX_StoneSlam"), .7f, 1.2f);
			Cry(TEXT("SFX_GaleCast"), 1.1f);
			MulticastSpawnVfx(Feet() + GetActorRightVector() * Side * Reach * .5 + FVector(0., 0., 30.), DuckCrow::Gold, 200.f, Reach * .8f, .4f, EDuckVfxShape::ShockwaveRing);
			HitLane(From, To, Wide, 260.f, .85f, 300.f);
		});
	}
	After(B + .1f, [=, this]()
	{
		const ADuckPlayerCharacter* Hero = GetFocusTarget();
		if (!Hero || !Sun.IsValid()) return;
		// The gap opens a few steps beside his prey.
		const FVector To = Hero->GetCharacterMovement()->GetActorFeetLocation() - Feet();
		const double Off = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(.5, 330. / FMath::Max(1., To.Size2D()))));
		const FRotator Turn(0., To.Rotation().Yaw + Way * Off, 0.);
		SetActorRotation(Turn);
		Sun->ShutYaw = Turn.Yaw;
		Sun->ForceNetUpdate();
		Strike(ECrowPose::Sweep, Last);
		Cry(TEXT("SFX_DuckQuack"), .5f, 1.2f);
		const FVector Ahead = Turn.Vector(), Side(-Ahead.Y, Ahead.X, 0.);
		const double Wide = (Reach - Strip) * .5;
		for (double S : {-1., 1.})
		{
			const FVector Middle = Feet() + Side * S * (Strip + Wide);
			WarnLane(Middle - Ahead * ADuckCrowSun::WingBack, Middle + Ahead * Reach, Wide, Last);
		}
	});
	After(C - ADuckCrowSun::ShutTime, [this]() { Cry(TEXT("SFX_GaleCast"), .8f, 1.3f); });
	After(C, [this]() { Cry(TEXT("SFX_StoneSlam"), .8f, 1.2f); });
	float End = C + .15f;
	// What was the only safe place is a trap when enough light is left.
	if (Rays >= 3) End = Dart(End, .62f, false) + .2f;
	After(End + .15f, [=, this]() { Strike(ECrowPose::Worn); FinishAttack(1.6f + .2f * (4 - Rays)); });
}

void ADuckCrowKing::DropSun(const FVector& Place)
{
	constexpr float Windup = .95f;
	FVector Floor;
	if (!Sun.IsValid() || !FindFloor(Place, Floor)) return;
	FDuckSunDrop Drop;
	Drop.Place = Floor;
	Drop.At = Sun->GetAge() + Windup;
	Sun->Drops.Add(Drop);
	Sun->ForceNetUpdate();
	WarnFan(Floor, FVector::ForwardVector, ADuckCrowSun::DropRadius, 180.f, Windup);
	After(GetAttackTime() + Windup, [this, Floor]()
	{
		MulticastSpawnVfx(Floor + FVector(0., 0., 30.), GetSpellColor(), 50.f, 260.f, .3f, EDuckVfxShape::SphereBurst);
		MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_RubbleHit.SFX_RubbleHit"), Floor, .8f, .8f);
		HitFan(Floor, FVector::ForwardVector, ADuckCrowSun::DropRadius, 180.f, 200.f, .55f, 0.f);
	});
}

/** He rises and gathers a sun. Drops of it follow the heroes and close the way back. Then he calls their fire home and falls himself. */
void ADuckCrowKing::BeginSunfall(ADuckPlayerCharacter& Target)
{
	constexpr float Squat = .4f, Climb = .55f;
	const int32 Rays = GetRays(), Count = 4 + Rays;
	const float Gap = .46f - .03f * Rays, Windup = FMath::Max(1.2f, Fervor(1.25f)), Wide = 320.f + 12.f * Rays;
	After(0.f, [this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::Ascend, Squat);
		Cry(TEXT("SFX_BossTelegraph"), .8f, 1.1f);
		Scorched.Reset();
		Sun = ADuckCrowSun::Begin(*this, EDuckCrowSun::Fall, Feet(), GetActorRotation().Yaw);
	});
	After(Squat, [this]()
	{
		Cry(TEXT("SFX_GaleCast"), .7f, 1.2f);
		MulticastSpawnVfx(Feet() + FVector(0., 0., 20.), GetSpellColor(), 60.f, 480.f, .4f, EDuckVfxShape::ShockwaveRing);
		// Up and away from his prey, so that they can see him up there
		FVector Spot = Feet() - GetActorForwardVector() * 1000.;
		Spot = ArenaCenter + (Spot - ArenaCenter).GetClampedToMaxSize2D(4300.);
		Glide(*this, FVector(Spot.X, Spot.Y, FloorZ() + 420.), Climb, ECrowGlide::Air);
	});
	const double Spin = FMath::RandBool() ? 1. : -1.;
	for (int32 I = 0; I < Count; ++I) After(Squat + .3f + Gap * I, [=, this]()
	{
		for (const ADuckPlayerCharacter* Hero : LivingPlayers())
		{
			const FVector Foot = Hero->GetCharacterMovement()->GetActorFeetLocation();
			const FVector Out = (Foot - Feet()).GetSafeNormal2D(UE_SMALL_NUMBER, GetActorForwardVector());
			const FVector Round = FVector(-Out.Y, Out.X, 0.) * Spin;
			const FVector Run = Hero->GetVelocity().Size2D() > 150. ? Hero->GetVelocity().GetSafeNormal2D() : Round;
			// A little behind them: it drives them on. Each fourth one waits ahead and makes them turn.
			if (Rays >= 3 && I % 4 == 3) DropSun(Lead(*Hero, .8f) + Run * 60.);
			else DropSun(Foot - Run * 55.);
		}
	});
	const float Fall = Squat + .3f + Gap * Count + .5f;
	After(Fall, [=, this]()
	{
		ADuckPlayerCharacter* Hero = Aim();
		FVector Floor;
		if (!Hero || !Sun.IsValid() || !FindRoom(Lead(*Hero, .2f) - GetActorForwardVector() * 70., Floor)) { FinishAttack(); return; }
		SwoopEnd = Floor;
		Sun->Gathered = Sun->GetAge() + .15f;
		Sun->Comet.Place = Floor;
		Sun->Comet.At = Sun->GetAge() + Windup;
		Sun->ForceNetUpdate();
		WarnFan(Floor, FVector::ForwardVector, Wide, 180.f, Windup);
		WarnFan(Floor, FVector::ForwardVector, 90.f, 180.f, Windup);
		Cry(TEXT("SFX_DuckQuack"), .36f, 1.5f);
	});
	After(Fall + Windup - ADuckCrowSun::CometTime, [this]()
	{
		FaceNow(SwoopEnd);
		Strike(ECrowPose::Dive, .1f);
		Cry(TEXT("SFX_TenguDive"), .7f, 1.3f);
		Glide(*this, SwoopEnd, ADuckCrowSun::CometTime, ECrowGlide::Air);
	});
	After(Fall + Windup, [=, this]()
	{
		Glides.RemoveAll([this](const FGlide& Other) { return Other.Who == this; });
		SetActorLocation(SwoopEnd + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.), false, nullptr, ETeleportType::TeleportPhysics);
		Land();
		Strike(ECrowPose::DiveLand);
		Cry(TEXT("SFX_StoneSlam"), .55f, 1.5f);
		Cry(TEXT("SFX_ObsidianShatter"), .5f, 1.2f);
		MulticastSpawnVfx(Feet() + FVector(0., 0., 30.), DuckCrow::Gold, 150.f, 900.f, .5f, EDuckVfxShape::ImpactWave);
		MulticastSpawnVfx(Feet() + FVector(0., 0., 60.), GetSpellColor(), 120.f, 620.f, .45f, EDuckVfxShape::SphereBurst);
		HitFan(Feet(), FVector::ForwardVector, Wide, 180.f, 220.f, 1.f, 500.f);
		// Out of the middle and a moment late, so that whoever just got away from him can jump it
		if (Rays > 0) Shockwave(Feet(), 180.f, 1300.f + 200.f * Rays, 850.f, .6f, .4f);
		if (Rays >= 3) Shockwave(Feet(), 180.f, 1300.f + 200.f * Rays, 850.f, .6f, 1.3f);
	});
	After(Fall + Windup + .55f, [this]() { Strike(ECrowPose::Worn); });
	// He lies there while his waves run out, and longer the less light he has.
	After(Fall + Windup + 2.f, [=, this]() { FinishAttack(.9f + .25f * (4 - Rays)); });
}

/** The same lanes as before, from the outside in */
float ADuckCrowKing::Recall(float At, double Turn)
{
	constexpr int32 Count = 8;
	constexpr float Length = 1900.f;
	const float Windup = Fervor(.75f);
	auto Each = [this, Turn](TFunctionRef<void(const FVector&)> Work)
	{
		for (int32 I = 0; I < Count; ++I) Work(GetActorForwardVector().RotateAngleAxis(Turn + I * 360. / Count, FVector::UpVector));
	};
	After(At, [=, this]()
	{
		Strike(ECrowPose::Summon, Windup);
		Cry(TEXT("SFX_ScytheThrow"), .6f, .9f);
		Each([&](const FVector& Way) { WarnLane(Feet() + Way * Length, Feet() + Way * 130., 50.f, Windup); });
	});
	After(At + Windup, [=, this]()
	{
		const FVector Chest = Feet() + FVector(0., 0., 95.);
		Each([&](const FVector& Way) { Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Darts, Chest + Way * Length, {Chest + Way * 60.}, DuckCrow::DartSpeed)); });
		Cry(TEXT("SFX_ShardFan"), 1.2f);
	});
	return At + Windup + Length / DuckCrow::DartSpeed;
}

/** The last ray is out. He turns his back on them and reaches for the cage. */
void ADuckCrowKing::BeginBeg()
{
	constexpr float Long = 3.f;
	After(0.f, [this]()
	{
		FaceNow(ArenaCenter + ADuckWorldBuilder::GetCagePlace());
		Strike(ECrowPose::Drink);
		Cry(TEXT("SFX_DuckQuack"), .75f, 1.2f);
		BegHealth = AttributeSet->GetHealth();
	});
	for (int32 I = 1; I < 5; ++I) After(.6f * I, [this, I]()
	{
		Cry(TEXT("SFX_ShadowCast"), .8f + .2f * I, .6f);
		MulticastSpawnVfx(GetActorLocation() + FVector(0., 0., 60.), DuckCrow::Gold, 260.f, 60.f, .5f, EDuckVfxShape::SphereBurst);
	});
	After(Long, [this]()
	{
		ForceRays(1);
		Cry(TEXT("SFX_GaleCast"), .5f, 1.2f);
		MulticastSpawnVfx(GetActorLocation(), DuckCrow::Gold, 80.f, 700.f, .5f, EDuckVfxShape::ShockwaveRing);
		FinishAttack();
	});
}

// ---------------------------------------------------------------- What burns

void ADuckCrowKing::TickSun(float DeltaTime)
{
	if (GetCrowAttack() == ECrowAttack::Beg && GetAttackTime() > .05f && BegHealth - AttributeSet->GetHealth() > AttributeSet->GetMaxHealth() * .008f)
	{
		Cry(TEXT("SFX_DuckQuack"), .8f, 1.3f);
		ResetMove(.1f);
		Strike(ECrowPose::Tumble);
		FinishAttack(1.9f);
		return;
	}
	ADuckCrowSun* Light = Sun.Get();
	if (!Light) return;
	const float Age = Light->GetAge();
	const double Now = GetWorld()->GetTimeSeconds();
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const FVector Foot = Player->GetCharacterMovement()->GetActorFeetLocation();
		const FVector To = Foot - Light->GetActorLocation();
		const double* Last = Scorched.Find(Player);
		const double Since = Last ? Now - *Last : 1.e6;
		if (Light->Kind == EDuckCrowSun::Dial && Age > ADuckCrowSun::DialWarn && Age < Light->End && Since > 1. && To.Z < 260.)
		{
			for (int32 I = 0; I < Light->Hands; ++I)
			{
				bool bTouched = false;
				for (float Part : {0.f, .5f})
				{
					const FVector Ahead = FRotator(0., Light->GetHandYaw(I, Age - DeltaTime * Part), 0.).Vector();
					const double Along = FVector::DotProduct(To, Ahead), Off = FVector::DotProduct(To, FVector(-Ahead.Y, Ahead.X, 0.));
					bTouched |= Along > ADuckCrowSun::DialCore && Along < ADuckCrowSun::DialLength && FMath::Abs(Off) < ADuckCrowSun::DialHalf + 20.;
				}
				if (!bTouched || !HasSight(Light->GetActorLocation() + FVector(0., 0., 130.), *Player)) continue;
				Scorched.Add(Player, Now);
				Hurt(*Player, .75f);
				break;
			}
		}
		else if (Light->Kind == EDuckCrowSun::Wings && Age < Light->Beats.Z + .05f && !Shut.Contains(Player))
		{
			const float Wall = Light->GetWall(Age);
			if (Wall < 0.f) continue;
			const FVector Ahead = FRotator(0., Light->ShutYaw, 0.).Vector();
			const double Along = FVector::DotProduct(To, Ahead), Off = FVector::DotProduct(To, FVector(-Ahead.Y, Ahead.X, 0.));
			if (Along < -ADuckCrowSun::WingBack || Along > Light->Reach || FMath::Abs(Off) > Light->Reach || FMath::Abs(Off) < Wall - 15. || To.Z > 300.) continue;
			Shut.Add(Player);
			Hurt(*Player, .9f, FVector(-Ahead.Y, Ahead.X, 0.) * (Off > 0. ? -350. : 350.) + FVector(0., 0., 230.));
		}
		else if (Light->Kind == EDuckCrowSun::Fall && Since > .55 && To.Z < 90.)
		{
			if (!Light->Drops.ContainsByPredicate([&](const FDuckSunDrop& Drop) { return Light->IsBurning(Drop, Age) && Age > Drop.At + .2f && FVector::Dist2D(Foot, FVector(Drop.Place)) < ADuckCrowSun::BurnRadius; })) continue;
			Scorched.Add(Player, Now);
			Hurt(*Player, .25f);
		}
		if (IsDead() || !Sun.IsValid()) return;
	}
}

void ADuckCrowKing::ClearSun()
{
	if (Sun.IsValid()) Sun->Destroy();
	Sun.Reset();
	Scorched.Reset();
	Shut.Reset();
	if (BossPhase == 4) return;
	SunDeck.Reset();
	SinceSmall = 0;
}
