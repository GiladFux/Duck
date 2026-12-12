#pragma once

#include "CoreMinimal.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "DuckBossCharacter.generated.h"

class ADuckBossPylon;

UENUM(BlueprintType)
enum class EDuckBossGimmickState : uint8
{
	ActiveCombat,
	PylonBarrierPhase,
	ShatteredVulnerable
};

/**
 * Stage Boss #1: "THE PRISM WARDEN"
 * Gimmick: At 65% and 30% HP, teleports to arena center, raises an Impervious Prism Barrier,
 * tethers to Arena Resonance Pylons, and fires sweeping laser volleys.
 * Players must shatter all tethered Pylons to break the barrier and trigger a +50% Damage Shattered Window!
 */
UCLASS()
class DUCK_API ADuckBossCharacter : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckBossCharacter();

	virtual void BeginPlay() override;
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

	float CombatAttackTimer = 0.f;
	float SweepAngle = 0.f;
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
	void FireRadialBoltVolley(int32 BoltCount, float AngleOffset);
	void SummonBossGroundSlams(int32 SlamCount);
	void SyncBossStateToGameState();

	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override;
};
