#include "Boss/DuckCrowSpell.h"
#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowKingShared.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

ADuckCrowSpell::ADuckCrowSpell()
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
	Dim = Add(TEXT("Dim"));
	Hot = Add(TEXT("Hot"));
	Bodies = Add(TEXT("Bodies"));
	Wings = Add(TEXT("Wings"));
}

void ADuckCrowSpell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckCrowSpell, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSpell, StartTime, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSpell, Points, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSpell, Delay, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSpell, Pace, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSpell, Angle, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSpell, Hand, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSpell, SawAngle, COND_InitialOnly);
	DOREPLIFETIME(ADuckCrowSpell, Orbit);
	DOREPLIFETIME(ADuckCrowSpell, Back);
	DOREPLIFETIME(ADuckCrowSpell, Broken);
	DOREPLIFETIME(ADuckCrowSpell, Spot);
	DOREPLIFETIME(ADuckCrowSpell, Grown);
	DOREPLIFETIME(ADuckCrowSpell, bOver);
}

ADuckCrowSpell* ADuckCrowSpell::Begin(ADuckCrowKing& King, EDuckCrowSpell InKind, const FVector& Place, TFunctionRef<void(ADuckCrowSpell&)> Setup)
{
	const FTransform Where(Place);
	auto* Spell = King.GetWorld()->SpawnActorDeferred<ADuckCrowSpell>(StaticClass(), Where, &King, &King, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Spell->Kind = InKind;
	Spell->StartTime = King.GetWorld()->GetTimeSeconds();
	Spell->Spot = Place;
	Setup(*Spell);
	// A leash. He ends it himself.
	Spell->SetLifeSpan(14.f);
	Spell->FinishSpawning(Where);
	return Spell;
}

float ADuckCrowSpell::GetAge() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return FMath::Max(0.f, float((State && !HasAuthority() ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - StartTime));
}

double ADuckCrowSpell::FloorAt(const FVector& Place) const
{
	FHitResult Hit;
	return GetWorld()->LineTraceSingleByObjectType(Hit, Place + FVector(0., 0., 160.), Place - FVector(0., 0., 260.), FCollisionObjectQueryParams(ECC_WorldStatic)) ? Hit.ImpactPoint.Z : Place.Z;
}

// ---------------------------------------------------------------- What it does

FVector ADuckCrowSpell::FCurve::At(float Run) const
{
	if (Places.IsEmpty()) return FVector::ZeroVector;
	for (int32 I = 1; I < Places.Num(); ++I) if (Run <= Runs[I])
		return FMath::Lerp(Places[I - 1], Places[I], FMath::Clamp(double(Run - Runs[I - 1]) / FMath::Max(1.f, Runs[I] - Runs[I - 1]), 0., 1.));
	return Places.Last();
}

ADuckCrowSpell::FCurve ADuckCrowSpell::Trace(const TArray<FVector_NetQuantize>& Bezier) const
{
	FCurve Curve;
	if (Bezier.Num() != 4) return Curve;
	constexpr int32 Pieces = 30;
	for (int32 I = 0; I <= Pieces; ++I)
	{
		const double T = double(I) / Pieces, U = 1. - T;
		FVector Place = FVector(Bezier[0]) * (U * U * U) + FVector(Bezier[1]) * (3. * U * U * T) + FVector(Bezier[2]) * (3. * U * T * T) + FVector(Bezier[3]) * (T * T * T);
		Place.Z = FloorAt(Place);
		if (I) Curve.Length += FVector::Dist(Place, Curve.Places.Last());
		Curve.Places.Add(Place);
		Curve.Runs.Add(Curve.Length);
	}
	return Curve;
}

void ADuckCrowSpell::OnRep_Points()
{
	if (Kind != EDuckCrowSpell::Scythe || !HasActorBegunPlay()) return;
	if (Out.Places.IsEmpty()) Out = Trace(Points);
	Home = Trace(Back);
}

void ADuckCrowSpell::ComeBack(const TArray<FVector>& Curve)
{
	Back.Reset();
	for (const FVector& Point : Curve) Back.Add(Point);
	OnRep_Points();
	ForceNetUpdate();
}

FVector ADuckCrowSpell::GetLoopEnd() const
{
	const FVector T = (Out.Places.Last() - Out.Places.Last(1)).GetSafeNormal2D();
	return Out.Places.Last() + FVector(-T.Y, T.X, 0.) * (2. * LoopRadius * Hand);
}

FVector ADuckCrowSpell::GetBlade(float Age) const
{
	if (Out.Places.Num() < 2) return GetActorLocation();
	Age -= Delay;
	if (Age < OutSeconds()) return Out.At(FMath::Max(0.f, Age) * Pace);
	Age -= OutSeconds();
	if (Age < LoopSeconds() || Home.Places.IsEmpty())
	{
		// One and a half times round, so that it leaves on its way back
		const FVector T = (Out.Places.Last() - Out.Places.Last(1)).GetSafeNormal2D(), N = FVector(-T.Y, T.X, 0.) * Hand;
		const double Turn = Age * Pace / LoopRadius;
		return Out.Places.Last() + N * LoopRadius + (T * FMath::Sin(Turn) - N * FMath::Cos(Turn)) * LoopRadius;
	}
	return Home.At((Age - LoopSeconds()) * Pace);
}

bool ADuckCrowSpell::GetStroke(int32 Index, FVector& From, FVector& To) const
{
	static constexpr int32 Star[] = {0, 2, 4, 1, 3, 0};
	const int32 A = Star[Index], B = Star[Index + 1];
	if (Points.Num() < 5 || Broken & (1 << A | 1 << B)) return false;
	From = Points[A];
	To = Points[B];
	return true;
}

bool ADuckCrowSpell::GetFence(int32 Index, float Age, FVector& From, FVector& To) const
{
	const int32 Next = (Index + 1) % 5;
	if (Points.Num() < 5 || Broken & (1 << Index | 1 << Next)) return false;
	FVector Middle = FVector::ZeroVector;
	for (const auto& Point : Points) Middle += FVector(Point) / 5.;
	const double Shut = FMath::Clamp((Age - NooseStart - NooseWarn) / NooseSeconds, 0.f, 1.f);
	From = FMath::Lerp(FVector(Points[Index]), Middle, Shut);
	To = FMath::Lerp(FVector(Points[Next]), Middle, Shut);
	return true;
}

namespace
{
	// When the storm turns how fast
	constexpr float Whirls[][2] = {{ADuckCrowSpell::StormRise, 0.f}, {2.0f, .58f}, {ADuckCrowSpell::TurnSign, .58f}, {5.0f, 0.f}, {ADuckCrowSpell::TurnBack, 0.f}, {6.3f, -.64f}, {ADuckCrowSpell::StormSeconds, -.64f}};
}

float ADuckCrowSpell::Whirl(float Age)
{
	for (int32 I = 1; I < UE_ARRAY_COUNT(Whirls); ++I) if (Age < Whirls[I][0])
		return FMath::Lerp(Whirls[I - 1][1], Whirls[I][1], FMath::Clamp((Age - Whirls[I - 1][0]) / (Whirls[I][0] - Whirls[I - 1][0]), 0.f, 1.f));
	return 0.f;
}

float ADuckCrowSpell::Turned(float Age) const
{
	float Sum = 0.f;
	for (int32 I = 1; I < UE_ARRAY_COUNT(Whirls) && Age > Whirls[I - 1][0]; ++I)
	{
		const float Till = FMath::Min(Age, Whirls[I][0]);
		Sum += (Till - Whirls[I - 1][0]) * .5f * (Whirls[I - 1][1] + Whirl(FMath::Min(Till, Whirls[I][0] - .0001f)));
	}
	return Sum;
}

FVector ADuckCrowSpell::GetSaw(int32 Index, float Age, double Radius) const
{
	const float At = SawAngle + Index * UE_TWO_PI / Saws - Hand * SawPace * Turned(Age);
	return FVector(GetActorLocation().X, GetActorLocation().Y, FloorHeight) + FVector(FMath::Cos(At), FMath::Sin(At), 0.) * Radius;
}

float ADuckCrowSpell::GetArm(int32 Index, double Radius, float Age) const
{
	return Angle + Hand * (Turned(Age) - float(Radius - StormEye) * .00028f) + Index * UE_TWO_PI / Arms;
}

float ADuckCrowSpell::Touch(const ADuckPlayerCharacter& Player)
{
	const FVector Foot = Player.GetCharacterMovement()->GetActorFeetLocation();
	const float Age = GetAge(), Step = GetWorld()->GetDeltaSeconds();
	uint32& Done = Passed.FindOrAdd(&Player);
	double& Last = Struck.FindOrAdd(&Player, -100.);
	const double Now = GetWorld()->GetTimeSeconds();
	auto Near = [&Foot](const FVector& A, const FVector& B)
	{
		const FVector Flat(Foot.X, Foot.Y, 0.);
		return FVector::Dist2D(Flat, FMath::ClosestPointOnSegment(Flat, FVector(A.X, A.Y, 0.), FVector(B.X, B.Y, 0.)));
	};
	if (Kind == EDuckCrowSpell::Scythe)
	{
		if (Age < Delay || !IsFlying(Age)) return 0.f;
		// Once on the way out, once on the way home
		const uint32 Leg = Home.Length > 0.f && Age > ReturnTime() ? 2 : 1;
		const FVector Was = GetBlade(FMath::Max(Delay, Age - Step)), Is = GetBlade(Age);
		if (Done & Leg || Now - Last < .35 || Near(Was, Is) > ScytheWidth + 20. || Foot.Z - Is.Z > 220.) return 0.f;
		Done |= Leg;
		Last = Now;
		return .8f;
	}
	if (Kind == EDuckCrowSpell::Web)
	{
		FVector A, B;
		for (int32 I = 0; I < Strokes; ++I)
		{
			const float Snap = SnapTime(I);
			if (Age < Snap || Age - Step >= Snap || !GetStroke(I, A, B) || Near(A, B) > StrokeWidth + 20. || Foot.Z - A.Z > 200.) continue;
			Last = Now;
			return .55f;
		}
		// The fence burns whoever walks into it, and whoever it closes over. It is low.
		if (Age < WebGrow || Age > WebSeconds || Now - Last < .7) return 0.f;
		for (int32 I = 0; I < 5; ++I) if (GetFence(I, Age, A, B) && Near(A, B) < 34. && Foot.Z - A.Z < FenceHeight && Foot.Z - A.Z > -120.)
		{
			Last = Now;
			return Age > NooseStart ? .6f : .4f;
		}
		return 0.f;
	}
	if (Kind == EDuckCrowSpell::Storm)
	{
		if (Age < StormRise || Age > StormSeconds || Now - Last < 1.1 || Foot.Z - GetActorLocation().Z > 260.) return 0.f;
		const FVector To = Foot - GetActorLocation();
		const double Radius = To.Size2D();
		bool bIn = Radius < StormEye;
		for (int32 I = 0; I < Arms && !bIn; ++I)
		{
			const double Off = FMath::Abs(FMath::FindDeltaAngleRadians(float(FMath::Atan2(To.Y, To.X)), GetArm(I, Radius, Age))) * Radius;
			bIn = Radius < StormReach && Off * FMath::Cos(FMath::Atan(Radius * .00028)) < ArmWidth + 15.;
		}
		bool bSawn = false;
		for (int32 I = 0; I < Saws; ++I) bSawn |= Near(GetSaw(I, Age - Step, Orbit), GetSaw(I, Age, Orbit)) < SawWidth + 20. && Foot.Z - GetActorLocation().Z < 220.;
		if (!bIn && !bSawn) return 0.f;
		Last = Now;
		return bSawn ? .7f : .5f;
	}
	return 0.f;
}

// ---------------------------------------------------------------- How it looks

void ADuckCrowSpell::BeginPlay()
{
	using namespace DuckCrow;
	Super::BeginPlay();
	FloorHeight = float(FloorAt(GetActorLocation()));
	Shown = Spot;
	OnRep_Points();
	if (GetNetMode() == NM_DedicatedServer) return;

	auto Glow = [this](const FLinearColor& Color, float Strength)
	{
		UMaterialInstanceDynamic* Skin = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")), this);
		if (Skin)
		{
			Skin->SetVectorParameterValue(TEXT("Color"), Color);
			Skin->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Strength);
		}
		return Skin;
	};
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Dim->SetStaticMesh(Cube);
	Hot->SetStaticMesh(Cube);
	Dim->SetMaterial(0, Glow(FLinearColor(.62f, .07f, 1.f), 1.1f));
	Hot->SetMaterial(0, Glow(FLinearColor(1.f, .62f, .95f), 4.5f));
	if (Kind == EDuckCrowSpell::Storm || Kind == EDuckCrowSpell::Night)
	{
		Bodies->SetStaticMesh(LoadPart(TEXT("Bird")));
		Wings->SetStaticMesh(LoadPart(TEXT("BirdWing")));
	}
	if (Kind == EDuckCrowSpell::Night)
	{
		// Not a bird, but its shadow
		UMaterialInterface* Black = Glow(FLinearColor::Black, 0.f);
		for (UInstancedStaticMeshComponent* Mesh : {Bodies.Get(), Wings.Get()}) for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot) Mesh->SetMaterial(Slot, Black);
		// A pool of dim light under it, or nobody would see it on a dark floor
		Pool = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Pool->SetMobility(EComponentMobility::Movable);
		Pool->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Pool->SetMaterial(0, Glow(FLinearColor(.20f, .03f, .36f), .9f));
		Pool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Pool->SetCastShadow(false);
		Pool->SetVisibility(false);
		Pool->SetupAttachment(RootComponent);
		Pool->RegisterComponent();
		Dark = NewObject<UPostProcessComponent>(this, NAME_None, RF_Transient);
		Dark->bUnbound = true;
		Dark->Priority = 20.f;
		Dark->BlendWeight = 0.f;
		Dark->Settings.bOverride_ColorGain = true;
		Dark->Settings.ColorGain = FVector4(.56, .46, .80, 1.);
		Dark->Settings.bOverride_ColorSaturation = true;
		Dark->Settings.ColorSaturation = FVector4(.7, .7, .7, 1.);
		Dark->Settings.bOverride_VignetteIntensity = true;
		Dark->Settings.VignetteIntensity = 1.1f;
		Dark->SetupAttachment(RootComponent);
		Dark->RegisterComponent();
	}
	if (Kind == EDuckCrowSpell::Scythe || Kind == EDuckCrowSpell::Storm)
	{
		ShownOrbit = Orbit;
		auto Part = [this](const TCHAR* Name)
		{
			auto* Mesh = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetStaticMesh(LoadPart(Name));
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->SetupAttachment(RootComponent);
			Mesh->RegisterComponent();
			return Mesh;
		};
		for (int32 I = 0; I < (Kind == EDuckCrowSpell::Storm ? Saws : 1); ++I) Blades.Add(Part(TEXT("Blade")));
		for (int32 I = 0; I < 2 * Blades.Num(); ++I)
		{
			Arcs.Add(Part(TEXT("Slash")));
			Arcs.Last()->SetCastShadow(false);
		}
		Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetupAttachment(RootComponent);
		Light->SetCastShadows(false);
		Light->SetAttenuationRadius(900.f);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetIntensity(70.f);
		Light->SetLightColor(Violet);
		Light->RegisterComponent();
	}
	Tick(0.f);
}

