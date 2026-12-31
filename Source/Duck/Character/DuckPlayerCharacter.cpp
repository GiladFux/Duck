#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckHeroEffects.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckSkins.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckGameMode.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckRegion.h"
#include "Haven/DuckHaven.h"
#include "Stage/DuckWorldBuilder.h"
#include "GAS/DuckAbilities.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckItemData.h"
#include "World/DuckInteractableInterface.h"
#include "World/DuckReviveTotem.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/OverlapResult.h"
#include "Net/UnrealNetwork.h"

namespace DuckHeroPartMounts
{
	static const FVector FootLOffset(-2.f, -15.f, 26.f);
	static const FVector FootROffset(-2.f, 15.f, 26.f);
	static const FVector WingLOffset(-4.f, -32.f, 56.f);
	static const FVector WingROffset(-4.f, 32.f, 56.f);
}

ADuckPlayerCharacter::ADuckPlayerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UDuckPlayerMovement>(ACharacter::CharacterMovementComponentName))
{
	HeroEffects = CreateDefaultSubobject<UDuckHeroEffects>(TEXT("HeroEffects"));
	// Party frames, markers and spectating need teammates at any distance.
	bAlwaysRelevant = true;
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	// Players join at one shared point and are placed right after. Unreal gives no body when that point is taken.
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	MoveComp->bOrientRotationToMovement = false;
	MoveComp->RotationRate = FRotator(0.f, 720.f, 0.f);
	MoveComp->MaxWalkSpeed = 640.f;
	MoveComp->MaxAcceleration = 4400.f;
	MoveComp->BrakingDecelerationWalking = 4000.f;
	MoveComp->GroundFriction = 10.5f;
	MoveComp->bUseSeparateBrakingFriction = true;
	MoveComp->BrakingFriction = 8.5f;
	MoveComp->AirControl = 0.82f;
	MoveComp->AirControlBoostMultiplier = 2.4f;
	MoveComp->BrakingDecelerationFalling = 320.f;
	MoveComp->JumpZVelocity = 680.f;
	MoveComp->GravityScale = 1.45f;	// 2.1 on the way down: UDuckPlayerMovement::GetGravityZ
	MoveComp->MaxStepHeight = 58.f;
	MoveComp->SetWalkableFloorAngle(52.f);

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 420.f;
	CameraBoom->SocketOffset = FVector(0.f, 70.f, 80.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 14.f;
	CameraBoom->CameraLagMaxDistance = 85.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
}

bool ADuckPlayerCharacter::IsBodyTouchedBy(const FVector& From, const FVector& To, float Thickness) const
{
	// The movement capsule is 42 units taller than the duck and as wide as its spread wings.
	// These two capsules follow the modelled torso and head.
	const float Scale = GetActorScale3D().Z;
	const FVector Feet = GetActorLocation() - FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FVector Forward = GetActorForwardVector();
	auto Touches = [&](float Low, float High, float Ahead, float Radius)
	{
		const FVector Base = Feet + Forward * Ahead * Scale;
		FVector OnPath, OnBody;
		FMath::SegmentDistToSegmentSafe(From, To, Base + FVector::UpVector * Low * Scale, Base + FVector::UpVector * High * Scale, OnPath, OnBody);
		return FVector::DistSquared(OnPath, OnBody) <= FMath::Square(Radius * Scale + Thickness);
	};
	return Touches(32.f, 60.f, 0.f, 34.f) || Touches(92.f, 118.f, 12.f, 23.f);
}

void ADuckPlayerCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	InitAbilityActorInfoFromPlayerState();
}

void ADuckPlayerCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	InitAbilityActorInfoFromPlayerState();
}

void ADuckPlayerCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckPlayerCharacter, bIsSprinting);
	DOREPLIFETIME_CONDITION(ADuckPlayerCharacter, ReplicatedMove, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ADuckPlayerCharacter, ReplicatedHookPoint, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ADuckPlayerCharacter, bReplicatedHover, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ADuckPlayerCharacter, ReplicatedPunchScore, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(ADuckPlayerCharacter, bReplicatedPunchCharge, COND_SkipOwner);
	DOREPLIFETIME(ADuckPlayerCharacter, RollShots);
	DOREPLIFETIME_CONDITION(ADuckPlayerCharacter, RollShotsEnd, COND_OwnerOnly);
	DOREPLIFETIME(ADuckPlayerCharacter, DashCharges);
	DOREPLIFETIME(ADuckPlayerCharacter, DashRechargeTimer);
	DOREPLIFETIME(ADuckPlayerCharacter, ReplicatedOrbitalCount);
	DOREPLIFETIME(ADuckPlayerCharacter, ReplicatedOrbitalColor);
}

void ADuckPlayerCharacter::SetReplicatedOrbitalState(int32 ReadyCount, FLinearColor Color)
{
	if (!HasAuthority()) return;
	const int32 Clamped = FMath::Clamp(ReadyCount, 0, 5);
	const bool bChanged = (ReplicatedOrbitalCount != Clamped) || !ReplicatedOrbitalColor.Equals(Color, 0.01f);
	ReplicatedOrbitalCount = Clamped;
	ReplicatedOrbitalColor = Color;
	if (bChanged)
	{
		OnRep_OrbitalVisuals();
	}
}

void ADuckPlayerCharacter::OnRep_OrbitalVisuals()
{
	if (GetNetMode() == NM_DedicatedServer || !GetRootComponent()) return;

	const int32 Desired = FMath::Clamp(ReplicatedOrbitalCount, 0, 5);
	UStaticMesh* PrismMesh = nullptr;
	UMaterialInterface* EmissiveMat = nullptr;
	if (Desired > OrbitalMeshComps.Num())
	{
		PrismMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxArcanePrism.SM_VfxArcanePrism"));
		if (!PrismMesh)
		{
			PrismMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt"));
		}
		EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	}

	while (OrbitalMeshComps.Num() < Desired)
	{
		UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
		Comp->SetupAttachment(GetRootComponent());
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetGenerateOverlapEvents(false);
		Comp->SetCanEverAffectNavigation(false);
		Comp->SetCastShadow(false);
		if (PrismMesh)
		{
			Comp->SetStaticMesh(PrismMesh);
		}
		Comp->SetRelativeTransform(GetOrbitalPose(OrbitalMeshComps.Num()));
		Comp->SetOwnerNoSee(bHiddenFromOwnCamera);
		Comp->RegisterComponent();

		if (EmissiveMat)
		{
			const int32 NumSlots = FMath::Max(1, Comp->GetNumMaterials());
			for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
			{
				Comp->CreateDynamicMaterialInstance(SlotIdx, EmissiveMat);
			}
		}
		OrbitalMeshComps.Add(Comp);
	}

	// Bright center and a saturated, darker equatorial ring stay distinct in daylight.
	const FLinearColor Core = ReplicatedOrbitalColor * 5.f + FLinearColor(1.0f, 0.92f, 0.84f, 0.f);
	const FLinearColor Rim = ReplicatedOrbitalColor * ReplicatedOrbitalColor * 2.25f;
	for (int32 Index = 0; Index < Desired; ++Index)
	{
		UStaticMeshComponent* Comp = OrbitalMeshComps[Index];
		for (int32 Slot = 0; Slot < Comp->GetNumMaterials(); ++Slot)
		{
			if (auto* Mid = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(Slot)))
			{
				Mid->SetVectorParameterValue(TEXT("EmissiveColor"), Slot == 0 ? Core : Rim);
				Mid->SetVectorParameterValue(TEXT("Color"), ReplicatedOrbitalColor);
			}
		}
	}
	UpdateOrbitalVisuals();
}

FTransform ADuckPlayerCharacter::GetOrbitalPose(int32 Index) const
{
	// Fixed slots in star order keep existing prisms in place when another recharges.
	// The server also evaluates this orbit without needing cosmetic mesh components.
	const UWorld* World = GetWorld();
	const AGameStateBase* State = World->GetGameState();
	const double Time = State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	const double Angle = Time * 1.85 + Index * (UE_DOUBLE_TWO_PI * 2.0 / 5.0);
	const double Side = FMath::Sin(Angle);
	// Dip under the crosshair on the camera shoulder and rise over the opposite wing.
	const FVector Location(70.0 * FMath::Cos(Angle), 94.0 * Side - 24.0,
		54.0 - 34.0 * Side + 6.0 * FMath::Sin(3.4 * Time + Index));
	const FRotator Rotation(14.0 * Side, FMath::RadiansToDegrees(Angle) * 1.5, 9.0 * FMath::Cos(Angle));
	return FTransform(Rotation, Location, FVector(1.12));
}

