#include "Boss/DuckBossBlock.h"
#include "Boss/DuckDuelBoss.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Net/UnrealNetwork.h"

namespace DuckBlock
{
	const TCHAR* MeshPath(EDuckBossBlock Kind)
	{
		switch (Kind)
		{
		case EDuckBossBlock::IceWall: return TEXT("/Game/Duck/Meshes/SM_Rook2_Wall.SM_Rook2_Wall");
		case EDuckBossBlock::Merlon: return TEXT("/Game/Duck/Meshes/SM_Rook2_Merlon.SM_Rook2_Merlon");
		case EDuckBossBlock::Spouts: return TEXT("/Game/Duck/Meshes/SM_CalderaKing_Spouts.SM_CalderaKing_Spouts");
		default: return TEXT("/Game/Duck/Meshes/SM_CalderaKing_Boulder.SM_CalderaKing_Boulder");
		}
	}
	const TCHAR* ShardPath(EDuckBossBlock Kind, bool bBright)
	{
		if (Kind == EDuckBossBlock::Boulder) return bBright ? TEXT("/Game/Duck/Materials/Instances/MI_KingLava.MI_KingLava") : TEXT("/Game/Duck/Materials/Instances/MI_KingRock.MI_KingRock");
		if (Kind == EDuckBossBlock::Merlon) return TEXT("/Game/Duck/Materials/Instances/MI_RookPale.MI_RookPale");
		return bBright ? TEXT("/Game/Duck/Materials/Instances/MI_RookSnow.MI_RookSnow") : TEXT("/Game/Duck/Materials/Instances/MI_RookIce.MI_RookIce");
	}
}

ADuckBossBlock::ADuckBossBlock()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Solid = CreateDefaultSubobject<UBoxComponent>(TEXT("Solid"));
	Solid->SetupAttachment(RootComponent);
	Solid->SetCollisionObjectType(ECC_WorldStatic);
	Solid->SetCollisionResponseToAllChannels(ECR_Block);
	Solid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Solid->SetGenerateOverlapEvents(false);
	Solid->SetCanEverAffectNavigation(false);
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(RootComponent);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ADuckBossBlock::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckBossBlock, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckBossBlock, From, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckBossBlock, Seconds, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckBossBlock, Height, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckBossBlock, StartTime, COND_InitialOnly);
	DOREPLIFETIME(ADuckBossBlock, State);
}

FVector ADuckBossBlock::HalfSize(EDuckBossBlock Kind)
{
	return Kind == EDuckBossBlock::IceWall ? FVector(44., 216., 160.) : Kind == EDuckBossBlock::Boulder ? FVector(125., 125., 68.) : FVector(48., 48., 48.);
}

