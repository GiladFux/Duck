#pragma once

#include "CoreMinimal.h"
#include "GAS/DuckProc.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.h"
#include "DuckProjectile.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UNiagaraComponent;
class UMaterialInstanceDynamic;

UCLASS()
class DUCK_API ADuckProjectile : public AActor
{
	GENERATED_BODY()

public:
	ADuckProjectile();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USphereComponent> CollisionComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> MeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> MovementComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UNiagaraComponent> TrailVfxComp;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float FlatDamage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float AttackPowerScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float ProcCoefficient = 1.0f;

	// Clients use the damage type to pick the impact effect.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Projectile")
	FGameplayTag ElementTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	int32 RemainingPierces = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float ExplosionRadius = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_Team, Category = "Projectile")
	bool bFriendlyToPlayers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ProjectileColor, Category = "Projectile")
	FLinearColor ProjectileColor = FLinearColor(0.2f, 0.85f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_VisualStyle, Category = "Projectile")
	EDuckProjectileStyle VisualStyle = EDuckProjectileStyle::Bolt;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_VisualStyle, Category = "Projectile")
	float VisualScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float HomingTurnRate = 0.f;

	UPROPERTY()
	TWeakObjectPtr<AActor> HomingTarget;

	/** Where on the target a homing shot aims, measured from its centre. */
	float HomingHeight = 50.f;

	// Server-side boss / creative spell trajectory fields
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Trajectory")
	float LateralCurveRate = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Trajectory")
	float SpeedAccel = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Trajectory")
	float CurveFadeDuration = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Trajectory")
	bool bChillOnHit = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Trajectory")
	float CustomEnemyHitRadius = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Trajectory")
	float HomingMaxDuration = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Projectile|Hero")
	bool bSpinHorizontal = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Hero")
	float BounceDamageRamp = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Hero")
	bool bGuaranteedCrit = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Hero")
	bool bBackstabCrit = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Hero")
	float BioLeechHeal = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile|Hero")
	float BioLeechChilledHeal = 0.f;

	// Server-side composable synergy runtime fields
	uint8 SynergyGeneration = 0; // Hard cap: max 2
	int32 RemainingBounces = 0;
	float BounceRange = 750.f;
	int32 SplitCount = 0;
	float SplitDamageRatio = 0.55f;
	float SplitProcCoefficient = 0.f;
	FDuckProcChain ProcChain;		// Relics that led to this shot
	FName SourceRelic;				// The relic that fired it. None for a hero's own attack.
	int32 RelicPierces = 0;			// The last pierces of a hero's own shot come from Kingfisher Beak
	float SawProcCoefficient = 0.f;	// Pulses of a hovering scythe
	float ChillDuration = 0.f;
	float SlowFraction = 0.35f;		// Move speed removed while ChillDuration lasts

	// Echoing Armory weapon shots (server-side)
	float PullSpeed = 0.f;		// Drags smaller foes toward the impact
	float StunDuration = 0.f;	// Stuns smaller foes it hits
	bool bHugGround = false;	// Follows slopes instead of flying straight

	// Volt Coil: the orb pierces everything on its way and ends here (server-side)
	TWeakObjectPtr<AActor> FinalTarget;

	void ConfigureProjectile(
		AActor* InInstigator,
		float InFlatDamage,
		float InAttackPowerScale,
		float InSpeed,
		FLinearColor InColor,
		bool bInFriendlyToPlayers,
		FGameplayTag InElementTag,
		float InProcCoeff = 1.0f,
		int32 InPierce = 0,
		float InExplosionRadius = 0.f,
		AActor* InHomingTarget = nullptr);

	void ApplySynergyConfig(
		EDuckProjectileStyle InStyle,
		float InVisualScale,
		uint8 InGeneration,
		int32 InBounces,
		int32 InSplits,
		float InHomingTurnRate,
		float InChillDuration);

	void ConfigureBossTrajectory(
		EDuckProjectileStyle InStyle,
		float InVisualScale,
		float InLateralCurveRate = 0.f,
		float InSpeedAccel = 0.f,
		float InCurveFadeDuration = 0.f,
		float InCustomEnemyHitRadius = 0.f,
		bool bInChillOnHit = false,
		AActor* InHomingTarget = nullptr,
		float InHomingTurnRate = 0.f,
		float InHomingMaxDuration = 0.f,
		float InMaxSpeed = 3800.f);

	/** Throws the shot in an arc that ends at Target after Flight seconds. Without damage it passes through players. */
	void ConfigureLob(const FVector& Target, float Flight);

	void ConfigureBoomerang(
		float InReturnDelay = 0.55f,
		float InHoverDuration = 1.15f,
		float InSawTickInterval = 0.22f,
		float InSawDamageScale = 0.68f,
		float InSawRadius = 215.f,
		float InReturnSpeed = 2400.f);

	void AddIgnoredAlreadyHitActor(AActor* Actor);

protected:
	/** Enemy bolts are hit-tested along this path against the visible duck. */
	FVector LastTestedLocation = FVector::ZeroVector;
	void TestHitAgainstPlayers(float NoseLength);

	// Clients need it to draw the arc between two updates.
	UPROPERTY(ReplicatedUsing = OnRep_Lobbed)
	bool bLobbed = false;

	UFUNCTION()
	void OnRep_Lobbed();

	UFUNCTION()
	void OnRep_Team();

	UFUNCTION()
	void OnRep_VisualStyle();

	TSet<TWeakObjectPtr<AActor>> AlreadyHitActors;
	float HomingRescanCooldown = 0.f;
	float TrajectoryElapsed = 0.f;
	bool bIsConfigured = false;
	bool bSpinRoll = true;
	bool bTumblePrism = false;

	// Boomerang sawblade state (Vex Whirling Scythe)
	bool bBoomerangMode = false;
	uint8 BoomerangPhase = 0; // 0 = Outward, 1 = Hover Shred, 2 = Return
	float BoomerangPhaseElapsed = 0.f;
	float BoomerangReturnDelay = 0.55f;
	float BoomerangHoverDuration = 1.15f;
	float BoomerangSawTickInterval = 0.22f;
	float BoomerangSawTickTimer = 0.f;
	float BoomerangSawDamageScale = 0.68f;
	float BoomerangSawRadius = 215.f;
	float BoomerangReturnSpeed = 2400.f;

	void EnterBoomerangHover();
	void ExecuteBoomerangSawPulse();

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> ExtraVisualLayers;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CoreMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FinMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WakeMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HaloMaterial;

	UFUNCTION()
	void OnRep_ProjectileColor();

	UFUNCTION()
	void OnSphereOverlap(
		UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void OnSphereHit(
		UPrimitiveComponent* HitComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnImpactVfx(FVector ImpactLocation, float Radius, bool bBurst);

	void HandleImpact(AActor* HitActor, const FHitResult& HitResult);
	void CreateSpellVisuals();
	void ClearExtraVisualLayers();
	void UpdateCollisionRadiusForStyle();
	void ApplyColorToMesh();
};
