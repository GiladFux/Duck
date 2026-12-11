#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckGameMode.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "World/DuckInteractableInterface.h"
#include "World/DuckReviveTotem.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"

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

	RefreshVisualsFromClass();
}

void ADuckPlayerCharacter::RefreshVisualsFromClass()
{
	TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_DuckHero.SM_DuckHero"), 1.0f);

	if (const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		if (const UDuckCharacterClassData* ClassData = PS->GetSelectedClass())
		{
			SetStylizedColors(ClassData->PrimaryColor, ClassData->AccentColor);
			SetActorScale3D(FVector(ClassData->CharacterScale));
			return;
		}
	}
	SetStylizedColors(FLinearColor(0.18f, 0.78f, 1.0f, 1.f), FLinearColor(1.0f, 0.85f, 0.25f, 1.f));
}

void ADuckPlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Smooth dash FOV punch on local client
	if (FollowCamera && IsLocallyControlled())
	{
		const bool bDashing = GetDuckASC() && GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Dashing);
		const float TargetFOV = bDashing ? 104.f : 90.f;
		FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFOV, DeltaTime, 12.f));
	}

	// Server stamina & shield passive regeneration
	if (HasAuthority() && !IsDead())
	{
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

void ADuckPlayerCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	AirJumpsUsed = 0;
	if (CombatJuice)
	{
		CombatJuice->TriggerSquashStretch(FVector(1.20f, 1.20f, 0.80f), 16.f);
	}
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

	FHitResult Hit;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	FVector AimPoint = TraceEnd;
	if (GetWorld()->LineTraceSingleByChannel(Hit, CamLoc, TraceEnd, ECC_Visibility, Params))
	{
		AimPoint = Hit.ImpactPoint;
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

	// Spawn Co-op Revive Totem at death spot
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADuckReviveTotem* Totem = GetWorld()->SpawnActor<ADuckReviveTotem>(GetActorLocation(), FRotator::ZeroRotator, Params))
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
