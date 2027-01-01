#include "Boss/DuckCrowSun.h"
#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowKingShared.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"
#include "EngineUtils.h"

ADuckCrowSun::ADuckCrowSun()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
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
	Beams = Add(TEXT("Beams"));
	Flames = Add(TEXT("Flames"));
	Lines = Add(TEXT("Lines"));
	Quills = Add(TEXT("Quills"));
	Stars = Add(TEXT("Stars"));
}

void ADuckCrowSun::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckCrowSun, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckCrowSun, StartTime, COND_InitialOnly);
	DOREPLIFETIME(ADuckCrowSun, King);
	DOREPLIFETIME(ADuckCrowSun, Hand);
	DOREPLIFETIME(ADuckCrowSun, End);
	DOREPLIFETIME(ADuckCrowSun, Hands);
	DOREPLIFETIME(ADuckCrowSun, Rate);
	DOREPLIFETIME(ADuckCrowSun, SecondYaw);
	DOREPLIFETIME(ADuckCrowSun, Reach);
	DOREPLIFETIME(ADuckCrowSun, Strip);
	DOREPLIFETIME(ADuckCrowSun, Beats);
	DOREPLIFETIME(ADuckCrowSun, ShutYaw);
	DOREPLIFETIME(ADuckCrowSun, Drops);
	DOREPLIFETIME(ADuckCrowSun, Comet);
	DOREPLIFETIME(ADuckCrowSun, Gathered);
}

ADuckCrowSun* ADuckCrowSun::Begin(ADuckCrowKing& InKing, EDuckCrowSun InKind, const FVector& Floor, float Yaw)
{
	const FTransform Place(FRotator(0.f, Yaw, 0.f), Floor);
	auto* Sun = InKing.GetWorld()->SpawnActorDeferred<ADuckCrowSun>(StaticClass(), Place, &InKing, &InKing, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Sun->Kind = InKind;
	Sun->King = &InKing;
	Sun->StartTime = InKing.GetWorld()->GetTimeSeconds();
	Sun->FinishSpawning(Place);
	return Sun;
}

float ADuckCrowSun::GetAge() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return FMath::Max(0.f, float((State && !HasAuthority() ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - StartTime));
}

void ADuckCrowSun::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	auto* Emissive = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
	auto Shine = [&](UInstancedStaticMeshComponent* Mesh, const FLinearColor& Color, float Power)
	{
		if (!Emissive) return;
		auto* Skin = UMaterialInstanceDynamic::Create(Emissive, this);
		Skin->SetVectorParameterValue(TEXT("Color"), Color);
		Skin->SetVectorParameterValue(TEXT("EmissiveColor"), Color * Power);
		for (int32 Slot = 0; Slot < FMath::Max(1, Mesh->GetNumMaterials()); ++Slot) Mesh->SetMaterial(Slot, Skin);
	};
	Beams->SetStaticMesh(DuckCrow::LoadPart(TEXT("Ray")));
	Stars->SetStaticMesh(DuckCrow::LoadPart(TEXT("Spark")));
	Flames->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_Shot_Wisp.SM_Shot_Wisp")));
	Lines->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	// Fire must not have the colour of the sunlit floor.
	Shine(Flames, FLinearColor(1.f, .10f, .008f), 1.1f);
	Shine(Lines, King ? King->GetMarkColor() : DuckCrow::Violet, 2.f);
	Quills->SetStaticMesh(DuckCrow::LoadPart(TEXT("Road")));
	// Burning gold between bright edges, or a feather this large is one flat patch.
	for (int32 Slot = 0; Slot < Quills->GetNumMaterials(); ++Slot)
	{
		const FString Was = Quills->GetMaterial(Slot) ? Quills->GetMaterial(Slot)->GetName() : FString();
		const bool bVane = Was.Contains(TEXT("Plume"));
		auto* Base = bVane ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized")) : Emissive;
		if (!Base) continue;
		auto* Skin = UMaterialInstanceDynamic::Create(Base, this);
		const FLinearColor Color = bVane ? FLinearColor(1.f, .24f, .015f) : FLinearColor(1.f, .58f, .10f);
		Skin->SetVectorParameterValue(TEXT("Color"), Color);
		if (bVane)
		{
			// Its grain would be as large as a hand on a feather of twenty metres.
			for (const TCHAR* Name : {TEXT("DetailAlbedoStrength"), TEXT("DetailNormalStrength"), TEXT("DetailRoughnessStrength")}) Skin->SetScalarParameterValue(Name, 0.f);
			Skin->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(.95f, .36f, .04f));
			Skin->SetVectorParameterValue(TEXT("AccentColor"), FLinearColor(1.f, .62f, .16f));
			Skin->SetScalarParameterValue(TEXT("EmissiveIntensity"), .28f);
			Skin->SetScalarParameterValue(TEXT("Roughness"), .6f);
		}
		Skin->SetVectorParameterValue(TEXT("EmissiveColor"), Color * (bVane ? 1.f : 1.7f));
		Quills->SetMaterial(Slot, Skin);
	}
	Draw();
}

