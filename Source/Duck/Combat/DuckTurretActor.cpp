#include "Combat/DuckTurretActor.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckVfxBurst.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

ADuckTurretActor::ADuckTurretActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	BaseMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BaseMesh"));
	SetRootComponent(BaseMesh);
	BaseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BaseMesh->SetRelativeScale3D(FVector(0.6f, 0.6f, 0.35f));

	CrystalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrystalMesh"));
	CrystalMesh->SetupAttachment(BaseMesh);
	CrystalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, 220.f));
	CrystalMesh->SetRelativeScale3D(FVector(0.5f, 0.5f, 1.4f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded())
	{
		BaseMesh->SetStaticMesh(CylMesh.Object);
	}
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded())
	{
		CrystalMesh->SetStaticMesh(ConeMesh.Object);
	}
}

void ADuckTurretActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckTurretActor, bHealingSanctuary);
}

void ADuckTurretActor::ConfigureAsSanctuarySpire()
{
	bHealingSanctuary = true;
	FireInterval = 0.72f;
	AttackPowerScale = 0.65f;
	Lifetime = 15.0f;
	HealPulseInterval = 1.5f;
	HealPulseRadius = 700.f;
	SanctuaryHealAmount = 12.f;
	SanctuaryShieldAmount = 10.f;
	SetLifeSpan(Lifetime);
	ApplyTurretMaterials();
}

void ADuckTurretActor::OnRep_HealingSanctuary()
{
	ApplyTurretMaterials();
}

void ADuckTurretActor::ApplyTurretMaterials()
{
	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized"));
	if (!BaseMat)
	{
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (BaseMat)
	{
		const FLinearColor BaseCol = bHealingSanctuary
			? FLinearColor(0.14f, 0.28f, 0.20f, 1.f)
			: FLinearColor(0.15f, 0.22f, 0.35f, 1.f);
		const FLinearColor CrysCol = bHealingSanctuary
			? FLinearColor(0.16f, 0.94f, 0.54f, 1.f)
			: FLinearColor(0.15f, 0.95f, 1.0f, 1.f);
		const FLinearColor EmissiveCol = bHealingSanctuary
			? FLinearColor(0.30f, 3.2f, 1.6f, 1.f)
			: FLinearColor(0.3f, 2.8f, 3.5f, 1.f);

		if (UMaterialInstanceDynamic* BaseMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			BaseMID->SetVectorParameterValue(TEXT("Color"), BaseCol);
			BaseMID->SetVectorParameterValue(TEXT("BaseColor"), BaseCol);
			BaseMesh->SetMaterial(0, BaseMID);
		}
		if (UMaterialInstanceDynamic* CrysMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			CrysMID->SetVectorParameterValue(TEXT("Color"), CrysCol);
			CrysMID->SetVectorParameterValue(TEXT("BaseColor"), CrysCol);
			CrysMID->SetVectorParameterValue(TEXT("EmissiveColor"), EmissiveCol);
			CrystalMesh->SetMaterial(0, CrysMID);
		}
	}
}

void ADuckTurretActor::MulticastSanctuaryPulse_Implementation()
{
	ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 18.f), FLinearColor(0.16f, 0.92f, 0.52f, 1.f), 40.f, HealPulseRadius, 0.45f, EDuckVfxShape::ShockwaveRing);
}

void ADuckTurretActor::BeginPlay()
{
	Super::BeginPlay();
	SetLifeSpan(Lifetime);
	ApplyTurretMaterials();

	const FLinearColor RingCol = bHealingSanctuary
		? FLinearColor(0.16f, 0.94f, 0.52f, 1.f)
		: FLinearColor(0.2f, 0.95f, 1.f, 1.f);
	ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation(), RingCol, 20.f, bHealingSanctuary ? 260.f : 180.f, 0.35f, EDuckVfxShape::ShockwaveRing);
}

void ADuckTurretActor::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	BobTime += DeltaTime;
	if (CrystalMesh)
	{
		CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, 210.f + FMath::Sin(BobTime * 4.f) * 28.f));
		CrystalMesh->AddLocalRotation(FRotator(0.f, 120.f * DeltaTime, 0.f));
	}

	if (!HasAuthority())
	{
		return;
	}

	if (bHealingSanctuary)
	{
		HealPulseTimer += DeltaTime;
		if (HealPulseTimer >= HealPulseInterval)
		{
			HealPulseTimer = 0.f;
			const FVector Origin = GetActorLocation();
			const float RadSq = HealPulseRadius * HealPulseRadius;
			for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
			{
				ADuckPlayerCharacter* Player = *It;
				if (!Player || Player->IsDead()) continue;
				if (FVector::DistSquared(Origin, Player->GetActorLocation()) <= RadSq)
				{
					if (UDuckAbilitySystemComponent* PlayerASC = Player->GetDuckASC())
					{
						PlayerASC->ApplyHealToSelf(SanctuaryHealAmount);
						PlayerASC->GrantTemporaryShield(SanctuaryShieldAmount);
					}
				}
			}
			MulticastSanctuaryPulse();
		}
	}

	FireTimer += DeltaTime;
	if (FireTimer >= FireInterval)
	{
		FireTimer = 0.f;
		if (AActor* Target = FindBestTarget())
		{
			const FVector MuzzleLoc = GetActorLocation() + FVector(0.f, 0.f, 120.f);
			const FVector Dir = ((Target->GetActorLocation() + FVector(0.f, 0.f, 55.f)) - MuzzleLoc).GetSafeNormal();
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ADuckProjectile* Proj = GetWorld()->SpawnActor<ADuckProjectile>(MuzzleLoc, Dir.Rotation(), Params))
			{
				const FLinearColor BoltCol = bHealingSanctuary
					? FLinearColor(0.18f, 0.94f, 0.52f, 1.f)
					: FLinearColor(0.18f, 0.95f, 1.0f, 1.f);
				Proj->ConfigureProjectile(
					GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner(),
					0.f,
					AttackPowerScale,
					2600.f,
					BoltCol,
					true,
					DuckTags::Damage_Arcane,
					0.5f,
					0,
					0.f,
					Target);
			}
		}
	}
}

AActor* ADuckTurretActor::FindBestTarget() const
{
	AActor* Best = nullptr;
	float BestDistSq = Range * Range;
	const FVector MyLoc = GetActorLocation();

	// Prioritize active Boss Resonance Pylons first so turrets immediately shatter barriers!
	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		ADuckBossPylon* Pylon = *It;
		if (!Pylon || !Pylon->IsPylonActive()) continue;
		const float DistSq = FVector::DistSquared(MyLoc, Pylon->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Pylon;
		}
	}

	if (Best)
	{
		return Best;
	}

	BestDistSq = Range * Range;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		ADuckEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDead()) continue;
		// Skip invulnerable enemies (e.g. Prism Warden during Pylon Barrier phase)
		if (Enemy->GetDuckASC() && Enemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(MyLoc, Enemy->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Enemy;
		}
	}

	return Best;
}
