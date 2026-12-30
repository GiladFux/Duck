#include "World/DuckEventSites.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Core/DuckGameMode.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"

namespace
{
	const FLinearColor TroveGlow(0.56f, 0.12f, 1.f);
	const FLinearColor TrialGlow(1.f, 0.62f, 0.1f);

	UStaticMesh* LoadGameMesh(const TCHAR* Name)
	{
		const FString Package = FString(TEXT("/Game/Duck/Meshes/")) + Name;
		return FPackageName::DoesPackageExist(Package) ? LoadObject<UStaticMesh>(nullptr, *(Package + TEXT(".") + Name)) : nullptr;
	}

	/** Loads Name, or the stand-in at its own scale. */
	void SetModel(UStaticMeshComponent* Part, const TCHAR* Name, const TCHAR* StandIn, float StandInScale)
	{
		UStaticMesh* Mesh = LoadGameMesh(Name);
		if (!Mesh)
		{
			Mesh = LoadGameMesh(StandIn);
			Part->SetRelativeScale3D(FVector(StandInScale));
		}
		if (Mesh) Part->SetStaticMesh(Mesh);
	}

	UMaterialInterface* GlowMaterial(UObject* Outer, const FLinearColor& Color, float Strength, float Pulse = 0.f)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		auto* Glow = Base ? UMaterialInstanceDynamic::Create(Base, Outer) : nullptr;
		if (!Glow) return Base;
		Glow->SetVectorParameterValue(TEXT("Color"), Color * Strength);
		Glow->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Strength);
		Glow->SetScalarParameterValue(TEXT("PulseSpeed"), Pulse);
		return Glow;
	}

	void SetupDecoration(UStaticMeshComponent* Part, USceneComponent* Parent)
	{
		Part->SetupAttachment(Parent);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
	}

	UStaticMesh* BasicShape(const TCHAR* Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name));
	}
}

// ---------------------------------------------------------------------------
// Sites

ADuckEventSite::ADuckEventSite()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(190.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(InteractSphere);
	Beacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beacon"));
	SetupDecoration(Beacon, InteractSphere);
}

void ADuckEventSite::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckEventSite, State);
	DOREPLIFETIME(ADuckEventSite, bWaiting);
	DOREPLIFETIME(ADuckEventSite, Title);
	DOREPLIFETIME(ADuckEventSite, Hint);
	DOREPLIFETIME(ADuckEventSite, Detail);
}

void ADuckEventSite::BeginPlay()
{
	Super::BeginPlay();
	Beacon->SetStaticMesh(BasicShape(TEXT("Cylinder")));
	Beacon->SetMaterial(0, GlowMaterial(this, Glow, 1.8f, 2.f));
	Beacon->SetRelativeLocation(FVector(0.f, 0.f, 420.f));
	Beacon->SetRelativeScale3D(FVector(0.08f, 0.08f, 4.2f));
	Beacon->SetVisibility(State == EDuckEventState::Idle);
}

void ADuckEventSite::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	StateAge += DeltaTime;
}

void ADuckEventSite::SetState(EDuckEventState NewState)
{
	if (!HasAuthority() || State == NewState) return;
	State = NewState;
	OnRep_State();
	ForceNetUpdate();
}

void ADuckEventSite::OnRep_State()
{
	Beacon->SetVisibility(State == EDuckEventState::Idle);
	if (!HasActorBegunPlay()) return;
	StateAge = 0.f;
	PlayState();
}

bool ADuckEventSite::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return State == EDuckEventState::Idle && Interactor && !Interactor->IsDead();
}

FText ADuckEventSite::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return FText::FromString(bWaiting ? Title + TEXT(" \u00b7 Finish the other event first") : FString(TEXT("[E] ")) + Verb);
}

void ADuckEventSite::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	if (!HasAuthority() || !CanInteract_Implementation(Interactor)) return;
	if (auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>()) Mode->StageEvents->StartAt(this);
}

// ---------------------------------------------------------------------------
// Cursed Trove

