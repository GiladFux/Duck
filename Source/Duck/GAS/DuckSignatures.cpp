#include "GAS/DuckSignatures.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckGameState.h"
#include "Items/DuckRelicComponent.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckVfxBurst.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace
{
	// Shares of Attack Power, used by the hits and by the Alt details.
	constexpr float BulwarkScale = 2.15f;
	constexpr float CrossfireScale = 1.2f;
	constexpr float BinaryStarsScale = 1.08f;
	constexpr float DeathMarkScale = 2.2f;
	constexpr float DeathMarkMissingHealthScale = 3.f;
	constexpr float DeathMarkKilledScale = 4.f;
	constexpr float BriarPatchScale = 2.45f;

	bool ClearSignaturePath(UWorld* World, FVector From, FVector To)
	{
		return !World->LineTraceTestByObjectType(From,To,FCollisionObjectQueryParams(ECC_WorldStatic));
	}

	template<class T>
	void SignatureArea(ADuckPlayerCharacter* Hero, FVector Origin, float Radius, T OnHit)
	{
		for (TActorIterator<ADuckEnemyCharacter> It(Hero->GetWorld()); It; ++It)
		{
			if (It->IsDead() || It->IsBurrowed() || FVector::DistSquared(Origin, It->GetActorLocation()) > FMath::Square(Radius)) continue;
			if (ClearSignaturePath(Hero->GetWorld(), Origin, It->GetActorLocation())) OnHit(*It);
		}
	}

	void SignatureShot(ADuckPlayerCharacter* Hero, FVector From, FVector To, FLinearColor Color,
		FGameplayTag Element, float Power, float Proc, int32 Volley)
	{
		if (!ClearSignaturePath(Hero->GetWorld(), Hero->GetActorLocation(), From)) From = Hero->GetActorLocation();
		const FTransform Pose((To-From).Rotation(), From);
		auto* Shot = Hero->GetWorld()->SpawnActorDeferred<ADuckProjectile>(ADuckProjectile::StaticClass(),
			Pose, Hero, Hero, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Shot) return;
		Shot->ConfigureProjectile(Hero, 0, Power, 3100.f, Color, true, Element, Proc, 1);
		Shot->VisualStyle = EDuckProjectileStyle::CrystalShard;
		if (auto* PS = Hero->GetPlayerState<ADuckPlayerState>())
			if (auto* Relics = PS->GetRelicComponent()) Relics->StampRangedProjectile(Shot, Volley);
		Shot->FinishSpawning(Pose);
	}
}

UGA_DuckSignature::UGA_DuckSignature()
{
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	AbilityInputTag = DuckTags::Ability_Signature;
	CooldownTag = DuckTags::Cooldown_Signature;
	ShortKeyLabel = TEXT("F");
}

ADuckEnemyCharacter* UGA_DuckSignature::Acquire(ADuckPlayerCharacter* Hero, float Range, float MinDot) const
{
	ADuckEnemyCharacter* Best = nullptr;
	double Score = -DBL_MAX;
	const FVector Origin = Hero->GetActorLocation();
	Range = Reach(Range);
	SignatureArea(Hero, Origin, Range, [&](ADuckEnemyCharacter* Enemy)
	{
		const FVector Offset = Enemy->GetActorLocation()-Origin;
		const double Alignment = Offset.GetSafeNormal() | Aim;
		const double Rank = Alignment - .2 * Offset.Size()/Range;
		if (Alignment >= MinDot && Rank > Score) { Best = Enemy; Score = Rank; }
	});
	return Best;
}

void UGA_DuckSignature::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
	auto* Hero = Cast<ADuckPlayerCharacter>(Info->AvatarActor.Get());
	if (!Hero || !Hero->HasAuthority() || !CommitAbility(Handle, Info, Activation))
	{
		EndAbility(Handle, Info, Activation, true, true);
		return;
	}
	Mark.Reset();
	Center = Hero->GetActorLocation();
	FVector Muzzle;
	Aim = GetAimDirection(Muzzle);
	Frame = 0;
	Hero->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_SynergyTrigger.SFX_SynergyTrigger"), Center, .66f, 1.f);
	BroadcastAbilityUsedEvent();
	Hero->GetWorldTimerManager().SetTimer(Timer, this, &UGA_DuckSignature::Advance, .15f, true);
	Advance();
}

