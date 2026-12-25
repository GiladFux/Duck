#pragma once

#include "CoreMinimal.h"
#include "GAS/DuckGameplayAbility.h"
#include "DuckSignatures.generated.h"

class ADuckEnemyCharacter;
class ADuckPlayerCharacter;

UCLASS(Abstract)
class DUCK_API UGA_DuckSignature : public UDuckGameplayAbility
{
	GENERATED_BODY()
public:
	UGA_DuckSignature();
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
		FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
protected:
	virtual bool Pulse(ADuckPlayerCharacter* Hero, int32 Step) PURE_VIRTUAL(UGA_DuckSignature::Pulse,return false;);
	FVector Aim, Center;
	TWeakObjectPtr<ADuckEnemyCharacter> Mark;
	ADuckEnemyCharacter* Acquire(ADuckPlayerCharacter* Hero, float Range, float MinDot) const;
private:
	void Advance();
	int32 Frame = 0;
	FTimerHandle Timer;
};

UCLASS()
class DUCK_API UGA_DuckBulwark : public UGA_DuckSignature
{
	GENERATED_BODY()
public:
	UGA_DuckBulwark();
	virtual bool Pulse(ADuckPlayerCharacter* Hero, int32 Step) override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

UCLASS()
class DUCK_API UGA_DuckCrossfire : public UGA_DuckSignature
{
	GENERATED_BODY()
public:
	UGA_DuckCrossfire();
	virtual bool Pulse(ADuckPlayerCharacter* Hero, int32 Step) override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

UCLASS()
class DUCK_API UGA_DuckBinaryStars : public UGA_DuckSignature
{
	GENERATED_BODY()
public:
	UGA_DuckBinaryStars();
	virtual bool Pulse(ADuckPlayerCharacter* Hero, int32 Step) override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

UCLASS()
class DUCK_API UGA_DuckDeathMark : public UGA_DuckSignature
{
	GENERATED_BODY()
public:
	UGA_DuckDeathMark();
	virtual bool Pulse(ADuckPlayerCharacter* Hero, int32 Step) override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};

UCLASS()
class DUCK_API UGA_DuckBriarPatch : public UGA_DuckSignature
{
	GENERATED_BODY()
public:
	UGA_DuckBriarPatch();
	virtual bool Pulse(ADuckPlayerCharacter* Hero, int32 Step) override;
	virtual TArray<FDuckDamagePart> GetDamageParts(float DurationScale) const override;
};
