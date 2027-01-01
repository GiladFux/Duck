#include "Boss/DuckCrowKing.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GAS/DuckAttributeSet.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

namespace DuckCrow
{
	constexpr float CutReach = 470.f, CutAngle = 78.f;
	constexpr float ChopLength = 660.f, ChopWidth = 130.f;
	constexpr float DartSpeed = 3800.f, DartWidth = 62.f;
	constexpr float GatherTime = .35f;		// Until he is a heap of crows
	constexpr float TravelTime = .5f;		// From there until he steps out. The feather is lit for both.
	constexpr float RoadReach = 950.f;		// A feather this close to a hero is a way to them
	const FLinearColor Violet(.62f, .16f, 1.f);

	UStaticMesh* LoadPart(const TCHAR* Name) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/SM_Crow_%s.SM_Crow_%s"), Name, Name)); }
}

using namespace DuckCrow;

// ---------------------------------------------------------------- What flies

ADuckCrowSwarm::ADuckCrowSwarm()
{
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
}

ADuckCrowSwarm* ADuckCrowSwarm::Begin(ADuckCrowKing& King, EDuckCrowSwarm InKind, const FVector& From, const TArray<FVector>& InGoals, float InSpeed)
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
	Swarm->SetLifeSpan(float(Longest) / InSpeed + (InKind == EDuckCrowSwarm::Stream ? .35f : .05f));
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
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	Bodies->SetStaticMesh(LoadPart(Kind == EDuckCrowSwarm::Darts ? TEXT("Dart") : TEXT("Bird")));
	if (Kind == EDuckCrowSwarm::Stream) Wings->SetStaticMesh(LoadPart(TEXT("BirdWing")));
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
	if (Kind != EDuckCrowSwarm::Darts || Touched.Contains(&Player)) return false;
	const float Age = GetAge();
	for (int32 I = 0; I < Goals.Num(); ++I)
	{
		const FVector Before = GetPlace(I, Age - DeltaTime), Here = GetPlace(I, Age);
		if (Before.Equals(Here) || !Player.IsBodyTouchedBy(Before, Here, 34.f)) continue;
		Touched.Add(&Player);
		return true;
	}
	return false;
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
	else if (!Goals.IsEmpty())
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
			Birds.Add(Bird);
			const float Beat = .8f * FMath::Sin(Age * 34.f + I * 2.1f);
			Feathers.Add(FTransform(FQuat(FVector::ForwardVector, Beat), FVector(0., 0., 4.)) * Bird);
			Feathers.Add(FTransform(FQuat(FVector::ForwardVector, UE_PI - Beat), FVector(0., 0., 4.)) * Bird);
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
	// It counts hits, not damage.
	Road->AttributeSet->InitMaxHealth(1.e7f);
	Road->AttributeSet->InitHealth(1.e7f);
	Road->FinishSpawning(Place);
	return Road;
}

void ADuckCrowRoad::BeginPlay()
{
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
	if (Hits >= HitsToBreak) Break();
	else ForceNetUpdate();
}

void ADuckCrowRoad::Break()
{
	if (!HasAuthority() || !IsStanding()) return;
	MulticastSpawnVfx(GetActorLocation(), Violet, 40.f, 230.f, .35f, EDuckVfxShape::SphereBurst);
	MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ObsidianShatter.SFX_ObsidianShatter"), GetActorLocation(), .7f, 1.25f);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	SetLifeSpan(.6f);		// Long enough for guests to hear of it
	ForceNetUpdate();
}

// ---------------------------------------------------------------- Malcor

