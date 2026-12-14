#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameState.h"
#include "Core/DuckGameMode.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckWorldBuilder.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

namespace DuckBoss
{
	constexpr float QuakeRadius = 1550.f;
	constexpr float RayWindup = 1.1f;
	constexpr float CalderaReach = 655.f;
	constexpr float FloorOffset = 140.f;

	EDuckBossForm FormForStage(int32 Stage)
	{
		return static_cast<EDuckBossForm>((FMath::Max(1, Stage) - 1) % 3);
	}
}

FString ADuckBossCharacter::GetStageBossTitle(int32 StageIndex)
{
	const TCHAR* DefaultTitle;
	switch (DuckBoss::FormForStage(StageIndex))
	{
	case EDuckBossForm::Eclipse: DefaultTitle = TEXT("VEIL OF THE ECLIPSE"); break;
	case EDuckBossForm::Caldera: DefaultTitle = TEXT("THE CALDERA KING"); break;
	default: DefaultTitle = TEXT("THE PRISM WARDEN"); break;
	}
	return DuckBalance::BossText(StageIndex, TEXT("DisplayName"), DefaultTitle);
}

FString ADuckBossCharacter::GetStageBossHint(int32 StageIndex)
{
	const TCHAR* DefaultHint;
	switch (DuckBoss::FormForStage(StageIndex))
	{
	case EDuckBossForm::Eclipse: DefaultHint = TEXT("Follow the blink and escape the star seals"); break;
	case EDuckBossForm::Caldera: DefaultHint = TEXT("Jump the quake or climb to high ground"); break;
	default: DefaultHint = TEXT("Shelter behind ruins and shatter the pylons"); break;
	}
	return DuckBalance::BossText(StageIndex, TEXT("Description"), DefaultHint);
}

FLinearColor ADuckBossCharacter::GetSpellColor() const
{
	switch (Form)
	{
	case EDuckBossForm::Eclipse: return FLinearColor(.67f, .13f, 1.f);
	case EDuckBossForm::Caldera: return FLinearColor(1.f, .17f, .025f);
	default: return FLinearColor(.09f, .82f, 1.f);
	}
}

ADuckBossCharacter::ADuckBossCharacter()
{
	bIsBoss = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	DisplayTitle = TEXT("THE PRISM WARDEN");

	BarrierDomeMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BarrierDomeMesh"));
	BarrierDomeMesh->SetupAttachment(RootComponent);
	BarrierDomeMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BarrierDomeMesh->SetRelativeScale3D(FVector(3.4f));
	BarrierDomeMesh->SetVisibility(false);
	BarrierDomeMesh->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		BarrierDomeMesh->SetStaticMesh(SphereMesh.Object);
	}
}

void ADuckBossCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckBossCharacter, Form);
	DOREPLIFETIME(ADuckBossCharacter, Move);
	DOREPLIFETIME(ADuckBossCharacter, GimmickState);
	DOREPLIFETIME(ADuckBossCharacter, BossPhase);
	DOREPLIFETIME(ADuckBossCharacter, RemainingActivePylons);
}

void ADuckBossCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority()) OnRep_Form();
	OnRep_GimmickState();

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (BaseMat && BarrierDomeMesh)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			const FLinearColor ShieldCol(0.20f, 0.92f, 1.0f, 1.f);
			MID->SetVectorParameterValue(TEXT("ShieldColor"), ShieldCol);
			MID->SetScalarParameterValue(TEXT("OpacityScale"), 0.85f);
			MID->SetScalarParameterValue(TEXT("PulseSpeed"), 2.6f);
			MID->SetScalarParameterValue(TEXT("RimPower"), 2.6f);
			// Fallback parameters in case M_DuckEmissive / BasicShapeMaterial was loaded
			MID->SetVectorParameterValue(TEXT("Color"), ShieldCol);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), ShieldCol * 2.2f);
			MID->SetScalarParameterValue(TEXT("Opacity"), 0.28f);
			BarrierDomeMesh->SetMaterial(0, MID);
		}
	}
}

