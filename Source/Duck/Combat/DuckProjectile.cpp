#include "Combat/DuckProjectile.h"
#include "Combat/DuckVfxBurst.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "AbilitySystemGlobals.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"

ADuckProjectile::ADuckProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	InitialLifeSpan = 4.0f;

	CollisionComp = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionComp"));
	CollisionComp->InitSphereRadius(18.f);
	CollisionComp->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CollisionComp->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionComp->SetCollisionResponseToAllChannels(ECR_Overlap);
	CollisionComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionComp->SetGenerateOverlapEvents(true);
	SetRootComponent(CollisionComp);

	MeshComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MeshComp"));
	MeshComp->SetupAttachment(CollisionComp);
	MeshComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComp->SetCastShadow(false);
	MeshComp->SetRelativeScale3D(FVector(0.32f, 0.22f, 0.22f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		MeshComp->SetStaticMesh(SphereMesh.Object);
	}

	MovementComp = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("MovementComp"));
	MovementComp->UpdatedComponent = CollisionComp;
	MovementComp->InitialSpeed = 2400.f;
	MovementComp->MaxSpeed = 2800.f;
	MovementComp->bRotationFollowsVelocity = true;
	MovementComp->bShouldBounce = false;
	MovementComp->ProjectileGravityScale = 0.0f;

	TrailVfxComp = CreateDefaultSubobject<UNiagaraComponent>(TEXT("TrailVfxComp"));
	TrailVfxComp->SetupAttachment(CollisionComp);
	TrailVfxComp->bAutoActivate = false;

	ElementTag = DuckTags::Damage_Arcane;
}

void ADuckProjectile::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckProjectile, ProjectileColor);
}

