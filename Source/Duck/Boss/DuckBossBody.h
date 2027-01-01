#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DuckBossBody.generated.h"

class UMaterialInstanceDynamic;
class UStaticMeshComponent;

/** One rigid part that turns around its pivot. The mesh has its origin at the joint. */
struct FDuckJoint
{
	FName Name;
	int32 Parent = INDEX_NONE;			// An earlier joint, or none for the root
	FString Mesh;						// Asset name in /Game/Duck/Meshes, or empty for a bare pivot
	FVector Pivot = FVector::ZeroVector;	// In the space of the parent, at rest
	FRotator Rest = FRotator::ZeroRotator;
	FVector Scale = FVector::OneVector;
	float Whip = 0.f;					// Above 0 it trails behind: seconds it needs to catch up. Capes, feathers, chains.
	bool bShadow = true;
};

/** Offset of one joint from its rest */
struct FDuckJointPose
{
	FVector Move = FVector::ZeroVector;
	FRotator Turn = FRotator::ZeroRotator;
	FVector Size = FVector::OneVector;
};

struct FDuckBossKey
{
	FDuckJointPose Root;
	TArray<FDuckJointPose> Joints;
	float Glow = 0.f;		// 0 to 1, for materials with a Glow parameter
	FDuckJointPose& operator[](int32 Index) { return Joints[Index]; }
};

/** Everything a guest needs to see the same pose as the host */
USTRUCT()
struct FDuckBossLook
{
	GENERATED_BODY()

	UPROPERTY() uint8 Pose = 0;
	UPROPERTY() uint8 Serial = 0;
	UPROPERTY() uint8 Stage = 1;		// Fight phase, for looks that change with it
	UPROPERTY() float Duration = 0.f;
	UPROPERTY() bool bGone = false;
};

/**
 * A jointed boss. A kind lists its joints in Describe and bends them in Compose; blending between poses, trailing parts,
 * walking data, hit flash, hiding and replication are done here. Pose 0 is always idle, walk and run.
 */
UCLASS(Abstract)
class DUCK_API UDuckBossBody : public USceneComponent
{
	GENERATED_BODY()

public:
	UDuckBossBody();
	virtual void BeginPlay() override;
	virtual void OnComponentDestroyed(bool bDestroyingHierarchy) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Server only
	/** Duration is the time until the attack lands, or 0 to hold the pose until the next one. */
	void Strike(uint8 Pose, float Duration = 0.f);
	void SetGone(bool bGone);
	void SetStage(uint8 Stage);

	// Every machine
	uint8 GetPose() const { return Look.Pose; }
	float GetPoseTime() const { return PoseTime; }
	bool IsGone() const { return Look.bGone; }
	void FlashHit(const FLinearColor& Color);
	/** World place of a point on a joint, where spells and blades start */
	FTransform GetJoint(int32 Index) const;
	int32 FindJoint(FName Name) const;
	UStaticMeshComponent* GetPart(int32 Index) const { return Parts.IsValidIndex(Index) ? Parts[Index].Get() : nullptr; }

protected:
	virtual void Describe(TArray<FDuckJoint>& Out) const PURE_VIRTUAL(UDuckBossBody::Describe, );
	/** Key starts at rest. Time runs from the start of the pose. */
	virtual void Compose(FDuckBossKey& Key, uint8 Pose, float Time, float Duration) const {}
	/** How long the blend into a pose takes */
	virtual float BlendInto(uint8 Pose) const { return .12f; }
	virtual void OnStage(uint8 Stage) {}
	/** Runs where the body can be seen, when it strikes a pose: trails, dust, sparks */
	virtual void OnPose(uint8 Pose, float Duration) {}

	// Shaping tools. Ease goes from 0 to 1 between two times.
	static float Ease(float From, float To, float Time);
	/** Draws back slowly until the hit, then snaps through. Returns -1 at the full wind-up and 1 after the blow. */
	static float Swing(float Time, float Hit, float Snap = .09f);
	static float Wave(float Phase) { return FMath::Sin(Phase); }

	TArray<FDuckJoint> Joints;
	float Clock = 0.f;
	float Speed = 0.f;			// cm/s over the ground
	float Gait = 0.f;			// Radians. Two steps are 2 PI, by distance covered, so that feet do not slide.
	float Stride = 260.f;		// Ground covered by two steps
	float TurnRate = 0.f;		// Degrees a second
	FVector Drift = FVector::ZeroVector;	// Velocity in the space of the body

private:
	void BuildParts();
	void Measure(float DeltaTime);
	void Changed(const FDuckBossLook& Old);
	void Show(const FDuckBossLook& Old, bool bAll);
	UFUNCTION() void OnRep_Look(const FDuckBossLook& Old);

	UPROPERTY(ReplicatedUsing = OnRep_Look) FDuckBossLook Look;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Parts;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins;
	TArray<FTransform> Places;		// In the space of the body
	TArray<FQuat> Trails;			// World
	FDuckBossKey Current, Before;
	float PoseTime = 0.f;
	float Flash = 0.f;
	float FlashRest = 0.f;
	FLinearColor FlashColor = FLinearColor::White;
	FVector LastPlace = FVector::ZeroVector;
	float LastYaw = 0.f;
	bool bStarted = false;
};
