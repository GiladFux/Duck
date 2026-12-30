#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckMiniboss.h"
#include "Character/DuckPlayerCharacter.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "EngineUtils.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckProgression.h"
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
	PassKept += DeltaTime;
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
		auto* Bridges = StillProbes >= 5 ? UDuckPathfinder::Get(GetWorld()) : nullptr;
		if (StillProbes >= 5 && !(Bridges && Bridges->IsOnNarrowBridge(Origin)))
		{
			StillProbes = 0;
			SidestepYaw = -SidestepYaw;
			SidestepLeft = FMath::FRandRange(.5f, 1.1f);
		}
	}
	if (!CrossingHeading.IsNearlyZero()) DesiredDirection = CrossingHeading;
	else if (!bHasClearSight) DesiredDirection = (TargetLocation - Origin).GetSafeNormal2D();
	if (SidestepLeft > 0.f && !CrossingHeading.IsNearlyZero())
	{
		const FVector Aside = CrossingHeading.RotateAngleAxis(SidestepYaw, FVector::UpVector);
		auto* Edges = Enemy->IsFlyer() ? nullptr : UDuckPathfinder::Get(GetWorld());
		return Edges && Edges->IsOverEdge(Origin, Aside) ? CrossingHeading : Aside;
	}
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
	auto* Edges = Self->IsFlyer() ? nullptr : UDuckPathfinder::Get(GetWorld());
	auto Blocked = [&](float Yaw)
	{
		const FVector Side = Approach.RotateAngleAxis(Yaw, FVector::UpVector);
		// Nobody dodges down a cliff
		if (Yaw != 0.f && Edges && Edges->IsOverEdge(Origin, Side)) return true;
		const FVector End = Origin + Side * 180.f;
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
	// The slabs of a steep bridge look like a wall from below
	auto* Paths = bOnPath && !Self->IsFlyer() ? UDuckPathfinder::Get(GetWorld()) : nullptr;
	if (Approach.IsNearlyZero() || (Paths && Paths->IsOnNarrowBridge(Origin)) || !Blocked(0.f))
	{
		AvoidanceYaw = 0.f;
		return;
	}
	// Keep a consistent passing side while sliding around a large trunk or arch.
	float PreferredSide = AvoidanceYaw == 0.f ? StrafeDir : FMath::Sign(AvoidanceYaw);
	if (bOnPath)
	{
		// Along a broad wall every touch would otherwise turn it around. Whoever has come away from here meets something else.
		if (PassSide == 0.f || FVector::DistSquared2D(Origin, PassFrom) > FMath::Square(1400.))
		{
			PassSide = PreferredSide;
			PassFrom = Origin;
			PassKept = 0.f;
		}
		else if (PassKept > 5.f)
		{
			PassSide = -PassSide;
			PassKept = 0.f;
		}
		PreferredSide = PassSide;
	}
	const float Near[] = {52.f, -52.f, 93.f, -93.f, 130.f, -130.f}, Kept[] = {52.f, 93.f, 130.f, -52.f, -93.f, -130.f};
	for (const float Offset : bOnPath ? Kept : Near)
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

void ADuckEnemyAIController::StartRoaming(ADuckEnemyCharacter* Leader)
{
	bRoams = true;
	bAlert = false;
	PatrolLeader = Leader;
	StrollOffset = FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * FMath::FRandRange(220.f, 480.f);
	StrollRest = FMath::FRandRange(0.f, .6f);
	NoticeIn = FMath::FRandRange(0.f, .2f);
	// They arrive facing the players. Without this every patrol would walk straight to them.
	if (GetPawn()) GetPawn()->SetActorRotation(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f));
}

void ADuckEnemyAIController::Alert(bool bHurt)
{
	// Whoever is shot from afar has a long way to go.
	if (bHurt) LostFor = -8.f;
	if (bAlert) return;
	bAlert = true;
	ProbeIn = 0.f;
	AvoidanceYaw = 0.f;
	StrollFor = StrollRest = 0.f;
	if (!bHurt) LostFor = 0.f;
	// A moment to turn around before the first attack
	const auto* Enemy = Cast<ADuckEnemyCharacter>(GetPawn());
	if (Enemy) AttackTimer = FMath::Min(AttackTimer, Enemy->GetEffectiveAttackCooldown() - FMath::FRandRange(.35f, .8f));
}