void ADuckBossCharacter::OnRep_Form()
{
	ClearArticulatedParts();
	SetStylizedColors(FLinearColor(.14f, .08f, .19f), GetSpellColor());
	switch (Form)
	{
	case EDuckBossForm::PrismWarden:
		SetActorScale3D(FVector(2.35f));
		LocomotionGait = EDuckLocomotionGait::BehemothStomp;
		TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossDuck.SM_BossDuck"), .55f);
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_PortalRuneRing.SM_PortalRuneRing"),
			FVector(-70, 0, 124), FRotator::ZeroRotator, .59f);
		break;
	case EDuckBossForm::Eclipse:
		SetActorScale3D(FVector(1.32f));
		LocomotionGait = EDuckLocomotionGait::OracleLevitate;
		TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossEclipse.SM_BossEclipse"), .76f);
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Weaver_RingOuter.SM_Weaver_RingOuter"),
			FVector(-10, 0, 118), FRotator::ZeroRotator, 1.08f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Weaver_RingInner.SM_Weaver_RingInner"),
			FVector(-10, 0, 118), FRotator::ZeroRotator, 1.22f);
		for (UStaticMeshComponent* Jewel : {AnimPartL2.Get(), AnimPartR2.Get()})
		{
			SetArticulatedPartMesh(Jewel, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt"),
				FVector(0, 0, 120), FRotator(90, 0, 0), .81f);
		}
		break;
	case EDuckBossForm::Caldera:
		SetActorScale3D(FVector(2.75f));
		LocomotionGait = EDuckLocomotionGait::BehemothStomp;
		TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossCaldera.SM_BossCaldera"), .364f);
		SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_Caldera_Fist.SM_Caldera_Fist"),
			FVector(0, -148, 287) * .364f, FRotator::ZeroRotator, .364f);
		SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_Caldera_Fist.SM_Caldera_Fist"),
			FVector(0, 148, 287) * .364f, FRotator::ZeroRotator, .364f);
		break;
	}
}

void ADuckBossCharacter::AnimateRegalia(float DeltaTime)
{
	if (Form == EDuckBossForm::Eclipse)
	{
		OrbitAngle = FMath::Fmod(OrbitAngle + DeltaTime * (Move == EDuckBossMove::Moonstep ? 6.f : 1.7f), 2.f * PI);
		const FVector Offset(149.f * FMath::Cos(OrbitAngle), 149.f * FMath::Sin(OrbitAngle),
			42.f * FMath::Cos(2.f * OrbitAngle));
		AnimPartL2->SetRelativeLocation(FVector(0, 0, 115) + Offset);
		AnimPartR2->SetRelativeLocation(FVector(0, 0, 115) - Offset);
	}
	else if (Form == EDuckBossForm::Caldera)
	{
		const bool bRaised = Move == EDuckBossMove::Airborne || Move == EDuckBossMove::Quake;
		FistLift = FMath::FInterpTo(FistLift, bRaised ? 1.f : 0.f, DeltaTime, bRaised ? 5.f : 24.f);
		const float Swing = 23.f * FMath::Sin(WalkBobPhase) * SmoothedMoveAlpha * (1.f - FistLift);
		AnimPartL2->SetRelativeRotation(FRotator(16.f + 113.f * FistLift + Swing, -19.f, 0.f));
		AnimPartR2->SetRelativeRotation(FRotator(16.f + 113.f * FistLift - Swing, 19.f, 0.f));
	}
}

