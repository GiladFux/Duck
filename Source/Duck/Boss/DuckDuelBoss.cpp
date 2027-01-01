#include "Boss/DuckDuelBoss.h"
#include "Boss/DuckBossBody.h"
#include "Boss/DuckFoxMark.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Enemies/DuckEnemyAIController.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckDuel
{
	const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
	constexpr double Reach = ADuckWorldBuilder::BossFloorRadius - 420.;
	constexpr float FlinchDelay = .35f;		// All that a stun does to a boss
	constexpr float FlinchCooldown = 7.f;
}

void ADuckDuelBoss::Mount(UDuckBossBody* Made, float Radius, float HalfHeight)
{
	Body = Made;
	GetCapsuleComponent()->InitCapsuleSize(Radius, HalfHeight);
	GetCapsuleComponent()->CanCharacterStepUpOn = ECB_No;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetRelativeLocation(FVector(0.f, 0.f, -HalfHeight));
}

void ADuckDuelBoss::BeginPlay()
{
	Super::BeginPlay();
	OnRep_Form();
}

void ADuckDuelBoss::OnRep_Form()
{
	// The jointed body replaces the single mesh of the base class.
	SetActorScale3D(FVector::OneVector);
	SetStylizedColors(FLinearColor(.14f, .08f, .19f), GetSpellColor());
	StylizedRigRoot->SetHiddenInGame(true, true);
}

void ADuckDuelBoss::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority() && Reason == EEndPlayReason::Destroyed) ClearFight();
	Super::EndPlay(Reason);
}

void ADuckDuelBoss::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter)
{
	Super::InitBossForStage(StageIndex, ThreatLevel, InArenaCenter);
	PendingPhase = 1;
	bPhaseDue = false;
	Entrance = 0.f;
	bEnteringPhase = false;
	Body->SetStage(1);
	SetArena(0);
	Wait = 1.2f * RecoveryScale;
}

bool ADuckDuelBoss::IsBurrowed() const { return Body->IsGone() || Super::IsBurrowed(); }
void ADuckDuelBoss::PlayHitFlash(FLinearColor FlashColor) { Body->FlashHit(FlashColor); }

// ---------------------------------------------------------------- Damage, phases and death

void ADuckDuelBoss::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	ADuckEnemyCharacter::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);
	if (!HasAuthority() || IsDead() || BossPhase >= GetPhases()) return;
	// A huge hit stops at the next phase, so none is ever skipped. It begins on the next frame.
	const float Floor = FMath::Max(1.f, AttributeSet->GetMaxHealth() * PhaseStarts()[BossPhase - 1]);
	if (AttributeSet->GetHealth() > Floor) return;
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Floor);
	bPhaseDue = true;
}

void ADuckDuelBoss::ForcePhase(int32 Phase)
{
	if (!HasAuthority() || Phase <= BossPhase || Phase > GetPhases()) return;
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth() * PhaseStarts()[Phase - 2]);
	BossPhase = Phase - 1;
	bPhaseDue = true;
}

void ADuckDuelBoss::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;
	ClearFight();
	Attack = 0;
	Entrance = 0.f;
	bEnteringPhase = false;
	Super::HandleEnemyDeath(KillerActor, Causer, KillingDamage);
	Body->Strike(DeathPose(), DeathSeconds());
	SetLifeSpan(DeathSeconds() + .8f);
}

void ADuckDuelBoss::StopMoves()
{
	if (bDashing || bLeaping)
	{
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		if (!IsDead()) GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	}
	bDashing = bLeaping = false;
	MoveThen = nullptr;
}

void ADuckDuelBoss::ClearFight()
{
	Steps.Reset();
	Waves.Reset();
	if (bLeaping)
	{
		FVector Floor;
		if (FindRoom(GetActorLocation(), Floor)) PutOnFloor(Floor);
	}
	StopMoves();
	for (const auto& Mark : Marks) if (Mark.IsValid()) Mark->Destroy();
	Marks.Reset();
	for (TActorIterator<ADuckHazardZone> It(GetWorld()); It; ++It) if (It->GetOwner() == this) It->Destroy();
	for (TActorIterator<ADuckProjectile> It(GetWorld()); It; ++It) if (It->GetOwner() == this) It->Destroy();
	ClearKind();
}

