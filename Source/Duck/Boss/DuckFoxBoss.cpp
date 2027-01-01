#include "Boss/DuckFoxBoss.h"
#include "Boss/DuckFoxBody.h"
#include "Boss/DuckFoxMark.h"
#include "Boss/DuckFoxMirage.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Core/DuckGameState.h"
#include "Core/DuckParty.h"
#include "Enemies/DuckEnemyAIController.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckWorldBuilder.h"

using namespace DuckFox;

namespace
{
	const FCollisionObjectQueryParams FoxWalls(ECC_WorldStatic);
	constexpr double ArenaReach = ADuckWorldBuilder::BossFloorRadius - 560.;

	bool IsDodging(const ADuckPlayerCharacter& Player)
	{
		const auto* ASC = Player.GetDuckASC();
		return ASC && (ASC->HasMatchingGameplayTag(DuckTags::State_Dashing) || ASC->HasMatchingGameplayTag(DuckTags::State_Invulnerable));
	}

	FVector FeetOf(const ACharacter& Character)
	{
		return Character.GetCharacterMovement()->GetActorFeetLocation();
	}

	UDuckFoxBody* BodyOf(ADuckEnemyCharacter* Fox)
	{
		return Fox ? Fox->FindComponentByClass<UDuckFoxBody>() : nullptr;
	}
}

ADuckFoxBoss::ADuckFoxBoss()
{
	Form = EDuckBossForm::NineTailedFox;
	Body = UDuckFoxBody::AddTo(*this);
}

void ADuckFoxBoss::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Form();
}

void ADuckFoxBoss::OnRep_Form()
{
	SetActorScale3D(FVector::OneVector);
	SetStylizedColors(FLinearColor(.36f, .07f, .02f), GetSpellColor());
	StylizedRigRoot->SetHiddenInGame(true, true);
}

void ADuckFoxBoss::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && Reason == EEndPlayReason::Destroyed) ClearFight(true);
	Super::EndPlay(Reason);
}

void ADuckFoxBoss::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter)
{
	Super::InitBossForStage(StageIndex, ThreatLevel, InArenaCenter);
	Body->Light(3);
	Timer = 1.4f * RecoveryScale;
}

FGameplayTag ADuckFoxBoss::GetBossElementTag() const { return DuckTags::Damage_Fire; }
FLinearColor ADuckFoxBoss::GetSpellColor() const { return FLinearColor(1.f, .55f, .13f); }

TArray<float> ADuckFoxBoss::GetPhaseMarks() const { return TArray<float>(TrickAt, UE_ARRAY_COUNT(TrickAt)); }

bool ADuckFoxBoss::IsBurrowed() const
{
	return Body->IsGone() || Super::IsBurrowed();
}

void ADuckFoxBoss::ApplyEffectiveMoveSpeed(float BaseMoveSpeed)
{
	// Chills and stuns slow her a little and no more.
	const float Full = AbilitySystemComponent ? AbilitySystemComponent->GetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute()) : BaseMoveSpeed;
	Super::ApplyEffectiveMoveSpeed(FMath::Max(BaseMoveSpeed, Full * .85f));
}

FString ADuckFoxBoss::GetTell() const
{
	switch (Attack)
	{
	case EDuckFoxAttack::EmberDash:    return TEXT("EMBER BLOOM  ·  SLIP BETWEEN FLOWERS");
	case EDuckFoxAttack::ClawCombo:    return Beat < 2 ? TEXT("CLAWS  ·  STEP OUT OF REACH") : TEXT("HEAVY CLAW  ·  WAIT, THEN DODGE");
	case EDuckFoxAttack::Pounce:       return Beat < 2 ? TEXT("POUNCE  ·  LEAVE THE CIRCLE") : TEXT("SHOCKWAVE  ·  JUMP");
	case EDuckFoxAttack::FoxfireFan:   return TEXT("FOXFIRE  ·  DASH TO SHAKE THE WISPS");
	case EDuckFoxAttack::TailSlam:     return TEXT("TAIL SLAM  ·  STAND BETWEEN THE LINES");
	case EDuckFoxAttack::WildfireHunt: return TEXT("WILDFIRE HUNT  ·  STAY INSIDE THE RING");
	case EDuckFoxAttack::Masquerade:   return TEXT("MASQUERADE  ·  ONLY ONE CASTS A SHADOW");
	default:                           return bResting ? TEXT("CATCHING HER BREATH  ·  STRIKE") : FString();
	}
}

void ADuckFoxBoss::Cry(const TCHAR* Sound, float Pitch, float Volume)
{
	MulticastWorldSfx(FName(FString::Printf(TEXT("/Game/Duck/Audio/%s.%s"), Sound, Sound)), GetActorLocation(), Volume, Pitch);
}

// ---------------------------------------------------------------- Damage, phases and death

void ADuckFoxBoss::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	ADuckEnemyCharacter::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);
	if (!HasAuthority() || IsDead()) return;

	if (IsMasked() && Beat > 0 && !Body->IsGone()) bFound = true;
	if (TricksDone >= UE_ARRAY_COUNT(TrickAt)) return;
	// A huge hit stops at the next Masquerade, so none is ever skipped. The trick starts on the next frame.
	const float Floor = FMath::Max(1.f, AttributeSet->GetMaxHealth() * TrickAt[TricksDone]);
	if (AttributeSet->GetHealth() > Floor) return;
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Floor);
	bTrickDue = true;
}

void ADuckFoxBoss::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;
	ClearFight(true);
	bResting = false;
	Attack = EDuckFoxAttack::None;
	Super::HandleEnemyDeath(KillerActor, Causer, KillingDamage);
	Body->Strike(EDuckFoxPose::Death, 1.4f);
	SetLifeSpan(2.4f);
}

void ADuckFoxBoss::ClearFight(bool bEverything)
{
	for (FDash& Dash : Dashes) EndDash(Dash);
	Dashes.Reset();
	for (TActorIterator<ADuckFoxMark> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}
	StageMark.Reset();
	Waves.Reset();
	WispsLeft = 0;
	if (!bEverything) return;

	Wisps.Reset();
	Troupe.Reset();
	for (TActorIterator<ADuckHazardZone> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}
	for (TActorIterator<ADuckProjectile> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}
	for (TActorIterator<ADuckFoxMirage> It(GetWorld()); It; ++It)
	{
		if (It->GetCaster() == this) It->Destroy();
	}
}

void ADuckFoxBoss::ShrugOffStuns()
{
	if (!AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned)) return;
	AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Stunned));
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextFlinch) return;
	NextFlinch = Now + FlinchCooldown;
	Flinch = FlinchDelay;
}

// ---------------------------------------------------------------- Ground

FVector ADuckFoxBoss::Feet() const { return FeetOf(*this); }

bool ADuckFoxBoss::IsFloor(const FVector& Point, FVector& OutFloor) const
{
	return ProjectToBossFloor(Point, OutFloor) && FMath::Abs(OutFloor.Z - (ArenaCenter.Z - 140.)) < 130.;
}

