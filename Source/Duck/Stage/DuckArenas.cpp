#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Stage/DuckArena.h"
#include "ProceduralMeshComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "Stage/DuckStageThemeComponent.h"

// The arenas of the bosses and their acts. What stands where comes from the stage alone, what moves follows the clock of the
// server, so every machine has the same ground at the same time. Meshes: Tools/blender/build_arenas.py.

namespace DuckArenas
{
	constexpr double StormMesh = 1000.;			// Radius of SM_Arena_StormRing
	constexpr double StormRadius = 3400.;
	constexpr double PierRadius = 3000.;

	static FString Path(const TCHAR* Name) { return FString::Printf(TEXT("/Game/Duck/Meshes/SM_Arena_%s.SM_Arena_%s"), Name, Name); }
	static FVector Polar(double Degrees, double Radius, double Z = 0.) { return FRotator(0., Degrees, 0.).Vector() * Radius + FVector(0., 0., Z); }
	static float Smooth(float X) { return X * X * (3.f - 2.f * X); }
}

FDuckSky FDuckSky::Mix(const FDuckSky& A, const FDuckSky& B, float Alpha)
{
	if (Alpha <= 0.f) return A;
	if (Alpha >= 1.f) return B;
	FDuckSky Out;
	Out.SunRot = FQuat::Slerp(A.SunRot.Quaternion(), B.SunRot.Quaternion(), Alpha).Rotator();
	auto Of = [&](auto FDuckSky::* Member) { Out.*Member = FMath::Lerp(A.*Member, B.*Member, Alpha); };
	for (float FDuckSky::* Member : {&FDuckSky::SunIntensity, &FDuckSky::MieScale, &FDuckSky::SkyLightIntensity, &FDuckSky::FogDensity, &FDuckSky::FogFalloff,
		&FDuckSky::FogStart, &FDuckSky::FogMaxOpacity, &FDuckSky::Bloom, &FDuckSky::Vignette, &FDuckSky::Exposure}) Of(Member);
	for (FLinearColor FDuckSky::* Member : {&FDuckSky::SunColor, &FDuckSky::Rayleigh, &FDuckSky::SkyLum, &FDuckSky::SkyLightColor, &FDuckSky::FogColor, &FDuckSky::FogDirColor}) Of(Member);
	return Out;
}

// ---------------------------------------------------------------------------------------------------------------- Acts

float ADuckWorldBuilder::GetArenaClock() const
{
	const AGameStateBase* GS = GetWorld()->GetGameState();
	return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void ADuckWorldBuilder::SetArenaAct(uint8 Act)
{
	Act = FMath::Min<uint8>(Act, FDuckArenaPart::Acts - 1);
	if (!HasAuthority() || ArenaAct == Act) return;
	ArenaAct = Act;
	ArenaActTime = GetArenaClock();
	ShowArenaAct(false);
	ForceNetUpdate();
}

void ADuckWorldBuilder::OnRep_ArenaAct() { ShowArenaAct(false); }

/** Moves the arena of this chapter into the given act. Collision has to end up the same on every machine. */
void ADuckWorldBuilder::ShowArenaAct(bool bAtOnce)
{
	// A guest may hear of the act before the land is up. Building it shows the current act.
	if (!Arena || (!bAtOnce && Arena->ShownAct == ArenaAct)) return;
	if (Arena->ShownAct != ArenaAct)
	{
		Arena->FromAct = Arena->ShownAct;
		Arena->ShownAct = ArenaAct;
		if (Chapter == 3) ShowMoonDial();
		for (FDuckArena::FCue& Cue : Arena->Cues) Cue.bDone = false;
	}
	// Nothing grows back before the eyes of the players
	const float Since = bAtOnce || Arena->FromAct > Arena->ShownAct ? FDuckArena::Longest : GetArenaClock() - ArenaActTime;
	if (Since >= FDuckArena::Longest) for (FDuckArena::FCue& Cue : Arena->Cues) Cue.bDone = true;
	PoseArena(Since);
	SetActorTickEnabled(Since < FDuckArena::Longest);
}

void ADuckWorldBuilder::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const float Since = GetArenaClock() - ArenaActTime;
	if (Arena) PoseArena(Since);
	if (!Arena || Since >= FDuckArena::Longest) SetActorTickEnabled(false);
}

void ADuckWorldBuilder::PoseArena(float Since)
{
	using namespace DuckArenas;
	// A clock that is a little behind must not play anything backwards
	Since = FMath::Max(Since, 0.f);
	Arena->Since = Since;
	const int32 Old = Arena->FromAct, New = Arena->ShownAct;
	for (FDuckArenaPart& Part : Arena->Parts)
	{
		UStaticMeshComponent* Mesh = Part.Mesh.Get();
		if (!Mesh) continue;
		const FDuckArenaPart::FPose &A = Part.Pose[Old], &B = Part.Pose[New];
		const float Alpha = Since >= FDuckArena::Longest || Old == New ? 1.f : FMath::Clamp((Since - B.Start) / FMath::Max(B.Seconds, .01f), 0.f, 1.f);
		const bool bMoves = !A.At.Equals(B.At, .01);
		if (Alpha >= 1.f || !bMoves) Mesh->SetWorldTransform(Alpha >= 1.f ? B.At : A.At);
		else
		{
			FTransform Now;
			Now.Blend(A.At, B.At, B.bFalls ? Alpha * Alpha : Smooth(Alpha));
			Mesh->SetWorldTransform(Now);
		}
		// It is seen from the start of its way, and solid only where it stands still
		const bool bShown = Alpha <= 0.f ? A.bShown : Alpha >= 1.f ? B.bShown : A.bShown || B.bShown;
		if (Mesh->GetVisibleFlag() != bShown) Mesh->SetVisibility(bShown);
		const bool bSolid = Alpha <= 0.f ? A.bSolid : Alpha >= 1.f ? B.bSolid : A.bSolid && B.bSolid && !bMoves;
		if (bSolid != (Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision))
		{
			Mesh->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			if (bSolid && HasAuthority()) FreeFromPiece(*Mesh);
		}
	}
	const float Alpha = Smooth(FMath::Clamp(Since / 2.6f, 0.f, 1.f));
	for (const FDuckArena::FLamp& Lamp : Arena->Lamps) if (Lamp.Light.IsValid())
	{
		const float Power = FMath::Lerp(Lamp.Power[Old], Lamp.Power[New], Alpha);
		Lamp.Light->SetIntensity(Power);
		Lamp.Light->SetVisibility(Power > .01f);
	}
	for (const FDuckArena::FPaint& Paint : Arena->Paints) if (Paint.Paint.IsValid()) Paint.Paint->SetScalarParameterValue(Paint.Name, FMath::Lerp(Paint.Value[Old], Paint.Value[New], Alpha));
	if (GetNetMode() == NM_DedicatedServer) return;
	for (FDuckArena::FCue& Cue : Arena->Cues) if (!Cue.bDone && Cue.Act == New && Since >= Cue.At)
	{
		Cue.bDone = true;
		Cue.Work();
	}
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (Arena->Skies.Num() && GS && (GS->StagePhase == EDuckStagePhase::BossFight || (GS->StagePhase == EDuckStagePhase::StageCleared && GS->EndingServerTime <= 0.f)))
		UDuckStageThemeComponent::ApplyAtmosphereVisuals(GetWorld(), nullptr, true, GS->StageIndex);
}

