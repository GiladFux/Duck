#include "Boss/DuckGlacierRook.h"
#include "Boss/DuckBossBlock.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckRook
{
	enum EJoint : int32
	{
		Keep, Tower, Crown, Bridge, Pole, Flag, LegL, LegR, KArmL, KArmR, KForeL, KForeR, ShieldL, ShieldR,
		Hips, Chest, Helm, Cape, CapeLow, ThighL, ThighR, ShinL, ShinR, ArmL, ArmR, ForeL, ForeR, Lance, Heater
	};
	constexpr float Phases[] = {.66f, .33f};
	constexpr float SkateSpeed = 2300.f;
	constexpr float KeepBreak = .42f;
	const FDuckJointPose Hidden = {FVector::ZeroVector, FRotator::ZeroRotator, FVector(.001)};
}
using namespace DuckRook;

// ---------------------------------------------------------------- Body

void UDuckRookBody::Describe(TArray<FDuckJoint>& Out) const
{
	auto Add = [&Out](const TCHAR* Name, int32 Parent, const TCHAR* Part, const FVector& Pivot, const FRotator& Rest = FRotator::ZeroRotator, bool bFlip = false, float Whip = 0.f)
	{
		FDuckJoint& Joint = Out.AddDefaulted_GetRef();
		Joint.Name = Name;
		Joint.Parent = Parent;
		if (Part) Joint.Mesh = FString(TEXT("SM_Rook2_")) + Part;
		Joint.Pivot = Pivot;
		Joint.Rest = Rest;
		if (bFlip) Joint.Scale = FVector(1., -1., 1.);
		Joint.Whip = Whip;
	};
	Add(TEXT("Keep"), INDEX_NONE, nullptr, FVector(0., 0., 110.));
	Add(TEXT("Tower"), Keep, TEXT("Tower"), FVector::ZeroVector);
	Add(TEXT("Crown"), Tower, TEXT("Crown"), FVector(0., 0., 176.), FRotator::ZeroRotator, false, .05f);
	Add(TEXT("Bridge"), Crown, TEXT("Bridge"), FVector(106., 0., 14.));
	Add(TEXT("Pole"), Crown, TEXT("Pole"), FVector(-70., 0., 164.), FRotator(8.f, 0.f, 0.f), false, .09f);
	Add(TEXT("Flag"), Pole, TEXT("Flag"), FVector::ZeroVector, FRotator::ZeroRotator, false, .16f);
	Add(TEXT("LegL"), Keep, TEXT("Leg"), FVector(0., -80., 18.), FRotator(0.f, -8.f, 0.f));
	Add(TEXT("LegR"), Keep, TEXT("Leg"), FVector(0., 80., 18.), FRotator(0.f, 8.f, 0.f));
	Add(TEXT("KArmL"), Tower, TEXT("Arm"), FVector(0., -194., 146.), FRotator(0.f, 0.f, 12.f));
	Add(TEXT("KArmR"), Tower, TEXT("Arm"), FVector(0., 194., 146.), FRotator(0.f, 0.f, -12.f), true);
	Add(TEXT("KForeL"), KArmL, TEXT("Forearm"), FVector(0., 0., -106.));
	Add(TEXT("KForeR"), KArmR, TEXT("Forearm"), FVector(0., 0., -106.), FRotator::ZeroRotator, true);
	Add(TEXT("ShieldL"), KForeL, TEXT("Shield"), FVector(104., 0., -20.), FRotator(0.f, -34.f, -12.f));
	Add(TEXT("ShieldR"), KForeR, TEXT("Shield"), FVector(104., 0., -20.), FRotator(0.f, 34.f, 12.f), true);

	Add(TEXT("Hips"), INDEX_NONE, TEXT("Hips"), FVector(0., 0., 172.));
	Add(TEXT("Chest"), Hips, TEXT("Chest"), FVector(0., 0., 28.), FRotator(-6.f, 0.f, 0.f));
	Add(TEXT("Helm"), Chest, TEXT("Helm"), FVector(4., 0., 100.), FRotator(4.f, 0.f, 0.f), false, .04f);
	Add(TEXT("Cape"), Chest, TEXT("CapeTop"), FVector(-48., 0., 92.), FRotator(-14.f, 0.f, 0.f), false, .10f);
	Add(TEXT("CapeLow"), Cape, TEXT("CapeLow"), FVector(-12., 0., -82.), FRotator(-10.f, 0.f, 0.f), false, .17f);
	Add(TEXT("ThighL"), Hips, TEXT("Thigh"), FVector(0., -27., -4.), FRotator(0.f, 0.f, 4.f));
	Add(TEXT("ThighR"), Hips, TEXT("Thigh"), FVector(0., 27., -4.), FRotator(0.f, 0.f, -4.f), true);
	Add(TEXT("ShinL"), ThighL, TEXT("Greave"), FVector(0., 0., -76.), FRotator(0.f, 0.f, -4.f));
	Add(TEXT("ShinR"), ThighR, TEXT("Greave"), FVector(0., 0., -76.), FRotator(0.f, 0.f, 4.f), true);
	Add(TEXT("ArmL"), Chest, TEXT("KnightArm"), FVector(-2., -78., 76.), FRotator(0.f, 0.f, 12.f));
	Add(TEXT("ArmR"), Chest, TEXT("KnightArm"), FVector(-2., 78., 76.), FRotator(0.f, 0.f, -12.f), true);
	Add(TEXT("ForeL"), ArmL, TEXT("Gauntlet"), FVector(0., 0., -62.));
	Add(TEXT("ForeR"), ArmR, TEXT("Gauntlet"), FVector(0., 0., -62.), FRotator::ZeroRotator, true);
	Add(TEXT("Lance"), ForeR, TEXT("Lance"), FVector(2., 0., -66.));
	Add(TEXT("Heater"), ForeL, TEXT("Heater"), FVector(0., -28., -36.), FRotator(-90.f, -90.f, 0.f));
}

float UDuckRookBody::BlendInto(uint8 Pose) const
{
	switch (EDuckRookPose(Pose))
	{
	case EDuckRookPose::Idle: return .28f;
	case EDuckRookPose::Burst: return 0.f;
	case EDuckRookPose::HopLand: case EDuckRookPose::Crashed: case EDuckRookPose::Stuck: return .05f;
	case EDuckRookPose::Worn: case EDuckRookPose::Death: return .2f;
	default: return .1f;
	}
}

void UDuckRookBody::OnStage(uint8 InStage)
{
	Stage = InStage;
	Stride = Stage == 1 ? 250.f : Stage == 2 ? 300.f : 900.f;
	// The capsule is part of the pose: every machine has to agree on it.
	if (const auto* Rook = Cast<ACharacter>(GetOwner())) Rook->GetCapsuleComponent()->SetCapsuleRadius(Stage == 1 ? KeepRadius : KnightRadius);
}

void UDuckRookBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (GetNetMode() == NM_DedicatedServer) return;
	const bool bBroken = GetPose() == uint8(EDuckRookPose::Crashed);
	const float Wanted = bBroken ? 1.f : Stage == 1 ? 0.f : .2f;
	if (Cracks == Wanted) return;
	Cracks = FMath::FInterpConstantTo(Cracks, Wanted, DeltaTime, bBroken ? 14.f : .8f);
	for (int32 I : {int32(Tower), int32(Crown), int32(ShieldL), int32(ShieldR)}) if (UStaticMeshComponent* Part = GetPart(I))
	{
		for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
		{
			auto* Skin = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot));
			if (!Skin || !Skin->Parent || !Skin->Parent->GetName().Contains(TEXT("RookCrack"))) continue;
			Skin->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(1.f, .32f, .05f));
			Skin->SetScalarParameterValue(TEXT("EmissiveIntensity"), 3.2f * Cracks);
		}
	}
}

void UDuckRookBody::Compose(FDuckBossKey& Key, uint8 InPose, float Time, float Duration) const
{
	const auto Pose = EDuckRookPose(InPose);
	// The tower breaks at .6 in the authored motion, just as the knight starts to emerge.
	if (Pose == EDuckRookPose::Burst) Time *= .6f / KeepBreak;
	if (Stage == 1 || Pose == EDuckRookPose::Burst) ComposeKeep(Key, Pose, Time, Duration);
	else Key[Keep] = Hidden;
	if (Stage > 1) ComposeKnight(Key, Pose, Time, Duration);
	else Key[Hips] = Hidden;
}