void ADuckCrowSun::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (HasAuthority() && (!King || King->IsDead() || GetAge() > End)) { Destroy(); return; }
	if (GetNetMode() != NM_DedicatedServer) Draw();
}

// ---------------------------------------------------------------- Where things are

float ADuckCrowSun::GetTurned(float Age) const
{
	// Half a second until it has its full speed
	const float T = FMath::Max(0.f, Age - DialWarn);
	return Rate * (T < .5f ? T * T : T - .25f);
}

float ADuckCrowSun::GetHandYaw(int32 Index, float Age) const
{
	return (Index ? SecondYaw : float(GetActorRotation().Yaw)) + GetHandWay(Index) * GetTurned(Age);
}

float ADuckCrowSun::GetArrival(int32 Index, const FVector& Point) const
{
	const FVector To = Point - GetActorLocation();
	const double Far = To.Size2D();
	const float Age = GetAge();
	if (Far < DialCore || Far > DialLength) return 1.e6f;
	const float Edge = FMath::RadiansToDegrees(FMath::Asin(FMath::Min(1., (DialHalf + 30.) / Far)));
	float Gap = FMath::Fmod(float(To.Rotation().Yaw - GetHandYaw(Index, Age)) * GetHandWay(Index) + 720.f, 360.f);
	if (Gap > 360.f - Edge) return 0.f;
	Gap = FMath::Max(0.f, Gap - Edge);
	const float Wait = FMath::Max(0.f, DialWarn - Age);
	const float Seconds = Wait + (Age < DialWarn + .5f ? FMath::Min(FMath::Sqrt(Gap / Rate), Gap / Rate + .25f) : Gap / Rate);
	return Age + Seconds > End ? 1.e6f : Seconds;
}

float ADuckCrowSun::GetWall(float Age) const
{
	const float X = (Age - float(Beats.Z) + ShutTime) / ShutTime;
	return X < 0.f ? -1.f : FMath::Lerp(Reach, Strip, FMath::Min(1.f, X));
}

// ---------------------------------------------------------------- Looks

void ADuckCrowSun::AddFlame(const FVector& Place, float Tall, float Fat, float Seed)
{
	const float Flick = .75f + .25f * FMath::Sin(GetAge() * 14.f + Seed * 2.4f);
	FlameAt.Add(FTransform(FRotator(-90.f, Seed * 47.f, 0.f), Place, FVector(FMath::Max(.03f, Tall * Flick), Fat, Fat)));
}

void ADuckCrowSun::AddLine(const FVector& From, const FVector& To, float Wide)
{
	LineAt.Add(FTransform((To - From).Rotation(), (From + To) * .5, FVector(FVector::Dist(From, To) / 100., Wide / 100., .05)));
}