FVector ADuckPlayerCharacter::GetOrbitalLaunchLocation(int32 Index, int32 Count) const
{
	if (Index < 0 || Index >= Count) return GetActorLocation();
	return GetActorTransform().TransformPosition(GetOrbitalPose(Index).GetLocation());
}

void ADuckPlayerCharacter::UpdateOrbitalVisuals()
{
	const int32 ActiveCount = IsDead() ? 0 : ReplicatedOrbitalCount;
	const bool bCheckAim = IsLocallyControlled() && FollowCamera;
	for (int32 Index = 0; Index < OrbitalMeshComps.Num(); ++Index)
	{
		UStaticMeshComponent* Comp = OrbitalMeshComps[Index];
		const bool bShow = Index < ActiveCount;
		if (bShow)
		{
			Comp->SetRelativeTransform(GetOrbitalPose(Index));
			if (bCheckAim)
			{
				// Camera lag or recoil can briefly put the reticle inside the usual orbit.
				const FVector ToPrism = Comp->GetComponentLocation() - FollowCamera->GetComponentLocation();
				const double Clearance = FVector::CrossProduct(ToPrism, FollowCamera->GetForwardVector()).SizeSquared();
				Comp->SetOwnerNoSee(bHiddenFromOwnCamera || Clearance < FMath::Square(25.0));
			}
		}
		if (Comp->IsVisible() != bShow) Comp->SetVisibility(bShow, false);
	}
}

void ADuckPlayerCharacter::ApplyEffectiveMoveSpeed(float BaseMoveSpeed)
{
	CachedBaseMoveSpeed = FMath::Max(180.f, BaseMoveSpeed);
	if (GetCharacterMovement())
	{
		const float SprintMult = bIsSprinting ? 1.30f : 1.0f;
		GetCharacterMovement()->MaxWalkSpeed = CachedBaseMoveSpeed * SprintMult;
	}
}

void ADuckPlayerCharacter::OnRep_IsSprinting()
{
	ApplyEffectiveMoveSpeed(CachedBaseMoveSpeed);
}

void ADuckPlayerCharacter::ToggleSprint()
{
	if (IsDead()) return;
	const bool bNewSprint = !bIsSprinting;
	bIsSprinting = bNewSprint;
	SprintGraceTimer = bNewSprint ? 0.22f : 0.f;
	ApplyEffectiveMoveSpeed(CachedBaseMoveSpeed);
	if (!HasAuthority())
	{
		ServerSetSprinting(bNewSprint);
	}
}

void ADuckPlayerCharacter::CancelSprint()
{
	if (!bIsSprinting) return;
	bIsSprinting = false;
	SprintGraceTimer = 0.f;
	ApplyEffectiveMoveSpeed(CachedBaseMoveSpeed);
	if (!HasAuthority())
	{
		ServerSetSprinting(false);
	}
}

void ADuckPlayerCharacter::ServerSetSprinting_Implementation(bool bNewSprinting)
{
	bIsSprinting = bNewSprinting && !IsDead();
	SprintGraceTimer = bIsSprinting ? 0.22f : 0.f;
	ApplyEffectiveMoveSpeed(CachedBaseMoveSpeed);
}

void ADuckPlayerCharacter::ServerCutJumpVelocity_Implementation()
{
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (MoveComp->IsFalling() && MoveComp->Velocity.Z > 180.f)
		{
			MoveComp->Velocity.Z *= 0.56f;
		}
	}
}

float ADuckPlayerCharacter::GetDashRechargeDuration() const
{
	float CDR = 0.f;
	if (const UDuckAttributeSet* AS = GetDuckAttributeSet())
	{
		CDR = FMath::Clamp(AS->GetCooldownReduction(), 0.f, 0.75f);
	}
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	const UDuckCharacterClassData* Class = PS ? PS->GetSelectedClass() : nullptr;
	const auto* Dash = Class && Class->UtilityAbility ? Cast<UGA_DuckDash>(Class->UtilityAbility->GetDefaultObject()) : nullptr;
	return FMath::Max(0.45f, (Dash ? Dash->RechargeSeconds : 2.f) * (1.0f - CDR));
}

bool ADuckPlayerCharacter::ConsumeDashCharge()
{
	if (DashCharges <= 0)
	{
		return false;
	}
	const bool bWasFull = (DashCharges >= MaxDashCharges);
	DashCharges = FMath::Max(0, DashCharges - 1);
	if (bWasFull || DashRechargeTimer <= 0.f)
	{
		DashRechargeTimer = GetDashRechargeDuration();
	}
	return true;
}

void ADuckPlayerCharacter::RestoreOneDashCharge()
{
	DashCharges = FMath::Min(MaxDashCharges, DashCharges + 1);
	if (DashCharges >= MaxDashCharges)
	{
		DashRechargeTimer = 0.f;
	}
}

void ADuckPlayerCharacter::RefillDashCharges()
{
	DashCharges = MaxDashCharges;
	DashRechargeTimer = 0.f;
}

UDuckPlayerMovement* ADuckPlayerCharacter::GetDuckMovement() const
{
	return CastChecked<UDuckPlayerMovement>(GetCharacterMovement());
}

EDuckMove ADuckPlayerCharacter::GetShownMove() const
{
	return HasAuthority() || IsLocallyControlled() ? GetDuckMovement()->GetMove() : ReplicatedMove;
}

FVector ADuckPlayerCharacter::GetShownHookPoint() const
{
	return HasAuthority() || IsLocallyControlled() ? GetDuckMovement()->GetHookPoint() : FVector(ReplicatedHookPoint);
}

bool ADuckPlayerCharacter::IsShownChargingPunch() const
{
	return !IsDead() && (HasAuthority() || IsLocallyControlled() ? GetDuckMovement()->IsChargingPunch() : bReplicatedPunchCharge);
}

float ADuckPlayerCharacter::GetShownPunchScore() const
{
	if (IsShownChargingPunch()) return UDuckPlayerMovement::ScorePunch(GetVelocity().Size());
	return HasAuthority() || IsLocallyControlled() ? GetDuckMovement()->GetPunchScore() : ReplicatedPunchScore / 255.f;
}

bool ADuckPlayerCharacter::IsShownHovering() const
{
	return !IsDead() && (HasAuthority() || IsLocallyControlled() ? GetDuckMovement()->IsHovering() : bReplicatedHover);
}

void ADuckPlayerCharacter::LaunchPredicted(const FVector& LaunchVelocity, bool bOverrideXY, bool bOverrideZ)
{
	GetDuckMovement()->TrustOwner(0.6f);
	LaunchCharacter(LaunchVelocity, bOverrideXY, bOverrideZ);
}

void ADuckPlayerCharacter::ServerAirJump_Implementation(FVector_NetQuantize LaunchVelocity, bool bOverrideXY)
{
	if (IsDead()) return;
	LaunchPredicted(LaunchVelocity.GetClampedToMaxSize(7000.f), bOverrideXY, true);
}

void ADuckPlayerCharacter::ServerPadFlight_Implementation()
{
	if (!IsDead()) GetDuckMovement()->FollowOwnerFlight();
}

void ADuckPlayerCharacter::ServerConfirmPunch_Implementation(float Score)
{
	ConfirmedPunch = Score;
	ConfirmedPunchTime = GetWorld()->GetTimeSeconds();
	if (GetDuckMovement()->GetMove() == EDuckMove::Punch) ApplyConfirmedPunch();
}

void ADuckPlayerCharacter::ApplyConfirmedPunch()
{
	if (GetWorld()->GetTimeSeconds() - ConfirmedPunchTime < 0.6) GetDuckMovement()->ConfirmPunchScore(ConfirmedPunch);
}

int32 ADuckPlayerCharacter::StrikeAlong(const FVector& From, const FVector& To, float Radius, float Scale, float ProcCoefficient, TSet<TWeakObjectPtr<AActor>>& Struck, const FVector& Knock)
{
	UDuckAbilitySystemComponent* ASC = GetDuckASC();
	if (!HasAuthority() || !ASC) return 0;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);
	TArray<FHitResult> Hits;
	// A tiny extra length keeps the sweep valid when the duck barely moved.
	GetWorld()->SweepMultiByObjectType(Hits, From, To + FVector(0.f, 0.f, 1.f), FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Radius), Params);
	int32 Count = 0;
	for (const FHitResult& Hit : Hits)
	{
		AActor* Target = Hit.GetActor();
		ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target);
		if (!Enemy || Enemy->IsDead() || Enemy->IsBurrowed()) continue;
		if (Struck.Contains(Target)) continue;
		Struck.Add(Target);
		++Count;
		ASC->ApplyDamageToTarget(Target, 0.f, Scale, DuckTags::Damage_Physical, ProcCoefficient, this, nullptr);
		MulticastSpawnNiagara(Target->GetActorLocation() + FVector(0.f, 0.f, 40.f), Knock.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion")), 1.05f);
		if (!Enemy->IsDead() && !Enemy->IsBoss()) Enemy->LaunchCharacter(Knock, true, true);
	}
	if (Count > 0)
	{
		MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_PunchHit.SFX_PunchHit")), GetActorLocation(), 0.95f, 1.f);
		if (CombatJuice) CombatJuice->TriggerAsymmetricHitstop(true, true);
	}
	return Count;
}

