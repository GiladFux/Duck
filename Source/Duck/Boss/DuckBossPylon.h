#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "AbilitySystemInterface.h"
#include "DuckBossPylon.generated.h"

class UDuckAbilitySystemComponent;
class UDuckAttributeSet;
class ADuckBossCharacter;

DECLARE_MULTICAST_DELEGATE_OneParam(FDuckOnPylonDestroyed, ADuckBossPylon*);

/** Destructible Resonance Pylon in the Boss Arena — shatters the Prism Warden's barrier! */
UCLASS()
class DUCK_API ADuckBossPylon : public AActor, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ADuckBossPylon();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "GAS")
	TObjectPtr<UDuckAttributeSet> AttributeSet;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pylon")
	TObjectPtr<UStaticMeshComponent> PedestalMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pylon")
	TObjectPtr<UStaticMeshComponent> CrystalMesh;

	UPROPERTY(ReplicatedUsing = OnRep_PylonState, BlueprintReadOnly, Category = "Pylon")
	bool bIsPylonActive = false;

	FDuckOnPylonDestroyed OnPylonDestroyed;

	void ActivatePylon(ADuckBossCharacter* InBoss, float MaxHP);
	void DeactivatePylon();

	UFUNCTION(BlueprintCallable, Category = "Pylon")
	bool IsPylonActive() const { return bIsPylonActive; }

	UFUNCTION(BlueprintCallable, Category = "Pylon")
	float GetHealthPercent() const;

protected:
	UPROPERTY(Replicated)
	TWeakObjectPtr<ADuckBossCharacter> LinkedBoss;

	bool bUsingCustomMesh = false;
	float BeamTimer = 0.f;
	float SpinTime = 0.f;

	UFUNCTION()
	void OnRep_PylonState();

	void RefreshVisuals();
	void HandlePylonOutOfHealth(AActor* Killer, AActor* Causer, float KillingDamage);
	void HandlePylonDamaged(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLoc);
};
