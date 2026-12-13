#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "DuckProjectile.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UNiagaraComponent;
class UMaterialInstanceDynamic;

UCLASS()
class DUCK_API ADuckProjectile : public AActor
{
	GENERATED_BODY()

public:
	ADuckProjectile();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<USphereComponent> CollisionComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> MeshComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> MovementComp;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UNiagaraComponent> TrailVfxComp;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float FlatDamage = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float AttackPowerScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float ProcCoefficient = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	FGameplayTag ElementTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	int32 RemainingPierces = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float ExplosionRadius = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_Team, Category = "Projectile")
	bool bFriendlyToPlayers = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ProjectileColor, Category = "Projectile")
	FLinearColor ProjectileColor = FLinearColor(0.2f, 0.85f, 1.f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Projectile")
	float HomingTurnRate = 0.f;

	UPROPERTY()
	TWeakObjectPtr<AActor> HomingTarget;

	void ConfigureProjectile(
		AActor* InInstigator,
		float InFlatDamage,
		float InAttackPowerScale,
		float InSpeed,
		FLinearColor InColor,
		bool bInFriendlyToPlayers,
		FGameplayTag InElementTag,
		float InProcCoeff = 1.0f,
		int32 InPierce = 0,
		float InExplosionRadius = 0.f,
		AActor* InHomingTarget = nullptr);

protected:
	/** Enemy bolts are hit-tested along this path against the visible duck. */
	FVector LastTestedLocation = FVector::ZeroVector;
	void TestHitAgainstPlayers(float NoseLength);

	UFUNCTION()
	void OnRep_Team();

	TSet<TWeakObjectPtr<AActor>> AlreadyHitActors;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CoreMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> FinMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> WakeMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> HaloMaterial;

	UFUNCTION()
	void OnRep_ProjectileColor();

	UFUNCTION()
	void OnSphereOverlap(
		UPrimitiveComponent* OverlappedComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void OnSphereHit(
		UPrimitiveComponent* HitComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSpawnImpactVfx(FVector ImpactLocation, float Radius, bool bBurst);

	void HandleImpact(AActor* HitActor, const FHitResult& HitResult);
	void CreateSpellVisuals();
	void ApplyColorToMesh();
};
