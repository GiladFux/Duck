#include "Boss/DuckCalderaKing.h"
#include "Boss/DuckBossBlock.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "Enemies/DuckEnemyAIController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"

namespace DuckKingFight
{
	constexpr float PhaseHealth[] = {.66f, .33f};
	constexpr float FistReach = 470.f, FistRadius = 285.f;
	constexpr float BreathReach = 1950.f, BreathAngle = 28.f, BreathSeconds = 1.6f;
}

ADuckCalderaKing::ADuckCalderaKing()
{
	Form = EDuckBossForm::Caldera;
	MakeBody<UDuckKingBody>(UDuckKingBody::Radius, UDuckKingBody::HalfHeight);
}

TConstArrayView<float> ADuckCalderaKing::PhaseStarts() const { return DuckKingFight::PhaseHealth; }

void ADuckCalderaKing::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter)
{
	Super::InitBossForStage(StageIndex, ThreatLevel, InArenaCenter);
	BaseSpeed = AttributeSet->GetMoveSpeed();
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute(), BaseSpeed * .68f);
	Behind = 0.f;
	LastFeet = Feet();
}

void ADuckCalderaKing::Strike(EPose Pose, float Seconds) { Body->Strike(uint8(Pose), Seconds); }

void ADuckCalderaKing::Tire(float Seconds, EPose Pose)
{
	FinishAttack(Seconds);
	Strike(Pose);
	Cry(TEXT("SFX_DuckQuack"), .42f, .7f);
}

bool ADuckCalderaKing::IsFurnaceOpen() const
{
	if (Burning > 0.f) return true;
	const auto Pose = EPose(Body->GetPose());
	return bResting && (Pose == EPose::Worn || Pose == EPose::Stuck || Pose == EPose::ClubStuck || Pose == EPose::Sit);
}

float ADuckCalderaKing::GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const
{
	return Super::GetDamageTakenScale(Attacker, Causer) * (IsFurnaceOpen() ? OpenDamage : 1.f);
}

FString ADuckCalderaKing::GetTell() const
{
	return bResting && IsFurnaceOpen() ? TEXT("FURNACE OPEN  ·  STRIKE") : Super::GetTell();
}

FString ADuckCalderaKing::DescribeAttack() const
{
	using EKing = EDuckKingAttack;
	switch (EKing(Attack))
	{
	case EKing::Fists: return TEXT("FISTS  ·  Step aside twice");
	case EKing::Hammer: return TEXT("BOTH FISTS  ·  Jump the wave");
	case EKing::Clap: return TEXT("APPLAUSE  ·  Get out of his hands");
	case EKing::Cracks: return TEXT("CRACKS  ·  Stand between them, then move over");
	case EKing::Flop: return TEXT("BELLY FLOP  ·  Get out from under him");
	case EKing::Sit: return TEXT("SIT DOWN  ·  Not behind him");
	case EKing::Boulders: return TEXT("BOULDERS  ·  Leave the circles, keep the rocks");
	case EKing::Furnace: return TEXT("FURNACE  ·  Hide behind a boulder or behind him");
	case EKing::Embers: return TEXT("BURNING FISTS  ·  Keep moving");
	case EKing::Slide: return TEXT("BELLY SLIDE  ·  Step aside");
	case EKing::Sweep: return TEXT("SWEEP  ·  Jump twice");
	case EKing::Club: return TEXT("OWN ARM  ·  Step aside, jump the wave");
	case EKing::Bat: return TEXT("BATTING  ·  Three rocks, step aside");
	case EKing::Tantrum: return TEXT("TANTRUM  ·  Jump every wave");
	default: return FString();
	}
}

void ADuckCalderaKing::Quake(const FVector& Center, float InRadius, float Strength)
{
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const double Distance = FVector::Dist2D(Player->GetActorLocation(), Center);
		if (Distance < InRadius) Player->ClientPunchCamera(FVector(0., 0., -1.), Strength * float(1. - .7 * Distance / InRadius), .34f);
	}
}

