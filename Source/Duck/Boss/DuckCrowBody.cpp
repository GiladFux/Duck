#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowShadow.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

/** The looks of Malcor: his joints, and how every pose bends them. Meshes come from Tools/blender/build_crow_king.py. */
namespace DuckCrow
{
	enum EJoint : int32
	{
		Hips, Chest, Head, Jaw, Crown,
		ArmR, ForeR, HandR, BladeR, ArmL, ForeL, HandL,
		ThighR, ShinR, FootR, ThighL, ShinL, FootL,
		Cape,							// Five strips of two parts
		WingR = Cape + 10, WingL = WingR + 9,	// Arm, tip and seven quills
		Slash = WingL + 9,
		Total
	};
	const FVector HipsPlace(0., 0., 137.), ChestPlace(0., 0., 14.), HeadPlace(8., 0., 92.);
	const FVector Shoulder(0., 60., 73.), HipSocket(0., 17., -4.);
	constexpr float Upper = 57.f, Lower = 52.f, Thigh = 66.f, Shin = 60.f, Ankle = 11.f;
	constexpr float BladeSize = 1.25f, HeadSize = 1.25f;
	constexpr float Size = 1.36f;		// Of everything
	constexpr float Crouch = .84f;		// Poses were drawn for longer legs

	FVector Side(const FVector& V, double S) { return FVector(V.X, V.Y * S, V.Z); }

	/** Bends a limb of two parts that hang along -Z, so that its end reaches the goal. The joint moves toward the pole. */
	void Bend(const FVector& From, const FVector& Goal, float A, float B, const FVector& Pole, double PoleFront, FQuat& First, FQuat& Second)
	{
		const FVector Way = Goal - From;
		const double L = FMath::Clamp(Way.Size(), FMath::Abs(A - B) + 4., A + B - .5);
		const FVector Dir = Way.GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
		const double Cos = FMath::Clamp((A * A + L * L - B * B) / (2. * A * L), -1., 1.);
		const FVector Out = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
		const FVector Joint = Dir * A * Cos + Out * A * FMath::Sqrt(1. - Cos * Cos);
		const FVector Front = Out * PoleFront;		// Where the +X of both parts looks
		First = FRotationMatrix::MakeFromZX(-Joint, Front).ToQuat();
		Second = FRotationMatrix::MakeFromZX(-(Dir * L - Joint), Front).ToQuat();
	}

	FVector Swung(const FVector& A, const FVector& B, float T)
	{
		return FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(A, B), T).RotateVector(A.GetSafeNormal());
	}
	FRotator Mix(const FRotator& A, const FRotator& B, float T) { return A + (B - A) * T; }

	FCrowStance Mix(const FCrowStance& A, const FCrowStance& B, float T)
	{
		FCrowStance S;
		S.Hand = FMath::Lerp(A.Hand, B.Hand, T);
		S.Blade = Swung(A.Blade, B.Blade, T);
		S.Edge = Swung(A.Edge, B.Edge, T);
		S.Free = FMath::Lerp(A.Free, B.Free, T);
		S.Hips = FMath::Lerp(A.Hips, B.Hips, T);
		S.HipsTurn = Mix(A.HipsTurn, B.HipsTurn, T);
		S.Chest = Mix(A.Chest, B.Chest, T);
		S.Head = Mix(A.Head, B.Head, T);
		S.FootL = FMath::Lerp(A.FootL, B.FootL, T);
		S.FootR = FMath::Lerp(A.FootR, B.FootR, T);
		S.Turn = Mix(A.Turn, B.Turn, T);
		S.Move = FMath::Lerp(A.Move, B.Move, T);
		for (float FCrowStance::* Value : {&FCrowStance::Grip, &FCrowStance::Wings, &FCrowStance::Lift, &FCrowStance::Sweep, &FCrowStance::Jaw, &FCrowStance::Cape, &FCrowStance::Glow})
			S.*Value = FMath::Lerp(A.*Value, B.*Value, T);
		return S;
	}

	/** One moment of an attack. Snap above 1 starts slowly and arrives fast, 0 eases in and out. */
	struct FBeat { float At; FCrowStance Stance; float Snap = 0.f; };

	FCrowStance Play(float Time, std::initializer_list<FBeat> Beats)
	{
		const FBeat* Last = Beats.begin();
		for (const FBeat& Beat : Beats)
		{
			if (Time < Beat.At)
			{
				const float X = FMath::Clamp((Time - Last->At) / FMath::Max(.001f, Beat.At - Last->At), 0.f, 1.f);
				return Mix(Last->Stance, Beat.Stance, Beat.Snap > 0.f ? FMath::Pow(X, Beat.Snap) : X * X * (3.f - 2.f * X));
			}
			Last = &Beat;
		}
		return Last->Stance;
	}

	template <typename F> FCrowStance With(FCrowStance S, F Change) { Change(S); return S; }
}


void UDuckCrowBody::Describe(TArray<FDuckJoint>& Out) const
{
	using namespace DuckCrow;
	auto Add = [&Out](const TCHAR* Name, int32 Parent, const TCHAR* Mesh, const FVector& Pivot, FRotator Rest = FRotator::ZeroRotator, FVector Scale = FVector::OneVector, float Whip = 0.f)
	{
		FDuckJoint Joint;
		Joint.Name = Name;
		Joint.Parent = Parent;
		Joint.Mesh = FString(TEXT("SM_Crow_")) + Mesh;
		Joint.Pivot = Pivot;
		Joint.Rest = Rest;
		Joint.Scale = Scale;
		Joint.Whip = Whip;
		Out.Add(Joint);
	};
	const FVector Big(HeadSize);
	Add(TEXT("Hips"), INDEX_NONE, TEXT("Hips"), HipsPlace, FRotator::ZeroRotator, FVector(1.05, 1.12, 1.));
	Add(TEXT("Chest"), Hips, TEXT("Torso"), ChestPlace, FRotator::ZeroRotator, FVector(1.12, 1.2, 1.));
	Add(TEXT("Head"), Chest, TEXT("Head"), HeadPlace, FRotator::ZeroRotator, Big);
	Add(TEXT("Jaw"), Head, TEXT("Jaw"), FVector(12., 0., 4.) * HeadSize, FRotator::ZeroRotator, Big);
	Add(TEXT("Crown"), Head, TEXT("Crown"), FVector(-2., 0., 36.) * HeadSize, FRotator(7.f, 0.f, 5.f), Big);
	for (double S : {1., -1.})
	{
		const int32 First = Out.Num();
		Add(TEXT("Arm"), Chest, TEXT("ArmUpper"), Side(Shoulder, S));
		Add(TEXT("Fore"), First, TEXT("ArmLower"), FVector(0., 0., -Upper));
		Add(TEXT("Hand"), First + 1, TEXT("Hand"), FVector(0., 0., -Lower), FRotator::ZeroRotator, FVector(1.25, 1.25 * S, 1.2));
		if (S > 0.) Add(TEXT("Blade"), First + 2, TEXT("Blade"), FVector::ZeroVector, FRotator::ZeroRotator, FVector(BladeSize));
	}
	for (double S : {1., -1.})
	{
		const int32 First = Out.Num();
		Add(TEXT("Thigh"), Hips, TEXT("Thigh"), Side(HipSocket, S), FRotator::ZeroRotator, FVector(1.2, 1.2, .85));
		Add(TEXT("Shin"), First, TEXT("Shin"), FVector(0., 0., -Thigh), FRotator::ZeroRotator, FVector(1.25, 1.25, .84));
		Add(TEXT("Foot"), First + 1, TEXT("Foot"), FVector(0., 0., -Shin), FRotator::ZeroRotator, FVector(1.3));
	}
	for (int32 I = -2; I <= 2; ++I)
	{
		Add(TEXT("Cape"), Chest, TEXT("CapeUp"), FVector(-27. + 7. * FMath::Abs(I), 23. * I, 76.), FRotator(-13.f, -19.f * I, 0.f), FVector(1., 1.3, 1.), .07f);
		Add(TEXT("CapeEnd"), Out.Num() - 1, TEXT("CapeLow"), FVector(0., 0., -77.), FRotator::ZeroRotator, FVector(1., 1.45, I ? .95 : 1.05), .13f);
	}
	for (double S : {1., -1.})
	{
		const int32 First = Out.Num();
		Add(TEXT("Wing"), Chest, TEXT("WingArm"), FVector(-36., 30. * S, 76.));
		Add(TEXT("WingTip"), First, TEXT("WingArm"), FVector(-3., 0., -94.), FRotator::ZeroRotator, FVector(.85, .85, 1.));
		for (int32 K = 0; K < 3; ++K) Add(TEXT("Quill"), First, TEXT("Quill"), FVector(-4. - 2. * K, 0., -22. - 30. * K), FRotator::ZeroRotator, FVector(1., 1., .72 + .06 * K), .05f), Out.Last().bShadow = K % 2 == 0;
		for (int32 K = 0; K < 4; ++K) Add(TEXT("Quill"), First + 1, TEXT("Quill"), FVector(-10. - 2. * K, 0., -12. - 27. * K), FRotator::ZeroRotator, FVector(1., 1., .84 + .08 * K), .06f), Out.Last().bShadow = K % 2 == 0;
	}
	Add(TEXT("Slash"), INDEX_NONE, TEXT("Slash"), FVector(0., 0., 130.));
	Out.Last().bShadow = false;
	check(Out.Num() == Total);
}