double ADuckFoxBoss::ClearPath(const FVector& From, const FVector& Direction, double Wanted) const
{
	// Sweep Sorrel's real body capsule above shallow floor rune grooves while catching plinths, bowls, pillars and piers.
	const FVector Lift(0., 0., UDuckFoxBody::HalfHeight + 18.);
	FHitResult Wall;
	if (GetWorld()->SweepSingleByObjectType(Wall, From + Lift, From + Lift + Direction * Wanted, FQuat::Identity, FoxWalls,
		FCollisionShape::MakeCapsule(UDuckFoxBody::Radius + 4.f, UDuckFoxBody::HalfHeight - 15.f)))
	{
		Wanted = Wall.bStartPenetrating ? 0. : FMath::Max(0., Wall.Distance - 40.);
	}
	double Run = 0.;
	FVector EndFloor = From;
	while (Run < Wanted)
	{
		const double Next = FMath::Min(Run + 150., Wanted);
		const FVector Point = From + Direction * Next;
		FVector Floor;
		// Someone may start from outside the reach, but nobody runs further out.
		if (FVector::Dist2D(Point, ArenaCenter) > ArenaReach && FVector::Dist2D(Point, ArenaCenter) > FVector::Dist2D(From, ArenaCenter)) break;
		if (!IsFloor(Point, Floor)) break;
		Run = Next;
		EndFloor = Floor;
	}
	const FCollisionShape Stand = FCollisionShape::MakeCapsule(UDuckFoxBody::Radius, UDuckFoxBody::HalfHeight - 12.f);
	const FVector StandLift(0., 0., UDuckFoxBody::HalfHeight + 14.);
	while (Run > 0. && GetWorld()->OverlapAnyTestByObjectType(EndFloor + StandLift, FQuat::Identity, FoxWalls, Stand))
	{
		Run = FMath::Max(0., Run - 40.);
		if (Run <= 0.) break;
		FVector Floor;
		EndFloor = IsFloor(From + Direction * Run, Floor) ? Floor : From + Direction * Run;
	}
	return Run;
}

bool ADuckFoxBoss::HasSight(const FVector& From, const ADuckPlayerCharacter& Player) const
{
	return !GetWorld()->LineTraceTestByObjectType(From, Player.GetActorLocation(), FoxWalls);
}

void ADuckFoxBoss::PutOnFloor(ADuckEnemyCharacter& Fox, const FVector& Floor) const
{
	Fox.SetActorLocation(Floor + FVector(0., 0., Fox.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.), false, nullptr, ETeleportType::TeleportPhysics);
}

TArray<ADuckPlayerCharacter*> ADuckFoxBoss::LivingPlayers() const
{
	TArray<ADuckPlayerCharacter*> Living;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead()) Living.Add(*It);
	}
	return Living;
}

void ADuckFoxBoss::Hurt(ADuckPlayerCharacter& Player, float Damage, const FVector& Push)
{
	const bool bSafe = Player.GetDuckASC() && Player.GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable);
	AbilitySystemComponent->ApplyDamageToTarget(&Player, 0.f, Damage, DuckTags::Damage_Fire, 0.f, this);
	if (bSafe || Player.IsDead() || Push.IsZero()) return;
	Player.LaunchCharacter(Push, true, true);
	Player.ClientPunchCamera(Push.GetSafeNormal2D(), 6.f, .14f);
}

void ADuckFoxBoss::Face(const FVector& Point, float DeltaTime, float Rate)
{
	const FVector To = (Point - GetActorLocation()).GetSafeNormal2D();
	if (!To.IsNearlyZero()) SetActorRotation(FMath::RInterpTo(GetActorRotation(), To.Rotation(), DeltaTime, Rate));
}

// ---------------------------------------------------------------- Choosing

EDuckFoxAttack ADuckFoxBoss::PickAttack(int32 Phase, double Distance, bool bPerched, bool bHuntReady, EDuckFoxAttack Last, EDuckFoxAttack BeforeLast)
{
	using E = EDuckFoxAttack;
	// Claws and lines on the ground cannot reach someone who climbed a ruin.
	const TPair<E, float> Options[] = {
		{E::EmberDash, bPerched ? 0.f : Distance > 900. ? 1.5f : 1.f},
		{E::ClawCombo, bPerched || Distance > 1100. ? 0.f : Distance < 620. ? 1.7f : .8f},
		{E::Pounce, bPerched ? 1.3f : Distance > 420. ? 1.1f : .5f},
		{E::FoxfireFan, bPerched ? 1.3f : Distance > 700. ? 1.2f : .7f},
		{E::TailSlam, Phase < 2 || bPerched || Distance > 1700. ? 0.f : 1.2f},
		{E::WildfireHunt, Phase < 3 || !bHuntReady ? 0.f : 3.f}
	};
	float Weights[UE_ARRAY_COUNT(Options)];
	float Total = 0.f;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Options); ++I)
	{
		const E Option = Options[I].Key;
		const float Fresh = Option == Last ? (Option == BeforeLast ? 0.f : .2f) : Option == BeforeLast ? .6f : 1.f;
		Total += Weights[I] = Options[I].Value * Fresh;
	}
	float Roll = FMath::FRand() * Total;
	E Picked = E::FoxfireFan;
	for (int32 I = 0; I < UE_ARRAY_COUNT(Options); ++I)
	{
		if (Weights[I] <= 0.f) continue;
		Picked = Options[I].Key;
		Roll -= Weights[I];
		if (Roll <= 0.f) break;
	}
	return Picked;
}

void ADuckFoxBoss::ResetMove(float Delay)
{
	Super::ResetMove(Delay);
	ClearFight(false);
	EndLeap();
	Ring.Reset();
	Attack = EDuckFoxAttack::None;
	Beat = 0;
	Timer = Delay;
	bChained = false;
	bResting = false;
	if (Body->GetLook().Pose != EDuckFoxPose::Prowl) Body->Strike(EDuckFoxPose::Prowl);
}

void ADuckFoxBoss::FinishAttack(float Rest)
{
	Attack = EDuckFoxAttack::None;
	Beat = 0;
	Body->Light(3 * BossPhase);
	AdvanceFocus();
	Strafe = FMath::RandBool() ? 1.f : -1.f;
	bResting = Rest > 0.f;
	if (bResting)
	{
		Timer = Rest;
		bChained = false;
		Body->Strike(EDuckFoxPose::Tired, Rest);
		return;
	}
	Body->Strike(EDuckFoxPose::Prowl);
	// From phase 2 on she often runs two attacks together, and pays for it with a longer pause.
	const bool bChain = !bChained && BossPhase >= 2 && FMath::FRand() < (BossPhase == 2 ? .45f : .6f);
	Timer = bChain ? .2f : (1.15f - .2f * BossPhase + (bChained ? .45f : 0.f)) * RecoveryScale;
	bChained = bChain;
}

