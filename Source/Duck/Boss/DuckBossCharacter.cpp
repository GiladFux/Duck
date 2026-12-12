#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Core/DuckGameState.h"
#include "Core/DuckGameMode.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckWorldBuilder.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

ADuckBossCharacter::ADuckBossCharacter()
{
	bIsBoss = true;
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
	DOREPLIFETIME(ADuckBossCharacter, GimmickState);
	DOREPLIFETIME(ADuckBossCharacter, BossPhase);
	DOREPLIFETIME(ADuckBossCharacter, RemainingActivePylons);
}

void ADuckBossCharacter::BeginPlay()
{
	Super::BeginPlay();

	SetActorScale3D(FVector(2.35f));
	SetStylizedColors(FLinearColor(0.22f, 0.10f, 0.42f, 1.f), FLinearColor(0.25f, 0.95f, 1.0f, 1.f));
	TryApplyCustomMesh(TEXT("/Game/Duck/Meshes/SM_BossDuck.SM_BossDuck"), 0.55f);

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

void ADuckBossCharacter::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter, const TArray<ADuckBossPylon*>& InPylons)
{
	if (!HasAuthority() || !AttributeSet) return;

	ArenaCenter = InArenaCenter;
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
	const float MaxHP = FMath::RoundToFloat(1250.f * BossHealthScale);
	AttributeSet->InitMaxHealth(MaxHP);
	AttributeSet->InitHealth(MaxHP);
	AttributeSet->InitAttackPower(24.f * (1.f + (StageIndex - 1) * 0.3f));
	AttributeSet->InitArmor(18.f);
	AttributeSet->InitMoveSpeed(440.f);

	DisplayTitle = FString::Printf(TEXT("THE PRISM WARDEN — STAGE %d"), StageIndex);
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

	// Warp Boss to center of Boss Arena
	SetActorLocation(ArenaCenter + FVector(0.f, 0.f, 140.f), false, nullptr, ETeleportType::TeleportPhysics);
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
}

void ADuckBossCharacter::Tick(float DeltaTime)
{
	BossAnimTime += DeltaTime;
	Super::Tick(DeltaTime);

	if (!HasAuthority() || IsDead()) return;

	// The fight cannot end without the boss, so bring it back if it ever leaves the arena
	if (GetActorLocation().Z < ADuckWorldBuilder::FallRescueZ)
	{
		GetCharacterMovement()->StopMovementImmediately();
		SetActorLocation(ArenaCenter + FVector(0.f, 0.f, 140.f), false, nullptr, ETeleportType::TeleportPhysics);
	}

	const float HPFrac = GetHealthPercent();

	// Trigger Gimmick Barrier Phases at 65% and 30% HP
	if (!bTriggeredPhase2 && HPFrac <= 0.65f && GimmickState == EDuckBossGimmickState::ActiveCombat)
	{
		bTriggeredPhase2 = true;
		BossPhase = 2;
		StartPylonBarrierPhase(2);
		return;
	}
	if (!bTriggeredPhase3 && HPFrac <= 0.30f && GimmickState == EDuckBossGimmickState::ActiveCombat)
	{
		bTriggeredPhase3 = true;
		BossPhase = 3;
		StartPylonBarrierPhase(3);
		return;
	}

	// Shattered vulnerability window
	if (GimmickState == EDuckBossGimmickState::ShatteredVulnerable)
	{
		ShatteredTimer -= DeltaTime;
		if (ShatteredTimer <= 0.f)
		{
			GimmickState = EDuckBossGimmickState::ActiveCombat;
			OnRep_GimmickState();
			if (AbilitySystemComponent)
			{
				AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_BossShattered, 0);
			}
			// If boss was chunked below 30% during the Shattered window, immediately trigger Phase 3 crystals!
			if (!bTriggeredPhase3 && GetHealthPercent() <= 0.30f)
			{
				bTriggeredPhase3 = true;
				BossPhase = 3;
				StartPylonBarrierPhase(3);
				return;
			}
			SyncBossStateToGameState();
		}
		else
		{
			SyncBossStateToGameState();
			return;
		}
	}

	// Barrier Phase: Rotating spiral energy beams & telegraphed ground craters while players break Pylons!
	if (GimmickState == EDuckBossGimmickState::PylonBarrierPhase)
	{
		CombatAttackTimer += DeltaTime;
		if (CombatAttackTimer >= 1.35f)
		{
			CombatAttackTimer = 0.f;
			SweepAngle += 28.f;
			FireRadialBoltVolley(BossPhase >= 3 ? 10 : 7, SweepAngle);
			SummonBossGroundSlams(BossPhase >= 3 ? 3 : 2);
		}
		SyncBossStateToGameState();
		return;
	}

	// Active Combat: chase nearest player, alternate radial volleys & telegraphed slams
	AActor* NearestPlayer = nullptr;
	float BestDistSq = FLT_MAX;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (*It && !(*It)->IsDead())
		{
			const float D = FVector::DistSquared(GetActorLocation(), (*It)->GetActorLocation());
			if (D < BestDistSq)
			{
				BestDistSq = D;
				NearestPlayer = *It;
			}
		}
	}

	if (NearestPlayer)
	{
		const FVector ToTarget = (NearestPlayer->GetActorLocation() - GetActorLocation());
		const FVector Dir2D = ToTarget.GetSafeNormal2D();
		if (ToTarget.Size2D() > 380.f)
		{
			AddMovementInput(Dir2D, 1.0f);
		}
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, Dir2D.Rotation().Yaw, 0.f), DeltaTime, 6.f));

		CombatAttackTimer += DeltaTime;
		const float Cadence = (BossPhase >= 3) ? 1.45f : 1.95f;
		if (CombatAttackTimer >= Cadence)
		{
			CombatAttackTimer = 0.f;
			if (FMath::RandBool())
			{
				FireRadialBoltVolley(BossPhase >= 3 ? 9 : 6, GetActorRotation().Yaw);
			}
			else
			{
				SummonBossGroundSlams(BossPhase >= 3 ? 4 : 2);
			}
		}
	}

	SyncBossStateToGameState();
}