void UDuckCrowBody::BeginPlay()
{
	using namespace DuckCrow;
	Super::BeginPlay();
	for (int32 I = 0; I < Total; ++I) if (UStaticMeshComponent* Part = GetPart(I)) for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
	{
		auto* Skin = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(Slot));
		if (!Skin) continue;
		FSkin Look{Skin, FLinearColor::Black, FLinearColor::Black, FLinearColor::Black, 0.f};
		Skin->GetVectorParameterValue(TEXT("BaseColor"), Look.Base);
		Skin->GetVectorParameterValue(TEXT("AccentColor"), Look.Accent);
		Skin->GetVectorParameterValue(TEXT("EmissiveColor"), Look.Shine);
		Skin->GetScalarParameterValue(TEXT("EmissiveIntensity"), Look.Light);
		Looks.Add(Look);
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		// The light of his crown
		Halo = NewObject<UPointLightComponent>(GetOwner(), NAME_None, RF_Transient);
		Halo->SetMobility(EComponentMobility::Movable);
		Halo->SetupAttachment(this);
		Halo->SetCastShadows(false);
		Halo->SetAttenuationRadius(900.f);
		Halo->SetIntensityUnits(ELightUnits::Candelas);
		Halo->SetIntensity(0.f);
		Halo->RegisterComponent();
	}
	Paint();
}

void UDuckCrowBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	ClearView();
	// Eyes, crown, heart and blade light up with an attack.
	// In the last phase he is as golden as the light that still reaches him.
	const float Full = GetPhase() == 4 ? .1f + .9f * Fire : 0.f;
	if (Gilt != Full)
	{
		Gilt = FMath::FInterpConstantTo(Gilt, Full, DeltaTime, .55f);
		Paint();
	}
	const float Level = (IsBare() ? (Cast<ADuckCrowEcho>(GetOwner()) ? .9f : .12f) : FMath::Max(.1f, .6f + 1.2f * Shine)) * (GetPhase() == 4 ? .45f + .85f * Fire : 1.f);
	for (const FSkin& Look : Looks) if (Look.Light > 0.f && Look.Skin.IsValid()) Look.Skin->SetScalarParameterValue(TEXT("EmissiveIntensity"), Look.Light * Level);
	if (Halo)
	{
		const float Want = IsGone() || IsBare() ? 0.f : GetPhase() == 3 ? 60.f : 28.f * Gilt;
		Halo->SetIntensity(FMath::FInterpTo(Halo->Intensity, Want, DeltaTime, 6.f));
		Halo->SetWorldLocation(GetJoint(DuckCrow::Crown).TransformPosition(FVector(60., 0., 70.)));
	}
}

void UDuckCrowBody::OnStage(uint8 InStage)
{
	Stage = InStage;
	Paint();
}

/** Without the crown he is a shadow of himself. */
void UDuckCrowBody::Paint()
{
	// His second self is a shadow without one.
	const bool bEcho = Cast<ADuckCrowEcho>(GetOwner()) != nullptr;
	const bool bShade = bEcho || Cast<ADuckCrowShade>(GetOwner()) != nullptr;
	if (bShade) for (int32 I = 0; I < DuckCrow::Total; ++I) if (UStaticMeshComponent* Part = GetPart(I)) Part->SetCastShadow(false);
	for (const FSkin& Look : Looks) if (UMaterialInstanceDynamic* Skin = Look.Skin.Get())
	{
		FLinearColor Base = Look.Base, Accent = Look.Accent, Glare = Look.Shine;
		if (IsBare())
		{
			const float Grey = .03f + .22f * Base.GetLuminance();
			Base = FLinearColor(Grey * .85f, Grey * .85f, Grey * 1.35f);
			Accent = FLinearColor(.10f, .09f, .20f);
		}
		if (bEcho)
		{
			// An afterimage: nothing but black, with burning edges
			Base = FLinearColor(.004f, .002f, .008f);
			Accent = FLinearColor(.30f, .006f, .03f);
			Glare = FLinearColor(1.f, .02f, .05f);
		}
		if (Gilt > 0.f)
		{
			// Embers below, gold on the edges: his shape has to be read against a bright sky too.
			const FLinearColor Ember = FMath::Lerp(FLinearColor(.20f, .025f, .06f), FLinearColor(1.f, .50f, .06f), Ease(.10f, .62f, Base.GetLuminance()));
			Base = FMath::Lerp(Base, Ember, .92f * Gilt);
			Accent = FMath::Lerp(Accent, FLinearColor(1.f, .62f, .16f), Gilt);
			Glare = FMath::Lerp(Glare, FLinearColor(1.f, .55f, .08f), Gilt);
		}
		Skin->SetVectorParameterValue(TEXT("BaseColor"), Base);
		Skin->SetVectorParameterValue(TEXT("AccentColor"), Accent);
		Skin->SetVectorParameterValue(TEXT("EmissiveColor"), Glare);
	}
	if (Halo) Halo->SetLightColor(FLinearColor(1.f, .72f, .25f));
}

/** A part that the camera is in would fill the whole picture. */
void UDuckCrowBody::ClearView()
{
	using namespace DuckCrow;
	const APlayerController* Viewer = GetWorld()->GetFirstPlayerController();
	if (!Viewer || !Viewer->PlayerCameraManager || IsGone()) return;
	const FVector Eye = Viewer->PlayerCameraManager->GetCameraLocation();
	const bool bNear = FVector::DistSquared2D(Eye, GetComponentLocation()) < FMath::Square(700.);
	if (!bNear && !bCleared) return;
	bCleared = bNear;
	for (int32 I = 0; I < Total; ++I) if (UStaticMeshComponent* Part = GetPart(I))
	{
		const FBoxSphereBounds& Bounds = Part->Bounds;
		const double Gap = FVector::Dist(Eye, FBox(Bounds.Origin - Bounds.BoxExtent, Bounds.Origin + Bounds.BoxExtent).GetClosestPointTo(Eye));
		Part->SetHiddenInGame(Gap < 70.);
	}
}

FVector UDuckCrowBody::GetHandPlace() const { return GetJoint(DuckCrow::HandL).GetLocation(); }

float UDuckCrowBody::BlendInto(uint8 Pose) const
{
	switch (ECrowPose(Pose))
	{
	case ECrowPose::Roam: return .22f;
	case ECrowPose::Worn: return .3f;
	case ECrowPose::Hop: return .06f;
	case ECrowPose::Emerge: case ECrowPose::Tumble: return 0.f;
	case ECrowPose::Gather: case ECrowPose::Dive: case ECrowPose::DiveLand: return .08f;
	case ECrowPose::Conduct: case ECrowPose::Stuck: return .2f;
	case ECrowPose::Perch: return .2f;
	default: return .1f;
	}
}

/** Stands, walks or runs, whatever the ground under him does. */
FCrowStance UDuckCrowBody::Roam() const
{
	using namespace DuckCrow;
	FCrowStance S;
	const float Breath = Wave(Clock * 1.7f);
	const float Walk = FMath::Clamp(Speed / 130.f, 0.f, 1.f);
	const float Run = Ease(260.f, 720.f, Speed);
	// He leans over his prey and looks up from under his brows, the wings never quite shut.
	S.Wings = .13f + .02f * Breath;
	S.Chest = FRotator(-17.f - 12.f * Run + 1.6f * Breath, 8.f * Wave(Gait) * Walk, FMath::Clamp(TurnRate * .045f, -12.f, 12.f));
	S.Hips = FVector(0., 0., -12. - 14. * Run + 1.5 * Breath + 7. * FMath::Abs(Wave(Gait)) * Walk);
	S.HipsTurn = FRotator(-5.f * Run, -6.f * Wave(Gait) * Walk, 0.f);
	S.Hand += FVector(-16. * Run + 9. * Wave(Gait) * Walk, 4., 6. * Run + 2. * Breath);
	S.Free = FVector(18. + 38. * Wave(Gait) * Walk, -58. - 4. * Run, -20. + 26. * Run + 2. * Breath);
	S.Cape = 7.f * Walk;
	// Crows never keep the head still: it jerks to one side, rests, and jerks back.
	const float Look = FMath::Frac(Clock * .23f) < .5f ? 1.f : -1.f;
	const float Since = FMath::Frac(Clock * .46f) / .46f;
	S.Head = FRotator(-3.f * Run, 11.f * Look * (2.f * Ease(0.f, .12f, Since) - 1.f) * (1.f - Walk), 9.f * Look * (2.f * Ease(.05f, .2f, Since) - 1.f) * (1.f - Walk));

	// A foot on the ground stays where it is, whichever way he goes.
	const FVector Way = Drift.GetSafeNormal2D();
	const double Reach = Stride * .25 / Size * Walk;
	auto Step = [&](FVector& Foot, float Phase)
	{
		const float U = FMath::Frac(Phase / (2.f * PI));
		const double Along = U < .5f ? 1. - 4. * U : -1. + 4. * (U - .5);
		Foot = FMath::Lerp(Foot, FVector(0., Foot.Y * .6, 0.), Walk) + Way * Along * Reach;
		if (U >= .5f) Foot.Z = FMath::Sin((U - .5f) * 2.f * PI) * (12. + 36. * Run) * Walk;
	};
	Step(S.FootL, Gait);
	Step(S.FootR, Gait + PI);
	return S;
}