void UGA_DuckSignature::Advance()
{
	auto* Hero = Cast<ADuckPlayerCharacter>(GetAvatarActorFromActorInfo());
	auto* State = Hero ? Hero->GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	if (!Hero || Hero->IsDead() || !Hero->GetDuckASC() || !State || State->StagePhase == EDuckStagePhase::MainMenu ||
		!Pulse(Hero,Frame++))
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}

void UGA_DuckSignature::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
	FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(Timer);
	Mark.Reset();
	Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}

UGA_DuckBulwark::UGA_DuckBulwark()
{
	AbilityDisplayName = FText::FromString(TEXT("Bulwark"));
	AbilityDescription = FText::FromString(TEXT("Give nearby allies and yourself 35 barrier. After 0.6s, discharge a shockwave that launches smaller foes."));
	ProcCoefficient = 0.f;
	BaseCooldown = 9.f;
	AbilityAccentColor = FLinearColor(1,.65,.1);
}

TArray<FDuckDamagePart> UGA_DuckBulwark::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Shockwave"), .Scales = {BulwarkScale}}};
}

bool UGA_DuckBulwark::Pulse(ADuckPlayerCharacter* Hero, int32 Step)
{
	const FVector Origin = Hero->GetActorLocation();
	const float Radius = Reach(650.f);
	if (!Step)
	{
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || FVector::DistSquared(Origin,It->GetActorLocation()) > FMath::Square(Radius) || !It->GetDuckASC()) continue;
			It->GetDuckASC()->GrantTemporaryShield(35.f);
			Hero->MulticastSpawnVfx(It->GetActorLocation(),AbilityAccentColor,115,90,.6f,EDuckVfxShape::SpiritOrb);
		}
	}
	if (Step < 4) return true;
	Hero->MulticastSpawnVfx(Origin,AbilityAccentColor,50,Radius,.32f,EDuckVfxShape::ImpactWave);
	SignatureArea(Hero,Origin,Radius,[&](ADuckEnemyCharacter* Enemy)
	{
		if (!Enemy->IsBoss()) Enemy->LaunchCharacter((Enemy->GetActorLocation()-Origin).GetSafeNormal2D()*720.+FVector(0,0,390),true,true);
		Hero->GetDuckASC()->ApplyDamageToTarget(Enemy,0,BulwarkScale,DuckTags::Damage_Lightning,ProcCoefficient,Hero);
	});
	return false;
}

UGA_DuckCrossfire::UGA_DuckCrossfire()
{
	AbilityDisplayName = FText::FromString(TEXT("Crossfire"));
	AbilityDescription = FText::FromString(TEXT("Lock two floating guns in place for three crossing volleys. Move freely as their piercing shots converge on your target."));
	ProcCoefficient = .3f;
	ProcDetail = FText::FromString(TEXT("{Proc} per shot"));
	BaseCooldown = 6.f;
	AbilityAccentColor = FLinearColor(.08,.86,1);
}

TArray<FDuckDamagePart> UGA_DuckCrossfire::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Shots"), .Scales = {CrossfireScale}, .Count = 6, .SplitVolley = 2}};
}

bool UGA_DuckCrossfire::Pulse(ADuckPlayerCharacter* Hero, int32 Step)
{
	if (!Step) Mark = Acquire(Hero,3300,.68f);
	const FVector Right = (FVector::UpVector ^ Aim).GetSafeNormal();
	const FVector Focus = Mark.IsValid() && !Mark->IsDead() ? Mark->GetActorLocation() : Center + Aim*1450.;
	for (double Side : {-1.,1.})
	{
		FVector Gun = Center + Right*Side*355. + FVector(0,0,86);
		if (!ClearSignaturePath(GetWorld(),Center,Gun)) Gun = Center;
		Hero->MulticastSpawnVfx(Gun,AbilityAccentColor,45,15,.2f,EDuckVfxShape::SpiritOrb);
		if (Step%2==0) SignatureShot(Hero,Gun,Focus,AbilityAccentColor,DuckTags::Damage_Physical,CrossfireScale,ProcCoefficient,2);
	}
	return Step < 4;
}

