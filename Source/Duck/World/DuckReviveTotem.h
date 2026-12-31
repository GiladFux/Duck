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

	/** A battle is on here, so nobody can be helped up yet */
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Revive")
	bool bInBattle = false;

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
	float BeaconWidth = 0.14f;

	/** Server: the boss fight, or an enemy that hunts someone near the totem. Strolling patrols are none. */
	bool IsBattleNear() const;
	void UpdateBattle(float DeltaTime);
	float LookIn = 0.f;
	float CalmIn = 0.f;	// The last enemy of a wave is not yet the end of the battle
};

/** One of these stands in every stage of a party's run. Once, it brings back everyone who has fallen, wherever they fell. */
UCLASS()
class DUCK_API ADuckTotemPole : public ADuckReviveTotem
{
	GENERATED_BODY()

public:
	ADuckTotemPole();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	virtual FString GetPingName() const override { return TEXT("Revive totem"); }
	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

	bool IsUsed() const { return bUsed; }
	/** Everyone in the party who waits for help */
	static TArray<const class ADuckPlayerState*> GetFallen(const UWorld* World);

private:
	UPROPERTY(ReplicatedUsing = OnRep_Used)
	bool bUsed = false;
	UFUNCTION()
	void OnRep_Used();
	/** The light in its eyes and at its foot goes out. */
	void ShowUsed();
};
