#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "DuckEnemyAIController.generated.h"

struct FCollisionShape;
class ADuckEnemyCharacter;

UCLASS()
class DUCK_API ADuckEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	ADuckEnemyAIController();

	virtual void Tick(float DeltaTime) override;

	/** Local steering for generated scenery, shared by ordinary enemies and the boss encounter. */
	FVector GetSteeredDirection(float DeltaTime, const FVector& TargetLocation, FVector DesiredDirection);

	/** Strolls about, near its leader if it has one, until a player comes close or hurts it. Without this call it hunts from the start. */
	void StartRoaming(ADuckEnemyCharacter* Leader);
	/** Goes after the players from now on. */
	void Alert(bool bHurt = false);
	bool IsAlert() const { return bAlert; }

protected:
	bool bRoams = false;	// Started out strolling, so it may lose interest again
	bool bAlert = true;
	float NoticeIn = 0.f;
	float LostFor = 0.f;
	TWeakObjectPtr<ADuckEnemyCharacter> PatrolLeader;
	FVector StrollGoal = FVector::ZeroVector;
	FVector StrollOffset = FVector::ZeroVector;	// Its place beside the leader
	float StrollFor = 0.f;	// Time left to get there
	float StrollRest = 0.f;

	bool UpdateAwareness(float DeltaTime, const ADuckEnemyCharacter& Enemy, const AActor* Nearest);
	void Stroll(float DeltaTime, ADuckEnemyCharacter& Enemy);
	bool PickStroll(const ADuckEnemyCharacter& Enemy);
	bool CanStroll(const ADuckEnemyCharacter& Enemy, const FVector& Spot) const;

	float AttackTimer = 0.f;
	float StrafeDir = 1.f;
	float StrafeFlipTimer = 0.f;
	float ProbeIn = 0.f;
	FVector CrossingHeading = FVector::ZeroVector;
	float AvoidanceYaw = 0.f;
	bool bHasClearSight = false;

	// Caught on a corner of the way: step aside for a moment, each time to the other side.
	FVector LastProbe = FVector::ZeroVector;
	int32 StillProbes = 0;
	float SidestepLeft = 0.f;
	/** The side on which it passes what is in the way, kept until it has got nowhere for a while */
	float PassSide = 0.f;
	float PassKept = 0.f;
	FVector PassFrom = FVector::ZeroVector;
	float SidestepYaw = 100.f;

	void ProbeRoute(const FVector& Origin, const FVector& Target, const FVector& Direction, const FCollisionShape& Clearance);
	AActor* FindNearestLivingPlayer(const FVector& Origin) const;
};
