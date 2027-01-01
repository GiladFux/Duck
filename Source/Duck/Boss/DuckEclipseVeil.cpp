#include "Boss/DuckEclipseVeil.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckVeilFight
{
	constexpr float LessonTime = 2.7f, GreatTime = 1.9f;
	constexpr float GreatRadius = 1700.f, GreatReach = 850.f;	// Nobody is further than this from the way out
	constexpr float SwingReach = 560.f, SwingAngle = 85.f;
	constexpr float DropTime = .8f, Beat = .6f;		// UDuckVeilBody beats the time with .75 of the wind-up
	const FLinearColor Gold(1.f, .46f, .05f), Violet(.36f, .10f, 1.f);

	ADuckWorldBuilder* FindBuilder(UWorld* World)
	{
		TActorIterator<ADuckWorldBuilder> It(World);
		return It ? *It : nullptr;
	}
}

// ---------------------------------------------------------------- Signs on the floor

ADuckVeilMark::ADuckVeilMark()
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
	Signs = Add(TEXT("Signs"));
	Lines = Add(TEXT("Lines"));
}

void ADuckVeilMark::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckVeilMark, bSun, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckVeilMark, Radius, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckVeilMark, HalfAngle, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckVeilMark, Duration, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckVeilMark, StartTime, COND_InitialOnly);
}

ADuckVeilMark* ADuckVeilMark::Begin(ADuckEclipseVeil& Veil, bool bSun, const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Seconds)
{
	UWorld* World = Veil.GetWorld();
	const FTransform Place(FRotator(0.f, Facing.Rotation().Yaw, 0.f), Center);
	auto* Mark = World->SpawnActorDeferred<ADuckVeilMark>(StaticClass(), Place, &Veil, &Veil, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Mark->bSun = bSun;
	Mark->Radius = Radius;
	Mark->HalfAngle = HalfAngle;
	Mark->Duration = Seconds;
	Mark->StartTime = World->GetTimeSeconds();
	Mark->SetLifeSpan(Seconds + BurstTime);
	Mark->FinishSpawning(Place);
	return Mark;
}

float ADuckVeilMark::GetAge() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return FMath::Max(0.f, float((State && !HasAuthority() ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds()) - StartTime));
}

bool ADuckVeilMark::IsLit(const FVector& Point) const
{
	if (!Builder.IsValid()) Builder = DuckVeilFight::FindBuilder(GetWorld());
	return Builder.IsValid() && Builder->IsInLight(Point);
}

bool ADuckVeilMark::IsInShape(const FVector& Point) const
{
	const FVector To = Point - GetActorLocation();
	const double Away = To.Size2D();
	return Away <= Radius && (HalfAngle >= 180.f || Away < 90. || FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()) >= FMath::Cos(FMath::DegreesToRadians(HalfAngle)));
}

bool ADuckVeilMark::Covers(const FVector& Point) const { return IsInShape(Point) && IsLit(Point) != bSun; }

