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

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Turret")
	float Lifetime = 14.0f;

protected:
	float FireTimer = 0.f;
	float BobTime = 0.f;

	AActor* FindBestTarget() const;
};
