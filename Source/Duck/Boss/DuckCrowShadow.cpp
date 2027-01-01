#include "Boss/DuckCrowShadow.h"
#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowKingShared.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"

namespace
{
	const FLinearColor WheelRed(1.f, .035f, .05f);
	const FLinearColor IslandLight(1.f, .90f, .80f);

	double ServerNow(const AActor& Actor)
	{
		const AGameStateBase* State = Actor.GetWorld()->GetGameState();
		return State && !Actor.HasAuthority() ? State->GetServerWorldTimeSeconds() : Actor.GetWorld()->GetTimeSeconds();
	}

	void PutAll(UInstancedStaticMeshComponent* Mesh, const TArray<FTransform>& Places)
	{
		if (Mesh->GetInstanceCount() != Places.Num())
		{
			Mesh->ClearInstances();
			Mesh->AddInstances(Places, false, true);
		}
		else if (!Places.IsEmpty()) Mesh->BatchUpdateInstancesTransforms(0, Places, true, true, true);
	}

	UInstancedStaticMeshComponent* AddMany(AActor& Owner, UStaticMesh* Mesh, UMaterialInterface* Skin)
	{
		auto* Many = NewObject<UInstancedStaticMeshComponent>(&Owner, NAME_None, RF_Transient);
		Many->SetMobility(EComponentMobility::Movable);
		Many->SetStaticMesh(Mesh);
		Many->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Many->SetCanEverAffectNavigation(false);
		Many->SetCastShadow(false);
		if (Skin) for (int32 Slot = 0; Slot < FMath::Max(1, Many->GetNumMaterials()); ++Slot) Many->SetMaterial(Slot, Skin);
		Many->SetupAttachment(Owner.GetRootComponent());
		Many->RegisterComponent();
		return Many;
	}

	UMaterialInstanceDynamic* MakeGlow(AActor& Owner)
	{
		auto* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		return Base ? UMaterialInstanceDynamic::Create(Base, &Owner) : nullptr;
	}

	void SetGlow(UMaterialInstanceDynamic* Glow, const FLinearColor& Color, float Level)
	{
		if (!Glow) return;
		Glow->SetVectorParameterValue(TEXT("Color"), Color);
		Glow->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Level);
	}

	UStaticMesh* LoadShape(const TCHAR* Name) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Name, Name)); }
	float SoftStep(float From, float To, float X) { X = FMath::Clamp((X - From) / (To - From), 0.f, 1.f); return X * X * (3.f - 2.f * X); }
}

// ---------------------------------------------------------------- The scythe between the two

ADuckCrowScythe::ADuckCrowScythe()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADuckCrowScythe::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckCrowScythe, Toss);
}

void ADuckCrowScythe::BeginPlay()
{
	using namespace DuckCrow;
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	Glow = MakeGlow(*this);
	Line = AddMany(*this, LoadShape(TEXT("Cube")), Glow);
	Arcs = AddMany(*this, LoadPart(TEXT("Slash")), nullptr);
	Blade = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Blade->SetMobility(EComponentMobility::Movable);
	Blade->SetStaticMesh(LoadPart(TEXT("Blade")));
	Blade->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Blade->SetupAttachment(RootComponent);
	Blade->RegisterComponent();
	Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetCastShadows(false);
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(0.f);
	Light->SetAttenuationRadius(900.f);
	Light->SetLightColor(WheelRed);
	Light->SetupAttachment(RootComponent);
	Light->RegisterComponent();
	Draw();
}

float ADuckCrowScythe::GetAge() const { return FMath::Max(0.f, float(ServerNow(*this) - Toss.Start)); }
bool ADuckCrowScythe::IsFlying() const { return Toss.From && GetAge() > Toss.Windup && GetAge() < Toss.Windup + Toss.Flight; }

void ADuckCrowScythe::Throw(AActor& InFrom, AActor& InTo, float InWindup, float InFlight)
{
	Toss.From = &InFrom;
	Toss.To = &InTo;
	Toss.Start = GetWorld()->GetTimeSeconds();
	Toss.Windup = InWindup;
	Toss.Flight = InFlight;
	Touched.Reset();
	ForceNetUpdate();
}

