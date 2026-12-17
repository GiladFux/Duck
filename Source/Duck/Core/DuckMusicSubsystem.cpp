#include "Core/DuckMusicSubsystem.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Engine/World.h"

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

void UDuckMusicSubsystem::UpdateMusicForPhase(EDuckStagePhase Phase, int32 StageIndex)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer || !World->GetAudioDevice())
	{
		return;
	}

	const int32 Slot = ((StageIndex > 0 ? StageIndex : 1) - 1) % 3;

	switch (Phase)
	{
	case EDuckStagePhase::MainMenu:
		CrossfadeToTrack(DuckMusicPaths::MainMenu, TEXT("BGM_MainMenu"), 0.40f, 1.35f);
		break;

	case EDuckStagePhase::Exploring:
		CrossfadeToTrack(DuckMusicPaths::Explore[Slot], DuckMusicPaths::ExploreNames[Slot], 0.42f, 1.45f);
		break;

	case EDuckStagePhase::PortalCountdown:
		// Dip exploration track smoothly during the 2s boss-rift countdown so Boss BGM drops in cleanly
		if (CurrentMusicComp && CurrentMusicComp->IsPlaying())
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
		if (CurrentMusicComp && CurrentMusicComp->IsPlaying())
		{
			AdjustCurrentVolume(0.16f, 1.8f);
		}
		else
		{
			CrossfadeToTrack(DuckMusicPaths::Boss[Slot], DuckMusicPaths::BossNames[Slot], 0.16f, 1.0f);
		}
		break;

	case EDuckStagePhase::TeamWipe:
		if (CurrentMusicComp && CurrentMusicComp->IsPlaying())
		{
			AdjustCurrentVolume(0.10f, 2.0f);
		}
		break;
	}
}

void UDuckMusicSubsystem::SetMusicVolumeMultiplier(float NewMultiplier)
{
	MusicVolumeMultiplier = FMath::Clamp(NewMultiplier, 0.0f, 1.5f);
	if (CurrentMusicComp && CurrentMusicComp->IsPlaying())
	{
		CurrentMusicComp->AdjustVolume(0.25f, FMath::Max(0.001f, CurrentBaseVolume * MusicVolumeMultiplier));
	}
}

bool UDuckMusicSubsystem::IsMusicPlaying() const
{
	return CurrentMusicComp != nullptr && CurrentMusicComp->IsPlaying();
}

void UDuckMusicSubsystem::CrossfadeToTrack(const FString& AssetPath, const FString& TrackName, float TargetVolume, float FadeSeconds)
{
	CurrentBaseVolume = TargetVolume;
	const float EffectiveVol = FMath::Max(0.001f, TargetVolume * MusicVolumeMultiplier);

	if (CurrentTrackPath == AssetPath && CurrentMusicComp && CurrentMusicComp->IsPlaying())
	{
		CurrentMusicComp->AdjustVolume(FadeSeconds, EffectiveVol);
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
		FadingOutComp = CurrentMusicComp;
		FadingOutComp->FadeOut(FadeSeconds, 0.0f);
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
		NewComp->FadeIn(FadeSeconds, EffectiveVol);
		CurrentMusicComp = NewComp;
		CurrentTrackPath = AssetPath;
		CurrentTrackName = TrackName;
	}
}

void UDuckMusicSubsystem::AdjustCurrentVolume(float TargetVolume, float FadeSeconds)
{
	CurrentBaseVolume = TargetVolume;
	if (CurrentMusicComp && CurrentMusicComp->IsPlaying())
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
}