void ADuckVeilMark::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetActorTickEnabled(false);
		return;
	}
	Signs->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, bSun ? TEXT("/Game/Duck/Meshes/SM_Veil_SignSun.SM_Veil_SignSun") : TEXT("/Game/Duck/Meshes/SM_Veil_SignMoon.SM_Veil_SignMoon")));
	Lines->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	if (UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")))
	{
		Glow = UMaterialInstanceDynamic::Create(Base, this);
		for (UInstancedStaticMeshComponent* Mesh : {Signs.Get(), Lines.Get()})
			for (int32 Slot = 0; Slot < FMath::Max(1, Mesh->GetNumMaterials()); ++Slot) Mesh->SetMaterial(Slot, Glow);
	}
	// A small one is a single big sign. A large one is a field of them.
	const FVector Middle = GetActorLocation();
	if (Radius <= 400.f && HalfAngle >= 180.f)
	{
		SignSize = Radius;
		Places.Add(Middle);
	}
	else
	{
		const double Gap = Radius > 800.f ? 290. : 165.;
		SignSize = Gap * .44;
		const int32 Rows = FMath::CeilToInt(Radius / (Gap * .87));
		for (int32 Row = -Rows; Row <= Rows; ++Row) for (int32 Column = -Rows - 1; Column <= Rows + 1; ++Column)
		{
			const FVector Spot = Middle + FVector(Row * Gap * .87, (Column + (Row & 1) * .5) * Gap, 0.);
			if (FVector::Dist2D(Spot, Middle) < Radius - SignSize * .6 && IsInShape(Spot)) Places.Add(Spot);
		}
	}
	for (int32 I = Places.Num() - 1; I >= 0; --I)
	{
		FHitResult Hit;
		if (GetWorld()->LineTraceSingleByObjectType(Hit, Places[I] + FVector(0., 0., 160.), Places[I] - FVector(0., 0., 260.), FCollisionObjectQueryParams(ECC_WorldStatic))) Places[I].Z = Hit.ImpactPoint.Z;
		else if (Places.Num() > 1) Places.RemoveAt(I);
	}
	Trace();
	Draw();
}

void ADuckVeilMark::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	// The light may turn meanwhile.
	if (GetAge() > NextTrace && GetAge() < Duration) Trace();
	Draw();
}

/** Looks for the border between light and dark on lines along both axes */
void ADuckVeilMark::Trace()
{
	NextTrace = GetAge() + .12f;
	Border.Reset();
	if (Radius <= 400.f && HalfAngle >= 180.f) return;
	constexpr double Step = 75.;
	const int32 Half = FMath::CeilToInt(Radius / Step);
	TArray<bool> Lit;
	Lit.SetNumUninitialized(FMath::Square(2 * Half + 1));
	auto At = [&](int32 X, int32 Y) { return GetActorLocation() + FVector(X * Step, Y * Step, 6.); };
	auto Is = [&](int32 X, int32 Y) -> bool& { return Lit[(X + Half) * (2 * Half + 1) + Y + Half]; };
	for (int32 X = -Half; X <= Half; ++X) for (int32 Y = -Half; Y <= Half; ++Y) Is(X, Y) = IsLit(At(X, Y));
	auto Between = [&](FVector A, FVector B, bool bFirst)
	{
		for (int32 I = 0; I < 4; ++I)
		{
			const FVector Middle = (A + B) * .5;
			(IsLit(Middle) == bFirst ? A : B) = Middle;
		}
		if (IsInShape(A)) Border.Add(A);
	};
	for (int32 X = -Half; X <= Half; ++X) for (int32 Y = -Half; Y <= Half; ++Y)
	{
		if (X < Half && Is(X, Y) != Is(X + 1, Y)) Between(At(X, Y), At(X + 1, Y), Is(X, Y));
		if (Y < Half && Is(X, Y) != Is(X, Y + 1)) Between(At(X, Y), At(X, Y + 1), Is(X, Y));
	}
}

void ADuckVeilMark::Put(UInstancedStaticMeshComponent& Mesh, int32& Used, const FTransform& Pose)
{
	if (Used < Mesh.GetInstanceCount()) Mesh.UpdateInstanceTransform(Used, Pose, true, false, true);
	else Mesh.AddInstance(Pose, true);
	++Used;
}

