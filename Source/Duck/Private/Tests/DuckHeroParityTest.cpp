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
#include "GAS/DuckAbilities.h"
#include "GAS/DuckAbilitySystemComponent.h"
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
		double Timeout = FPlatformTime::Seconds() + 180.0;
		bool bVerifiedRosterAbilities = false;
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
	static const TCHAR* DisplayNames[] = {TEXT("IRONBEAK"), TEXT("RICOCHET"), TEXT("SOLARIS"), TEXT("VEX"), TEXT("BRAMBLE")};
	static const TCHAR* Weapons[] = {TEXT("ThundercladBlade"), TEXT("StarforgedCarbine"), TEXT("SolarStaff"), TEXT("VoidfangEdge"), TEXT("GroveHalberd")};
	const int32 Index = State->Index;
	const auto* Expected = Registry->GetClassByIndex(Index);
	if (!Test->TestNotNull(TEXT("Class registered"), Expected)) return true;

	if (!State->bVerifiedRosterAbilities)
	{
		State->bVerifiedRosterAbilities = true;
		TSet<UClass*> UniqueAbilities;
		for (int32 ClassIdx = 0; ClassIdx < UE_ARRAY_COUNT(Classes); ++ClassIdx)
		{
			const UDuckCharacterClassData* Cls = Registry->GetClassByIndex(ClassIdx);
			if (!Test->TestNotNull(FString::Printf(TEXT("Roster class %d exists"), ClassIdx), Cls)) continue;
			Test->TestEqual(FString::Printf(TEXT("Roster class %d ClassId"), ClassIdx), Cls->ClassId, FName(Classes[ClassIdx]));
			Test->TestEqual(FString::Printf(TEXT("Roster class %d DisplayName"), ClassIdx), Cls->DisplayName.ToString(), FString(DisplayNames[ClassIdx]));
			Test->TestNotNull(FString::Printf(TEXT("%s PrimaryAbility"), Classes[ClassIdx]), Cls->PrimaryAbility.Get());
			Test->TestNotNull(FString::Printf(TEXT("%s SecondaryAbility"), Classes[ClassIdx]), Cls->SecondaryAbility.Get());
			Test->TestNotNull(FString::Printf(TEXT("%s UtilityAbility"), Classes[ClassIdx]), Cls->UtilityAbility.Get());
			Test->TestNotNull(FString::Printf(TEXT("%s SpecialAbility"), Classes[ClassIdx]), Cls->SpecialAbility.Get());
			Test->TestNotNull(FString::Printf(TEXT("%s SignatureAbility"), Classes[ClassIdx]), Cls->SignatureAbility.Get());
			if (Cls->UtilityAbility)
			{
				Test->TestTrue(FString::Printf(TEXT("%s Utility inherits UGA_DuckDash"), Classes[ClassIdx]),
					Cls->UtilityAbility->IsChildOf(UGA_DuckDash::StaticClass()));
				Test->TestTrue(FString::Printf(TEXT("%s Utility is bespoke (not base UGA_DuckDash)"), Classes[ClassIdx]),
					Cls->UtilityAbility.Get() != UGA_DuckDash::StaticClass());
			}
			if (Cls->PrimaryAbility)   UniqueAbilities.Add(Cls->PrimaryAbility.Get());
			if (Cls->SecondaryAbility) UniqueAbilities.Add(Cls->SecondaryAbility.Get());
			if (Cls->UtilityAbility)   UniqueAbilities.Add(Cls->UtilityAbility.Get());
			if (Cls->SpecialAbility)   UniqueAbilities.Add(Cls->SpecialAbility.Get());
			if (Cls->SignatureAbility)   UniqueAbilities.Add(Cls->SignatureAbility.Get());
		}
		Test->TestEqual(TEXT("All 5 heroes have 25 distinct ability classes"), UniqueAbilities.Num(), 25);
	}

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
		Test->TestEqual(Label + TEXT(" display name"), Expected->DisplayName.ToString(), FString(DisplayNames[Index]));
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
	case 5:
	case 6:
	case 7:
	case 8:
	{
		UDuckAbilitySystemComponent* ASC = PS->GetDuckASC();
		if (Test->TestNotNull(FString(Classes[Index]) + TEXT(" ASC"), ASC))
		{
			TSubclassOf<UGameplayAbility> TargetAbility = nullptr;
			const TCHAR* SlotName = TEXT("");
			switch (State->Step)
			{
			case 4: TargetAbility = Expected->PrimaryAbility;   SlotName = TEXT("LMB");   break;
			case 5: TargetAbility = Expected->SecondaryAbility; SlotName = TEXT("RMB");   break;
			case 6: TargetAbility = Expected->UtilityAbility;   SlotName = TEXT("SHIFT"); break;
			case 8: TargetAbility = Expected->SignatureAbility; SlotName = TEXT("F"); break;
			case 7: TargetAbility = Expected->SpecialAbility;   SlotName = TEXT("R");     break;
			default: break;
			}
			const bool bActivated = TargetAbility && ASC->TryActivateAbilityByClass(TargetAbility, true);
			Test->TestTrue(FString::Printf(TEXT("%s %s (%s) activated"), Classes[Index], SlotName, *GetNameSafe(TargetAbility.Get())), bActivated);
		}
		State->ReadyAt = World->GetTimeSeconds() + (State->Step == 8 ? 2.3 : (State->Step == 7 ? 1.3 : 0.25));
		break;
	}
	case 9:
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
