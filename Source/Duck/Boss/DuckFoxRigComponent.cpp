#include "Boss/DuckFoxRigComponent.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"

namespace
{
	// Joints of the standing fox, the same as in Tools/blender/build_fox.py. Y is given for the right side.
	const FVector Spine(-10, 0, 240), NeckAt(98, 0, 262), HeadAt(166, 0, 352), JawAt(38, 0, -20), EarAt(6, 17, 33);
	const FVector FoxShoulder(84, 40, 226), Elbow(56, 46, 160), Wrist(78, 44, 52), FrontToe(90, 44, 0);
	const FVector Hip(-112, 34, 236), Knee(-84, 46, 152), Hock(-140, 44, 76), RearToe(-122, 44, 0);
	const FVector TailAt(-158, 0, 262);
	constexpr float TailLength[3] = {106.f, 120.f, 108.f};
	constexpr float TailPitchShare[3] = {0.35f, 0.77f, 1.19f};
	constexpr float TailYawShare[3] = {0.55f, 0.85f, 1.15f};

	FORCEINLINE float SideOf(int32 Leg) { return Leg % 2 ? 1.f : -1.f; }
	FORCEINLINE FVector Sided(const FVector& V, float Side) { return FVector(V.X, V.Y * Side, V.Z); }
	FORCEINLINE float Ease(float From, float To, float At) { return FMath::SmoothStep(From, To, At); }
	// Rises until Top, stays until Fall, and is gone at End
	float Hump(float At, float Top, float Fall, float End) { return Ease(0.f, Top, At) * (1.f - Ease(Fall, End, At)); }

	FDuckFoxKey Mix(const FDuckFoxKey& A, const FDuckFoxKey& B, float Alpha)
	{
		static_assert(sizeof(FDuckFoxKey) % sizeof(float) == 0);
		FDuckFoxKey Out;
		const float* From = reinterpret_cast<const float*>(&A);
		const float* To = reinterpret_cast<const float*>(&B);
		float* Into = reinterpret_cast<float*>(&Out);
		for (int32 I = 0; I < int32(sizeof(FDuckFoxKey) / sizeof(float)); ++I) Into[I] = FMath::Lerp(From[I], To[I], Alpha);
		return Out;
	}

	void SetFoot(FDuckFoxKey& Key, int32 Leg, float X, float Out, float Z, float Paw, float Free = 1.f)
	{
		Key.FootX[Leg] = X;
		Key.FootOut[Leg] = Out;
		Key.FootZ[Leg] = Z;
		Key.PawPitch[Leg] = Paw;
		Key.Free[Leg] = Free;
	}

	/** Turns a bone from where it was modelled to where it points now */
	FQuat Aim(const FVector& Modelled, const FVector& Now, const FVector& Right)
	{
		const FQuat From = FRotationMatrix::MakeFromXY(Modelled, FVector::RightVector).ToQuat();
		return FRotationMatrix::MakeFromXY(Now, Right).ToQuat() * From.Inverse();
	}
}

UDuckFoxRigComponent::UDuckFoxRigComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	// After the owner has moved, or planted feet would slide by a frame.
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	for (int32 Leg = 0; Leg < 4; ++Leg) FootSpot[Leg] = Sided(Leg < 2 ? FrontToe : RearToe, SideOf(Leg));
	for (int32 Tail = 0; Tail < 9; ++Tail) TailTips[Tail] = FVector(-400., (Tail - 4) * 70., 470. - FMath::Abs(Tail - 4) * 55.);
	HeadPose = FTransform(FRotator(-9.f, 0.f, 0.f), HeadAt);
	HipsPose = FTransform(Spine);
}

void UDuckFoxRigComponent::OnRegister()
{
	Super::OnRegister();
	if (GetWorld() && GetWorld()->IsGameWorld() && GetNetMode() != NM_DedicatedServer && Parts.IsEmpty()) BuildParts();
}

void UDuckFoxRigComponent::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	for (UStaticMeshComponent* Part : Parts) if (Part) Part->DestroyComponent();
	Parts.Reset();
	if (Glow) Glow->DestroyComponent();
	Glow = nullptr;
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UDuckFoxRigComponent::BuildParts()
{
	auto Add = [this](const TCHAR* Name)
	{
		auto* Part = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/SM_Fox_%s.SM_Fox_%s"), Name, Name)));
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetGenerateOverlapEvents(false);
		Part->SetCanEverAffectNavigation(false);
		Part->SetMobility(EComponentMobility::Movable);
		Part->SetReceivesDecals(false);
		Part->SetupAttachment(this);
		Part->RegisterComponent();
		const int32 Index = Parts.Add(Part);
		SetData(Index, 4, FMath::Frac(Index * 0.618f));
	};
	for (const TCHAR* Name : {TEXT("Hips"), TEXT("Chest"), TEXT("Neck"), TEXT("Head"), TEXT("Jaw"), TEXT("Ear"), TEXT("Ear")}) Add(Name);
	for (int32 Leg = 0; Leg < 4; ++Leg)
	{
		const bool bFront = Leg < 2;
		Add(bFront ? TEXT("LegFrontUpper") : TEXT("LegRearUpper"));
		Add(bFront ? TEXT("LegFrontLower") : TEXT("LegRearLower"));
		Add(bFront ? TEXT("PawFront") : TEXT("PawRear"));
	}
	for (int32 Tail = 0; Tail < 9; ++Tail) for (const TCHAR* Name : {TEXT("TailRoot"), TEXT("TailMid"), TEXT("TailTip"), TEXT("Flame")}) Add(Name);
	for (int32 Claw = 0; Claw < 2; ++Claw)
	{
		Add(TEXT("Flame"));
		Parts.Last()->SetCastShadow(false);
		Parts.Last()->SetVisibility(false);
	}
	for (int32 Tail = 0; Tail < 9; ++Tail) Parts[FirstTail + Tail * 4 + 3]->SetCastShadow(false);
	check(Parts.Num() == NumParts);

	Glow = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
	Glow->SetMobility(EComponentMobility::Movable);
	Glow->SetCastShadows(false);
	Glow->SetIntensityUnits(ELightUnits::Candelas);
	Glow->SetAttenuationRadius(950.f);
	Glow->SetSourceRadius(60.f);
	Glow->SetIntensity(0.f);
	Glow->SetupAttachment(this);
	Glow->RegisterComponent();
	ShownGone = -1.f;
	bPartsShown = bPartsShadow = true;
}

void UDuckFoxRigComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	PoseTime += DeltaTime;
	if (Parts.IsEmpty() || DeltaTime <= 0.f) return;

	Clock += DeltaTime;
	BlendAge += DeltaTime;
	Measure(DeltaTime);
	PushLook(DeltaTime);
	Current = Evaluate();
	if (BlendAge < BlendTime) Current = Mix(Before, Current, Ease(0.f, BlendTime, BlendAge));
	TickFeet(DeltaTime, Current);
	if (!bPartsShown)
	{
		HeadPose.SetLocation(HeadAt + FVector(0., 0., Current.Z));
		return;
	}
	PlaceBody(Current);
	PlaceTails(DeltaTime, Current);
}

/** Speed and turning come from where the rig really is, so they are right on every machine and for anything that carries it. */
void UDuckFoxRigComponent::Measure(float DeltaTime)
{
	const FVector Here = GetComponentLocation();
	const float Heading = GetComponentRotation().Yaw;
	const FVector Step = Here - LastPlace;
	if (!bStarted || Step.SizeSquared() > FMath::Square(FMath::Max(400.f, 9000.f * DeltaTime)))
	{
		// First tick or a teleport: stand here at once
		bStarted = true;
		Velocity = Push = FVector::ZeroVector;
		YawRate = 0.f;
		for (int32 Leg = 0; Leg < 4; ++Leg)
		{
			FootSpot[Leg] = Sided(Leg < 2 ? FrontToe : RearToe, SideOf(Leg));
			Feet[Leg].Plant = Feet[Leg].From = GetComponentTransform().TransformPosition(FootSpot[Leg]);
			Feet[Leg].Swing = -1.f;
		}
		for (FTail& Tail : Tails) for (int32 Link = 0; Link < 3; ++Link) Tail.Dir[Link] = Tail.Speed[Link] = FVector::ZeroVector;
	}
	else
	{
		const FVector Raw = Step / DeltaTime;
		const FVector Old = Velocity;
		Velocity = FMath::VInterpTo(Velocity, Raw, DeltaTime, 14.f);
		Push = FMath::VInterpTo(Push, ((Velocity - Old) / DeltaTime).GetClampedToMaxSize(9000.), DeltaTime, 10.f);
		YawRate = FMath::FInterpTo(YawRate, FMath::Clamp(FRotator::NormalizeAxis(Heading - LastYaw) / DeltaTime, -720.f, 720.f), DeltaTime, 9.f);
	}
	Speed = Velocity.Size2D() / FMath::Max(0.1, GetComponentScale().X);
	LastPlace = Here;
	LastYaw = Heading;

	// The nearest player in front holds her eye.
	const APawn* Prey = nullptr;
	double Best = FMath::Square(5000.);
	if (const AGameStateBase* State = GetWorld()->GetGameState())
	{
		for (const APlayerState* Player : State->PlayerArray)
		{
			const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
			if (!Pawn || Pawn == GetOwner() || Pawn->IsHidden()) continue;
			const double Far = FVector::DistSquared(Pawn->GetActorLocation(), Here);
			if (Far < Best) { Best = Far; Prey = Pawn; }
		}
	}
	FRotator Wanted = FRotator::ZeroRotator;
	if (Prey)
	{
		const FVector To = GetComponentTransform().InverseTransformPosition(Prey->GetActorLocation()) - HeadAt;
		Wanted = To.Rotation();
		if (FMath::Abs(Wanted.Yaw) > 130.f) Wanted = FRotator::ZeroRotator;
		Wanted.Yaw = FMath::Clamp(Wanted.Yaw, -58., 58.);
		Wanted.Pitch = FMath::Clamp(Wanted.Pitch, -30., 25.);
	}
	LookAt = FMath::RInterpTo(LookAt, Wanted, DeltaTime, 5.f);
}

// --- Poses -------------------------------------------------------------------

FDuckFoxKey UDuckFoxRigComponent::Locomotion() const
{
	const float Walk = Ease(25.f, 170.f, Speed);
	const float Run = Ease(560.f, 860.f, Speed);
	FDuckFoxKey Idle, Trot, Gallop;
	const float Breath = FMath::Sin(Clock * 1.9f);
	Idle.Z = -3.f + Breath * 1.8f;
	Idle.Pitch = Breath * 0.5f;
	Idle.NeckPitch = -9.f + FMath::Sin(Clock * 0.8f) * 2.5f;
	Idle.HeadPitch = -11.f;
	Idle.HeadRoll = FMath::Sin(Clock * 0.53f) * 3.f;
	Idle.Ears = 0.12f + 0.12f * FMath::Sin(Clock * 0.7f);
	Idle.Y = FMath::Sin(Clock * 0.6f) * 2.5f;

	const float Turn = GaitPhase * UE_TWO_PI;
	Trot.Z = -13.f + 4.f * FMath::Cos(Turn * 2.f);
	Trot.Roll = 2.5f * FMath::Sin(Turn);
	Trot.SideBend = 5.f * FMath::Sin(Turn);
	Trot.NeckPitch = -25.f + 2.5f * FMath::Cos(Turn * 2.f + 0.8f);
	Trot.HeadPitch = -9.f;
	Trot.Ears = 0.35f;
	Trot.TailPitch = 40.f;
	Trot.TailSpread = 78.f;

	// Bounding: the back folds while the hind legs reach forward, and stretches when they push.
	const float Fold = FMath::Cos(Turn - 0.5f);
	Gallop.Z = -34.f + 12.f * FMath::Sin(Turn + 0.6f);
	Gallop.Pitch = -7.f * FMath::Sin(Turn - 0.2f);
	Gallop.Arch = 5.f + 15.f * Fold;
	Gallop.NeckPitch = -32.f + 6.f * FMath::Sin(Turn - 0.2f);
	Gallop.HeadPitch = -6.f;
	Gallop.Ears = 0.85f;
	Gallop.Jaw = 7.f;
	Gallop.TailPitch = 17.f;
	Gallop.TailSpread = 44.f;
	Gallop.TailSway = 1.5f;

	FDuckFoxKey Key = Mix(Mix(Idle, Trot, Walk), Gallop, Run);
	Key.SideBend += FMath::Clamp(YawRate * 0.07f, -13.f, 13.f);
	Key.Roll += FMath::Clamp(YawRate * 0.045f * FMath::Min(1.f, Speed / 700.f), -12.f, 12.f);
	return Key;
}

