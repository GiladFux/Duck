#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/PlayerCameraManager.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "GAS/DuckGameplayTags.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckPatrolTest, "Duck.Highlands.Patrol",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace DuckPatrolQA
{
	void Forward(APlayerController& PC, EInputEvent Event)
	{
		PC.InputKey(FInputKeyEventArgs(PC.GetWorld()->GetGameViewport()->Viewport,
			FInputDeviceId::CreateFromInternalId(0), EKeys::W, Event, FPlatformTime::Cycles64()));
	}

	bool Visible(const APlayerController& PC, const FVector& Center)
	{
		FVector2D Pixel;
		int32 Width, Height;
		PC.GetViewportSize(Width, Height);
		return PC.ProjectWorldLocationToScreen(Center, Pixel) && Pixel.X >= 0 && Pixel.Y >= 0 &&
			Pixel.X < Width && Pixel.Y < Height &&
			!PC.GetWorld()->LineTraceTestByObjectType(PC.PlayerCameraManager->GetCameraLocation(),
				Center, FCollisionObjectQueryParams(ECC_WorldStatic));
	}

	struct FSample
	{
		bool bStarted = false;
		bool bCaptured = false;
		bool bForward = false;
		bool bThrough = false;
		TSet<TWeakObjectPtr<ADuckEnemyCharacter>> Entries;
		float FirstSight = -1.f;
		float FirstApproach = -1.f;
		float FirstAttack = -1.f;
	};
}

bool FDuckPatrolTest::RunTest(const FString& Parameters)
{
	using namespace DuckPatrolQA;
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	FString Run;
	FGuid Id;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone ||
		World->GetPackage()->GetName() != TEXT("/Game/Duck/Maps/L_DuckArena") ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Use Tools/qa/highlands.py --patrols in a fresh game."));
		return false;
	}
	ADuckGameMode* Mode = World->GetAuthGameMode<ADuckGameMode>();
	ADuckGameState* State = World->GetGameState<ADuckGameState>();
	if (!Mode || !State || State->StagePhase != EDuckStagePhase::MainMenu)
	{
		AddError(TEXT("Expected a clean menu"));
		return false;
	}
	TWeakObjectPtr<ADuckWorldBuilder> Layout;
	for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It)
	{
		if (*It == Mode->GetWorldBuilder()) Layout = *It;
	}
	if (!TestTrue(TEXT("World builder"), Layout.IsValid())) return false;
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	for (int32 Seed = 32; Seed < 36; ++Seed)
	{
		const FString Shot = Output / FString::Printf(TEXT("patrol-%d.png"), Seed);
		auto Sample = MakeShared<FSample>();
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([this, Seed, Shot, Sample, Layout]()
		{
			UWorld* Game = Layout.IsValid() ? Layout->GetWorld() : nullptr;
			ADuckGameMode* GM = Game ? Game->GetAuthGameMode<ADuckGameMode>() : nullptr;
			const ADuckGameState* GS = Game ? Game->GetGameState<ADuckGameState>() : nullptr;
			APlayerController* PC = Game ? Game->GetFirstPlayerController() : nullptr;
			if (!PC || !PC->GetPawn() || !PC->PlayerCameraManager || !GS || !GM)
			{
				AddError(TEXT("Patrol world lost"));
				return true;
			}
			if (!Sample->bStarted)
			{
				if (Seed > 32) GM->ReturnToMainMenu();
				Layout->GenerateStageLayout(1, Seed);
				GM->StartSinglePlayerRun(0);
				// The walk checks the road. Enemies must not end the run. Added, not set: the end of the arrival shield takes a set count away.
				if (auto* PS = PC->GetPlayerState<ADuckPlayerState>()) PS->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
				Sample->bStarted = true;
				return false;
			}
			const float Time = GS->RunElapsedSeconds;
			const FVector Here = PC->GetPawn()->GetActorLocation();
			const FVector Heading = Layout->SpawnFacingRotation.Vector();
			const float Travel = (Here - Layout->StageSpawnCenter) | Heading;
			if (!Sample->bForward && !Sample->bThrough && Time > .7f)
			{
				Forward(*PC, IE_Pressed);
				Sample->bForward = true;
			}
			if (Sample->bForward && (Travel >= 1700.f || Time > 5.f))
			{
				Forward(*PC, IE_Released);
				Sample->bThrough = true;
				Sample->bForward = false;
				TestTrue(TEXT("W crossed the spawn arch"), ((Here - Layout->SpawnArchLocation) | Heading) > 600.f);
			}
			for (TActorIterator<ADuckEnemyCharacter> It(Game); It; ++It)
			{
				if (It->IsDead() || It->IsBoss()) continue;
				const FVector Position = It->GetActorLocation();
				const float Distance = FVector::Dist2D(Here, Position);
				const bool bVisible = Visible(*PC, Position);
				if (!Sample->Entries.Contains(*It))
				{
					Sample->Entries.Add(*It);
					TestTrue(TEXT("Patrol uses the opening roster"), DuckBalance::StageEnemies(1).Contains(It->EnemyId));
					AddInfo(FString::Printf(TEXT("Entry %d %.2f %s distance %.0f forward %.2f visible %d"),
						Seed, Time, *It->EnemyId.ToString(), Distance, Heading | (Position - Here).GetSafeNormal2D(), bVisible));
					TestTrue(TEXT("Seven seconds of grace"), Time >= 6.95f);
					TestTrue(TEXT("Entry distance"), Distance >= 1800.f);
					TestFalse(TEXT("No visible materialization"), bVisible);
				}
				if (bVisible && Sample->FirstSight < 0.f) Sample->FirstSight = Time;
				if (Distance <= 1500.f && Sample->FirstApproach < 0.f) Sample->FirstApproach = Time;
				if (It->IsAttackCommitted() && Sample->FirstAttack < 0.f) Sample->FirstAttack = Time;
			}
			if (!Sample->bCaptured && (Time >= 12.f || (Sample->FirstSight >= 0.f && Time >= Sample->FirstSight + 0.85f)))
			{
				FScreenshotRequest::RequestScreenshot(Shot, false, false);
				Sample->bCaptured = true;
			}
			if (Time < 14.f) return false;
			TestEqual(TEXT("Opening seed"), Layout->StageLayoutSeed, Seed);
			TestTrue(TEXT("Patrol entered"), Sample->Entries.Num() > 0);
			TestTrue(TEXT("Patrol reached the road"), Sample->FirstApproach >= 0.f);
			TestTrue(TEXT("Patrol frame saved"), IFileManager::Get().FileSize(*Shot) > 0);
			AddInfo(FString::Printf(TEXT("Patrol %d travel %.0f entries %d sight %.2f approach %.2f attack %.2f"),
				Seed, Travel, Sample->Entries.Num(), Sample->FirstSight, Sample->FirstApproach, Sample->FirstAttack));
			return true;
		}, [this, Layout]()
		{
			const auto* GS = Layout.IsValid() ? Layout->GetWorld()->GetGameState<ADuckGameState>() : nullptr;
			AddError(FString::Printf(TEXT("Timed out at the gate after %.1f s in phase %d"), GS ? GS->RunElapsedSeconds : -1.f, GS ? int32(GS->StagePhase) : -1));
			return true;
		}, 35.f));
	}
	return true;
}

#endif
