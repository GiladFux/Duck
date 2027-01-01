#include "Character/DuckPlayerMovement.h"
#include "Character/DuckPlayerCharacter.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckAir
{
	// At running speed the duck answers the keys at once
	constexpr float Acceleration = 3600.f;
	constexpr float TurnRate = 5.f;
	constexpr float IdleBraking = 420.f;
	// Above running speed it keeps its momentum, losing a little to the air
	constexpr float Drag = 230.f;
	constexpr float DragPerSpeed = 0.13f;
	constexpr float FastTurnDegrees = 115.f;
	constexpr float ReverseBraking = 2600.f;
	constexpr float MaxMomentum = 6200.f;
	// Landing fast slides for a moment before the feet grip
	constexpr float SlideFriction = 1.9f;
	constexpr float SlideBraking = 900.f;

	constexpr float DiveFlipSeconds = 0.2f;
	constexpr float DiveAcceleration = 11000.f;
	constexpr float DiveSpeed = 4300.f;

	constexpr float HookArrival = 260.f;
	constexpr float HookGrip = 6.5f;
	constexpr float HookSteer = 0.65f;
	constexpr float HookRise = 0.55f;
}

/** Remembers which buttons were held, so the server and replays see the same ones. */
class FDuckSavedMove : public FSavedMove_Character
{
public:
	uint8 HeldButtons = 0;

	virtual void Clear() override
	{
		FSavedMove_Character::Clear();
		HeldButtons = 0;
	}
	virtual void SetMoveFor(ACharacter* C, float InDeltaTime, FVector const& NewAccel, FNetworkPredictionData_Client_Character& ClientData) override
	{
		FSavedMove_Character::SetMoveFor(C, InDeltaTime, NewAccel, ClientData);
		HeldButtons = CastChecked<UDuckPlayerMovement>(C->GetCharacterMovement())->HeldButtons;
	}
	virtual bool CanCombineWith(const FSavedMovePtr& NewMove, ACharacter* InCharacter, float MaxDelta) const override
	{
		const auto* Movement = CastChecked<UDuckPlayerMovement>(InCharacter->GetCharacterMovement());
		return HeldButtons == static_cast<const FDuckSavedMove*>(NewMove.Get())->HeldButtons
			&& Movement->Move == EDuckMove::None && !Movement->bChargingPunch
			&& FSavedMove_Character::CanCombineWith(NewMove, InCharacter, MaxDelta);
	}
	virtual uint8 GetCompressedFlags() const override
	{
		return FSavedMove_Character::GetCompressedFlags() | static_cast<uint8>(HeldButtons * FLAG_Custom_0);
	}
};

class FDuckPredictionData : public FNetworkPredictionData_Client_Character
{
public:
	explicit FDuckPredictionData(const UCharacterMovementComponent& Movement) : FNetworkPredictionData_Client_Character(Movement) {}
	virtual FSavedMovePtr AllocateNewMove() override { return MakeShared<FDuckSavedMove>(); }
};

FNetworkPredictionData_Client* UDuckPlayerMovement::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		const_cast<UDuckPlayerMovement*>(this)->ClientPredictionData = new FDuckPredictionData(*this);
	}
	return ClientPredictionData;
}

void UDuckPlayerMovement::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	HeldButtons = Flags / FSavedMove_Character::FLAG_Custom_0;
}

void UDuckPlayerMovement::SetHeld(EDuckHeld Button, bool bHeld)
{
	const uint8 Bit = static_cast<uint8>(Button);
	HeldButtons = bHeld ? (HeldButtons | Bit) : (HeldButtons & ~Bit);
}

FVector UDuckPlayerMovement::GetLookDirection() const
{
	return CharacterOwner ? CharacterOwner->GetControlRotation().Vector() : FVector::ForwardVector;
}

void UDuckPlayerMovement::SetMove(EDuckMove NewMove)
{
	const EDuckMove Old = Move;
	Move = NewMove;
	MoveTime = 0.f;
	TrustOwner(0.5f);
	if (Old != EDuckMove::None) OnMoveEnded.Broadcast(Old);
}

void UDuckPlayerMovement::StopMove()
{
	if (Move != EDuckMove::None) SetMove(EDuckMove::None);
}