bool ADuckWorldBuilder::GetArenaSky(FDuckSky& Out) const
{
	using namespace DuckArenas;
	if (!Arena || Arena->Skies.IsEmpty()) return false;
	auto Of = [this](int32 Act) -> const FDuckSky& { return Arena->Skies[FMath::Min(Act, Arena->Skies.Num() - 1)]; };
	Out = FDuckSky::Mix(Of(Arena->FromAct), Of(Arena->ShownAct), Smooth(FMath::Clamp(Arena->Since / 2.6f, 0.f, 1.f)));
	return true;
}

void ADuckWorldBuilder::FreeFromPiece(const UStaticMeshComponent& Piece)
{
	using namespace DuckArenas;
	const FVector Middle = Piece.Bounds.Origin;
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const UCapsuleComponent* Body = It->GetCapsuleComponent();
		const FVector At = It->GetActorLocation();
		if (!Body->IsCollisionEnabled() || FVector::Dist2D(At, Middle) > Piece.Bounds.SphereRadius + Body->GetScaledCapsuleRadius() + 50.) continue;
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(Body->GetScaledCapsuleRadius(), Body->GetScaledCapsuleHalfHeight());
		auto IsFree = [&](const FVector& Spot) { return !GetWorld()->OverlapAnyTestByObjectType(Spot, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), Shape); };
		if (!const_cast<UStaticMeshComponent&>(Piece).OverlapComponent(At, FQuat::Identity, Shape)) continue;
		// Out on the side on which it stands, or round the piece until there is room
		const double Out = (At - Middle).Rotation().Yaw;
		for (int32 I = 0; I < 48; ++I)
		{
			const double Turn = (I % 16 + 1) / 2 * (I % 2 ? 22.5 : -22.5);
			FVector Spot = Middle + Polar(Out + Turn, Piece.Bounds.BoxExtent.Size2D() * .75 + Body->GetScaledCapsuleRadius() + 30. + 120. * (I / 16));
			Spot.Z = SampleGroundZ(FVector2D(Spot), At.Z - Shape.GetCapsuleHalfHeight()) + Shape.GetCapsuleHalfHeight() + 4.;
			if (FVector::Dist2D(Spot, BossArenaCenter) > BossFloorRadius - 200. || !IsFree(Spot)) continue;
			It->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			break;
		}
	}
}

bool ADuckWorldBuilder::IsArenaDeadly(const FVector& Feet) const
{
	using namespace DuckArenas;
	if (!Arena || !IsNearBossArena(Feet)) return false;
	if (const UStaticMeshComponent* Storm = Arena->Storm.Get(); Storm && Storm->GetVisibleFlag() && Arena->ShownAct == 2)
		return FVector::Dist2D(Feet, BossArenaCenter) > Storm->GetComponentScale().X * StormMesh;
	if (const UStaticMeshComponent* Lava = Arena->Lava.Get(); Lava && Lava->GetVisibleFlag() && Arena->ShownAct >= 1)
		return Feet.Z < Lava->GetComponentLocation().Z - 2.f;
	return false;
}

float ADuckWorldBuilder::GetArenaRadius() const { return Chapter == 5 && ArenaAct == 2 ? DuckArenas::StormRadius : BossFloorRadius; }

TArray<FVector> ADuckWorldBuilder::GetPerches() const
{
	using namespace DuckArenas;
	TArray<FVector> Perches;
	for (double Yaw : {45., 135., 225., 315.}) Perches.Add(BossArenaCenter + Polar(Yaw, PierRadius, 560.));
	return Perches;
}

// ------------------------------------------------------------------------------------------------------------- Building

void ADuckWorldBuilder::ClearArena()
{
	using namespace DuckArenas;
	if (MoonDial.IsValid()) MoonDial->DestroyComponent();
	MoonDial.Reset();
	Arena.Reset();
	SetActorTickEnabled(false);
	UStaticMeshComponent* Floor = ArenaFloor.Get();
	if (!Floor) return;
	static constexpr const TCHAR* Floors[] = {TEXT("GardenFloor"), TEXT("BoardFloor"), TEXT("DialFloor"), TEXT("ForgeFloor"), TEXT("HallFloor")};
	UStaticMesh* Mesh = HasOwnArena(Chapter) && Chapter != 3 ? LoadOptionalMesh(*Path(Floors[Chapter - 1])) : nullptr;
	const float Wide = Mesh ? 1.f : BossFloorRadius / 2200.f;
	if (!Mesh) Mesh = LoadOptionalMesh(TEXT("/Game/Duck/Meshes/SM_BossTerrain.SM_BossTerrain"));
	if (!Mesh || Floor->GetStaticMesh() == Mesh) return;
	Floor->EmptyOverrideMaterials();
	Floor->SetStaticMesh(Mesh);
	Floor->SetWorldScale3D(FVector(Wide, Wide, 1.f));
}

void ADuckWorldBuilder::BuildArena()
{
	if (!HasOwnArena(Chapter)) return;
	Arena = MakeShared<FDuckArena>();
	switch (Chapter)
	{
	case 1: BuildShrineGarden(); break;
	case 2: BuildFrozenKeep(); break;
	case 3: BuildMoonDial(); break;
	case 4: BuildLavaForge(); break;
	case 5: BuildCrowHall(); break;
	default: break;
	}
	ShowArenaAct(true);
}

FDuckArenaPart* ADuckWorldBuilder::PlaceArenaPiece(const TCHAR* Mesh, const FVector& Offset, float Yaw, const FVector& Scale, bool bSolid, bool bEverSolid)
{
	using namespace DuckArenas;
	bEverSolid |= bSolid;
	// Names count every piece, also the ones that a server without a screen leaves out
	const int32 Number = Arena->Serial++;
	if (!bEverSolid && GetNetMode() == NM_DedicatedServer) return nullptr;
	UStaticMesh* Loaded = LoadOptionalMesh(FCString::Strchr(Mesh, TEXT('/')) ? Mesh : *Path(Mesh));
	if (!Loaded) return nullptr;
	// The same name on every machine, because players can stand on it
	auto* Part = NewObject<UStaticMeshComponent>(this, FName(*FString::Printf(TEXT("Court_%d_%d_%d"), Chapter, StageLayoutSeed, Number)));
	Part->SetStaticMesh(Loaded);
	Part->SetCollisionObjectType(ECC_WorldStatic);
	Part->SetCollisionResponseToAllChannels(ECR_Block);
	Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Part->SetCollisionEnabled(bSolid ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	if (bEverSolid) Part->SetNetAddressable();
	Part->RegisterComponent();
	Part->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	const FTransform At(FRotator(0.f, Yaw, 0.f), BossArenaCenter - FVector(0., 0., 140.) + Offset, Scale);
	Part->SetWorldTransform(At);
	ChapterScenery.Add(Part);
	FDuckArenaPart& Out = Arena->Parts.AddDefaulted_GetRef();
	Out.Mesh = Part;
	Out.From(0, At, 0.f, 0.f, true, bSolid);
	return &Out;
}

void ADuckWorldBuilder::PlaceArenaLamp(const FVector& Offset, const FLinearColor& Color, float Radius, TConstArrayView<float> Power)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	auto* Light = NewObject<UPointLightComponent>(this);
	Light->SetMobility(EComponentMobility::Movable);
	Light->SetLightColor(Color);
	Light->SetAttenuationRadius(Radius);
	Light->SetCastShadows(false);
	Light->bUseInverseSquaredFalloff = false;
	Light->LightFalloffExponent = 2.f;
	// The polished floor of the hall must not throw the egg back as a white spot.
	if (Chapter == 5) Light->SetSpecularScale(.12f);
	Light->RegisterComponent();
	Light->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
	Light->SetWorldLocation(BossArenaCenter - FVector(0., 0., 140.) + Offset);
	ChapterLights.Add(Light);
	FDuckArena::FLamp& Lamp = Arena->Lamps.AddDefaulted_GetRef();
	Lamp.Light = Light;
	for (int32 Act = 0; Act < FDuckArenaPart::Acts; ++Act) Lamp.Power[Act] = Power[FMath::Min(Act, Power.Num() - 1)];
}

