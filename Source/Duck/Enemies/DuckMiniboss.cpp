#include "Enemies/DuckMiniboss.h"
#include "Enemies/DuckMinibossKinds.h"
#include "Enemies/DuckEnemyData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Misc/PackageName.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"

namespace
{
	using EAct = EDuckMinibossAct;
	const FCollisionObjectQueryParams MinibossScenery(ECC_WorldStatic);
	constexpr float MinibossDeathSeconds = 1.7f;

	/** The glow of its body rises during these. */
	bool IsMinibossWindup(EAct Kind)
	{
		switch (Kind)
		{
		case EAct::BreathAim: case EAct::TailAim: case EAct::SpikeAim: case EAct::Withdraw: case EAct::SpinAim: case EAct::BladeAim:
		case EAct::DashAim: case EAct::ParryRaise: case EAct::Counter: case EAct::TongueAim: case EAct::LeapAim: case EAct::StormCharge:
			return true;
		default:
			return false;
		}
	}

	/** Its attack is over or lost, so others may push it. Everywhere else it would leave its own warning behind. */
	bool IsMinibossOpen(EAct Kind)
	{
		switch (Kind)
		{
		case EAct::None: case EAct::Flipped: case EAct::Unfold: case EAct::SpikeSlam: case EAct::BladeThrow:
		case EAct::DashEnd: case EAct::ParryEnd: case EAct::StormBurst:
			return true;
		default:
			return false;
		}
	}
}

// ---------------------------------------------------------------- Which class plays which archetype

bool ADuckMiniboss::IsKind(EDuckEnemyBehavior Behavior)
{
	return Behavior >= EDuckEnemyBehavior::EmberscaleElder && Behavior <= EDuckEnemyBehavior::ThunderToad;
}

TSubclassOf<ADuckEnemyCharacter> ADuckMiniboss::ClassFor(const UDuckEnemyData* Data)
{
	switch (Data ? Data->BehaviorType : EDuckEnemyBehavior::Swarmer)
	{
	case EDuckEnemyBehavior::EmberscaleElder: return ADuckEmberscaleElder::StaticClass();
	case EDuckEnemyBehavior::GlacierTortoise: return ADuckGlacierTortoise::StaticClass();
	case EDuckEnemyBehavior::MoonbladeMantis: return ADuckMoonbladeMantis::StaticClass();
	case EDuckEnemyBehavior::ThunderToad: return ADuckThunderToad::StaticClass();
	default: return ADuckEnemyCharacter::StaticClass();
	}
}

ADuckEnemyCharacter* ADuckMiniboss::Spawn(UWorld* World, const UDuckEnemyData* Data, const FVector& Location, const FRotator& Rotation, const FActorSpawnParameters& Params)
{
	return World->SpawnActor<ADuckEnemyCharacter>(ClassFor(Data), Location, Rotation, Params);
}

// ---------------------------------------------------------------- Life

ADuckMiniboss::ADuckMiniboss()
{
	Shell = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shell"));
	Shell->SetupAttachment(StylizedRigRoot);
	Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shell->SetVisibility(false);
	GetCharacterMovement()->SetWalkableFloorAngle(54.f);
	GetCharacterMovement()->MaxStepHeight = 70.f;
	SetNetCullDistanceSquared(FMath::Square(22000.f));
}

void ADuckMiniboss::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckMiniboss, Act);
}

float ADuckMiniboss::GetBodyScale() const
{
	// Already big. An elite grows by an eighth instead of by a quarter.
	return EliteAffix == EDuckEliteAffix::None ? 1.f : .88f;
}

void ADuckMiniboss::LaunchCharacter(FVector LaunchVelocity, bool bXYOverride, bool bZOverride)
{
	if (!bOwnLaunch)
	{
		if (bPouncing || bRushing || !IsMinibossOpen(Act.Kind)) return;
		LaunchVelocity *= Heaviness;
	}
	Super::LaunchCharacter(LaunchVelocity, bXYOverride, bZOverride);
}