ADuckCursedTrove::ADuckCursedTrove()
{
	Type = EDuckStageEvent::CursedTrove;
	Verb = TEXT("Open the Cursed Trove \u00b7 Free");
	Glow = TroveGlow;
	LidHinge = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
	LidHinge->SetupAttachment(InteractSphere);
	Lid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lid"));
	SetupDecoration(Lid, LidHinge);
	Lid->SetCastShadow(true);
}

void ADuckCursedTrove::BeginPlay()
{
	Super::BeginPlay();
	constexpr float StandInScale = 1.75f;
	const bool bModel = LoadGameMesh(TEXT("SM_DuckCursedTrove")) && LoadGameMesh(TEXT("SM_DuckCursedTroveLid"));
	SetModel(Body, bModel ? TEXT("SM_DuckCursedTrove") : TEXT(""), TEXT("SM_CursedChest_Base"), StandInScale);
	SetModel(Lid, bModel ? TEXT("SM_DuckCursedTroveLid") : TEXT(""), TEXT("SM_CursedChest_Lid"), StandInScale);
	LidHinge->SetRelativeLocation(bModel ? FVector(-74.f, 0.f, 112.f) : FVector(-37.f, 0.f, 56.f) * StandInScale);
	StateAge = 100.f;
}

void ADuckCursedTrove::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Alpha = State == EDuckEventState::Idle ? 0.f : FMath::Clamp(StateAge / 0.7f, 0.f, 1.f);
	const float Open = Alpha <= 0.f ? 0.f : 1.f - FMath::Pow(1.f - Alpha, 3.f) * FMath::Cos(Alpha * PI * 1.5f);
	// It rattles now and then while closed.
	const double Time = GetWorld()->GetTimeSeconds();
	const float Rattle = State == EDuckEventState::Idle ? 2.6f * FMath::Max(0., FMath::Sin(Time * 1.7) - 0.8) * 5. * FMath::Abs(FMath::Sin(Time * 31.)) : 0.f;
	LidHinge->SetRelativeRotation(FRotator(FMath::Clamp(100.f * Open, 0.f, 108.f) + Rattle, 0.f, 0.f));
}

void ADuckCursedTrove::PlayState()
{
	if (State != EDuckEventState::Active) return;
	const FVector At = GetActorLocation();
	ADuckVfxBurst::SpawnBurst(GetWorld(), At + FVector(0.f, 0.f, 20.f), TroveGlow, 60.f, 900.f, 0.8f, EDuckVfxShape::ShockwaveRing);
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_VoidImplosionBurst.NS_VoidImplosionBurst"), At + FVector(0.f, 0.f, 110.f), FRotator::ZeroRotator, FVector(1.5f));
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_BigChestOpen.SFX_BigChestOpen"), At, 1.f, 0.85f);
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast"), At, 0.9f, 0.7f);
}

// ---------------------------------------------------------------------------
// Trial

ADuckTrialBell::ADuckTrialBell()
{
	Type = EDuckStageEvent::Trial;
	Verb = TEXT("Ring the Trial Bell");
	Glow = TrialGlow;
	Ring = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Ring"));
	SetupDecoration(Ring, InteractSphere);
	Ring->SetUsingAbsoluteLocation(true);
	Ring->SetUsingAbsoluteRotation(true);
}

void ADuckTrialBell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckTrialBell, RingRadius);
}

void ADuckTrialBell::BeginPlay()
{
	Super::BeginPlay();
	SetModel(Body, TEXT("SM_DuckTrialBell"), TEXT("SM_Loot_AnchorBell"), 2.6f);
	StateAge = 100.f;
	if (State == EDuckEventState::Active) BuildRing();
}

void ADuckTrialBell::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// The whole stand shivers when struck.
	const float Swing = State == EDuckEventState::Idle ? 0.f : FMath::Exp(-StateAge * 2.4f) * 3.5f * FMath::Sin(StateAge * 26.f);
	Body->SetRelativeRotation(FRotator(0.f, 0.f, Swing));
	if (State != EDuckEventState::Active && Ring->GetInstanceCount() > 0) Ring->ClearInstances();
}

