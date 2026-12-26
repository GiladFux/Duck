#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DuckFoxRigComponent.generated.h"

/** What the fox is doing. Every pose has a wind-up that reads from across the arena. */
UENUM(BlueprintType)
enum class EDuckFoxPose : uint8
{
	Prowl,		// idle, walk and gallop, chosen by the owner's speed
	Crouch,		// low and coiled before a dash or a pounce
	Dash,		// stretched out flat
	Leap,		// airborne: rises and falls with the owner's vertical speed
	Land,		// heavy landing, front legs braced
	SwipeLeft,
	SwipeRight,
	TailSlam,	// all tails rise and crash down
	TailFan,	// tails spread into a burning fan, held while casting
	Howl,		// head up, held while casting
	Vanish,		// curls into smoke
	Tired,		// short breather, open to attack, but standing
	Death
};

/** Looks and procedural animation of the nine-tailed fox. Cosmetic: nothing here has collision or replicates. */
UCLASS()
class DUCK_API UDuckFoxRigComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDuckFoxRigComponent();
	virtual void OnRegister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Call on every machine. Duration is the time until the attack lands, or 0 to hold the pose until the next one. */
	void SetPose(EDuckFoxPose InPose, float Duration = 0.f);
	EDuckFoxPose GetPose() const { return Pose; }

	/** Burning tails, 0 to 9. They also show how far the fight has come. */
	void SetLitTails(int32 Num);

	/** An illusion looks the same, but casts no shadow and flickers slightly at the edges: a fair tell for a sharp eye. */
	void SetMirage(bool bInMirage);

	/** 0 hidden, 1 solid. Fades through smoke. */
	void SetVisibilityAlpha(float Alpha);

	/** Short white-hot flash when hit */
	void FlashHit();

	/** World position of a tail tip, 0 to 8, for spawning foxfire */
	FVector GetTailTip(int32 Index) const;
	FVector GetMouth() const;

protected:
	EDuckFoxPose Pose = EDuckFoxPose::Prowl;
	float PoseTime = 0.f;
	float PoseDuration = 0.f;
	int32 LitTails = 3;
	bool bMirage = false;
	float VisibilityAlpha = 1.f;
};
