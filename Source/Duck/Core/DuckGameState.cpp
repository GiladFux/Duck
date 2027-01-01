#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckMusicSubsystem.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Net/UnrealNetwork.h"

ADuckGameState::ADuckGameState()
{
	bReplicates = true;
}

void ADuckGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckGameState, RunElapsedSeconds);
	DOREPLIFETIME(ADuckGameState, StageIndex);
	DOREPLIFETIME(ADuckGameState, ThreatLevel);
	DOREPLIFETIME(ADuckGameState, Difficulty);
	DOREPLIFETIME(ADuckGameState, StagePhase);
	DOREPLIFETIME(ADuckGameState, ActiveThemeName);
	DOREPLIFETIME(ADuckGameState, ActiveThemeDesc);
	DOREPLIFETIME(ADuckGameState, ActiveThemeColor);
	DOREPLIFETIME(ADuckGameState, PartySize);
	DOREPLIFETIME(ADuckGameState, LastRun);
	DOREPLIFETIME(ADuckGameState, Event);
	DOREPLIFETIME(ADuckGameState, RiftDepartServerTime);
	DOREPLIFETIME(ADuckGameState, RiftOpenedBy);
	DOREPLIFETIME(ADuckGameState, EndingServerTime);
	DOREPLIFETIME(ADuckGameState, BossFilmServerTime);
	DOREPLIFETIME(ADuckGameState, Travel);
	DOREPLIFETIME(ADuckGameState, bBossActive);
	DOREPLIFETIME(ADuckGameState, BossTitle);
	DOREPLIFETIME(ADuckGameState, BossGimmickPrompt);
	DOREPLIFETIME(ADuckGameState, BossHealthPercent);
	DOREPLIFETIME(ADuckGameState, bBossMasked);
	DOREPLIFETIME(ADuckGameState, BannerTitle);
	DOREPLIFETIME(ADuckGameState, BannerSubtitle);
	DOREPLIFETIME(ADuckGameState, BannerExpireServerTime);
}

void ADuckGameState::OnRep_StageLighting()
{
	// GameMode runs the weather on the server. Clients use the same stage catalog
	// for the local lighting, including when joining a run already in progress.
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(GetWorld());
	const bool bHaven = StagePhase == EDuckStagePhase::Haven;
	const bool bInRun = StagePhase != EDuckStagePhase::MainMenu && !bHaven;
	const bool bInBossArena = (StagePhase == EDuckStagePhase::BossFight || StagePhase == EDuckStagePhase::StageCleared);
	UDuckStageThemeComponent::ApplyAtmosphereVisuals(GetWorld(),
		bInRun && Registry ? Registry->GetThemeForStage(StageIndex) : nullptr,
		bInBossArena,
		bHaven ? UDuckStageThemeComponent::HavenSky : StageIndex);
	UDuckMusicSubsystem::SyncForPhase(GetWorld(), StagePhase, StageIndex);
}

void ADuckGameState::SetStageBanner(const FString& Title, const FString& Subtitle, float Duration)
{
	if (!HasAuthority()) return;
	BannerTitle = Title;
	BannerSubtitle = Subtitle;
	BannerExpireServerTime = GetServerWorldTimeSeconds() + Duration;
}

void ADuckGameState::UpdateBossHudState(bool bActive, const FString& Title, const FString& GimmickPrompt, float HealthPct, bool bMasked)
{
	if (!HasAuthority()) return;
	bBossActive = bActive;
	BossTitle = Title;
	BossGimmickPrompt = GimmickPrompt;
	BossHealthPercent = HealthPct;
	bBossMasked = bMasked;
}

float ADuckGameState::GetShownThreat() const
{
	return DuckScaling::ClimbedThreat(ThreatLevel, PartySize);
}

FString ADuckGameState::GetThreatTierLabel() const
{
	const float Shown = GetShownThreat();
	if (Shown < 1.6f) return TEXT("Calm");
	if (Shown < 3.0f) return TEXT("Rising");
	if (Shown < 6.0f) return TEXT("Hostile");
	if (Shown < 14.0f) return TEXT("Chaos");
	if (Shown < 32.0f) return TEXT("Cataclysm");
	return TEXT("Extinction");
}
