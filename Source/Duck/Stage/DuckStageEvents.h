#pragma once

#include "CoreMinimal.h"
#include "ActiveGameplayEffectHandle.h"
#include "Components/ActorComponent.h"
#include "DuckStageEvents.generated.h"

class ADuckEnemyCharacter;
class ADuckEventSite;
class ADuckRivalDuck;
class ADuckRivalRift;
class ADuckWorldBuilder;
class UDuckAbilitySystemComponent;

UENUM()
enum class EDuckStageEvent : uint8
{
	None,
	CursedTrove,	// Great loot that puts a curse on the party for a while
	RivalDuck,		// A bandit duck empties chests until it is beaten or gets away
	Trial			// A bell that starts a race against the clock
};

UENUM()
enum class EDuckEventState : uint8
{
	Idle,
	Active,
	Won,
	Lost
};

/** What the Cursed Trove does to the whole party. */
UENUM()
enum class EDuckCurse : uint8
{
	Frailty,	// Less max health
	Frenzy,		// Faster, stronger enemies
	Hunted		// Elite packs come for the party
};

/** The event card on everyone's HUD. */
USTRUCT()
struct FDuckEventHud
{
	GENERATED_BODY()

	UPROPERTY() EDuckStageEvent Type = EDuckStageEvent::None;
	UPROPERTY() EDuckEventState State = EDuckEventState::Idle;
	UPROPERTY() FString Title;
	UPROPERTY() FString Objective;
	UPROPERTY() int32 Count = 0;
	UPROPERTY() int32 Target = 0;		// 0 = no counter
	UPROPERTY() float EndServerTime = 0.f;	// 0 = no clock
	UPROPERTY() float Duration = 0.f;
	/** Something to walk to, or null. */
	UPROPERTY() TObjectPtr<AActor> Marker;
};

/** Server only. Places random events in each stage and runs them. Lives on the game mode. */
UCLASS()
class DUCK_API UDuckStageEventComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckStageEventComponent();
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** The stage has been built and the party is at its start. */
	void BeginStage(int32 StageIndex);
	/** The stage is over: boss travel, wipe, restart, menu or Haven. Removes every event actor, curse and card. */
	void EndStage();

	/** Starts one now, near Location. For tests. */
	bool ForceEvent(EDuckStageEvent Type, const FVector& Location);

	/** Someone used an idle site. False while another event is running. */
	bool StartAt(ADuckEventSite* Site);

	/** Leaves an idle site at a spot on the ground. Trove variants are EDuckCurse, trial variants 0 = slay and 1 = feathers. */
	ADuckEventSite* PlaceSite(EDuckStageEvent Type, const FVector& Ground, int32 Variant = -1);
	bool IsActive() const;
	bool IsStageOpen() const { return bStageOpen; }
	bool IsRivalDue() const { return RivalIn >= 0.f; }
	ADuckRivalDuck* GetRival() const { return Rival.Get(); }

private:
	bool bStageOpen = false;
	TSet<EDuckStageEvent> LastStage;	// Types not to repeat in the next stage
	float RivalIn = -1.f;				// Seconds until the rival comes. Below 0 = it does not.
	float CardLeft = 0.f;				// The won or lost card stays this long
	float PackIn = 0.f;
	float EndsAt = 0.f;
	int32 WaveSize = 0;
	int32 BellPlayers = 0;				// Party size the idle bells were written for
	float RivalStay = 0.f;				// Seconds the rival has been here
	EDuckCurse Curse = EDuckCurse::Frailty;

	TArray<TWeakObjectPtr<ADuckEventSite>> Sites;
	TWeakObjectPtr<ADuckEventSite> Current;
	TArray<TWeakObjectPtr<AActor>> Props;	// Feathers and the rift
	TWeakObjectPtr<ADuckRivalDuck> Rival;
	TWeakObjectPtr<ADuckRivalRift> Rift;
	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> Wave;	// Foes this event called in
	TSet<TWeakObjectPtr<AActor>> Counted;

	struct FCursed
	{
		TWeakObjectPtr<UDuckAbilitySystemComponent> Target;
		FActiveGameplayEffectHandle Effect;
		float HealthTaken = 0.f;
	};
	TArray<FCursed> Cursed;

	class ADuckGameState* State() const;
	ADuckWorldBuilder* Land() const;
	float Now() const;
	FDuckEventHud* Show(EDuckStageEvent Type, const FString& Title, const FString& Objective, float Seconds, AActor* Marker);
	void Finish(bool bWon, const FString& Title, const FString& Objective);
	void Cleanup();

	/** A flat, reachable place with room to fight, away from everything else in the stage. */
	bool FindSpot(FVector& OutGround) const;
	bool PlanFeathers(const FVector& From, TArray<FVector>& Out) const;
	bool CanWalk(const FVector& From, const FVector& To) const;

	void TickCurse(float DeltaTime);
	void ApplyCurse();
	void LiftCurse();
	bool SpawnRival(const FVector& Near);
	void TickRival();
	void TickTrial(float DeltaTime);

	/** Relics (and gold) burst out of From. */
	void DropRelics(const FVector& From, const TArray<class UDuckRelicData*>& Relics, int32 Gold, int32 Items = 0) const;
	class UDuckRelicData* RollChestRelic() const;
};