void ADuckPlayerCharacter::ServerTickMoves()
{
	const UDuckPlayerMovement* Movement = GetDuckMovement();
	const EDuckMove Move = Movement->GetMove();
	const FVector Here = GetActorLocation();
	if (Move == EDuckMove::Dive || ReplicatedMove == EDuckMove::Dive)
	{
		if (ReplicatedMove != EDuckMove::Dive)
		{
			DiveStruck.Reset();
			DiveFrom = Here;
			MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_DiveFlip.SFX_DiveFlip")), Here, 0.85f, 1.f);
		}
		const FVector Push = GetVelocity().GetSafeNormal2D() * 420.f + FVector(0.f, 0.f, 260.f);
		StrikeAlong(DiveFrom, Here, 175.f * UDuckRelicComponent::GetAreaScale(this), DiveDamageScale, 1.f, DiveStruck, Push);
		DiveFrom = Here;
		if (Move != EDuckMove::Dive && !Movement->IsFalling())
		{
			// A heavy landing you hear and feel, but it hurts nobody.
			MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_DiveLand.SFX_DiveLand")), Here, 1.f, 1.f);
			ClientPunchCamera(FVector::DownVector, 20.f, 0.2f, -2.5f);
		}
	}
	ReplicatedMove = Move;
	bReplicatedHover = Movement->IsHovering();
	if (Move == EDuckMove::Hook) ReplicatedHookPoint = Movement->GetHookPoint();
	bReplicatedPunchCharge = Movement->IsChargingPunch();
	if (Move == EDuckMove::Punch) ReplicatedPunchScore = uint8(FMath::RoundToInt(Movement->GetPunchScore() * 255.f));
}

/** The fist drawn back while the punch is held ready. It trembles and grows with the speed that goes into the blow. */
void ADuckPlayerCharacter::WindFist(float DeltaTime, EDuckMove Move, FRotator& RigRot, FVector& WepLoc, FRotator& LeftWing, FRotator& RightWing)
{
	const bool bCharging = IsShownChargingPunch(), bFlying = Move == EDuckMove::Punch;
	FistPower = FMath::FInterpTo(FistPower, bCharging || bFlying ? GetShownPunchScore() : 0.f, DeltaTime, 9.f);
	const float Size = 1.f + 0.55f * FistPower;
	if (WeaponPivot && (bCharging || bFlying || !WeaponPivot->GetRelativeScale3D().Equals(FVector::OneVector, .001))) WeaponPivot->SetRelativeScale3D(FVector(Size));

	// A dash, a dive or a hook has its own pose. The fist comes back up after it.
	WindWeight = FMath::FInterpTo(WindWeight, bCharging && Move == EDuckMove::None ? 1.f : 0.f, DeltaTime, 14.f);
	if (WindWeight < 0.01f) return;
	WindTime += DeltaTime;
	const float W = WindWeight;
	const float Shake = FMath::Sin(WindTime * 85.f) * (0.5f + 2.6f * FistPower) * W;
	RigRot.Yaw += 34.f * W + Shake;
	RigRot.Pitch += 6.f * W;
	WepLoc += FVector(-40.f, 12.f, 6.f) * W + FVector(0.f, Shake, 0.f);
	RightWing += FRotator(34.f, 0.f, 26.f) * W;
	LeftWing.Roll -= 34.f * W;
}

void ADuckPlayerCharacter::AddMovePose(float DeltaTime, FVector& RigLoc, FRotator& RigRot, FVector& WepLoc, FRotator& WepRot, FRotator& LeftWing, FRotator& RightWing)
{
	if (const FVector Offset = GetArrivalOffset(); !Offset.IsZero())
	{
		TurnRigAround(ArrivalTumble.Quaternion(), FVector(0.f, 0.f, 58.f), RigLoc, RigRot);
		RigLoc += GetActorQuat().UnrotateVector(Offset) / GetActorScale3D().Z;
		LeftWing.Roll -= ArrivalWings;
		RightWing.Roll += ArrivalWings;
		return;
	}
	const EDuckMove Move = IsDead() ? EDuckMove::None : GetShownMove();
	if (Move != PoseMove && Move != EDuckMove::None)
	{
		PoseMove = Move;
		PoseTime = 0.f;
	}
	WindFist(DeltaTime, Move, RigRot, WepLoc, LeftWing, RightWing);
	// These poses replace the spin of a normal dash.
	if (Move != EDuckMove::None && ActiveAnimAction == EDuckAnimAction::DashRoll) ActiveAnimAction = EDuckAnimAction::None;
	PoseTime += DeltaTime;
	PoseWeight = FMath::FInterpTo(PoseWeight, Move == EDuckMove::None ? 0.f : 1.f, DeltaTime, 18.f);
	if (PoseWeight < 0.01f) return;

	const float W = PoseWeight;
	const FVector Belly(0.f, 0.f, 58.f);
	// Up or down with the flight
	const FVector Flight = GetActorQuat().UnrotateVector(GetVelocity().GetSafeNormal());
	const float Climb = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Flight.Z, -1.0, 1.0)));
	auto Lean = [&](float Pitch) { TurnRigAround(FRotator(Pitch * W, 0.f, 0.f).Quaternion(), Belly, RigLoc, RigRot); };
	switch (PoseMove)
	{
	case EDuckMove::Hook:
		// Hangs from the hook hand, body trailing
		Lean(-34.f + Climb * 0.5f);
		RigRot.Roll += FMath::Clamp(Flight.Y * 40.f, -28.f, 28.f) * W;
		WepLoc += FVector(26.f, -4.f, 26.f) * W;
		RightWing += FRotator(-46.f, 0.f, 24.f) * W;
		LeftWing.Roll -= 30.f * W;
		break;
	case EDuckMove::Burst:
		Lean(-46.f);
		LeftWing.Roll -= 26.f * W;
		RightWing.Roll += 26.f * W;
		break;
	case EDuckMove::Dive:
	{
		const float Flip = FMath::Clamp(PoseTime / 0.3f, 0.f, 1.f);
		Lean(-360.f * FMath::SmoothStep(0.f, 1.f, Flip) - 104.f * FMath::SmoothStep(0.5f, 1.f, Flip));
		LeftWing.Roll += 30.f * W;
		RightWing.Roll -= 30.f * W;
		break;
	}
	case EDuckMove::Punch:
		// Straight as an arrow behind the fist
		Lean(-74.f + Climb);
		RigRot.Yaw -= 26.f * W;
		WepLoc += FVector(42.f, -26.f, 18.f) * W;
		RightWing += FRotator(-70.f, 0.f, 10.f) * W;
		LeftWing.Pitch += 40.f * W;
		break;
	default:
		break;
	}
}

void ADuckPlayerCharacter::PoseArrival(const FVector& Offset, const FRotator& Tumble, float WingSpread)
{
	ArrivalOffset = Offset;
	ArrivalTumble = Tumble;
	ArrivalWings = WingSpread;
	ArrivalFrame = GFrameCounter;
}

FVector ADuckPlayerCharacter::GetArrivalOffset() const
{
	// Falls back by itself when the film ends, however it ends.
	return ArrivalFrame > 0 && GFrameCounter <= ArrivalFrame + 1 ? ArrivalOffset : FVector::ZeroVector;
}

void ADuckPlayerCharacter::LandArrival()
{
	ArrivalFrame = 0;
	TriggerLandingDip();
	if (CombatJuice) CombatJuice->TriggerSquashStretch(FVector(1.3f, 1.3f, 0.66f), 12.f);
}