void UDuckPlayerMovement::StartHook(const FVector& Point, AActor* Target)
{
	SetMove(EDuckMove::Hook);
	HookPoint = Point;
	HookTarget = Target;
	HookNearest = FVector::Dist(Point, GetActorLocation());
	HookStuck = 0.f;
	bHookTouchedGround = false;
	if (!IsFalling())
	{
		Velocity.Z = FMath::Max(Velocity.Z, 420.0);
		SetMovementMode(MOVE_Falling);
	}
}

void UDuckPlayerMovement::TickHook(float DeltaTime)
{
	if (const AActor* Target = HookTarget.Get())
	{
		const ADuckCharacterBase* Foe = Cast<ADuckCharacterBase>(Target);
		if (Foe && Foe->IsDead()) HookTarget.Reset();
		else HookPoint = Target->GetActorLocation() + FVector(0.f, 0.f, 55.f);
	}

	const FVector ToHook = HookPoint - GetActorLocation();
	const float Distance = ToHook.Size();
	if (Distance < HookNearest - 15.f)
	{
		HookNearest = Distance;
		HookStuck = 0.f;
	}
	else if (MoveTime > 0.45f)
	{
		HookStuck += DeltaTime;
	}

	if (Distance < DuckAir::HookArrival)
	{
		// Pop over the edge instead of flattening against the wall.
		Velocity *= 0.8f;
		Velocity.Z = FMath::Max(Velocity.Z, 460.0);
		StopMove();
		return;
	}
	if ((!IsHeld(EDuckHeld::Hook) && MoveTime > 0.08f) || MoveTime >= HookSeconds || HookStuck > 0.25f)
	{
		StopMove();
		return;
	}

	const FVector Pull = ToHook / Distance;
	const FVector Look = GetLookDirection();
	// The part of the look that points sideways bends the flight; the lift fades, which draws the arc.
	const FVector Steer = Look - Pull * FVector::DotProduct(Look, Pull);
	const float Rise = DuckAir::HookRise * FMath::Clamp(Distance / 1400.f, 0.f, 1.f) * (1.f - FMath::SmoothStep(0.f, 0.75f, MoveTime));
	FVector Direction = (Pull + Steer * DuckAir::HookSteer + FVector::UpVector * Rise).GetSafeNormal();

	if (!IsFalling())
	{
		bHookTouchedGround = true;
		SetMovementMode(MOVE_Falling);
		Velocity.Z = FMath::Max(Velocity.Z, 220.0);
	}
	if (bHookTouchedGround) Direction.Z = FMath::Max(Direction.Z, 0.1);
	Velocity = FMath::VInterpTo(Velocity, Direction * HookSpeed, DeltaTime, DuckAir::HookGrip);
}

void UDuckPlayerMovement::StartBurst(const FVector& Direction, float Speed, float Duration)
{
	StopMove();
	FVector Carried(Velocity.X, Velocity.Y, 0.f);
	// Speed against the dash would only shorten it.
	const float Against = FVector::DotProduct(Carried, Direction);
	if (Against < 0.f) Carried -= Direction * Against;

	SetMove(EDuckMove::Burst);
	BurstSeconds = Duration;
	BurstVelocity = (Carried + Direction * Speed).GetClampedToMaxSize(DuckAir::MaxMomentum);
	BurstExit = (Carried + Direction * Speed * 0.42f).GetClampedToMaxSize(DuckAir::MaxMomentum);
	BurstVelocity.Z = BurstExit.Z = FMath::Max(Velocity.Z, 0.0) * 0.5;
	Velocity = BurstVelocity;
}

bool UDuckPlayerMovement::CanDive() const
{
	return DiveWindow > 0.f && IsHeld(EDuckHeld::Dash) && Move != EDuckMove::Dive;
}

bool UDuckPlayerMovement::TakesJumpPress() const
{
	return Move == EDuckMove::Punch || Move == EDuckMove::Dive || CanDive();
}

void UDuckPlayerMovement::CutPhaseDash()
{
	// A dash that ends slows the duck down to a run. Cut short by another move it must not.
	const FName Dash(TEXT("Duck.PhaseDash"));
	if (const TSharedPtr<FRootMotionSource> Source = GetRootMotionSource(Dash))
	{
		Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity;
		RemoveRootMotionSource(Dash);
	}
}

