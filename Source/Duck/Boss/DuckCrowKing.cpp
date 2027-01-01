#include "Boss/DuckCrowKing.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"
#include "EngineUtils.h"

namespace DuckCrow
{
	constexpr float CutReach = 470.f, CutAngle = 78.f;
	constexpr float ChopLength = 660.f, ChopWidth = 130.f;
	constexpr float DartSpeed = 3800.f, DartWidth = 62.f;
	constexpr float GatherTime = .35f;		// Until he is a heap of crows
	constexpr float TravelTime = .5f;		// From there until he steps out. The feather is lit for both.
	constexpr float RoadReach = 950.f;		// A feather this close to a hero is a way to them
	constexpr float SwoopWindup = .75f, SwoopTime = .7f, SwoopWidth = 130.f;
	constexpr float FlyHeight = 560.f;
	constexpr float RowDelay = 1.1f, RowSpeed = 1500.f, RowAhead = 1500.f, RowLength = 3100.f;
	constexpr float TossTime = .5f, CrownTime = .75f;
	constexpr float CrossTime = .36f, CrossWidth = 120.f;
	constexpr double CircleRadius = 880.;
	const FLinearColor Gold(1.f, .68f, .16f);
	const FLinearColor Violet(.62f, .16f, 1.f);

	UStaticMesh* LoadPart(const TCHAR* Name) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/SM_Crow_%s.SM_Crow_%s"), Name, Name)); }
}


// ---------------------------------------------------------------- What flies

ADuckCrowSwarm::ADuckCrowSwarm()
{
	using namespace DuckCrow;
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	auto Add = [this](const TCHAR* Name)
	{
		auto* Mesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
		Mesh->SetupAttachment(RootComponent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCastShadow(false);
		return Mesh;
	};
	Bodies = Add(TEXT("Bodies"));
	Wings = Add(TEXT("Wings"));
}

void ADuckCrowSwarm::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckCrowSwarm, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSwarm, StartTime, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSwarm, Goals, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSwarm, Speed, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSwarm, Delay, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSwarm, Shift, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSwarm, bGolden, COND_InitialOnly);
}

ADuckCrowSwarm* ADuckCrowSwarm::Begin(ADuckCrowKing& King, EDuckCrowSwarm InKind, const FVector& From, const TArray<FVector>& InGoals, float InSpeed, float InDelay, float InShift)
{
	const FTransform Place(From);
	auto* Swarm = King.GetWorld()->SpawnActorDeferred<ADuckCrowSwarm>(StaticClass(), Place, &King, &King, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Swarm->Kind = InKind;
	Swarm->StartTime = King.GetWorld()->GetTimeSeconds();
	double Longest = 0.;
	for (const FVector& Goal : InGoals)
	{
		Swarm->Goals.Add(Goal);
		Longest = FMath::Max(Longest, FVector::Dist(From, Goal));
	}
	Swarm->Speed = InSpeed;
	Swarm->Delay = InDelay;
	Swarm->Shift = InShift;
	Swarm->bGolden = King.BossPhase >= 4;
	Swarm->SetLifeSpan(InDelay + float(Longest) / InSpeed + (InKind == EDuckCrowSwarm::Darts ? .05f : .35f));
	Swarm->FinishSpawning(Place);
	return Swarm;
}

float ADuckCrowSwarm::GetAge() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return FMath::Max(0.f, float((State && !HasAuthority() ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - StartTime));
}

void ADuckCrowSwarm::BeginPlay()
{
	using namespace DuckCrow;
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	Bodies->SetStaticMesh(LoadPart(Kind == EDuckCrowSwarm::Darts ? TEXT("Dart") : Kind == EDuckCrowSwarm::Crown ? TEXT("Crown") : TEXT("Bird")));
	if (bGolden) for (int32 Slot = 0; Slot < Bodies->GetNumMaterials(); ++Slot)
		Bodies->SetMaterial(Slot, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/Instances/MI_CrowDawn.MI_CrowDawn")));
	if (Kind == EDuckCrowSwarm::Stream || Kind == EDuckCrowSwarm::Row) Wings->SetStaticMesh(LoadPart(TEXT("BirdWing")));
	Draw();
}

void ADuckCrowSwarm::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GetNetMode() != NM_DedicatedServer) Draw();
}

FVector ADuckCrowSwarm::GetPlace(int32 Index, float Age) const
{
	const FVector Goal(Goals[Index]);
	return FMath::Lerp(GetActorLocation(), Goal, FMath::Clamp(double(Age) * Speed / FMath::Max(1., FVector::Dist(GetActorLocation(), Goal)), 0., 1.));
}

bool ADuckCrowSwarm::Touches(const ADuckPlayerCharacter& Player, float DeltaTime)
{
	if (Kind == EDuckCrowSwarm::Stream || Kind == EDuckCrowSwarm::Crown || Touched.Contains(&Player)) return false;
	const float Age = GetAge();
	if (Kind == EDuckCrowSwarm::Row)
	{
		const FVector Ahead = (FVector(Goals[0]) - GetActorLocation()).GetSafeNormal2D();
		const FVector To = Player.GetCharacterMovement()->GetActorFeetLocation() - GetActorLocation();
		const double Along = FVector::DotProduct(To, Ahead), Front = (Age - Delay) * Speed;
		if (Front <= 0. || Along > Front + 40. || Along < Front - DeltaTime * Speed - 40. || To.Z > 260.) return false;
		// Passed once, whether it hit or not
		Touched.Add(&Player);
		const double Off = FVector::DotProduct(To, FVector(-Ahead.Y, Ahead.X, 0.));
		for (int32 I = 0; I < RowBlocks; ++I) if (FMath::Abs(Off - RowBlock(I, Shift)) < RowHalf)
		{
			// Whoever stands behind a wall lets them pass.
			const FVector Body = Player.GetActorLocation();
			return !GetWorld()->LineTraceTestByObjectType(Body - Ahead * 350., Body, FCollisionObjectQueryParams(ECC_WorldStatic));
		}
		return false;
	}
	for (int32 I = 0; I < Goals.Num(); ++I)
	{
		const FVector Before = GetPlace(I, Age - DeltaTime), Here = GetPlace(I, Age);
		if (Before.Equals(Here) || !Player.IsBodyTouchedBy(Before, Here, 34.f)) continue;
		Touched.Add(&Player);
		return true;
	}
	return false;
}

void ADuckCrowSwarm::AddBird(TArray<FTransform>& Birds, TArray<FTransform>& Feathers, const FTransform& Bird, float Beat)
{
	Birds.Add(Bird);
	Feathers.Add(FTransform(FQuat(FVector::ForwardVector, Beat), FVector(0., 0., 4.)) * Bird);
	Feathers.Add(FTransform(FQuat(FVector::ForwardVector, UE_PI - Beat), FVector(0., 0., 4.)) * Bird);
}

void ADuckCrowSwarm::Draw()
{
	const float Age = GetAge();
	TArray<FTransform> Birds, Feathers;
	if (Kind == EDuckCrowSwarm::Darts)
	{
		for (int32 I = 0; I < Goals.Num(); ++I)
			Birds.Add(FTransform(FRotator((FVector(Goals[I]) - GetActorLocation()).Rotation()).Quaternion() * FQuat(FVector::ForwardVector, Age * 14.f), GetPlace(I, Age), FVector(1.5)));
	}
	else if (Goals.IsEmpty()) return;
	else if (Kind == EDuckCrowSwarm::Crown)
	{
		const double X = FMath::Clamp(Age * Speed / FMath::Max(1., FVector::Dist(GetActorLocation(), FVector(Goals[0]))), 0., 1.);
		Birds.Add(FTransform(FRotator(Age * 620.f, Age * 300.f, 0.f), GetPlace(0, Age) + FVector(0., 0., 4. * X * (1. - X) * 420.), FVector(2.9)));
	}
	else if (Kind == EDuckCrowSwarm::Row)
	{
		const FVector From = GetActorLocation(), Ahead = (FVector(Goals[0]) - From).GetSafeNormal2D(), Side(-Ahead.Y, Ahead.X, 0.);
		const double Long = FVector::Dist2D(From, FVector(Goals[0]));
		const double Gone = FMath::Max(0.f, Age - Delay) * Speed;
		const float Come = FMath::Clamp(Age / FMath::Max(.1f, Delay * .6f), 0.f, 1.f), Leave = FMath::Clamp(1.f - float(Gone - Long) / (Speed * .3f), .01f, 1.f);
		for (int32 I = 0; I < RowBlocks * 12; ++I)
		{
			const float A = FMath::Frac(I * .618034f), B = FMath::Frac(I * .754878f + .31f);
			const double Off = RowBlock(I / 12, Shift) + (I % 6 - 2.5) * 110. + 24. * (A - .5);
			// They drop from the sky while they gather, and hang there until all are ready.
			const FVector Place = From + Ahead * (Gone - 110. * A) + Side * Off + FVector(0., 0., (I % 12 < 6 ? 70. : 175.) + 30. * FMath::Sin(Age * 7.f + I) + 900. * FMath::Square(1.f - Come));
			const FQuat Turn = FRotator(Gone > 0. ? -6.f : 14.f, float(Ahead.Rotation().Yaw) + 14.f * (B - .5f), 0.f).Quaternion();
			AddBird(Birds, Feathers, FTransform(Turn, Place, FVector(Leave * FMath::Max(.01f, Come) * (1.25f + .35f * B))), .75f * FMath::Sin(Age * 26.f + I * 2.1f));
		}
	}
	else
	{
		// They burst apart, and come together again at the feather.
		const FVector From = GetActorLocation(), To(Goals[0]);
		const float Whole = FMath::Max(.1f, float(FVector::Dist(From, To)) / Speed);
		const FVector Ahead = (To - From).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
		for (int32 I = 0; I < 18; ++I)
		{
			const float A = FMath::Frac(I * .618034f), B = FMath::Frac(I * .754878f + .31f), C = FMath::Frac(I * .56984f + .63f);
			const float X = FMath::Clamp(Age / Whole * (1.1f + .3f * C) - .12f * B, 0.f, 1.25f);
			const float Wide = FMath::Sin(FMath::Min(1.f, X) * PI);
			const FVector Side = FRotator(0., A * 360., 0.).Vector() * (40. + 190. * B) * (.35 + Wide) + FVector(0., 0., (-90. + 210. * C) + 120. * Wide * B);
			const float Size = FMath::Clamp(FMath::Min(Age / .08f, (1.25f - X) / .25f), .01f, 1.f) * (.8f + .5f * C);
			const FQuat Turn = FRotator(18.f * (C - .5f), float(Ahead.Rotation().Yaw) + 60.f * (A - .5f) * (1.f - X), 24.f * (B - .5f)).Quaternion();
			const FTransform Bird(Turn, FMath::Lerp(From, To, double(X)) + Side, FVector(Size));
			AddBird(Birds, Feathers, Bird, .8f * FMath::Sin(Age * 34.f + I * 2.1f));
		}
	}
	auto Put = [](UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Places)
	{
		if (Mesh->GetInstanceCount() != Places.Num())
		{
			Mesh->ClearInstances();
			Mesh->AddInstances(Places, false, true);
		}
		else if (!Places.IsEmpty()) Mesh->BatchUpdateInstancesTransforms(0, Places, true, true, true);
	};
	Put(Bodies, Birds);
	Put(Wings, Feathers);
}