void ADuckCalderaKing::Crash(const FVector& Place, float Size, float Strength, bool bFire)
{
	Quake(Place, 2600.f, Strength);
	MulticastSpawnVfx(Place + FVector(0., 0., 12.), FLinearColor(.95f, .62f, .38f), Size * .3f, Size, .5f, Size > 420.f ? EDuckVfxShape::ShockwaveRing : EDuckVfxShape::ImpactWave);
	MulticastSpawnNiagara(Place + FVector(0., 0., 20.), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), Size / 60.f);
	if (bFire) MulticastSpawnNiagara(Place + FVector(0., 0., 30.), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), Size / 260.f);
}

int32 ADuckCalderaKing::PickAttack(ADuckPlayerCharacter& Target, double Distance)
{
	using EKing = EDuckKingAttack;
	if (Behind > 1.5f) { Behind = 0.f; return int32(EKing::Sit); }
	struct FChoice { EKing Attack; float Weight; };
	TArray<FChoice, TInlineAllocator<10>> Choices;
	auto Offer = [&](EKing Next, float Weight) { if (Weight > 0.f) Choices.Add({Next, int32(Next) == LastAttack ? Weight * .12f : Weight}); };
	const bool bClose = Distance < 760., bFar = Distance > 1500.;
	if (BossPhase == 1)
	{
		Offer(EKing::Fists, Distance < 1150. ? 2.4f : .3f);
		Offer(EKing::Hammer, bClose ? 1.6f : 0.f);
		Offer(EKing::Clap, bClose ? 1.6f : 0.f);
		Offer(EKing::Cracks, bClose ? .6f : 1.7f);
		Offer(EKing::Flop, bClose ? .5f : 2.2f);
	}
	else if (BossPhase == 2)
	{
		const int32 Rocks = ADuckBossBlock::Of(*this, EDuckBossBlock::Boulder).Num();
		Offer(EKing::Boulders, Rocks > 2 ? .2f : bClose ? .8f : 2.2f);
		// He likes it best when there is something to hide behind.
		Offer(EKing::Furnace, LastAttack == int32(EKing::Furnace) ? 0.f : Rocks ? 2.4f : .3f);
		Offer(EKing::Embers, Distance < 1200. ? 2.2f : 0.f);
		Offer(EKing::Slide, bClose ? .3f : 2.f);
		Offer(EKing::Hammer, bClose ? 1.3f : 0.f);
		Offer(EKing::Flop, bFar ? 1.4f : .3f);
	}
	else
	{
		Offer(EKing::Sweep, Distance < 850. ? 2.6f : 0.f);
		Offer(EKing::Club, Distance < 1300. ? 2.2f : 0.f);
		Offer(EKing::Bat, bClose ? .3f : 2.4f);
		Offer(EKing::Tantrum, LastAttack == int32(EKing::Tantrum) ? 0.f : 1.6f);
		Offer(EKing::Flop, bFar ? 2.2f : .5f);
		Offer(EKing::Furnace, bClose ? 0.f : .8f);
	}
	float Sum = 0.f;
	for (const FChoice& Choice : Choices) Sum += Choice.Weight;
	float Roll = FMath::FRand() * Sum;
	for (const FChoice& Choice : Choices) if ((Roll -= Choice.Weight) <= 0.f) return int32(Choice.Attack);
	return 0;
}

