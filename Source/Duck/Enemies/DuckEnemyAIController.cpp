#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckMiniboss.h"
#include "Character/DuckPlayerCharacter.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "EngineUtils.h"
#include "Core/DuckGameMode.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckWorldBuilder.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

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

FVector ADuckEnemyAIController::GetSteeredDirection(float DeltaTime, const FVector& TargetLocation, FVector DesiredDirection)
{
	const ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(GetPawn());
	if (!Enemy) return DesiredDirection;

	const FVector Origin = Enemy->GetActorLocation();
	ProbeIn -= DeltaTime;
	SidestepLeft -= DeltaTime;
	if (ProbeIn <= 0.f)
	{
		ProbeIn = FMath::FRandRange(.105f, .155f);
		const UCapsuleComponent* Body = Enemy->GetCapsuleComponent();
		const float Radius = Body->GetScaledCapsuleRadius() * .92f;
		// Tall bosses also need clearance under lintels and above low parapets.
		const FCollisionShape Clearance = Enemy->IsBoss()
			? FCollisionShape::MakeCapsule(Radius, Body->GetScaledCapsuleHalfHeight() - 45.f)
			// Wings touch no ground, so whatever is in the way of any part of the body stops them.
			: Enemy->IsFlyer() ? FCollisionShape::MakeCapsule(Radius, FMath::Max(Radius, Body->GetScaledCapsuleHalfHeight() - 4.f))
			: FCollisionShape::MakeSphere(Radius);
		CrossingHeading = FVector::ZeroVector;
		// Wings go straight at whatever they can see. Around a mountain they take the valleys like everyone else.
		if (!Enemy->IsBoss() && !(Enemy->IsFlyer() && bHasClearSight))
		{
			const bool bClose = bHasClearSight && FVector::Dist2D(Origin, TargetLocation) < 1500. && FMath::Abs(Origin.Z - TargetLocation.Z) < 300.;
			auto* Paths = UDuckPathfinder::Get(GetWorld());
			if (!Paths || !Paths->Steer(Origin, TargetLocation, DesiredDirection, bClose, CrossingHeading))
			{
				const auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
				if (const auto* Land = Mode ? Mode->GetWorldBuilder() : nullptr; Land && !Enemy->IsFlyer())
					CrossingHeading = Land->FollowDistricts(Origin, TargetLocation, DesiredDirection);
			}
		}
		ProbeRoute(Origin, TargetLocation, CrossingHeading.IsNearlyZero() ? DesiredDirection : CrossingHeading, Clearance);
		StillProbes = !CrossingHeading.IsNearlyZero() && FVector::DistSquared(Origin, LastProbe) < FMath::Square(12.) ? StillProbes + 1 : 0;
		LastProbe = Origin;
		if (StillProbes >= 5)
		{
			StillProbes = 0;
			SidestepYaw = -SidestepYaw;
			SidestepLeft = FMath::FRandRange(.5f, 1.1f);
		}
	}
	if (!CrossingHeading.IsNearlyZero()) DesiredDirection = CrossingHeading;
	else if (!bHasClearSight) DesiredDirection = (TargetLocation - Origin).GetSafeNormal2D();
	if (SidestepLeft > 0.f && !CrossingHeading.IsNearlyZero()) return CrossingHeading.RotateAngleAxis(SidestepYaw, FVector::UpVector);
	return AvoidanceYaw != 0.f ? DesiredDirection.RotateAngleAxis(AvoidanceYaw, FVector::UpVector) : DesiredDirection;
}