void ADuckCrowSpell::Bar(TArray<FTransform>& Into, const FVector& From, const FVector& To, float Wide, float Tall, float Lift) const
{
	const double Long = FVector::Dist(From, To);
	if (Long > 1.) Into.Add(FTransform((To - From).Rotation(), (From + To) * .5 + FVector(0., 0., Lift), FVector(Long / 100. + .02, Wide / 100., Tall / 100.)));
}

void ADuckCrowSpell::Flap(const FTransform& Bird, float Beat)
{
	Birds.Add(Bird);
	Feathers.Add(FTransform(FQuat(FVector::ForwardVector, Beat), FVector(0., 0., 4.)) * Bird);
	Feathers.Add(FTransform(FQuat(FVector::ForwardVector, UE_PI - Beat), FVector(0., 0., 4.)) * Bird);
}

void ADuckCrowSpell::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (GetNetMode() == NM_DedicatedServer) return;
	for (TArray<FTransform>* List : {&DimBars, &HotBars, &Birds, &Feathers}) List->Reset();
	const float Age = GetAge();
	switch (Kind)
	{
	case EDuckCrowSpell::Scythe: DrawScythe(Age); break;
	case EDuckCrowSpell::Web: DrawWeb(Age); break;
	case EDuckCrowSpell::Storm: DrawStorm(Age); break;
	case EDuckCrowSpell::Night: DrawNight(Age, DeltaTime); break;
	}
	auto Put = [](UInstancedStaticMeshComponent* Mesh, TArray<FTransform>& Places)
	{
		if (!Mesh->GetStaticMesh()) return;
		// Those that are not needed shrink away. Adding and removing would build everything again.
		const int32 Have = Mesh->GetInstanceCount(), Need = Places.Num();
		for (int32 I = Need; I < Have; ++I) Places.Add(FTransform(FQuat::Identity, Mesh->GetComponentLocation() - FVector(0., 0., 400.), FVector(.001)));
		if (Have) Mesh->BatchUpdateInstancesTransforms(0, Have == Places.Num() ? Places : TArray<FTransform>(Places.GetData(), Have), true, true, true);
		if (Places.Num() > Have) Mesh->AddInstances(TArray<FTransform>(Places.GetData() + Have, Places.Num() - Have), false, true);
	};
	Put(Dim, DimBars);
	Put(Hot, HotBars);
	Put(Bodies, Birds);
	Put(Wings, Feathers);
}

