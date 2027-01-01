#include "Boss/DuckEclipseVeil.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

/** The looks of the Veil: her joints, and how every pose bends them. Meshes come from Tools/blender/build_veil.py. */
namespace DuckVeil
{
	constexpr int32 Panels = 8, Quills = 5, Ribbons = 2, Links = 4;
	struct FPart
	{
		enum : int32
		{
			Waist, Chest, Dial, NeckLow, NeckMid, NeckTop, Head, Jaw,
			ArmR, ForeR, HandR, QuillR,
			ArmL = QuillR + Quills, ForeL, HandL, QuillL,
			Gown = QuillL + Quills,			// Two parts for each panel
			Ribbon = Gown + 2 * Panels,
			FootR = Ribbon + Ribbons * Links, FootL,
			Sun, Moon,
			Total
		};
	};
	constexpr double Size = .88, HeadSize = 1.55;
	constexpr float LampPower = 4500.f;
	constexpr float ArmLength = 50.f, ForeLength = 48.f;
	const FVector WaistPlace(0., 0., 218.), WingRoot(0., 40., 52.);

	float PanelAngle(int32 Panel) { return 360.f / Panels * (Panel + .5f); }
	FVector OnSide(const FVector& V, double Side) { return FVector(V.X, V.Y * Side, V.Z); }
	FRotator Between(const FRotator& A, const FRotator& B, float T) { return A + (B - A) * T; }

	/** A limb of two parts that hang along -Z reaches for a place in the space of the chest. The elbow moves toward the pole. */
	void ReachFor(const FVector& From, const FVector& Goal, const FVector& Pole, FQuat& First, FQuat& Second)
	{
		const FVector Way = Goal - From;
		const double Length = FMath::Clamp(Way.Size(), 14., ArmLength + ForeLength - .5);
		const FVector Dir = Way.GetSafeNormal(UE_SMALL_NUMBER, FVector::DownVector);
		const double Cos = FMath::Clamp((ArmLength * ArmLength + Length * Length - ForeLength * ForeLength) / (2. * ArmLength * Length), -1., 1.);
		const FVector Out = (Pole - Dir * FVector::DotProduct(Pole, Dir)).GetSafeNormal();
		const FVector Elbow = Dir * ArmLength * Cos + Out * ArmLength * FMath::Sqrt(1. - Cos * Cos);
		First = FRotationMatrix::MakeFromZX(-Elbow, -Out).ToQuat();
		Second = FRotationMatrix::MakeFromZX(-(Dir * Length - Elbow), -Out).ToQuat();
	}

	FVeilStance Blend(const FVeilStance& A, const FVeilStance& B, float T)
	{
		FVeilStance S;
		for (FVector FVeilStance::* Value : {&FVeilStance::HandR, &FVeilStance::HandL, &FVeilStance::Waist, &FVeilStance::Sun, &FVeilStance::Moon, &FVeilStance::Move})
			S.*Value = FMath::Lerp(A.*Value, B.*Value, double(T));
		for (FRotator FVeilStance::* Value : {&FVeilStance::WaistTurn, &FVeilStance::Chest, &FVeilStance::Head, &FVeilStance::Turn}) S.*Value = Between(A.*Value, B.*Value, T);
		for (float FVeilStance::* Value : {&FVeilStance::Wing, &FVeilStance::Stretch, &FVeilStance::Bow, &FVeilStance::Bill, &FVeilStance::Flare, &FVeilStance::SunSize, &FVeilStance::MoonSize,
			&FVeilStance::SunGlow, &FVeilStance::MoonGlow, &FVeilStance::Free, &FVeilStance::Dial, &FVeilStance::DialTurn, &FVeilStance::Paddle})
			S.*Value = FMath::Lerp(A.*Value, B.*Value, T);
		return S;
	}

	/** One moment of an attack. Snap above 1 starts slowly and arrives fast, 0 eases in and out. */
	struct FMoment { float At; FVeilStance Stance; float Snap = 0.f; };

	FVeilStance Perform(float Time, std::initializer_list<FMoment> Moments)
	{
		const FMoment* Last = Moments.begin();
		for (const FMoment& Next : Moments)
		{
			if (Time < Next.At)
			{
				const float X = FMath::Clamp((Time - Last->At) / FMath::Max(.001f, Next.At - Last->At), 0.f, 1.f);
				return Blend(Last->Stance, Next.Stance, Next.Snap > 0.f ? FMath::Pow(X, Next.Snap) : X * X * (3.f - 2.f * X));
			}
			Last = &Next;
		}
		return Last->Stance;
	}

	template <typename F> FVeilStance Altered(FVeilStance S, F Change) { Change(S); return S; }
}

using FVeilPart = DuckVeil::FPart;

