#include "Boss/DuckBossBody.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"

UDuckBossBody::UDuckBossBody()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void UDuckBossBody::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	// Every machine builds its own parts, which have no network IDs.
	DISABLE_REPLICATED_PRIVATE_PROPERTY(USceneComponent, AttachChildren);
	DOREPLIFETIME(UDuckBossBody, Look);
}

void UDuckBossBody::BeginPlay()
{
	Super::BeginPlay();
	BuildParts();
	Show(Look, true);
}

void UDuckBossBody::OnComponentDestroyed(bool bDestroyingHierarchy)
{
	for (UStaticMeshComponent* Part : Parts) if (Part) Part->DestroyComponent();
	Parts.Reset();
	Skins.Reset();
	Super::OnComponentDestroyed(bDestroyingHierarchy);
}

void UDuckBossBody::BuildParts()
{
	Joints.Reset();
	Describe(Joints);
	Places.Init(FTransform::Identity, Joints.Num());
	Trails.Init(FQuat::Identity, Joints.Num());
	Current.Joints.Init(FDuckJointPose(), Joints.Num());
	Before = Current;
	const bool bSeen = GetNetMode() != NM_DedicatedServer;
	for (int32 I = 0; I < Joints.Num(); ++I)
	{
		const FDuckJoint& Joint = Joints[I];
		check(Joint.Parent < I);
		UStaticMeshComponent* Part = nullptr;
		if (bSeen && !Joint.Mesh.IsEmpty())
		{
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), *Joint.Mesh, *Joint.Mesh));
			if (!Mesh) UE_LOG(LogTemp, Warning, TEXT("Boss part %s is missing its mesh %s"), *Joint.Name.ToString(), *Joint.Mesh);
			Part = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
			Part->SetStaticMesh(Mesh);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetGenerateOverlapEvents(false);
			Part->SetCanEverAffectNavigation(false);
			Part->SetMobility(EComponentMobility::Movable);
			Part->SetReceivesDecals(false);
			Part->SetCastShadow(Joint.bShadow);
			Part->SetupAttachment(this);
			Part->RegisterComponent();
			for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
			{
				if (UMaterialInstanceDynamic* Skin = Part->CreateDynamicMaterialInstance(Slot)) Skins.Add(Skin);
			}
		}
		Parts.Add(Part);
	}
}

void UDuckBossBody::Measure(float DeltaTime)
{
	const FVector Here = GetComponentLocation();
	const float Yaw = GetComponentRotation().Yaw;
	const FVector Step = Here - LastPlace;
	// A jump across the arena is a blink, not a run.
	if (!bStarted || Step.SizeSquared() > FMath::Square(FMath::Max(400.f, 9000.f * DeltaTime)))
	{
		bStarted = true;
		Speed = TurnRate = 0.f;
		Drift = FVector::ZeroVector;
	}
	else
	{
		Speed = FMath::FInterpTo(Speed, float(Step.Size2D()) / DeltaTime, DeltaTime, 12.f);
		TurnRate = FMath::FInterpTo(TurnRate, FMath::FindDeltaAngleDegrees(LastYaw, Yaw) / DeltaTime, DeltaTime, 9.f);
		Drift = FMath::VInterpTo(Drift, GetComponentTransform().InverseTransformVectorNoScale(Step / DeltaTime), DeltaTime, 10.f);
		Gait = FMath::Fmod(Gait + float(Step.Size2D()) / Stride * 2.f * PI, 2.f * PI);
	}
	LastPlace = Here;
	LastYaw = Yaw;
}