/** Two rails along the way it takes. What it reaches next is white-hot, what it has passed is gone. */
void ADuckCrowSpell::DrawScythe(float Age)
{
	auto Rails = [&](const FCurve& Curve, float Starts, float Shows)
	{
		const float Drawn = FMath::Clamp((Age - Shows) / .3f, 0.f, 1.f) * Curve.Length;
		for (int32 I = 1; I < Curve.Places.Num(); ++I)
		{
			const float Left = Starts + Curve.Runs[I] / Pace - Age;
			if (Left < 0.f || Curve.Runs[I - 1] > Drawn) continue;
			const FVector A = Curve.Places[I - 1], B = Curve.Places[I];
			const FVector Side = (B - A).GetSafeNormal2D().RotateAngleAxis(90., FVector::UpVector) * ScytheWidth;
			auto& Into = Left < .4f ? HotBars : DimBars;
			for (double Edge : {-1., 1.}) Bar(Into, A + Side * Edge, B + Side * Edge, 11.f, 5.f, 6.f);
			// Arrow heads tell which way it comes.
			if (I % 3 == 1) for (double Edge : {-1., 1.}) Bar(Into, B, A + (A - B) * .3 + Side * Edge * .42, 9.f, 4.f, 6.f);
		}
	};
	if (Out.Places.Num() < 2) return;
	Rails(Out, Delay, 0.f);
	const float Circles = Delay + OutSeconds();
	if (Age < ReturnTime())
	{
		const FVector T = (Out.Places.Last() - Out.Places.Last(1)).GetSafeNormal2D();
		const FVector Middle = Out.Places.Last() + FVector(-T.Y, T.X, 0.) * (LoopRadius * Hand);
		auto& Into = Age > Circles - .4f ? HotBars : DimBars;
		const float Share = FMath::Clamp((Age - .25f) / .25f, 0.f, 1.f);
		for (int32 I = 0; I < 32 * Share; ++I)
			Bar(Into, Middle + FRotator(0., I * 11.25, 0.).Vector() * (LoopRadius + ScytheWidth), Middle + FRotator(0., (I + 1) * 11.25, 0.).Vector() * (LoopRadius + ScytheWidth), 11.f, 5.f, 6.f);
	}
	if (!Home.Places.IsEmpty()) Rails(Home, ReturnTime(), Circles);

	const bool bFlies = IsFlying(Age);
	Blades[0]->SetVisibility(bFlies);
	for (UStaticMeshComponent* Arc : Arcs) Arc->SetVisibility(bFlies);
	Light->SetVisibility(bFlies);
	if (!bFlies) return;
	const float Flown = Age - Delay;
	const float End = Home.Places.IsEmpty() ? 9.f : ReturnTime() + BackSeconds() - Age;
	// Out of his hand, low over the floor, and up into his hand again
	const double Height = 95. + 120. * FMath::Square(FMath::Clamp(1.f - FMath::Min(Flown, End) / .3f, 0.f, 1.f));
	const FVector Center = GetBlade(Age) + FVector(0., 0., Height);
	Spin(0, Center, Flown * 19.f * Hand, Age);
	Light->SetWorldLocation(Center + FVector(0., 0., 60.));
}

