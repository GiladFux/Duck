#include "Combat/DuckProjectile.h"
#include "Combat/DuckVfxBurst.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckCharacterBase.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Items/DuckRelicComponent.h"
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
	// Echoing Armory thorns travel this far above the floor.
	constexpr float ThornHoverHeight = 58.f;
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
	DOREPLIFETIME(ADuckProjectile, VisualStyle);
	DOREPLIFETIME(ADuckProjectile, VisualScale);
	DOREPLIFETIME(ADuckProjectile, ElementTag);
	DOREPLIFETIME(ADuckProjectile, bSpinHorizontal);
	DOREPLIFETIME(ADuckProjectile, LobGravity);
}

void ADuckProjectile::BeginPlay()
{
	Super::BeginPlay();

	LastTestedLocation = GetActorLocation();
	OnRep_Lobbed();
	CollisionComp->OnComponentBeginOverlap.AddDynamic(this, &ADuckProjectile::OnSphereOverlap);
	CollisionComp->OnComponentHit.AddDynamic(this, &ADuckProjectile::OnSphereHit);
	UpdateCollisionRadiusForStyle();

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

void ADuckProjectile::ClearExtraVisualLayers()
{
	for (UStaticMeshComponent* Layer : ExtraVisualLayers)
	{
		if (IsValid(Layer))
		{
			Layer->DestroyComponent();
		}
	}
	ExtraVisualLayers.Reset();
	CoreMaterial = nullptr;
	FinMaterial = nullptr;
	WakeMaterial = nullptr;
	HaloMaterial = nullptr;
}

void ADuckProjectile::UpdateCollisionRadiusForStyle()
{
	if (!CollisionComp) return;
	if (!bFriendlyToPlayers)
	{
		CollisionComp->SetSphereRadius(EnemyBoltRadius);
		return;
	}

	const float ClampedScale = FMath::Clamp(VisualScale, 0.6f, 2.2f);
	switch (VisualStyle)
	{
	case EDuckProjectileStyle::CrescentWave:
		CollisionComp->SetSphereRadius(FMath::Clamp(30.f * ClampedScale, 24.f, 55.f));
		break;
	case EDuckProjectileStyle::PrismOrb:
		CollisionComp->SetSphereRadius(FMath::Clamp(22.f * ClampedScale, 18.f, 40.f));
		break;
	case EDuckProjectileStyle::CrystalShard:
		CollisionComp->SetSphereRadius(FMath::Clamp(16.f * ClampedScale, 14.f, 32.f));
		break;
	case EDuckProjectileStyle::FallingStar:
	case EDuckProjectileStyle::VoidOrb:
		CollisionComp->SetSphereRadius(FMath::Clamp(38.f * ClampedScale, 30.f, 60.f));
		break;
	case EDuckProjectileStyle::ThornSpike:
	case EDuckProjectileStyle::Scythe:
		CollisionComp->SetSphereRadius(FMath::Clamp(32.f * ClampedScale, 26.f, 50.f));
		break;
	case EDuckProjectileStyle::Bolt:
	default:
		CollisionComp->SetSphereRadius(FMath::Clamp(18.f * ClampedScale, 16.f, 38.f));
		break;
	}
}

void ADuckProjectile::CreateSpellVisuals()
{
	if (!MeshComp || GetNetMode() == NM_DedicatedServer) return;

	ClearExtraVisualLayers();
	const float ClampedScale = FMath::Clamp(VisualScale, 0.6f, 2.2f);
	MeshComp->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
	// A shot that changes its style after it spawned still wears the paint of the first one.
	MeshComp->EmptyOverrideMaterials();

	auto AddLayer = [this](UStaticMesh* Mesh, UMaterialInterface* Material, const FTransform& Transform)
	{
		UStaticMeshComponent* Layer = NewObject<UStaticMeshComponent>(this);
		Layer->SetupAttachment(MeshComp);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetGenerateOverlapEvents(false);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(false);
		Layer->SetStaticMesh(Mesh);
		for (int32 Slot = 0; Slot < Layer->GetNumMaterials(); ++Slot) Layer->SetMaterial(Slot, Material);
		Layer->SetRelativeTransform(Transform);
		Layer->RegisterComponent();
		ExtraVisualLayers.Add(Layer);
	};

	UMaterialInterface* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	UMaterialInterface* Shield = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield"));
	UMaterialInterface* SlashMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckSlashArc.M_DuckSlashArc"));

	// Crescents drag a bright echo behind them so they read clearly in flight.
	auto AddWaveBand = [&](UStaticMesh* Mesh)
	{
		if (!Emissive || !bFriendlyToPlayers || !Mesh) return;
		auto* Mat = UMaterialInstanceDynamic::Create(Emissive, this);
		Mat->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.03f, 0.85f, 0.52f) * 2.2f);
		AddLayer(Mesh, Mat, FTransform(FQuat::Identity, FVector(-36.f, 0.f, 12.f), FVector(0.65f, 0.86f, 0.7f)));
	};

	if (VisualStyle == EDuckProjectileStyle::FallingStar ||
		VisualStyle == EDuckProjectileStyle::VoidOrb ||
		VisualStyle == EDuckProjectileStyle::ThornSpike)
	{
		const bool bStar = VisualStyle == EDuckProjectileStyle::FallingStar;
		const bool bThorn = VisualStyle == EDuckProjectileStyle::ThornSpike;
		bSpinRoll = false;
		bTumblePrism = bStar;
		const TCHAR* Path = bStar ? TEXT("/Game/Duck/Meshes/SM_VfxMeteorRock.SM_VfxMeteorRock")
			: (bThorn ? TEXT("/Game/Duck/Meshes/SM_VfxEarthSpikes.SM_VfxEarthSpikes")
				: TEXT("/Game/Duck/Meshes/SM_VfxSingularity.SM_VfxSingularity"));
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path))
		{
			// These models stand on the ground, so centre the flying ones and sink the thorns to the floor.
			const float Scale = ClampedScale * (bThorn ? 0.5f : 0.8f);
			const FVector Center = Mesh->GetBounds().Origin;
			MeshComp->SetStaticMesh(Mesh);
			MeshComp->SetRelativeScale3D(FVector(Scale));
			MeshComp->SetRelativeLocation(bThorn ? FVector(0.f, 0.f, -ThornHoverHeight) : -Center * Scale);
			// Slot 0 keeps its sculpted rock or dark core.
			if (Emissive && MeshComp->GetNumMaterials() > 1) CoreMaterial = MeshComp->CreateDynamicMaterialInstance(1, Emissive);
			if (Emissive && MeshComp->GetNumMaterials() > 2) FinMaterial = MeshComp->CreateDynamicMaterialInstance(2, Emissive);
		}
		return;
	}

	// A model that turns around its own middle.
	auto UseModel = [&](const TCHAR* Path, const FRotator& Pose, float Scale)
	{
		MeshComp->SetStaticMesh(nullptr);
		MeshComp->SetRelativeScale3D(FVector::OneVector);
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Path))
		{
			AddLayer(Mesh, nullptr, FTransform(Pose, -Pose.RotateVector(Mesh->GetBounds().Origin) * Scale, FVector(Scale)));
		}
	};

	if (VisualStyle == EDuckProjectileStyle::Scythe)
	{
		bSpinRoll = false;
		bTumblePrism = false;
		SpinSpeed = 1500.f;
		// The weapon Vex holds, laid flat and far larger.
		UseModel(TEXT("/Game/Duck/Meshes/SM_Weapon_VoidfangEdge.SM_Weapon_VoidfangEdge"), FRotator(0.f, 0.f, 90.f), 2.3f * ClampedScale);
		// Leans towards whoever threw it. Lying flat it would look like a thin line.
		MeshComp->SetRelativeRotation(FRotator(48.f, 0.f, 16.f));
		if (UStaticMesh* Arc = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxSlashArc.SM_VfxSlashArc")); Arc && SlashMat)
		{
			// Two streaks that whirl along with the blade
			WakeMaterial = UMaterialInstanceDynamic::Create(SlashMat, this);
			WakeMaterial->SetScalarParameterValue(TEXT("FadeAlpha"), 0.8f);
			WakeMaterial->SetScalarParameterValue(TEXT("SwipeProgress"), 1.f);
			const float ArcScale = 1.35f * ClampedScale;
			AddLayer(Arc, WakeMaterial, FTransform(FRotator::ZeroRotator, FVector::ZeroVector, FVector(ArcScale)));
			AddLayer(Arc, WakeMaterial, FTransform(FRotator(0.f, 180.f, 0.f), FVector::ZeroVector, FVector(ArcScale)));
		}
		return;
	}

	if (VisualStyle == EDuckProjectileStyle::Flask)
	{
		bSpinRoll = false;
		bTumblePrism = true;
		UseModel(TEXT("/Game/Duck/Meshes/SM_Loot_ElixirMending.SM_Loot_ElixirMending"), FRotator::ZeroRotator, 0.55f * ClampedScale);
		return;
	}

	// What the enemies throw looks like a piece of whoever threw it.
	struct FThrown { EDuckProjectileStyle Style; const TCHAR* Path; float Scale; bool bTumble; };
	static const FThrown Thrown[] = {
		{EDuckProjectileStyle::Obsidian, TEXT("/Game/Duck/Meshes/SM_Shot_Obsidian.SM_Shot_Obsidian"), 1.f, true},
		{EDuckProjectileStyle::Rubble, TEXT("/Game/Duck/Meshes/SM_Shot_Rubble.SM_Shot_Rubble"), 1.f, true},
		{EDuckProjectileStyle::Magma, TEXT("/Game/Duck/Meshes/SM_Shot_Magma.SM_Shot_Magma"), 1.f, true},
		{EDuckProjectileStyle::PrismDart, TEXT("/Game/Duck/Meshes/SM_Shot_Prism.SM_Shot_Prism"), .9f, false},
		{EDuckProjectileStyle::Wisp, TEXT("/Game/Duck/Meshes/SM_Shot_Wisp.SM_Shot_Wisp"), .9f, false},
		{EDuckProjectileStyle::Ember, TEXT("/Game/Duck/Meshes/SM_Shot_Ember.SM_Shot_Ember"), .8f, false}
	};
	for (const FThrown& Item : Thrown)
	{
		if (VisualStyle != Item.Style) continue;
		bTumblePrism = Item.bTumble;
		bSpinRoll = Item.Style == EDuckProjectileStyle::PrismDart;
		UseModel(Item.Path, FRotator::ZeroRotator, Item.Scale * ClampedScale);
		if (ExtraVisualLayers.IsEmpty()) return;
		UStaticMeshComponent* Body = ExtraVisualLayers[0];
		if (ElementTag == DuckTags::Damage_Frost)
		{
			// The creatures of the frozen stage throw the same thing made of ice.
			for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
			{
				UMaterialInterface* Paint = Body->GetMaterial(Slot);
				float Glow = 0.f;
				if (!Paint || !Paint->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("EmissiveIntensity")), Glow) || Glow < .01f) continue;
				auto* Ice = Body->CreateDynamicMaterialInstance(Slot);
				Ice->SetVectorParameterValue(TEXT("BaseColor"), ProjectileColor);
				Ice->SetVectorParameterValue(TEXT("EmissiveColor"), ProjectileColor);
			}
		}
		// A soft glow keeps dark stone and small flames readable at night.
		if (UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")); Ball && Shield)
		{
			HaloMaterial = UMaterialInstanceDynamic::Create(Shield, this);
			HaloMaterial->SetScalarParameterValue(TEXT("OpacityScale"), .4f);
			HaloMaterial->SetScalarParameterValue(TEXT("RimPower"), 1.5f);
			HaloMaterial->SetScalarParameterValue(TEXT("PulseSpeed"), 7.f);
			const FVector Size = Body->GetStaticMesh()->GetBounds().BoxExtent * (Item.Scale * ClampedScale / 50.f * 1.25f);
			AddLayer(Ball, HaloMaterial, FTransform(FQuat::Identity, FVector::ZeroVector, Size));
		}
		return;
	}

	if (VisualStyle == EDuckProjectileStyle::Mothling)
	{
		// A small copy of the moth. Tick beats the two wing layers.
		bSpinRoll = false;
		bTumblePrism = false;
		const float Scale = 0.62f * ClampedScale;
		if (UStaticMesh* Body = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_EnemyMoth.SM_EnemyMoth")))
		{
			MeshComp->SetStaticMesh(Body);
			MeshComp->SetRelativeScale3D(FVector(Scale));
			MeshComp->SetRelativeLocation(-Body->GetBounds().Origin * Scale);
		}
		for (const float Side : {-1.f, 1.f})
		{
			const TCHAR* Path = Side < 0.f ? TEXT("/Game/Duck/Meshes/SM_Moth_WingL.SM_Moth_WingL") : TEXT("/Game/Duck/Meshes/SM_Moth_WingR.SM_Moth_WingR");
			if (UStaticMesh* Wing = LoadObject<UStaticMesh>(nullptr, Path))
			{
				AddLayer(Wing, nullptr, FTransform(FQuat::Identity, FVector(0.f, Side * 14.f, 78.f), FVector::OneVector));
			}
		}
		// A soft glow, so the dark moths stand out at night.
		UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		if (Ball && Shield && MeshComp->GetStaticMesh())
		{
			HaloMaterial = UMaterialInstanceDynamic::Create(Shield, this);
			HaloMaterial->SetScalarParameterValue(TEXT("OpacityScale"), 0.5f);
			HaloMaterial->SetScalarParameterValue(TEXT("RimPower"), 1.3f);
			HaloMaterial->SetScalarParameterValue(TEXT("PulseSpeed"), 7.f);
			AddLayer(Ball, HaloMaterial, FTransform(FQuat::Identity, MeshComp->GetStaticMesh()->GetBounds().Origin, FVector(1.35f)));
		}
		return;
	}

	if (VisualStyle == EDuckProjectileStyle::CrescentWave)
	{
		bSpinRoll = false;
		bTumblePrism = false;
		UStaticMesh* WaveMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxCrescentWave.SM_VfxCrescentWave"));
		if (!WaveMesh)
		{
			WaveMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxSlashArc.SM_VfxSlashArc"));
		}
		if (WaveMesh)
		{
			MeshComp->SetStaticMesh(WaveMesh);
			MeshComp->SetRelativeRotation(FRotator(18.f, 0.f, 14.f));
			AddWaveBand(WaveMesh);
			MeshComp->SetRelativeScale3D(FVector(ClampedScale));
		}
		if (Emissive)
		{
			CoreMaterial = MeshComp->CreateDynamicMaterialInstance(0, Emissive);
		}
		if (MeshComp->GetNumMaterials() > 1)
		{
			UMaterialInterface* Slot1Mat = SlashMat ? SlashMat : Emissive;
			if (Slot1Mat)
			{
				UMaterialInstanceDynamic* Mid1 = MeshComp->CreateDynamicMaterialInstance(1, Slot1Mat);
				if (SlashMat)
				{
					WakeMaterial = Mid1;
					WakeMaterial->SetScalarParameterValue(TEXT("FadeAlpha"), 0.92f);
					WakeMaterial->SetScalarParameterValue(TEXT("SwipeProgress"), 1.0f);
				}
				else
				{
					FinMaterial = Mid1;
				}
			}
		}
		return;
	}

	if (VisualStyle == EDuckProjectileStyle::PrismOrb)
	{
		bSpinRoll = false;
		bTumblePrism = true;
		UStaticMesh* PrismMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxArcanePrism.SM_VfxArcanePrism"));
		if (!PrismMesh)
		{
			PrismMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt"));
		}
		if (PrismMesh)
		{
			MeshComp->SetStaticMesh(PrismMesh);
			MeshComp->SetRelativeScale3D(FVector(ClampedScale));
		}
		if (Emissive)
		{
			CoreMaterial = MeshComp->CreateDynamicMaterialInstance(0, Emissive);
		}
		if (MeshComp->GetNumMaterials() > 1 && Emissive)
		{
			FinMaterial = MeshComp->CreateDynamicMaterialInstance(1, Emissive);
		}
		UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
		if (Sphere && Shield)
		{
			HaloMaterial = UMaterialInstanceDynamic::Create(Shield, this);
			HaloMaterial->SetScalarParameterValue(TEXT("OpacityScale"), 0.42f);
			HaloMaterial->SetScalarParameterValue(TEXT("RimPower"), 1.6f);
			HaloMaterial->SetScalarParameterValue(TEXT("PulseSpeed"), 6.f);
			AddLayer(Sphere, HaloMaterial, FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.58f)));
		}
		return;
	}

	if (VisualStyle == EDuckProjectileStyle::CrystalShard)
	{
		bSpinRoll = true;
		bTumblePrism = false;
		UStaticMesh* ShardMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt"));
		if (ShardMesh)
		{
			MeshComp->SetStaticMesh(ShardMesh);
			MeshComp->SetRelativeScale3D(FVector(1.25f, 0.92f, 0.92f) * ClampedScale);
		}
		if (Emissive)
		{
			CoreMaterial = MeshComp->CreateDynamicMaterialInstance(0, Emissive);
			if (MeshComp->GetNumMaterials() > 1)
			{
				FinMaterial = MeshComp->CreateDynamicMaterialInstance(1, Emissive);
			}
		}
		return;
	}

	// Default: EDuckProjectileStyle::Bolt
	bSpinRoll = true;
	bTumblePrism = false;
	UStaticMesh* BoltMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxProjectileBolt.SM_VfxProjectileBolt"));
	if (BoltMesh)
	{
		MeshComp->SetStaticMesh(BoltMesh);
		MeshComp->SetRelativeScale3D(FVector(ClampedScale));
	}
	if (Emissive)
	{
		CoreMaterial = MeshComp->CreateDynamicMaterialInstance(0, Emissive);
		if (MeshComp->GetNumMaterials() > 1)
		{
			FinMaterial = MeshComp->CreateDynamicMaterialInstance(1, Emissive);
		}
	}
	if (!BoltMesh) return;

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (Sphere && Shield)
	{
		HaloMaterial = UMaterialInstanceDynamic::Create(Shield, this);
		HaloMaterial->SetScalarParameterValue(TEXT("OpacityScale"), 0.34f);
		HaloMaterial->SetScalarParameterValue(TEXT("RimPower"), 1.7f);
		HaloMaterial->SetScalarParameterValue(TEXT("PulseSpeed"), 8.f);
		AddLayer(Sphere, HaloMaterial, FTransform(FQuat::Identity, FVector(-6.f, 0.f, 0.f), FVector(0.84f, 0.26f, 0.26f)));
	}

	UStaticMesh* Arc = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_VfxSlashArc.SM_VfxSlashArc"));
	if (Arc && SlashMat)
	{
		WakeMaterial = UMaterialInstanceDynamic::Create(SlashMat, this);
		WakeMaterial->SetScalarParameterValue(TEXT("FadeAlpha"), 0.88f);
		WakeMaterial->SetScalarParameterValue(TEXT("SwipeProgress"), 1.f);
		const FQuat AlongFlight(FVector::UpVector, UE_DOUBLE_HALF_PI);
		const FQuat Offset(FVector::ForwardVector, FMath::DegreesToRadians(144.f));
		AddLayer(Arc, WakeMaterial, FTransform(AlongFlight, FVector(-56.f, -5.f, 0.f), FVector(0.12f, 0.42f, 0.42f)));
		AddLayer(Arc, WakeMaterial, FTransform(Offset * AlongFlight, Offset.RotateVector(FVector(-39.f, -4.f, 0.f)), FVector(0.10f, 0.32f, 0.32f)));
	}
}