bool ADuckFoxBoss::StartAttack(EDuckFoxAttack Next)
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	if (!Target) return false;
	Beat = 0;
	GetCharacterMovement()->StopMovementImmediately();
	switch (Next)
	{
	case EDuckFoxAttack::EmberDash:
	{
		AimBlossoms(*Target);
		break;
	}
	case EDuckFoxAttack::ClawCombo:
		Attack = Next;
		AimClaw();
		break;
	case EDuckFoxAttack::Pounce:
		if (!AimPounce()) return false;
		break;
	case EDuckFoxAttack::FoxfireFan:
		WispsTotal = WispsLeft = WispCount(BossPhase, DuckParty::Size(GetWorld()));
		Timer = .1f;
		Body->Strike(EDuckFoxPose::TailFan);
		Body->Light(0);
		Cry(TEXT("SFX_LanternCast"), .8f);
		break;
	case EDuckFoxAttack::TailSlam:
		AimSlam((FeetOf(*Target) - Feet()).Rotation().Yaw, .95f - .05f * BossPhase);
		break;
	case EDuckFoxAttack::WildfireHunt:
		if (!LightRing()) return false;
		break;
	default:
		return false;
	}
	Attack = Next;
	BeforeLast = Last;
	Last = Next;
	bResting = false;
	ForceNetUpdate();
	return true;
}

void ADuckFoxBoss::Prowl(float DeltaTime)
{
	const ADuckPlayerCharacter* Target = GetFocusTarget();
	if (!Target) return;
	Face(Target->GetActorLocation(), DeltaTime, 9.f);
	if (bResting) return;
	const FVector To = Target->GetActorLocation() - GetActorLocation();
	const FVector Ahead = To.GetSafeNormal2D();
	const FVector Side = FVector(-Ahead.Y, Ahead.X, 0.) * Strafe;
	const double Distance = To.Size2D();
	FVector Way = Distance > 950. ? (Ahead + Side * .3).GetSafeNormal2D() : Distance > 430. ? (Side + Ahead * .15).GetSafeNormal2D() : (Side - Ahead * .7).GetSafeNormal2D();
	if (FVector::Dist2D(GetActorLocation() + Way * 300., ArenaCenter) > ArenaReach) Way = (Way + (ArenaCenter - GetActorLocation()).GetSafeNormal2D() * 1.5).GetSafeNormal2D();
	if (auto* AI = Cast<ADuckEnemyAIController>(GetController())) Way = AI->GetSteeredDirection(DeltaTime, Target->GetActorLocation(), Way);
	if (!Way.IsNearlyZero()) AddMovementInput(Way, 1.f);
}

void ADuckFoxBoss::TickFight(float DeltaTime)
{
	ShrugOffStuns();
	if (LivingPlayers().IsEmpty())
	{
		// Nobody left to hunt. The trick would only look silly.
		if (IsMasked()) EndMasquerade();
		if (Attack != EDuckFoxAttack::None) ResetMove(1.5f);
		return;
	}
	TickDashes(DeltaTime);
	TickWaves(DeltaTime);
	TickWisps();
	TickRing(DeltaTime);
	if (IsDead()) return;

	if (bTrickDue && (!IsMasked() || bFound))
	{
		if (IsMasked()) EndMasquerade();
		BeginMasquerade();
		return;
	}
	if (Attack != EDuckFoxAttack::None)
	{
		TickAttack(DeltaTime);
		return;
	}

	Timer -= DeltaTime;
	if (Flinch > 0.f)
	{
		Timer = FMath::Max(Timer, 0.f) + Flinch;
		Flinch = 0.f;
	}
	Prowl(DeltaTime);
	if (Timer > 0.f || !GetCharacterMovement()->IsMovingOnGround()) return;

	const ADuckPlayerCharacter* Target = GetFocusTarget();
	const double Distance = FVector::Dist2D(Target->GetActorLocation(), GetActorLocation());
	const bool bPerched = FeetOf(*Target).Z - (ArenaCenter.Z - 140.) > 170. && Target->GetCharacterMovement()->IsMovingOnGround();
	const bool bHuntReady = GetWorld()->GetTimeSeconds() >= NextHunt;
	if (StartAttack(PickAttack(BossPhase, Distance, bPerched, bHuntReady, Last, BeforeLast))) return;
	// No room for that one: a wall is in the way. Wisps need none, unless they just flew twice.
	Attack = EDuckFoxAttack::None;
	if (Last == EDuckFoxAttack::FoxfireFan && BeforeLast == Last) Timer = .25f;
	else StartAttack(EDuckFoxAttack::FoxfireFan);
}

void ADuckFoxBoss::TickAttack(float DeltaTime)
{
	Timer -= DeltaTime;
	const ADuckPlayerCharacter* Target = GetFocusTarget();
	switch (Attack)
	{
	case EDuckFoxAttack::EmberDash:
		if (Timer > 0.f) return;
		if (!Blossoms.IsEmpty())
		{
			Cry(TEXT("SFX_FireBurst"), .95f);
			for (const FVector& Spot : Blossoms)
				MulticastSpawnVfx(Spot, GetSpellColor(), 45.f, BloomRadius, .32f, EDuckVfxShape::ImpactWave);
			for (ADuckPlayerCharacter* Player : LivingPlayers())
			{
				const FVector Feet = FeetOf(*Player);
				if (Blossoms.ContainsByPredicate([Feet](const FVector& Spot)
					{ return FMath::Abs(Feet.Z - Spot.Z) < 190. && FVector::Dist2D(Feet, Spot) <= BloomRadius; }))
					Hurt(*Player, .85f, FVector(0., 0., 280.));
				if (IsDead()) return;
			}
			Blossoms.Reset();
		}
		if (IsDashing(this)) return;
		if (++Beat < BloomCount(BossPhase))
		{
			AdvanceFocus();
			if (const auto* Prey = GetFocusTarget()) { AimBlossoms(*Prey); return; }
		}
		FinishAttack();
		return;

	case EDuckFoxAttack::ClawCombo:
	{
		// She slides in during the first part of the swing and strikes from the marked spot.
		const float Slide = FMath::Clamp((ClawWindup - Timer) / (ClawWindup * .6f), 0.f, 1.f);
		FVector Floor;
		if (IsFloor(FMath::Lerp(ClawFrom, ClawSpot, Slide), Floor)) PutOnFloor(*this, Floor);
		if (Timer > 0.f) return;
		StrikeClaw();
		if (IsDead()) return;
		if (++Beat < 3) AimClaw();
		else FinishAttack();
		return;
	}

	case EDuckFoxAttack::Pounce:
		if (Beat == 0)
		{
			if (Timer > 0.f) return;
			Beat = 1;
			bAirborne = true;
			Timer = PounceFlight + .8f;		// Long overdue by then: something odd is in the way
			auto* Movement = GetCharacterMovement();
			GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
			Movement->GravityScale = 7.f;
			FVector Launch = (PounceSpot - Feet()) / PounceFlight;
			Launch.Z -= .5 * Movement->GetGravityZ() * PounceFlight;
			LaunchCharacter(Launch, true, true);
			Body->Strike(EDuckFoxPose::Leap, PounceFlight);
			Cry(TEXT("SFX_DashWhoosh"), .7f);
		}
		else if (Beat == 1 && Timer <= 0.f)
		{
			ResetMove(.5f);
			FVector Floor;
			PutOnFloor(*this, IsFloor(GetActorLocation(), Floor) ? Floor : ArenaCenter - FVector(0., 0., 140.));
		}
		else if (Beat == 2 && Timer <= 0.f) FinishAttack();
		return;

	case EDuckFoxAttack::FoxfireFan:
		if (Target) Face(Target->GetActorLocation(), DeltaTime, 7.f);
		if (Timer > 0.f) return;
		if (Beat < FMath::Min(WispsTotal, 9))
		{
			Body->Light(++Beat);
			Cry(TEXT("SFX_SunBolt"), .8f + .07f * Beat, .6f);
			Timer = Beat < FMath::Min(WispsTotal, 9) ? .085f : .32f;
			return;
		}
		if (WispsLeft > 0)
		{
			LaunchWisp(WispsTotal - WispsLeft);
			--WispsLeft;
			if (WispsLeft < 9) Body->Light(FMath::Min(WispsLeft, 9));
			Timer = WispsLeft > 0 ? .15f : .35f;
			return;
		}
		FinishAttack();
		return;

	case EDuckFoxAttack::TailSlam:
		if (Timer > 0.f) return;
		if (Beat == 0)
		{
			StrikeSlam();
			if (IsDead()) return;
			Beat = 1;
			Timer = .20f;
			return;
		}
		if (Beat == 1)
		{
			Beat = 2;
			// The second set falls exactly where the first one left room.
			const float FirstYaw = SlamEnds.IsEmpty() ? GetActorRotation().Yaw : (SlamEnds[0] - Feet()).Rotation().Yaw;
			AimSlam(FirstYaw + 180.f / float(SlamLines), .74f - .04f * BossPhase);
			return;
		}
		if (Beat == 2)
		{
			StrikeSlam();
			if (IsDead()) return;
			Beat = 3;
			Timer = .35f;
			return;
		}
		FinishAttack();
		return;

	case EDuckFoxAttack::WildfireHunt:
		if (!Ring.IsValid())
		{
			if (IsDashing(this)) return;
			FinishAttack(1.5f);
			return;
		}
		if (IsDashing(this)) return;
		if (Target) Face(Target->GetActorLocation(), DeltaTime, 8.f);
		// Her last dash must not end in the dark.
		if (Timer > 0.f || !Target || Ring->GetAge() > Ring->Duration + Ring->Hold - 1.1f) return;
		if (Beat++ % 2 == 0) AdvanceFocus();
		Timer = StartDashInternal(*this, PredictTargetLocation(GetFocusTarget(), DashSpeed, .3f), .72f, RingSize, DashDamage, false, true) ? .5f : .2f;
		return;

	case EDuckFoxAttack::Masquerade:
		TickMasquerade(DeltaTime);
		return;

	default:
		return;
	}
}

