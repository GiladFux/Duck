#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "DuckTypes.h"
#include "DuckHUD.generated.h"

struct FDuckActiveDamageNumber
{
	FDuckDamageFeedback Data;
	float RemainingTime = 0.85f;
	FVector Velocity = FVector(0.f, 0.f, 75.f);
};

UCLASS()
class DUCK_API ADuckHUD : public AHUD
{
	GENERATED_BODY()

public:
	ADuckHUD();

	virtual void DrawHUD() override;

	UFUNCTION(BlueprintCallable, Category = "HUD")
	void AddDamageFeedback(const FDuckDamageFeedback& Feedback);

protected:
	TArray<FDuckActiveDamageNumber> ActiveDamageNumbers;
	float HitmarkerTimer = 0.f;
	bool bHitmarkerCrit = false;

	void DrawPanel(float X, float Y, float W, float H, FLinearColor FillColor, FLinearColor BorderColor);
	void DrawProgressBar(float X, float Y, float W, float H, float Pct, FLinearColor FillColor, FLinearColor BgColor, const FString& Label);
	void DrawCrosshair();
	void DrawTopRightStageInfo();
	void DrawBottomLeftVitals();
	void DrawBottomCenterAbilities();
	void DrawBottomRightRelics();
	void DrawBossBarAndBanner();
	void DrawInteractPrompt();
	void DrawWorldSpaceHealthBars();
	void DrawFloatingDamageNumbers(float DeltaTime);
	void DrawOverlays();
};