void ADuckCalderaKing::Punch(float At, float Windup, EPose Pose, bool bBurn)
{
	using namespace DuckKingFight;
	After(At, [this, Windup, Pose]()
	{
		if (Prey.IsValid()) Spot = Lead(*Prey, .3f);
		const FVector Way = (Spot - Feet()).GetSafeNormal2D();
		FaceNow(Spot);
		const double Gap = FVector::Dist2D(Spot, Feet()) - FistReach;
		// One long step while the arm goes up
		if (Gap > 210.) Dash(Feet() + Way * FMath::Min(Gap, 700.), 0.f, FMath::Min(Gap, 700.) / (Windup * .62f), 0.f, 0.f, nullptr, false);
		Spot = Feet() + Way * FMath::Clamp(FVector::Dist2D(Spot, Feet()), 330., double(FistReach) + FMath::Clamp(Gap > 210. ? Gap : 0., 0., 700.));
		FVector Floor;
		if (FindFloor(Spot, Floor)) Spot = Floor;
		Strike(Pose, Windup);
		WarnFan(Spot, GetActorForwardVector(), FistRadius, 180.f, Windup);
		Cry(TEXT("SFX_BoulderHeave"), .65f, 1.1f);
	});
	After(At + Windup, [this, bBurn]()
	{
		HitFan(Spot, GetActorForwardVector(), FistRadius, 180.f, 240.f, 1.1f, 760.f);
		Crash(Spot, 330.f, 11.f, bBurn);
		Cry(TEXT("SFX_StoneSlam"), .62f, 1.3f);
		Cry(TEXT("SFX_RubbleHit"), .7f, .9f);
		if (bBurn) SpawnBossHazard(Spot, 210.f, .55f, 3.2f, .3f, EDuckHazardVisualStyle::BlazingMagmaPool, DuckTags::Damage_Fire);
	});
}

void ADuckCalderaKing::Crack(float At, float Windup, TArray<float> Angles)
{
	struct FGap { FVector From, To; };
	TSharedRef<TArray<FGap>> Gaps = MakeShared<TArray<FGap>>();
	After(At, [this, Windup, Angles, Gaps]()
	{
		for (const float Angle : Angles)
		{
			const FVector Way = GetActorForwardVector().RotateAngleAxis(Angle, FVector::UpVector);
			Gaps->Add({Feet() + Way * 360., Feet() + Way * 2900.});
			WarnLane(Gaps->Last().From, Gaps->Last().To, 78.f, Windup);
		}
	});
	After(At + Windup, [this, Gaps]()
	{
		for (const FGap& Gap : *Gaps)
		{
			HitLane(Gap.From, Gap.To, 78.f, 230.f, .95f, 420.f);
			if (IsDead()) return;
			ADuckBossBlock::Spout(*this, Gap.From, (Gap.To - Gap.From).Rotation().Yaw);
		}
		Quake(Feet(), 3600.f, 8.f);
		Cry(TEXT("SFX_BorerErupt"), .7f, 1.3f);
		Cry(TEXT("SFX_MagmaSplash"), .7f);
	});
}

bool ADuckCalderaKing::IsFreeForBoulder(const FVector& Floor) const
{
	if (FVector::Dist2D(Floor, Feet()) < 520.) return false;
	for (const ADuckBossBlock* Rock : ADuckBossBlock::Of(*this, EDuckBossBlock::Boulder)) if (Rock->IsStanding() && FVector::Dist2D(Floor, Rock->GetActorLocation()) < 430.) return false;
	return !GetWorld()->OverlapAnyTestByObjectType(Floor + FVector(0., 0., 130.), FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(FVector(200., 200., 80.)));
}