// Sorrel springs sideways as three flowers burst in an arc. Only the flowers hurt.
void ADuckFoxBoss::AimBlossoms(const ADuckPlayerCharacter& Target)
{
	const FVector From = FeetOf(*this), Prey = FeetOf(Target);
	const FVector Ahead = (Prey - From).GetSafeNormal2D(UE_SMALL_NUMBER, GetActorForwardVector());
	const FVector Side(-Ahead.Y, Ahead.X, 0.);
	Timer = .9f - .04f * BossPhase;
	Blossoms.Reset();
	for (double Offset : {0., -1., 1.})
	{
		FVector Spot;
		if (!IsFloor(Prey + Ahead * (85. - 200. * FMath::Abs(Offset)) + Side * (490. * Offset), Spot)) continue;
		Blossoms.Add(Spot);
		ADuckFoxMark::Fan(*this, Spot, Ahead, BloomRadius, 180.f, Timer);
	}
	const FVector Bound = Side * (Strafe * (Beat % 2 ? -1050. : 1050.));
	if (!StartDashInternal(*this, From + Bound, Timer - .24f, 0., 0.f, false, false) &&
		!StartDashInternal(*this, From - Bound, Timer - .24f, 0., 0.f, false, false))
		Body->Strike(EDuckFoxPose::TailFan, Timer);
}

// ---------------------------------------------------------------- Dashes

bool ADuckFoxBoss::IsDashing(const ADuckEnemyCharacter* Runner) const
{
	return Dashes.ContainsByPredicate([Runner](const FDash& Dash) { return Dash.Runner == Runner; });
}

bool ADuckFoxBoss::StartDash(ADuckEnemyCharacter& Runner, const FVector& Through, float Windup, double Overshoot, float Damage, bool bTrail)
{
	return StartDashInternal(Runner, Through, Windup, Overshoot, Damage, bTrail, false);
}

bool ADuckFoxBoss::StartDashInternal(ADuckEnemyCharacter& Runner, const FVector& Through, float Windup, double Overshoot, float Damage, bool bTrail, bool bSteerAround)
{
	const FVector From = FeetOf(Runner);
	const FVector ToTarget = Through - From;
	const double TargetDist = ToTarget.Size2D();
	FVector Way = ToTarget.GetSafeNormal2D();
	if (Way.IsNearlyZero()) return false;
	const double Wanted = FMath::Min(TargetDist + Overshoot, 2700.);
	double Length = ClearPath(From, Way, Wanted);

	if (bSteerAround && Length < FMath::Min(Wanted, TargetDist + 160.))
	{
		static constexpr float Deflections[] = {10.f, 18.f, 26.f, 34.f};
		const double NeedLen = FMath::Max(Length + 240., TargetDist - 80.);
		const double MaxMiss = double(DashHalfWidth) + 150.;
		const double BaseYaw = Way.Rotation().Yaw;
		const FVector FlatTo(ToTarget.X, ToTarget.Y, 0.);
		for (float Deg : Deflections)
		{
			FVector BestWay = FVector::ZeroVector;
			double BestLen = 0.;
			for (float Sign : {1.f, -1.f})
			{
				const FVector CandWay = FRotator(0., BaseYaw + Sign * Deg, 0.).Vector();
				const double Along = FVector::DotProduct(FlatTo, CandWay);
				if (Along <= 0.) continue;
				if (FVector::Dist2D(From + CandWay * Along, Through) > MaxMiss) continue;
				const double CandLen = ClearPath(From, CandWay, Wanted);
				if (CandLen >= NeedLen && CandLen > BestLen)
				{
					BestLen = CandLen;
					BestWay = CandWay;
				}
			}
			if (BestLen > 0.)
			{
				Way = BestWay;
				Length = BestLen;
				break;
			}
		}
	}
	if (Length < 380.) return false;

	FDash& Dash = Dashes.AddDefaulted_GetRef();
	Dash.Runner = &Runner;
	Dash.Start = From;
	Dash.Dir = Way;
	Dash.Length = Length;
	Dash.Traveled = 0.;
	Dash.End = From + Way * Length;
	Dash.LastTrail = From;
	Dash.Windup = Windup;
	Dash.Damage = Damage;
	Dash.bTrail = bTrail;
	if (Damage > 0.f) Dash.Mark = ADuckFoxMark::Lane(*this, From, Dash.End, DashHalfWidth, Windup);
	Runner.SetActorRotation(Way.Rotation());
	Runner.GetCharacterMovement()->StopMovementImmediately();
	BodyOf(&Runner)->Strike(EDuckFoxPose::Crouch, Windup);
	Runner.MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_JackalBark.SFX_JackalBark"), From, 1.f, .62f);
	return true;
}

