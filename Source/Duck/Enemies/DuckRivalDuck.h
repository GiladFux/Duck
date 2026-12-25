#pragma once

#include "CoreMinimal.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "DuckRivalDuck.generated.h"

class ADuckLootChest;

/** A bandit in a champion's body and skin. An enemy in every other way, so it never counts as a player. */
UCLASS()
class DUCK_API ADuckRivalDuck : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckRivalDuck();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server only, right after spawning. */
	void Setup(FName InClassId, FName InSkinId, float ThreatLevel);
	/** Server only: vanishes in smoke and appears at Location. */
	void Blink(const FVector& Location);
	void SetHaul(int32 Chests) { Haul = static_cast<uint8>(Chests); OnRep_Haul(); }

	bool IsRanged() const { return ClassId == TEXT("Strider"); }
	/** Hurt within the last Seconds */
	bool WasHurt(float Seconds) const;

	UPROPERTY(ReplicatedUsing = OnRep_Look) FName ClassId;
	UPROPERTY(ReplicatedUsing = OnRep_Look) FName SkinId;

protected:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Sack;
	/** Chests emptied so far. The sack swells with each. */
	UPROPERTY(ReplicatedUsing = OnRep_Haul) uint8 Haul = 0;
	float SackScale = 1.f;
	double LastHurt = -100.;
	double LastDodge = -100.;

	UFUNCTION() void OnRep_Look();
	UFUNCTION() void OnRep_Haul();
	virtual bool HasHeroRig() const override { return true; }
	virtual void RefreshEnemyVisuals() override;
	virtual void ReleaseAttack(AActor* Target, FVector AimPoint) override;
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
};

/** Goes from chest to chest, fights whoever comes close and finally runs for its rift. */
UCLASS()
class DUCK_API ADuckRivalController : public ADuckEnemyAIController
{
	GENERATED_BODY()

public:
	virtual void Tick(float DeltaTime) override;

	struct FStolen { int32 Relics = 0; bool bEquipment = false; };
	TArray<FStolen> Stolen;
	/** Nothing is left to take or it carries enough. The event opens the rift. */
	bool bWantsOut = false;
	TOptional<FVector> Rift;

protected:
	TWeakObjectPtr<ADuckLootChest> Goal;
	TSet<TWeakObjectPtr<ADuckLootChest>> Skipped;
	TOptional<FVector> LastSafe;
	float SafeCheckIn = 0.f;
	float LootTime = 0.f;
	float FightTime = 0.f;
	float StuckTime = 0.f;
	double Nearest = 0.;

	void Travel(ADuckRivalDuck* Duck, const FVector& To, float DeltaTime);
	void Fight(ADuckRivalDuck* Duck, AActor* Foe, float DeltaTime);
	void Loot(ADuckRivalDuck* Duck, float DeltaTime);
	void Walk(ADuckRivalDuck* Duck, const FVector& Direction, const FVector& Face, float DeltaTime);
	void PickChest(const FVector& From);
	void ResetProgress() { StuckTime = 0.f; Nearest = MAX_dbl; }
};