/** Waddles, leans and slams. Everything is slow to start and hard to stop. */
void UDuckRookBody::ComposeKeep(FDuckBossKey& Key, EDuckRookPose Pose, float Time, float Hit) const
{
	using E = EDuckRookPose;
	const float Go = FMath::Clamp(Speed / 300.f, 0.f, 1.f);
	const float Step = Wave(Gait), Breath = Wave(Clock * 1.7f);
	FRotator& Body = Key[Tower].Turn;
	FRotator& Head = Key[Crown].Turn;
	FRotator& Bill = Key[Bridge].Turn;
	// A duck's walk: from one foot to the other
	Key[Keep].Move.Z = 2.f * Breath + Go * 11.f * FMath::Abs(FMath::Cos(Gait));
	Key[Keep].Turn.Roll = Go * 7.f * Step;
	Key[LegL].Turn = FRotator(Go * 26.f * Step, 0.f, -Key[Keep].Turn.Roll);
	Key[LegR].Turn = FRotator(Go * -26.f * Step, 0.f, -Key[Keep].Turn.Roll);
	Key[LegL].Move.Z = Go * 20.f * FMath::Max(0.f, FMath::Cos(Gait));
	Key[LegR].Move.Z = Go * 20.f * FMath::Max(0.f, -FMath::Cos(Gait));
	Body = FRotator(-3.f * Go, Go * 7.f * Step, 0.f);
	Head = FRotator(1.5f * Breath, -Go * 5.f * Step + FMath::Clamp(TurnRate * .12f, -14.f, 14.f), -Go * 5.f * Step);
	Bill.Pitch = -9.f - 5.f * Breath;
	Key[Flag].Turn.Yaw = 9.f * Wave(Clock * 5.f);
	Key[KArmL].Turn.Pitch = Go * -9.f * Step + 2.f * Breath;
	Key[KArmR].Turn.Pitch = Go * 9.f * Step + 2.f * Breath;

	const float S = Swing(Time, Hit), W = FMath::Max(0.f, -S), B = FMath::Max(0.f, S);
	auto Arms = [&Key](float Pitch, float In, float Out)
	{
		Key[KArmL].Turn = FRotator(Pitch, In, Out);
		Key[KArmR].Turn = FRotator(Pitch, -In, -Out);
	};
	switch (Pose)
	{
	case E::BashR: case E::BashL:
	{
		const float Side = Pose == E::BashR ? 1.f : -1.f;
		const int32 Arm = Pose == E::BashR ? KArmR : KArmL, Fore = Pose == E::BashR ? KForeR : KForeL;
		Body.Yaw += Side * (30.f * W - 36.f * B);
		Body.Pitch += 7.f * W - 13.f * B;
		Key[Keep].Move.X = -24.f * W + 62.f * B;
		Key[Arm].Turn = FRotator(-42.f * W + 58.f * B, Side * -16.f * B, Side * -14.f * W);
		Key[Fore].Turn = FRotator(24.f * W + 22.f * B, 0.f, 0.f);
		Bill.Pitch = -30.f * B - 6.f;
		break;
	}
	case E::Slam:
		Arms(138.f * W + 40.f * B, 12.f * B, 12.f * W);
		Key[KForeL].Turn.Pitch = Key[KForeR].Turn.Pitch = 20.f * W;
		Body.Pitch += 15.f * W - 21.f * B;
		Key[Keep].Move.Z += 26.f * W - 24.f * B;
		Key[Keep].Move.X = -20.f * W + 30.f * B;
		Head.Pitch = 12.f * W - 10.f * B;
		Bill.Pitch = -8.f - 30.f * W;
		break;
	case E::Plant:
		// Both shields into the ground, and the ground answers
		Arms(62.f * W + 8.f * B, 0.f, 22.f * W);
		Key[ShieldL].Move.Z = Key[ShieldR].Move.Z = 40.f * W - 46.f * B;
		Key[Keep].Move.Z += 18.f * W - 26.f * B;
		Body.Pitch += 6.f * W - 8.f * B;
		Bill.Pitch = -10.f - 34.f * B * (1.f - Ease(Hit + .3f, Hit + .7f, Time));
		break;
	case E::Brace: case E::Charge:
	{
		const float On = Pose == E::Brace ? Ease(0.f, .4f, Time) : 1.f;
		Arms(44.f * On, 27.f * On, 0.f);
		Key[ShieldL].Turn.Yaw = 22.f * On;
		Key[ShieldR].Turn.Yaw = -22.f * On;
		if (Pose == E::Brace)
		{
			// Scrapes the ground like a bull
			Key[Keep].Move.X = -44.f * On;
			Key[LegR].Turn.Pitch = -34.f * FMath::Max(0.f, Wave(Time * 11.f)) * On;
			Body.Pitch = 5.f * On;
			Head = FRotator(-9.f * On, 0.f, 2.f * Wave(Time * 40.f));
			Bill.Pitch = -6.f;
		}
		else
		{
			Body.Pitch = -19.f;
			Head.Pitch = 10.f;
			Key[LegL].Turn.Pitch = 46.f * Step;
			Key[LegR].Turn.Pitch = -46.f * Step;
			Bill.Pitch = -36.f - 8.f * Wave(Clock * 30.f);
		}
		break;
	}
	case E::Crashed:
	{
		const float Back = Ease(0.f, .1f, Time) * (1.f - .55f * Ease(.25f, .8f, Time));
		const float Dizzy = Ease(.3f, .9f, Time);
		Key[Keep].Move = FVector(-70.f * Back, 0.f, -16.f * Dizzy);
		Body = FRotator(19.f * Back + 4.f * Wave(Time * 2.3f) * Dizzy, 0.f, 8.f * Wave(Time * 1.9f) * Dizzy);
		Arms(-16.f - 14.f * Back, 0.f, 34.f * Back + 16.f);
		Head = FRotator(14.f * Back - 7.f * Dizzy, 15.f * Wave(Time * 2.6f) * Dizzy, 11.f * Wave(Time * 3.1f) * Dizzy);
		Bill.Pitch = -46.f + 6.f * Wave(Time * 5.f);
		break;
	}
	case E::Spit:
		Head.Pitch = 17.f * W - 15.f * B;
		Body.Pitch += 7.f * W - 8.f * B;
		Key[Keep].Move.X = -16.f * W + 20.f * B;
		Bill.Pitch = -4.f - 54.f * B * (1.f - .6f * Ease(Hit + .15f, Hit + .5f, Time));
		Key[Bridge].Size = FVector(1.f + .06f * W);
		Arms(-14.f * W, 0.f, 15.f);
		break;
	case E::Whirl:
	{
		const float Run = Ease(Hit - .12f, Hit + .34f, Time);
		Key.Root.Turn.Yaw = -48.f * W * (1.f - Run) + 360.f * Run;
		Arms(36.f, 0.f, 26.f * W + 52.f * FMath::Sin(PI * Run));
		Body.Pitch += -6.f;
		Key[Keep].Move.Z -= 14.f * W;
		break;
	}
	case E::Burst:
	{
		// Swells, cracks and flies apart
		const float Swell = Ease(0.f, .55f, Time), Fly = FMath::Max(0.f, Time - .6f);
		const float Left = FMath::Max(.001f, 1.f - Ease(.5f, .95f, Fly));
		const float Shake = Swell * (1.f - FMath::Min(1.f, Fly * 8.f));
		Key[Keep].Move = FVector(4.f * Wave(Time * 61.f), 4.f * Wave(Time * 53.f), 0.f) * Shake;
		Body = FRotator::ZeroRotator;
		auto Throw = [&](int32 Joint, const FVector& Way, const FRotator& Spin)
		{
			Key[Joint].Move = Way * Fly + FVector(0., 0., -700. * Fly * Fly);
			Key[Joint].Turn = Spin * Fly;
			Key[Joint].Size = FVector((1.f + .07f * Shake) * Left);
		};
		// The tower carries the rest, so it only sinks and shrinks
		Key[Tower].Size = FVector(1.f + .05f * Shake);
		if (Fly > 0.f) Key[Tower].Size = FVector(FMath::Max(.001f, 1.f - Ease(.25f, .75f, Fly)));
		Key[Tower].Turn = FRotator(70.f * Fly, 0.f, 0.f);
		Key[Tower].Move = FVector(-420.f * Fly, 0.f, 120.f * Fly - 500.f * Fly * Fly);
		Throw(Crown, FVector(-150., 60., 1150.), FRotator(160.f, 70.f, 50.f));
		Throw(KArmL, FVector(260., -760., 420.), FRotator(-120.f, 0.f, -190.f));
		Throw(KArmR, FVector(260., 760., 420.), FRotator(-120.f, 0.f, 190.f));
		Throw(LegL, FVector(300., -500., 200.), FRotator(200.f, 0.f, 90.f));
		Throw(LegR, FVector(300., 500., 200.), FRotator(200.f, 0.f, -90.f));
		Key[Bridge].Turn.Pitch = -40.f * Swell;
		break;
	}
	case E::Worn:
		Key[Keep].Move.Z = -14.f + 5.f * Wave(Time * 7.f);
		Body = FRotator(-11.f, 0.f, 0.f);
		Head = FRotator(-9.f + 3.f * Wave(Time * 7.f), 0.f, 4.f);
		Bill.Pitch = -32.f + 9.f * Wave(Time * 7.f);
		Arms(14.f, 0.f, 20.f);
		break;
	default: break;
	}
}

