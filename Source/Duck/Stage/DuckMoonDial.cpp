#include "Stage/DuckWorldBuilder.h"
#include "Stage/DuckArena.h"
#include "Stage/DuckStageSurface.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace DuckDial
{
	constexpr double Orbit = 1960.;
	constexpr int32 SectionsPerAct = 3;
	FVector Radial(double Angle, double Radius)
	{
		return FRotator(0., Angle, 0.).Vector() * Radius;
	}

	// A thin inlay on the existing level collision floor. All faces look up.
	struct FInlay : DuckDistrict::FSurface
	{
		void Face(FVector A, FVector B, FVector C)
		{
			const FVector N = FVector::UpVector;
			Triangle({A,N,0.,0.}, {B,N,0.,0.}, {C,N,0.,0.}, 0.);
		}

		void Arc(FVector Center, double Inner, double Outer, double First = 0., double Last = 360.)
		{
			const int32 Steps = FMath::CeilToInt((Last - First) / 2.);
			for (int32 I = 0; I < Steps; ++I)
			{
				const FVector A = Radial(FMath::Lerp(First, Last, double(I) / Steps), 1.);
				const FVector B = Radial(FMath::Lerp(First, Last, double(I + 1) / Steps), 1.);
				Face(Center + A * Inner, Center + A * Outer, Center + B * Outer);
				if (Inner > 0.) Face(Center + A * Inner, Center + B * Outer, Center + B * Inner);
			}
		}

		void Ray(FVector Origin, double Angle, double Start, double End, double Width)
		{
			const FVector Way = Radial(Angle, 1.), Side = Radial(Angle + 90., Width * .5);
			const FVector A = Origin + Way * Start, B = Origin + Way * End;
			Face(A - Side, B - Side, B + Side);
			Face(A - Side, B + Side, A + Side);
		}
	};
}

TArray<FVector> ADuckWorldBuilder::GetLightPools() const
{
	TArray<FVector> Pools;
	for (double Angle : {0., 120., 240.})
		Pools.Add(BossArenaCenter - FVector(0., 0., 140.) + DuckDial::Radial(Angle, DuckDial::Orbit));
	return Pools;
}

bool ADuckWorldBuilder::IsInLight(const FVector& Point) const
{
	const FVector Offset = Point - BossArenaCenter;
	if (ArenaAct == 0) return Offset.Y > 0.;
	if (ArenaAct == 1) return Offset.X * Offset.Y > 0.;
	// Test only the nearest pool. The three centres are 120 degrees apart.
	const double Along = FMath::Max(Offset.X, -.5 * Offset.X + .866025403784 * FMath::Abs(Offset.Y));
	return Offset.SizeSquared2D() + FMath::Square(DuckDial::Orbit) - 2. * DuckDial::Orbit * Along <= FMath::Square(LightPoolRadius);
}

void ADuckWorldBuilder::ShowMoonDial()
{
	if (!MoonDial.IsValid()) return;
	for (int32 I = 0; I < 3 * DuckDial::SectionsPerAct; ++I)
		MoonDial->SetMeshSectionVisible(I, I / DuckDial::SectionsPerAct == FMath::Min<int32>(ArenaAct, 2));
}

