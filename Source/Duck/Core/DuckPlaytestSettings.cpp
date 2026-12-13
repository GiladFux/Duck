#include "Core/DuckPlaytestSettings.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckCharacterClassData.h"
#include "Enemies/DuckEnemyData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Subsystems/SubsystemCollection.h"

#if WITH_EDITOR
// Defined here, not inline: on Linux each module would otherwise get its own copy
bool UDuckPlaytestSettings::bRunActive = false;
#endif

const UDuckPlaytestSettings* UDuckPlaytestSettings::GetActive()
{
#if WITH_EDITOR
	if (GIsEditor && bRunActive) return GetDefault<UDuckPlaytestSettings>();
#endif
	return nullptr;
}

bool UDuckPlaytestSettings::AllowsEnemy(const FText& DisplayName) const
{
	const bool* bAllowed = EnemyTypes.Find(FName(*DisplayName.ToString()));
	return !bAllowed || *bAllowed;
}

#if WITH_EDITOR
void UDuckPlaytestSettings::RefreshContent()
{
	// The panel can reopen with the editor before the content scan has reached these assets
	IAssetRegistry::GetChecked().ScanPathsSynchronous({ TEXT("/Game/Duck/Data") });

	// The catalog normally belongs to a running game, so ask a throwaway one
	UDuckContentRegistry* Registry = NewObject<UDuckContentRegistry>(NewObject<UGameInstance>(GEngine));
	FSubsystemCollection<UGameInstanceSubsystem> Collection;
	Registry->Initialize(Collection);

	TMap<FName, bool> Current;
	for (const UDuckEnemyData* Enemy : Registry->GetAllEnemies())
	{
		if (Enemy) Current.Add(FName(*Enemy->DisplayName.ToString()), AllowsEnemy(Enemy->DisplayName));
	}
	Current.KeySort(FNameLexicalLess());
	EnemyTypes = MoveTemp(Current);

	ClassNames.Reset();
	for (const UDuckCharacterClassData* Class : Registry->GetAllClasses())
	{
		if (Class) ClassNames.Add(Class->DisplayName.ToString());
	}
	if (!ClassNames.IsEmpty() && !ClassNames.Contains(StartingClass.ToString())) StartingClass = FName(*ClassNames[0]);
}

void UDuckPlaytestSettings::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (Event.ChangeType != EPropertyChangeType::Interactive) SaveConfig();
}
#endif
