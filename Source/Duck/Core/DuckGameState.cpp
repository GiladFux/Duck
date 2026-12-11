#include "Core/DuckGameState.h"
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
	DOREPLIFETIME(ADuckGameState, StagePhase);
	DOREPLIFETIME(ADuckGameState, ActiveThemeName);
	DOREPLIFETIME(ADuckGameState, ActiveThemeDesc);
	DOREPLIFETIME(ADuckGameState, ActiveThemeColor);
	DOREPLIFETIME(ADuckGameState, bBossActive);
	DOREPLIFETIME(ADuckGameState, BossTitle);
	DOREPLIFETIME(ADuckGameState, BossGimmickPrompt);
	DOREPLIFETIME(ADuckGameState, BossHealthPercent);
	DOREPLIFETIME(ADuckGameState, bBossBarrierActive);
	DOREPLIFETIME(ADuckGameState, BannerTitle);
	DOREPLIFETIME(ADuckGameState, BannerSubtitle);
	DOREPLIFETIME(ADuckGameState, BannerExpireServerTime);
}

void ADuckGameState::SetStageBanner(const FString& Title, const FString& Subtitle, float Duration)
{
	if (!HasAuthority()) return;
	BannerTitle = Title;
	BannerSubtitle = Subtitle;
	BannerExpireServerTime = GetServerWorldTimeSeconds() + Duration;
}

void ADuckGameState::UpdateBossHudState(bool bActive, const FString& Title, const FString& GimmickPrompt, float HealthPct, bool bBarrier)
{
	if (!HasAuthority()) return;
	bBossActive = bActive;
	BossTitle = Title;
	BossGimmickPrompt = GimmickPrompt;
	BossHealthPercent = HealthPct;
	bBossBarrierActive = bBarrier;
}

FString ADuckGameState::GetThreatTierLabel() const
{
	if (ThreatLevel < 1.5f) return TEXT("CALM");
	if (ThreatLevel < 2.2f) return TEXT("RISING");
	if (ThreatLevel < 3.2f) return TEXT("HOSTILE");
	if (ThreatLevel < 4.5f) return TEXT("CHAOS");
	return TEXT("CATACLYSM");
}
