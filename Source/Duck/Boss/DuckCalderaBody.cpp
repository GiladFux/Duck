#include "Boss/DuckCalderaKing.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

/** The looks of the Caldera King: his joints, and how every pose bends them. */
namespace DuckKing
{
	enum EJoint : int32
	{
		KHips, KTorso, KCore, KDoorL, KDoorR, KPeak, KTail, KHead, KJaw, KCrown,
		KArmL, KForeL, KFistL, KArmR, KForeR, KFistR, KLegL, KLegR, KFootL, KFootR,
		KStub, KClub, KClubFist, KStone, KFlame, KTotal = KFlame + 5
	};
	const FVector HipsPlace(0., 0., 120.), TorsoPlace(0., 0., 30.), ShoulderPlace(20., 246., 252.), FootPlace(14., 96., 30.), LegSocket(0., 96., -6.);
	const FVector FlamePlace(215., 0., 150.);
	constexpr float UpperLength = 140.f, LowerLength = 190.f, LegLength = 84.f;

	FVector ToSide(const FVector& V, double S) { return FVector(V.X, V.Y * S, V.Z); }
	/** A fist that holds the club so that it points along Way */
	FQuat Hold(const FVector& Way, const FVector& Up = FVector::UpVector) { return FRotationMatrix::MakeFromXZ(Way, Up).ToQuat(); }

	void BendArm(const FVector& From, const FVector& Goal, double Way, FQuat& Upper, FQuat& Lower)
	{
		const FVector To = Goal - From;
		const double L = FMath::Clamp(To.Size(), LowerLength - UpperLength + 20., UpperLength + LowerLength - 1.);
		const FVector Dir = To.GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
		const double Cos = FMath::Clamp((UpperLength * UpperLength + L * L - LowerLength * LowerLength) / (2. * UpperLength * L), -1., 1.);
		const FVector Pole(-1., .45 * Way, .15);
		const FVector Out = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
		const FVector Elbow = Dir * UpperLength * Cos + Out * UpperLength * FMath::Sqrt(1. - Cos * Cos);
		Upper = FRotationMatrix::MakeFromZX(-Elbow, -Out).ToQuat();
		Lower = FRotationMatrix::MakeFromZX(-(Dir * L - Elbow), -Out).ToQuat();
	}

	FKingStance Blend(const FKingStance& A, const FKingStance& B, float T)
	{
		FKingStance S;
		for (FVector FKingStance::* V : {&FKingStance::Hips, &FKingStance::HandL, &FKingStance::HandR, &FKingStance::FootL, &FKingStance::FootR, &FKingStance::Move, &FKingStance::Stone})
			S.*V = FMath::Lerp(A.*V, B.*V, double(T));
		for (FRotator FKingStance::* V : {&FKingStance::HipsTurn, &FKingStance::Torso, &FKingStance::Head, &FKingStance::Turn}) S.*V = A.*V + (B.*V - A.*V) * T;
		for (FQuat FKingStance::* V : {&FKingStance::FistL, &FKingStance::FistR}) S.*V = FQuat::Slerp(A.*V, B.*V, T);
		for (float FKingStance::* V : {&FKingStance::StoneSize, &FKingStance::Jaw, &FKingStance::Doors, &FKingStance::Glow, &FKingStance::Crown}) S.*V = FMath::Lerp(A.*V, B.*V, T);
		return S;
	}
	/** One moment of a move. Snap above 1 starts slowly and arrives fast, 0 eases in and out. */
	struct FKingBeat { float At; FKingStance Stance; float Snap = 0.f; };
	FKingStance PlayBeats(float Time, std::initializer_list<FKingBeat> Beats)
	{
		const FKingBeat* Last = Beats.begin();
		for (const FKingBeat& Beat : Beats)
		{
			if (Time < Beat.At)
			{
				const float X = FMath::Clamp((Time - Last->At) / FMath::Max(.001f, Beat.At - Last->At), 0.f, 1.f);
				return Blend(Last->Stance, Beat.Stance, Beat.Snap > 0.f ? FMath::Pow(X, Beat.Snap) : X * X * (3.f - 2.f * X));
			}
			Last = &Beat;
		}
		return Last->Stance;
	}
	template <typename F> FKingStance From(FKingStance S, F Change) { Change(S); return S; }

	/** The same with left and right changed over */
	FKingStance Mirrored(FKingStance S)
	{
		Swap(S.HandL, S.HandR);
		Swap(S.FootL, S.FootR);
		Swap(S.FistL, S.FistR);
		for (FVector* V : {&S.HandL, &S.HandR, &S.FootL, &S.FootR, &S.Hips, &S.Move}) V->Y *= -1.;
		for (FRotator* V : {&S.HipsTurn, &S.Torso, &S.Head, &S.Turn}) { V->Yaw *= -1.f; V->Roll *= -1.f; }
		for (FQuat* V : {&S.FistL, &S.FistR}) { V->X *= -1.; V->Z *= -1.; }
		return S;
	}
}