void ADuckCrowSun::Draw()
{
	for (TArray<FTransform>* List : {&BeamAt, &FlameAt, &LineAt, &QuillAt, &StarAt}) List->Reset();
	const float Age = GetAge();
	if (King && Age < End)
	{
		if (Kind == EDuckCrowSun::Dial) DrawDial(Age);
		else if (Kind == EDuckCrowSun::Wings) DrawWings(Age);
		else DrawFall(Age);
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
	Put(Beams, BeamAt);
	Put(Flames, FlameAt);
	Put(Lines, LineAt);
	Put(Quills, QuillAt);
	Put(Stars, StarAt);
}

/** The light comes down from the cage into his raised claw and leaves him along the floor. */
void ADuckCrowSun::DrawDial(float Age)
{
	const FVector Floor = GetActorLocation();
	const float Fade = FMath::Clamp((End - Age) / .25f, 0.f, 1.f), Lit = FMath::Clamp((Age - DialWarn) / .12f, 0.f, 1.f) * Fade;
	const float Come = FMath::Clamp(Age / (DialWarn - .15f), 0.f, 1.f);
	FVector Cage = Floor + FVector(0., 0., 1000.);
	for (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It; ++It) Cage = It->BossArenaCenter + ADuckWorldBuilder::GetCagePlace();
	const FVector Claw = King->GetCrow()->GetHandPlace() + FVector(0., 0., 25.);
	const float Thick = (.5f + 2.f * Lit) * (1.f + .12f * FMath::Sin(Age * 21.f)) * FMath::Max(.05f, Fade);
	const FVector Reached = FMath::Lerp(Cage, Claw, FMath::Clamp(Come * 1.6f, .01f, 1.f));
	BeamAt.Add(FTransform((Claw - Cage).Rotation(), Cage, FVector(FVector::Dist(Cage, Reached) / 100., Thick, Thick)));
	if (Come > .6f) StarAt.Add(FTransform(FRotator(0.f, Age * 200.f, 0.f), Claw, FVector((1.2f + 1.3f * Lit) * FMath::Max(.05f, Fade))));
	for (int32 I = 0; I < Hands; ++I)
	{
		const float Yaw = GetHandYaw(I, Age);
		const FVector Ahead = FRotator(0., Yaw, 0.).Vector();
		// What stands in its way throws a shadow, and behind it one is safe.
		double Long = DialLength;
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByObjectType(Wall, Floor + FVector(0., 0., 130.), Floor + FVector(0., 0., 130.) + Ahead * Long, FCollisionObjectQueryParams(ECC_WorldStatic))) Long = FMath::Max(200., Wall.Distance);
		if (Lit > 0.f)
		{
			if (I == 0 || Age > DialWarn + .05f) BeamAt.Add(FTransform((Floor + Ahead * 240. + FVector(0., 0., 45.) - Claw).Rotation(), Claw, FVector(FVector::Dist(Claw, Floor + Ahead * 240.) / 100., 2.2f * Lit, 2.2f * Lit)));
			BeamAt.Add(FTransform(FRotator(0.f, Yaw, 0.f), Floor + Ahead * DialCore + FVector(0., 0., 45.), FVector((Long - DialCore) / 100., 4.2f * Lit, 4.6f * Lit)));
			for (double At = DialCore + 60.; At < Long; At += 170.)
			{
				const FVector Side(-Ahead.Y, Ahead.X, 0.);
				AddFlame(Floor + Ahead * At + Side * (26. * (int32(At) % 2 ? 1. : -1.)) - Side * GetHandWay(I) * 26. + FVector(0., 0., 55.), 2.4f * Lit, 2.6f, float(At));
			}
		}
		else AddLine(Floor + Ahead * DialCore + FVector(0., 0., 7.), Floor + Ahead * FMath::Max(DialCore + 50., Long * Come) + FVector(0., 0., 7.), 24.f + 34.f * Come);
		// Three thinner lines ahead of it show where it turns.
		for (int32 K = 1; K <= 3; ++K)
		{
			const float Share = FMath::Clamp(Come * 4.f - K, 0.f, 1.f) * Fade;
			if (Share <= .01f) continue;
			const FVector Next = FRotator(0., Yaw + GetHandWay(I) * 11.f * K, 0.).Vector();
			AddLine(Floor + Next * 210. + FVector(0., 0., 6.), Floor + Next * (210. + Share * (FMath::Min(Long, 2600.) - 210.)) + FVector(0., 0., 6.), 26.f - 6.f * K);
		}
	}
}

