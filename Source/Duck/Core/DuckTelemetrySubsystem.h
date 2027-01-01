#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "DuckTelemetrySubsystem.generated.h"

/**
 * Lightweight playtest telemetry recorder for automated balance & QA analysis.
 * Writes CSV rows to Saved/Telemetry/DuckCombatTelemetry.csv.
 */
UCLASS()
class DUCK_API UDuckTelemetrySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	static UDuckTelemetrySubsystem* Get(const UObject* WorldContextObject);

	UFUNCTION(BlueprintCallable, Category = "Duck|Telemetry")
	void RecordCombatEvent(
		const FString& EventType,
		const FString& ActorName,
		float Amount,
		bool bIsCrit = false,
		bool bIsHeal = false);

	UFUNCTION(BlueprintCallable, Category = "Duck|Telemetry")
	void FlushToCsv();

protected:
	TArray<FString> PendingRows;
	double SessionStartSeconds = 0.0;
	bool bStartedFile = false;
};