void ADuckWorldBuilder::ArenaSound(const TCHAR* Sound, float Volume, float Pitch, float Shake) const
{
	UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Duck/Audio/%s.%s"), Sound, Sound)), Volume, Pitch);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It && Shake > 0.f; ++It) if (It->IsLocallyControlled()) It->PunchCamera(FVector::DownVector, Shake, .5f);
}

void ADuckWorldBuilder::PaintArenaPiece(FDuckArenaPart* Part, int32 Slot, const TCHAR* Name, TConstArrayView<float> Values)
{
	if (!Part || GetNetMode() == NM_DedicatedServer || Slot >= Part->Mesh->GetNumMaterials()) return;
	FDuckArena::FPaint& Out = Arena->Paints.AddDefaulted_GetRef();
	Out.Paint = Part->Mesh->CreateDynamicMaterialInstance(Slot);
	Out.Name = Name;
	for (int32 Act = 0; Act < FDuckArenaPart::Acts; ++Act) Out.Value[Act] = Values[FMath::Min(Act, Values.Num() - 1)];
}

/**
 * Stage 1. A garden of raked gravel in a pond. The low sun stands in the frame of a great red gate in the water.
 * Act 1: the sun sinks into the hills and the lanterns light up. Act 2: night, the moon rises in the gate, paper lanterns over the pond.
 */