void ADuckBossCharacter::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter, const TArray<ADuckBossPylon*>& InPylons)
{
	if (!HasAuthority() || !AttributeSet) return;

	ArenaCenter = InArenaCenter;
	Form = DuckBoss::FormForStage(StageIndex);
	OnRep_Form();
	MoveTimer = 1.45f;
	const double FloorZ = ArenaCenter.Z - DuckBoss::FloorOffset;
	SetActorLocation(FVector(GetActorLocation().X, GetActorLocation().Y,
		FloorZ + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
	MulticastSpawnVfx(GetCharacterMovement()->GetActorFeetLocation(), GetSpellColor(), 80.f, 650.f, .72f, EDuckVfxShape::ShockwaveRing);
	ArenaPylons.Empty();
	for (ADuckBossPylon* P : InPylons)
	{
		if (P)
		{
			ArenaPylons.Add(P);
			P->OnPylonDestroyed.RemoveAll(this);
			P->OnPylonDestroyed.AddUObject(this, &ADuckBossCharacter::HandlePylonShattered);
			P->DeactivatePylon();
		}
	}

	BossHealthScale = 1.0f + (StageIndex - 1) * 0.65f + (ThreatLevel - 1.0f) * 0.25f;
	const float BaseHP = DuckBalance::BossValue(StageIndex, TEXT("BaseHealth"),
		Form == EDuckBossForm::Caldera ? 1480.f : (Form == EDuckBossForm::Eclipse ? 1080.f : 1250.f));
	const float MaxHP = FMath::RoundToFloat(BaseHP * BossHealthScale);
	AttributeSet->InitMaxHealth(MaxHP);
	AttributeSet->InitHealth(MaxHP);
	const float BaseAttack = DuckBalance::BossValue(StageIndex, TEXT("BaseAttackPower"), 24.f);
	AttributeSet->InitAttackPower(BaseAttack * (1.f + (StageIndex - 1) * 0.3f));
	AttributeSet->InitArmor(DuckBalance::BossValue(StageIndex, TEXT("BaseArmor"), 18.f));
	const float Speed = DuckBalance::BossValue(StageIndex, TEXT("MoveSpeed"),
		Form == EDuckBossForm::Caldera ? 375.f : (Form == EDuckBossForm::Eclipse ? 545.f : 440.f));
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute(), Speed);
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (Form == EDuckBossForm::Caldera)
	{
		GetCharacterMovement()->GravityScale = 4.8f;
		GetCharacterMovement()->AirControl = 0.f;
	}

	DisplayTitle = FString::Printf(TEXT("%s — STAGE %d"), *GetStageBossTitle(StageIndex), StageIndex);
	BossPhase = 1;
	GimmickState = EDuckBossGimmickState::ActiveCombat;
	bTriggeredPhase2 = false;
	bTriggeredPhase3 = false;

	SyncBossStateToGameState();
}

void ADuckBossCharacter::OnRep_GimmickState()
{
	if (BarrierDomeMesh)
	{
		BarrierDomeMesh->SetVisibility(GimmickState == EDuckBossGimmickState::PylonBarrierPhase);
	}
}

void ADuckBossCharacter::MulticastPlayBossSfx_Implementation(FName SfxAssetPath, float Volume, float Pitch)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || SfxAssetPath.IsNone())
	{
		return;
	}
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *SfxAssetPath.ToString()))
	{
		UGameplayStatics::PlaySoundAtLocation(World, Sound, GetActorLocation(), Volume, Pitch);
	}
}

void ADuckBossCharacter::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	Super::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);

	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent) return;

	if (Form != EDuckBossForm::PrismWarden)
	{
		const float HP = GetHealthPercent();
		const int32 Phase = HP <= .30f ? 3 : (HP <= .65f ? 2 : 1);
		if (Phase > BossPhase)
		{
			BossPhase = Phase;
			MulticastSpawnVfx(GetCharacterMovement()->GetActorFeetLocation(), GetSpellColor(), 90.f, 715.f, .5f, EDuckVfxShape::ShockwaveRing);
			MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_PylonShatter.SFX_PylonShatter"), .8f, .83f);
		}
		return;
	}

	// Clamp boss HP cleanly at 65% / 30% on phase transition hits so massive burst never skips Phase 2 or Phase 3 crystals
	if (GimmickState == EDuckBossGimmickState::ActiveCombat)
	{
		const float MaxHP = AttributeSet->GetMaxHealth();
		const float HPFrac = GetHealthPercent();
		if (!bTriggeredPhase2 && HPFrac <= 0.65f)
		{
			const float ClampedHP = FMath::Max(1.f, MaxHP * 0.65f);
			AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), ClampedHP);
			bTriggeredPhase2 = true;
			BossPhase = 2;
			StartPylonBarrierPhase(2);
		}
		else if (!bTriggeredPhase3 && HPFrac <= 0.30f)
		{
			const float ClampedHP = FMath::Max(1.f, MaxHP * 0.30f);
			AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), ClampedHP);
			bTriggeredPhase3 = true;
			BossPhase = 3;
			StartPylonBarrierPhase(3);
		}
	}
}

void ADuckBossCharacter::StartPylonBarrierPhase(int32 NumPylonsToActivate)
{
	if (!HasAuthority()) return;

	GimmickState = EDuckBossGimmickState::PylonBarrierPhase;
	OnRep_GimmickState();

	Move = EDuckBossMove::Pursue;
	MoveTimer = .6f;
	AttackIndex = 0;
	GetCharacterMovement()->StopMovementImmediately();
	SetActorLocation(ArenaCenter + FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - DuckBoss::FloorOffset + 3.f), false, nullptr, ETeleportType::TeleportPhysics);
	MulticastSpawnVfx(GetActorLocation(), FLinearColor(0.25f, 0.95f, 1.0f, 1.f), 60.f, 700.f, 0.6f, EDuckVfxShape::ShockwaveRing);
	MulticastPlayBossSfx(FName(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph")), 1.0f, 0.96f);

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_BossShattered, 0);
	}

	RemainingActivePylons = 0;
	const float PylonHP = 180.f * BossHealthScale;
	for (int32 i = 0; i < ArenaPylons.Num() && RemainingActivePylons < NumPylonsToActivate; ++i)
	{
		if (ADuckBossPylon* Pylon = ArenaPylons[i].Get())
		{
			Pylon->ActivatePylon(this, PylonHP);
			RemainingActivePylons++;
		}
	}
	if (RemainingActivePylons == 0)
	{
		// Nothing to shatter, so the barrier could never fall
		EnterShatteredWindow();
		return;
	}

	SyncBossStateToGameState();
}