/** A blade that turns flat over the floor, with two arcs of light behind its edge */
void ADuckCrowSpell::Spin(int32 Index, const FVector& Center, float Turn, float Age)
{
	const float Side = Turn < 0.f ? -1.f : 1.f;
	const FQuat Lean(FRotator(9.f * FMath::Sin(Age * 3.f), 0.f, 9.f * FMath::Cos(Age * 3.f)));
	const FVector Tip = Lean.RotateVector(FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.)), Lead = Lean.RotateVector(FVector(-FMath::Sin(Turn), FMath::Cos(Turn), 0.)) * Side;
	constexpr double Size = 1.3;
	Blades[Index]->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZX(Tip, Lead).ToQuat(), Center - Tip * 80. * Size, FVector(Size)));
	for (int32 I = 0; I < 2; ++I)
	{
		const FQuat Spin = Lean * FQuat(FVector::UpVector, Turn - Side * (.75f + I * UE_PI));
		Arcs[2 * Index + I]->SetWorldTransform(FTransform(Spin, Center, FVector(I ? 2.1 : 2.8, I ? 2.1 : 2.8, 3.)));
	}
}

/** Threads at the height of a knee. A spark runs along each stroke before it snaps. */
void ADuckCrowSpell::DrawWeb(float Age)
{
	const FVector Knee(0., 0., 42.);
	const float Shiver = FMath::Sin(Age * 41.f);
	const float Grow = FMath::Clamp(Age / WebGrow, 0.f, 1.f);
	FVector A, B;
	for (int32 I = 0; I < Strokes; ++I)
	{
		const float Left = SnapTime(I) - Age;
		if (Left < -.14f || !GetStroke(I, A, B)) continue;
		if (Left <= 0.f)
		{
			// It snaps: a wall of light for a moment
			const float X = 1.f + Left / .14f;
			Bar(HotBars, A, B, 12.f + 60.f * X, 20.f + 210.f * X, 20.f + 100.f * X);
			continue;
		}
		const float Heat = FMath::Clamp(1.f - Left / StrokeHeat, 0.f, 1.f);
		const FVector Side = (B - A).GetSafeNormal2D().RotateAngleAxis(90., FVector::UpVector);
		Bar(Left < .3f ? HotBars : DimBars, A + Knee, FMath::Lerp(A, B, double(Grow)) + Knee + Side * (Heat * 5.f * Shiver), 3.f + 7.f * Heat, 3.f + 7.f * Heat, 0.f);
		if (Heat <= 0.f) continue;
		const double Run = FMath::Min(1.f, Heat / .55f);
		const FVector Spark = FMath::Lerp(A, B, Run);
		for (double Edge : {-1., 1.}) Bar(Left < .3f ? HotBars : DimBars, A + Side * Edge * StrokeWidth, Spark + Side * Edge * StrokeWidth, 10.f, 5.f, 6.f);
		if (Run < 1.) HotBars.Add(FTransform(FRotator(Age * 700.f, Age * 500.f, 0.f), Spark + Knee, FVector(.34)));
	}
	if (Age > WebSeconds) return;
	const bool bShuts = Age > NooseStart;
	// Before it closes it rears up and flickers.
	const float Rear = FMath::Clamp((Age - NooseStart) / NooseWarn, 0.f, 1.f);
	auto& Into = bShuts && (Rear >= 1.f || FMath::Frac(Age * 7.f) < .5f) ? HotBars : DimBars;
	for (int32 I = 0; I < 5; ++I) if (GetFence(I, Age, A, B))
	{
		const FVector Half = FMath::Lerp(A, B, .5 * Grow), Other = FMath::Lerp(B, A, .5 * Grow);
		for (double Height : {14., 40.})
		{
			const FVector Lift(0., 0., Height + 3. * Shiver * Rear);
			Bar(Into, A + Lift, Half + Lift, 5.f + 4.f * Rear, 5.f + 4.f * Rear, 0.f);
			Bar(Into, B + Lift, Other + Lift, 5.f + 4.f * Rear, 5.f + 4.f * Rear, 0.f);
		}
	}
}

