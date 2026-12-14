#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "DuckHazardZone.generated.h"

UCLASS()
class DUCK_API ADuckHazardZone : public AActor
{
	GENERATED_BODY()

public:
	ADuckHazardZone();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hazard")
	TObjectPtr<UStaticMeshComponent> TelegraphDisc;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Hazard")
	TObjectPtr<UStaticMeshComponent> InnerFillDisc;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Hazard")
	float Radius = 260.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Hazard")
	float TelegraphDuration = 1.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Hazard")
	float ActiveDuration = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	float DamageAmount = 32.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	bool bDamagesPlayers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	bool bDamagesEnemies = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	bool bApplyChillSlow = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Hazard")
	FLinearColor ZoneColor = FLinearColor(1.0f, 0.35f, 0.08f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hazard")
	FGameplayTag ElementTag;

	/** Played where the zone goes off. Silent when not set. */
	FName BlastSound;
	float BlastVolume = 1.f;
	float BlastPitch = 1.f;

	void ConfigureHazard(
		AActor* InInstigator,
		float InRadius,
		float InTelegraphDuration,
		float InActiveDuration,
		float InDamage,
		bool bInDamagesPlayers,
		bool bInDamagesEnemies,
		FLinearColor InColor,
		FGameplayTag InElementTag,
		bool bInChill = false);

protected:
	// Clients need the visual choice, not the server's damage rules.
	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Hazard")
	bool bFriendlyFrost = false;

	void RefreshZoneVisuals();

	float Elapsed = 0.f;
	float TickDamageTimer = 0.f;
	bool bHasDetonated = false;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> OuterMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> InnerMID;

	void TriggerImpactDamage(float Amount);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastDetonateVfx(FName Sound, float Volume, float Pitch);
};