// ---------------------------------------------------------------- A feather in the floor

ADuckCrowRoad::ADuckCrowRoad()
{
	// Nothing may push, stun or carry it off.
	bIsBoss = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	GetCapsuleComponent()->InitCapsuleSize(40.f, HalfHeight);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	GetCapsuleComponent()->CanCharacterStepUpOn = ECB_No;
	Feather = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Feather"));
	Feather->SetupAttachment(GetCapsuleComponent());
	Feather->SetRelativeLocation(FVector(0., 0., -HalfHeight));
	Feather->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADuckCrowRoad::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckCrowRoad, CallSeconds);
	DOREPLIFETIME(ADuckCrowRoad, Called);
	DOREPLIFETIME(ADuckCrowRoad, Hits);
}

ADuckCrowRoad* ADuckCrowRoad::Plant(ADuckCrowKing& King, const FVector& Floor, float Yaw)
{
	const FTransform Place(FRotator(0.f, Yaw, 0.f), Floor + FVector(0., 0., HalfHeight));
	auto* Road = King.GetWorld()->SpawnActorDeferred<ADuckCrowRoad>(StaticClass(), Place, &King, &King, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Road->DisplayTitle = TEXT("Crow Feather");
	// It counts hits, not damage. As much health as he has keeps relics that take a share of it in proportion.
	Road->AttributeSet->InitMaxHealth(King.AttributeSet->GetMaxHealth());
	Road->AttributeSet->InitHealth(King.AttributeSet->GetMaxHealth());
	Road->FinishSpawning(Place);
	return Road;
}

void ADuckCrowRoad::BeginPlay()
{
	using namespace DuckCrow;
	Super::BeginPlay();
	StylizedRigRoot->SetHiddenInGame(true, true);
	GetCharacterMovement()->DisableMovement();
	Feather->SetStaticMesh(LoadPart(TEXT("Road")));
	for (int32 Slot = 0; Slot < Feather->GetNumMaterials(); ++Slot)
	{
		UMaterialInstanceDynamic* Skin = Feather->CreateDynamicMaterialInstance(Slot);
		float Light = 0.f;
		if (!Skin) continue;
		Skin->GetScalarParameterValue(TEXT("EmissiveIntensity"), Light);
		Skins.Add(Skin);
		Lights.Add(Light);
	}
}

void ADuckCrowRoad::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	CallAge += DeltaTime;
	Flash = FMath::Max(0.f, Flash - DeltaTime / .16f);
	if (HasAuthority() && IsStanding())
	{
		const auto* King = Cast<ADuckCrowKing>(GetOwner());
		if (!King || King->IsDead()) { Break(); return; }
	}
	if (GetNetMode() == NM_DedicatedServer) return;

	// It quivers where it struck, leans further with each hit, and blazes while he is on his way.
	const float Shiver = 9.f * FMath::Exp(-5.f * Age) * FMath::Sin(Age * 52.f);
	const bool bLit = CallAge < CallSeconds;
	const float Heat = bLit ? .45f + .55f * CallAge / FMath::Max(.1f, CallSeconds) : 0.f;
	Feather->SetRelativeRotation(FRotator(-7.f - 6.f * Hits + Shiver + 7.f * Flash, 0.f, 5.f * Hits + (bLit ? 2.5f * FMath::Sin(Age * 60.f) : 0.f)));
	Feather->SetRelativeScale3D(FVector(1.f + .5f * Heat, 1.f + .18f * Heat, 1.f));
	for (int32 I = 0; I < Skins.Num(); ++I)
	{
		Skins[I]->SetScalarParameterValue(TEXT("HitFlash"), FMath::Max(Flash * .5f, Heat * .3f));
		Skins[I]->SetScalarParameterValue(TEXT("EmissiveIntensity"), Lights[I] * (.5f + 3.5f * Heat));
	}
}

void ADuckCrowRoad::Call(float Seconds)
{
	using namespace DuckCrow;
	CallSeconds = Seconds;
	++Called;
	CallAge = 0.f;
	ForceNetUpdate();
	MulticastSpawnVfx(GetFloor() + FVector(0., 0., 10.), Violet, 30.f, 190.f, .3f, EDuckVfxShape::ShockwaveRing);
}

void ADuckCrowRoad::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	const double Now = GetWorld()->GetTimeSeconds();
	// One blow with several parts is one hit.
	if (!HasAuthority() || !IsStanding() || Now - LastHit < .08) return;
	LastHit = Now;
	++Hits;
	OnRep_Hits();
	if (Hits >= HitsToBreak) { Break(); return; }
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth());
	ForceNetUpdate();
}

void ADuckCrowRoad::Break()
{
	using namespace DuckCrow;
	if (!HasAuthority() || !IsStanding()) return;
	MulticastSpawnVfx(GetActorLocation(), Violet, 40.f, 230.f, .35f, EDuckVfxShape::SphereBurst);
	MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ObsidianShatter.SFX_ObsidianShatter"), GetActorLocation(), .7f, 1.25f);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetLifeSpan(.6f);		// Long enough for guests to hear of it
	ForceNetUpdate();
}

// ---------------------------------------------------------------- His second self

ADuckCrowShade::ADuckCrowShade()
{
	bIsBoss = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	GetCapsuleComponent()->InitCapsuleSize(UDuckCrowBody::Radius, UDuckCrowBody::HalfHeight);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	GetCapsuleComponent()->CanCharacterStepUpOn = ECB_No;
	Body = CreateDefaultSubobject<UDuckCrowBody>(TEXT("ShadeBody"));
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetRelativeLocation(FVector(0., 0., -UDuckCrowBody::HalfHeight));
}

ADuckCrowShade* ADuckCrowShade::Tear(ADuckCrowKing& King, const FVector& Floor)
{
	const FTransform Place(King.GetActorRotation(), Floor + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.));
	auto* Shade = King.GetWorld()->SpawnActorDeferred<ADuckCrowShade>(StaticClass(), Place, &King, &King, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Shade->DisplayTitle = King.DisplayTitle;
	// As much as he has, for relics that take a share. It is filled up after each hit.
	Shade->AttributeSet->InitMaxHealth(King.AttributeSet->GetMaxHealth());
	Shade->AttributeSet->InitHealth(King.AttributeSet->GetMaxHealth());
	Shade->FinishSpawning(Place);
	Shade->Body->SetStage(3 | UDuckCrowBody::Bare);
	Shade->AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 3600.f, 1.f);
	return Shade;
}

void ADuckCrowShade::BeginPlay()
{
	Super::BeginPlay();
	StylizedRigRoot->SetHiddenInGame(true, true);
	GetCharacterMovement()->SetMovementMode(MOVE_None);
}

void ADuckCrowShade::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!HasAuthority() || IsActorBeingDestroyed()) return;
	const auto* King = Cast<ADuckCrowKing>(GetOwner());
	if (!King || King->IsDead()) Destroy();
}

void ADuckCrowShade::SetCrowned(bool bNow)
{
	if (bCrowned == bNow) return;
	bCrowned = bNow;
	Body->SetStage(bNow ? 3 : 3 | UDuckCrowBody::Bare);
	if (bNow) AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
	else AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 3600.f, 1.f);
}

void ADuckCrowShade::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	if (!HasAuthority()) return;
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), AttributeSet->GetMaxHealth());
	if (auto* King = Cast<ADuckCrowKing>(GetOwner()); King && bCrowned) King->TakeForShade(InstigatorActor, Damage, bWasCrit, HitLocation);
}

// ---------------------------------------------------------------- The light of the egg

ADuckCrowSpark::ADuckCrowSpark()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Core = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Core"));
	Core->SetupAttachment(RootComponent);
	Core->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Core->SetCastShadow(false);
	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Core);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(30.f);
	Light->SetAttenuationRadius(650.f);
	Light->SetLightColor(DuckCrow::Gold);
	Light->SetCastShadows(false);
}

void ADuckCrowSpark::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckCrowSpark, Carrier);
	DOREPLIFETIME_CONDITION(ADuckCrowSpark, From, COND_InitialOnly);
}

