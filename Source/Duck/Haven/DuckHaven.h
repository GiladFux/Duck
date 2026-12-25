#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckHaven.generated.h"

class ADuckHaven;
class ADuckBossPortal;
class USphereComponent;

UENUM()
enum class EDuckHavenStation : uint8
{
	Stats,
	Altar,
	Race
};

/** A place in Duck Haven to press [E]: the Duck Power fountain, the altar or the race board */
UCLASS()
class DUCK_API ADuckHavenStation : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckHavenStation();

	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<USphereComponent> InteractSphere;

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<UStaticMeshComponent> Model;

	// Set before FinishSpawning
	UPROPERTY(Replicated)
	EDuckHavenStation Kind = EDuckHavenStation::Stats;

	/** 0 when open. Otherwise the stage that opens it. */
	UPROPERTY(Replicated)
	int32 OpensAfterStage = 0;

	static const TCHAR* GetTitle(EDuckHavenStation Kind);

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return 0; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;
};

/**
 * Duck Haven: the island the party visits between stages. A small garden closed off by cliffs holds the
 * stations, and the race track runs around it on the outside. The island stays far from the stage for the
 * whole session and is only shown during a visit. The server opens its stations on arrival.
 */
UCLASS()
class DUCK_API ADuckHaven : public AActor
{
	GENERATED_BODY()

public:
	ADuckHaven();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

	static inline const FVector Center = FVector(-90000., 0., 0.);
	static bool IsNear(const FVector& Location) { return Location.X < Center.X * 0.5; }
	/** Arrival spot in the nest, also the fall rescue */
	static FVector GetEntry() { return Center + FVector(-980., 0., 115.); }
	/** Inside the ring of cliffs. Only racers belong outside. */
	static bool IsInGarden(const FVector& Location) { return FVector::Dist2D(Location, Center) < 2050.; }
	/** Where racers come back, in front of the race board */
	static FTransform GetRaceReturn(int32 Lane);

	// The race track. Tools/blender/build_haven.py models the road from the same formula.
	static constexpr int32 NumGates = 16;
	static constexpr float GateHalfWidth = 300.f;
	static FVector TrackPoint(double Angle);
	/** +X points along the race. NumGates wraps to the start line. */
	static FTransform GetGate(int32 Index);

	/** True while Hero may use that station */
	static bool IsAtStation(const ADuckPlayerCharacter* Hero, EDuckHavenStation Kind);

	/** Server only. ClearedStage decides which stations are open. */
	void Open(int32 ClearedStage);
	void Close();

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<UStaticMeshComponent> Ground;

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TArray<TObjectPtr<UStaticMeshComponent>> Scenery;

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TArray<TObjectPtr<UStaticMeshComponent>> Gates;

	/** Rubber ducks on the ponds and the lagoon, then the family that swims around the garden pond */
	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TArray<TObjectPtr<UStaticMeshComponent>> Ducks;

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<UStaticMeshComponent> NextGateRing;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> Stations;

private:
	int32 LastGate = 0;
	int32 LastPhase = 0;

	float QuackTimer = 6.f;

	void MoveDucks(float DeltaTime);
	void UpdateLocalRace(float DeltaTime);
};
