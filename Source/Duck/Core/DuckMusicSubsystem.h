#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DuckTypes.h"
#include "DuckMusicSubsystem.generated.h"

class UAudioComponent;

/**
 * Manages looping background music with smooth crossfades across
 * Main Menu, per-stage exploration (Stages 1-3 cycling), Boss Sanctum fights,
 * portal countdown dips, and post-boss victory ducking.
 */
UCLASS()
class DUCK_API UDuckMusicSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** Synchronizes active music track and volume for the replicated stage phase and stage index. */
	static void SyncForPhase(UWorld* World, EDuckStagePhase Phase, int32 StageIndex);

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
	float MusicVolumeMultiplier = 1.0f;
};
