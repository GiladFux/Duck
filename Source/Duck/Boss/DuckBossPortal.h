#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckBossPortal.generated.h"

class USphereComponent;
class UNiagaraComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;

UENUM(BlueprintType)
enum class EDuckPortalMode : uint8
{
	EnterBossArena,
	AdvanceNextStage,	// After the boss: to Duck Haven
	LeaveHaven,
	LoopWithoutBoss		// Beside the boss rift of the last stage: to Duck Haven and the next loop
};

/** What the gate is built of. The first five are the stages in order. */
UENUM(BlueprintType)
enum class EDuckRiftLook : uint8
{
	Highlands,
	Mire,
	Cliffs,
	Caldera,
	Spire,
	Haven
};

/** Stage Rift Portal: teleports the party to the dedicated Boss Arena, or advances to the next stage after Boss defeat */
UCLASS()
class DUCK_API ADuckBossPortal : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckBossPortal();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<USphereComponent> InteractSphere;

	/** Everything visible hangs on this. The side rift and the one in Duck Haven are smaller than the boss rift. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<USceneComponent> Gate;

	/** Stone ring on its dais */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> GateMesh;

	/** What the land has grown or built around the ring, and the bank of ground at its foot. Only its hard parts have collision. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> DressMesh;

	/** Loose blocks and rocks beside the ring. Their material makes them drift. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> ShardsMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> OuterRing;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> InnerRing;

	/** The rift itself: one round, slightly domed sheet that is lit from both sides */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> SurfaceMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> CoronaFront;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> CoronaBack;

	/** Only the way out after a boss has one */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> BeamMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UPointLightComponent> RiftLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UNiagaraComponent> AmbientVfxComp;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_PortalState, Category = "Portal")
	EDuckPortalMode PortalMode = EDuckPortalMode::EnterBossArena;

	UPROPERTY(ReplicatedUsing = OnRep_PortalState, BlueprintReadOnly, Category = "Portal")
	bool bPortalActive = true;

	UPROPERTY(ReplicatedUsing = OnRep_PortalState, BlueprintReadOnly, Category = "Portal")
	EDuckRiftLook Look = EDuckRiftLook::Highlands;

	void SetPortalActive(bool bActive);

	/** Dresses the gate for a chapter of the campaign, 1 to 5 */
	void SetChapter(int32 Chapter);

	/** The rifts of a stage have to be found: no marker, no beacon, and hardly any glow from afar. */
	bool IsHiddenRift() const { return PortalMode == EDuckPortalMode::EnterBossArena || PortalMode == EDuckPortalMode::LoopWithoutBoss; }

	/** Middle of the stone ring */
	FVector GetRiftCenter() const;

	/** Top of the stone ring */
	FVector GetRiftTop() const;

	/** Nothing solid stands between the eye and the rift. */
	bool IsInSight(const FVector& Eye, const AActor* Viewer) const;

	/** The flash and roar of a rift that is being used. Only looks, on this machine. */
	void PlayActivationSurge();

	/** 0 when the rift is dormant, 1 when it is wide open */
	float GetOpenAmount() const { return Open; }

	/** Color of the rift, and of the sparks and edges in it */
	static void GetRiftColors(EDuckPortalMode Mode, EDuckRiftLook Look, FLinearColor& OutColor, FLinearColor& OutAccent);

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return 0; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

protected:
	static constexpr float SurgeSeconds = 2.6f;
	float ActivationSurgeTimer = 0.f;
	float Open = 0.f;
	float SpinPhase = 0.f;
	/** Mode and look the loaded art belongs to */
	int32 LoadedArt = INDEX_NONE;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> RiftMaterials;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayActivationSurge();

	UFUNCTION()
	void OnRep_PortalState();

	void RefreshVisuals();
	void LoadArt();
	void ApplyLook(float Surge);
	float GetScale() const { return PortalMode == EDuckPortalMode::LoopWithoutBoss || PortalMode == EDuckPortalMode::LeaveHaven ? 0.8f : 1.f; }
};