/** First one wing falls on its half of the hall, then the other. Last two walls of feathers come in from both sides. */
void ADuckCrowSun::DrawWings(float Age)
{
	const FVector Floor = GetActorLocation(), Ahead = GetActorForwardVector(), Right = GetActorRightVector();
	const FVector Hinge = Floor - Ahead * 55. + FVector(0., 0., 250.);
	constexpr int32 Count = 11;
	const float Grow = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(Age / .5f, 0.f, 1.f), 2.f);
	const float Shut = float(Beats.Z);
	for (int32 Wing = 0; Wing < 2; ++Wing)
	{
		const float Beat = Wing ? float(Beats.Y) : float(Beats.X);
		const double S = Wing ? -Hand : Hand;
		// 1: lies on the floor. It hangs over its half until the last moment.
		const float Fall = FMath::Pow(FMath::Clamp((Age - Beat + .16f) / .16f, 0.f, 1.f), 2.f) * (1.f - FMath::SmoothStep(Beat + .14f, Beat + .5f, Age));
		// Raised to strike, or half folded while the other one strikes
		const float Armed = FMath::SmoothStep(Beat - .85f, Beat - .4f, Age) * (1.f - FMath::SmoothStep(Beat + .2f, Beat + .55f, Age));
		const float Gone = 1.f - FMath::SmoothStep(Shut - .75f, Shut - ShutTime, Age);
		const float Size = Grow * Gone;
		if (Size < .02f) continue;
		const double High = FMath::DegreesToRadians(FMath::Lerp(FMath::Lerp(58.f, 74.f + 3.f * FMath::Sin(Age * 9.f), Armed), 0.f, Fall));
		for (int32 I = 0; I < Count; ++I)
		{
			const double Share = (I + .5) / Count;
			const double Angle = FMath::DegreesToRadians(FMath::Lerp(FMath::Lerp(48., 132., Share), FMath::Lerp(4., 176., Share), double(FMath::Max(Armed, Fall))));
			// Each feather is as long as its half is wide there.
			const double Most = FMath::Min(Reach / FMath::Max(.05, FMath::Sin(Angle)), (FMath::Cos(Angle) > 0. ? Reach : WingBack) / FMath::Max(.05, FMath::Abs(FMath::Cos(Angle))));
			const double Long = FMath::Lerp(.5, 1., double(FMath::Max(Armed, Fall))) * FMath::Min(Most, 1.15 * Reach) * Size;
			const FVector Out = Ahead * FMath::Cos(Angle) + (Right * S * FMath::Cos(High) + FVector::UpVector * FMath::Sin(High)) * FMath::Sin(Angle);
			const FVector Goal = Hinge + Out * Long - FVector(0., 0., Fall * 225.);
			const FVector Way = (Goal - Hinge).GetSafeNormal();
			// The flat side looks along the normal of the whole wing.
			const FVector Flat = FVector::CrossProduct(Ahead, Right * S * FMath::Cos(High) + FVector::UpVector * FMath::Sin(High)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			QuillAt.Add(FTransform(FRotationMatrix::MakeFromZX(Way, Flat).ToQuat(), Hinge + Way * 40., FVector(3.5, FMath::Max(.1, 5.4 * Long / 2000.), Long / 244.)));
		}
	}
	const float Wall = GetWall(Age);
	if (Wall < 0.f) return;
	const FVector On = FRotator(0., ShutYaw, 0.).Vector(), Side(-On.Y, On.X, 0.);
	const float Rise = FMath::Clamp((Age - Shut + ShutTime) / .1f, 0.f, 1.f) * (1.f - FMath::SmoothStep(Shut + .12f, Shut + .4f, Age));
	if (Rise < .02f) return;
	for (double S : {-1., 1.}) for (double X = -WingBack; X <= Reach; X += 235.)
	{
		const double Lean = 16. + 6. * FMath::Sin(Age * 12.f + X);
		const FVector Up = (FVector::UpVector * 100. - Side * S * Lean).GetSafeNormal();
		QuillAt.Add(FTransform(FRotationMatrix::MakeFromZX(Up, Side * S).ToQuat(), Floor + On * X + Side * S * (Wall + 25.), FVector(3., 4.2, 1.75 * Rise)));
	}
}

