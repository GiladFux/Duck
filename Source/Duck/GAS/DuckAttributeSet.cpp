#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "GameplayEffectExtension.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Net/UnrealNetwork.h"

UDuckAttributeSet::UDuckAttributeSet()
{
	InitHealth(150.f);
	InitMaxHealth(150.f);
	InitShield(0.f);
	InitMaxShield(50.f);
	InitStamina(100.f);
	InitMaxStamina(100.f);

	InitAttackPower(22.f);
	InitAttackSpeed(1.0f);
	InitCritChance(0.10f);
	InitCritMultiplier(1.75f);
	InitArmorPenetration(0.f);
	InitCooldownReduction(0.f);

	InitArmor(10.f);
	InitMoveSpeed(620.f);
	InitLifeSteal(0.f);
	InitGoldMultiplier(1.0f);
	InitBonusJumps(0.f);

	InitIncomingDamage(0.f);
	InitIncomingHeal(0.f);
}

void UDuckAttributeSet::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, Health, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, MaxHealth, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, Shield, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, MaxShield, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, Stamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, MaxStamina, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, AttackPower, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, AttackSpeed, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, CritChance, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, CritMultiplier, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, ArmorPenetration, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, CooldownReduction, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, Armor, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, MoveSpeed, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, LifeSteal, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, GoldMultiplier, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, BonusJumps, COND_None, REPNOTIFY_Always);
}

void UDuckAttributeSet::PreAttributeChange(const FGameplayAttribute& Attribute, float& NewValue)
{
	Super::PreAttributeChange(Attribute, NewValue);

	if (Attribute == GetHealthAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
		if (NewValue > 0.f)
		{
			bOutOfHealthTriggered = false;
		}
	}
	else if (Attribute == GetMaxHealthAttribute())
	{
		NewValue = FMath::Max(NewValue, 1.f);
	}
	else if (Attribute == GetShieldAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, FMath::Max(GetMaxShield(), 10000.f));
	}
	else if (Attribute == GetStaminaAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxStamina());
	}
	else if (Attribute == GetCritChanceAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 1.0f);
	}
	else if (Attribute == GetAttackSpeedAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.2f, 5.0f);
	}
	else if (Attribute == GetCooldownReductionAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 0.f, 0.75f);
	}
	else if (Attribute == GetMoveSpeedAttribute())
	{
		NewValue = FMath::Clamp(NewValue, 180.f, 1400.f);
	}
}

