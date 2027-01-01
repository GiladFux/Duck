#include "Core/DuckTelemetrySubsystem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void UDuckTelemetrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	SessionStartSeconds = FPlatformTime::Seconds();
	bStartedFile = false;
	PendingRows.Reset();
	PendingRows.Add(TEXT("ElapsedSec,EventType,ActorName,Amount,IsCrit,IsHeal"));
}

void UDuckTelemetrySubsystem::Deinitialize()
{
	FlushToCsv();
	Super::Deinitialize();
}

UDuckTelemetrySubsystem* UDuckTelemetrySubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}
	if (const UWorld* World = WorldContextObject->GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UDuckTelemetrySubsystem>();
		}
	}
	return nullptr;
}

void UDuckTelemetrySubsystem::RecordCombatEvent(
	const FString& EventType,
	const FString& ActorName,
	float Amount,
	bool bIsCrit,
	bool bIsHeal)
{
	const double Elapsed = FPlatformTime::Seconds() - SessionStartSeconds;
	const FString SafeActor = ActorName.Replace(TEXT(","), TEXT("_"));
	const FString SafeType = EventType.Replace(TEXT(","), TEXT("_"));

	PendingRows.Add(FString::Printf(
		TEXT("%.3f,%s,%s,%.2f,%d,%d"),
		Elapsed,
		*SafeType,
		*SafeActor,
		Amount,
		bIsCrit ? 1 : 0,
		bIsHeal ? 1 : 0));

	if (PendingRows.Num() >= 128)
	{
		FlushToCsv();
	}
}

void UDuckTelemetrySubsystem::FlushToCsv()
{
	if (PendingRows.Num() <= (bStartedFile ? 0 : 1))
	{
		return;
	}

	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Telemetry"));
	IFileManager::Get().MakeDirectory(*Dir, true);

	const FString CsvPath = FPaths::Combine(Dir, TEXT("DuckCombatTelemetry.csv"));
	const FString Content = FString::Join(PendingRows, TEXT("\n")) + TEXT("\n");
	FFileHelper::SaveStringToFile(
		Content,
		*CsvPath,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
		&IFileManager::Get(),
		bStartedFile ? FILEWRITE_Append : FILEWRITE_None);
	// Only new rows go out next time. A long run must not rewrite everything on every hit.
	bStartedFile = true;
	PendingRows.Reset();
}