void ADuckEnemyAIController::ProbeRoute(const FVector& Origin, const FVector& Target, const FVector& Direction, const FCollisionShape& Clearance)
{
	// Scenery is generated at run time.
	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
	bHasClearSight = !GetWorld()->LineTraceTestByObjectType(Origin, Target, Scenery);
	const UCharacterMovementComponent* Body = CastChecked<ACharacter>(GetPawn())->GetCharacterMovement();
	const FVector Approach = (bHasClearSight || !CrossingHeading.IsNearlyZero()) ? Direction : (Target - Origin).GetSafeNormal2D();
	const auto* Self = CastChecked<ADuckEnemyCharacter>(GetPawn());
	const bool bOnPath = !CrossingHeading.IsNearlyZero();
	const bool bClimbs = Self->IsFlyer() && !bOnPath && Target.Z > Origin.Z + 150.;
	// Whatever stops the body counts, also things that are no scenery, like the cart of a shop. Other creatures move out of the way.
	const UCapsuleComponent* Capsule = Self->GetCapsuleComponent();
	const FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckProbeRoute), false, Self);
	FCollisionResponseParams Solid(Capsule->GetCollisionResponseToChannels());
	Solid.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	auto Sweep = [&](FHitResult& Hit, const FVector& From, const FVector& To)
	{
		return GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, Capsule->GetCollisionObjectType(), Clearance, Query, Solid);
	};
	auto Blocked = [&](float Yaw)
	{
		const FVector End = Origin + Approach.RotateAngleAxis(Yaw, FVector::UpVector) * 180.f;
		FHitResult Hit, Above;
		if (!Sweep(Hit, Origin, End)) return false;
		// Wings rise along a cliff to reach whoever stands on top of it.
		if (bClimbs && !Sweep(Above, Origin, Origin + FVector(0.f, 0.f, 400.f))) return false;
		// A slope that can be walked up is not a wall. Follow it and check only for what stands on it.
		const float WalkableZ = Body->GetWalkableFloorZ();
		for (int32 Pass = 0; Pass < (bOnPath ? 4 : 2) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z >= WalkableZ; ++Pass)
		{
			const FVector Along = FVector::VectorPlaneProject(End - Origin, Hit.ImpactNormal);
			const FVector From = Hit.Location + Hit.ImpactNormal * 3.f;
			const float Left = FVector::Dist2D(From, End);
			const FVector To = From + Along * (Left / FMath::Max(1., Along.Size2D()));
			if (!Sweep(Hit, From, To)) return false;
		}
		return true;
	};
	if (Approach.IsNearlyZero() || !Blocked(0.f))
	{
		AvoidanceYaw = 0.f;
		return;
	}
	// Keep a consistent passing side while sliding around a large trunk or arch.
	const float PreferredSide = AvoidanceYaw == 0.f ? StrafeDir : FMath::Sign(AvoidanceYaw);
	for (float Offset : {52.f, -52.f, 93.f, -93.f, 130.f, -130.f})
	{
		if (!Blocked(PreferredSide * Offset))
		{
			AvoidanceYaw = PreferredSide * Offset;
			return;
		}
	}
	// The route itself is known to be open, so squeeze through rather than turn back.
	AvoidanceYaw = bOnPath ? 0.f : PreferredSide * 152.f;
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
	AttackTimer += DeltaTime;
	if (Enemy->IsAttackCommitted())
	{
		// The attacks of a miniboss are long. Its cooldown is the pause after one, in which it walks.
		if (Enemy->IsMiniboss()) AttackTimer = 0.f;
		return;
	}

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
	if (const auto* Miniboss = Cast<ADuckMiniboss>(Enemy))
	{
		DesiredMove = Miniboss->ChooseMove(Dist, Dir2D, StrafeDir);
	}
	else if (Data->BehaviorType == EDuckEnemyBehavior::RiftBorer)
	{
		// Give the next tunnel a readable approach, even after a point-blank hit.
		const float Advance = Dist > Data->AttackRange * .68f ? 1.f : (Dist < 480.f ? -.65f : .1f);
		const FVector Flank = FVector::CrossProduct(FVector::UpVector, Dir2D);
		DesiredMove = (Dir2D * Advance + Flank * StrafeDir * (Advance < .5f ? .75f : .22f)).GetSafeNormal();
	}
	else if (Data->BehaviorType == EDuckEnemyBehavior::Swarmer)
	{
		// Intercept lateral movement, then commit to a straight approach up close.
		const float Lead = FMath::Clamp((Dist - 280.f) / 1500.f, 0.f, .48f);
		DesiredMove = (ToTarget + Target->GetVelocity().GetClampedToMaxSize2D(750.f) * Lead).GetSafeNormal2D();
	}
	else if (Data->BehaviorType == EDuckEnemyBehavior::EmberJackal)
	{
		// Circle on the outside of the pack, then cut in when the pounce is ready.
		const float Lateral = Dist > 1250.f ? .32f : .78f;
		const float Advance = Dist > Data->AttackRange * .72f ? 1.f : -.42f;
		DesiredMove = (Dir2D * Advance + FVector::CrossProduct(FVector::UpVector, Dir2D) * (StrafeDir * Lateral)).GetSafeNormal();
	}
	else if (Data->BehaviorType == EDuckEnemyBehavior::LanternWraith)
	{
		// Ashen Wraith: mid-range skirmisher that Misty-Blinks away if a player closes within 420 uu!
		if (Dist < 420.f && Enemy->TryWraithMistyBlink(Target))
		{
			ProbeIn = 0.f;
			return;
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
		// Storm Tengu: circles overhead at strike range between dives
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
	else if (Data->BehaviorType == EDuckEnemyBehavior::Spitter || Data->BehaviorType == EDuckEnemyBehavior::Weaver ||
		Data->BehaviorType == EDuckEnemyBehavior::MoonMoth)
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
	else if (Data->BehaviorType == EDuckEnemyBehavior::MirrorBeetle)
	{
		// Walks up behind its mirror and stops at a comfortable distance.
		DesiredMove = Dist > Data->AttackRange * .5f ? Dir2D : (Dist < 280.f ? -Dir2D * .6f : FVector::ZeroVector);
	}
	else if (Data->BehaviorType == EDuckEnemyBehavior::BellKeeper)
	{
		// Stays behind the pack. It lets itself be cornered while the bell is ready to toll.
		const bool bReady = AttackTimer >= Enemy->GetEffectiveAttackCooldown();
		if (Dist > 980.f) DesiredMove = Dir2D;
		else if (Dist < 620.f && !bReady) DesiredMove = (-Dir2D + FVector::CrossProduct(FVector::UpVector, Dir2D) * (.4f * StrafeDir)).GetSafeNormal();
		else if (Dist >= 620.f) DesiredMove = FVector::CrossProduct(FVector::UpVector, Dir2D) * (.7f * StrafeDir);
	}
	else if (Data->BehaviorType == EDuckEnemyBehavior::CinderPuffer)
	{
		// Straight at the player, a little ahead of them.
		const float Lead = FMath::Clamp(Dist / 2000.f, 0.f, .35f);
		DesiredMove = (ToTarget + Target->GetVelocity().GetClampedToMaxSize2D(750.f) * Lead).GetSafeNormal2D();
	}
	else
	{
		// Charger / TerracottaSentinel pursue & flank slightly
		// The sentinel leaps from afar, but still walks up between leaps.
		if (Dist > FMath::Min(Data->AttackRange * 0.78f, 740.f))
		{
			const float FlankWeight = (Data->BehaviorType == EDuckEnemyBehavior::TerracottaSentinel) ? 0.12f : 0.25f;
			const FVector Flank = FVector::CrossProduct(FVector::UpVector, Dir2D) * (FlankWeight * StrafeDir);
			DesiredMove = (Dir2D + Flank).GetSafeNormal();
		}
	}

	// A flyer that backed off the island turns around instead of hovering out of reach.
	if (Enemy->IsOverVoid()) DesiredMove = Dir2D;

	DesiredMove = GetSteeredDirection(DeltaTime, TargetLoc, DesiredMove);

	// The beetle has to turn towards the player first, which takes it a while.
	const bool bBeetle = Data->BehaviorType == EDuckEnemyBehavior::MirrorBeetle;
	const bool bFacing = !bBeetle || FVector::DotProduct(Enemy->GetActorForwardVector(), Dir2D) > .9f;
	if (bHasClearSight && bFacing && AttackTimer >= Enemy->GetEffectiveAttackCooldown() && Dist <= Enemy->GetAttackReach() &&
		!Enemy->GetCharacterMovement()->IsFalling() &&
		!GetWorld()->LineTraceTestByObjectType(MyLoc, TargetLoc, FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		AttackTimer = 0.f;
		ProbeIn = 0.f;
		Enemy->PerformPrimaryEnemyAction(Target);
		return;
	}
	if (!DesiredMove.IsNearlyZero())
	{
		Enemy->AddMovementInput(DesiredMove, 1.0f);
	}

	if (bBeetle)
	{
		// Slower than a player can run around it.
		Enemy->SetActorRotation(FMath::RInterpConstantTo(Enemy->GetActorRotation(), FRotator(0.f, Dir2D.Rotation().Yaw, 0.f), DeltaTime, 74.f));
		return;
	}

	// Face target when close
	const FRotator LookRot = (bHasClearSight && Dist <= Data->AttackRange * 1.35f ? Dir2D : DesiredMove).Rotation();
	Enemy->SetActorRotation(FMath::RInterpTo(Enemy->GetActorRotation(), FRotator(0.f, LookRot.Yaw, 0.f), DeltaTime, Enemy->IsMiniboss() ? 4.f : 8.f));

}