ADuckCrowSpark* ADuckCrowSpark::Shake(ADuckCrowKing& King, const FVector& Floor)
{
	const FTransform Place(Floor);
	auto* Spark = King.GetWorld()->SpawnActorDeferred<ADuckCrowSpark>(StaticClass(), Place, &King, &King, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Spark->From = King.GetActorLocation() + FVector(0., 0., 60.);
	Spark->FinishSpawning(Place);
	return Spark;
}

void ADuckCrowSpark::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	if (Carrier) CarryAge += DeltaTime;
	if (HasAuthority())
	{
		const auto* King = Cast<ADuckCrowKing>(GetOwner());
		const auto* Holder = Cast<ADuckPlayerCharacter>(Carrier);
		// Gone with him, with whoever carries it, or after a while
		if (!King || King->IsDead() || (Carrier && (!Holder || Holder->IsDead())) || (Carrier ? CarryAge > CarrySeconds : Age > LieSeconds)) { Destroy(); return; }
		if (!Carrier && Age > .55f) for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			const FVector To = It->GetCharacterMovement()->GetActorFeetLocation() - GetActorLocation();
			if (It->IsDead() || To.Size2D() > 150. || FMath::Abs(To.Z) > 220.) continue;
			// One for each hero, so that a party shares them
			const bool bHas = King->GetSparks().ContainsByPredicate([Player = *It](const ADuckCrowSpark* Other) { return Other->Carrier == Player; });
			if (bHas) continue;
			Carrier = *It;
			It->MulticastSpawnVfx(It->GetActorLocation(), DuckCrow::Gold, 40.f, 260.f, .35f, EDuckVfxShape::SphereBurst);
			It->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ObsidianShatter.SFX_ObsidianShatter"), It->GetActorLocation(), .8f, 1.9f);
			ForceNetUpdate();
			break;
		}
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!Core->GetStaticMesh()) Core->SetStaticMesh(DuckCrow::LoadPart(TEXT("Spark")));
	FVector Place;
	if (Carrier) Place = Carrier->GetActorLocation() + FRotator(0., Age * 260., 0.).Vector() * 62. + FVector(0., 0., 75. + 12. * FMath::Sin(Age * 5.f));
	else
	{
		const double X = FMath::Min(1., double(Age) / .55);
		Place = FMath::Lerp(FVector(From), GetActorLocation() + FVector(0., 0., 75. + 12. * FMath::Sin(Age * 3.f)), X) + FVector(0., 0., 4. * X * (1. - X) * 210.);
	}
	const float Left = (Carrier ? CarrySeconds - CarryAge : LieSeconds - Age);
	// It flickers before it goes out.
	const float Size = (Carrier ? .8f : 1.35f) * (Left < 2.5f ? .65f + .35f * FMath::Sin(Left * 18.f) : 1.f + .1f * FMath::Sin(Age * 6.f));
	Core->SetWorldLocationAndRotation(Place, FRotator(0.f, Age * 140.f, 0.f));
	Core->SetWorldScale3D(FVector(Size));
}

ADuckCrowDawn::ADuckCrowDawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADuckCrowDawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckCrowDawn, Lit);
	DOREPLIFETIME(ADuckCrowDawn, King);
}

void ADuckCrowDawn::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	const bool bOver = !King || King->IsDead();
	if (HasAuthority() && bOver) { Destroy(); return; }
	if (GetNetMode() == NM_DedicatedServer) return;
	for (int32 I = Rays.Num(); I < MostRays; ++I)
	{
		auto* Ray = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Ray->SetStaticMesh(DuckCrow::LoadPart(TEXT("Ray")));
		Ray->SetMobility(EComponentMobility::Movable);
		Ray->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Ray->SetCastShadow(false);
		Ray->SetupAttachment(RootComponent);
		Ray->RegisterComponent();
		Rays.Add(Ray);
	}
	// From the corners of the cage into his back. They thin out over the heads of the heroes and never hurt.
	const FVector Cage = GetActorLocation();
	for (int32 I = 0; I < MostRays; ++I)
	{
		Thick[I] = FMath::FInterpTo(Thick[I], !bOver && I < Lit ? 1.f : 0.f, DeltaTime, 5.f);
		Rays[I]->SetVisibility(Thick[I] > .02f && King && !King->IsBurrowed());
		if (!Rays[I]->IsVisible()) continue;
		const double Side = I % 2 ? 1. : -1., Up = I < 2 ? 1. : -1.;
		const FVector From = Cage + FVector(0., 170. * Side, 150. * Up);
		const FVector To = King->GetActorLocation() - King->GetActorForwardVector() * 45. + King->GetActorRightVector() * 55. * Side + FVector(0., 0., 60. + 40. * Up);
		const float Wide = Thick[I] * (.75f + .2f * FMath::Sin(Age * 9.f + I * 1.7f));
		Rays[I]->SetWorldTransform(FTransform((To - From).Rotation(), From, FVector(FVector::Dist(From, To) / 100., Wide, Wide)));
	}
}

// ---------------------------------------------------------------- Malcor

ADuckCrowKing::ADuckCrowKing()
{
	Form = EDuckBossForm::Malcor;
	MakeBody<UDuckCrowBody>(UDuckCrowBody::Radius, UDuckCrowBody::HalfHeight);
}

void ADuckCrowKing::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckCrowKing, Crowned);
}

UDuckCrowBody* ADuckCrowKing::GetCrow() const { return Cast<UDuckCrowBody>(Body); }

TConstArrayView<float> ADuckCrowKing::PhaseStarts() const
{
	static constexpr float Starts[] = {.70f, .45f, .18f};
	return Starts;
}

bool ADuckCrowKing::ForceRoad(const FVector& Floor)
{
	ResetMove(.1f);
	Roads.Add(ADuckCrowRoad::Plant(*this, Floor, 0.f));
	TGuardValue<bool> Keep(bKeepRoads, true);
	return ForceAttack(int32(ECrowAttack::Road));
}

TArray<ADuckCrowRoad*> ADuckCrowKing::GetRoads() const
{
	TArray<ADuckCrowRoad*> Standing;
	for (const auto& Road : Roads) if (Road.IsValid() && Road->IsStanding()) Standing.Add(Road.Get());
	return Standing;
}

ADuckCrowRoad* ADuckCrowKing::FindRoad(const ADuckPlayerCharacter& Target) const
{
	using namespace DuckCrow;
	ADuckCrowRoad* Best = nullptr;
	double Least = RoadReach;
	for (ADuckCrowRoad* Road : GetRoads())
	{
		const double Distance = FVector::Dist2D(Road->GetActorLocation(), Target.GetActorLocation());
		// Walking would be quicker than a road he already stands at.
		if (Distance > Least || FVector::Dist2D(Road->GetActorLocation(), GetActorLocation()) < 450.) continue;
		Least = Distance;
		Best = Road;
	}
	return Best;
}

int32 ADuckCrowKing::PickAttack(ADuckPlayerCharacter& Target, double Distance)
{
	if (Opening != ECrowAttack::None)
	{
		const ECrowAttack First = Opening;
		Opening = ECrowAttack::None;
		return int32(First);
	}
	if (BossPhase == 3 && Shade.IsValid())
	{
		if (SinceSwap >= 2) return int32(ECrowAttack::Swap);
		const ECrowAttack Duets[] = {ECrowAttack::Pincer, ECrowAttack::Scissors, ECrowAttack::Carousel};
		ECrowAttack Next = Duets[FMath::RandRange(0, 2)];
		for (int32 I = 0; I < 3 && int32(Next) == LastAttack; ++I) Next = Duets[(int32(Next) - int32(ECrowAttack::Pincer) + 1) % 3];
		return int32(Next);
	}
	const int32 Standing = GetRoads().Num();
	TArray<TPair<ECrowAttack, float>, TInlineAllocator<8>> Options;
	auto Offer = [&](ECrowAttack Option, float Weight) { if (Weight > 0.f && int32(Option) != LastAttack) Options.Emplace(Option, Weight); };
	Offer(ECrowAttack::Chain, Distance < 1100. ? 4.f : 0.f);
	Offer(ECrowAttack::Dive, BossPhase == 2 ? 7.f : BossPhase > 2 ? 2.f : 0.f);
	Offer(ECrowAttack::Sunburst, BossPhase == 4 ? 5.f : 0.f);
	Offer(ECrowAttack::Rows, BossPhase == 2 ? 3.f : 0.f);
	// Later on each swoop leaves a row of them.
	if (BossPhase == 1) Offer(ECrowAttack::Plant, Standing == 0 ? 5.f : Standing < 4 ? 2.f : 0.f);
	Offer(ECrowAttack::Road, FindRoad(Target) ? 5.f : 0.f);
	Offer(ECrowAttack::Lunge, Distance > 700. ? 4.f : 0.f);
	Offer(ECrowAttack::Clap, Distance < 370. ? 3.f : 0.f);
	float Sum = 0.f;
	for (const auto& Option : Options) Sum += Option.Value;
	float Roll = FMath::FRand() * Sum;
	for (const auto& Option : Options) if ((Roll -= Option.Value) <= 0.f) return int32(Option.Key);
	return 0;
}