/** Light on his feet: steps, leaps and glides, always behind the point of the lance. */
void UDuckRookBody::ComposeKnight(FDuckBossKey& Key, EDuckRookPose Pose, float Time, float Hit) const
{
	using E = EDuckRookPose;
	const float Step = Wave(Gait), Breath = Wave(Clock * 2.2f);
	const bool bSkates = Stage == 3;
	const float Go = FMath::Clamp(Speed / 420.f, 0.f, 1.f);
	FRotator& Torso = Key[Chest].Turn;
	FRotator& Head = Key[Helm].Turn;
	// Where the lance points, whatever the arm does
	float Arm = 2.f * Breath, Fore = 52.f, Point = -14.f + 2.f * Breath, PointYaw = -8.f;
	FRotator Left(12.f - Go * 20.f * Step, 0.f, 6.f);
	float LeftFore = 48.f;
	auto Legs = [&Key](float L, float R, float KneeL, float KneeR, float Apart = 0.f)
	{
		Key[ThighL].Turn = FRotator(L, 0.f, Apart);
		Key[ThighR].Turn = FRotator(R, 0.f, -Apart);
		Key[ShinL].Turn = FRotator(-KneeL, 0.f, -Apart * .6f);
		Key[ShinR].Turn = FRotator(-KneeR, 0.f, Apart * .6f);
	};
	auto Crouching = [&](float Depth, float Split = 0.f)	// 0 to 1
	{
		Key[Hips].Move.Z -= 62.f * Depth;
		Legs(48.f * Depth + 24.f * Split, 48.f * Depth - 24.f * Split, 88.f * Depth, 88.f * Depth);
	};
	if (bSkates)
	{
		// Long strokes, leaning into the turn
		const float Lean = FMath::Clamp(TurnRate * .2f, -24.f, 24.f);
		Key[Hips].Move.Z = -12.f - 14.f * Go + 3.f * Breath;
		Key[Hips].Turn = FRotator(-13.f * Go, 0.f, Lean * Go);
		Legs(12.f + Go * (18.f - 26.f * FMath::Max(0.f, Step)), 12.f + Go * (18.f - 26.f * FMath::Max(0.f, -Step)), 30.f + 12.f * Go, 30.f + 12.f * Go, 5.f + 9.f * Go * FMath::Abs(Step));
		Torso = FRotator(-5.f * Go, Go * 13.f * Step, 0.f);
		Left = FRotator(-34.f * Go - 20.f * Go * Step, 0.f, 20.f * Go + 8.f);
		PointYaw = 24.f * Go - 8.f;
	}
	else
	{
		Key[Hips].Move.Z = -6.f + 2.f * Breath + Go * 9.f * FMath::Abs(FMath::Cos(Gait)) - Go * 6.f;
		Key[Hips].Turn = FRotator(-7.f * Go, 0.f, FMath::Clamp(TurnRate * .05f, -8.f, 8.f));
		Legs(8.f + Go * 40.f * Step, 8.f - Go * 40.f * Step, 15.f + Go * 42.f * FMath::Max(0.f, FMath::Cos(Gait)), 15.f + Go * 42.f * FMath::Max(0.f, -FMath::Cos(Gait)));
		Torso = FRotator(0.f, -Go * 9.f * Step + 4.f * Wave(Clock * 1.1f) * (1.f - Go), 0.f);
	}
	Head = FRotator(3.f * Breath, -Torso.Yaw * .7f + FMath::Clamp(TurnRate * .08f, -20.f, 20.f), 0.f);
	Key[Cape].Turn.Pitch = -FMath::Clamp(Speed * .035f, 0.f, 46.f) + 3.f * Wave(Clock * 4.f);
	Key[CapeLow].Turn.Pitch = -FMath::Clamp(Speed * .014f, 0.f, 20.f) + 5.f * Wave(Clock * 4.f - 1.f);

	const float S = Swing(Time, Hit, .07f), W = FMath::Max(0.f, -S), B = FMath::Max(0.f, S);
	switch (Pose)
	{
	case E::Thrust: case E::LongThrust:
	{
		const float Long = Pose == E::LongThrust ? 1.35f : 1.f;
		Key[Hips].Move = FVector(-34.f * W + 74.f * B, 0.f, -26.f * W - 34.f * B) * Long;
		Key[Hips].Turn = FRotator(5.f * W - 13.f * B, 0.f, 0.f);
		Torso = FRotator(0.f, 42.f * W - 34.f * B, 0.f);
		Head.Yaw = -Torso.Yaw * .9f;
		Arm = -58.f * W + 84.f * B;
		Fore = 76.f * W + 6.f * B;
		Point = 2.f * W - 5.f * B;
		PointYaw = -42.f * W + 34.f * B;
		Left = FRotator(52.f * W - 52.f * B, 0.f, 16.f);
		Legs(34.f * W + 62.f * B, -14.f * W - 46.f * B, 40.f * W + 54.f * B, 34.f * W + 12.f * B);
		break;
	}
	case E::Crouch:
		Crouching(Ease(0.f, .2f, Time));
		Torso.Pitch = -16.f;
		Arm = -40.f; Fore = 60.f; Point = 42.f;
		Left = FRotator(-52.f, 0.f, 22.f);
		break;
	case E::Hop:
		Legs(70.f, 30.f, 96.f, 80.f);
		Torso = FRotator(-12.f, 0.f, 0.f);
		Key[Hips].Turn.Pitch = -10.f;
		Arm = 96.f; Fore = 46.f; Point = 24.f - 86.f * Ease(0.f, FMath::Max(.1f, Hit), Time);
		PointYaw = 0.f;
		Left = FRotator(-64.f, 0.f, 50.f);
		break;
	case E::HopLand:
	{
		const float Give = 1.f - Ease(.16f, .5f, Time);
		Crouching(.35f + .65f * Give, .5f);
		Torso.Pitch = -26.f * Give - 6.f;
		Arm = 46.f; Fore = 30.f; Point = -56.f; PointYaw = 0.f;
		Left = FRotator(-70.f * Give, 0.f, 40.f);
		break;
	}
	case E::Spin:
	{
		const float Run = Ease(Hit - .10f, Hit + .30f, Time);
		Key.Root.Turn.Yaw = 62.f * W * (1.f - Run) - 360.f * Run;
		Crouching(.55f, .6f);
		Torso = FRotator(-12.f, 24.f * W, 0.f);
		Arm = 54.f; Fore = 20.f; Point = -6.f; PointYaw = 46.f;
		Left = FRotator(20.f, 0.f, 74.f);
		break;
	}
	case E::Plant: case E::Call:
		// Lance to the sky, then into the ice
		Key[Hips].Move.Z = 10.f * W - 52.f * B;
		Legs(4.f + 42.f * B, 4.f + 18.f * B, 10.f + 78.f * B, 10.f + 74.f * B);
		Torso = FRotator(13.f * W - 22.f * B, 0.f, 0.f);
		Head.Pitch = 17.f * W - 4.f;
		Arm = 152.f * W + 40.f * B; Fore = 12.f * W + 34.f * B; Point = 82.f * W - 72.f * B; PointYaw = 0.f;
		Left = FRotator(132.f * W + 46.f * B, 0.f, 16.f);
		LeftFore = 20.f;
		break;
	case E::Couch: case E::Joust: case E::Skate:
	{
		const float On = Pose == E::Couch ? Ease(0.f, .3f, Time) : 1.f;
		const float Run = Pose == E::Couch ? 0.f : 1.f;
		Key[Hips].Move = FVector(-36.f * On * (1.f - Run), 0.f, -40.f * On);
		Key[Hips].Turn.Pitch = -10.f * On - 12.f * Run;
		if (Run > 0.f && !bSkates) Legs(52.f * Step + 22.f, 22.f - 52.f * Step, 62.f, 62.f);
		else Legs(58.f, -22.f, 86.f, 50.f, 5.f);
		Torso = FRotator(-10.f * On - 8.f * Run, 10.f * On, 0.f);
		Head.Pitch = 15.f * Run + 4.f;
		Arm = -24.f * On; Fore = 52.f + 32.f * On; Point = 1.f + 1.5f * Wave(Clock * 31.f) * Run; PointYaw = -10.f;
		Left = FRotator(28.f - 84.f * Run, 0.f, 18.f + 14.f * Run);
		if (Pose == E::Skate) { PointYaw = 82.f; Point = -5.f; Arm = 30.f; Fore = 34.f; Left = FRotator(-30.f, 0.f, 66.f); }
		break;
	}
	case E::Stuck:
	{
		// Pulls, slips, looks at it, pulls again
		const float Pull = FMath::Square(FMath::Max(0.f, Wave(Time * 4.6f)));
		Key[Hips].Move = FVector(34.f - 48.f * Pull, 0.f, -32.f);
		Key[Hips].Turn.Pitch = -16.f + 36.f * Pull;
		Legs(62.f, 4.f, 66.f, 44.f);
		Torso = FRotator(4.f * Pull, -24.f, 0.f);
		Head = FRotator(-9.f + 24.f * Pull, 18.f * Wave(Time * 2.3f), 0.f);
		Arm = 74.f - 46.f * Pull; Fore = 8.f + 32.f * Pull; Point = -7.f; PointYaw = 24.f;
		Left = FRotator(84.f - 44.f * Pull, 30.f, 0.f);
		LeftFore = 10.f + 30.f * Pull;
		break;
	}
	case E::Pirouette:
	{
		const float Run = Ease(Hit * .7f, Hit, Time);
		Key.Root.Turn.Yaw = FMath::Fmod(1150.f * FMath::Max(0.f, Time - Hit * .7f), 360.f) * (Run > 0.f) - 50.f * W * (1.f - Run);
		Key[Hips].Move.Z = -46.f * (1.f - Run) + 10.f * Run;
		Legs(6.f + 62.f * Run, 6.f, 20.f + 84.f * Run, 12.f);
		Torso.Pitch = 7.f * Run;
		Arm = 92.f * Run + 20.f; Fore = 12.f; Point = -11.f; PointYaw = 54.f * Run;
		Left = FRotator(0.f, 0.f, 94.f * Run);
		break;
	}
	case E::Burst:
	{
		// Out of the falling stones: curled up, then tall
		const float Seen = Ease(.56f, .74f, Time), Up = Ease(.95f, 1.35f, Time), Show = Ease(1.35f, 1.6f, Time);
		Key[Hips].Size = FVector(FMath::Max(.001f, Seen));
		Crouching(1.f - Up, .3f);
		Torso = FRotator(-44.f * (1.f - Up) + 7.f * Show, 0.f, 0.f);
		Head.Pitch = -24.f * (1.f - Up) + 16.f * Show * (1.f - Ease(1.8f, 2.1f, Time));
		Arm = 20.f + 112.f * Show * (1.f - Ease(1.85f, 2.1f, Time)); Fore = 40.f; Point = 20.f + 56.f * Show * (1.f - Ease(1.85f, 2.1f, Time)); PointYaw = 0.f;
		break;
	}
	case E::Worn:
		// Leans on the lance and gasps
		Crouching(.5f, .5f);
		Torso = FRotator(-24.f + 5.f * Wave(Time * 7.f), 0.f, 0.f);
		Head.Pitch = -13.f + 6.f * Wave(Time * 7.f);
		Arm = 64.f; Fore = 46.f; Point = -66.f; PointYaw = 0.f;
		Left = FRotator(30.f, 20.f, 0.f);
		LeftFore = 40.f;
		break;
	case E::Death:
	{
		// To his knees, a last look up, then he falls and breaks like ice
		const float Kneel = Ease(0.f, .45f, Time), Fall = FMath::Square(FMath::Clamp((Time - 1.05f) / .5f, 0.f, 1.f));
		Crouching(Kneel * 1.1f, -.35f);
		Key.Root.Turn.Pitch = 84.f * Fall;
		Key.Root.Move = FVector(-30.f * Fall, 0.f, 20.f * Fall);
		Torso = FRotator(-26.f * Kneel + 40.f * Ease(.6f, 1.f, Time), 0.f, 0.f);
		Head.Pitch = -20.f * Kneel + 46.f * Ease(.6f, 1.f, Time);
		Arm = 40.f - 70.f * Ease(.8f, 1.2f, Time); Fore = 20.f; Point = -60.f + 50.f * Fall; PointYaw = 60.f * Fall;
		Left = FRotator(10.f, 0.f, 46.f * Ease(.8f, 1.2f, Time));
		Key[Hips].Size = FVector(FMath::Max(.001f, 1.f - Ease(1.75f, 2.05f, Time)));
		break;
	}
	default: break;
	}
	Key[ArmR].Turn = FRotator(Arm, 0.f, 0.f);
	Key[ForeR].Turn = FRotator(Fore, 0.f, 0.f);
	Key[Lance].Turn = FRotator(Point - Arm - Fore - Key[Hips].Turn.Pitch - Torso.Pitch + 6.f, PointYaw, 0.f);
	Key[ArmL].Turn = Left;
	Key[ForeL].Turn = FRotator(LeftFore, 0.f, 0.f);
}