/** He hangs under a growing sun. What falls from it burns where it lands. */
void ADuckCrowSun::DrawFall(float Age)
{
	auto Floors = [](const FDuckSunDrop& Drop) { return FVector(Drop.Place); };
	const FVector Body = King->GetActorLocation();
	const bool bFallen = Comet.At > 0.f && Age > Comet.At;
	if (!bFallen && Age > .4f)
	{
		const bool bDown = Comet.At > 0.f && Age > Comet.At - CometTime;
		const float Big = FMath::Clamp((Age - .4f) / 1.6f, 0.f, 1.f);
		const FVector Sun = Body + (bDown ? FVector(0., 0., 20.) : -King->GetActorForwardVector() * 170. + FVector(0., 0., 210.));
		StarAt.Add(FTransform(FRotator(Age * 30.f, Age * 90.f, 0.f), Sun, FVector((bDown ? 7.5f : 1.f + 6.5f * Big) * (1.f + .05f * FMath::Sin(Age * 17.f)))));
		if (bDown)
		{
			const FVector Back = (Body - Floors(Comet)).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
			BeamAt.Add(FTransform(Back.Rotation(), Body, FVector(9., 9., 9.)));
			BeamAt.Add(FTransform(Back.Rotation(), Body, FVector(17., 4.5, 4.5)));
		}
	}
	int32 Seed = 0;
	for (const FDuckSunDrop& Drop : Drops)
	{
		Seed += 7;
		const FVector Place = Floors(Drop);
		const float Left = Drop.At - Age;
		if (const float Home = (Age - Gathered) / .55f; Home > 0.f && Home < 1.f && Left < 0.f && Gathered < Drop.At + BurnTime)
			StarAt.Add(FTransform(FRotator(0.f, Age * 300.f, 0.f), FMath::Lerp(Place, Body + FVector(0., 0., 150.), double(Home * Home)) + FVector(0., 0., 40.), FVector(1.7)));
		if (Left > 0.f && Left < DropTime)
		{
			const double High = 2200. * FMath::Pow(Left / DropTime, 1.3f);
			StarAt.Add(FTransform(FRotator(0.f, Age * 300.f, 0.f), Place + FVector(0., 0., High + 40.), FVector(2.6)));
			BeamAt.Add(FTransform(FRotator(90.f, 0.f, 0.f), Place + FVector(0., 0., High + 60.), FVector(3.6, 1.3, 1.3)));
		}
		else if (IsBurning(Drop, Age))
		{
			const float Life = FMath::Clamp((Age - Drop.At) / .08f, 0.f, 1.f) * FMath::Clamp((Drop.At + BurnTime - Age) / .35f, 0.f, 1.f);
			for (int32 I = 0; I < 9; ++I)
			{
				const FVector Way = FRotator(0., I * 45. + Seed, 0.).Vector();
				AddFlame(Place + (I < 8 ? Way * (BurnRadius - 20.) : FVector::ZeroVector) + FVector(0., 0., 20.), (I < 8 ? .8f : 1.5f) * Life, 1.6f, float(I + Seed));
				if (I < 8 && Life > .05f) AddLine(Place + Way * BurnRadius + FVector(0., 0., 5.), Place + FRotator(0., (I + 1) * 45. + Seed, 0.).Vector() * BurnRadius + FVector(0., 0., 5.), 9.f * Life);
			}
		}
	}
}