FDuckFoxKey UDuckFoxRigComponent::Evaluate() const
{
	const FDuckFoxKey Ground = Locomotion();
	const float T = PoseTime;
	switch (Pose)
	{
	case EDuckFoxPose::Prowl:
		return Ground;

	case EDuckFoxPose::Crouch:
	{
		const float D = PoseDuration > 0.f ? PoseDuration : 0.6f;
		const float In = Ease(0.f, D * 0.45f, T);
		const float Tense = Ease(D * 0.45f, D, T);
		FDuckFoxKey Key = Ground;
		Key.Z = -84.f - 12.f * Tense + FMath::Sin(T * 58.f) * 1.4f * Tense;
		Key.X = -20.f - 26.f * Tense;
		Key.Y = FMath::Sin(T * 13.f) * 6.f * (1.f - Tense) * In;
		Key.Pitch = -4.f;
		Key.Arch = 13.f + 6.f * Tense;
		Key.NeckPitch = -38.f;
		Key.HeadPitch = -4.f;
		Key.Ears = 1.f;
		Key.Jaw = 10.f + 8.f * Tense;
		Key.TailPitch = 66.f + 12.f * Tense;
		Key.TailSpread = 58.f - 26.f * Tense;
		Key.TailSway = 2.2f;
		Key.TailStiff = 1.5f;
		return Mix(Ground, Key, In);
	}

	case EDuckFoxPose::Dash:
	{
		FDuckFoxKey Key;
		const float Shake = FMath::Sin(T * 46.f);
		Key.Z = -76.f + Shake;
		Key.X = 22.f;
		Key.Arch = -9.f;
		Key.NeckPitch = -40.f;
		Key.HeadPitch = -3.f;
		Key.Look = 0.25f;
		Key.Ears = 1.f;
		Key.Jaw = 16.f;
		for (int32 Leg = 0; Leg < 4; ++Leg)
		{
			const float Uneven = SideOf(Leg) * 11.f;
			if (Leg < 2) SetFoot(Key, Leg, 140.f + Uneven, -8.f, 52.f + Uneven * 0.6f, 6.f);
			else SetFoot(Key, Leg, -128.f + Uneven, -6.f, 44.f - Uneven * 0.6f, -78.f);
		}
		Key.TailPitch = 7.f;
		Key.TailSpread = 13.f;
		Key.TailSway = 1.8f;
		Key.TailStiff = 1.8f;
		Key.Flame = 1.35f;
		return Key;
	}

	case EDuckFoxPose::Leap:
	{
		const float Climb = FMath::Clamp(float(Velocity.Z) / 700.f, -1.f, 1.f) * 0.5f + 0.5f;
		FDuckFoxKey Up, Down;
		Up.Z = Down.Z = -20.f;
		Up.Pitch = 24.f;
		Up.Arch = -6.f;
		Up.NeckPitch = -24.f;
		Up.HeadPitch = 8.f;
		Down.Pitch = -20.f;
		Down.Arch = 9.f;
		Down.NeckPitch = -20.f;
		Down.HeadPitch = -28.f;
		Up.Ears = Down.Ears = 1.f;
		Up.Jaw = 8.f;
		Down.Jaw = 26.f;
		for (int32 Leg = 0; Leg < 4; ++Leg)
		{
			const float Uneven = SideOf(Leg) * 9.f;
			if (Leg < 2)
			{
				SetFoot(Up, Leg, 44.f + Uneven, -4.f, 118.f + Uneven, -72.f);
				SetFoot(Down, Leg, 88.f + Uneven, 5.f, 6.f + Uneven, 12.f);
			}
			else
			{
				SetFoot(Up, Leg, -92.f + Uneven, 0.f, -14.f, -66.f);
				SetFoot(Down, Leg, 26.f + Uneven, 6.f, 104.f - Uneven, -50.f);
			}
		}
		Up.TailPitch = -14.f;
		Up.TailSpread = 24.f;
		Down.TailPitch = 74.f;
		Down.TailSpread = 58.f;
		Up.TailStiff = Down.TailStiff = 1.5f;
		Up.Claw = 0.f;
		return Mix(Down, Up, Ease(0.f, 1.f, Climb));
	}

	case EDuckFoxPose::Land:
	{
		const float D = PoseDuration > 0.f ? PoseDuration : 0.65f;
		FDuckFoxKey Hit = Ground;
		Hit.Z = -98.f;
		Hit.X = 12.f;
		Hit.Pitch = -9.f;
		Hit.Arch = -5.f;
		Hit.NeckPitch = -34.f;
		Hit.HeadPitch = -10.f;
		Hit.Jaw = 24.f;
		Hit.Ears = 1.f;
		for (int32 Leg = 0; Leg < 4; ++Leg) SetFoot(Hit, Leg, Leg < 2 ? 34.f : -8.f, Leg < 2 ? 26.f : 16.f, 0.f, 0.f);
		Hit.TailPitch = 4.f;
		Hit.TailSpread = 82.f;
		Hit.TailStiff = 2.f;
		Hit.Flame = 1.5f;
		// The first moment is the impact itself, the rest is getting up.
		return Mix(Hit, Ground, Ease(D * 0.30f, D, T));
	}

	case EDuckFoxPose::SwipeLeft:
	case EDuckFoxPose::SwipeRight:
	{
		const int32 Leg = Pose == EDuckFoxPose::SwipeLeft ? 0 : 1;
		const float Side = SideOf(Leg);
		const float D = PoseDuration > 0.f ? PoseDuration : 0.55f;
		// Rears back with the paw high and wide, all tails thrown to the other side as a counterweight
		FDuckFoxKey Wind = Ground;
		Wind.X = -30.f;
		Wind.Y = -Side * 16.f;
		Wind.Z = -26.f;
		Wind.Pitch = 15.f;
		Wind.Yaw = Side * 17.f;
		Wind.Roll = -Side * 11.f;
		Wind.SideBend = Side * 12.f;
		Wind.NeckPitch = -16.f;
		Wind.HeadPitch = -12.f;
		Wind.HeadRoll = -Side * 13.f;
		Wind.Jaw = 15.f;
		Wind.Ears = 1.f;
		SetFoot(Wind, Leg, 62.f, 86.f, 236.f, 26.f);
		Wind.TailPitch = 40.f;
		Wind.TailSpread = 26.f;
		Wind.TailYaw = -Side * 58.f;
		Wind.TailStiff = 1.7f;
		Wind.Claw = 1.f;
		FDuckFoxKey Strike = Ground;
		Strike.X = 46.f;
		Strike.Y = -Side * 8.f;
		Strike.Z = -52.f;
		Strike.Pitch = -10.f;
		Strike.Yaw = -Side * 25.f;
		Strike.Roll = Side * 9.f;
		Strike.SideBend = -Side * 13.f;
		Strike.NeckPitch = -30.f;
		Strike.HeadPitch = -12.f;
		Strike.HeadRoll = Side * 8.f;
		Strike.Jaw = 25.f;
		Strike.Ears = 1.f;
		SetFoot(Strike, Leg, 128.f, -96.f, 26.f, -8.f);
		Strike.TailPitch = 34.f;
		Strike.TailSpread = 34.f;
		Strike.TailYaw = Side * 62.f;
		Strike.TailStiff = 2.f;
		Strike.Claw = 1.f;
		FDuckFoxKey Key = Mix(Ground, Wind, Ease(0.f, D * 0.55f, T));
		// Quivers for a moment before the blow, so it can be read
		if (T < D * 0.8f) Key.FootZ[Leg] += FMath::Sin(T * 50.f) * 3.f * Ease(D * 0.5f, D * 0.75f, T);
		const float Blow = FMath::Clamp((T - D * 0.80f) / (D * 0.20f), 0.f, 1.f);
		Key = Mix(Key, Strike, Blow * Blow);
		return Mix(Key, Ground, Ease(D + 0.12f, D + 0.52f, T));
	}

	case EDuckFoxPose::TailSlam:
	{
		const float D = PoseDuration > 0.f ? PoseDuration : 0.9f;
		FDuckFoxKey Rise = Ground;
		Rise.X = 14.f;
		Rise.Z = -34.f;
		Rise.Pitch = -13.f;
		Rise.NeckPitch = -12.f;
		Rise.HeadPitch = -14.f;
		Rise.Ears = 1.f;
		Rise.Jaw = 9.f;
		Rise.TailPitch = 86.f;
		Rise.TailSpread = 34.f;
		Rise.TailStiff = 1.6f;
		Rise.TailSway = 0.6f;
		Rise.Flame = 1.7f;
		FDuckFoxKey Slam = Ground;
		Slam.X = -16.f;
		Slam.Z = -46.f;
		Slam.Pitch = 13.f;
		Slam.Arch = 8.f;
		Slam.NeckPitch = -30.f;
		Slam.HeadPitch = -12.f;
		Slam.Jaw = 26.f;
		Slam.Ears = 1.f;
		Slam.TailPitch = -34.f;
		Slam.TailSpread = 104.f;
		Slam.TailStiff = 3.2f;
		Slam.TailSway = 0.f;
		Slam.Flame = 2.f;
		FDuckFoxKey Key = Mix(Ground, Rise, Ease(0.f, D * 0.6f, T));
		const float Blow = FMath::Clamp((T - D * 0.78f) / (D * 0.20f), 0.f, 1.f);
		Key = Mix(Key, Slam, Blow * Blow);
		return Mix(Key, Ground, Ease(D + 0.28f, D + 0.85f, T));
	}

	case EDuckFoxPose::TailFan:
	{
		FDuckFoxKey Key = Ground;
		Key.Z = -30.f + FMath::Sin(T * 2.6f) * 3.f;
		Key.Pitch = 7.f;
		Key.NeckPitch = -4.f;
		Key.HeadPitch = -15.f;
		Key.Jaw = 9.f + 3.f * FMath::Sin(T * 6.f);
		Key.Ears = 0.5f;
		SetFoot(Key, 0, 14.f, 18.f, 0.f, 0.f);
		SetFoot(Key, 1, 14.f, 18.f, 0.f, 0.f);
		Key.TailFan = 1.f;
		Key.TailStiff = 1.6f;
		Key.TailSway = 0.9f;
		Key.Flame = 1.9f;
		const float D = PoseDuration > 0.f ? FMath::Min(PoseDuration, 0.6f) : 0.45f;
		return Mix(Ground, Key, Ease(0.f, D, T));
	}

	case EDuckFoxPose::Howl:
	{
		const float D = PoseDuration > 0.f ? FMath::Min(PoseDuration, 0.9f) : 0.6f;
		FDuckFoxKey Inhale = Ground;
		Inhale.Z = -26.f;
		Inhale.Arch = 6.f;
		Inhale.NeckPitch = -36.f;
		Inhale.HeadPitch = -28.f;
		Inhale.Ears = 0.8f;
		FDuckFoxKey Key = Ground;
		Key.Z = -16.f;
		Key.X = -8.f;
		Key.Pitch = 9.f;
		Key.NeckPitch = 16.f + FMath::Sin(T * 3.1f) * 1.5f;
		Key.HeadPitch = 50.f + FMath::Sin(T * 37.f) * 0.8f;
		Key.HeadYaw = FMath::Sin(T * 1.7f) * 7.f;
		Key.Look = 0.f;
		Key.Jaw = 27.f + FMath::Sin(T * 31.f) * 1.5f;
		Key.Ears = 0.8f;
		SetFoot(Key, 0, 10.f, 12.f, 0.f, 0.f);
		SetFoot(Key, 1, 10.f, 12.f, 0.f, 0.f);
		Key.TailPitch = 60.f;
		Key.TailSpread = 80.f;
		Key.TailSway = 1.8f;
		Key.TailStiff = 1.3f;
		Key.Flame = 1.6f;
		return Mix(Mix(Ground, Inhale, Ease(0.f, D * 0.45f, T)), Key, Ease(D * 0.5f, D, T));
	}

	case EDuckFoxPose::Vanish:
	{
		const float D = PoseDuration > 0.f ? PoseDuration : 0.6f;
		FDuckFoxKey Key = Ground;
		Key.Z = -92.f;
		Key.Arch = 24.f;
		Key.SideBend = 20.f;
		Key.NeckPitch = -46.f;
		Key.HeadPitch = -42.f;
		Key.HeadYaw = 32.f;
		Key.Look = 0.f;
		Key.Ears = 1.f;
		Key.TailPitch = 72.f;
		Key.TailSpread = 40.f;
		Key.TailCurl = 1.75f;
		Key.TailStiff = 1.6f;
		Key.Flame = 2.f;
		return Mix(Ground, Key, Ease(0.f, D * 0.9f, T));
	}

	case EDuckFoxPose::Tired:
	{
		FDuckFoxKey Key = Ground;
		const float Pant = FMath::Sin(T * 7.5f);
		Key.Z = -48.f + Pant * 3.5f;
		Key.Pitch = -6.f + Pant * 0.8f;
		Key.Y = FMath::Sin(T * 1.4f) * 7.f;
		Key.Roll = FMath::Sin(T * 1.4f) * 3.f;
		Key.NeckPitch = -46.f + Pant * 2.f;
		Key.HeadPitch = -26.f;
		Key.HeadRoll = FMath::Sin(T * 1.1f) * 5.f;
		Key.Look = 0.35f;
		Key.Jaw = 17.f + Pant * 5.f;
		Key.Ears = 0.9f;
		SetFoot(Key, 0, 20.f, 18.f, 0.f, 0.f);
		SetFoot(Key, 1, 6.f, 20.f, 0.f, 0.f);
		Key.TailPitch = -52.f;
		Key.TailSpread = 44.f;
		Key.TailSway = 0.5f;
		Key.TailStiff = 0.7f;
		Key.Flame = 0.55f;
		return Mix(Ground, Key, Ease(0.f, 0.45f, T));
	}

	case EDuckFoxPose::Death:
	{
		FDuckFoxKey Reel = Ground;
		Reel.Z = -30.f;
		Reel.Pitch = 12.f;
		Reel.Roll = -8.f;
		Reel.NeckPitch = 12.f;
		Reel.HeadPitch = 38.f;
		Reel.HeadRoll = 16.f;
		Reel.Look = 0.f;
		Reel.Jaw = 26.f;
		Reel.Ears = 1.f;
		Reel.TailPitch = 80.f;
		Reel.TailSpread = 80.f;
		FDuckFoxKey Lie;
		Lie.Z = -184.f;
		Lie.Roll = 80.f;
		Lie.NeckPitch = -42.f;
		Lie.HeadPitch = -4.f;
		Lie.HeadYaw = 6.f;
		Lie.HeadRoll = 72.f;
		Lie.Look = 0.f;
		Lie.Jaw = 14.f;
		Lie.Ears = 0.7f;
		Lie.FootBody = 1.f;
		for (int32 Leg = 0; Leg < 4; ++Leg) SetFoot(Lie, Leg, (Leg < 2 ? 34.f : -30.f) + SideOf(Leg) * 16.f, -10.f, 26.f + SideOf(Leg) * 8.f, -34.f);
		Lie.TailPitch = -30.f;
		Lie.TailSpread = 52.f;
		Lie.TailSway = 0.f;
		Lie.TailStiff = 0.8f;
		Lie.Flame = 0.f;
		const float Fall = FMath::Clamp((T - 0.42f) / 0.62f, 0.f, 1.f);
		FDuckFoxKey Key = Mix(Mix(Ground, Reel, Ease(0.f, 0.3f, T)), Lie, Fall * Fall);
		// A last bounce
		Key.Z += 9.f * FMath::Sin(FMath::Clamp((T - 1.04f) / 0.26f, 0.f, 1.f) * UE_PI);
		return Key;
	}
	}
	return Ground;
}

