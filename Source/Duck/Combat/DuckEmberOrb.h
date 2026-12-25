#pragma once

#include "CoreMinimal.h"
#include "GAS/DuckProc.h"
#include "GameFramework/Actor.h"
#include "DuckEmberOrb.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/** Ember Core: the burning orb an implosion leaves behind. Only its rim glows, so foes inside stay visible. */
UCLASS()
class DUCK_API ADuckEmberOrb : public AActor
{
	GENERATED_BODY()

public:
	ADuckEmberOrb();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Set these before the orb finishes spawning.
	UPROPERTY(Replicated)
	float Radius = 800.f;
	UPROPERTY(Replicated)
	float Duration = 2.f;
	UPROPERTY(Replicated)
	FLinearColor Color = FLinearColor(1.f, 0.4f, 0.1f);

	/** Fraction of the owner's Attack Power dealt each second. Server only. */
	FDuckProcInfo Proc{0.f};
	float DamagePerSecond = 0.8f;

protected:
	static constexpr float BurnInterval = 0.5f;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Shell;
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY()
	TObjectPtr<UPointLightComponent> Glow;

	float Elapsed = 0.f;
	float BurnedUntil = 0.f;

	/** Deals the damage owed for this many seconds. */
	void Burn(float Seconds);
	void UpdateVisuals();
};