void ADuckPlayerCharacter::LoadRollShots(int32 Count, float Seconds)
{
	if (!HasAuthority()) return;
	const auto* State = GetWorld()->GetGameState();
	const bool bExpires = Count > 0 && Seconds > 0.f && State;
	RollShots = Count;
	RollShotsEnd = bExpires ? State->GetServerWorldTimeSeconds() + Seconds : 0.;
	FTimerManager& Clock = GetWorldTimerManager();
	Clock.ClearTimer(RollShotTimer);
	if (bExpires) Clock.SetTimer(RollShotTimer, FTimerDelegate::CreateWeakLambda(this, [this]() { LoadRollShots(0); }), Seconds, false);
}

float ADuckPlayerCharacter::GetRollShotsLeft() const
{
	const auto* State = GetWorld()->GetGameState();
	if (RollShots <= 0) return 0.f;
	return RollShotsEnd > 0. && State ? FMath::Clamp(float(RollShotsEnd - State->GetServerWorldTimeSeconds()) / UGA_DuckProjectileAttack::RollShotSeconds, 0.f, 1.f) : 1.f;
}

bool ADuckPlayerCharacter::TryConsumePhantomChainReset()
{
	if (!HasAuthority()) return false;
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	if ((Now - PhantomChainWindowStart) > 4.0)
	{
		PhantomChainWindowStart = Now;
		PhantomChainResetsUsed = 0;
	}
	if (PhantomChainResetsUsed >= 2)
	{
		return false;
	}
	++PhantomChainResetsUsed;
	RestoreOneDashCharge();
	return true;
}

void ADuckPlayerCharacter::AdvanceDashRecharge(float Seconds)
{
	if (DashCharges >= MaxDashCharges || Seconds <= 0.f) return;
	if (DashRechargeTimer <= 0.f) DashRechargeTimer = GetDashRechargeDuration();
	DashRechargeTimer = FMath::Max(0.f, DashRechargeTimer - Seconds);
	if (DashRechargeTimer <= 0.f && HasAuthority())
	{
		++DashCharges;
		DashRechargeTimer = DashCharges < MaxDashCharges ? GetDashRechargeDuration() : 0.f;
	}
}

static const FName PhaseDashSourceName(TEXT("Duck.PhaseDash"));

void ADuckPlayerCharacter::ResetSandboxMovement()
{
	CancelSprint();
	RefillDashCharges();
	LastDashDirection = FVector::ZeroVector;
	GetDuckMovement()->CancelPunchCharge();
	GetDuckMovement()->StopMove();
	LoadRollShots(0);
	PhantomChainWindowStart = -100.0;
	PhantomChainResetsUsed = 0;
	JumpBufferRemaining = 0.f;
	AirJumpsUsed = 0;
	if (auto* Movement = GetCharacterMovement())
	{
		Movement->RemoveRootMotionSource(PhaseDashSourceName);
		Movement->ClearAccumulatedForces();
		Movement->StopMovementImmediately();
	}
}

void ADuckPlayerCharacter::BeginPhaseDash(const FVector& Direction, float Speed, float Duration)
{
	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp) return;

	// A launch above MaxWalkSpeed immediately brakes. Override horizontal movement
	// for the burst so character movement still handles sweeps, slopes and prediction.
	MoveComp->RemoveRootMotionSource(PhaseDashSourceName);
	TSharedPtr<FRootMotionSource_ConstantForce> Dash = MakeShared<FRootMotionSource_ConstantForce>();
	Dash->InstanceName = PhaseDashSourceName;
	Dash->AccumulateMode = ERootMotionAccumulateMode::Override;
	Dash->Priority = 5;
	LastDashDirection = Direction;
	Dash->Force = Direction * FMath::Max(Speed, MoveComp->MaxWalkSpeed * 2.5f);
	Dash->Duration = Duration;
	Dash->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	Dash->Settings.UnSetFlag(ERootMotionSourceSettingsFlags::DisablePartialEndTick);
	Dash->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
	// Comes out of the dash a little faster than running, and never slower than it went in.
	Dash->FinishVelocityParams.ClampVelocity = FMath::Max<float>(MoveComp->MaxWalkSpeed * 1.3f, MoveComp->Velocity.Size2D());
	GetDuckMovement()->TrustOwner(Duration + 0.3f);
	if (MoveComp->IsFalling())
	{
		// Catch a fall once, but keep an upward jump and allow jumps during the dash.
		MoveComp->Velocity.Z = FMath::Max(MoveComp->Velocity.Z, 0.0);
	}
	MoveComp->ApplyRootMotionSource(Dash);

	if (IsLocallyControlled())
	{
		PunchCamera(-Direction, 6.f, 0.09f);
		if (CombatJuice)
		{
			CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"),
				GetActorLocation(), 0.80f, 1.08f, 0.04f);
		}
	}
}

UDuckAbilitySystemComponent* ADuckPlayerCharacter::GetDuckASC() const
{
	if (const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		return PS->GetDuckASC();
	}
	return nullptr;
}

UDuckAttributeSet* ADuckPlayerCharacter::GetDuckAttributeSet() const
{
	if (const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		return PS->GetDuckAttributeSet();
	}
	return nullptr;
}

void ADuckPlayerCharacter::InitAbilityActorInfoFromPlayerState()
{
	ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();
	if (!PS) return;

	UDuckAbilitySystemComponent* ASC = PS->GetDuckASC();
	if (!ASC) return;

	ASC->InitAbilityActorInfo(PS, this);
	BindMoveSpeedAttribute(ASC);

	if (!bASCInitialized && HasAuthority())
	{
		bASCInitialized = true;
		if (UDuckAttributeSet* AS = PS->GetDuckAttributeSet())
		{
			AS->OnOutOfHealth.AddUObject(this, &ADuckPlayerCharacter::HandleOutOfHealth);
			AS->OnDamageTaken.AddUObject(this, &ADuckPlayerCharacter::HandleDamageTaken);
		}
	}

	if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
	{
		Inv->OnInventoryChanged.AddUniqueDynamic(this, &ADuckPlayerCharacter::RefreshEquippedWeaponVisual);
	}
	if (HasAuthority())
	{
		if (UDuckRelicComponent* Relics = PS->GetRelicComponent())
		{
			Relics->SyncOrbitalStateToHero(false);
		}
	}

	RefreshVisualsFromClass();
}

void ADuckPlayerCharacter::RefreshVisualsFromClass()
{
	const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();
	const UDuckCharacterClassData* HeroClass = PS ? PS->GetSelectedClass() : nullptr;
	DressAsHero(HeroClass, PS ? PS->GetSkin() : nullptr);
	GetDuckMovement()->bCanHover = HeroClass && HeroClass->ClassId == TEXT("PyreSeer");
	RefreshEquippedWeaponVisual();
}

void ADuckCharacterBase::DressAsHero(const UDuckCharacterClassData* ClassData, const FDuckSkinDef* Skin)
{
	const FString ClassId = ClassData ? ClassData->ClassId.ToString() : FString();
	LocomotionGait = (ClassId == TEXT("PyreSeer"))
		? EDuckLocomotionGait::OracleLevitate
		: EDuckLocomotionGait::HeroBiped;
	if (Skin && (Skin->IsDefault() || !FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Skin->GetMeshPath())))) Skin = nullptr;
	const bool bHasPortrait = ClassData && ((Skin && TryApplyCustomMesh(Skin->GetMeshPath(), 1.f)) || TryApplyCustomMesh(
		FString::Printf(TEXT("/Game/Duck/Meshes/SM_DuckHero_%s.SM_DuckHero_%s"), *ClassId, *ClassId), 1.f));
	if (!bHasPortrait)
	{
		TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_DuckHero.SM_DuckHero"), 1.f);
	}
	SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_DuckHero_FootL.SM_DuckHero_FootL"), DuckHeroPartMounts::FootLOffset, FRotator::ZeroRotator, 1.0f);
	SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_DuckHero_FootR.SM_DuckHero_FootR"), DuckHeroPartMounts::FootROffset, FRotator::ZeroRotator, 1.0f);
	SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_DuckHero_WingL.SM_DuckHero_WingL"), DuckHeroPartMounts::WingLOffset, FRotator::ZeroRotator, 1.0f);
	SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_DuckHero_WingR.SM_DuckHero_WingR"), DuckHeroPartMounts::WingROffset, FRotator::ZeroRotator, 1.0f);

	if (bHasPortrait)
	{
		// Share the body's material instances so animated parts match its finish and hit flashes.
		auto ShareMaterial = [&](FName BodySlot, FName LimbSlot)
		{
			const int32 Index = CustomStylizedMesh->GetMaterialIndex(BodySlot);
			if (Index == INDEX_NONE) return;
			UMaterialInterface* Material = CustomStylizedMesh->GetMaterial(Index);
			if (!Material) return;
			for (UStaticMeshComponent* Limb : {AnimPartL1.Get(), AnimPartR1.Get(), AnimPartL2.Get(), AnimPartR2.Get()})
			{
				const int32 Slot = Limb ? Limb->GetMaterialIndex(LimbSlot) : INDEX_NONE;
				if (Slot != INDEX_NONE) Limb->SetMaterial(Slot, Material);
			}
		};
		const FString Prefix = TEXT("M_") + ClassId;
		ShareMaterial(FName(*(Prefix + TEXT("Plate"))), TEXT("M_HeroArmor"));
		ShareMaterial(FName(*(Prefix + TEXT("Trim"))), TEXT("M_HeroGold"));
		const FName Down(*(Prefix + TEXT("Down")));
		ShareMaterial(Down, TEXT("M_FeatherYellow"));
		ShareMaterial(Down, TEXT("M_FeatherCream"));
		ShareMaterial(TEXT("M_PortraitBill"), TEXT("M_BeakOrange"));
		ShareMaterial(TEXT("M_PortraitLeather"), TEXT("M_HeroLeather"));
		RebuildCustomMeshMIDs();
	}
	if (ClassData)
	{
		SetStylizedColors(Skin ? Skin->Primary : ClassData->PrimaryColor, Skin ? Skin->Accent : ClassData->AccentColor);
		SetActorScale3D(FVector(ClassData->CharacterScale));
	}
	else
	{
		SetStylizedColors(FLinearColor(0.18f, 0.78f, 1.0f, 1.f), FLinearColor(1.0f, 0.85f, 0.25f, 1.f));
	}
}

