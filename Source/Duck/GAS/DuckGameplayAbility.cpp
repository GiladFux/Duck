#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckProc.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckInventoryComponent.h"
#include "Core/DuckPlayerState.h"
#include "Character/DuckCharacterBase.h"
#include "Character/DuckPlayerCharacter.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerState.h"

UDuckGameplayAbility::UDuckGameplayAbility()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalPredicted;
	// The client is done as soon as its own part is. The server still has strikes and meteors to go.
	NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnlyTermination;
	ActivationBlockedTags.AddTag(DuckTags::State_Dead);
	ActivationBlockedTags.AddTag(DuckTags::State_Downed);
	ActivationBlockedTags.AddTag(DuckTags::State_Stunned);
}

FText UDuckGameplayAbility::GetFormattedDescription(float DurationScale) const
{
	FFormatNamedArguments Args;
	AddDescriptionArguments(Args, DurationScale);
	return FText::Format(AbilityDescription, Args);
}

FString UDuckGameplayAbility::GetProcText() const
{
	if (ProcCoefficient < 0.f) return FString();
	const FString First = DuckProcNumber(ProcCoefficient);
	FFormatNamedArguments Args;
	Args.Add(TEXT("Proc"), FText::FromString(First));
	Args.Add(TEXT("Proc2"), FText::FromString(DuckProcNumber(SecondaryProcCoefficient)));
	return ProcDetail.IsEmpty() ? First : FText::Format(ProcDetail, Args).ToString();
}

float UDuckGameplayAbility::GetEffectiveCooldown(const UAbilitySystemComponent* ASC) const
{
	float EffectiveCD = BaseCooldown;
	if (const UDuckAttributeSet* AS = ASC ? ASC->GetSet<UDuckAttributeSet>() : nullptr)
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
	return FMath::Max(0.08f, EffectiveCD);
}

bool UDuckGameplayAbility::CheckCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (CooldownTag.IsValid() && ActorInfo && ActorInfo->AbilitySystemComponent.IsValid())
	{
		if (ActorInfo->AbilitySystemComponent->HasMatchingGameplayTag(CooldownTag))
		{
			if (ActorInfo->IsNetAuthority())
			{
				return false;
			}

			// A remote client may ask one round trip early, so latency does not slow its fire rate. The server still decides.
			const UDuckAbilitySystemComponent* ASC = Cast<UDuckAbilitySystemComponent>(ActorInfo->AbilitySystemComponent.Get());
			const APlayerState* PS = Cast<APlayerState>(ActorInfo->OwnerActor.Get());
			float Remaining = 0.f, Total = 0.f;
			if (!ASC || !PS || (ASC->GetCooldownRemainingForTag(CooldownTag, Remaining, Total) && Remaining > PS->GetPingInMilliseconds() * 0.001f))
			{
				return false;
			}
		}
	}
	return Super::CheckCooldown(Handle, ActorInfo, OptionalRelevantTags);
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

	FGameplayEffectSpec Spec(GetDefault<UDuckTimedTagEffect>(), ASC->MakeEffectContext(), 1.0f);
	Spec.SetDuration(GetEffectiveCooldown(ASC) + GetBusySeconds(ActorInfo), true);
	Spec.DynamicGrantedTags.AddTag(CooldownTag);
	ASC->ApplyGameplayEffectSpecToSelf(Spec);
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

	const ADuckCharacterBase* DuckChar = Cast<ADuckCharacterBase>(Avatar);
	if (DuckChar && DuckChar->GetWeaponMuzzleLocation(OutMuzzleOrStart))
	{
		// If the barrel is poking through a wall or the ground, pull the shot back to the near side
		FHitResult Blocked;
		FCollisionQueryParams Params;
		Params.AddIgnoredActor(Avatar);
		if (Avatar->GetWorld()->SweepSingleByObjectType(
			Blocked,
			Avatar->GetActorLocation(),
			OutMuzzleOrStart,
			FQuat::Identity,
			FCollisionObjectQueryParams(ECC_WorldStatic),
			FCollisionShape::MakeSphere(18.f),
			Params) && !Blocked.bStartPenetrating)
		{
			OutMuzzleOrStart = Blocked.Location;
		}
	}
	else
	{
		OutMuzzleOrStart = Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * 75.f + FVector(0.f, 0.f, 45.f);
	}

	if (const ADuckPlayerCharacter* PlayerChar = Cast<ADuckPlayerCharacter>(Avatar))
	{
		return PlayerChar->GetAimDirectionFromPoint(OutMuzzleOrStart, TraceDistance);
	}

	return Avatar->GetActorForwardVector();
}

float UDuckGameplayAbility::GetWeaponBonus(float FDuckStatBonus::* Stat) const
{
	const APawn* Avatar = Cast<APawn>(GetAvatarActorFromActorInfo());
	const ADuckPlayerState* PS = Avatar ? Avatar->GetPlayerState<ADuckPlayerState>() : nullptr;
	return PS && PS->GetInventoryComponent() ? PS->GetInventoryComponent()->GetWeaponStats().*Stat : 0.f;
}

float UDuckGameplayAbility::Reach(float Distance) const
{
	return Distance * UDuckRelicComponent::GetAreaScale(GetAvatarActorFromActorInfo());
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