void ADuckProjectile::OnRep_Lobbed()
{
	if (LobGravity > 0.f) MovementComp->ProjectileGravityScale = LobGravity;
}

void ADuckProjectile::ConfigureLob(const FVector& Target, float Flight, float Arch)
{
	LobGravity = Arch > 0.f ? 8.f * Arch / (Flight * Flight * -GetWorld()->GetGravityZ()) : 1.f;
	OnRep_Lobbed();
	const FVector Gravity(0.f, 0.f, MovementComp->GetGravityZ());
	MovementComp->Velocity = (Target - GetActorLocation()) / Flight - Gravity * (Flight * 0.5f);
	MovementComp->MaxSpeed = 0.f;	// No limit
}

void ADuckProjectile::OnRep_Team()
{
	UpdateCollisionRadiusForStyle();
}

void ADuckProjectile::OnRep_VisualStyle()
{
	UpdateCollisionRadiusForStyle();
	if (GetNetMode() != NM_DedicatedServer && HasActorBegunPlay())
	{
		CreateSpellVisuals();
		ApplyColorToMesh();
	}
}

void ADuckProjectile::TestHitAgainstPlayers(float NoseLength)
{
	if (FlatDamage <= 0.f && AttackPowerScale <= 0.f) return;
	const FVector From = LastTestedLocation;
	const FVector Here = GetActorLocation();
	LastTestedLocation = Here;
	const float HitRadius = (CustomEnemyHitRadius > 0.f) ? CustomEnemyHitRadius : EnemyBoltRadius;
	const float EffectiveNose = (CustomEnemyHitRadius > 0.f && NoseLength > 0.f)
		? FMath::Max(NoseLength, CustomEnemyHitRadius * 0.85f)
		: NoseLength;
	const FVector To = Here + GetActorForwardVector() * EffectiveNose;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (Player->IsDead() || AlreadyHitActors.Contains(Player) || !Player->IsBodyTouchedBy(From, To, HitRadius)) continue;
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
	const FLinearColor DisplayColor = ProjectileColor;
	const FLinearColor Hue = DisplayColor * DisplayColor;
	if (CoreMaterial)
	{
		// Enemy shots burn white at the core, except for the glow in the cracks of a rock.
		FLinearColor Heart = DisplayColor * 4.2f + FLinearColor(2.4f, 2.1f, 1.6f);
		if (bFriendlyToPlayers && VisualStyle != EDuckProjectileStyle::Bolt) Heart = Hue * 3.4f + FLinearColor(0.12f, 0.12f, 0.12f);
		else if (VisualStyle == EDuckProjectileStyle::FallingStar || VisualStyle == EDuckProjectileStyle::ThornSpike) Heart = Hue * 1.5f;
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
		TrailVfxComp->SetVariableLinearColor(FName(TEXT("TrailColor")), DisplayColor);
		TrailVfxComp->SetVariableLinearColor(FName(TEXT("Color")), DisplayColor);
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
		// Deferred spawning initializes movement later. This velocity is already in world space.
		MovementComp->bInitialVelocityInLocalSpace = false;
		MovementComp->Velocity = GetActorForwardVector() * InSpeed;
	}

	ApplyColorToMesh();
	bIsConfigured = true;
}