void ADuckWorldBuilder::BuildShrineGarden()
{
	using namespace DuckArenas;
	const FVector Floor = BossArenaCenter - FVector(0., 0., 140.);
	auto Far = [](FDuckArenaPart* Part) { if (Part) Part->Mesh->SetCastShadow(false); return Part; };

	// Two rows of stone lanterns along the way from the bridge to the gate, and four more round the court
	const FVector2D Lanterns[] = {{-2450., 860.}, {-2450., -860.}, {-3550., 860.}, {-3550., -860.}, {4450., 1050.}, {4450., -1050.}, {2990., 1320.}, {2990., -1320.}, {-2990., 1900.}, {-2990., -1900.}};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Lanterns); ++I)
	{
		const FVector At(Lanterns[I], 0.);
		PaintArenaPiece(PlaceArenaPiece(TEXT("Lantern"), At, 17.f * I, FVector::OneVector, true), 0, TEXT("Glow"), {.12f, 1.f, 1.7f});
		if (I < 8 && I != 2 && I != 3) PlaceArenaLamp(At + FVector(0., 0., 330.), FLinearColor(1.f, .5f, .16f), 1700.f, {0.f, 9.f, 11.f});
	}
	// Boulders to hide behind, and wooden terraces above the fires on the ground
	for (const double Side : {-1., 1.})
	{
		for (const double End : {-1., 1.}) PlaceArenaPiece(TEXT("GardenRocks"), FVector(End * 1330., Side * 1780., 0.), End * 40. + Side * 75., FVector(1., 1., End == Side ? 1.1 : .85), true);
		PlaceArenaPiece(TEXT("TeaDeck"), FVector(0., Side * 4450., 0.), Side > 0. ? 0. : 180., FVector::OneVector, true);
		PlaceArenaLamp(FVector(0., Side * 5300., 520.), FLinearColor(1.f, .45f, .14f), 3000.f, {0.f, 7.f, 9.f});
	}

	// Cords of paper lanterns from pole to pole, open towards the bridge and the gate
	for (int32 I = 0; I < 12; ++I)
	{
		const double Angle = 15. + 30. * I;
		const bool bEnds = I == 5 || I == 11;
		PaintArenaPiece(Far(PlaceArenaPiece(bEnds ? TEXT("LanternPole") : TEXT("LanternString"), Polar(Angle, 5990.), Angle + 15., FVector(1., bEnds ? 1. : 1.062, 1.))), 0, TEXT("Glow"), {.15f, 1.f, 1.6f});
	}

	// Maples on the bank and on islets in the pond
	for (int32 I = 0; I < 16; ++I)
	{
		const double Angle = 11.25 + 22.5 * I + 5. * FMath::Sin(I * 2.7);
		if (FMath::Abs(FRotator::NormalizeAxis(Angle)) < 24. || FMath::Abs(FRotator::NormalizeAxis(Angle)) > 164.) continue;
		Far(PlaceArenaPiece(I % 3 == 1 ? TEXT("MapleGold") : TEXT("MapleRed"), Polar(Angle, 6060., -40.), 73. * I, FVector(1. + .28 * FMath::Abs(FMath::Sin(I * 1.7)))));
	}
	for (const FVector& Isle : {FVector(-31., 8300., 1.9), FVector(27., 9400., 2.3), FVector(66., 8800., 1.7), FVector(118., 9200., 2.2), FVector(-74., 9500., 2.1), FVector(-128., 8700., 1.8)})
	{
		Far(PlaceArenaPiece(TEXT("GardenRocks"), Polar(Isle.X, Isle.Y, -190.), Isle.X * 3., FVector(Isle.Z * 1.5, Isle.Z * 1.5, Isle.Z * .7)));
		Far(PlaceArenaPiece(Isle.Z > 2. ? TEXT("MapleRed") : TEXT("MapleGold"), Polar(Isle.X, Isle.Y, 60.), Isle.X, FVector(Isle.Z * .75)));
	}
	Far(PlaceArenaPiece(TEXT("Torii"), FVector(7100., 0., 0.)));
	PlaceArenaLamp(FVector(5900., 0., 1100.), FLinearColor(1.f, .5f, .2f), 3200.f, {0.f, 8.f, 16.f});
	Far(PlaceArenaPiece(TEXT("Torii"), FVector(-8300., 0., -60.), 0., FVector(.48)));
	Far(PlaceArenaPiece(TEXT("Bridge"), FVector(-7020., 0., -60.)));
	Far(PlaceArenaPiece(TEXT("Water"), FVector::ZeroVector));
	Far(PlaceArenaPiece(TEXT("Lilies"), FVector::ZeroVector));
	Far(PlaceArenaPiece(TEXT("Hills"), FVector::ZeroVector));
	Far(PlaceArenaPiece(TEXT("LeafFall"), FVector::ZeroVector));
	PaintArenaPiece(Far(PlaceArenaPiece(TEXT("Pagoda"), Polar(-29., 14500., 520.), 20.)), 0, TEXT("Glow"), {.2f, 1.1f, 1.8f});

	// Sun and moon as in a woodcut, far behind the gate
	auto Sky = [&](const TCHAR* Mesh, double Size, std::initializer_list<double> Heights)
	{
		FDuckArenaPart* Part = Far(PlaceArenaPiece(Mesh, FVector(30500., 0., *Heights.begin()), 0., FVector(Size)));
		int32 Act = 0;
		if (Part) for (const double Height : Heights)
		{
			FTransform At = Part->Pose[0].At;
			At.SetTranslation(Floor + FVector(30500., 0., Height));
			Part->From(Act++, At, 0.f, 2.8f, Height > -3900.);
		}
	};
	Sky(TEXT("SunDisc"), 1.45, {2850., 500., -4000.});
	Sky(TEXT("MoonDisc"), 1.2, {-4000., -4000., 3350.});
	if (FDuckArenaPart* Rising = Far(PlaceArenaPiece(TEXT("SkyLanterns"), FVector::ZeroVector)))
	{
		const FTransform Up = Rising->Pose[0].At;
		FTransform Below = Up;
		Below.AddToTranslation(FVector(0., 0., -4200.));
		Rising->From(0, Below, 0.f, 0.f, false);
		Rising->From(2, Up, .2f, 3.f);
	}
	Arena->Cues.Add({1, .2f, [this]() { ArenaSound(TEXT("SFX_LanternCast"), .9f, .7f); }});
	Arena->Cues.Add({1, .9f, [this]() { ArenaSound(TEXT("SFX_WardChime"), .7f, .8f); }});
	Arena->Cues.Add({2, .1f, [this]() { ArenaSound(TEXT("SFX_BellToll"), .8f, .8f, .6f); }});
	Arena->Cues.Add({2, 1.2f, [this]() { ArenaSound(TEXT("SFX_FoxFire"), .8f, .6f); }});

	FDuckSky Day;
	Day.SunRot = FRotator(-36.f, 38.f, 0.f);
	Day.SunIntensity = 6.5f;
	Day.SunColor = FLinearColor(1.f, .92f, .78f);
	Day.Rayleigh = FLinearColor(.06f, .28f, .85f);
	Day.MieScale = .003f;
	Day.SkyLum = FLinearColor(1.7f, 1.65f, 1.6f);
	Day.SkyLightIntensity = 1.9f;
	Day.SkyLightColor = FLinearColor(1.f, .86f, .74f);
	Day.FogDensity = .0045f;
	Day.FogFalloff = .05f;
	Day.FogStart = 9000.f;
	Day.FogMaxOpacity = .6f;
	Day.FogColor = FLinearColor(.80f, .52f, .34f);
	Day.FogDirColor = FLinearColor(1.f, .7f, .4f);
	Day.Bloom = .5f;
	Day.Vignette = .15f;
	Day.Exposure = .1f;
	FDuckSky Dusk = Day;
	Dusk.SunRot = FRotator(-24.f, 52.f, 0.f);
	Dusk.SunIntensity = 3.4f;
	Dusk.SunColor = FLinearColor(1.f, .56f, .46f);
	Dusk.Rayleigh = FLinearColor(.24f, .12f, .42f);
	Dusk.SkyLum = FLinearColor(.82f, .40f, .56f);
	Dusk.SkyLightIntensity = 1.5f;
	Dusk.SkyLightColor = FLinearColor(.86f, .56f, .82f);
	Dusk.FogColor = FLinearColor(.52f, .20f, .30f);
	Dusk.FogDirColor = FLinearColor(1.f, .42f, .25f);
	Dusk.Bloom = .65f;
	FDuckSky Night = Dusk;
	Night.SunRot = FRotator(-46.f, -146.f, 0.f);
	Night.SunIntensity = 2.6f;
	Night.SunColor = FLinearColor(.56f, .72f, 1.f);
	Night.Rayleigh = FLinearColor(.05f, .12f, .42f);
	Night.SkyLum = FLinearColor(.16f, .24f, .5f);
	Night.SkyLightIntensity = 1.25f;
	Night.SkyLightColor = FLinearColor(.42f, .56f, 1.f);
	Night.FogColor = FLinearColor(.05f, .09f, .24f);
	Night.FogDirColor = FLinearColor(.5f, .55f, .7f);
	Night.Vignette = .25f;
	Arena->Skies = {Day, Dusk, Night};
}

/**
 * Stage 2. A chessboard frozen into a lake. The king and the queen of the game, ducks both, stand in the ice beyond the exit.
 * Act 1: the watch towers fall outwards onto the lake, the light goes. Act 2: a blizzard below an aurora, light in the cracks of the ice.
 */