// --- Feet --------------------------------------------------------------------

/** Every paw stays where it was set down until its turn comes, so nothing skates. */
void UDuckFoxRigComponent::TickFeet(float DeltaTime, const FDuckFoxKey& Key)
{
	const FTransform& Rig = GetComponentTransform();
	const FVector Going = Rig.InverseTransformVector(Velocity) * FVector(1., 1., 0.);
	const float Run = Ease(560.f, 860.f, Speed);
	const bool bMoving = Speed > 45.f;
	const float Stride = FMath::Min(165.f + Speed * 0.28f, 620.f);
	const float Cycle = Stride / FMath::Max(Speed, 60.f);
	const float Airborne = FMath::Lerp(0.40f, 0.70f, Run);
	if (bMoving) GaitPhase = FMath::Frac(GaitPhase + DeltaTime / Cycle);

	// Trot: diagonal pairs. Gallop: hind legs together, then the front legs.
	constexpr float Trot[4] = {0.f, 0.5f, 0.5f, 0.f};
	constexpr float Gallop[4] = {0.52f, 0.62f, 0.10f, 0.f};
	int32 Lifted = 0;
	for (const FFoot& Foot : Feet) Lifted += Foot.Swing >= 0.f;

	for (int32 Leg = 0; Leg < 4; ++Leg)
	{
		FFoot& Foot = Feet[Leg];
		const float Side = SideOf(Leg);
		const FVector Home = Sided(Leg < 2 ? FrontToe : RearToe, Side) + FVector(0., -Side * 13. * Run, 0.);
		const float Before_ = Foot.Cycle;
		Foot.Cycle = FMath::Frac(GaitPhase + FMath::Lerp(Trot[Leg], Gallop[Leg], Run));
		const FVector Held = Rig.InverseTransformPosition(Foot.Plant);
		if (Foot.Swing < 0.f && Key.Free[Leg] < 0.5f)
		{
			if (bMoving && Foot.Cycle < Before_ && Before_ - Foot.Cycle > 0.5f)
			{
				Foot.SwingTime = Cycle * Airborne;
				// The step began a part of a frame ago.
				Foot.Swing = FMath::Max(0.f, Foot.Cycle / Airborne - DeltaTime / FMath::Max(Foot.SwingTime, 0.05f));
			}
			else if (!bMoving && Lifted < 2 && FVector::DistSquared2D(Held, Home) > FMath::Square(24.) &&
				(Lifted == 0 || Feet[3 - Leg].Swing >= 0.f))
			{
				Foot.Swing = 0.f;
				Foot.SwingTime = 0.26f;
				++Lifted;
			}
			if (Foot.Swing >= 0.f) Foot.From = Foot.Plant;
		}
		FVector Spot = Held;
		float Paw = 0.f;
		if (Foot.Swing >= 0.f)
		{
			Foot.Swing += DeltaTime / FMath::Max(Foot.SwingTime, 0.05f);
			// Lands ahead of its place, so that it passes below the joint in the middle of the step,
			// and aims at a fixed place in the world, or it would still be moving when it touches the ground.
			const float At = FMath::Min(Foot.Swing, 1.f);
			FVector Goal = Home + ((Going * (Cycle * (1.f - Airborne) * 0.5f)).GetClampedToMaxSize(105.) + Going * ((1.f - Foot.Swing) * Foot.SwingTime)) * (bMoving ? 1. : 0.);
			// Near the end the place is settled, whatever the pace does now.
			if (At < 0.7f || Foot.Swing <= DeltaTime / FMath::Max(Foot.SwingTime, 0.05f)) Foot.Goal = Rig.TransformPosition(Goal);
			else Goal = Rig.InverseTransformPosition(Foot.Goal);
			const FVector Left = Rig.InverseTransformPosition(Foot.From);
			Spot = FMath::Lerp(Left, Goal, Ease(0.f, 1.f, At));
			const float High = FMath::Lerp(bMoving ? 26.f : 15.f, 52.f, Run);
			Spot.Z = High * FMath::Sin(At * UE_PI) * (1.f - 0.25f * At);
			Paw = -FMath::Lerp(38.f, 62.f, Run) * FMath::Sin(FMath::Min(1.f, At * 1.25f) * UE_PI);
			if (Foot.Swing >= 1.f)
			{
				Foot.Swing = -1.f;
				Spot = Goal;
				Paw = 0.f;
				Foot.Plant = Rig.TransformPosition(Goal);
			}
		}
		else
		{
			// Out of reach only after a shove; then the paw is dragged along.
			const FVector Off = (Held - Home) * FVector(1., 1., 0.);
			Spot = Home + Off.GetClampedToMaxSize(FMath::Lerp(118.f, 130.f, Run));
			if (Off.SizeSquared() > FMath::Square(135.)) Foot.Plant = Rig.TransformPosition(Spot);
			const float Behind = Going.IsNearlyZero(30.) ? 0.f : float(-(Spot - Home) | Going.GetSafeNormal());
			Paw = -FMath::Clamp((Behind - 25.f) * 0.55f, 0.f, 34.f);
		}
		if (Key.Free[Leg] > 0.f)
		{
			FVector Posed = Home + FVector(Key.FootX[Leg], Key.FootOut[Leg] * Side, Key.FootZ[Leg]);
			if (Key.FootBody > 0.f)
			{
				const FVector Lying = FRotator(Key.Pitch, Key.Yaw, Key.Roll).RotateVector(Posed - Spine) + Spine + FVector(Key.X, Key.Y, Key.Z);
				Posed = FMath::Lerp(Posed, FVector(Lying.X, Lying.Y, FMath::Max(Lying.Z, 14.)), Key.FootBody);
			}
			Spot = FMath::Lerp(Spot, Posed, Key.Free[Leg]);
			Paw = FMath::Lerp(Paw, Key.PawPitch[Leg], Key.Free[Leg]);
			Foot.Plant = Rig.TransformPosition(FVector(Spot.X, Spot.Y, 0.));
			Foot.From = Foot.Plant;
			if (Key.Free[Leg] > 0.5f) Foot.Swing = -1.f;
		}
		FootSpot[Leg] = Spot;
		FootPitch[Leg] = Paw;
	}
}

