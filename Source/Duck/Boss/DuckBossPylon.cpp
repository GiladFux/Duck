#include "Boss/DuckBossPylon.h"
#include "Boss/DuckBossCharacter.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Combat/DuckVfxBurst.h"
#include "UI/DuckHUD.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

ADuckBossPylon::ADuckBossPylon()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	PedestalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PedestalMesh"));
	SetRootComponent(PedestalMesh);
	PedestalMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PedestalMesh->SetCollisionObjectType(ECC_Pawn);
	PedestalMesh->SetCollisionResponseToAllChannels(ECR_Block);
	PedestalMesh->SetRelativeScale3D(FVector(1.3f, 1.3f, 0.9f));

	CrystalMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CrystalMesh"));
	CrystalMesh->SetupAttachment(PedestalMesh);
	CrystalMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	CrystalMesh->SetCollisionObjectType(ECC_Pawn);
	CrystalMesh->SetCollisionResponseToAllChannels(ECR_Overlap);
	CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, 190.f));
	CrystalMesh->SetRelativeScale3D(FVector(0.7f, 0.7f, 2.2f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded()) PedestalMesh->SetStaticMesh(CylMesh.Object);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (ConeMesh.Succeeded()) CrystalMesh->SetStaticMesh(ConeMesh.Object);

	AbilitySystemComponent = CreateDefaultSubobject<UDuckAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	AttributeSet = CreateDefaultSubobject<UDuckAttributeSet>(TEXT("AttributeSet"));
}

void ADuckBossPylon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckBossPylon, bIsPylonActive);
	DOREPLIFETIME(ADuckBossPylon, LinkedBoss);
}

UAbilitySystemComponent* ADuckBossPylon::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

void ADuckBossPylon::BeginPlay()
{
	Super::BeginPlay();

	// Swap primitive cylinder+cone to imported Blender SM_BossPylon (preserving multi-material slots)
	if (UStaticMesh* CustomPylon = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_BossPylon.SM_BossPylon")))
	{
		bUsingCustomMesh = true;
		PedestalMesh->SetStaticMesh(CustomPylon);
		PedestalMesh->SetRelativeScale3D(FVector(1.05f));

		if (CrystalMesh)
		{
			// Energy core spire floating above the pylon apex (~323cm) to signal Active vs Shattered state
			CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, 340.f));
			CrystalMesh->SetRelativeScale3D(FVector(0.38f, 0.38f, 1.05f));
		}
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	}

	if (HasAuthority() && AttributeSet)
	{
		AttributeSet->OnOutOfHealth.AddUObject(this, &ADuckBossPylon::HandlePylonOutOfHealth);
		AttributeSet->OnDamageTaken.AddUObject(this, &ADuckBossPylon::HandlePylonDamaged);
	}

	RefreshVisuals();
}

void ADuckBossPylon::ActivatePylon(ADuckBossCharacter* InBoss, float MaxHP)
{
	if (!HasAuthority()) return;

	LinkedBoss = InBoss;
	bIsPylonActive = true;

	if (AttributeSet)
	{
		AttributeSet->InitMaxHealth(MaxHP);
		AttributeSet->InitArmor(0.f);
	}

	if (AbilitySystemComponent)
	{
		// Through the ASC, not InitHealth: only that clears the "already died" flag, without which a re-used pylon ignores all damage
		AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), MaxHP);
		// Counts are set, not added, so repeated (de)activation cannot stack them
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 0);
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Dead, 0);
	}

	RefreshVisuals();
}

void ADuckBossPylon::DeactivatePylon()
{
	if (!HasAuthority()) return;

	bIsPylonActive = false;
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	}
	RefreshVisuals();
}

void ADuckBossPylon::OnRep_PylonState()
{
	RefreshVisuals();
}

