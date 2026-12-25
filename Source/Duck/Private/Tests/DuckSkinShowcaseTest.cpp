#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckSkins.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "UnrealClient.h"

// Dresses the live champion in every skin and photographs the selection view, then the player's own view in a run.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckSkinShowcaseTest, "Duck.SkinShowcase",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

struct FSkinShowcaseState
{
	int32 Index = 0;
	bool bInRun = false;
	bool bDressed = false;
	double WaitUntil = 0.0;
	FString Directory;
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckSkinShowcaseStep, FAutomationTestBase*, Test, TSharedRef<FSkinShowcaseState>, State);

bool FDuckSkinShowcaseStep::Update()
{
	UWorld* World = nullptr;
	for (const FWorldContext& Context : GEngine->GetWorldContexts()) if (Context.World() && Context.WorldType == EWorldType::Game) World = Context.World();
	auto* PC = World ? Cast<ADuckPlayerController>(World->GetFirstPlayerController()) : nullptr;
	auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	auto* Registry = UDuckContentRegistry::Get(World);
	if (!PS || !Hero || !Registry) return false;

	const double Now = FPlatformTime::Seconds();
	if (State->WaitUntil == 0.0)
	{
		PC->OpenCharacterSelect();
		State->WaitUntil = Now + 4.0;
	}
	if (Now < State->WaitUntil) return false;

	const auto& Skins = DuckSkins::GetAll();
	while (Skins.IsValidIndex(State->Index) && Skins[State->Index].IsDefault()) ++State->Index;
	if (!Skins.IsValidIndex(State->Index))
	{
		if (State->bInRun) return true;
		PC->EmbarkSandbox();
		Test->TestTrue(TEXT("Sandbox started"), PC->IsSandbox());
		if (PC->bSandboxPanelOpen) PC->ToggleSandboxPanel();
		State->bInRun = true;
		State->Index = 0;
		State->WaitUntil = Now + 3.0;
		return false;
	}

	const FDuckSkinDef& Skin = Skins[State->Index];
	if (!State->bDressed)
	{
		const int32 ClassIndex = Registry->GetAllClasses().IndexOfByPredicate([&](const UDuckCharacterClassData* Class) { return Class->ClassId == Skin.ClassId; });
		PS->SetSkin(Skin.SkinId);
		if (PS->GetSelectedClass() != Registry->GetClassByIndex(ClassIndex))
		{
			if (State->bInRun) PC->ServerSelectClassByIndex(ClassIndex);
			else PC->PreviewMenuClass(ClassIndex);
		}
		State->bDressed = true;
		State->WaitUntil = Now + (State->bInRun ? 0.6 : 1.4);
		return false;
	}

	TInlineComponentArray<UStaticMeshComponent*> Meshes(Hero);
	const UStaticMesh* Body = LoadObject<UStaticMesh>(nullptr, *Skin.GetMeshPath());
	Test->TestTrue(*(Skin.SkinId.ToString() + TEXT(" is worn")), Body && Meshes.ContainsByPredicate([Body](const UStaticMeshComponent* Mesh) { return Mesh->GetStaticMesh() == Body && Mesh->IsVisible(); }));
	Test->TestNotNull(*(Skin.SkinId.ToString() + TEXT(" portrait")), LoadObject<UTexture2D>(nullptr, *Skin.GetPortraitPath()));
	FScreenshotRequest::RequestScreenshot(FPaths::Combine(State->Directory, (State->bInRun ? TEXT("run_") : TEXT("select_")) + Skin.SkinId.ToString() + TEXT(".png")), true, false);
	State->bDressed = false;
	State->WaitUntil = Now + 0.3;
	++State->Index;
	return false;
}

bool FDuckSkinShowcaseTest::RunTest(const FString&)
{
	auto State = MakeShared<FSkinShowcaseState>();
	FString Id;
	FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Id);
	State->Directory = FPaths::Combine(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()), TEXT("DuckQA"), Id);
	ADD_LATENT_AUTOMATION_COMMAND(FDuckSkinShowcaseStep(this, State));
	return true;
}

#endif
