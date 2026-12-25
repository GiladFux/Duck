#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckHaven.generated.h"

class ADuckHaven;
class ADuckBossPortal;
class USphereComponent;
class UTextRenderComponent;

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

	/** The altar and the race stand in a pen */
	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<UStaticMeshComponent> Pen;

	/** Bars over the gate with a sign, while closed */
	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<UStaticMeshComponent> Bars;

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<UTextRenderComponent> SignTitle;

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<UTextRenderComponent> SignText;

	/** 0 when open. Otherwise how many more stages the party has to clear. */
	UPROPERTY(Replicated)
	int32 OpensInStages = 0;

	bool IsOpen() const { return OpensInStages == 0; }
	bool HasPen() const { return Kind != EDuckHavenStation::Stats; }
	/** Someone jumped over the fence of a closed pen */
	bool IsTrespassing(const FVector& Location) const;

	static const TCHAR* GetTitle(EDuckHavenStation Kind);

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return 0; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;
};

/**
 * Duck Haven: the island the party visits between stages. A garden closed off by cliffs holds the
 * stations, and the race course stands in the lagoon around it. The island stays far from the stage for the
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
	static FVector GetEntry() { return Center + FVector(-980. * Grow, 0., 118.); }
	/** Inside the ring of cliffs. Only racers belong outside. */
	static bool IsInGarden(const FVector& Location) { return FVector::Dist2D(Location, Center) < 2050. * Grow; }
	/** Where racers come back, in front of the race board */
	static FTransform GetRaceReturn(int32 Lane);

	/** Tools/blender/build_haven.py lays the garden out smaller and exports it this much larger */
	static constexpr double Grow = 1.25;

	// The race course: gates on round decks with parkour in between. build_haven.py models it from the same numbers.
	static constexpr int32 NumSections = 8;
	static constexpr double CourseRadius = 3800.;
	static constexpr double FirstGateAngle = 80.;
	static constexpr double SectionAngle = 38.;
	static constexpr float GateHalfWidth = 330.f;
	/** On the deck, +X points along the race. 0 is the start and NumSections the finish. */
	static FTransform GetGate(int32 Index);
	/** Where racers stand after a fall, a step before the gate */
	static FTransform GetCheckpoint(int32 Index, int32 Lane);
	/** In the water, or next to the course where the parkour could be skipped */
	static bool IsOffCourse(const FVector& Location);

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

	/** Rubber ducks under the waterfall and on the lagoon, then the family that swims around the garden pond */
	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TArray<TObjectPtr<UStaticMeshComponent>> Ducks;

	UPROPERTY(VisibleAnywhere, Category = "Haven")
	TObjectPtr<UStaticMeshComponent> NextGateRing;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AActor>> Stations;

private:
	int32 LastGate = 0;
	int32 LastPhase = 0;
	int32 LastFalls = 0;

	float QuackTimer = 6.f;

	void MoveDucks(float DeltaTime);
	void UpdateLocalRace(float DeltaTime);
};