void ADuckFoxBoss::EndDash(FDash& Dash)
{
	if (!Dash.bCollisionSwapped) return;
	Dash.bCollisionSwapped = false;
	ADuckEnemyCharacter* Runner = Dash.Runner.Get();
	if (!Runner) return;
	if (UCapsuleComponent* Capsule = Runner->GetCapsuleComponent())
	{
		Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	}
	if (!Runner->IsBurrowed() && !Runner->IsDead())
	{
		if (UCharacterMovementComponent* Movement = Runner->GetCharacterMovement())
		{
			Movement->SetMovementMode(MOVE_Walking);
		}
	}
}

void ADuckFoxBoss::TickDashes(float DeltaTime)
{
	const TArray<ADuckPlayerCharacter*> Players = LivingPlayers();
	for (int32 I = Dashes.Num() - 1; I >= 0; --I)
	{
		FDash& Dash = Dashes[I];
		ADuckEnemyCharacter* Runner = Dash.Runner.Get();
		if (!Runner || Runner->IsBurrowed() || Runner->IsDead())
		{
			// An illusion that was struck takes its warning along.
			if (Dash.Mark.IsValid()) Dash.Mark->Destroy();
			EndDash(Dash);
			Dashes.RemoveAt(I);
			continue;
		}
		if (!Dash.bRunning)
		{
			Dash.Windup -= DeltaTime;
			if (Dash.Windup > 0.f) continue;
			Dash.bRunning = true;
			Runner->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
			Runner->GetCharacterMovement()->SetMovementMode(MOVE_None);
			Dash.bCollisionSwapped = true;
			BodyOf(Runner)->Strike(EDuckFoxPose::Dash, float(Dash.Length / double(DashSpeed)));
			Runner->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"), Runner->GetActorLocation(), 1.f, .82f);
		}

		const FVector From = FeetOf(*Runner);
		Dash.Traveled = FMath::Min(Dash.Length, Dash.Traveled + double(DashSpeed) * DeltaTime);
		const FVector Flat = Dash.Start + Dash.Dir * Dash.Traveled;
		FVector To;
		if (!IsFloor(Flat, To)) To = Flat;
		PutOnFloor(*Runner, To);
		for (ADuckPlayerCharacter* Player : Players)
		{
			if (Dash.Damage <= 0.f || Player->IsDead() || Dash.Passed.Contains(Player)) continue;
			if (!Player->IsBodyTouchedBy(From + FVector(0., 0., 60.), To + FVector(0., 0., 60.), DashHalfWidth - 40.f) &&
				!Player->IsBodyTouchedBy(From + FVector(0., 0., 190.), To + FVector(0., 0., 190.), DashHalfWidth - 40.f)) continue;
			// Whoever dodges while she passes has dodged it for good.
			Dash.Passed.Add(Player);
			FVector Aside = (Player->GetActorLocation() - From).GetSafeNormal2D();
			Aside = (Aside - Dash.Dir * FVector::DotProduct(Aside, Dash.Dir) * .6).GetSafeNormal2D();
			Hurt(*Player, Dash.Damage, Aside * 620. + FVector(0., 0., 260.));
			if (IsDead()) return;
		}
		if (Dash.bTrail && FVector::Dist2D(To, Dash.LastTrail) >= 280.)
		{
			Dash.LastTrail = To;
			SpawnBossHazard(To, 135.f, .35f, 2.4f, TrailDamage, EDuckHazardVisualStyle::BlazingMagmaPool, DuckTags::Damage_Fire);
		}
		// The windup keeps counting below zero, so a dash that something holds up still ends.
		Dash.Windup -= DeltaTime;
		if (Dash.Traveled >= Dash.Length - KINDA_SMALL_NUMBER || Dash.Windup < -1.f)
		{
			if (Dash.Windup < -1.f) UE_LOG(LogTemp, Warning, TEXT("Fox dash held up at %s, bound for %s"), *To.ToCompactString(), *Dash.End.ToCompactString());
			EndDash(Dash);
			BodyOf(Runner)->Strike(EDuckFoxPose::Prowl);
			Dashes.RemoveAt(I);
		}
	}
}

// ---------------------------------------------------------------- Claws

void ADuckFoxBoss::AimClaw()
{
	static constexpr float Windups[] = {.60f, .54f, .92f};
	static constexpr double Slides[] = {280., 150., 300.};
	const ADuckPlayerCharacter* Target = GetFocusTarget();
	ClawFrom = Feet();
	ClawWindup = Timer = Windups[Beat] - .02f * (BossPhase - 1);
	const FVector To = (Target ? FeetOf(*Target) : ClawFrom + GetActorForwardVector()) - ClawFrom;
	const FVector Way = To.GetSafeNormal2D();
	if (!Way.IsNearlyZero()) SetActorRotation(Way.Rotation());
	ClawSpot = ClawFrom + GetActorForwardVector() * ClearPath(ClawFrom, GetActorForwardVector(), FMath::Clamp(To.Size2D() - 230., 0., Slides[Beat]));

	const bool bHeavy = Beat == 2;
	ADuckFoxMark::Fan(*this, ClawSpot, GetActorForwardVector(), bHeavy ? HeavyClawRadius : ClawRadius, ClawHalfAngle, ClawWindup);
	Body->Strike(Beat == 1 ? EDuckFoxPose::SwipeRight : EDuckFoxPose::SwipeLeft, ClawWindup);
	Cry(bHeavy ? TEXT("SFX_ChargerSnort") : TEXT("SFX_AttackSwing"), bHeavy ? .8f : .7f);
}

void ADuckFoxBoss::StrikeClaw()
{
	const bool bHeavy = Beat == 2;
	const float Radius = bHeavy ? HeavyClawRadius : ClawRadius;
	const FVector Ahead = GetActorForwardVector();
	const FVector Middle = ClawSpot + FVector(0., 0., 110.);
	MulticastSpawnSlashArc(Middle, GetActorRotation(), GetSpellColor(), Radius, .26f, Beat == 1);
	Cry(TEXT("SFX_ClawSwipe"), bHeavy ? .72f : .9f);
	if (bHeavy) MulticastSpawnVfx(ClawSpot + Ahead * 260., GetSpellColor(), 40.f, 420.f, .3f, EDuckVfxShape::ImpactWave);
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const FVector To = FeetOf(*Player) - ClawSpot;
		if (To.Size2D() > Radius + 20. || FMath::Abs(To.Z) > 210. || !HasSight(Middle, *Player)) continue;
		// Right under her belly counts as in front.
		if (To.Size2D() > 70. && FVector::DotProduct(To.GetSafeNormal2D(), Ahead) < FMath::Cos(FMath::DegreesToRadians(ClawHalfAngle))) continue;
		Hurt(*Player, bHeavy ? HeavyClawDamage : ClawDamage, bHeavy ? To.GetSafeNormal2D() * 950. + FVector(0., 0., 300.) : FVector::ZeroVector);
		if (IsDead()) return;
	}
}