void ADuckProjectile::BeginPlay()
{
	Super::BeginPlay();

	CollisionComp->OnComponentBeginOverlap.AddDynamic(this, &ADuckProjectile::OnSphereOverlap);
	CollisionComp->OnComponentHit.AddDynamic(this, &ADuckProjectile::OnSphereHit);

	if (MeshComp)
	{
		if (UStaticMesh* BoltMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt")))
		{
			MeshComp->SetStaticMesh(BoltMesh);
			MeshComp->SetRelativeScale3D(FVector(1.0f));
			MeshComp->SetRelativeRotation(FRotator::ZeroRotator);
		}
	}

	if (TrailVfxComp)
	{
		if (UNiagaraSystem* TrailSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_ProjectileTrail.NS_ProjectileTrail")))
		{
			TrailVfxComp->SetAsset(TrailSys);
			TrailVfxComp->Activate(true);
		}
	}

	ApplyColorToMesh();
}

void ADuckProjectile::OnRep_ProjectileColor()
{
	ApplyColorToMesh();
}

void ADuckProjectile::ApplyColorToMesh()
{
	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!BaseMat)
	{
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (BaseMat && MeshComp)
	{
		if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			MID->SetVectorParameterValue(TEXT("Color"), ProjectileColor * 3.5f);
			MID->SetVectorParameterValue(TEXT("BaseColor"), ProjectileColor);
			MID->SetVectorParameterValue(TEXT("EmissiveColor"), ProjectileColor * 6.0f);
			MeshComp->SetMaterial(0, MID);
		}
	}
	if (TrailVfxComp)
	{
		TrailVfxComp->SetVariableLinearColor(FName(TEXT("TrailColor")), ProjectileColor);
		TrailVfxComp->SetVariableLinearColor(FName(TEXT("Color")), ProjectileColor);
	}
}

void ADuckProjectile::ConfigureProjectile(
	AActor* InInstigator,
	float InFlatDamage,
	float InAttackPowerScale,
	float InSpeed,
	FLinearColor InColor,
	bool bInFriendlyToPlayers,
	FGameplayTag InElementTag,
	float InProcCoeff,
	int32 InPierce,
	float InExplosionRadius,
	AActor* InHomingTarget)
{
	SetInstigator(Cast<APawn>(InInstigator));
	SetOwner(InInstigator);
	FlatDamage = InFlatDamage;
	AttackPowerScale = InAttackPowerScale;
	ProjectileColor = InColor;
	bFriendlyToPlayers = bInFriendlyToPlayers;
	ElementTag = InElementTag.IsValid() ? InElementTag : DuckTags::Damage_Arcane;
	ProcCoefficient = InProcCoeff;
	RemainingPierces = InPierce;
	ExplosionRadius = InExplosionRadius;
	HomingTarget = InHomingTarget;

	if (HomingTarget.IsValid())
	{
		HomingTurnRate = 7.5f;
	}

	if (MovementComp)
	{
		MovementComp->InitialSpeed = InSpeed;
		MovementComp->MaxSpeed = InSpeed * 1.2f;
		MovementComp->Velocity = GetActorForwardVector() * InSpeed;
	}

	ApplyColorToMesh();
}

void ADuckProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (HasAuthority() && HomingTurnRate > 0.f && MovementComp)
	{
		// Validate existing homing target (skip dead enemies or shattered pylons)
		if (HomingTarget.IsValid())
		{
			if (const ADuckEnemyCharacter* E = Cast<ADuckEnemyCharacter>(HomingTarget.Get()))
			{
				if (E->IsDead()) HomingTarget.Reset();
			}
			else if (const ADuckBossPylon* P = Cast<ADuckBossPylon>(HomingTarget.Get()))
			{
				if (!P->IsPylonActive()) HomingTarget.Reset();
			}
		}

		// Auto-acquire nearest valid target in a forward cone if bFriendlyToPlayers & target is missing
		if (!HomingTarget.IsValid() && bFriendlyToPlayers && GetWorld())
		{
			const FVector Loc = GetActorLocation();
			const FVector Fwd = MovementComp->Velocity.GetSafeNormal();
			AActor* Best = nullptr;
			float BestScore = 1600.f;

			for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
			{
				ADuckBossPylon* Pylon = *It;
				if (!Pylon || !Pylon->IsPylonActive() || AlreadyHitActors.Contains(Pylon)) continue;
				const FVector Delta = Pylon->GetActorLocation() - Loc;
				const float Dist = Delta.Size();
				if (Dist < BestScore && FVector::DotProduct(Delta / FMath::Max(1.f, Dist), Fwd) > 0.35f)
				{
					BestScore = Dist;
					Best = Pylon;
				}
			}
			if (!Best)
			{
				for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
				{
					ADuckEnemyCharacter* Enemy = *It;
					if (!Enemy || Enemy->IsDead() || AlreadyHitActors.Contains(Enemy)) continue;
					const FVector Delta = Enemy->GetActorLocation() - Loc;
					const float Dist = Delta.Size();
					if (Dist < BestScore && FVector::DotProduct(Delta / FMath::Max(1.f, Dist), Fwd) > 0.35f)
					{
						BestScore = Dist;
						Best = Enemy;
					}
				}
			}
			HomingTarget = Best;
		}

		if (HomingTarget.IsValid())
		{
			const FVector TargetLoc = HomingTarget->GetActorLocation() + FVector(0.f, 0.f, 50.f);
			const FVector DesiredDir = (TargetLoc - GetActorLocation()).GetSafeNormal();
			const FVector CurrentDir = MovementComp->Velocity.GetSafeNormal();
			const FVector NewDir = FMath::VInterpTo(CurrentDir, DesiredDir, DeltaTime, HomingTurnRate).GetSafeNormal();
			const float Speed = MovementComp->Velocity.Size();
			MovementComp->Velocity = NewDir * Speed;
		}
	}
}

