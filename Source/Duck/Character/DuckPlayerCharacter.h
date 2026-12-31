#pragma once

#include "CoreMinimal.h"
#include "Character/DuckCharacterBase.h"
#include "Character/DuckPlayerMovement.h"
#include "DuckPlayerCharacter.generated.h"

struct FDuckRegion;
class USpringArmComponent;
class UCameraComponent;
class ADuckPlayerState;
class ADuckReviveTotem;
class UDuckHeroEffects;

DECLARE_MULTICAST_DELEGATE_OneParam(FDuckOnPlayerLanded, const FHitResult&);

UCLASS()
class DUCK_API ADuckPlayerCharacter : public ADuckCharacterBase
{
	GENERATED_BODY()

public:
	ADuckPlayerCharacter(const FObjectInitializer& ObjectInitializer);

	UDuckPlayerMovement* GetDuckMovement() const;

#if WITH_DEV_AUTOMATION_TESTS
	int32 GetRescueCountForTesting() const { return RescueCount; }
#endif

	/** True when something this thick, moving from From to To, touches the visible duck (not its larger movement capsule). */
	bool IsBodyTouchedBy(const FVector& From, const FVector& To, float Thickness) const;

	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaTime) override;
	virtual void Landed(const FHitResult& Hit) override;

	virtual UDuckAbilitySystemComponent* GetDuckASC() const override;
	virtual UDuckAttributeSet* GetDuckAttributeSet() const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	FDuckOnPlayerLanded OnPlayerLanded;

	UFUNCTION(BlueprintCallable, Category = "Combat")
	FVector GetAimDirectionFromPoint(const FVector& StartPoint, float TraceDist = 8000.f) const;

	UFUNCTION(BlueprintCallable, Category = "Movement")
	void DoDuckJump();

	UFUNCTION(BlueprintCallable, Category = "Movement")
	void DoDuckJumpReleased();

	UFUNCTION(BlueprintCallable, Category = "Movement")
	void ToggleSprint();

	UFUNCTION(BlueprintCallable, Category = "Movement")
	void CancelSprint();

	UFUNCTION(BlueprintCallable, Category = "Movement")
	bool IsSprinting() const { return bIsSprinting; }

	UFUNCTION(Server, Reliable)
	void ServerSetSprinting(bool bNewSprinting);

	UFUNCTION(Server, Unreliable)
	void ServerCutJumpVelocity();

	/** The owner jumped in the air; the server makes the same jump. */
	UFUNCTION(Server, Reliable)
	void ServerAirJump(FVector_NetQuantize LaunchVelocity, bool bOverrideXY);

	/** A jump pad has thrown the owner. */
	UFUNCTION(Server, Reliable)
	void ServerPadFlight();

	/** How fast the owner was when they let the punch go, 0 to 1. */
	UFUNCTION(Server, Reliable)
	void ServerConfirmPunch(float Score);
	/** Uses the owner's reading if it arrived before the server threw the punch itself. */
	void ApplyConfirmedPunch();

	/** A launch that the owner and the server both make, so the owner is not corrected for the small difference. */
	void LaunchPredicted(const FVector& LaunchVelocity, bool bOverrideXY, bool bOverrideZ);

	// The special move everyone sees: the owner's own at once, the server's for the others
	EDuckMove GetShownMove() const;
	FVector GetShownHookPoint() const;
	bool IsShownChargingPunch() const;
	/** How strong the punch is that everyone sees, 0 to 1. While it is held ready: how strong it would be now. */
	float GetShownPunchScore() const;
	bool IsShownHovering() const;

	/** Server: hits every foe between two points once. Returns how many were hit. */
	int32 StrikeAlong(const FVector& From, const FVector& To, float Radius, float Scale, float ProcCoefficient, TSet<TWeakObjectPtr<AActor>>& Struck, const FVector& Knock);

	static constexpr int32 MaxDashCharges = 2;
	/** Attack Power dealt to each foe a dive touches */
	static constexpr float DiveDamageScale = 2.5f;

	UFUNCTION(BlueprintCallable, Category = "Movement")
	int32 GetDashCharges() const { return DashCharges; }

	UFUNCTION(BlueprintCallable, Category = "Movement")
	int32 GetMaxDashCharges() const { return MaxDashCharges; }

	UFUNCTION(BlueprintCallable, Category = "Movement")
	float GetDashRechargeRemaining() const { return DashRechargeTimer; }

	UFUNCTION(BlueprintCallable, Category = "Movement")
	float GetDashRechargeDuration() const;

	bool ConsumeDashCharge();
	void RestoreOneDashCharge();
	void RefillDashCharges();
	void ResetSandboxMovement();
	void AdvanceDashRecharge(float Seconds);
	FVector LastDashDirection = FVector::ZeroVector;
	void BeginPhaseDash(const FVector& Direction, float Speed, float Duration);

	// Hero-specific kit runtime state
	bool TryConsumePhantomChainReset();

	/** Ricochet: the next pull of the trigger fires this many quick rounds. Unused ones are gone after so many seconds, if any are given. */
	void LoadRollShots(int32 Count, float Seconds = 0.f);
	int32 GetRollShots() const { return RollShots; }
	/** 1 when the time to use them begins, 0 when they are lost */
	float GetRollShotsLeft() const;

	UFUNCTION(BlueprintCallable, Category = "Interaction")
	AActor* FindFocusedInteractable(FText& OutPrompt, int32& OutCost) const;

	UFUNCTION(BlueprintCallable, Category = "Health")
	void EnterDownedState(AActor* Killer);

	/** The film of an arrival shows this duck somewhere else for the next frame. Only a picture: the hero stands where they stand. */
	void PoseArrival(const FVector& Offset, const FRotator& Tumble, float WingSpread);
	void LandArrival();
	FVector GetArrivalOffset() const;
	/** The film shows everyone in their own colours. The gold of being safe comes when the player takes over. */
	void NoteFilm() { FilmFrame = GFrameCounter; }
	bool IsInFilm() const { return FilmFrame > 0 && GFrameCounter <= FilmFrame + 1; }

	/** The player left while downed. */
	void RemoveReviveTotem();
	/** The party moves on and takes a fallen friend along, still down. Their totem comes too. */
	void CarryFallen(const FVector& Place);

	UFUNCTION(BlueprintCallable, Category = "Health")
	void ReviveAtLocation(const FVector& Location);

	UFUNCTION(BlueprintCallable, Category = "Class")
	void RefreshVisualsFromClass();

	UFUNCTION(BlueprintCallable, Category = "Class")
	void RefreshEquippedWeaponVisual();

	/** Directional camera spring punch, trauma shake, and FOV punch for Wukong combat weight */
	UFUNCTION(BlueprintCallable, Category = "Camera")
	void PunchCamera(FVector ImpulseDir, float Strength, float ShakeDuration, float FovDelta = 0.f);

	UFUNCTION(Client, Unreliable)
	void ClientPunchCamera(FVector ImpulseDir, float Strength, float ShakeDuration, float FovDelta = 0.f);

	/** Sound and VFX everyone sees when this player uses their active item */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayItemUsed(FLinearColor Color, bool bHealing);

	/** Server-authoritative update for orbiting Aether Prism visuals */
	void SetReplicatedOrbitalState(int32 ReadyCount, FLinearColor Color);
	/** Matches the ready prism on clients even if the charge count was just spent. */
	FVector GetOrbitalLaunchLocation(int32 Index, int32 Count) const;

	UFUNCTION(BlueprintCallable, Category = "Synergy")
	int32 GetReplicatedOrbitalCount() const { return ReplicatedOrbitalCount; }

