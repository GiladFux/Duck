#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GameplayEffectExtension.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Net/UnrealNetwork.h"

UDuckAttributeSet::UDuckAttributeSet()
{
	InitHealth(150.f);
	InitMaxHealth(150.f);
	InitShield(0.f);
	InitMaxShield(50.f);

	InitAttackPower(22.f);
	InitDamageBonus(0.f);
	InitAttackSpeed(1.0f);
	InitCritChance(0.10f);
	InitCritMultiplier(1.75f);
	InitCooldownReduction(0.f);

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
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, AttackPower, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, DamageBonus, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, AttackSpeed, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, CritChance, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, CritMultiplier, COND_None, REPNOTIFY_Always);
	DOREPLIFETIME_CONDITION_NOTIFY(UDuckAttributeSet, CooldownReduction, COND_None, REPNOTIFY_Always);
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
		NewValue = FMath::Clamp(NewValue, 0.f, GetMaxHealth());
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
		// Duck Power can buy speed without end, and the fastest race times need a lot of it.
		NewValue = FMath::Clamp(NewValue, 180.f, 3600.f);
	}
}

void UDuckAttributeSet::PostAttributeChange(const FGameplayAttribute& Attribute, float OldValue, float NewValue)
{
	Super::PostAttributeChange(Attribute, OldValue, NewValue);
	if (Attribute == GetMaxHealthAttribute() && NewValue < OldValue && GetOwningActor() && GetOwningActor()->HasAuthority())
	{
		if (GetShield() > NewValue) SetShield(NewValue);
		if (GetHealth() > NewValue) SetHealth(NewValue);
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
			const float HealthBefore = GetHealth();

			// Shield absorbs damage first
			const float CurrentShield = GetShield();
			const float Absorbed = FMath::Min(CurrentShield, DamageDone);
			const bool bBarrierBroken = CurrentShield > 0.f && DamageDone >= CurrentShield;
			if (CurrentShield > 0.f)
			{
				SetShield(CurrentShield - Absorbed);
				RemainingDamage -= Absorbed;
			}

			if (RemainingDamage > 0.f)
			{
				if (auto* Hurt = Cast<ADuckPlayerState>(GetOwningActor())) Hurt->LoseFlawless();
				float NewHealth = FMath::Clamp(GetHealth() - RemainingDamage, 0.f, GetMaxHealth());
				// Keep barrier breaks, low-health triggers and healing testable.
				if (NewHealth <= 0.f && TargetAvatar)
				{
					const APawn* Pawn = Cast<APawn>(TargetAvatar);
					const auto* PC = Pawn ? Cast<ADuckPlayerController>(Pawn->GetController()) : nullptr;
					if (PC && PC->IsSandbox() && PC->bSandboxImmortal) NewHealth = 1.f;
				}
				SetHealth(NewHealth);
			}

			const FVector HitLoc = Context.GetHitResult()
				? FVector(Context.GetHitResult()->ImpactPoint)
				: (TargetAvatar ? TargetAvatar->GetActorLocation() + FVector(0.f, 0.f, 60.f) : FVector::ZeroVector);

			if (auto* Attacker = bIsCrit && SourceASC && SourceAvatar != TargetAvatar ? Cast<ADuckPlayerState>(SourceASC->GetOwnerActor()) : nullptr)
			{
				Attacker->CountFeat(EDuckFeat::RunCrits);
			}
			OnDamageTaken.Broadcast(SourceAvatar, DamageDone, bIsCrit, HitLoc);

			// Run summary: what was really lost. A boss may just have been held at its next phase.
			const float Lost = Absorbed + FMath::Max(0.f, HealthBefore - GetHealth());
			if (auto* Hurt = Cast<ADuckPlayerState>(GetOwningActor())) Hurt->RunStats.DamageTaken += Lost;
			else if (auto* Dealer = SourceASC ? Cast<ADuckPlayerState>(SourceASC->GetOwnerActor()) : nullptr)
			{
				const auto* DuckASC = Cast<UDuckAbilitySystemComponent>(SourceASC);
				Dealer->RecordDamage(TargetAvatar, Lost, DuckASC ? DuckASC->GetCurrentHit().GetSource() : NAME_None);
			}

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
				// A ward can restore Barrier during OnDamaged. Use the pre-hit value.
				if (bBarrierBroken && GetHealth() > 0.f)
				{
					DamagedPayload.EventTag = DuckTags::Event_Combat_OnBarrierBreak;
					UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(TargetAvatar, DamagedPayload.EventTag, DamagedPayload);
				}
			}

			if (SourceAvatar && SourceAvatar != TargetAvatar && ProcCoeff > 0.01f)
			{
				FGameplayEventData HitPayload;
				HitPayload.EventTag = DuckTags::Event_Combat_OnHit;
				HitPayload.Instigator = SourceAvatar;
				HitPayload.Target = TargetAvatar;
				HitPayload.EventMagnitude = DamageDone * ProcCoeff;
				HitPayload.OptionalObject = Data.EffectSpec.Def;
				HitPayload.InstigatorTags.AppendTags(Data.EffectSpec.GetDynamicAssetTags());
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
					KillPayload.InstigatorTags.AppendTags(Data.EffectSpec.GetDynamicAssetTags());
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
}

void UDuckAttributeSet::OnRep_Health(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, Health, OldValue); }
void UDuckAttributeSet::OnRep_MaxHealth(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, MaxHealth, OldValue); }
void UDuckAttributeSet::OnRep_Shield(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, Shield, OldValue); }
void UDuckAttributeSet::OnRep_MaxShield(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, MaxShield, OldValue); }
void UDuckAttributeSet::OnRep_AttackPower(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, AttackPower, OldValue); }
void UDuckAttributeSet::OnRep_DamageBonus(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, DamageBonus, OldValue); }
void UDuckAttributeSet::OnRep_AttackSpeed(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, AttackSpeed, OldValue); }
void UDuckAttributeSet::OnRep_CritChance(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, CritChance, OldValue); }
void UDuckAttributeSet::OnRep_CritMultiplier(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, CritMultiplier, OldValue); }
void UDuckAttributeSet::OnRep_CooldownReduction(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, CooldownReduction, OldValue); }
void UDuckAttributeSet::OnRep_MoveSpeed(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, MoveSpeed, OldValue); }
void UDuckAttributeSet::OnRep_LifeSteal(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, LifeSteal, OldValue); }
void UDuckAttributeSet::OnRep_GoldMultiplier(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, GoldMultiplier, OldValue); }
void UDuckAttributeSet::OnRep_BonusJumps(const FGameplayAttributeData& OldValue) { GAMEPLAYATTRIBUTE_REPNOTIFY(UDuckAttributeSet, BonusJumps, OldValue); }
