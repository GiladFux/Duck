#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "AbilitySystemGlobals.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"

ADuckHazardZone::ADuckHazardZone()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	TelegraphDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TelegraphDisc"));
	SetRootComponent(TelegraphDisc);
	TelegraphDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TelegraphDisc->SetCastShadow(false);

	InnerFillDisc = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InnerFillDisc"));
	InnerFillDisc->SetupAttachment(TelegraphDisc);
	InnerFillDisc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	InnerFillDisc->SetCastShadow(false);
	InnerFillDisc->SetRelativeLocation(FVector(0.f, 0.f, 4.f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylMesh.Succeeded())
	{
		TelegraphDisc->SetStaticMesh(CylMesh.Object);
		InnerFillDisc->SetStaticMesh(CylMesh.Object);
	}

	ElementTag = DuckTags::Damage_Fire;
}

void ADuckHazardZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckHazardZone, Radius);
	DOREPLIFETIME(ADuckHazardZone, TelegraphDuration);
	DOREPLIFETIME(ADuckHazardZone, ActiveDuration);
	DOREPLIFETIME(ADuckHazardZone, ZoneColor);
}

void ADuckHazardZone::ConfigureHazard(
	AActor* InInstigator,
	float InRadius,
	float InTelegraphDuration,
	float InActiveDuration,
	float InDamage,
	bool bInDamagesPlayers,
	bool bInDamagesEnemies,
	FLinearColor InColor,
	FGameplayTag InElementTag,
	bool bInChill)
{
	SetInstigator(Cast<APawn>(InInstigator));
	SetOwner(InInstigator);
	Radius = InRadius;
	TelegraphDuration = InTelegraphDuration;
	ActiveDuration = InActiveDuration;
	DamageAmount = InDamage;
	bDamagesPlayers = bInDamagesPlayers;
	bDamagesEnemies = bInDamagesEnemies;
	ZoneColor = InColor;
	ElementTag = InElementTag.IsValid() ? InElementTag : DuckTags::Damage_Fire;
	bApplyChillSlow = bInChill;
}

void ADuckHazardZone::BeginPlay()
{
	Super::BeginPlay();

	const float BaseScale = Radius / 50.f;
	TelegraphDisc->SetWorldScale3D(FVector(BaseScale, BaseScale, 0.04f));
	InnerFillDisc->SetRelativeScale3D(FVector(0.05f, 0.05f, 1.1f));

	UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	if (!BaseMat)
	{
		BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	if (BaseMat)
	{
		OuterMID = UMaterialInstanceDynamic::Create(BaseMat, this);
		InnerMID = UMaterialInstanceDynamic::Create(BaseMat, this);
		if (OuterMID)
		{
			OuterMID->SetVectorParameterValue(TEXT("Color"), ZoneColor * 0.6f);
			OuterMID->SetVectorParameterValue(TEXT("BaseColor"), ZoneColor * 0.5f);
			OuterMID->SetVectorParameterValue(TEXT("EmissiveColor"), ZoneColor * 1.4f);
			TelegraphDisc->SetMaterial(0, OuterMID);
		}
		if (InnerMID)
		{
			InnerMID->SetVectorParameterValue(TEXT("Color"), ZoneColor * 2.5f);
			InnerMID->SetVectorParameterValue(TEXT("BaseColor"), ZoneColor);
			InnerMID->SetVectorParameterValue(TEXT("EmissiveColor"), ZoneColor * 4.5f);
			InnerFillDisc->SetMaterial(0, InnerMID);
		}
	}
}

void ADuckHazardZone::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	Elapsed += DeltaTime;

	if (!bHasDetonated)
	{
		const float Alpha = TelegraphDuration > 0.f ? FMath::Clamp(Elapsed / TelegraphDuration, 0.f, 1.f) : 1.f;
		InnerFillDisc->SetRelativeScale3D(FVector(FMath::Lerp(0.08f, 1.0f, Alpha), FMath::Lerp(0.08f, 1.0f, Alpha), 1.2f));

		if (Elapsed >= TelegraphDuration)
		{
			bHasDetonated = true;
			if (HasAuthority())
			{
				TriggerImpactDamage(DamageAmount);
				MulticastDetonateVfx();
				if (ActiveDuration <= 0.05f)
				{
					Destroy();
				}
			}
		}
	}
	else if (HasAuthority())
	{
		TickDamageTimer += DeltaTime;
		if (TickDamageTimer >= 0.5f)
		{
			TickDamageTimer = 0.f;
			TriggerImpactDamage(DamageAmount * 0.45f);
		}

		if (Elapsed >= TelegraphDuration + ActiveDuration)
		{
			Destroy();
		}
	}
}

void ADuckHazardZone::TriggerImpactDamage(float Amount)
{
	TArray<FOverlapResult> Overlaps;
	FCollisionQueryParams Params;
	Params.AddIgnoredActor(this);

	if (!GetWorld()->OverlapMultiByChannel(
		Overlaps,
		GetActorLocation(),
		FQuat::Identity,
		ECC_Pawn,
		FCollisionShape::MakeSphere(Radius),
		Params))
	{
		return;
	}

	UDuckAbilitySystemComponent* SourceASC = Cast<UDuckAbilitySystemComponent>(
		UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner()));

	TSet<AActor*> HitSet;
	for (const FOverlapResult& Res : Overlaps)
	{
		AActor* Actor = Res.GetActor();
		if (!Actor || HitSet.Contains(Actor)) continue;

		const bool bIsPlayer = Actor->IsA<ADuckPlayerCharacter>();
		const bool bIsEnemy = Actor->IsA<ADuckEnemyCharacter>();
		if ((bIsPlayer && !bDamagesPlayers) || (bIsEnemy && !bDamagesEnemies) || (!bIsPlayer && !bIsEnemy))
		{
			continue;
		}

		HitSet.Add(Actor);

		UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(
			UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Actor));

		if (SourceASC)
		{
			SourceASC->ApplyDamageToTarget(Actor, Amount, 0.f, ElementTag, 0.25f, this, nullptr);
		}
		else if (TargetASC)
		{
			// Environmental hazard (e.g. Meteor Storm / Lightning Tempest) self-applies damage through GAS
			TargetASC->ApplyDamageToTarget(Actor, Amount, 0.f, ElementTag, 0.f, this, nullptr);
		}

		if (bApplyChillSlow && TargetASC)
		{
			TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.5f, 0.55f);
		}
	}
}

void ADuckHazardZone::MulticastDetonateVfx_Implementation()
{
	ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 20.f), ZoneColor, 20.f, Radius * 1.1f, 0.4f, EDuckVfxShape::ShockwaveRing);
	ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 20.f), ZoneColor, Radius * 0.3f, 10.f, 0.45f, EDuckVfxShape::PillarBeam);
}