void ADuckPlayerCharacter::RefreshEquippedWeaponVisual()
{
	UpdateWeaponMesh();	// Puts the weapon's own materials back

	const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();
	PaintWeapon(PS ? PS->GetSkin() : nullptr);
}

void ADuckCharacterBase::PaintWeapon(const FDuckSkinDef* Skin)
{
	if (!Skin || Skin->IsDefault() || !bHasCustomWeapon) return;
	if (WeaponPaintSkin != Skin->SkinId)
	{
		WeaponPaint.Reset();
		WeaponPaintSkin = Skin->SkinId;
	}
	const TArray<FName> Slots = WeaponMesh->GetMaterialSlotNames();
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		// This runs on every inventory change, so remember which repaints exist.
		TObjectPtr<UMaterialInterface>* Paint = WeaponPaint.Find(Slots[Index]);
		if (!Paint)
		{
			FString Slot = Slots[Index].ToString();
			Slot.RemoveFromStart(TEXT("M_"));
			const FString Name = FString::Printf(TEXT("MI_Skin_%s_%s"), *Skin->SkinId.ToString(), *Slot);
			const FString Package = TEXT("/Game/Duck/Materials/Skins/") + Name;
			Paint = &WeaponPaint.Add(Slots[Index], FPackageName::DoesPackageExist(Package)
				? LoadObject<UMaterialInterface>(nullptr, *(Package + TEXT(".") + Name)) : nullptr);
		}
		if (*Paint) WeaponMesh->SetMaterial(Index, *Paint);
	}
}

void ADuckPlayerCharacter::UpdateWeaponMesh()
{
	const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();
	const UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	HoldWeapon(Inv ? Inv->EquippedWeapon.Get() : nullptr, PS ? PS->GetSelectedClass() : nullptr);
}

void ADuckCharacterBase::HoldWeapon(const UDuckItemData* Weapon, const UDuckCharacterClassData* ClassData)
{
	if (!Weapon)
	{
		if (ClassData && !ClassData->WeaponMeshPath.IsEmpty())
		{
			SetCustomWeaponMesh(ClassData->WeaponMeshPath, FVector(18.f, 44.f, 56.f), FRotator(28.f, -16.f, -12.f), 0.88f);
			return;
		}
		SetCustomWeaponMesh(TEXT(""), FVector(18.f, 44.f, 56.f), FRotator::ZeroRotator, 1.0f);
		return;
	}

	const FName WeaponId = Weapon->ItemId;
	if (WeaponId == FName(TEXT("StarforgedCarbine")))
	{
		if (SetCustomWeaponMesh(
			TEXT("/Game/Duck/Meshes/SM_Weapon_StarforgedCarbine.SM_Weapon_StarforgedCarbine"),
			FVector(18.f, 44.f, 56.f),
			FRotator(0.f, -4.f, 0.f),
			0.78f))
		{
			// Glowing emitter core at the tip of the muzzle brake (see build_weapons.py)
			SetWeaponMuzzle(FVector(78.5f, 0.f, 14.f));
		}
	}
	else if (WeaponId == FName(TEXT("ThundercladBlade")))
	{
		SetCustomWeaponMesh(
			TEXT("/Game/Duck/Meshes/SM_Weapon_ThundercladBlade.SM_Weapon_ThundercladBlade"),
			FVector(18.f, 44.f, 56.f),
			FRotator(38.f, -22.f, -18.f),
			0.88f);
	}
	else if (WeaponId == FName(TEXT("VoidfangEdge")) || WeaponId == FName(TEXT("Weapon_VoidfangEdge")))
	{
		SetCustomWeaponMesh(
			TEXT("/Game/Duck/Meshes/SM_Weapon_VoidfangEdge.SM_Weapon_VoidfangEdge"),
			FVector(18.f, 44.f, 56.f),
			FRotator(32.f, -18.f, -14.f),
			0.86f);
	}
	else if (WeaponId == FName(TEXT("Weapon_SolarStaff")) || WeaponId == FName(TEXT("SolarStaff")))
	{
		if (SetCustomWeaponMesh(
			TEXT("/Game/Duck/Meshes/SM_Weapon_SolarStaff.SM_Weapon_SolarStaff"),
			FVector(20.f, 54.f, 50.f),
			FRotator(-12.f, 10.f, 22.f),
			0.88f))
		{
			// Glowing solar orb tip on the staff
			SetWeaponMuzzle(FVector(12.f, 0.f, 118.f));
		}
	}
	else if (WeaponId == FName(TEXT("Weapon_GroveHalberd")) || WeaponId == FName(TEXT("GroveHalberd")))
	{
		if (SetCustomWeaponMesh(
			TEXT("/Game/Duck/Meshes/SM_Weapon_GroveHalberd.SM_Weapon_GroveHalberd"),
			FVector(20.f, 54.f, 48.f),
			FRotator(-14.f, 18.f, 24.f),
			0.88f))
		{
			// Emerald grove blade tip
			SetWeaponMuzzle(FVector(16.f, 0.f, 112.f));
		}
	}
	else if (ClassData && !ClassData->WeaponMeshPath.IsEmpty())
	{
		SetCustomWeaponMesh(ClassData->WeaponMeshPath, FVector(18.f, 44.f, 56.f), FRotator(28.f, -16.f, -12.f), 0.88f);
	}
	else
	{
		SetCustomWeaponMesh(TEXT(""), FVector(18.f, 44.f, 56.f), FRotator::ZeroRotator, 1.0f);
	}
}

void ADuckPlayerCharacter::PunchCamera(FVector ImpulseDir, float Strength, float ShakeDuration, float FovDelta)
{
	if (!IsLocallyControlled()) return;
	if (const ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetController()))
	{
		if (!PC->OptionCameraShake) return;
	}

	const FVector LocalImpulse = GetActorRotation().UnrotateVector(ImpulseDir.GetSafeNormal());
	CamPunchVelocity += LocalImpulse * (Strength * 16.f);
	if (ShakeDuration > 0.f)
	{
		CamShakeDuration = FMath::Max(CamShakeDuration, ShakeDuration);
		CamShakeRemaining = FMath::Max(CamShakeRemaining, ShakeDuration);
		CamShakeStrength = FMath::Max(CamShakeStrength, Strength);
	}
	if (!FMath::IsNearlyZero(FovDelta))
	{
		CamFovPunch = FMath::Clamp(CamFovPunch + FovDelta, -8.f, 14.f);
	}
}

void ADuckPlayerCharacter::ClientPunchCamera_Implementation(FVector ImpulseDir, float Strength, float ShakeDuration, float FovDelta)
{
	PunchCamera(ImpulseDir, Strength, ShakeDuration, FovDelta);
}