void UDuckPlayerMovement::StartDive()
{
	const FVector Flat = (Move == EDuckMove::Burst ? BurstExit : FVector(Velocity.X, Velocity.Y, 0.f)).GetClampedToMaxSize2D(2100.f);
	DiveWindow = 0.f;
	CutPhaseDash();
	SetMove(EDuckMove::Dive);
	Velocity = FVector(Flat.X, Flat.Y, 640.f);
	SetMovementMode(MOVE_Falling);
}

void UDuckPlayerMovement::StartPunchCharge()
{
	bChargingPunch = true;
	PunchHeld = 0.f;
	if (CharacterOwner && CharacterOwner->IsLocallyControlled()) SetHeld(EDuckHeld::Punch, true);	// In the very first move already
}

void UDuckPlayerMovement::CancelPunchCharge()
{
	if (!bChargingPunch) return;
	bChargingPunch = false;
	if (CharacterOwner && CharacterOwner->IsLocallyControlled()) SetHeld(EDuckHeld::Punch, false);
	OnMoveEnded.Broadcast(EDuckMove::Punch);
}

void UDuckPlayerMovement::ConfirmPunchScore(float Score)
{
	PunchScore = FMath::Clamp(Score, 0.f, 1.f);
	PunchSpeed = FMath::Lerp(PunchMinSpeed, PunchMaxSpeed, PunchScore);
	PunchSeconds = FMath::Lerp(PunchMinSeconds, PunchMaxSeconds, PunchScore);
}

void UDuckPlayerMovement::StartPunch()
{
	// All the speed of this moment, whether it comes from running, a dash, a hook or a fall
	const float Speed = Velocity.Size();
	bChargingPunch = false;
	CutPhaseDash();
	DiveWindow = 0.f;
	PunchDirection = GetLookDirection();
	ConfirmPunchScore(ScorePunch(Speed));
	SetMove(EDuckMove::Punch);
	if (auto* Duck = Cast<ADuckPlayerCharacter>(CharacterOwner))
	{
		if (!Duck->HasAuthority()) Duck->ServerConfirmPunch(PunchScore);
		else if (!Duck->IsLocallyControlled()) Duck->ApplyConfirmedPunch();
	}
	if (!IsFalling())
	{
		PunchDirection.Z = FMath::Max(PunchDirection.Z, 0.06);
		PunchDirection.Normalize();
		SetMovementMode(MOVE_Falling);
	}
	Velocity = PunchDirection * PunchSpeed;
}

const FDuckJumpPad* UDuckPlayerMovement::FindPad(double Reach, double Height)
{
	if (!Land.IsValid())
	{
		if (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It) Land = *It;
	}
	const FDuckRegion* Region = Land.IsValid() ? Land->GetRegion() : nullptr;
	if (!Region) return nullptr;
	const FVector Feet = GetActorFeetLocation();
	return Region->Pads.FindByPredicate([&](const FDuckJumpPad& Pad)
	{
		return FVector::DistSquared2D(Pad.From, Feet) < FMath::Square(Reach) && FMath::Abs(Pad.From.Z - Feet.Z) < Height;
	});
}

void UDuckPlayerMovement::FollowOwnerFlight()
{
	// The owner may be a few steps ahead of what the server has heard
	const FDuckJumpPad* Pad = FindPad(900., 500.);
	if (!Pad) return;
	StartFlight(*Pad);
	// Until it has landed, wherever the server thinks the arc leads
	TrustOwner(Pad->GetSeconds() + .5f);
}

void UDuckPlayerMovement::StartFlight(const FDuckJumpPad& Pad)
{
	CutPhaseDash();
	SetMove(EDuckMove::Flight);
	// From where the feet are, so that every flight ends on the same spot
	FDuckJumpPad Arc = Pad;
	Arc.From = GetActorFeetLocation();
	FlightLaunch = Velocity = Arc.GetLaunch();
	SetMovementMode(MOVE_Falling);
	auto* Duck = Cast<ADuckPlayerCharacter>(CharacterOwner);
	if (!Duck) return;
	if (!Duck->HasAuthority()) Duck->ServerPadFlight();
	else
	{
		Duck->MulticastSpawnVfx(Pad.From + FVector(0., 0., 30.), FLinearColor(.35f, 1.f, .9f), 60.f, 330.f, .4f, EDuckVfxShape::ShockwaveRing);
		Duck->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_GaleCast.SFX_GaleCast"), Pad.From, .8f, 1.3f);
	}
}

