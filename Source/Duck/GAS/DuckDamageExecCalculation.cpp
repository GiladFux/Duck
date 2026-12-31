#include "GAS/DuckDamageExecCalculation.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckBalance.h"
#include "Core/DuckPlaytestSettings.h"
#include "Core/DuckProgression.h"
#include "Items/DuckRelicComponent.h"
#include "AbilitySystemComponent.h"

struct FDuckDamageStatics
{
	DECLARE_ATTRIBUTE_CAPTUREDEF(AttackPower);
	DECLARE_ATTRIBUTE_CAPTUREDEF(DamageBonus);
	DECLARE_ATTRIBUTE_CAPTUREDEF(CritChance);
	DECLARE_ATTRIBUTE_CAPTUREDEF(CritMultiplier);
	DECLARE_ATTRIBUTE_CAPTUREDEF(LifeSteal);

	FDuckDamageStatics()
	{
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, AttackPower, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, DamageBonus, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, CritChance, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, CritMultiplier, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, LifeSteal, Source, true);
	}
};

static const FDuckDamageStatics& DuckDamageStatics()
{
	static FDuckDamageStatics Statics;
	return Statics;
}

UDuckDamageExecCalculation::UDuckDamageExecCalculation()
{
	RelevantAttributesToCapture.Add(DuckDamageStatics().AttackPowerDef);
	RelevantAttributesToCapture.Add(DuckDamageStatics().DamageBonusDef);
	RelevantAttributesToCapture.Add(DuckDamageStatics().CritChanceDef);
	RelevantAttributesToCapture.Add(DuckDamageStatics().CritMultiplierDef);
	RelevantAttributesToCapture.Add(DuckDamageStatics().LifeStealDef);
}