void UDuckAttributeSet::PostGameplayEffectExecute(const FGameplayEffectModCallbackData& Data)
{
	Super::PostGameplayEffectExecute(Data);

	const FGameplayEffectContextHandle Context = Data.EffectSpec.GetContext();
	UAbilitySystemComponent* SourceASC = Context.GetOriginalInstigatorAbilitySystemComponent();
	AActor* SourceAvatar = SourceASC ? SourceASC->GetAvatarActor() : Context.GetInstigator();
	AActor* TargetAvatar = Data.Target.GetAvatarActor();

	if (Data.EvaluatedData.Attribute == GetIncomingDamageAttribute())
	{
		const float DamageDone = GetIncomingDamage();
		SetIncomingDamage(0.f);

		if (DamageDone > 0.f && !bOutOfHealthTriggered)
		{
			const bool bIsCrit = Data.EffectSpec.GetDynamicAssetTags().HasTag(DuckTags::Damage_Critical);
			float RemainingDamage = DamageDone;

			// Shield absorbs damage first
			const float CurrentShield = GetShield();
			if (CurrentShield > 0.f)
			{
				const float Absorbed = FMath::Min(CurrentShield, RemainingDamage);
				SetShield(CurrentShield - Absorbed);
				RemainingDamage -= Absorbed;
			}

			if (RemainingDamage > 0.f)
			{
				const float NewHealth = FMath::Clamp(GetHealth() - RemainingDamage, 0.f, GetMaxHealth());
				SetHealth(NewHealth);
			}

			const FVector HitLoc = Context.GetHitResult()
				? FVector(Context.GetHitResult()->ImpactPoint)
				: (TargetAvatar ? TargetAvatar->GetActorLocation() + FVector(0.f, 0.f, 60.f) : FVector::ZeroVector);

			OnDamageTaken.Broadcast(SourceAvatar, DamageDone, bIsCrit, HitLoc);

			// Broadcast Gameplay Events for Roguelike Relic Procs
			const float ProcCoeff = Data.EffectSpec.GetSetByCallerMagnitude(DuckTags::Data_ProcCoefficient, false, 1.0f);
			if (TargetAvatar)
			{
				FGameplayEventData DamagedPayload;
				DamagedPayload.EventTag = DuckTags::Event_Combat_OnDamaged;
				DamagedPayload.Instigator = SourceAvatar;
				DamagedPayload.Target = TargetAvatar;
				DamagedPayload.EventMagnitude = DamageDone;
				UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(TargetAvatar, DuckTags::Event_Combat_OnDamaged, DamagedPayload);
			}

			if (SourceAvatar && SourceAvatar != TargetAvatar && ProcCoeff > 0.01f)
			{
				FGameplayEventData HitPayload;
				HitPayload.EventTag = DuckTags::Event_Combat_OnHit;
				HitPayload.Instigator = SourceAvatar;
				HitPayload.Target = TargetAvatar;
				HitPayload.EventMagnitude = DamageDone * ProcCoeff;
				HitPayload.OptionalObject = Data.EffectSpec.Def;
				UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(SourceAvatar, DuckTags::Event_Combat_OnHit, HitPayload);

				if (bIsCrit)
				{
					HitPayload.EventTag = DuckTags::Event_Combat_OnCrit;
					UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(SourceAvatar, DuckTags::Event_Combat_OnCrit, HitPayload);
				}
			}

			// Check death / downed
			if (GetHealth() <= 0.f && !bOutOfHealthTriggered)
			{
				bOutOfHealthTriggered = true;

				if (SourceAvatar && SourceAvatar != TargetAvatar)
				{
					FGameplayEventData KillPayload;
					KillPayload.EventTag = DuckTags::Event_Combat_OnKill;
					KillPayload.Instigator = SourceAvatar;
					KillPayload.Target = TargetAvatar;
					KillPayload.EventMagnitude = DamageDone;
					UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(SourceAvatar, DuckTags::Event_Combat_OnKill, KillPayload);
				}

				OnOutOfHealth.Broadcast(SourceAvatar, Context.GetEffectCauser(), DamageDone);
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetIncomingHealAttribute())
	{
		const float HealDone = GetIncomingHeal();
		SetIncomingHeal(0.f);

		if (HealDone > 0.f)
		{
			SetHealth(FMath::Clamp(GetHealth() + HealDone, 0.f, GetMaxHealth()));
			if (GetHealth() > 0.f)
			{
				bOutOfHealthTriggered = false;
			}
		}
	}
	else if (Data.EvaluatedData.Attribute == GetHealthAttribute())
	{
		SetHealth(FMath::Clamp(GetHealth(), 0.f, GetMaxHealth()));
	}
	else if (Data.EvaluatedData.Attribute == GetStaminaAttribute())
	{
		SetStamina(FMath::Clamp(GetStamina(), 0.f, GetMaxStamina()));
	}
}

void UDuckAttributeSet::OnRep_Health(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, Health, OldValue); }
void UDuckAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, MaxHealth, OldValue); }
void UDuckAttributeSet::OnRep_Shield(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, Shield, OldValue); }
void UDuckAttributeSet::OnRep_MaxShield(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, MaxShield, OldValue); }
void UDuckAttributeSet::OnRep_Stamina(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, Stamina, OldValue); }
void UDuckAttributeSet::OnRep_MaxStamina(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, MaxStamina, OldValue); }
void UDuckAttributeSet::OnRep_AttackPower(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, AttackPower, OldValue); }
void UDuckAttributeSet::OnRep_AttackSpeed(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, AttackSpeed, OldValue); }
void UDuckAttributeSet::OnRep_CritChance(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, CritChance, OldValue); }
void UDuckAttributeSet::OnRep_CritMultiplier(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, CritMultiplier, OldValue); }
void UDuckAttributeSet::OnRep_ArmorPenetration(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, ArmorPenetration, OldValue); }
void UDuckAttributeSet::OnRep_CooldownReduction(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, CooldownReduction, OldValue); }
void UDuckAttributeSet::OnRep_Armor(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, Armor, OldValue); }
void UDuckAttributeSet::OnRep_MoveSpeed(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, MoveSpeed, OldValue); }
void UDuckAttributeSet::OnRep_LifeSteal(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, LifeSteal, OldValue); }
void UDuckAttributeSet::OnRep_GoldMultiplier(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, GoldMultiplier, OldValue); }
void UDuckAttributeSet::OnRep_BonusJumps(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, BonusJumps, OldValue); }