bool ADuckCalderaKing::BeginAttack(int32 Next, ADuckPlayerCharacter& Target)
{
	using namespace DuckKingFight;
	using EKing = EDuckKingAttack;
	Prey = &Target;
	Turning = 0.f;
	const FVector There = Target.GetActorLocation();
	switch (EKing(Next))
	{
	case EKing::Fists:
		Punch(0.f, 1.f, EPose::FistR, false);
		Punch(1.35f, .78f, EPose::FistL, false);
		// The second one went in too deep.
		After(2.5f, [this]() { Tire(2.5f, EPose::Stuck); });
		return true;
	case EKing::Embers:
		Punch(0.f, .85f, EPose::FistL, true);
		Punch(1.1f, .62f, EPose::FistR, true);
		Punch(1.98f, .62f, EPose::FistL, true);
		After(2.95f, [this]() { Tire(2.3f, EPose::Stuck); });
		return true;
	case EKing::Hammer:
	{
		FaceNow(There);
		const FVector Point = Feet() + GetActorForwardVector() * 430.;
		Strike(EPose::Hammer, 1.25f);
		WarnFan(Point, GetActorForwardVector(), 440.f, 180.f, 1.25f);
		Cry(TEXT("SFX_BoulderHeave"), .5f, 1.2f);
		After(1.25f, [this, Point]()
		{
			HitFan(Point, GetActorForwardVector(), 440.f, 180.f, 260.f, 1.45f, 820.f);
			Shockwave(Point, 60.f, 2400.f, 1150.f, .8f);
			Crash(Point, 560.f, 17.f, BossPhase > 1);
			Cry(TEXT("SFX_StoneSlam"), .45f, 1.5f);
			Cry(TEXT("SFX_RubbleHit"), .55f, 1.2f);
		});
		After(2.05f, [this]() { Tire(2.f); });
		return true;
	}
	case EKing::Clap:
		for (int32 I = 0; I < 2; ++I)
		{
			const float At = I * 1.2f, Windup = I ? .68f : .9f;
			After(At, [this, Windup]()
			{
				if (Prey.IsValid()) FaceNow(Prey->GetActorLocation());
				Strike(EPose::Clap, Windup);
				WarnFan(Feet(), GetActorForwardVector(), 720.f, 46.f, Windup);
				Cry(TEXT("SFX_AttackSwing"), .5f);
			});
			After(At + Windup, [this]()
			{
				HitFan(Feet(), GetActorForwardVector(), 720.f, 46.f, 420.f, 1.f, 980.f);
				Crash(Feet() + GetActorForwardVector() * 480., 360.f, 10.f);
				Cry(TEXT("SFX_ThunderToad_Attack"), .6f, 1.2f);
			});
		}
		After(2.55f, [this]() { Tire(1.9f); });
		return true;
	case EKing::Cracks:
		FaceNow(There);
		Strike(EPose::Dig, 1.05f);
		Cry(TEXT("SFX_BorerDig"), .6f, 1.2f);
		Crack(0.f, 1.05f, {-26.f, 0.f, 26.f});
		Crack(1.15f, .8f, {-39.f, -13.f, 13.f, 39.f});
		After(2.75f, [this]() { BossPhase > 1 ? FinishAttack() : Tire(1.7f); });
		return true;
	case EKing::Flop:
		FaceNow(There);
		Strike(EPose::Crouch, .6f);
		Cry(TEXT("SFX_ChargerSnort"), .5f, 1.2f);
		Turning = .6f;
		After(.6f, [this]()
		{
			constexpr float Air = 1.1f;
			FVector Floor;
			if (!Prey.IsValid() || !FindRoom(Lead(*Prey, .35f), Floor)) { Tire(1.f); return; }
			Spot = Floor;
			WarnFan(Spot, FVector::ForwardVector, 480.f, 180.f, Air);
			Crash(Feet(), 380.f, 7.f);
			Strike(EPose::Fly, Air);
			Cry(TEXT("SFX_SentinelLeap"), .5f, 1.3f);
			Cry(TEXT("SFX_DuckQuack"), .5f, 1.3f);
			Leap(Spot, Air, 620.f, [this]()
			{
				Strike(EPose::Flop);
				for (ADuckPlayerCharacter* P : LivingPlayers()) UE_LOG(LogTemp, Display, TEXT("FLOPDEBUG feet %s hero %s sight %d safe %d"), *Feet().ToString(), *P->GetCharacterMovement()->GetActorFeetLocation().ToString(), HasSight(Feet() + FVector(0., 0., 90.), *P), P->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
				HitFan(Feet(), FVector::ForwardVector, 480.f, 180.f, 300.f, 1.4f, 900.f);
				Shockwave(Feet(), 60.f, 1900.f, 1100.f, .7f, .12f);
				Crash(Feet(), 620.f, 20.f, BossPhase > 1);
				Cry(TEXT("SFX_StoneSlam"), .4f, 1.6f);
				Cry(TEXT("SFX_PounceLand"), .5f, 1.3f);
				After(GetAttackTime() + .2f, [this]() { FinishAttack(1.5f); });
			});
		});
		return true;
	case EKing::Sit:
	{
		const FVector Point = Feet() - GetActorForwardVector() * 240.;
		Strike(EPose::Sit, .85f);
		WarnFan(Point, -GetActorForwardVector(), 450.f, 180.f, .85f);
		Cry(TEXT("SFX_DuckQuack"), .55f, 1.2f);
		After(.85f, [this, Point]()
		{
			HitFan(Point, -GetActorForwardVector(), 450.f, 180.f, 260.f, 1.2f, 860.f);
			Crash(Point, 480.f, 14.f);
			Cry(TEXT("SFX_StoneSlam"), .5f, 1.4f);
		});
		After(1.1f, [this]() { FinishAttack(1.5f); });
		return true;
	}
	case EKing::Boulders:
		for (int32 I = 0; I < 3; ++I)
		{
			const float At = I * 1.35f, Windup = I ? .8f : 1.f;
			After(At, [this, Windup]() { Turning = Windup; Strike(EPose::Heave, Windup); Cry(TEXT("SFX_BoulderHeave"), .6f, 1.1f); });
			After(At + Windup, [this]()
			{
				constexpr float Air = 1.05f;
				FVector Floor;
				if (!Prey.IsValid() || !FindFloor(Lead(*Prey, .5f), Floor)) return;
				WarnFan(Floor, FVector::ForwardVector, 300.f, 180.f, Air);
				Cry(TEXT("SFX_BoulderThrow"), .6f, 1.2f);
				ADuckBossBlock* Rock = ADuckBossBlock::Throw(*this, EDuckBossBlock::Boulder, Cast<UDuckKingBody>(Body)->GetStonePlace(), Floor, Air, 420.f, 16.f, nullptr);
				const TWeakObjectPtr<ADuckBossBlock> Weak = Rock;
				Rock->OnLanded([this, Floor, Weak]()
				{
					HitFan(Floor, FVector::ForwardVector, 300.f, 180.f, 260.f, 1.1f, 760.f);
					Crash(Floor, 360.f, 10.f, true);
					Cry(TEXT("SFX_StoneSlam"), .7f, 1.2f);
					if (!Weak.IsValid()) return;
					const auto Rocks = ADuckBossBlock::Of(*this, EDuckBossBlock::Boulder);
					if (!IsFreeForBoulder(Floor)) { Weak->Shatter(); return; }
					if (Rocks.Num() > MaxBoulders) Rocks[0]->Shatter();
				});
			});
		}
		After(4.f, [this]() { FinishAttack(); });
		return true;
	case EKing::Furnace:
	{
		FaceNow(There);
		constexpr float Windup = 1.75f;
		Strike(EPose::Furnace, Windup);
		WarnFan(Feet(), GetActorForwardVector(), BreathReach, BreathAngle, Windup);
		Cry(TEXT("SFX_PunchCharge"), .5f, 1.4f);
		After(Windup, [this]()
		{
			Burning = BreathSeconds;
			NextBurn = 0.f;
			Breaths = 0;
			Cry(TEXT("SFX_EmberBreath"), .55f, 1.6f);
			Cry(TEXT("SFX_FireBurst"), .6f, 1.3f);
			Quake(Feet(), 3600.f, 9.f);
		});
		After(Windup + BreathSeconds + .1f, [this]()
		{
			// What kept the fire off is burnt to cinders.
			for (ADuckBossBlock* Rock : ADuckBossBlock::Of(*this, EDuckBossBlock::Boulder)) if (Rock->IsStanding()) Rock->Shatter();
			Cry(TEXT("SFX_ObsidianShatter"), .8f);
			Tire(2.6f);
		});
		return true;
	}
	case EKing::Slide:
		FaceNow(There);
		Strike(EPose::Crouch, .45f);
		Cry(TEXT("SFX_ChargerSnort"), .55f, 1.2f);
		Turning = .4f;
		After(.45f, [this]()
		{
			constexpr float Windup = .8f;
			if (!Prey.IsValid()) { FinishAttack(); return; }
			const FVector Goal = Lead(*Prey, .3f);
			FVector Way = (Goal - Feet()).GetSafeNormal2D();
			if (Way.IsNearlyZero()) Way = GetActorForwardVector();
			const double Length = FMath::Min(3200., FVector::Dist2D(Goal, Feet()) + 900.);
			const FVector Start = Feet();
			if (!Dash(Start + Way * Length, Windup, 2500.f, 205.f, 1.35f, [this, Start, Length]()
			{
				Crash(Feet(), 420.f, 9.f, true);
				// Short of where he wanted to go: something harder than his head
				if (FVector::Dist2D(Start, Feet()) < Length - 120.)
				{
					for (ADuckBossBlock* Rock : ADuckBossBlock::Of(*this, EDuckBossBlock::Boulder)) if (FVector::Dist2D(Rock->GetActorLocation(), Feet()) < 620.) Rock->Shatter();
					Quake(Feet(), 3000.f, 15.f);
					Cry(TEXT("SFX_RubbleHit"), .5f, 1.4f);
					Tire(2.9f);
					return;
				}
				Strike(EPose::Flop);
				FinishAttack(1.4f);
			})) { Tire(1.2f); return; }
			After(GetAttackTime() + Windup, [this]() { Strike(EPose::Slide); Cry(TEXT("SFX_ChargerRush"), .5f, 1.4f); Cry(TEXT("SFX_DuckQuack"), .6f, 1.2f); });
		});
		return true;
	case EKing::Sweep:
		for (int32 I = 0; I < 2; ++I)
		{
			const float At = I * 1.3f, Windup = I ? .85f : 1.05f;
			After(At, [this, I, Windup]()
			{
				if (Prey.IsValid()) FaceNow(Prey->GetActorLocation());
				Strike(I ? EPose::SweepL : EPose::SweepR, Windup);
				WarnFan(Feet(), GetActorForwardVector(), 860.f, 118.f, Windup);
				Cry(TEXT("SFX_BoulderHeave"), .7f);
			});
			After(At + Windup, [this]()
			{
				// Low enough to jump over, and a boulder is higher
				HitFan(Feet(), GetActorForwardVector(), 860.f, 118.f, 95.f, 1.2f, 950.f);
				MulticastSpawnSlashArc(Feet() + FVector(0., 0., 80.), GetActorRotation(), FLinearColor(1.f, .4f, .08f), 860.f, .3f, false);
				Quake(Feet(), 1800.f, 8.f);
				Cry(TEXT("SFX_AttackSwing"), .45f, 1.5f);
			});
		}
		After(2.75f, [this]() { Tire(2.f); });
		return true;
	case EKing::Club:
	{
		constexpr float Windup = 1.1f;
		FaceNow(There);
		Strike(EPose::Club, Windup);
		const FVector From = Feet() + GetActorForwardVector() * 200., To = Feet() + GetActorForwardVector() * 1120.;
		WarnLane(From, To, 165.f, Windup);
		Cry(TEXT("SFX_BoulderHeave"), .5f, 1.2f);
		After(Windup, [this, From, To]()
		{
			HitLane(From, To, 165.f, 300.f, 1.5f, 800.f);
			const FVector Tip = FMath::Lerp(From, To, .75);
			Shockwave(Tip, 60.f, 2100.f, 1150.f, .8f, .1f);
			Crash(Tip, 560.f, 18.f, true);
			Cry(TEXT("SFX_StoneSlam"), .42f, 1.6f);
			Cry(TEXT("SFX_RubbleHit"), .5f, 1.2f);
		});
		After(Windup + .45f, [this]() { Tire(2.7f, EPose::ClubStuck); });
		return true;
	}
	case EKing::Bat:
		for (int32 I = 0; I < 3; ++I)
		{
			const float At = I * 1.15f, Windup = .8f;
			After(At, [this, Windup]()
			{
				if (Prey.IsValid()) Spot = Lead(*Prey, .35f);
				FaceNow(Spot);
				Strike(EPose::Bat, Windup);
				const FVector Way = GetActorForwardVector();
				Spot = Feet() + Way * FMath::Clamp(FVector::Dist2D(Spot, Feet()) + 500., 1200., 3000.);
				WarnLane(Feet() + Way * 300., Spot, 130.f, Windup);
				Cry(TEXT("SFX_BoulderHeave"), .9f);
			});
			After(At + Windup, [this]()
			{
				const FVector Way = GetActorForwardVector(), From = Feet() + Way * 300.;
				HitLane(From, Spot, 130.f, 260.f, 1.05f, 620.f);
				FVector Floor;
				const FVector End = FindFloor(Spot, Floor) ? Floor : Spot;
				ADuckBossBlock* Rock = ADuckBossBlock::Throw(*this, EDuckBossBlock::Boulder, From + FVector(260., 0., 210.).RotateAngleAxis(GetActorRotation().Yaw, FVector::UpVector), End, .3f, 30.f, 0.f, nullptr);
				const TWeakObjectPtr<ADuckBossBlock> Weak = Rock;
				Rock->OnLanded([this, Weak, End]() { Crash(End, 300.f, 6.f, true); Cry(TEXT("SFX_ObsidianShatter"), .7f, .9f); if (Weak.IsValid()) Weak->Shatter(); });
				Quake(Feet(), 1500.f, 6.f);
				Cry(TEXT("SFX_PunchHit"), .5f, 1.5f);
			});
		}
		After(3.5f, [this]() { Tire(1.8f); });
		return true;
	case EKing::Tantrum:
	{
		float At = 0.f;
		Cry(TEXT("SFX_DuckQuack"), .7f, 1.4f);
		for (const float Beat : {1.05f, .95f, .9f, .86f, .82f})
		{
			After(At, [this, Beat]()
			{
				Strike(EPose::Stamp, Beat);
				WarnFan(Feet(), GetActorForwardVector(), 400.f, 180.f, Beat);
				Cry(TEXT("SFX_DuckQuack"), FMath::FRandRange(.55f, .85f), .9f);
			});
			At += Beat;
			After(At, [this]()
			{
				HitFan(Feet(), GetActorForwardVector(), 400.f, 180.f, 220.f, .9f, 820.f);
				Shockwave(Feet(), 400.f, 2600.f, 1200.f, .7f);
				Crash(Feet(), 440.f, 12.f);
				Cry(TEXT("SFX_StoneSlam"), .5f, 1.4f);
			});
		}
		After(At + .35f, [this]() { Tire(3.3f); });
		return true;
	}
	default: return false;
	}
}

// ---------------------------------------------------------------- Between attacks

void ADuckCalderaKing::TickKind(float DeltaTime)
{
	using namespace DuckKingFight;
	if (Turning > 0.f)
	{
		Turning -= DeltaTime;
		if (Prey.IsValid()) Face(Prey->GetActorLocation(), DeltaTime, 6.f);
	}

	if (Burning > 0.f)
	{
		Burning -= DeltaTime;
		NextBurn -= DeltaTime;
		if (NextBurn <= 0.f)
		{
			NextBurn = .1f;
			// A hit every half second for whoever stays in it
			if (Breaths++ % 5 == 0) HitFan(Feet(), GetActorForwardVector(), BreathReach, BreathAngle, 620.f, .6f, 0.f);
			if (IsDead()) return;
		}
	}

	bool bBehind = false;
	if (!bResting) for (const ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const FVector To = Player->GetActorLocation() - GetActorLocation();
		bBehind |= To.Size2D() < 660. && FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()) < -.1;
	}
	Behind = bBehind ? Behind + DeltaTime : FMath::Max(0.f, Behind - DeltaTime);

	// Nothing stands in the way of a mountain, and the ground knows when he walks.
	for (ADuckBossBlock* Rock : ADuckBossBlock::Of(*this, EDuckBossBlock::Boulder))
	{
		if (!Rock->IsStanding() || IsMoving() || FVector::Dist2D(Rock->GetActorLocation(), Feet()) > UDuckKingBody::Radius + 165.) continue;
		Rock->Shatter();
		Cry(TEXT("SFX_RubbleHit"), .8f);
	}
	const double Gone = FVector::Dist2D(Feet(), LastFeet);
	LastFeet = Feet();
	if (IsMoving() || !GetCharacterMovement()->IsMovingOnGround() || Gone > 300.) return;
	if ((Trodden += Gone) < 260.) return;
	Trodden = 0.;
	Quake(Feet(), 1700.f, 2.2f);
	Cry(TEXT("SFX_StoneSlam"), FMath::FRandRange(.5f, .6f), .45f);
}

