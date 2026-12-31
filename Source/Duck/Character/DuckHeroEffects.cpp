#include "Character/DuckHeroEffects.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckMusicSubsystem.h"
#include "Engine/StaticMesh.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"

namespace DuckHeroParts
{
	const TCHAR* ShieldMaterial = TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield");
	const TCHAR* EmissiveMaterial = TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive");
	const TCHAR* Cylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* Cone = TEXT("/Engine/BasicShapes/Cone.Cone");
	const TCHAR* Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	const FLinearColor Plasma(0.20f, 0.92f, 1.f);
	const FLinearColor Furnace(1.f, 0.56f, 0.12f);
	const FLinearColor FurnaceLit(1.f, 0.72f, 0.28f);
	// The see-through glow around the fist. Deep, because light behind it washes it out.
	const FLinearColor Ember(1.f, 0.24f, 0.02f);
	const FLinearColor EmberLit(1.7f, 0.4f, 0.03f);
	const FLinearColor Aegis(1.f, 0.5f, 0.03f);
}

UDuckHeroEffects::UDuckHeroEffects()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

UStaticMeshComponent* UDuckHeroEffects::MakePart(const TCHAR* Mesh, const TCHAR* Material, const FLinearColor& Color, float Opacity)
{
	AActor* Owner = GetOwner();
	UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(Owner);
	Part->SetupAttachment(Owner->GetRootComponent());
	Part->SetUsingAbsoluteLocation(true);
	Part->SetUsingAbsoluteRotation(true);
	Part->SetUsingAbsoluteScale(true);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCastShadow(false);
	Part->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Mesh));
	Part->RegisterComponent();
	if (UMaterialInstanceDynamic* Paint = Part->CreateDynamicMaterialInstance(0, LoadObject<UMaterialInterface>(nullptr, Material)))
	{
		Paint->SetVectorParameterValue(TEXT("ShieldColor"), Color);
		Paint->SetScalarParameterValue(TEXT("OpacityScale"), Opacity);
		Paint->SetScalarParameterValue(TEXT("PulseSpeed"), 3.f);
		Paint->SetScalarParameterValue(TEXT("RimPower"), 2.2f);
		Paint->SetVectorParameterValue(TEXT("Color"), Color);
		Paint->SetVectorParameterValue(TEXT("EmissiveColor"), Color * 5.f);
	}
	Part->SetVisibility(false);
	return Part;
}

void UDuckHeroEffects::SetPart(UStaticMeshComponent* Part, bool bShow)
{
	if (Part && Part->IsVisible() != bShow) Part->SetVisibility(bShow);
}

void UDuckHeroEffects::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	ADuckPlayerCharacter* Duck = Cast<ADuckPlayerCharacter>(GetOwner());
	if (!Duck || GetNetMode() == NM_DedicatedServer) return;

	const EDuckMove Move = Duck->IsDead() ? EDuckMove::None : Duck->GetShownMove();
	MoveAge = Move == LastMove ? MoveAge + DeltaTime : 0.f;
	UpdateHook(*Duck, Move == EDuckMove::Hook);
	UpdatePunch(*Duck, Move, DeltaTime);
	UpdateTrail(*Duck, Move, DeltaTime);
	UpdateShine(*Duck, DeltaTime);
	LastMove = Move;
}

void UDuckHeroEffects::UpdateHook(const ADuckPlayerCharacter& Duck, bool bShow)
{
	if (bShow && !Cable)
	{
		Cable = MakePart(DuckHeroParts::Cylinder, DuckHeroParts::EmissiveMaterial, DuckHeroParts::Plasma, 1.f);
		Claw = MakePart(DuckHeroParts::Cone, DuckHeroParts::EmissiveMaterial, DuckHeroParts::Furnace, 1.f);
	}
	SetPart(Cable, bShow);
	SetPart(Claw, bShow);
	if (!bShow) return;

	const FVector Hand = Duck.GetActorLocation() + Duck.GetActorQuat().RotateVector(FVector(34.f, 34.f, 18.f));
	const FVector Anchor = Duck.GetShownHookPoint();
	const FVector Line = Anchor - Hand;
	const float Length = Line.Size();
	if (Length < 1.f) return;
	const FVector Along = Line / Length;
	// The claw shoots out first and the cable pays out behind it.
	const float Reached = FMath::Min(1.f, MoveAge / 0.07f);
	const FQuat Turn = FQuat::FindBetweenNormals(FVector::UpVector, Along);
	const float Width = 0.045f + 0.015f * FMath::Sin(GetWorld()->GetTimeSeconds() * 34.f);
	Cable->SetWorldTransform(FTransform(Turn, Hand + Line * Reached * 0.5f, FVector(Width, Width, Length * Reached / 100.f)));
	Claw->SetWorldTransform(FTransform(Turn, Hand + Line * Reached, FVector(0.26f, 0.26f, 0.34f)));
}

