#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckGameMode.h"
#include "Boss/DuckBossPylon.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Stage/DuckWorldBuilder.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "World/DuckInteractableInterface.h"
#include "World/DuckReviveTotem.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"

namespace DuckHeroPartMounts
{
	static const FVector FootLOffset(-2.f, -15.f, 26.f);
	static const FVector FootROffset(-2.f, 15.f, 26.f);
	static const FVector WingLOffset(-4.f, -32.f, 56.f);
	static const FVector WingROffset(-4.f, 32.f, 56.f);
}

ADuckPlayerCharacter::ADuckPlayerCharacter()
{
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = true;
	bUseControllerRotationRoll = false;

	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 720.f, 0.f);
	GetCharacterMovement()->JumpZVelocity = 620.f;
	GetCharacterMovement()->AirControl = 0.65f;
	GetCharacterMovement()->GravityScale = 1.45f;
	GetCharacterMovement()->MaxWalkSpeed = 640.f;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 420.f;
	CameraBoom->SocketOffset = FVector(0.f, 70.f, 80.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 14.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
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

	RefreshVisualsFromClass();
}

void ADuckPlayerCharacter::RefreshVisualsFromClass()
{
	LocomotionGait = EDuckLocomotionGait::HeroBiped;
	TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_DuckHero.SM_DuckHero"), 1.0f);
	SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_DuckHero_FootL.SM_DuckHero_FootL"), DuckHeroPartMounts::FootLOffset, FRotator::ZeroRotator, 1.0f);
	SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_DuckHero_FootR.SM_DuckHero_FootR"), DuckHeroPartMounts::FootROffset, FRotator::ZeroRotator, 1.0f);
	SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_DuckHero_WingL.SM_DuckHero_WingL"), DuckHeroPartMounts::WingLOffset, FRotator::ZeroRotator, 1.0f);
	SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_DuckHero_WingR.SM_DuckHero_WingR"), DuckHeroPartMounts::WingROffset, FRotator::ZeroRotator, 1.0f);

	if (const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		if (const UDuckCharacterClassData* ClassData = PS->GetSelectedClass())
		{
			SetStylizedColors(ClassData->PrimaryColor, ClassData->AccentColor);
			SetActorScale3D(FVector(ClassData->CharacterScale));
			RefreshEquippedWeaponVisual();
			return;
		}
	}
	SetStylizedColors(FLinearColor(0.18f, 0.78f, 1.0f, 1.f), FLinearColor(1.0f, 0.85f, 0.25f, 1.f));
	RefreshEquippedWeaponVisual();
}

void ADuckPlayerCharacter::RefreshEquippedWeaponVisual()
{
	const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();
	const UDuckInventoryComponent* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	const UDuckItemData* Weapon = Inv ? Inv->EquippedWeapon.Get() : nullptr;

	if (!Weapon)
	{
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
	else if (WeaponId == FName(TEXT("VoidfangEdge")))
	{
		SetCustomWeaponMesh(
			TEXT("/Game/Duck/Meshes/SM_Weapon_VoidfangEdge.SM_Weapon_VoidfangEdge"),
			FVector(18.f, 44.f, 56.f),
			FRotator(32.f, -18.f, -14.f),
			0.86f);
	}
	else
	{
		SetCustomWeaponMesh(TEXT(""), FVector(18.f, 44.f, 56.f), FRotator::ZeroRotator, 1.0f);
	}
}

void ADuckPlayerCharacter::PunchCamera(FVector ImpulseDir, float Strength, float ShakeDuration, float FovDelta)
{
	if (!IsLocallyControlled()) return;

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

	// Smooth camera punch spring, trauma micro-shake, FOV punch, and downed framing pull-back
	if (FollowCamera && CameraBoom && IsLocallyControlled())
	{
		const bool bDashing = GetDuckASC() && GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Dashing);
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

		// Crisp FOV punch + dash widen (+10 deg)
		CamFovPunch = FMath::FInterpTo(CamFovPunch, 0.f, DeltaTime, 10.f);
		const float TargetFOV = 90.f + (bDashing ? 10.f : 0.f) + CamFovPunch;
		FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFOV, DeltaTime, 14.f));

		// When a wall pushes the camera into the duck, hide it from its own player only.
		// OwnerNoSee is separate from the visibility flags used by death, revive and the mesh swaps.
		const float CameraDist = FVector::Dist(FollowCamera->GetComponentLocation(), GetActorLocation());
		const bool bTooClose = CameraDist < (bHiddenFromOwnCamera ? 160.f : 130.f);
		if (bTooClose != bHiddenFromOwnCamera)
		{
			bHiddenFromOwnCamera = bTooClose;
			ForEachComponent<UMeshComponent>(false, [bTooClose](UMeshComponent* MeshComp) { MeshComp->SetOwnerNoSee(bTooClose); });
		}
	}

	// Server stamina & shield passive regeneration
	if (HasAuthority() && !IsDead())
	{
		UpdateFallRescue(DeltaTime);

		if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
		{
			if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
			{
				const float CurStam = AS->GetStamina();
				const float MaxStam = AS->GetMaxStamina();
				if (CurStam < MaxStam)
				{
					ASC->SetNumericAttributeBase(UDuckAttributeSet::GetStaminaAttribute(), FMath::Min(MaxStam, CurStam + 22.f * DeltaTime));
				}
			}
		}
	}
}