void ADuckVeilMark::Draw()
{
	const float Age = GetAge();
	const float Done = FMath::Clamp(Age / FMath::Max(.01f, Duration), 0.f, 1.f);
	// At the blow each sign shoots up as a pillar of its own shape.
	const float Burst = FMath::Clamp((Age - Duration) / BurstTime, 0.f, 1.f);
	const float Up = FMath::Sin(FMath::Sqrt(Burst) * PI);
	const float Hot = FMath::Clamp((Done - .75f) / .2f, 0.f, 1.f);
	if (Glow)
	{
		const FLinearColor Color = bSun ? DuckVeilFight::Gold : DuckVeilFight::Violet;
		Glow->SetVectorParameterValue(TEXT("Color"), Color);
		Glow->SetVectorParameterValue(TEXT("EmissiveColor"), Color * (1.1f + 1.9f * Hot));
	}
	int32 Used = 0, Bars = 0;
	const FVector Middle = GetActorLocation();
	const bool bSingle = Places.Num() == 1;
	for (const FVector& Place : Places)
	{
		bool bShown = Covers(Place);
		for (int32 I = 0; bSingle && !bShown && I < 8; ++I) bShown = Covers(Place + FRotator(0., 45. * I, 0.).Vector() * Radius * .9);
		if (!bShown) continue;
		const float Size = SignSize / 100.f * (Burst > 0.f ? 1.f - .8f * Burst : FMath::Lerp(.35f, 1.f, FMath::Sqrt(Done)));
		const float Turn = bSun ? Age * 40.f : 18.f * FMath::Sin(Age * 3.f);
		Put(*Signs, Used, FTransform(FRotator(0.f, Turn, 0.f), Place + FVector(0., 0., 5. + 22. * Up), FVector(Size, Size, 1.f + 11.f * Up)));
	}
	if (Burst <= 0.f)
	{
		// The rim, where it hurts
		const bool bWhole = HalfAngle >= 180.f;
		const int32 Pieces = FMath::Clamp(FMath::RoundToInt(Radius * FMath::DegreesToRadians(2.f * HalfAngle) / 90.f), 16, 96);
		const float Wide = 2.f * HalfAngle / Pieces;
		for (int32 I = 0; I < Pieces; ++I)
		{
			const FRotator Way(0., GetActorRotation().Yaw - HalfAngle + (I + .5f) * Wide, 0.);
			const FVector Place = Middle + Way.Vector() * Radius;
			if (!Covers(Middle + Way.Vector() * (Radius - 8.))) continue;
			Put(*Lines, Bars, FTransform(FRotator(0., Way.Yaw + 90., 0.), Place + FVector(0., 0., 6.), FVector(Radius * FMath::DegreesToRadians(Wide) / 100.f + .02f, .10f, .05f)));
		}
		if (!bWhole) for (const float Edge : {-1.f, 1.f}) for (int32 I = 0; I < 7; ++I)
		{
			const FRotator Way(0., GetActorRotation().Yaw + Edge * HalfAngle, 0.);
			const FVector Place = Middle + Way.Vector() * Radius * (I + .5) / 7.;
			if (IsLit(Place) != bSun) Put(*Lines, Bars, FTransform(Way, Place + FVector(0., 0., 6.), FVector(Radius / 700.f, .10f, .05f)));
		}
		for (const FVector& Place : Border) Put(*Lines, Bars, FTransform(FRotator(0., 45., 0.), Place, FVector(.24f, .24f, .06f)));
	}
	const FTransform Hidden(FQuat::Identity, Middle - FVector(0., 0., 500.), FVector::ZeroVector);
	while (Used < Signs->GetInstanceCount()) Put(*Signs, Used, Hidden);
	while (Bars < Lines->GetInstanceCount()) Put(*Lines, Bars, Hidden);
	Signs->MarkRenderStateDirty();
	Lines->MarkRenderStateDirty();
}

// ---------------------------------------------------------------- The Veil

ADuckEclipseVeil::ADuckEclipseVeil()
{
	Form = EDuckBossForm::Eclipse;
	MakeBody<UDuckVeilBody>(UDuckVeilBody::Radius, UDuckVeilBody::HalfHeight);
}

void ADuckEclipseVeil::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter)
{
	Super::InitBossForStage(StageIndex, ThreatLevel, InArenaCenter);
	Lessons = 0;
	Opening = EVeilAttack::None;
}

TConstArrayView<float> ADuckEclipseVeil::PhaseStarts() const
{
	static constexpr float Starts[] = {.66f, .33f};
	return Starts;
}

bool ADuckEclipseVeil::IsLit(const FVector& Point) const
{
	const ADuckWorldBuilder* Builder = DuckVeilFight::FindBuilder(GetWorld());
	return Builder && Builder->IsInLight(Point);
}