void ADuckProjectile::OnSphereOverlap(
	UPrimitiveComponent* OverlappedComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	int32 OtherBodyIndex,
	bool bFromSweep,
	const FHitResult& SweepResult)
{
	if (!HasAuthority() || !OtherActor || OtherActor == this || OtherActor == GetOwner() || OtherActor == GetInstigator())
	{
		return;
	}

	if (AlreadyHitActors.Contains(OtherActor))
	{
		return;
	}

	// Team filtering (ignore inactive/shattered pylons so they never absorb or falsely spark projectiles)
	const bool bTargetIsPlayer = OtherActor->IsA<ADuckPlayerCharacter>();
	const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(OtherActor);
	const bool bTargetIsEnemyOrPylon = OtherActor->IsA<ADuckEnemyCharacter>() || (Pylon && Pylon->IsPylonActive());

	if (bFriendlyToPlayers && !bTargetIsEnemyOrPylon)
	{
		return;
	}
	if (!bFriendlyToPlayers && !bTargetIsPlayer)
	{
		return;
	}

	AlreadyHitActors.Add(OtherActor);
	HandleImpact(OtherActor, SweepResult);
}

void ADuckProjectile::OnSphereHit(
	UPrimitiveComponent* HitComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	if (!HasAuthority())
	{
		return;
	}

	if (OtherActor == GetOwner() || OtherActor == GetInstigator())
	{
		return;
	}

	HandleImpact(nullptr, Hit);
	Destroy();
}

void ADuckProjectile::HandleImpact(AActor* HitActor, const FHitResult& HitResult)
{
	const FVector ImpactLoc = HitResult.bBlockingHit ? FVector(HitResult.ImpactPoint) : GetActorLocation();

	UDuckAbilitySystemComponent* SourceASC = Cast<UDuckAbilitySystemComponent>(
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner()));

	if (ExplosionRadius > 10.f)
	{
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QParams;
		QParams.AddIgnoredActor(this);
		QParams.AddIgnoredActor(GetOwner());

		if (GetWorld()->OverlapMultiByChannel(
			Overlaps,
			ImpactLoc,
			FQuat::Identity,
			ECC_Pawn,
			FCollisionShape::MakeSphere(ExplosionRadius),
			QParams))
		{
			TSet<AActor*> DamagedSet;
			for (const FOverlapResult& Res : Overlaps)
			{
				AActor* Candidate = Res.GetActor();
				if (!Candidate || DamagedSet.Contains(Candidate)) continue;

				const bool bIsPlayer = Candidate->IsA<ADuckPlayerCharacter>();
				const ADuckBossPylon* CandPylon = Cast<ADuckBossPylon>(Candidate);
				const bool bIsEnemy = Candidate->IsA<ADuckEnemyCharacter>() || (CandPylon && CandPylon->IsPylonActive());
				if ((bFriendlyToPlayers && bIsEnemy) || (!bFriendlyToPlayers && bIsPlayer))
				{
					DamagedSet.Add(Candidate);
					if (SourceASC)
					{
						SourceASC->ApplyDamageToTarget(Candidate, FlatDamage, AttackPowerScale, ElementTag, ProcCoefficient, this, &HitResult);
					}
				}
			}
		}

		MulticastSpawnImpactVfx(ImpactLoc, ExplosionRadius);
	}
	else if (HitActor)
	{
		if (SourceASC)
		{
			SourceASC->ApplyDamageToTarget(HitActor, FlatDamage, AttackPowerScale, ElementTag, ProcCoefficient, this, &HitResult);
		}
		MulticastSpawnImpactVfx(ImpactLoc, 65.f);
	}
	else
	{
		MulticastSpawnImpactVfx(ImpactLoc, 50.f);
	}

	if (HitActor)
	{
		if (RemainingPierces > 0)
		{
			RemainingPierces--;
		}
		else
		{
			Destroy();
		}
	}
}

void ADuckProjectile::MulticastSpawnImpactVfx_Implementation(FVector ImpactLocation, float Radius)
{
	if (ExplosionRadius > 10.f)
	{
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion"), ImpactLocation);
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLocation, ProjectileColor, 18.f, Radius, 0.32f, EDuckVfxShape::ShockwaveRing);
	}
	else
	{
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"), ImpactLocation);
	}
}