FCrowStance UDuckCrowBody::StanceAt(ECrowPose Pose, float Time, float D) const
{
	using namespace DuckCrow;
	using FS = FCrowStance;
	D = FMath::Max(D, .01f);

	// The two-handed stance that cuts start and end in
	const FS Guard = With(FS(), [](FS& S)
	{
		S.Hand = FVector(40., 30., 6.); S.Blade = FVector(.45, -.25, .85); S.Edge = FVector(1., 0., -.4); S.Grip = 1.f;
		S.Hips = FVector(0., 0., -24.); S.FootL = FVector(34., -30., 0.); S.FootR = FVector(-34., 32., 0.);
	});
	switch (Pose)
	{
	case ECrowPose::CutRight:
	case ECrowPose::CutLeft:
	{
		const float W = Pose == ECrowPose::CutRight ? 1.f : -1.f;
		const FS Wind = With(Guard, [W](FS& S)
		{
			S.Hand = FVector(2., W > 0.f ? 74. : -22., 42.); S.Blade = FVector(-.62, .78 * W, .2); S.Edge = FVector(.78, .62 * W, 0.);
			S.Chest = FRotator(-8.f, 52.f * W, 6.f * W); S.HipsTurn = FRotator(0.f, 20.f * W, 0.f); S.Hips = FVector(-14., 0., -34.); S.Glow = .6f; S.Cape = 6.f;
		});
		const FS Coil = With(Wind, [W](FS& S) { S.Chest.Yaw += 10.f * W; S.Hips.Z -= 6.; S.Glow = 1.f; });
		const FS Hit = With(Guard, [W](FS& S)
		{
			S.Hand = FVector(74., 10., 26.); S.Blade = FVector(1., .05 * W, -.06); S.Edge = FVector(0., -W, 0.);
			S.Chest = FRotator(-16.f, 6.f * W, 0.f); S.Hips = FVector(18., 0., -32.); S.Glow = 1.f; S.Cape = 20.f;
			(W > 0.f ? S.FootR : S.FootL).X = 62.; (W > 0.f ? S.FootL : S.FootR).X = -30.;
		});
		const FS Past = With(Hit, [W](FS& S)
		{
			S.Hand = FVector(36., W > 0.f ? -40. : 82., 30.); S.Blade = FVector(-.1, -W, .05); S.Edge = FVector(-1., 0., 0.);
			S.Chest = FRotator(-14.f, -54.f * W, -6.f * W); S.HipsTurn = FRotator(0.f, -14.f * W, 0.f); S.Glow = .4f;
		});
		return Play(Time, {{0.f, Guard}, {D * .55f, Wind}, {D - .07f, Coil}, {D, Hit, 2.f}, {D + .07f, Past}, {D + .3f, Past}, {D + .65f, Guard}});
	}
	case ECrowPose::Chop:
	{
		const FS Wind = With(Guard, [](FS& S)
		{
			S.Hand = FVector(-4., 18., 138.); S.Blade = FVector(-.72, .05, .55); S.Edge = FVector(.55, 0., .72);
			S.Chest = FRotator(20.f, 8.f, 0.f); S.Hips = FVector(-10., 0., -8.); S.Glow = .8f; S.Jaw = .5f; S.Head.Pitch = -8.f; S.Wings = .45f; S.Lift = 10.f;
		});
		const FS High = With(Wind, [](FS& S) { S.Hand.Z += 6.; S.Chest.Pitch += 7.f; S.Blade = FVector(-.95, 0., .3); S.Glow = 1.f; });
		const FS Hit = With(Guard, [](FS& S)
		{
			S.Hand = FVector(80., 8., 6.); S.Blade = FVector(.9, 0., .43); S.Edge = FVector(.43, 0., -.9);
			S.Chest = FRotator(-44.f, 0.f, 0.f); S.Hips = FVector(14., 0., -52.); S.Glow = 1.f; S.Cape = 46.f;
			S.FootL = FVector(66., -32., 0.); S.FootR = FVector(-58., 34., 0.); S.Wings = .3f; S.Lift = -30.f;
		});
		const FS Sunk = With(Hit, [](FS& S) { S.Hips.Z -= 8.; S.Chest.Pitch -= 5.f; S.Glow = .2f; S.Cape = 4.f; S.Wings = 0.f; });
		return Play(Time, {{0.f, Guard}, {D * .6f, Wind}, {D - .1f, High}, {D, Hit, 2.4f}, {D + .15f, Sunk}, {D + .5f, Sunk}, {D + .95f, Guard}});
	}
	case ECrowPose::Thrust:
	{
		const FS Wind = With(Guard, [](FS& S)
		{
			S.Hand = FVector(-36., 56., 40.); S.Blade = FVector(.98, -.16, .02); S.Edge = FVector(0., 0., -1.); S.Grip = 0.f; S.Free = FVector(66., -40., 58.);
			S.Chest = FRotator(-12.f, 48.f, 0.f); S.HipsTurn = FRotator(0.f, 20.f, 0.f); S.Hips = FVector(-24., 0., -46.);
			S.FootL = FVector(58., -24., 0.); S.FootR = FVector(-66., 34., 0.); S.Glow = .7f;
		});
		const FS Coil = With(Wind, [](FS& S) { S.Hips += FVector(-10., 0., -8.); S.Hand.X -= 8.; S.Glow = 1.f; });
		const FS Go = With(Guard, [](FS& S)
		{
			S.Hand = FVector(92., 24., 52.); S.Blade = FVector(.86, 0., .5); S.Edge = FVector(.5, 0., -.86); S.Grip = 0.f; S.Free = FVector(-50., -60., 20.);
			S.Chest = FRotator(-38.f, -22.f, 0.f); S.Hips = FVector(24., 0., -40.); S.FootL = FVector(54., -22., 12.); S.FootR = FVector(-96., 24., 22.); S.Glow = 1.f; S.Cape = 30.f;
			S.Wings = .3f; S.Sweep = 50.f;
		});
		return Play(Time, {{0.f, Guard}, {D * .6f, Wind}, {D - .06f, Coil}, {D + .03f, Go, 2.f}, {D + .8f, Go}});
	}
	case ECrowPose::Throw:
	{
		const FS Wind = With(FS(), [](FS& S)
		{
			S.Free = FVector(34., 34., 74.); S.Chest = FRotator(-6.f, 46.f, 0.f); S.Hips = FVector(-8., 0., -28.); S.FootL = FVector(40., -28., 0.); S.FootR = FVector(-38., 30., 0.);
			S.Wings = .62f; S.Lift = -12.f; S.Glow = .7f;
		});
		const FS Flung = With(Wind, [](FS& S)
		{
			S.Free = FVector(56., -84., 84.); S.Chest = FRotator(-18.f, -40.f, 0.f); S.Hips = FVector(14., 0., -30.); S.Wings = .95f; S.Lift = 8.f; S.Glow = 1.f; S.Cape = 30.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .65f, Wind}, {D - .08f, Wind}, {D + .02f, Flung, 2.f}, {D + .35f, Flung}, {D + .7f, FS()}});
	}
	case ECrowPose::Hop:
	{
		// A slide with the body low and the cloak behind it
		FS S = Guard;
		const FVector Way = Drift.GetSafeNormal2D();
		S.Hips.Z = -46.;
		S.Chest = FRotator(-12.f - 20.f * float(Way.X), 0.f, 20.f * float(Way.Y));
		S.FootL = FVector(-30. * Way.X + 18., -34. - 34. * Way.Y, 4.);
		S.FootR = FVector(-52. * Way.X - 6., 34. - 34. * Way.Y, 10.);
		S.Cape = 20.f;
		return S;
	}
	case ECrowPose::Clap:
	{
		const FS Wide = With(FS(), [](FS& S)
		{
			S.Wings = 1.f; S.Lift = 20.f; S.Sweep = 42.f; S.Hips = FVector(-10., 0., -40.); S.Chest = FRotator(12.f, 0.f, 0.f); S.Free = FVector(-18., -84., 40.); S.Hand = FVector(-22., 86., 20.); S.Glow = .9f; S.Jaw = .8f;
		});
		const FS Shut = With(FS(), [](FS& S)
		{
			S.Wings = .95f; S.Lift = -6.f; S.Sweep = -74.f; S.Hips = FVector(12., 0., -34.); S.Chest = FRotator(-28.f, 0.f, 0.f); S.Free = FVector(50., -40., 30.); S.Hand = FVector(20., 66., -10.); S.Glow = 1.f; S.Cape = 40.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .65f, Wide}, {D - .08f, Wide}, {D + .02f, Shut, 2.f}, {D + .22f, Shut}, {D + .6f, FS()}});
	}
	case ECrowPose::Gather:
	{
		// Wraps himself up, and is a heap of crows
		const FS Wrap = With(FS(), [](FS& S)
		{
			S.Hips.Z = -64.; S.Chest = FRotator(-34.f, 0.f, 0.f); S.Hand = FVector(36., -10., 40.); S.Blade = FVector(.1, -.3, .95); S.Free = FVector(40., 14., 58.); S.Wings = .7f; S.Sweep = -88.f; S.Lift = -22.f; S.Glow = 1.f;
		});
		FS S = Play(Time, {{0.f, FS()}, {D, Wrap, 1.4f}});
		S.Turn.Yaw = 200.f * FMath::Pow(FMath::Clamp(Time / D, 0.f, 1.f), 3.f);
		return S;
	}
	case ECrowPose::Emerge:
	{
		const FS Low = With(Guard, [](FS& S) { S.Hips.Z = -84.; S.Chest = FRotator(-48.f, 30.f, 0.f); S.Hand = FVector(-10., 70., 30.); S.Blade = FVector(-.7, .7, .1); S.Wings = .7f; S.Sweep = -60.f; S.Lift = 50.f; S.Glow = 1.f; S.Jaw = 1.f; });
		const FS Up = With(Low, [](FS& S) { S.Hips.Z = -30.; S.Chest.Pitch = 0.f; S.Wings = 1.f; S.Sweep = 10.f; S.Lift = 20.f; });
		return Play(Time, {{0.f, Low}, {D, Up}});
	}
	case ECrowPose::Roar:
	{
		const FS Hunch = With(Guard, [](FS& S)
		{
			S.Hips.Z = -52.; S.Chest = FRotator(-38.f, 0.f, 0.f); S.Grip = 0.f; S.Hand = FVector(38., 30., 14.); S.Free = FVector(38., -30., 14.); S.Blade = FVector(.3, .5, .8); S.Glow = .4f; S.Head.Pitch = -20.f;
		});
		const FS Open = With(Guard, [this](FS& S)
		{
			S.Hips.Z = -6.; S.Chest = FRotator(18.f, 0.f, 0.f); S.Grip = 0.f; S.Hand = FVector(6., 108., 112.); S.Free = FVector(6., -108., 112.); S.Blade = FVector(.1, .55, .83);
			S.Wings = 1.f; S.Lift = 26.f + 5.f * Wave(Clock * 16.f); S.Jaw = 1.f; S.Head = FRotator(20.f, 0.f, 5.f * Wave(Clock * 31.f)); S.Glow = 1.f; S.Cape = 24.f;
		});
		return Play(Time, {{0.f, Roam()}, {D * .6f, Hunch}, {D, Open, 2.f}, {D + 30.f, Open}});
	}
	case ECrowPose::TakeOff:
	{
		const FS Low = With(FS(), [](FS& S) { S.Hips.Z = -72.; S.Chest = FRotator(-34.f, 0.f, 0.f); S.Wings = .9f; S.Lift = 48.f; S.Glow = .6f; S.FootL.X = 20.; });
		const FS Up = With(FS(), [](FS& S)
		{
			S.Hips.Z = 0.; S.Chest = FRotator(-4.f, 0.f, 0.f); S.Wings = 1.f; S.Lift = -42.f; S.FootL = FVector(-8., -18., 26.); S.FootR = FVector(-34., 18., 34.); S.Cape = 14.f; S.Jaw = 1.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .7f, Low}, {D + .06f, Up, 1.6f}, {D + .3f, Up}});
	}
	case ECrowPose::Fly:
		return With(FS(), [this](FS& S)
		{
			const float Beat = Wave(Clock * 11.f);
			S.Wings = 1.f; S.Lift = 8.f + 34.f * Beat; S.Chest = FRotator(-22.f, 0.f, 0.f); S.Hips.Z = -4. - 7. * Beat; S.FootL = FVector(-34., -16., 34.); S.FootR = FVector(-58., 16., 44.);
			S.Cape = 24.f; S.Hand = FVector(-6., 62., -14.); S.Turn.Pitch = -14.f;
		});
	case ECrowPose::Perch:
		return With(FS(), [this](FS& S)
		{
			S.Hips = FVector(-6., 0., -84. + 2. * Wave(Clock * 2.f)); S.Chest = FRotator(-40.f, 0.f, 0.f); S.Wings = .55f + .06f * Wave(Clock * 3.f); S.Lift = -6.f;
			S.FootL = FVector(18., -24., 0.); S.FootR = FVector(8., 24., 0.); S.Free = FVector(40., -26., -58.); S.Hand = FVector(0., 66., 20.); S.Blade = FVector(-.5, .5, .7);
			S.Head = FRotator(-14.f, 16.f * Wave(Clock * .9f), 14.f * Wave(Clock * 1.3f)); S.Glow = .5f;
		});
	case ECrowPose::Summon:
	{
		// High on his toes, the blade up, calling
		const FS Deep = With(FS(), [](FS& S) { S.Hips.Z = -60.; S.Chest = FRotator(-36.f, 0.f, 0.f); S.Wings = .8f; S.Lift = -50.f; S.Sweep = -40.f; S.Hand = FVector(40., 40., -10.); S.Blade = FVector(.6, .4, .5); S.Free = FVector(40., -40., -10.); });
		const FS Call = With(FS(), [this](FS& S)
		{
			const float Shake = Wave(Clock * 27.f);
			S.Hips.Z = -4.; S.Chest = FRotator(20.f, 0.f, 0.f); S.Wings = 1.f; S.Lift = 34.f + 6.f * Wave(Clock * 9.f); S.Hand = FVector(10., 74., 134.); S.Blade = FVector(.25, .2, 1.); S.Free = FVector(34., -96., 96.);
			S.Jaw = .8f + .2f * Shake; S.Head = FRotator(14.f, 6.f * Shake, 0.f); S.Glow = 1.f; S.Cape = 20.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .6f, Deep}, {D, Call, 2.f}, {D + 30.f, Call}});
	}
	case ECrowPose::Point:
	{
		// The blade rammed into the floor, one claw up at the cage. The light comes down into that claw.
		const FS Call = With(FS(), [](FS& S) { S.Hips.Z = -58.; S.Chest = FRotator(-30.f, -24.f, 0.f); S.Free = FVector(34., -10., -30.); S.Hand = FVector(30., 62., 20.); S.Blade = FVector(.1, .1, 1.); S.Edge = FVector(1., .2, 0.); S.Wings = .5f; S.Lift = -30.f; S.Glow = .5f; });
		const FS Hold = With(FS(), [this](FS& S)
		{
			const float Shake = Wave(Clock * 29.f);
			S.Hips = FVector(0., 0., -14.); S.FootL = FVector(30., -40., 0.); S.FootR = FVector(-34., 40., 0.); S.Chest = FRotator(12.f, 8.f, 4.f); S.Head = FRotator(-6.f, 0.f, 0.f);
			S.Free = FVector(2. + Shake, -34., 172. + 1.5 * Shake); S.Hand = FVector(30., 76., 18.); S.Blade = FVector(.05, .1, 1.); S.Edge = FVector(1., .2, 0.);
			S.Wings = .95f; S.Lift = 4.f + 4.f * Wave(Clock * 3.f); S.Jaw = .7f; S.Glow = 1.f; S.Cape = 22.f + 4.f * Shake;
		});
		return Play(Time, {{0.f, FS()}, {D * .4f, Call}, {D * .8f, Hold, 1.6f}, {D + 30.f, Hold}});
	}
	case ECrowPose::Sweep:
	{
		// Curls up, then flings arms and wings apart. At the end of his time he throws all of it shut in front of him.
		const FS Curl = With(FS(), [](FS& S) { S.Hips.Z = -66.; S.Chest = FRotator(-40.f, 0.f, 0.f); S.Free = FVector(44., 16., 20.); S.Hand = FVector(40., 2., 10.); S.Blade = FVector(.1, -.5, .9); S.Wings = .7f; S.Sweep = -70.f; S.Glow = .5f; });
		const FS Wide = With(FS(), [this](FS& S)
		{
			S.Hips.Z = -8.; S.Chest = FRotator(22.f, 0.f, 0.f); S.Free = FVector(-10., -116., 92.); S.Hand = FVector(-10., 116., 92.); S.Blade = FVector(-.2, .9, .5); S.Wings = 1.f; S.Lift = 24.f + 4.f * Wave(Clock * 7.f);
			S.Jaw = 1.f; S.Head.Pitch = 12.f; S.Glow = 1.f; S.Cape = 26.f; S.FootL = FVector(20., -38., 0.); S.FootR = FVector(-20., 38., 0.);
		});
		const FS Shut = With(Wide, [](FS& S) { S.Hips = FVector(14., 0., -40.); S.Chest = FRotator(-34.f, 0.f, 0.f); S.Free = FVector(84., -14., 50.); S.Hand = FVector(80., 16., 50.); S.Blade = FVector(.5, 0., .9); S.Sweep = -76.f; S.Lift = 0.f; S.Cape = 44.f; });
		return Play(Time, {{0.f, FS()}, {D * .25f, Curl}, {D * .5f, Wide, 1.8f}, {D - .12f, Wide}, {D, Shut, 2.f}, {D + .4f, Shut}, {D + .8f, FS()}});
	}
	case ECrowPose::Ascend:
	{
		// Springs up, then hangs under the sun he gathers, arms wide, the claws of his feet drawn up
		const FS Low = With(FS(), [](FS& S) { S.Hips.Z = -80.; S.Chest = FRotator(-38.f, 0.f, 0.f); S.Wings = 1.f; S.Lift = 50.f; S.Glow = .6f; S.Free = FVector(20., -60., -40.); });
		const FS Hang = With(FS(), [this](FS& S)
		{
			const float Beat = Wave(Clock * 5.f);
			S.Hips.Z = -2. - 6. * Beat; S.Chest = FRotator(14.f, 0.f, 0.f); S.Head.Pitch = -26.f; S.Wings = 1.f; S.Lift = 22.f + 22.f * Beat; S.Free = FVector(6., -104., 112.); S.Hand = FVector(6., 104., 104.); S.Blade = FVector(.1, .5, .85);
			S.FootL = FVector(-14., -14., 30.); S.FootR = FVector(-34., 14., 44.); S.Cape = 16.f + 6.f * Beat; S.Jaw = .8f; S.Glow = 1.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .75f, Low}, {D + .2f, Hang, 1.5f}, {D + 30.f, Hang}});
	}
	case ECrowPose::Toss:
	{
		// Takes the crown from his head and hurls it
		const FS Grab = With(FS(), [](FS& S) { S.Free = FVector(6., -12., 138.); S.Hips.Z = -40.; S.Chest = FRotator(8.f, -34.f, 0.f); S.FootL = FVector(-28., -30., 0.); S.FootR = FVector(26., 30., 0.); S.Glow = 1.f; S.Wings = .3f; });
		const FS Away = With(FS(), [](FS& S) { S.Free = FVector(84., -34., 124.); S.Hips = FVector(14., 0., -18.); S.Chest = FRotator(-12.f, 38.f, 0.f); S.Wings = .7f; S.Lift = 10.f; S.Jaw = 1.f; S.Head.Pitch = 18.f; S.Cape = 30.f; });
		return Play(Time, {{0.f, FS()}, {D * .6f, Grab}, {D - .07f, Grab}, {D + .03f, Away, 2.f}, {D + .5f, Away}, {D + .9f, FS()}});
	}
	case ECrowPose::Catch:
	{
		// Both arms up for it, then proud
		const FS Reach = With(FS(), [this](FS& S) { S.Free = FVector(30., -44., 142.); S.Hand = FVector(0., 92., 92.); S.Blade = FVector(-.1, .7, .7); S.Chest = FRotator(16.f, 0.f, 0.f); S.Head.Pitch = 30.f; S.Hips.Z = -4.; S.Wings = .6f; S.Lift = 20.f + 6.f * Wave(Clock * 15.f); S.Jaw = 1.f; });
		const FS Proud = With(FS(), [](FS& S) { S.Free = FVector(26., -92., 8.); S.Chest = FRotator(14.f, 0.f, 0.f); S.Head.Pitch = 8.f; S.Hips.Z = -2.; S.Wings = 1.f; S.Lift = 22.f; S.Glow = 1.f; S.Jaw = .7f; });
		return Play(Time, {{0.f, FS()}, {D * .5f, Reach}, {D, Reach}, {D + .15f, Proud, 1.6f}, {D + .55f, Proud}, {D + .9f, FS()}});
	}
	case ECrowPose::Drink:
	{
		// Head back, arms and wings wide open to the light. He rises on his toes as it fills him.
		const FS Bow = With(FS(), [](FS& S) { S.Hips.Z = -70.; S.Chest = FRotator(-36.f, 0.f, 0.f); S.Free = FVector(40., -24., -40.); S.Hand = FVector(30., 46., -10.); S.Blade = FVector(.2, .8, .5); });
		const FS Open = With(FS(), [this](FS& S)
		{
			const float Shake = Wave(Clock * 23.f);
			S.Hips.Z = 2. + 1.5 * Shake; S.Chest = FRotator(26.f + 1.5f * Shake, 0.f, 0.f); S.Head.Pitch = 24.f; S.Jaw = 1.f; S.Free = FVector(4., -112., 60.); S.Hand = FVector(4., 112., 60.); S.Blade = FVector(-.1, .9, .5);
			S.Wings = 1.f; S.Lift = 12.f + 3.f * Shake; S.Glow = 1.f; S.Cape = 12.f + 4.f * Shake;
		});
		return Play(Time, {{0.f, FS()}, {.45f, Bow}, {1.1f, Open}, {30.f, Open}});
	}
	case ECrowPose::Dive:
	{
		const FS Rear = With(FS(), [](FS& S)
		{
			S.Hips = FVector(-16., 0., -60.); S.Chest = FRotator(6.f, 20.f, 0.f); S.Wings = 1.f; S.Lift = 42.f; S.Hand = FVector(-30., 60., 60.); S.Blade = FVector(.9, 0., .35);
			S.FootL = FVector(16., -24., 0.); S.FootR = FVector(0., 24., 0.); S.Glow = .9f; S.Jaw = 1.f;
		});
		const FS Go = With(FS(), [](FS& S)
		{
			S.Turn.Pitch = -62.f; S.Move = FVector(20., 0., -6.); S.Chest = FRotator(-8.f, 0.f, 0.f); S.Wings = .85f; S.Lift = 4.f; S.Sweep = 46.f; S.Hand = FVector(44., 22., 108.); S.Blade = FVector(.1, 0., 1.);
			S.Edge = FVector(1., 0., 0.); S.Grip = 1.f; S.Hips.Z = 0.; S.FootL = FVector(-16., -14., 8.); S.FootR = FVector(-22., 14., 14.); S.Head.Pitch = 34.f; S.Glow = 1.f; S.Cape = 8.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .7f, Rear}, {D - .05f, Rear}, {D + .1f, Go, 1.5f}});
	}
	case ECrowPose::DiveLand:
	{
		const FS Skid = With(Guard, [](FS& S)
		{
			S.Hips = FVector(-22., 0., -72.); S.Chest = FRotator(-22.f, -24.f, 0.f); S.Hand = FVector(56., 34., -16.); S.Blade = FVector(.6, .7, .1); S.Grip = 0.f; S.Free = FVector(20., -76., -40.);
			S.Wings = .8f; S.Lift = 20.f; S.FootL = FVector(64., -38., 0.); S.FootR = FVector(-40., 38., 0.); S.Cape = 40.f;
		});
		const FS Down = With(Skid, [](FS& S) { S.Wings = .25f; S.Lift = -30.f; S.Chest = FRotator(-40.f, -10.f, 0.f); S.Cape = 0.f; S.Head.Pitch = -14.f; });
		return Play(Time, {{0.f, Skid}, {.25f, Skid}, {.6f, Down}});
	}
	case ECrowPose::Worn:
	case ECrowPose::Tumble:
	{
		// On one knee, both hands on the pole
		const FS Knee = With(Guard, [this](FS& S)
		{
			const float Pant = Wave(Clock * 5.f);
			S.Hips = FVector(-8., 0., -80. + 3. * Pant); S.Chest = FRotator(-32.f + 4.f * Pant, -6.f, 0.f); S.Hand = FVector(48., 34., 44.); S.Blade = FVector(-.1, .42, 1.); S.Edge = FVector(1., 0., 0.);
			S.FootL = FVector(44., -28., 0.); S.FootR = FVector(-62., 26., 0.); S.Head.Pitch = -26.f; S.Jaw = .4f + .3f * Pant; S.Glow = -.4f; S.Wings = .12f; S.Lift = -30.f;
		});
		if (Pose == ECrowPose::Worn) return Knee;
		// Falls out of a broken feather, rolls over once and lands on his knee
		const FS Ball = With(Knee, [](FS& S) { S.Turn.Pitch = -330.f; S.Move.Z = 70.; S.Wings = .7f; S.Lift = 30.f; S.Free = FVector(40., -90., 60.); S.Grip = 0.f; S.Jaw = 1.f; });
		const FS Flat = With(Ball, [](FS& S) { S.Turn.Pitch = -20.f; S.Move.Z = 0.; });
		return Play(Time, {{0.f, Ball}, {.5f, Flat}, {.75f, Knee}});
	}
	// ---- The blade and the murder
	case ECrowPose::Hurl:
	case ECrowPose::Snatch:
	{
		// Low and wide, both claws open, nothing in them
		const FS Empty = With(FS(), [this](FS& S)
		{
			const float Breath = Wave(Clock * 3.1f);
			S.Hips = FVector(4., 0., -44. + 2. * Breath); S.Chest = FRotator(-30.f, 0.f, 0.f); S.Hand = FVector(42., 72., -6. + 4. * Breath); S.Free = FVector(46., -70., -2. - 4. * Breath); S.Blade = FVector(.5, .3, .8);
			S.FootL = FVector(34., -40., 0.); S.FootR = FVector(-34., 42., 0.); S.Wings = .34f; S.Lift = -14.f; S.Glow = .6f; S.Jaw = .3f;
		});
		if (Pose == ECrowPose::Hurl)
		{
			// Turns his back half to his prey, the blade far behind him, and lets it go out of a full turn of the hips
			const FS Wind = With(FS(), [](FS& S)
			{
				S.Hand = FVector(-34., 84., 52.); S.Blade = FVector(-.72, .66, .22); S.Edge = FVector(.66, .72, 0.); S.Free = FVector(70., -6., 66.);
				S.Chest = FRotator(-4.f, 62.f, 8.f); S.HipsTurn = FRotator(0.f, 26.f, 0.f); S.Hips = FVector(-26., 0., -52.); S.FootL = FVector(62., -26., 0.); S.FootR = FVector(-62., 36., 0.); S.Glow = .8f; S.Wings = .55f; S.Lift = 14.f;
			});
			const FS Coil = With(Wind, [](FS& S) { S.Chest.Yaw += 16.f; S.Hips += FVector(-8., 0., -14.); S.Hand.Z -= 26.; S.Glow = 1.f; S.Lift = 26.f; });
			const FS Loose = With(Wind, [](FS& S)
			{
				S.Hand = FVector(94., -4., 66.); S.Blade = FVector(1., -.1, .1); S.Edge = FVector(0., -1., 0.); S.Free = FVector(-46., -70., 20.);
				S.Chest = FRotator(-26.f, -30.f, -6.f); S.HipsTurn = FRotator(0.f, -18.f, 0.f); S.Hips = FVector(30., 0., -40.); S.FootR = FVector(58., 30., 0.); S.FootL = FVector(-44., -32., 0.); S.Glow = 1.f; S.Jaw = 1.f; S.Cape = 40.f; S.Wings = .8f; S.Lift = -6.f;
			});
			const FS Past = With(Loose, [](FS& S) { S.Hand = FVector(44., -58., 40.); S.Chest.Yaw = -58.f; S.Cape = 24.f; });
			return Play(Time, {{0.f, FS()}, {D * .5f, Wind}, {D - .09f, Coil}, {D, Loose, 2.2f}, {D + .12f, Past}, {D + .35f, Past}, {D + .8f, Empty}});
		}
		const FS Reach = With(Empty, [this](FS& S)
		{
			S.Hand = FVector(74., 62., 112.); S.Chest = FRotator(6.f, -26.f, 0.f); S.Hips = FVector(6., 0., -30.); S.Free = FVector(-30., -76., 10.); S.Head.Pitch = 12.f; S.Wings = .7f; S.Lift = 12.f + 5.f * Wave(Clock * 17.f); S.Glow = 1.f; S.Jaw = .6f;
		});
		// It tears him round once before he holds it.
		const FS Torn = With(Guard, [](FS& S)
		{
			S.Hand = FVector(-26., 88., 74.); S.Blade = FVector(-.6, .8, .1); S.Edge = FVector(-.8, -.6, 0.); S.Grip = 0.f; S.Free = FVector(60., -64., 20.); S.Chest = FRotator(4.f, 66.f, 12.f); S.Hips = FVector(-24., 0., -50.);
			S.FootL = FVector(54., -40., 0.); S.FootR = FVector(-66., 30., 0.); S.Wings = .9f; S.Lift = 20.f; S.Glow = 1.f; S.Cape = 44.f; S.Jaw = 1.f; S.Turn.Yaw = 300.f;
		});
		const FS Held = With(Guard, [](FS& S) { S.Hips.Z = -66.; S.Chest = FRotator(-30.f, 10.f, 0.f); S.Turn.Yaw = 360.f; S.Glow = .5f; S.Wings = .3f; });
		return Play(Time, {{0.f, Empty}, {D * .45f, Reach}, {D, Reach}, {D + .26f, Torn}, {D + .48f, Held}});
	}
	case ECrowPose::Claw:
	{
		// The left claw high, then right through whoever stands there
		const FS Wind = With(FS(), [](FS& S)
		{
			S.Free = FVector(-16., -84., 124.); S.Hand = FVector(40., 54., -14.); S.Chest = FRotator(10.f, -48.f, -8.f); S.HipsTurn = FRotator(0.f, -14.f, 0.f); S.Hips = FVector(-14., 0., -30.); S.Wings = .6f; S.Lift = 18.f; S.Jaw = 1.f; S.Glow = .9f;
			S.FootL = FVector(-36., -34., 0.); S.FootR = FVector(34., 34., 0.);
		});
		const FS Rip = With(Wind, [](FS& S)
		{
			S.Free = FVector(84., 30., -10.); S.Chest = FRotator(-36.f, 44.f, 8.f); S.HipsTurn = FRotator(0.f, 12.f, 0.f); S.Hips = FVector(22., 0., -46.); S.FootL = FVector(62., -28., 0.); S.FootR = FVector(-34., 34., 0.); S.Cape = 34.f; S.Lift = -24.f; S.Glow = 1.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .6f, Wind}, {D - .07f, Wind}, {D + .02f, Rip, 2.f}, {D + .25f, Rip}, {D + .6f, FS()}});
	}
	case ECrowPose::Conduct:
		// The blade is his baton. One hand after the other draws its arc, the whole body goes with it.
		return With(FS(), [this](FS& S)
		{
			const float A = Clock * 6.2f, Sway = Wave(A * .5f);
			S.Hips = FVector(0., 10. * Sway, -14. + 5. * Wave(A)); S.Chest = FRotator(8.f + 5.f * Wave(A), 20.f * Sway, 7.f * Sway);
			S.Hand = FVector(44. + 26. * Wave(A), 86. + 22. * FMath::Cos(A), 92. + 40. * FMath::Cos(A)); S.Blade = FVector(.55 + .3 * Wave(A), .25 + .35 * FMath::Cos(A), .8); S.Edge = FVector(1., 0., -.4);
			S.Free = FVector(44. - 26. * Wave(A), -88. + 22. * FMath::Cos(A), 92. - 40. * FMath::Cos(A)); S.Head = FRotator(8.f, -10.f * Sway, 10.f * Wave(A));
			S.Wings = .85f; S.Lift = 16.f + 12.f * Wave(A * .5f + 1.f); S.Glow = .8f + .2f * Wave(A); S.Jaw = .45f + .3f * Wave(A * 2.f); S.Cape = 10.f + 6.f * Sway; S.FootL = FVector(20., -36., 0.); S.FootR = FVector(-20., 38., 0.);
		});
	case ECrowPose::Pull:
	{
		// Reaches out for the fence, and tears it to his chest
		const FS Grab = With(FS(), [this](FS& S)
		{
			S.Hand = FVector(70., 96., 60.); S.Free = FVector(70., -96., 60.); S.Blade = FVector(.2, .6, .8); S.Chest = FRotator(-24.f, 0.f, 0.f); S.Hips = FVector(20., 0., -26. + 2. * Wave(Clock * 30.f)); S.Wings = 1.f; S.Lift = 20.f; S.Sweep = -20.f; S.Glow = .9f; S.Jaw = .7f;
			S.FootL = FVector(44., -34., 0.); S.FootR = FVector(-30., 36., 0.);
		});
		const FS Tear = With(Grab, [](FS& S)
		{
			S.Hand = FVector(22., 34., 44.); S.Free = FVector(26., -26., 48.); S.Blade = FVector(-.2, .3, 1.); S.Chest = FRotator(22.f, 0.f, 0.f); S.Hips = FVector(-34., 0., -58.); S.Wings = .7f; S.Lift = -34.f; S.Sweep = 30.f; S.Glow = 1.f; S.Jaw = 1.f; S.Cape = 26.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .6f, Grab}, {D - .05f, Grab}, {D + .7f, Tear}, {D + 1.f, Tear}});
	}
	case ECrowPose::Vanish:
	{
		// Folds up, then stretches into the dark like a spear
		const FS Low = With(Guard, [](FS& S) { S.Hips.Z = -86.; S.Chest = FRotator(-44.f, 0.f, 0.f); S.Wings = 1.f; S.Lift = 46.f; S.Glow = .2f; S.Head.Pitch = -16.f; S.Jaw = .2f; });
		const FS Up = With(FS(), [](FS& S)
		{
			S.Hips.Z = 6.; S.Chest = FRotator(10.f, 0.f, 0.f); S.Head.Pitch = 30.f; S.Hand = FVector(18., 26., 146.); S.Blade = FVector(.05, 0., 1.); S.Free = FVector(18., -26., 140.); S.Wings = .8f; S.Lift = -66.f; S.Glow = 1.f; S.Jaw = 1.f;
			S.FootL = FVector(-20., -12., 30.); S.FootR = FVector(-34., 12., 40.); S.Cape = -6.f; S.Turn.Yaw = 200.f;
		});
		return Play(Time, {{0.f, Guard}, {D * .75f, Low}, {D - .05f, Low}, {D + .14f, Up, 1.6f}, {D + 1.f, Up}});
	}
	case ECrowPose::Stuck:
	{
		// The blade is deep in the floor in front of him. A tug, a breath, another tug.
		const float Beat = FMath::Frac(Clock * .95f), Tug = Ease(.0f, .16f, Beat) * (1.f - Ease(.3f, .5f, Beat));
		const FS Lean = With(Guard, [this](FS& S)
		{
			S.Hand = FVector(70., 10., 8.); S.Blade = FVector(.72, 0., -.72); S.Edge = FVector(-.7, 0., -.7); S.Chest = FRotator(-40.f + 3.f * Wave(Clock * 5.f), 0.f, 0.f); S.Hips = FVector(4., 0., -54.); S.FootL = FVector(54., -40., 0.); S.FootR = FVector(-36., 42., 0.);
			S.Head.Pitch = -10.f; S.Glow = -.3f; S.Jaw = .4f; S.Wings = .2f; S.Lift = -30.f;
		});
		const FS Heave = With(Lean, [this](FS& S) { S.Hand.Z += 14.; S.Chest = FRotator(-12.f, 7.f * Wave(Clock * 33.f), 0.f); S.Hips = FVector(-36., 0., -60.); S.Wings = .75f; S.Lift = 24.f; S.Jaw = 1.f; S.Glow = .3f; S.Cape = 14.f; });
		return Mix(Lean, Heave, Tug);
	}
	case ECrowPose::Sit:
	case ECrowPose::Rise:
	{
		// On his throne: chin on his claw, the blade beside him. His eyes are out until he hears somebody.
		const FS Bored = With(FS(), [this](FS& S)
		{
			const float Breath = Wave(Clock * 1.1f);
			S.Hips = FVector(-SeatBack / Size, 0., (SeatHeight + 26. - HipsPlace.Z * Size) / Size / Crouch); S.HipsTurn = FRotator(4.f, 0.f, 0.f);
			S.Chest = FRotator(-10.f + 1.5f * Breath, 5.f, -9.f); S.Head = FRotator(-20.f, -4.f, -10.f);
			S.Hand = FVector(44., 74., 38.); S.Blade = FVector(.04, .1, 1.); S.Edge = FVector(.3, 1., 0.); S.Free = FVector(38., -26., 74.);
			S.FootL = FVector(34., -38., 0.); S.FootR = FVector(12., 40., 0.); S.Glow = -.5f;
		});
		const FS Awake = With(Bored, [](FS& S)
		{
			S.Chest = FRotator(-22.f, 0.f, 0.f); S.Head = FRotator(4.f, 0.f, 7.f); S.Free = FVector(30., -84., -18.); S.Glow = 1.f; S.Wings = .22f; S.Lift = -10.f;
		});
		if (Pose == ECrowPose::Sit) return D < .02f ? Bored : Play(Time, {{0.f, Bored}, {D, Bored}, {D + .16f, Awake, 1.5f}, {D + 30.f, Awake}});
		const FS Lean = With(Awake, [](FS& S) { S.Hips += FVector(34., 0., 4.); S.Chest.Pitch = -50.f; S.Head.Pitch = 6.f; S.Hand = FVector(58., 62., 30.); });
		const FS Tall = With(FS(), [](FS& S)
		{
			S.Hips.Z = -4.; S.Chest = FRotator(4.f, 0.f, 0.f); S.Head = FRotator(-12.f, 0.f, 0.f); S.Hand = FVector(30., 84., 40.); S.Blade = FVector(.04, .12, 1.); S.Edge = FVector(.3, 1., 0.);
			S.Free = FVector(14., -86., -24.); S.Wings = .8f; S.Lift = 14.f; S.Glow = 1.f; S.Cape = 10.f;
		});
		return Play(Time, {{0.f, Awake}, {D * .45f, Lean}, {D, Tall}, {D + 30.f, Tall}});
	}
	case ECrowPose::Death:
	{
		const FS Hurt = With(FS(), [this](FS& S)
		{
			S.Chest = FRotator(28.f, 14.f, 8.f); S.Hips = FVector(-26., 0., -26.); S.Free = FVector(40., -14., 60.); S.Hand = FVector(0., 86., 50.); S.Blade = FVector(.3, .7, .6); S.Wings = .9f; S.Lift = 30.f * Wave(Clock * 21.f);
			S.Head.Pitch = 30.f; S.Jaw = 1.f; S.Glow = 1.f; S.FootL = FVector(20., -30., 0.); S.FootR = FVector(-60., 34., 0.);
		});
		const FS Knees = With(Hurt, [](FS& S)
		{
			S.Chest = FRotator(-12.f, 0.f, -6.f); S.Hips = FVector(0., 0., -92.); S.Free = FVector(20., -62., -36.); S.Hand = FVector(26., 64., -30.); S.Blade = FVector(.9, .4, -.2); S.Wings = .6f; S.Lift = -40.f;
			S.FootL = FVector(-58., -24., 8.); S.FootR = FVector(-66., 26., 8.); S.Head.Pitch = 14.f; S.Glow = 0.f;
		});
		const FS Fallen = With(Knees, [](FS& S) { S.Turn.Pitch = -78.f; S.Move = FVector(40., 0., -66.); S.Hips.Z = -20.; S.Chest.Pitch = -10.f; S.Wings = .95f; S.Lift = -6.f; S.Head.Pitch = -6.f; S.Jaw = .2f; S.Glow = -.6f; });
		// The ending takes it slower.
		return Play(Time * 2.1f / D, {{0.f, Hurt}, {.5f, Hurt}, {.95f, Knees}, {1.35f, Knees}, {1.75f, Fallen, 2.2f}, {3.f, Fallen}});
	}
	case ECrowPose::Juggle:
	{
		// Winds up like a hammer thrower, right round, and lets go of the scythe
		const FS Wind = With(Guard, [](FS& S)
		{
			S.Hand = FVector(-26., 66., 66.); S.Blade = FVector(-.85, .5, .25); S.Edge = FVector(.3, .2, 1.); S.Chest = FRotator(4.f, 62.f, 10.f); S.HipsTurn = FRotator(0.f, 24.f, 0.f);
			S.Hips = FVector(-18., 0., -52.); S.FootL = FVector(56., -30., 0.); S.FootR = FVector(-60., 36., 0.); S.Wings = .8f; S.Lift = 14.f; S.Sweep = 30.f; S.Glow = 1.f; S.Jaw = .4f;
		});
		const FS Coil = With(Wind, [](FS& S) { S.Chest.Yaw += 14.f; S.Hips += FVector(-8., 0., -8.); S.Hand.Z += 16.; });
		const FS Gone = With(Guard, [](FS& S)
		{
			S.Grip = 0.f; S.Hand = FVector(104., 6., 56.); S.Free = FVector(-44., -92., 30.); S.Chest = FRotator(-36.f, -48.f, 0.f); S.HipsTurn = FRotator(0.f, -18.f, 0.f);
			S.Hips = FVector(30., 0., -44.); S.FootR = FVector(70., 30., 0.); S.FootL = FVector(-66., -30., 0.); S.Wings = .95f; S.Lift = 12.f; S.Sweep = 46.f; S.Cape = 46.f; S.Jaw = 1.f; S.Glow = 1.f;
		});
		FS S = Play(Time, {{0.f, Guard}, {D * .55f, Wind}, {D * .8f, Coil}, {D + .02f, Gone, 2.f}, {D + .5f, Gone}});
		S.Turn.Yaw = D > .5f ? 360.f * Ease(D * .1f, D * .62f, Time) : 0.f;
		return S;
	}
	case ECrowPose::Seize:
	{
		// Empty claws wide open. What he catches drags him round and back on his heels.
		const FS Wait = With(FS(), [this](FS& S)
		{
			S.Hand = FVector(66., 74., 58. + 4. * Wave(Clock * 9.f)); S.Free = FVector(66., -74., 58. - 4. * Wave(Clock * 9.f)); S.Blade = FVector(.3, .3, .9); S.Hips = FVector(6., 0., -50.); S.Chest = FRotator(-30.f, 0.f, 0.f);
			S.FootL = FVector(40., -48., 0.); S.FootR = FVector(-30., 48., 0.); S.Wings = .75f; S.Lift = 16.f + 4.f * Wave(Clock * 8.f); S.Sweep = 18.f; S.Jaw = .7f; S.Glow = .8f;
		});
		const FS Got = With(Guard, [](FS& S)
		{
			S.Hand = FVector(-10., 60., 96.); S.Blade = FVector(-.55, .5, .7); S.Chest = FRotator(20.f, 60.f, 0.f); S.Hips = FVector(-36., 0., -46.); S.FootL = FVector(60., -34., 0.); S.FootR = FVector(-74., 36., 0.);
			S.Wings = 1.f; S.Lift = 30.f; S.Sweep = -24.f; S.Cape = 30.f; S.Jaw = 1.f; S.Glow = 1.f;
		});
		return Play(Time, {{0.f, Guard}, {FMath::Min(.22f, D * .5f), Wait}, {D - .02f, Wait}, {D + .07f, Got, .6f}, {D + .4f, Got}, {D + .8f, Guard}});
	}
	case ECrowPose::Cross:
	{
		// Low, wings spread like a second pair of blades; then the whole body goes round with the cut. The shade is his mirror image.
		const float W = Cast<ADuckCrowShade>(GetOwner()) ? -1.f : 1.f;
		const FS Wind = With(Guard, [W](FS& S)
		{
			S.Hand = FVector(-20., W > 0.f ? 78. : -34., 50.); S.Blade = FVector(-.75, .7 * W, .3); S.Edge = FVector(.7, .7 * W, 0.); S.Chest = FRotator(-14.f, 64.f * W, 12.f * W); S.HipsTurn = FRotator(0.f, 26.f * W, 0.f);
			S.Hips = FVector(-10., 0., -62.); S.FootL = FVector(W > 0.f ? 66. : -50., -40., 0.); S.FootR = FVector(W > 0.f ? -50. : 66., 40., 0.); S.Wings = .7f; S.Lift = 26.f; S.Sweep = -20.f; S.Glow = .9f; S.Jaw = .6f;
		});
		const FS Coil = With(Wind, [W](FS& S) { S.Chest.Yaw += 12.f * W; S.Hips.Z -= 8.; S.Lift = 40.f; S.Glow = 1.f; });
		const FS Hit = With(Guard, [W](FS& S)
		{
			S.Hand = FVector(84., 6., 20.); S.Blade = FVector(1., .1 * W, -.05); S.Edge = FVector(0., -W, 0.); S.Chest = FRotator(-24.f, 0.f, 0.f); S.Hips = FVector(20., 0., -52.); S.Wings = .45f; S.Lift = -4.f; S.Sweep = 50.f; S.Cape = 46.f; S.Glow = 1.f; S.Jaw = 1.f;
			S.FootL = FVector(W > 0.f ? -40. : 66., -34., 0.); S.FootR = FVector(W > 0.f ? 66. : -40., 34., 0.);
		});
		const FS Past = With(Hit, [W](FS& S) { S.Hand = FVector(34., W > 0.f ? -44. : 86., 34.); S.Blade = FVector(-.2, -W, .1); S.Edge = FVector(-1., 0., 0.); S.Chest = FRotator(-18.f, -58.f * W, 0.f); S.Glow = .4f; });
		FS S = Play(Time, {{0.f, Guard}, {D * .5f, Wind}, {D - .07f, Coil}, {D + .01f, Hit, 2.f}, {D + .09f, Past}, {D + .4f, Past}, {D + .7f, Guard}});
		S.Turn.Yaw = W * (40.f * Ease(0.f, D * .5f, Time) * (1.f - Ease(D - .07f, D + .03f, Time)) - 360.f * Ease(D + .05f, D + .34f, Time));
		return S;
	}
	case ECrowPose::Devour:
	{
		// Arms up, then he runs down into the floor like ink
		const FS High = With(FS(), [this](FS& S)
		{
			S.Hips.Z = -6.; S.Chest = FRotator(22.f, 0.f, 0.f); S.Hand = FVector(4., 92., 120.); S.Free = FVector(4., -92., 120.); S.Blade = FVector(-.2, .5, .8); S.Wings = 1.f; S.Lift = 44.f + 5.f * Wave(Clock * 19.f); S.Head.Pitch = 24.f; S.Jaw = 1.f; S.Glow = 1.f;
		});
		const FS Ink = With(FS(), [](FS& S)
		{
			S.Move = FVector(0., 0., -258.); S.Hips.Z = -84.; S.Chest = FRotator(-50.f, 0.f, 0.f); S.Hand = FVector(54., 110., -40.); S.Free = FVector(54., -110., -40.); S.Blade = FVector(.5, .9, 0.); S.Wings = 1.f; S.Lift = -18.f; S.Cape = 60.f; S.Glow = 1.f;
		});
		return Play(Time, {{0.f, FS()}, {D * .42f, High}, {D * .5f, High}, {D, Ink, 1.7f}});
	}
	default:
		return Roam();
	}
}