void UDuckKingBody::Describe(TArray<FDuckJoint>& Out) const
{
	using namespace DuckKing;
	auto Add = [&Out](const TCHAR* Name, int32 Parent, const TCHAR* Part, const FVector& Pivot, const FRotator& Rest = FRotator::ZeroRotator, bool bFlip = false, float Whip = 0.f, float Size = 1.f)
	{
		FDuckJoint& Joint = Out.AddDefaulted_GetRef();
		Joint.Name = Name;
		Joint.Parent = Parent;
		Joint.Mesh = FString(TEXT("SM_CalderaKing_")) + Part;
		Joint.Pivot = Pivot;
		Joint.Rest = Rest;
		Joint.Scale = FVector(Size, bFlip ? -Size : Size, Size);
		Joint.Whip = Whip;
	};
	Add(TEXT("Hips"), INDEX_NONE, TEXT("Hips"), HipsPlace);
	Add(TEXT("Torso"), KHips, TEXT("Torso"), TorsoPlace);
	Add(TEXT("Core"), KTorso, TEXT("Core"), FVector(200., 0., 74.));
	Add(TEXT("DoorL"), KTorso, TEXT("Door"), FVector(212., -98., 74.));
	Add(TEXT("DoorR"), KTorso, TEXT("Door"), FVector(212., 98., 74.), FRotator::ZeroRotator, true);
	Add(TEXT("Peak"), KTorso, TEXT("Peak"), FVector(-86., 0., 262.), FRotator::ZeroRotator, false, .09f);
	Add(TEXT("Tail"), KTorso, TEXT("Tail"), FVector(-176., 0., 36.), FRotator::ZeroRotator, false, .14f);
	Add(TEXT("Head"), KTorso, TEXT("Head"), FVector(116., 0., 292.), FRotator::ZeroRotator, false, .05f);
	Add(TEXT("Jaw"), KHead, TEXT("Jaw"), FVector(100., 0., -8.));
	Add(TEXT("Crown"), KHead, TEXT("Crown"), FVector(-4., 0., 118.), FRotator(5.f, 0.f, -6.f), false, .1f);
	for (double S : {-1., 1.})
	{
		const int32 First = Out.Num();
		Add(S < 0. ? TEXT("ArmL") : TEXT("ArmR"), KTorso, TEXT("Arm"), ToSide(ShoulderPlace, S), FRotator::ZeroRotator, S > 0.);
		Add(S < 0. ? TEXT("ForeL") : TEXT("ForeR"), First, TEXT("Forearm"), FVector(0., 0., -UpperLength), FRotator::ZeroRotator, S > 0.);
		Add(S < 0. ? TEXT("FistL") : TEXT("FistR"), First + 1, TEXT("Fist"), FVector(0., 0., -LowerLength), FRotator::ZeroRotator, S > 0.);
	}
	Add(TEXT("LegL"), KHips, TEXT("Leg"), ToSide(LegSocket, -1.));
	Add(TEXT("LegR"), KHips, TEXT("Leg"), LegSocket);
	Add(TEXT("FootL"), INDEX_NONE, TEXT("Foot"), ToSide(FootPlace, -1.), FRotator(0.f, -12.f, 0.f));
	Add(TEXT("FootR"), INDEX_NONE, TEXT("Foot"), FootPlace, FRotator(0.f, 12.f, 0.f));
	Add(TEXT("Stub"), KArmL, TEXT("Stub"), FVector(0., 0., -130.));
	// His own forearm, held where it broke off
	Add(TEXT("Club"), KFistR, TEXT("Forearm"), FVector(-30., 0., -58.), FRotator(90.f, 0.f, 0.f), false, 0.f, 1.1f);
	Add(TEXT("ClubFist"), KClub, TEXT("Fist"), FVector(0., 0., -205.), FRotator::ZeroRotator, false, .03f, 1.2f);
	Add(TEXT("Stone"), INDEX_NONE, TEXT("Boulder"), FVector::ZeroVector);
	for (int32 I = 0; I < 5; ++I) { Add(TEXT("Flame"), INDEX_NONE, TEXT("Flame"), FlamePlace, FRotator(0.f, -22.f + 11.f * I, 0.f)); Out.Last().bShadow = false; }
	check(Out.Num() == KTotal);
}

void UDuckKingBody::BeginPlay()
{
	using namespace DuckKing;
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	for (int32 I = 0; I < KTotal; ++I) if (UStaticMeshComponent* Part = GetPart(I)) for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
	{
		auto* Skin = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot));
		if (Skin && Skin->Parent && Skin->Parent->GetName().Contains(TEXT("KingSeam"))) Seams.Add(Skin);
	}
	Fire = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
	Fire->SetupAttachment(this);
	Fire->SetCastShadows(false);
	Fire->SetAttenuationRadius(1300.f);
	Fire->SetLightColor(FLinearColor(1.f, .36f, .06f));
	Fire->RegisterComponent();
}

void UDuckKingBody::OnStage(uint8 InStage)
{
	Stage = InStage;
	Stride = 520.f;
}

void UDuckKingBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	using namespace DuckKing;
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Fire) return;
	// Each jet burns as far as nothing is in its way.
	const bool bBlows = GetPose() == uint8(EDuckKingPose::Furnace) && Open > .95f;
	for (int32 I = 0; I < 5; ++I)
	{
		float Reach = 0.f;
		if (bBlows)
		{
			const FTransform& Here = GetComponentTransform();
			const FVector From = Here.TransformPosition(FVector(215., 0., 95.)), Way = Here.TransformVector(FRotator(0.f, -22.f + 11.f * I, 0.f).Vector());
			FHitResult Hit;
			Reach = GetWorld()->LineTraceSingleByObjectType(Hit, From, From + Way * 1750., FCollisionObjectQueryParams(ECC_WorldStatic)) ? float(Hit.Distance) + 40.f : 1750.f;
		}
		Flames[I] = Reach > Flames[I] ? FMath::FInterpConstantTo(Flames[I], Reach, DeltaTime, 9000.f) : FMath::FInterpTo(Flames[I], Reach, DeltaTime, 9.f);
	}
	// The worse his temper, the brighter the fire in his cracks.
	const float Wanted = GetPose() == uint8(EDuckKingPose::Death) ? FMath::Max(0.f, 1.3f - GetPoseTime() * .8f) : .12f + .22f * (Stage - 1) + .7f * FMath::Max(Shine, .6f * Open);
	Anger = FMath::FInterpTo(Anger, Wanted, DeltaTime, 7.f);
	const float Flicker = 1.f + .12f * Wave(Clock * 9.f) + .07f * Wave(Clock * 23.f);
	for (const auto& Seam : Seams) if (Seam.IsValid()) Seam->SetScalarParameterValue(TEXT("EmissiveIntensity"), 5.f * Anger * Flicker);
	const FTransform Torso = GetJoint(KTorso);
	Fire->SetWorldLocation(Torso.TransformPositionNoScale(FVector(330., 0., 84.)));
	Fire->SetIntensity(IsGone() ? 0.f : (9000.f * Anger + 52000.f * Open) * Flicker);
}

FVector UDuckKingBody::GetStonePlace() const { return GetJoint(DuckKing::KStone).GetLocation(); }

float UDuckKingBody::BlendInto(uint8 Pose) const
{
	switch (EDuckKingPose(Pose))
	{
	case EDuckKingPose::Idle: return .4f;
	case EDuckKingPose::Worn: case EDuckKingPose::Death: return .3f;
	case EDuckKingPose::Flop: case EDuckKingPose::Stuck: case EDuckKingPose::ClubStuck: return .05f;
	case EDuckKingPose::Stamp: case EDuckKingPose::SweepL: return .06f;
	default: return .14f;
	}
}

