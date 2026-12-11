#include "GAS/DuckDamageExecCalculation.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckPlayerState.h"
#include "AbilitySystemComponent.h"

struct FDuckDamageStatics
{
	DECLARE_ATTRIBUTE_CAPTUREDEF(AttackPower);
	DECLARE_ATTRIBUTE_CAPTUREDEF(CritChance);
	DECLARE_ATTRIBUTE_CAPTUREDEF(CritMultiplier);
	DECLARE_ATTRIBUTE_CAPTUREDEF(ArmorPenetration);
	DECLARE_ATTRIBUTE_CAPTUREDEF(LifeSteal);
	DECLARE_ATTRIBUTE_CAPTUREDEF(Armor);

	FDuckDamageStatics()
	{
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, AttackPower, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, CritChance, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, CritMultiplier, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, ArmorPenetration, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, LifeSteal, Source, true);
		DEFINE_ATTRIBUTE_CAPTUREDEF(UDuckAttributeSet, Armor, Target, false);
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
	RelevantAttributesToCapture.Add(DuckDamageStatics().CritChanceDef);
	RelevantAttributesToCapture.Add(DuckDamageStatics().CritMultiplierDef);
	RelevantAttributesToCapture.Add(DuckDamageStatics().ArmorPenetrationDef);
	RelevantAttributesToCapture.Add(DuckDamageStatics().LifeStealDef);
	RelevantAttributesToCapture.Add(DuckDamageStatics().ArmorDef);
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

	// Respect invulnerability (dash i-frames, boss barrier phase, etc.)
	if (TargetASC->HasMatchingGameplayTag(DuckTags::State_Invulnerable))
	{
		return;
	}

	FAggregatorEvaluateParameters EvalParams;
	EvalParams.SourceTags = Spec.CapturedSourceTags.GetAggregatedTags();
	EvalParams.TargetTags = Spec.CapturedTargetTags.GetAggregatedTags();

	float AttackPower = 20.f;
	float CritChance = 0.0f;
	float CritMult = 1.75f;
	float ArmorPen = 0.f;
	float LifeSteal = 0.f;
	float TargetArmor = 0.f;

	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().AttackPowerDef, EvalParams, AttackPower);
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().CritChanceDef, EvalParams, CritChance);
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().CritMultiplierDef, EvalParams, CritMult);
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().ArmorPenetrationDef, EvalParams, ArmorPen);
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().LifeStealDef, EvalParams, LifeSteal);
	ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().ArmorDef, EvalParams, TargetArmor);

	// Base damage = FlatDamage + AttackPower * DamageScale
	const float FlatDamage = Spec.GetSetByCallerMagnitude(DuckTags::Data_Damage, false, 0.f);
	const float DamageScale = Spec.GetSetByCallerMagnitude(DuckTags::Data_DamageScale, false, 0.f);
	float RawDamage = FlatDamage + (AttackPower * DamageScale);

	if (RawDamage <= 0.f)
	{
		return;
	}

	// Boss Shattered vulnerability bonus (+50% damage)
	if (TargetASC->HasMatchingGameplayTag(DuckTags::State_BossShattered))
	{
		RawDamage *= 1.5f;
	}

	// Critical hit roll — restricted to Player-owned sources so enemy/meteor hits cannot randomly crit-delete players
	bool bSourceIsPlayer = false;
	if (SourceASC)
	{
		AActor* OwnerActor = SourceASC->GetOwnerActor();
		AActor* AvatarActor = SourceASC->GetAvatarActor();
		bSourceIsPlayer =
			(Cast<ADuckPlayerState>(OwnerActor) != nullptr) ||
			(Cast<ADuckPlayerCharacter>(OwnerActor) != nullptr) ||
			(Cast<ADuckPlayerCharacter>(AvatarActor) != nullptr);
	}

	FGameplayEffectSpec* MutableSpec = ExecutionParams.GetOwningSpecForPreExecuteMod();
	const bool bIsCrit = bSourceIsPlayer && (CritChance > 0.f) && (FMath::FRand() < FMath::Clamp(CritChance, 0.f, 1.f));
	if (bIsCrit)
	{
		RawDamage *= FMath::Max(1.2f, CritMult);
		if (MutableSpec)
		{
			MutableSpec->AddDynamicAssetTag(DuckTags::Damage_Critical);
		}
	}

	// Armor mitigation (unless True damage)
	float FinalDamage = RawDamage;
	if (!Spec.GetDynamicAssetTags().HasTag(DuckTags::Damage_True))
	{
		const float EffectiveArmor = FMath::Max(0.f, TargetArmor - ArmorPen);
		const float Mitigation = 100.f / (100.f + EffectiveArmor);
		FinalDamage = RawDamage * Mitigation;
	}

	FinalDamage = FMath::Max(1.f, FMath::RoundToFloat(FinalDamage));

	OutExecutionOutput.AddOutputModifier(FGameplayModifierEvaluatedData(
		UDuckAttributeSet::GetIncomingDamageAttribute(),
		EGameplayModOp::Additive,
		FinalDamage));

	// Apply Lifesteal to source
	if (SourceASC && SourceASC != TargetASC && LifeSteal > 0.001f)
	{
		const float HealAmount = FinalDamage * FMath::Clamp(LifeSteal, 0.f, 0.8f);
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
