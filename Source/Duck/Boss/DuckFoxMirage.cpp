#include "Boss/DuckFoxMirage.h"
#include "Boss/DuckFoxBody.h"
#include "Boss/DuckFoxBoss.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAttributeSet.h"

ADuckFoxMirage::ADuckFoxMirage()
{
	// Relics and abilities must treat it exactly like the real one, or they would give it away.
	bIsBoss = true;
	Body = UDuckFoxBody::AddTo(*this);
}

void ADuckFoxMirage::BeginPlay()
{
	Super::BeginPlay();
	StylizedRigRoot->SetHiddenInGame(true, true);
}

void ADuckFoxMirage::Conjure(ADuckFoxBoss& Fox)
{
	Caster = &Fox;
	DisplayTitle = Fox.DisplayTitle;
	// It never dies of damage, so no hit on it can count as a kill.
	AttributeSet->InitMaxHealth(1.e7f);
	AttributeSet->InitHealth(1.e7f);
	Body->MakeMirage();
	Body->Light(Fox.GetBody()->GetLook().LitTails);
}

bool ADuckFoxMirage::IsBurrowed() const
{
	return Body->IsGone() || Super::IsBurrowed();
}

void ADuckFoxMirage::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!HasAuthority() || bSpent) return;
	if (!Caster.IsValid() || Caster->IsDead()) Dispel();
}

void ADuckFoxMirage::Dispel()
{
	if (bSpent) return;
	bSpent = true;
	GetCharacterMovement()->DisableMovement();
	Body->Strike(EDuckFoxPose::Vanish, .3f);
	Body->SetGone(true);
	SetLifeSpan(.6f);
}

void ADuckFoxMirage::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	if (bSpent) return;
	Super::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);
	Dispel();
	if (Caster.IsValid()) Caster->HandleMirageBurst(*this, InstigatorActor);
}

void ADuckFoxMirage::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	Dispel();
}