bool ADuckEclipseVeil::ForceSky(EVeilAttack Next, bool bWithSun)
{
	TGuardValue<TOptional<bool>> Keep(Forced, bWithSun);
	return ForceAttack(int32(Next));
}

bool ADuckEclipseVeil::FindBorder(const FVector& Near, double Within, FVector& Out) const
{
	const bool bHere = IsLit(Near);
	for (double Away = 100.; Away <= Within; Away += 100.) for (int32 I = 0; I < 24; ++I)
	{
		const FVector Way = FRotator(0., 15. * I, 0.).Vector();
		if (IsLit(Near + Way * Away) == bHere) continue;
		Out = Near + Way * (Away - 50.);
		return true;
	}
	return false;
}

int32 ADuckEclipseVeil::PickAttack(ADuckPlayerCharacter& Target, double Distance)
{
	if (Opening != EVeilAttack::None)
	{
		const EVeilAttack First = Opening;
		Opening = EVeilAttack::None;
		return int32(First);
	}
	FVector Border;
	const bool bBorder = FindBorder(Target.GetCharacterMovement()->GetActorFeetLocation(), DuckVeilFight::GreatReach, Border);
	if (Lessons < 2 && bBorder) return int32(EVeilAttack::Great);
	TArray<TPair<EVeilAttack, float>, TInlineAllocator<8>> Options;
	auto Offer = [&](EVeilAttack Option, float Weight) { if (Weight > 0.f && int32(Option) != LastAttack) Options.Emplace(Option, Weight); };
	Offer(EVeilAttack::Great, bBorder && BossPhase < 3 ? 3.f : 0.f);
	if (BossPhase >= 2) Offer(EVeilAttack::Orbit, Distance < 2150. ? 5.f : 0.f);
	if (BossPhase >= 3) Offer(EVeilAttack::Eclipse, FVector::Dist2D(Target.GetActorLocation(), ArenaCenter) < 3200. ? 5.f : 0.f);
	Offer(EVeilAttack::Sweep, Distance < 1500. ? 4.f : 1.f);
	Offer(EVeilAttack::Call, Distance > 450. ? 4.f : 1.f);
	Offer(EVeilAttack::Whirl, Distance < 340. ? 4.f : 0.f);
	float Sum = 0.f;
	for (const auto& Option : Options) Sum += Option.Value;
	float Roll = FMath::FRand() * Sum;
	for (const auto& Option : Options) if ((Roll -= Option.Value) <= 0.f) return int32(Option.Key);
	return 0;
}

ADuckPlayerCharacter* ADuckEclipseVeil::Aim()
{
	ADuckPlayerCharacter* Target = GetFocusTarget();
	if (Target) FaceNow(Target->GetActorLocation());
	return Target;
}

/** The sun rings high and bright, the moon low and dark. */
void ADuckEclipseVeil::Sing(float Volume)
{
	Cry(bSun ? TEXT("SFX_WardChime") : TEXT("SFX_BellToll"), bSun ? 1.35f : .75f, Volume);
}

ADuckVeilMark* ADuckEclipseVeil::Warn(const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Seconds)
{
	Skies.RemoveAll([](const auto& Mark) { return !Mark.IsValid(); });
	ADuckVeilMark* Mark = ADuckVeilMark::Begin(*this, bSun, Center, Facing, Radius, HalfAngle, Seconds);
	Skies.Add(Mark);
	return Mark;
}

void ADuckEclipseVeil::Land(const TWeakObjectPtr<ADuckVeilMark>& Mark, float Height, float Damage, bool bNeedsSight)
{
	if (!Mark.IsValid()) return;
	const FVector Middle = Mark->GetActorLocation();
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const FVector Foot = Player->GetCharacterMovement()->GetActorFeetLocation();
		if (!Mark->Covers(Foot) || Foot.Z - Middle.Z > Height || Foot.Z - Middle.Z < -160.) continue;
		if (bNeedsSight && !HasSight(Middle + FVector(0., 0., 90.), *Player)) continue;
		Hurt(*Player, Damage, (Foot - Middle).GetSafeNormal2D() * 420. + FVector(0., 0., 260.));
		if (IsDead()) return;
	}
}