// --- Body --------------------------------------------------------------------

void UDuckFoxRigComponent::Place(int32 Part, const FVector& Location, const FQuat& Rotation, const FVector& Scale)
{
	Parts[Part]->SetRelativeTransform(FTransform(Rotation, Location, Scale));
}

void UDuckFoxRigComponent::PlaceBody(const FDuckFoxKey& Key)
{
	const FVector Middle = Spine + FVector(Key.X, Key.Y, Key.Z);
	const FQuat Body = FRotator(Key.Pitch, Key.Yaw, Key.Roll).Quaternion();
	const FQuat Front = Body * FRotator(-Key.Arch, Key.SideBend, 0.f).Quaternion();
	const FQuat Back = Body * FRotator(Key.Arch, -Key.SideBend, 0.f).Quaternion();
	Place(Chest, Middle, Front);
	Place(Hips, Middle, Back);
	HipsPose = FTransform(Back, Middle);

	const float Look = Key.Look;
	const FQuat NeckTurn = Front * FRotator(Key.NeckPitch + LookAt.Pitch * 0.25f * Look, Key.NeckYaw + (LookAt.Yaw * 0.42f - Key.Yaw * 0.5f) * Look, 0.f).Quaternion();
	const FVector NeckBase = Middle + Front.RotateVector(NeckAt - Spine);
	Place(Neck, NeckBase, NeckTurn);
	const FVector HeadBase = NeckBase + NeckTurn.RotateVector(HeadAt - NeckAt);
	const FQuat HeadTurn = FRotator(Key.HeadPitch + LookAt.Pitch * 0.75f * Look, Key.HeadYaw + LookAt.Yaw * Look + Key.Yaw * (1.f - Look), Key.HeadRoll).Quaternion();
	HeadPose = FTransform(HeadTurn, HeadBase);
	Place(Head, HeadBase, HeadTurn);
	Place(Jaw, HeadPose.TransformPosition(JawAt), HeadTurn * FRotator(-Key.Jaw - 1.f, 0.f, 0.f).Quaternion());
	for (int32 Ear = 0; Ear < 2; ++Ear)
	{
		const float Side = SideOf(Ear);
		// Flat ears lie back and turn outwards.
		const float Twitch = FMath::Max(0.f, FMath::Sin(Clock * 1.3f + Ear * 2.1f) - 0.93f) * 160.f;
		const FQuat Turn = HeadTurn * FRotator(Key.Ears * 52.f + Twitch, Side * Key.Ears * 24.f, Side * (14.f + Key.Ears * 16.f)).Quaternion();
		Place(EarL + Ear, HeadPose.TransformPosition(Sided(EarAt, Side)), Turn, FVector(1., -Side, 1.));
	}

	for (int32 Leg = 0; Leg < 4; ++Leg)
	{
		const bool bFront = Leg < 2;
		const float Side = SideOf(Leg);
		const FVector Top0 = Sided(bFront ? FoxShoulder : Hip, Side), Mid0 = Sided(bFront ? Elbow : Knee, Side);
		const FVector Low0 = Sided(bFront ? Wrist : Hock, Side), Toe0 = Sided(bFront ? FrontToe : RearToe, Side);
		const FQuat& Holder = bFront ? Front : Back;
		const FVector Toe = FootSpot[Leg];
		FVector Top = Middle + Holder.RotateVector(Top0 - Spine);
		// The shoulder blade slides along with the leg.
		if (bFront) Top += Holder.RotateVector(FVector(FMath::Clamp((Toe.X - Toe0.X) * 0.10, -11., 14.), 0., FMath::Clamp(Toe.Z * 0.09, 0., 14.)));

		const float UpperPart = FVector::Dist(Top0, Mid0), LowerPart = FVector::Dist(Mid0, Low0);
		const float Reach = (UpperPart + LowerPart) * 0.992f;
		const FQuat PawBase = FMath::Lerp(FQuat::Identity, Body, Key.FootBody * Key.Free[Leg]).GetNormalized() * FRotator(0.f, Key.Yaw * 0.6f, 0.f).Quaternion();
		float Pitch = FootPitch[Leg];
		FQuat Paw;
		FVector Low;
		for (int32 Try = 0; Try < 5; ++Try)
		{
			// Comes up on its toes before the leg would be too short
			Paw = PawBase * FRotator(Pitch, 0.f, 0.f).Quaternion();
			Low = Toe + Paw.RotateVector(Low0 - Toe0);
			const float Missing = FVector::Dist(Top, Low) - Reach;
			if (Missing <= 0.f || Pitch < -75.f || Toe.Z > 2.f) break;
			Pitch -= FMath::Clamp(Missing * 1.1f, 2.f, 16.f);
		}
		const FVector Line = Low - Top;
		const float Far = FMath::Clamp(Line.Size(), FMath::Abs(UpperPart - LowerPart) + 6.f, Reach);
		const FVector Along = Line.GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
		Low = Top + Along * Far;
		const FVector Pole = Holder.RotateVector(FVector(bFront ? -1. : 1., Side * (bFront ? 0.14 : 0.30), 0.));
		const FVector Bend = (Pole - Along * (Pole | Along)).GetSafeNormal(UE_SMALL_NUMBER, Holder.GetForwardVector());
		const float Down = (UpperPart * UpperPart - LowerPart * LowerPart + Far * Far) / (2.f * Far);
		const FVector Mid = Top + Along * Down + Bend * FMath::Sqrt(FMath::Max(0.f, UpperPart * UpperPart - Down * Down));
		const FVector Right = Holder.GetRightVector();
		const FVector Mirror(1., -Side, 1.);
		const int32 First = FirstLeg + Leg * 3;
		Place(First, Top, Aim(Mid0 - Top0, Mid - Top, Right), Mirror);
		Place(First + 1, Mid, Aim(Low0 - Mid0, Low - Mid, Right), Mirror);
		Place(First + 2, Low, Paw, Mirror);

		if (bFront)
		{
			UStaticMeshComponent* Claw = Parts[FirstClaw + Leg];
			const float Heat = FMath::Min(Key.Claw, Key.Free[Leg]);
			Claw->SetVisibility(Heat > 0.05f);
			if (Heat > 0.05f)
			{
				const FVector Drag = GetComponentTransform().InverseTransformVectorNoScale(-Velocity) * 0.001;
				const float Big = Heat * (1.35f + 0.15f * FMath::Sin(Clock * 31.f));
				Place(FirstClaw + Leg, Low + Paw.RotateVector(FVector(8., 0., -34.)), (FVector(-0.35, Side * 0.25, 1.) + Drag).ToOrientationQuat(), FVector(Big, Big * 1.25f, Big * 1.25f));
			}
		}
	}
}

