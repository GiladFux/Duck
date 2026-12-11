#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckEnemyAIController.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "AbilitySystemGlobals.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "World/DuckLootPickup.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlayerState.h"
#include "Character/DuckPlayerCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"

ADuckEnemyCharacter::ADuckEnemyCharacter()
{
	AIControllerClass = ADuckEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	AbilitySystemComponent = CreateDefaultSubobject<UDuckAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

	AttributeSet = CreateDefaultSubobject<UDuckAttributeSet>(TEXT("AttributeSet"));

	EliteCrownMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EliteCrownMesh"));
	EliteCrownMesh->SetupAttachment(StylizedRigRoot);
	EliteCrownMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EliteCrownMesh->SetRelativeLocation(FVector(0.f, 0.f, 185.f));
	EliteCrownMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.22f));
	EliteCrownMesh->SetVisibility(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded())
	{
		EliteCrownMesh->SetStaticMesh(ConeMesh.Object);
	}

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 540.f, 0.f);
	bUseControllerRotationYaw = false;
}

void ADuckEnemyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckEnemyCharacter, EnemyData);
	DOREPLIFETIME(ADuckEnemyCharacter, EliteAffix);
	DOREPLIFETIME(ADuckEnemyCharacter, DisplayTitle);
}

void ADuckEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
		BindMoveSpeedAttribute(AbilitySystemComponent);
	}

	if (HasAuthority() && AttributeSet)
	{
		AttributeSet->OnDamageTaken.AddUObject(this, &ADuckEnemyCharacter::HandleDamageTaken);
		AttributeSet->OnOutOfHealth.AddUObject(this, &ADuckEnemyCharacter::HandleEnemyDeath);
	}

	RefreshEnemyVisuals();
}