/** Glides to where the target is heading, not to where it is */
float ADuckEclipseVeil::Approach(float At, double Gap)
{
	static constexpr float Seconds = .27f;
	After(At, [this, Gap]()
	{
		ADuckPlayerCharacter* Target = Aim();
		if (!Target) return;
		const FVector To = Lead(*Target, Seconds + .5f) - Feet();
		const double Length = FMath::Min(To.Size2D() - Gap, 1300.);
		if (Length < 205.) return;
		Strike(EVeilPose::Glide);
		Cry(TEXT("SFX_GaleCast"), 1.3f, .5f);
		Dash(Feet() + To.GetSafeNormal2D() * Length, 0.f, float(Length) / (Seconds - .06f), 0.f, 0.f);
	});
	return At + Seconds;
}

float ADuckEclipseVeil::Swing(float At, float Windup)
{
	using namespace DuckVeilFight;
	After(At, [=, this]()
	{
		// Ahead of whoever runs past her
		if (const ADuckPlayerCharacter* Target = Aim()) FaceNow(Lead(*Target, Windup * .6f));
		Strike(bSun ? EVeilPose::SunSweep : EVeilPose::MoonSweep, Windup);
		Sing(.8f);
		const TWeakObjectPtr<ADuckVeilMark> Mark = Warn(Feet(), GetActorForwardVector(), SwingReach, SwingAngle, Windup);
		After(At + Windup, [=, this]()
		{
			Cry(TEXT("SFX_EnergyWaveSlash"), bSun ? 1.15f : .75f);
			MulticastSpawnVfx(Feet() + GetActorForwardVector() * 380. + FVector(0., 0., bSun ? 120. : 30.), bSun ? Gold : Violet, 60.f, 260.f, .25f, EDuckVfxShape::ShockwaveRing);
			Land(Mark, bSun ? 190.f : 55.f, .8f, true);
		});
	});
	return At + Windup + .2f;
}

void ADuckEclipseVeil::Drop(float At, const FVector& Spot, float Radius, float Damage)
{
	using namespace DuckVeilFight;
	After(At, [=, this]()
	{
		FVector Floor;
		if (!FindFloor(Spot, Floor)) return;
		const TWeakObjectPtr<ADuckVeilMark> Mark = Warn(Floor, FVector::ForwardVector, Radius, 180.f, DropTime);
		After(At + DropTime, [=, this]()
		{
			MulticastSpawnVfx(Floor + FVector(0., 0., 40.), bSun ? Gold : Violet, Radius * .3f, Radius, .25f, EDuckVfxShape::SphereBurst);
			Land(Mark, 150.f, Damage, false);
		});
	});
}