// --- Tails -------------------------------------------------------------------

void UDuckFoxRigComponent::PlaceTails(float DeltaTime, const FDuckFoxKey& Key)
{
	const FQuat Rig = GetComponentQuat();
	const FRotator Turn = HipsPose.Rotator();
	const FQuat Hold = FRotator(Turn.Pitch * 0.6f, Turn.Yaw, 0.f).Quaternion();
	const int32 Steps = FMath::Clamp(FMath::CeilToInt32(DeltaTime * 90.f), 1, 5);
	const float Small = FMath::Min(DeltaTime, 0.055f) / Steps;
	// Air and speed drag at them.
	const FVector Drag = (-Velocity * 0.00032 - Push * 0.00006).GetClampedToMaxSize(0.9);

	for (int32 Index = 0; Index < 9; ++Index)
	{
		FTail& Tail = Tails[Index];
		const float Across = (Index - 4) * 0.25f;
		const float Wide = FMath::Abs(Across);
		const float Uneven = Index % 2 ? 1.f : 0.f;
		const FVector Base = HipsPose.TransformPosition(TailAt - Spine + FVector(-3. * Wide, Across * 13., -5. * Wide));
		FVector At = Base;
		for (int32 Link = 0; Link < 3; ++Link)
		{
			const float Wave = Clock * 1.25f + Index * 0.83f - Link * 0.75f;
			const float Swing = Key.TailSway * (0.35f + 0.55f * Link);
			const float Pitch = FMath::DegreesToRadians(Key.TailPitch * (1.f - 0.62f * Wide) + 11.f * Uneven * (1.f - 0.4f * Key.TailFan)) *
				(TailPitchShare[Link] - 0.35f) * Key.TailCurl + FMath::DegreesToRadians(Key.TailPitch * (1.f - 0.62f * Wide)) * 0.35f + FMath::Sin(Wave) * 0.11f * Swing;
			const float Yaw = FMath::DegreesToRadians(Across * Key.TailSpread * TailYawShare[Link] + Key.TailYaw * (0.45f + 0.4f * Link)) + FMath::Sin(Wave * 0.83f + 1.f) * 0.14f * Swing;
			FVector Aimed(-FMath::Cos(Yaw) * FMath::Cos(Pitch), FMath::Sin(Yaw) * FMath::Cos(Pitch), FMath::Sin(Pitch));
			if (Key.TailFan > 0.f)
			{
				const float Angle = Across * FMath::DegreesToRadians(96.f + 5.f * Link) + FMath::Sin(Wave) * 0.05f * Swing;
				const FVector Open = FVector(-0.62f + 0.24f * Link - 0.10f * Uneven, FMath::Sin(Angle), FMath::Cos(Angle)).GetSafeNormal();
				Aimed = FMath::Lerp(Aimed, Open, Key.TailFan).GetSafeNormal();
			}
			const FVector Wanted = (Rig.RotateVector(Hold.RotateVector(Aimed)) + Drag * (0.5 + 0.35 * Link)).GetSafeNormal();
			if (Tail.Dir[Link].IsZero())
			{
				Tail.Dir[Link] = Wanted;
				Tail.Speed[Link] = FVector::ZeroVector;
			}
			// Softer towards the tip, which makes it crack like a whip
			const float Stiff = (Link == 0 ? 190.f : Link == 1 ? 120.f : 78.f) * Key.TailStiff * Key.TailStiff;
			const float Damp = 2.f * 0.55f * FMath::Sqrt(Stiff);
			for (int32 Step = 0; Step < Steps; ++Step)
			{
				Tail.Speed[Link] += ((Wanted - Tail.Dir[Link]) * Stiff - Tail.Speed[Link] * Damp) * Small;
				Tail.Dir[Link] = (Tail.Dir[Link] + Tail.Speed[Link] * Small).GetSafeNormal(UE_SMALL_NUMBER, Wanted);
			}
			FVector Dir = Rig.UnrotateVector(Tail.Dir[Link]);
			// Rests on the floor instead of sinking into it
			constexpr float Thick[3] = {24.f, 34.f, 20.f};
			const float Lowest = (Thick[Link] - At.Z) / TailLength[Link];
			if (Dir.Z < Lowest)
			{
				const float Z = FMath::Clamp(Lowest, -0.95f, 0.95f);
				Dir = Dir.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::BackwardVector) * FMath::Sqrt(1.f - Z * Z) + FVector(0., 0., Z);
			}
			Place(FirstTail + Index * 4 + Link, At, FRotationMatrix::MakeFromXZ(Dir, FVector(0.3, Across, 1.)).ToQuat());
			At += Dir * TailLength[Link];
			if (Link == 2)
			{
				TailTips[Index] = At;
				const float Lit = TailLight[Index];
				const float Beat = 1.f + 0.10f * FMath::Sin(Clock * (6.f + Index * 0.37f) + Index * 1.9f);
				const float Big = FMath::Lerp(0.72f, 1.45f, Lit) * FMath::Lerp(1.f, Key.Flame, 0.75f) * Beat * (Key.Flame <= 0.f ? 0.f : 1.f);
				UStaticMeshComponent* Fire = Parts[FirstTail + Index * 4 + 3];
				Fire->SetVisibility(Big > 0.3f);
				const FVector Rise = (Dir + FVector(0., 0., 0.55) + Rig.UnrotateVector(Drag) * 0.7).GetSafeNormal();
				Place(FirstTail + Index * 4 + 3, At - Dir * 16., Rise.ToOrientationQuat(), FVector(Big, FMath::Lerp(1.f, 1.35f, Lit) * Big, FMath::Lerp(1.f, 1.35f, Lit) * Big));
			}
		}
	}
}