void UDuckBossBody::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (DeltaTime <= 0.f || Joints.IsEmpty()) return;
	Clock += DeltaTime;
	PoseTime += DeltaTime;
	Measure(DeltaTime);

	// The host places the joints too: blades and spells start from them.
	FDuckBossKey Key;
	Key.Joints.Init(FDuckJointPose(), Joints.Num());
	Compose(Key, Look.Pose, PoseTime, Look.Duration);
	const float Blend = BlendInto(Look.Pose);
	const float Alpha = Blend > 0.f ? Ease(0.f, Blend, PoseTime) : 1.f;
	auto Mix = [Alpha](const FDuckJointPose& A, const FDuckJointPose& B)
	{
		if (Alpha >= 1.f) return B;
		FDuckJointPose Out;
		Out.Move = FMath::Lerp(A.Move, B.Move, Alpha);
		Out.Turn = FQuat::Slerp(A.Turn.Quaternion(), B.Turn.Quaternion(), Alpha).Rotator();
		Out.Size = FMath::Lerp(A.Size, B.Size, Alpha);
		return Out;
	};
	Current.Root = Mix(Before.Root, Key.Root);
	Current.Glow = FMath::Lerp(Before.Glow, Key.Glow, Alpha);
	const FTransform Root(Current.Root.Turn, Current.Root.Move, Current.Root.Size);
	const FQuat World = GetComponentQuat();
	for (int32 I = 0; I < Joints.Num(); ++I)
	{
		const FDuckJoint& Joint = Joints[I];
		const FDuckJointPose Pose = Current.Joints[I] = Mix(Before.Joints[I], Key.Joints[I]);
		const FTransform& Parent = Joint.Parent == INDEX_NONE ? Root : Places[Joint.Parent];
		FTransform Place = FTransform(Joint.Rest.Quaternion() * Pose.Turn.Quaternion(), Joint.Pivot + Pose.Move, Pose.Size) * Parent;
		const FQuat Wanted = World * Place.GetRotation();
		if (Joint.Whip > 0.f && Clock > DeltaTime)
		{
			Trails[I] = FQuat::Slerp(Trails[I], Wanted, 1.f - FMath::Exp(-DeltaTime / Joint.Whip));
			Place.SetRotation(World.Inverse() * Trails[I]);
		}
		else Trails[I] = Wanted;
		Places[I] = Place;
		if (Parts[I]) Parts[I]->SetRelativeTransform(FTransform(Place.GetRotation(), Place.GetLocation(), Place.GetScale3D() * Joint.Scale));
	}

	Flash = FMath::Max(0.f, Flash - DeltaTime / .1f);
	FlashRest -= DeltaTime;
	for (UMaterialInstanceDynamic* Skin : Skins)
	{
		Skin->SetScalarParameterValue(TEXT("HitFlash"), Flash * .07f);
		Skin->SetScalarParameterValue(TEXT("Glow"), Current.Glow);
	}
}

void UDuckBossBody::FlashHit(const FLinearColor& Color)
{
	// A boss takes hits all the time and must keep its colours: a short blink now and then, never a steady tint.
	if (FlashRest > 0.f) return;
	FlashRest = .32f;
	Flash = 1.f;
	if (FlashColor == Color) return;
	FlashColor = Color;
	for (UMaterialInstanceDynamic* Skin : Skins) Skin->SetVectorParameterValue(TEXT("HitFlashColor"), Color);
}

FTransform UDuckBossBody::GetJoint(int32 Index) const
{
	return Places.IsValidIndex(Index) ? Places[Index] * GetComponentTransform() : GetComponentTransform();
}

int32 UDuckBossBody::FindJoint(FName Name) const
{
	return Joints.IndexOfByPredicate([Name](const FDuckJoint& Joint) { return Joint.Name == Name; });
}

void UDuckBossBody::Strike(uint8 Pose, float Duration)
{
	const FDuckBossLook Old = Look;
	Look.Pose = Pose;
	Look.Duration = Duration;
	++Look.Serial;
	Changed(Old);
}

void UDuckBossBody::SetGone(bool bGone)
{
	if (Look.bGone == bGone) return;
	const FDuckBossLook Old = Look;
	Look.bGone = bGone;
	Changed(Old);
}

void UDuckBossBody::SetStage(uint8 Stage)
{
	if (Look.Stage == Stage) return;
	const FDuckBossLook Old = Look;
	Look.Stage = Stage;
	Changed(Old);
}

void UDuckBossBody::Changed(const FDuckBossLook& Old)
{
	if (!HasBegunPlay()) return;
	Show(Old, false);
	GetOwner()->ForceNetUpdate();
}

void UDuckBossBody::OnRep_Look(const FDuckBossLook& Old)
{
	if (HasBegunPlay()) Show(Old, false);
}

void UDuckBossBody::Show(const FDuckBossLook& Old, bool bAll)
{
	if (bAll || Old.Stage != Look.Stage) OnStage(Look.Stage);
	if (bAll || Old.Serial != Look.Serial)
	{
		Before = Current;
		PoseTime = 0.f;
		if (GetNetMode() != NM_DedicatedServer) OnPose(Look.Pose, Look.Duration);
	}
	if (!bAll && Old.bGone == Look.bGone) return;
	GetOwner()->SetActorEnableCollision(!Look.bGone);
	for (UStaticMeshComponent* Part : Parts) if (Part) Part->SetVisibility(!Look.bGone);
}

float UDuckBossBody::Ease(float From, float To, float Time)
{
	const float X = FMath::Clamp((Time - From) / FMath::Max(To - From, KINDA_SMALL_NUMBER), 0.f, 1.f);
	return X * X * (3.f - 2.f * X);
}

float UDuckBossBody::Swing(float Time, float Hit, float Snap)
{
	if (Time < Hit - Snap) return -Ease(0.f, FMath::Max(.01f, (Hit - Snap) * .8f), Time);
	return -1.f + 2.f * Ease(Hit - Snap, Hit + Snap * .4f, Time);
}