bool ADuckEclipseVeil::BeginAttack(int32 Next, ADuckPlayerCharacter& Target)
{
	using namespace DuckVeilFight;
	const FVector Foot = Target.GetCharacterMovement()->GetActorFeetLocation();
	// Mostly the one that burns where the target stands. Now and then the other: then it is right to stay.
	bSun = Forced.IsSet() ? Forced.GetValue() : IsLit(Foot) != (FMath::FRand() < .78f);
	float End = 0.f;
	switch (EVeilAttack(Next))
	{
	case EVeilAttack::Great:
	{
		FVector Border, Middle;
		if (!FindBorder(Foot, GreatReach, Border) || !FindFloor(FMath::Lerp(Border, Foot, .35), Middle)) return false;
		const bool bLesson = Lessons < 2;
		if (!Forced.IsSet() && bLesson) bSun = Lessons == 0;
		const float Windup = bLesson ? LessonTime : GreatTime;
		FaceNow(Foot);
		Strike(bSun ? EVeilPose::SunHigh : EVeilPose::MoonLow, Windup);
		Sing(1.2f);
		After(Windup * .5f, [this]() { Sing(1.2f); });
		const TWeakObjectPtr<ADuckVeilMark> Mark = Warn(Middle, FVector::ForwardVector, GreatRadius, 180.f, Windup);
		// Close during the opening lessons. The floor mark stays where it was announced.
		if (bLesson)
		{
			const FVector To = Foot - Feet();
			const double Travel = FMath::Min(To.Size2D() - 650., 1800.);
			if (Travel > 200.) Dash(Feet() + To.GetSafeNormal2D() * Travel, 0.f, 1200.f, 0.f, 0.f);
		}
		After(Windup, [=, this]()
		{
			++Lessons;
			Cry(bSun ? TEXT("SFX_SunBolt") : TEXT("SFX_MoonBlast"), bSun ? .8f : .65f, 1.3f);
			MulticastSpawnVfx(Middle + FVector(0., 0., 40.), bSun ? Gold : Violet, 200.f, GreatRadius, .4f, EDuckVfxShape::ShockwaveRing);
			Land(Mark, 1000.f, 1.1f, false);
		});
		After(Windup + .45f, [this]() { Strike(EVeilPose::Worn); FinishAttack(1.3f); });
		return true;
	}
	case EVeilAttack::Sweep:
		End = Swing(Approach(0.f, 260.), .76f);
		if (BossPhase == 1) End = Swing(Approach(End, 260.), .65f);
		else
		{
			// Fold through her opponent and strike with the other hand. Lock the new fan only after arrival.
			After(End, [this]()
			{
				const auto* Prey = GetFocusTarget();
				if (!Prey) return;
				const FVector Before = Feet();
				const FVector Ahead = Lead(*Prey, .2f);
				bSun = !bSun;
				if (!Blink(Ahead + (Ahead - Before).GetSafeNormal2D() * 360.)) return;
				Cry(TEXT("SFX_PhantomStep"), 1.1f);
				for (const FVector& Spot : {Before, Feet()})
					MulticastSpawnVfx(Spot + FVector(0., 0., 115.), bSun ? Gold : Violet, 45.f, 280.f, .28f, EDuckVfxShape::SphereBurst);
			});
			End = Swing(End + .1f, .75f);
		}
		After(End + .1f, [this]() { Strike(EVeilPose::Worn); FinishAttack(1.f); });
		return true;
	case EVeilAttack::Call:
	{
		constexpr int32 Beats = 5;
		FaceNow(Foot);
		Strike(bSun ? EVeilPose::SunCall : EVeilPose::MoonCall, DropTime);
		// She drifts aside while she calls.
		const FRotator Was = GetActorRotation();
		if (Dash(Feet() + GetActorRightVector() * (FMath::RandBool() ? 900. : -900.), 0.f, 300.f, 0.f, 0.f)) SetActorRotation(Was);
		for (int32 Count = 0; Count < Beats; ++Count) After(Count * Beat, [=, this]()
		{
			Sing(.55f);
			for (const ADuckPlayerCharacter* Player : LivingPlayers())
			{
				if (bSun) Drop(Count * Beat, Lead(*Player, DropTime), 250.f, .55f);
				else if (Count % 2 == 0)
				{
					// A row of moons that runs on past where the player will be
					const FVector Ahead = Lead(*Player, DropTime + .14f);
					const FVector Way = (Ahead - Feet()).GetSafeNormal2D();
					const double Near = FMath::Max(260., FVector::Dist2D(Ahead, Feet()) - 580.);
					for (int32 I = 0; I < 6; ++I) Drop(Count * Beat + .07f * I, Feet() + Way * (Near + 290. * I), 165.f, .55f);
				}
			}
		});
		for (int32 Count = 0; Count < Beats; ++Count) After(Count * Beat + DropTime, [=, this]() { Cry(bSun ? TEXT("SFX_FireBurst") : TEXT("SFX_MoonBlast"), 1.25f, .6f); });
		After((Beats - 1) * Beat + DropTime + .45f, [this]() { FinishAttack(); });
		return true;
	}
	case EVeilAttack::Orbit:
	{
		// Aim the outward arc through the target. The return path bends to the other side.
		const FVector To = Lead(Target, .55f) - Feet();
		const double Trip = FMath::Clamp((To.Size2D() - 170.) / 1980., 0., 1.);
		const double Bend = UDuckVeilBody::OrbitPoint(float(Trip), bSun).Rotation().Yaw;
		FaceNow(Feet() + To.RotateAngleAxis(-Bend, FVector::UpVector));
		Strike(bSun ? EVeilPose::SunOrbit : EVeilPose::MoonOrbit, UDuckVeilBody::OrbitWindup);
		Sing();
		constexpr int32 StepsPerLeg = 7;
		for (int32 I = 0; I <= 2 * StepsPerLeg; ++I)
		{
			const float Travel = float(I) / StepsPerLeg;
			const FVector Place = Feet() + GetActorRotation().RotateVector(UDuckVeilBody::OrbitPoint(Travel, bSun) * FVector(1., 1., 0.));
			Drop(Travel * UDuckVeilBody::OrbitLeg, Place, 185.f, .45f);
		}
		After(UDuckVeilBody::OrbitWindup, [this]() { Cry(TEXT("SFX_ScytheThrow"), 1.2f); });
		After(UDuckVeilBody::OrbitWindup + UDuckVeilBody::OrbitLeg, [this]() { Sing(); });
		After(UDuckVeilBody::OrbitWindup + 2.f * UDuckVeilBody::OrbitLeg + .28f, [this]() { FinishAttack(); });
		return true;
	}
	case EVeilAttack::Eclipse:
	{
		const ADuckWorldBuilder* Builder = FindBuilder(GetWorld());
		if (!Builder) return false;
		const TArray<FVector> Pools = Builder->GetLightPools();
		if (Pools.IsEmpty()) return false;
		FVector Middle = ArenaCenter;
		Middle.Z = FloorZ();
		FaceNow(Foot);
		bSun = true;
		Strike(EVeilPose::SunHigh, 2.1f);
		Sing(1.2f);
		const TWeakObjectPtr<ADuckVeilMark> Sun = Warn(Middle, FVector::ForwardVector, 3000.f, 180.f, 2.1f);
		After(2.1f, [this, Sun, Middle]()
		{
			Cry(TEXT("SFX_SunBolt"), .7f, 1.2f);
			MulticastSpawnVfx(Middle, Gold, 160.f, 3000.f, .4f, EDuckVfxShape::ShockwaveRing);
			Land(Sun, 1000.f, 1.15f, false);
		});
		// The outer band of every pool is safe during both beats.
		After(2.42f, [this, Pools]()
		{
			bSun = false;
			Strike(EVeilPose::MoonLow, 1.48f);
			Sing(1.2f);
			for (const FVector& Pool : Pools)
			{
				const TWeakObjectPtr<ADuckVeilMark> Moon = Warn(Pool, FVector::ForwardVector, 830.f, 180.f, 1.48f);
				After(GetAttackTime() + 1.48f, [this, Moon, Pool]()
				{
					Cry(TEXT("SFX_MoonBlast"), .8f, .55f);
					MulticastSpawnVfx(Pool, Violet, 100.f, 830.f, .35f, EDuckVfxShape::ShockwaveRing);
					Land(Moon, 1000.f, .9f, false);
				});
			}
		});
		After(4.25f, [this]() { Strike(EVeilPose::Worn); FinishAttack(1.15f); });
		return true;
	}
	case EVeilAttack::Whirl:
		Strike(EVeilPose::Whirl, .65f);
		WarnFan(Feet(), GetActorForwardVector(), 390.f, 180.f, .65f);
		Cry(TEXT("SFX_BossTelegraph"), 1.4f, .7f);
		After(.65f, [this]()
		{
			Cry(TEXT("SFX_GaleCast"), 1.1f);
			MulticastSpawnVfx(Feet() + FVector(0., 0., 60.), GetMarkColor(), 120.f, 430.f, .3f, EDuckVfxShape::ShockwaveRing);
			HitFan(Feet(), GetActorForwardVector(), 390.f, 180.f, 190.f, .65f, 1000.f);
		});
		After(1.5f, [this]() { FinishAttack(); });
		return true;
	default:
		return false;
	}
}