ADuckBossBlock* ADuckBossBlock::Begin(ADuckDuelBoss& Boss, EDuckBossBlock InKind, const FVector& Place, float Yaw)
{
	UWorld* World = Boss.GetWorld();
	auto* Block = World->SpawnActorDeferred<ADuckBossBlock>(StaticClass(), FTransform(FRotator(0.f, Yaw, 0.f), Place), &Boss, &Boss, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Block->Kind = InKind;
	Block->StartTime = World->GetTimeSeconds();
	return Block;
}

ADuckBossBlock* ADuckBossBlock::Raise(ADuckDuelBoss& Boss, const FVector& Floor, float Yaw, float Delay, float InLasts)
{
	ADuckBossBlock* Block = Begin(Boss, EDuckBossBlock::IceWall, Floor, Yaw);
	Block->Seconds = Delay + RiseSeconds;
	Block->Lasts = InLasts;
	Block->FinishSpawning(Block->GetActorTransform());
	return Block;
}

ADuckBossBlock* ADuckBossBlock::Spout(ADuckDuelBoss& Boss, const FVector& Floor, float Yaw)
{
	ADuckBossBlock* Block = Begin(Boss, EDuckBossBlock::Spouts, Floor, Yaw);
	Block->Seconds = SpoutRise;
	Block->Lasts = .3f;
	Block->FinishSpawning(Block->GetActorTransform());
	return Block;
}

ADuckBossBlock* ADuckBossBlock::Throw(ADuckDuelBoss& Boss, EDuckBossBlock InKind, const FVector& InFrom, const FVector& Floor, float InSeconds, float InHeight, float InLasts, TFunction<void()> InLanded)
{
	ADuckBossBlock* Block = Begin(Boss, InKind, Floor, FMath::FRandRange(0.f, 360.f));
	Block->From = InFrom;
	Block->Seconds = InSeconds;
	Block->Height = InHeight;
	Block->Lasts = InLasts;
	Block->Landed = MoveTemp(InLanded);
	Block->FinishSpawning(Block->GetActorTransform());
	return Block;
}

TArray<ADuckBossBlock*> ADuckBossBlock::Of(const ADuckDuelBoss& Boss, EDuckBossBlock InKind)
{
	TArray<ADuckBossBlock*> Found;
	for (TActorIterator<ADuckBossBlock> It(Boss.GetWorld()); It; ++It) if (It->GetOwner() == &Boss && It->Kind == InKind && !It->IsBroken()) Found.Add(*It);
	Found.StableSort([](const ADuckBossBlock& A, const ADuckBossBlock& B) { return A.StartTime < B.StartTime; });
	return Found;
}

float ADuckBossBlock::GetAge() const
{
	const AGameStateBase* Game = GetWorld()->GetGameState();
	return FMath::Max(0.f, float((Game && !HasAuthority() ? Game->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - StartTime));
}

void ADuckBossBlock::BeginPlay()
{
	Super::BeginPlay();
	const FVector Half = HalfSize(Kind);
	Solid->SetBoxExtent(Half);
	Solid->SetRelativeLocation(FVector(0., 0., Half.Z));
	if (GetNetMode() != NM_DedicatedServer) Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, DuckBlock::MeshPath(Kind)));
	Mesh->SetVisibility(false);
	ShowState();
}

void ADuckBossBlock::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Age = GetAge();
	if (Kind == EDuckBossBlock::Spouts)
	{
		const float Up = IsBroken() ? 1.f - FMath::Min(1.f, (ShardAge += DeltaTime) / .35f) : FMath::Min(1.f, Age / SpoutRise);
		Mesh->SetRelativeLocation(FVector(0., 0., -330. * FMath::Square(1.f - Up)));
		Mesh->SetRelativeScale3D(FVector(1., 1., (.75f + .25f * Up) * (1.f + .08f * FMath::Sin(Age * 40.f))));
		Mesh->SetVisibility(Up > 0.f);
		if (HasAuthority() && Age > Seconds + Lasts) Shatter();
		return;
	}
	if (State == EDuckBlockState::Coming)
	{
		const bool bWall = Kind == EDuckBossBlock::IceWall;
		const float X = FMath::Clamp(bWall ? (Age - Seconds + RiseSeconds) / RiseSeconds : Age / Seconds, 0.f, 1.f);
		if (bWall) Mesh->SetRelativeLocation(FVector(0., 0., -350. * FMath::Square(1.f - X)));
		else
		{
			const FVector Lift(0., 0., Kind == EDuckBossBlock::Merlon ? 50. : 0.);
			Mesh->SetWorldLocationAndRotation(FMath::Lerp(FVector(From), GetActorLocation() + Lift, X) + FVector(0., 0., 4. * X * (1. - X) * Height),
				GetActorRotation() + FRotator(-420.f * (1.f - X), 0.f, 0.f));
		}
		Mesh->SetVisibility(X > 0.f || !bWall);
		if (HasAuthority() && Age >= Seconds) Settle();
		return;
	}
	if (State == EDuckBlockState::Standing)
	{
		if (HasAuthority() && Age > Seconds + Lasts) Shatter();
		return;
	}
	if (!Shards) return;
	ShardAge += DeltaTime;
	const FVector Half = HalfSize(Kind);
	for (int32 I = 0; I < ShardSpeeds.Num(); ++I)
	{
		FTransform Piece;
		Shards->GetInstanceTransform(I, Piece);
		ShardSpeeds[I].Z -= 1900. * DeltaTime;
		FVector Place = Piece.GetLocation() + ShardSpeeds[I] * DeltaTime;
		if (Place.Z < 12.) { Place.Z = 12.; ShardSpeeds[I] = FVector(ShardSpeeds[I].X * .6, ShardSpeeds[I].Y * .6, FMath::Abs(ShardSpeeds[I].Z) * .3); }
		const float Left = FMath::Clamp((.95f - ShardAge) / .4f, .001f, 1.f);
		const double Size = Half.Z * .0042 * (1. + .5 * (I % 3)) * Left;
		Shards->UpdateInstanceTransform(I, FTransform(Piece.GetRotation() * FRotator(300.f * DeltaTime, 210.f * DeltaTime, 0.f).Quaternion(), Place, FVector(Size, Size * 1.5, Size * .8)), false, I + 1 == ShardSpeeds.Num(), true);
	}
}