void ADuckProjectile::ApplySynergyConfig(
	EDuckProjectileStyle InStyle,
	float InVisualScale,
	uint8 InGeneration,
	int32 InBounces,
	int32 InSplits,
	float InHomingTurnRate,
	float InChillDuration)
{
	VisualStyle = InStyle;
	VisualScale = FMath::Clamp(InVisualScale, 0.6f, 2.2f);
	SynergyGeneration = FMath::Min<uint8>(InGeneration, 2);
	RemainingBounces = FMath::Max(0, InBounces);
	SplitCount = (SynergyGeneration < 2) ? FMath::Max(0, InSplits) : 0;
	if (InHomingTurnRate > 0.f)
	{
		HomingTurnRate = FMath::Max(HomingTurnRate, InHomingTurnRate);
	}
	ChillDuration = FMath::Max(0.f, InChillDuration);

	OnRep_VisualStyle();
}

void ADuckProjectile::ConfigureBossTrajectory(
	EDuckProjectileStyle InStyle,
	float InVisualScale,
	float InLateralCurveRate,
	float InSpeedAccel,
	float InCurveFadeDuration,
	float InCustomEnemyHitRadius,
	bool bInChillOnHit,
	AActor* InHomingTarget,
	float InHomingTurnRate,
	float InHomingMaxDuration,
	float InMaxSpeed)
{
	VisualStyle = InStyle;
	VisualScale = FMath::Clamp(InVisualScale, 0.6f, 2.2f);
	LateralCurveRate = InLateralCurveRate;
	SpeedAccel = InSpeedAccel;
	CurveFadeDuration = FMath::Max(0.f, InCurveFadeDuration);
	CustomEnemyHitRadius = FMath::Max(0.f, InCustomEnemyHitRadius);
	bChillOnHit = bInChillOnHit;
	HomingMaxDuration = FMath::Max(0.f, InHomingMaxDuration);
	TrajectoryElapsed = 0.f;

	if (InHomingTarget)
	{
		HomingTarget = InHomingTarget;
		HomingTurnRate = FMath::Max(0.f, InHomingTurnRate);
	}
	else if (InHomingTurnRate > 0.f)
	{
		HomingTurnRate = InHomingTurnRate;
	}

	if (MovementComp && SpeedAccel > 0.f)
	{
		MovementComp->MaxSpeed = FMath::Max(MovementComp->MaxSpeed, InMaxSpeed);
	}

	OnRep_VisualStyle();
}

