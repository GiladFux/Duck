#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Items/DuckRelicData.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "Stage/DuckHighlandPaths.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "World/DuckRiskShrine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckHighlandsTest, "Duck.Highlands.Opening",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckHighlandsTest::RunTest(const FString& Parameters)
{
	using namespace DuckStageLandmarks;

	// Layout regeneration destroys run loot. Only operate in a dedicated game process.
	FString Run;
	FGuid Id;
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone ||
		World->GetPackage()->GetName() != TEXT("/Game/Duck/Maps/L_DuckArena") ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) ||
		!FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Run Tools/qa/highlands.py in a fresh standalone Duck game."));
		return false;
	}

	ADuckGameMode* Mode = World->GetAuthGameMode<ADuckGameMode>();
	ADuckGameState* State = World->GetGameState<ADuckGameState>();
	ADuckWorldBuilder* Builder = nullptr;
	for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It)
	{
		if (Mode && Mode->GetWorldBuilder() == *It) Builder = *It;
	}
	if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Game state"), State) ||
		!TestNotNull(TEXT("World builder"), Builder) ||
		!TestTrue(TEXT("Fresh menu"), State->StagePhase == EDuckStagePhase::MainMenu))
	{
		return false;
	}

	// Cross-check the actual component (including its fallback path) with the staged GLB.
	const UStaticMesh* Mesh = Builder->WatchtowersISM ? Builder->WatchtowersISM->GetStaticMesh() : nullptr;
	if (!TestNotNull(TEXT("Watchtower mesh"), Mesh)) return false;
	TestEqual(TEXT("Belfry package"), Mesh->GetPackage()->GetName(), FString(TEXT("/Game/Duck/Meshes/SM_Belfry")));
	TestTrue(TEXT("Belfry complex collision"), Mesh->GetBodySetup() &&
		Mesh->GetBodySetup()->CollisionTraceFlag == CTF_UseComplexAsSimple);
	const FVector Size = Mesh->GetBounds().BoxExtent * 2.;
	AddInfo(FString::Printf(TEXT("BelfryCm %.4f %.4f %.4f"), Size.X, Size.Y, Size.Z));
	for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
	{
		const FString Key = Slot.ImportedMaterialSlotName.ToString();
		AddInfo(TEXT("BelfrySlot ") + Key);
		TestEqual(*Key, Slot.MaterialInterface ? Slot.MaterialInterface->GetPackage()->GetName() : FString(),
			TEXT("/Game/Duck/Materials/Highlands/MI_") + Key.RightChop(2));
	}

	// Stage 2 admits every journey. Stage 1 must fold the last four slots back
	// to the first four. Finish on seed 32 so Embark reuses that menu world.
	if (!TestEqual(TEXT("Journey count"), int32(UE_ARRAY_COUNT(Journeys)), 16) ||
		!TestEqual(TEXT("Opening count"), OpeningCount, 4)) return false;
	for (int32 Step = 0; Step < 20; ++Step)
	{
		const int32 Stage = Step < 16 ? 2 : 1;
		const int32 Slot = Step < 16 ? Step : 19 - Step;
		const int32 Seed = (Stage == 2 ? 16 : 44) + Slot;
		const FJourney Journey = Journeys[Slot];
		const FString Label = FString::Printf(TEXT("Stage %d seed %d"), Stage, Seed);
		if (!TestTrue(*(Label + TEXT(" valid endpoints")), Journey.Start >= 0 && Journey.Start < NumClearings &&
			Journey.Rift >= 0 && Journey.Rift < NumClearings && Journey.Start != Journey.Rift)) return false;
		int32 Node = Journey.Start;
		for (const FRoad* Road : RouteToRift(Journey.Start, Journey.Rift))
		{
			if (!TestTrue(*(Label + TEXT(" continuous route")), Node == Road->A || Node == Road->B)) return false;
			Node = Node == Road->A ? Road->B : Road->A;
		}
		if (!TestEqual(*(Label + TEXT(" reaches rift")), Node, Journey.Rift)) return false;
		Builder->GenerateStageLayout(Stage, Seed);
		ADuckBossPortal* Portal = Builder->StageBossPortal;
		if (!TestNotNull(*(Label + TEXT(" rift")), Portal)) return false;
		TestEqual(*(Label + TEXT(" encoded seed")), Builder->StageLayoutSeed, (Stage == 2 ? 16 : 32) + Slot);
		TestTrue(*(Label + TEXT(" active boss rift")), Portal->bPortalActive && Portal->PortalMode == EDuckPortalMode::EnterBossArena);
		auto CheckGround = [&](const TCHAR* Kind, int32 Index, FVector Location, double Height)
		{
			const FVector2D XY = Clearings[Index];
			const float Z = Builder->SampleGroundZ(XY, -1000.f);
			TestTrue(*(Label + Kind), Z >= ADuckWorldBuilder::MinLandZ && Location.Equals(FVector(XY, Z + Height), 1.));
		};
		CheckGround(TEXT(" spawn"), Journey.Start, Builder->StageSpawnCenter, 115.);
		CheckGround(TEXT(" portal"), Journey.Rift, Portal->GetActorLocation(), 0.);

		int32 Chests = 0, Vaults = 0, Shrines = 0;
		for (TActorIterator<ADuckLootChest> It(World); It; ++It)
		{
			++Chests;
			if (It->bGuaranteedRareOrBetter) ++Vaults;
		}
		for (TActorIterator<ADuckRiskShrine> It(World); It; ++It) ++Shrines;
		AddInfo(FString::Printf(TEXT("%s encoded %d route %d->%d chests %d vaults %d shrines %d"),
			*Label, Builder->StageLayoutSeed, Journey.Start, Journey.Rift, Chests, Vaults, Shrines));
		TestTrue(*(Label + TEXT(" chests")), Chests >= 16 && Chests <= 20);
		TestEqual(*(Label + TEXT(" vaults")), Vaults, 4);
		TestTrue(*(Label + TEXT(" shrines")), Shrines >= 5 && Shrines <= 6);
	}

	Mode->StartSinglePlayerRun(0);
	const APlayerController* Controller = World->GetFirstPlayerController();
	const ADuckPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(World);
	TestTrue(TEXT("Embark selected class zero"), Registry && PlayerState && PlayerState->GetSelectedClass() &&
		PlayerState->GetSelectedClass() == Registry->GetClassByIndex(0));
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	TWeakObjectPtr<ADuckGameState> Stage(State);
	TWeakObjectPtr<ADuckWorldBuilder> Layout(Builder);
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Stage]()
	{
		return Stage.IsValid() && Stage->GetServerWorldTimeSeconds() > Stage->BannerExpireServerTime + 0.1;
	}, [this]()
	{
		AddError(TEXT("Stage banner did not expire"));
		return true;
	}, 15.f));

	auto QueueCapture = [this, Stage, Layout, Output](FString Name)
	{
		const FString Shot = Output / (Name + TEXT(".png"));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, Name, Shot, Stage, Layout]()
		{
			UWorld* Game = Stage.IsValid() ? Stage->GetWorld() : nullptr;
			APlayerController* Player = Game ? Game->GetFirstPlayerController() : nullptr;
			if (!Player || !Player->GetPawn() || !Player->PlayerCameraManager || !Layout.IsValid())
			{
				AddError(TEXT("Missing player, camera or stage after Embark"));
				return;
			}
			TestTrue(TEXT("Exploration"), Stage->StagePhase == EDuckStagePhase::Exploring && Stage->StageIndex == 1);
			TestTrue(TEXT("Gameplay camera"), Player->GetViewTarget() == Player->GetPawn());
			TestEqual(TEXT("Embark retained menu layout"), Layout->StageLayoutSeed, 32);
			if (Name == TEXT("opening"))
			{
				TestTrue(TEXT("Player at spawn"), FVector::Dist2D(Player->GetPawn()->GetActorLocation(), Layout->StageSpawnCenter) < 100.);
				for (TActorIterator<ADuckLootPickup> It(Game); It; ++It)
				{
					if (It->RelicData) AddInfo(TEXT("Pickup ") + It->RelicData->DisplayName.ToString());
				}
			}
			const APlayerCameraManager* Camera = Player->PlayerCameraManager;
			AddInfo(FString::Printf(TEXT("%s seed %d class 0 camera %s rotation %s FOV %.2f theme %s"),
				*Name, Layout->StageLayoutSeed, *Camera->GetCameraLocation().ToString(),
				*Camera->GetCameraRotation().ToString(), Camera->GetFOVAngle(), *Stage->ActiveThemeName));
			FScreenshotRequest::RequestScreenshot(Shot, false, false);
		}, 0.6f));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Shot]()
		{
			return IFileManager::Get().FileSize(*Shot) > 0;
		}, [this, Shot]()
		{
			AddError(TEXT("Missing gameplay screenshot ") + Shot);
			return true;
		}, 10.f));
	};
	QueueCapture(TEXT("opening"));

	// Reposition only after the spawn assertion and capture. Keep the pawn's regular camera.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Layout]()
	{
		APlayerController* PC = Layout.IsValid() ? Layout->GetWorld()->GetFirstPlayerController() : nullptr;
		FTransform Tower;
		if (!PC || !PC->GetPawn() || !Layout->WatchtowersISM ||
			!Layout->WatchtowersISM->GetInstanceTransform(0, Tower, true))
		{
			AddError(TEXT("Missing player or live Belfry instance"));
			return true;
		}
		FVector Spot = Tower.GetLocation() + Tower.GetRotation().GetForwardVector() * 2000.;
		Spot.Z = Layout->SampleGroundZ(FVector2D(Spot), -1000.f) + 115.;
		if (!TestTrue(TEXT("Belfry viewpoint on land"), Spot.Z >= ADuckWorldBuilder::MinLandZ + 115.)) return true;
		const FVector Target = Tower.TransformPosition(FVector(0., 0., 650.));
		const FRotator Aim = (Target - Spot).Rotation();
		TestTrue(TEXT("Move to Belfry"), PC->GetPawn()->SetActorLocationAndRotation(Spot,
			FRotator(0., Aim.Yaw, 0.), false, nullptr, ETeleportType::TeleportPhysics));
		PC->SetControlRotation(Aim);
		return true;
	}));
	QueueCapture(TEXT("belfry"));
	return true;
}

#endif