// ---------------------------------------------------------------- Pounce

bool ADuckFoxBoss::AimPounce()
{
	const ADuckPlayerCharacter* Target = GetFocusTarget();
	const FVector From = Feet();
	const float Windup = .64f - .04f * BossPhase;
	FVector Aim = FeetOf(*Target) + Target->GetVelocity().GetSafeNormal2D() * FMath::Min(Target->GetVelocity().Size2D() * .35, 240.);
	if (FVector::Dist2D(Aim, ArenaCenter) > ArenaReach) Aim = ArenaCenter + (Aim - ArenaCenter).GetSafeNormal2D() * ArenaReach;
	FVector To = Aim - From;
	To.Z = 0.;
	if (To.Size() > 2300.) Aim = From + To.GetSafeNormal() * 2300.;

	// The spot itself, or the nearest one on the way where she has room to stand and nothing to crash into.
	bool bFits = false;
	for (int32 Try = 0; Try < 6 && !bFits; ++Try)
	{
		const FVector Spot = Aim + (From - Aim).GetSafeNormal2D() * 170. * Try;
		if (!IsFloor(Spot, PounceSpot)) continue;
		if (GetWorld()->OverlapAnyTestByObjectType(PounceSpot + FVector(0., 0., UDuckFoxBody::HalfHeight + 15.), FQuat::Identity, FoxWalls,
			FCollisionShape::MakeCapsule(UDuckFoxBody::Radius, UDuckFoxBody::HalfHeight - 15.f))) continue;
		bFits = true;
		FVector Previous = From + FVector(0., 0., 190.);
		for (float Part : {.25f, .5f, .75f, 1.f})
		{
			// Height of the arc at 7 g
			const FVector Next = FMath::Lerp(From, PounceSpot, Part) + FVector(0., 0., 190. + 4. * 440. * Part * (1. - Part));
			bFits &= !GetWorld()->SweepTestByObjectType(Previous, Next, FQuat::Identity, FoxWalls, FCollisionShape::MakeSphere(110.f));
			Previous = Next;
		}
	}
	if (!bFits) return false;

	Timer = Windup;
	const FVector Way = (PounceSpot - From).GetSafeNormal2D();
	if (!Way.IsNearlyZero()) SetActorRotation(Way.Rotation());
	ADuckFoxMark::Fan(*this, PounceSpot, FVector::ForwardVector, PounceRadius, 180.f, Windup + PounceFlight);
	// A perch is no shelter: foxfire falls where she cannot land.
	if (FeetOf(*Target).Z - PounceSpot.Z > 170.)
	{
		SpawnBossHazard(FeetOf(*Target), 260.f, Windup + PounceFlight, 0.f, 1.f, EDuckHazardVisualStyle::SkyStrike, DuckTags::Damage_Fire, false, false, 0.f,
			TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst"));
	}
	Body->Strike(EDuckFoxPose::Crouch, Windup);
	Cry(TEXT("SFX_PunchCharge"), .8f);
	return true;
}

void ADuckFoxBoss::EndLeap()
{
	bAirborne = false;
	GetCharacterMovement()->GravityScale = 1.f;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
}

void ADuckFoxBoss::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!HasAuthority() || IsDead() || !bAirborne || Attack != EDuckFoxAttack::Pounce) return;
	EndLeap();
	GetCharacterMovement()->StopMovementImmediately();
	Beat = 2;
	Timer = .75f;
	const FVector Ground = Feet();
	Body->Strike(EDuckFoxPose::Land, .5f);
	Cry(TEXT("SFX_PounceLand"), .7f);
	MulticastSpawnNiagara(Ground, FRotator::ZeroRotator, TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), 1.5f);
	// Thrown off course, she only hurts what the circle promised.
	if (FVector::Dist2D(Ground, PounceSpot) < 160.)
	{
		for (ADuckPlayerCharacter* Player : LivingPlayers())
		{
			const FVector To = FeetOf(*Player) - PounceSpot;
			if (To.Size2D() > PounceRadius || To.Z > 330. || To.Z < -150. || !HasSight(Ground + FVector(0., 0., 120.), *Player)) continue;
			Hurt(*Player, PounceDamage, To.GetSafeNormal2D() * 780. + FVector(0., 0., 280.));
			if (IsDead()) return;
		}
	}
	Waves.Add({Ground, WaveDelay, PounceRadius, {}});
	ADuckFoxMark::Wave(*this, Ground, PounceRadius, PounceRadius, WaveDelay);
}

void ADuckFoxBoss::TickWaves(float DeltaTime)
{
	for (int32 I = Waves.Num() - 1; I >= 0; --I)
	{
		FWave& Wave = Waves[I];
		if (Wave.Delay > 0.f)
		{
			Wave.Delay -= DeltaTime;
			if (Wave.Delay > 0.f) continue;
			ADuckFoxMark::Wave(*this, Wave.Center, PounceRadius, WaveRadius, (WaveRadius - PounceRadius) / WaveSpeed);
			Cry(TEXT("SFX_StoneSlam"), .8f);
		}
		const float Before = Wave.Radius;
		Wave.Radius += WaveSpeed * DeltaTime;
		const FVector Center = Wave.Center;
		for (ADuckPlayerCharacter* Player : LivingPlayers())
		{
			const FVector To = FeetOf(*Player) - Center;
			const double Distance = To.Size2D();
			if (Wave.Passed.Contains(Player) || Distance < Before - 30. || Distance > Wave.Radius + 10.) continue;
			Wave.Passed.Add(Player);
			if (FMath::Abs(To.Z) > 55. || !HasSight(Center + FVector(0., 0., 85.), *Player)) continue;
			Hurt(*Player, WaveDamage, To.GetSafeNormal2D() * 420. + FVector(0., 0., 230.));
			if (IsDead()) return;
		}
		if (Wave.Radius >= WaveRadius) Waves.RemoveAt(I);
	}
}

// ---------------------------------------------------------------- Foxfire

void ADuckFoxBoss::LaunchWisp(int32 Index)
{
	const TArray<ADuckPlayerCharacter*> Players = LivingPlayers();
	if (Players.IsEmpty()) return;
	const int32 First = FMath::Max(0, Players.IndexOfByKey(GetFocusTarget()));
	ADuckPlayerCharacter* Target = Players[(First + Index) % Players.Num()];
	// They swing out to both sides before they turn in.
	const float Swing = (Index % 2 ? 1.f : -1.f) * (22.f + 9.f * (Index % 4));
	const FVector From = Body->GetTailTip(Index % 9);
	FRotator Way = (Target->GetActorLocation() - From).Rotation();
	Way.Yaw += Swing;
	Way.Pitch = FMath::Clamp(Way.Pitch, -35., 25.) * .5f;
	auto* Wisp = SpawnBossProjectile(From, Way, 900.f, WispDamage, DuckTags::Damage_Fire, EDuckProjectileStyle::Wisp, 1.7f, 0.f, 330.f, 0.f, 24.f, false, Target, 5.f, 1.8f);
	if (Wisp)
	{
		Wisp->HomingHeight = 0.f;
		Wisps.Add(Wisp);
	}
	Cry(TEXT("SFX_EmberCast"), 1.05f + .03f * Index, .7f);
}

