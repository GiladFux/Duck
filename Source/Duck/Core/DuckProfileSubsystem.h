#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Core/DuckAchievements.h"
#include "DuckProfileSubsystem.generated.h"

class UDuckItemData;
class UDuckRelicData;

/** How much of one run is already part of the totals. */
USTRUCT()
struct FDuckRunLedger
{
	GENERATED_BODY()

	UPROPERTY() FGuid Run;
	UPROPERTY() TMap<FName, int32> Counted;	// Counter -> value, and achievement id -> 1 for runs that counted for it
};

/** What this player has earned, on this machine. */
UCLASS()
class DUCK_API UDuckProfileSave : public USaveGame
{
	GENERATED_BODY()

public:
	static constexpr int32 CurrentVersion = 1;

	UPROPERTY() int32 Version = 0;					// 0 = from before totals
	UPROPERTY() TMap<FName, int32> Progress;		// Version 0 only: achievement id -> best value in one run
	UPROPERTY() TMap<FName, int32> Stats;			// Feat.Champion.Param -> total or best. Achievement id -> runs that counted for it
	UPROPERTY() TArray<FDuckRunLedger> Runs;		// The latest ones
	UPROPERTY() TSet<FName> Achieved;
	UPROPERTY() TSet<FName> Relics;
	UPROPERTY() TSet<FName> Items;
	UPROPERTY() TMap<FName, FName> EquippedSkins;	// Champion -> skin
	UPROPERTY() TSet<FName> Unseen;					// Skins, relics, items and achievements not looked at yet
};

DECLARE_MULTICAST_DELEGATE_OneParam(FDuckAchievementUnlocked, const FDuckAchievementDef&);

/** Achievements, owned skins and discovered loot. Local to each player; nothing here is trusted for gameplay. */
UCLASS()
class DUCK_API UDuckProfileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UDuckProfileSubsystem* Get(const UObject* WorldContextObject);
	/** Tests neither read nor write what the player saved. */
	static bool IsAutomatedRun();

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Finishes the open slot and opens another. Empty = memory only. The game opens its own slot, tests use a throwaway one. */
	void UseSlot(const FString& NewSlot);

	// --- Skins ---
	bool IsSkinUnlocked(FName SkinId) const;
	/** Always a skin the player owns; the champion's default when nothing was picked. */
	FName GetEquippedSkin(FName ClassId) const;
	/** False when the skin is unknown or still locked. */
	bool EquipSkin(FName SkinId);

	/** Developer view: every skin, relic and item counts as owned until it is switched off or the game closes. Never saved. */
	void SetShowAll(bool bShow);
	bool IsShowingAll() const { return bShowAll; }

	// --- Collection ---
	bool IsDiscovered(const UDuckRelicData* Relic) const;
	bool IsDiscovered(const UDuckItemData* Item) const;
	void Discover(const UDuckRelicData* Relic);
	void Discover(const UDuckItemData* Item);

	// --- Achievements ---
	bool IsAchieved(FName AchievementId) const;
	/** Clamped to 0..Target */
	int32 GetProgress(FName AchievementId) const;
	/** A counter's value so far in its run. Only what is new since the last report is added. */
	void Report(const FDuckFeatReport& Report);
	/** Lifetime total, or best in one run. ClassId None = all champions, Param 0 = any. */
	int32 GetStat(EDuckFeat Feat, FName ClassId = NAME_None, int32 Param = 0) const;

	// --- NEW badges. Id = skin, relic, item or achievement id ---
	bool IsUnseen(FName Id) const;
	void MarkSeen(FName Id);
	bool HasUnseen() const;

	/** Fires once per achievement, after its skin is available. */
	FDuckAchievementUnlocked OnAchievementUnlocked;

private:
	void Unlock(const FDuckAchievementDef& Def);
	void Upgrade();
	void UnlockReached();
	FDuckRunLedger& OpenLedger(const FGuid& Run);
	void SaveSoon(float Delay = 2.f);
	void SaveNow();

	UPROPERTY() TObjectPtr<UDuckProfileSave> Save;
	FString Slot;
	TFuture<void> Writing;
	bool bPersistent = false;	// Automated runs keep everything in memory
	bool bDirty = false;
	bool bShowAll = false;
	TMap<FName, FName> BorrowedSkins;	// Champion -> skin worn in the developer view without being earned
	FTSTicker::FDelegateHandle SaveTicker;
	double SaveAt = 0.0;
};
