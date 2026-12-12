#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Character/DuckPlayerCharacter.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "EngineUtils.h"

ADuckEnemyAIController::ADuckEnemyAIController()
{
	PrimaryActorTick.bCanEverTick = true;
}

AActor* ADuckEnemyAIController::FindNearestLivingPlayer(const FVector& Origin) const
{
	AActor* Best = nullptr;
	float BestDistSq = FLT_MAX;

	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (!Player || Player->IsDead()) continue;

		const float DistSq = FVector::DistSquared(Origin, Player->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Player;
		}
	}
	return Best;
}

void ADuckEnemyAIController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(GetPawn());
	if (!Enemy || Enemy->IsDead() || Enemy->IsBoss()) return;

	if (Enemy->GetDuckASC() && Enemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		return;
	}

	const UDuckEnemyData* Data = Enemy->EnemyData;
	if (!Data) return;

	AActor* Target = FindNearestLivingPlayer(Enemy->GetActorLocation());
	if (!Target) return;

	const FVector MyLoc = Enemy->GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	const FVector ToTarget = (TargetLoc - MyLoc);
	const float Dist = ToTarget.Size2D();
	const FVector Dir2D = ToTarget.GetSafeNormal2D();

	StrafeFlipTimer += DeltaTime;
	if (StrafeFlipTimer >= 2.2f)
	{
		StrafeFlipTimer = 0.f;
		StrafeDir = FMath::RandBool() ? 1.f : -1.f;
	}

	// Direct responsive steering (works seamlessly even without a prebaked NavMesh!)
	FVector DesiredMove = FVector::ZeroVector;
	if (Data->BehaviorType == EDuckEnemyBehavior::LanternWraith)
	{
		// Ashen Wraith: mid-range skirmisher that Misty-Blinks away if a player closes within 420 uu!
		if (Dist < 420.f)
		{
			Enemy->TryWraithMistyBlink(Target);
		}

		const float IdealDist = Data->AttackRange * 0.70f;
		if (Dist > Data->AttackRange * 0.90f)
		{
			DesiredMove = Dir2D;
		}
		else if (Dist < IdealDist * 0.58f)
		{
			DesiredMove = (-Dir2D + FVector::CrossProduct(FVector::UpVector, Dir2D) * (0.45f * StrafeDir)).GetSafeNormal();
		}
		else
		{
			DesiredMove = FVector::CrossProduct(FVector::UpVector, Dir2D) * StrafeDir;
		}
	}
	else if (Data->BehaviorType == EDuckEnemyBehavior::StormTengu)
	{
		// Storm Tengu: fast flanking predator that orbits rapidly around target at strike range
		if (Dist > Data->AttackRange * 0.85f)
		{
			const FVector Flank = FVector::CrossProduct(FVector::UpVector, Dir2D) * (0.55f * StrafeDir);
			DesiredMove = (Dir2D + Flank).GetSafeNormal();
		}
		else if (Dist < 260.f)
		{
			DesiredMove = (-Dir2D * 0.45f + FVector::CrossProduct(FVector::UpVector, Dir2D) * (0.90f * StrafeDir)).GetSafeNormal();
		}
		else
		{
			DesiredMove = (Dir2D * 0.22f + FVector::CrossProduct(FVector::UpVector, Dir2D) * (0.98f * StrafeDir)).GetSafeNormal();
		}
	}
	else if (Data->BehaviorType == EDuckEnemyBehavior::Spitter || Data->BehaviorType == EDuckEnemyBehavior::Weaver)
	{
		const float IdealDist = Data->AttackRange * 0.72f;
		if (Dist > Data->AttackRange * 0.9f)
		{
			DesiredMove = Dir2D;
		}
		else if (Dist < IdealDist * 0.55f)
		{
			DesiredMove = -Dir2D; // Kite away
		}
		else
		{
			DesiredMove = FVector::CrossProduct(FVector::UpVector, Dir2D) * StrafeDir; // Strafe
		}
	}
	else
	{
		// Swarmer / Charger / TerracottaSentinel pursue & flank slightly
		if (Dist > Data->AttackRange * 0.78f)
		{
			const float FlankWeight = (Data->BehaviorType == EDuckEnemyBehavior::TerracottaSentinel) ? 0.12f : 0.25f;
			const FVector Flank = FVector::CrossProduct(FVector::UpVector, Dir2D) * (FlankWeight * StrafeDir);
			DesiredMove = (Dir2D + Flank).GetSafeNormal();
		}
	}

	if (!DesiredMove.IsNearlyZero())
	{
		Enemy->AddMovementInput(DesiredMove, 1.0f);
	}

	// Face target when close
	const FRotator LookRot = Dir2D.Rotation();
	Enemy->SetActorRotation(FMath::RInterpTo(Enemy->GetActorRotation(), FRotator(0.f, LookRot.Yaw, 0.f), DeltaTime, 8.f));

	AttackTimer += DeltaTime;
	if (AttackTimer >= Data->AttackCooldown && Dist <= Data->AttackRange)
	{
		AttackTimer = 0.f;
		Enemy->PerformPrimaryEnemyAction(Target);
	}
}