void ADuckEnemyCharacter::InitializeEnemy(UDuckEnemyData* InData, float ThreatLevel, EDuckEliteAffix InAffix)
{
	EnemyData = InData;
	EliteAffix = InAffix;

	if (!HasAuthority() || !InData || !AttributeSet)
	{
		RefreshEnemyVisuals();
		return;
	}

	// Gentle stat curve so difficulty comes primarily from enemy archetypes, elites, and stage themes
	const float HealthMult = (1.0f + (ThreatLevel - 1.0f) * 0.22f) * (InAffix != EDuckEliteAffix::None ? 1.75f : 1.0f);
	const float DmgMult = (1.0f + (ThreatLevel - 1.0f) * 0.14f) * (InAffix != EDuckEliteAffix::None ? 1.25f : 1.0f);

	AttributeSet->InitMaxHealth(FMath::RoundToFloat(InData->BaseHealth * HealthMult));
	AttributeSet->InitHealth(AttributeSet->GetMaxHealth());
	AttributeSet->InitAttackPower(InData->BaseAttackPower * DmgMult);
	AttributeSet->InitArmor(InData->BaseArmor + (InAffix != EDuckEliteAffix::None ? 12.f : 0.f));
	AttributeSet->InitMoveSpeed(InData->MoveSpeed * (InAffix == EDuckEliteAffix::Voltaic ? 1.15f : 1.0f));
	GetCharacterMovement()->MaxWalkSpeed = AttributeSet->GetMoveSpeed();

	FString Prefix;
	switch (InAffix)
	{
	case EDuckEliteAffix::Blazing:  Prefix = TEXT("Blazing ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Blazing); break;
	case EDuckEliteAffix::Voltaic:  Prefix = TEXT("Voltaic ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Voltaic); break;
	case EDuckEliteAffix::Glacial:  Prefix = TEXT("Glacial ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Glacial); break;
	case EDuckEliteAffix::Vampiric: Prefix = TEXT("Vampiric "); AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Vampiric); break;
	default: break;
	}
	DisplayTitle = Prefix + InData->DisplayName.ToString();

	RefreshEnemyVisuals();
}

void ADuckEnemyCharacter::OnRep_EnemyConfig()
{
	RefreshEnemyVisuals();
}

void ADuckEnemyCharacter::RefreshEnemyVisuals()
{
	if (!EnemyData) return;

	const bool bIsElite = (EliteAffix != EDuckEliteAffix::None);
	const float FinalScale = EnemyData->Scale * (bIsElite ? 1.28f : 1.0f);
	SetActorScale3D(FVector(FinalScale));

	const FLinearColor Accent = bIsElite ? DuckColors::GetEliteColor(EliteAffix) : EnemyData->AccentColor;
	SetStylizedColors(EnemyData->PrimaryColor, Accent);

	FString EnemyMeshPath;
	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::Swarmer: EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemySwarmer.SM_EnemySwarmer"); break;
	case EDuckEnemyBehavior::Spitter: EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemySpitter.SM_EnemySpitter"); break;
	case EDuckEnemyBehavior::Charger: EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyCharger.SM_EnemyCharger"); break;
	case EDuckEnemyBehavior::Weaver:  EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyWeaver.SM_EnemyWeaver"); break;
	default: break;
	}
	if (!EnemyMeshPath.IsEmpty())
	{
		TryApplyCustomMesh(EnemyMeshPath, 1.0f);
	}

	if (EliteCrownMesh)
	{
		EliteCrownMesh->SetVisibility(bIsElite);
		if (bIsElite)
		{
			UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
			if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (BaseMat)
			{
				if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
				{
					MID->SetVectorParameterValue(TEXT("Color"), Accent * 3.f);
					MID->SetVectorParameterValue(TEXT("EmissiveColor"), Accent * 5.f);
					EliteCrownMesh->SetMaterial(0, MID);
				}
			}
		}
	}
}

void ADuckEnemyCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!HasAuthority() || IsDead()) return;

	// Charger telegraph & bull-rush resolution
	if (bChargingNow)
	{
		ChargerTelegraphTimer -= DeltaTime;
		if (ChargerTelegraphTimer <= 0.f)
		{
			bChargingNow = false;
			LaunchCharacter(PendingChargeDir * 1550.f + FVector(0.f, 0.f, 120.f), true, false);
			MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.f, 0.35f, 0.1f, 1.f), 30.f, 220.f, 0.3f, EDuckVfxShape::ShockwaveRing);

			// Impact check along charge
			TArray<FOverlapResult> Overlaps;
			FCollisionQueryParams Params;
			Params.AddIgnoredActor(this);
			if (GetWorld()->OverlapMultiByChannel(Overlaps, GetActorLocation() + PendingChargeDir * 180.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(260.f), Params))
			{
				for (const FOverlapResult& Res : Overlaps)
				{
					if (ADuckPlayerCharacter* Player = Cast<ADuckPlayerCharacter>(Res.GetActor()))
					{
						AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.55f, DuckTags::Damage_Physical, 0.f, this, nullptr);
						Player->LaunchCharacter(PendingChargeDir * 800.f + FVector(0.f, 0.f, 320.f), false, false);
					}
				}
			}
		}
	}

	// Elite Affix passive world behaviors (mechanical difficulty!)
	if (EliteAffix != EDuckEliteAffix::None)
	{
		AffixTickTimer += DeltaTime;
		if (AffixTickTimer >= 2.8f)
		{
			AffixTickTimer = 0.f;
			if (EliteAffix == EDuckEliteAffix::Blazing)
			{
				// Drop burning trail zone behind Blazing Elite
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (ADuckHazardZone* FireZone = GetWorld()->SpawnActor<ADuckHazardZone>(GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
				{
					FireZone->ConfigureHazard(this, 160.f, 0.4f, 3.0f, 14.f, true, false, DuckColors::GetEliteColor(EDuckEliteAffix::Blazing), DuckTags::Damage_Fire);
				}
			}
			else if (EliteAffix == EDuckEliteAffix::Voltaic)
			{
				// Emit radial shock ring
				MulticastSpawnVfx(GetActorLocation(), DuckColors::GetEliteColor(EDuckEliteAffix::Voltaic), 25.f, 320.f, 0.35f, EDuckVfxShape::ShockwaveRing);
				for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
				{
					if (*It && !(*It)->IsDead() && FVector::Dist(GetActorLocation(), (*It)->GetActorLocation()) < 320.f)
					{
						AbilitySystemComponent->ApplyDamageToTarget(*It, 12.f, 0.35f, DuckTags::Damage_Lightning, 0.f, this, nullptr);
					}
				}
			}
			else if (EliteAffix == EDuckEliteAffix::Vampiric)
			{
				// Empower nearby allies with barrier
				MulticastSpawnVfx(GetActorLocation(), DuckColors::GetEliteColor(EDuckEliteAffix::Vampiric), 25.f, 380.f, 0.4f, EDuckVfxShape::ShockwaveRing);
				for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
				{
					if (*It && !(*It)->IsDead() && FVector::Dist(GetActorLocation(), (*It)->GetActorLocation()) < 450.f)
					{
						(*It)->GetDuckASC()->GrantTemporaryShield(25.f);
					}
				}
			}
		}
	}
}

void ADuckEnemyCharacter::PerformPrimaryEnemyAction(AActor* Target)
{
	if (!HasAuthority() || !Target || !EnemyData || IsDead()) return;

	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		return;
	}

	const FVector MyLoc = GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	const FVector DirToTarget = (TargetLoc - MyLoc).GetSafeNormal();

	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::Swarmer:
	{
		// Lunge strike
		const FVector FlatDir = FVector(DirToTarget.X, DirToTarget.Y, 0.f).GetSafeNormal();
		LaunchCharacter(FlatDir * 520.f + FVector(0.f, 0.f, 180.f), false, false);
		PlayAttackPulse(EnemyData->AccentColor);
		if (FVector::Dist(MyLoc, TargetLoc) <= EnemyData->AttackRange + 90.f)
		{
			AbilitySystemComponent->ApplyDamageToTarget(Target, 0.f, 1.0f, DuckTags::Damage_Physical, 0.f, this, nullptr);
			if (EliteAffix == EDuckEliteAffix::Glacial)
			{
				if (UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target)))
				{
					TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.2f, 0.6f);
				}
			}
		}
		break;
	}

	case EDuckEnemyBehavior::Spitter:
	{
		const FVector Muzzle = MyLoc + DirToTarget * 75.f + FVector(0.f, 0.f, 45.f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckProjectile* Proj = GetWorld()->SpawnActor<ADuckProjectile>(Muzzle, DirToTarget.Rotation(), Params))
		{
			Proj->ConfigureProjectile(
				this,
				0.f,
				1.0f,
				1450.f,
				EnemyData->AccentColor,
				false,
				DuckTags::Damage_Arcane,
				0.f);
		}
		PlayAttackPulse(EnemyData->AccentColor);
		break;
	}

	case EDuckEnemyBehavior::Charger:
	{
		if (!bChargingNow)
		{
			bChargingNow = true;
			ChargerTelegraphTimer = 0.72f;
			PendingChargeDir = FVector(DirToTarget.X, DirToTarget.Y, 0.f).GetSafeNormal();
			// Visible telegraph beam showing exact charge lane!
			MulticastSpawnBeam(MyLoc + FVector(0.f, 0.f, 35.f), MyLoc + PendingChargeDir * 780.f + FVector(0.f, 0.f, 35.f), FLinearColor(1.f, 0.15f, 0.1f, 1.f), 26.f, 0.7f);
		}
		break;
	}

	case EDuckEnemyBehavior::Weaver:
	{
		// Summon delayed arcane ground eruption under target
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* Eruption = GetWorld()->SpawnActor<ADuckHazardZone>(TargetLoc - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
		{
			Eruption->ConfigureHazard(
				this,
				230.f,
				1.25f,
				0.f,
				AttributeSet ? AttributeSet->GetAttackPower() * 1.45f : 26.f,
				true,
				false,
				FLinearColor(0.75f, 0.22f, 1.0f, 1.f),
				DuckTags::Damage_Arcane);
		}
		PlayAttackPulse(FLinearColor(0.75f, 0.22f, 1.0f, 1.f));
		break;
	}
	}
}

