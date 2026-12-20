#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "DuckEnemyAIController.generated.h"

struct FCollisionShape;

UCLASS()
class DUCK_API ADuckEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	ADuckEnemyAIController();

	virtual void Tick(float DeltaTime) override;

	/** Local steering for generated scenery, shared by ordinary enemies and the boss encounter. */
	FVector GetSteeredDirection(float DeltaTime, const FVector& TargetLocation, FVector DesiredDirection);

protected:
	float AttackTimer = 0.f;
	float StrafeDir = 1.f;
	float StrafeFlipTimer = 0.f;
	float ProbeIn = 0.f;
	FVector CrossingHeading = FVector::ZeroVector;
	float AvoidanceYaw = 0.f;
	bool bHasClearSight = false;

	void ProbeRoute(const FVector& Origin, const FVector& Target, const FVector& Direction, const FCollisionShape& Clearance);
	AActor* FindNearestLivingPlayer(const FVector& Origin) const;
};
