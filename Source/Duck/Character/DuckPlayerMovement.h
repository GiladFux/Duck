#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "DuckPlayerMovement.generated.h"

/** A special movement that takes over the duck's velocity for a moment. */
UENUM()
enum class EDuckMove : uint8
{
	None,
	Hook,			// Tether Hook: pulled towards the anchor in an arc
	Burst,			// A dash in the air, on top of the speed the duck already had
	Dive,			// Flip up, then fall fast
	Punch,			// Flying with the punch
	Flight			// Thrown by a jump pad
};

/** Buttons the server has to know are held. They travel with every move, so no extra messages are needed. */
enum class EDuckHeld : uint8
{
	Jump = 1,
	Dash = 2,
	Hook = 4,
	Punch = 8	// The fist is still being drawn back. No button: the movement sets it itself.
};

DECLARE_MULTICAST_DELEGATE_OneParam(FDuckMoveEnded, EDuckMove);

/**
 * Movement of the players: keeps speed in the air instead of braking to walking speed, and runs Ironbeak's special moves.
 * Special moves run on the owning client and on the server inside the same character move. While one is running the
 * server takes the client's position, so a small difference between the two never pulls the player back.
 */
UCLASS()
class DUCK_API UDuckPlayerMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	// Hook
	static constexpr float HookSpeed = 3000.f;
	static constexpr float HookSeconds = 2.f;
	// Punch: weakest to strongest
	static constexpr float PunchMinSpeed = 600.f;
	static constexpr float PunchMaxSpeed = 3600.f;
	static constexpr float PunchMinSeconds = 0.2f;
	static constexpr float PunchMaxSeconds = 1.2f;
	/** The strongest punch needs this much speed when it goes off. The weakest begins at a standstill. */
	static constexpr float PunchTopSpeed = 2600.f;
	/** Above 1, each bit of speed is worth a little more than the one before. */
	static constexpr float PunchCurve = 1.3f;
	/** The fist is always drawn back for this long, then the punch goes off by itself. */
	static constexpr float PunchChargeSeconds = 0.5f;
	/** Moves from before the press may still reach the server after it. They must not set the punch off. */
	static constexpr float PunchStaleSeconds = 0.1f;
	/** How far the camera may turn left or right of the punch. */
	static constexpr float PunchLookDegrees = 30.f;
	/** Fall speed while hovering. */
	static constexpr float HoverFallSpeed = 190.f;

	void SetHeld(EDuckHeld Button, bool bHeld);
	bool IsHeld(EDuckHeld Button) const { return (HeldButtons & static_cast<uint8>(Button)) != 0; }

	EDuckMove GetMove() const { return Move; }
	float GetMoveTime() const { return MoveTime; }

	/** Runs on whichever side ends the move: the owner and the server both end it themselves. */
	FDuckMoveEnded OnMoveEnded;
	/** After each step of a special move. */
	FSimpleMulticastDelegate OnMoveStep;

	void StartHook(const FVector& Point, AActor* Target);
	const FVector& GetHookPoint() const { return HookPoint; }
	void StartBurst(const FVector& Direction, float Speed, float Duration);
	/** Draws back the fist while the duck runs, jumps and dashes on. After PunchChargeSeconds it flies. */
	void StartPunchCharge();
	/** Puts the fist down again without a punch. */
	void CancelPunchCharge();
	bool IsChargingPunch() const { return bChargingPunch; }
	/** Follows the arc of a jump pad exactly, until something else moves the duck. */
	void StartFlight(const struct FDuckJumpPad& Pad);
	/** Server: the owner has just been thrown by the pad it stands on. */
	void FollowOwnerFlight();
	/** The current move stops. The duck keeps the speed it has. */
	void StopMove();

	/** True while a held dash can still be turned into a dive by jumping. */
	bool CanDive() const;
	/** Opens the short window in which a jump turns this dash into a dive. */
	void AllowDive(float Seconds) { DiveWindow = Seconds; }
	/** True when the next jump press belongs to a special move: it starts a dive or cancels the flying punch. */
	bool TakesJumpPress() const;

	/** 0 for a punch thrown at a standstill, 1 for one thrown at PunchTopSpeed or faster. */
	float GetPunchScore() const { return PunchScore; }
	/** The same for a punch thrown at this speed */
	static float ScorePunch(float Speed) { return FMath::Pow(FMath::Clamp(Speed / PunchTopSpeed, 0.f, 1.f), PunchCurve); }
	FVector GetPunchDirection() const { return PunchDirection; }
	/** The owner's own reading of the speed, which is what the player felt. */
	void ConfirmPunchScore(float Score);

	bool bCanHover = false;
	bool IsHovering() const;

	/** Server: take the owner's position for this long instead of correcting it. */
	void TrustOwner(float Seconds) { TrustSeconds = FMath::Max(TrustSeconds, Seconds); }

	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	/** Crisp jumps: heavier on the way down. Asked in every small step, so a slow computer falls just as fast. */
	virtual float GetGravityZ() const override;
	virtual FVector NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const override;
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
	virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	/** Special moves run in steps of 1/60 s at most, so that a slow computer flies as far as a fast one. */
	virtual void PerformMovement(float DeltaTime) override;
	using Super::ServerMoveHandleClientError;
	virtual void ServerMoveHandleClientError(float ClientTimeStamp, float DeltaTime, const FVector& Accel, const FVector& RelativeClientLocation,
		FMovementBaseInterfaceData* ClientMovementBaseInterfaceData, FName ClientBaseBoneName, uint8 ClientMovementMode) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;

private:
	friend class FDuckSavedMove;

	void TickMove(float DeltaTime);
	void TickHook(float DeltaTime);
	void TickPunch(float DeltaTime);
	void TickFlight(float DeltaTime);
	/** The jump pad this close to the feet, if any */
	const struct FDuckJumpPad* FindPad(double Reach, double Height);
	void StartDive();
	void CutPhaseDash();
	void StartPunch();
	void SetMove(EDuckMove NewMove);
	void UpdateTrust(float DeltaTime);
	FVector GetLookDirection() const;

	EDuckMove Move = EDuckMove::None;
	uint8 HeldButtons = 0;
	bool bJumpWasHeld = false;
	float MoveTime = 0.f;
	float DiveWindow = 0.f;
	float TrustSeconds = 0.f;
	float DoubtSeconds = 0.f;	// Server: just teleported, so the owner's position is an old one
	TOptional<FVector> MovedTo;	// Server: where the last move of a guest ended

	FVector HookPoint = FVector::ZeroVector;
	TWeakObjectPtr<AActor> HookTarget;
	float HookNearest = 0.f;
	float HookStuck = 0.f;
	bool bHookTouchedGround = false;

	FVector BurstVelocity = FVector::ZeroVector;
	FVector BurstExit = FVector::ZeroVector;
	float BurstSeconds = 0.f;

	FVector FlightLaunch = FVector::ZeroVector;
	float PadRest = 0.f;	// Just thrown or landed
	TWeakObjectPtr<const class ADuckWorldBuilder> Land;

	FVector PunchDirection = FVector::ForwardVector;
	bool bChargingPunch = false;
	float PunchHeld = 0.f;
	float PunchScore = 0.f;
	float PunchSpeed = 0.f;
	float PunchSeconds = 0.f;
};