void ADuckMiniboss::Leap(const FVector& Velocity)
{
	TGuardValue<bool> Own(bOwnLaunch, true);
	BeginLeap(Velocity);
}

void ADuckMiniboss::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (IsActorBeingDestroyed()) return;
	LifeClock += DeltaTime;
	if (HasAuthority() && !IsDead())
	{
		RememberGround(DeltaTime);
		Think(DeltaTime);
	}
	if (IsActorBeingDestroyed() || GetNetMode() == NM_DedicatedServer) return;
	DrawPose(DeltaTime);
}

void ADuckMiniboss::RememberGround(float DeltaTime)
{
	if ((GroundCheckIn -= DeltaTime) > 0.f || bRushing || !GetCharacterMovement()->IsMovingOnGround()) return;
	GroundCheckIn = .4f;
	const FVector Here = Feet();
	FVector Ground;
	if (!SafeGround.IsZero())
	{
		// Not at an edge, or it would soon fall again.
		for (const FVector& Way : {FVector(1, 0, 0), FVector(-1, 0, 0), FVector(0, 1, 0), FVector(0, -1, 0)})
		{
			if (!FindGround(Here + Way * 220., Ground) || Ground.Z < Here.Z - 200.) return;
		}
	}
	SafeGround = Here;
}

bool ADuckMiniboss::ReturnFromFall()
{
	if (IsDead() || SafeGround.IsZero()) return false;
	if (bRushing) ADuckEnemyCharacter::EndRush(false);
	bPouncing = false;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->PendingLaunchVelocity = FVector::ZeroVector;
	SetActorLocation(SafeGround + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 8.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetAct(EAct::None);
	return true;
}

void ADuckMiniboss::Think(float DeltaTime)
{
	if (bRushing)
	{
		// It stops at an edge instead of running off the island.
		FVector Ground;
		if (!FindGround(Feet() + RushVelocity.GetSafeNormal2D() * (GetCapsuleComponent()->GetScaledCapsuleRadius() + 130.f), Ground)) EndRush(false);
	}
	if (Act.Kind == EAct::None)
	{
		TickAct(DeltaTime);
		return;
	}
	if (CanInterrupt() && AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		SetAct(EAct::None);
		return;
	}
	TickAct(DeltaTime);
	if (ActLeft <= 0.f || Act.Kind == EAct::None) return;
	ActLeft -= DeltaTime;
	if (ActLeft > 0.f) return;
	const uint8 Before = Act.Serial;
	ActEnded(Act.Kind);
	if (Act.Serial == Before) SetAct(EAct::None);
}

void ADuckMiniboss::SetAct(EAct Kind, float Duration, const FVector& Place, int32 Side)
{
	if (!HasAuthority() || Act.Kind == EAct::Dead) return;
	const auto* State = GetWorld()->GetGameState();
	Act.Kind = Kind;
	Act.Duration = Duration;
	Act.Place = Place;
	Act.Side = int8(Side);
	Act.Start = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
	++Act.Serial;
	ActLeft = Duration;
	OnRep_Act();
	ForceNetUpdate();
}

float ADuckMiniboss::ActAge() const
{
	const auto* State = GetWorld()->GetGameState();
	return FMath::Max(0.f, float((State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - Act.Start));
}

void ADuckMiniboss::OnRep_Act()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const float Left = Act.Duration - ActAge();
	// A guest may first see it in the middle of an act, or learn of one that is already over.
	if (Act.Kind == EAct::None || Left <= 0.f) return;
	if (IsMinibossWindup(Act.Kind)) PlayLocalAnimAction(EDuckAnimAction::EnemyTelegraph, Left, StoredAccentColor);
	ShowAct(Left);
}

// ---------------------------------------------------------------- Attacks

void ADuckMiniboss::PerformPrimaryEnemyAction(AActor* Target, int32 Attack)
{
	auto* Player = Cast<ADuckPlayerCharacter>(Target);
	if (!HasAuthority() || !Player || !EnemyData || IsDead() || IsAttackCommitted() ||
		AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned)) return;
	Prey = Player;
	const FVector Aim = Player->GetActorLocation();
	if (Attack < 0) Attack = ChooseAttack(FVector::Dist2D(Aim, GetActorLocation()));
	LastAttack = Attack;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->PendingLaunchVelocity = FVector::ZeroVector;
	SetActorRotation(FRotator(0.f, (Aim - GetActorLocation()).Rotation().Yaw, 0.f));
	BeginAttack(Attack, Aim);
}

