#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckBossBody.h"
#include "DuckEclipseVeil.generated.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;

/** The sun belongs to her right hand and is held high, the moon to her left and is held low: the pose alone tells which comes. */
enum class EVeilPose : uint8
{
	Glide, SunHigh, MoonLow, SunSweep, MoonSweep, SunCall, MoonCall, Whirl, Call, Worn, Death, Count
};

/** Where hands, neck, cloth, sun and moon are. Hands are in the space of the chest, sun and moon in that of the body. */
struct FVeilStance
{
	FVector HandR = FVector(34., 74., -14.);	// Day
	FVector HandL = FVector(34., -74., -14.);	// Night
	float Wing = .12f;							// 0 the sleeves hang, 1 they are open like wings
	FVector Waist = FVector::ZeroVector;
	FRotator WaistTurn = FRotator::ZeroRotator;
	FRotator Chest = FRotator(2.f, 0.f, 0.f);
	float Stretch = 0.f;						// 0 the neck is an S, 1 it is straight
	float Bow = 0.f;							// Degrees that the neck leans forward
	FRotator Head = FRotator(-6.f, 0.f, 0.f);	// From level, whatever neck and chest do
	float Bill = 0.f;
	float Flare = 0.f;							// Degrees the gown opens
	FVector Sun = FVector(8., 158., 300.);
	FVector Moon = FVector(8., -158., 300.);
	float SunSize = 1.f, MoonSize = 1.f;
	float SunGlow = 0.f, MoonGlow = 0.f;
	float Free = 1.f;							// 1: sun and moon bob and circle on their own
	float Dial = 1.f;							// Size of the ring behind her
	float DialTurn = 0.f;
	float Paddle = 1.f;
	FRotator Turn = FRotator::ZeroRotator;		// Of the whole body
	FVector Move = FVector::ZeroVector;
};

/** The Veil: a swan priestess of more than four metres. Calm above, paddling below. */
UCLASS()
class DUCK_API UDuckVeilBody : public UDuckBossBody
{
	GENERATED_BODY()

public:
	static constexpr float Radius = 85.f;
	static constexpr float HalfHeight = 200.f;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	FVector GetOrb(bool bSun) const;

protected:
	virtual void Describe(TArray<FDuckJoint>& Out) const override;
	virtual void Compose(FDuckBossKey& Key, uint8 Pose, float Time, float Duration) const override;
	virtual float BlendInto(uint8 Pose) const override;
	virtual void OnStage(uint8 InStage) override { Stage = InStage; }

	FVeilStance Glide() const;
	FVeilStance StanceAt(EVeilPose Pose, float Time, float Duration) const;
	void Apply(const FVeilStance& Stance, FDuckBossKey& Key) const;

	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> SunLamp;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> MoonLamp;
	uint8 Stage = 1;
	mutable float SunShine = 0.f, MoonShine = 0.f;
	struct FLight { TWeakObjectPtr<UMaterialInstanceDynamic> Skin; float Full; bool bSun; };
	TArray<FLight> Lights;
};