void ADuckDuelBoss::ResetMove(float Delay)
{
	Super::ResetMove(Delay);
	ClearFight();
	Attack = 0;
	bResting = false;
	Entrance = 0.f;
	bEnteringPhase = false;
	Wait = Delay;
	Body->SetGone(false);
	Body->Strike(0);
}

// ---------------------------------------------------------------- The fight

void ADuckDuelBoss::After(float Seconds, TFunction<void()> Work) { Steps.Add({Seconds, MoveTemp(Work)}); }

bool ADuckDuelBoss::ForceAttack(int32 Next)
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	if (!HasAuthority() || !Target) return false;
	ResetMove(.1f);
	Entrance = 0.f;
	bEnteringPhase = false;
	Attack = Next;
	Time = 0.f;
	if (BeginAttack(Next, *Target)) return true;
	ResetMove(.1f);
	return false;
}

void ADuckDuelBoss::FinishAttack(float Rest)
{
	Steps.Reset();
	StopMoves();
	LastAttack = Attack;
	Attack = 0;
	AdvanceFocus();
	bResting = Rest > 0.f;
	Wait = (bResting ? Rest : Pause()) * RecoveryScale;
	if (!bResting) Body->Strike(0);
}

FString ADuckDuelBoss::GetTell() const
{
	if (Attack) return DescribeAttack();
	return bResting ? TEXT("WORN OUT  ·  STRIKE") : FString();
}

void ADuckDuelBoss::Hold()
{
	if (!HasAuthority()) return;
	ResetMove(.5f);
	bHeld = true;
	Body->SetGone(true);
	// Without collision he would fall through the floor.
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_None);
	AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 3600.f, 1.f);
}

void ADuckDuelBoss::Release(bool bSeen)
{
	if (!HasAuthority() || !bHeld || IsDead()) return;
	bHeld = false;
	AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
	Body->SetGone(false);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Wait = .9f;
	Time = 0.f;
	Appear(bSeen);
	ForceNetUpdate();
}

void ADuckDuelBoss::TickFight(float DeltaTime)
{
	if (bHeld) return;
	if (AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Stunned));
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now >= NextFlinch)
		{
			NextFlinch = Now + DuckDuel::FlinchCooldown;
			if (!Attack) Wait += DuckDuel::FlinchDelay;
		}
	}

	if (bPhaseDue)
	{
		bPhaseDue = false;
		Entrance = 0.f;
		bEnteringPhase = false;
		ClearFight();
		Attack = 0;
		bResting = false;
		Body->SetGone(false);
		++BossPhase;
		Body->SetStage(BossPhase);
		Entrance = FMath::Max(0.f, BeginPhase(BossPhase));
		bEnteringPhase = Entrance > 0.f;
		if (Entrance > 0.f) AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Invulnerable, Entrance, 1.f);
		Time = 0.f;
		ForceNetUpdate();
	}

	TickWaves(DeltaTime);
	if (IsDead()) return;
	TickArena(DeltaTime);
	if (IsDead()) return;
	TickKind(DeltaTime);
	if (IsDead()) return;
	TickDash(DeltaTime);
	if (IsDead()) return;
	TickLeap(DeltaTime);
	if (IsDead()) return;
	Time += DeltaTime;

	// Steps may add more steps, or end the attack.
	for (int32 Guard = 0; Guard < 64 && !Steps.IsEmpty(); ++Guard)
	{
		int32 First = 0;
		for (int32 I = 1; I < Steps.Num(); ++I) if (Steps[I].At < Steps[First].At) First = I;
		if (Steps[First].At > Time) break;
		const TFunction<void()> Work = MoveTemp(Steps[First].Work);
		Steps.RemoveAt(First);
		Work();
		if (IsDead()) return;
	}

	const bool bLeavingEntrance = bEnteringPhase;
	if (bLeavingEntrance)
	{
		Entrance = FMath::Max(0.f, Entrance - DeltaTime);
		if (Entrance > 0.f || IsMoving() || !Steps.IsEmpty()) return;
		bEnteringPhase = false;
		Body->Strike(0);
		// An interrupted leap or skate must not leave the next phase with movement disabled.
		if (GetCharacterMovement()->MovementMode == MOVE_None)
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Wait = Form == EDuckBossForm::Malcor ? .15f : 0.f;
	}
	if (Attack)
	{
		if (Steps.IsEmpty() && !IsMoving()) FinishAttack();
		return;
	}

	ADuckPlayerCharacter* Target = GetFocusTarget();
	if (!Target) return;
	Wait -= DeltaTime;
	if (bResting)
	{
		if (Wait > 0.f) return;
		bResting = false;
		Body->Strike(0);
		Wait = .1f;
	}
	// Veil's opening spells only need the floor under their marks. Start them on the
	// transition beat even if her capsule is still settling after a knockback.
	const bool bCastOnExit = bLeavingEntrance && Form == EDuckBossForm::Eclipse;
	if (Wait <= 0.f && (bCastOnExit || GetCharacterMovement()->IsMovingOnGround()))
	{
		const int32 Next = PickAttack(*Target, FVector::Dist2D(GetActorLocation(), Target->GetActorLocation()));
		if (Next)
		{
			GetCharacterMovement()->StopMovementImmediately();
			Attack = Next;
			Time = 0.f;
			if (BeginAttack(Next, *Target)) { ForceNetUpdate(); return; }
			Steps.Reset();
			StopMoves();
			Attack = 0;
			LastAttack = Next;
		}
		Wait = .12f;
	}
	Stalk(*Target, DeltaTime);
}