void ADuckBossPylon::RefreshVisuals()
{
	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	const FLinearColor CrystalColor = bIsPylonActive
		? FLinearColor(0.25f, 0.95f, 1.0f, 1.f)
		: FLinearColor(0.18f, 0.20f, 0.28f, 1.f);

	if (bUsingCustomMesh)
	{
		// Preserve SM_BossPylon multi-material slots; convey active vs shattered via scale/tilt + hovering energy core
		if (PedestalMesh)
		{
			PedestalMesh->SetRelativeScale3D(bIsPylonActive ? FVector(1.08f) : FVector(0.96f, 0.96f, 0.88f));
		}
		if (CrystalMesh)
		{
			CrystalMesh->SetVisibility(bIsPylonActive);
		}
	}
	else if (BaseMat && PedestalMesh)
	{
		if (UMaterialInstanceDynamic* PedMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			PedMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.16f, 0.18f, 0.24f, 1.f));
			PedMID->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(0.05f, 0.06f, 0.1f, 1.f));
			PedestalMesh->SetMaterial(0, PedMID);
		}
	}

	if (BaseMat && CrystalMesh)
	{
		if (UMaterialInstanceDynamic* CrysMID = UMaterialInstanceDynamic::Create(BaseMat, this))
		{
			CrysMID->SetVectorParameterValue(TEXT("Color"), CrystalColor * (bIsPylonActive ? 3.f : 0.7f));
			CrysMID->SetVectorParameterValue(TEXT("EmissiveColor"), CrystalColor * (bIsPylonActive ? 5.f : 0.15f));
			CrysMID->SetScalarParameterValue(TEXT("PulseSpeed"), bIsPylonActive ? 4.0f : 0.5f);
			CrystalMesh->SetMaterial(0, CrysMID);
		}
	}
}

void ADuckBossPylon::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!bIsPylonActive) return;

	SpinTime += DeltaTime;
	const float BaseCrystalZ = bUsingCustomMesh ? 340.f : 190.f;
	if (CrystalMesh)
	{
		CrystalMesh->AddLocalRotation(FRotator(0.f, 140.f * DeltaTime, 0.f));
		CrystalMesh->SetRelativeLocation(FVector(0.f, 0.f, BaseCrystalZ + FMath::Sin(SpinTime * 4.f) * 20.f));
	}

	// Render periodic visible tether beam from active pylon to the Prism Warden boss!
	BeamTimer += DeltaTime;
	if (BeamTimer >= 0.22f && LinkedBoss.IsValid())
	{
		BeamTimer = 0.f;
		ADuckVfxBurst::SpawnBeam(
			GetWorld(),
			GetActorLocation() + FVector(0.f, 0.f, bUsingCustomMesh ? 330.f : 210.f),
			LinkedBoss->GetActorLocation() + FVector(0.f, 0.f, 140.f),
			FLinearColor(0.22f, 0.95f, 1.0f, 1.f),
			22.f,
			0.24f);
	}
}

float ADuckBossPylon::GetHealthPercent() const
{
	if (AttributeSet && AttributeSet->GetMaxHealth() > 0.f)
	{
		return FMath::Clamp(AttributeSet->GetHealth() / AttributeSet->GetMaxHealth(), 0.f, 1.f);
	}
	return 0.f;
}

void ADuckBossPylon::HandlePylonDamaged(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLoc)
{
	if (UWorld* World = GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (APlayerController* PC = It->Get())
			{
				if (PC->IsLocalController())
				{
					if (ADuckHUD* HUD = Cast<ADuckHUD>(PC->GetHUD()))
					{
						FDuckDamageFeedback FB;
						FB.WorldLocation = GetActorLocation() + FVector(0.f, 0.f, 220.f);
						FB.Amount = Damage;
						FB.bIsCritical = bWasCrit;
						FB.Color = FLinearColor(0.3f, 0.95f, 1.0f, 1.f);
						HUD->AddDamageFeedback(FB);
					}
				}
			}
		}
	}
}

void ADuckBossPylon::HandlePylonOutOfHealth(AActor* Killer, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority() || !bIsPylonActive) return;

	bIsPylonActive = false;
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	}
	RefreshVisuals();

	ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 180.f), FLinearColor(0.3f, 1.f, 1.f, 1.f), 30.f, 360.f, 0.5f, EDuckVfxShape::ShockwaveRing);
	OnPylonDestroyed.Broadcast(this);
}