/** Walks on his knuckles: a foot and the other fist at a time, and everything above rolls after them. */
FKingStance UDuckKingBody::Roam() const
{
	FKingStance S;
	const float Breath = Wave(Clock * 1.5f);
	const float Walk = FMath::Clamp(Speed / 160.f, 0.f, 1.f);
	S.Torso = FRotator(-4.f - 7.f * Walk + 1.6f * Breath, 7.f * Wave(Gait) * Walk, 7.f * FMath::Cos(Gait) * Walk + FMath::Clamp(TurnRate * .05f, -8.f, 8.f));
	S.Hips = FVector(0., 0., 3. * Breath - 10. * Walk + 16. * FMath::Abs(FMath::Cos(Gait)) * Walk);
	S.HipsTurn = FRotator(0.f, -5.f * Wave(Gait) * Walk, 5.f * FMath::Cos(Gait) * Walk);
	// He grumbles all the time.
	const float Mutter = FMath::Max(0.f, Wave(Clock * .8f));
	S.Jaw = .1f + .3f * Mutter * FMath::Abs(Wave(Clock * 11.f));
	S.Head = FRotator(2.f * Wave(Clock * 1.5f - .8f), 7.f * Wave(Clock * .6f) * (1.f - Walk), 4.f * Mutter * Wave(Clock * 5.f));
	const FVector Way = Drift.GetSafeNormal2D();
	auto Step = [&](FVector& Limb, float Phase, double Lift, double Reach)
	{
		const float U = FMath::Frac(Phase / (2.f * PI));
		const double Along = U < .5f ? 1. - 4. * U : -1. + 4. * (U - .5);
		Limb += Way * Along * Reach * Walk;
		if (U >= .5f) Limb.Z += FMath::Sin((U - .5f) * 2.f * PI) * Lift * Walk;
	};
	Step(S.FootL, Gait, 46., 62.);
	Step(S.FootR, Gait + PI, 46., 62.);
	Step(S.HandR, Gait + .35f, 74., 118.);
	if (Stage < 3) Step(S.HandL, Gait + PI + .35f, 74., 118.);
	else
	{
		// The club lies on his shoulder. He leans on nothing any more.
		S.HandR = FVector(150., 300. + 8. * Wave(Gait) * Walk, 290. + 9. * Breath);
		S.FistR = DuckKing::Hold(FVector(-.62, .22, .76), FVector(.76, 0., .62));
		S.HandL = FVector(70. - 50. * Wave(Gait) * Walk, -430., 240. + 14. * Wave(Clock * 3.f));
		S.Torso.Pitch += 2.f;
		S.Torso.Roll += 4.f;
	}
	return S;
}