void ADuckDuelBoss::Stalk(ADuckPlayerCharacter& Target, float DeltaTime)
{
	Face(Target.GetActorLocation(), DeltaTime, 8.f);
	const FVector To = Target.GetActorLocation() - GetActorLocation();
	if (To.Size2D() < GetCapsuleComponent()->GetScaledCapsuleRadius() + 240.) return;
	FVector Way = To.GetSafeNormal2D();
	if (auto* AI = Cast<ADuckEnemyAIController>(GetController())) Way = AI->GetSteeredDirection(DeltaTime, Target.GetActorLocation(), Way);
	AddMovementInput(Way, 1.f);
}

// ---------------------------------------------------------------- Moves

void ADuckDuelBoss::Face(const FVector& Point, float DeltaTime, float Rate)
{
	const FVector To = (Point - GetActorLocation()).GetSafeNormal2D();
	if (!To.IsNearlyZero()) SetActorRotation(FMath::RInterpTo(GetActorRotation(), To.Rotation(), DeltaTime, Rate));
}

void ADuckDuelBoss::FaceNow(const FVector& Point)
{
	const FVector To = (Point - GetActorLocation()).GetSafeNormal2D();
	if (!To.IsNearlyZero()) SetActorRotation(To.Rotation());
}

void ADuckDuelBoss::PutOnFloor(const FVector& Floor)
{
	SetActorLocation(Floor + FVector(0., 0., GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.), false, nullptr, ETeleportType::TeleportPhysics);
}

bool ADuckDuelBoss::Dash(const FVector& To, float Windup, float InSpeed, float HalfWidth, float Damage, TFunction<void()> Then, bool bWarn)
{
	if (IsMoving()) return false;
	const FVector From = Feet();
	const FVector Way = (To - From).GetSafeNormal2D();
	if (Way.IsNearlyZero()) return false;
	const double Length = ClearPath(From, Way, FVector::Dist2D(From, To));
	if (Length < 200.) return false;
	bDashing = true;
	MoveFrom = From;
	MoveTo = From + Way * Length;
	MoveLength = Length;
	MoveWindup = Windup;
	MoveSpeed = InSpeed;
	MoveWidth = HalfWidth;
	MoveDamage = Damage;
	MoveAge = 0.f;
	MoveThen = MoveTemp(Then);
	Passed.Reset();
	GetCharacterMovement()->StopMovementImmediately();
	SetActorRotation(Way.Rotation());
	if (bWarn && Windup > 0.f) WarnLane(From, MoveTo, HalfWidth, Windup);
	return true;
}