bool ADuckCrowScythe::GetLine(FVector& A, FVector& B) const
{
	if (!Toss.From || !Toss.To) return false;
	const FVector Low(0., 0., UDuckCrowBody::HalfHeight);
	A = Toss.From->GetActorLocation() - Low;
	B = Toss.To->GetActorLocation() - Low;
	return true;
}

bool ADuckCrowScythe::Touches(const ADuckPlayerCharacter& Player, float DeltaTime)
{
	FVector A, B;
	if (!IsFlying() || Touched.Contains(&Player) || !GetLine(A, B)) return false;
	const double X = (GetAge() - Toss.Windup) / Toss.Flight, Was = FMath::Max(0., X - DeltaTime / Toss.Flight);
	const FVector Way = (B - A).GetSafeNormal() * 110.;
	const FVector Lift(0., 0., 70.);
	if (!Player.IsBodyTouchedBy(FMath::Lerp(A, B, Was) - Way + Lift, FMath::Lerp(A, B, X) + Way + Lift, HalfWidth - 36.f)) return false;
	Touched.Add(&Player);
	return !GetWorld()->LineTraceTestByObjectType(FMath::Lerp(A, B, X) + FVector(0., 0., 120.), Player.GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic));
}

void ADuckCrowScythe::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GetNetMode() != NM_DedicatedServer) Draw();
}

void ADuckCrowScythe::Draw()
{
	FVector A, B;
	const bool bLine = GetLine(A, B);
	Line->SetVisibility(bLine);
	Blade->SetVisibility(IsFlying());
	Arcs->SetVisibility(IsFlying());
	Light->SetIntensity(IsFlying() ? 55.f : 0.f);
	if (!bLine) return;
	const float Age = GetAge();
	const FVector Way = (B - A).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector), Side(-Way.Y, Way.X, 0.);
	const FRotator Facing(0.f, float(Way.Rotation().Yaw), 0.f);
	const double Long = FVector::Dist(A, B);
	const double Ready = FMath::Clamp(Age / FMath::Max(.01f, Toss.Windup), 0.f, 1.f), Flown = FMath::Clamp((Age - Toss.Windup) / FMath::Max(.01f, Toss.Flight), 0.f, 1.f);

	// Edges all the way; between them arrowheads run from hand to hand. What the wheel has left behind goes dark.
	TArray<FTransform> Bars;
	constexpr int32 Pieces = 24;
	for (int32 I = 0; I < Pieces; ++I)
	{
		const double At = (I + .5) / Pieces;
		const bool bPast = At < Flown;
		const FVector Place = FMath::Lerp(A, B, At) + FVector(0., 0., 6.);
		const FVector Edge(Long / Pieces / 100., bPast ? .03 : .09, .05);
		for (double S : {-1., 1.}) Bars.Add(FTransform(Facing, Place + Side * S * HalfWidth, Edge));
		const double Run = FMath::Frac(At * 6. - Age * 1.6);
		const double Lit = bPast || At > Ready ? .02 : .05 + .17 * (1. - Run);
		for (double S : {-1., 1.}) Bars.Add(FTransform(FRotator(0.f, Facing.Yaw + 90.f + 38.f * float(S), 0.f), Place + Side * S * 38., FVector(.95, Lit, .04)));
	}
	PutAll(Line, Bars);
	const float Heat = Flown > 0. ? .55f : SoftStep(.55f, 1.f, float(Ready));
	SetGlow(Glow, FMath::Lerp(FLinearColor(.72f, .05f, .9f), WheelRed, Heat), FMath::Lerp(1.1f, 2.6f, Heat));
	if (!IsFlying()) return;

	// A wheel as tall as he is, sawing along the floor
	const FVector Hub = FMath::Lerp(A, B, Flown) + FVector(0., 0., 262.);
	const double Spin = Age * 21.;
	const FTransform Wheel(FQuat(FVector::UpVector, FMath::DegreesToRadians(Facing.Yaw)) * FQuat(FVector::RightVector, Spin), Hub);
	Blade->SetWorldTransform(FTransform(FQuat::Identity, FVector(0., 0., -68. * 1.35), FVector(1.35)) * Wheel);
	TArray<FTransform> Rings;
	for (int32 I = 0; I < 3; ++I)
	{
		const FQuat Flat(FVector::ForwardVector, UE_HALF_PI);
		Rings.Add(FTransform(FQuat(FVector::RightVector, I * UE_TWO_PI / 3.) * Flat, FVector::ZeroVector, FVector(2.6 - .25 * I, 2.6 - .25 * I, 4.)) * Wheel);
	}
	PutAll(Arcs, Rings);
	Light->SetWorldLocation(Hub);
}

