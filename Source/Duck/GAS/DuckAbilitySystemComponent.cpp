#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckDamageExecCalculation.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "Core/DuckPlayerState.h"
#include "Items/DuckRelicComponent.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckMiniboss.h"
#include "AbilitySystemGlobals.h"

namespace
{
	struct FBonusBinding
	{
		FGameplayAttribute Attribute;
		float FDuckStatBonus::* Value;
	};

	TConstArrayView<FBonusBinding> BonusBindings()
	{
		static const FBonusBinding Bindings[] = {
			{UDuckAttributeSet::GetMaxHealthAttribute(), &FDuckStatBonus::MaxHealth},
			{UDuckAttributeSet::GetMaxShieldAttribute(), &FDuckStatBonus::MaxShield},
			{UDuckAttributeSet::GetAttackPowerAttribute(), &FDuckStatBonus::AttackPower},
			{UDuckAttributeSet::GetAttackSpeedAttribute(), &FDuckStatBonus::AttackSpeed},
			{UDuckAttributeSet::GetCritChanceAttribute(), &FDuckStatBonus::CritChance},
			{UDuckAttributeSet::GetCritMultiplierAttribute(), &FDuckStatBonus::CritMultiplier},
			{UDuckAttributeSet::GetMoveSpeedAttribute(), &FDuckStatBonus::MoveSpeed},
			{UDuckAttributeSet::GetCooldownReductionAttribute(), &FDuckStatBonus::CooldownReduction},
			{UDuckAttributeSet::GetLifeStealAttribute(), &FDuckStatBonus::LifeSteal},
			{UDuckAttributeSet::GetGoldMultiplierAttribute(), &FDuckStatBonus::GoldMultiplier},
			{UDuckAttributeSet::GetBonusJumpsAttribute(), &FDuckStatBonus::BonusJumps},
			{UDuckAttributeSet::GetDamageBonusAttribute(), &FDuckStatBonus::DamageBonus},
		};
		return Bindings;
	}

	FGameplayModifierInfo CallerModifier(FGameplayAttribute Attribute, EGameplayModOp::Type Op)
	{
		FSetByCallerFloat Caller;
		Caller.DataName = Attribute.GetUProperty()->GetFName();
		FGameplayModifierInfo Mod;
		Mod.Attribute = Attribute;
		Mod.ModifierOp = Op;
		Mod.ModifierMagnitude = FGameplayEffectModifierMagnitude(Caller);
		return Mod;
	}
}

UDuckStatBonusEffect::UDuckStatBonusEffect()
{
	DurationPolicy = EGameplayEffectDurationType::Infinite;
	for (const FBonusBinding& Binding : BonusBindings())
	{
		Modifiers.Add(CallerModifier(Binding.Attribute, EGameplayModOp::Additive));
	}
}

UDuckTimedSpeedEffect::UDuckTimedSpeedEffect()
{
	Modifiers.Add(CallerModifier(UDuckAttributeSet::GetMoveSpeedAttribute(), EGameplayModOp::MultiplyAdditive));
}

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
	const FHitResult* OptionalHit,
	const FDuckProcChain* ProcChain,
	FName SourceRelic,
	bool bMainAttack,
	EDuckCrit Crit)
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

	// An instant shot from afar has no projectile, but a raised mirror returns it all the same.
	if (auto* Foe = Cast<ADuckEnemyCharacter>(TargetActor); Foe && SourceRelic.IsNone() && ProcCoefficient > 0.f)
	{
		AActor* Shooter = GetAvatarActor();
		if (Shooter && (!EffectCauser || EffectCauser == Shooter) && FVector::Dist(Shooter->GetActorLocation(), Foe->GetActorLocation()) > 480. &&
			Foe->ReflectShot(Shooter, Shooter->GetActorLocation(), nullptr))
		{
			return false;
		}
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
	// A hit that cannot trigger relics cannot crit either, whatever else raises the crit chance.
	if (ProcCoefficient <= 0.f) Crit = EDuckCrit::Never;
	if (Crit != EDuckCrit::Chance) Spec.AddDynamicAssetTag(Crit == EDuckCrit::Always ? DuckTags::Damage_AlwaysCrits : DuckTags::Damage_NeverCrits);

	// Effects of this hit may deal damage of their own, so restore the outer hit afterwards.
	TGuardValue<FDuckProcInfo> Guard(CurrentHit, FDuckProcInfo{ProcCoefficient, ProcChain ? *ProcChain : FDuckProcChain(), SourceRelic, bMainAttack});
	ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
	return true;
}