FKingStance UDuckKingBody::StanceAt(EDuckKingPose Pose, float Time, float D) const
{
	using namespace DuckKing;
	using FS = FKingStance;
	D = FMath::Max(D, .01f);
	const bool bClub = Stage >= 3 && Pose != EDuckKingPose::Tear;
	// Where moves begin and end
	const FS Ready = From(FS(), [&](FS& S)
	{
		if (!bClub) return;
		S.HandR = FVector(150., 300., 290.);
		S.FistR = Hold(FVector(-.62, .22, .76), FVector(.76, 0., .62));
		S.HandL = FVector(70., -430., 240.);
	});
	auto Shake = [this](float Strength) { return Strength * Wave(Clock * 47.f); };
	switch (Pose)
	{
	case EDuckKingPose::FistR:
	case EDuckKingPose::FistL:
	{
		const FS Wind = From(Ready, [](FS& S)
		{
			S.HandR = FVector(-130., 380., 610.); S.HandL = FVector(150., -300., 109.);
			S.Torso = FRotator(12.f, 34.f, -8.f); S.Hips = FVector(-34., 0., -16.); S.Head = FRotator(-8.f, -26.f, 0.f); S.Jaw = .6f; S.Glow = .7f; S.FootL = FVector(40., 0., 0.); S.FootR = FVector(-40., 0., 0.);
		});
		const FS Coil = From(Wind, [](FS& S) { S.Torso.Pitch += 6.f; S.Torso.Yaw += 7.f; S.HandR += FVector(-20., 0., 26.); S.Hips.Z -= 8.; S.Glow = 1.f; });
		const FS Hit = From(Ready, [](FS& S)
		{
			S.HandR = FVector(540., 70., 92.); S.HandL = FVector(-60., -370., 150.);
			S.Torso = FRotator(-40.f, -34.f, 6.f); S.Hips = FVector(80., 0., -34.); S.Head = FRotator(22.f, 18.f, 0.f); S.Jaw = 1.f; S.Glow = 1.f; S.FootR = FVector(90., 0., 0.); S.FootL = FVector(-50., 0., 0.);
		});
		const FS Sunk = From(Hit, [](FS& S) { S.Torso.Pitch -= 5.f; S.Hips.Z -= 14.; S.HandR.Z = 66.; S.Glow = .3f; S.Jaw = .2f; });
		const FS S = PlayBeats(Time, {{0.f, Ready}, {D * .55f, Wind}, {D - .11f, Coil}, {D, Hit, 2.6f}, {D + .12f, Sunk}, {D + .42f, Sunk}, {D + .95f, Ready}});
		return Pose == EDuckKingPose::FistR ? S : Mirrored(S);
	}
	case EDuckKingPose::Stuck:
	{
		// Pulls, rests, pulls again. The fist stays where it is.
		const float Pull = FMath::Pow(FMath::Max(0.f, Wave(Time * 5.2f)), .6f);
		return From(Ready, [&](FS& S)
		{
			S.HandL = FVector(540., -70., 62.); S.HandR = FVector(330., 250., 109.);
			S.Torso = FRotator(-36.f + 13.f * Pull, 26.f - 5.f * Pull, Shake(1.2f) * Pull); S.Hips = FVector(64. - 50. * Pull, 0., -44.);
			S.Head = FRotator(20.f - 14.f * Pull, -14.f, Shake(4.f) * Pull); S.Jaw = .3f + .6f * Pull; S.Doors = Ease(0.f, .25f, Time); S.Glow = .5f; S.FootL = FVector(-60., 0., 0.); S.FootR = FVector(40., 0., 0.); S.Crown = .5f;
		});
	}
	case EDuckKingPose::Hammer:
	{
		const FS Low = From(Ready, [](FS& S) { S.Hips.Z = -42.; S.Torso.Pitch = -16.f; S.HandL = FVector(-60., -360., 190.); S.HandR = FVector(-60., 360., 190.); S.Glow = .3f; });
		const FS High = From(Ready, [](FS& S)
		{
			S.HandL = FVector(-60., -170., 742.); S.HandR = FVector(-60., 170., 742.); S.Torso = FRotator(20.f, 0.f, 0.f); S.Hips = FVector(-30., 0., 22.); S.Head = FRotator(-6.f, 0.f, 0.f); S.Jaw = .8f; S.Glow = .8f;
		});
		const FS Top = From(High, [](FS& S) { S.Torso.Pitch += 6.f; S.Hips.Z += 10.; S.Glow = 1.f; });
		const FS Hit = From(Ready, [](FS& S)
		{
			S.HandL = FVector(520., -100., 92.); S.HandR = FVector(520., 100., 92.); S.Torso = FRotator(-46.f, 0.f, 0.f); S.Hips = FVector(70., 0., -46.); S.Head = FRotator(28.f, 0.f, 0.f); S.Jaw = 1.f; S.Glow = 1.f;
			S.FootL = FVector(-40., 0., 0.); S.FootR = FVector(-40., 0., 0.);
		});
		const FS Sunk = From(Hit, [](FS& S) { S.Torso.Pitch -= 4.f; S.Hips.Z -= 14.; S.HandL.Z = S.HandR.Z = 72.; S.Jaw = .2f; S.Glow = .3f; });
		return PlayBeats(Time, {{0.f, Ready}, {D * .22f, Low}, {D * .66f, High}, {D - .12f, Top}, {D, Hit, 2.8f}, {D + .12f, Sunk}, {D + .5f, Sunk}, {D + 1.1f, Ready}});
	}
	case EDuckKingPose::Clap:
	{
		const FQuat PalmL = FRotator(40.f, 30.f, 0.f).Quaternion(), PalmR = FRotator(40.f, -30.f, 0.f).Quaternion();
		const FS Wide = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(40., -560., 420.); S.HandR = FVector(40., 560., 420.); S.FistL = PalmL; S.FistR = PalmR; S.Torso = FRotator(13.f, 0.f, 0.f); S.Hips = FVector(-30., 0., -10.); S.Jaw = .7f; S.Glow = .8f;
		});
		const FS Shut = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(440., -96., 300.); S.HandR = FVector(440., 96., 300.); S.FistL = PalmL; S.FistR = PalmR; S.Torso = FRotator(-26.f, 0.f, 0.f); S.Hips = FVector(56., 0., -24.); S.Head = FRotator(16.f, 0.f, 0.f); S.Jaw = 1.f; S.Glow = 1.f;
		});
		return PlayBeats(Time, {{0.f, Ready}, {D * .6f, Wide}, {D - .1f, From(Wide, [](FS& S) { S.Torso.Pitch += 5.f; })}, {D, Shut, 2.6f}, {D + .25f, Shut}, {D + .8f, Ready}});
	}
	case EDuckKingPose::Dig:
	{
		const FS Deep = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(350., -210., 52.); S.HandR = FVector(350., 210., 52.); S.Torso = FRotator(-38.f, 0.f, Shake(1.5f)); S.Hips = FVector(20., 0., -50.); S.Head = FRotator(20.f, 0.f, 0.f); S.Glow = .7f; S.Jaw = .2f;
		});
		const FS Torn = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(260., -400., 470.); S.HandR = FVector(260., 400., 470.); S.Torso = FRotator(15.f, 0.f, Shake(1.f)); S.Hips = FVector(-20., 0., 16.); S.Head = FRotator(-4.f, 0.f, 0.f); S.Glow = 1.f; S.Jaw = 1.f;
		});
		return PlayBeats(Time, {{0.f, Ready}, {D * .3f, Deep, 2.f}, {D - .1f, Deep}, {D + .06f, Torn, 1.6f}, {D + 1.1f, Torn}, {D + 1.6f, Ready}});
	}
	case EDuckKingPose::Crouch:
	{
		const FS Low = From(Ready, [&](FS& S)
		{
			S.Hips.Z = -58.; S.Torso = FRotator(-24.f, 0.f, Shake(.8f)); S.HandL = FVector(-150., -350., 210.); S.Head = FRotator(20.f, 0.f, 0.f); S.Glow = .8f; S.Jaw = .1f;
			if (!bClub) S.HandR = FVector(-150., 350., 210.);
		});
		return PlayBeats(Time, {{0.f, Ready}, {D * .7f, Low}});
	}
	case EDuckKingPose::Fly:
	case EDuckKingPose::Flop:
	{
		// All four off the ground, belly first
		const FS Spread = From(FS(), [&](FS& S)
		{
			S.HandL = FVector(130., -520., 520.); S.HandR = FVector(130., 520., 520.); S.Torso = FRotator(8.f, 0.f, 0.f); S.Head = FRotator(26.f, 0.f, 0.f); S.Jaw = 1.f; S.Glow = .8f;
			S.FootL = FVector(-60., -50., -14.); S.FootR = FVector(-60., 50., -14.);
			if (bClub) S.FistR = Hold(FVector(.1, .6, .8));
		});
		const FS Up = From(Spread, [](FS& S) { S.Turn.Pitch = 16.f; });
		const FS Over = From(Spread, [](FS& S) { S.Turn.Pitch = -62.f; });
		const FS Flat = From(Spread, [](FS& S) { S.Turn.Pitch = -84.f; S.Move = FVector(40., 0., -48.); S.Glow = .3f; });
		if (Pose == EDuckKingPose::Fly) return PlayBeats(Time, {{0.f, Up}, {D * .25f, Up}, {D, Over}});
		// A bounce, a groan, and up again on both hands
		const FS Bounce = From(Flat, [](FS& S) { S.Move.Z += 46.; S.Turn.Pitch = -78.f; });
		const FS Rise = From(Ready, [](FS& S) { S.Hips.Z = -52.; S.Torso.Pitch = -36.f; S.HandL = FVector(260., -260., 109.); S.HandR = FVector(260., 260., 109.); S.Turn.Pitch = -16.f; S.Head.Roll = 10.f; });
		return PlayBeats(Time, {{0.f, Flat}, {.12f, Bounce}, {.24f, Flat, 2.f}, {.8f, Flat}, {1.25f, Rise}, {1.6f, Ready}});
	}
	case EDuckKingPose::Sit:
	{
		const FS Look = From(Ready, [](FS& S) { S.Head = FRotator(-10.f, 46.f, 0.f); S.Torso = FRotator(-10.f, 20.f, 0.f); S.Hips.Z = 14.; S.Jaw = .5f; S.Glow = .6f; S.HandL = FVector(60., -470., 330.); if (S.HandR.Z < 200.) S.HandR = FVector(60., 470., 330.); });
		const FS Down = From(Look, [](FS& S)
		{
			S.Turn.Pitch = 34.f; S.Move = FVector(-190., 0., -116.); S.FootL = FVector(150., -40., 96.); S.FootR = FVector(150., 40., 96.); S.Head = FRotator(-14.f, 0.f, 0.f); S.Torso = FRotator(-6.f, 0.f, 0.f); S.Jaw = 1.f; S.Glow = 1.f;
			S.HandL = FVector(120., -500., 420.); S.Crown = -.6f;
		});
		// Kicks with his feet, like a duck on its back
		FS Kick = Down;
		Kick.FootL.Z += 34. * Wave(Time * 11.f); Kick.FootR.Z -= 34. * Wave(Time * 11.f);
		Kick.HandL.Z += 50. * Wave(Time * 8.f); Kick.Doors = Ease(D + .1f, D + .4f, Time); Kick.Turn.Pitch += 3.f * Wave(Time * 11.f); Kick.Jaw = .5f + .4f * Wave(Time * 14.f);
		return PlayBeats(Time, {{0.f, Ready}, {D * .6f, Look}, {D - .1f, Look}, {D, Down, 2.f}, {D + .1f, Kick}, {D + 1.5f, Kick}, {D + 2.f, Ready}});
	}
	case EDuckKingPose::Erupt:
	{
		// Brace on both fists. The furnace opens as the pressure travels under the floor.
		const FS Wind = From(Ready, [](FS& S)
		{
			S.HandL = FVector(180., -320., 560.); S.HandR = FVector(180., 320., 560.);
			S.Torso.Pitch = 16.f; S.Head.Pitch = -14.f; S.Glow = 1.f;
		});
		const FS Plant = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(360., -180., 109.); S.HandR = FVector(360., 180., 109.);
			S.Hips.Z = -56.; S.Torso = FRotator(-32.f, 0.f, Shake(2.f)); S.Head.Pitch = 24.f;
			S.Doors = Ease(D, D + .2f, Time); S.Glow = 1.f; S.Jaw = .8f;
		});
		return PlayBeats(Time, {{0.f, Ready}, {D * .65f, Wind}, {D - .14f, Wind}, {D, Plant, 2.5f}, {D + .95f, Plant}});
	}
	case EDuckKingPose::Roar:
	{
		// Drums on his own furnace until it breaks open
		const float Beat = Wave(Time * 17.f);
		const FS Drum = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(330. + 70. * Beat, -130., 330.); S.HandR = FVector(330. - 70. * Beat, 130., 330.); S.Torso = FRotator(8.f, 9.f * Beat, 0.f); S.Jaw = .4f + .5f * FMath::Abs(Beat); S.Glow = 1.f; S.Hips.Z = 8. * FMath::Abs(Beat);
			S.Head = FRotator(-4.f, -8.f * Beat, 6.f * Beat); S.Doors = .25f * FMath::Abs(Beat);
		});
		const FS Wide = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(20., -560., 400.); S.HandR = FVector(20., 560., 400.); S.Torso = FRotator(20.f, 0.f, Shake(1.6f)); S.Hips = FVector(-30., 0., 14.); S.Head = FRotator(6.f, 0.f, Shake(4.f)); S.Jaw = 1.f; S.Doors = 1.f; S.Glow = 1.f; S.Crown = -.5f;
		});
		return PlayBeats(Time, {{0.f, Ready}, {.16f, Drum}, {D - .1f, Drum}, {D + .05f, Wide, 2.f}, {D + .19f, Wide}, {D + .52f, Ready}});
	}
	case EDuckKingPose::Heave:
	{
		const FS Grab = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(380., -165., 92.); S.HandR = FVector(380., 165., 92.); S.Torso = FRotator(-40.f, 0.f, Shake(1.f)); S.Hips = FVector(30., 0., -52.); S.Head = FRotator(24.f, 0.f, 0.f); S.Stone = FVector(430., 0., -70.); S.StoneSize = .9f; S.Glow = .4f;
		});
		const FS Above = From(Ready, [](FS& S)
		{
			S.HandL = FVector(-20., -170., 720.); S.HandR = FVector(-20., 170., 720.); S.Torso = FRotator(16.f, 0.f, 0.f); S.Hips = FVector(-26., 0., 16.); S.Jaw = .7f; S.Stone = FVector(-20., 0., 770.); S.StoneSize = 1.f; S.Glow = .8f; S.Head.Pitch = -4.f;
		});
		const FS Flung = From(Ready, [](FS& S)
		{
			S.HandL = FVector(430., -170., 470.); S.HandR = FVector(430., 170., 470.); S.Torso = FRotator(-34.f, 0.f, 0.f); S.Hips = FVector(60., 0., -26.); S.Jaw = 1.f; S.Stone = FVector(480., 0., 560.); S.StoneSize = 1.f; S.Glow = .8f; S.Head.Pitch = 22.f;
		});
		FS S = PlayBeats(Time, {{0.f, From(Ready, [](FS& R) { R.Stone = FVector(430., 0., -140.); R.StoneSize = .9f; })}, {D * .3f, Grab}, {D * .74f, Above}, {D - .1f, Above}, {D, Flung, 2.2f}, {D + .2f, Flung}, {D + .6f, Ready}});
		if (Time >= D) S.StoneSize = 0.f;
		return S;
	}
	case EDuckKingPose::Furnace:
	{
		// Draws breath until he is as round as he can be, and opens the doors.
		const float Full = Ease(0.f, D, Time);
		const FS Breathe = From(Ready, [&](FS& S)
		{
			S.Torso = FRotator(5.f + 12.f * Full, 0.f, Shake(1.4f) * Full); S.Hips = FVector(-40. * Full, 0., -12.); S.HandL = FVector(-10., -430., 109.); if (!bClub) S.HandR = FVector(-10., 430., 109.);
			S.Head = FRotator(-12.f * Full, 0.f, 0.f); S.Jaw = .2f + .7f * Full; S.Glow = Full; S.Doors = .55f * Full * Full;
		});
		const FS Blow = From(Breathe, [&](FS& S) { S.Torso = FRotator(3.f, 0.f, Shake(2.4f)); S.Hips = FVector(-10., 0., -26.); S.Head = FRotator(10.f, 0.f, Shake(3.f)); S.Jaw = 1.f; S.Doors = 1.f; S.Glow = 1.f; });
		return PlayBeats(Time, {{0.f, Ready}, {.25f, Breathe}, {D - .04f, Breathe}, {D + .08f, Blow, 2.f}, {D + 1.7f, Blow}});
	}
	case EDuckKingPose::Tear:
	{
		const FS Grip = From(Ready, [&](FS& S)
		{
			S.HandL = FVector(300., -250., 250.); S.HandR = FVector(330., -70., 330.); S.FistR = FRotator(0.f, -70.f, 50.f).Quaternion(); S.Torso = FRotator(-18.f, -18.f, Shake(1.5f)); S.Hips.Z = -30.; S.Head = FRotator(0.f, -30.f, Shake(5.f)); S.Jaw = .8f; S.Glow = .9f;
		});
		const FS Pull = From(Grip, [&](FS& S) { S.Torso.Yaw = 8.f; S.Torso.Roll = Shake(3.f); S.HandL.Y -= 60.; S.HandR.Y += 30.; S.Glow = 1.f; S.Jaw = 1.f; });
		const FS Ripped = From(FS(), [&](FS& S)
		{
			S.HandR = FVector(40., 400., 660.); S.FistR = Hold(FVector(.1, .35, .95), FVector(1., 0., 0.)); S.HandL = FVector(120., -470., 380.); S.Torso = FRotator(18.f, 16.f, Shake(1.5f)); S.Hips = FVector(-20., 0., 14.); S.Head = FRotator(4.f, 0.f, Shake(4.f)); S.Jaw = 1.f; S.Glow = 1.f; S.Doors = .8f; S.Crown = -.5f;
		});
		return PlayBeats(Time, {{0.f, FS()}, {D * .3f, Grip}, {D * .6f, Pull}, {D * .75f, Grip}, {D - .1f, Pull}, {D + .1f, Ripped, 1.5f}, {D + .46f, From(Ripped, [](FS& S) { S.Torso.Pitch = 2.f; S.HandR.Z -= 190.; S.HandL.Z -= 110.; S.Head.Pitch = -4.f; })}});
	}
	case EDuckKingPose::SweepR:
	case EDuckKingPose::SweepL:
	{
		// From right to left and back, close to the ground
		const float W = Pose == EDuckKingPose::SweepR ? 1.f : -1.f;
		auto At = [&](float Yaw, double Height, float Lean) { return From(Ready, [&](FS& S)
		{
			const FVector Way = FRotator(0.f, Yaw, 0.f).Vector();
			S.Torso = FRotator(Lean, FMath::Clamp(Yaw * .62f, -74.f, 74.f), 0.f);
			S.HandR = FVector(40., 90., Height + 60.) + Way * 330.;
			S.FistR = Hold((Way + FVector(0., 0., -.16)).GetSafeNormal());
			S.Hips = FVector(0., 0., -40.); S.HipsTurn.Yaw = Yaw * .2f; S.Head = FRotator(-Lean * .6f, -Yaw * .5f, 0.f); S.Jaw = .8f; S.Glow = .9f; S.HandL = FVector(-60., -450., 300.);
			S.FootR = FVector(-40. * W, 20., 0.); S.FootL = FVector(40. * W, -20., 0.);
		}); };
		const FS Wind = At(118.f * W, 190., -2.f), Coil = At(132.f * W, 210., 2.f), Hit = At(20.f * W, 120., -22.f), Past = At(-112.f * W, 170., -14.f);
		if (Pose == EDuckKingPose::SweepL) return PlayBeats(Time, {{0.f, Wind}, {D - .12f, Coil}, {D + .02f, Hit, 2.f}, {D + .14f, Past}, {D + .5f, Past}, {D + 1.f, Ready}});
		return PlayBeats(Time, {{0.f, Ready}, {D * .6f, Wind}, {D - .12f, Coil}, {D + .02f, Hit, 2.f}, {D + .14f, Past}});
	}
	case EDuckKingPose::Club:
	case EDuckKingPose::ClubStuck:
	{
		const FS Wind = From(Ready, [](FS& S)
		{
			S.HandR = FVector(-60., 190., 720.); S.FistR = Hold(FVector(-.85, 0., .5), FVector(.5, 0., .85)); S.Torso = FRotator(20.f, 14.f, 0.f); S.Hips = FVector(-34., 0., 16.); S.Jaw = .8f; S.Glow = .9f; S.HandL = FVector(160., -430., 420.); S.FootL = FVector(60., 0., 0.); S.FootR = FVector(-50., 0., 0.);
		});
		const FS Top = From(Wind, [](FS& S) { S.Torso.Pitch += 7.f; S.Hips.Z += 12.; S.FistR = Hold(FVector(-.98, 0., .2), FVector(.2, 0., .98)); S.Glow = 1.f; });
		const FS Hit = From(Ready, [](FS& S)
		{
			S.HandR = FVector(520., 60., 190.); S.FistR = Hold(FVector(.97, 0., -.24)); S.Torso = FRotator(-44.f, -18.f, 0.f); S.Hips = FVector(90., 0., -40.); S.Head = FRotator(26.f, 8.f, 0.f); S.Jaw = 1.f; S.Glow = 1.f; S.HandL = FVector(-120., -400., 380.); S.FootR = FVector(90., 0., 0.); S.FootL = FVector(-60., 0., 0.);
		});
		if (Pose == EDuckKingPose::Club) return PlayBeats(Time, {{0.f, Ready}, {D * .6f, Wind}, {D - .13f, Top}, {D, Hit, 2.8f}, {D + 1.f, Hit}});
		const float Pull = FMath::Pow(FMath::Max(0.f, Wave(Time * 5.f)), .6f);
		FS S = Hit;
		S.Torso = FRotator(-38.f + 13.f * Pull, -12.f, Shake(1.2f) * Pull); S.Hips = FVector(70. - 50. * Pull, 0., -46.); S.Head = FRotator(18.f - 12.f * Pull, 0.f, Shake(4.f) * Pull); S.HandL = FVector(300., -330., 300. + 30. * Pull); S.Jaw = .3f + .6f * Pull; S.Doors = Ease(0.f, .25f, Time); S.Glow = .5f; S.Crown = .5f;
		return S;
	}
	case EDuckKingPose::Bat:
	{
		// A rock out of the ground, up into the air, and the club behind it
		const FS Wind = From(Ready, [](FS& S)
		{
			S.HandR = FVector(-140., 420., 420.); S.FistR = Hold(FVector(-.5, .75, .42)); S.Torso = FRotator(4.f, 46.f, 0.f); S.Hips = FVector(-30., 0., -24.); S.Head = FRotator(-4.f, -36.f, 0.f); S.Glow = .8f; S.Jaw = .5f; S.HandL = FVector(240., -330., 300.); S.FootL = FVector(70., 0., 0.); S.FootR = FVector(-50., 0., 0.);
		});
		const FS Hit = From(Ready, [](FS& S)
		{
			S.HandR = FVector(360., 90., 290.); S.FistR = Hold(FVector(.96, .2, .05)); S.Torso = FRotator(-16.f, -14.f, 0.f); S.Hips = FVector(50., 0., -22.); S.Head = FRotator(10.f, 8.f, 0.f); S.Glow = 1.f; S.Jaw = 1.f; S.HandL = FVector(-100., -440., 330.); S.FootR = FVector(70., 0., 0.); S.FootL = FVector(-40., 0., 0.);
		});
		const FS Past = From(Hit, [](FS& S) { S.HandR = FVector(120., -330., 420.); S.FistR = Hold(FVector(-.3, -.9, .35)); S.Torso = FRotator(-10.f, -60.f, 0.f); S.Glow = .4f; });
		FS S = PlayBeats(Time, {{0.f, Ready}, {D * .5f, Wind}, {D - .1f, Wind}, {D, Hit, 2.2f}, {D + .12f, Past}, {D + .3f, Past}, {D + .6f, Ready}});
		const float Air = FMath::Clamp(Time / D, 0.f, 1.f);
		S.Stone = FVector(560., 60., -140. + 780. * Air - 420. * Air * Air);
		S.StoneSize = Time < D ? .8f : 0.f;
		return S;
	}
	case EDuckKingPose::Stamp:
	{
		// A hop on the spot, arms and legs everywhere. Lands at D.
		const float X = FMath::Clamp(Time / D, 0.f, 1.f), Air = 4.f * X * (1.f - X), Kick = Wave(Time * 24.f);
		const FS Up = From(Ready, [&](FS& S)
		{
			S.Move.Z = 150. * Air; S.Hips.Z = -24. + 34. * Air; S.Torso = FRotator(6.f * Air, 0.f, 8.f * Kick * Air); S.Head = FRotator(8.f, 12.f * Kick, 10.f * Kick); S.Jaw = .5f + .5f * FMath::Abs(Kick); S.Glow = .7f + .3f * Air; S.Crown = -.8f * Air;
			S.FootL = FVector(40. * Kick, 0., 40. * Air); S.FootR = FVector(-40. * Kick, 0., 40. * Air);
			S.HandR = FVector(60., 360., 600. + 60. * Kick); S.FistR = Hold(FVector(.1, .3 + .2 * Kick, .95), FVector(1., 0., 0.)); S.HandL = FVector(90., -440., 420. - 90. * Kick);
		});
		const FS Land = From(Up, [](FS& S) { S.Move.Z = 0.; S.Hips.Z = -58.; S.Torso = FRotator(-20.f, 0.f, 0.f); S.FootL = S.FootR = FVector::ZeroVector; S.Head.Pitch = 14.f; });
		return PlayBeats(Time, {{0.f, Land}, {D * .22f, Up}, {D, Up}, {D + .06f, Land}});
	}
	case EDuckKingPose::Worn:
	{
		const float Pant = Wave(Time * 7.f);
		return From(Ready, [&](FS& S)
		{
			S.Hips = FVector(-10., 0., -60. + 4. * Pant); S.Torso = FRotator(-17.f + 4.f * Pant, 4.f * Wave(Time * 1.7f), 3.f * Wave(Time * 2.1f)); S.Head = FRotator(-4.f - 5.f * Pant, 8.f * Wave(Time * 1.7f), 7.f); S.Jaw = .65f + .25f * Pant;
			S.HandL = FVector(230., -330., 109.); S.Doors = Ease(0.f, .3f, Time) * (.92f + .08f * Pant); S.Glow = .35f; S.Crown = Ease(.1f, .5f, Time);
			S.HandR = bClub ? FVector(210., 350., 200.) : FVector(230., 330., 109.);
			S.FistR = bClub ? Hold(FVector(.72, .5, -.46)) : FQuat::Identity;
		});
	}
	case EDuckKingPose::Death:
	{
		// Staggers, blows himself out, and falls on his bill like a felled tree.
		const FS Hurt = From(Ready, [&](FS& S) { S.Torso = FRotator(14.f, 14.f * Wave(Time * 6.f), Shake(3.f)); S.Head = FRotator(-10.f, 0.f, Shake(7.f)); S.Jaw = 1.f; S.Doors = 1.f; S.Glow = 1.f; S.HandL = FVector(120., -470., 430.); S.HandR = FVector(120., 470., 430.); S.Hips.Z = -14.; });
		const FS Sway = From(Hurt, [](FS& S) { S.Turn.Pitch = 13.f; S.FootL.Z = 36.; S.Crown = -.6f; });
		const FS Down = From(Hurt, [](FS& S) { S.Turn.Pitch = -84.f; S.Move = FVector(60., 0., -48.); S.Torso = FRotator(4.f, 0.f, 0.f); S.Head = FRotator(30.f, 14.f, 12.f); S.Glow = 0.f; S.Jaw = .7f; S.HandL = FVector(150., -540., 560.); S.HandR = FVector(150., 540., 560.); });
		return PlayBeats(Time, {{0.f, Ready}, {.2f, Hurt}, {.75f, Hurt}, {1.15f, Sway}, {1.65f, Down, 2.6f}, {1.78f, From(Down, [](FS& S) { S.Move.Z += 30.; S.Turn.Pitch = -79.f; })}, {1.92f, Down, 2.f}});
	}
	default: return Roam();
	}
}