// --- Light and smoke ---------------------------------------------------------

void UDuckFoxRigComponent::SetData(int32 Part, int32 Index, float Value)
{
	Parts[Part]->SetCustomPrimitiveDataFloat(Index, Value);
}

void UDuckFoxRigComponent::PushLook(float DeltaTime)
{
	// The pose fades her out by itself, and the next pose brings her back.
	if (Pose == EDuckFoxPose::Vanish) VanishFade = FMath::Max(VanishFade, FMath::GetRangePct(0.15f, 1.f, PoseTime / (PoseDuration > 0.f ? PoseDuration : 0.6f)));
	else if (Pose == EDuckFoxPose::Death) VanishFade = FMath::Max(VanishFade, Ease(2.4f, 4.2f, PoseTime));
	else VanishFade = FMath::Max(0.f, VanishFade - DeltaTime / 0.35f);
	VanishFade = FMath::Clamp(VanishFade, 0.f, 1.f);
	const float Gone = 1.f - FMath::Clamp(VisibilityAlpha, 0.f, 1.f) * (1.f - VanishFade);

	const bool bShow = Gone < 0.985f;
	const bool bShadow = !bMirage && Gone < 0.45f;
	if (bShow != bPartsShown)
	{
		bPartsShown = bShow;
		for (int32 Part = 0; Part < FirstClaw; ++Part) Parts[Part]->SetVisibility(bShow);
		if (!bShow) for (int32 Part = FirstClaw; Part < NumParts; ++Part) Parts[Part]->SetVisibility(false);
	}
	if (bShadow != bPartsShadow)
	{
		bPartsShadow = bShadow;
		for (int32 Part = 0; Part < FirstClaw; ++Part)
			if (Part < FirstTail || (Part - FirstTail) % 4 != 3) Parts[Part]->SetCastShadow(bShadow);
	}

	const float Flash = FlashLeft > 0.f ? FMath::Clamp(FlashLeft / 0.10f, 0.f, 1.f) : 0.f;
	const bool bFlashing = FlashLeft > 0.f;
	FlashLeft -= DeltaTime;
	if (bFlashing || !FMath::IsNearlyEqual(Gone, ShownGone, 0.002f))
	{
		ShownGone = Gone;
		const float Fresh = FlashLeft > 0.f ? Flash : 0.f;
		for (int32 Part = 0; Part < NumParts; ++Part)
		{
			SetData(Part, 0, Gone);
			SetData(Part, 1, Fresh);
			SetData(Part, 3, bMirage ? 1.f : 0.f);
		}
	}

	// The outer tails burn last, the middle one first.
	float Burning = 0.f;
	for (int32 Index = 0; Index < 9; ++Index)
	{
		const int32 Rank = Index == 4 ? 0 : 2 * FMath::Abs(Index - 4) - (Index > 4 ? 1 : 0);
		const float Goal = Pose == EDuckFoxPose::Death ? 0.f : Rank < LitTails ? 1.f : 0.f;
		const float Old = TailLight[Index];
		TailLight[Index] = FMath::FInterpConstantTo(Old, Goal, DeltaTime, 1.8f);
		Burning += TailLight[Index];
		if (TailLight[Index] != Old || Clock <= DeltaTime * 2.f)
		{
			SetData(FirstTail + Index * 4 + 2, 2, TailLight[Index]);
			SetData(FirstTail + Index * 4 + 3, 2, TailLight[Index]);
		}
	}
	if (Pose == EDuckFoxPose::Death) SetData(Head, 2, -Ease(0.6f, 1.4f, PoseTime));
	const float Share = Burning / 9.f;
	Glow->SetRelativeLocation(0.5 * (TailTips[4] + 0.5 * (TailTips[2] + TailTips[6])));
	Glow->SetLightColor(FMath::Lerp(FLinearColor(1.f, 0.42f, 0.10f), FLinearColor(0.35f, 0.62f, 1.f), FMath::Clamp(Share * 1.6f, 0.f, 1.f)));
	Glow->SetIntensity((5.f + 26.f * Share) * Current.Flame * (1.f - Gone) * (0.92f + 0.08f * FMath::Sin(Clock * 11.f)));
}

