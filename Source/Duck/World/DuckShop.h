#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckShop.generated.h"

class ADuckPlayerState;
class USphereComponent;
class UDuckRelicData;
class UMaterialBillboardComponent;

/**
 * One relic on a shop counter. Stage shops charge gold and sell each relic to the first buyer.
 * Haven shops charge Duck Power and every player can buy each relic once.
 */
UCLASS()
class DUCK_API ADuckShopOffer : public AActor, public IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	ADuckShopOffer();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<USphereComponent> InteractSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<UStaticMeshComponent> Model;

	// Set by the shop before FinishSpawning.
	UPROPERTY(ReplicatedUsing = OnRep_Relic, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<UDuckRelicData> Relic;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Shop")
	bool bDuckPower = false;

	UPROPERTY(Replicated)
	int32 OfferIndex = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Shop")
	int32 Price = 0;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Shop")
	bool bSold = false;

	/** Sold out for this player */
	bool IsSoldTo(const ADuckPlayerState* Player) const;
	FString GetPriceLabel() const;

	virtual bool CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual FText GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const override;
	virtual int32 GetInteractCost_Implementation() const override { return Price; }
	virtual void Interact_Implementation(ADuckPlayerCharacter* Interactor) override;

protected:
	UPROPERTY(Transient)
	TObjectPtr<UMaterialBillboardComponent> Aura;

	float PriceTimer = 0.f;
	double LastRefusal = -10.;

	UFUNCTION()
	void OnRep_Relic();
	void RefreshPrice();
};

/** Merchant stall with three relics on the counter. +X faces the customers. */
UCLASS()
class DUCK_API ADuckShop : public AActor
{
	GENERATED_BODY()

public:
	ADuckShop();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	static constexpr int32 Slots = 3;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<UStaticMeshComponent> Stall;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<UStaticMeshComponent> Merchant;

	/** Server only. Puts up to three relics on the counter. */
	void Stock(TConstArrayView<UDuckRelicData*> Relics, bool bDuckPower = false, int32 FirstIndex = 0);

	const TArray<TObjectPtr<ADuckShopOffer>>& GetOffers() const { return Offers; }

protected:
	UPROPERTY(Transient)
	TArray<TObjectPtr<ADuckShopOffer>> Offers;
};