FVector ADuckMiniboss::ChooseMove(float Distance, const FVector& ToTarget, float Side) const
{
	const FVector Across = FVector::CrossProduct(FVector::UpVector, ToTarget) * Side;
	return Distance > 520.f ? (ToTarget + Across * .15f).GetSafeNormal() : Across * .45f;
}

void ADuckMiniboss::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	if (auto* Player = Cast<ADuckPlayerCharacter>(InstigatorActor); Player && Damage > 0.f) LastHurtBy = Player;
	// Too heavy to flinch
	MulticastDamageNumber(HitLocation, Damage, bWasCrit, false);
}

void ADuckMiniboss::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;
	if (bRushing) ADuckEnemyCharacter::EndRush(false);
	if (!Cast<ADuckPlayerCharacter>(KillerActor) && LastHurtBy.IsValid()) KillerActor = LastHurtBy.Get();
	Super::HandleEnemyDeath(KillerActor, Causer, KillingDamage);
	SetAct(EAct::Dead, MinibossDeathSeconds);
	Sound(TEXT("Cry"), TEXT("SFX_BossTelegraph"), 1.f, .72f);
	SetLifeSpan(MinibossDeathSeconds);
}

void ADuckMiniboss::EndRush(bool bBlocked)
{
	Super::EndRush(bBlocked);
	RecoveryTime = 0.f;	// The next act takes over
}

void ADuckMiniboss::HitPlayersInRush()
{
	const FVector Here = GetActorLocation();
	const float Reach = GetCapsuleComponent()->GetScaledCapsuleRadius() + RushReach * GetActorScale3D().X;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (Player->IsDead() || RushHits.Contains(Player)) continue;
		const FVector Spot = Player->GetActorLocation();
		if (FMath::PointDistToSegment(FVector(Spot.X, Spot.Y, 0.), FVector(RushLastLocation.X, RushLastLocation.Y, 0.), FVector(Here.X, Here.Y, 0.)) > Reach ||
			FMath::Abs(Spot.Z - Here.Z) > GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 60.f ||
			GetWorld()->LineTraceTestByObjectType(Here, Spot, MinibossScenery)) continue;
		RushHits.Add(Player);
		RushHit(Player, RushVelocity.GetSafeNormal2D());
	}
}

bool ADuckMiniboss::Hurt(ADuckPlayerCharacter* Player, float Power, const FGameplayTag& Element, const FVector& Launch)
{
	if (!Player || Player->IsDead()) return false;
	const auto* Defence = Player->GetDuckASC();
	const bool bSafe = Defence && Defence->HasMatchingGameplayTag(DuckTags::State_Invulnerable);
	AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, Power, Element, 0.f, this, nullptr);
	if (!bSafe && !Launch.IsNearlyZero()) Player->LaunchCharacter(Launch, false, false);
	return !bSafe;
}

int32 ADuckMiniboss::Blast(const FVector& Center, float Radius, float Power, const FGameplayTag& Element, float Knock, float Lift, bool bJumpable, TSet<TWeakObjectPtr<AActor>>* Struck)
{
	int32 Count = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (Player->IsDead() || (bJumpable && Player->GetCharacterMovement()->IsFalling())) continue;
		const FVector Way = Player->GetCharacterMovement()->GetActorFeetLocation() - Center;
		if (Way.Size2D() > Radius || FMath::Abs(Way.Z) > (bJumpable ? 80. : 190.) + Way.Size2D() * .5) continue;
		if (GetWorld()->LineTraceTestByObjectType(Center + FVector(0, 0, 90), Player->GetActorLocation(), MinibossScenery)) continue;
		if (Struck) Struck->Add(Player);
		Hurt(Player, Power, Element, Way.GetSafeNormal2D() * Knock + FVector(0, 0, Lift));
		++Count;
	}
	return Count;
}