// ---------------------------------------------------------------- The flood

ADuckCrowGloom::ADuckCrowGloom()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADuckCrowGloom::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckCrowGloom, Spots, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowGloom, StartTime, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowGloom, Home, COND_InitialOnly);
}

float ADuckCrowGloom::GetAge() const { return FMath::Max(0.f, float(ServerNow(*this) - StartTime)); }

FVector ADuckCrowGloom::GetIsland(int32 Index, float Age, float& Radius) const
{
	int32 Next = 0;
	while (Next < Bites - 1 && Age > BiteTimes[Next] + .2f) ++Next;
	const int32 Last = FMath::Max(0, Next - 1);
	// It lies still for a moment before each bite.
	const float X = Next ? SoftStep(BiteTimes[Last] + .2f, BiteTimes[Next] - .5f, Age) : 1.f;
	Radius = FMath::Lerp(Radii[Last], Radii[Next], X) * SoftStep(0.f, .35f, Age);
	return FMath::Lerp(FVector(Spots[Index * Bites + Last]), FVector(Spots[Index * Bites + Next]), double(X));
}

bool ADuckCrowGloom::IsLit(const FVector& Feet, float Margin) const
{
	const float Age = GetAge();
	for (int32 I = 0; I < GetIslands(); ++I)
	{
		float Radius;
		const FVector Middle = GetIsland(I, Age, Radius);
		if (FVector::Dist2D(Feet, Middle) < Radius + Margin) return true;
	}
	return false;
}

void ADuckCrowGloom::BeginPlay()
{
	using namespace DuckCrow;
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	if (auto* Plume = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/Instances/MI_CrowPlume.MI_CrowPlume"))) Skin = UMaterialInstanceDynamic::Create(Plume, this);
	Glow = MakeGlow(*this);
	SetGlow(Glow, IslandLight, 2.6f);
	Carpet = AddMany(*this, LoadShape(TEXT("Cone")), Skin);
	Rims = AddMany(*this, LoadShape(TEXT("Cube")), Glow);
	for (int32 I = 0; I < GetIslands(); ++I)
	{
		auto* Lamp = NewObject<USpotLightComponent>(this, NAME_None, RF_Transient);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetRelativeRotation(FRotator(-90.f, 0.f, 0.f));
		Lamp->SetCastShadows(false);
		Lamp->SetAttenuationRadius(2600.f);
		Lamp->bUseInverseSquaredFalloff = false;
		Lamp->LightFalloffExponent = 1.2f;
		Lamp->SetIntensityUnits(ELightUnits::Unitless);
		Lamp->SetIntensity(0.f);
		Lamp->SetLightColor(IslandLight);
		Lamp->SetupAttachment(RootComponent);
		Lamp->RegisterComponent();
		Lamps.Add(Lamp);
	}

	// Rows like tiles on a roof, each shifted by half a thorn
	FVector Center = GetActorLocation();
	for (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It; ++It) Center = It->BossArenaCenter - FVector(0., 0., 140.);
	constexpr double Gap = 232.;
	const int32 Rows = FMath::CeilToInt(Reach / (Gap * .866));
	for (int32 Row = -Rows; Row <= Rows; ++Row) for (int32 K = -Rows; K <= Rows; ++K)
	{
		FVector Root = Center + FVector(Row * Gap * .866, (K + (Row & 1 ? .5 : 0.)) * Gap, 0.);
		if (FVector::Dist2D(Root, Center) > Reach) continue;
		FHitResult Hit;
		if (!GetWorld()->LineTraceSingleByObjectType(Hit, Root + FVector(0., 0., 150.), Root - FVector(0., 0., 150.), FCollisionObjectQueryParams(ECC_WorldStatic)) || Hit.bStartPenetrating) continue;
		Root.Z = Hit.ImpactPoint.Z - 1.;
		const int32 Seed = Row * 131 + K * 37;
		Thorns.Add({Root, .55f + .45f * FMath::Abs(FMath::Sin(Seed * 1.7f)), FMath::Frac(Seed * .618034f) * UE_TWO_PI});
	}
	Draw();
}

void ADuckCrowGloom::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GetNetMode() != NM_DedicatedServer) Draw();
}