void ADuckBossCharacter::FireRadialBoltVolley(int32 BoltCount, float AngleOffset)
{
	const FVector Origin = GetActorLocation() + FVector(0.f, 0.f, 110.f);
	const float Step = 360.f / FMath::Max(1, BoltCount);

	for (int32 i = 0; i < BoltCount; ++i)
	{
		const FRotator Rot(0.f, AngleOffset + i * Step, 0.f);
		const FVector SpawnLoc = Origin + Rot.Vector() * 140.f;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckProjectile* Bolt = GetWorld()->SpawnActor<ADuckProjectile>(SpawnLoc, Rot, Params))
		{
			Bolt->ConfigureProjectile(
				this,
				0.f,
				1.0f,
				1250.f,
				FLinearColor(0.85f, 0.25f, 1.0f, 1.f),
				false,
				DuckTags::Damage_Arcane,
				0.f);
		}
	}
	MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.45f, FLinearColor(0.85f, 0.25f, 1.0f, 1.f));
	PlayAttackPulse(FLinearColor(0.85f, 0.25f, 1.0f, 1.f));
}

void ADuckBossCharacter::SummonBossGroundSlams(int32 SlamCount)
{
	TArray<ADuckPlayerCharacter*> LivingPlayers;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (*It && !(*It)->IsDead()) LivingPlayers.Add(*It);
	}
	if (LivingPlayers.Num() == 0) return;

	MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.50f, FLinearColor(1.0f, 0.25f, 0.55f, 1.f));
	MulticastPlayBossSfx(FName(TEXT("/Game/Duck/Audio/SFX_BossTelegraph.SFX_BossTelegraph")), 0.85f, FMath::FRandRange(1.02f, 1.12f));

	for (int32 i = 0; i < SlamCount; ++i)
	{
		ADuckPlayerCharacter* Pick = LivingPlayers[i % LivingPlayers.Num()];
		const FVector Offset = (i >= LivingPlayers.Num())
			? FVector(FMath::FRandRange(-450.f, 450.f), FMath::FRandRange(-450.f, 450.f), 0.f)
			: FVector::ZeroVector;
		const FVector TargetLoc = Pick->GetActorLocation() + Offset - FVector(0.f, 0.f, 80.f);

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* Slam = GetWorld()->SpawnActor<ADuckHazardZone>(TargetLoc, FRotator::ZeroRotator, Params))
		{
			Slam->ConfigureHazard(
				this,
				280.f,
				1.35f,
				0.f,
				AttributeSet ? AttributeSet->GetAttackPower() * 1.45f : 34.f,
				true,
				false,
				FLinearColor(1.0f, 0.25f, 0.55f, 1.f),
				DuckTags::Damage_Arcane);
		}
	}
}

void ADuckBossCharacter::SyncBossStateToGameState()
{
	if (ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>())
	{
		FString GimmickHint;
		if (GimmickState == EDuckBossGimmickState::PylonBarrierPhase)
		{
			GimmickHint = FString::Printf(TEXT("BARRIER ACTIVE · SHATTER RESONANCE PYLONS (%d LEFT)"), RemainingActivePylons);
		}
		else if (GimmickState == EDuckBossGimmickState::ShatteredVulnerable)
		{
			GimmickHint = FString::Printf(TEXT("SHATTERED! +50%% DAMAGE (%.1fs)"), ShatteredTimer);
		}
		else
		{
			GimmickHint = FString::Printf(TEXT("PHASE %d — PRISM ARENA"), BossPhase);
		}

		GS->UpdateBossHudState(true, DisplayTitle, GimmickHint, GetHealthPercent(), GimmickState == EDuckBossGimmickState::PylonBarrierPhase);
	}
}

void ADuckBossCharacter::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;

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