bool ADuckCrowKing::BeginAttack(int32 Next, ADuckPlayerCharacter& Target)
{
	using namespace DuckCrow;
	const float Haste = 1.f - .05f * (BossPhase - 1);
	float End = 0.f;
	switch (ECrowAttack(Next))
	{
	case ECrowAttack::Chain:
		if (FMath::RandBool()) End = SideStep(End);
		// He stays on whoever backs off, but always leaves one step to walk out of the next cut.
		End = Cut(Close(End, 330.), true, .5f, .8f);
		End = Cut(Close(End + .08f, 330.), false, .48f, .8f);
		End = Chop(Close(End + .08f, 290.), .95f);
		if (BossPhase == 4) After(End, [this]()
		{
			// Full of light, the blow goes on along the floor.
			Shockwave(Feet(), 180.f, 1700.f, 950.f, .6f, .4f);
		});
		After(End + .25f, [this]() { Strike(ECrowPose::Worn); FinishAttack(1.15f); });
		return true;
	case ECrowAttack::Plant:
		End = Throw(0.f, BossPhase == 1 ? 3 : 4);
		After(End + .25f, [this]() { FinishAttack(); });
		return true;
	case ECrowAttack::Road:
		if (!FindRoad(Target)) return false;
		End = StepOut(0.f, true);
		// A second one, if there is another way
		End = StepOut(End + .1f, false);
		After(End + .3f, [this]() { Strike(ECrowPose::Worn); FinishAttack(.7f); });
		return true;
	case ECrowAttack::Lunge:
		End = Stab(0.f, .6f * Haste);
		End = Stab(End, .5f * Haste);
		if (BossPhase == 4) End = Stab(End, .5f);
		After(End + .1f, [this]() { Strike(ECrowPose::Worn); FinishAttack(.9f); });
		return true;
	case ECrowAttack::Clap:
		After(0.f, [this]()
		{
			Strike(ECrowPose::Clap, .6f);
			WarnFan(Feet(), GetActorForwardVector(), 430.f, 180.f, .6f);
			Cry(TEXT("SFX_BossTelegraph"), 1.3f, .7f);
		});
		After(.6f, [this]()
		{
			Cry(TEXT("SFX_GaleCast"), .9f);
			MulticastSpawnVfx(Feet() + FVector(0., 0., 60.), GetSpellColor(), 120.f, 420.f, .3f, EDuckVfxShape::ShockwaveRing);
			HitFan(Feet(), GetActorForwardVector(), 430.f, 180.f, 190.f, .7f, 1000.f);
		});
		After(1.15f, [this]() { FinishAttack(); });
		return true;
	case ECrowAttack::Dive:
		End = Swoop(TakeOff(0.f), false);
		End = Swoop(End + .1f, true);
		After(End + .1f, [this]() { Strike(ECrowPose::Worn); FinishAttack(1.5f); });
		return true;
	case ECrowAttack::Rows:
		End = TakeOff(0.f);
		After(End, [this]()
		{
			Aim();
			Strike(ECrowPose::Summon, .6f);
			RowWay = GetActorForwardVector();
			Cry(TEXT("SFX_DuckQuack"), .42f, 1.3f);
		});
		End = Row(End + .1f, 550.f);
		End = Row(End, 0.f);
		End = Swoop(End + .2f, true);
		After(End + .1f, [this]() { Strike(ECrowPose::Worn); FinishAttack(1.7f); });
		return true;
	case ECrowAttack::Pincer:
		if (!Shade.IsValid()) return false;
		++SinceSwap;
		End = CutBoth(Flank(End, 340., 0.), true, .8f);
		End = CutBoth(Flank(End + .12f, 340., 90.), false, .75f);
		End = ChopBoth(End + .15f, .9f);
		After(End + .25f, [this]() { EndDuet(1.3f); });
		return true;
	case ECrowAttack::Scissors:
		if (!Shade.IsValid()) return false;
		++SinceSwap;
		End = Cross(Flank(End, 950., 20., 100.), .8f);
		End = Cross(End + .1f, .7f);
		After(End + .1f, [this]() { EndDuet(1.2f); });
		return true;
	case ECrowAttack::Carousel:
		if (!Shade.IsValid()) return false;
		++SinceSwap;
		End = Cross(Circles(End), .8f);
		After(End + .1f, [this]() { EndDuet(1.2f); });
		return true;
	case ECrowAttack::Swap:
		if (!Shade.IsValid()) return false;
		SinceSwap = 0;
		End = ThrowCrown(End);
		After(End, [this]() { FinishAttack(); });
		return true;
	case ECrowAttack::Sunburst:
		After(0.f, [this]()
		{
			Aim();
			Strike(ECrowPose::Summon, .7f);
			Cry(TEXT("SFX_DuckQuack"), .6f, 1.2f);
		});
		End = Burst(.15f, 0.);
		End = Burst(End + .1f, 22.5);
		End = Burst(End + .1f, 0.);
		After(End + .2f, [this]() { Strike(ECrowPose::Worn); FinishAttack(1.3f); });
		return true;
	default:
		return false;
	}
}

ADuckPlayerCharacter* ADuckCrowKing::Aim()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	if (Target) FaceNow(Target->GetActorLocation());
	return Target;
}

/** Slides up to his target, however far that is, in the same short time */
float ADuckCrowKing::Close(float At, double Gap)
{
	constexpr float Time = .26f;
	After(At, [this, Gap]()
	{
		ADuckPlayerCharacter* Target = Aim();
		if (!Target) return;
		const FVector To = Lead(*Target, .2f) - Feet();
		const double Length = FMath::Min(To.Size2D() - Gap, 1150.);
		if (Length < 205.) return;
		Strike(ECrowPose::Hop);
		Cry(TEXT("SFX_DashWhoosh"), .8f, .8f);
		Dash(Feet() + To.GetSafeNormal2D() * Length, 0.f, float(Length) / (Time - .06f), 0.f, 0.f);
	});
	return At + Time;
}

float ADuckCrowKing::SideStep(float At)
{
	After(At, [this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::Hop);
		Cry(TEXT("SFX_DashWhoosh"), 1.1f, .6f);
		const FRotator Was = GetActorRotation();
		const FVector Side = GetActorRightVector() * (FMath::RandBool() ? 1. : -1.);
		// He keeps his eyes on his target while he slides.
		if (Dash(Feet() + Side * 340., 0.f, 2100.f, 0.f, 0.f)) SetActorRotation(Was);
	});
	return At + .2f;
}

float ADuckCrowKing::Cut(float At, bool bRight, float Windup, float Damage)
{
	using namespace DuckCrow;
	After(At, [=, this]()
	{
		// One step toward whoever has moved off, then the mark holds still.
		ADuckPlayerCharacter* Target = Aim();
		if (!Target) return;
		Strike(bRight ? ECrowPose::CutRight : ECrowPose::CutLeft, Windup);
		WarnFan(Feet(), GetActorForwardVector(), CutReach, CutAngle, Windup);
		Cry(TEXT("SFX_ScytheThrow"), bRight ? .8f : .9f, .6f);
	});
	After(At + Windup, [=, this]()
	{
		Cry(TEXT("SFX_ScytheCut"), .7f);
		// The first one must not push anyone out of reach of the second.
		HitFan(Feet(), GetActorForwardVector(), CutReach, CutAngle, 190.f, Damage, bRight ? 0.f : 300.f);
	});
	return At + Windup;
}

/** The late one. Up it goes, and there it stays for a moment. */
float ADuckCrowKing::Chop(float At, float Windup)
{
	using namespace DuckCrow;
	After(At, [=, this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::Chop, Windup);
		WarnLane(Feet(), Feet() + GetActorForwardVector() * ChopLength, ChopWidth, Windup);
		Cry(TEXT("SFX_DuckQuack"), .45f, .9f);		// The caw of a very large crow
	});
	After(At + Windup, [this]()
	{
		const FVector Tip = Feet() + GetActorForwardVector() * 380.;
		Cry(TEXT("SFX_StoneSlam"), 1.1f);
		MulticastSpawnVfx(Tip, GetSpellColor(), 60.f, 330.f, .35f, EDuckVfxShape::ShockwaveRing);
		HitLane(Feet(), Feet() + GetActorForwardVector() * ChopLength, ChopWidth, 190.f, 1.1f, 700.f);
	});
	return At + Windup;
}

float ADuckCrowKing::Stab(float At, float Windup)
{
	After(At, [=, this]()
	{
		ADuckPlayerCharacter* Target = Aim();
		if (!Target) return;
		// Past his prey on one side, so that he never ends up inside them
		FVector To = Lead(*Target, .15f) - Feet();
		To += FVector(-To.Y, To.X, 0.).GetSafeNormal2D() * (FMath::RandBool() ? 90. : -90.);
		const FVector End = Feet() + To.GetSafeNormal2D() * FMath::Clamp(To.Size2D() + 300., 600., 1700.);
		if (!Dash(End, Windup, 4200.f, 125.f, .9f)) return;
		Strike(ECrowPose::Thrust, Windup);
		Cry(TEXT("SFX_BossTelegraph"), 1.15f, .8f);
	});
	After(At + Windup, [this]() { Cry(TEXT("SFX_TenguDive"), 1.1f); });
	return At + Windup + .5f;
}

/** Springs back and throws feathers: one past the hero, the others to both sides. They stay where they land. */
float ADuckCrowKing::Throw(float At, int32 Count)
{
	using namespace DuckCrow;
	constexpr float Windup = .6f;
	After(At, [this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::Hop);
		const FRotator Was = GetActorRotation();
		if (Dash(Feet() - GetActorForwardVector() * 420., 0.f, 2000.f, 0.f, 0.f)) SetActorRotation(Was);
	});
	After(At + .26f, [=, this]()
	{
		ADuckPlayerCharacter* Target = Aim();
		if (!Target) return;
		Strike(ECrowPose::Throw, Windup);
		Cry(TEXT("SFX_BossTelegraph"), 1.4f, .7f);
		const FVector Hand = Feet() + FVector(0., 0., 235.);
		const FVector To = Target->GetCharacterMovement()->GetActorFeetLocation() - Feet();
		TArray<FVector> Spots;
		for (int32 I = 0; I < Count; ++I)
		{
			const double Off = (I - (Count - 1) * .5) * 21.;
			const FVector Dir = To.GetSafeNormal2D().RotateAngleAxis(Off, FVector::UpVector);
			double Length = FMath::Clamp(To.Size2D() + (I % 2 ? 260. : -60.), 550., 2400.);
			FHitResult Wall;
			const FVector From = Feet() + FVector(0., 0., 100.);
			if (GetWorld()->LineTraceSingleByObjectType(Wall, From, From + Dir * (Length + 80.), FCollisionObjectQueryParams(ECC_WorldStatic))) Length = Wall.Distance - 130.;
			FVector Floor;
			if (Length < 300. || !FindRoom(Feet() + Dir * Length, Floor)) continue;
			Spots.Add(Floor);
			WarnLane(Feet(), Floor, DartWidth, Windup);
		}
		After(GetAttackTime() + Windup, [this, Hand, Spots]()
		{
			if (Spots.IsEmpty()) return;
			Cry(TEXT("SFX_ShardFan"), .8f);
			TArray<FVector> Goals;
			for (const FVector& Spot : Spots) Goals.Add(Spot + FVector(0., 0., 25.));
			Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Darts, Hand, Goals, DartSpeed));
			for (const FVector& Spot : Spots) After(GetAttackTime() + float(FVector::Dist(Hand, Spot)) / DartSpeed, [this, Spot]()
			{
				Roads.RemoveAll([](const auto& Road) { return !Road.IsValid() || !Road->IsStanding(); });
				if (Roads.Num() >= MostRoads) Roads[0]->Break();
				Roads.Add(ADuckCrowRoad::Plant(*this, Spot, float((Spot - Feet()).Rotation().Yaw)));
				MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_RubbleHit.SFX_RubbleHit"), Spot, .6f, 1.3f);
			});
		});
	});
	return At + .26f + Windup + .65f;
}

