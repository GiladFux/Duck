#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckDamageExecCalculation.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "AbilitySystemGlobals.h"

UDuckAbilitySystemComponent::UDuckAbilitySystemComponent()
{
	SetIsReplicated(true);
	ReplicationMode = EGameplayEffectReplicationMode::Mixed;
}

void UDuckAbilitySystemComponent::AbilityInputTagPressed(const FGameplayTag& InputTag)
{
	if (!InputTag.IsValid())
	{
		return;
	}

	ABILITYLIST_SCOPE_LOCK();
	for (FGameplayAbilitySpec& Spec : ActivatableAbilities.Items)
	{
		if (Spec.Ability && Spec.GetDynamicSpecSourceTags().HasTagExact(InputTag))
		{
			Spec.InputPressed = true;
			if (Spec.IsActive())
			{
				AbilitySpecInputPressed(Spec);
			}
			else
			{
				TryActivateAbility(Spec.Handle);
			}
		}
	}
}

void UDuckAbilitySystemComponent::AbilityInputTagReleased(const FGameplayTag& InputTag)
{
	if (!InputTag.IsValid())
	{
		return;
	}

	ABILITYLIST_SCOPE_LOCK();
	for (FGameplayAbilitySpec& Spec : ActivatableAbilities.Items)
	{
		if (Spec.Ability && Spec.GetDynamicSpecSourceTags().HasTagExact(InputTag))
		{
			Spec.InputPressed = false;
			if (Spec.IsActive())
			{
				AbilitySpecInputReleased(Spec);
			}
		}
	}
}

bool UDuckAbilitySystemComponent::ApplyDamageToTarget(
	AActor* TargetActor,
	float FlatDamage,
	float AttackPowerScale,
	FGameplayTag ElementTag,
	float ProcCoefficient,
	AActor* EffectCauser,
	const FHitResult* OptionalHit)
{
	if (!TargetActor || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return false;
	}

	UAbilitySystemComponent* TargetASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(TargetActor);
	if (!TargetASC)
	{
		return false;
	}

	UGameplayEffect* DamageGE = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None);
	DamageGE->DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayEffectExecutionDefinition ExecDef;
	ExecDef.CalculationClass = UDuckDamageExecCalculation::StaticClass();
	DamageGE->Executions.Add(ExecDef);

	FGameplayEffectContextHandle Context = MakeEffectContext();
	Context.AddInstigator(GetOwnerActor(), EffectCauser ? EffectCauser : GetAvatarActor());
	if (OptionalHit)
	{
		Context.AddHitResult(*OptionalHit);
	}

	FGameplayEffectSpec Spec(DamageGE, Context, 1.0f);
	Spec.SetSetByCallerMagnitude(DuckTags::Data_Damage, FlatDamage);
	Spec.SetSetByCallerMagnitude(DuckTags::Data_DamageScale, AttackPowerScale);
	Spec.SetSetByCallerMagnitude(DuckTags::Data_ProcCoefficient, ProcCoefficient);

	if (ElementTag.IsValid())
	{
		Spec.AddDynamicAssetTag(ElementTag);
	}

	ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
	return true;
}

void UDuckAbilitySystemComponent::ApplyHealToSelf(float HealAmount)
{
	if (HealAmount <= 0.f || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	UGameplayEffect* HealGE = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None);
	HealGE->DurationPolicy = EGameplayEffectDurationType::Instant;

	FGameplayModifierInfo Mod;
	Mod.Attribute = UDuckAttributeSet::GetIncomingHealAttribute();
	Mod.ModifierOp = EGameplayModOp::Additive;
	Mod.ModifierMagnitude = FScalableFloat(HealAmount);
	HealGE->Modifiers.Add(Mod);

	FGameplayEffectSpec Spec(HealGE, MakeEffectContext(), 1.0f);
	ApplyGameplayEffectSpecToSelf(Spec);
}

float UDuckAbilitySystemComponent::GetTemporaryShieldCap() const
{
	const UDuckAttributeSet* AS = GetSet<UDuckAttributeSet>();
	return AS ? FMath::Max(AS->GetMaxHealth() * 0.75f, AS->GetMaxShield()) : 0.f;
}

void UDuckAbilitySystemComponent::GrantTemporaryShield(float ShieldAmount)
{
	if (ShieldAmount <= 0.f || !GetOwner() || !GetOwner()->HasAuthority())
	{
		return;
	}

	if (const UDuckAttributeSet* AS = GetSet<UDuckAttributeSet>())
	{
		const float NewShield = FMath::Clamp(AS->GetShield() + ShieldAmount, 0.f, GetTemporaryShieldCap());
		SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), NewShield);
	}
}

