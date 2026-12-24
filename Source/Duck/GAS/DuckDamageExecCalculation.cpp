#include "GAS/DuckDamageExecCalculation.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckBalance.h"
#include "Core/DuckPlaytestSettings.h"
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

	// Respect invulnerability (dash i-frames, boss barrier phase, etc.)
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
	const float BaseHit = FlatDamage + (AttackPower * DamageScale);
	float RawDamage = BaseHit;
	// Environmental damage can be self-applied. Only amplify outgoing hits.
	if (SourceASC && SourceASC != TargetASC)
	{
		float DamageBonus = 0.f;
		ExecutionParams.AttemptCalculateCapturedAttributeMagnitude(DuckDamageStatics().DamageBonusDef, EvalParams, DamageBonus);
		RawDamage *= 1.f + DamageBonus;
	}

	if (RawDamage <= 0.f)
	{
		return;
	}

	// Boss Shattered vulnerability bonus (+50% damage)
	if (TargetASC->HasMatchingGameplayTag(DuckTags::State_BossShattered))
	{
		RawDamage *= 1.5f;
	}

	if (const auto* Foe = Cast<ADuckEnemyCharacter>(TargetASC->GetAvatarActor()))
	{
		RawDamage *= 1.f + Foe->GetBonusDamageTaken();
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

	// Executioner's Seal checks pre-hit HP. Extra copies raise both the cutoff and the bonus.
	if (SourcePS)
	{
		if (const UDuckRelicComponent* RelicComp = SourcePS->GetRelicComponent())
		{
			const int32 ExecStacks = RelicComp->GetRelicStacksById(FName(TEXT("ExecutionerSeal")));
			if (ExecStacks > 0)
			{
				if (const UDuckAttributeSet* TargetAS = TargetASC->GetSet<UDuckAttributeSet>())
				{
					const float TargetMaxHP = TargetAS->GetMaxHealth();
					const float ExtraStacks = static_cast<float>(ExecStacks - 1);
					const auto& Rules = DuckBalance::RelicRules();
					const float ThresholdPercent = Rules.SealThresholdPercent + ExtraStacks * Rules.SealThresholdPerExtraStack;
					if (TargetMaxHP > 0.f && TargetAS->GetHealth() * 100.f < TargetMaxHP * ThresholdPercent)
					{
						RawDamage *= 1.f + (Rules.SealBonusPercent + Rules.SealBonusPerExtraStack * ExtraStacks) / 100.f;
					}
				}
			}
		}
	}

	FGameplayEffectSpec* MutableSpec = ExecutionParams.GetOwningSpecForPreExecuteMod();
	const bool bIsCrit = bSourceIsPlayer && (CritChance > 0.f) && (FMath::FRand() < FMath::Clamp(CritChance, 0.f, 1.f));
	const float CritFactor = bIsCrit ? FMath::Max(1.2f, CritMult) : 1.f;
	if (bIsCrit)
	{
		RawDamage *= CritFactor;
		if (MutableSpec)
		{
			MutableSpec->AddDynamicAssetTag(DuckTags::Damage_Critical);
		}
	}

	// Crimson Fang checks the original hit and its crit, before outgoing or target multipliers.
	if (MutableSpec && bSourceIsPlayer && AttackPower > 0.f &&
		BaseHit * CritFactor >= (DuckBalance::RelicRules().FangAttackPowerPercent / 100.f) * AttackPower)
	{
		MutableSpec->AddDynamicAssetTag(DuckTags::Damage_HeavyHit);
	}
	const float FinalDamage = FMath::Max(1.f, FMath::RoundToFloat(RawDamage));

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
