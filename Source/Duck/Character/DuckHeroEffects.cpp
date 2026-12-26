#include "Character/DuckHeroEffects.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace DuckHeroParts
{
	const TCHAR* ShieldMaterial = TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield");
	const TCHAR* EmissiveMaterial = TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive");
	const TCHAR* Cylinder = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* Cone = TEXT("/Engine/BasicShapes/Cone.Cone");
	const TCHAR* Sphere = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	const FLinearColor Plasma(0.20f, 0.92f, 1.f);
	const FLinearColor Furnace(1.f, 0.56f, 0.12f);
	const FLinearColor Aegis(1.f, 0.80f, 0.28f);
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
	const ADuckPlayerCharacter* Duck = Cast<ADuckPlayerCharacter>(GetOwner());
	if (!Duck || GetNetMode() == NM_DedicatedServer) return;

	const EDuckMove Move = Duck->IsDead() ? EDuckMove::None : Duck->GetShownMove();
	MoveAge = Move == LastMove ? MoveAge + DeltaTime : 0.f;
	UpdateHook(*Duck, Move == EDuckMove::Hook);
	UpdateGlow(*Duck, Move);
	UpdateTrail(*Duck, Move, DeltaTime);
	UpdateBubble(*Duck, DeltaTime);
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

void UDuckHeroEffects::UpdateGlow(const ADuckPlayerCharacter& Duck, EDuckMove Move)
{
	const bool bShow = Move == EDuckMove::PunchCharge || Move == EDuckMove::Punch;
	if (bShow && !Glow) Glow = MakePart(DuckHeroParts::Sphere, DuckHeroParts::ShieldMaterial, DuckHeroParts::Furnace, 1.1f);
	SetPart(Glow, bShow);
	if (!bShow) return;

	const bool bFlying = Move == EDuckMove::Punch;
	const FVector Ahead = bFlying ? Duck.GetVelocity().GetSafeNormal() : Duck.GetActorForwardVector();
	const FVector Fist = Duck.GetActorLocation() + Duck.GetActorQuat().RotateVector(bFlying ? FVector(0.f, 14.f, 4.f) : FVector(-26.f, 46.f, 14.f))
		+ (bFlying ? Ahead * 74.f : FVector::ZeroVector);
	const float Charge = FMath::Clamp(MoveAge / UDuckPlayerMovement::PunchChargeSeconds, 0.f, 1.f);
	const float Beat = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * FMath::Lerp(18.f, 46.f, Charge));
	const float Size = bFlying ? 0.95f : FMath::Lerp(0.22f, 0.72f, Charge) + 0.06f * Beat;
	const FQuat Turn = FQuat::FindBetweenNormals(FVector::UpVector, Ahead.IsNearlyZero() ? FVector::UpVector : Ahead);
	Glow->SetWorldTransform(FTransform(Turn, Fist, bFlying ? FVector(Size, Size, Size * 1.7f) : FVector(Size)));
}

void UDuckHeroEffects::UpdateTrail(const ADuckPlayerCharacter& Duck, EDuckMove Move, float DeltaTime)
{
	UWorld* World = GetWorld();
	const FVector Body = Duck.GetActorLocation();
	const bool bTrail = Move == EDuckMove::Punch || Move == EDuckMove::Dive || Move == EDuckMove::Burst || Move == EDuckMove::Hook;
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

void UDuckHeroEffects::UpdateBubble(const ADuckPlayerCharacter& Duck, float DeltaTime)
{
	const UDuckAbilitySystemComponent* ASC = Duck.GetDuckASC();
	const bool bSafe = ASC && !Duck.IsDead() && !Duck.IsHidden() && ASC->HasMatchingGameplayTag(DuckTags::State_Invulnerable);
	BubbleAlpha = FMath::FInterpTo(BubbleAlpha, bSafe ? 1.f : 0.f, DeltaTime, bSafe ? 26.f : 9.f);
	const bool bShow = BubbleAlpha > 0.02f;
	if (bShow && !Bubble) Bubble = MakePart(DuckHeroParts::Sphere, DuckHeroParts::ShieldMaterial, DuckHeroParts::Aegis, 1.f);
	SetPart(Bubble, bShow);
	if (!bShow) return;

	const float Time = GetWorld()->GetTimeSeconds();
	// Swells in with a small overshoot, so it is noticed at once.
	const float Size = FMath::Lerp(0.7f, 1.f, BubbleAlpha) + 0.02f * FMath::Sin(Time * 9.f);
	Bubble->SetWorldTransform(FTransform(FRotator(0.f, Time * 90.f, 0.f), Duck.GetActorLocation() + FVector(0.f, 0.f, 4.f), FVector(1.75f, 1.75f, 2.35f) * Size));
	if (UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Bubble->GetMaterial(0)))
	{
		// Seen from inside its own camera a full bubble would hide the fight.
		const float Strength = Duck.IsLocallyControlled() ? 0.75f : 1.1f;
		Paint->SetScalarParameterValue(TEXT("OpacityScale"), BubbleAlpha * Strength);
	}
}