// --- Orders ------------------------------------------------------------------

void UDuckFoxRigComponent::SetPose(EDuckFoxPose InPose, float Duration)
{
	Before = Current;
	BlendAge = 0.f;
	Pose = InPose;
	PoseTime = 0.f;
	PoseDuration = Duration;
	switch (InPose)
	{
	case EDuckFoxPose::Dash: BlendTime = 0.09f; break;
	case EDuckFoxPose::Land: BlendTime = 0.07f; break;
	case EDuckFoxPose::Leap: BlendTime = 0.16f; break;
	case EDuckFoxPose::Prowl: case EDuckFoxPose::Tired: BlendTime = 0.35f; break;
	default: BlendTime = Duration > 0.f ? FMath::Min(0.2f, Duration * 0.4f) : 0.2f; break;
	}
}

void UDuckFoxRigComponent::SetLitTails(int32 Num) { LitTails = FMath::Clamp(Num, 0, 9); }

void UDuckFoxRigComponent::SetMirage(bool bInMirage)
{
	bMirage = bInMirage;
	ShownGone = -1.f;
}

void UDuckFoxRigComponent::SetVisibilityAlpha(float Alpha) { VisibilityAlpha = FMath::Clamp(Alpha, 0.f, 1.f); }
void UDuckFoxRigComponent::FlashHit() { FlashLeft = 0.14f; }
FVector UDuckFoxRigComponent::GetTailTip(int32 Index) const { return GetComponentTransform().TransformPosition(TailTips[FMath::Clamp(Index, 0, 8)]); }
FVector UDuckFoxRigComponent::GetMouth() const { return GetComponentTransform().TransformPosition(HeadPose.TransformPosition(FVector(122., 0., -24.))); }
