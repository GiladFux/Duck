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

class UPointLightComponent;
class UStaticMeshComponent;

/** Everything a pose decides, in centimeters and degrees. Only floats, so that two poses can be blended. */
struct FDuckFoxKey
{
	// Body, relative to standing
	float X = 0.f, Y = 0.f, Z = 0.f, Pitch = 0.f, Yaw = 0.f, Roll = 0.f;
	float Arch = 0.f;		// back up, both ends down
	float SideBend = 0.f;
	float NeckPitch = 0.f, NeckYaw = 0.f;
	float HeadPitch = -9.f, HeadYaw = 0.f, HeadRoll = 0.f;	// relative to the rig, not to the neck
	float Look = 1.f;		// how much the head follows a player
	float Jaw = 0.f, Ears = 0.f;
	// Front left, front right, rear left, rear right. Out points away from the body.
	float FootX[4] = {}, FootOut[4] = {}, FootZ[4] = {}, PawPitch[4] = {};
	float Free[4] = {};		// 0 stands and walks, 1 goes where the pose says
	float FootBody = 0.f;	// 1 moves the free feet with the body
	float TailPitch = 54.f, TailSpread = 84.f, TailCurl = 1.f, TailYaw = 0.f, TailFan = 0.f;
	float TailSway = 1.f, TailStiff = 1.f;
	float Flame = 1.f, Claw = 0.f;
};

/** Looks and procedural animation of the nine-tailed fox. Cosmetic: nothing here has collision or replicates. */
UCLASS()
class DUCK_API UDuckFoxRigComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDuckFoxRigComponent();
	virtual void OnRegister() override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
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

private:
	struct FFoot
	{
		FVector Plant = FVector::ZeroVector;	// world
		FVector From = FVector::ZeroVector;		// world
		FVector Goal = FVector::ZeroVector;		// world
		float Swing = -1.f;						// 0 to 1 in the air, below 0 on the ground
		float SwingTime = 0.3f;
		float Cycle = 0.f;
	};
	struct FTail
	{
		FVector Dir[3], Speed[3];
	};
	enum { Hips, Chest, Neck, Head, Jaw, EarL, EarR, FirstLeg, FirstTail = FirstLeg + 12, FirstClaw = FirstTail + 36, NumParts = FirstClaw + 2 };

	void BuildParts();
	void Measure(float DeltaTime);
	FDuckFoxKey Evaluate() const;
	FDuckFoxKey Locomotion() const;
	void TickFeet(float DeltaTime, const FDuckFoxKey& Key);
	void PlaceBody(const FDuckFoxKey& Key);
	void PlaceTails(float DeltaTime, const FDuckFoxKey& Key);
	void PushLook(float DeltaTime);
	void Place(int32 Part, const FVector& Location, const FQuat& Rotation, const FVector& Scale = FVector::OneVector);
	void SetData(int32 Part, int32 Index, float Value);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> Glow;

	FDuckFoxKey Current, Before;
	float BlendTime = 0.2f;
	float BlendAge = 1.f;
	float Clock = 0.f;
	float GaitPhase = 0.f;
	float Speed = 0.f;
	float YawRate = 0.f;
	float FlashLeft = 0.f;
	float VanishFade = 0.f;
	float ShownGone = -1.f;
	bool bStarted = false;
	bool bPartsShown = true;
	bool bPartsShadow = true;
	FVector LastPlace = FVector::ZeroVector;
	float LastYaw = 0.f;
	FVector Velocity = FVector::ZeroVector;		// world
	FVector Push = FVector::ZeroVector;			// smoothed acceleration, world
	FRotator LookAt = FRotator::ZeroRotator;
	FFoot Feet[4];
	FTail Tails[9];
	FVector TailTips[9];
	float TailLight[9] = {};
	FVector FootSpot[4];						// toes, in the space of the rig
	float FootPitch[4] = {};
	FTransform HeadPose;
	FTransform HipsPose;
};