FActiveGameplayEffectHandle UDuckAbilitySystemComponent::ApplyStatBonusesEffect(
	const FDuckStatBonus& Bonus,
	float Scale,
	float DurationSeconds)
{
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		return FActiveGameplayEffectHandle();
	}

	UGameplayEffect* GE = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None);
	if (DurationSeconds > 0.f)
	{
		GE->DurationPolicy = EGameplayEffectDurationType::HasDuration;
		GE->DurationMagnitude = FScalableFloat(DurationSeconds);
	}
	else
	{
		GE->DurationPolicy = EGameplayEffectDurationType::Infinite;
	}

	auto AddMod = [&](const FGameplayAttribute& Attr, float Value)
	{
		const float Scaled = Value * Scale;
		if (!FMath::IsNearlyZero(Scaled))
		{
			FGameplayModifierInfo Info;
			Info.Attribute = Attr;
			Info.ModifierOp = EGameplayModOp::Additive;
			Info.ModifierMagnitude = FScalableFloat(Scaled);
			GE->Modifiers.Add(Info);
		}
	};

	AddMod(UDuckAttributeSet::GetMaxHealthAttribute(), Bonus.MaxHealth);
	AddMod(UDuckAttributeSet::GetMaxShieldAttribute(), Bonus.MaxShield);
	AddMod(UDuckAttributeSet::GetAttackPowerAttribute(), Bonus.AttackPower);
	AddMod(UDuckAttributeSet::GetAttackSpeedAttribute(), Bonus.AttackSpeed);
	AddMod(UDuckAttributeSet::GetCritChanceAttribute(), Bonus.CritChance);
	AddMod(UDuckAttributeSet::GetCritMultiplierAttribute(), Bonus.CritMultiplier);
	AddMod(UDuckAttributeSet::GetArmorAttribute(), Bonus.Armor);
	AddMod(UDuckAttributeSet::GetArmorPenetrationAttribute(), Bonus.ArmorPenetration);
	AddMod(UDuckAttributeSet::GetMoveSpeedAttribute(), Bonus.MoveSpeed);
	AddMod(UDuckAttributeSet::GetCooldownReductionAttribute(), Bonus.CooldownReduction);
	AddMod(UDuckAttributeSet::GetLifeStealAttribute(), Bonus.LifeSteal);
	AddMod(UDuckAttributeSet::GetGoldMultiplierAttribute(), Bonus.GoldMultiplier);
	AddMod(UDuckAttributeSet::GetBonusJumpsAttribute(), Bonus.BonusJumps);

	if (GE->Modifiers.Num() == 0)
	{
		return FActiveGameplayEffectHandle();
	}

	FGameplayEffectSpec Spec(GE, MakeEffectContext(), 1.0f);
	return ApplyGameplayEffectSpecToSelf(Spec);
}

FActiveGameplayEffectHandle UDuckAbilitySystemComponent::ApplyTimedTagEffect(
	FGameplayTag TagToGrant,
	float DurationSeconds,
	float MoveSpeedMult)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || DurationSeconds <= 0.f)
	{
		return FActiveGameplayEffectHandle();
	}

	const UGameplayEffect* EffectDef = GetDefault<UDuckTimedTagEffect>();
	if (!FMath::IsNearlyEqual(MoveSpeedMult, 1.0f))
	{
		// Slows and hastes stay server-side: clients get the resulting MoveSpeed by attribute replication
		UGameplayEffect* GE = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None);
		GE->DurationPolicy = EGameplayEffectDurationType::HasDuration;

		FGameplayModifierInfo Mod;
		Mod.Attribute = UDuckAttributeSet::GetMoveSpeedAttribute();
		Mod.ModifierOp = EGameplayModOp::MultiplyAdditive;
		Mod.ModifierMagnitude = FScalableFloat(MoveSpeedMult);
		GE->Modifiers.Add(Mod);
		EffectDef = GE;
	}

	FGameplayEffectSpec Spec(EffectDef, MakeEffectContext(), 1.0f);
	Spec.SetDuration(DurationSeconds, true);
	if (TagToGrant.IsValid())
	{
		Spec.DynamicGrantedTags.AddTag(TagToGrant);
	}

	return ApplyGameplayEffectSpecToSelf(Spec);
}

bool UDuckAbilitySystemComponent::GetCooldownRemainingForTag(FGameplayTag CooldownTag, float& OutRemaining, float& OutTotal) const
{
	OutRemaining = 0.f;
	OutTotal = 0.f;
	if (!CooldownTag.IsValid())
	{
		return false;
	}

	FGameplayEffectQuery Query = FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(CooldownTag));
	TArray<TPair<float, float>> Times = GetActiveEffectsTimeRemainingAndDuration(Query);
	for (const TPair<float, float>& Pair : Times)
	{
		if (Pair.Key > OutRemaining)
		{
			OutRemaining = Pair.Key;
			OutTotal = Pair.Value;
		}
	}
	return OutRemaining > 0.f;
}