void ADuckCrowGloom::Draw()
{
	const float Age = GetAge();
	// How near the next bite is, and how fresh the last one
	float Dread = 0.f, Bite = 0.f;
	for (float At : BiteTimes)
	{
		if (Age < At) { Dread = SoftStep(At - .95f, At, Age); break; }
		Bite = Age < At + .07f ? SoftStep(0.f, .07f, Age - At + .035f) : FMath::Exp(-(Age - At - .07f) * 4.5f);
	}
	if (Age > Recede) Dread = 0.f;
	const int32 Islands = GetIslands();
	TArray<FVector, TInlineAllocator<8>> Middles;
	TArray<float, TInlineAllocator<8>> Wides;
	for (int32 I = 0; I < Islands; ++I)
	{
		float Radius;
		Middles.Add(GetIsland(I, Age, Radius));
		Wides.Add(Radius);
	}

	const FVector Origin = GetActorLocation(), Back(Home);
	const double Front = Age * 3600., Ebb = Age > Recede ? (1. - (Age - Recede) / (Gone - Recede)) * 2. * Reach : 1.e9;
	TArray<FTransform> Places;
	Places.Reserve(Thorns.Num());
	for (const FThorn& Thorn : Thorns)
	{
		double Wide = 168. * FMath::Clamp((Front - FVector::Dist2D(Thorn.Root, Origin)) / 420., 0., 1.);
		Wide = FMath::Min(Wide, 168. * FMath::Clamp((Ebb - FVector::Dist2D(Thorn.Root, Back)) / 420., 0., 1.));
		// None stands in the light.
		for (int32 I = 0; I < Islands; ++I) Wide = FMath::Min(Wide, FVector::Dist2D(Thorn.Root, Middles[I]) - Wides[I] + 50.);
		if (Wide < 50. && Islands > 0 && Front > FVector::Dist2D(Thorn.Root, Origin) + 420. && Ebb > 1.e8)
			Wide = 0.;		// Its root is in the light.
		if (Wide < 4.) { Places.Add(FTransform(FQuat::Identity, Thorn.Root - FVector(0., 0., 60.), FVector(.001))); continue; }
		const float Ripple = FMath::Sin(Age * 4.f + Thorn.Phase + float(Thorn.Root.X) * .003f);
		const float Shiver = Dread * FMath::Sin(Age * 55.f + Thorn.Phase * 3.f);
		const float Tall = (11.f + 4.f * Ripple + Dread * Dread * (48.f + 10.f * Shiver) * Thorn.Tall + Bite * 330.f * Thorn.Tall) * FMath::Min(1.f, float(Wide) / 120.f);
		const float Thin = 1.f - .35f * Bite;
		const FRotator Lean(6.f * Ripple * Bite, FMath::RadiansToDegrees(Thorn.Phase), 5.f * Shiver * Dread);
		Places.Add(FTransform(Lean, Thorn.Root + FVector(0., 0., Tall * .5), FVector(Wide * Thin / 50., Wide * Thin / 50., Tall / 100.)));
	}
	PutAll(Carpet, Places);
	if (Skin)
	{
		const float Burn = FMath::Max(Dread * Dread * .8f, Bite);
		Skin->SetVectorParameterValue(TEXT("BaseColor"), FMath::Lerp(FLinearColor(.006f, .004f, .016f), FLinearColor(.09f, .004f, .012f), Burn));
		Skin->SetVectorParameterValue(TEXT("AccentColor"), FMath::Lerp(FLinearColor(.05f, .02f, .13f), FLinearColor(.5f, .01f, .03f), Burn));
		Skin->SetVectorParameterValue(TEXT("EmissiveColor"), FMath::Lerp(FLinearColor(.10f, .02f, .25f), WheelRed, Burn));
		Skin->SetScalarParameterValue(TEXT("EmissiveIntensity"), .05f + .55f * Burn);
	}

	TArray<FTransform> Edges;
	constexpr int32 Pieces = 28;
	const float Out = 1.f - SoftStep(Recede, Gone, Age);
	for (int32 I = 0; I < Islands; ++I)
	{
		const double Around = UE_TWO_PI * Wides[I] / Pieces / 100.;
		for (int32 K = 0; K < Pieces; ++K)
		{
			const FRotator Turn(0.f, K * 360.f / Pieces, 0.f);
			Edges.Add(FTransform(Turn + FRotator(0.f, 90.f, 0.f), Middles[I] + Turn.Vector() * Wides[I] + FVector(0., 0., 7.), FVector(Around + .03, (.09 + .12 * Dread) * Out + .001, .06)));
		}
		Lamps[I]->SetWorldLocation(Middles[I] + FVector(0., 0., 1900.));
		const float Cone = FMath::RadiansToDegrees(FMath::Atan2(Wides[I], 1900.f));
		Lamps[I]->SetOuterConeAngle(Cone + 1.5f);
		Lamps[I]->SetInnerConeAngle(Cone);
		Lamps[I]->SetIntensity(26.f * Out * SoftStep(0.f, .3f, Age));
	}
	PutAll(Rims, Edges);
}

