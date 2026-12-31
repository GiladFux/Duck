#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckArrival.generated.h"

class ADuckGameState;
class ADuckPlayerCharacter;
class ADuckPlayerController;
class ADuckWorldBuilder;
class UCameraComponent;
class UMaterialInstanceDynamic;

/**
 * How a party enters a realm: a rift tears open in the sky, the ducks tumble out of it and land, and the camera
 * comes down behind the hero. Every player has their own copy on their own screen and may skip it.
 */
UCLASS(NotPlaceable, Transient)
class DUCK_API ADuckArrival : public AActor
{
	GENERATED_BODY()

public:
	ADuckArrival();

	/** Seconds from the first picture. The player takes over on touching the ground, while the camera still glides in. */
	static constexpr float DropAt = 0.75f;
	static constexpr float FallSeconds = 1.1f;
	static constexpr float LandAt = DropAt + FallSeconds;
	static constexpr float Length = LandAt + 0.65f;
	/** The rift closes over the screen this long before the party leaves. */
	static constexpr float LeaveSeconds = 0.6f;

	/** Automated tests of other things go straight into the game. Duck.Arrival=2 shows it to them as well. */
	static bool IsWanted();
	/** The light of the realm the party is in */
	static void GetRealmColors(const ADuckGameState& State, FLinearColor& OutColor, FLinearColor& OutAccent);

	void Begin(ADuckPlayerController* InViewer);
	/** Goes on to the last moment of the glide. The player has the controls from here on. */
	void Skip();
	/** The player goes back to their hero */
	void Retire();

	virtual void Tick(float DeltaTime) override;

	bool HasLanded() const { return Time >= LandAt; }
	bool IsFinished() const { return Time >= Length; }
	float GetTime() const { return Time; }

protected:
	UPROPERTY() TObjectPtr<UCameraComponent> Camera;
	UPROPERTY() TObjectPtr<USceneComponent> Rift;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RiftParts;
	UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> RiftPaint;

	TWeakObjectPtr<ADuckPlayerController> Viewer;
	FVector Start = FVector::ZeroVector;	// Where the hero lands
	FVector HighEye = FVector::ZeroVector;
	FVector LowEye = FVector::ZeroVector;
	FVector RiftPlace = FVector::ZeroVector;
	FLinearColor Color, Accent;
	float Time = 0.f;
	float Shake = 0.f;

	/** True once, on the frame that passes this moment */
	bool Passed(float Moment, float DeltaTime) const { return Time >= Moment && Time - DeltaTime < Moment; }
	void PickPlaces(const FVector& Forward);
	void PoseRift(float DeltaTime);
	void PoseHeroes(float DeltaTime);
	void PoseCamera();
	void Hide(ADuckPlayerCharacter& Hero, bool bHide) const;
	void Sound(const TCHAR* Path, float Volume, float Pitch = 1.f) const;
};
