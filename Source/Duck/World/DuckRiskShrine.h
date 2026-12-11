#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckRiskShrine.generated.h"

class USphereComponent;
class ADuckEnemyCharacter;

/** Risk/Reward Shrine of Challenge: spawns an Elite Ambush Pack -> drops guaranteed Rare/Epic Relic on clear */
UCLASS()
class DUCK_API ADuckRiskShrine : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckRiskShrine();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shrine")
	TObjectPtr<USphereComponent> InteractSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shrine")
	TObjectPtr<UStaticMeshComponent> ObeliskMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shrine")
	TObjectPtr<UStaticMeshComponent> DangerAuraMesh;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Shrine")
	bool bActivated = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Shrine")
	bool bCleared = false;

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return 0; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

protected:
	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> SpawnedEnemies;
	float AuraPulseTime = 0.f;
};
