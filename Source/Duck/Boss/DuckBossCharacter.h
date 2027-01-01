#pragma once

#include "CoreMinimal.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "DuckBossCharacter.generated.h"

class ADuckPlayerCharacter;
class ADuckHazardZone;
class ADuckProjectile;
enum class EDuckHazardVisualStyle : uint8;

UENUM(BlueprintType)
enum class EDuckBossForm : uint8
{
	NineTailedFox,	// Fights in ADuckFoxBoss
	Eclipse,
	Caldera,
	GlacierRook,
	Malcor
};

/** Server-directed encounters with shared targeting, replicated tells and separate phase patterns. */
UCLASS()
class DUCK_API ADuckBossCharacter : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckBossCharacter();

	virtual void BeginPlay() override;

	static TSubclassOf<ADuckBossCharacter> GetStageBossClass(int32 StageIndex);
	/** Where the compass of the heroes points during the fight */
	virtual const AActor* GetCompassPoint() const { return this; }
	/** Health shares at which its next phases begin, for the boss bar */
	virtual TArray<float> GetPhaseMarks() const { return {.65f, Form == EDuckBossForm::Malcor ? .35f : .30f}; }
	static FString GetStageBossTitle(int32 StageIndex);
	static FString GetStageBossHint(int32 StageIndex);

	UPROPERTY(ReplicatedUsing=OnRep_Form, BlueprintReadOnly, Category="Boss")
	EDuckBossForm Form = EDuckBossForm::GlacierRook;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Boss")
	int32 BossPhase = 1;

	virtual void InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter);

protected:
	FVector ArenaCenter = FVector::ZeroVector;
	// Server-side time between attacks. Never scales a live warning or movement.
	float RecoveryScale = 1.f;
	// Set only in a party. Solo always resolves to the one living player.
	TWeakObjectPtr<ADuckPlayerCharacter> FocusTarget;
	double NextBossFlinch = 0.;
	float PreHitHealth = 0.f;

	virtual void ApplyEffectiveMoveSpeed(float BaseMoveSpeed) override;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayBossSfx(FName SfxAssetPath, float Volume = 1.0f, float Pitch = 1.0f);

	UFUNCTION()
	virtual void OnRep_Form();

	/** One server frame of the fight. */
	virtual void TickFight(float DeltaTime);
	/** Drops whatever it was doing. */
	virtual void ResetMove(float Delay);
	/** What the players should do about the current attack. */
	virtual FString GetTell() const;
	/** Its place is a secret right now. */
	virtual bool IsMasked() const { return false; }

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
	virtual FGameplayTag GetBossElementTag() const;
	virtual FLinearColor GetSpellColor() const;
	void SyncBossStateToGameState();

	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override;
};