void ADuckBossCharacter::HandlePylonShattered(ADuckBossPylon* Pylon)
{
	if (!HasAuthority() || GimmickState != EDuckBossGimmickState::PylonBarrierPhase) return;

	RemainingActivePylons = FMath::Max(0, RemainingActivePylons - 1);
	if (RemainingActivePylons == 0)
	{
		EnterShatteredWindow();
	}
	else
	{
		SyncBossStateToGameState();
	}
}

void ADuckBossCharacter::EnterShatteredWindow()
{
	Move = EDuckBossMove::Pursue;
	MoveTimer = .55f;
	GimmickState = EDuckBossGimmickState::ShatteredVulnerable;
	ShatteredTimer = 6.5f;
	OnRep_GimmickState();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 0);
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_BossShattered, 1);
	}

	MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.0f, 0.85f, 0.15f, 1.f), 80.f, 820.f, 0.7f, EDuckVfxShape::ShockwaveRing);
	SyncBossStateToGameState();
}

void ADuckBossCharacter::GetAdditionalRigAnimOffset(float DeltaTime, FVector& OutLocOffset, FRotator& OutRotOffset) const
{
	if (GimmickState == EDuckBossGimmickState::PylonBarrierPhase)
	{
		// Smooth ominous levitation during Impervious Barrier Phase
		OutLocOffset.Z += 46.f + FMath::Sin(BossAnimTime * 2.2f) * 16.f;
		OutRotOffset.Pitch += FMath::Sin(BossAnimTime * 1.4f) * 4.f;
		OutRotOffset.Roll += FMath::Cos(BossAnimTime * 1.1f) * 4.5f;
	}
	else if (GimmickState == EDuckBossGimmickState::ShatteredVulnerable)
	{
		// Slumped forward stagger kneel with tremor during +50% damage vulnerable window
		OutLocOffset.Z -= 28.f;
		OutRotOffset.Pitch -= 24.f;
		OutRotOffset.Roll += FMath::Sin(BossAnimTime * 34.f) * 3.5f;
		OutRotOffset.Yaw += FMath::Cos(BossAnimTime * 28.f) * 2.5f;
	}
	else if (Move == EDuckBossMove::Moonstep)
	{
		OutLocOffset.Z += 18.f;
		OutRotOffset.Roll += 11.f * FMath::Sin(OrbitAngle);
	}
	else if (Move == EDuckBossMove::Airborne)
	{
		OutRotOffset.Pitch += FMath::Clamp(GetVelocity().Z / 105., -22., 22.);
	}
	else if (Move == EDuckBossMove::Quake)
	{
		OutRotOffset.Pitch += 9.f * FistLift;
		OutRotOffset.Yaw += 2.f * FMath::Sin(BossAnimTime * 29.f);
	}
}

