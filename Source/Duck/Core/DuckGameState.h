#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "DuckTypes.h"
#include "Core/DuckRunSummary.h"
#include "Stage/DuckStageEvents.h"
#include "DuckGameState.generated.h"

/** When the party leaves a realm and when it entered this one. Server times, 0 = nothing to show. */
USTRUCT()
struct FDuckRealmTravel
{
	GENERATED_BODY()

	UPROPERTY() float Leave = 0.f;
	UPROPERTY() float Arrive = 0.f;
	/** A new stage starts with a short film, once the map with this layout stands. Other places just open up. */
	UPROPERTY() bool bFilm = false;
	UPROPERTY() int32 LayoutSeed = 0;
};

UCLASS()
class DUCK_API ADuckGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	ADuckGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stage")
	float RunElapsedSeconds = 0.f;

	UPROPERTY(ReplicatedUsing=OnRep_StageLighting, BlueprintReadOnly, Category = "Stage")
	int32 StageIndex = 1;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stage")
	float ThreatLevel = 1.0f;

	/** Fixed while a run is on. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stage")
	EDuckDifficulty Difficulty = EDuckDifficulty::Normal;

	UPROPERTY(ReplicatedUsing=OnRep_StageLighting, BlueprintReadOnly, Category = "Stage")
	EDuckStagePhase StagePhase = EDuckStagePhase::MainMenu;

	UFUNCTION()
	void OnRep_StageLighting();

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stage")
	FString ActiveThemeName;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stage")
	FString ActiveThemeDesc;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stage")
	FLinearColor ActiveThemeColor = FLinearColor(1.f, 0.45f, 0.15f, 1.f);

	// --- Party ---
	/** Connected players, 1..DuckParty::MaxPlayers. The server owns it. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Party")
	int32 PartySize = 1;

	/** A shared rift is about to carry the party away. 0 when no departure is pending. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Party")
	float RiftDepartServerTime = 0.f;

	/** The way between two realms, for the pictures only */
	UPROPERTY(Replicated)
	FDuckRealmTravel Travel;

	/** Who opened that rift. Empty in solo. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Party")
	FString RiftOpenedBy;

	/** When the short film after the last boss starts. 0 when there is none. */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Stage")
	float EndingServerTime = 0.f;

	/** When the film of the last boss's entrance started. 0 when none runs. */
	UPROPERTY(Replicated)
	float BossFilmServerTime = 0.f;

	// --- Boss HUD State ---
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Boss")
	bool bBossActive = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Boss")
	FString BossTitle;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Boss")
	FString BossGimmickPrompt;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Boss")
	float BossHealthPercent = 0.f;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Boss")
	bool bBossMasked = false;

	/** The last finished run */
	UPROPERTY(Replicated)
	FDuckRunSummary LastRun;

	/** The random event in progress */
	UPROPERTY(Replicated)
	FDuckEventHud Event;

	// --- Announcement Banner ---
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "HUD")
	FString BannerTitle;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "HUD")
	FString BannerSubtitle;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "HUD")
	float BannerExpireServerTime = 0.f;

	void SetStageBanner(const FString& Title, const FString& Subtitle, float Duration = 4.5f);
	void UpdateBossHudState(bool bActive, const FString& Title, const FString& GimmickPrompt, float HealthPct, bool bMasked);

	/** Threat for the HUD. Every run starts at 1, also with a party. */
	float GetShownThreat() const;

	UFUNCTION(BlueprintCallable, Category = "Stage")
	FString GetThreatTierLabel() const;
};
