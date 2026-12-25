#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicData.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckProfileTest, "Duck.Profile",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FDuckProfileState
	{
		int32 Step = 0;
		double ReadyAt = 0.0;
		double Timeout = FPlatformTime::Seconds() + 60.0;
		int32 Unlocks = 0;
		FString Slot = TEXT("DuckProfileTest_") + FGuid::NewGuid().ToString();
	};

	int32 Target(FName Id) { return DuckAchievements::Find(Id)->Target; }

	void TestRules(FAutomationTestBase& Test, UDuckProfileSubsystem& Profile, const UDuckContentRegistry& Registry, FDuckProfileState& State)
	{
		using F = EDuckFeat;
		// Every reward must point both ways, or a skin could never be earned.
		for (const FDuckSkinDef& Skin : DuckSkins::GetAll())
		{
			const FDuckAchievementDef* Def = Skin.IsDefault() ? nullptr : DuckAchievements::Find(Skin.AchievementId);
			Test.TestTrue(Skin.SkinId.ToString() + TEXT(" is earnable"), Skin.IsDefault() || (Def && Def->SkinId == Skin.SkinId && Def->ClassId == Skin.ClassId));
			Test.TestEqual(Skin.SkinId.ToString() + TEXT(" starts locked unless default"), Profile.IsSkinUnlocked(Skin.SkinId), Skin.IsDefault());
		}
		Test.TestFalse(TEXT("Locked skin refused"), Profile.EquipSkin("Aegis_Frostforged"));
		Test.TestFalse(TEXT("Unknown skin refused"), Profile.EquipSkin("Aegis_Nonsense"));
		Test.TestEqual(TEXT("Default worn"), Profile.GetEquippedSkin("Aegis"), FName("Aegis"));

		Profile.Report(F::DefeatCommander, 1, "Strider", 2);
		Profile.Report(F::DefeatCommander, 1, "Aegis", 3);
		Test.TestFalse(TEXT("Wrong champion or chapter"), Profile.IsAchieved("Aegis_Rook"));
		Profile.Report(F::DefeatCommander, 1, "Aegis", 2);
		Profile.Report(F::DefeatCommander, 1, "Aegis", 2);
		Test.TestTrue(TEXT("Rook beaten"), Profile.IsAchieved("Aegis_Rook") && Profile.IsSkinUnlocked("Aegis_Frostforged"));
		Test.TestEqual(TEXT("One unlock event"), State.Unlocks, 1);
		Test.TestTrue(TEXT("Badges"), Profile.IsUnseen("Aegis_Rook") && Profile.IsUnseen("Aegis_Frostforged"));
		Profile.MarkSeen("Aegis_Rook");
		Test.TestFalse(TEXT("Badge cleared"), Profile.IsUnseen("Aegis_Rook"));

		const int32 Crits = Target("Strider_Crits");
		Profile.Report(F::RunCrits, Crits - 1, "Strider");
		Profile.Report(F::RunCrits, 1, "Strider");
		Profile.Report(F::RunCrits, Crits, "Aegis");
		Test.TestTrue(TEXT("Best run kept, just short"), Profile.GetProgress("Strider_Crits") == Crits - 1 && !Profile.IsAchieved("Strider_Crits"));
		Profile.Report(F::RunCrits, Crits + 50, "Strider");
		Test.TestTrue(TEXT("Threshold reached and clamped"), Profile.IsAchieved("Strider_Crits") && Profile.GetProgress("Strider_Crits") == Crits);

		Profile.Discover(Registry.GetSacrifice(EDuckRarity::Common));
		Test.TestEqual(TEXT("Sacrifices are not collected"), Profile.GetProgress("Curious"), 0);
		const auto& Relics = Registry.GetAllRelics();
		const int32 Needed = Target("Curious");
		if (!Test.TestTrue(TEXT("Enough relics"), Relics.Num() > Needed)) return;
		for (int32 I = 0; I < Needed - 1; ++I)
		{
			Profile.Discover(Relics[I]);
			Profile.Discover(Relics[I]);
		}
		Test.TestTrue(TEXT("Duplicates do not count"), Profile.GetProgress("Curious") == Needed - 1 && !Profile.IsAchieved("Curious"));
		Profile.Discover(Relics[Needed - 1]);
		Test.TestTrue(TEXT("Collection feat"), Profile.IsAchieved("Curious") && Profile.IsDiscovered(Relics[0]) && !Profile.IsDiscovered(Relics[Needed]));
	}

	void TestSaving(FAutomationTestBase& Test, UDuckProfileSubsystem& Profile, const UDuckContentRegistry& Registry, const FString& Slot)
	{
		Test.TestTrue(TEXT("Earned skin equips"), Profile.EquipSkin("Aegis_Frostforged"));
		Profile.UseSlot(FString());
		Test.TestFalse(TEXT("Memory profile is empty"), Profile.IsAchieved("Aegis_Rook"));
		Profile.UseSlot(Slot);
		Test.TestTrue(TEXT("Round trip"), Profile.IsAchieved("Aegis_Rook") && Profile.GetEquippedSkin("Aegis") == "Aegis_Frostforged" &&
			Profile.IsDiscovered(Registry.GetAllRelics()[0]) && Profile.IsUnseen("Aegis_Frostforged") && !Profile.IsUnseen("Aegis_Rook"));

		Profile.UseSlot(FString());
		TArray<uint8> File;
		UGameplayStatics::LoadDataFromSlot(File, Slot, 0);
		const TArray<uint8> Good = File;
		File.SetNum(File.Num() / 2);
		UGameplayStatics::SaveDataToSlot(File, Slot, 0);
		Test.AddExpectedMessagePlain(TEXT("is unreadable"), ELogVerbosity::Warning, EAutomationExpectedErrorFlags::Contains, 1);
		Profile.UseSlot(Slot);
		Test.TestTrue(TEXT("Damaged save starts fresh"), !Profile.IsAchieved("Aegis_Rook") && Profile.GetEquippedSkin("Aegis") == "Aegis");
		Profile.UseSlot(FString());
		UGameplayStatics::SaveDataToSlot(Good, Slot, 0);
		Profile.UseSlot(Slot);
	}

	bool Wears(const ADuckPlayerCharacter* Hero, const FDuckSkinDef& Skin)
	{
		const FString Path = FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Skin.GetMeshPath()))
			? Skin.GetMeshPath() : DuckSkins::Find(Skin.ClassId)->GetMeshPath();
		bool bFound = false;
		Hero->ForEachComponent<UStaticMeshComponent>(false, [&](const UStaticMeshComponent* Part)
		{
			bFound |= Part->IsVisible() && Part->GetStaticMesh() && Part->GetStaticMesh()->GetPathName() == Path;
		});
		return bFound;
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckProfileCommand, FAutomationTestBase*, Test, TSharedRef<FDuckProfileState>, State);