void ADuckProjectile::ConfigureFlask(float Gravity, TFunction<void(const FVector&)> InOnBreak)
{
	VisualStyle = EDuckProjectileStyle::Flask;
	OnBreak = MoveTemp(InOnBreak);
	LobGravity = Gravity;
	OnRep_Lobbed();
	MovementComp->MaxSpeed = 0.f;	// No limit
}

void ADuckProjectile::ConfigureHuntingScythe(float OutwardTime, float InHuntDuration, float InTickInterval, float InDamageScale, float InHuntRadius, float InSeekRange)
{
	VisualStyle = EDuckProjectileStyle::Scythe;
	bSpinHorizontal = true;
	Scythe = EScythe::Outward;
	ScytheTime = 0.f;
	ScytheOutwardTime = OutwardTime;
	HuntDuration = InHuntDuration;
	HuntTickInterval = FMath::Max(0.1f, InTickInterval);
	AttackPowerScale = InDamageScale;
	HuntRadius = InHuntRadius;
	HuntSeekRange = InSeekRange;
	InitialLifeSpan = OutwardTime + LongestApproach + HuntDuration + 2.4f;
}

void ADuckProjectile::BeginHunt()
{
	Scythe = EScythe::Hunt;
	ScytheTime = 0.f;
	HuntCuts = 0;
	ApproachTime = 0.f;
	// It cuts through walls and hills from here on, so nothing can stop it on its way to a foe.
	CollisionComp->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Ignore);
	MovementComp->SetUpdatedComponent(CollisionComp);
	MovementComp->SetComponentTickEnabled(true);
	MovementComp->MaxSpeed = ReturnSpeed;
	MovementComp->Velocity = FVector::ZeroVector;
	ForceNetUpdate();
}