void ADuckWorldBuilder::BuildFrozenKeep()
{
	using namespace DuckArenas;
	const FVector Floor = BossArenaCenter - FVector(0., 0., 140.);
	auto Far = [](FDuckArenaPart* Part) { if (Part) Part->Mesh->SetCastShadow(false); return Part; };
	auto Hide = [](FDuckArenaPart* Part, int32 Act)
	{
		// Not there before this act
		if (!Part) return;
		const FTransform At = Part->Pose[0].At;
		Part->From(0, At, 0.f, 0.f, false);
		Part->From(Act, At, .3f, .2f);
	};

	// Pawns on guard at the edge of the board. The middle stays open for the charge of the rook.
	for (int32 I = 0; I < 8; ++I)
	{
		const double Angle = 24. + 45. * I - 3. * (I % 2);
		if (I == 2 || I == 5) PlaceArenaPiece(TEXT("PawnBroken"), Polar(Angle, 4550.), Angle + 70., FVector::OneVector, true);
		else PlaceArenaPiece(TEXT("Pawn"), Polar(Angle, 4700.), Angle, FVector::OneVector, true);
	}
	for (const double Side : {-1., 1.}) PlaceArenaPiece(TEXT("IceTerrace"), FVector(0., Side * 4250., 0.), Side > 0. ? 0. : 180., FVector::OneVector, true);

	for (int32 I = 0; I < 24; ++I) if (I % 12 != 0) Far(PlaceArenaPiece(TEXT("Rampart"), Polar(15. * I, 6030.), 15. * I));
	Far(PlaceArenaPiece(TEXT("IceKing"), FVector(8100., -2050., -260.), -14.));
	Far(PlaceArenaPiece(TEXT("IceQueen"), FVector(8100., 2050., -260.), 14.));
	for (const double X : {-32., 30., 74., 146., -70., -140.}) Far(PlaceArenaPiece(TEXT("Pawn"), Polar(X, 9800. + 20. * FMath::Abs(X), -300.), X, FVector(3.6)));

	// Each tower stands on its foot until it topples away from the board
	int32 Falls = 0;
	for (const double Angle : {52., 97., 139., -47., -95., -142.})
	{
		const float Start = .1f + .28f * Falls;
		if (FDuckArenaPart* Tower = Far(PlaceArenaPiece(TEXT("KeepTower"), Polar(Angle, 7350., -120.), Angle)))
		{
			FTransform Down = Tower->Pose[0].At;
			Down.SetRotation(FRotator(-84.f, Angle + 9.f * (Falls % 2 ? 1 : -1), 0.f).Quaternion());
			Down.AddToTranslation(FVector(0., 0., 130.));
			Tower->From(1, Down, Start, 1.5f, true, false, true);
		}
		const FVector Hit = Floor + Polar(Angle, 9000., -60.);
		Arena->Cues.Add({1, Start + 1.45f, [this, Hit, Falls]()
		{
			ArenaSound(Falls % 2 ? TEXT("SFX_StoneSlam") : TEXT("SFX_FrostShatter"), .75f, .6f + .05f * Falls, .5f);
			ADuckVfxBurst::SpawnBurst(GetWorld(), Hit, FLinearColor(.7f, .9f, 1.f), 300.f, 2600.f, 1.1f, EDuckVfxShape::ShockwaveRing);
		}});
		++Falls;
	}

	Far(PlaceArenaPiece(TEXT("Lake"), FVector::ZeroVector));
	Far(PlaceArenaPiece(TEXT("Peaks"), FVector::ZeroVector));
	Far(PlaceArenaPiece(TEXT("SnowFall"), FVector::ZeroVector));
	Hide(Far(PlaceArenaPiece(TEXT("Blizzard"), FVector::ZeroVector)), 2);
	FDuckArenaPart* Cracks = Far(PlaceArenaPiece(TEXT("IceCracks"), FVector::ZeroVector));
	PaintArenaPiece(Cracks, 0, TEXT("Glow"), {0.f, .1f, 1.f});
	Hide(Cracks, 1);
	FDuckArenaPart* Aurora = Far(PlaceArenaPiece(TEXT("Aurora"), FVector::ZeroVector));
	PaintArenaPiece(Aurora, 0, TEXT("Fade"), {0.f, .25f, 1.f});
	Hide(Aurora, 1);
	for (const double Side : {-1., 1.}) PlaceArenaLamp(FVector(6300., Side * 1900., 1900.), FLinearColor(.35f, .85f, 1.f), 4200.f, {0.f, 3.f, 11.f});
	Arena->Cues.Add({2, .1f, [this]() { ArenaSound(TEXT("SFX_GaleCast"), 1.f, .6f, .7f); }});
	Arena->Cues.Add({2, .8f, [this]() { ArenaSound(TEXT("SFX_FrostBreath"), .9f, .6f); }});

	FDuckSky Day;
	Day.SunRot = FRotator(-28.f, 52.f, 0.f);
	Day.SunIntensity = 5.6f;
	Day.SunColor = FLinearColor(1.f, .86f, .72f);
	Day.Rayleigh = FLinearColor(.08f, .26f, .62f);
	Day.MieScale = .004f;
	Day.SkyLum = FLinearColor(1.25f, 1.4f, 1.6f);
	Day.SkyLightIntensity = 1.5f;
	Day.SkyLightColor = FLinearColor(.66f, .82f, 1.f);
	Day.FogDensity = .005f;
	Day.FogFalloff = .05f;
	Day.FogStart = 8000.f;
	Day.FogMaxOpacity = .6f;
	Day.FogColor = FLinearColor(.50f, .68f, .84f);
	Day.FogDirColor = FLinearColor(1.f, .82f, .66f);
	Day.Bloom = .5f;
	Day.Vignette = .15f;
	FDuckSky Dusk = Day;
	Dusk.SunRot = FRotator(-20.f, 78.f, 0.f);
	Dusk.SunIntensity = 3.2f;
	Dusk.SunColor = FLinearColor(1.f, .62f, .62f);
	Dusk.Rayleigh = FLinearColor(.16f, .14f, .46f);
	Dusk.SkyLum = FLinearColor(.72f, .62f, .95f);
	Dusk.SkyLightIntensity = 1.35f;
	Dusk.SkyLightColor = FLinearColor(.62f, .64f, 1.f);
	Dusk.FogDensity = .007f;
	Dusk.FogColor = FLinearColor(.36f, .32f, .58f);
	Dusk.FogDirColor = FLinearColor(1.f, .55f, .55f);
	FDuckSky Night = Dusk;
	Night.SunRot = FRotator(-44.f, -150.f, 0.f);
	Night.SunIntensity = 2.3f;
	Night.SunColor = FLinearColor(.55f, .85f, 1.f);
	Night.Rayleigh = FLinearColor(.03f, .10f, .30f);
	Night.SkyLum = FLinearColor(.12f, .24f, .42f);
	Night.SkyLightColor = FLinearColor(.38f, .74f, 1.f);
	Night.FogDensity = .010f;
	Night.FogStart = 5500.f;
	Night.FogColor = FLinearColor(.06f, .16f, .28f);
	Night.FogDirColor = FLinearColor(.3f, .6f, .6f);
	Night.Bloom = .65f;
	Night.Vignette = .25f;
	Arena->Skies = {Day, Dusk, Night};
}

/**
 * Stage 4. A volcanic foundry carved into a caldera floor, with an iron duck head furnace pouring magma past the exit.
 * Act 0: dry basalt channels in smoky amber twilight. Act 1: molten lava fills the sunken rings and spokes.
 * Act 2: the foundry roars to a caldera inferno as lava surges nearly brim-full.
 */
