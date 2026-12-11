#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "Combat/DuckVfxBurst.h"
#include "DuckCharacterBase.generated.h"

class UDuckAbilitySystemComponent;
class UDuckAttributeSet;
class UDuckCombatJuiceComponent;

UCLASS(Abstract)
class DUCK_API ADuckCharacterBase : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	ADuckCharacterBase();

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;
	virtual UDuckAbilitySystemComponent* GetDuckASC() const { return nullptr; }
	virtual UDuckAttributeSet* GetDuckAttributeSet() const { return nullptr; }

	virtual void Tick(float DeltaTime) override;

	UFUNCTION(BlueprintCallable, Category = "Duck|Character")
	virtual bool IsDead() const;

	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	void SetStylizedColors(FLinearColor PrimaryColor, FLinearColor AccentColor);

	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	void PlayHitFlash(FLinearColor FlashColor = FLinearColor(1.f, 0.25f, 0.2f, 1.f));

	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	void PlayAttackPulse(FLinearColor PulseColor);

	/**
	 * Attempts to swap the primitive placeholder meshes for an imported stylized Blender mesh
	 * (e.g. /Game/Duck/Meshes/SM_DuckHero.SM_DuckHero). Safe no-op if asset is not imported yet.
	 */
	UFUNCTION(BlueprintCallable, Category = "Duck|Visuals")
	bool TryApplyCustomMesh(const FString& MeshAssetPath, float UniformScale = 1.0f);

	UFUNCTION(BlueprintCallable, Category = "Duck|Juice")
	UDuckCombatJuiceComponent* GetCombatJuice() const { return CombatJuice; }

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnVfx(FVector Location, FLinearColor Color, float StartRadius, float EndRadius, float Duration, EDuckVfxShape Shape);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnSlashArc(FVector Location, FRotator Orientation, FLinearColor Color, float Radius, float Duration, bool bReverseSweep);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnNiagara(FVector Location, FRotator Rotation, FName SystemAssetPath, float Scale = 1.0f);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnBeam(FVector Start, FVector End, FLinearColor Color, float Thickness, float Duration);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastDamageNumber(FVector WorldLoc, float Damage, bool bIsCrit, bool bIsHeal);

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<USceneComponent> StylizedRigRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> HeadMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> VisorMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> WeaponMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Visuals")
	TObjectPtr<UStaticMeshComponent> CustomStylizedMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Juice")
	TObjectPtr<UDuckCombatJuiceComponent> CombatJuice;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> BodyMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> AccentMID;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> CustomMeshMIDs;

	FLinearColor StoredPrimaryColor = FLinearColor(0.2f, 0.72f, 1.f, 1.f);
	FLinearColor StoredAccentColor = FLinearColor(1.f, 0.8f, 0.2f, 1.f);
	float HitFlashTimer = 0.f;
	static constexpr float HitFlashDuration = 0.12f;
	float AttackPulseTimer = 0.f;
	float WalkBobPhase = 0.f;

	void BuildStylizedMaterials();
	void BindMoveSpeedAttribute(UDuckAbilitySystemComponent* ASC);
};