void UDuckVeilBody::Describe(TArray<FDuckJoint>& Out) const
{
	auto Add = [&Out](const TCHAR* Name, int32 Parent, const FString& Mesh, const FVector& Pivot, FRotator Rest = FRotator::ZeroRotator, FVector Scale = FVector::OneVector, float Whip = 0.f)
	{
		FDuckJoint Joint;
		Joint.Name = Name;
		Joint.Parent = Parent;
		Joint.Mesh = TEXT("SM_Veil_") + Mesh;
		Joint.Pivot = Pivot;
		Joint.Rest = Rest;
		Joint.Scale = Scale;
		Joint.Whip = Whip;
		return Out.Add(Joint);
	};
	auto Cloth = [](const TCHAR* Part, bool bDay) { return FString(Part) + (bDay ? TEXT("Day") : TEXT("Night")); };
	const FVector Big(DuckVeil::HeadSize);
	Add(TEXT("Waist"), INDEX_NONE, TEXT("Waist"), DuckVeil::WaistPlace);
	Add(TEXT("Chest"), FVeilPart::Waist, TEXT("Chest"), FVector(0., 0., 34.));
	Add(TEXT("Dial"), FVeilPart::Chest, TEXT("Dial"), FVector(-38., 0., 78.), FRotator(6.f, 0.f, 0.f), FVector::OneVector, .10f);
	Add(TEXT("NeckLow"), FVeilPart::Chest, TEXT("NeckLow"), FVector(-2., 0., 64.));
	Add(TEXT("NeckMid"), FVeilPart::NeckLow, TEXT("NeckMid"), FVector(0., 0., 44.));
	Add(TEXT("NeckTop"), FVeilPart::NeckMid, TEXT("NeckTop"), FVector(0., 0., 42.));
	Add(TEXT("Head"), FVeilPart::NeckTop, TEXT("Head"), FVector(0., 0., 40.), FRotator::ZeroRotator, Big);
	Add(TEXT("Jaw"), FVeilPart::Head, TEXT("Jaw"), FVector(22., 0., -3.) * DuckVeil::HeadSize, FRotator::ZeroRotator, Big);
	for (const bool bDay : {true, false})
	{
		const double Side = bDay ? 1. : -1.;
		const int32 Arm = Add(TEXT("Arm"), FVeilPart::Chest, Cloth(TEXT("ArmUpper"), bDay), DuckVeil::OnSide(DuckVeil::WingRoot, Side));
		const int32 Fore = Add(TEXT("Fore"), Arm, Cloth(TEXT("ArmLower"), bDay), FVector(0., 0., -DuckVeil::ArmLength));
		Add(TEXT("Hand"), Fore, TEXT("Hand"), FVector(0., 0., -DuckVeil::ForeLength), FRotator::ZeroRotator, FVector(1.1, 1.1 * Side, 1.1));
		for (int32 K = 0; K < DuckVeil::Quills; ++K)
			Add(TEXT("Quill"), K < 2 ? Arm : Fore, Cloth(TEXT("Plume"), bDay), FVector(-5., 0., K < 2 ? -14. - 22. * K : -2. - 16. * (K - 2)), FRotator::ZeroRotator, FVector(1., 1., .74 + .11 * K), .05f + .012f * K);
	}
	for (int32 K = 0; K < DuckVeil::Panels; ++K)
	{
		const float Angle = DuckVeil::PanelAngle(K);
		const FVector Way = FRotator(0., Angle, 0.).Vector();
		const bool bDay = Way.Y > 0.;
		const int32 Up = Add(TEXT("Gown"), FVeilPart::Waist, Cloth(TEXT("GownUp"), bDay), FVector(27. * Way.X, 28. * Way.Y, -4.), FRotator(0.f, Angle, 0.f), FVector::OneVector, .06f);
		// The train is longer than the front.
		Add(TEXT("Hem"), Up, Cloth(TEXT("GownLow"), bDay), FVector(0., 0., -80.), FRotator::ZeroRotator, FVector(1., 1., Way.X > 0. ? 1. : 1.25), .12f);
	}
	for (const bool bDay : {true, false}) for (int32 K = 0; K < DuckVeil::Links; ++K)
		Add(TEXT("Ribbon"), K ? Out.Num() - 1 : int32(FVeilPart::Waist), Cloth(K == DuckVeil::Links - 1 ? TEXT("RibbonEnd") : TEXT("Ribbon"), bDay),
			K ? FVector(0., 0., -52.) : FVector(-26., bDay ? 12. : -12., 2.), FRotator::ZeroRotator, FVector(1., 2.1, 1.), .08f + .05f * K);
	for (const double Side : {1., -1.}) Add(TEXT("Foot"), INDEX_NONE, TEXT("Foot"), FVector(-4., 12. * Side, 52.));
	Add(TEXT("Sun"), INDEX_NONE, TEXT("Sun"), FVector::ZeroVector);
	Add(TEXT("Moon"), INDEX_NONE, TEXT("Moon"), FVector::ZeroVector);
	check(Out.Num() == FVeilPart::Total);
}