/** Bursts into crows and steps out of the feather next to his target, with a cut. Nothing happens if there is none. */
float ADuckCrowKing::StepOut(float At, bool bRight)
{
	using namespace DuckCrow;
	constexpr float Windup = .5f;
	After(At, [this]()
	{
		ADuckPlayerCharacter* Target = Aim();
		Door = Target ? FindRoad(*Target) : nullptr;
		if (!Door.IsValid()) return;
		WayOut = Door->GetFloor();
		Strike(ECrowPose::Gather, GatherTime);
		Door->Call(GatherTime + TravelTime);
		WarnFan(WayOut, FVector::ForwardVector, 130.f, 180.f, GatherTime + TravelTime);
		Cry(TEXT("SFX_ShadowCast"), 1.2f, .9f);
	});
	After(At + GatherTime, [this]()
	{
		if (!Door.IsValid()) return;
		const FVector From = GetActorLocation();
		const FVector To = WayOut + FVector(0., 0., UDuckCrowBody::HalfHeight);
		Body->SetGone(true);
		Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Stream, From, {To}, float(FMath::Max(200., FVector::Dist(From, To))) / TravelTime));
		MulticastSpawnVfx(From, GetSpellColor(), 60.f, 260.f, .3f, EDuckVfxShape::SphereBurst);
		Cry(TEXT("SFX_PhantomStep"), .8f);
	});
	After(At + GatherTime + TravelTime, [this]()
	{
		if (!Body->IsGone()) return;
		const bool bBroken = !Door.IsValid() || !Door->IsStanding();
		Blink(WayOut);
		Body->SetGone(false);
		Aim();
		MulticastSpawnVfx(GetActorLocation(), GetSpellColor(), 60.f, 300.f, .3f, EDuckVfxShape::SphereBurst);
		if (!bBroken) return;
		// The road ended under his feet.
		Strike(ECrowPose::Tumble);
		Cry(TEXT("SFX_DuckQuack"), .6f, 1.2f);
		Cry(TEXT("SFX_StoneSlam"), 1.4f, .8f);
		FinishAttack(2.6f);
	});
	After(At + GatherTime + TravelTime + .02f, [=, this]()
	{
		if (!Door.IsValid() || !Aim()) return;
		Strike(bRight ? ECrowPose::CutRight : ECrowPose::CutLeft, Windup);
		WarnFan(Feet(), GetActorForwardVector(), CutReach, CutAngle, Windup);
	});
	After(At + GatherTime + TravelTime + .02f + Windup, [this]()
	{
		if (!Door.IsValid()) return;
		Cry(TEXT("SFX_ScytheCut"), .7f);
		HitFan(Feet(), GetActorForwardVector(), CutReach, CutAngle, 190.f, .9f);
		Door.Reset();
	});
	return At + GatherTime + TravelTime + .02f + Windup;
}

// ---------------------------------------------------------------- Flight

void ADuckCrowKing::Glide(ADuckEnemyCharacter& Who, const FVector& To, float Seconds, ECrowGlide Way, float Width, float Damage)
{
	Glides.RemoveAll([&Who](const FGlide& Other) { return Other.Who == &Who; });
	Glides.Add({&Who, Who.GetCharacterMovement()->GetActorFeetLocation(), To, 0.f, FMath::Max(.05f, Seconds), Way, Width, Damage, {}});
	Who.GetCharacterMovement()->StopMovementImmediately();
	Who.GetCharacterMovement()->SetMovementMode(MOVE_None);
	Who.GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	if (&Who == this) bAloft = true;
}

void ADuckCrowKing::TickGlides(float DeltaTime)
{
	using namespace DuckCrow;
	for (int32 I = Glides.Num() - 1; I >= 0; --I)
	{
		FGlide& Glide = Glides[I];
		ADuckEnemyCharacter* Who = Glide.Who.Get();
		if (!Who) { Glides.RemoveAt(I); continue; }
		Glide.Age += DeltaTime;
		const double X = FMath::Min(1., double(Glide.Age) / Glide.Seconds);
		const double Soft = X * X * (3. - 2. * X);
		const FVector Before = Who->GetCharacterMovement()->GetActorFeetLocation();
		FVector Place = FMath::Lerp(Glide.From, Glide.To, Glide.Way == ECrowGlide::Air ? Soft : X);
		FVector Ground;
		if (Glide.Way != ECrowGlide::Air)
		{
			double Lift = 0.;
			if (!FindFloor(Place, Ground)) Ground = FVector(Place.X, Place.Y, FloorZ());
			if (Glide.Way != ECrowGlide::Floor) Lift = (Glide.From.Z - FloorZ()) * FMath::Square(1. - FMath::Min(1., X / .38));
			if (Glide.Way == ECrowGlide::SwoopUp) Lift += FlyHeight * FMath::Square(FMath::Max(0., (X - .72) / .28));
			Place.Z = Ground.Z + Lift;
		}
		Who->SetActorLocation(Place + FVector(0., 0., Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.), false, nullptr, ETeleportType::TeleportPhysics);
		if (Glide.Width > 0.f)
		{
			const FVector Way = (Glide.To - Glide.From).GetSafeNormal2D();
			const float Thick = Glide.Width - 40.f, Damage = Glide.Damage;
			for (ADuckPlayerCharacter* Player : LivingPlayers())
			{
				if (Glide.Passed.Contains(Player)) continue;
				if (!Player->IsBodyTouchedBy(Before + FVector(0., 0., 60.), Place + FVector(0., 0., 60.), Thick) &&
					!Player->IsBodyTouchedBy(Before + FVector(0., 0., 190.), Place + FVector(0., 0., 190.), Thick)) continue;
				Glide.Passed.Add(Player);
				FVector Aside = (Player->GetActorLocation() - Before).GetSafeNormal2D();
				Aside = (Aside - Way * FVector::DotProduct(Aside, Way) * .6).GetSafeNormal2D();
				Hurt(*Player, Damage, Aside * 600. + FVector(0., 0., 250.));
				if (IsDead() || !Glides.IsValidIndex(I)) return;
			}
		}
		if (X < 1.) continue;
		const bool bDown = Glide.Way == ECrowGlide::Floor || Glide.Way == ECrowGlide::Swoop;
		Glides.RemoveAt(I);
		if (bDown && Who == this) Land();
	}
}

/** Back on his feet, wherever he is */
void ADuckCrowKing::Land()
{
	if (!bAloft) return;
	bAloft = false;
	FVector Floor;
	if (FindRoom(Feet(), Floor)) SetActorLocation(Floor + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.), false, nullptr, ETeleportType::TeleportPhysics);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	if (!IsDead()) GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	ForceNetUpdate();
}

bool ADuckCrowKing::IsSupported() const
{
	return GetWorld()->LineTraceTestByObjectType(Feet() + FVector(0., 0., 30.), Feet() - FVector(0., 0., 60.), FCollisionObjectQueryParams(ECC_WorldStatic));
}

