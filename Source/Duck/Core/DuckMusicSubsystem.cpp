#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckCampaign.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "UObject/ObjectKey.h"

namespace
{
	constexpr float DuckMusicMuteThreshold = 0.001f;
	constexpr double DuckSfxRapidWindowSeconds = 0.25;
	constexpr float DuckSfxOverlapAttenuation = 0.65f;
	constexpr float DuckSfxOverlapFloor = 0.12f;

	float GGlobalMusicVolumeMultiplier = 0.85f;
	float GGlobalSfxVolume = 1.0f;

	struct FDuckSfxThrottleState
	{
		double LastPlayTime = -10.0;
		int32 RapidOverlapCount = 0;
	};

	TMap<FObjectKey, FDuckSfxThrottleState>& GetSfxThrottleMap()
	{
		static TMap<FObjectKey, FDuckSfxThrottleState> ThrottleMap;
		return ThrottleMap;
	}

	float ComputeThrottledSfxVolume(USoundBase* Sound, float BaseVolume, float MinIntervalSeconds)
	{
		if (!Sound || BaseVolume <= 0.0f || GGlobalSfxVolume <= DuckMusicMuteThreshold)
		{
			return 0.0f;
		}

		const double Now = FPlatformTime::Seconds();
		TMap<FObjectKey, FDuckSfxThrottleState>& ThrottleMap = GetSfxThrottleMap();

		// Periodically prune stale entries so the map stays small across long sessions/PIE restarts
		if (ThrottleMap.Num() > 128)
		{
			for (auto It = ThrottleMap.CreateIterator(); It; ++It)
			{
				if ((Now - It.Value().LastPlayTime) > 5.0)
				{
					It.RemoveCurrent();
				}
			}
		}

		const FObjectKey Key(Sound);
		FDuckSfxThrottleState& State = ThrottleMap.FindOrAdd(Key);
		const double Elapsed = Now - State.LastPlayTime;

		if (MinIntervalSeconds > 0.0f && Elapsed < static_cast<double>(MinIntervalSeconds))
		{
			return 0.0f;
		}

		if (Elapsed < DuckSfxRapidWindowSeconds)
		{
			State.RapidOverlapCount = FMath::Min(State.RapidOverlapCount + 1, 8);
		}
		else
		{
			State.RapidOverlapCount = 0;
		}
		State.LastPlayTime = Now;

		const float OverlapScale = (State.RapidOverlapCount > 0)
			? FMath::Max(DuckSfxOverlapFloor, FMath::Pow(DuckSfxOverlapAttenuation, static_cast<float>(State.RapidOverlapCount)))
			: 1.0f;

		const float FinalVolume = BaseVolume * GGlobalSfxVolume * OverlapScale;
		return (FinalVolume > DuckMusicMuteThreshold) ? FinalVolume : 0.0f;
	}

	UWorld* ResolveAudioWorld(const UObject* WorldContextObject)
	{
		if (!WorldContextObject || !GEngine)
		{
			return nullptr;
		}
		UWorld* World = GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull);
		if (!World || World->GetNetMode() == NM_DedicatedServer || !World->GetAudioDevice())
		{
			return nullptr;
		}
		return World;
	}
}

namespace DuckMusicPaths
{
	static constexpr const TCHAR* MainMenu = TEXT("/Game/Duck/Audio/Music/BGM_MainMenu.BGM_MainMenu");
	static constexpr const TCHAR* Explore[3] = {
		TEXT("/Game/Duck/Audio/Music/BGM_Stage1_Explore.BGM_Stage1_Explore"),
		TEXT("/Game/Duck/Audio/Music/BGM_Stage2_Explore.BGM_Stage2_Explore"),
		TEXT("/Game/Duck/Audio/Music/BGM_Stage3_Explore.BGM_Stage3_Explore"),
	};
	static constexpr const TCHAR* Boss[3] = {
		TEXT("/Game/Duck/Audio/Music/BGM_Stage1_Boss.BGM_Stage1_Boss"),
		TEXT("/Game/Duck/Audio/Music/BGM_Stage2_Boss.BGM_Stage2_Boss"),
		TEXT("/Game/Duck/Audio/Music/BGM_Stage3_Boss.BGM_Stage3_Boss"),
	};
	static constexpr const TCHAR* ExploreNames[3] = {
		TEXT("BGM_Stage1_Explore"),
		TEXT("BGM_Stage2_Explore"),
		TEXT("BGM_Stage3_Explore"),
	};
	static constexpr const TCHAR* BossNames[3] = {
		TEXT("BGM_Stage1_Boss"),
		TEXT("BGM_Stage2_Boss"),
		TEXT("BGM_Stage3_Boss"),
	};
}