void ADuckFoxBoss::TickWisps()
{
	for (int32 I = Wisps.Num() - 1; I >= 0; --I)
	{
		ADuckProjectile* Wisp = Wisps[I].Get();
		const auto* Target = Wisp ? Cast<ADuckPlayerCharacter>(Wisp->HomingTarget.Get()) : nullptr;
		// A dash shakes it off for good, and close up it can no longer turn.
		if (!Target || IsDodging(*Target) || FVector::Dist(Target->GetActorLocation(), Wisp->GetActorLocation()) < 230.)
		{
			if (Wisp) Wisp->HomingTurnRate = 0.f;
			Wisps.RemoveAt(I);
		}
	}
}

// ---------------------------------------------------------------- Tail slam

void ADuckFoxBoss::AimSlam(float Offset, float Windup)
{
	Timer = Windup;
	SlamEnds.Reset();
	const FVector From = Feet();
	for (int32 I = 0; I < SlamLines; ++I)
	{
		const FVector Way = FRotator(0.f, Offset + 360.f * I / SlamLines, 0.f).Vector();
		FHitResult Wall;
		const FVector Lift(0., 0., 90.);
		const double Length = GetWorld()->LineTraceSingleByObjectType(Wall, From + Lift, From + Lift + Way * SlamLength, FoxWalls) ? Wall.Distance : SlamLength;
		SlamEnds.Add(From + Way * FMath::Max(60., Length));
		ADuckFoxMark::Lane(*this, From + Way * 50., SlamEnds.Last(), SlamHalfWidth, Windup);
	}
	Body->Light(9);
	Body->Strike(EDuckFoxPose::TailSlam, Windup);
	Cry(TEXT("SFX_BossTelegraph"), Beat == 0 ? .72f : .92f);
}

void ADuckFoxBoss::StrikeSlam()
{
	const FVector From = Feet();
	Cry(TEXT("SFX_FireBurst"), .75f);
	for (int32 I = 0; I < SlamEnds.Num(); ++I)
	{
		MulticastSpawnBeam(From + FVector(0., 0., 45.), SlamEnds[I] + FVector(0., 0., 45.), GetSpellColor() * 2.4f, SlamHalfWidth * 1.7f, .20f);
	}
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const FVector At = FeetOf(*Player);
		if (FMath::Abs(At.Z - From.Z) > 75.) continue;
		for (const FVector& End : SlamEnds)
		{
			if (FMath::PointDistToSegment(FVector(At.X, At.Y, From.Z), From, FVector(End.X, End.Y, From.Z)) > SlamHalfWidth + 15.) continue;
			Hurt(*Player, SlamDamage, FVector(0., 0., 420.));
			break;		// Where lines meet they still hit once.
		}
		if (IsDead()) return;
	}
}

// ---------------------------------------------------------------- Wildfire

bool ADuckFoxBoss::LightRing()
{
	const TArray<ADuckPlayerCharacter*> Players = LivingPlayers();
	FVector Center = FVector::ZeroVector;
	for (const ADuckPlayerCharacter* Player : Players) Center += FeetOf(*Player) / Players.Num();
	// Closes in on open ground, and drifts across the middle of the arena.
	const FVector Middle = ArenaCenter - FVector(0., 0., 140.);
	FVector Out = Center - Middle;
	Out.Z = 0.;
	Center = Middle + Out.GetClampedToMaxSize(2400.);
	const FVector Drift = Out.Size() > 500. ? -Out.GetSafeNormal() : FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector();
	const FVector Goal = Center + Drift * 1100.;

	// Everyone starts inside, and the wall is slower than the slowest hero.
	double Start = 1700.;
	for (const ADuckPlayerCharacter* Player : Players) Start = FMath::Max(Start, FVector::Dist2D(FeetOf(*Player), Center) + 350.);
	const float Closing = FMath::Max(3.2f, float(Start - RingSize) / 420.f);
	Ring = ADuckFoxMark::FireRing(*this, Center, Goal, Start, RingSize, Closing, 7.f);
	RingTick = .5f;
	Timer = 1.6f;
	NextHunt = GetWorld()->GetTimeSeconds() + 38.;
	Body->Light(9);
	Body->Strike(EDuckFoxPose::Howl, 1.4f);
	Cry(TEXT("SFX_BellToll"), 1.3f);
	Cry(TEXT("SFX_EmberBreath"), .7f);
	return true;
}

void ADuckFoxBoss::TickRing(float DeltaTime)
{
	const ADuckFoxMark* Fire = Ring.Get();
	if (!Fire) return;
	RingTick -= DeltaTime;
	if (RingTick > 0.f || Fire->GetAge() < RingGrace) return;
	RingTick = .5f;
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		if (FVector::Dist2D(Player->GetActorLocation(), Fire->GetCenter()) <= Fire->GetRadius() + 30.) continue;
		Hurt(*Player, RingDamage);
		if (IsDead()) return;
	}
}

// ---------------------------------------------------------------- Masquerade

void ADuckFoxBoss::BeginMasquerade()
{
	ResetMove(0.f);
	ClearFight(true);
	bTrickDue = false;
	bFound = false;
	BossPhase = ++TricksDone + 1;
	for (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It; ++It) It->SetArenaAct(uint8(FMath::Min(BossPhase - 1, 2)));	// Sunset, then a night of lanterns
	Attack = Last = EDuckFoxAttack::Masquerade;
	Beat = 0;
	Performance = 0;
	Timer = .55f;
	GetCharacterMovement()->StopMovementImmediately();
	Body->Light(3 * BossPhase);
	Body->Strike(EDuckFoxPose::Vanish, Timer);
	Cry(TEXT("SFX_PhantomStep"), .75f);
	Cry(TEXT("SFX_BossTelegraph"), 1.2f);
	ForceNetUpdate();
}

