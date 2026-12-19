#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckHeroParityTest, "Duck.HeroParity",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FDuckHeroParityState
	{
		int32 Index = 0;
		int32 Step = 0;
		double ReadyAt = 0.0;
		double Timeout = FPlatformTime::Seconds() + 120.0;
		FString Directory = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DuckQA/hero-parity")));
		FString LastShot;
	};
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckHeroParityCommand, FAutomationTestBase*, Test, TSharedRef<FDuckHeroParityState>, State);

bool FDuckHeroParityCommand::Update()
{
	if (FPlatformTime::Seconds() > State->Timeout)
	{
		Test->AddError(FString::Printf(TEXT("Hero parity timed out at class %d step %d"), State->Index, State->Step));
		return true;
	}

	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetNetMode() == NM_Standalone)
		{
			World = Context.World();
			break;
		}
	}
	if (!World || World->GetTimeSeconds() < State->ReadyAt || FScreenshotRequest::IsScreenshotRequested()) return false;

	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	auto* GS = World->GetGameState<ADuckGameState>();
	auto* Registry = UDuckContentRegistry::Get(World);
	if (!Hero || !PS || !GS || !Registry) return false;

	static const TCHAR* Classes[] = {TEXT("Aegis"), TEXT("Strider"), TEXT("PyreSeer"), TEXT("UmbraBlade"), TEXT("VerdantWarden")};
	static const TCHAR* Weapons[] = {TEXT("ThundercladBlade"), TEXT("StarforgedCarbine"), TEXT("SolarStaff"), TEXT("VoidfangEdge"), TEXT("GroveHalberd")};
	const int32 Index = State->Index;
	const auto* Expected = Registry->GetClassByIndex(Index);
	if (!Test->TestNotNull(TEXT("Class registered"), Expected)) return true;

	if (!State->LastShot.IsEmpty())
	{
		Test->TestTrue(State->LastShot, IFileManager::Get().FileSize(*State->LastShot) > 0);
		State->LastShot.Reset();
	}

	switch (State->Step)
	{
	case 0:
		if (GS->StagePhase != EDuckStagePhase::MainMenu) return false;
		PC->OpenCharacterSelect();
		PC->PreviewMenuClass(Index);
		State->ReadyAt = World->GetTimeSeconds() + 1.5;
		break;
	case 1:
	case 3:
	{
		const bool bMenu = State->Step == 1;
		const FString Label = FString(Classes[Index]) + (bMenu ? TEXT("-select") : TEXT("-play"));
		Test->TestTrue(Label + TEXT(" phase"), bMenu
			? PC->ActiveMenuScreen == EDuckMenuScreen::CharacterSelect
			: PC->ActiveMenuScreen == EDuckMenuScreen::None && GS->StagePhase == EDuckStagePhase::Exploring);
		Test->TestTrue(Label + TEXT(" class"), Expected->ClassId == FName(Classes[Index]) && PS->GetSelectedClass() == Expected);
		Test->TestTrue(Label + TEXT(" scale"), Hero->GetActorScale3D().Equals(FVector(Expected->CharacterScale), 0.001));
		Test->TestTrue(Label + TEXT(" equipped"), Expected->StartingWeapon && PS->GetInventoryComponent()
			&& PS->GetInventoryComponent()->EquippedWeapon == Expected->StartingWeapon);
		TArray<FString> Visible;
		Hero->ForEachComponent<UStaticMeshComponent>(false, [&](UStaticMeshComponent* Part)
		{
			if (Part->IsVisible() && !Part->bHiddenInGame && !Part->bOwnerNoSee && Part->GetStaticMesh())
			{
				Visible.Add(Part->GetStaticMesh()->GetName());
			}
		});
		Test->TestFalse(Label + TEXT(" hidden"), Hero->IsHidden());
		const FString Body = FString(TEXT("SM_DuckHero_")) + Classes[Index];
		Test->TestTrue(Label + TEXT(" visible ") + Body, Visible.Contains(Body));
		Test->TestFalse(Label + TEXT(" generic body hidden"), Visible.Contains(TEXT("SM_DuckHero")));
		for (const TCHAR* Part : {TEXT("SM_DuckHero_FootL"), TEXT("SM_DuckHero_FootR"),
			TEXT("SM_DuckHero_WingL"), TEXT("SM_DuckHero_WingR")})
		{
			Test->TestTrue(Label + TEXT(" visible ") + Part, Visible.Contains(Part));
		}
		const FString Weapon = FString(TEXT("SM_Weapon_")) + Weapons[Index];
		Test->TestTrue(Label + TEXT(" visible ") + Weapon, Visible.Contains(Weapon));
		State->LastShot = FPaths::Combine(State->Directory, Label + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(State->LastShot, true, false);
		State->ReadyAt = World->GetTimeSeconds() + 0.25;
		break;
	}
	case 2:
		PC->EmbarkSelectedClass();
		State->ReadyAt = World->GetTimeSeconds() + 1.25;
		break;
	case 4:
		if (++State->Index == UE_ARRAY_COUNT(Classes)) return true;
		PC->ServerReturnToMainMenu();
		State->ReadyAt = World->GetTimeSeconds() + 0.5;
		State->Step = 0;
		return false;
	}
	++State->Step;
	return false;
}

bool FDuckHeroParityTest::RunTest(const FString& Parameters)
{
	TSharedRef<FDuckHeroParityState> State = MakeShared<FDuckHeroParityState>();
	IFileManager::Get().MakeDirectory(*State->Directory, true);
	ADD_LATENT_AUTOMATION_COMMAND(FDuckHeroParityCommand(this, State));
	return true;
}

#endif