// ---------------------------------------------------------------- The fight

using ERook = EDuckRookAttack;

ADuckGlacierRook::ADuckGlacierRook()
{
	Form = EDuckBossForm::GlacierRook;
	MakeBody<UDuckRookBody>(UDuckRookBody::KeepRadius, UDuckRookBody::HalfHeight);
}

TConstArrayView<float> ADuckGlacierRook::PhaseStarts() const { return Phases; }

void ADuckGlacierRook::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter)
{
	Super::InitBossForStage(StageIndex, ThreatLevel, InArenaCenter);
	BaseSpeed = AttributeSet->GetMoveSpeed();
	Behind = 0.f;
	GetCharacterMovement()->GroundFriction = 8.f;
	GetCharacterMovement()->BrakingDecelerationWalking = 2048.f;
}

void ADuckGlacierRook::Strike(EPose Pose, float Seconds) { Body->Strike(uint8(Pose), Seconds); }

void ADuckGlacierRook::Tire(float Seconds, EPose Pose)
{
	FinishAttack(Seconds);
	Strike(Pose);
}

bool ADuckGlacierRook::IsBroken() const
{
	const auto Pose = EPose(Body->GetPose());
	return Pose == EPose::Crashed || Pose == EPose::Stuck;
}

float ADuckGlacierRook::GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const
{
	float Scale = Super::GetDamageTakenScale(Attacker, Causer);
	if (IsBroken()) return Scale * BrokenDamage;
	if (BossPhase == 1 && Attacker && !bResting)
	{
		const FVector To = (Attacker->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
		if (FVector::DotProduct(To, GetActorForwardVector()) > .2) Scale *= FrontDamage;
	}
	return Scale;
}

FString ADuckGlacierRook::GetTell() const
{
	if (!IsBroken()) return Super::GetTell();
	return BossPhase == 1 ? TEXT("ARMOUR CRACKED  ·  STRIKE") : TEXT("LANCE STUCK  ·  STRIKE");
}

FString ADuckGlacierRook::DescribeAttack() const
{
	switch (ERook(Attack))
	{
	case ERook::Bash: return TEXT("SHIELD BASH  ·  Step back twice");
	case ERook::Slam: return TEXT("SHIELD DROP  ·  Jump the wave");
	case ERook::Ramparts: return TEXT("RAMPARTS  ·  Keep a wall between you");
	case ERook::Charge: return TEXT("CHARGE  ·  Let it run into an ice wall");
	case ERook::Spit: return TEXT("MERLONS  ·  Weave between the volleys");
	case ERook::Whirl: return TEXT("WHIRL  ·  Get away from it");
	case ERook::Thrusts: return TEXT("THREE THRUSTS  ·  Step aside");
	case ERook::KnightMoves: return TEXT("KNIGHT'S MOVE  ·  Two ahead, one aside");
	case ERook::Joust: return TEXT("JOUST  ·  Let an ice wall catch the lance");
	case ERook::Spin: return TEXT("SPIN  ·  Get away from him");
	case ERook::Garden: return TEXT("ICE GARDEN  ·  Keep moving");
	case ERook::Figure: return TEXT("RING OF ICE  ·  Stay in the middle or slip out");
	case ERook::Slalom: return TEXT("SLALOM  ·  Three runs, step aside");
	case ERook::Pirouette: return TEXT("PIROUETTE  ·  Jump twice");
	default: return FString();
	}
}

void ADuckGlacierRook::Quake(const FVector& Center, float Radius, float Strength)
{
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const double Distance = FVector::Dist2D(Player->GetActorLocation(), Center);
		if (Distance < Radius) Player->ClientPunchCamera(FVector(0., 0., -1.), Strength * float(1. - .7 * Distance / Radius), .26f);
	}
}

