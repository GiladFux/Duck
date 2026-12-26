#include "Boss/DuckFoxRigComponent.h"

UDuckFoxRigComponent::UDuckFoxRigComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UDuckFoxRigComponent::OnRegister() { Super::OnRegister(); }

void UDuckFoxRigComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	PoseTime += DeltaTime;
}

void UDuckFoxRigComponent::SetPose(EDuckFoxPose InPose, float Duration)
{
	Pose = InPose;
	PoseTime = 0.f;
	PoseDuration = Duration;
}

void UDuckFoxRigComponent::SetLitTails(int32 Num) { LitTails = FMath::Clamp(Num, 0, 9); }
void UDuckFoxRigComponent::SetMirage(bool bInMirage) { bMirage = bInMirage; }
void UDuckFoxRigComponent::SetVisibilityAlpha(float Alpha) { VisibilityAlpha = Alpha; }
void UDuckFoxRigComponent::FlashHit() {}
FVector UDuckFoxRigComponent::GetTailTip(int32 Index) const { return GetComponentTransform().TransformPosition(FVector(-160., (Index - 4) * 40., 260.)); }
FVector UDuckFoxRigComponent::GetMouth() const { return GetComponentTransform().TransformPosition(FVector(190., 0., 210.)); }