void ADuckPlayerCharacter::MulticastPlayItemUsed_Implementation(FLinearColor Color, bool bHealing)
{
	ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation(), Color, 25.f, 190.f, 0.4f, EDuckVfxShape::ShockwaveRing);
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"), GetActorLocation() + FVector(0.f, 0.f, 48.f), FRotator::ZeroRotator, FVector(1.1f));
	if (CombatJuice)
	{
		CombatJuice->TriggerSquashStretch(FVector(0.90f, 0.90f, 1.18f), 12.f);
		CombatJuice->PlayStylizedSfxByPath(
			bHealing ? TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime") : TEXT("/Game/Duck/Audio/SFX_ShrineActivate.SFX_ShrineActivate"),
			GetActorLocation(), 0.75f, 1.1f, 0.05f);
	}
}

void ADuckPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Movement feel: Coyote time, jump buffer, dynamic descent gravity, sprint auto-cancel & dash recharge
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		const bool bFalling = MoveComp->IsFalling();
		if (!bFalling)
		{
			TimeSinceGrounded = 0.f;
			bCanCoyoteJump = true;
		}
		else
		{
			TimeSinceGrounded += DeltaTime;
		}

		if (JumpBufferRemaining > 0.f)
		{
			JumpBufferRemaining = FMath::Max(0.f, JumpBufferRemaining - DeltaTime);
		}

		if (HasAuthority()) ServerTickMoves();

		// Auto-cancel sprint when stopping or no longer moving forward/diagonally
		if (bIsSprinting && IsLocallyControlled())
		{
			if (SprintGraceTimer > 0.f)
			{
				SprintGraceTimer = FMath::Max(0.f, SprintGraceTimer - DeltaTime);
			}
			else
			{
				const FVector InputVec = GetLastMovementInputVector();
				const float FwdDot = FVector::DotProduct(InputVec, GetActorForwardVector());
				if (FwdDot < 0.20f)
				{
					CancelSprint();
				}
			}
		}
	}

	// 2-charge Dash recharge (server-authoritative, predicted smoothly on local client)
	if (HasAuthority() || IsLocallyControlled())
	{
		AdvanceDashRecharge(DeltaTime);
	}

	// Smooth camera punch spring, trauma micro-shake, FOV punch, and downed framing pull-back
	if (FollowCamera && CameraBoom && IsLocallyControlled())
	{
		const EDuckMove Move = GetDuckMovement()->GetMove();
		const bool bDashing = GetCharacterMovement()->GetRootMotionSource(PhaseDashSourceName).IsValid()
			|| Move == EDuckMove::Hook || Move == EDuckMove::Burst || Move == EDuckMove::Dive || Move == EDuckMove::Punch;
		const bool bDowned = IsDead();

		// Pull downed camera slightly back and higher so downed hero/totem never clips the bottom edge
		const float TargetArm = bDowned ? 560.f : BaseArmLength;
		CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, TargetArm, DeltaTime, 6.f);

		// Damped spring for directional impact punch (stiffness 240, damping 20), solved exactly so long frames cannot blow it up
		constexpr float PunchFrequencyHz = 2.4656f;
		constexpr float PunchDampingRatio = 0.6455f;
		FMath::SpringDamper(CamPunchOffset, CamPunchVelocity, FVector::ZeroVector, FVector::ZeroVector, DeltaTime, PunchFrequencyHz, PunchDampingRatio);
		CamPunchOffset = CamPunchOffset.GetClampedToMaxSize(36.f);

		FVector TargetBaseSocket = BaseSocketOffset;
		if (bDowned)
		{
			TargetBaseSocket.Z = 135.f;
		}
		CameraBoom->SocketOffset = FMath::VInterpTo(CameraBoom->SocketOffset, TargetBaseSocket + CamPunchOffset, DeltaTime, 28.f);

		// Subtle trauma pitch/roll shake
		if (CamShakeRemaining > 0.f && CamShakeDuration > KINDA_SMALL_NUMBER)
		{
			CamShakeRemaining = FMath::Max(0.f, CamShakeRemaining - DeltaTime);
			const float Trauma = FMath::Clamp(CamShakeRemaining / CamShakeDuration, 0.f, 1.f);
			const float ShakeMag = Trauma * Trauma * FMath::Clamp(CamShakeStrength * 0.11f, 0.4f, 2.6f);
			const float TimeSec = GetWorld()->GetTimeSeconds();
			FollowCamera->SetRelativeRotation(FRotator(
				FMath::Sin(TimeSec * 67.f) * ShakeMag,
				0.f,
				FMath::Cos(TimeSec * 83.f) * ShakeMag * 1.15f));
		}
		else
		{
			CamShakeDuration = 0.f;
			CamShakeStrength = 0.f;
			FollowCamera->SetRelativeRotation(FMath::RInterpTo(FollowCamera->GetRelativeRotation(), FRotator::ZeroRotator, DeltaTime, 18.f));
		}

		// Match the speed kick to predicted movement, independent of the longer invulnerability effect.
		const ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(GetController());
		const float BaseFov = DuckPC ? FMath::Clamp(DuckPC->OptionFieldOfView, 75.f, 110.f) : 90.f;
		CamFovPunch = FMath::FInterpTo(CamFovPunch, 0.f, DeltaTime, 10.f);
		const float TargetFOV = BaseFov + (bDashing ? 8.f : 0.f) + (bIsSprinting ? 5.f : 0.f) + CamFovPunch;
		FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFOV, DeltaTime, bDashing ? 24.f : 14.f));

		FollowCamera->PostProcessSettings.bOverride_MotionBlurAmount = true;
		FollowCamera->PostProcessSettings.MotionBlurAmount = DuckPC && DuckPC->OptionMotionBlur ? 0.5f : 0.f;

		// When a wall pushes the camera into the duck, hide it from its own player only (never while in menus!).
		// OwnerNoSee is separate from the visibility flags used by death, revive and the mesh swaps.
		const bool bInMenu = (DuckPC && DuckPC->ActiveMenuScreen != EDuckMenuScreen::None);
		const float CameraDist = FVector::Dist(FollowCamera->GetComponentLocation(), GetActorLocation());
		const bool bTooClose = !bInMenu && (CameraDist < (bHiddenFromOwnCamera ? 160.f : 130.f));
		if (bTooClose != bHiddenFromOwnCamera)
		{
			bHiddenFromOwnCamera = bTooClose;
			ForEachComponent<UMeshComponent>(false, [bTooClose](UMeshComponent* MeshComp) { MeshComp->SetOwnerNoSee(bTooClose); });
		}
	}

	if (GetNetMode() != NM_DedicatedServer && ReplicatedOrbitalCount > 0)
	{
		UpdateOrbitalVisuals();
	}

	if (HasAuthority() && !IsDead())
	{
		UpdateFallRescue(DeltaTime);
	}
}

