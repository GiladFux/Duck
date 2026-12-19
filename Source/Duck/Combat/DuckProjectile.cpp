#include "Combat/DuckProjectile.h"
#include "Combat/DuckVfxBurst.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckCharacterBase.h"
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

namespace
{
	// Half the thickness of the visible bolt. Player shots keep the wider, forgiving sphere.
	constexpr float EnemyBoltRadius = 9.f;
}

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
	DOREPLIFETIME(ADuckProjectile, bFriendlyToPlayers);
}

void ADuckProjectile::BeginPlay()
{
	Super::BeginPlay();

	LastTestedLocation = GetActorLocation();
	CollisionComp->OnComponentBeginOverlap.AddDynamic(this, &ADuckProjectile::OnSphereOverlap);
	CollisionComp->OnComponentHit.AddDynamic(this, &ADuckProjectile::OnSphereHit);

	if (GetNetMode() == NM_DedicatedServer) return;
	CreateSpellVisuals();

	if (TrailVfxComp)
	{
		if (UNiagaraSystem* TrailSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_ProjectileTrail.NS_ProjectileTrail")))
		{
			TrailVfxComp->SetAsset(TrailSys);
			TrailVfxComp->SetRelativeLocation(FVector(-18.f, 0.f, 0.f));
			TrailVfxComp->Activate(true);
		}
	}

	ApplyColorToMesh();
}

void ADuckProjectile::CreateSpellVisuals()
{
	if (!MeshComp) return;

	UStaticMesh* BoltMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt"));
	if (BoltMesh)
	{
		MeshComp->SetStaticMesh(BoltMesh);
		MeshComp->SetRelativeScale3D(FVector::OneVector);
	}
	if (UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")))
	{
		CoreMaterial = MeshComp->CreateDynamicMaterialInstance(0, Emissive);
		if (MeshComp->GetNumMaterials() > 1)
		{
			FinMaterial = MeshComp->CreateDynamicMaterialInstance(1, Emissive);
		}
	}
	if (!BoltMesh) return;

	// Parent the brush strokes to the spinning visual only. All pieces share its transform.
	auto AddLayer = [this](UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& Transform)
	{
		UStaticMeshComponent* Layer = NewObject<UStaticMeshComponent>(this);
		Layer->SetupAttachment(MeshComp);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetGenerateOverlapEvents(false);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(false);
		Layer->SetStaticMesh(Mesh);
		Layer->SetMaterial(0, Material);
		Layer->SetRelativeTransform(Transform);
		Layer->RegisterComponent();
	};

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* Shield = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
	if (Sphere && Shield)
	{
		HaloMaterial = UMaterialInstanceDynamic::Create(Shield, this);
		HaloMaterial->SetScalarParameterValue(TEXT("OpacityScale"), 0.34f);
		HaloMaterial->SetScalarParameterValue(TEXT("RimPower"), 1.7f);
		HaloMaterial->SetScalarParameterValue(TEXT("PulseSpeed"), 8.f);
		AddLayer(Sphere, HaloMaterial, FTransform(FQuat::Identity, FVector(-6.f, 0.f, 0.f), FVector(0.84f, 0.26f, 0.26f)));
	}

	UStaticMesh* Arc = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxSlashArc.SM_VfxSlashArc"));
	UMaterialInterface* Ink = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckSlashArc.M_DuckSlashArc"));
	if (Arc && Ink)
	{
		WakeMaterial = UMaterialInstanceDynamic::Create(Ink, this);
		WakeMaterial->SetScalarParameterValue(TEXT("FadeAlpha"), 0.88f);
		WakeMaterial->SetScalarParameterValue(TEXT("SwipeProgress"), 1.f);
		// Turn the crescent's long Y axis down the wake, staggering the tips.
		const FQuat AlongFlight(FVector::UpVector, UE_DOUBLE_HALF_PI);
		const FQuat Offset(FVector::ForwardVector, FMath::DegreesToRadians(144.f));
		AddLayer(Arc, WakeMaterial, FTransform(AlongFlight, FVector(-56.f, -5.f, 0.f), FVector(0.12f, 0.42f, 0.42f)));
		AddLayer(Arc, WakeMaterial, FTransform(Offset * AlongFlight, Offset.RotateVector(FVector(-39.f, -4.f, 0.f)), FVector(0.10f, 0.32f, 0.32f)));
	}
}

void ADuckProjectile::OnRep_Team()
{
	if (!bFriendlyToPlayers) CollisionComp->SetSphereRadius(EnemyBoltRadius);
}

void ADuckProjectile::TestHitAgainstPlayers(float NoseLength)
{
	const FVector From = LastTestedLocation;
	const FVector Here = GetActorLocation();
	LastTestedLocation = Here;
	const FVector To = Here + GetActorForwardVector() * NoseLength;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (Player->IsDead() || AlreadyHitActors.Contains(Player) || !Player->IsBodyTouchedBy(From, To, EnemyBoltRadius)) continue;
		// The nose may reach past a thin wall before the bolt itself stops on it.
		const FVector Chest(Player->GetActorLocation().X, Player->GetActorLocation().Y, Here.Z);
		if (GetWorld()->LineTraceTestByObjectType(From, Chest, FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		AlreadyHitActors.Add(Player);
		FHitResult Contact;
		Contact.Location = Contact.ImpactPoint = Here;
		HandleImpact(Player, Contact);
		if (IsActorBeingDestroyed()) return;
	}
}

void ADuckProjectile::OnRep_ProjectileColor()
{
	ApplyColorToMesh();
}

void ADuckProjectile::ApplyColorToMesh()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const FLinearColor Hue = ProjectileColor * ProjectileColor;
	if (CoreMaterial)
	{
		const FLinearColor Heart = ProjectileColor * 4.2f + FLinearColor(2.4f, 2.1f, 1.6f);
		CoreMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), Heart);
	}
	if (FinMaterial)
	{
		FinMaterial->SetVectorParameterValue(TEXT("EmissiveColor"), Hue * 2.8f);
	}
	if (HaloMaterial) HaloMaterial->SetVectorParameterValue(TEXT("ShieldColor"), Hue);
	if (WakeMaterial) WakeMaterial->SetVectorParameterValue(TEXT("SlashColor"), Hue);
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

	OnRep_Team();
	LastTestedLocation = GetActorLocation();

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

	if (MeshComp && WakeMaterial)
	{
		MeshComp->AddLocalRotation(FRotator(0.f, 0.f, 430.f * DeltaTime));
	}

	if (HasAuthority() && !bFriendlyToPlayers)
	{
		TestHitAgainstPlayers(26.f);
		if (IsActorBeingDestroyed()) return;
	}

	if (HasAuthority() && HomingTurnRate > 0.f && MovementComp)
	{
		// Validate existing homing target (skip dead enemies or shattered pylons)
		if (HomingTarget.IsValid())
		{
			if (const ADuckEnemyCharacter* E = Cast<ADuckEnemyCharacter>(HomingTarget.Get()))
			{
				if (E->IsDead() || E->IsBurrowed()) HomingTarget.Reset();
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
					if (!Enemy || Enemy->IsDead() || Enemy->IsBurrowed() || AlreadyHitActors.Contains(Enemy)) continue;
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
	const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(OtherActor);
	const bool bTargetIsEnemyOrPylon = OtherActor->IsA<ADuckEnemyCharacter>() || (Pylon && Pylon->IsPylonActive());

	if (bFriendlyToPlayers && !bTargetIsEnemyOrPylon)
	{
		return;
	}
	if (!bFriendlyToPlayers)
	{
		// This overlap is with the movement capsule. TestHitAgainstPlayers checks the duck itself.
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

	if (!bFriendlyToPlayers)
	{
		// Catch a duck passed between the last tick and this wall.
		TestHitAgainstPlayers(0.f);
		if (IsActorBeingDestroyed()) return;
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

		MulticastSpawnImpactVfx(ImpactLoc, ExplosionRadius, true);
	}
	else if (HitActor)
	{
		if (SourceASC)
		{
			SourceASC->ApplyDamageToTarget(HitActor, FlatDamage, AttackPowerScale, ElementTag, ProcCoefficient, this, &HitResult);
		}
		MulticastSpawnImpactVfx(ImpactLoc, 65.f, false);
	}
	else
	{
		MulticastSpawnImpactVfx(ImpactLoc, 50.f, false);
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

void ADuckProjectile::MulticastSpawnImpactVfx_Implementation(FVector ImpactLocation, float Radius, bool bBurst)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (ADuckCharacterBase* Caster = Cast<ADuckCharacterBase>(GetOwner()))
	{
		Caster->PlaySpellImpact(ImpactLocation, bBurst);
	}
	if (bBurst)
	{
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion"), ImpactLocation);
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLocation, ProjectileColor, 18.f, Radius, 0.32f, EDuckVfxShape::ShockwaveRing);
	}
	else
	{
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"), ImpactLocation);
	}
}