bool ADuckEnemyAIController::UpdateAwareness(float DeltaTime, const ADuckEnemyCharacter& Enemy, const AActor* Nearest)
{
	const FDuckScalingConfig& Rules = DuckScaling::Get();
	const FVector Here = Enemy.GetActorLocation();
	if (bAlert)
	{
		const bool bFar = !Nearest || FVector::Dist2D(Here, Nearest->GetActorLocation()) > Rules.EnemyForgetDistance;
		LostFor = bFar ? LostFor + DeltaTime : FMath::Min(LostFor, 0.f);
		bAlert = LostFor < Rules.EnemyForgetSeconds;
		return bAlert;
	}

	NoticeIn -= DeltaTime;
	if (NoticeIn > 0.f) return false;
	NoticeIn = FMath::FRandRange(.16f, .24f);
	const FCollisionQueryParams Solid(SCENE_QUERY_STAT(DuckNotice), false);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const FVector There = It->GetActorLocation();
		const double Gap = FVector::Dist2D(Here, There), Climb = FMath::Abs(Here.Z - There.Z);
		const bool bHears = Gap < Rules.EnemyHearDistance && Climb < 400.;
		if (bHears || (Gap < Rules.EnemyNoticeDistance && Climb < 1400. &&
			!GetWorld()->LineTraceTestByObjectType(Here + FVector(0., 0., 40.), There + FVector(0., 0., 30.), FCollisionObjectQueryParams(ECC_WorldStatic), Solid)))
		{
			Alert();
			return true;
		}
	}
	return false;
}

bool ADuckEnemyAIController::CanStroll(const ADuckEnemyCharacter& Enemy, const FVector& Spot) const
{
	const auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	const ADuckWorldBuilder* Land = Mode ? Mode->GetWorldBuilder() : nullptr;
	if (!Land || !Land->IsOnStage(FVector2D(Spot))) return false;
	const FVector Here = Enemy.GetActorLocation();
	const FVector2D From(Here), To(Spot);
	auto* Paths = UDuckPathfinder::Get(GetWorld());
	if (!Enemy.IsFlyer() && Paths && Paths->Covers(Here)) return Paths->IsLineOpen(Here, Spot);

	// Follow the ground all the way: no cliffs, no gaps and nothing in between.
	FVector Normal;
	const double Start = Land->SampleNearZ(Here, Here.Z, Normal);
	double Last = Start;
	const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / 150.));
	for (int32 I = 1; I <= Steps; ++I)
	{
		const double Ground = Land->SampleNearZ(FVector(FMath::Lerp(From, To, double(I) / Steps), Last), -1000.f, Normal);
		if (Ground < ADuckWorldBuilder::MinLandZ || FMath::Abs(Ground - Last) > (Enemy.IsFlyer() ? 240. : 100.)) return false;
		Last = Ground;
	}
	return !GetWorld()->LineTraceTestByObjectType(Here, FVector(To, Last + Here.Z - Start), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(DuckStroll), false));
}