void ADuckDuelBoss::TickDash(float DeltaTime)
{
	if (!bDashing) return;
	if (MoveWindup > 0.f)
	{
		MoveWindup -= DeltaTime;
		if (MoveWindup > 0.f) return;
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		GetCharacterMovement()->SetMovementMode(MOVE_None);
	}
	else if (MoveAge == 0.f)
	{
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		GetCharacterMovement()->SetMovementMode(MOVE_None);
	}
	MoveAge += DeltaTime;
	const FVector Way = (MoveTo - MoveFrom).GetSafeNormal2D();
	const double Gone = FMath::Min(MoveLength, double(MoveAge) * MoveSpeed);
	const FVector From = Feet();
	FVector To = MoveFrom + Way * Gone;
	FVector Floor;
	if (FindFloor(To, Floor)) To = Floor;
	PutOnFloor(To);
	if (MoveDamage > 0.f) for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		if (Passed.Contains(Player)) continue;
		const float Thick = FMath::Max(20.f, MoveWidth - 40.f);
		if (!Player->IsBodyTouchedBy(From + FVector(0., 0., 60.), To + FVector(0., 0., 60.), Thick) &&
			!Player->IsBodyTouchedBy(From + FVector(0., 0., 200.), To + FVector(0., 0., 200.), Thick)) continue;
		Passed.Add(Player);
		FVector Aside = (Player->GetActorLocation() - From).GetSafeNormal2D();
		Aside = (Aside - Way * FVector::DotProduct(Aside, Way) * .6).GetSafeNormal2D();
		Hurt(*Player, MoveDamage, Aside * 600. + FVector(0., 0., 250.));
		if (IsDead()) return;
	}
	if (Gone < MoveLength - KINDA_SMALL_NUMBER) return;
	const TFunction<void()> Then = MoveTemp(MoveThen);
	StopMoves();
	if (Then) Then();
}

bool ADuckDuelBoss::Leap(const FVector& To, float Seconds, float Height, TFunction<void()> Then)
{
	FVector Floor;
	if (IsMoving() || !FindRoom(To, Floor)) return false;
	bLeaping = true;
	MoveFrom = Feet();
	MoveTo = Floor;
	MoveAge = 0.f;
	MoveSeconds = FMath::Max(.1f, Seconds);
	MoveHeight = Height;
	MoveThen = MoveTemp(Then);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_None);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	FaceNow(Floor);
	return true;
}

void ADuckDuelBoss::TickLeap(float DeltaTime)
{
	if (!bLeaping) return;
	MoveAge += DeltaTime;
	const double X = FMath::Min(1., double(MoveAge) / MoveSeconds);
	PutOnFloor(FMath::Lerp(MoveFrom, MoveTo, X) + FVector(0., 0., 4. * X * (1. - X) * MoveHeight));
	if (X < 1.) return;
	const TFunction<void()> Then = MoveTemp(MoveThen);
	StopMoves();
	if (Then) Then();
}

bool ADuckDuelBoss::Blink(const FVector& To)
{
	FVector Floor;
	if (IsMoving() || !FindRoom(To, Floor)) return false;
	GetCharacterMovement()->StopMovementImmediately();
	PutOnFloor(Floor);
	ForceNetUpdate();
	return true;
}

// ---------------------------------------------------------------- Blows

void ADuckDuelBoss::Hurt(ADuckPlayerCharacter& Player, float Damage, const FVector& Push)
{
	const bool bSafe = Player.GetDuckASC() && Player.GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable);
	AbilitySystemComponent->ApplyDamageToTarget(&Player, 0.f, Damage, GetBossElementTag(), 0.f, this);
	if (bSafe || Player.IsDead() || Push.IsZero()) return;
	Player.LaunchCharacter(Push, true, true);
	Player.ClientPunchCamera(Push.GetSafeNormal2D(), 6.f, .14f);
}