void UDuckHeroEffects::UpdatePunch(const ADuckPlayerCharacter& Duck, EDuckMove Move, float DeltaTime)
{
	const bool bCharging = Duck.IsShownChargingPunch(), bFlying = Move == EDuckMove::Punch;
	const float Power = Duck.GetShownPunchScore();
	PunchPower = bCharging || bFlying ? FMath::FInterpTo(PunchPower, Power, DeltaTime, bFlying ? 30.f : 9.f) : 0.f;

	// Both the pitch and the loudness follow the speed, up and down.
	HumPitch = bCharging ? FMath::Lerp(0.6f, 1.9f, PunchPower) : 0.f;
	if (bCharging && !Hum)
	{
		if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_PunchHum.SFX_PunchHum")))
		{
			Hum = NewObject<UAudioComponent>(GetOwner());
			Hum->bAutoActivate = false;
			Hum->bAutoDestroy = false;
			Hum->SetupAttachment(GetOwner()->GetRootComponent());
			Hum->SetSound(Sound);
			Hum->AttenuationSettings = UDuckCombatJuiceComponent::GetWorldFalloff();
			Hum->RegisterComponent();
		}
	}
	if (Hum && bCharging)
	{
		Hum->SetPitchMultiplier(HumPitch);
		Hum->SetVolumeMultiplier(FMath::Lerp(0.28f, 1.f, PunchPower) * UDuckMusicSubsystem::GetGlobalSfxVolume());
		if (!Hum->IsPlaying()) Hum->Play();
	}
	else if (Hum && Hum->IsPlaying()) Hum->FadeOut(0.06f, 0.f);

	// A bright knock the moment there is no more to gain
	const bool bFull = bCharging && Power >= (bPunchFull ? 0.9f : 1.f);
	if (bFull && !bPunchFull)
	{
		UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), TEXT("/Game/Duck/Audio/SFX_PunchFull.SFX_PunchFull"), Duck.GetActorLocation(), 0.8f, 1.f, 0.f);
		ADuckVfxBurst::SpawnBurst(GetWorld(), Duck.GetActorLocation(), DuckHeroParts::FurnaceLit, 40.f, 210.f, 0.22f, EDuckVfxShape::ShockwaveRing);
	}
	bPunchFull = bFull;

	const bool bShow = bCharging || bFlying;
	if (bShow && !Glow)
	{
		Glow = MakePart(DuckHeroParts::Sphere, DuckHeroParts::ShieldMaterial, DuckHeroParts::Furnace, 1.1f);
		GlowPaint = Cast<UMaterialInstanceDynamic>(Glow->GetMaterial(0));
	}
	SetPart(Glow, bShow);
	if (!bShow) return;

	// A dash or a dive throws the arm forward, so the glow goes with it.
	const bool bAhead = Move != EDuckMove::None;
	const FVector Ahead = bAhead ? Duck.GetVelocity().GetSafeNormal() : Duck.GetActorForwardVector();
	const FVector Fist = Duck.GetActorLocation() + Duck.GetActorQuat().RotateVector(bAhead ? FVector(0.f, 14.f, 4.f) : FVector(-26.f, 46.f, 14.f))
		+ (bAhead ? Ahead * 74.f : FVector::ZeroVector);
	const float Size = FMath::Lerp(0.36f, 1.5f, PunchPower) * (1.f + (0.03f + 0.05f * PunchPower) * FMath::Sin(GetWorld()->GetTimeSeconds() * 30.f));
	const FQuat Turn = FQuat::FindBetweenNormals(FVector::UpVector, Ahead.IsNearlyZero() ? FVector::UpVector : Ahead);
	Glow->SetWorldTransform(FTransform(Turn, Fist, bFlying ? FVector(Size, Size, Size * 1.7f) : FVector(Size)));
	if (GlowPaint) GlowPaint->SetVectorParameterValue(TEXT("ShieldColor"), FMath::Lerp(DuckHeroParts::Ember, DuckHeroParts::EmberLit, PunchPower));
}

void UDuckHeroEffects::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Hum) Hum->Stop();
	Super::EndPlay(Reason);
}

void UDuckHeroEffects::UpdateTrail(const ADuckPlayerCharacter& Duck, EDuckMove Move, float DeltaTime)
{
	UWorld* World = GetWorld();
	const FVector Body = Duck.GetActorLocation();
	const bool bTrail = Move == EDuckMove::Punch || Move == EDuckMove::Dive || Move == EDuckMove::Burst || Move == EDuckMove::Hook || Move == EDuckMove::Flight;
	TrailTimer -= DeltaTime;
	if (bTrail && TrailTimer <= 0.f)
	{
		const FVector Back = Body - Duck.GetVelocity() * 0.045f;
		TrailTimer = 0.035f;
		const bool bHot = Move == EDuckMove::Punch || Move == EDuckMove::Dive;
		ADuckVfxBurst::SpawnBeam(World, Back, Body, bHot ? DuckHeroParts::Furnace : DuckHeroParts::Plasma, bHot ? 42.f : 20.f, bHot ? 0.24f : 0.16f);
	}

	const bool bHover = Duck.IsShownHovering();
	HoverTimer -= DeltaTime;
	if (bHover && HoverTimer <= 0.f)
	{
		HoverTimer = 0.11f;
		const FVector Feet = Body - FVector(0.f, 0.f, 92.f);
		for (const float Side : {-15.f, 15.f})
		{
			const FVector Jet = Feet + Duck.GetActorRightVector() * Side;
			ADuckVfxBurst::SpawnBeam(World, Jet, Jet - FVector(0.f, 0.f, 58.f), FLinearColor(1.f, 0.62f, 0.18f), 15.f, 0.15f);
		}
	}
}

void UDuckHeroEffects::UpdateShine(ADuckPlayerCharacter& Duck, float DeltaTime)
{
	const UDuckAbilitySystemComponent* ASC = Duck.GetDuckASC();
	const bool bSafe = ASC && !Duck.IsDead() && !Duck.IsHidden() && !Duck.IsInFilm() && ASC->HasMatchingGameplayTag(DuckTags::State_Invulnerable);
	ShineAlpha = FMath::FInterpTo(ShineAlpha, bSafe ? 1.f : 0.f, DeltaTime, bSafe ? 26.f : 9.f);
	Duck.SetShine(ShineAlpha, DuckHeroParts::Aegis);
}
