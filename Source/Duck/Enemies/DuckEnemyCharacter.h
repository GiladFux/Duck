#pragma once

#include "CoreMinimal.h"
#include "Character/DuckCharacterBase.h"
#include "DuckTypes.h"
#include "DuckEnemyCharacter.generated.h"

class UDuckEnemyData;
class UDuckAbilitySystemComponent;
class UDuckAttributeSet;
class UNiagaraComponent;

UCLASS()
class DUCK_API ADuckEnemyCharacter : public ADuckCharacterBase
{
	GENERATED_BODY()

public:
	ADuckEnemyCharacter();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual UDuckAbilitySystemComponent* GetDuckASC() const override { return AbilitySystemComponent; }
	virtual UDuckAttributeSet* GetDuckAttributeSet() const override { return AttributeSet; }

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> EliteCrownMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UNiagaraComponent> AmbientAuraComp;

	UPROPERTY(ReplicatedUsing = OnRep_EnemyConfig, BlueprintReadOnly, Category = "Enemy")
	TObjectPtr<UDuckEnemyData> EnemyData;

	UPROPERTY(ReplicatedUsing = OnRep_EnemyConfig, BlueprintReadOnly, Category = "Enemy")
	EDuckEliteAffix EliteAffix = EDuckEliteAffix::None;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Enemy")
	FString DisplayTitle;

	void InitializeEnemy(UDuckEnemyData* InData, float ThreatLevel, EDuckEliteAffix InAffix = EDuckEliteAffix::None);

	UFUNCTION(BlueprintCallable, Category = "Enemy")
	void PerformPrimaryEnemyAction(AActor* Target);

	/** Called by AI when a LanternWraith's target closes within 420 uu to execute a Misty Blink escape */
	bool TryWraithMistyBlink(AActor* ThreatTarget);

	UFUNCTION(BlueprintCallable, Category = "Enemy")
	bool IsBoss() const { return bIsBoss; }

	UFUNCTION(BlueprintCallable, Category = "Enemy")
	float GetHealthPercent() const;

protected:
	bool bIsBoss = false;
	float AffixTickTimer = 0.f;
	float ChargerTelegraphTimer = 0.f;
	FVector PendingChargeDir = FVector::ForwardVector;
	bool bChargingNow = false;
	float CrownAnimTime = 0.f;
	float ChargeWakeTimer = 0.f;
	float ChargeWakeTickAccum = 0.f;

	// New dark-mythic enemy ability state
	float WraithBlinkCooldown = 0.f;
	bool bSentinelSlamming = false;
	float SentinelSlamTimer = 0.f;
	int32 SentinelAttackCounter = 0;
	bool bTenguDiving = false;
	float TenguTelegraphTimer = 0.f;
	FVector PendingDiveDir = FVector::ForwardVector;

	virtual bool IsGaitSurging() const override { return bChargingNow || bSentinelSlamming || bTenguDiving || Super::IsGaitSurging(); }

	UFUNCTION()
	void OnRep_EnemyConfig();

	void RefreshEnemyVisuals();
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation);
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage);
};