bool FDuckProfileCommand::Update()
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetNetMode() == NM_Standalone) World = Context.World();
	}
	auto* Profile = UDuckProfileSubsystem::Get(World);
	auto Finish = [&]
	{
		if (Profile) Profile->UseSlot(FString());
		UGameplayStatics::DeleteGameInSlot(State->Slot, 0);
		return true;
	};
	if (FPlatformTime::Seconds() > State->Timeout)
	{
		Test->AddError(FString::Printf(TEXT("Profile test timed out at step %d"), State->Step));
		return Finish();
	}
	if (!World || World->GetTimeSeconds() < State->ReadyAt) return false;

	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	auto* GS = World->GetGameState<ADuckGameState>();
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* Registry = UDuckContentRegistry::Get(World);
	if (!Hero || !PS || !GS || !Mode || !Registry || !Profile) return false;
	auto SkinWorn = [PS] { return PS->GetSkin() ? PS->GetSkin()->SkinId : FName(); };

	switch (State->Step)
	{
	case 0:
	{
		if (GS->StagePhase != EDuckStagePhase::MainMenu) return false;
		Test->TestFalse(TEXT("Automation starts from an empty in-memory profile"), Profile->HasUnseen());
		Profile->UseSlot(State->Slot);
		Profile->OnAchievementUnlocked.AddWeakLambda(PC, [Counter = State](const FDuckAchievementDef&) { ++Counter->Unlocks; });
		TestRules(*Test, *Profile, *Registry, State.Get());
		TestSaving(*Test, *Profile, *Registry, State->Slot);

		// Solo runs are their own server, so every request below has already been answered.
		PC->OpenCharacterSelect();
		PC->PreviewMenuClass(0);
		Test->TestTrue(TEXT("Equip shows at once"), PC->EquipSkin("Aegis_Frostforged") && SkinWorn() == "Aegis_Frostforged");
		Test->TestTrue(TEXT("Skin mesh or its fallback"), Wears(Hero, *PS->GetSkin()));
		Test->TestFalse(TEXT("Locked skin stays off"), PC->EquipSkin("Aegis_CalderaTitan"));
		PC->ToggleShowAll();
		Test->TestTrue(TEXT("Developer view lends a locked skin"), PC->EquipSkin("Aegis_CalderaTitan") && SkinWorn() == "Aegis_CalderaTitan");
		PC->ToggleShowAll();
		Test->TestEqual(TEXT("Leaving it restores the earned skin"), SkinWorn(), FName("Aegis_Frostforged"));
		Test->TestFalse(TEXT("Nothing stays unlocked"), PC->EquipSkin("Aegis_CalderaTitan"));
		PC->ServerSetSkin("Aegis_Nonsense");
		PC->ServerSetSkin("Strider_HighNoon");
		Test->TestEqual(TEXT("Server ignores unknown skins and other champions"), SkinWorn(), FName("Aegis_Frostforged"));
		PC->PreviewMenuClass(1);
		Test->TestEqual(TEXT("Next champion wears its own pick"), SkinWorn(), FName("Strider_HighNoon"));
		PC->PreviewMenuClass(2);
		Test->TestEqual(TEXT("Unpicked champion wears the default"), SkinWorn(), FName("PyreSeer"));
		Test->TestFalse(TEXT("Menu previews reveal no weapons"), Profile->IsDiscovered(PS->GetInventoryComponent()->EquippedWeapon));

		PC->PreviewMenuClass(0);
		PC->EmbarkSelectedClass();
		Test->TestTrue(TEXT("Run keeps the skin"), GS->StagePhase == EDuckStagePhase::Exploring && SkinWorn() == "Aegis_Frostforged");
		Test->TestTrue(TEXT("Starting weapon discovered"), Profile->IsDiscovered(PS->GetInventoryComponent()->EquippedWeapon));

		// Kills stay with the champion that made them.
		for (int32 I = 0; I < 5; ++I) PS->AddKill(true);
		PC->ServerSelectClassByIndex(4);
		PS->AddKill();
		PC->ServerSelectClassByIndex(3);
		PS->AddKill(true);
		PS->AddKill(true);
		State->ReadyAt = World->GetTimeSeconds() + 1.2;
		break;
	}
	case 1:
		Test->TestEqual(TEXT("Bramble's kills"), Profile->GetProgress("VerdantWarden_Kills"), 1);
		Test->TestEqual(TEXT("Vex's elites"), Profile->GetProgress("UmbraBlade_Elites"), 2);
		Mode->ActivateBossPortal();
		break;
	case 2:
		if (GS->StagePhase != EDuckStagePhase::BossFight) return false;
		Mode->OnBossDefeated(Hero->GetActorLocation());
		Test->TestTrue(TEXT("Commander credited"), Profile->IsAchieved("FirstCommander") && Profile->IsAchieved("UmbraBlade_Flawless"));
		Test->TestFalse(TEXT("Solo is no party"), Profile->IsAchieved("Party"));
		Mode->MarkAssistedRun();
		PS->AddKill(true);
		State->ReadyAt = World->GetTimeSeconds() + 1.2;
		break;
	case 3:
		Test->TestEqual(TEXT("Debug help stops the count"), Profile->GetProgress("UmbraBlade_Elites"), 2);
		return Finish();
	}
	++State->Step;
	return false;
}

bool FDuckProfileTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FDuckProfileCommand(this, MakeShared<FDuckProfileState>()));
	return true;
}

#endif
