#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DuckTypes.h"
#include "DuckStageThemeData.generated.h"

/** Data Asset defining a Stage Theme & Unique Environmental Mechanic */
UCLASS(BlueprintType)
class DUCK_API UDuckStageThemeData : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme")
	FName ThemeId;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme")
	EDuckStageThemeMechanic Mechanic = EDuckStageThemeMechanic::MeteorStorm;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme|Visuals")
	FLinearColor AccentColor = FLinearColor(1.0f, 0.42f, 0.12f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme|Visuals")
	FLinearColor SunTintColor = FLinearColor(1.0f, 0.78f, 0.58f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme|Visuals")
	FLinearColor FogTintColor = FLinearColor(0.32f, 0.16f, 0.10f, 1.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme|Tuning")
	float EventIntervalSeconds = 7.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Theme|Tuning")
	float BaseHazardDamage = 36.f;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override
	{
		return FPrimaryAssetId(TEXT("DuckStageTheme"), ThemeId.IsNone() ? GetFName() : ThemeId);
	}
};