int32 ADuckDuelBoss::HitFan(const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Height, float Damage, float Push)
{
	int32 Hits = 0;
	const FVector Forward = Facing.GetSafeNormal2D();
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const FVector To = Player->GetCharacterMovement()->GetActorFeetLocation() - Center;
		if (To.Size2D() > Radius + 25. || To.Z > Height || To.Z < -160.) continue;
		if (To.Size2D() > 90. && HalfAngle < 180.f && FVector::DotProduct(To.GetSafeNormal2D(), Forward) < FMath::Cos(FMath::DegreesToRadians(HalfAngle))) continue;
		if (!HasSight(Center + FVector(0., 0., 90.), *Player)) continue;
		++Hits;
		const FVector Away = To.Size2D() > 1. ? To.GetSafeNormal2D() : Forward;
		Hurt(*Player, Damage, Push > 0.f ? Away * Push + FVector(0., 0., 240.) : FVector::ZeroVector);
		if (IsDead()) break;
	}
	return Hits;
}

int32 ADuckDuelBoss::HitLane(const FVector& From, const FVector& To, float HalfWidth, float Height, float Damage, float Push)
{
	int32 Hits = 0;
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const FVector Foot = Player->GetCharacterMovement()->GetActorFeetLocation();
		const FVector Near = FMath::ClosestPointOnSegment(FVector(Foot.X, Foot.Y, 0.), FVector(From.X, From.Y, 0.), FVector(To.X, To.Y, 0.));
		if (FVector::Dist2D(Foot, Near) > HalfWidth + 25. || Foot.Z - From.Z > Height || Foot.Z - From.Z < -160.) continue;
		if (!HasSight(FVector(Near.X, Near.Y, From.Z + 90.), *Player)) continue;
		++Hits;
		const FVector Away = (Foot - Near).GetSafeNormal2D();
		Hurt(*Player, Damage, Push > 0.f ? Away * Push + FVector(0., 0., 240.) : FVector::ZeroVector);
		if (IsDead()) break;
	}
	return Hits;
}

void ADuckDuelBoss::Shockwave(const FVector& Center, float From, float To, float WaveSpeed, float Damage, float Delay)
{
	Waves.Add({Center, From, To, WaveSpeed, Damage, Delay, false, {}});
}

void ADuckDuelBoss::TickWaves(float DeltaTime)
{
	for (int32 I = Waves.Num() - 1; I >= 0; --I)
	{
		FWave& Wave = Waves[I];
		Wave.Delay -= DeltaTime;
		if (Wave.Delay > 0.f) continue;
		if (!Wave.bShown)
		{
			Wave.bShown = true;
			Marks.Add(ADuckFoxMark::Wave(*this, Wave.Center, Wave.Radius, Wave.Last, (Wave.Last - Wave.Radius) / Wave.Speed));
		}
		const float Before = Wave.Radius;
		Wave.Radius += Wave.Speed * DeltaTime;
		const FVector Center = Wave.Center;
		const float Damage = Wave.Damage;
		for (ADuckPlayerCharacter* Player : LivingPlayers())
		{
			const FVector To = Player->GetCharacterMovement()->GetActorFeetLocation() - Center;
			const double Distance = To.Size2D();
			if (Wave.Passed.Contains(Player) || Distance < Before - 30. || Distance > Wave.Radius + 10.) continue;
			Wave.Passed.Add(Player);
			if (FMath::Abs(To.Z) > 55. || !HasSight(Center + FVector(0., 0., 85.), *Player)) continue;
			Hurt(*Player, Damage, To.GetSafeNormal2D() * 420. + FVector(0., 0., 230.));
			if (IsDead() || !Waves.IsValidIndex(I)) return;
		}
		if (Wave.Radius >= Wave.Last) Waves.RemoveAt(I);
	}
}

/** Lava, storm walls and whatever else the arena has turned into */
void ADuckDuelBoss::TickArena(float DeltaTime)
{
	ArenaTick -= DeltaTime;
	if (ArenaTick > 0.f) return;
	ArenaTick = .5f;
	for (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It; ++It) for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		if (It->IsArenaDeadly(Player->GetCharacterMovement()->GetActorFeetLocation())) Hurt(*Player, .22f);
		if (IsDead()) return;
	}
}

void ADuckDuelBoss::WarnFan(const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Seconds)
{
	Marks.RemoveAll([](const auto& Mark) { return !Mark.IsValid(); });
	Marks.Add(ADuckFoxMark::Fan(*this, Center, Facing, Radius, HalfAngle, Seconds));
}

