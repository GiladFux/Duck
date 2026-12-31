#include "Combat/DuckCombatJuiceComponent.h"
#include "Core/DuckMusicSubsystem.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"

UDuckCombatJuiceComponent::UDuckCombatJuiceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bTickEvenWhenPaused = false;
}

void UDuckCombatJuiceComponent::SetVisualRigRoot(USceneComponent* InRigRoot)
{
	VisualRigRoot = InRigRoot;
}

void UDuckCombatJuiceComponent::TriggerSquashStretch(FVector PunchScale, float InRecoverySpeed)
{
	CurrentJuiceScale = PunchScale;
	ScaleRecoverySpeed = FMath::Max(4.f, InRecoverySpeed);
	if (VisualRigRoot.IsValid())
	{
		VisualRigRoot->SetRelativeScale3D(CurrentJuiceScale);
	}
}

void UDuckCombatJuiceComponent::TriggerActorHitstop(float DurationSeconds, float Dilation)
{
	AActor* Owner = GetOwner();
	if (!Owner || DurationSeconds <= 0.f)
	{
		return;
	}

	if (!bHitstopActive)
	{
		SavedCustomTimeDilation = Owner->CustomTimeDilation;
		bHitstopActive = true;
	}
	HitstopRemainingRealTime = FMath::Max(HitstopRemainingRealTime, DurationSeconds);
	Owner->CustomTimeDilation = FMath::Clamp(Dilation, 0.02f, 1.0f);
}

void UDuckCombatJuiceComponent::TriggerAsymmetricHitstop(bool bIsHeavyOrCrit, bool bIsAttacker)
{
	if (bIsHeavyOrCrit)
	{
		// Crit or Combo Finisher: 0.052s victim / 0.036s attacker
		TriggerActorHitstop(bIsAttacker ? 0.036f : 0.052f, bIsAttacker ? 0.09f : 0.06f);
	}
	else
	{
		// Light melee hit: 0.024s victim / 0.018s attacker
		TriggerActorHitstop(bIsAttacker ? 0.018f : 0.024f, bIsAttacker ? 0.14f : 0.10f);
	}
}

void UDuckCombatJuiceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	// Recover squash-and-stretch smoothly toward identity scale
	if (VisualRigRoot.IsValid() && !CurrentJuiceScale.Equals(FVector::OneVector, 0.002f))
	{
		CurrentJuiceScale = FMath::VInterpTo(CurrentJuiceScale, FVector::OneVector, DeltaTime, ScaleRecoverySpeed);
		VisualRigRoot->SetRelativeScale3D(CurrentJuiceScale);
	}

	// Track hitstop using undilated wall delta so dilation never traps the actor
	if (bHitstopActive)
	{
		const UWorld* World = GetWorld();
		const float RealDelta = World ? World->GetDeltaSeconds() : DeltaTime;
		HitstopRemainingRealTime -= FMath::Max(RealDelta, 0.001f);
		if (HitstopRemainingRealTime <= 0.f)
		{
			bHitstopActive = false;
			if (AActor* Owner = GetOwner())
			{
				Owner->CustomTimeDilation = SavedCustomTimeDilation;
			}
		}
	}
}

USoundBase* UDuckCombatJuiceComponent::ResolveCachedSound(const FString& AssetPath)
{
	static TMap<FString, TWeakObjectPtr<USoundBase>> SoundCache;
	static TSet<FString> MissingCache;

	if (MissingCache.Contains(AssetPath))
	{
		return nullptr;
	}

	if (TWeakObjectPtr<USoundBase>* Found = SoundCache.Find(AssetPath))
	{
		if (Found->IsValid())
		{
			return Found->Get();
		}
	}

	USoundBase* Loaded = LoadObject<USoundBase>(nullptr, *AssetPath);
	if (Loaded)
	{
		SoundCache.Add(AssetPath, Loaded);
		return Loaded;
	}

	MissingCache.Add(AssetPath);
	return nullptr;
}

USoundAttenuation* UDuckCombatJuiceComponent::GetWorldFalloff()
{
	// The imported waves carry no falloff, so without this every sound plays as if it were right at the listener.
	static USoundAttenuation* Falloff = nullptr;
	if (!Falloff)
	{
		Falloff = NewObject<USoundAttenuation>(GetTransientPackage(), TEXT("DuckWorldSfxFalloff"));
		Falloff->AddToRoot();
		Falloff->Attenuation.AttenuationShapeExtents = FVector(650.f);
		Falloff->Attenuation.FalloffDistance = 3200.f;
		Falloff->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Linear;
	}
	return Falloff;
}

void UDuckCombatJuiceComponent::PlayWorldSfx(UWorld* World, const FString& AssetPath, const FVector& Location, float Volume, float BasePitch, float PitchJitter)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;
	USoundBase* Sound = ResolveCachedSound(AssetPath);
	if (!Sound) return;

	const float Pitch = FMath::Clamp(BasePitch + FMath::FRandRange(-PitchJitter, PitchJitter), 0.4f, 2.0f);
	UDuckMusicSubsystem::PlayScaledSfxAtLocationAttenuated(World, Sound, Location, GetWorldFalloff(), Volume, Pitch);
}

void UDuckCombatJuiceComponent::PlayStylizedSfxByPath(
	const FString& AssetPath,
	FVector Location,
	float VolumeMultiplier,
	float BasePitch,
	float PitchJitter)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	if (USoundBase* Sound = ResolveCachedSound(AssetPath))
	{
		const float FinalPitch = FMath::Clamp(BasePitch + FMath::FRandRange(-PitchJitter, PitchJitter), 0.5f, 2.0f);
		UDuckMusicSubsystem::PlayScaledSfxAtLocation(World, Sound, Location, VolumeMultiplier, FinalPitch);
	}
}
