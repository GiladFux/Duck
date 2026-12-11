#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "DuckInteractableInterface.generated.h"

class ADuckPlayerCharacter;

UINTERFACE(MinimalAPI, Blueprintable)
class UDuckInteractableInterface : public UInterface
{
	GENERATED_BODY()
};

class DUCK_API IDuckInteractableInterface
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	bool CanInteract(ADuckPlayerCharacter* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	FText GetInteractPrompt(ADuckPlayerCharacter* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	int32 GetInteractCost() const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Interaction")
	void Interact(ADuckPlayerCharacter* Interactor);
};
