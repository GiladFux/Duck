#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Character/DuckPlayerMovement.h"
#include "DuckHeroEffects.generated.h"

class ADuckPlayerCharacter;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;

/** What everyone sees of a player's special moves and of being invulnerable. Purely cosmetic. */
UCLASS()
class DUCK_API UDuckHeroEffects : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckHeroEffects();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	/** True while the golden bubble shows, for the HUD and tests. */
	bool IsBubbleShown() const { return BubbleAlpha > 0.02f; }

private:
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Cable;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Claw;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Glow;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Bubble;

	EDuckMove LastMove = EDuckMove::None;
	float MoveAge = 0.f;
	float TrailTimer = 0.f;
	float HoverTimer = 0.f;
	float BubbleAlpha = 0.f;

	UStaticMeshComponent* MakePart(const TCHAR* Mesh, const TCHAR* Material, const FLinearColor& Color, float Opacity);
	void SetPart(UStaticMeshComponent* Part, bool bShow);
	void UpdateHook(const ADuckPlayerCharacter& Duck, bool bShow);
	void UpdateGlow(const ADuckPlayerCharacter& Duck, EDuckMove Move);
	void UpdateTrail(const ADuckPlayerCharacter& Duck, EDuckMove Move, float DeltaTime);
	void UpdateBubble(const ADuckPlayerCharacter& Duck, float DeltaTime);
};