void UDuckKingBody::Compose(FDuckBossKey& Key, uint8 InPose, float Time, float Duration) const
{
	using namespace DuckKing;
	const auto Pose = EDuckKingPose(InPose);
	Apply(StanceAt(Pose, Time, Duration), Key, Stage < 3 || (Pose == EDuckKingPose::Tear && Time < Duration));

	// The crown has its own weight: it hops when he lands, and comes down a moment later.
	float Since = -1.f;
	switch (Pose)
	{
	case EDuckKingPose::FistR: case EDuckKingPose::FistL: case EDuckKingPose::Hammer: case EDuckKingPose::Erupt: case EDuckKingPose::Sit: case EDuckKingPose::Club: case EDuckKingPose::Stamp: Since = Time - Duration; break;
	case EDuckKingPose::Flop: Since = Time; break;
	case EDuckKingPose::Death: Since = Time - 1.65f; break;
	default: break;
	}
	if (Since > 0.f && Since < .42f) Key[KCrown].Move.Z += 46.f * FMath::Sin(Since / .42f * PI);
	if (Pose != EDuckKingPose::Death || Since <= 0.f) return;
	// It rolls on without him.
	const float Roll = FMath::Min(Since, 1.f);
	Key[KCrown].Move += FVector(120. * Roll, 190. * Roll, 130. * FMath::Sin(Roll * PI));
	Key[KCrown].Turn = FRotator(-70.f * Roll, 50.f * Roll, 200.f * Roll);
}