bool ADuckEnemyAIController::PickStroll(const ADuckEnemyCharacter& Enemy)
{
	const FVector Here = Enemy.GetActorLocation();
	auto Take = [&](const FVector& Spot)
	{
		if (!CanStroll(Enemy, Spot)) return false;
		StrollGoal = Spot;
		// Stuck behind something? Then somewhere else is just as good.
		const float Speed = FMath::Max(60.f, Enemy.GetCharacterMovement()->GetMaxSpeed() * DuckScaling::Get().EnemyStrollSpeed);
		StrollFor = 1.5f + 1.4f * FVector::Dist2D(Here, Spot) / Speed;
		return true;
	};

	const ADuckEnemyCharacter* Leader = PatrolLeader.Get();
	const auto* Lead = Leader && Leader != &Enemy && !Leader->IsDead() ? Cast<ADuckEnemyAIController>(Leader->GetController()) : nullptr;
	if (Lead && !Lead->bAlert)
	{
		const FVector Heading = Lead->StrollFor > 0.f ? Lead->StrollGoal : Leader->GetActorLocation();
		if (FVector::Dist2D(Here, Heading + StrollOffset) < 260.) return false;
		if (Take(Heading + StrollOffset) || Take(Heading) || Take(Leader->GetActorLocation())) return true;
	}
	// Mostly onwards. Turns around only when there is no other way.
	for (int32 Attempt = 0; Attempt < 12; ++Attempt)
	{
		const float Turn = FMath::FRandRange(-1.f, 1.f) * FMath::Min(180.f, 30.f + Attempt * 18.f);
		const double Reach = FMath::FRandRange(900., 2400.) * (1. - Attempt * .06);
		if (Take(Here + Enemy.GetActorForwardVector().GetSafeNormal2D().RotateAngleAxis(Turn, FVector::UpVector) * Reach)) return true;
	}
	return false;
}

void ADuckEnemyAIController::Stroll(float DeltaTime, ADuckEnemyCharacter& Enemy)
{
	if (StrollRest > 0.f)
	{
		StrollRest -= DeltaTime;
		return;
	}
	if (StrollFor <= 0.f)
	{
		if (!PickStroll(Enemy))
		{
			StrollRest = FMath::FRandRange(.5f, 1.f);
			return;
		}
		ProbeIn = 0.f;
	}
	StrollFor -= DeltaTime;

	const FVector Here = Enemy.GetActorLocation();
	const FVector Goal(StrollGoal.X, StrollGoal.Y, Here.Z);
	if (FVector::Dist2D(Here, Goal) < 140.)
	{
		StrollFor = 0.f;
		StrollRest = FMath::FRandRange(.4f, 2.2f);
		return;
	}
	FVector Way = (Goal - Here).GetSafeNormal2D();
	ProbeIn -= DeltaTime;
	if (ProbeIn <= 0.f)
	{
		ProbeIn = FMath::FRandRange(.18f, .26f);
		CrossingHeading = FVector::ZeroVector;
		ProbeRoute(Here, Goal, Way, FCollisionShape::MakeSphere(Enemy.GetCapsuleComponent()->GetScaledCapsuleRadius() * .92f));
		if (AvoidanceYaw != 0.f && !CanStroll(Enemy, Here + Way.RotateAngleAxis(AvoidanceYaw, FVector::UpVector) * 220.))
		{
			// Around the tree goes over an edge.
			StrollFor = AvoidanceYaw = 0.f;
			return;
		}
	}
	Way = Way.RotateAngleAxis(AvoidanceYaw, FVector::UpVector);
	Enemy.AddMovementInput(Way, DuckScaling::Get().EnemyStrollSpeed);
	Enemy.SetActorRotation(FMath::RInterpTo(Enemy.GetActorRotation(), FRotator(0.f, Way.Rotation().Yaw, 0.f), DeltaTime, 4.f));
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
	if (bRoams && !UpdateAwareness(DeltaTime, *Enemy, Target))
	{
		Stroll(DeltaTime, *Enemy);
		return;
	}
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
	const bool bOverCover = Enemy->LeapsOverCover();
	if ((bHasClearSight || bOverCover) && bFacing && AttackTimer >= Enemy->GetEffectiveAttackCooldown() && Dist <= Enemy->GetAttackReach() &&
		!Enemy->GetCharacterMovement()->IsFalling() &&
		(bOverCover || !GetWorld()->LineTraceTestByObjectType(MyLoc, TargetLoc, FCollisionObjectQueryParams(ECC_WorldStatic))))
	{
		AttackTimer = 0.f;
		ProbeIn = 0.f;
		Enemy->PerformPrimaryEnemyAction(Target);
		// Nowhere to land from here: walk on and look again soon.
		if (!bOverCover || Enemy->IsAttackCommitted()) return;
		AttackTimer = Enemy->GetEffectiveAttackCooldown() - .5f;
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