void ADuckGlacierRook::Frost(const FVector& Place, float Radius)
{
	MulticastSpawnVfx(Place + FVector(0., 0., 12.), FLinearColor(.75f, .92f, 1.f), Radius * .25f, Radius, .42f, Radius > 420.f ? EDuckVfxShape::ShockwaveRing : EDuckVfxShape::ImpactWave);
	MulticastSpawnNiagara(Place + FVector(0., 0., 30.), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst")), Radius / 300.f);
}

int32 ADuckGlacierRook::PickAttack(ADuckPlayerCharacter& Target, double Distance)
{
	struct FChoice { ERook Attack; float Weight; };
	TArray<FChoice, TInlineAllocator<8>> Choices;
	auto Offer = [&](ERook Next, float Weight) { if (Weight > 0.f) Choices.Add({Next, int32(Next) == LastAttack ? Weight * .15f : Weight}); };
	const bool bClose = Distance < 620., bFar = Distance > 1500.;
	const int32 Walls = ADuckBossBlock::Of(*this, EDuckBossBlock::IceWall).Num();
	if (BossPhase == 1)
	{
		if (Behind > 1.6f && Distance < 620.) { Behind = 0.f; return int32(ERook::Whirl); }
		// Without walls nothing could crack its armour.
		if (Walls == 0 && LastAttack != int32(ERook::Ramparts)) return int32(ERook::Ramparts);
		Offer(ERook::Bash, bClose ? 2.f : 0.f);
		Offer(ERook::Slam, bClose ? 1.5f : Distance < 900. ? .6f : 0.f);
		Offer(ERook::Charge, bClose ? .6f : 2.4f);
		Offer(ERook::Spit, bFar ? 2.8f : bClose ? 0.f : 1.4f);
	}
	else if (BossPhase == 2)
	{
		Offer(ERook::Spin, Distance < 420. ? 2.f : 0.f);
		Offer(ERook::Thrusts, Distance < 1100. ? 2.2f : 0.f);
		Offer(ERook::KnightMoves, 2.f);
		Offer(ERook::Joust, Distance > 700. ? 1.4f + .5f * FMath::Min(Walls, 3) : 0.f);
		Offer(ERook::Garden, Walls < 3 ? 1.5f : .4f);
	}
	else
	{
		Offer(ERook::Figure, LastAttack == int32(ERook::Figure) ? 0.f : 2.4f);
		Offer(ERook::Slalom, Distance > 500. ? 2.2f : .6f);
		Offer(ERook::Pirouette, bClose ? 2.2f : .8f);
		Offer(ERook::KnightMoves, 1.2f);
		Offer(ERook::Thrusts, Distance < 900. ? 1.2f : 0.f);
		Offer(ERook::Joust, Walls > 1 ? 1.4f : 0.f);
	}
	float Sum = 0.f;
	for (const FChoice& Choice : Choices) Sum += Choice.Weight;
	float Roll = FMath::FRand() * Sum;
	for (const FChoice& Choice : Choices) if ((Roll -= Choice.Weight) <= 0.f) return int32(Choice.Attack);
	return 0;
}

bool ADuckGlacierRook::BeginAttack(int32 Next, ADuckPlayerCharacter& Target)
{
	Prey = &Target;
	Turning = 0.f;
	const FVector There = Target.GetActorLocation();
	switch (ERook(Next))
	{
	case ERook::Bash:
	{
		auto Blow = [this](float At, float Windup, EPose Pose)
		{
			After(At, [this, Windup, Pose]()
			{
				if (Prey.IsValid()) FaceNow(Prey->GetActorLocation());
				Strike(Pose, Windup);
				WarnFan(Feet(), GetActorForwardVector(), 520.f, 58.f, Windup);
			});
			After(At + Windup, [this]()
			{
				HitFan(Feet(), GetActorForwardVector(), 520.f, 58.f, 260.f, .8f, 760.f);
				Frost(Feet() + GetActorForwardVector() * 330., 240.f);
				Quake(Feet(), 1300.f, 4.f);
				Cry(TEXT("SFX_StoneSlam"), .9f, .9f);
			});
		};
		Cry(TEXT("SFX_BoulderHeave"), .8f);
		Blow(0.f, .68f, EPose::BashR);
		Blow(.98f, .5f, EPose::BashL);
		After(1.75f, [this]() { Tire(1.1f); });
		return true;
	}
	case ERook::Slam:
	{
		FaceNow(There);
		const FVector Point = Feet() + GetActorForwardVector() * 300.;
		Strike(EPose::Slam, .95f);
		WarnFan(Point, GetActorForwardVector(), 400.f, 180.f, .95f);
		Cry(TEXT("SFX_BoulderHeave"), .7f);
		After(.95f, [this, Point]()
		{
			HitFan(Point, GetActorForwardVector(), 400.f, 180.f, 260.f, 1.2f, 600.f);
			// It starts in the middle, so that whoever has just stepped out sees it come.
			Shockwave(Point, 60.f, 1800.f, 1150.f, .7f);
			Frost(Point, 520.f);
			Quake(Point, 2200.f, 8.f);
			Cry(TEXT("SFX_RubbleHit"), .8f, 1.2f);
		});
		After(1.6f, [this]() { Tire(1.3f); });
		return true;
	}
	case ERook::Ramparts:
		FaceNow(There);
		Strike(EPose::Plant, .8f);
		Cry(TEXT("SFX_GlacierTortoise_Cry"), .8f);
		Surround(Target, .8f);
		After(.8f, [this]() { Frost(Feet() + GetActorForwardVector() * 150., 380.f); Quake(Feet(), 2400.f, 5.f); });
		After(1.35f, [this]() { FinishAttack(); });
		return true;
	case ERook::Charge:
		FaceNow(There);
		Strike(EPose::Brace, 1.1f);
		Cry(TEXT("SFX_ChargerSnort"), .7f, 1.2f);
		Turning = .5f;
		After(.5f, [this]()
		{
			RunAt(.6f, 2700.f, 3000., 190.f, 1.25f, EPose::Brace, EPose::Charge, [this]()
			{
				if (ADuckBossBlock* Wall = FindWallAhead(330.))
				{
					Wall->Shatter();
					Frost(Wall->GetActorLocation(), 620.f);
					Quake(Feet(), 2600.f, 9.f);
					Cry(TEXT("SFX_FrostShatter"), .8f, 1.3f);
					Cry(TEXT("SFX_PylonShatter"), .8f);
					Tire(3.6f, EPose::Crashed);
					return;
				}
				Quake(Feet(), 1200.f, 4.f);
				Tire(1.f);
			});
		});
		return true;
	case ERook::Spit:
		for (int32 I = 0; I < 4; ++I)
		{
			// Turn to the next living duck before firing. The first volley follows normal aggro.
			const float At = I * .54f;
			After(At, [this, I]()
			{
				const auto Players = LivingPlayers();
				if (Players.IsEmpty()) return;
				const int32 Current = Players.IndexOfByKey(Prey.Get());
				if (I > 0 || Current == INDEX_NONE) Prey = Players[(Current + 1) % Players.Num()];
				Turning = .34f;
				Strike(EPose::Spit, .36f);
			});
			After(At + .36f, [this]()
			{
				ADuckPlayerCharacter* Player = Prey.Get();
				if (!Player || Player->IsDead()) return;
				const FVector Center = Lead(*Player, .25f);
				const FVector Mouth = Body->GetJoint(Crown).TransformPosition(FVector(210., 0., 20.));
				// Randomise the flanks before showing the marks. Leave room to dodge between impacts.
				const FVector Way = (Center - Feet()).GetSafeNormal2D();
				const FVector Side = Way.IsNearlyZero() ? GetActorRightVector() : FVector(-Way.Y, Way.X, 0.);
				const FVector Across = Side.RotateAngleAxis(FMath::FRandRange(-28.f, 28.f), FVector::UpVector);
				Cry(TEXT("SFX_BoulderThrow"), .9f);
				for (int32 Lane = -1; Lane <= 1; ++Lane)
				{
					FVector Floor;
					if (!FindFloor(Center + Across * (Lane * FMath::FRandRange(820.f, 1120.f)), Floor)) continue;
					const float Radius = Lane ? 175.f : 220.f;
					WarnFan(Floor, FVector::ForwardVector, Radius, 180.f, .9f);
					ADuckBossBlock::Throw(*this, EDuckBossBlock::Merlon, Mouth, Floor, .9f, Lane ? 390.f : 270.f, 0.f, [this, Floor, Radius, Lane]()
					{
						HitFan(Floor, FVector::ForwardVector, Radius, 180.f, 220.f, Lane ? .55f : .8f, 480.f);
						Frost(Floor, Radius);
						if (Lane) return;
						Quake(Floor, 900.f, 4.f);
						Cry(TEXT("SFX_FrostShatter"), 1.1f, .9f);
					});
				}
			});
		}
		After(2.95f, [this]() { FinishAttack(); });
		return true;
	case ERook::Whirl: case ERook::Spin:
	{
		const bool bKnight = ERook(Next) == ERook::Spin;
		const float Hit = bKnight ? .52f : .7f, Radius = bKnight ? 500.f : 540.f;
		Strike(bKnight ? EPose::Spin : EPose::Whirl, Hit);
		WarnFan(Feet(), GetActorForwardVector(), Radius, 180.f, Hit);
		Cry(TEXT("SFX_BoulderHeave"), bKnight ? 1.4f : .9f);
		After(Hit, [this, Radius]()
		{
			HitFan(Feet(), GetActorForwardVector(), Radius, 180.f, 240.f, .95f, 900.f);
			MulticastSpawnSlashArc(Feet() + FVector(0., 0., 130.), GetActorRotation(), GetSpellColor(), Radius, .3f, false);
			Cry(TEXT("SFX_AttackSwing"), .7f, 1.2f);
		});
		if (!bKnight) { After(1.3f, [this]() { Tire(1.f); }); return true; }
		After(.95f, [this]()
		{
			// Out of reach again in one jump
			Strike(EPose::Hop, .4f);
			if (!Leap(Feet() - GetActorForwardVector() * 720., .4f, 180.f, [this]() { Strike(EPose::HopLand); })) FinishAttack();
			else if (Prey.IsValid()) FaceNow(Prey->GetActorLocation());
		});
		After(1.6f, [this]() { FinishAttack(); });
		return true;
	}
	case ERook::Thrusts:
		Thrust(0.f, .5f, false);
		Thrust(.82f, .4f, false);
		Thrust(1.54f, .56f, true);
		After(2.8f, [this]() { Tire(1.25f); });
		return true;
	case ERook::KnightMoves:
		Strike(EPose::Crouch);
		Hop(.22f, BossPhase == 2 ? 3 : 4);
		return true;
	case ERook::Joust:
		FaceNow(There);
		Strike(EPose::Couch);
		Cry(TEXT("SFX_ChargerSnort"), 1.4f);
		Turning = .35f;
		After(.35f, [this]()
		{
			RunAt(.55f, 3600.f, 3400., 120.f, 1.2f, EPose::Couch, EPose::Joust, [this]()
			{
				if (ADuckBossBlock* Wall = FindWallAhead(330.))
				{
					// The wall stands for as long as the lance is in it.
					Frost(Wall->GetActorLocation(), 400.f);
					Quake(Feet(), 1600.f, 6.f);
					Cry(TEXT("SFX_FrostShatter"), 1.2f, 1.2f);
					Tire(3.2f, EPose::Stuck);
					return;
				}
				Tire(.9f);
			});
		});
		return true;
	case ERook::Garden:
		FaceNow(There);
		Strike(EPose::Plant, .7f);
		Cry(TEXT("SFX_RuneCast"), .8f);
		Surround(Target, .7f);
		for (int32 I = 0; I < 3; ++I) After(.95f + I * .5f, [this]()
		{
			for (ADuckPlayerCharacter* Player : LivingPlayers())
			{
				FVector Floor;
				if (FindFloor(Lead(*Player, .35f), Floor)) SpawnBossHazard(Floor, 200.f, .9f, 0.f, .65f, EDuckHazardVisualStyle::FrostCrystalField, DuckTags::Damage_Frost, true, false, 0.f, TEXT("/Game/Duck/Audio/SFX_FrostShatter.SFX_FrostShatter"), 1.3f);
			}
		});
		After(2.4f, [this]() { FinishAttack(); });
		return true;
	case ERook::Figure: return BeginFigure(Target);
	case ERook::Slalom:
		FaceNow(There);
		Strike(EPose::Couch);
		Cry(TEXT("SFX_GaleCast"), 1.2f);
		After(0.f, [this]() { RunAt(.6f, 3500.f, 1900., 125.f, .9f, EPose::Couch, EPose::Joust, [this]()
		{
			RunAt(.42f, 3600.f, 1900., 125.f, .9f, EPose::Couch, EPose::Joust, [this]()
			{
				RunAt(.42f, 3800.f, 2200., 125.f, .9f, EPose::Couch, EPose::Joust, [this]() { Tire(1.5f); });
			});
		}); });
		return true;
	case ERook::Pirouette:
		Strike(EPose::Pirouette, .7f);
		WarnFan(Feet(), GetActorForwardVector(), 430.f, 180.f, .7f);
		Cry(TEXT("SFX_GaleCast"), 1.4f);
		for (int32 I = 0; I < 2; ++I) After(.7f + .95f * I, [this, I]()
		{
			if (!I) HitFan(Feet(), GetActorForwardVector(), 430.f, 180.f, 240.f, .9f, 800.f);
			Shockwave(Feet(), 60.f, 2000.f, 1250.f, .7f);
			Frost(Feet(), 420.f);
			Cry(TEXT("SFX_FrostBreath"), 1.2f + .2f * I);
		});
		After(2.1f, [this]() { Tire(1.6f); });
		return true;
	default: return false;
	}
}

/** Locks its way, runs it down and hands over at the end. */
void ADuckGlacierRook::RunAt(float Windup, float RunSpeed, double Farthest, float HalfWidth, float Damage, EPose Ready, EPose Run, TFunction<void()> Then)
{
	ADuckPlayerCharacter* Player = Prey.Get();
	if (!Player || Player->IsDead()) { FinishAttack(); return; }
	const FVector Goal = Lead(*Player, .25f);
	FVector Way = (Goal - Feet()).GetSafeNormal2D();
	if (Way.IsNearlyZero()) Way = GetActorForwardVector();
	const double Length = FMath::Min(Farthest, FVector::Dist2D(Goal, Feet()) + 750.);
	if (EPose(Body->GetPose()) != Ready) Strike(Ready, Windup);
	if (!Dash(Feet() + Way * Length, Windup, RunSpeed, HalfWidth, Damage, Then))
	{
		// No room that way. A wall right in front of it does not count as a trick.
		if (ADuckBossBlock* Wall = FindWallAhead(330.)) Wall->Shatter();
		Tire(.8f);
		return;
	}
	After(GetAttackTime() + Windup, [this, Run]()
	{
		Strike(Run);
		Cry(TEXT("SFX_ChargerRush"), BossPhase == 1 ? .8f : 1.3f);
		MulticastSpawnNiagara(Feet(), GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 2.2f);
	});
}

ADuckBossBlock* ADuckGlacierRook::FindWallAhead(double Reach) const
{
	const FVector Ahead = GetActorForwardVector();
	for (ADuckBossBlock* Wall : ADuckBossBlock::Of(*this, EDuckBossBlock::IceWall))
	{
		if (!Wall->IsStanding()) continue;
		// The nearest point of its box to the line ahead
		const FVector Half = ADuckBossBlock::HalfSize(EDuckBossBlock::IceWall);
		for (double Side : {-.8, 0., .8}) for (double Step = 0.; Step <= Reach; Step += 40.)
		{
			const FVector Point = Feet() + Ahead * Step + FVector(-Ahead.Y, Ahead.X, 0.) * Side * GetCapsuleComponent()->GetScaledCapsuleRadius();
			const FVector At = Wall->GetActorTransform().InverseTransformPosition(Point);
			if (FMath::Abs(At.X) < Half.X + 12. && FMath::Abs(At.Y) < Half.Y + 12.) return Wall;
		}
	}
	return nullptr;
}

bool ADuckGlacierRook::RaiseWall(const FVector& Near, float Yaw, float Delay, float Lasts)
{
	FVector Floor;
	if (FVector::Dist2D(Near, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 500. || !FindFloor(Near, Floor)) return false;
	const FVector Half = ADuckBossBlock::HalfSize(EDuckBossBlock::IceWall);
	if (GetWorld()->OverlapAnyTestByObjectType(Floor + FVector(0., 0., Half.Z + 30.), FRotator(0.f, Yaw, 0.f).Quaternion(), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeBox(Half + FVector(110., 110., 0.)))) return false;
	TArray<ADuckBossBlock*> Walls = ADuckBossBlock::Of(*this, EDuckBossBlock::IceWall);
	for (const ADuckBossBlock* Wall : Walls) if (FVector::Dist2D(Wall->GetActorLocation(), Floor) < 420.) return false;
	if (Walls.Num() >= MaxWalls) Walls[0]->Shatter();
	const FVector Along = FRotator(0.f, Yaw + 90.f, 0.f).Vector() * Half.Y;
	if (Delay > .2f) WarnLane(Floor - Along, Floor + Along, 75.f, Delay);
	ADuckBossBlock::Raise(*this, Floor, Yaw, Delay, Lasts);
	After(GetAttackTime() + Delay, [this, Floor, Along]()
	{
		if (FVector::Dist2D(Floor, Feet()) > 200.) HitLane(Floor - Along, Floor + Along, 75.f, 220.f, .5f, 520.f);
		Frost(Floor, 260.f);
		Cry(TEXT("SFX_BorerErupt"), 1.3f, .7f);
	});
	return true;
}

void ADuckGlacierRook::Surround(const ADuckPlayerCharacter& Target, float Delay)
{
	const FVector Spot = Target.GetCharacterMovement()->GetActorFeetLocation();
	const FVector Away = (Spot - Feet()).GetSafeNormal2D();
	const FVector Side(-Away.Y, Away.X, 0.);
	// One behind, two in front: wherever a hero goes, a wall is near enough to hide behind.
	RaiseWall(Spot + Away * 560., Away.Rotation().Yaw, Delay);
	for (double Sign : {-1., 1.}) RaiseWall(Spot + Side * Sign * 760. - Away * 120., (Away + Side * Sign * .7).Rotation().Yaw, Delay);
}

void ADuckGlacierRook::Thrust(float At, float Windup, bool bLong)
{
	const float Steps = .2f;
	After(At, [this]()
	{
		const ADuckPlayerCharacter* Player = Prey.Get();
		if (!Player) return;
		FaceNow(Player->GetActorLocation());
		// A quick step to fencing distance
		const double Gap = FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) - 430.;
		if (Gap > 210.) Dash(Feet() + GetActorForwardVector() * FMath::Min(Gap, 520.), 0.f, 2800.f, 0.f, 0.f, nullptr, false);
	});
	After(At + Steps, [this, Windup, bLong]()
	{
		if (Prey.IsValid()) FaceNow(Lead(*Prey, .15f));
		if (bLong)
		{
			RunAt(Windup, 3600.f, 1250., 105.f, 1.1f, EPose::LongThrust, EPose::Joust, []() {});
			return;
		}
		Strike(EPose::Thrust, Windup);
		const FVector From = Feet(), To = From + GetActorForwardVector() * 720.;
		WarnLane(From, To, 85.f, Windup);
		After(GetAttackTime() + Windup, [this, From, To]()
		{
			HitLane(From, To, 85.f, 240.f, .7f, 420.f);
			MulticastSpawnBeam(From + FVector(0., 0., 120.), To + FVector(0., 0., 105.), GetSpellColor(), 16.f, .16f);
			Cry(TEXT("SFX_AttackSwing"), 1.3f);
		});
	});
}

/** Like the knight of a chess set: two squares along one line of the board, one across, over everything in between. */
void ADuckGlacierRook::Hop(float At, int32 Left)
{
	constexpr float First = .36f, Second = .32f;
	After(At, [this, Left]()
	{
		ADuckPlayerCharacter* Player = Prey.Get();
		if (!Player || Player->IsDead() || Left <= 0) { Tire(1.3f); return; }
		const FVector Goal = Lead(*Player, .4f), Here = Feet();
		const double Size = FMath::Clamp(FVector::Dist2D(Goal, Here) / 2.24, 270., 560.);
		double Best = UE_DOUBLE_BIG_NUMBER;
		for (int32 I = 0; I < 8; ++I)
		{
			const FVector Ahead = FRotator(0., 90. * (I / 2), 0.).Vector(), Across(-Ahead.Y, Ahead.X, 0.);
			const FVector Corner = Here + Ahead * Size * 2., End = Corner + Across * Size * (I % 2 ? 1. : -1.);
			FVector Floor, Turn;
			const double Miss = FVector::Dist2D(End, Goal);
			if (Miss >= Best || !FindRoom(End, Floor) || !FindRoom(Corner, Turn) || FVector::Dist2D(Floor, End) > 200.) continue;
			Best = Miss;
			Square = Floor;
			Hinge = Turn;
		}
		if (Best == UE_DOUBLE_BIG_NUMBER) { Tire(.9f); return; }
		WarnFan(Square, FVector::ForwardVector, 340.f, 180.f, First + Second);
		Strike(EPose::Hop, First + Second);
		Cry(TEXT("SFX_SentinelLeap"), 1.3f);
		Leap(Hinge, First, 230.f, nullptr);
		After(GetAttackTime() + First + .02f, [this, Left]()
		{
			if (!Leap(Square, Second, 250.f, [this, Left]()
			{
				Strike(EPose::HopLand);
				HitFan(Square, FVector::ForwardVector, 340.f, 180.f, 220.f, .9f, 620.f);
				Frost(Square, 380.f);
				Quake(Square, 1400.f, 5.f);
				Cry(TEXT("SFX_StoneSlam"), 1.2f);
				// The last one rolls on.
				if (Left == 1) Shockwave(Square, 60.f, 1400.f, 1150.f, .65f);
				Hop(GetAttackTime() + (Left == 1 ? .55f : .2f), Left - 1);
			})) Hop(GetAttackTime(), 0);
		});
	});
}

// ---------------------------------------------------------------- Skates

bool ADuckGlacierRook::BeginFigure(ADuckPlayerCharacter& Target)
{
	FVector Middle = Target.GetCharacterMovement()->GetActorFeetLocation();
	constexpr double Wide = 950.;
	const double Most = ADuckWorldBuilder::BossFloorRadius - 560. - Wide;
	if (FVector::Dist2D(Middle, ArenaCenter) > Most) Middle = ArenaCenter + (Middle - ArenaCenter).GetSafeNormal2D() * Most;
	const float Start = (Feet() - Middle).Rotation().Yaw, Sense = FMath::RandBool() ? 1.f : -1.f;
	Track.Reset();
	Track.Add(Feet());
	constexpr int32 Pieces = 24;
	for (int32 I = 0; I <= Pieces; ++I)
	{
		const FVector Point = Middle + FRotator(0.f, Start + Sense * (20.f + 360.f * I / Pieces), 0.f).Vector() * Wide;
		FVector Floor;
		// Something stands in the way: no figure here.
		if (!FindRoom(Point, Floor) || FVector::Dist2D(Floor, Point) > 240.) return false;
		Track.Add(Floor);
	}
	for (ADuckBossBlock* Wall : ADuckBossBlock::Of(*this, EDuckBossBlock::IceWall)) Wall->Shatter();
	FaceNow(Track[1]);
	Strike(EPose::Crouch);
	Cry(TEXT("SFX_GaleCast"), .9f);
	constexpr float Windup = .5f;
	double Length = 0.;
	for (int32 I = 1; I < Track.Num(); ++I) Length += FVector::Dist2D(Track[I-1], Track[I]);
	// Each piece of the way glows until he comes by.
	double Gone = 0.;
	for (int32 I = 2; I < Track.Num(); I += 2)
	{
		Gone += FVector::Dist2D(Track[I-2], Track[I-1]) + FVector::Dist2D(Track[I-1], Track[I]);
		WarnLane(Track[I-2], Track[I], 105.f, Windup + float(Gone) / SkateSpeed);
	}
	After(Windup, [this]()
	{
		Strike(EPose::Skate);
		Skated = 0.;
		Planted = 0;
		Cut.Reset();
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->SetMovementMode(MOVE_None);
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	});
	const float End = Windup + float(Length) / SkateSpeed + .1f;
	After(End + .2f, [this]()
	{
		// The ring bursts all at once, a second after it has closed.
		Cry(TEXT("SFX_RuneCast"), 1.3f);
		for (ADuckBossBlock* Wall : ADuckBossBlock::Of(*this, EDuckBossBlock::IceWall))
		{
			const FVector Place = Wall->GetActorLocation();
			WarnFan(Place, FVector::ForwardVector, 360.f, 180.f, 1.05f);
			const TWeakObjectPtr<ADuckBossBlock> Weak = Wall;
			After(GetAttackTime() + 1.05f, [this, Place, Weak]()
			{
				if (!Weak.IsValid() || Weak->IsBroken()) return;
				Weak->Shatter();
				HitFan(Place, FVector::ForwardVector, 360.f, 180.f, 260.f, .8f, 500.f);
				Frost(Place, 360.f);
				Cry(TEXT("SFX_FrostShatter"), FMath::FRandRange(.9f, 1.3f), .6f);
			});
		}
	});
	After(End + 1.5f, [this]() { Tire(1.5f); });
	return true;
}

void ADuckGlacierRook::TickFigure(float DeltaTime)
{
	const FVector Before = Feet();
	Skated += SkateSpeed * DeltaTime;
	double Left = Skated;
	int32 I = 1;
	for (; I < Track.Num() && Left > FVector::Dist2D(Track[I-1], Track[I]); ++I) Left -= FVector::Dist2D(Track[I-1], Track[I]);
	const bool bDone = I >= Track.Num();
	const FVector Point = bDone ? Track.Last() : FMath::Lerp(Track[I-1], Track[I], Left / FMath::Max(1., FVector::Dist2D(Track[I-1], Track[I])));
	PutOnFloor(Point);
	if (!bDone)
	{
		const FVector Way = Track[FMath::Min(I + 1, Track.Num() - 1)] - Point;
		SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, Way.Rotation().Yaw, 0.f), DeltaTime, 14.f));
	}
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		if (Cut.Contains(Player) || !Player->IsBodyTouchedBy(Before + FVector(0., 0., 90.), Point + FVector(0., 0., 90.), 85.f)) continue;
		Cut.Add(Player);
		Hurt(*Player, .9f, (Player->GetActorLocation() - Point).GetSafeNormal2D() * 620. + FVector(0., 0., 260.));
		if (IsDead()) return;
	}
	// A wall behind him on every fourth piece, so the gaps stay as wide as the walls.
	for (; Planted * 4 + 3 < I && Planted < 6; ++Planted)
	{
		const int32 Piece = Planted * 4 + 2;
		if (Piece + 1 >= Track.Num()) break;
		RaiseWall((Track[Piece-1] + Track[Piece]) * .5, (Track[Piece] - Track[Piece-1]).Rotation().Yaw + 90.f, .02f, 9.f);
	}
	if (!bDone) return;
	Skated = -1.;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Strike(EPose::HopLand);
	if (Prey.IsValid()) FaceNow(Prey->GetActorLocation());
}

