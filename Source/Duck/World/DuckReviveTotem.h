#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckReviveTotem.generated.h"

class USphereComponent;
class ADuckPlayerCharacter;

/** Co-op Revive Totem spawned when a teammate falls */
UCLASS()
class DUCK_API ADuckReviveTotem : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckReviveTotem();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Revive")
	TObjectPtr<USphereComponent> InteractSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Revive")
	TObjectPtr<UStaticMeshComponent> TotemMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Revive")
	TObjectPtr<UStaticMeshComponent> BeaconMesh;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Revive")
	FString DownedPlayerName;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Revive")
	int32 ReviveGoldCost = 25;

	void BindToDownedPlayer(ADuckPlayerCharacter* InPlayer);

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return ReviveGoldCost; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

protected:
	UPROPERTY()
	TWeakObjectPtr<ADuckPlayerCharacter> DownedPlayer;

	bool bUsingCustomMesh = false;
	float PulseTime = 0.f;
};