void ADuckCalderaKing::Stalk(ADuckPlayerCharacter& Target, float DeltaTime)
{
	// He turns like a mountain. That is how his back is reached.
	Face(Target.GetActorLocation(), DeltaTime, BossPhase == 1 ? 2.2f : 2.8f);
	const FVector To = Target.GetActorLocation() - GetActorLocation();
	if (To.Size2D() < 520.) return;
	FVector Way = To.GetSafeNormal2D();
	if (auto* AI = Cast<ADuckEnemyAIController>(GetController())) Way = AI->GetSteeredDirection(DeltaTime, Target.GetActorLocation(), Way);
	AddMovementInput(Way, 1.f);
}

float ADuckCalderaKing::BeginPhase(int32 Phase)
{
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute(), BaseSpeed * (Phase == 2 ? .84f : 1.f));
	GetCharacterMovement()->StopMovementImmediately();
	if (Prey.IsValid()) FaceNow(Prey->GetActorLocation());
	SetArena(uint8(Phase - 1));
	auto Burst = [this](float Strength)
	{
		// Pushes everyone back, without a wound
		for (ADuckPlayerCharacter* Player : LivingPlayers())
		{
			const FVector Out = Player->GetActorLocation() - GetActorLocation();
			if (Out.Size2D() < 640.) Player->LaunchCharacter(Out.GetSafeNormal2D() * 850. + FVector(0., 0., 320.), true, true);
		}
		Crash(Feet(), 900.f, Strength, true);
		Cry(TEXT("SFX_StoneSlam"), .4f, 1.6f);
	};
	if (Phase == 2)
	{
		Strike(EPose::Roar, .95f);
		for (int32 I = 0; I < 5; ++I) After(.16f + .18f * I, [this]() { Quake(Feet(), 2600.f, 4.f); Cry(TEXT("SFX_PunchHit"), .5f, 1.1f); });
		WarnFan(Feet(), GetActorForwardVector(), 620.f, 180.f, .95f);
		After(.95f, [this, Burst]()
		{
			Burst(20.f);
			Cry(TEXT("SFX_EmberscaleElder_Cry"), .5f, 1.6f);
			Cry(TEXT("SFX_DuckQuack"), .4f, 1.6f);
		});
		return 2.5f;
	}
	Strike(EPose::Tear, 1.5f);
	WarnFan(Feet(), GetActorForwardVector(), 620.f, 180.f, 1.5f);
	for (const float At : {.45f, .9f, 1.2f}) After(At, [this]() { Quake(Feet(), 2600.f, 5.f); Cry(TEXT("SFX_BorerDig"), .6f, 1.2f); });
	After(1.5f, [this, Burst]()
	{
		Burst(22.f);
		Cry(TEXT("SFX_ObsidianShatter"), .5f, 1.6f);
		Cry(TEXT("SFX_DuckQuack"), .35f, 1.7f);
	});
	return 2.8f;
}

void ADuckCalderaKing::ClearKind()
{
	for (ADuckBossBlock* Rock : ADuckBossBlock::Of(*this, EDuckBossBlock::Boulder)) Rock->Shatter();
	for (ADuckBossBlock* Lava : ADuckBossBlock::Of(*this, EDuckBossBlock::Spouts)) Lava->Shatter();
	Turning = Burning = 0.f;
}
