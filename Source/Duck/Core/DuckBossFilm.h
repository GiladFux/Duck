#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckBossFilm.generated.h"

class ADuckPlayerController;
class ADuckWorldBuilder;
class UCameraComponent;
class UDuckCrowBody;
class UPointLightComponent;

/**
 * How Malcor enters: he sits on his throne under the stolen sun, wakes, comes down the steps and lands in front of the party.
 * Every player has their own copy on their own screen and may skip it. The real one waits out of sight (ADuckDuelBoss::Hold).
 */
UCLASS(NotPlaceable, Transient)
class DUCK_API ADuckBossFilm : public AActor
{
	GENERATED_BODY()

public:
	ADuckBossFilm();

	/** Seconds from the first picture */
	static constexpr float ThroneShot = 3.6f;
	static constexpr float Wakes = 5.2f;
	static constexpr float Rises = 6.4f;
	static constexpr float Walks = 7.6f;
	static constexpr float Jumps = 10.0f;
	static constexpr float DiveShot = 10.5f;
	static constexpr float Lands = 11.5f;
	static constexpr float FaceShot = 12.2f;
	static constexpr float Roars = 13.0f;
	static constexpr float Length = 15.0f;

	/** Automated tests of other things go straight into the fight. Duck.BossFilm=2 shows it to them as well. */
	static bool IsWanted();

	void Begin(ADuckPlayerController* InViewer, float Since);
	/** The player goes back to their hero */
	void Retire();
	virtual void Tick(float DeltaTime) override;
	float GetTime() const { return Time; }

	/** 0..1 share of the time that the skip key was held */
	float SkipHold = 0.f;

protected:
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<UDuckCrowBody> Crow;
	/** One from the side of the camera, one from behind him */
	UPROPERTY() TObjectPtr<UPointLightComponent> Key;
	UPROPERTY() TObjectPtr<UPointLightComponent> Rim;
	/** Body, left wing, right wing of each bird */
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Birds;

	TWeakObjectPtr<ADuckPlayerController> Viewer;
	TWeakObjectPtr<ADuckWorldBuilder> Land;
	FVector Floor = FVector::ZeroVector;	// Middle of the arena, on the ground
	float Time = 0.f;
	float Shake = 0.f;

	/** True once, on the frame that passes this moment */
	bool Passed(float Moment, float DeltaTime) const { return Time >= Moment && Time - DeltaTime < Moment; }
	FVector CrowPlace() const;
	void PoseCrow(float DeltaTime);
	void PoseBirds();
	void PoseCamera();
	void HidePortal(bool bHide) const;
	void Sound(const TCHAR* Name, float Volume, float Pitch = 1.f) const;
};