void UDuckKingBody::Apply(const FKingStance& S, FDuckBossKey& Key, bool bWhole) const
{
	using namespace DuckKing;
	const FDuckJointPose Gone = {FVector::ZeroVector, FRotator::ZeroRotator, FVector(.001)};
	Key.Glow = Shine = S.Glow;
	Open = S.Doors;
	const FVector Middle(0., 0., 250.);
	Key.Root.Turn = S.Turn;
	Key.Root.Move = S.Move + Middle - S.Turn.RotateVector(Middle);
	Key[KHips].Move = S.Hips;
	Key[KHips].Turn = S.HipsTurn;
	Key[KTorso].Turn = S.Torso;
	// His eyes stay on his prey.
	Key[KHead].Turn = FRotator(-.55f * S.Torso.Pitch + S.Head.Pitch * .6f, -.7f * S.Torso.Yaw + S.Head.Yaw * .5f, -.5f * S.Torso.Roll + S.Head.Roll);
	Key[KJaw].Turn.Pitch = -3.f - 27.f * S.Jaw;
	Key[KCrown].Turn = FRotator(-17.f * S.Crown, 0.f, 9.f * S.Crown);
	Key[KCrown].Move = FVector(22. * S.Crown, 0., -14. * FMath::Abs(S.Crown));
	Key[KDoorL].Turn.Yaw = -116.f * S.Doors;
	Key[KDoorR].Turn.Yaw = 116.f * S.Doors;
	Key[KCore].Size = FVector(1., 1., 1.) * (.94f + .05f * Wave(Clock * 6.f) + .08f * S.Doors);
	Key[KTail].Turn = FRotator(5.f * Wave(Clock * 2.3f), 9.f * Wave(Clock * 1.9f) - .1f * FMath::Clamp(TurnRate, -160.f, 160.f), 0.f);

	const FTransform Hips(S.HipsTurn, HipsPlace + S.Hips);
	const FTransform Torso = FTransform(S.Torso, TorsoPlace) * Hips;
	auto Arm = [&](int32 First, double Way, const FVector& Hand, const FQuat& Fist)
	{
		FQuat Upper, Lower;
		BendArm(ToSide(ShoulderPlace, Way), Torso.InverseTransformPosition(Hand), Way, Upper, Lower);
		Key[First].Turn = Upper.Rotator();
		Key[First + 1].Turn = (Upper.Inverse() * Lower).Rotator();
		Key[First + 2].Turn = (Lower.Inverse() * Torso.GetRotation().Inverse() * Fist).Rotator();
	};
	Arm(KArmL, -1., S.HandL, S.FistL);
	Arm(KArmR, 1., S.HandR, S.FistR);
	auto Leg = [&](int32 Joint, int32 Foot, double Way, const FVector& Step)
	{
		const FVector Goal = ToSide(FootPlace, Way) + Step;
		const FVector To = Hips.InverseTransformPosition(Goal + FVector(-10., 0., 6.)) - ToSide(LegSocket, Way);
		Key[Joint].Turn = FRotationMatrix::MakeFromZX(-To, FVector::ForwardVector).Rotator();
		Key[Joint].Size.Z = FMath::Clamp(To.Size() / LegLength, .45, 1.7);
		Key[Foot].Move = Step;
		Key[Foot].Turn.Pitch = -FMath::Clamp(float(Step.Z) * .5f, 0.f, 42.f);
	};
	Leg(KLegL, KFootL, -1., S.FootL);
	Leg(KLegR, KFootR, 1., S.FootR);

	if (bWhole) Key[KStub] = Key[KClub] = Gone;
	else Key[KForeL] = Gone;
	for (int32 I = 0; I < 5; ++I)
	{
		FDuckJointPose& Jet = Key[KFlame + I];
		if (Flames[I] < 30.f) { Jet = Gone; continue; }
		const double Wide = (.62 + .1 * Wave(Clock * 31.f + I * 2.f)) * FMath::Clamp(Flames[I] / 900.f, .45f, 1.f);
		Jet.Size = FVector(Flames[I] / 1000. * (1. + .05 * Wave(Clock * 37.f + I)), Wide, Wide);
		Jet.Turn = FRotator(1.5f * Wave(Clock * 21.f + I * 1.7f), 2.f * Wave(Clock * 17.f + I * 2.3f), 90.f * Clock * 6.f);
	}
	if (S.StoneSize <= .01f) Key[KStone] = Gone;
	else Key[KStone] = {S.Stone, FRotator(0.f, 30.f, 0.f), FVector(S.StoneSize)};
}
