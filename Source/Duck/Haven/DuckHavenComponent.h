#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DuckTypes.h"
#include "DuckHavenComponent.generated.h"

class ADuckPlayerCharacter;
class ADuckPlayerState;
class AGameStateBase;
class UDuckRelicData;

UENUM()
enum class EDuckHavenStat : uint8
{
	Health,
	Attack,
	Speed,
	Count UMETA(Hidden)
};

UENUM()
enum class EDuckRacePhase : uint8
{
	Idle,
	Ready,		// Standing behind the start line
	Running,
	TooSlow,	// Finished without a reward or never finished, may try again
	Finished	// Paid out, once per visit
};

/** One player's Duck Power, bought stats and progress during a visit to Duck Haven. Lives on the PlayerState. */
UCLASS()
class DUCK_API UDuckHavenComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckHavenComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static constexpr int32 NumStats = 3;
	static_assert(NumStats == static_cast<int32>(EDuckHavenStat::Count));

	UPROPERTY(Replicated)
	int32 DuckPower = 0;

	/** Flat amounts bought so far. They are part of the hero's base stats, so percentages multiply them. */
	UPROPERTY(Replicated)
	float Bonus[3] = {};

	/** What one Duck Power adds at the current level */
	UPROPERTY(Replicated)
	float Gain[3] = {};

	/** Gold turned into Duck Power on arrival, and the chest price that was used */
	UPROPERTY(Replicated)
	int32 ConvertedGold = 0;

	UPROPERTY(Replicated)
	int32 ConvertedPower = 0;

	UPROPERTY(Replicated)
	int32 ChestPrice = 0;

	UPROPERTY(Replicated)
	int32 BoughtOffers = 0;

	UPROPERTY(Replicated)
	uint8 UsedAltarTiers = 0;

	/** Wants to leave for the next stage */
	UPROPERTY(Replicated)
	bool bReady = false;

	UPROPERTY(Replicated)
	EDuckRacePhase RacePhase = EDuckRacePhase::Idle;

	/** Gate to reach next. 0 is the start and NumSections the finish. */
	UPROPERTY(Replicated)
	int32 NextGate = 0;

	UPROPERTY(Replicated)
	double RaceStartTime = 0.;

	/** The last finish, or 0 when the race ended without one */
	UPROPERTY(Replicated)
	float RaceTime = 0.f;

	UPROPERTY(Replicated)
	int32 RaceFalls = 0;

	/** Relics won by the last finish */
	UPROPERTY(Replicated)
	int32 RacePowerWon = 0;

	UPROPERTY(Replicated)
	int32 RaceRelicsWon = 0;

	// --- Server ---
	/** Turns the player's gold into Duck Power and clears the choices of the previous visit */
	void BeginVisit(int32 InChestPrice);
	void ResetForNewRun();
	bool SpendDuckPower(int32 Amount);
	void MarkBought(int32 OfferIndex) { BoughtOffers |= 1 << OfferIndex; }
	bool BuyStat(EDuckHavenStat Stat, int32 Count);
	/** Given lists one relic ID per copy: either the Sacrifice of this rarity or enough ordinary relics */
	bool Sacrifice(EDuckRarity Rarity, const TArray<FName>& Given, const TArray<FName>& Rewards);
	void StartRace();
	/** Runs the race and brings players without a race back into the garden */
	void TickVisit(float DeltaTime);
	/** Pays a finish time, for the race and its tests */
	void FinishRace(float Seconds);
	/** Puts the hero down and turns the camera */
	void MoveHero(const FTransform& Pose) const;

	UFUNCTION(Server, Reliable)
	void ServerBuyStat(EDuckHavenStat Stat, int32 Count);

	UFUNCTION(Server, Reliable)
	void ServerSacrifice(EDuckRarity Rarity, const TArray<FName>& Given, const TArray<FName>& Rewards);

	/** Gives up and goes back to the garden */
	UFUNCTION(Server, Reliable)
	void ServerLeaveRace();

	/** Local: how long the leave key has been held, up to 1 */
	float LeaveHold = 0.f;

	/** Time to read the race result before the way back */
	static constexpr float ReturnDelay = 5.f;

	// --- Shared ---
	bool IsRacing() const { return RacePhase == EDuckRacePhase::Ready || RacePhase == EDuckRacePhase::Running; }
	bool HasBought(int32 OfferIndex) const { return (BoughtOffers & (1 << OfferIndex)) != 0; }
	bool HasUsedAltar(EDuckRarity Rarity) const { return (UsedAltarTiers & (1 << static_cast<uint8>(Rarity))) != 0; }
	/** Relics the altar offers in return. Leaves out the given ones unless nothing else is left. */
	TArray<UDuckRelicData*> GetAltarRewards(EDuckRarity Rarity, TConstArrayView<FName> Given) const;
	/** Seconds on the race clock right now */
	float GetRaceClock() const;

	/** Players ready to leave out of everyone in the game */
	static void CountReady(const AGameStateBase* State, int32& OutReady, int32& OutTotal);

private:
	FVector LastRaceLocation = FVector::ZeroVector;
	float AwayTime = 0.f;

	void TickRace();
	void ReturnToCourse();
	int32 GetLane() const;
	ADuckPlayerState* GetPlayer() const;
	ADuckPlayerCharacter* GetHero() const;
	void GrantRelic(UDuckRelicData* Relic);
	void Celebrate(const FLinearColor& Color) const;
};
