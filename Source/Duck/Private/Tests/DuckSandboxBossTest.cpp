#include "DuckGiantBout.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlayerController.h"
#include "Items/DuckRelicComponent.h"
#include "World/DuckLootPickup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckSandboxBossTest, "Duck.Sandbox.Boss",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** The sandbox's boss button: the boss of stages 1 and 5 is beaten, fought again and reset, and the sandbox is as it was. */
bool FDuckSandboxBossTest::RunTest(const FString& Parameters)
{
	namespace Bout = DuckGiantBout;
	UWorld* World = Bout::GiantArenaWorld(*this);
	if (!World) return false;
	auto* PC = CastChecked<ADuckPlayerController>(World->GetFirstPlayerController());
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* GS = World->GetGameState<ADuckGameState>();
	auto FindAnyBoss = [World]() -> ADuckBossCharacter*
	{
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) if (!It->IsDead()) return *It;
		return nullptr;
	};
	auto Clean = [=, this](const FString& Where)
	{
		const auto* Hero = Bout::FindHero(World);
		const auto* PS = PC->GetPlayerState<ADuckPlayerState>();
		TestTrue(Where + TEXT("the sandbox goes on"), PC->IsSandbox() && GS->StagePhase == EDuckStagePhase::Exploring && !Mode->IsSandboxBossFight());
		TestFalse(Where + TEXT("no boss bar"), GS->bBossActive);
		TestEqual(Where + TEXT("no boss"), Bout::Count<ADuckBossCharacter>(World), 0);
		TestEqual(Where + TEXT("no marks"), Bout::Count<ADuckFoxMark>(World), 0);
		TestEqual(Where + TEXT("no blocks"), Bout::Blocks(World), 0);
		TestEqual(Where + TEXT("no loot"), Bout::Count<ADuckLootPickup>(World), 0);
		TestEqual(Where + TEXT("no run ended"), GS->LastRun.Serial, 0);
		TestTrue(Where + TEXT("no ending"), GS->EndingServerTime <= 0.f);
		TestEqual(Where + TEXT("relics kept"), PS->GetRelicComponent()->GetTotalRelicCount(), 2);
		TestFalse(Where + TEXT("death protection kept"), PC->bSandboxImmortal);
		TestTrue(Where + TEXT("the hero lives and is back at the start"), Hero && !Hero->IsDead() &&
			FVector::Dist2D(Hero->GetActorLocation(), Mode->GetWorldBuilder()->StageSpawnCenter) < 400.f);
	};

	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
	{
		PC->OpenCharacterSelect();
		PC->EmbarkSandbox();
		if (!TestTrue(TEXT("Sandbox open"), PC->IsSandbox() && PC->bSandboxPanelOpen)) return;
		PC->AdjustSandboxRelic(UDuckContentRegistry::Get(PC)->GetAllRelics()[0], 2);
		PC->AdjustSandboxRelic(UDuckContentRegistry::Get(PC)->GetAllRelics()[1], 1);
		PC->bSandboxImmortal = false;
	}, 3.f));
	for (const int32 Stage : { 1, 5 })
	{
		const FString Where = FString::Printf(TEXT("Stage %d: "), Stage);
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=]()
		{
			if (!PC->bSandboxPanelOpen) PC->ToggleSandboxPanel();
			PC->GoToSandboxStage(Stage);
		}, .5f));
		for (int32 Round = 1; Round <= 2; ++Round)
		{
			ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
			{
				PC->ToggleSandboxPanel();
				PC->FightSandboxBoss();
				TestTrue(Where + TEXT("the button starts the fight"), FindAnyBoss() && !PC->bSandboxPanelOpen && !World->IsPaused() &&
					GS->StagePhase == EDuckStagePhase::BossFight && GS->StageIndex == Stage);
				TestTrue(Where + TEXT("it is this stage's boss"), FindAnyBoss() && FindAnyBoss()->IsA(ADuckBossCharacter::GetStageBossClass(Stage)));
			}, 1.f));
			if (Round == 1)
			{
				// Won. No blow skips a phase, so keep hitting.
				ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]()
				{
					auto* Boss = FindAnyBoss();
					auto* Hero = Bout::FindHero(World);
					if (!Boss || !Hero) return true;
					Bout::Heal(*Hero);
					Hero->GetDuckASC()->ApplyDamageToTarget(Boss, 1.e7f, 0.f, DuckTags::Damage_Physical, 0.f, Hero);
					return false;
				}, [=, this]() { AddError(Where + TEXT("the boss cannot be beaten")); return true; }, 30.f));
				ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
				{
					TestTrue(Where + TEXT("the stage is not cleared"), GS->StagePhase == EDuckStagePhase::BossFight && GS->StageIndex == Stage);
				}, .5f));
				ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=]() { Clean(Where + TEXT("won, ")); }, 4.5f));
				continue;
			}
			// Again, and reset in the middle of an attack.
			ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=]() { PC->ServerRestartRun(); }, 5.f));
			ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=]() { Clean(Where + TEXT("reset, ")); }, .5f));
		}
	}
	// Losing without death protection
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=, this]()
	{
		Mode->ActivateBossPortal();
		auto* Boss = FindAnyBoss();
		auto* Hero = Bout::FindHero(World);
		if (!TestTrue(TEXT("The test key starts it as well"), Boss && Hero)) return;
		Hero->GetDuckASC()->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
		Boss->GetDuckASC()->ApplyDamageToTarget(Hero, 1.e6f, 0.f, DuckTags::Damage_Physical);
		TestTrue(TEXT("The hero falls"), Hero->IsDead() && GS->StagePhase == EDuckStagePhase::TeamWipe);
		PC->ServerRestartRun();
		Clean(TEXT("Lost, "));
		Mode->ActivateBossPortal();
		PC->ServerReturnToMainMenu();
		TestEqual(TEXT("The main menu has no boss"), Bout::Count<ADuckBossCharacter>(World), 0);
		PC->EmbarkSelectedClass();
		TestTrue(TEXT("A run afterwards is a normal one"), !PC->IsSandbox() && !Mode->IsSandboxBossFight() && GS->StageIndex == 1 && GS->StagePhase == EDuckStagePhase::Exploring);
	}, 1.f));
	return true;
}

#endif