void UDuckPlayerMovement::TickFlight(float DeltaTime)
{
	const FVector Expected = FlightLaunch - FVector(0., 0., FDuckJumpPad::Gravity * (MoveTime - DeltaTime));
	if (!IsFalling() && MoveTime > .05f)
	{
		// Feet on the ground grip at once
		Velocity = Velocity.GetClampedToMaxSize2D(GetMaxSpeed());
		PadRest = .35f;
		StopMove();
	}
	else if (HasRootMotionSources() || FVector::DistSquared(Velocity, Expected) > FMath::Square(150.))
	{
		// A jump, a dash, a blow or a wall. A little of the speed stays.
		const double Fall = Velocity.Z;
		Velocity = Velocity.GetClampedToMaxSize2D(1800.);
		Velocity.Z = Fall;
		PadRest = .35f;
		StopMove();
	}
}

void UDuckPlayerMovement::TickPunch(float DeltaTime)
{
	// The flight bends a little towards the camera, which cannot turn far.
	PunchDirection = FMath::VInterpNormalRotationTo(PunchDirection, GetLookDirection(), DeltaTime, 28.f);
	const bool bBlocked = MoveTime > 0.06f && Velocity.Size() < PunchSpeed * 0.4f;
	if (!IsFalling())
	{
		// Skim along the ground.
		PunchDirection.Z = 0.f;
		if (PunchDirection.Size2D() < 0.35) { StopMove(); return; }
		PunchDirection = PunchDirection.GetSafeNormal2D();
		PunchDirection.Z = 0.04f;
		SetMovementMode(MOVE_Falling);
	}
	if (bBlocked || MoveTime >= PunchSeconds)
	{
		Velocity = bBlocked ? FVector(0.f, 0.f, 260.f) : PunchDirection * FMath::Max(420.f, PunchSpeed * 0.55f);
		StopMove();
		return;
	}
	Velocity = PunchDirection * PunchSpeed;
}

void UDuckPlayerMovement::TickMove(float DeltaTime)
{
	const ADuckCharacterBase* Duck = Cast<ADuckCharacterBase>(CharacterOwner);
	const bool bJumpPressed = IsHeld(EDuckHeld::Jump) && !bJumpWasHeld;
	bJumpWasHeld = IsHeld(EDuckHeld::Jump);
	if (!Duck || Duck->IsDead())
	{
		DiveWindow = 0.f;
		CancelPunchCharge();
		StopMove();
		return;
	}

	if (bJumpPressed && CanDive())
	{
		StartDive();
	}
	else if (bJumpPressed && Move == EDuckMove::Punch)
	{
		// Jumping out of the punch keeps some of it, towards where the player looks now.
		Velocity = GetLookDirection() * PunchSpeed * 0.5f;
		Velocity.Z = FMath::Max(Velocity.Z, 380.0);
		SetMovementMode(MOVE_Falling);
		StopMove();
	}

	else if (bJumpPressed && (Move == EDuckMove::Hook || Move == EDuckMove::Burst))
	{
		// The jump itself was already launched; it only lets go here.
		if (Move == EDuckMove::Burst)
		{
			Velocity.X = BurstExit.X;
			Velocity.Y = BurstExit.Y;
		}
		StopMove();
	}

	PadRest = FMath::Max(0.f, PadRest - DeltaTime);
	// Only the owner decides when its feet are on a pad. A server that guesses takes off a step
	// too early or too late, loses the flight and then pulls the owner out of the air.
	if (Move == EDuckMove::None && PadRest <= 0.f && IsMovingOnGround() && CharacterOwner->IsLocallyControlled())
	{
		if (const FDuckJumpPad* Pad = FindPad(FDuckJumpPad::Radius, 90.)) StartFlight(*Pad);
	}

	DiveWindow = FMath::Max(0.f, DiveWindow - DeltaTime);
	MoveTime += DeltaTime;
	switch (Move)
	{
	case EDuckMove::Hook:
		TickHook(DeltaTime);
		break;
	case EDuckMove::Burst:
		Velocity = MoveTime < BurstSeconds ? BurstVelocity : BurstExit;
		if (MoveTime >= BurstSeconds || (!IsFalling() && MoveTime > 0.05f)) StopMove();
		break;
	case EDuckMove::Dive:
		if (!IsFalling() || MoveTime > 4.f) StopMove();
		break;
	case EDuckMove::Punch:
		TickPunch(DeltaTime);
		break;
	case EDuckMove::Flight:
		TickFlight(DeltaTime);
		break;
	default:
		break;
	}

	// The fist stays drawn through everything above, until the owner's time is up.
	if (bChargingPunch)
	{
		PunchHeld += DeltaTime;
		if (PunchHeld >= PunchStaleSeconds && !IsHeld(EDuckHeld::Punch)) StartPunch();
	}
}