void ADuckBossCharacter::Tick(float DeltaTime)
{
	BossAnimTime += DeltaTime;
	Super::Tick(DeltaTime);
	if (IsDead()) return;
	if (GetNetMode() != NM_DedicatedServer) AnimateRegalia(DeltaTime);
	if (!HasAuthority()) return;

	if (GetActorLocation().Z < ADuckWorldBuilder::FallRescueZ)
	{
		GetCharacterMovement()->StopMovementImmediately();
		SetActorLocation(ArenaCenter + FVector::UpVector * 170.f, false, nullptr, ETeleportType::TeleportPhysics);
		Move = EDuckBossMove::Pursue;
		MoveTimer = 1.f;
	}

	if (GimmickState == EDuckBossGimmickState::ShatteredVulnerable)
	{
		ShatteredTimer -= DeltaTime;
		if (ShatteredTimer <= 0.f)
		{
			GimmickState = EDuckBossGimmickState::ActiveCombat;
			OnRep_GimmickState();
			AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_BossShattered, 0);
			if (!bTriggeredPhase3 && GetHealthPercent() <= .3f)
			{
				bTriggeredPhase3 = true;
				BossPhase = 3;
				StartPylonBarrierPhase(3);
			}
		}
		SyncBossStateToGameState();
		return;
	}

	MoveTimer -= DeltaTime;
	if (Move == EDuckBossMove::Pursue)
	{
		ADuckPlayerCharacter* Target = nullptr;
		double BestDistance = UE_DOUBLE_BIG_NUMBER;
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead()) continue;
			const double Distance = FVector::DistSquared(GetActorLocation(), It->GetActorLocation());
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Target = *It;
			}
		}

		if (Target)
		{
			const FVector Delta = Target->GetActorLocation() - GetActorLocation();
			const FVector Forward = Delta.GetSafeNormal2D();
			SetActorRotation(FMath::RInterpTo(GetActorRotation(), Forward.Rotation(), DeltaTime, 7.f));
			if (MoveTimer <= 0.f && GetCharacterMovement()->IsMovingOnGround())
			{
				StartMove(Target);
			}
			else if (GimmickState == EDuckBossGimmickState::ActiveCombat)
			{
				FVector Approach = Forward;
				if (Form == EDuckBossForm::Eclipse && Delta.Size2D() < 1450.f)
				{
					const FVector Side(-Forward.Y, Forward.X, 0);
					Approach = Side * (AttackIndex % 2 == 0 ? 1.f : -1.f);
				}
				else if (Delta.Size2D() <= (Form == EDuckBossForm::Caldera ? DuckBoss::CalderaReach : 410.f))
				{
					Approach = FVector::ZeroVector;
				}
				if (ADuckEnemyAIController* AI = Cast<ADuckEnemyAIController>(GetController()))
				{
					Approach = AI->GetSteeredDirection(DeltaTime, Target->GetActorLocation(), Approach);
				}
				if (!Approach.IsNearlyZero()) AddMovementInput(Approach, 1.f);
			}
		}
	}
	else if (Move == EDuckBossMove::Recover)
	{
		if (MoveTimer <= 0.f)
		{
			Move = EDuckBossMove::Pursue;
			MoveTimer = GimmickState == EDuckBossGimmickState::PylonBarrierPhase ? .35f : 1.05f - .15f * BossPhase;
		}
	}
	else if (MoveTimer <= 0.f && Move != EDuckBossMove::Airborne)
	{
		ReleaseMove();
	}
	SyncBossStateToGameState();
}