protected:
	UPROPERTY(ReplicatedUsing = OnRep_IsSprinting, BlueprintReadOnly, Category = "Movement")
	bool bIsSprinting = false;

	UPROPERTY(Replicated)
	EDuckMove ReplicatedMove = EDuckMove::None;
	UPROPERTY(Replicated)
	FVector_NetQuantize ReplicatedHookPoint;
	UPROPERTY(Replicated)
	bool bReplicatedHover = false;
	UPROPERTY(Replicated)
	uint8 ReplicatedPunchScore = 0;	// 0 to 255
	UPROPERTY(Replicated)
	bool bReplicatedPunchCharge = false;
	UPROPERTY(Replicated)
	int32 RollShots = 0;
	UPROPERTY(Replicated)
	double RollShotsEnd = 0.;	// Server time
	FTimerHandle RollShotTimer;

	UPROPERTY(VisibleAnywhere, Category = "Visuals")
	TObjectPtr<UDuckHeroEffects> HeroEffects;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Movement")
	int32 DashCharges = MaxDashCharges;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Movement")
	float DashRechargeTimer = 0.f;

	UPROPERTY(ReplicatedUsing = OnRep_OrbitalVisuals, BlueprintReadOnly, Category = "Synergy")
	int32 ReplicatedOrbitalCount = 0;

	UPROPERTY(ReplicatedUsing = OnRep_OrbitalVisuals, BlueprintReadOnly, Category = "Synergy")
	FLinearColor ReplicatedOrbitalColor = FLinearColor(0.68f, 0.42f, 1.0f, 1.f);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> OrbitalMeshComps;

	void UpdateWeaponMesh();
	virtual bool HasHeroRig() const override { return true; }

	FTransform GetOrbitalPose(int32 Index) const;

	int32 AirJumpsUsed = 0;
	float TimeSinceGrounded = 0.f;
	float JumpBufferRemaining = 0.f;
	bool bCanCoyoteJump = true;
	float CachedBaseMoveSpeed = 640.f;
	float SprintGraceTimer = 0.f;
	float ConfirmedPunch = 0.f;
	double ConfirmedPunchTime = -100.0;
	TSet<TWeakObjectPtr<AActor>> DiveStruck;
	FVector DiveFrom = FVector::ZeroVector;
	EDuckMove PoseMove = EDuckMove::None;
	float PoseTime = 0.f;
	float PoseWeight = 0.f;
	float WindWeight = 0.f;	// Fist drawn back
	float WindTime = 0.f;
	float FistPower = 0.f;	// Smoothed strength of the punch, for its size
	double PhantomChainWindowStart = -100.0;
	int32 PhantomChainResetsUsed = 0;

	bool bASCInitialized = false;

	FVector BaseSocketOffset = FVector(0.f, 70.f, 80.f);
	float BaseArmLength = 420.f;
	FVector CamPunchOffset = FVector::ZeroVector;
	FVector CamPunchVelocity = FVector::ZeroVector;
	float CamShakeRemaining = 0.f;
	float CamShakeDuration = 0.f;
	float CamShakeStrength = 0.f;
	float CamFovPunch = 0.f;
	bool bHiddenFromOwnCamera = false;

	UPROPERTY()
	TWeakObjectPtr<ADuckReviveTotem> ActiveReviveTotem;
	void PlaceReviveTotem(const FVector& Place);

	FVector ArrivalOffset = FVector::ZeroVector;
	FRotator ArrivalTumble = FRotator::ZeroRotator;
	float ArrivalWings = 0.f;
	uint64 ArrivalFrame = 0;
	uint64 FilmFrame = 0;

	/** Server: last place on firm ground away from any edge, where a fall off the island ends */
	TOptional<FVector> LastSafeLocation;