float ADuckEclipseVeil::BeginPhase(int32 Phase)
{
	Lessons = 2;
	Opening = Phase == 2 ? EVeilAttack::Orbit : EVeilAttack::Eclipse;
	Aim();
	Strike(EVeilPose::Call, .62f);
	SetArena(Phase - 1);
	Cry(TEXT("SFX_BellToll"), .6f, 1.3f);
	After(.62f, [this]()
	{
		Cry(TEXT("SFX_RealmFall"), 1.1f, 1.1f);
		for (bool bDay : {true, false})
		{
			const double Side = bDay ? 1. : -1.;
			const FVector At = BossPhase == 2 ? Feet() + GetActorRightVector() * (200. * Side) + FVector(0., 0., 350.) : Feet() + FVector(0., 0., 486.);
			MulticastSpawnVfx(At, bDay ? DuckVeilFight::Gold : DuckVeilFight::Violet, 80.f, bDay ? 550.f : 390.f, .35f, EDuckVfxShape::SphereBurst);
		}
	});
	return .95f;
}

/** Keeps a wing's length away and floats around her target */
void ADuckEclipseVeil::Stalk(ADuckPlayerCharacter& Target, float DeltaTime)
{
	Face(Target.GetActorLocation(), DeltaTime, 6.f);
	CircleLeft -= DeltaTime;
	if (CircleLeft <= 0.f)
	{
		CircleLeft = FMath::FRandRange(1.2f, 2.4f);
		Circle = FMath::RandBool() ? 1.f : -1.f;
	}
	const FVector To = (Target.GetActorLocation() - GetActorLocation()) * FVector(1., 1., 0.);
	const double Distance = To.Size();
	FVector Way = To.GetSafeNormal2D();
	if (Distance > 800.)
	{
		if (auto* AI = Cast<ADuckEnemyAIController>(GetController())) Way = AI->GetSteeredDirection(DeltaTime, Target.GetActorLocation(), Way);
		AddMovementInput(Way, 1.f);
		return;
	}
	const FVector Side(-Way.Y, Way.X, 0.);
	AddMovementInput((Side * Circle + Way * FMath::Clamp((Distance - 480.) / 250., -1., 1.)).GetSafeNormal2D(), .6f);
}

