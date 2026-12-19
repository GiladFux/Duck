#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DuckTypes.h"
#include "DuckMusicSubsystem.generated.h"

class UAudioComponent;
class USoundBase;
class USoundAttenuation;

/**
 * Manages looping background music with smooth crossfades across
 * Main Menu, per-stage exploration (Stages 1-3 cycling), Boss Sanctum fights,
 * portal countdown dips, and post-boss victory ducking, plus scaled SFX playback
 * with rapid-cast attenuation/throttling.
 */
UCLASS()
class DUCK_API UDuckMusicSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Synchronizes active music track and volume for the replicated stage phase and stage index. */
	static void SyncForPhase(UWorld* World, EDuckStagePhase Phase, int32 StageIndex);

	/** Synchronizes the live music volume multiplier (0 = true silence/paused) on the world's music subsystem. */
	static void SyncMusicVolume(UWorld* World, float NewMultiplier);

	/** Sets/gets the global SFX volume multiplier applied by PlayScaledSfx2D / PlayScaledSfxAtLocation. */
	static void SetGlobalSfxVolume(float NewVolume);
	static float GetGlobalSfxVolume();

	/** Plays a 2D SFX scaled by global SFX volume with per-sound rapid-cast throttling & attenuation. */
	static void PlayScaledSfx2D(const UObject* WorldContextObject, USoundBase* Sound, float BaseVolume = 1.f, float Pitch = 1.f, float MinIntervalSeconds = 0.045f);

	/** Plays a world-space SFX scaled by global SFX volume with per-sound rapid-cast throttling & attenuation. */
	static void PlayScaledSfxAtLocation(const UObject* WorldContextObject, USoundBase* Sound, const FVector& Location, float BaseVolume = 1.f, float Pitch = 1.f, float MinIntervalSeconds = 0.045f);

	/** Plays a spatialized world-space SFX with explicit attenuation settings, global SFX scaling, and rapid-cast throttling. */
	static void PlayScaledSfxAtLocationAttenuated(const UObject* WorldContextObject, USoundBase* Sound, const FVector& Location, USoundAttenuation* AttenuationSettings, float BaseVolume = 1.f, float Pitch = 1.f, float MinIntervalSeconds = 0.045f);

	UFUNCTION(BlueprintCallable, Category = "Audio")
	void UpdateMusicForPhase(EDuckStagePhase Phase, int32 StageIndex);

	UFUNCTION(BlueprintCallable, Category = "Audio")
	void SetMusicVolumeMultiplier(float NewMultiplier);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Audio")
	FString GetActiveTrackName() const { return CurrentTrackName; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "Audio")
	bool IsMusicPlaying() const;

protected:
	void CrossfadeToTrack(const FString& AssetPath, const FString& TrackName, float TargetVolume, float FadeSeconds);
	void AdjustCurrentVolume(float TargetVolume, float FadeSeconds);
	void StopAllMusic();

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> CurrentMusicComp;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FadingOutComp;

	FString CurrentTrackPath;
	FString CurrentTrackName;
	float CurrentBaseVolume = 0.42f;
	float MusicVolumeMultiplier = 0.85f;
	bool bMusicMutedPaused = false;
};