void ADuckCrowSpell::DrawStorm(float Age)
{
	// The scythes that come the other way, and the piece of their circle that they cross next
	ShownOrbit = FMath::FInterpTo(ShownOrbit, Orbit, GetWorld()->GetDeltaSeconds(), 12.f);
	const bool bSaws = Age > .5f && Age < StormSeconds;
	for (UStaticMeshComponent* Mesh : Blades) Mesh->SetVisibility(bSaws);
	for (UStaticMeshComponent* Arc : Arcs) Arc->SetVisibility(bSaws && Age > StormRise);
	Light->SetVisibility(bSaws);
	if (bSaws) for (int32 I = 0; I < Saws; ++I)
	{
		const float Drop = 1.f - FMath::Clamp((Age - .5f) / (StormRise - .5f), 0.f, 1.f);
		const FVector Center = GetSaw(I, Age, ShownOrbit) + FVector(0., 0., 95. + 900. * Drop * Drop);
		Spin(I, Center, -Hand * (1.f + Age * 17.f), Age);
		if (!I) Light->SetWorldLocation(Center + FVector(0., 0., 60.));
		constexpr int32 Pieces = 9;
		for (int32 Piece = 0; Piece < Pieces; ++Piece) for (double Edge : {-1., 1.})
		{
			const float A = FMath::Max(Age, StormRise) + .1f * Piece, B = A + .1f;
			Bar(Piece < 4 ? HotBars : DimBars, GetSaw(I, A, ShownOrbit + Edge * SawWidth), GetSaw(I, B, ShownOrbit + Edge * SawWidth), 13.f, 6.f, 7.f);
		}
	}
	const FVector Middle(GetActorLocation().X, GetActorLocation().Y, FloorHeight);
	const float Come = FMath::Clamp(Age / (StormRise * .8f), 0.f, 1.f), Leave = FMath::Clamp((StormSeconds + .35f - Age) / .35f, .01f, 1.f);
	const bool bSign = Age > TurnSign && Age < TurnBack;
	const float Rear = bSign ? FMath::Sin((Age - TurnSign) / (TurnBack - TurnSign) * UE_PI) : 0.f;
	const float Way = Whirl(Age) < -.01f || (bSign && Age > 5.2f) ? -Hand : Hand;
	auto Place = [&](int32 Arm, double Radius)
	{
		const float At = GetArm(Arm, Radius, Age);
		return Middle + FVector(FMath::Cos(At), FMath::Sin(At), 0.) * Radius;
	};
	auto& Floor = (bSign && FMath::Frac(Age * 6.f) < .6f) || (Age > StormRise - .35f && Age < StormRise) ? HotBars : DimBars;
	for (int32 Arm = 0; Arm < Arms; ++Arm)
	{
		// The place it takes on the floor
		constexpr int32 Pieces = 15;
		auto Radius = [&](int32 I) { const double X = double(I) / Pieces; return StormEye + (StormReach * FMath::Min(1.f, Come * 1.4f) - StormEye) * X * (.55 + .45 * X); };
		if (Age < StormSeconds) for (int32 I = 0; I < Pieces; ++I)
		{
			const FVector A = Place(Arm, Radius(I)), B = Place(Arm, Radius(I + 1));
			const FVector Side = (B - A).GetSafeNormal2D().RotateAngleAxis(90., FVector::UpVector) * ArmWidth;
			for (double Edge : {-1., 1.}) Bar(Floor, A + Side * Edge, B + Side * Edge, 11.f, 5.f, 6.f);
			// Teeth on the side that comes first
			const FVector Front = Side * (FVector::DotProduct(Side, FVector(-(A - Middle).Y, (A - Middle).X, 0.)) * Way > 0. ? 1. : -1.);
			Bar(Floor, A + Front, (A + B) * .5 + Front * 1.55, 9.f, 4.f, 6.f);
			Bar(Floor, B + Front, (A + B) * .5 + Front * 1.55, 9.f, 4.f, 6.f);
		}
		constexpr int32 Flock = 46;
		for (int32 I = 0; I < Flock; ++I)
		{
			const float R1 = FMath::Frac((I + Arm * 7) * .618034f), R2 = FMath::Frac((I + Arm * 7) * .754878f + .31f);
			const double X = (I + .5) / Flock, Far = StormEye + (StormReach - StormEye) * X * (.45 + .55 * X);
			const float Mine = FMath::Clamp(Come * 1.5f - .5f * float(X), 0.f, 1.f);
			const FVector Spoke = Place(Arm, Far), Away = (Spoke - Middle).GetSafeNormal2D(), Ahead = FVector(-Away.Y, Away.X, 0.) * Way;
			const FVector At = Spoke + Ahead * (R1 - .5) * 1.5 * ArmWidth + FVector(0., 0., 45. + 190. * R2 + 22. * FMath::Sin(Age * 7.f + I) + 150. * Rear * R1 + 1100. * FMath::Square(1.f - Mine) + 500. * (1.f - Leave));
			Flap(FTransform(FRotator(14.f * Rear - 4.f, float(Ahead.Rotation().Yaw) + 16.f * (R1 - .5f), -16.f * Way).Quaternion(), At, FVector(FMath::Max(.01f, Mine) * Leave * (1.5 + .5 * R1 + 1.1 * X))), .8f * FMath::Sin(Age * 25.f + I * 2.1f));
		}
	}
	// The eye, under his feet
	if (Age < StormSeconds) for (int32 I = 0; I < 24; ++I)
		Bar(Floor, Middle + FRotator(0., I * 15., 0.).Vector() * StormEye, Middle + FRotator(0., I * 15. + 15., 0.).Vector() * StormEye, 11.f, 5.f, 6.f);
	for (int32 I = 0; I < 20; ++I)
	{
		const double Turn = I * 2.4 + Age * 2.9 * Way, Far = 90. + 9.5 * I;
		const FVector Away(FMath::Cos(Turn), FMath::Sin(Turn), 0.);
		Flap(FTransform((FVector(-Away.Y, Away.X, .25) * Way).Rotation(), Middle + Away * Far + FVector(0., 0., 30. + 16. * I + 900. * FMath::Square(1.f - Come)), FVector(FMath::Max(.01f, Come) * Leave * 1.3)), .8f * FMath::Sin(Age * 25.f + I * 1.7f));
	}
}

