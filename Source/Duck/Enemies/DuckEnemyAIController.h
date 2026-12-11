#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "DuckEnemyAIController.generated.h"

UCLASS()
class DUCK_API ADuckEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	ADuckEnemyAIController();

	virtual void Tick(float DeltaTime) override;

protected:
	float AttackTimer = 0.f;
	float StrafeDir = 1.f;
	float StrafeFlipTimer = 0.f;

	AActor* FindNearestLivingPlayer(const FVector& Origin) const;
};