UGA_DuckBinaryStars::UGA_DuckBinaryStars()
{
	AbilityDisplayName = FText::FromString(TEXT("Binary Stars"));
	AbilityHudLabel = FText::FromString(TEXT("Binary"));
	AbilityDescription = FText::FromString(TEXT("Orbit fire and ice for 3 seconds. Alternate elemental shots at nearby enemies as you move."));
	ProcCoefficient = .3f;
	ProcDetail = FText::FromString(TEXT("{Proc} per shot"));
	BaseCooldown = 10.f;
	AbilityAccentColor = FLinearColor(.85,.43,1);
}

TArray<FDuckDamagePart> UGA_DuckBinaryStars::GetDamageParts(float DurationScale) const
{
	// A star fires on every second pulse.
	const int32 Pulses = FMath::RoundToInt(20.f * DurationScale);
	return {{.Label = TEXT("Shots"), .Scales = {BinaryStarsScale}, .Count = (Pulses + 1) / 2, .SplitVolley = 1}};
}

bool UGA_DuckBinaryStars::Pulse(ADuckPlayerCharacter* Hero, int32 Step)
{
	const FVector Origin = Hero->GetActorLocation();
	for (int32 I=0; I<2; ++I)
	{
		const FVector Offset = FVector(208,0,80).RotateAngleAxis(36.*Step + 180.*I,FVector::UpVector);
		const FVector Star = Origin + Offset;
		const FLinearColor Color = I ? FLinearColor(.08,.78,1) : FLinearColor(1,.21,.035);
		Hero->MulticastSpawnVfx(Star,Color,48,21,.21f,EDuckVfxShape::SpiritOrb);
		if (Step%4 == I*2)
		{
			ADuckEnemyCharacter* Target = Acquire(Hero,1850,-1.f);
			SignatureShot(Hero,Star,Target ? Target->GetActorLocation() : Origin+Aim*1600.,Color,
				I ? DuckTags::Damage_Frost : DuckTags::Damage_Fire,BinaryStarsScale,ProcCoefficient,1);
		}
	}
	return Step < FMath::RoundToInt(20.f * UDuckRelicComponent::GetDurationScale(Hero)) - 1;
}

UGA_DuckDeathMark::UGA_DuckDeathMark()
{
	AbilityDisplayName = FText::FromString(TEXT("Death Mark"));
	AbilityHudLabel = FText::FromString(TEXT("Mark"));
	AbilityDescription = FText::FromString(TEXT("Mark your target. After 1.5s, the mark bursts for more damage the lower its health. Kill it early to detonate immediately."));
	ProcCoefficient = 1.f;
	SecondaryProcCoefficient = 0.f;
	ProcDetail = FText::FromString(TEXT("{Proc} for the marked foe, {Proc2} for others"));
	BaseCooldown = 7.f;
	AbilityAccentColor = FLinearColor(.79,.16,1);
}

TArray<FDuckDamagePart> UGA_DuckDeathMark::GetDamageParts(float DurationScale) const
{
	return {
		{.Label = TEXT("Burst at full HP"), .Scales = {DeathMarkScale}},
		{.Label = TEXT("Burst on a nearly dead foe"), .Scales = {DeathMarkScale + DeathMarkMissingHealthScale}},
		{.Label = TEXT("Marked foe killed early"), .Scales = {DeathMarkKilledScale}}};
}

