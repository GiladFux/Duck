#pragma once

#include "CoreMinimal.h"
#include "GAS/DuckProc.h"
#include "Components/ActorComponent.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "ActiveGameplayEffectHandle.h"
#include "GameplayTagContainer.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "DuckTypes.h"
#include "DuckRelicComponent.generated.h"

struct FDuckSynergyContrib;
class UDuckRelicData;
class UDuckAbilitySystemComponent;
class ADuckProjectile;
struct FDuckRelicProcDefinition;
struct FDuckSynergyContrib;

struct DUCK_API FDuckSynergyProfile
{
	// Triggers / Forms
	int32 WaveHitsRequired = 0;
	int32 WaveCount = 0;
	float WaveDamageScale = 0.f;

	int32 DashCount = 0;
	float DashDamageScale = 0.f;

	int32 OrbitalCount = 0;
	float OrbitalDamageScale = 0.f;
	int32 CritOrbitalCount = 0;		// The share of the prisms above that crits may launch
	float CritOrbitalDamageScale = 0.f;

	// Movement & Multiplication
	int32 PierceCount = 0;
	int32 BounceCount = 0;
	int32 SplitCount = 0;
	float SplitDamage = 0.f;	// Share of the hit's damage dealt by each split shot or echo slash
	float HomingStrength = 0.f;
	float SizeMultiplier = 1.f;
	float SpeedMultiplier = 1.f;

	// Payloads
	float BlastRadius = 0.f;
	float SlowDuration = 0.f;
	float SlowFraction = 0.f;

	// Echoing Armory (0 = not held)
	float WeaponShotScale = 0.f;

	// Multiplies damage the relics deal themselves. Stat bonuses and marks are not affected.
	float RelicDamageScale = 1.f;

	// Multiplies how long relic and ability effects last. SlowDuration above already includes it.
	float DurationScale = 1.f;

	// Multiplies the range and radius of relics and abilities. The sizes above do not include it.
	float AreaScale = 1.f;

	// Proc coefficients. Relics sharing one volley use the highest.
	float WaveProc = 0.f;
	float DashProc = 0.f;
	float OrbitalProc = 0.f;
	float SplitProc = 0.f;

	// Trigger booleans
	bool bHasWaveTrigger = false;
	bool bHasDashTrigger = false;
	bool bHasOrbitalTrigger = false;
	bool bHasBackstabTrigger = false;
	bool bHasAerialTrigger = false;
	bool bHasCritTrigger = false;