void ADuckPlayerCharacter::UpdateFallRescue(float DeltaTime)
{
	const ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	const ADuckWorldBuilder* WorldBuilder = GM ? GM->GetWorldBuilder() : nullptr;
	if (!WorldBuilder) return;

	const bool bTrapped = IsCaught(DeltaTime, WorldBuilder->GetRegion());
	if (bTrapped || GetActorLocation().Z < ADuckWorldBuilder::FallRescueZ)
	{
		TrappedTime = WedgeTime = GroundTime = StrayTime = 0.f;
#if WITH_DEV_AUTOMATION_TESTS
		++RescueCount;
#endif
		const FVector Dest = GetFallRescueLocation(bTrapped);
		GetCharacterMovement()->StopMovementImmediately();
		if (!TeleportTo(Dest, GetActorRotation()))
		{
			SetActorLocation(Dest, false, nullptr, ETeleportType::TeleportPhysics);
		}
		MulticastSpawnVfx(Dest, FLinearColor(0.25f, 0.95f, 1.0f, 1.f), 25.f, 240.f, 0.45f, EDuckVfxShape::ShockwaveRing);
		return;
	}

	SafeGroundTimer -= DeltaTime;
	if (SafeGroundTimer <= 0.f && GetCharacterMovement()->IsMovingOnGround())
	{
		SafeGroundTimer = 0.4f;
		// A ledge or a cave roof that only a lucky jump reaches is no place to be sent back to.
		auto* Paths = UDuckPathfinder::Get(GetWorld());
		const FVector Feet = GetActorLocation() - FVector(0., 0., GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		if ((!Paths || !Paths->Covers(Feet) || (Paths->IsReachable(Feet) && Paths->IsConnected(Feet))) &&
			WorldBuilder->IsSafeStandingSpot(Feet))
		{
			LastSafeLocation = GetActorLocation();
		}
	}
}

/** Server: held fast by the scenery, or trying to get out of a place that has no way out */
bool ADuckPlayerCharacter::IsCaught(float DeltaTime, const FDuckRegion* Region)
{
	const auto* Move = Cast<UDuckPlayerMovement>(GetCharacterMovement());
	auto* Paths = UDuckPathfinder::Get(GetWorld());
	const FVector At = GetActorLocation();
	if (!Move || !Paths || !Paths->Covers(At) || Move->GetMove() != EDuckMove::None || Move->HasRootMotionSources() ||
		!(Move->IsFalling() || Move->IsMovingOnGround()))
	{
		TrappedTime = WedgeTime = GroundTime = StrayTime = 0.f;
		return false;
	}

	// On opposing steep faces CharacterMovement can land and fall again on
	// alternate frames without the capsule moving at all. Require repeated
	// falling in the same small volume, and forgive a brief floor contact.
	const float Elapsed = FMath::Min(DeltaTime, .1f);
	GroundTime = Move->IsMovingOnGround() ? GroundTime + Elapsed : 0.f;
	if (GroundTime > .25f || FVector::DistSquared(At, WedgeFrom) > FMath::Square(45.))
	{
		WedgeFrom = At;
		WedgeTime = 0.f;
	}
	else if (Move->IsFalling())
	{
		WedgeTime += Elapsed;
		if (WedgeTime >= 1.25f) return true;
	}

	// Only investigate a small enclosure after sustained attempts to leave.
	// A ledge being outside the path grid, or pushing into a wall, is not proof.
	const FVector Feet = At - FVector(0., 0., GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	if (FVector::DistSquared2D(At, StrayFrom) > FMath::Square(340.))
	{
		StrayFrom = At;
		StrayTime = TrappedTime = 0.f;
	}
	if (!Move->GetCurrentAcceleration().IsNearlyZero(1.)) StrayTime += Elapsed;
	else StrayTime = 0.f;
	if (!Move->IsMovingOnGround()) return false;
	// A player on a prop or cave roof is above the sampled land. Only
	// diagnose an isolated floor when the feet actually rest on it.
	const bool bStranded = Region && Region->IsStranded(Feet);
	TrappedTime = bStranded ? TrappedTime + Elapsed : 0.f;
	if (StrayTime < 4.f && TrappedTime < 6.f) return false;
	StrayTime = TrappedTime = 0.f;
	return !Paths->CanGetOut(Feet, this, bStranded);
}

FVector ADuckPlayerCharacter::GetFallRescueLocation(bool bTrapped) const
{
	const ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	const ADuckWorldBuilder* WorldBuilder = GM ? GM->GetWorldBuilder() : nullptr;
	if (!WorldBuilder) return GetActorLocation();

	// A spot remembered from the other island is no use after the party has been teleported
	const FVector Loc = GetActorLocation();
	// The last good feet position may still be inside the same ring of rocks.
	const double Clearance = bTrapped ? 450. : 0.;
	const bool bRemembered = LastSafeLocation.IsSet() && FVector::Dist2D(*LastSafeLocation, Loc) >= Clearance &&
		WorldBuilder->GetIslandEntryPoint(*LastSafeLocation) == WorldBuilder->GetIslandEntryPoint(Loc);
	// A long flight can end far from there. Then the closest ground to the fall saves the walk back.
	FVector Feet;
	auto* Paths = UDuckPathfinder::Get(GetWorld());
	if (Paths && (!bRemembered || FVector::Dist2D(*LastSafeLocation, Loc) > 3500.) && Paths->FindStandingSpot(FVector2D(Loc), 6000., Feet, Clearance, bTrapped ? &Loc.Z : nullptr))
	{
		return Feet + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 10.f);
	}
	if (bRemembered)
	{
		return *LastSafeLocation + FVector(0.f, 0.f, 10.f);
	}
	return WorldBuilder->GetIslandEntryPoint(Loc);
}

void ADuckPlayerCharacter::Landed(const FHitResult& Hit)
{
	const float ImpactSpeed = FMath::Max(0.f, static_cast<float>(-GetVelocity().Z));
	Super::Landed(Hit);
	AirJumpsUsed = 0;
	TimeSinceGrounded = 0.f;
	bCanCoyoteJump = true;
	TriggerLandingDip();
	if (CombatJuice)
	{
		CombatJuice->TriggerSquashStretch(FVector(1.22f, 1.22f, 0.78f), 16.f);
	}
	// A harder landing spreads the dust farther along the ground. Keep dash embers out of ordinary jumps.
	const float Spread = FMath::GetMappedRangeValueClamped(FVector2D(180.f, 920.f), FVector2D(0.72f, 1.7f), -GetVelocity().Z);
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"),
		Hit.ImpactPoint + Hit.ImpactNormal * 10.f, FRotator::ZeroRotator, FVector(Spread, Spread, 0.85f));
	PunchCamera(FVector::DownVector, 7.f, 0.10f, 0.f);

	OnPlayerLanded.Broadcast(Hit);
	if (HasAuthority() && !IsDead())
	{
		if (auto* ASC = GetDuckASC())
		{
			FGameplayEventData Event;
			Event.EventTag = DuckTags::Event_Combat_OnLand;
			Event.Instigator = this;
			Event.Target = this;
			Event.EventMagnitude = ImpactSpeed;
			ASC->HandleGameplayEvent(Event.EventTag, &Event);
		}
	}

	// Execute buffered jump immediately upon touching down
	if (JumpBufferRemaining > 0.f && !IsDead())
	{
		JumpBufferRemaining = 0.f;
		DoDuckJump();
	}
}

void ADuckPlayerCharacter::DoDuckJump()
{
	if (IsDead()) return;

	UCharacterMovementComponent* MoveComp = GetCharacterMovement();
	if (!MoveComp) return;

	// The movement itself reads this press: it dives out of a dash or cancels the flying punch.
	if (GetDuckMovement()->TakesJumpPress()) return;

	const bool bGrounded = !MoveComp->IsFalling();
	const bool bCoyoteValid = (bCanCoyoteJump && TimeSinceGrounded <= 0.13f);

	if (bGrounded || bCoyoteValid)
	{
		bCanCoyoteJump = false;
		JumpBufferRemaining = 0.f;
		if (bGrounded)
		{
			Jump();
			ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"),
				MoveComp->GetActorFeetLocation() + FVector::UpVector * 14.f, GetActorRotation(), FVector(1.1f, 1.1f, 1.45f));
		}
		else
		{
			// Coyote jump after just stepping off a ledge
			const FVector Leap(0.f, 0.f, MoveComp->JumpZVelocity);
			LaunchCharacter(Leap, false, true);
			if (!HasAuthority()) ServerAirJump(Leap, false);
		}
		if (CombatJuice)
		{
			CombatJuice->TriggerSquashStretch(FVector(0.84f, 0.84f, 1.24f), 15.f);
			CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_JumpPop.SFX_JumpPop"), GetActorLocation(), 0.75f, 1.0f, 0.08f);
		}
		return;
	}

	int32 BonusJumps = 0;
	if (const UDuckAttributeSet* AS = GetDuckAttributeSet())
	{
		BonusJumps = FMath::FloorToInt(AS->GetBonusJumps());
	}

	if (AirJumpsUsed < BonusJumps)
	{
		AirJumpsUsed++;
		bCanCoyoteJump = false;
		JumpBufferRemaining = 0.f;

		// Preserve speed while steering XY smoothly toward current movement input
		FVector InputDir = GetLastMovementInputVector();
		InputDir.Z = 0.f;
		FVector LaunchVel(0.f, 0.f, 660.f);
		// The champion's own midair jump comes first. Those after it come from Phantom Feather and go higher.
		const auto* DuckState = GetPlayerState<ADuckPlayerState>();
		const auto* Champion = DuckState ? DuckState->GetSelectedClass() : nullptr;
		if (Champion && AirJumpsUsed > FMath::FloorToInt(Champion->BaseBonusJumps)) LaunchVel.Z *= DuckState->GetRelicComponent()->GetAirJumpSpeedScale();
		bool bOverrideXY = false;
		if (!InputDir.IsNearlyZero())
		{
			InputDir.Normalize();
			const float DesiredSpeed = FMath::Max(GetVelocity().Size2D(), MoveComp->MaxWalkSpeed * 0.88f);
			LaunchVel.X = InputDir.X * DesiredSpeed;
			LaunchVel.Y = InputDir.Y * DesiredSpeed;
			bOverrideXY = true;
		}
		LaunchCharacter(LaunchVel, bOverrideXY, true);
		if (!HasAuthority()) ServerAirJump(LaunchVel, bOverrideXY);
		if (CombatJuice)
		{
			CombatJuice->TriggerSquashStretch(FVector(0.82f, 0.82f, 1.28f), 15.f);
			CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_JumpPop.SFX_JumpPop"), GetActorLocation(), 0.85f, 1.18f, 0.06f);
		}
		MulticastSpawnVfx(GetActorLocation() - FVector(0.f, 0.f, 70.f), FLinearColor(0.5f, 1.f, 0.9f, 1.f), 15.f, 120.f, 0.25f, EDuckVfxShape::ShockwaveRing);
	}
	else
	{
		// Buffer the jump input so pressing Space slightly before touchdown jumps cleanly on arrival
		JumpBufferRemaining = 0.14f;
	}
}