ADuckCrowKing::ADuckCrowKing()
{
	Form = EDuckBossForm::Malcor;
	MakeBody<UDuckCrowBody>(UDuckCrowBody::Radius, UDuckCrowBody::HalfHeight);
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
	const int32 Standing = GetRoads().Num();
	TArray<TPair<ECrowAttack, float>, TInlineAllocator<8>> Options;
	auto Offer = [&](ECrowAttack Option, float Weight) { if (Weight > 0.f && int32(Option) != LastAttack) Options.Emplace(Option, Weight); };
	Offer(ECrowAttack::Chain, Distance < 1100. ? 4.f : 0.f);
	Offer(ECrowAttack::Plant, Standing == 0 ? 5.f : Standing < 4 ? 2.f : 0.f);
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
			MulticastSpawnVfx(Feet() + FVector(0., 0., 60.), Violet, 120.f, 420.f, .3f, EDuckVfxShape::ShockwaveRing);
			HitFan(Feet(), GetActorForwardVector(), 430.f, 180.f, 190.f, .7f, 1000.f);
		});
		After(1.15f, [this]() { FinishAttack(); });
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
		MulticastSpawnVfx(Tip, Violet, 60.f, 330.f, .35f, EDuckVfxShape::ShockwaveRing);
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
	constexpr float Windup = .5f;
	After(At, [this]()
	{
		ADuckPlayerCharacter* Target = Aim();
		Way = Target ? FindRoad(*Target) : nullptr;
		if (!Way.IsValid()) return;
		WayOut = Way->GetFloor();
		Strike(ECrowPose::Gather, GatherTime);
		Way->Call(GatherTime + TravelTime);
		WarnFan(WayOut, FVector::ForwardVector, 130.f, 180.f, GatherTime + TravelTime);
		Cry(TEXT("SFX_ShadowCast"), 1.2f, .9f);
	});
	After(At + GatherTime, [this]()
	{
		if (!Way.IsValid()) return;
		const FVector From = GetActorLocation();
		const FVector To = WayOut + FVector(0., 0., UDuckCrowBody::HalfHeight);
		Body->SetGone(true);
		Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Stream, From, {To}, float(FMath::Max(200., FVector::Dist(From, To))) / TravelTime));
		MulticastSpawnVfx(From, Violet, 60.f, 260.f, .3f, EDuckVfxShape::SphereBurst);
		Cry(TEXT("SFX_PhantomStep"), .8f);
	});
	After(At + GatherTime + TravelTime, [this]()
	{
		if (!Body->IsGone()) return;
		const bool bBroken = !Way.IsValid() || !Way->IsStanding();
		Blink(WayOut);
		Body->SetGone(false);
		Aim();
		MulticastSpawnVfx(GetActorLocation(), Violet, 60.f, 300.f, .3f, EDuckVfxShape::SphereBurst);
		if (!bBroken) return;
		// The road ended under his feet.
		Strike(ECrowPose::Tumble);
		Cry(TEXT("SFX_DuckQuack"), .6f, 1.2f);
		Cry(TEXT("SFX_StoneSlam"), 1.4f, .8f);
		FinishAttack(2.6f);
	});
	After(At + GatherTime + TravelTime + .02f, [=, this]()
	{
		if (!Way.IsValid() || !Aim()) return;
		Strike(bRight ? ECrowPose::CutRight : ECrowPose::CutLeft, Windup);
		WarnFan(Feet(), GetActorForwardVector(), CutReach, CutAngle, Windup);
	});
	After(At + GatherTime + TravelTime + .02f + Windup, [this]()
	{
		if (!Way.IsValid()) return;
		Cry(TEXT("SFX_ScytheCut"), .7f);
		HitFan(Feet(), GetActorForwardVector(), CutReach, CutAngle, 190.f, .9f);
		Way.Reset();
	});
	return At + GatherTime + TravelTime + .02f + Windup;
}

float ADuckCrowKing::BeginPhase(int32 Phase)
{
	SetArena(uint8(Phase - 1));
	if (ADuckPlayerCharacter* Target = GetFocusTarget()) FaceNow(Target->GetActorLocation());
	Strike(ECrowPose::Roar, .7f);
	After(.7f, [this]()
	{
		Cry(TEXT("SFX_DuckQuack"), .38f, 1.3f);
		Cry(TEXT("SFX_GaleCast"), .6f);
		MulticastSpawnVfx(GetActorLocation(), Violet, 100.f, 900.f, .6f, EDuckVfxShape::ShockwaveRing);
	});
	return 1.6f;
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
	if (!bKeepRoads)
	{
		for (const auto& Road : Roads) if (Road.IsValid()) Road->Destroy();
		Roads.Reset();
	}
	Way.Reset();
}

FString ADuckCrowKing::DescribeAttack() const
{
	switch (GetCrowAttack())
	{
	case ECrowAttack::Chain: return TEXT("THREE CUTS  ·  THE LAST ONE COMES LATE");
	case ECrowAttack::Plant: return TEXT("FEATHER THROW  ·  BREAK THEM WHERE THEY STAND");
	case ECrowAttack::Road: return TEXT("FEATHER ROAD  ·  BREAK THE GLOWING FEATHER");
	case ECrowAttack::Lunge: return TEXT("LUNGE  ·  STEP ASIDE");
	case ECrowAttack::Clap: return TEXT("WING CLAP  ·  BACK OFF");
	default: return FString();
	}
}