// ---------------------------------------------------------------- Tools

FVector ADuckMiniboss::Feet() const
{
	return GetCharacterMovement()->GetActorFeetLocation();
}

FVector ADuckMiniboss::Mouth(float Ahead, float Up) const
{
	return Feet() + (GetActorForwardVector() * Ahead + FVector(0.f, 0.f, Up)) * GetActorScale3D().X;
}

bool ADuckMiniboss::FindGround(const FVector& Near, FVector& OutGround) const
{
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByObjectType(Hit, Near + FVector(0, 0, 260), Near - FVector(0, 0, 620), MinibossScenery) ||
		Hit.ImpactPoint.Z < ADuckWorldBuilder::MinLandZ) return false;
	OutGround = Hit.bStartPenetrating ? Near : Hit.ImpactPoint;
	return true;
}

void ADuckMiniboss::WarnCircle(const FVector& Center, float Radius, float Left, const FLinearColor& Color, EDuckVfxGroundTheme Theme)
{
	// The owner takes it away when it dies or is stunned.
	if (auto* Circle = ADuckVfxBurst::SpawnBurst(GetWorld(), Center, Color, Radius, Radius, Left, EDuckVfxShape::GroundWarning, Theme)) Circle->SetOwner(this);
}

void ADuckMiniboss::WarnLine(const FVector& From, const FVector& To, float Width, float Left, const FLinearColor& Color)
{
	// A beam gets thinner all the time. It lives longer than the wind-up, so it is still wide when the blow falls.
	ADuckVfxBurst::SpawnBeam(GetWorld(), From, To, Color, Width, Left * 1.5f);
}

void ADuckMiniboss::Sound(const TCHAR* Kind, const TCHAR* Fallback, float Volume, float Pitch)
{
	const FString Own = FString::Printf(TEXT("SFX_%s_%s"), *EnemyId.ToString(), Kind);
	const FString Name = FPackageName::DoesPackageExist(TEXT("/Game/Duck/Audio/") + Own) ? Own : FString(Fallback);
	MulticastWorldSfx(FName(*FString::Printf(TEXT("/Game/Duck/Audio/%s.%s"), *Name, *Name)), GetActorLocation(), Volume,
		(Name == Own ? 1.f : Pitch) * FMath::FRandRange(.96f, 1.04f));
}

// ---------------------------------------------------------------- Body

bool ADuckMiniboss::HasMesh(const FString& Name)
{
	return FPackageName::DoesPackageExist(TEXT("/Game/Duck/Meshes/") + Name);
}

bool ADuckMiniboss::MountRig(const TCHAR* FallbackBody, float FallbackScale, const FVector (&Joints)[4])
{
	auto Path = [](const FString& Name) { return FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), *Name, *Name); };
	const FString Base = TEXT("SM_Duck") + EnemyId.ToString();
	bSculpted = HasMesh(Base + TEXT("_Body")) && TryApplyCustomMesh(Path(Base + TEXT("_Body")), 1.f);
	if (!bSculpted)
	{
		static TSet<FName> Told;
		bool bKnown = false;
		Told.Add(EnemyId, &bKnown);
		if (!bKnown) UE_LOG(LogTemp, Warning, TEXT("Miniboss %s has no meshes of its own yet. It borrows %s."), *EnemyId.ToString(), FallbackBody);
		TryApplyCustomMesh(Path(FallbackBody), FallbackScale);
		return false;
	}
	UStaticMeshComponent* Parts[] = {AnimPartL1, AnimPartR1, AnimPartL2, AnimPartR2};
	const TCHAR* Names[] = {TEXT("_PartL1"), TEXT("_PartR1"), TEXT("_PartL2"), TEXT("_PartR2")};
	for (int32 I = 0; I < 4; ++I)
	{
		if (HasMesh(Base + Names[I])) SetArticulatedPartMesh(Parts[I], Path(Base + Names[I]), Joints[I], FRotator::ZeroRotator, 1.f);
	}
	return true;
}