void ADuckDuelBoss::WarnLane(const FVector& From, const FVector& To, float HalfWidth, float Seconds)
{
	Marks.RemoveAll([](const auto& Mark) { return !Mark.IsValid(); });
	Marks.Add(ADuckFoxMark::Lane(*this, From, To, HalfWidth, Seconds));
}

// ---------------------------------------------------------------- Ground

FVector ADuckDuelBoss::Feet() const { return GetCharacterMovement()->GetActorFeetLocation(); }

bool ADuckDuelBoss::FindFloor(const FVector& Point, FVector& OutFloor) const
{
	return ProjectToBossFloor(Point, OutFloor) && FMath::Abs(OutFloor.Z - FloorZ()) < 130.;
}

bool ADuckDuelBoss::FindRoom(const FVector& Near, FVector& OutFloor) const
{
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FVector Middle = Near;
	if (FVector::Dist2D(Middle, ArenaCenter) > DuckDuel::Reach)
	{
		const FVector Out = (Middle - ArenaCenter).GetSafeNormal2D() * DuckDuel::Reach;
		Middle = FVector(ArenaCenter.X + Out.X, ArenaCenter.Y + Out.Y, Middle.Z);
	}
	for (int32 Ring = 0; Ring < 7; ++Ring) for (int32 I = 0; I < (Ring ? 8 : 1); ++I)
	{
		FVector Floor;
		const FVector Spot = Middle + FRotator(0., I * 45. + Ring * 20., 0.).Vector() * Ring * 130.;
		if (FVector::Dist2D(Spot, ArenaCenter) > DuckDuel::Reach + 5. || !FindFloor(Spot, Floor)) continue;
		if (GetWorld()->OverlapAnyTestByObjectType(Floor + FVector(0., 0., Half + 14.), FQuat::Identity, DuckDuel::Walls, FCollisionShape::MakeCapsule(Radius, Half - 10.f))) continue;
		OutFloor = Floor;
		return true;
	}
	return false;
}

double ADuckDuelBoss::ClearPath(const FVector& From, const FVector& Direction, double Wanted) const
{
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Lift(0., 0., Half + 18.);
	FHitResult Wall;
	if (GetWorld()->SweepSingleByObjectType(Wall, From + Lift, From + Lift + Direction * Wanted, FQuat::Identity, DuckDuel::Walls, FCollisionShape::MakeCapsule(Radius + 4.f, Half - 15.f)))
	{
		Wanted = Wall.bStartPenetrating ? 0. : FMath::Max(0., Wall.Distance - 40.);
	}
	double Run = 0.;
	while (Run < Wanted)
	{
		const double Next = FMath::Min(Run + 150., Wanted);
		const FVector Point = From + Direction * Next;
		FVector Floor;
		if (FVector::Dist2D(Point, ArenaCenter) > DuckDuel::Reach && FVector::Dist2D(Point, ArenaCenter) > FVector::Dist2D(From, ArenaCenter)) break;
		if (!FindFloor(Point, Floor)) break;
		Run = Next;
	}
	return Run;
}

bool ADuckDuelBoss::HasSight(const FVector& From, const ADuckPlayerCharacter& Player) const
{
	return !GetWorld()->LineTraceTestByObjectType(From, Player.GetActorLocation(), DuckDuel::Walls);
}

TArray<ADuckPlayerCharacter*> ADuckDuelBoss::LivingPlayers() const
{
	TArray<ADuckPlayerCharacter*> Living;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It) if (!It->IsDead()) Living.Add(*It);
	return Living;
}

FVector ADuckDuelBoss::Lead(const ADuckPlayerCharacter& Player, float Seconds) const
{
	const FVector Way = Player.GetVelocity() * Seconds;
	return Player.GetCharacterMovement()->GetActorFeetLocation() + FVector(Way.X, Way.Y, 0.).GetClampedToMaxSize(900.);
}

void ADuckDuelBoss::SetArena(uint8 Act)
{
	for (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It; ++It) It->SetArenaAct(Act);
}

void ADuckDuelBoss::Cry(const TCHAR* Sound, float Pitch, float Volume)
{
	MulticastWorldSfx(FName(FString::Printf(TEXT("/Game/Duck/Audio/%s.%s"), Sound, Sound)), GetActorLocation(), Volume, Pitch);
}