void UDuckDamageExecCalculation::Execute_Implementation(
	const FGameplayEffectCustomExecutionParameters& ExecutionParams,
	FGameplayEffectCustomExecutionOutput& OutExecutionOutput) const
{
	const FGameplayEffectSpec& Spec = ExecutionParams.GetOwningSpec();
	UAbilitySystemComponent* TargetASC = ExecutionParams.GetTargetAbilitySystemComponent();
	UAbilitySystemComponent* SourceASC = ExecutionParams.GetSourceAbilitySystemComponent();

	if (!TargetASC)
	{
		return;
	}

	// Respect invulnerability (dash i-frames, burrowed foes, etc.)
	if (TargetASC->HasMatchingGameplayTag(DuckTags::State_Invulnerable))
	{
		return;
	}

	if (const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive();
		Playtest && Playtest->bInvincible && Cast<ADuckPlayerCharacter>(TargetASC->GetAvatarActor()))
	{
		return;
	}

	// Riptide Comb: a short window after a dash in which hits may miss.
	if (const auto* VictimPS = Cast<ADuckPlayerState>(TargetASC->GetOwnerActor()); VictimPS && SourceASC && SourceASC != TargetASC)
	{
		if (auto* VictimRelics = VictimPS->GetRelicComponent(); VictimRelics && VictimRelics->TryDodgeHit()) return;
	}

	FAggregatorEvaluateParameters EvalParams;
	EvalParams.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	EvalParams.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

	float AttackPower = 20.f;
	float CritChance = 0.0f;
	float CritMult = 1.75f;
	float LifeSteal = 0.f;

	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().AttackPowerDef, EvalParams, AttackPower);
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().CritChanceDef, EvalParams, CritChance);
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().CritMultiplierDef, EvalParams, CritMult);
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().LifeStealDef, EvalParams, LifeSteal);

	// Base damage = FlatDamage + AttackPower * DamageScale
	const float FlatDamage = Spec.GetSetByCallerMagnitude(DuckTags::Data_Damage, false, 0.f);
	const float DamageScale = Spec.GetSetByCallerMagnitude(DuckTags::Data_DamageScale, false, 0.f);
	float RawDamage = FlatDamage + (AttackPower * DamageScale);
	// Environmental damage can be self-applied. Only amplify outgoing hits.
	// Relic damage has its own bonus, which the relic already added (Maestro's Lyre).
	const auto* Dealer = Cast<UDuckAbilitySystemComponent>(SourceASC);
	if (SourceASC && SourceASC != TargetASC && !(Dealer && Dealer->GetCurrentHit().IsRelicDamage()))
	{
		float DamageBonus = 0.f;
		ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().DamageBonusDef, EvalParams, DamageBonus);
		RawDamage *= 1.f + DamageBonus;
	}

	if (RawDamage <= 0.f)
	{
		return;
	}

	if (const auto* Foe = Cast<ADuckEnemyCharacter>(TargetASC->GetAvatarActor()))
	{
		RawDamage *= Foe->GetDamageTakenScale(SourceASC ? SourceASC->GetAvatarActor() : nullptr, Spec.GetEffectContext().GetEffectCauser());
	}

	// Critical hit roll — restricted to Player-owned sources so enemy/meteor hits cannot randomly crit-delete players
	bool bSourceIsPlayer = false;
	const ADuckPlayerState* SourcePS = nullptr;
	if (SourceASC)
	{
		AActor* OwnerActor = SourceASC->GetOwnerActor();
		AActor* AvatarActor = SourceASC->GetAvatarActor();
		SourcePS = Cast<ADuckPlayerState>(OwnerActor);
		if (!SourcePS)
		{
			if (const ADuckPlayerCharacter* PlayerAvatar = Cast<ADuckPlayerCharacter>(AvatarActor))
			{
				SourcePS = PlayerAvatar->GetPlayerState<ADuckPlayerState>();
			}
		}
		bSourceIsPlayer =
			(SourcePS != nullptr) ||
			(Cast<ADuckPlayerCharacter>(OwnerActor) != nullptr) ||
			(Cast<ADuckPlayerCharacter>(AvatarActor) != nullptr);
	}

	// Weather and leftover hazards are self-applied, so the source can be the victim.
	if (Cast<ADuckPlayerState>(TargetASC->GetOwnerActor()) && (!bSourceIsPlayer || SourceASC == TargetASC))
	{
		RawDamage *= DuckScaling::Get().DamageToPlayersMultiplier * DuckScaling::DifficultyRules(TargetASC->GetWorld()).DamageTaken;
	}

	FGameplayEffectSpec* MutableSpec = ExecutionParams.GetOwningSpecForPreExecuteMod();
	if (const UDuckAttributeSet* TargetAS = SourcePS ? TargetASC->GetSet<UDuckAttributeSet>() : nullptr; TargetAS && TargetAS->GetMaxHealth() > 0.f)
	{
		const float HealthLeft = TargetAS->GetHealth() / TargetAS->GetMaxHealth();
		if (const UDuckRelicComponent* RelicComp = SourcePS->GetRelicComponent())
		{
			RawDamage *= 1.f + DuckBalance::RelicRules().SealBonus(RelicComp->GetRelicStacksById(TEXT("ExecutionerSeal")), HealthLeft);
			const auto* Foe = Cast<ADuckEnemyCharacter>(TargetASC->GetAvatarActor());
			if (Foe && Foe->IsBigFoe()) RawDamage *= RelicComp->GetBigFoeScale();
		}
		if (MutableSpec && HealthLeft >= 1.f)
		{
			MutableSpec->AddDynamicAssetTag(DuckTags::Damage_FullHealth);
		}
	}

	const FGameplayTagContainer& HitTags = Spec.GetDynamicAssetTags();
	if (HitTags.HasTagExact(DuckTags::Damage_AlwaysCrits)) CritChance = 1.f;
	else if (HitTags.HasTagExact(DuckTags::Damage_NeverCrits)) CritChance = 0.f;
	const bool bIsCrit = bSourceIsPlayer && (CritChance > 0.f) && (FMath::FRand() < FMath::Clamp(CritChance, 0.f, 1.f));
	if (bIsCrit)
	{
		RawDamage *= FMath::Max(1.2f, CritMult);
		if (MutableSpec)
		{
			MutableSpec->AddDynamicAssetTag(DuckTags::Damage_Critical);
		}
	}

	const float FinalDamage = FMath::Max(1.f, FMath::RoundToFloat(RawDamage));

	OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
		UDuckAttributeSet::GetIncomingDamageAttribute(),
		EGameplayModOp::Additive,
		FinalDamage));

	// Apply Lifesteal to source
	if (SourceASC && SourceASC != TargetASC && LifeSteal > 0.001f)
	{
		const float HealAmount = FinalDamage * FMath::Clamp(LifeSteal, 0.f, 0.8f) * CastChecked<UDuckAbilitySystemComponent>(SourceASC)->GetHealingScale();
		if (HealAmount >= 0.5f)
		{
			if (const UDuckAttributeSet* SourceAS = SourceASC->GetSet<UDuckAttributeSet>())
			{
				const float CurHP = SourceAS->GetHealth();
				const float MaxHP = SourceAS->GetMaxHealth();
				SourceASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), FMath::Clamp(CurHP + HealAmount, 0.f, MaxHP));
			}
		}
	}
}