void ADuckEclipseVeil::ClearKind()
{
	for (const auto& Mark : Skies) if (Mark.IsValid()) Mark->Destroy();
	Skies.Reset();
}

FString ADuckEclipseVeil::DescribeAttack() const
{
	if (EVeilAttack(Attack) == EVeilAttack::Eclipse) return bSun ? TEXT("SUN  ·  Light pools or outer rim") : TEXT("MOON  ·  Leave the pool centers");
	if (EVeilAttack(Attack) == EVeilAttack::Orbit) return bSun ? TEXT("SUN  ·  Step clear of the returning arc or stay in light") : TEXT("MOON  ·  Step clear of the returning arc or stay in darkness");
	if (EVeilAttack(Attack) == EVeilAttack::Whirl) return TEXT("SILK  ·  Back off");
	if (EVeilAttack(Attack) == EVeilAttack::Great && Lessons < 2) return bSun ? TEXT("SUN  ·  Gold spares whoever stands in the light") : TEXT("MOON  ·  Violet spares whoever stands in the dark");
	if (EVeilAttack(Attack) == EVeilAttack::Sweep && !bSun) return TEXT("MOON  ·  Into the dark, or jump");
	return bSun ? TEXT("SUN  ·  Into the light") : TEXT("MOON  ·  Into the dark");
}