// ---------------------------------------------------------------- What he keeps of it

ADuckCrowEcho::ADuckCrowEcho()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(true);
	Body = CreateDefaultSubobject<UDuckCrowBody>(TEXT("EchoBody"));
	RootComponent = Body;
}

void ADuckCrowEcho::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckCrowEcho, From);
	DOREPLIFETIME(ADuckCrowEcho, Goal);
	DOREPLIFETIME(ADuckCrowEcho, FlyStart);
	DOREPLIFETIME(ADuckCrowEcho, FlySeconds);
}

ADuckCrowEcho* ADuckCrowEcho::Begin(ADuckCrowKing& King)
{
	FActorSpawnParameters Params;
	Params.Owner = &King;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Echo = King.GetWorld()->SpawnActor<ADuckCrowEcho>(King.GetActorLocation(), King.GetActorRotation(), Params);
	Echo->Body->SetStage(3 | UDuckCrowBody::Bare);
	Echo->Body->SetGone(true);
	return Echo;
}

void ADuckCrowEcho::Repeat(const FVector& Floor, const FRotator& Facing, uint8 Pose, float Delay)
{
	FlySeconds = 0.f;
	SetActorLocationAndRotation(Floor, Facing);
	SetActorScale3D(FVector::OneVector);
	Body->SetGone(false);
	Body->Strike(Pose, Delay);
	Left = Delay + .22f;
	ForceNetUpdate();
}

void ADuckCrowEcho::FlyInto(const FVector& InFrom, const FVector& Mouth, float Seconds)
{
	From = InFrom;
	Goal = Mouth;
	FlyStart = GetWorld()->GetTimeSeconds();
	FlySeconds = Left = Seconds;
	SetActorLocationAndRotation(InFrom, FRotator(0.f, float((Mouth - InFrom).Rotation().Yaw), 0.f));
	Body->SetGone(false);
	Body->Strike(uint8(ECrowPose::Gather), Seconds);
	ForceNetUpdate();
}

void ADuckCrowEcho::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (HasAuthority())
	{
		const auto* King = Cast<ADuckCrowKing>(GetOwner());
		if (!King || King->IsDead()) { Destroy(); return; }
		if (Left > 0.f && (Left -= DeltaTime) <= 0.f) Body->SetGone(true);
	}
	if (FlySeconds <= 0.f) { SetActorScale3D(FVector::OneVector); return; }
	// Torn off the floor slowly, then sucked in
	const double X = FMath::Clamp((ServerNow(*this) - FlyStart) / FlySeconds, 0., 1.);
	SetActorLocation(FMath::Lerp(FVector(From), FVector(Goal), X * X) + FVector(0., 0., 4. * X * (1. - X) * 130.));
	SetActorScale3D(FVector(1. - .78 * X * X * X));
}