/** Up to a pier from which he can see his prey, or into the air where there is none */
float ADuckCrowKing::TakeOff(float At)
{
	using namespace DuckCrow;
	constexpr float Squat = .35f, Climb = .65f;
	After(At, [this]()
	{
		if (!Aim()) return;
		Strike(ECrowPose::TakeOff, Squat);
		Cry(TEXT("SFX_BossTelegraph"), 1.2f, .8f);
	});
	After(At + Squat, [this]()
	{
		ADuckPlayerCharacter* Target = GetFocusTarget();
		if (!Target) return;
		Cry(TEXT("SFX_GaleCast"), 1.1f, .8f);
		MulticastSpawnVfx(Feet() + FVector(0., 0., 20.), GetSpellColor(), 60.f, 380.f, .35f, EDuckVfxShape::ShockwaveRing);
		TArray<FVector> Spots;
		for (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It; ++It) Spots = It->GetPerches();
		const FVector Prey = Target->GetActorLocation();
		// Any side of him will do, if no pier does.
		const FVector Away = (GetActorLocation() - Prey).GetSafeNormal2D();
		for (double Turn : {0., 40., -40., 90., -90., 150.}) Spots.Add(Prey + Away.RotateAngleAxis(Turn, FVector::UpVector) * 1500.);
		FVector Best = Feet() + FVector(0., 0., FlyHeight);
		double Least = 1.e9;
		for (int32 I = 0; I < Spots.Num(); ++I)
		{
			FVector Spot = Spots[I];
			if (I >= Spots.Num() - 6) Spot.Z = FloorZ() + FlyHeight;
			const double Far = FVector::Dist2D(Spot, Prey);
			if (Far < 1000. || Far > 2900. || FVector::Dist2D(Spot, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 300.) continue;
			const FVector Eye = Spot + FVector(0., 0., 200.);
			const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
			if (GetWorld()->LineTraceTestByObjectType(Eye, Prey, Walls) || GetWorld()->LineTraceTestByObjectType(GetActorLocation() + FVector(0., 0., 200.), Eye, Walls)) continue;
			const double Cost = FVector::Dist2D(Spot, GetActorLocation()) + (I >= Spots.Num() - 6 ? 900. : 0.);
			if (Cost >= Least) continue;
			Least = Cost;
			Best = Spot;
		}
		Strike(ECrowPose::Fly);
		Glide(*this, Best, Climb, ECrowGlide::Air);
	});
	After(At + Squat + Climb, [this]()
	{
		Aim();
		if (IsSupported()) Strike(ECrowPose::Perch);
	});
	return At + Squat + Climb + .1f;
}

/** Down along a marked lane, over his prey, and up again or onto the floor in reach of their blades */
float ADuckCrowKing::Swoop(float At, bool bLand)
{
	using namespace DuckCrow;
	After(At, [this, bLand]()
	{
		ADuckPlayerCharacter* Target = Aim();
		if (!Target || !bAloft) return;
		const FVector From = FVector(Feet().X, Feet().Y, FloorZ());
		const FVector Prey = Lead(*Target, .25f);
		const FVector Way = (Prey - From).GetSafeNormal2D();
		const double Tail = ClearPath(FVector(Prey.X, Prey.Y, FloorZ()), Way, bLand ? 330. : 1300.);
		SwoopEnd = Prey + Way * Tail;
		SwoopEnd.Z = FloorZ();
		if (bLand) { FVector Room; if (FindRoom(SwoopEnd, Room)) SwoopEnd = Room; }
		FaceNow(SwoopEnd);
		Strike(ECrowPose::Dive, SwoopWindup);
		WarnLane(FMath::Lerp(From, SwoopEnd, .2), SwoopEnd, SwoopWidth, SwoopWindup);
		Cry(TEXT("SFX_DuckQuack"), .55f, 1.1f);
	});
	After(At + SwoopWindup, [this, bLand]()
	{
		if (!bAloft) return;
		Cry(TEXT("SFX_TenguDive"), .9f);
		Glide(*this, SwoopEnd, SwoopTime, bLand ? ECrowGlide::Swoop : ECrowGlide::SwoopUp, SwoopWidth, .9f);
	});
	After(At + SwoopWindup + SwoopTime + .02f, [this, bLand]()
	{
		if (!bLand) { Strike(ECrowPose::Fly); return; }
		Land();
		Strike(ECrowPose::DiveLand);
		Cry(TEXT("SFX_StoneSlam"), 1.1f);
		MulticastSpawnVfx(Feet() + FVector(0., 0., 20.), GetSpellColor(), 60.f, 340.f, .35f, EDuckVfxShape::ShockwaveRing);
		PlantRow(Feet());
	});
	return At + SwoopWindup + SwoopTime + (bLand ? .5f : .1f);
}

/** Three feathers across the way he came */
void ADuckCrowKing::PlantRow(const FVector& Middle)
{
	for (double Off : {-420., 0., 420.})
	{
		FVector Floor;
		const FVector Spot = Middle - GetActorForwardVector() * 260. + GetActorRightVector() * Off;
		if (!FindRoom(Spot, Floor) || FVector::Dist2D(Floor, Middle) < 180.) continue;
		Roads.RemoveAll([](const auto& Road) { return !Road.IsValid() || !Road->IsStanding(); });
		if (Roads.Num() >= MostRoads) Roads[0]->Break();
		Roads.Add(ADuckCrowRoad::Plant(*this, Floor, GetActorRotation().Yaw));
	}
}

/** Crows from behind him, over the whole hall. Each lane that is not marked is a gap. */
float ADuckCrowKing::Row(float At, float Shift)
{
	using namespace DuckCrow;
	After(At, [this, Shift]()
	{
		ADuckPlayerCharacter* Target = GetFocusTarget();
		if (!Target) return;
		const FVector Prey = Target->GetCharacterMovement()->GetActorFeetLocation();
		const FVector From(Prey.X - RowWay.X * RowAhead, Prey.Y - RowWay.Y * RowAhead, FloorZ());
		const FVector Side(-RowWay.Y, RowWay.X, 0.);
		Cry(TEXT("SFX_DuckQuack"), .5f, 1.2f);
		for (int32 I = 0; I < ADuckCrowSwarm::RowBlocks; ++I)
		{
			const FVector Lane = From + Side * ADuckCrowSwarm::RowBlock(I, Shift);
			WarnLane(Lane, Lane + RowWay * RowLength, ADuckCrowSwarm::RowHalf, RowDelay + RowAhead / RowSpeed);
		}
		Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Row, From, {From + RowWay * RowLength}, RowSpeed, RowDelay, Shift));
	});
	return At + RowDelay + RowAhead / RowSpeed + .25f;
}

// ---------------------------------------------------------------- Two of him

void ADuckCrowKing::SetCrowned(ADuckEnemyCharacter* Who)
{
	Crowned = Who;
	Body->SetStage(Who == this ? BossPhase : BossPhase | UDuckCrowBody::Bare);
	AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
	if (Who != this) AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 3600.f, 1.f);
	if (Shade.IsValid()) Shade->SetCrowned(Who == Shade.Get());
	ForceNetUpdate();
}

void ADuckCrowKing::TakeForShade(AActor* InstigatorActor, float Damage, bool bWasCrit, const FVector& HitLocation)
{
	if (!HasAuthority() || IsDead() || BossPhase != 3) return;
	// Never below the start of the last phase, which he has to fight himself
	const float Least = AttributeSet->GetMaxHealth() * PhaseStarts()[2];
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), FMath::Max(Least, AttributeSet->GetHealth() - Damage));
	HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);
}

/** Between attacks the second self keeps to the other side of his prey. */
void ADuckCrowKing::TickShade(float DeltaTime)
{
	if (BossPhase != 3) return;
	ADuckCrowShade* Other = Shade.Get();
	if (!Other)
	{
		if (Crowned != this && !Attack) SetCrowned(this);
		return;
	}
	const ADuckPlayerCharacter* Target = GetFocusTarget();
	if (!Target || Attack || bResting || Glides.ContainsByPredicate([Other](const FGlide& Glide) { return Glide.Who == Other; })) return;
	if (Other->GetBody()->GetPose() != uint8(ECrowPose::Roam)) Other->GetBody()->Strike(uint8(ECrowPose::Roam));
	const FVector Prey = Target->GetCharacterMovement()->GetActorFeetLocation();
	const FVector Here = Other->GetCharacterMovement()->GetActorFeetLocation();
	const FVector Goal = Prey + (Prey - Feet()).GetSafeNormal2D() * 620.;
	FVector Way = (Goal - Here).GetClampedToMaxSize2D(620. * DeltaTime);
	Way.Z = 0.;
	// Around his prey, never through them
	if (FVector::Dist2D(Here, Prey) < 420.) Way = (Here - Prey).GetSafeNormal2D() * 500. * DeltaTime;
	FVector Floor;
	const bool bClear = !GetWorld()->SweepTestByObjectType(Here + FVector(0., 0., UDuckCrowBody::HalfHeight + 20.), Here + Way + FVector(0., 0., UDuckCrowBody::HalfHeight + 20.), FQuat::Identity,
		FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(UDuckCrowBody::Radius, UDuckCrowBody::HalfHeight - 15.f));
	if (bClear && FindFloor(Here + Way, Floor)) Other->SetActorLocation(Floor + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.));
	const FVector To = (Prey - Here).GetSafeNormal2D();
	if (!To.IsNearlyZero()) Other->SetActorRotation(FMath::RInterpTo(Other->GetActorRotation(), To.Rotation(), DeltaTime, 9.f));
}

/** Both are worn out, the crowned one and the other. */
void ADuckCrowKing::EndDuet(float Rest)
{
	Strike(ECrowPose::Worn);
	if (Shade.IsValid()) Shade->GetBody()->Strike(uint8(ECrowPose::Worn));
	FinishAttack(Rest);
}

/** Both slide to their places around their prey. Turn moves him along, Apart is the angle from him to his second self. */
float ADuckCrowKing::Flank(float At, double Gap, double Turn, double Apart)
{
	constexpr float Slide = .32f;
	After(At, [=, this]()
	{
		const ADuckPlayerCharacter* Target = GetFocusTarget();
		if (!Target || !Shade.IsValid()) return;
		const FVector Prey = Lead(*Target, .2f);
		FVector Side = (Feet() - Prey).GetSafeNormal2D();
		if (Side.IsNearlyZero()) Side = -GetActorForwardVector();
		Side = Side.RotateAngleAxis(Turn, FVector::UpVector);
		Cry(TEXT("SFX_DashWhoosh"), .9f, .9f);
		FVector Floor;
		if (FindRoom(Prey + Side * Gap, Floor)) Glide(*this, Floor, Slide, ECrowGlide::Floor);
		if (FindRoom(Prey + Side.RotateAngleAxis(Apart, FVector::UpVector) * Gap, Floor)) Glide(*Shade, Floor, Slide, ECrowGlide::Floor);
		Strike(ECrowPose::Hop);
		Shade->GetBody()->Strike(uint8(ECrowPose::Hop));
	});
	return At + Slide + .03f;
}

/** The same cut from both sides, one the mirror of the other. The way out is between them, to the left or to the right. */
float ADuckCrowKing::CutBoth(float At, bool bKingRight, float Windup)
{
	constexpr float Angle = 38.f;		// Narrow enough to walk out of
	After(At, [=, this]()
	{
		const ADuckPlayerCharacter* Target = Aim();
		if (!Target || !Shade.IsValid()) return;
		Shade->SetActorRotation((Target->GetActorLocation() - Shade->GetActorLocation()).GetSafeNormal2D().Rotation());
		Strike(bKingRight ? ECrowPose::CutRight : ECrowPose::CutLeft, Windup);
		Shade->GetBody()->Strike(uint8(bKingRight ? ECrowPose::CutLeft : ECrowPose::CutRight), Windup);
		WarnFan(Feet(), GetActorForwardVector(), DuckCrow::CutReach, Angle, Windup);
		WarnFan(Shade->GetCharacterMovement()->GetActorFeetLocation(), Shade->GetActorForwardVector(), DuckCrow::CutReach, Angle, Windup);
		Cry(TEXT("SFX_ScytheThrow"), .8f, .8f);
	});
	After(At + Windup, [this]()
	{
		if (!Shade.IsValid()) return;
		Cry(TEXT("SFX_ScytheCut"), .65f);
		HitFan(Feet(), GetActorForwardVector(), DuckCrow::CutReach, Angle, 190.f, .5f, 0.f);
		if (!IsDead() && Shade.IsValid()) HitFan(Shade->GetCharacterMovement()->GetActorFeetLocation(), Shade->GetActorForwardVector(), DuckCrow::CutReach, Angle, 190.f, .5f, 0.f);
	});
	return At + Windup;
}

