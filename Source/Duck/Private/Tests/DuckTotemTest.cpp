#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"
#include "World/DuckReviveTotem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckTotemTest, "Duck.Totem",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** A party of two: the revive totem of every stage, what it does and when, and that nobody stands up on the way to the boss. */
bool FDuckTotemTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	FString Run;
	FGuid Id;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone ||
		World->GetPackage()->GetName() != TEXT("/Game/Duck/Maps/L_DuckArena") ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* State = World->GetGameState<ADuckGameState>();
	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	if (!Mode || !State || !PC || State->StagePhase != EDuckStagePhase::MainMenu) return false;
	const ADuckWorldBuilder* Land = Mode->GetWorldBuilder();
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);

	auto Step = [this](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto Shot = [&](float Delay, const FString& Name)
	{
		const FString Path = Output / Name + TEXT(".png");
		Step(Delay, [Path]() { FScreenshotRequest::RequestScreenshot(Path, true, false); });
	};
	auto WaitFor = [this](const TCHAR* What, float Timeout, TFunction<bool()> Ready)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Ready = MoveTemp(Ready)]() { return Ready(); },
			[this, What]() { AddError(FString(TEXT("Timed out: ")) + What); return true; }, Timeout));
	};
	auto Peace = [=]()
	{
		Mode->ThreatDirector->SetDirectorPaused(true);
		for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It) if (!It->IsA<ADuckBossCharacter>()) It->Destroy();
	};
	auto GetPole = [=]() -> ADuckTotemPole*
	{
		int32 Count = 0;
		ADuckTotemPole* Pole = nullptr;
		for (TActorIterator<ADuckTotemPole> It(World); It; ++It, ++Count) Pole = *It;
		return Count == 1 ? Pole : nullptr;
	};
	auto GetHero = [](const APlayerController* Of) { return CastChecked<ADuckPlayerCharacter>(Of->GetPawn()); };
	auto GetPrompt = [=]() { return IDuckInteractableInterface::Execute_GetInteractPrompt(GetPole(), GetHero(PC)).ToString(); };
	/** The hero stands before the totem and looks at it. */
	auto Visit = [=](double Away)
	{
		const AActor* Pole = GetPole();
		const FVector Front = Pole->GetActorForwardVector();
		FVector Spot = Pole->GetActorLocation() + Front * Away;
		Spot.Z = Land->SampleGroundZ(FVector2D(Spot), Pole->GetActorLocation().Z) + 100.f;
		GetHero(PC)->SetActorLocationAndRotation(Spot, (-Front).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(FRotator(-4., (-Front).Rotation().Yaw - 13., 0.));	// Beside the hero in the picture
	};

	// --- Alone there is nobody to bring back ---
	Mode->StartSinglePlayerRun(0);
	TestTrue(TEXT("Alone there is no totem"), !TActorIterator<ADuckTotemPole>(World));

	APlayerController* Mate = UGameplayStatics::CreatePlayer(World, -1, true);
	if (!TestTrue(TEXT("A second player with a hero"), Mate && Mate->GetPawn())) return false;
	TestEqual(TEXT("A party of two"), State->PartySize, 2);

	// --- One on every map, made up or drawn by hand, where people can walk ---
	for (const bool bOldMaps : {true, false})
	{
		for (int32 Stage = 1; Stage <= (bOldMaps ? 5 : 10); ++Stage)
		{
			const FString Name = FString::Printf(TEXT("%s stage %d"), bOldMaps ? TEXT("old") : TEXT("new"), Stage);
			Step(0.1f, [=, this]()
			{
				if (Stage == 1) Mode->StartPartyRun(0, nullptr, false, bOldMaps);
				else Mode->StartStage(Stage);
				Peace();
				const ADuckTotemPole* Pole = GetPole();
				if (!TestTrue(Name + TEXT(": exactly one totem"), Pole != nullptr)) return;
				const FVector Place = Pole->GetActorLocation();
				TestFalse(Name + TEXT(": unused"), Pole->IsUsed());
				TestTrue(Name + TEXT(": within reach"), Land->IsReachable(FVector2D(Place)) && Land->IsSafeStandingSpot(Place));
				const double Ground = Land->SampleGroundZ(FVector2D(Place), Place.Z);
				TestTrue(FString::Printf(TEXT("%s: on the ground (%.0f cm off)"), *Name, Place.Z - Ground), FMath::Abs(Place.Z - Ground) < 30.);
				AddInfo(FString::Printf(TEXT("%s: seed %d, %.0f m from the start"), *Name, Land->StageLayoutSeed, FVector::Dist2D(Place, Land->StageSpawnCenter) / 100.));
				Visit(620.);
			});
			if (bOldMaps && Stage > 1) continue;
			if (Stage <= 5) Shot(0.9f, FString::Printf(TEXT("%s-stage%d"), bOldMaps ? TEXT("old") : TEXT("new"), Stage));
		}
	}

	// --- What it does ---
	Step(0.3f, [=, this]()
	{
		Mode->StartStage(1);
		Peace();
		Visit(230.);
	});
	Step(3.5f, [=, this]()
	{
		TestTrue(TEXT("It says what it is for"), GetPrompt().Contains(TEXT("once")));
		IDuckInteractableInterface::Execute_Interact(GetPole(), GetHero(PC));
		TestFalse(TEXT("It is not wasted while everyone stands"), GetPole()->IsUsed());
		GetHero(Mate)->EnterDownedState(nullptr);
		TestTrue(TEXT("The teammate is down"), GetHero(Mate)->IsDead());
		TestTrue(TEXT("It offers to bring them back"), GetPrompt().Contains(TEXT("Bring back")));

		// Not in a battle
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Hunter = World->SpawnActor<ADuckEnemyCharacter>(GetPole()->GetActorLocation() + FVector(2500.f, 0.f, 200.f), FRotator::ZeroRotator, Params);
		Hunter->SpawnDefaultController();
		if (auto* Brain = Cast<ADuckEnemyAIController>(Hunter->GetController())) Brain->Alert();
		IDuckInteractableInterface::Execute_Interact(GetPole(), GetHero(PC));
		TestTrue(TEXT("Nobody stands up in a battle"), GetHero(Mate)->IsDead() && !GetPole()->IsUsed());
		GetPole()->Tick(.3f);
		TestTrue(TEXT("and it says why"), GetPrompt().Contains(TEXT("battle")));
		Hunter->Destroy();
	});
	Shot(0.6f, TEXT("ready"));
	Step(4.f, [=, this]()
	{
		Peace();
		IDuckInteractableInterface::Execute_Interact(GetPole(), GetHero(PC));
		TestFalse(TEXT("The teammate stands again"), GetHero(Mate)->IsDead());
		TestTrue(TEXT("beside the totem"), FVector::Dist(GetHero(Mate)->GetActorLocation(), GetPole()->GetActorLocation()) < 450.);
		TestTrue(TEXT("The totem is spent"), GetPole()->IsUsed());
		int32 Beside = 0;
		for (TActorIterator<ADuckReviveTotem> It(World); It; ++It) Beside += !It->IsA<ADuckTotemPole>() && !It->IsActorBeingDestroyed();
		TestEqual(TEXT("The small totem beside the fallen is gone"), Beside, 0);
	});
	Shot(0.15f, TEXT("used"));
	Shot(1.5f, TEXT("dark"));

	// --- Nobody stands up on the way to the boss ---
	Step(0.2f, [=, this]()
	{
		GetHero(Mate)->EnterDownedState(nullptr);
		IDuckInteractableInterface::Execute_Interact(GetPole(), GetHero(PC));
		TestTrue(TEXT("It works once"), GetHero(Mate)->IsDead());
		Mode->ActivateBossPortal();
	});
	WaitFor(TEXT("the boss arena"), 12.f, [=]() { return State->StagePhase == EDuckStagePhase::BossFight; });
	Step(0.5f, [=, this]()
	{
		TestTrue(TEXT("Who fell on the stage is still down in the arena"), GetHero(Mate)->IsDead() && Mate->GetPlayerState<ADuckPlayerState>()->IsDowned());
		TestTrue(TEXT("The totem stays behind"), !TActorIterator<ADuckTotemPole>(World));
		const TActorIterator<ADuckReviveTotem> Small(World);
		if (!TestTrue(TEXT("Their small totem came along"), !!Small)) return;
		TestTrue(TEXT("into the arena"), FVector::Dist2D(Small->GetActorLocation(), GetHero(PC)->GetActorLocation()) < 2500.);
		GetHero(PC)->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
		IDuckInteractableInterface::Execute_Interact(*Small, GetHero(PC));
		TestTrue(TEXT("No help during the boss fight"), GetHero(Mate)->IsDead());
	});
	Shot(0.4f, TEXT("arena"));
	Step(0.5f, [=]()
	{
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It)
		{
			It->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 0);
			It->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), 0.f);
			It->Destroy();
		}
		Mode->OnBossDefeated(GetHero(PC)->GetActorLocation());
	});
	WaitFor(TEXT("the calm after the boss"), 8.f, [=]()
	{
		const TActorIterator<ADuckReviveTotem> Small(World);
		return State->StagePhase == EDuckStagePhase::StageCleared && Small && !Small->bInBattle;
	});
	Step(0.1f, [=, this]()
	{
		IDuckInteractableInterface::Execute_Interact(*TActorIterator<ADuckReviveTotem>(World), GetHero(PC));
		TestFalse(TEXT("After the boss they can be helped up"), GetHero(Mate)->IsDead());
	});
	Step(0.3f, []() {});
	return true;
}
#endif