void UDuckPlayerMovement::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	// Only the owner counts the half second, to the nearest frame. The move itself tells the server, so both throw in the same one.
	// Set anew every frame, since a correction from the server brings back older buttons.
	if (bChargingPunch && CharacterOwner && CharacterOwner->IsLocallyControlled())
	{
		SetHeld(EDuckHeld::Punch, PunchHeld + DeltaTime * 0.5f < PunchChargeSeconds);
	}
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

void UDuckPlayerMovement::PerformMovement(float DeltaTime)
{
	const bool bGuest = CharacterOwner && CharacterOwner->HasAuthority() && !CharacterOwner->IsLocallyControlled();
	if (bGuest && UpdatedComponent && MovedTo && FVector::DistSquared(*MovedTo, UpdatedComponent->GetComponentLocation()) > FMath::Square(1000.))
	{
		// The rift, a new stage or a rescue put this hero somewhere else. For the time of a round trip the guest still reports
		// the old place, and must be told instead of believed, or it would take the hero straight back there.
		DoubtSeconds = 1.5f;
		TrustSeconds = 0.f;
	}
	constexpr float LongestStep = 1.f / 60.f;
	const bool bSpecial = Move != EDuckMove::None || DiveWindow > 0.f || bChargingPunch;
	const int32 Steps = bSpecial ? FMath::Clamp(FMath::CeilToInt32(DeltaTime / LongestStep - 0.01f), 1, 30) : 1;
	for (int32 Step = 0; Step < Steps && HasValidData(); ++Step)
	{
		Super::PerformMovement(DeltaTime / Steps);
		if (Move != EDuckMove::None) OnMoveStep.Broadcast();
	}
	if (bGuest && UpdatedComponent) MovedTo = UpdatedComponent->GetComponentLocation();
}

void UDuckPlayerMovement::ServerMoveHandleClientError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& RelativeClientLocation,
	FMovementBaseInterfaceData* ClientMovementBaseInterfaceData, FName ClientBaseBoneName, uint8 ClientMovementMode)
{
	// The guest has arrived as well, so it can be believed again.
	if (DoubtSeconds > 0.f && UpdatedComponent && FVector::DistSquared(RelativeClientLocation, UpdatedComponent->GetComponentLocation()) < FMath::Square(300.)) DoubtSeconds = 0.f;
	Super::ServerMoveHandleClientError(ClientTimeStamp, DeltaTime, Accel, RelativeClientLocation, ClientMovementBaseInterfaceData, ClientBaseBoneName, ClientMovementMode);
}

void UDuckPlayerMovement::UpdateTrust(float DeltaTime)
{
	if (!CharacterOwner || !CharacterOwner->HasAuthority() || CharacterOwner->IsLocallyControlled()) return;
	TrustSeconds = FMath::Max(0.f, TrustSeconds - DeltaTime);
	DoubtSeconds = FMath::Max(0.f, DoubtSeconds - DeltaTime);
	const bool bTrust = DoubtSeconds <= 0.f && (Move != EDuckMove::None || TrustSeconds > 0.f);
	bIgnoreClientMovementErrorChecksAndCorrection = bTrust;
	bServerAcceptClientAuthoritativePosition = bTrust;
}