float ADuckCrowKing::ChopBoth(float At, float Windup)
{
	After(At, [=, this]()
	{
		const ADuckPlayerCharacter* Target = Aim();
		if (!Target || !Shade.IsValid()) return;
		Shade->SetActorRotation((Target->GetActorLocation() - Shade->GetActorLocation()).GetSafeNormal2D().Rotation());
		Strike(ECrowPose::Chop, Windup);
		Shade->GetBody()->Strike(uint8(ECrowPose::Chop), Windup);
		const FVector There = Shade->GetCharacterMovement()->GetActorFeetLocation();
		WarnLane(Feet(), Feet() + GetActorForwardVector() * DuckCrow::ChopLength, DuckCrow::ChopWidth, Windup);
		WarnLane(There, There + Shade->GetActorForwardVector() * DuckCrow::ChopLength, DuckCrow::ChopWidth, Windup);
		Cry(TEXT("SFX_DuckQuack"), .45f, 1.f);
	});
	After(At + Windup, [this]()
	{
		if (!Shade.IsValid()) return;
		Cry(TEXT("SFX_StoneSlam"), 1.f);
		HitLane(Feet(), Feet() + GetActorForwardVector() * DuckCrow::ChopLength, DuckCrow::ChopWidth, 190.f, .6f, 600.f);
		if (IsDead() || !Shade.IsValid()) return;
		const FVector There = Shade->GetCharacterMovement()->GetActorFeetLocation();
		HitLane(There, There + Shade->GetActorForwardVector() * DuckCrow::ChopLength, DuckCrow::ChopWidth, 190.f, .6f, 600.f);
	});
	return At + Windup;
}

/** Two lunges at once. Their lanes cross where the prey stands. */
float ADuckCrowKing::Cross(float At, float Windup)
{
	// Each remembers where it will end, from the warning to the blow.
	const TSharedRef<TArray<FVector>> Ends = MakeShared<TArray<FVector>>();
	After(At, [=, this]()
	{
		const ADuckPlayerCharacter* Target = Aim();
		if (!Target || !Shade.IsValid()) return;
		const FVector Prey = Lead(*Target, .15f);
		for (ADuckEnemyCharacter* Who : {static_cast<ADuckEnemyCharacter*>(this), static_cast<ADuckEnemyCharacter*>(Shade.Get())})
		{
			const FVector From = Who->GetCharacterMovement()->GetActorFeetLocation();
			FVector Way = (Prey - From).GetSafeNormal2D();
			// When they stand in one line, both pass on the same side of their prey. The other side stays free.
			if (FMath::Abs(FVector::CrossProduct(Way, (Shade->GetActorLocation() - GetActorLocation()).GetSafeNormal2D()).Z) < .35) Way = Way.RotateAngleAxis(Who == this ? 6. : -6., FVector::UpVector);
			const FVector End = From + Way * ClearPath(From, Way, FMath::Clamp(FVector::Dist2D(From, Prey) + 430., 600., 1900.));
			Ends->Add(End);
			Who->SetActorRotation(Way.Rotation());
			WarnLane(From, End, DuckCrow::CrossWidth, Windup);
		}
		Strike(ECrowPose::Thrust, Windup);
		Shade->GetBody()->Strike(uint8(ECrowPose::Thrust), Windup);
		Cry(TEXT("SFX_BossTelegraph"), 1.15f, .9f);
	});
	After(At + Windup, [=, this]()
	{
		if (Ends->Num() < 2 || !Shade.IsValid()) return;
		Cry(TEXT("SFX_TenguDive"), 1.1f);
		Glide(*this, (*Ends)[0], DuckCrow::CrossTime, ECrowGlide::Floor, DuckCrow::CrossWidth, .7f);
		Glide(*Shade, (*Ends)[1], DuckCrow::CrossTime, ECrowGlide::Floor, DuckCrow::CrossWidth, .7f);
	});
	return At + Windup + DuckCrow::CrossTime + .05f;
}

/** They run around their prey, always across from each other, and throw in turn. */
float ADuckCrowKing::Circles(float At)
{
	constexpr int32 Throws = 7;
	constexpr float Beat = .36f, Windup = .5f;
	for (int32 I = 0; I <= Throws; ++I) After(At + I * Beat, [=, this]()
	{
		const ADuckPlayerCharacter* Target = GetFocusTarget();
		if (!Target || !Shade.IsValid()) return;
		const FVector Prey = Target->GetCharacterMovement()->GetActorFeetLocation();
		FVector Side = (Feet() - Prey).GetSafeNormal2D().RotateAngleAxis(I ? 28. : 0., FVector::UpVector);
		if (Side.IsNearlyZero()) Side = FVector::ForwardVector;
		FVector Floor;
		for (const double S : {1., -1.})
		{
			ADuckEnemyCharacter& Who = S > 0. ? static_cast<ADuckEnemyCharacter&>(*this) : static_cast<ADuckEnemyCharacter&>(*Shade);
			if (FindRoom(Prey + Side * S * DuckCrow::CircleRadius, Floor)) Glide(Who, Floor, Beat, ECrowGlide::Floor);
			Who.SetActorRotation((Side * -S).Rotation());
		}
		if (I == Throws) return;
		ADuckEnemyCharacter& Thrower = I % 2 ? static_cast<ADuckEnemyCharacter&>(*Shade) : static_cast<ADuckEnemyCharacter&>(*this);
		(I % 2 ? Shade->GetBody() : GetCrow())->Strike(uint8(ECrowPose::Throw), Windup);
		const FVector From = Thrower.GetCharacterMovement()->GetActorFeetLocation();
		const FVector Way = (Lead(*Target, .3f) - From).GetSafeNormal2D();
		const FVector End = From + Way * (DuckCrow::CircleRadius * 2.);
		WarnLane(From, End, DuckCrow::DartWidth, Windup);
		Cry(TEXT("SFX_ScytheThrow"), 1.3f, .5f);
		After(GetAttackTime() + Windup, [=, this]()
		{
			Cry(TEXT("SFX_ShardFan"), .9f, .7f);
			Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Darts, From + FVector(0., 0., 95.), {End + FVector(0., 0., 75.)}, DuckCrow::DartSpeed));
		});
	});
	return At + Throws * Beat + Beat + .1f;
}

/** Off one head, through the air, onto the other. Nobody can be hurt until it lands. */
float ADuckCrowKing::ThrowCrown(float At)
{
	After(At, [this]()
	{
		if (!Shade.IsValid()) return;
		const bool bMine = Crowned == this;
		FaceNow(Shade->GetActorLocation());
		Shade->SetActorRotation((GetActorLocation() - Shade->GetActorLocation()).GetSafeNormal2D().Rotation());
		(bMine ? GetCrow() : Shade->GetBody())->Strike(uint8(ECrowPose::Toss), DuckCrow::TossTime);
		Cry(TEXT("SFX_DuckQuack"), .5f, 1.2f);
	});
	After(At + DuckCrow::TossTime, [this]()
	{
		if (!Shade.IsValid()) return;
		const bool bMine = Crowned == this;
		const FVector High(0., 0., 330. - UDuckCrowBody::HalfHeight);
		const FVector Mine = GetActorLocation() + High, Theirs = Shade->GetActorLocation() + High;
		SetCrowned(nullptr);
		(bMine ? Shade->GetBody() : GetCrow())->Strike(uint8(ECrowPose::Catch), DuckCrow::CrownTime);
		Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Crown, bMine ? Mine : Theirs, {bMine ? Theirs : Mine}, float(FMath::Max(50., FVector::Dist(Mine, Theirs))) / DuckCrow::CrownTime));
		Cry(TEXT("SFX_DashWhoosh"), .7f, 1.2f);
		After(GetAttackTime() + DuckCrow::CrownTime, [this, bMine]()
		{
			ADuckEnemyCharacter* Next = bMine && Shade.IsValid() ? static_cast<ADuckEnemyCharacter*>(Shade.Get()) : this;
			SetCrowned(Next);
			MulticastSpawnVfx(Next->GetActorLocation() + FVector(0., 0., 150.), DuckCrow::Gold, 60.f, 420.f, .4f, EDuckVfxShape::SphereBurst);
			MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ObsidianShatter.SFX_ObsidianShatter"), Next->GetActorLocation(), 1.f, 1.7f);
		});
	});
	return At + DuckCrow::TossTime + DuckCrow::CrownTime + .25f;
}

// ---------------------------------------------------------------- Dawn

/** Eight golden feathers to all sides. The next ones come through the gaps of these. */
float ADuckCrowKing::Burst(float At, double Turn)
{
	constexpr int32 Count = 8;
	constexpr float Windup = .7f, Length = 1900.f;
	After(At, [=, this]()
	{
		for (int32 I = 0; I < Count; ++I)
		{
			const FVector Way = GetActorForwardVector().RotateAngleAxis(Turn + I * 360. / Count, FVector::UpVector);
			WarnLane(Feet() + Way * 130., Feet() + Way * Length, 50.f, Windup);
		}
	});
	After(At + Windup, [=, this]()
	{
		TArray<FVector> Goals;
		const FVector Chest = Feet() + FVector(0., 0., 95.);
		for (int32 I = 0; I < Count; ++I) Goals.Add(Chest + GetActorForwardVector().RotateAngleAxis(Turn + I * 360. / Count, FVector::UpVector) * Length);
		Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Darts, Chest, Goals, DuckCrow::DartSpeed));
		Cry(TEXT("SFX_ShardFan"), .75f);
		MulticastSpawnVfx(Chest, GetSpellColor(), 60.f, 300.f, .25f, EDuckVfxShape::SphereBurst);
	});
	return At + Windup;
}

/** He turns his back on the heroes and opens his arms to the cage. One ray after the other finds him. */
float ADuckCrowKing::DrinkDawn()
{
	FVector Cage = ArenaCenter + ADuckWorldBuilder::GetCagePlace();
	FaceNow(Cage);
	Strike(ECrowPose::Drink);
	Cry(TEXT("SFX_GaleCast"), .5f);
	FActorSpawnParameters Params;
	Params.Owner = this;
	Dawn = GetWorld()->SpawnActor<ADuckCrowDawn>(Cage, FRotator::ZeroRotator, Params);
	Dawn->King = this;
	for (int32 I = 1; I <= ADuckCrowDawn::MostRays; ++I) After(.5f + .3f * I, [this, I]()
	{
		if (!Dawn.IsValid()) return;
		Dawn->Lit = I;
		Dawn->ForceNetUpdate();
		Cry(TEXT("SFX_ShadowCast"), .9f + .2f * I, .8f);
		MulticastSpawnVfx(GetActorLocation(), GetSpellColor(), 60.f, 220.f + 60.f * I, .3f, EDuckVfxShape::SphereBurst);
	});
	After(2.1f, [this]()
	{
		if (const ADuckPlayerCharacter* Target = GetFocusTarget()) FaceNow(Target->GetActorLocation());
		Strike(ECrowPose::Roar, .45f);
	});
	After(2.55f, [this]()
	{
		Cry(TEXT("SFX_DuckQuack"), .34f, 1.5f);
		MulticastSpawnVfx(GetActorLocation(), GetSpellColor(), 100.f, 1100.f, .7f, EDuckVfxShape::ShockwaveRing);
	});
	return 3.1f;
}