void ADuckWorldBuilder::BuildLavaForge()
{
	using namespace DuckArenas;
	const FVector Floor = BossArenaCenter - FVector(0., 0., 140.);
	auto Far = [](FDuckArenaPart* Part) { if (Part) Part->Mesh->SetCastShadow(false); return Part; };

	// Rising lava disc. Dedicated servers keep it too so IsArenaDeadly matches every machine.
	if (FDuckArenaPart* Lava = Far(PlaceArenaPiece(TEXT("ForgeLava"), FVector(0., 0., -105.), 0.f, FVector::OneVector, false, true)))
	{
		Arena->Lava = Lava->Mesh;
		const FTransform Dry = Lava->Pose[0].At;
		FTransform Low = Dry;
		Low.SetTranslation(Floor + FVector(0., 0., -50.));
		FTransform High = Dry;
		High.SetTranslation(Floor + FVector(0., 0., -12.));
		Lava->From(0, Dry, 0.f, 0.f, false);
		Lava->From(1, Low, .2f, 2.f, true);
		Lava->From(2, High, .2f, 2.f, true);
		PaintArenaPiece(Lava, 0, TEXT("Glow"), {.5f, 1.f, 1.65f});
	}

	// Four walkable basalt islands between the inner (15 m) and outer (42 m) channels, clear of spokes, bridges and helpers.
	for (const double Angle : {68., 112., 248., 292.})
		PlaceArenaPiece(TEXT("ForgeIsland"), Polar(Angle, 2850.), float(Angle + 90.), FVector::OneVector, true);

	// Giant iron anvils for cover: four on the mid-band off the spine and helpers, four on the outer band behind the islands.
	for (const double Angle : {22., 158., 202., 338.})
		PlaceArenaPiece(TEXT("ForgeAnvil"), Polar(Angle, 2950.), float(Angle + 90.), FVector::OneVector, true);
	for (const double Angle : {68., 112., 248., 292.})
		PlaceArenaPiece(TEXT("ForgeAnvil"), Polar(Angle, 4950.), float(Angle + 90.), FVector::OneVector, true);

	// Signature iron duck head furnace and molten lava curtain behind the exit.
	PaintArenaPiece(Far(PlaceArenaPiece(TEXT("ForgeDuckHead"), FVector(7600., 0., -100.), 0.f)), 0, TEXT("Glow"), {.7f, 1.2f, 1.8f});
	PaintArenaPiece(Far(PlaceArenaPiece(TEXT("ForgePour"), FVector(7600., 0., -100.), 0.f)), 0, TEXT("Glow"), {.8f, 1.3f, 1.9f});
	PlaceArenaLamp(FVector(6300., 0., 900.), FLinearColor(1.f, .44f, .10f), 5500.f, {8.f, 14.f, 22.f});
	PlaceArenaLamp(FVector(5200., 0., 400.), FLinearColor(1.f, .34f, .06f), 4600.f, {8.f, 14.f, 22.f});
	for (const double Side : {-1., 1.})
		PlaceArenaLamp(FVector(0., Side * 4600., 650.), FLinearColor(1.f, .38f, .08f), 4200.f, {2.f, 7.f, 13.f});

	// Ten foundry chimney pillars around the perimeter, leaving the 0 and 180 degree sightlines open.
	for (const double Angle : {26., 62., 98., 134., 162., -26., -62., -98., -134., -162.})
		PaintArenaPiece(Far(PlaceArenaPiece(TEXT("ForgePillar"), Polar(Angle, 6050.), float(Angle + 180.))), 0, TEXT("Glow"), {.4f, 1.f, 1.7f});

	// Four overhead iron foundry chain arcs slung between outer chimneys.
	for (const FVector2D& Span : {FVector2D(26., 62.), FVector2D(-62., -26.), FVector2D(134., 162.), FVector2D(-162., -134.)})
	{
		const FVector P0 = Polar(Span.X, 6050., 1450.);
		const FVector P1 = Polar(Span.Y, 6050., 1450.);
		const FVector Mid = (P0 + P1) * .5;
		const float Yaw = float((P1 - P0).Rotation().Yaw - 90.);
		const double Length = FVector::Dist2D(P0, P1);
		Far(PlaceArenaPiece(TEXT("ForgeChain"), Mid, Yaw, FVector(1., Length / 2800., 1.)));
	}

	Far(PlaceArenaPiece(TEXT("ForgeCrater"), FVector::ZeroVector));
	Far(PlaceArenaPiece(TEXT("ForgeEmbers"), FVector::ZeroVector));

	// Lava surge audio, camera shake and molten trough bursts across Acts 1 and 2.
	const FVector Trough = Floor + FVector(5600., 0., 20.);
	Arena->Cues.Add({1, .15f, [this, Trough]()
	{
		ArenaSound(TEXT("SFX_StoneSlam"), .85f, .5f, 1.1f);
		ADuckVfxBurst::SpawnBurst(GetWorld(), Trough, FLinearColor(1.f, .42f, .08f), 260.f, 2200.f, 1.f, EDuckVfxShape::ShockwaveRing);
	}});
	Arena->Cues.Add({1, .45f, [this]() { ArenaSound(TEXT("SFX_MagmaSplash"), .9f, .65f); }});
	Arena->Cues.Add({1, 1.1f, [this]() { ArenaSound(TEXT("SFX_EmberCast"), .75f, .7f); }});
	Arena->Cues.Add({2, .1f, [this, Trough]()
	{
		ArenaSound(TEXT("SFX_BorerErupt"), .95f, .55f, 1.6f);
		ADuckVfxBurst::SpawnBurst(GetWorld(), Trough, FLinearColor(1.f, .28f, .04f), 320.f, 2800.f, 1.1f, EDuckVfxShape::ShockwaveRing);
	}});
	Arena->Cues.Add({2, .5f, [this]() { ArenaSound(TEXT("SFX_FireBurst"), .9f, .6f, .9f); }});
	Arena->Cues.Add({2, 1.2f, [this]() { ArenaSound(TEXT("SFX_MagmaSplash"), .95f, .55f); }});

	// Three distinct volcanic moods that keep basalt and Caldera's cyan attack warnings crisp and readable.
	FDuckSky Smoldering;
	Smoldering.SunRot = FRotator(-32.f, 42.f, 0.f);
	Smoldering.SunIntensity = 4.8f;
	Smoldering.SunColor = FLinearColor(1.f, .78f, .52f);
	Smoldering.Rayleigh = FLinearColor(.26f, .14f, .10f);
	Smoldering.MieScale = .012f;
	Smoldering.SkyLum = FLinearColor(.92f, .48f, .24f);
	Smoldering.SkyLightIntensity = 1.65f;
	Smoldering.SkyLightColor = FLinearColor(.88f, .64f, .46f);
	Smoldering.FogDensity = .0055f;
	Smoldering.FogFalloff = .05f;
	Smoldering.FogStart = 7800.f;
	Smoldering.FogMaxOpacity = .68f;
	Smoldering.FogColor = FLinearColor(.36f, .18f, .12f);
	Smoldering.FogDirColor = FLinearColor(1.f, .54f, .22f);
	Smoldering.Bloom = .55f;
	Smoldering.Vignette = .18f;
	Smoldering.Exposure = .05f;
	FDuckSky Furnace = Smoldering;
	Furnace.SunRot = FRotator(-24.f, 22.f, 0.f);
	Furnace.SunIntensity = 3.8f;
	Furnace.SunColor = FLinearColor(1.f, .58f, .26f);
	Furnace.Rayleigh = FLinearColor(.32f, .10f, .06f);
	Furnace.MieScale = .016f;
	Furnace.SkyLum = FLinearColor(.78f, .28f, .10f);
	Furnace.SkyLightIntensity = 1.55f;
	Furnace.SkyLightColor = FLinearColor(.95f, .52f, .28f);
	Furnace.FogDensity = .0075f;
	Furnace.FogStart = 6200.f;
	Furnace.FogMaxOpacity = .75f;
	Furnace.FogColor = FLinearColor(.38f, .12f, .06f);
	Furnace.FogDirColor = FLinearColor(1.f, .42f, .10f);
	Furnace.Bloom = .68f;
	Furnace.Vignette = .24f;
	FDuckSky Inferno = Furnace;
	Inferno.SunRot = FRotator(-18.f, 8.f, 0.f);
	Inferno.SunIntensity = 3.4f;
	Inferno.SunColor = FLinearColor(1.f, .44f, .16f);
	Inferno.Rayleigh = FLinearColor(.36f, .06f, .04f);
	Inferno.MieScale = .020f;
	Inferno.SkyLum = FLinearColor(.68f, .16f, .06f);
	Inferno.SkyLightIntensity = 1.50f;
	Inferno.SkyLightColor = FLinearColor(1.f, .44f, .22f);
	Inferno.FogDensity = .0090f;
	Inferno.FogStart = 5200.f;
	Inferno.FogMaxOpacity = .80f;
	Inferno.FogColor = FLinearColor(.34f, .07f, .04f);
	Inferno.FogDirColor = FLinearColor(1.f, .34f, .08f);
	Inferno.Bloom = .75f;
	Inferno.Vignette = .28f;
	Inferno.Exposure = .08f;
	Arena->Skies = {Smoldering, Furnace, Inferno};
}

