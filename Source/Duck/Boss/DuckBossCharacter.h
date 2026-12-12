#pragma once

#include "CoreMinimal.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "DuckBossCharacter.generated.h"

class ADuckBossPylon;
class ADuckPlayerCharacter;

UENUM(BlueprintType)
enum class EDuckBossForm : uint8
{
	PrismWarden,
	Eclipse,
	Caldera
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
	Recover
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
	FVector LockedTarget = FVector::ZeroVector;
	FVector RayStart = FVector::ZeroVector;
	TArray<FVector> RayEnds;
	float FistLift = 0.f;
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
	void MulticastPrismRays(FVector Origin, const TArray<FVector>& Ends, bool bRelease);

	void AnimateRegalia(float DeltaTime);
	void StartMove(ADuckPlayerCharacter* Target);
	void ReleaseMove();
	void Blink();
	void LockRays();
	void FireRays();
	void FireRadialBoltVolley(int32 BoltCount, float AngleOffset);
	void DrawSigils();
	void BeginQuake(const FVector& Point);
	void ApplyQuake();
	FLinearColor GetSpellColor() const;
	void SyncBossStateToGameState();

	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override;
};