	bool HasAnyTrigger() const;
	bool HasAnyModifier() const;
	TArray<FString> GetActiveTriggerLabels() const;
	TArray<FString> GetActiveModifierLabels() const;
};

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

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Order-independent folded Synergy profile across all held relics */
	FDuckSynergyProfile GetSynergyProfile() const { return GetSynergyProfile(nullptr); }

	/** The same profile, as if the player also had one copy of Preview. Does nothing for a relic they already hold. */
	FDuckSynergyProfile GetSynergyProfile(const UDuckRelicData* Preview) const;

	/** Attack Power share of each shot in a relic volley. More shots deal more in total, but less each. */
	static float GetVolleyShotDamage(float Damage, int32 Count, float RelicDamageScale);
	/** Briar Mirror splits of one shot fired in a volley of VolleySize. */
	static int32 GetSplitsPerShot(int32 SplitCount, int32 VolleySize);
	/** Shots fired by a Fox Mask, King's Kite or Tempest Quiver trigger. */
	static int32 GetTriggerVolleyCount(const FDuckSynergyContrib& Syn, EDuckRelicProcType Type, int32 Stacks);

	/** How much longer Instigator's relic and ability effects last. 1 for anyone without a relic that extends them. */
	static float GetDurationScale(const AActor* Instigator);
	float GetDurationScale() const;

	/** Range and radius of Instigator's relics and abilities. 1 for anyone without a relic that widens them. */
	static float GetAreaScale(const AActor* Instigator);
	float GetAreaScale() const;

	/** Multipliers for base health regeneration and for all healing received. */
	float GetRegenScale() const;
	float GetHealingScale() const;

	/** Damage of every kind against elites, minibosses and bosses. */
	float GetBigFoeScale() const;

	/** Take-off speed of Instigator's jumps, compared with a hero without relics. Never more than twice the height. */
	static float GetJumpSpeedScale(const AActor* Instigator);

	/** Healing this hero gives to others. Only the weapon can raise it. */
	float GetGivenHealingScale() const;

	/** Ready orbiting Arcane Prisms (server-authoritative) */
	UFUNCTION(BlueprintCallable, Category = "Relics|Synergy")
	int32 GetReadyOrbitalCount() const { return ActiveOrbitals; }

	/** Unified composable projectile volley spawner with damage distribution and active projectile budget */
	void LaunchSynergyVolley(
		const FVector& Origin,
		const FVector& Direction,
		int32 Count,
		float FanHalfAngleDeg,
		float DamageScale,
		const FDuckProcInfo& Proc,
		EDuckProjectileStyle Style,
		uint8 Generation,
		EDuckAttackOrigin AttackOrigin,
		AActor* IgnoreOrPrimaryTarget = nullptr,
		FGameplayTag ElementTag = FGameplayTag(),
		float MaxRange = 0.f,
		const TFunction<void(ADuckProjectile&)>& Customize = nullptr);

	/** The relic behind each shot of a volley that several relics add to, for the run summary. */
	TArray<FName> GetShotSources(int32 FDuckSynergyContrib::* Count, float FDuckSynergyContrib::* PerExtraStack, bool bCritOnly = false) const;

	/** Weapon family of the equipped weapon. Works on clients too. */
	EDuckWeaponKind GetWeaponKind() const;

	/** Character-identity-aware hook called when primary melee/ranged attacks fire */
	void NotifyPrimaryAttackFired(
		const FVector& Origin,
		const FVector& Direction,
		bool bIsMelee,
		float BaseDamageScale,
		ADuckProjectile* PrimaryProjectile = nullptr);

	/** Applies movement, size/speed, slow, and blast modifiers onto a ranged player projectile (attenuated for multi-shot volleys) */
	void StampRangedProjectile(ADuckProjectile* Projectile, int32 VolleySize = 1) const;

	/** Briar Mirror: a sword hit is followed by one echo slash on the same foe */
	void NotifyMeleeHit(AActor* Target, float AttackScale, float ProcCoefficient);

	/** Riptide Comb: rolls whether the owner dodges a hit that is about to land */
	bool TryDodgeHit();

	/** Active synergy projectile budget helpers (shared with Briar Mirror splits) */
	bool CanSpawnSynergyProjectile();
	void RegisterSynergyProjectile(ADuckProjectile* Proj);

	/** Prevents Primary/Utility BroadcastAbilityUsedEvent from consuming AetherPrism orbitals */
	void SetSuppressNextAbilityUsedOrbital(bool bSuppress) { bSuppressNextAbilityUsedOrbital = bSuppress; }

	/** Launches ready orbiting prisms toward AimDir / PreferredTarget. Crits leave prisms from ability-only relics in orbit. */
	bool TryLaunchReadyOrbitals(const FVector& Origin, const FVector& AimDir, AActor* PreferredTarget = nullptr, bool bFromCrit = false,
		const FDuckProcInfo& Trigger = FDuckProcInfo());

	/** Syncs server orbital count/color to the avatar hero (called on possession, relic changes, resets) */
	void SyncOrbitalStateToHero(bool bGrantNewOrbitals = false);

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

	void RemoveOneRelic(UDuckRelicData* Relic);
	void ResetProcState();

protected:
	TWeakObjectPtr<UDuckAbilitySystemComponent> BoundASC;
	TMap<TObjectPtr<UDuckRelicData>, FActiveGameplayEffectHandle> ActivePassiveHandles;
	TMap<FName, double> ProcCooldownMap;
	// Per-wielder combos are evaluated on the server, without timers on the victims.
	double DodgeUntil = 0.;
	double LastEchoSlashTime = -1.;
	// Lucky Abacus tally, kept for the whole run.
	int32 AbacusKills = 0;
	int32 AbacusTallies = 0;
	int32 WaveAttackCounter = 0;
	int32 WeaponShotCounter = 0;
	bool bResolvingNova = false;
	bool bSuppressNextAbilityUsedOrbital = false;

	// Aether Prism orbiting projectiles (server-authoritative)
	int32 ActiveOrbitals = 0;
	float OrbitalRechargeTimer = 0.f;

	// Per-player active synergy projectile budget
	static constexpr int32 MaxActiveSynergyProjectiles = 28;
	TArray<TWeakObjectPtr<ADuckProjectile>> ActiveSynergyProjectiles;

	void PruneSynergyProjectiles();
	/** 1 plus a bonus of every held relic, counting copies */
	float SumBonus(float FDuckSynergyContrib::* First, float FDuckSynergyContrib::* PerExtraStack) const;
	/** Echoing Armory: fires the shot that belongs to the equipped weapon */
	void FireWeaponShot(const FVector& Origin, const FVector& Direction, float AttackScale, const FDuckSynergyProfile& Profile);
	AActor* FindBestHomingTarget(const FVector& Origin, const FVector& AimDir, AActor* PreferredTarget = nullptr, float MaxRange = 2600.f) const;

	/** Volt Coil: a random foe near From that an orb can reach, or null */
	AActor* PickCoilTarget(const AActor* From) const;

	void HandleCombatEvent(FGameplayTag EventTag, const FGameplayEventData* Payload);
	void ExecuteProc(const UDuckRelicData* Relic, const FDuckRelicProcDefinition& Proc, int32 Stacks, const FGameplayEventData* Payload, const FDuckProcInfo& Trigger);

	UFUNCTION()
	void OnRep_Relics();
};
