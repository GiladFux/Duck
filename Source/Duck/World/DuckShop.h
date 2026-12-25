#pragma once

#include "CoreMinimal.h"
#include "DuckTypes.h"
#include "GameFramework/Actor.h"
#include "World/DuckInteractableInterface.h"
#include "DuckShop.generated.h"

class ADuckPlayerState;
class ADuckShop;
class USphereComponent;
class UDuckRelicData;
class UMaterialBillboardComponent;

/**
 * One relic on a shop counter. The carts in the stages charge gold and sell only one of their relics.
 * The stalls in Duck Haven charge Duck Power and every player can buy each relic once.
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

	/** Server only */
	TWeakObjectPtr<ADuckShop> Shop;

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

/** Merchant with up to three relics of one rarity: a cart in the stages, a stall in Duck Haven. +X faces the customers. */
UCLASS()
class DUCK_API ADuckShop : public AActor
{
	GENERATED_BODY()

public:
	ADuckShop();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static constexpr int32 Slots = 3;

	/** Server only. FirstIndex numbers the relics of a Haven visit. */
	static ADuckShop* Open(UWorld* World, const FTransform& Pose, EDuckRarity Rarity, TConstArrayView<UDuckRelicData*> Relics,
		bool bDuckPower = false, int32 FirstIndex = 0);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<UStaticMeshComponent> Stall;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Shop")
	TObjectPtr<UStaticMeshComponent> Merchant;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Shop")
	EDuckRarity Rarity = EDuckRarity::Common;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Shop")
	bool bDuckPower = false;

	/** Server only. A cart packs up after one sale. */
	void SellOut();

	const TArray<TObjectPtr<ADuckShopOffer>>& GetOffers() const { return Offers; }

protected:
	UPROPERTY(Transient)
	TArray<TObjectPtr<ADuckShopOffer>> Offers;
};
