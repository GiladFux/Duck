#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckBossPortal.generated.h"

class USphereComponent;
class UNiagaraComponent;
class UMaterialInstanceDynamic;

UENUM(BlueprintType)
enum class EDuckPortalMode : uint8
{
	EnterBossArena,
	AdvanceNextStage,	// After the boss: to Duck Haven
	LeaveHaven,
	LoopWithoutBoss		// Beside the boss rift of the last stage: to Duck Haven and the next loop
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

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> PortalArchMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> ArchLeftMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> ArchRightMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> PortalCoreMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> PortalCoreBackMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> SkyBeaconMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UStaticMeshComponent> FloatingRingMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Portal")
	TObjectPtr<UNiagaraComponent> AmbientVfxComp;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_PortalState, Category = "Portal")
	EDuckPortalMode PortalMode = EDuckPortalMode::EnterBossArena;

	UPROPERTY(ReplicatedUsing = OnRep_PortalState, BlueprintReadOnly, Category = "Portal")
	bool bPortalActive = true;

	void SetPortalActive(bool bActive);

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return 0; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

protected:
	float PulseTime = 0.f;
	float ActivationSurgeTimer = 0.f;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> VortexMID;

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPlayActivationSurge();

	UFUNCTION()
	void OnRep_PortalState();

	void RefreshVisuals();
};