void ADuckMiniboss::MountExtra(UStaticMeshComponent* Part, const TCHAR* Name)
{
	if (HasMesh(Name)) Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), Name, Name)));
}

void ADuckMiniboss::DrawPose(float DeltaTime)
{
	const float Speed = GetVelocity().Size2D();
	if (!GetCharacterMovement()->IsFalling()) StepPhase = FMath::Fmod(StepPhase + Speed * DeltaTime * 2.f * PI / (Stride * GetActorScale3D().X), 2.f * PI);

	FDuckMinibossPose Goal;
	if (Act.Kind == EAct::Dead)
	{
		// Rolls onto its side, then sinks into the ground.
		const float Fall = FMath::Square(FMath::Clamp(ActAge() / .55f, 0.f, 1.f));
		Goal.Rot.Roll = 96.f * Fall;
		Goal.Loc.Z = 45.f * FMath::Sin(PI * Fall) + 38.f * Fall - 260.f * FMath::Square(FMath::Clamp((ActAge() - .95f) / .75f, 0.f, 1.f));
		for (int32 I = 0; I < 4; ++I) Goal.Part[I] = FRotator(I < 2 ? -18.f : 14.f, 0.f, 0.f) * Fall;
	}
	else ComposePose(Goal, DeltaTime);

	// Everything glides from one act to the next, so no wind-up starts with a jump.
	const float Blend = 1.f - FMath::Exp(-17.f * DeltaTime);
	Shown.Loc = FMath::Lerp(Shown.Loc, Goal.Loc, Blend);
	Shown.Rot = FMath::Lerp(Shown.Rot, Goal.Rot, Blend);
	Shown.Size = FMath::Lerp(Shown.Size, Goal.Size, Blend);

	const FVector RigLoc = Shown.Loc - FVector(0.f, 0.f, GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight());
	const FQuat RigRot = FRotator(0.f, Goal.Spin, 0.f).Quaternion() * Shown.Rot.Quaternion();
	StylizedRigRoot->SetRelativeLocationAndRotation(RigLoc, RigRot);
	if (bSizeShown || !FMath::IsNearlyEqual(Shown.Size, 1.f, .002f))
	{
		bSizeShown = !FMath::IsNearlyEqual(Shown.Size, 1.f, .002f);
		StylizedRigRoot->SetRelativeScale3D(FVector(bSizeShown ? Shown.Size : 1.f));
	}

	const bool bShell = Goal.bShell && Shell->GetStaticMesh();
	if (Shell->IsVisible() != bShell)
	{
		Shell->SetVisibility(bShell);
		CustomStylizedMesh->SetVisibility(!bShell);
	}
	UStaticMeshComponent* Parts[] = {AnimPartL1, AnimPartR1, AnimPartL2, AnimPartR2};
	const FVector Joints[] = {PartL1Offset, PartR1Offset, PartL2Offset, PartR2Offset};
	const bool bHas[] = {bHasPartL1, bHasPartR1, bHasPartL2, bHasPartR2};
	for (int32 I = 0; I < 4; ++I)
	{
		Shown.Part[I] = FMath::Lerp(Shown.Part[I], Goal.Part[I], Blend);
		Shown.PartScale[I] = FMath::Lerp(Shown.PartScale[I], Goal.PartScale[I], Blend);
		if (!bHas[I]) continue;
		Parts[I]->SetVisibility(!bShell && Shown.PartScale[I] > .06f);
		// A limb that shrinks also slides under the body.
		const float Tuck = FMath::Min(1.f, Shown.PartScale[I]);
		Parts[I]->SetRelativeLocationAndRotation(FVector(Joints[I].X * (.45f + .55f * Tuck), Joints[I].Y, Joints[I].Z), Shown.Part[I]);
		Parts[I]->SetRelativeScale3D(FVector(FMath::Max(.02f, Shown.PartScale[I])));
	}
}