float UDuckAbilitySystemComponent::GetHealingScale() const
{
	const auto* PS = Cast<ADuckPlayerState>(GetOwnerActor());
	return PS && PS->GetRelicComponent() ? PS->GetRelicComponent()->GetHealingScale() : 1.f;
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
	Mod.ModifierMagnitude = FScalableFloat(HealAmount * GetHealingScale());
	HealGE->Modifiers.Add(Mod);

	FGameplayEffectSpec Spec(HealGE, MakeEffectContext(), 1.0f);
	ApplyGameplayEffectSpecToSelf(Spec);
}

void UDuckAbilitySystemComponent::ReceiveSupport(const AActor* Healer, float HealShare, float BarrierShare)
{
	const UDuckAttributeSet* AS = GetSet<UDuckAttributeSet>();
	if (!AS) return;
	const auto* Pawn = Cast<APawn>(Healer);
	const auto* PS = Pawn && Pawn != GetAvatarActor() ? Pawn->GetPlayerState<ADuckPlayerState>() : nullptr;
	// ApplyHealToSelf adds the receiver's own healing bonus.
	const float Given = PS && PS->GetRelicComponent() ? PS->GetRelicComponent()->GetGivenHealingScale() : 1.f;
	ApplyHealToSelf(AS->GetMaxHealth() * HealShare * Given);
	GrantTemporaryShield(AS->GetMaxHealth() * BarrierShare);
}

float UDuckAbilitySystemComponent::GetTemporaryShieldCap() const
{
	const UDuckAttributeSet* AS = GetSet<UDuckAttributeSet>();
	return AS ? AS->GetMaxHealth() : 0.f;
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

	const UGameplayEffect* Definition = DurationSeconds > 0.f
		? GetDefault<UDuckTimedStatBonusEffect>() : GetDefault<UDuckStatBonusEffect>();
	FGameplayEffectSpec Spec(Definition, MakeEffectContext(), 1.f);
	if (DurationSeconds > 0.f) Spec.SetDuration(DurationSeconds, true);

	// GAS needs a value for every modifier in the stable definition, including
	// zeroes. Clients receive the evaluated magnitudes in this same order.
	bool bAnyBonus = false;
	for (const FBonusBinding& Binding : BonusBindings())
	{
		const float Value = (Bonus.*Binding.Value) * Scale;
		const bool bZero = FMath::IsNearlyZero(Value);
		bAnyBonus |= !bZero;
		Spec.SetSetByCallerMagnitude(Binding.Attribute.GetUProperty()->GetFName(), bZero ? 0.f : Value);
	}
	if (!bAnyBonus) return FActiveGameplayEffectHandle();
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

	if (TagToGrant == DuckTags::State_Stunned)
	{
		const auto* Foe = Cast<ADuckEnemyCharacter>(GetAvatarActor());
		if (Foe && Foe->IsMiniboss()) DurationSeconds *= ADuckMiniboss::Heaviness;
	}

	const bool bChangeSpeed = !FMath::IsNearlyEqual(MoveSpeedMult, 1.f);
	const UGameplayEffect* EffectDef = bChangeSpeed ? GetDefault<UDuckTimedSpeedEffect>() : GetDefault<UDuckTimedTagEffect>();
	FGameplayEffectSpec Spec(EffectDef, MakeEffectContext(), 1.f);
	if (bChangeSpeed)
	{
		Spec.SetSetByCallerMagnitude(GET_MEMBER_NAME_CHECKED(UDuckAttributeSet, MoveSpeed), MoveSpeedMult);
	}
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