bool UDuckMusicSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
	return World->GetNetMode() != NM_DedicatedServer;
}

void UDuckMusicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	MusicVolumeMultiplier = GGlobalMusicVolumeMultiplier;
	bMusicMutedPaused = false;
}

void UDuckMusicSubsystem::Deinitialize()
{
	StopAllMusic();
	Super::Deinitialize();
}

void UDuckMusicSubsystem::SyncForPhase(UWorld* World, EDuckStagePhase Phase, int32 StageIndex)
{
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (UDuckMusicSubsystem* Sub = World->GetSubsystem<UDuckMusicSubsystem>())
	{
		Sub->UpdateMusicForPhase(Phase, StageIndex);
	}
}

void UDuckMusicSubsystem::SyncMusicVolume(UWorld* World, float NewMultiplier)
{
	GGlobalMusicVolumeMultiplier = FMath::Clamp(NewMultiplier, 0.0f, 1.5f);
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	if (UDuckMusicSubsystem* Sub = World->GetSubsystem<UDuckMusicSubsystem>())
	{
		Sub->SetMusicVolumeMultiplier(GGlobalMusicVolumeMultiplier);
	}
}

void UDuckMusicSubsystem::SetGlobalSfxVolume(float NewVolume)
{
	GGlobalSfxVolume = FMath::Clamp(NewVolume, 0.0f, 1.5f);
}

float UDuckMusicSubsystem::GetGlobalSfxVolume()
{
	return GGlobalSfxVolume;
}

void UDuckMusicSubsystem::PlayScaledSfx2D(const UObject* WorldContextObject, USoundBase* Sound, float BaseVolume, float Pitch, float MinIntervalSeconds)
{
	if (!Sound || !ResolveAudioWorld(WorldContextObject))
	{
		return;
	}

	const float FinalVolume = ComputeThrottledSfxVolume(Sound, BaseVolume, MinIntervalSeconds);
	if (FinalVolume <= 0.0f)
	{
		return;
	}

	UGameplayStatics::PlaySound2D(WorldContextObject, Sound, FinalVolume, Pitch);
}

void UDuckMusicSubsystem::PlayScaledSfxAtLocation(const UObject* WorldContextObject, USoundBase* Sound, const FVector& Location, float BaseVolume, float Pitch, float MinIntervalSeconds)
{
	PlayScaledSfxAtLocationAttenuated(WorldContextObject, Sound, Location, nullptr, BaseVolume, Pitch, MinIntervalSeconds);
}

void UDuckMusicSubsystem::PlayScaledSfxAtLocationAttenuated(const UObject* WorldContextObject, USoundBase* Sound, const FVector& Location, USoundAttenuation* AttenuationSettings, float BaseVolume, float Pitch, float MinIntervalSeconds)
{
	if (!Sound || !ResolveAudioWorld(WorldContextObject))
	{
		return;
	}

	const float FinalVolume = ComputeThrottledSfxVolume(Sound, BaseVolume, MinIntervalSeconds);
	if (FinalVolume <= 0.0f)
	{
		return;
	}

	UGameplayStatics::PlaySoundAtLocation(WorldContextObject, Sound, Location, FRotator::ZeroRotator, FinalVolume, Pitch, 0.f, AttenuationSettings);
}

