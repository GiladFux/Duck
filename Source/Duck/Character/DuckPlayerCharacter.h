#pragma once

#include "CoreMinimal.h"
#include "Character/DuckCharacterBase.h"
#include "DuckPlayerCharacter.generated.h"

class USpringArmComponent;
class UCameraComponent;
class ADuckPlayerState;
class ADuckReviveTotem;

UCLASS()
class DUCK_API ADuckPlayerCharacter : public ADuckCharacterBase
{
	GENERATED_BODY()

public:
	ADuckPlayerCharacter();

	virtual void PossessedBy(AController* NewController) override;
	virtual void OnRep_PlayerState() override;
	virtual void Tick(float DeltaTime) override;
	virtual void Landed(const FHitResult& Hit) override;

	virtual UDuckAbilitySystemComponent* GetDuckASC() const override;
	virtual UDuckAttributeSet* GetDuckAttributeSet() const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FollowCamera;

	UFUNCTION(BlueprintCallable, Category = "Combat")
	FVector GetAimDirectionFromPoint(const FVector& StartPoint, float TraceDist = 8000.f) const;

	UFUNCTION(BlueprintCallable, Category = "Movement")
	void DoDuckJump();

	UFUNCTION(BlueprintCallable, Category = "Interaction")
	AActor* FindFocusedInteractable(FText& OutPrompt, int32& OutCost) const;

	UFUNCTION(BlueprintCallable, Category = "Health")
	void EnterDownedState(AActor* Killer);

	UFUNCTION(BlueprintCallable, Category = "Health")
	void ReviveAtLocation(const FVector& Location);

	UFUNCTION(BlueprintCallable, Category = "Class")
	void RefreshVisualsFromClass();

protected:
	int32 AirJumpsUsed = 0;
	float StaminaRegenTimer = 0.f;
	bool bASCInitialized = false;

	UPROPERTY()
	TWeakObjectPtr<ADuckReviveTotem> ActiveReviveTotem;

	void InitAbilityActorInfoFromPlayerState();
	void HandleOutOfHealth(AActor* InstigatorActor, AActor* Causer, float KillingDamage);
	void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation);
};