void ADuckBossBlock::Settle()
{
	if (Landed)
	{
		const TFunction<void()> Work = MoveTemp(Landed);
		Work();
		if (IsBroken() || !IsValid(this)) return;
	}
	if (Kind == EDuckBossBlock::Merlon) { Shatter(); return; }
	if (!MakeRoom())
	{
		// Better no wall than a player in it.
		Crowded += GetWorld()->GetDeltaSeconds();
		if (Crowded > .8f) Shatter();
		return;
	}
	State = EDuckBlockState::Standing;
	ShowState();
	ForceNetUpdate();
}

bool ADuckBossBlock::MakeRoom()
{
	bool bFree = true;
	const FVector Half = HalfSize(Kind);
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const UCapsuleComponent* Capsule = It->GetCapsuleComponent();
		const double Thick = Capsule->GetScaledCapsuleRadius() + 6.;
		const FVector At = GetActorTransform().InverseTransformPosition(It->GetActorLocation());
		if (FMath::Abs(At.X) > Half.X + Thick || FMath::Abs(At.Y) > Half.Y + Thick || At.Z - Capsule->GetScaledCapsuleHalfHeight() > Half.Z * 2. || At.Z < -50.) continue;
		bFree = false;
		const auto* Player = Cast<ADuckPlayerCharacter>(*It);
		if (!Player || Crowded > 0.f) continue;
		// Out over the nearer long side
		const FVector Out = GetActorForwardVector() * (At.X >= 0. ? 1. : -1.);
		It->LaunchCharacter(Out * 620. + FVector(0., 0., 260.), true, true);
	}
	return bFree;
}

void ADuckBossBlock::Shatter()
{
	if (!HasAuthority() || IsBroken()) return;
	State = EDuckBlockState::Broken;
	Landed = nullptr;
	ShowState();
	ForceNetUpdate();
	SetLifeSpan(1.f);
}

void ADuckBossBlock::ShowState()
{
	if (!HasActorBegunPlay() && !IsActorBeginningPlay()) return;
	Solid->SetCollisionEnabled(IsStanding() ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (GetNetMode() == NM_DedicatedServer || Kind == EDuckBossBlock::Spouts) return;
	if (IsStanding())
	{
		Mesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator::ZeroRotator);
		Mesh->SetVisibility(true);
	}
	if (!IsBroken() || Shards) return;
	const FVector Middle = GetActorTransform().InverseTransformPosition(Mesh->GetComponentLocation());
	const bool bSeen = Mesh->IsVisible();
	Mesh->SetVisibility(false);
	if (!bSeen) return;
	Shards = NewObject<UInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
	Shards->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Shards->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, DuckBlock::ShardPath(Kind, false)));
	Shards->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shards->SetupAttachment(RootComponent);
	Shards->RegisterComponent();
	const FVector Half = HalfSize(Kind);
	FRandomStream Chance(GetUniqueID());
	for (int32 I = 0; I < 16; ++I)
	{
		const FVector Spot(Chance.FRandRange(-1.f, 1.f), Chance.FRandRange(-1.f, 1.f), Chance.FRandRange(0.f, 2.f));
		Shards->AddInstance(FTransform(FRotator(Chance.FRandRange(0.f, 360.f), Chance.FRandRange(0.f, 360.f), 0.f), Middle + Spot * Half, FVector(.3)));
		ShardSpeeds.Add(FVector(Spot.X * 520., Spot.Y * 420., 260. + 330. * Chance.FRand()));
	}
}
