#pragma once

#include "CoreMinimal.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "DuckBossCharacter.generated.h"

class ADuckBossPylon;
class ADuckPlayerCharacter;
class ADuckHazardZone;
class ADuckProjectile;
enum class EDuckHazardVisualStyle : uint8;

UENUM(BlueprintType)
enum class EDuckBossForm : uint8
{
	PrismWarden,
	Eclipse,
	Caldera,
	GlacierRook,
	Malcor
};

UENUM()
enum class EDuckBossMove : uint8
{
	Pursue,
	PrismRays,
	Starfall,
	BoltNova,
	Moonstep,
	Vault,
	Airborne,
	Quake,
	Recover,
	IceFront,
	Nightfall,
	Sweep,
	Rush,
	RushImpact,
	PulseWaves,
	SpiralBarrage,
	GroundSpikes,
	FrostCrescents,
	BlizzardZones,
	EclipseVolley,
	AstralCollapse,
	MagmaFissures,
	MeteorShower,
	MoltenCleavers,
	FeatherBarrage,
	CrowRifts,
	SovereignGale
};

UENUM(BlueprintType)
enum class EDuckBossGimmickState : uint8
{
	ActiveCombat,
	PylonBarrierPhase,
	ShatteredVulnerable
};

/** Server-directed encounters with shared targeting, replicated tells and separate phase patterns. */
UCLASS()
class DUCK_API ADuckBossCharacter : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckBossCharacter();

	virtual void BeginPlay() override;
	virtual void Landed(const FHitResult& Hit) override;

	static FString GetStageBossTitle(int32 StageIndex);
	static FString GetStageBossHint(int32 StageIndex);

	UPROPERTY(ReplicatedUsing=OnRep_Form, BlueprintReadOnly, Category="Boss")
	EDuckBossForm Form = EDuckBossForm::PrismWarden;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Boss")
	TObjectPtr<UStaticMeshComponent> BarrierDomeMesh;

	UPROPERTY(ReplicatedUsing = OnRep_GimmickState, BlueprintReadOnly, Category = "Boss")
	EDuckBossGimmickState GimmickState = EDuckBossGimmickState::ActiveCombat;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Boss")
	int32 BossPhase = 1;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Boss")
	int32 RemainingActivePylons = 0;

	void InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter, const TArray<ADuckBossPylon*>& InPylons);

protected:
	FVector ArenaCenter = FVector::ZeroVector;
	TArray<TWeakObjectPtr<ADuckBossPylon>> ArenaPylons;

	bool bTriggeredPhase2 = false;
	bool bTriggeredPhase3 = false;

	UPROPERTY(Replicated)
	EDuckBossMove Move = EDuckBossMove::Pursue;

	float MoveTimer = 0.f;
	int32 AttackIndex = 0;
	int32 MoveSubStep = 0;
	int32 MoveSubStepsTotal = 0;
	float CounterCooldown = 1.2f;
	float SweepRadius = 0.f;
	TWeakObjectPtr<ADuckPlayerCharacter> CounterTarget;
	// Set only in a party. Solo always resolves to the one living player.
	TWeakObjectPtr<ADuckPlayerCharacter> FocusTarget;
	FVector RushEnd = FVector::ZeroVector;
	FVector RushLastWakeLoc = FVector::ZeroVector;
	FVector LockedTarget = FVector::ZeroVector;
	FVector SpellAnchor = FVector::ZeroVector;
	FVector RayStart = FVector::ZeroVector;
	TArray<FVector> RayEnds;
	float FistLift = 0.f;
	float RegaliaPoseAlpha = 0.f;
	float RegaliaAltAlpha = 0.f;
	float HaloRoll = 0.f;
	float OrbitAngle = 0.f;
	float ShatteredTimer = 0.f;
	float BossHealthScale = 1.f;
	float BossAnimTime = 0.f;

	virtual void GetAdditionalRigAnimOffset(float DeltaTime, FVector& OutLocOffset, FRotator& OutRotOffset) const override;

	UFUNCTION()
	void OnRep_GimmickState();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayBossSfx(FName SfxAssetPath, float Volume = 1.0f, float Pitch = 1.0f);

	void StartPylonBarrierPhase(int32 NumPylonsToActivate);
	void HandlePylonShattered(ADuckBossPylon* Pylon);
	void EnterShatteredWindow();
	UFUNCTION()
	void OnRep_Form();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPrismRays(FVector Origin, const TArray<FVector>& Ends, bool bRelease, float WindupDuration = 0.85f);

	void AnimateRegalia(float DeltaTime);
	void StartMove(ADuckPlayerCharacter* Target);
	void ReleaseMove();
	void WindupSweep(bool bLanding);
	bool ResolveSweep();
	bool BeginRushMove();
	void TickRushMove(float DeltaTime);
	void Blink(float PreferredDistance = 960.f);
	void LockRays();
	void FireRays();
	float GetRayWindup() const;
	void FireRadialBoltVolley(int32 BoltCount, float AngleOffset);
	void FirePulseWaveBeat(int32 BeatIndex);
	void FireSpiralBarrageBeat(int32 BeatIndex);
	void FireGroundSpikeStep(int32 StepIndex);
	void FireFrostCrescents();
	void SpawnBlizzardZones();
	void FireEclipseVolley();
	void CastAstralCollapse();
	void CastMagmaFissures();
	void CastMeteorShower();
	void FireMoltenCleavers();
	void FireFeatherBarrage(bool bIncludeOrbs = true);
	void CastCrowRifts();
	void FireSovereignGaleBeat(int32 BeatIndex);
	void DrawSigils();
	void DrawStorm();
	void BeginQuake(const FVector& Point);
	void ApplyQuake();
	ADuckPlayerCharacter* FindNearestLivingPlayer() const;
	ADuckPlayerCharacter* GetFocusTarget() const;
	void AdvanceFocus();
	FVector PredictTargetLocation(const ADuckPlayerCharacter* Target, float ProjectileSpeed, float LeadFraction) const;
	bool ProjectToBossFloor(const FVector& Point, FVector& OutFloorPoint) const;
	ADuckHazardZone* SpawnBossHazard(
		const FVector& FloorPoint,
		float Radius,
		float Delay,
		float ActiveDuration,
		float DamageScale,
		EDuckHazardVisualStyle Style,
		FGameplayTag Element,
		bool bChill = false,
		bool bKnockback = false,
		float KnockbackStrength = 0.f,
		FName SfxPath = NAME_None,
		float SfxPitch = 1.f);
	ADuckProjectile* SpawnBossProjectile(
		const FVector& Origin,
		const FRotator& Rot,
		float Speed,
		float DamageScale,
		FGameplayTag Element,
		EDuckProjectileStyle Style,
		float VisualScale,
		float CurveRate = 0.f,
		float Accel = 0.f,
		float CurveFade = 0.f,
		float HitRadius = 0.f,
		bool bChill = false,
		AActor* Homing = nullptr,
		float HomingRate = 0.f,
		float HomingMaxDur = 0.f);
	bool IsHeavyPunisher() const;
	bool IsFastSkirmisher() const;
	FGameplayTag GetBossElementTag() const;
	FLinearColor GetSpellColor() const;
	void SyncBossStateToGameState();

	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override;
};