void ADuckCrowSpell::DrawNight(float Age, float DeltaTime)
{
	if (Dark) Dark->BlendWeight = FMath::FInterpConstantTo(Dark->BlendWeight, bOver ? 0.f : 1.f, DeltaTime, bOver ? 2.2f : 2.6f);
	Shown = FVector::Dist2D(Shown, FVector(Spot)) > 1500. ? FVector(Spot) : FMath::VInterpTo(Shown, FVector(Spot), DeltaTime, HasAuthority() ? 60.f : 16.f);
	if (Pool) Pool->SetVisibility(!bOver && Grown >= 0.f);
	if (bOver || Grown < 0.f) return;
	const float Near = FMath::Clamp(Grown, 0.f, 1.f);
	const double Radius = ShadowRadius * FMath::Lerp(.42, 1., double(Near));
	const bool bFalls = Near >= 1.f;
	// A crow as the light would throw it on the floor. It beats its wings until he lets himself fall.
	const double Wide = Radius / 90.;
	const FVector Floor(Shown.X, Shown.Y, Spot.Z);
	Pool->SetWorldTransform(FTransform(FQuat::Identity, Floor + FVector(0., 0., 1.5), FVector(Radius / 50., Radius / 50., .02)));
	const FQuat Turn = FRotator(0.f, Age * 28.f, 0.f).Quaternion();
	const float Beat = bFalls ? .05f : .75f * FMath::Sin(Age * (7.f + 5.f * Near));
	const FVector Flat(1., FMath::Cos(Beat), 1.);
	Birds.Add(FTransform(Turn, Floor + FVector(0., 0., 4.), FVector(Wide * 1.45, Wide * 1.5, .05)));
	Feathers.Add(FTransform(Turn, Floor + FVector(0., 0., 4.), FVector(Wide * 1.9, Wide * .98 * Flat.Y, .05)));
	Feathers.Add(FTransform(Turn, Floor + FVector(0., 0., 4.), FVector(Wide * 1.9, -Wide * .98 * Flat.Y, .05)));
	constexpr int32 Pieces = 30;
	for (int32 I = 0; I < Pieces; ++I)
	{
		const float From = 360.f * I / Pieces, To = From + 360.f / Pieces * (bFalls ? 1.f : .62f);
		Bar(bFalls ? HotBars : DimBars, Floor + FRotator(0.f, From - Age * 60.f, 0.f).Vector() * Radius, Floor + FRotator(0.f, To - Age * 60.f, 0.f).Vector() * Radius, 9.f + 9.f * Near, 5.f, 7.f);
	}
}
