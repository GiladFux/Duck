#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckEnding.generated.h"

class ADuckPlayerController;
class ADuckWorldBuilder;
class UCameraComponent;

/**
 * The short film after Malcor falls: the crow drops, the cage bursts, the Golden Egg brings back the dawn.
 * Every player has their own copy, plays it on their own screen and may skip it.
 */
UCLASS(NotPlaceable, Transient)
class DUCK_API ADuckEnding : public AActor
{
	GENERATED_BODY()

public:
	ADuckEnding();

	/** Seconds between the killing blow and the first shot. The boss dies in the open during it. */
	static constexpr float Prelude = 1.1f;
	/** When each shot starts, counted from the first one, and when the win screen opens */
	static constexpr float CageShot = 3.7f;
	static constexpr float CageBreaks = 4.9f;
	static constexpr float DawnShot = 7.6f;
	static constexpr float Length = 12.4f;
	/** Where the party stands for the last shot, from the middle of the arena */
	static FVector GetPartyPlace() { return FVector(2560., 0., 0.); }

	void Begin(ADuckPlayerController* InViewer);
	/** Jumps to the last picture. The camera stays there as the backdrop of the win screen. */
	void Finish();
	/** The player goes back to their hero */
	void Retire();
	/** Leaves the freed egg and the morning sky behind without showing anything */
	static void ApplyAftermath(UWorld* World);

	virtual void Tick(float DeltaTime) override;

	bool IsFinished() const { return bFinished; }
	float GetTime() const { return Time; }

	/** 0..1 share of the time that the skip key was held */
	float SkipHold = 0.f;

protected:
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<USceneComponent> Crow;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> CrowBody;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> WingL;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> WingR;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Feathers;

	TWeakObjectPtr<ADuckPlayerController> Viewer;
	TWeakObjectPtr<ADuckWorldBuilder> Land;
	FVector Court = FVector::ZeroVector;
	float Time = 0.f;
	float Shake = 0.f;
	bool bFinished = false;

	/** True once, on the frame that passes this moment */
	bool Passed(float Moment, float DeltaTime) const { return Time >= Moment && Time - DeltaTime < Moment; }
	void PoseCrow(float DeltaTime);
	void PoseCamera();
	void ShowParty(bool bShow);
	void BringDawn();
	void Sound(const TCHAR* Path, float Volume, float Pitch = 1.f) const;
};
