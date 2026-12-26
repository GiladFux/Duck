#pragma once

#include "CoreMinimal.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "DuckFoxMirage.generated.h"

class ADuckFoxBoss;
class UDuckFoxBody;

/** One of Sorrel's illusions. Everything that hits foes can hit it. The first hit bursts it, and it is worth nothing. */
UCLASS()
class DUCK_API ADuckFoxMirage : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckFoxMirage();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsBurrowed() const override;
	virtual bool IsIllusion() const override { return true; }

	void Conjure(ADuckFoxBoss& Fox);
	/** Fades away without a burst. */
	void Dispel();
	const ADuckFoxBoss* GetCaster() const { return Caster.Get(); }
	UDuckFoxBody* GetBody() const { return Body; }

protected:
	UPROPERTY(VisibleAnywhere, Category = "Fox")
	TObjectPtr<UDuckFoxBody> Body;

	TWeakObjectPtr<ADuckFoxBoss> Caster;
	bool bSpent = false;

	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override;
};
