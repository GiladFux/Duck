#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckFoxRigComponent.h"
#include "DuckFoxBody.generated.h"

/** Everything a guest needs to see the same fox as the host. */
USTRUCT()
struct FDuckFoxLook
{
	GENERATED_BODY()

	UPROPERTY() EDuckFoxPose Pose = EDuckFoxPose::Prowl;
	UPROPERTY() float Duration = 0.f;
	UPROPERTY() uint8 Serial = 0;		// Replays a pose that is struck twice in a row
	UPROPERTY() uint8 LitTails = 3;
	UPROPERTY() bool bGone = false;		// Hidden in smoke, without a body
	UPROPERTY() bool bMirage = false;
};

/** The fox's rig, driven from replicated state. Shared by Sorrel and her illusions. */
UCLASS()
class DUCK_API UDuckFoxBody : public UDuckFoxRigComponent
{
	GENERATED_BODY()

public:
	UDuckFoxBody();

	static constexpr float Radius = 140.f;
	static constexpr float HalfHeight = 165.f;

	/** Gives a character the fox's size and rig. For constructors. */
	static UDuckFoxBody* AddTo(ACharacter& Character);

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Server only
	void Strike(EDuckFoxPose InPose, float Duration = 0.f);
	void Light(int32 Tails);
	void SetGone(bool bGone);
	void MakeMirage();

	bool IsGone() const { return Look.bGone; }
	const FDuckFoxLook& GetLook() const { return Look; }

protected:
	UPROPERTY(ReplicatedUsing = OnRep_Look)
	FDuckFoxLook Look;

	UFUNCTION()
	void OnRep_Look(const FDuckFoxLook& Old);

	void Show(const FDuckFoxLook& Old, bool bAll);
	void Changed(const FDuckFoxLook& Old);

	float Solid = 1.f;
};
