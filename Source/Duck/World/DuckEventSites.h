#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Stage/DuckStageEvents.h"
#include "World/DuckInteractableInterface.h"
#include "DuckEventSites.generated.h"

class ADuckWorldBuilder;
class UInstancedStaticMeshComponent;
class USphereComponent;

/** Something waiting in the stage that starts a random event. Always relevant, so every HUD can point to it. */
UCLASS(Abstract)
class DUCK_API ADuckEventSite : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckEventSite();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(ReplicatedUsing = OnRep_State) EDuckEventState State = EDuckEventState::Idle;
	/** Another event is running, so this one has to wait. */
	UPROPERTY(Replicated) bool bWaiting = false;

	// Written once by the server, which owns the balance values.
	UPROPERTY(Replicated) FString Title;
	UPROPERTY(Replicated) FString Hint;		// On the event card before it starts
	UPROPERTY(Replicated) FString Detail;	// Under the interact prompt

	EDuckStageEvent Type = EDuckStageEvent::None;
	void SetState(EDuckEventState NewState);

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return 0; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;
	virtual FString GetPingName() const override { return Title; }

protected:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> InteractSphere;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Beacon;

	const TCHAR* Verb = TEXT("");
	FLinearColor Glow = FLinearColor::White;
	float StateAge = 100.f;	// Late joiners see the end pose at once

	UFUNCTION() void OnRep_State();
	virtual void PlayState() {}
};

/** A great chest. Opening it frees its loot and a curse on the whole party. */
UCLASS()
class DUCK_API ADuckCursedTrove : public ADuckEventSite
{
	GENERATED_BODY()

public:
	ADuckCursedTrove();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	EDuckCurse Curse = EDuckCurse::Frailty;	// Server only. Players read Title and Detail.

protected:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> LidHinge;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Lid;
	virtual void PlayState() override;
};

/** Ringing it starts a race against the clock. */
UCLASS()
class DUCK_API ADuckTrialBell : public ADuckEventSite
{
	GENERATED_BODY()

public:
	ADuckTrialBell();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Fights count inside this ring. 0 = the feather race. */
	UPROPERTY(Replicated) float RingRadius = 0.f;
	TArray<FVector> Feathers;	// Server only: the route, in order

	UFUNCTION(NetMulticast, Unreliable) void MulticastCaught(FVector Location, int32 Order);

protected:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Ring;
	virtual void PlayState() override;
	void BuildRing();
};

UCLASS()
class DUCK_API ADuckTrialFeather : public AActor
{
	GENERATED_BODY()

public:
	ADuckTrialFeather();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

protected:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Beacon;
	float MeshScale = 1.f;
	float Age = 0.f;
};

/** The rival's way out. */
UCLASS()
class DUCK_API ADuckRivalRift : public AActor
{
	GENERATED_BODY()

public:
	ADuckRivalRift();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Swallows the rival, shrinks and disappears. */
	void Close();

protected:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Surface;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Corona;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Rim;
	UPROPERTY(ReplicatedUsing = OnRep_Closing) bool bClosing = false;
	float Size = 0.f;
	UFUNCTION() void OnRep_Closing();
};