void ADuckFoxBoss::TakeTheStage()
{
	const ADuckPlayerCharacter* Target = GetFocusTarget();
	FVector Center = FeetOf(*Target);
	Center = ArenaCenter + (Center - ArenaCenter).GetClampedToMaxSize2D(ArenaReach - 1100.);
	Center.Z = ArenaCenter.Z - 140.;
	const int32 Wanted = MirageCount(BossPhase, DuckParty::Size(GetWorld())) + 1;

	TArray<FVector> Spots;
	auto Collect = [&]
	{
		Spots.Reset();
		const float Turn = FMath::FRandRange(0.f, 360.f);
		for (int32 I = 0; I < Wanted; ++I)
		{
			for (const FVector2D& Try : {FVector2D(0., 1050.), FVector2D(12., 1250.), FVector2D(-12., 850.), FVector2D(18., 1000.), FVector2D(-18., 1200.), FVector2D(0., 700.)})
			{
				const FVector Out = FRotator(0., Turn + 360. * I / Wanted + Try.X, 0.).Vector();
				FVector Floor;
				if (!IsFloor(Center + Out * Try.Y, Floor)) continue;
				if (GetWorld()->OverlapAnyTestByObjectType(Floor + FVector(0., 0., UDuckFoxBody::HalfHeight + 12.), FQuat::Identity, FoxWalls,
					FCollisionShape::MakeCapsule(UDuckFoxBody::Radius, UDuckFoxBody::HalfHeight - 12.f))) continue;
				if (ClearPath(Floor, -Out, Try.Y) < Try.Y - 200.) continue;
				if (Spots.ContainsByPredicate([&](const FVector& Spot) { return FVector::Dist2D(Spot, Floor) < 380.; })) continue;
				Spots.Add(Floor);
				break;
			}
		}
	};
	Collect();
	if (Spots.Num() < Wanted)
	{
		// A blocked spoke near a ruin must not cost the party an illusion.
		// Re-form the full ring in the open centre, keeping all clearance checks.
		Center = ArenaCenter - FVector(0., 0., 140.);
		Collect();
	}
	FVector CenterFloor;
	if (IsFloor(Center, CenterFloor)) Center.Z = CenterFloor.Z;
	if (StageMark.IsValid()) StageMark->Destroy();
	StageMark = ADuckFoxMark::Stage(*this, Center, 1650.f, 16.f);

	Troupe.Reset();
	const int32 Real = Spots.IsEmpty() ? 0 : FMath::RandHelper(Spots.Num());
	for (int32 I = 0; I < Spots.Num(); ++I)
	{
		const FRotator Inward((Center - Spots[I]).GetSafeNormal2D().Rotation());
		if (I == Real)
		{
			PutOnFloor(*this, Spots[I]);
			SetActorRotation(Inward);
			Troupe.Add(this);
			continue;
		}
		const FTransform Place(Inward, Spots[I] + FVector(0., 0., UDuckFoxBody::HalfHeight + 2.));
		auto* Mirage = GetWorld()->SpawnActorDeferred<ADuckFoxMirage>(ADuckFoxMirage::StaticClass(), Place, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Mirage->Conjure(*this);
		Mirage->FinishSpawning(Place);
		Troupe.Add(Mirage);
	}
	for (int32 I = Troupe.Num() - 1; I > 0; --I) Troupe.Swap(I, FMath::RandHelper(I + 1));

	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Body->Strike(EDuckFoxPose::Prowl);
	Body->SetGone(false);
	Cry(TEXT("SFX_ShadowCast"), 1.1f);
	Timer = 1.35f;		// Time to look around
	TrickTime = 0.f;
}

void ADuckFoxBoss::TickMasquerade(float DeltaTime)
{
	if (Beat == 0)
	{
		if (Timer > 0.f) return;
		Beat = 1;
		Timer = .6f;
		GetCharacterMovement()->DisableMovement();
		Body->SetGone(true);
		return;
	}
	if (Beat == 1)
	{
		if (Timer > 0.f) return;
		Beat = 2;
		TakeTheStage();
		return;
	}

	TrickTime += DeltaTime;
	if (bFound)
	{
		EndMasquerade();
		Dashes.Reset();
		AddDamageMark(FoundBonus, FoundRest);
		Cry(TEXT("SFX_JackalBark"), 1.25f);
		MulticastSpawnVfx(Feet(), FLinearColor(.62f, .82f, 1.f), 60.f, 620.f, .5f, EDuckVfxShape::ShockwaveRing);
		FinishAttack(FoundRest);
		return;
	}
	if (Timer > 0.f) return;
	Troupe.RemoveAll([](const TWeakObjectPtr<ADuckEnemyCharacter>& Fox) { return !Fox.IsValid() || Fox->IsBurrowed(); });
	// Two rounds, then the smoke clears by itself.
	const bool bOver = Performance >= 2 * (MirageCount(BossPhase, DuckParty::Size(GetWorld())) + 1) || TrickTime > 12.f || Troupe.Num() < 2;
	if (bOver)
	{
		if (!Dashes.IsEmpty()) return;
		EndMasquerade();
		FinishAttack();
		return;
	}
	ADuckEnemyCharacter* Fox = Troupe[0].Get();
	Troupe.RemoveAt(0);
	Troupe.Add(Fox);
	++Performance;
	Timer = 1.30f - .1f * BossPhase;
	const ADuckPlayerCharacter* Prey = GetFocusTarget();
	AdvanceFocus();
	for (const ADuckPlayerCharacter* Player : LivingPlayers())
	{
		if (FVector::Dist2D(Prey->GetActorLocation(), Fox->GetActorLocation()) > 2100. &&
			FVector::Dist2D(Player->GetActorLocation(), Fox->GetActorLocation()) < FVector::Dist2D(Prey->GetActorLocation(), Fox->GetActorLocation())) Prey = Player;
	}
	if (!IsDashing(Fox) && !StartDashInternal(*Fox, Prey->GetActorLocation(), .85f, 750., MirageDashDamage, false, true)) Timer = .15f;
}

void ADuckFoxBoss::EndMasquerade()
{
	if (StageMark.IsValid()) StageMark->Destroy();
	StageMark.Reset();
	for (FDash& Dash : Dashes)
	{
		if (Dash.Mark.IsValid()) Dash.Mark->Destroy();
		EndDash(Dash);
	}
	Dashes.Reset();
	for (TActorIterator<ADuckFoxMirage> It(GetWorld()); It; ++It)
	{
		if (It->GetCaster() == this) It->Dispel();
	}
	Troupe.Reset();
	Body->SetGone(false);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	bFound = false;
	Attack = EDuckFoxAttack::None;
}

void ADuckFoxBoss::HandleMirageBurst(ADuckFoxMirage& Mirage, AActor* Striker)
{
	if (IsDead()) return;
	const FVector Ground = FeetOf(Mirage);
	SpawnBossHazard(Ground, BurstRadius, BurstDelay, 0.f, BurstDamage, EDuckHazardVisualStyle::SkyStrike, DuckTags::Damage_Fire, false, false, 0.f,
		TEXT("/Game/Duck/Audio/SFX_PufferBoom.SFX_PufferBoom"), 1.2f);
	// Three wisps answer the shot. One blast that catches several illusions gets a single answer.
	auto* Player = Cast<ADuckPlayerCharacter>(Striker);
	if (!Player || Player->IsDead() || Wisps.Num() >= 3) return;
	for (int32 I = -1; I <= 1; ++I)
	{
		const FVector From = Ground + FVector(0., 0., 190.);
		FRotator Way = (Player->GetActorLocation() - From).Rotation();
		Way.Yaw += 40.f * I;
		if (auto* Wisp = SpawnBossProjectile(From, Way, 700.f, WispDamage, DuckTags::Damage_Fire, EDuckProjectileStyle::Wisp, 1.7f, 0.f, 260.f, 0.f, 24.f, false, Player, 3.2f, 1.5f))
		{
			Wisp->HomingHeight = 0.f;
			Wisps.Add(Wisp);
		}
	}
}