/**
 * Stage 5. A crow of stone as high as a tower holds the cage of the Golden Egg in its beak and spreads its wings round the end of
 * the hall. The flagstones run out from under the cage like rays. Act 1: the chandeliers fall, the wind rises. Act 2: a wall of
 * storm closes in. Act 3: walls and wings fall away and the morning stands behind the crow.
 */
void ADuckWorldBuilder::BuildCrowHall()
{
	using namespace DuckArenas;
	const FVector Floor = BossArenaCenter - FVector(0., 0., 140.);
	auto Far = [](FDuckArenaPart* Part) { if (Part) Part->Mesh->SetCastShadow(false); return Part; };
	// Falls out of the world when the night is over
	auto Collapse = [](FDuckArenaPart* Part, const FVector& Outward, float Start)
	{
		if (!Part) return;
		FTransform Gone = Part->Pose[2].At;
		Gone.SetRotation(FQuat(FVector::CrossProduct(FVector::UpVector, Outward), FMath::DegreesToRadians(34.)) * Gone.GetRotation());
		Gone.AddToTranslation(Outward * 2600. - FVector(0., 0., 5200.));
		Part->From(3, Gone, Start, 2.1f, false, false, true);
	};

	Far(PlaceArenaPiece(TEXT("HallSteps"), FVector::ZeroVector, 0.f, FVector::OneVector, true));
	Far(PlaceArenaPiece(TEXT("Crow"), FVector::ZeroVector));
	for (const double Side : {1., -1.}) Collapse(Far(PlaceArenaPiece(TEXT("CrowWing"), FVector::ZeroVector, 0.f, FVector(1., Side, 1.))), Polar(Side * 42., 1.), .5f);

	// Walls from wing to wing
	for (int32 I = 0; I < 11; ++I)
	{
		const double Angle = 80. + 20. * I;
		const bool bBroken = I == 1 || I == 4 || I == 7 || I == 9;
		Collapse(Far(PlaceArenaPiece(bBroken ? TEXT("HallWallBroken") : TEXT("HallWall"), Polar(Angle, 6130.), Angle + 180.)), Polar(Angle, 1.), .15f + .11f * FMath::Abs(5 - I));
		if (I == 10) continue;
		FDuckArenaPart* Banner = Far(PlaceArenaPiece(TEXT("HallBanner"), Polar(Angle + 10., 5790., 1560. - 260. * (I % 2)), Angle + 190.));
		PaintArenaPiece(Banner, 1, TEXT("Wind"), {.5f, 1.5f, 2.1f, .2f});
		Collapse(Banner, Polar(Angle + 10., 1.), .15f + .11f * FMath::Abs(5 - I));
	}
	for (const FVector& Perch : GetPerches()) PlaceArenaPiece(TEXT("HallPier"), FVector(Perch - BossArenaCenter) * FVector(1., 1., 0.), 0.f, FVector::OneVector, true);

	// The throne under the cage, guards along the walls, bowls of fire along the carpet
	PlaceArenaPiece(TEXT("Throne"), FVector(ThroneX, 0., 0.), 0.f, FVector::OneVector, true);
	for (const double Angle : {72., 98., 124., 150., 210., 236., 262., 288.}) PlaceArenaPiece(TEXT("CrowGuard"), Polar(Angle, 5250.), Angle + 180., FVector::OneVector, true);
	for (const double X : {-3250., -2450., 2450., 3250.})
	{
		for (const double Side : {-1., 1.}) PlaceArenaPiece(TEXT("HallBrazier"), FVector(X, Side * 780., 0.), Side * 90.f, FVector::OneVector, true);
		PlaceArenaLamp(FVector(X, 0., 420.), FLinearColor(1.f, .36f, .10f), 1900.f, {7.f, 6.f, 6.f, 3.f});
	}
	PlaceArenaLamp(FVector(ThroneX - 420., 0., 330.), FLinearColor(1.f, .07f, .12f), 1100.f, {5.f, 3.f, 3.f, 0.f});

	// Four chandeliers hang from the ribs of the lost roof
	int32 Number = 0;
	for (const double X : {-1150., 1150.}) for (const double Side : {-1., 1.})
	{
		const FVector Spot(X, Side * 2100., 0.);
		const float Falls = .55f + .22f * Number++;
		Collapse(Far(PlaceArenaPiece(TEXT("HallRib"), FVector(X, Side * 5900., 0.), Side * -90.)), FVector(0., Side, 0.), .3f);
		const float Hung = 1020.f;
		if (FDuckArenaPart* Lamp = PlaceArenaPiece(TEXT("Chandelier"), Spot + FVector(0., 0., Hung), 20.f * Number))
		{
			FTransform Down = Lamp->Pose[0].At;
			Down.SetTranslation(Floor + Spot + FVector(0., 0., 60.));
			Lamp->From(1, Down, Falls, .7f, false, false, true);
		}
		if (FDuckArenaPart* Chain = Far(PlaceArenaPiece(TEXT("HallChain"), Spot + FVector(0., 0., Hung + 440.), 0.f, FVector(1., 1., 1.32))))
		{
			FTransform Down = Chain->Pose[0].At;
			Down.AddToTranslation(FVector(0., 0., -1400.));
			Chain->From(1, Down, Falls, .7f, false, false, true);
		}
		// The heap lies under the floor until the chandelier lands on it
		if (FDuckArenaPart* Heap = PlaceArenaPiece(TEXT("ChandelierFallen"), Spot, 47.f * Number, FVector::OneVector, false, true))
		{
			const FTransform Lies = Heap->Pose[0].At;
			FTransform Below = Lies;
			Below.AddToTranslation(FVector(0., 0., -400.));
			Heap->From(0, Below, 0.f, 0.f, false);
			Heap->From(1, Lies, Falls + .62f, .08f, true, true);
		}
		PlaceArenaLamp(Spot + FVector(0., 0., Hung + 60.), FLinearColor(1.f, .58f, .22f), 2300.f, {9.f, 0.f});
		Arena->Cues.Add({1, 0.f, [this, Floor, Spot, Falls]()
		{
			// The circle lasts as long as its owner lives
			auto* Circle = ADuckVfxBurst::SpawnBurst(GetWorld(), Floor + Spot + FVector(0., 0., 5.), FLinearColor(1.f, .5f, .12f), 300.f, 300.f, Falls + .68f, EDuckVfxShape::GroundWarning);
			if (Circle) Circle->SetOwner(UGameplayStatics::GetPlayerPawn(this, 0));
		}});
		Arena->Cues.Add({1, Falls + .68f, [this, Floor, Spot, Number]()
		{
			ADuckVfxBurst::SpawnBurst(GetWorld(), Floor + Spot + FVector(0., 0., 40.), FLinearColor(1.f, .62f, .25f), 120.f, 720.f, .6f, EDuckVfxShape::ShockwaveRing);
			ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_CritExplosion.NS_CritExplosion"), Floor + Spot + FVector(0., 0., 90.), FRotator::ZeroRotator, FVector(3.f));
			ArenaSound(TEXT("SFX_StoneSlam"), .7f, .8f + .07f * Number, 1.6f);
			ArenaSound(TEXT("SFX_RuneBreak"), .45f, .7f, 0.f);
		}});
	}

	// The storm waits beyond the walls and closes in to 34 m. A server without a screen needs it too: it says where the ground is deadly.
	if (FDuckArenaPart* Storm = PlaceArenaPiece(TEXT("StormRing"), FVector::ZeroVector, 0.f, FVector(5.9, 5.9, .8), false, true))
	{
		Arena->Storm = Storm->Mesh;
		Storm->Mesh->SetCastShadow(false);
		const FTransform Wide = Storm->Pose[0].At;
		FTransform Near = Wide;
		Near.SetScale3D(FVector(StormRadius / StormMesh, StormRadius / StormMesh, 1.));
		Storm->From(0, Wide, 0.f, 0.f, false);
		Storm->From(2, Near, .2f, 2.8f, true);
		Storm->From(3, Wide, 0.f, 1.6f, false);
		PaintArenaPiece(Storm, 0, TEXT("Fade"), {0.f, 0.f, 1.f, 0.f});
	}
	Arena->Cues.Add({1, 0.f, [this]() { ArenaSound(TEXT("SFX_GaleCast"), .9f, .6f, 0.f); }});
	Arena->Cues.Add({2, 0.f, [this]() { ArenaSound(TEXT("SFX_GaleCast"), 1.f, .45f, 1.2f); ArenaSound(TEXT("SFX_ShadowCast"), .8f, .6f, 0.f); }});
	Arena->Cues.Add({3, .3f, [this]() { ArenaSound(TEXT("SFX_StoneSlam"), .9f, .5f, 2.f); }});
	Arena->Cues.Add({3, 1.5f, [this]() { ArenaSound(TEXT("SFX_WardChime"), .8f, .6f, 0.f); }});

	if (FDuckArenaPart* Clouds = PlaceArenaPiece(TEXT("CloudSea"), FVector::ZeroVector)) Clouds->Mesh->SetCastShadow(false);
	// The towers of the spire, seen through the windows and over the broken walls
	for (int32 I = 0; I < 10; ++I)
	{
		const double Angle = 78. + I * 22.7, Size = 1.15 + .55 * FMath::Abs(FMath::Sin(I * 2.1));
		if (FDuckArenaPart* Tower = PlaceArenaPiece(TEXT("HallSpires"), Polar(Angle, 12500. + 3800. * FMath::Abs(FMath::Sin(I * 1.3)), -900.), Angle + 180., FVector(Size))) Tower->Mesh->SetCastShadow(false);
	}
	for (const double Angle : {-52., -33., 31., 54.})
		if (FDuckArenaPart* Tower = PlaceArenaPiece(TEXT("HallSpires"), Polar(Angle, 19000., -2600.), Angle + 180., FVector(1.3))) Tower->Mesh->SetCastShadow(false);

	// The egg is the sun of the hall
	PlaceArenaLamp(FVector(4250., 0., 900.), FLinearColor(1.f, .62f, .24f), 7000.f, {19.f, 17.f, 15.f, 30.f});
	PlaceArenaLamp(FVector(0., 0., 1500.), FLinearColor(.45f, .25f, 1.f), 5200.f, {0.f, 0.f, 9.f, 0.f});

	// Night with a violet sky. The moon comes from behind the party and shows the crow, the egg warms its breast.
	FDuckSky Night;
	Night.SunRot = FRotator(-50.f, 28.f, 0.f);
	Night.SunIntensity = 3.6f;
	Night.SunColor = FLinearColor(.66f, .66f, 1.f);
	Night.Rayleigh = FLinearColor(.16f, .09f, .42f);
	Night.MieScale = .02f;
	Night.SkyLum = FLinearColor(.30f, .20f, .52f);
	Night.SkyLightIntensity = 1.5f;
	Night.SkyLightColor = FLinearColor(.56f, .48f, .9f);
	Night.FogDensity = .0085f;
	Night.FogFalloff = .05f;
	Night.FogStart = 5200.f;
	Night.FogMaxOpacity = .85f;
	Night.FogColor = FLinearColor(.17f, .10f, .34f);
	Night.FogDirColor = FLinearColor(.5f, .3f, .8f);
	Night.Bloom = .7f;
	Night.Vignette = .42f;
	Night.Exposure = .1f;
	FDuckSky Gale = Night;
	Gale.SunIntensity = 3.2f;
	Gale.SunColor = FLinearColor(.5f, .7f, 1.f);
	Gale.SkyLum = FLinearColor(.16f, .2f, .42f);
	Gale.SkyLightColor = FLinearColor(.4f, .5f, .95f);
	Gale.FogColor = FLinearColor(.08f, .11f, .28f);
	FDuckSky Eclipse = Gale;
	Eclipse.SunIntensity = 2.4f;
	Eclipse.SunColor = FLinearColor(.72f, .5f, 1.f);
	Eclipse.SkyLum = FLinearColor(.16f, .06f, .36f);
	Eclipse.SkyLightColor = FLinearColor(.56f, .34f, 1.f);
	Eclipse.FogColor = FLinearColor(.12f, .04f, .26f);
	FDuckSky Dawn;
	Dawn.SunRot = FRotator(-15.f, -160.f, 0.f);
	Dawn.SunIntensity = 7.f;
	Dawn.SunColor = FLinearColor(1.f, .84f, .74f);
	Dawn.Rayleigh = FLinearColor(.16f, .22f, .75f);
	Dawn.MieScale = .003f;
	Dawn.SkyLum = FLinearColor(1.15f, .62f, .85f);
	Dawn.SkyLightIntensity = 2.6f;
	Dawn.SkyLightColor = FLinearColor(1.f, .76f, .82f);
	Dawn.FogDensity = .0045f;
	Dawn.FogFalloff = .07f;
	Dawn.FogStart = 7000.f;
	Dawn.FogMaxOpacity = .5f;
	Dawn.FogColor = FLinearColor(.78f, .42f, .52f);
	Dawn.FogDirColor = FLinearColor(1.f, .60f, .34f);
	Dawn.Bloom = .7f;
	Dawn.Vignette = .15f;
	Dawn.Exposure = .1f;
	Arena->Skies = {Night, Gale, Eclipse, Dawn};
}