float ADuckEnemyCharacter::GetHealthPercent() const
{
	if (AttributeSet && AttributeSet->GetMaxHealth() > 0.f)
	{
		return FMath::Clamp(AttributeSet->GetHealth() / AttributeSet->GetMaxHealth(), 0.f, 1.f);
	}
	return 0.f;
}

void ADuckEnemyCharacter::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	MulticastDamageNumber(HitLocation, Damage, bWasCrit, false);
}

void ADuckEnemyCharacter::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AddLooseGameplayTag(DuckTags::State_Dead);
	}

	// Credit kill to player state
	if (ADuckPlayerCharacter* PlayerKiller = Cast<ADuckPlayerCharacter>(KillerActor))
	{
		if (ADuckPlayerState* PS = PlayerKiller->GetPlayerState<ADuckPlayerState>())
		{
			PS->AddKill();
		}
	}

	// Glacial Elite explodes into a Frost Nova on death!
	if (EliteAffix == EDuckEliteAffix::Glacial)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* FrostBomb = GetWorld()->SpawnActor<ADuckHazardZone>(GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
		{
			FrostBomb->ConfigureHazard(this, 340.f, 0.85f, 2.5f, 28.f, true, false, DuckColors::GetEliteColor(EDuckEliteAffix::Glacial), DuckTags::Damage_Frost, true);
		}
	}

	// Spawn Gold + chance for Rift Shards / Relics
	if (EnemyData && !bIsBoss)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector DropLoc = GetActorLocation() + FVector(0.f, 0.f, 40.f);
		const bool bIsElite = (EliteAffix != EDuckEliteAffix::None);

		if (ADuckLootPickup* GoldDrop = GetWorld()->SpawnActor<ADuckLootPickup>(DropLoc, FRotator::ZeroRotator, Params))
		{
			GoldDrop->InitAsGold(EnemyData->GoldReward * (bIsElite ? 3 : 1));
		}

		if (FMath::FRand() < (EnemyData->ShardDropChance * (bIsElite ? 2.5f : 1.0f)))
		{
			if (ADuckLootPickup* ShardDrop = GetWorld()->SpawnActor<ADuckLootPickup>(DropLoc + FVector(25.f, 0.f, 15.f), FRotator::ZeroRotator, Params))
			{
				ShardDrop->InitAsRiftShard(1);
			}
		}

		if (FMath::FRand() < (EnemyData->RelicDropChance * (bIsElite ? 3.5f : 1.0f)))
		{
			if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
			{
				if (UDuckRelicData* Relic = Reg->GetRandomRelic(bIsElite))
				{
					if (ADuckLootPickup* RelicDrop = GetWorld()->SpawnActor<ADuckLootPickup>(DropLoc + FVector(-25.f, 25.f, 25.f), FRotator::ZeroRotator, Params))
					{
						RelicDrop->InitAsRelic(Relic);
					}
				}
			}
		}
	}

	MulticastSpawnVfx(GetActorLocation(), EnemyData ? EnemyData->AccentColor : FLinearColor::Red, 25.f, 180.f, 0.35f, EDuckVfxShape::SphereBurst);
	SetLifeSpan(0.08f);
}