void ADuckBossCharacter::StartMove(ADuckPlayerCharacter* Target)
{
	using EMove = EDuckBossMove;
	// These phrases start with each boss's signature move and always include
	// a way to pressure players who stay on one roof or behind the same column.
	static constexpr EMove Warden[] = { EMove::PrismRays, EMove::BoltNova, EMove::Starfall };
	static constexpr EMove Eclipse[] = { EMove::Moonstep, EMove::Starfall, EMove::PrismRays, EMove::BoltNova };
	static constexpr EMove Caldera[] = { EMove::Vault, EMove::Starfall, EMove::Quake, EMove::BoltNova };
	switch (Form)
	{
	case EDuckBossForm::Eclipse: Move = Eclipse[AttackIndex % UE_ARRAY_COUNT(Eclipse)]; break;
	case EDuckBossForm::Caldera: Move = Caldera[AttackIndex % UE_ARRAY_COUNT(Caldera)]; break;
	default: Move = Warden[AttackIndex % UE_ARRAY_COUNT(Warden)]; break;
	}

	++AttackIndex;
	LockedTarget = Target->GetActorLocation();
	GetCharacterMovement()->StopMovementImmediately();
	MoveTimer = .86f - .07f * (BossPhase - 1);
	switch (Move)
	{
	case EMove::PrismRays:
		MoveTimer = DuckBoss::RayWindup;
		LockRays();
		break;
	case EMove::Quake:
		BeginQuake(GetCharacterMovement()->GetActorFeetLocation());
		return;
	case EMove::Starfall:
		DrawSigils();
		break;
	case EMove::Vault:
	{
		// Land short of the player so the camera can still see both fists.
		// At point blank, vault backward instead of landing on the player.
		const FVector Delta = LockedTarget - GetActorLocation();
		const double Travel = FMath::Clamp(Delta.Size2D() - DuckBoss::CalderaReach, -440., 3700.);
		FVector Aim = GetCharacterMovement()->GetActorFeetLocation() + Delta.GetSafeNormal2D() * Travel;
		if (FVector::Dist2D(Aim, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 350.f)
		{
			Aim = GetCharacterMovement()->GetActorFeetLocation();
		}
		FHitResult Floor;
		if (GetWorld()->LineTraceSingleByObjectType(Floor, Aim + FVector::UpVector * 480.f,
			Aim - FVector::UpVector * 1800.f, FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			Aim.Z = Floor.ImpactPoint.Z;
		}
		LockedTarget = Aim;
		MulticastSpawnVfx(LockedTarget, GetSpellColor(), 30.f, 430.f, MoveTimer + 1.f, EDuckVfxShape::ShockwaveRing);
		break;
	}
	default:
		break;
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph"), .8f, 1.04f - .07f * BossPhase);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, MoveTimer, GetSpellColor());
	ForceNetUpdate();
}

void ADuckBossCharacter::ReleaseMove()
{
	switch (Move)
	{
	case EDuckBossMove::PrismRays:
		FireRays();
		break;
	case EDuckBossMove::Moonstep:
		Blink();
		break;
	case EDuckBossMove::Vault:
	{
		// Solve the arc for a one second flight. CharacterMovement resolves
		// intervening terrain, so the actual contact point anchors the quake.
		Move = EDuckBossMove::Airborne;
		FVector Velocity = LockedTarget - GetCharacterMovement()->GetActorFeetLocation();
		Velocity.Z -= .5f * GetCharacterMovement()->GetGravityZ();
		LaunchCharacter(Velocity, true, true);
		MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"), .95f, .66f);
		MulticastSpawnNiagara(GetCharacterMovement()->GetActorFeetLocation(), FRotator::ZeroRotator,
			TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst"), 2.f);
		return;
	}
	case EDuckBossMove::Quake:
		ApplyQuake();
		break;
	case EDuckBossMove::BoltNova:
		FireRadialBoltVolley(5 + BossPhase * 2, (LockedTarget - GetActorLocation()).Rotation().Yaw);
		break;
	default:
		break;
	}

	MoveTimer = Move == EDuckBossMove::Quake ? 1.2f : .52f;
	Move = EDuckBossMove::Recover;
	MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, .42f, GetSpellColor());
}

void ADuckBossCharacter::LockRays()
{
	// Lock endpoints *once*. Ruins truncate both the tell and the damaging pulse.
	RayStart = GetActorLocation() + FVector::UpVector * 34.f;
	const FVector Aim = (LockedTarget - RayStart).GetSafeNormal();
	const int32 SideCount = BossPhase >= 3 ? 2 : 1;
	const float Spread = Form == EDuckBossForm::PrismWarden ? 19.f : 11.f;
	RayEnds.Reset();
	for (int32 I = -SideCount; I <= SideCount; ++I)
	{
		const FVector End = RayStart + Aim.RotateAngleAxis(I * Spread, FVector::UpVector) * 11800.f;
		FHitResult Hit;
		const bool bCovered = GetWorld()->LineTraceSingleByObjectType(Hit, RayStart, End, FCollisionObjectQueryParams(ECC_WorldStatic));
		RayEnds.Add(bCovered ? FVector(Hit.ImpactPoint) : End);
	}
	MulticastPrismRays(RayStart, RayEnds, false);
}

void ADuckBossCharacter::MulticastPrismRays_Implementation(FVector Origin, const TArray<FVector>& Ends, bool bRelease)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const FLinearColor Color = bRelease ? GetSpellColor() * 3.f : FLinearColor(1.5f, .28f, .14f);
	for (const FVector& End : Ends)
	{
		ADuckVfxBurst::SpawnBeam(GetWorld(), Origin, End, Color, bRelease ? 72.f : 21.f, bRelease ? .36f : DuckBoss::RayWindup);
		if (bRelease)
		{
			ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"), End);
		}
	}
}

void ADuckBossCharacter::FireRays()
{
	MulticastPrismRays(RayStart, RayEnds, true);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_RuneBreak.SFX_RuneBreak"), .95f, .72f);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const UCapsuleComponent* Capsule = It->GetCapsuleComponent();
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const FVector Axis = FVector::UpVector * (Capsule->GetScaledCapsuleHalfHeight() - Radius);
		const FVector Center = It->GetActorLocation();
		for (const FVector& End : RayEnds)
		{
			FVector OnRay, OnCapsule;
			FMath::SegmentDistToSegmentSafe(RayStart, End, Center - Axis, Center + Axis, OnRay, OnCapsule);
			if (FVector::DistSquared(OnRay, OnCapsule) > FMath::Square(Radius + 36.0)) continue;
			if (GetWorld()->LineTraceTestByObjectType(RayStart, OnCapsule, FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
			AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 1.28f, DuckTags::Damage_Arcane, 0.f, this);
			break; // Overlapping rays never hit a player twice in a single cast.
		}
	}
}

void ADuckBossCharacter::Blink()
{
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FCollisionShape Body = GetCapsuleComponent()->GetCollisionShape();
	const FVector OldLocation = GetActorLocation();
	const float Angle = (OldLocation - LockedTarget).Rotation().Yaw + (BossPhase == 1 ? 95.f : 145.f);
	for (int32 I = 0; I < 10; ++I)
	{
		FVector Candidate = LockedTarget + FRotator(0, Angle + 36.f * I, 0).Vector() * 920.f;
		if (FVector::Dist2D(Candidate, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 600.f) continue;
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByObjectType(Floor, Candidate + FVector::UpVector * 420.f,
			Candidate - FVector::UpVector * 1800.f, FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		if (Floor.ImpactNormal.Z < .82f || Floor.ImpactPoint.Z < ArenaCenter.Z - 280.f) continue;
		Candidate.Z = Floor.ImpactPoint.Z + HalfHeight + 5.f;
		if (GetWorld()->OverlapBlockingTestByChannel(Candidate, FQuat::Identity, ECC_Pawn, Body,
			FCollisionQueryParams(SCENE_QUERY_STAT(EclipseBlink), false, this))) continue;
		if (GetWorld()->LineTraceTestByObjectType(Candidate, LockedTarget, FCollisionObjectQueryParams(ECC_WorldStatic))) continue;

		SetActorLocationAndRotation(Candidate, (LockedTarget - Candidate).GetSafeNormal2D().Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
		MulticastSpawnBeam(OldLocation, Candidate, GetSpellColor(), 22.f, .32f);
		MulticastSpawnVfx(Floor.ImpactPoint, GetSpellColor(), 25.f, 470.f, .45f, EDuckVfxShape::ShockwaveRing);
		MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast"), 1.f, .82f);
		ForceNetUpdate();
		return;
	}
}

void ADuckBossCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!HasAuthority() || IsDead() || Move != EDuckBossMove::Airborne) return;
	GetCharacterMovement()->StopMovementImmediately();
	MulticastSpawnNiagara(Hit.ImpactPoint, FRotator::ZeroRotator, TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), 1.6f);
	BeginQuake(Hit.ImpactPoint);
}

void ADuckBossCharacter::BeginQuake(const FVector& Point)
{
	Move = EDuckBossMove::Quake;
	MoveTimer = .94f - .08f * (BossPhase - 1);
	LockedTarget = Point;
	MulticastSpawnVfx(Point, GetSpellColor(), DuckBoss::QuakeRadius, DuckBoss::QuakeRadius, MoveTimer, EDuckVfxShape::ShockwaveRing);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph"), .95f, .66f);
	ForceNetUpdate();
}

void ADuckBossCharacter::ApplyQuake()
{
	MulticastSpawnVfx(LockedTarget, GetSpellColor(), 60.f, DuckBoss::QuakeRadius, .4f, EDuckVfxShape::ShockwaveRing);
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_CritImpact.SFX_CritImpact"), .95f, .65f);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const FVector Feet = It->GetCharacterMovement()->GetActorFeetLocation();
		if (FVector::Dist2D(Feet, LockedTarget) > DuckBoss::QuakeRadius) continue;
		It->ClientPunchCamera(FVector::UpVector, 6.f, .13f);
		if (FMath::Abs(Feet.Z - LockedTarget.Z) > 68.f) continue;
		AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 1.1f, DuckTags::Damage_Fire, 0.f, this);
	}
}