void ADuckPlayerCharacter::DoDuckJumpReleased()
{
	StopJumping();
	if (GetDuckMovement()->GetMove() != EDuckMove::None) return;
	if (UCharacterMovementComponent* MoveComp = GetCharacterMovement())
	{
		if (MoveComp->IsFalling() && MoveComp->Velocity.Z > 180.f)
		{
			MoveComp->Velocity.Z *= 0.56f;
			if (!HasAuthority())
			{
				ServerCutJumpVelocity();
			}
		}
	}
}

FVector ADuckPlayerCharacter::GetAimDirectionFromPoint(const FVector& StartPoint, float TraceDist) const
{
	if (!FollowCamera)
	{
		return GetControlRotation().Vector();
	}

	const FVector CamLoc = FollowCamera->GetComponentLocation();
	const FVector CamDir = GetControlRotation().Vector();
	const FVector TraceEnd = CamLoc + CamDir * TraceDist;

	// Begin at the muzzle's depth so cover between the camera and the player can never bend shots backwards
	const float MuzzleDepth = FMath::Max(0.f, FVector::DotProduct(StartPoint - CamLoc, CamDir));
	const FVector TraceStart = CamLoc + CamDir * MuzzleDepth;

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, TraceStart, TraceEnd, ECC_Visibility, Params);

	// Capsules ignore Visibility, so look for targets in front of that point separately
	TArray<FHitResult> PawnHits;
	GetWorld()->LineTraceMultiByObjectType(PawnHits, TraceStart, bHit ? FVector(Hit.ImpactPoint) : TraceEnd, FCollisionObjectQueryParams(ECC_Pawn), Params);
	for (const FHitResult& PawnHit : PawnHits)
	{
		const ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(PawnHit.GetActor());
		if (Enemy && !Enemy->IsDead())
		{
			Hit = PawnHit;
			bHit = true;
			break;
		}
	}

	FVector AimPoint = TraceEnd;
	if (bHit)
	{
		// Minimum convergence distance keeps point-blank shots from veering sideways out of the barrel
		constexpr float MinConvergence = 250.f;
		AimPoint = TraceStart + CamDir * FMath::Max(Hit.Distance, MinConvergence);
	}

	return (AimPoint - StartPoint).GetSafeNormal();
}

AActor* ADuckPlayerCharacter::FindFocusedInteractable(FText& OutPrompt, int32& OutCost) const
{
	OutPrompt = FText::GetEmpty();
	OutCost = 0;

	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	if (!GetWorld()->OverlapMultiByChannel(
		Overlaps,
		GetActorLocation(),
		FQuat::Identity,
		ECC_WorldDynamic,
		FCollisionShape::MakeSphere(340.f),
		Params))
	{
		return nullptr;
	}

	AActor* BestActor = nullptr;
	float BestDistSq = FLT_MAX;

	for (const FOverlapResult& Res : Overlaps)
	{
		AActor* Candidate = Res.GetActor();
		if (!Candidate || !Candidate->Implements<UDuckInteractableInterface>()) continue;

		if (!IDuckInteractableInterface::Execute_CanInteract(Candidate, const_cast<ADuckPlayerCharacter*>(this)))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(GetActorLocation(), Candidate->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			BestActor = Candidate;
		}
	}

	if (BestActor)
	{
		OutPrompt = IDuckInteractableInterface::Execute_GetInteractPrompt(BestActor, const_cast<ADuckPlayerCharacter*>(this));
		OutCost = IDuckInteractableInterface::Execute_GetInteractCost(BestActor);
	}

	return BestActor;
}

void ADuckPlayerCharacter::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	MulticastDamageNumber(HitLocation, Damage, bWasCrit, false);

	// Heavy damage camera impact punch
	const FVector KnockDir = InstigatorActor
		? (GetActorLocation() - InstigatorActor->GetActorLocation()).GetSafeNormal()
		: -GetActorForwardVector();
	const float PunchStrength = FMath::Clamp(Damage * 0.45f, 8.f, 24.f) * (bWasCrit ? 1.35f : 1.0f);
	ClientPunchCamera(KnockDir, PunchStrength, bWasCrit ? 0.22f : 0.14f, bWasCrit ? -3.0f : -1.2f);
}

void ADuckPlayerCharacter::HandleOutOfHealth(AActor* InstigatorActor, AActor* Causer, float KillingDamage)
{
	EnterDownedState(InstigatorActor);
}

void ADuckPlayerCharacter::EnterDownedState(AActor* Killer)
{
	if (!HasAuthority() || IsDead()) return;

	GetDuckMovement()->CancelPunchCharge();
	GetDuckMovement()->StopMove();
	LoadRollShots(0);

	if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
	{
		ASC->AddLooseGameplayTag(DuckTags::State_Downed);
	}
	if (ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		PS->SetIsDowned(true);
		++PS->RunStats.Downs;
	}

	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);

	// Spawn Co-op Revive Totem at death spot, or back on land if that is out over the ocean where no teammate can reach it
	FVector TotemLoc = GetActorLocation();
	FHitResult LandHit;
	if (!GetWorld()->LineTraceSingleByObjectType(LandHit, TotemLoc, TotemLoc - FVector(0.f, 0.f, 3000.f), FCollisionObjectQueryParams(ECC_WorldStatic))
		|| LandHit.ImpactPoint.Z < ADuckWorldBuilder::MinLandZ)
	{
		TotemLoc = GetFallRescueLocation();
	}
	else if (auto* Paths = UDuckPathfinder::Get(GetWorld()); Paths && Paths->Covers(TotemLoc) &&
		!Paths->IsReachable(LandHit.ImpactPoint))
	{
		// Nor can they climb a cliff or the roof of a cave for it.
		FVector Feet;
		TotemLoc = Paths->FindStandingSpot(FVector2D(LandHit.ImpactPoint), 6000., Feet, 0., &LandHit.ImpactPoint.Z)
			? Feet + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) : GetFallRescueLocation();
	}
	PlaceReviveTotem(TotemLoc);

	MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.f, 0.25f, 0.2f, 1.f), 25.f, 240.f, 0.6f, EDuckVfxShape::PillarBeam);

	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->NoteBlow(Killer);
		GM->CheckTeamWipe();
	}
}

void ADuckPlayerCharacter::ReviveAtLocation(const FVector& Location)
{
	if (!HasAuthority()) return;

	if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
	{
		ASC->RemoveLooseGameplayTag(DuckTags::State_Downed);
		ASC->RemoveLooseGameplayTag(DuckTags::State_Dead);
		if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
		{
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), AS->GetMaxHealth() * 0.8f);
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), AS->GetMaxHealth() * 0.25f);
		}
		ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 2.5f, 1.0f);
	}

	if (ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		PS->SetIsDowned(false);
	}

	SetActorLocation(Location + FVector(0.f, 0.f, 100.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);

	if (ActiveReviveTotem.IsValid())
	{
		ActiveReviveTotem->Destroy();
		ActiveReviveTotem.Reset();
	}

	MulticastSpawnVfx(GetActorLocation(), FLinearColor(0.25f, 1.0f, 0.65f, 1.f), 30.f, 340.f, 0.55f, EDuckVfxShape::ShockwaveRing);
}

void ADuckPlayerCharacter::PlaceReviveTotem(const FVector& Place)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADuckReviveTotem* Totem = GetWorld()->SpawnActor<ADuckReviveTotem>(Place, FRotator::ZeroRotator, Params))
	{
		Totem->BindToDownedPlayer(this);
		ActiveReviveTotem = Totem;
	}
}

void ADuckPlayerCharacter::CarryFallen(const FVector& Place)
{
	if (!HasAuthority() || !IsDead()) return;
	SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
	// A totem does not replicate movement, so a new one takes its place.
	RemoveReviveTotem();
	PlaceReviveTotem(Place);
}

void ADuckPlayerCharacter::RemoveReviveTotem()
{
	if (ActiveReviveTotem.IsValid()) ActiveReviveTotem->Destroy();
	ActiveReviveTotem.Reset();
}