void UDuckMusicSubsystem::UpdateMusicForPhase(EDuckStagePhase Phase, int32 StageIndex)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer || !World->GetAudioDevice())
	{
		return;
	}

	constexpr int32 Scores[DuckCampaign::Length] = {0, 2, 1, 2, 1};
	const int32 Slot = Scores[DuckCampaign::Stage(StageIndex) - 1];

	switch (Phase)
	{
	case EDuckStagePhase::MainMenu:
	case EDuckStagePhase::Haven:
		CrossfadeToTrack(DuckMusicPaths::MainMenu, TEXT("BGM_MainMenu"), 0.40f, 1.35f);
		break;

	case EDuckStagePhase::Exploring:
		CrossfadeToTrack(DuckMusicPaths::Explore[Slot], DuckMusicPaths::ExploreNames[Slot], 0.42f, 1.45f);
		break;

	case EDuckStagePhase::PortalCountdown:
		// Dip exploration track smoothly during the 2s boss-rift countdown so Boss BGM drops in cleanly
		if (CurrentMusicComp && (CurrentMusicComp->IsPlaying() || bMusicMutedPaused))
		{
			AdjustCurrentVolume(0.14f, 1.65f);
		}
		else
		{
			CrossfadeToTrack(DuckMusicPaths::Explore[Slot], DuckMusicPaths::ExploreNames[Slot], 0.14f, 0.8f);
		}
		break;

	case EDuckStagePhase::BossFight:
		CrossfadeToTrack(DuckMusicPaths::Boss[Slot], DuckMusicPaths::BossNames[Slot], 0.50f, 0.75f);
		break;

	case EDuckStagePhase::StageCleared:
		// Keep boss track playing softly while looting & heading to the next stage rift
		if (CurrentMusicComp && (CurrentMusicComp->IsPlaying() || bMusicMutedPaused))
		{
			AdjustCurrentVolume(0.16f, 1.8f);
		}
		else
		{
			CrossfadeToTrack(DuckMusicPaths::Boss[Slot], DuckMusicPaths::BossNames[Slot], 0.16f, 1.0f);
		}
		break;

	case EDuckStagePhase::TeamWipe:
		if (CurrentMusicComp && (CurrentMusicComp->IsPlaying() || bMusicMutedPaused))
		{
			AdjustCurrentVolume(0.10f, 2.0f);
		}
		break;
	}
}

void UDuckMusicSubsystem::SetMusicVolumeMultiplier(float NewMultiplier)
{
	MusicVolumeMultiplier = FMath::Clamp(NewMultiplier, 0.0f, 1.5f);
	GGlobalMusicVolumeMultiplier = MusicVolumeMultiplier;

	if (MusicVolumeMultiplier <= DuckMusicMuteThreshold)
	{
		if (FadingOutComp)
		{
			FadingOutComp->Stop();
			FadingOutComp = nullptr;
		}
		if (CurrentMusicComp)
		{
			CurrentMusicComp->AdjustVolume(0.08f, 0.0f);
			CurrentMusicComp->SetPaused(true);
			bMusicMutedPaused = true;
		}
		return;
	}

	const float TargetVol = FMath::Max(0.001f, CurrentBaseVolume * MusicVolumeMultiplier);
	if (CurrentMusicComp)
	{
		if (bMusicMutedPaused || CurrentMusicComp->bIsPaused)
		{
			CurrentMusicComp->SetPaused(false);
			bMusicMutedPaused = false;
			if (!CurrentMusicComp->IsPlaying())
			{
				CurrentMusicComp->Play();
			}
			CurrentMusicComp->AdjustVolume(0.25f, TargetVol);
		}
		else if (CurrentMusicComp->IsPlaying())
		{
			CurrentMusicComp->AdjustVolume(0.25f, TargetVol);
		}
		else if (!CurrentTrackPath.IsEmpty())
		{
			CurrentMusicComp->FadeIn(0.25f, TargetVol);
		}
	}
}

bool UDuckMusicSubsystem::IsMusicPlaying() const
{
	return CurrentMusicComp != nullptr
		&& CurrentMusicComp->IsPlaying()
		&& !CurrentMusicComp->bIsPaused
		&& !bMusicMutedPaused;
}

