#pragma once

#include "CoreMinimal.h"
#include "DuckTypes.h"
#include "DuckRunSummary.generated.h"

/** Totals one player builds up in a run. Counted on the server. */
USTRUCT()
struct FDuckRunStats
{
	GENERATED_BODY()

	UPROPERTY() float DamageDealt = 0.f;
	UPROPERTY() float BossDamage = 0.f;
	UPROPERTY() float BiggestHit = 0.f;
	UPROPERTY() float DamageTaken = 0.f;
	UPROPERTY() int32 Kills = 0;
	UPROPERTY() int32 Elites = 0;
	UPROPERTY() int32 Chests = 0;
	UPROPERTY() int32 GoldEarned = 0;
	UPROPERTY() int32 Revives = 0;
	UPROPERTY() int32 Downs = 0;
	UPROPERTY() int32 Events = 0;		// Random events completed
};

USTRUCT()
struct FDuckRunSummaryRow
{
	GENERATED_BODY()

	UPROPERTY() int32 PlayerId = 0;
	UPROPERTY() FString Name;
	UPROPERTY() FName ClassId;
	UPROPERTY() FName SkinId;
	UPROPERTY() int32 Level = 1;
	UPROPERTY() bool bLeft = false;		// Disconnected before the end
	UPROPERTY() FDuckRunStats Stats;
	/** The relic whose effects dealt the most damage. None when no relic dealt any. */
	UPROPERTY() FName BestRelic;
	UPROPERTY() float BestRelicDamage = 0.f;
};

/** Written once by the server when a run ends, and kept until the next run ends or starts. */
USTRUCT()
struct FDuckRunSummary
{
	GENERATED_BODY()

	/** Goes up with every finished run, so a client can tell a new one. 0 = none yet. */
	UPROPERTY() int32 Serial = 0;
	UPROPERTY() bool bVictory = false;
	UPROPERTY() int32 Stage = 1;
	UPROPERTY() EDuckDifficulty Difficulty = EDuckDifficulty::Normal;
	UPROPERTY() float Seconds = 0.f;
	UPROPERTY() FString EndedBy;		// Who dealt the last blow of a wipe. May be empty.
	UPROPERTY() TArray<FDuckRunSummaryRow> Rows;
};