#if WITH_DEV_AUTOMATION_TESTS
	int32 RescueCount = 0;
#endif
	/** Time spent at the bottom of a pit with no way out on foot */
	float TrappedTime = 0.f;
	float SafeGroundTimer = 0.f;
	/** Server: signs that a hero is caught where the map knows nothing of, such as between rocks or behind a cave */
	FVector WedgeFrom = FVector::ZeroVector;
	FVector StrayFrom = FVector::ZeroVector;
	float WedgeTime = 0.f;
	float GroundTime = 0.f;
	float StrayTime = 0.f;

	UFUNCTION()
	void OnRep_IsSprinting();

	UFUNCTION()
	void OnRep_OrbitalVisuals();

	void UpdateOrbitalVisuals();

	virtual float GetExtraForwardLeanDegrees() const override { return bIsSprinting ? -6.f : 0.f; }
	virtual void ApplyEffectiveMoveSpeed(float BaseMoveSpeed) override;
	void WindFist(float DeltaTime, EDuckMove Move, FRotator& RigRot, FVector& WepLoc, FRotator& LeftWing, FRotator& RightWing);
	virtual void AddMovePose(float DeltaTime, FVector& RigLoc, FRotator& RigRot, FVector& WepLoc, FRotator& WepRot, FRotator& LeftWing, FRotator& RightWing) override;
	void ServerTickMoves();

	void UpdateFallRescue(float DeltaTime);
	bool IsCaught(float DeltaTime, const FDuckRegion* Region);
	FVector GetFallRescueLocation(bool bTrapped = false) const;

	void InitAbilityActorInfoFromPlayerState();
	void HandleOutOfHealth(AActor* InstigatorActor, AActor* Causer, float KillingDamage);
	void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation);
};