void ADuckProjectile::CutAround()
{
	AActor* Caster = GetInstigator();
	auto* SourceASC = Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Caster));
	const FVector Center = GetActorLocation();
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Query;
	Query.AddIgnoredActor(this);
	Query.AddIgnoredActor(Caster);
	GetWorld()->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(HuntRadius), Query);
	TSet<AActor*> Struck;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Target = Overlap.GetActor();
		const ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(Target);
		const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(Target);
		if (!((Enemy && !Enemy->IsDead() && !Enemy->IsBurrowed()) || (Pylon && Pylon->IsPylonActive())) || Struck.Contains(Target)) continue;
		Struck.Add(Target);
		if (SourceASC) SourceASC->ApplyDamageToTarget(Target, 0.f, AttackPowerScale, ElementTag, ProcCoefficient, this, nullptr, &ProcChain, SourceRelic);
	}

	if (auto* Hero = Cast<ADuckCharacterBase>(Caster))
	{
		const FRotator Tilt(0.f, FMath::FRandRange(0.f, 360.f), FMath::FRandRange(-12.f, 12.f));
		Hero->MulticastSpawnSlashArc(Center, Tilt, ProjectileColor, HuntRadius, 0.24f, false);
		Hero->MulticastSpawnSlashArc(Center, Tilt + FRotator(0.f, 180.f, 0.f), ProjectileColor, HuntRadius, 0.24f, false);
		Hero->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_ScytheCut.SFX_ScytheCut")), Center, 0.8f, FMath::FRandRange(0.94f, 1.06f));
	}
}

void ADuckProjectile::TickScythe(float DeltaTime)
{
	ScytheTime += DeltaTime;
	const FVector Here = GetActorLocation();
	switch (Scythe)
	{
	case EScythe::Outward:
		if (ScytheTime >= ScytheOutwardTime) BeginHunt();
		break;

	case EScythe::Hunt:
	{
		AActor* Prey = nullptr;
		double Best = FMath::Square(HuntSeekRange);
		auto Consider = [&](AActor* Foe)
		{
			const double Distance = FVector::DistSquared(Here, Foe->GetActorLocation());
			if (Distance < Best) { Best = Distance; Prey = Foe; }
		};
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It) if (!It->IsDead() && !It->IsBurrowed()) Consider(*It);
		for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It) if (It->IsPylonActive()) Consider(*It);
		// Slows down as it arrives, so it hovers on its prey instead of jumping around it.
		const FVector Offset = Prey ? Prey->GetActorLocation() + FVector(0.f, 0.f, 30.f) - Here : FVector::ZeroVector;
		const FVector Wanted = Offset.GetSafeNormal() * FMath::Min<double>(HuntSpeed, Offset.Size() * 6.);
		MovementComp->Velocity = FMath::VInterpTo(MovementComp->Velocity, Wanted, DeltaTime, 7.f);
		// The clock waits until it reaches its first foe, so no cut is wasted on the way.
		if (HuntCuts == 0 && Offset.Size() > HuntRadius * .8 && ApproachTime < LongestApproach)
		{
			ApproachTime += DeltaTime;
			ScytheTime = 0.f;
			break;
		}
		if (ScytheTime >= HuntCuts * HuntTickInterval && ScytheTime < HuntDuration - 0.01f)
		{
			++HuntCuts;
			CutAround();
		}
		if (ScytheTime >= HuntDuration)
		{
			Scythe = EScythe::Return;
			ScytheTime = 0.f;
		}
		break;
	}

	case EScythe::Return:
	{
		const AActor* Home = GetInstigator();
		const FVector Offset = Home ? Home->GetActorLocation() + FVector(0.f, 0.f, 45.f) - Here : FVector::ZeroVector;
		if (!Home || ScytheTime >= 1.8f || Offset.Size() <= 115.)
		{
			Destroy();
			return;
		}
		MovementComp->Velocity = Offset.GetSafeNormal() * ReturnSpeed;
		break;
	}
	default: break;
	}
}

void ADuckProjectile::AddIgnoredAlreadyHitActor(AActor* Actor)
{
	if (Actor)
	{
		AlreadyHitActors.Add(Actor);
	}
}

void ADuckProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (MeshComp && GetNetMode() != NM_DedicatedServer)
	{
		if (bSpinHorizontal)
		{
			MeshComp->AddLocalRotation(FRotator(0.f, SpinSpeed * DeltaTime, 0.f));
		}
		else if (bSpinRoll)
		{
			MeshComp->AddLocalRotation(FRotator(0.f, 0.f, 430.f * DeltaTime));
		}
		else if (bTumblePrism)
		{
			MeshComp->AddLocalRotation(FRotator(160.f * DeltaTime, 240.f * DeltaTime, 0.f));
		}
		else if (VisualStyle == EDuckProjectileStyle::Mothling && ExtraVisualLayers.Num() >= 2)
		{
			const float Beat = GetGameTimeSinceCreation() * 19.f;
			const float Lift = 12.f + 38.f * FMath::Sin(Beat);
			ExtraVisualLayers[0]->SetRelativeRotation(FRotator(0.f, 0.f, Lift));
			ExtraVisualLayers[1]->SetRelativeRotation(FRotator(0.f, 0.f, -Lift));
			// The flutter is only for the eye. The hit test follows the smooth path.
			if (const UStaticMesh* Body = MeshComp->GetStaticMesh())
			{
				const FVector Sway(0.f, 13.f * FMath::Sin(Beat * 0.31f), 9.f * FMath::Cos(Beat * 0.5f));
				MeshComp->SetRelativeLocation(Sway - Body->GetBounds().Origin * MeshComp->GetRelativeScale3D());
			}
		}
	}

	if (HasAuthority() && !bFriendlyToPlayers)
	{
		TestHitAgainstPlayers(26.f);
		if (IsActorBeingDestroyed()) return;
	}

	if (HasAuthority() && Scythe != EScythe::None)
	{
		TickScythe(DeltaTime);
		return;
	}

	if (HasAuthority())
	{
		TrajectoryElapsed += DeltaTime;

		if (MovementComp)
		{
			if (!FMath::IsNearlyZero(LateralCurveRate) && (CurveFadeDuration <= 0.f || TrajectoryElapsed < CurveFadeDuration))
			{
				MovementComp->Velocity = MovementComp->Velocity.RotateAngleAxis(LateralCurveRate * DeltaTime, FVector::UpVector);
			}
			if (!FMath::IsNearlyZero(SpeedAccel))
			{
				const float CurSpeed = MovementComp->Velocity.Size();
				if (CurSpeed > KINDA_SMALL_NUMBER)
				{
					const float NewSpeed = FMath::Clamp(CurSpeed + SpeedAccel * DeltaTime, 250.f, MovementComp->MaxSpeed);
					MovementComp->Velocity = (MovementComp->Velocity / CurSpeed) * NewSpeed;
				}
			}
		}
	}

	// Thorns ride along the ground. Clients follow the replicated movement.
	if (HasAuthority() && bHugGround && GetWorld())
	{
		const FVector Here = GetActorLocation();
		FHitResult Ground;
		FCollisionQueryParams Query;
		Query.AddIgnoredActor(this);
		if (GetWorld()->LineTraceSingleByObjectType(Ground, Here + FVector(0.f, 0.f, 60.f), Here - FVector(0.f, 0.f, 260.f),
			FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Ground.bStartPenetrating && Ground.ImpactNormal.Z > 0.5f)
		{
			SetActorLocation(FVector(Here.X, Here.Y, Ground.ImpactPoint.Z + ThornHoverHeight));
		}
	}

	if (HasAuthority() && HomingTurnRate > 0.f && MovementComp)
	{
		if (HomingMaxDuration > 0.f && TrajectoryElapsed >= HomingMaxDuration)
		{
			HomingTarget.Reset();
			HomingTurnRate = 0.f;
		}

		// Validate existing homing target (skip dead enemies, dead players, or shattered pylons)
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
			else if (const ADuckPlayerCharacter* Pl = Cast<ADuckPlayerCharacter>(HomingTarget.Get()))
			{
				if (Pl->IsDead()) HomingTarget.Reset();
			}
		}

		// Auto-acquire nearest valid target in a forward cone if bFriendlyToPlayers & target is missing (throttled)
		if (!HomingTarget.IsValid() && bFriendlyToPlayers && GetWorld())
		{
			if (HomingRescanCooldown > 0.f)
			{
				HomingRescanCooldown -= DeltaTime;
			}
			if (HomingRescanCooldown <= 0.f)
			{
				HomingRescanCooldown = 0.18f;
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
		}

		if (HomingTarget.IsValid())
		{
			const FVector TargetLoc = HomingTarget->GetActorLocation() + FVector(0.f, 0.f, HomingHeight);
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
	if (!HasAuthority() || !bIsConfigured || !OtherActor || OtherActor == this || OtherActor == GetOwner() || OtherActor == GetInstigator())
	{
		return;
	}

	if (OnBreak)
	{
		// The flask also breaks on a friend it was thrown at.
		const auto* Friend = Cast<ADuckPlayerCharacter>(OtherActor);
		const auto* Foe = Cast<ADuckEnemyCharacter>(OtherActor);
		if ((Friend && !Friend->IsDead()) || (Foe && !Foe->IsDead() && !Foe->IsBurrowed())) Break(GetActorLocation());
		return;
	}
	if (Scythe == EScythe::Hunt || Scythe == EScythe::Return)
	{
		return;
	}

	if (AlreadyHitActors.Contains(OtherActor))
	{
		return;
	}

	// Team filtering (ignore dead/burrowed enemies and inactive/shattered pylons)
	ADuckEnemyCharacter* Enemy = Cast<ADuckEnemyCharacter>(OtherActor);
	const ADuckBossPylon* Pylon = Cast<ADuckBossPylon>(OtherActor);
	const bool bTargetIsEnemyOrPylon = (Enemy && !Enemy->IsDead() && !Enemy->IsBurrowed()) || (Pylon && Pylon->IsPylonActive());

	if (bFriendlyToPlayers && !bTargetIsEnemyOrPylon)
	{
		return;
	}
	if (!bFriendlyToPlayers)
	{
		// This overlap is with the movement capsule. TestHitAgainstPlayers checks the duck itself.
		return;
	}

	if (Scythe == EScythe::Outward)
	{
		BeginHunt();
		return;
	}

	// A hero's own shot bounces off a raised mirror. What relics send out just breaks on it.
	if (Enemy && SourceRelic.IsNone() &&
		Enemy->ReflectShot(GetInstigator(), GetActorLocation() - MovementComp->Velocity.GetSafeNormal() * 260.f, this))
	{
		Destroy();
		return;
	}

	AlreadyHitActors.Add(OtherActor);
	HandleImpact(OtherActor, SweepResult);
}

void ADuckProjectile::Break(const FVector& Location)
{
	// Take the callback out first, so the bottle can only break once.
	const TFunction<void(const FVector&)> Broken = MoveTemp(OnBreak);
	OnBreak = nullptr;
	if (Broken) Broken(Location);
	Destroy();
}

void ADuckProjectile::OnSphereHit(
	UPrimitiveComponent* HitComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	if (!HasAuthority() || !bIsConfigured)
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

	if (OnBreak)
	{
		Break(Hit.ImpactPoint + Hit.ImpactNormal * 12.f);
		return;
	}
	if (Scythe != EScythe::None)
	{
		if (Scythe == EScythe::Outward) BeginHunt();
		return;
	}

	HandleImpact(nullptr, Hit);
	Destroy();
}

void ADuckProjectile::HandleImpact(AActor* HitActor, const FHitResult& HitResult)
{
	const FVector ImpactLoc = HitResult.bBlockingHit ? FVector(HitResult.ImpactPoint) : GetActorLocation();

	AActor* InstigatorActor = GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner();
	ADuckCharacterBase* AttackerChar = Cast<ADuckCharacterBase>(InstigatorActor);
	UDuckAbilitySystemComponent* SourceASC = Cast<UDuckAbilitySystemComponent>(
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(InstigatorActor));

	bool bForceCrit = bGuaranteedCrit;
	if (!bForceCrit && bFriendlyToPlayers && HitActor)
	{
		if (bBackstabCrit)
		{
			const FVector RefOrigin = AttackerChar ? AttackerChar->GetActorLocation() : ImpactLoc;
			const FVector AttackDir2D = (HitActor->GetActorLocation() - RefOrigin).GetSafeNormal2D();
			const FVector VictimFwd2D = HitActor->GetActorForwardVector().GetSafeNormal2D();
			bForceCrit = FVector::DotProduct(AttackDir2D, VictimFwd2D) > 0.25;
		}
	}

	FActiveGameplayEffectHandle ForcedCritHandle;
	if (bForceCrit && SourceASC)
	{
		FDuckStatBonus CritBonus;
		CritBonus.CritChance = 1.0f;
		ForcedCritHandle = SourceASC->ApplyStatBonusesEffect(CritBonus, 1.0f, -1.f);
	}

	auto ApplyBioLeechAndFriendlyChill = [&](AActor* Victim)
	{
		if (!bFriendlyToPlayers || !Victim) return;
		UDuckAbilitySystemComponent* VictimASC = Cast<UDuckAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Victim));
		const bool bWasChilled = VictimASC && VictimASC->HasMatchingGameplayTag(DuckTags::State_Chilled);
		if (BioLeechHeal > 0.f && SourceASC)
		{
			SourceASC->ApplyHealToSelf(bWasChilled ? FMath::Max(BioLeechHeal, BioLeechChilledHeal) : BioLeechHeal);
		}
		if (bChillOnHit && VictimASC)
		{
			VictimASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
			VictimASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.5f * UDuckRelicComponent::GetDurationScale(GetInstigator()), 0.62f);
		}
	};

	auto ApplyOnHitEffects = [&](AActor* Victim)
	{
		if (!bFriendlyToPlayers)
		{
			if (bChillOnHit)
			{
				if (ADuckPlayerCharacter* PlayerVictim = Cast<ADuckPlayerCharacter>(Victim))
				{
					if (!PlayerVictim->IsDead())
					{
						if (UDuckAbilitySystemComponent* VictimASC = PlayerVictim->GetDuckASC())
						{
							VictimASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
							VictimASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 1.8f, 0.58f);
						}
					}
				}
			}
			return;
		}
		ADuckEnemyCharacter* EnemyVictim = Cast<ADuckEnemyCharacter>(Victim);
		if (!EnemyVictim || EnemyVictim->IsDead()) return;
		EnemyVictim->ApplyRelicSlow(ChillDuration, SlowFraction);
		if (EnemyVictim->IsBoss()) return;
		if (StunDuration > 0.f && EnemyVictim->GetDuckASC())
		{
			EnemyVictim->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned, StunDuration, 0.1f);
		}
		if (PullSpeed > 0.f)
		{
			const FVector ToCenter = ImpactLoc - EnemyVictim->GetActorLocation();
			EnemyVictim->LaunchCharacter(
				ToCenter.GetSafeNormal2D() * FMath::Min(ToCenter.Size2D() * 4., double(PullSpeed)) + FVector(0.f, 0.f, 200.f), true, true);
		}
	};

	// 1. Damage and on-hit effects
	if (ExplosionRadius > 10.f)
	{
		TArray<FOverlapResult> Overlaps;
		FCollisionQueryParams QParams;
		QParams.AddIgnoredActor(this);
		QParams.AddIgnoredActor(GetOwner());

		TSet<AActor*> DamagedSet;
		if (HitActor)
		{
			const bool bHitIsPlayer = HitActor->IsA<ADuckPlayerCharacter>();
			const ADuckBossPylon* HitPylon = Cast<ADuckBossPylon>(HitActor);
			const bool bHitIsEnemy = HitActor->IsA<ADuckEnemyCharacter>() || (HitPylon && HitPylon->IsPylonActive());
			if ((bFriendlyToPlayers && bHitIsEnemy) || (!bFriendlyToPlayers && bHitIsPlayer))
			{
				DamagedSet.Add(HitActor);
				if (SourceASC)
				{
					SourceASC->ApplyDamageToTarget(HitActor, FlatDamage, AttackPowerScale, ElementTag, ProcCoefficient, this, &HitResult, &ProcChain, SourceRelic, bMainAttack);
				}
				ApplyBioLeechAndFriendlyChill(HitActor);
				ApplyOnHitEffects(HitActor);
			}
		}

		if (GetWorld()->OverlapMultiByChannel(
			Overlaps,
			ImpactLoc,
			FQuat::Identity,
			ECC_Pawn,
			FCollisionShape::MakeSphere(ExplosionRadius),
			QParams))
		{
			const float SplashMult = (HitActor && RemainingPierces > 0) ? 0.55f : 0.75f;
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
						SourceASC->ApplyDamageToTarget(
							Candidate,
							FlatDamage * SplashMult,
							AttackPowerScale * SplashMult,
							ElementTag,
							0.f,
							this,
							&HitResult,
							nullptr,
							SourceRelic);
					}
					if (SynergyGeneration <= 1)
					{
						ApplyOnHitEffects(Candidate);
					}
					if (bFriendlyToPlayers && bChillOnHit)
					{
						if (UDuckAbilitySystemComponent* CandASC = Cast<UDuckAbilitySystemComponent>(
							UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Candidate)))
						{
							CandASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Chilled));
							CandASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.0f * UDuckRelicComponent::GetDurationScale(GetInstigator()), 0.65f);
						}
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
			SourceASC->ApplyDamageToTarget(HitActor, FlatDamage, AttackPowerScale, ElementTag, ProcCoefficient, this, &HitResult, &ProcChain, SourceRelic, bMainAttack);
		}
		ApplyBioLeechAndFriendlyChill(HitActor);
		ApplyOnHitEffects(HitActor);
		MulticastSpawnImpactVfx(ImpactLoc, 65.f, false);
	}
	else
	{
		MulticastSpawnImpactVfx(ImpactLoc, 50.f, false);
	}

	if (ForcedCritHandle.IsValid() && SourceASC)
	{
		SourceASC->RemoveActiveGameplayEffect(ForcedCritHandle);
	}

	// 2. Briar Mirror: the first hit may split the shot, by its proc coefficient (Generation < 2)
	const FDuckProcInfo ThisHit{ProcCoefficient, ProcChain};
	if (HitActor && bFriendlyToPlayers && SplitCount > 0 && SynergyGeneration < 2 && GetWorld())
	{
		const int32 NumSplits = ThisHit.Roll(TEXT("BriarMirror")) ? FMath::Clamp(SplitCount, 1, 4) : 0;
		SplitCount = 0; // Consume immediately so piercing never re-splits on later targets!

		const FVector TravelDir = (MovementComp && !MovementComp->Velocity.IsNearlyZero())
			? MovementComp->Velocity.GetSafeNormal()
			: GetActorForwardVector();
		const float TravelSpeed = (MovementComp && MovementComp->Velocity.Size() > 100.f)
			? MovementComp->Velocity.Size()
			: 2200.f;
		const FRotator BaseRot = TravelDir.Rotation();
		const float HalfSpread = (NumSplits == 2) ? 26.f : (NumSplits == 3 ? 34.f : 42.f);

		UDuckRelicComponent* RelicComp = nullptr;
		if (APawn* InstPawn = Cast<APawn>(InstigatorActor))
		{
			if (ADuckPlayerState* PS = InstPawn->GetPlayerState<ADuckPlayerState>())
			{
				RelicComp = PS->GetRelicComponent();
			}
		}
		else if (ADuckPlayerState* PS = Cast<ADuckPlayerState>(InstigatorActor))
		{
			RelicComp = PS->GetRelicComponent();
		}

		for (int32 i = 0; i < NumSplits; ++i)
		{
			if (RelicComp && !RelicComp->CanSpawnSynergyProjectile())
			{
				break;
			}

			const float T = (NumSplits > 1) ? (static_cast<float>(i) / static_cast<float>(NumSplits - 1)) : 0.5f;
			const float YawOffset = FMath::Lerp(-HalfSpread, HalfSpread, T);
			const FRotator ChildRot = BaseRot + FRotator(0.f, YawOffset, 0.f);

			const FTransform ChildTransform(ChildRot, ImpactLoc + ChildRot.Vector() * 36.f);
			if (ADuckProjectile* Child = GetWorld()->SpawnActorDeferred<ADuckProjectile>(
				ADuckProjectile::StaticClass(), ChildTransform, InstigatorActor, Cast<APawn>(InstigatorActor),
				ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
			{
				Child->AddIgnoredAlreadyHitActor(HitActor);
				Child->ConfigureProjectile(
					InstigatorActor,
					FlatDamage * SplitDamageRatio,
					AttackPowerScale * SplitDamageRatio,
					TravelSpeed * 0.95f,
					ProjectileColor,
					true,
					ElementTag,
					SplitProcCoefficient,
					FMath::Min(RemainingPierces, 1),
					ExplosionRadius * 0.6f,
					nullptr);
				Child->ApplySynergyConfig(
					EDuckProjectileStyle::CrystalShard,
					FMath::Clamp(VisualScale * 0.78f, 0.65f, 1.5f),
					SynergyGeneration + 1,
					FMath::Min(RemainingBounces, 2),
					0,
					HomingTurnRate * 0.85f,
					ChillDuration);
				Child->SlowFraction = SlowFraction;
				Child->ProcChain = ThisHit.Next(TEXT("BriarMirror"), SplitProcCoefficient).Chain;
				Child->SourceRelic = TEXT("BriarMirror");
				Child->FinishSpawning(ChildTransform);
				if (RelicComp)
				{
					RelicComp->RegisterSynergyProjectile(Child);
				}
			}
		}
	}

	// 3. Pierce first, then Ricochet / Bounce when pierces are exhausted
	if (HitActor)
	{
		if (HitActor == FinalTarget.Get())
		{
			Destroy();
			return;
		}
		if (RemainingPierces > 0)
		{
			RemainingPierces--;
			if (SourceRelic.IsNone() && RemainingPierces < RelicPierces) SourceRelic = TEXT("KingfisherBeak");
		}
		else if (bFriendlyToPlayers && RemainingBounces > 0 && MovementComp && GetWorld())
		{
			auto FindNextBounceTarget = [&](bool bAllowRehit) -> AActor*
			{
				AActor* Best = nullptr;
				float BestDistSq = FMath::Square(BounceRange);

				for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
				{
					ADuckBossPylon* Pylon = *It;
					if (!Pylon || !Pylon->IsPylonActive() || Pylon == HitActor) continue;
					if (!bAllowRehit && AlreadyHitActors.Contains(Pylon)) continue;
					const float DistSq = FVector::DistSquared(ImpactLoc, Pylon->GetActorLocation());
					if (DistSq < BestDistSq)
					{
						BestDistSq = DistSq;
						Best = Pylon;
					}
				}
				for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
				{
					ADuckEnemyCharacter* Enemy = *It;
					if (!Enemy || Enemy->IsDead() || Enemy->IsBurrowed() || Enemy == HitActor) continue;
					if (!bAllowRehit && AlreadyHitActors.Contains(Enemy)) continue;
					if (Enemy->GetDuckASC() && Enemy->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable)) continue;
					const float DistSq = FVector::DistSquared(ImpactLoc, Enemy->GetActorLocation());
					if (DistSq < BestDistSq)
					{
						BestDistSq = DistSq;
						Best = Enemy;
					}
				}
				return Best;
			};

			AActor* NextTarget = FindNextBounceTarget(false);
			if (!NextTarget && BounceDamageRamp > 0.f)
			{
				// Glaive-style chakrams can ping-pong back to other foes in small packs
				NextTarget = FindNextBounceTarget(true);
				if (NextTarget)
				{
					AlreadyHitActors.Remove(NextTarget);
				}
			}

			if (NextTarget)
			{
				RemainingBounces--;
				if (BounceDamageRamp > 0.f)
				{
					AttackPowerScale *= (1.f + BounceDamageRamp);
					FlatDamage *= (1.f + BounceDamageRamp);
				}
				const FVector TargetAim = NextTarget->GetActorLocation() + FVector(0.f, 0.f, 45.f);
				const FVector BounceDir = (TargetAim - ImpactLoc).GetSafeNormal();
				const float Speed = FMath::Max(1600.f, MovementComp->Velocity.Size());
				MovementComp->Velocity = BounceDir * Speed;
				SetActorRotation(BounceDir.Rotation());
				HomingTarget = NextTarget;
				if (HomingTurnRate < 6.f)
				{
					HomingTurnRate = 6.f;
				}
				SetLifeSpan(2.2f);

				if (AttackerChar)
				{
					AttackerChar->MulticastSpawnLightningArc(ImpactLoc, TargetAim, ProjectileColor, 14.f, 0.24f);
					AttackerChar->MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_LightningArc.SFX_LightningArc")), ImpactLoc, 0.62f, 1.08f);
				}
				return;
			}

			Destroy();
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
		const bool bOwnSound = VisualStyle == EDuckProjectileStyle::Obsidian || VisualStyle == EDuckProjectileStyle::Rubble || VisualStyle == EDuckProjectileStyle::PrismDart;
		if (!bOwnSound) Caster->PlaySpellImpact(ImpactLocation, bBurst);
	}
	const FLinearColor DisplayColor = ProjectileColor;
	// Stone, glass and flame each break in their own way.
	const TCHAR* Crash = nullptr;
	switch (VisualStyle)
	{
	case EDuckProjectileStyle::Obsidian: Crash = TEXT("/Game/Duck/Audio/SFX_ObsidianShatter.SFX_ObsidianShatter"); break;
	case EDuckProjectileStyle::Rubble: Crash = TEXT("/Game/Duck/Audio/SFX_RubbleHit.SFX_RubbleHit"); break;
	case EDuckProjectileStyle::PrismDart: Crash = TEXT("/Game/Duck/Audio/SFX_PrismHit.SFX_PrismHit"); break;
	default: break;
	}
	if (Crash) UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), Crash, ImpactLocation, bBurst ? .95f : .45f, 1.f, .07f);
	if (VisualStyle == EDuckProjectileStyle::Obsidian)
	{
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), ImpactLocation, FRotator::ZeroRotator, FVector(.9f));
	}
	if (bBurst)
	{
		const TCHAR* BurstPath = TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion");
		if (bFriendlyToPlayers && ElementTag == DuckTags::Damage_Fire)
		{
			BurstPath = TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst");
		}
		else if (bFriendlyToPlayers && ElementTag == DuckTags::Damage_Frost)
		{
			BurstPath = TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst");
		}
		else if (bFriendlyToPlayers && ElementTag == DuckTags::Damage_Lightning)
		{
			BurstPath = TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst");
		}
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			BurstPath,
			ImpactLocation,
			FRotator::ZeroRotator,
			FVector::OneVector,
			DisplayColor,
			TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion"));
		ADuckVfxBurst::SpawnBurst(GetWorld(), ImpactLocation, DisplayColor, 18.f, Radius, 0.32f, EDuckVfxShape::ShockwaveRing);
	}
	else
	{
		ADuckVfxBurst::SpawnColoredNiagaraEffect(
			GetWorld(),
			TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact"),
			ImpactLocation,
			FRotator::ZeroRotator,
			FVector::OneVector,
			DisplayColor);
	}
}
