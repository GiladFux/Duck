#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "DuckTypes.h"
#include "DuckHUD.generated.h"

class UTexture2D;
class UFont;
class UDuckRelicData;
class UDuckItemData;
class UDuckCharacterClassData;
class UDuckGameplayAbility;
class UDuckAttributeSet;
class UDuckInventoryComponent;
class UDuckRelicComponent;
class ADuckPlayerState;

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

	UPROPERTY()
	TMap<FString, TObjectPtr<UTexture2D>> CachedTextures;

	// --- Stylized Drawing Helpers ---
	UTexture2D* LoadCachedTexture(const FString& AssetPath);
	UTexture2D* GetIconForRelic(const UDuckRelicData* Relic);
	UTexture2D* GetIconForItem(const UDuckItemData* Item);
	UTexture2D* GetIconForAbility(const UDuckGameplayAbility* AbilityCDO);
	void DrawRelicIconOrEmblem(const UDuckRelicData* Relic, float X, float Y, float Size);
	void DrawItemEmblem(const UDuckItemData* Item, float X, float Y, float Size);
	void DrawAbilityIconTile(const UDuckGameplayAbility* AbilityCDO, float X, float Y, float Size, FLinearColor AccentColor, float CooldownFrac = 0.f);

	void DrawShadowedText(
		const FString& Text,
		FLinearColor Color,
		float X,
		float Y,
		UFont* Font,
		float Scale = 1.0f,
		float ShadowOffset = 1.5f);

	void DrawCenteredText(
		const FString& Text,
		FLinearColor Color,
		float CenterX,
		float Y,
		UFont* Font,
		float Scale = 1.0f);

	void DrawRightAlignedText(
		const FString& Text,
		FLinearColor Color,
		float RightX,
		float Y,
		UFont* Font,
		float Scale = 1.0f);

	void DrawPanel(float X, float Y, float W, float H, FLinearColor FillColor, FLinearColor BorderColor);

	void DrawStylizedCard(
		float X,
		float Y,
		float W,
		float H,
		FLinearColor FillColor,
		FLinearColor AccentColor,
		float HeaderBarH = 3.f,
		bool bCornerTicks = true);

	void DrawPillBadge(
		float X,
		float Y,
		float W,
		float H,
		const FString& Label,
		FLinearColor BgColor,
		FLinearColor BorderColor,
		FLinearColor TextColor,
		float TextScale = 0.86f);

	void DrawProgressBar(
		float X,
		float Y,
		float W,
		float H,
		float Pct,
		FLinearColor FillColor,
		FLinearColor BgColor,
		const FString& Label,
		const FString& RightLabel = TEXT(""),
		int32 Segments = 0);

	// --- Main HUD Sections ---
	void DrawCrosshair();
	void DrawTopRightStageInfo();
	void DrawBottomLeftVitals();
	void DrawBottomCenterAbilities();
	void DrawBottomRightRelics();
	void DrawBossBarAndBanner();
	void DrawInteractPrompt();
	void DrawWorldSpaceHealthBars();
	void DrawFloatingDamageNumbers(float DeltaTime);

	// --- Full-Screen Overlays ---
	void DrawOverlays();
	void DrawInventoryDashboard(ADuckPlayerState* PS);
	void DrawClassSelectionModal(ADuckPlayerState* PS);
};
