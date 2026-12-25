#include "Combat/DuckTurretActor.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckVfxBurst.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "AbilitySystemGlobals.h"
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
	DOREPLIFETIME(ADuckTurretActor, bThunderPylon);
}

void ADuckTurretActor::ConfigureAsSanctuarySpire()
{
	bHealingSanctuary = true;
	bThunderPylon = false;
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

void ADuckTurretActor::ConfigureAsThunderPylon(float DurationScale, float AreaScale)
{
	bThunderPylon = true;
	bHealingSanctuary = false;
	FireInterval = 0.45f;
	Range = 1500.f * AreaScale;
	AttackPowerScale = 0.65f;
	Lifetime = 12.0f * DurationScale;
	MaxZapTargets = 5;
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
		const FLinearColor BaseCol = bThunderPylon
			? FLinearColor(0.10f, 0.16f, 0.28f, 1.f)
			: (bHealingSanctuary ? FLinearColor(0.14f, 0.28f, 0.20f, 1.f) : FLinearColor(0.15f, 0.22f, 0.35f, 1.f));
		const FLinearColor CrysCol = bThunderPylon
			? FLinearColor(0.14f, 0.90f, 1.0f, 1.f)
			: (bHealingSanctuary ? FLinearColor(0.16f, 0.94f, 0.54f, 1.f) : FLinearColor(0.15f, 0.95f, 1.0f, 1.f));
		const FLinearColor EmissiveCol = bThunderPylon
			? FLinearColor(0.45f, 4.4f, 5.8f, 1.f)
			: (bHealingSanctuary ? FLinearColor(0.30f, 3.2f, 1.6f, 1.f) : FLinearColor(0.3f, 2.8f, 3.5f, 1.f));

		if (bThunderPylon)
		{
			if (BaseMesh) BaseMesh->SetRelativeScale3D(FVector(0.54f, 0.54f, 0.48f));
			if (CrystalMesh) CrystalMesh->SetRelativeScale3D(FVector(0.62f, 0.62f, 1.65f));
		}

		if (UMaterialInstanceDynamic* BaseMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			BaseMID->SetVectorParameterValue(TEXT("Color"), BaseCol);
			BaseMID->SetVectorParameterValue(TEXT("BaseColor"), BaseCol);
			if (bThunderPylon)
			{
				BaseMID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.10f, 0.72f, 1.2f, 1.f));
			}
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

void ADuckTurretActor::MulticastThunderZap_Implementation(FVector Origin, const TArray<FVector>& TargetPoints)
{
	if (GetNetMode() == NM_DedicatedServer || !GetWorld()) return;

	const FLinearColor CyanArc(0.18f, 0.92f, 1.0f, 1.f);
	ADuckVfxBurst::SpawnBurst(GetWorld(), Origin, CyanArc, 18.f, 140.f, 0.24f, EDuckVfxShape::ShockwaveRing);
	for (int32 i = 0; i < TargetPoints.Num(); ++i)
	{
		const FVector& Pt = TargetPoints[i];
		ADuckVfxBurst::SpawnLightningArc(GetWorld(), Origin, Pt, CyanArc, 15.f, 0.24f, 6);
		if (i < 2)
		{
			ADuckVfxBurst::SpawnColoredNiagaraEffect(
				GetWorld(),
				TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst"),
				Pt,
				FRotator::ZeroRotator,
				FVector(0.75f),
				CyanArc);
		}
	}
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc"), Origin, 0.58f, FMath::FRandRange(1.04f, 1.18f));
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
		const float HoverZ = bThunderPylon ? (150.f + FMath::Sin(BobTime * 5.2f) * 22.f) : (210.f + FMath::Sin(BobTime * 4.f) * 28.f);
		const float SpinRate = bThunderPylon ? 240.f : 120.f;
		CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, HoverZ));
		CrystalMesh->AddLocalRotation(FRotator(0.f, SpinRate * DeltaTime, 0.f));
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

		if (bThunderPylon)
		{
			TArray<AActor*> Targets = FindThunderTargets(FMath::Max(1, MaxZapTargets));
			if (Targets.Num() > 0)
			{
				AActor* InstigatorActor = GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner();
				UDuckAbilitySystemComponent* SourceASC = Cast<UDuckAbilitySystemComponent>(
					UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InstigatorActor));
				const FVector MuzzleLoc = GetActorLocation() + FVector(0.f, 0.f, 80.f);
				TArray<FVector> ZapPoints;
				ZapPoints.Reserve(Targets.Num());

				for (AActor* Target : Targets)
				{
					if (!IsValid(Target)) continue;
					if (SourceASC)
					{
						SourceASC->ApplyDamageToTarget(Target, 0.f, AttackPowerScale, DuckTags::Damage_Lightning, ProcCoefficient, this, nullptr);
					}
					ZapPoints.Add(Target->GetActorLocation() + FVector(0.f, 0.f, 55.f));
				}

				if (ZapPoints.Num() > 0)
				{
					MulticastThunderZap(MuzzleLoc, ZapPoints);
				}
			}
			return;
		}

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

TArray<AActor*> ADuckTurretActor::FindThunderTargets(int32 MaxCount) const
{
	struct FScoredTarget
	{
		AActor* Actor = nullptr;
		float DistSq = FLT_MAX;
		bool bIsPylon = false;
	};

	TArray<FScoredTarget> Candidates;
	const FVector MyLoc = GetActorLocation();
	const float MaxDistSq = Range * Range;

	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		ADuckBossPylon* Pylon = *It;
		if (!Pylon || !Pylon->IsPylonActive()) continue;
		const float DistSq = FVector::DistSquared(MyLoc, Pylon->GetActorLocation());
		if (DistSq <= MaxDistSq)
		{
			Candidates.Add({Pylon, DistSq, true});
		}
	}

	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		ADuckEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDead() || Enemy->IsBurrowed()) continue;
		if (Enemy->GetDuckASC() && Enemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable))
		{
			continue;
		}
		const float DistSq = FVector::DistSquared(MyLoc, Enemy->GetActorLocation());
		if (DistSq <= MaxDistSq)
		{
			Candidates.Add({Enemy, DistSq, false});
		}
	}

	Candidates.Sort([](const FScoredTarget& A, const FScoredTarget& B)
	{
		if (A.bIsPylon != B.bIsPylon) return A.bIsPylon;
		return A.DistSq < B.DistSq;
	});

	TArray<AActor*> Result;
	const int32 NumToTake = FMath::Min(MaxCount, Candidates.Num());
	Result.Reserve(NumToTake);
	for (int32 i = 0; i < NumToTake; ++i)
	{
		Result.Add(Candidates[i].Actor);
	}
	return Result;
}