void UDuckCrowBody::Compose(FDuckBossKey& Key, uint8 InPose, float Time, float Duration) const
{
	using namespace DuckCrow;
	const ECrowPose Pose = ECrowPose(InPose);
	Apply(StanceAt(Pose, Time, Duration), Key);

	Key[Crown].Size = FVector(IsBare() ? .001 : GetPhase() == 3 ? 1.75 : GetPhase() == 4 ? 1.35 : 1.);

	// While the scythe flies, his hand is empty.
	if ((Pose == ECrowPose::Juggle && Time > Duration) || (Pose == ECrowPose::Seize && Time < Duration)) Key[BladeR].Size = FVector(.001);
	// It is on its way through the hall.
	if (Stage & Unarmed) Key[BladeR].Size = FVector(.001);

	// The light that the blade leaves behind
	FDuckJointPose& Arc = Key[Slash];
	const float After = Time - Duration;
	const bool bWide = Pose == ECrowPose::Cross;
	const bool bRight = bWide ? !Cast<ADuckCrowShade>(GetOwner()) : Pose != ECrowPose::CutLeft;
	const bool bCut = Pose == ECrowPose::CutRight || Pose == ECrowPose::CutLeft || Pose == ECrowPose::Hurl || bWide;
	Arc.Size = FVector(.001);
	if ((bCut || Pose == ECrowPose::Chop) && After > -.05f && After < .17f)
	{
		const float X = (After + .05f) / .22f;
		Arc.Size = FVector(3.7, 3.7, 1.f + 5.f * FMath::Sin(X * PI)) * (.86f + .14f * X) * (GetPhase() == 4 ? .94f + .16f * Fire : 1.f);
		if (bWide) Arc.Size *= FVector(1.65, 1.65, 1.2);
		if (bCut) Arc.Turn = FRotator(0.f, (bRight ? 1.f : -1.f) * FMath::Lerp(75.f, -62.f, Ease(0.f, .6f, X)), 0.f);
		else Arc.Turn = (FQuat(FVector::RightVector, FMath::DegreesToRadians(FMath::Lerp(-95.f, -8.f, Ease(0.f, .5f, X)))) * FQuat(FVector::ForwardVector, UE_HALF_PI)).Rotator();
	}
}