void UDuckVeilBody::BeginPlay()
{
	Super::BeginPlay();
	for (const bool bSun : {true, false})
	{
		UStaticMeshComponent* Orb = GetPart(bSun ? FVeilPart::Sun : FVeilPart::Moon);
		for (int32 Slot = 0; Orb && Slot < Orb->GetNumMaterials(); ++Slot)
		{
			auto* Skin = Cast<UMaterialInstanceDynamic>(Orb->GetMaterial(Slot));
			float Light = 0.f;
			if (Skin && Skin->GetScalarParameterValue(TEXT("EmissiveIntensity"), Light) && Light > 0.f) Lights.Add({Skin, Light, bSun});
		}
		// Each throws its own colour on the floor and on her gown.
		if (!Orb) continue;
		auto* Lamp = NewObject<UPointLightComponent>(GetOwner());
		Lamp->SetupAttachment(Orb);
		Lamp->SetCastShadows(false);
		Lamp->SetLightColor(bSun ? FLinearColor(1.f, .58f, .14f) : FLinearColor(.34f, .14f, 1.f));
		Lamp->SetAttenuationRadius(900.f);
		Lamp->SetIntensity(0.f);
		Lamp->RegisterComponent();
		(bSun ? SunLamp : MoonLamp) = Lamp;
	}
}

void UDuckVeilBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	// The one that is about to strike blazes, the other goes out.
	for (const FLight& Light : Lights) if (Light.Skin.IsValid())
		Light.Skin->SetScalarParameterValue(TEXT("EmissiveIntensity"), Light.Full * FMath::Max(.05f, .55f + (Light.bSun ? 1.5f * SunShine : .7f * MoonShine)));
	if (SunLamp) SunLamp->SetIntensity(DuckVeil::LampPower * FMath::Max(0.f, .5f + SunShine));
	if (MoonLamp) MoonLamp->SetIntensity(1.6f * DuckVeil::LampPower * FMath::Max(0.f, .5f + MoonShine));
}

FVector UDuckVeilBody::GetOrb(bool bSun) const { return GetJoint(bSun ? FVeilPart::Sun : FVeilPart::Moon).GetLocation(); }

FVector UDuckVeilBody::OrbitPoint(float Trip, bool bSun)
{
	// One loop in two beats. Both paths meet on the far side of the target.
	const double Side = bSun ? 1. : -1.;
	return FVector(170. + 1980. * (1. - FMath::Abs(1.f - Trip)), Side * 270. * FMath::Sin(PI * Trip), 112.);
}

float UDuckVeilBody::BlendInto(uint8 Pose) const
{
	switch (EVeilPose(Pose))
	{
	case EVeilPose::Glide: case EVeilPose::Worn: return .4f;
	default: return .18f;
	}
}

/** Floats. Nothing above the hem hurries, whatever the feet do. */
FVeilStance UDuckVeilBody::Glide() const
{
	FVeilStance S;
	const float Breath = Wave(Clock * 1.25f);
	const float Ahead = FMath::Clamp(float(Drift.X) / 700.f, -1.f, 1.f), Aside = FMath::Clamp(float(Drift.Y) / 700.f, -1.f, 1.f);
	S.Move.Z = 7. * Breath;
	S.Turn = FRotator(-9.f * Ahead, 0.f, 8.f * Aside);
	S.WaistTurn = FRotator(0.f, 4.f * Wave(Clock * .7f), 0.f);
	S.Chest = FRotator(4.f + 1.5f * Breath - 6.f * Ahead, -3.f * Wave(Clock * .7f) + FMath::Clamp(TurnRate * .05f, -14.f, 14.f), 0.f);
	S.Bow = 10.f * Ahead + 2.f * Wave(Clock * 1.25f - .8f);
	S.Head = FRotator(-6.f + 2.f * Wave(Clock * .9f), 7.f * Wave(Clock * .43f) + FMath::Clamp(TurnRate * .09f, -24.f, 24.f), 6.f * Wave(Clock * .31f));
	// The sleeves float behind her when she goes fast.
	S.HandR += FVector(-30. * Ahead + 4. * Wave(Clock * 1.25f + .6f), 10. * FMath::Abs(Ahead), 5. * Breath + 10. * FMath::Abs(Ahead));
	S.HandL += FVector(-30. * Ahead + 4. * Wave(Clock * 1.25f), -10. * FMath::Abs(Ahead), 5. * Wave(Clock * 1.25f - .5f) + 10. * FMath::Abs(Ahead));
	S.Wing = .12f + .18f * FMath::Abs(Ahead);
	return S;
}