void ADuckTrialBell::PlayState()
{
	const FVector At = GetActorLocation();
	if (State == EDuckEventState::Active)
	{
		ADuckVfxBurst::SpawnBurst(GetWorld(), At + FVector(0.f, 0.f, 20.f), TrialGlow, 60.f, RingRadius > 0.f ? RingRadius : 800.f, 0.9f, EDuckVfxShape::ShockwaveRing);
		UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_ShrineActivate.SFX_ShrineActivate"), At, 1.f, 0.8f);
		UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime"), At, 1.f, 0.6f);
		BuildRing();
	}
	else if (State == EDuckEventState::Won)
	{
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"), At + FVector(0.f, 0.f, 120.f), FRotator::ZeroRotator, FVector(1.6f));
		UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_SynergyTrigger.SFX_SynergyTrigger"), At);
	}
}

void ADuckTrialBell::BuildRing()
{
	Ring->ClearInstances();
	TActorIterator<ADuckWorldBuilder> Land(GetWorld());
	if (RingRadius <= 0.f || !Land) return;
	Ring->SetStaticMesh(BasicShape(TEXT("Cube")));
	Ring->SetMaterial(0, GlowMaterial(this, TrialGlow, 2.6f, 1.6f));

	// Short glowing strips laid on the ground, with a taller mark every eighth.
	constexpr int32 Strips = 112;
	const FVector Center = GetActorLocation();
	TArray<FVector> Points;
	for (int32 I = 0; I < Strips; ++I)
	{
		const FVector2D XY = FVector2D(Center) + FVector2D(RingRadius, 0.).GetRotated(I * 360. / Strips);
		FVector Normal;
		Points.Emplace(XY, Land->SampleNearZ(FVector(XY, Center.Z), -500.f, Normal));
	}
	for (int32 I = 0; I < Strips; ++I)
	{
		const FVector From = Points[I];
		const FVector To = Points[(I + 1) % Strips];
		if (From.Z < ADuckWorldBuilder::MinLandZ || To.Z < ADuckWorldBuilder::MinLandZ || FMath::Abs(From.Z - To.Z) > 160.) continue;
		Ring->AddInstance(FTransform((To - From).Rotation(), (From + To) * 0.5 + FVector(0., 0., 7.), FVector(FVector::Dist(From, To) * 0.0082, 0.09, 0.05)), true);
		if (I % 8 == 0) Ring->AddInstance(FTransform(FRotator(0., I * 360. / Strips, 0.), From + FVector(0., 0., 45.), FVector(0.11, 0.11, 0.9)), true);
	}
}

void ADuckTrialBell::MulticastCaught_Implementation(FVector Location, int32 Order)
{
	ADuckVfxBurst::SpawnBurst(GetWorld(), Location, TrialGlow, 20.f, 190.f, 0.4f, EDuckVfxShape::SphereBurst);
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"), Location, FRotator::ZeroRotator, FVector(0.8f));
	// Each catch rings a step higher.
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup"), Location, 0.9f, 0.9f + 0.06f * Order, 0.f);
}

ADuckTrialFeather::ADuckTrialFeather()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRootComponent(Mesh);
	Beacon = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beacon"));
	SetupDecoration(Beacon, Mesh);
	Beacon->SetUsingAbsoluteScale(true);
	Beacon->SetUsingAbsoluteRotation(true);
}

void ADuckTrialFeather::BeginPlay()
{
	Super::BeginPlay();
	SetModel(Mesh, TEXT("SM_DuckTrialFeather"), TEXT("SM_Loot_PhantomFeather"), 1.5f);
	MeshScale = Mesh->GetRelativeScale3D().X;
	Beacon->SetStaticMesh(BasicShape(TEXT("Cylinder")));
	Beacon->SetMaterial(0, GlowMaterial(this, TrialGlow, 2.6f, 2.f));
	Beacon->SetWorldLocation(GetActorLocation() + FVector(0.f, 0.f, 330.f));
	Beacon->SetWorldScale3D(FVector(0.05f, 0.05f, 4.f));
	Age = GetActorLocation().X * 0.01f;
}