// ---------------------------------------------------------------- Between attacks

void ADuckGlacierRook::TickKind(float DeltaTime)
{
	if (Turning > 0.f)
	{
		Turning -= DeltaTime;
		if (Prey.IsValid()) Face(Prey->GetActorLocation(), DeltaTime, 9.f);
	}
	if (Skated >= 0.) { TickFigure(DeltaTime); if (IsDead()) return; }
	bool bBehind = false;
	if (BossPhase == 1 && !bResting) for (const ADuckPlayerCharacter* Player : LivingPlayers())
	{
		const FVector To = Player->GetActorLocation() - GetActorLocation();
		bBehind |= To.Size2D() < 640. && FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()) < .1;
	}
	Behind = bBehind ? Behind + DeltaTime : FMath::Max(0.f, Behind - DeltaTime);
}

void ADuckGlacierRook::Stalk(ADuckPlayerCharacter& Target, float DeltaTime)
{
	const FVector To = Target.GetActorLocation() - GetActorLocation();
	if (BossPhase == 1)
	{
		// Slow to turn: that is how its back is reached.
		Face(Target.GetActorLocation(), DeltaTime, 2.4f);
		if (To.Size2D() > 440.) AddMovementInput((GetActorForwardVector() + To.GetSafeNormal2D()).GetSafeNormal2D(), 1.f);
		return;
	}
	if (BossPhase == 2 && To.Size2D() > 1500.) { Super::Stalk(Target, DeltaTime); return; }
	// Circles just out of reach, first one way and then the other.
	Face(Target.GetActorLocation(), DeltaTime, 11.f);
	if (FMath::FRand() < DeltaTime * .9f) Weave = -Weave;
	const FVector In = To.GetSafeNormal2D(), Side(-In.Y, In.X, 0.);
	const double Best = BossPhase == 3 ? 900. : 600.;
	AddMovementInput((In * FMath::Clamp((To.Size2D() - Best) / 300., -1., 1.) + Side * Weave).GetSafeNormal2D(), 1.f);
}

