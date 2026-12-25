#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckTurretActor.generated.h"

UCLASS()
class DUCK_API ADuckTurretActor : public AActor
{
	GENERATED_BODY()

public:
	ADuckTurretActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Turret")
	TObjectPtr<UStaticMeshComponent> BaseMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Turret")
	TObjectPtr<UStaticMeshComponent> CrystalMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float FireInterval = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float Range = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float AttackPowerScale = 0.75f;

	float ProcCoefficient = 0.2f;	// Set by the ability that places it

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float Lifetime = 14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_HealingSanctuary, Category = "Turret")
	bool bHealingSanctuary = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_HealingSanctuary, Category = "Turret")
	bool bThunderPylon = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	int32 MaxZapTargets = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float HealPulseInterval = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float HealPulseRadius = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float SanctuaryHealAmount = 12.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float SanctuaryShieldAmount = 10.f;

	void ConfigureAsSanctuarySpire();
	void ConfigureAsThunderPylon(float DurationScale = 1.f, float AreaScale = 1.f);
	bool IsThunderPylon() const { return bThunderPylon; }

protected:
	float FireTimer = 0.f;
	float HealPulseTimer = 0.f;
	float BobTime = 0.f;

	UFUNCTION()
	void OnRep_HealingSanctuary();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSanctuaryPulse();

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastThunderZap(FVector Origin, const TArray<FVector>& TargetPoints);

	void ApplyTurretMaterials();
	AActor* FindBestTarget() const;
	TArray<AActor*> FindThunderTargets(int32 MaxCount) const;
};