void ADuckTrialFeather::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Age += DeltaTime;
	// The root turns in place. Its replicated location never moves.
	Mesh->SetRelativeRotation(FRotator(0.f, FMath::Fmod(Age * 110.f, 360.f), 12.f * FMath::Sin(Age * 2.2f)));
	Mesh->SetRelativeScale3D(FVector(MeshScale * (1.f + 0.07f * FMath::Sin(Age * 3.6f))));
}

// ---------------------------------------------------------------------------
// The rival's rift

ADuckRivalRift::ADuckRivalRift()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surface"));
	Corona = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Corona"));
	Rim = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rim"));
	for (UStaticMeshComponent* Part : {Surface.Get(), Corona.Get(), Rim.Get()})
	{
		SetupDecoration(Part, Root);
		Part->SetRelativeScale3D(FVector(0.8f));
	}
	// The parts of the boss rift have their middle at 330 cm, the rune ring has it in its origin.
	for (UStaticMeshComponent* Part : {Surface.Get(), Corona.Get()}) Part->SetRelativeLocation(FVector(0.f, 0.f, 165.f - 330.f * 0.8f));
	Rim->SetRelativeLocation(FVector(0.f, 0.f, 165.f));
}

void ADuckRivalRift::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckRivalRift, bClosing);
}

void ADuckRivalRift::BeginPlay()
{
	Super::BeginPlay();
	const FLinearColor Color(1.f, 0.3f, 0.12f);
	Surface->SetStaticMesh(LoadGameMesh(TEXT("SM_RiftSurface")));
	Corona->SetStaticMesh(LoadGameMesh(TEXT("SM_RiftCorona")));
	Rim->SetStaticMesh(LoadGameMesh(TEXT("SM_RiftRingOuter")));
	for (UStaticMeshComponent* Part : {Surface.Get(), Corona.Get()})
	{
		if (!Part->GetStaticMesh()) continue;
		auto* Swirl = Part->CreateDynamicMaterialInstance(0, Part->GetMaterial(0));
		Swirl->SetVectorParameterValue(TEXT("PortalColor"), FLinearColor(1.f, 0.13f, 0.03f));
		Swirl->SetVectorParameterValue(TEXT("AccentColor"), FLinearColor(1.f, 0.62f, 0.16f));
		Swirl->SetScalarParameterValue(TEXT("SpinSpeed"), 2.6f);
	}
	Rim->SetCustomPrimitiveDataVector4(0, FVector4(1., 0.2, 0.05, 1.2));
	SetActorScale3D(FVector(0.01f));
	if (bClosing) return;
	ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation() + FVector(0.f, 0.f, 20.f), Color, 30.f, 360.f, 0.6f, EDuckVfxShape::ShockwaveRing);
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_RuneCast.SFX_RuneCast"), GetActorLocation(), 1.f, 0.7f);
}

void ADuckRivalRift::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Size = FMath::FInterpTo(Size, bClosing ? 0.f : 1.f, DeltaTime, bClosing ? 9.f : 4.f);
	SetActorScale3D(FVector(FMath::Max(0.01f, Size)));
	Rim->AddRelativeRotation(FRotator(0.f, 0.f, 60.f * DeltaTime));
}

void ADuckRivalRift::Close()
{
	if (!HasAuthority() || bClosing) return;
	bClosing = true;
	OnRep_Closing();
	ForceNetUpdate();
	SetLifeSpan(1.2f);
}

void ADuckRivalRift::OnRep_Closing()
{
	const FVector At = GetActorLocation() + FVector(0.f, 0.f, 120.f);
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_VoidImplosionBurst.NS_VoidImplosionBurst"), At, FRotator::ZeroRotator, FVector(1.f));
	UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"), At, 1.f, 0.6f);
}