void ADuckWorldBuilder::BuildMoonDial()
{
	using namespace DuckDial;
	if (GetNetMode() == NM_DedicatedServer) return;
	const FVector Floor = BossArenaCenter - FVector(0., 0., 140.);
	auto* Dial = NewObject<UProceduralMeshComponent>(this);
	MoonDial = Dial;
	Dial->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Dial->SetCastShadow(false);
	Dial->RegisterComponent();
	Dial->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Dial->SetWorldLocation(Floor);
	auto Paint = [this, Dial](const FLinearColor& Tint, bool bGlow)
	{
		auto* Base = LoadOptionalMaterial(bGlow ? TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive") :
			TEXT("/Game/Duck/Materials/M_DuckStylizedGround.M_DuckStylizedGround"));
		auto* Mat = Base ? UMaterialInstanceDynamic::Create(Base, Dial) : nullptr;
		if (Mat)
		{
			for (FName Name : {FName("BaseColor"), FName("Color"), FName("SecondaryColor"), FName("EmissiveColor")})
				Mat->SetVectorParameterValue(Name, Tint);
			Mat->SetVectorParameterValue(TEXT("AccentColor"), Tint * 1.18f);
		}
		return Mat;
	};
	auto* Night = Paint(FLinearColor(.095f,.058f,.225f), false);
	auto* Day = Paint(FLinearColor(.68f,.37f,.115f), false);
	auto* Brass = Paint(FLinearColor(.83f,.50f,.19f), true);
	for (int32 Act = 0; Act < 3; ++Act)
	{
		FInlay Shadow, Light, Edge;
		Shadow.Arc(FVector(0.,0.,1.2), 0., BossFloorRadius);
		const FVector Top(0.,0.,2.), Line(0.,0.,2.8);
		if (Act < 2)
		{
			Light.Arc(Top, 0., BossFloorRadius, 0., Act ? 90. : 180.);
			if (Act) Light.Arc(Top, 0., BossFloorRadius, 180., 270.);
			Edge.Ray(Line, 0., -BossFloorRadius, BossFloorRadius, 15.);
			if (Act) Edge.Ray(Line, 90., -BossFloorRadius, BossFloorRadius, 15.);
		}
		else for (const FVector& Pool : GetLightPools())
		{
			const FVector At = Pool - Floor;
			Light.Arc(Top + At, 0., LightPoolRadius);
			Edge.Arc(Line + At, LightPoolRadius - 9., LightPoolRadius + 9.);
			Edge.Arc(Line + At, LightPoolRadius - 68., LightPoolRadius - 62.);
			for (int32 I = 0; I < 12; ++I) Edge.Ray(Line + At, 30. * I, 1360., 1510., 12.);
		}
		const int32 First = Act * SectionsPerAct;
		Shadow.Emit(Dial, First, false);
		Light.Emit(Dial, First + 1, false);
		Edge.Emit(Dial, First + 2, false);
		Dial->SetMaterial(First, Night);
		Dial->SetMaterial(First + 1, Day);
		Dial->SetMaterial(First + 2, Brass);
	}
	ShowMoonDial();

	// Engraved chapter ring around the rim, with a four-point star on every hour.
	FInlay Trim;
	const FVector Rim(0., 0., 3.);
	for (double R : {520., 550., 3580., 4930., 5000., 5500., 5650.}) Trim.Arc(Rim, R, R + 9.);
	for (int32 I = 0; I < 120; ++I)
	{
		const double A = I * 3.;
		Trim.Ray(Rim, A, I % 5 ? 5370. : 5100., 5500., I % 5 ? 12. : 35.);
		if (I % 10) continue;
		for (int32 J = 0; J < 4; ++J)
		{
			const FVector Star = Rim + Radial(A, 4650.);
			const double D = A + J * 90.;
			Trim.Face(Star + Radial(D - 45., 58.), Star + Radial(D, J % 2 ? 144. : 255.), Star + Radial(D + 45., 58.));
		}
	}
	Trim.Emit(Dial, SectionsPerAct * 3, false);
	Dial->SetMaterial(SectionsPerAct * 3, Brass);

	// A compass rose under the combat space. Keep the etching dimmer than real attack warnings.
	FInlay Etching;
	const FVector Hub(0.,0.,2.45);
	for (int32 I = 0; I < 24; ++I)
	{
		const double Angle = 7.5 + 15. * I;
		const double Reach = I % 2 ? 1800. : 2800.;
		const FVector Tip = Hub + Radial(Angle, Reach);
		for (double Side : {-1., 1.})
		{
			const FVector Root = Hub + Radial(Angle + 6. * Side, 590.);
			const FVector Path = Tip - Root;
			Etching.Ray(Root, Path.Rotation().Yaw, 0., Path.Size(), 6.);
		}
		const FVector Gem = Hub + Radial(Angle, Reach + 100.);
		Etching.Arc(Gem, 0., 22.);
		Etching.Arc(Hub, 4000., 4010., Angle - 6., Angle + 6.);
	}
	Etching.Emit(Dial, SectionsPerAct * 3 + 1, false);
	Dial->SetMaterial(SectionsPerAct * 3 + 1, Paint(FLinearColor(.26f,.14f,.15f), true));

	// A floating observatory. Each obelisk lifts as the dial breaks into quadrants.
	for (int32 I = 0; I < 12; ++I)
	{
		const double Angle = 15. + 30. * I;
		const FVector Base = Radial(Angle, 6050.);
		if (auto* Pillar = PlaceArenaPiece(TEXT("/Game/Duck/Meshes/SM_MoonObelisk.SM_MoonObelisk"), Base - FVector(0.,0.,280.), Angle + 180., FVector(1.6,1.6,2.2)))
		{
			Pillar->Mesh->SetCastShadow(false);
			FTransform Up = Pillar->Pose[0].At;
			Up.AddToTranslation(FVector(0.,0.,I % 2 ? 460. : 720.));
			Pillar->From(1, Up, .05f * (I % 4), .72f);
			Up.AddToTranslation(FVector(0.,0.,I % 2 ? 670. : -370.));
			Pillar->From(2, Up, 0.f, .9f);
		}
		if (auto* Rock = PlaceArenaPiece(TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock"), Base * 1.32 - FVector(0.,0.,940.), Angle, FVector(4.,4.,6.)))
			Rock->Mesh->SetCastShadow(false);
	}
	for (double Angle : {90., 180., 270.})
		if (auto* Arch = PlaceArenaPiece(TEXT("/Game/Duck/Meshes/SM_MoonArch.SM_MoonArch"), Radial(Angle, 5790.) - FVector(0.,0.,60.), Angle, FVector(2.2)))
			Arch->Mesh->SetCastShadow(false);

	// The two icons from Veil's hands meet in front of the great dial above the exit.
	const FVector Zenith(9000., 0., 2120.);
	auto Orb = [&](const TCHAR* Name, double Side, double Size)
	{
		auto* Part = PlaceArenaPiece(Name, Zenith + FVector(0.,Side * 1980.,-260.), 180., FVector(Size));
		if (!Part) return;
		Part->Mesh->SetCastShadow(false);
		FTransform At = Part->Pose[0].At;
		At.SetLocation(Floor + Zenith + FVector(0.,Side * 980., 240.));
		Part->From(1, At, 0.f, .9f);
		At.SetLocation(Floor + Zenith + FVector(Side * 940.,0.,0.));
		Part->From(2, At, 0.f, .88f);
	};
	Orb(TEXT("/Game/Duck/Meshes/SM_Veil_Sun.SM_Veil_Sun"), 1., 24.);
	Orb(TEXT("/Game/Duck/Meshes/SM_Veil_Moon.SM_Veil_Moon"), -1., 25.);
	if (auto* GreatDial = PlaceArenaPiece(TEXT("/Game/Duck/Meshes/SM_Veil_Dial.SM_Veil_Dial"), Zenith + FVector(1650.,0.,0.), 180., FVector(25.)))
		GreatDial->Mesh->SetCastShadow(false);
	FDuckSky Sky;
	Sky.SunIntensity = 3.8f;
	Sky.SkyLightIntensity = 1.8f;
	Sky.SunColor = FLinearColor(1.f,.82f,.65f);
	Sky.SkyLum = FLinearColor(.4f,.24f,.73f);
	Sky.FogColor = FLinearColor(.30f,.18f,.48f);
	Sky.FogDensity = .004f;
	Sky.Bloom = .35f;
	FDuckSky Twilight = Sky;
	Twilight.SkyLum = FLinearColor(.18f,.12f,.43f);
	Twilight.SunColor = FLinearColor(1.f,.58f,.32f);
	FDuckSky Eclipse = Twilight;
	Eclipse.SkyLum = FLinearColor(.055f,.045f,.18f);
	Eclipse.SunColor = FLinearColor(.55f,.53f,1.f);
	Eclipse.SkyLightColor = FLinearColor(.62f,.59f,.96f);
	Arena->Skies = {Sky, Twilight, Eclipse};
}