void UDuckMusicSubsystem::CrossfadeToTrack(const FString& AssetPath, const FString& TrackName, float TargetVolume, float FadeSeconds)
{
	CurrentBaseVolume = TargetVolume;
	const bool bMuted = (MusicVolumeMultiplier <= DuckMusicMuteThreshold);
	const float EffectiveVol = bMuted ? 0.0f : FMath::Max(0.001f, TargetVolume * MusicVolumeMultiplier);

	if (CurrentTrackPath == AssetPath && CurrentMusicComp)
	{
		if (bMuted)
		{
			CurrentMusicComp->AdjustVolume(0.08f, 0.0f);
			CurrentMusicComp->SetPaused(true);
			bMusicMutedPaused = true;
		}
		else
		{
			if (bMusicMutedPaused || CurrentMusicComp->bIsPaused)
			{
				CurrentMusicComp->SetPaused(false);
				bMusicMutedPaused = false;
				if (!CurrentMusicComp->IsPlaying())
				{
					CurrentMusicComp->Play();
				}
			}
			else if (!CurrentMusicComp->IsPlaying())
			{
				CurrentMusicComp->FadeIn(FadeSeconds, EffectiveVol);
				return;
			}
			CurrentMusicComp->AdjustVolume(FadeSeconds, EffectiveVol);
		}
		return;
	}

	UWorld* World = GetWorld();
	if (!World) return;

	USoundBase* Track = LoadObject<USoundBase>(nullptr, *AssetPath);
	if (!Track)
	{
		UE_LOG(LogTemp, Warning, TEXT("DuckMusicSubsystem: Could not load track %s"), *AssetPath);
		return;
	}

	if (FadingOutComp)
	{
		FadingOutComp->Stop();
		FadingOutComp = nullptr;
	}

	if (CurrentMusicComp)
	{
		if (bMuted)
		{
			CurrentMusicComp->Stop();
		}
		else
		{
			FadingOutComp = CurrentMusicComp;
			FadingOutComp->FadeOut(FadeSeconds, 0.0f);
		}
		CurrentMusicComp = nullptr;
	}

	UAudioComponent* NewComp = UGameplayStatics::CreateSound2D(
		World,
		Track,
		1.0f,
		1.0f,
		0.0f,
		nullptr,
		false,
		false);

	if (NewComp)
	{
		NewComp->bIsUISound = true;
		NewComp->bAllowSpatialization = false;
		NewComp->bAutoDestroy = false;
		if (bMuted)
		{
			NewComp->Play();
			NewComp->AdjustVolume(0.0f, 0.0f);
			NewComp->SetPaused(true);
			bMusicMutedPaused = true;
		}
		else
		{
			bMusicMutedPaused = false;
			NewComp->FadeIn(FadeSeconds, EffectiveVol);
		}
		CurrentMusicComp = NewComp;
		CurrentTrackPath = AssetPath;
		CurrentTrackName = TrackName;
	}
}

void UDuckMusicSubsystem::AdjustCurrentVolume(float TargetVolume, float FadeSeconds)
{
	CurrentBaseVolume = TargetVolume;
	if (!CurrentMusicComp)
	{
		return;
	}

	if (MusicVolumeMultiplier <= DuckMusicMuteThreshold)
	{
		CurrentMusicComp->AdjustVolume(0.08f, 0.0f);
		CurrentMusicComp->SetPaused(true);
		bMusicMutedPaused = true;
		return;
	}

	if (CurrentMusicComp->IsPlaying())
	{
		CurrentMusicComp->AdjustVolume(FadeSeconds, FMath::Max(0.001f, TargetVolume * MusicVolumeMultiplier));
	}
}

void UDuckMusicSubsystem::StopAllMusic()
{
	if (CurrentMusicComp)
	{
		CurrentMusicComp->Stop();
		CurrentMusicComp = nullptr;
	}
	if (FadingOutComp)
	{
		FadingOutComp->Stop();
		FadingOutComp = nullptr;
	}
	CurrentTrackPath.Empty();
	CurrentTrackName.Empty();
	bMusicMutedPaused = false;
}
