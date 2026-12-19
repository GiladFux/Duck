#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayTagContainer.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "DuckRelicComponent.generated.h"

class UDuckRelicData;
class UDuckAbilitySystemComponent;
struct FDuckRelicProcDefinition;

USTRUCT(BlueprintType)
struct FDuckRelicEntry : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	TObjectPtr<UDuckRelicData> Relic = nullptr;

	UPROPERTY(BlueprintReadOnly)
	int32 StackCount = 0;
};

USTRUCT(BlueprintType)
struct FDuckRelicList : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDuckRelicEntry> Entries;

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FDuckRelicEntry, FDuckRelicList>(Entries, DeltaParms, *this);
	}
};

template<>
struct TStructOpsTypeTraits<FDuckRelicList> : public TStructOpsTypeTraitsBase2<FDuckRelicList>
{
	enum { WithNetDeltaSerializer = true };
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDuckOnRelicAdded, UDuckRelicData*, Relic, int32, NewStackCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FDuckOnRelicsChanged);

UCLASS(ClassGroup=(Duck), meta=(BlueprintSpawnableComponent))
class DUCK_API UDuckRelicComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckRelicComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(BlueprintAssignable, Category = "Relics")
	FDuckOnRelicAdded OnRelicAdded;

	UPROPERTY(BlueprintAssignable, Category = "Relics")
	FDuckOnRelicsChanged OnRelicsChanged;

	UPROPERTY(ReplicatedUsing = OnRep_Relics, BlueprintReadOnly, Category = "Relics")
	FDuckRelicList Relics;

	UFUNCTION(BlueprintCallable, Category = "Relics")
	void BindToASC(UDuckAbilitySystemComponent* InASC);

	UFUNCTION(BlueprintCallable, Category = "Relics")
	void AddRelic(UDuckRelicData* Relic, int32 Count = 1);

	UFUNCTION(BlueprintCallable, Category = "Relics")
	int32 GetRelicStacks(const UDuckRelicData* Relic) const;

	UFUNCTION(BlueprintCallable, Category = "Relics")
	int32 GetRelicStacksById(FName RelicId) const;

	UFUNCTION(BlueprintCallable, Category = "Relics")
	int32 GetTotalRelicCount() const;

	UFUNCTION(BlueprintCallable, Category = "Relics")
	void ReapplyAllPassiveEffects();

	UFUNCTION(BlueprintCallable, Category = "Relics")
	void ClearRelics();

protected:
	TWeakObjectPtr<UDuckAbilitySystemComponent> BoundASC;
	TMap<TObjectPtr<UDuckRelicData>, FActiveGameplayEffectHandle> ActivePassiveHandles;
	TMap<FName, double> ProcCooldownMap;
	// Per-wielder combos are evaluated on the server, without timers on the victims.
	TWeakObjectPtr<AActor> CoilAnchor;
	double CoilExpires = 0.;
	TWeakObjectPtr<AActor> LanternTarget;
	double LanternExpires = 0.;
	int32 LanternHits = 0;
	int32 UnhurtKills = 0;
	bool bResolvingNova = false;

	void HandleCombatEvent(FGameplayTag EventTag, const FGameplayEventData* Payload);
	void ExecuteProc(const UDuckRelicData* Relic, const FDuckRelicProcDefinition& Proc, int32 Stacks, const FGameplayEventData* Payload);

	UFUNCTION()
	void OnRep_Relics();
};