FVeilStance UDuckVeilBody::StanceAt(EVeilPose Pose, float Time, float D) const
{
	using FS = FVeilStance;
	using namespace DuckVeil;
	D = FMath::Max(D, .01f);
	const FS Calm = Glide();

	switch (Pose)
	{
	case EVeilPose::SunHigh:
	{
		// Gathers the sun at her heart, lifts it over her head and throws the light down
		const FS Cup = Altered(Calm, [](FS& S)
		{
			S.HandR = FVector(58., 22., 6.); S.HandL = FVector(58., -22., 6.); S.Sun = FVector(92., 0., 262.); S.SunSize = .8f; S.SunGlow = .3f; S.Free = 0.f; S.Bow = 26.f; S.Head.Pitch = -26.f; S.Chest.Pitch = -12.f;
			S.Moon = FVector(-70., -70., 190.); S.MoonSize = .55f; S.MoonGlow = -.4f; S.Move.Z -= 14.;
		});
		const FS High = Altered(Cup, [this](FS& S)
		{
			S.HandR = FVector(16., 66., 128.); S.HandL = FVector(16., -66., 128.); S.Sun = FVector(20., 0., 560. + 5. * Wave(Clock * 3.f)); S.SunSize = 2.9f; S.SunGlow = .9f; S.Stretch = .75f; S.Bow = -6.f; S.Head = FRotator(34.f, 0.f, 0.f);
			S.Chest.Pitch = 12.f; S.Wing = .8f; S.Flare = 14.f; S.Move.Z = 46.; S.Dial = 1.25f; S.DialTurn = 90.f;
		});
		const FS Blaze = Altered(High, [](FS& S) { S.SunSize = 3.5f; S.SunGlow = 1.6f; S.Move.Z += 10.; S.Chest.Pitch += 5.f; });
		const FS Down = Altered(High, [](FS& S)
		{
			S.HandR = FVector(52., 74., -36.); S.HandL = FVector(52., -74., -36.); S.Sun = FVector(150., 0., 120.); S.SunSize = 4.2f; S.SunGlow = 2.4f; S.Stretch = .3f; S.Bow = 44.f; S.Head = FRotator(-18.f, 0.f, 0.f); S.Bill = 1.f;
			S.Chest.Pitch = -26.f; S.Wing = .9f; S.Flare = 30.f; S.Move.Z = -12.; S.DialTurn = 180.f;
		});
		const FS Still = Altered(Down, [](FS& S) { S.SunSize = 1.4f; S.SunGlow = 0.f; S.Bill = 0.f; S.Flare = 4.f; });
		return Perform(Time, {{0.f, Calm}, {D * .28f, Cup}, {D * .68f, High}, {D - .12f, Blaze}, {D, Down, 2.2f}, {D + .28f, Still}, {D + .75f, Calm}});
	}
	case EVeilPose::MoonLow:
	{
		// Bows over the moon, hides it with both wings and tears them open
		const FS Fold = Altered(Calm, [](FS& S)
		{
			S.HandR = FVector(66., 30., -30.); S.HandL = FVector(66., -30., -30.); S.Moon = FVector(96., 0., 178.); S.MoonSize = 1.f; S.MoonGlow = .3f; S.Free = 0.f; S.Bow = 52.f; S.Head.Pitch = -48.f; S.Chest.Pitch = -30.f;
			S.Sun = FVector(-70., 70., 190.); S.SunSize = .55f; S.SunGlow = -.5f; S.Wing = .5f; S.Move.Z = -12.;
		});
		const FS Low = Altered(Fold, [this](FS& S)
		{
			S.HandR = FVector(88., 44., -46.); S.HandL = FVector(88., -44., -46.); S.Moon = FVector(150., 0., 112. + 4. * Wave(Clock * 3.f)); S.MoonSize = 2.3f; S.MoonGlow = .9f; S.Bow = 74.f; S.Head.Pitch = -54.f; S.Chest.Pitch = -46.f; S.Wing = .62f;
			S.Move.Z = -34.; S.Flare = 20.f; S.Dial = .8f; S.DialTurn = -90.f;
		});
		const FS Swell = Altered(Low, [](FS& S) { S.MoonSize = 2.8f; S.MoonGlow = 1.6f; S.Move.Z -= 6.; });
		const FS Open = Altered(Low, [](FS& S)
		{
			S.HandR = FVector(-10., 92., 92.); S.HandL = FVector(-10., -92., 92.); S.Moon = FVector(40., 0., 420.); S.MoonSize = 4.f; S.MoonGlow = 2.4f; S.Stretch = .9f; S.Bow = -8.f; S.Head = FRotator(24.f, 0.f, 0.f); S.Bill = 1.f; S.Chest.Pitch = 18.f;
			S.Wing = 1.f; S.Flare = 34.f; S.Move.Z = 34.; S.Dial = 1.3f; S.DialTurn = -180.f;
		});
		const FS Still = Altered(Open, [](FS& S) { S.MoonSize = 1.4f; S.MoonGlow = 0.f; S.Bill = 0.f; S.Flare = 6.f; S.Move.Z = 16.; });
		return Perform(Time, {{0.f, Calm}, {D * .28f, Fold}, {D * .68f, Low}, {D - .12f, Swell}, {D, Open, 2.2f}, {D + .28f, Still}, {D + .75f, Calm}});
	}
	case EVeilPose::SunSweep:
	case EVeilPose::MoonSweep:
	{
		// The orb swings around her on a long arm, the sun from her right over head height, the moon from her left along the ground.
		const bool bSun = Pose == EVeilPose::SunSweep;
		const double W = bSun ? 1. : -1.;
		auto Hand = [bSun](FS& S, const FVector& Place) { (bSun ? S.HandR : S.HandL) = Place; };
		auto Other = [bSun](FS& S, const FVector& Place) { (bSun ? S.HandL : S.HandR) = Place; };
		auto Orb = [bSun](FS& S, const FVector& Place, float OrbSize, float Light)
		{
			(bSun ? S.Sun : S.Moon) = Place; (bSun ? S.SunSize : S.MoonSize) = OrbSize; (bSun ? S.SunGlow : S.MoonGlow) = Light;
			(bSun ? S.MoonSize : S.SunSize) = .6f; (bSun ? S.MoonGlow : S.SunGlow) = -.4f;
		};
		auto Arc = [=](float Degrees, double Far, double High) { const double A = FMath::DegreesToRadians(double(Degrees)); return FVector(FMath::Cos(A) * Far, FMath::Sin(A) * Far * W, High); };
		const FS Wind = Altered(Calm, [&](FS& S)
		{
			S.Free = 0.f; Hand(S, FVector(-46., 82. * W, bSun ? 84. : 0.)); Other(S, FVector(64., -24. * W, 20.)); Orb(S, Arc(125.f, 210., bSun ? 400. : 130.), 1.7f, .7f);
			S.Chest = FRotator(bSun ? 8.f : -14.f, 50.f * W, bSun ? 0.f : 10.f * W); S.WaistTurn.Yaw = 24.f * W; S.Wing = .5f; S.Stretch = bSun ? .4f : 0.f; S.Bow = bSun ? 0.f : 30.f; S.Flare = 6.f; S.Move.Z = bSun ? 18. : -16.;
		});
		const FS Coil = Altered(Wind, [&](FS& S) { S.Chest.Yaw += 10.f * W; Orb(S, Arc(140.f, 230., bSun ? 420. : 110.), 2.f, 1.3f); });
		const FS Mid = Altered(Wind, [&](FS& S)
		{
			Hand(S, FVector(92., 20. * W, 30.)); Other(S, FVector(-20., -84. * W, 30.)); Orb(S, Arc(0.f, 640., 110.), 2.3f, 2.f); S.Chest = FRotator(-16.f, 0.f, 0.f); S.WaistTurn.Yaw = 0.f; S.Wing = .85f; S.Flare = 24.f; S.Bow = 22.f; S.Bill = .7f; S.Move.Z = 0.;
		});
		const FS Past = Altered(Mid, [&](FS& S)
		{
			Hand(S, FVector(44., -54. * W, 36.)); Orb(S, Arc(-110.f, 380., 200.), 1.7f, .6f); S.Chest = FRotator(-8.f, -52.f * W, 0.f); S.WaistTurn.Yaw = -24.f * W; S.Flare = 28.f; S.Bill = 0.f;
		});
		return Perform(Time, {{0.f, Calm}, {D * .6f, Wind}, {D - .12f, Coil}, {D, Mid, 1.7f}, {D + .12f, Past}, {D + .3f, Past}, {D + .7f, Calm}});
	}
	case EVeilPose::SunCall:
	case EVeilPose::MoonCall:
	{
		// One arm up like a conductor. She beats the time, and every beat something lands.
		const bool bSun = Pose == EVeilPose::SunCall;
		const double W = bSun ? 1. : -1.;
		const float Beat = FMath::Exp(-7.f * FMath::Fmod(FMath::Max(0.f, Time - D), FMath::Max(.2f, D * .75f)));
		const FS Up = Altered(Calm, [=, this](FS& S)
		{
			const FVector Raised(20. + 26. * Beat * (Time > D), 58. * W, 132. - 60. * Beat * (Time > D)), Heart(40., 6. * W, 26.);
			S.HandR = bSun ? Raised : Heart; S.HandL = bSun ? Heart : Raised; S.Free = 0.f; S.Stretch = .5f; S.Head = FRotator(12.f - 16.f * Beat * (Time > D), 14.f * W, 0.f); S.Wing = .5f; S.Flare = 8.f; S.Move.Z = 26. + 4. * Wave(Clock * 2.f);
			const FVector Over(10., 90. * W, 500. + 8. * Wave(Clock * 4.f));
			(bSun ? S.Sun : S.Moon) = Over; (bSun ? S.SunSize : S.MoonSize) = 2.1f + .5f * Beat * (Time > D); (bSun ? S.SunGlow : S.MoonGlow) = .8f + 1.2f * Beat * (Time > D);
			(bSun ? S.Moon : S.Sun) = FVector(-70., -70. * W, 190.); (bSun ? S.MoonSize : S.SunSize) = .55f; (bSun ? S.MoonGlow : S.SunGlow) = -.45f;
			S.DialTurn = 40.f * W * Time; S.Chest = FRotator(8.f, -12.f * W, 0.f);
		});
		return Perform(Time, {{0.f, Calm}, {D * .6f, Up}, {D + 30.f, Up}});
	}
	case EVeilPose::SunOrbit:
	case EVeilPose::MoonOrbit:
	{
		const bool bSun = Pose == EVeilPose::SunOrbit;
		const double Side = bSun ? 1. : -1.;
		const float Trip = FMath::Clamp((Time - D) / OrbitLeg, 0.f, 2.f);
		const FS Draw = Altered(Calm, [=](FS& S)
		{
			S.Free = 0.f; S.Wing = .6f; S.Chest.Yaw = 44.f * Side; S.Bow = 12.f;
			(bSun ? S.HandR : S.HandL) = FVector(-36., 100. * Side, 70.);
			(bSun ? S.Sun : S.Moon) = FVector(-36., 180. * Side, 360.);
			(bSun ? S.SunSize : S.MoonSize) = 2.2f;
			(bSun ? S.SunGlow : S.MoonGlow) = 1.4f;
		});
		const FS CastOrb = Altered(Draw, [=](FS& S)
		{
			S.Wing = 1.f; S.Chest.Yaw = -22.f * Side; S.DialTurn = 180.f * Side * Trip;
			S.Flare = 26.f; S.Bill = .7f; S.Head.Yaw = 16.f * Side * Wave(PI * Trip);
			(bSun ? S.HandR : S.HandL) = FVector(92., 34. * Side, -12.);
			(bSun ? S.Sun : S.Moon) = UDuckVeilBody::OrbitPoint(Trip, bSun) / DuckVeil::Size;
		});
		return Perform(Time, {{0.f, Calm}, {D * .72f, Draw}, {D, CastOrb, 2.f}, {D + 2.f * OrbitLeg, CastOrb}, {D + 2.f * OrbitLeg + .32f, Calm}});
	}
	case EVeilPose::Whirl:
	{
		// Draws herself in, and opens like a flower
		const FS In = Altered(Calm, [](FS& S)
		{
			S.HandR = FVector(40., -16., 30.); S.HandL = FVector(40., 16., 44.); S.Flare = -10.f; S.Wing = .05f; S.Stretch = .6f; S.Free = 0.f; S.Sun = FVector(20., 92., 330.); S.Moon = FVector(20., -92., 330.); S.Move.Z = -20.; S.Head.Pitch = -20.f;
		});
		const FS Out = Altered(In, [](FS& S)
		{
			S.HandR = FVector(-8., 128., 56.); S.HandL = FVector(-8., -128., 56.); S.Flare = 52.f; S.Wing = 1.f; S.Stretch = .9f; S.Sun = FVector(0., 300., 230.); S.Moon = FVector(0., -300., 230.); S.SunSize = S.MoonSize = 1.5f; S.Move.Z = 24.; S.Head.Pitch = 10.f; S.Bill = .5f;
			S.SunGlow = S.MoonGlow = .8f; S.Dial = 1.4f;
		});
		FS S = Perform(Time, {{0.f, Calm}, {D * .7f, In}, {D - .06f, In}, {D + .05f, Out, 1.6f}, {D + .4f, Out}, {D + .85f, Calm}});
		S.Turn.Yaw = -60.f * Ease(0.f, D * .8f, Time) + 780.f * Ease(D - .08f, D + .75f, Time);
		return S;
	}
	case EVeilPose::Worn:
		return Altered(Calm, [this](FS& S)
		{
			// Sits down in her own gown like a tired swan. Sun and moon lie beside her.
			const float Pant = Wave(Clock * 4.2f);
			S.Free = 0.f; S.Move.Z = -76. + 3. * Pant; S.Turn = FRotator(-4.f, 0.f, 5.f); S.Chest = FRotator(-22.f + 3.f * Pant, 0.f, 0.f); S.HandR = FVector(50., 66., -40.); S.HandL = FVector(40., -72., -44.); S.Wing = .32f;
			S.Bow = 66.f + 4.f * Pant; S.Head = FRotator(-34.f, 12.f, 12.f); S.Bill = .4f + .3f * Pant; S.Flare = 44.f; S.Sun = FVector(70., 190., 62.); S.Moon = FVector(40., -190., 56.); S.SunSize = S.MoonSize = .9f; S.SunGlow = S.MoonGlow = -.45f; S.Paddle = .2f; S.Dial = .7f;
			S.DialTurn = 15.f;
		});
	case EVeilPose::Call:
	{
		const FS Hide = Altered(Calm, [](FS& S) { S.HandR = FVector(62., -4., 44.); S.HandL = FVector(62., 4., 44.); S.Bow = 50.f; S.Chest.Pitch = -28.f; S.Head.Pitch = -40.f; S.Wing = .5f; S.Move.Z = -34.; S.SunGlow = S.MoonGlow = .2f; S.Flare = 10.f; });
		const FS Open = Altered(Calm, [this](FS& S)
		{
			S.HandR = FVector(-4., 110., 124.); S.HandL = FVector(-4., -110., 124.); S.Wing = 1.f; S.Stretch = 1.f; S.Bow = -10.f; S.Head = FRotator(30.f + 2.f * Wave(Clock * 27.f), 0.f, 0.f); S.Bill = 1.f; S.Chest.Pitch = 16.f; S.Flare = 32.f; S.Move.Z = 60.; S.Dial = 1.5f;
			S.DialTurn = Stage >= 3 ? -165.f : 165.f; S.SunSize = S.MoonSize = 1.9f; S.SunGlow = S.MoonGlow = 1.5f; S.Sun = FVector(-10., 230., 400.); S.Moon = FVector(-10., -230., 400.); S.Free = .3f;
			if (Stage >= 3)
			{
				// The moon eclipses the sun above her crown.
				S.Free = 0.f; S.Sun = FVector(0., 0., 552.); S.Moon = FVector(75., 0., 552.);
				S.SunSize = 2.8f; S.MoonSize = 2.2f; S.MoonGlow = -.45f;
			}
		});
		return Perform(Time, {{0.f, Calm}, {D * .6f, Hide}, {D, Open, 2.f}, {D + 30.f, Open}});
	}
	case EVeilPose::Death:
	{
		// Her lights go out, she sinks, and puts her head under her wing.
		const FS Hurt = Altered(Calm, [this](FS& S)
		{
			S.Chest = FRotator(22.f, 12.f, 6.f); S.HandR = FVector(20., 100., 60.); S.HandL = FVector(30., -90., 40.); S.Wing = .9f; S.Stretch = 1.f; S.Head = FRotator(36.f, 0.f, 8.f * Wave(Clock * 24.f)); S.Bill = 1.f; S.Free = 0.f;
			S.Sun = FVector(40., 210., 380.); S.Moon = FVector(40., -210., 380.); S.SunSize = S.MoonSize = 1.6f; S.SunGlow = 1.5f * Wave(Clock * 26.f); S.MoonGlow = -1.5f * Wave(Clock * 26.f); S.Flare = 30.f; S.Move.Z = 36.;
		});
		const FS Fall = Altered(Hurt, [](FS& S)
		{
			S.Sun = FVector(110., 230., 46.); S.Moon = FVector(60., -240., 42.); S.SunSize = S.MoonSize = .9f; S.SunGlow = S.MoonGlow = -.5f; S.Chest = FRotator(-14.f, 0.f, 0.f); S.Bow = 40.f; S.Stretch = .2f; S.Head = FRotator(-20.f, 0.f, 0.f); S.Bill = 0.f;
			S.HandR = FVector(56., 50., -20.); S.HandL = FVector(56., -50., -20.); S.Wing = .5f; S.Move.Z = -70.; S.Flare = 46.f; S.Dial = .6f;
		});
		const FS Sleep = Altered(Fall, [](FS& S) { S.Move.Z = -96.; S.Chest = FRotator(-34.f, 24.f, 6.f); S.Bow = 78.f; S.Head = FRotator(-50.f, -70.f, 20.f); S.Flare = 56.f; S.Wing = .75f; S.Dial = .02f; S.Paddle = 0.f; });
		return Perform(Time, {{0.f, Hurt}, {.55f, Hurt}, {1.15f, Fall}, {1.9f, Sleep}, {4.f, Sleep}});
	}
	default:
		return Calm;
	}
}