void ADuckBossCharacter::DrawSigils()
{
	// Configure before BeginPlay so ring size and hue match on host and clients.
	const bool bFire = Form == EDuckBossForm::Caldera;
	const bool bShadow = Form == EDuckBossForm::Eclipse;
	const int32 Extra = BossPhase - 1 + (bShadow ? 2 : 0);
	const FVector Side = GetActorRightVector();
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const FVector Target = It->GetCharacterMovement()->GetActorFeetLocation();
		for (int32 I = 0; I <= Extra; ++I)
		{
			const float Direction = I % 2 == 0 ? 1.f : -1.f;
			const FVector Offset = bShadow ? Side * Direction * ((I + 1) / 2) * 500.f
				: GetActorForwardVector() * I * 520.f;
			const FVector Location = Target + Offset;
			if (FVector::Dist2D(Location, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 50.f) continue;
			const FTransform Pose(FRotator::ZeroRotator, Location);
			if (ADuckHazardZone* Seal = GetWorld()->SpawnActorDeferred<ADuckHazardZone>(
				ADuckHazardZone::StaticClass(), Pose, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				const float Delay = 1.24f + I * .17f;
				// Channel through the last staggered detonation. The cast pose and
				// HUD both use this timer, so neither signals recovery too early.
				MoveTimer = FMath::Max(MoveTimer, Delay);
				Seal->ConfigureHazard(this, bFire ? 305.f : 245.f, Delay, bFire ? 2.f : 0.f,
					AttributeSet->GetAttackPower() * .95f, true, false, GetSpellColor(), bFire ? DuckTags::Damage_Fire : DuckTags::Damage_Arcane);
				Seal->FinishSpawning(Pose);
			}
		}
	}
}

void ADuckBossCharacter::FireRadialBoltVolley(int32 BoltCount, float AngleOffset)
{
	// Fire at player height so shots can actually cross the deck and be jumped.
	const FVector Origin = GetCharacterMovement()->GetActorFeetLocation() + FVector::UpVector * 90.f;
	const float Step = 360.f / FMath::Max(1, BoltCount);
	for (int32 I = 0; I < BoltCount; ++I)
	{
		const FRotator Rot(0.f, AngleOffset + I * Step, 0.f);
		const FTransform Pose(Rot, Origin + Rot.Vector() * (GetCapsuleComponent()->GetScaledCapsuleRadius() + 21.f));
		if (ADuckProjectile* Bolt = GetWorld()->SpawnActorDeferred<ADuckProjectile>(
			ADuckProjectile::StaticClass(), Pose, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
		{
			// ConfigureProjectile writes world velocity. Deferred component startup
			// would otherwise rotate it a second time by the spawn transform.
			Bolt->MovementComp->bInitialVelocityInLocalSpace = false;
			Bolt->ConfigureProjectile(this, 0.f, .88f, 1140.f + 65.f * BossPhase, GetSpellColor(), false,
				Form == EDuckBossForm::Caldera ? DuckTags::Damage_Fire : DuckTags::Damage_Arcane, 0.f);
			Bolt->FinishSpawning(Pose);
		}
	}
	MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast"), .85f, .71f);
}

void ADuckBossCharacter::SyncBossStateToGameState()
{
	if (ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>())
	{
		FString GimmickHint;
		const bool bBarrier = GimmickState == EDuckBossGimmickState::PylonBarrierPhase;
		if (GimmickState == EDuckBossGimmickState::ShatteredVulnerable)
		{
			GimmickHint = FString::Printf(TEXT("SHATTERED! +50%% DAMAGE (%.1fs)"), ShatteredTimer);
		}
		else
		{
			const TCHAR* Tell = TEXT("");
			switch (Move)
			{
			case EDuckBossMove::PrismRays: Tell = TEXT("PRISM RAYS  ·  TAKE COVER"); break;
			case EDuckBossMove::BoltNova: Tell = TEXT("NOVA  ·  JUMP THE BOLTS"); break;
			case EDuckBossMove::Starfall: Tell = TEXT("STARFALL  ·  LEAVE THE SEALS"); break;
			case EDuckBossMove::Moonstep: Tell = TEXT("MOONSTEP  ·  WATCH THE FLANKS"); break;
			case EDuckBossMove::Vault:
			case EDuckBossMove::Airborne: Tell = TEXT("SKYFALL  ·  MOVE AWAY"); break;
			case EDuckBossMove::Quake: Tell = TEXT("QUAKE  ·  JUMP OR CLIMB"); break;
			case EDuckBossMove::Recover: Tell = TEXT("RECOVERING"); break;
			default: break;
			}
			GimmickHint = bBarrier ? FString::Printf(TEXT("BREAK PYLONS (%d)"), RemainingActivePylons)
				: FString::Printf(TEXT("PHASE %d"), BossPhase);
			if (*Tell) GimmickHint += FString::Printf(TEXT("  —  %s"), Tell);
		}

		GS->UpdateBossHudState(true, DisplayTitle, GimmickHint, GetHealthPercent(), bBarrier);
	}
}

void ADuckBossCharacter::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;

	// Delayed casts must never detonate under the party while they collect loot.
	for (TActorIterator<ADuckHazardZone> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}
	for (TActorIterator<ADuckProjectile> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}

	for (const TWeakObjectPtr<ADuckBossPylon>& WeakP : ArenaPylons)
	{
		if (ADuckBossPylon* P = WeakP.Get())
		{
			P->DeactivatePylon();
		}
	}

	if (ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>())
	{
		GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);
	}

	MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.0f, 0.85f, 0.2f, 1.f), 80.f, 950.f, 0.85f, EDuckVfxShape::ShockwaveRing);

	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->OnBossDefeated(GetActorLocation());
	}

	Super::HandleEnemyDeath(KillerActor, Causer, KillingDamage);
}
