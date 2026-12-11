#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Character/DuckCharacterBase.h"
#include "Character/DuckPlayerCharacter.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Camera/CameraComponent.h"

UDuckGameplayAbility::UDuckGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	ActivationBlockedTags.AddTag(DuckTags::State_Dead);
	ActivationBlockedTags.AddTag(DuckTags::State_Downed);
	ActivationBlockedTags.AddTag(DuckTags::State_Stunned);
}

bool UDuckGameplayAbility::CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (CooldownTag.IsValid() && ActorInfo && ActorInfo->AbilitySystemComponent.IsValid())
	{
		if (ActorInfo->AbilitySystemComponent->HasMatchingGameplayTag(CooldownTag))
		{
			return false;
		}
	}
	return Super::CheckCooldown(Handle, ActorInfo, OptionalRelevantTags);
}

bool UDuckGameplayAbility::CheckCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (StaminaCost > 0.f && ActorInfo && ActorInfo->AbilitySystemComponent.IsValid())
	{
		if (const UDuckAttributeSet* AS = ActorInfo->AbilitySystemComponent->GetSet<UDuckAttributeSet>())
		{
			if (AS->GetStamina() < StaminaCost)
			{
				return false;
			}
		}
	}
	return Super::CheckCost(Handle, ActorInfo, OptionalRelevantTags);
}

void UDuckGameplayAbility::ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	if (!CooldownTag.IsValid() || BaseCooldown <= 0.f || !ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		return;
	}

	UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
	if (!ASC->GetOwner() || !ASC->GetOwner()->HasAuthority())
	{
		return;
	}

	float EffectiveCD = BaseCooldown;
	if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
	{
		if (bScaleCooldownWithAttackSpeed)
		{
			EffectiveCD /= FMath::Max(0.25f, AS->GetAttackSpeed());
		}
		else
		{
			EffectiveCD *= (1.0f - FMath::Clamp(AS->GetCooldownReduction(), 0.f, 0.75f));
		}
	}
	EffectiveCD = FMath::Max(0.08f, EffectiveCD);

	UGameplayEffect* CooldownGE = NewObject<UGameplayEffect>(GetTransientPackage(), NAME_None);
	CooldownGE->DurationPolicy = EGameplayEffectDurationType::HasDuration;
	CooldownGE->DurationMagnitude = FScalableFloat(EffectiveCD);

	FGameplayEffectSpec Spec(CooldownGE, ASC->MakeEffectContext(), 1.0f);
	Spec.DynamicGrantedTags.AddTag(CooldownTag);
	ASC->ApplyGameplayEffectSpecToSelf(Spec);
}

void UDuckGameplayAbility::ApplyCost(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	if (StaminaCost <= 0.f || !ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		return;
	}

	UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();
	if (!ASC->GetOwner() || !ASC->GetOwner()->HasAuthority())
	{
		return;
	}

	if (const UDuckAttributeSet* AS = ASC->GetSet<UDuckAttributeSet>())
	{
		ASC->SetNumericAttributeBase(UDuckAttributeSet::GetStaminaAttribute(), FMath::Max(0.f, AS->GetStamina() - StaminaCost));
	}
}

UDuckAbilitySystemComponent* UDuckGameplayAbility::GetDuckASC() const
{
	return Cast<UDuckAbilitySystemComponent>(GetAbilitySystemComponentFromActorInfo());
}

ADuckCharacterBase* UDuckGameplayAbility::GetDuckCharacter() const
{
	return Cast<ADuckCharacterBase>(GetAvatarActorFromActorInfo());
}

FVector UDuckGameplayAbility::GetAimDirection(FVector& OutMuzzleOrStart, float TraceDistance) const
{
	AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!Avatar)
	{
		OutMuzzleOrStart = FVector::ZeroVector;
		return FVector::ForwardVector;
	}

	OutMuzzleOrStart = Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * 75.f + FVector(0.f, 0.f, 45.f);

	if (const ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Avatar))
	{
		return PlayerChar->GetAimDirectionFromPoint(OutMuzzleOrStart, TraceDistance);
	}

	return Avatar->GetActorForwardVector();
}

void UDuckGameplayAbility::BroadcastAbilityUsedEvent() const
{
	if (AActor* Avatar = GetAvatarActorFromActorInfo())
	{
		if (Avatar->HasAuthority())
		{
			FGameplayEventData Payload;
			Payload.EventTag = DuckTags::Event_Combat_OnAbilityUsed;
			Payload.Instigator = Avatar;
			Payload.Target = Avatar;
			UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Avatar, DuckTags::Event_Combat_OnAbilityUsed, Payload);
		}
	}
}