TArray<ADuckCrowSpark*> ADuckCrowKing::GetSparks() const
{
	TArray<ADuckCrowSpark*> Left;
	for (const auto& Spark : Sparks) if (Spark.IsValid() && !Spark->IsActorBeingDestroyed()) Left.Add(Spark.Get());
	return Left;
}

void ADuckCrowKing::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	Super::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);
	if (!HasAuthority() || IsDead() || BossPhase != 4 || GetRays() == 0) return;
	// Blows come at any moment, even out of his own attacks. He falls on the next frame.
	for (ADuckCrowSpark* Spark : GetSparks()) if (Spark->Carrier && Spark->Carrier == InstigatorActor)
	{
		Felled = Cast<ADuckPlayerCharacter>(InstigatorActor);
		Spark->Destroy();
		return;
	}
	Shaken += Damage;
	const int32 Lying = GetSparks().Num();
	if (Shaken < AttributeSet->GetMaxHealth() * .018f || Lying >= GetRays() || Lying >= 3) return;
	Shaken = 0.f;
	// Toward whoever hit him, but never under their feet
	const FVector Out = InstigatorActor ? (InstigatorActor->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() : GetActorForwardVector();
	FVector Floor;
	if (FindRoom(Feet() + Out.RotateAngleAxis(FMath::FRandRange(-75., 75.), FVector::UpVector) * FMath::FRandRange(420., 640.), Floor)) Sparks.Add(ADuckCrowSpark::Shake(*this, Floor));
}

/** His own light strikes him down, and one ray goes out. */
void ADuckCrowKing::TickDawn()
{
	Sparks.RemoveAll([](const auto& Spark) { return !Spark.IsValid(); });
	ADuckPlayerCharacter* Hero = Felled.Get();
	if (!Hero) return;
	Felled.Reset();
	if (BossPhase != 4 || !Dawn.IsValid()) return;
	Dawn->Lit = FMath::Max(0, Dawn->Lit - 1);
	Dawn->ForceNetUpdate();
	MulticastSpawnVfx(GetActorLocation(), DuckCrow::Gold, 80.f, 620.f, .5f, EDuckVfxShape::SphereBurst);
	Cry(TEXT("SFX_ObsidianShatter"), .7f, 1.4f);
	Cry(TEXT("SFX_DuckQuack"), .7f, 1.3f);
	ResetMove(.1f);
	Strike(ECrowPose::Worn);
	FinishAttack(2.2f);
	if (auto* ASC = Hero->GetDuckASC()) ASC->ApplyDamageToTarget(this, AttributeSet->GetMaxHealth() * .012f, 0.f, DuckTags::Damage_Physical, 0.f, Hero);
}

FString ADuckCrowKing::GetTell() const
{
	const FString Tell = Super::GetTell();
	if (!Tell.IsEmpty() || BossPhase != 4) return Tell;
	for (const ADuckCrowSpark* Spark : GetSparks()) if (Spark->Carrier) return TEXT("LIGHT IN HAND  ·  STRIKE HIM WITH IT");
	return GetSparks().IsEmpty() ? FString() : TEXT("SPARKS  ·  PICK UP HIS LIGHT");
}

float ADuckCrowKing::BeginPhase(int32 Phase)
{
	using namespace DuckCrow;
	SetArena(uint8(Phase - 1));
	if (ADuckPlayerCharacter* Target = GetFocusTarget()) FaceNow(Target->GetActorLocation());
	Strike(ECrowPose::Roar, .7f);
	Opening = Phase == 2 ? ECrowAttack::Rows : Phase == 3 ? ECrowAttack::Pincer : ECrowAttack::Sunburst;
	SinceSwap = 0;
	if (Phase == 4) return DrinkDawn();
	After(.7f, [this]()
	{
		Cry(TEXT("SFX_DuckQuack"), .38f, 1.3f);
		Cry(TEXT("SFX_GaleCast"), .6f);
		MulticastSpawnVfx(GetActorLocation(), GetSpellColor(), 100.f, 900.f, .6f, EDuckVfxShape::ShockwaveRing);
	});
	if (Phase != 3) return 1.6f;
	// The cloak tears, and half of it stands up.
	After(.95f, [this]()
	{
		const ADuckPlayerCharacter* Target = GetFocusTarget();
		const FVector Side = Target ? (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal2D() : GetActorForwardVector();
		FVector Floor;
		if (!FindRoom(Feet() + FVector(-Side.Y, Side.X, 0.) * 620., Floor)) return;
		Strike(ECrowPose::Clap, .3f);
		const FVector Chest = GetActorLocation();
		const FVector There = Floor + FVector(0., 0., UDuckCrowBody::HalfHeight);
		Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Stream, Chest, {There}, float(FMath::Max(100., FVector::Dist(Chest, There))) / .6f));
		Cry(TEXT("SFX_PhantomStep"), .7f, 1.2f);
		After(1.55f, [this, Floor]()
		{
			Shade = ADuckCrowShade::Tear(*this, Floor);
			Shade->GetBody()->Strike(uint8(ECrowPose::Emerge), .4f);
			MulticastSpawnVfx(Shade->GetActorLocation(), GetSpellColor(), 60.f, 340.f, .35f, EDuckVfxShape::SphereBurst);
			Crowned = this;
		});
	});
	return 2.3f;
}

/** Near his target he circles and waits for his moment. */
void ADuckCrowKing::Stalk(ADuckPlayerCharacter& Target, float DeltaTime)
{
	const FVector To = Target.GetActorLocation() - GetActorLocation();
	if (To.Size2D() > 620.) { Super::Stalk(Target, DeltaTime); return; }
	Face(Target.GetActorLocation(), DeltaTime, 9.f);
	if ((CircleLeft -= DeltaTime) <= 0.f)
	{
		CircleLeft = FMath::FRandRange(.5f, 1.1f);
		Circle = -Circle;
	}
	const FVector Ahead = To.GetSafeNormal2D();
	AddMovementInput((FVector(-Ahead.Y, Ahead.X, 0.) * Circle - Ahead * (To.Size2D() < 330. ? .5 : 0.)).GetSafeNormal2D(), .55f);
}

void ADuckCrowKing::TickKind(float DeltaTime)
{
	TickGlides(DeltaTime);
	TickShade(DeltaTime);
	TickDawn();
	if (IsDead()) return;
	if (IsDead()) return;
	Swarms.RemoveAll([](const auto& Swarm) { return !Swarm.IsValid(); });
	for (int32 I = 0; I < Swarms.Num(); ++I) for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		if (!Swarms.IsValidIndex(I) || !Swarms[I].IsValid()) break;
		if (Swarms[I]->Touches(*Player, DeltaTime)) Hurt(*Player, .55f);
		if (IsDead()) return;
	}
}

void ADuckCrowKing::ClearKind()
{
	for (const auto& Swarm : Swarms) if (Swarm.IsValid()) Swarm->Destroy();
	Swarms.Reset();
	Glides.Reset();
	Land();
	// The second self lives as long as its phase, whatever interrupts an attack.
	if (BossPhase != 3 || IsDead() || GetHealthPercent() <= PhaseStarts()[2] + KINDA_SMALL_NUMBER || IsActorBeingDestroyed())
	{
		if (Shade.IsValid()) Shade->Destroy();
		Shade.Reset();
		if (Crowned != this && !IsDead() && !IsActorBeingDestroyed()) SetCrowned(this);
	}
	else if (!Crowned) SetCrowned(this);
	// So does the dawn. Sparks and rays also end by themselves with him.
	if (BossPhase != 4 || IsActorBeingDestroyed())
	{
		if (Dawn.IsValid()) Dawn->Destroy();
		for (const auto& Spark : Sparks) if (Spark.IsValid()) Spark->Destroy();
		Sparks.Reset();
		Dawn.Reset();
		Shaken = 0.f;
	}
	if (!bKeepRoads)
	{
		for (const auto& Road : Roads) if (Road.IsValid()) Road->Destroy();
		Roads.Reset();
	}
	Door.Reset();
}

FString ADuckCrowKing::DescribeAttack() const
{
	switch (GetCrowAttack())
	{
	case ECrowAttack::Chain: return BossPhase == 4 ? TEXT("THREE CUTS  ·  JUMP THE WAVE OF THE LAST") : TEXT("THREE CUTS  ·  THE LAST ONE COMES LATE");
	case ECrowAttack::Plant: return TEXT("FEATHER THROW  ·  BREAK THEM WHERE THEY STAND");
	case ECrowAttack::Road: return TEXT("FEATHER ROAD  ·  BREAK THE GLOWING FEATHER");
	case ECrowAttack::Lunge: return TEXT("LUNGE  ·  STEP ASIDE");
	case ECrowAttack::Dive: return TEXT("SWOOP  ·  LEAVE THE LANE, STRIKE WHEN HE LANDS");
	case ECrowAttack::Rows: return TEXT("THE MURDER  ·  STAND IN A GAP");
	case ECrowAttack::Pincer: return TEXT("PINCER  ·  SLIP OUT BETWEEN THEM");
	case ECrowAttack::Scissors: return TEXT("CROSSED LUNGES  ·  LEAVE BOTH LANES");
	case ECrowAttack::Carousel: return TEXT("FEATHER CIRCLE  ·  KEEP MOVING");
	case ECrowAttack::Swap: return TEXT("THE CROWN FLIES  ·  STRIKE WHO WEARS IT");
	case ECrowAttack::Sunburst: return TEXT("SUNBURST  ·  STAND BETWEEN THE FEATHERS");
	case ECrowAttack::Clap: return TEXT("WING CLAP  ·  BACK OFF");
	default: return FString();
	}
}