void ADuckPlayerCharacter::UpdateFallRescue(float DeltaTime)
{
	const ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	const ADuckWorldBuilder* WorldBuilder = GM ? GM->GetWorldBuilder() : nullptr;
	if (!WorldBuilder) return;

	if (GetActorLocation().Z < ADuckWorldBuilder::FallRescueZ)
	{
		const FVector Dest = GetFallRescueLocation();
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
		if (WorldBuilder->IsSafeStandingSpot(GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight())))
		{
			LastSafeLocation = GetActorLocation();
		}
	}
}

FVector ADuckPlayerCharacter::GetFallRescueLocation() const
{
	const ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	const ADuckWorldBuilder* WorldBuilder = GM ? GM->GetWorldBuilder() : nullptr;
	if (!WorldBuilder) return GetActorLocation();

	// A spot remembered from the other island is no use after the party has been teleported
	const FVector Loc = GetActorLocation();
	if (LastSafeLocation.IsSet() && WorldBuilder->IsNearBossArena(*LastSafeLocation) == WorldBuilder->IsNearBossArena(Loc))
	{
		return *LastSafeLocation + FVector(0.f, 0.f, 10.f);
	}
	return WorldBuilder->GetIslandEntryPoint(Loc);
}

void ADuckPlayerCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	AirJumpsUsed = 0;
	TriggerLandingDip();
	if (CombatJuice)
	{
		CombatJuice->TriggerSquashStretch(FVector(1.22f, 1.22f, 0.78f), 16.f);
	}
	// Ground dust burst on landing
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst"), Hit.ImpactPoint + FVector(0.f, 0.f, 8.f), FRotator::ZeroRotator, FVector(0.55f));
	PunchCamera(FVector::DownVector, 7.f, 0.10f, 0.f);
}

void ADuckPlayerCharacter::DoDuckJump()
{
	if (IsDead()) return;

	if (!GetCharacterMovement()->IsFalling())
	{
		Jump();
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
		LaunchCharacter(FVector(0.f, 0.f, 640.f), false, true);
		if (CombatJuice)
		{
			CombatJuice->TriggerSquashStretch(FVector(0.82f, 0.82f, 1.28f), 15.f);
			CombatJuice->PlayStylizedSfxByPath(TEXT("/Game/Duck/Audio/SFX_JumpPop.SFX_JumpPop"), GetActorLocation(), 0.85f, 1.18f, 0.06f);
		}
		MulticastSpawnVfx(GetActorLocation() - FVector(0.f, 0.f, 70.f), FLinearColor(0.5f, 1.f, 0.9f, 1.f), 15.f, 120.f, 0.25f, EDuckVfxShape::ShockwaveRing);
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
		if ((Enemy && !Enemy->IsDead()) || Cast<ADuckBossPylon>(PawnHit.GetActor()))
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

	if (UDuckAbilitySystemComponent* ASC = GetDuckASC())
	{
		ASC->AddLooseGameplayTag(DuckTags::State_Downed);
	}
	if (ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		PS->SetIsDowned(true);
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
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADuckReviveTotem* Totem = GetWorld()->SpawnActor<ADuckReviveTotem>(TotemLoc, FRotator::ZeroRotator, Params))
	{
		Totem->BindToDownedPlayer(this);
		ActiveReviveTotem = Totem;
	}

	MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.f, 0.25f, 0.2f, 1.f), 25.f, 240.f, 0.6f, EDuckVfxShape::PillarBeam);

	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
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
