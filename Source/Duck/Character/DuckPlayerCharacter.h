#pragma once

#include "CoreMinimal.h"
#include "Character/DuckCharacterBase.h"
#include "DuckPlayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class ADuckPlayerState;
class ADuckReviveTotem;

DECLARE_MULTICAST_DELEGATE_OneParam(FDuckOnPlayerLanded, const FHitResult&);

UCLASS()
class DUCK_API ADuckPlayerCharacter : public ADuckCharacterBase
{
	GENERATED_BODY()

public:
	ADuckPlayerCharacter();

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

	static constexpr int32 MaxDashCharges = 2;
	static constexpr float BaseDashRechargeSeconds = 2.0f;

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

	// Hero-specific kit runtime state (Ironbeak Grapple, Ricochet Stealth/Crit, Solaris Hover, Vex Chain-Dash)
	void MarkGrappleSlingshot();
	bool HasRecentGrappleMomentum(float WindowSeconds = 1.5f) const;

	void ActivateStealthCloak(float Duration);
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool IsStealthCloaked() const { return bStealthCloaked; }
	bool HasGuaranteedNextCrit() const { return bGuaranteedNextCrit; }
	bool ConsumeGuaranteedNextCrit();

	void ActivateLowGravityHover(float Duration);
	bool TryConsumePhantomChainReset();

	UFUNCTION(BlueprintCallable, Category = "Interaction")
	AActor* FindFocusedInteractable(FText& OutPrompt, int32& OutCost) const;

	UFUNCTION(BlueprintCallable, Category = "Health")
	void EnterDownedState(AActor* Killer);

	/** The player left while downed. */
	void RemoveReviveTotem();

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

	UPROPERTY(ReplicatedUsing = OnRep_StealthCloak, BlueprintReadOnly, Category = "Combat")
	bool bStealthCloaked = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Movement")
	float LowGravityHoverRemaining = 0.f;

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
	double LastGrappleTime = -100.0;
	float StealthCloakRemaining = 0.f;
	bool bGuaranteedNextCrit = false;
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

	/** Server: last place on firm ground away from any edge, where a fall off the island ends */
	TOptional<FVector> LastSafeLocation;
	float SafeGroundTimer = 0.f;

	UFUNCTION()
	void OnRep_IsSprinting();

	UFUNCTION()
	void OnRep_StealthCloak();

	UFUNCTION()
	void OnRep_OrbitalVisuals();

	void UpdateOrbitalVisuals();

	virtual float GetExtraForwardLeanDegrees() const override { return bIsSprinting ? -6.f : 0.f; }
	virtual void ApplyEffectiveMoveSpeed(float BaseMoveSpeed) override;

	void UpdateFallRescue(float DeltaTime);
	FVector GetFallRescueLocation() const;

	void InitAbilityActorInfoFromPlayerState();
	void HandleOutOfHealth(AActor* InstigatorActor, AActor* Causer, float KillingDamage);
	void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation);
};
