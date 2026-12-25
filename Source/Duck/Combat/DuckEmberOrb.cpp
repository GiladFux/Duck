#include "Combat/DuckEmberOrb.h"
#include "AbilitySystemGlobals.h"
#include "Boss/DuckBossPylon.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ADuckEmberOrb::ADuckEmberOrb()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;

	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	auto AddSphere = [this](const TCHAR* Name)
	{
		auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetStaticMesh(Sphere.Object);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCastShadow(false);
		return Mesh;
	};
	Shell = AddSphere(TEXT("Shell"));
	Core = AddSphere(TEXT("Core"));
	Core->SetRelativeLocation(FVector(0.f, 0.f, 90.f));
	Glow = CreateDefaultSubobject<UPointLightComponent>(TEXT("Glow"));
	Glow->SetupAttachment(Core);
	Glow->SetCastShadows(false);
	Glow->SetIntensity(0.f);
}

void ADuckEmberOrb::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckEmberOrb, Radius);
	DOREPLIFETIME(ADuckEmberOrb, Duration);
	DOREPLIFETIME(ADuckEmberOrb, Color);
}

void ADuckEmberOrb::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;

	if (auto* Fire = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/VFX/M_EmberOrb.M_EmberOrb")))
	{
		Shell->SetMaterial(0, UMaterialInstanceDynamic::Create(Fire, this));
		Core->SetMaterial(0, UMaterialInstanceDynamic::Create(Fire, this));
	}
	else
	{
		// Without its shader the shell would be a solid ball that hides the fight.
		Shell->SetVisibility(false);
		Core->SetVisibility(false);
	}
	Glow->SetLightColor(Color);
	Glow->SetAttenuationRadius(Radius * 1.15f);
	UpdateVisuals();
	ADuckVfxBurst::SpawnColoredNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst"),
		GetActorLocation(), FRotator::ZeroRotator, FVector(1.4f), Color);
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_FireBurst.SFX_FireBurst"), GetActorLocation(), 0.6f, 0.8f);
}

void ADuckEmberOrb::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Elapsed += DeltaTime;
	if (GetNetMode() != NM_DedicatedServer) UpdateVisuals();
	if (!HasAuthority()) return;

	const float Now = FMath::Min(Elapsed, Duration);
	while (BurnedUntil + BurnInterval <= Now + UE_KINDA_SMALL_NUMBER)
	{
		BurnedUntil += BurnInterval;
		Burn(BurnInterval);
	}
	if (Elapsed >= Duration)
	{
		// Pay out the last partial interval, so every bit of extra duration counts.
		if (Duration - BurnedUntil > 0.01f) Burn(Duration - BurnedUntil);
		Destroy();
	}
}

void ADuckEmberOrb::Burn(float Seconds)
{
	auto* Source = Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetInstigator()));
	if (!Source) return;

	// A kill can spawn another orb, so pick the victims before dealing damage.
	const FVector Center = GetActorLocation();
	TArray<AActor*> Victims;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead() && FVector::DistSquared(Center, It->GetActorLocation()) <= FMath::Square(Radius)) Victims.Add(*It);
	}
	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		if (It->IsPylonActive() && FVector::DistSquared(Center, It->GetActorLocation()) <= FMath::Square(Radius)) Victims.Add(*It);
	}
	for (AActor* Victim : Victims)
	{
		if (IsValid(Victim)) Source->ApplyDamageToTarget(Victim, 0.f, DamagePerSecond * Seconds, DuckTags::Damage_Fire, Proc.Coefficient, this, nullptr, &Proc.Chain);
	}
}

void ADuckEmberOrb::UpdateVisuals()
{
	const float Open = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Elapsed / 0.28f, 0.f, 1.f), 3.f);
	const float Fade = FMath::Clamp((Duration - Elapsed) / 0.35f, 0.f, 1.f);

	// Overlapping orbs share their brightness so a chain of kills does not white out the fight.
	int32 Overlapping = 1;
	for (TActorIterator<ADuckEmberOrb> It(GetWorld()); It; ++It)
	{
		if (*It != this && FVector::DistSquared(It->GetActorLocation(), GetActorLocation()) < FMath::Square(Radius)) ++Overlapping;
	}
	const float Strength = Open * Fade / FMath::Sqrt(static_cast<float>(Overlapping));

	const float Pulse = 1.f + 0.08f * FMath::Sin(Elapsed * 11.f);
	Shell->SetRelativeScale3D(FVector(FMath::Max(0.01f, Radius * Open / 50.f)));
	Core->SetRelativeScale3D(FVector(FMath::Max(0.01f, 0.8f * Pulse * Open * Fade)));
	Glow->SetIntensity(9000.f * Strength * Pulse);
	for (UStaticMeshComponent* Mesh : {Shell.Get(), Core.Get()})
	{
		if (auto* Fire = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)))
		{
			Fire->SetVectorParameterValue(TEXT("Color"), Color);
			Fire->SetScalarParameterValue(TEXT("Strength"), Mesh == Core ? Fade : Strength);
			Fire->SetScalarParameterValue(TEXT("Core"), Mesh == Core ? 1.f : 0.f);
		}
	}
}