void UDuckPlayerMovement::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
	// A replay repeats moves that were already counted.
	if (!CharacterOwner || CharacterOwner->bClientUpdating) return;
	TickMove(DeltaSeconds);
	UpdateTrust(DeltaSeconds);
}

bool UDuckPlayerMovement::IsHovering() const
{
	return bCanHover && Move == EDuckMove::None && IsFalling() && IsHeld(EDuckHeld::Jump) && Velocity.Z < 0.f;
}

float UDuckPlayerMovement::GetGravityZ() const
{
	return Super::GetGravityZ() * (IsFalling() && Velocity.Z < -20. ? 2.1f / 1.45f : 1.f);
}

FVector UDuckPlayerMovement::NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const
{
	switch (Move)
	{
	case EDuckMove::Hook:
	case EDuckMove::Burst:
	case EDuckMove::Punch:
		return InitialVelocity;
	case EDuckMove::Flight:
		return InitialVelocity - FVector(0., 0., FDuckJumpPad::Gravity * DeltaTime);
	case EDuckMove::Dive:
		if (MoveTime > DuckAir::DiveFlipSeconds)
		{
			return FVector(InitialVelocity.X, InitialVelocity.Y,
				FMath::Max<double>(-DuckAir::DiveSpeed, InitialVelocity.Z - DuckAir::DiveAcceleration * DeltaTime));
		}
		break;
	default:
		break;
	}
	FVector Result = Super::NewFallVelocity(InitialVelocity, Gravity, DeltaTime);
	if (IsHovering()) Result.Z = FMath::Min<double>(-HoverFallSpeed, InitialVelocity.Z + 3400.f * DeltaTime);
	return Result;
}

void UDuckPlayerMovement::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	const bool bOwnRules = HasValidData() && !HasAnimRootMotion() && DeltaTime >= MIN_TICK_TIME
		&& CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy;
	const float Speed = Velocity.Size2D();
	const float Run = FMath::Max(GetMaxSpeed(), 1.f);

	if (bOwnRules && IsMovingOnGround() && Speed > Run * 1.08f)
	{
		TGuardValue<float> Grip(BrakingFriction, DuckAir::SlideFriction);
		Super::CalcVelocity(DeltaTime, Friction, bFluid, DuckAir::SlideBraking);
		return;
	}
	if (!bOwnRules || !IsFalling())
	{
		Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
		return;
	}
	if (Move == EDuckMove::Hook || Move == EDuckMove::Burst || Move == EDuckMove::Punch || Move == EDuckMove::Flight) return;

	FVector Flat(Velocity.X, Velocity.Y, 0.f);
	const FVector Wish = Acceleration.GetSafeNormal2D();
	if (Speed <= Run)
	{
		if (Wish.IsNearlyZero())
		{
			Flat = Flat.GetSafeNormal() * FMath::Max(0.f, Speed - DuckAir::IdleBraking * DeltaTime);
		}
		else
		{
			Flat -= (Flat - Wish * Speed) * FMath::Min(DeltaTime * DuckAir::TurnRate, 1.f);
			Flat += Wish * DuckAir::Acceleration * DeltaTime;
			Flat = Flat.GetClampedToMaxSize(Run);
		}
	}
	else
	{
		FVector Direction = Flat / Speed;
		float NewSpeed = Speed - (DuckAir::Drag + (Speed - Run) * DuckAir::DragPerSpeed) * DeltaTime;
		if (!Wish.IsNearlyZero())
		{
			const float Along = FVector::DotProduct(Wish, Direction);
			if (Along < -0.25f)
			{
				NewSpeed += DuckAir::ReverseBraking * Along * DeltaTime;
			}
			else
			{
				// The faster it flies, the wider it turns.
				Direction = FMath::VInterpNormalRotationTo(Direction, Wish, DeltaTime, DuckAir::FastTurnDegrees * FMath::Clamp(1500.f / Speed, 0.45f, 1.f));
			}
		}
		Flat = Direction * FMath::Max(Run, NewSpeed);
	}
	Velocity.X = Flat.X;
	Velocity.Y = Flat.Y;
}
