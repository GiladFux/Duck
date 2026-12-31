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

	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** Pitch of the punch that is held ready, 0 without one. For tests. */
	float GetHumPitch() const { return HumPitch; }

	/** True while the duck glows because nothing can hurt it, for tests. */
	bool IsShining() const { return ShineAlpha > 0.02f; }

private:
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Cable;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Claw;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Glow;

	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> GlowPaint;
	/** The hum of a punch held ready. It rises with the speed of the duck. */
	UPROPERTY(Transient)
	TObjectPtr<class UAudioComponent> Hum;
	/** Smoothed strength of the punch, 0 to 1 */
	float PunchPower = 0.f;
	float HumPitch = 0.f;
	bool bPunchFull = false;

	EDuckMove LastMove = EDuckMove::None;
	float MoveAge = 0.f;
	float TrailTimer = 0.f;
	float HoverTimer = 0.f;
	float ShineAlpha = 0.f;

	UStaticMeshComponent* MakePart(const TCHAR* Mesh, const TCHAR* Material, const FLinearColor& Color, float Opacity);
	void SetPart(UStaticMeshComponent* Part, bool bShow);
	void UpdateHook(const ADuckPlayerCharacter& Duck, bool bShow);
	void UpdatePunch(const ADuckPlayerCharacter& Duck, EDuckMove Move, float DeltaTime);
	void UpdateTrail(const ADuckPlayerCharacter& Duck, EDuckMove Move, float DeltaTime);
	void UpdateShine(ADuckPlayerCharacter& Duck, float DeltaTime);
};