void UDuckCrowBody::Apply(const FCrowStance& S, FDuckBossKey& Key) const
{
	using namespace DuckCrow;
	Key.Glow = Shine = S.Glow;
	Key.Root.Turn = S.Turn;
	Key.Root.Size = FVector(Size);
	// He turns around his middle, not around his feet.
	const FVector Middle(0., 0., 100.);
	Key.Root.Move = (S.Move + Middle - S.Turn.RotateVector(Middle)) * Size;
	const FVector Low(S.Hips.X, S.Hips.Y, S.Hips.Z * Crouch);
	Key[Hips].Move = Low;
	Key[Hips].Turn = S.HipsTurn;
	Key[Chest].Turn = S.Chest;
	// His eyes stay on his prey, however the chest turns.
	Key[Head].Turn = FRotator(-.72f * (S.Chest.Pitch + S.HipsTurn.Pitch) + S.Head.Pitch, -.82f * (S.Chest.Yaw + S.HipsTurn.Yaw) + S.Head.Yaw, -.6f * S.Chest.Roll + S.Head.Roll);
	Key[Jaw].Turn.Pitch = -4.f - 26.f * S.Jaw;

	const FQuat Blade = FRotationMatrix::MakeFromZX(S.Blade, S.Edge).ToQuat();
	const FQuat Claw = FRotationMatrix::MakeFromZX(FVector(.3, 0., 1.), FVector(.9, .4, 0.)).ToQuat();
	auto Arm = [&Key](int32 First, double Way, const FVector& Goal, const FQuat& Hand)
	{
		FQuat A, B;
		Bend(Side(Shoulder, Way), Goal, Upper, Lower, FVector(-.55, .75 * Way, -.55), -1., A, B);
		Key[First].Turn = A.Rotator();
		Key[First + 1].Turn = (A.Inverse() * B).Rotator();
		Key[First + 2].Turn = (B.Inverse() * Hand).Rotator();
	};
	Arm(ArmR, 1., S.Hand, Blade);
	Arm(ArmL, -1., FMath::Lerp(S.Free, S.Hand + S.Blade.GetSafeNormal() * 24., S.Grip), FQuat::Slerp(Claw, Blade, S.Grip));

	const FTransform Pelvis(S.HipsTurn, HipsPlace + Low);
	auto Leg = [&](int32 First, double Way, const FVector& Foot)
	{
		FQuat A, B;
		Bend(Side(HipSocket, Way), Pelvis.InverseTransformPosition(Foot + FVector(0., 0., Ankle)), Thigh, Shin, FVector(1., .12 * Way, 0.), 1., A, B);
		Key[First].Turn = A.Rotator();
		Key[First + 1].Turn = (A.Inverse() * B).Rotator();
		// Flat on the ground, toes down in the air
		const FQuat Flat = S.HipsTurn.Quaternion().Inverse() * FRotator(-FMath::Min(40.f, float(Foot.Z) * .9f), 7.f * float(Way), 0.f).Quaternion();
		Key[First + 2].Turn = (B.Inverse() * Flat).Rotator();
	};
	Leg(ThighR, 1., S.FootR);
	Leg(ThighL, -1., S.FootL);

	// The cloak streams away from where he goes.
	const float Back = FMath::Clamp(float(Drift.X) * .032f, -14.f, 46.f) + S.Cape;
	const float Aside = FMath::Clamp(float(Drift.Y) * .03f, -34.f, 34.f);
	const float Flap = 1.5f + FMath::Min(4.5f, Speed * .006f);
	for (int32 I = 0; I < 5; ++I)
	{
		const float Ripple = Clock * 6.5f + I * 1.3f;
		Key[Cape + 2 * I].Turn = FRotator(-Back - Flap * Wave(Ripple) - .55f * FMath::Min(0.f, S.Chest.Pitch), 0.f, Aside);
		Key[Cape + 2 * I + 1].Turn = FRotator(-Back * .35f - 1.6f * Flap * Wave(Ripple - 1.1f), 0.f, Aside * .3f);
	}

	// Wings. Angles are measured from straight down, outward.
	const float Open = FMath::Clamp(S.Wings, 0.f, 1.f);
	auto Wing = [&](int32 First, double Way)
	{
		const float Inner = FMath::Lerp(17.f, 112.f + S.Lift, Open), Outer = FMath::Lerp(172.f, 94.f + S.Lift * 1.35f, Open);
		auto Out = [Way](float Degrees) { return FQuat(FVector::ForwardVector, FMath::DegreesToRadians(-Degrees * Way)); };
		const FQuat Yaw(FVector::UpVector, FMath::DegreesToRadians(S.Sweep * Open * Way));
		Key[First].Turn = (Yaw * Out(Inner)).Rotator();
		Key[First + 1].Turn = Out(Outer - Inner).Rotator();
		for (int32 K = 0; K < 3; ++K) Key[First + 2 + K].Turn = Out(FMath::Lerp(9.f + 4.f * K, 14.f + 13.f * K + S.Lift * .5f, Open) - Inner).Rotator();
		for (int32 K = 0; K < 4; ++K) Key[First + 5 + K].Turn = Out(FMath::Lerp(22.f - 5.f * K, 46.f + 17.f * K + S.Lift * (.7f + .2f * K), Open) - Outer).Rotator();
	};
	Wing(WingR, 1.);
	Wing(WingL, -1.);
}