bool UGA_DuckDeathMark::Pulse(ADuckPlayerCharacter* Hero, int32 Step)
{
	if (!Step)
	{
		Mark = Acquire(Hero,2200,.35f);
		if (!Mark.IsValid()) Mark = Acquire(Hero,950,-1.f);
		if (!Mark.IsValid()) Center += Aim.GetSafeNormal2D()*600.;
	}
	const bool bDied = Step > 0 && Mark.IsStale();
	const bool bLive = Mark.IsValid() && !Mark->IsDead();
	if (bLive) Center = Mark->GetActorLocation();
	if (Step < 10 && !bDied && (!Mark.IsValid() || bLive))
	{
		if (!Mark.IsValid()) Mark = Acquire(Hero,1200,-1.f);
		if (Step%2==0)
		{
			const FVector Tip = Center+FVector(0,0,175);
			for (double Sign : {-1.,1.})
				Hero->MulticastSpawnBeam(Tip-FVector(0,Sign*54,54),Tip+FVector(0,Sign*54,54),AbilityAccentColor,11,.34f);
		}
		return true;
	}
	const float Scale = bLive ? DeathMarkScale+DeathMarkMissingHealthScale*(1.f-Mark->GetHealthPercent()) : DeathMarkKilledScale;
	const float Radius = Reach(420.f);
	Hero->MulticastSpawnVfx(Center,AbilityAccentColor,Radius,10,.32f,EDuckVfxShape::SphereBurst);
	SignatureArea(Hero,Center,Radius,[&](ADuckEnemyCharacter* Enemy)
	{
		Hero->GetDuckASC()->ApplyDamageToTarget(Enemy,0,Scale,DuckTags::Damage_Arcane,Enemy == Mark.Get() ? ProcCoefficient : SecondaryProcCoefficient,Hero);
	});
	return false;
}

UGA_DuckBriarPatch::UGA_DuckBriarPatch()
{
	AbilityDisplayName = FText::FromString(TEXT("Briar Patch"));
	AbilityHudLabel = FText::FromString(TEXT("Briars"));
	AbilityDescription = FText::FromString(TEXT("Plant a trap for 4.5s. Its first victim triggers a thorn burst that roots lesser enemies and heals nearby allies for 20."));
	ProcCoefficient = 0.f;
	BaseCooldown = 8.f;
	AbilityAccentColor = FLinearColor(.35,1,.2);
}

TArray<FDuckDamagePart> UGA_DuckBriarPatch::GetDamageParts(float DurationScale) const
{
	return {{.Label = TEXT("Thorns"), .Scales = {BriarPatchScale}}};
}

bool UGA_DuckBriarPatch::Pulse(ADuckPlayerCharacter* Hero, int32 Step)
{
	if (!Step)
	{
		const auto* Enemy = Acquire(Hero,1450,.5f);
		const FVector Point = Enemy ? Enemy->GetActorLocation() : Center+Aim.GetSafeNormal2D()*840.;
		FHitResult Hit;
		const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
		if (ClearSignaturePath(GetWorld(),Center,Point) && GetWorld()->LineTraceSingleByObjectType(Hit,
			Point+FVector(0,0,150),Point-FVector(0,0,850),Scenery) && Hit.ImpactNormal.Z > .65)
			Center = Hit.ImpactPoint;
		else Center = Hero->GetCharacterMovement()->GetActorFeetLocation();
	}
	const FVector Origin = Center+FVector(0,0,95);
	bool bTriggered = false;
	const float TrapRadius = Reach(410.f);
	SignatureArea(Hero,Origin,TrapRadius,[&](auto*){ bTriggered = true; });
	if (!bTriggered)
	{
		if (Step%5==0) Hero->MulticastSpawnVfx(Center,AbilityAccentColor,TrapRadius,TrapRadius,.75f,EDuckVfxShape::ShockwaveRing);
		return Step < FMath::RoundToInt(30.f * UDuckRelicComponent::GetDurationScale(Hero));
	}
	for (int32 I=0; I<8; ++I)
	{
		const FVector Root = Center+FVector(Reach(335.f),0,0).RotateAngleAxis(45.*I,FVector::UpVector);
		Hero->MulticastSpawnBeam(Root,Origin+(Root-Center)*.55+FVector(0,0,210),AbilityAccentColor,20,.48f);
	}
	SignatureArea(Hero,Origin,Reach(500.f),[&](ADuckEnemyCharacter* Enemy)
	{
		if (!Enemy->IsBoss()) Enemy->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned,1.4f * UDuckRelicComponent::GetDurationScale(Hero));
		Hero->GetDuckASC()->ApplyDamageToTarget(Enemy,0,BriarPatchScale,DuckTags::Damage_Physical,ProcCoefficient,Hero);
	});
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		if (!It->IsDead() && It->GetDuckASC() && FVector::DistSquared(Origin,It->GetActorLocation()) < FMath::Square(Reach(640.f)))
			It->GetDuckASC()->ApplyHealToSelf(20.f);
	return false;
}