void UDuckVeilBody::Compose(FDuckBossKey& Key, uint8 Pose, float Time, float Duration) const { Apply(StanceAt(EVeilPose(Pose), Time, Duration), Key); }

void UDuckVeilBody::Apply(const FVeilStance& S, FDuckBossKey& Key) const
{
	using namespace DuckVeil;
	SunShine = S.SunGlow;
	MoonShine = S.MoonGlow;
	Key.Glow = FMath::Max(S.SunGlow, S.MoonGlow);
	Key.Root.Size = FVector(Size);
	Key.Root.Turn = S.Turn;
	const FVector Middle(0., 0., 190.);
	Key.Root.Move = S.Move + Middle - S.Turn.RotateVector(Middle);
	Key[FVeilPart::Waist].Move = S.Waist;
	Key[FVeilPart::Waist].Turn = S.WaistTurn;
	Key[FVeilPart::Chest].Turn = S.Chest;
	Key[FVeilPart::Dial].Turn = FRotator(0.f, 0.f, S.DialTurn + Clock * 9.f);
	Key[FVeilPart::Dial].Size = FVector(1., S.Dial, S.Dial);

	// The neck bends in three places, and the head stays level, as with every bird.
	const float Low = FMath::Lerp(-36.f, -12.f, S.Stretch) - .5f * S.Bow, Mid = FMath::Lerp(60.f, 9.f, S.Stretch) - .3f * S.Bow, Top = FMath::Lerp(-34.f, -7.f, S.Stretch) - .25f * S.Bow;
	Key[FVeilPart::NeckLow].Turn.Pitch = Low;
	Key[FVeilPart::NeckMid].Turn.Pitch = Mid;
	Key[FVeilPart::NeckTop].Turn.Pitch = Top;
	const float Lean = Low + Mid + Top + S.Chest.Pitch + S.WaistTurn.Pitch;
	Key[FVeilPart::NeckLow].Turn.Yaw = -.35f * (S.Chest.Yaw + S.WaistTurn.Yaw);
	Key[FVeilPart::Head].Turn = (FRotator(-Lean, 0.f, 0.f).Quaternion() * FRotator(S.Head.Pitch, S.Head.Yaw - .6f * (S.Chest.Yaw + S.WaistTurn.Yaw), S.Head.Roll).Quaternion()).Rotator();
	Key[FVeilPart::Jaw].Turn.Pitch = -3.f - 24.f * S.Bill;

	auto Arm = [&](int32 First, double Side, const FVector& Hand)
	{
		FQuat A, B;
		ReachFor(OnSide(WingRoot, Side), Hand, FVector(-.5, .6 * Side, -.7), A, B);
		Key[First].Turn = A.Rotator();
		Key[First + 1].Turn = (A.Inverse() * B).Rotator();
		Key[First + 2].Turn = FRotator(-12.f, 0.f, 0.f);
		// The long feathers hang from the sleeve, and fan out when she opens her wings.
		const FVector Out = ((Hand - OnSide(WingRoot, Side)) * FVector(1., 1., 0.) + FVector(-14., 26. * Side, 0.)).GetSafeNormal();
		const FVector Front = FVector::CrossProduct(Out, FVector::UpVector) * -Side;
		const double Raised = FMath::Clamp((Hand.Z - WingRoot.Z) / 90., -.3, 1.);
		for (int32 K = 0; K < Quills; ++K)
		{
			const double Angle = FMath::DegreesToRadians(FMath::Lerp(4. + 4. * K, 14. + 21. * K + 34. * Raised, double(FMath::Clamp(S.Wing, 0.f, 1.f))) + 2.5 * Wave(Clock * 1.9f - .7f * K));
			const FVector Dir = Out * FMath::Sin(Angle) - FVector::UpVector * FMath::Cos(Angle);
			const FQuat Hang = FRotationMatrix::MakeFromZX(-Dir, Front + FVector(0., 0., .001)).ToQuat();
			Key[First + 3 + K].Turn = ((K < 2 ? A : B).Inverse() * Hang).Rotator();
		}
	};
	Arm(FVeilPart::ArmR, 1., S.HandR);
	Arm(FVeilPart::ArmL, -1., S.HandL);

	// Cloth. The air pushes back whatever moves through it.
	const FVector Wind = -Drift * .030;
	for (int32 K = 0; K < Panels; ++K)
	{
		const FVector Way = FRotator(0., PanelAngle(K), 0.).Vector();
		const float Push = FMath::Clamp(float(FVector::DotProduct(Wind, Way)), -20.f, 30.f);
		const float Ripple = 2.4f * Wave(Clock * 1.7f + K * 1.9f);
		Key[FVeilPart::Gown + 2 * K].Turn = FRotator(24.f + S.Flare * .8f + .6f * Push + Ripple - S.Turn.Pitch * .3f * float(Way.X), 0.f, 0.f);
		Key[FVeilPart::Gown + 2 * K + 1].Turn = FRotator((Way.X > 0. ? -4.f : 14.f) + S.Flare * .35f + .5f * Push + 1.8f * Wave(Clock * 1.7f + K * 1.9f - 1.f), 0.f, 0.f);
	}
	for (int32 R = 0; R < Ribbons; ++R) for (int32 K = 0; K < Links; ++K)
	{
		const float Swim = Wave(Clock * 2.1f - K * .95f + R * 1.7f);
		const float Back = FMath::Clamp(float(Drift.X) * .03f, -10.f, 34.f) + .5f * S.Flare;
		Key[FVeilPart::Ribbon + R * Links + K].Turn = K ? FRotator(12.f - 13.f * Swim, 0.f, 7.f * Swim) : FRotator(-46.f - Back - 7.f * Swim, 0.f, (R ? 12.f : -12.f) + 5.f * Swim);
	}

	// Nobody is meant to see this part.
	const float Kick = (16.f + FMath::Min(Speed, 1000.f) * .032f) * S.Paddle;
	for (const int32 Foot : {FVeilPart::FootR, FVeilPart::FootL})
	{
		const float Stroke = Clock * 5.f + Gait * 1.6f + (Foot == FVeilPart::FootL ? PI : 0.f);
		Key[Foot].Turn = FRotator(-14.f + Kick * Wave(Stroke), 0.f, 0.f);
		Key[Foot].Move.Z = -42. + 7. * FMath::Max(0.f, Wave(Stroke + 1.5f)) * S.Paddle;
	}

	// Sun and moon keep to their own side at first. Later they circle her.
	const double Round = Stage >= 2 ? Clock * 62. : 15. * Wave(Clock * .55f);
	auto Orb = [&](int32 Part, const FVector& Place, float OrbSize, float Phase, double Side)
	{
		const FVector Loose = (Place * FVector(1., 1., 0.)).RotateAngleAxis(Round, FVector::UpVector) + FVector(0., 0., Place.Z + 12. * Wave(Clock * 1.1f + Phase));
		Key[Part].Move = FMath::Lerp(Place, Loose, double(FMath::Clamp(S.Free, 0.f, 1.f)));
		Key[Part].Size = FVector(OrbSize);
		Key[Part].Turn = FRotator(4.f * Wave(Clock * 1.3f + Phase), 8.f * float(Side) * Wave(Clock * .6f + Phase), 7.f * Wave(Clock * .8f + Phase));
	};
	Orb(FVeilPart::Sun, S.Sun, S.SunSize, 0.f, 1.);
	Orb(FVeilPart::Moon, S.Moon, S.MoonSize, 1.8f, -1.);
}