float ADuckGlacierRook::BeginPhase(int32 Phase)
{
	const float Faster = Phase == 2 ? 1.25f : 1.5f;
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute(), BaseSpeed * Faster);
	GetCharacterMovement()->StopMovementImmediately();
	if (Prey.IsValid()) FaceNow(Prey->GetActorLocation());
	SetArena(uint8(Phase - 1));
	if (Phase == 2)
	{
		Strike(EPose::Burst, KeepBreak);
		Cry(TEXT("SFX_GlacierTortoise_Special"), .7f, 1.3f);
		WarnFan(Feet(), GetActorForwardVector(), 560.f, 180.f, KeepBreak);
		After(KeepBreak, [this]()
		{
			// The stones push everyone back, without a wound.
			for (ADuckPlayerCharacter* Player : LivingPlayers())
			{
				const FVector Out = Player->GetActorLocation() - GetActorLocation();
				if (Out.Size2D() < 560.) Player->LaunchCharacter(Out.GetSafeNormal2D() * 800. + FVector(0., 0., 320.), true, true);
			}
			Frost(Feet(), 900.f);
			Quake(Feet(), 4000.f, 10.f);
			Cry(TEXT("SFX_PylonShatter"), .7f, 1.4f);
			Cry(TEXT("SFX_FrostShatter"), .7f, 1.3f);
		});
		After(1.f, [this]() { Cry(TEXT("SFX_DuckQuack"), .55f, 1.5f); });
		return 1.47f;
	}
	// The floor turns to a mirror, and he pushes off.
	GetCharacterMovement()->GroundFriction = 2.2f;
	GetCharacterMovement()->BrakingDecelerationWalking = 500.f;
	Strike(EPose::Call, .56f);
	Cry(TEXT("SFX_DuckQuack"), .5f, 1.5f);
	After(.56f, [this]()
	{
		Frost(Feet(), 500.f);
		Quake(Feet(), 5000.f, 9.f);
		Cry(TEXT("SFX_FrostBreath"), .7f, 1.4f);
		Cry(TEXT("SFX_PylonShatter"), 1.1f);
	});
	After(.68f, [this]() { Frost(Feet(), 1000.f); });
	After(.8f, [this]() { Frost(Feet(), 1500.f); });
	return .98f;
}

void ADuckGlacierRook::ClearKind()
{
	for (ADuckBossBlock* Wall : ADuckBossBlock::Of(*this, EDuckBossBlock::IceWall)) Wall->Shatter();
	for (ADuckBossBlock* Stone : ADuckBossBlock::Of(*this, EDuckBossBlock::Merlon)) Stone->Shatter();
	Turning = 0.f;
	if (Skated < 0.) return;
	Skated = -1.;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	if (!IsDead()) GetCharacterMovement()->SetMovementMode(MOVE_Walking);
}
