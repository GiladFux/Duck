#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DuckCombatJuiceComponent.generated.h"

class USoundBase;
class USceneComponent;

/**
 * Reusable combat feel ("juice") component:
 * - Springy squash-and-stretch on a target rig root
 * - Safe actor-local hitstop (never breaks multiplayer server time)
 * - Pitch-randomized stylized SFX playback (auto-caches /Game/Duck/Audio/SFX_*)
 */
UCLASS(ClassGroup=(Duck), meta=(BlueprintSpawnableComponent))
class DUCK_API UDuckCombatJuiceComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckCombatJuiceComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Bind the visual rig root that receives squash-and-stretch scale punches. */
	UFUNCTION(BlueprintCallable, Category = "Duck|Juice")
	void SetVisualRigRoot(USceneComponent* InRigRoot);

	/** Trigger an instant squash-and-stretch punch that springs back to (1,1,1). */
	UFUNCTION(BlueprintCallable, Category = "Duck|Juice")
	void TriggerSquashStretch(FVector PunchScale = FVector(1.22f, 1.22f, 0.78f), float InRecoverySpeed = 16.f);

	/** Brief actor-local hitstop dilation for juicy crit/heavy impact feel (co-op safe). */
	UFUNCTION(BlueprintCallable, Category = "Duck|Juice")
	void TriggerActorHitstop(float DurationSeconds = 0.038f, float Dilation = 0.08f);

	/** Asymmetric Wukong-style hitstop: heavier freeze on victim, snappier freeze on attacker. */
	UFUNCTION(BlueprintCallable, Category = "Duck|Juice")
	void TriggerAsymmetricHitstop(bool bIsHeavyOrCrit, bool bIsAttacker);

	/** Play a stylized SoundWave/SoundCue by asset path with pitch jitter; safe no-op if asset not imported yet. */
	UFUNCTION(BlueprintCallable, Category = "Duck|Juice")
	void PlayStylizedSfxByPath(
		const FString& AssetPath,
		FVector Location,
		float VolumeMultiplier = 1.0f,
		float BasePitch = 1.0f,
		float PitchJitter = 0.08f);

	/** Like PlayStylizedSfxByPath, but heard from its direction and quieter with distance. */
	static class USoundAttenuation* GetWorldFalloff();
	static void PlayWorldSfx(UWorld* World, const FString& AssetPath, const FVector& Location, float Volume = 1.f, float BasePitch = 1.f, float PitchJitter = 0.05f);

protected:
	UPROPERTY()
	TWeakObjectPtr<USceneComponent> VisualRigRoot;

	FVector CurrentJuiceScale = FVector::OneVector;
	float ScaleRecoverySpeed = 16.f;

	float HitstopRemainingRealTime = 0.f;
	bool bHitstopActive = false;
	float SavedCustomTimeDilation = 1.f;

	static USoundBase* ResolveCachedSound(const FString& AssetPath);
};
