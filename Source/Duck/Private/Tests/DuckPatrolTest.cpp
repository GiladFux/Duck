#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/PlayerCameraManager.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "GAS/DuckGameplayTags.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Enemies/DuckEnemyAIController.h"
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
		float Strolled = 0.f;	// The longest way an enemy went without having noticed anybody
		TMap<TWeakObjectPtr<ADuckEnemyCharacter>, FVector> LastSeen;
		TMap<TWeakObjectPtr<ADuckEnemyCharacter>, float> Ways;
		TWeakObjectPtr<ADuckEnemyCharacter> Shot, Near;
		float ShotAt = 0.f, ShotGap = 0.f, NearAt = 0.f;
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
				// The walk checks the road. Enemies must not end the run.
				if (auto* PS = PC->GetPlayerState<ADuckPlayerState>()) PS->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 60.f);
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
				const auto* Brain = Cast<ADuckEnemyAIController>(It->GetController());
				if (Brain && !Brain->IsAlert())
				{
					TestFalse(TEXT("Nobody attacks before noticing a player"), It->IsAttackCommitted());
					TestTrue(TEXT("Up close they notice"), Distance > 600.f || Time < 7.6f || Sample->NearAt > 0.f);
					if (const FVector* Before = Sample->LastSeen.Find(*It))
					{
						float& Way = Sample->Ways.FindOrAdd(*It);
						Way += FVector::Dist2D(*Before, Position);
						Sample->Strolled = FMath::Max(Sample->Strolled, Way);
					}
					Sample->LastSeen.Add(*It, Position);
				}
				else if (Brain && Sample->LastSeen.Contains(*It) && *It != Sample->Shot)
				{
					// It has just become aware.
					TestTrue(FString::Printf(TEXT("Only a player nearby is noticed (%.0f)"), Distance), Distance < DuckScaling::Get().EnemyNoticeDistance + 150.f);
					Sample->LastSeen.Remove(*It);
				}
				if (It->IsAttackCommitted() && Sample->FirstAttack < 0.f) Sample->FirstAttack = Time;
			}
			if (!Sample->bCaptured && (Time >= 12.f || (Sample->FirstSight >= 0.f && Time >= Sample->FirstSight + 0.85f)))
			{
				FScreenshotRequest::RequestScreenshot(Shot, false, false);
				Sample->bCaptured = true;
			}
			if (Time < 14.f) return false;
			// Hurt one that knows nothing yet, then walk up to another.
			auto FindStroller = [&](float From) -> ADuckEnemyCharacter*
			{
				for (TActorIterator<ADuckEnemyCharacter> It(Game); It; ++It)
				{
					const auto* Brain = Cast<ADuckEnemyAIController>(It->GetController());
					if (!It->IsDead() && Brain && !Brain->IsAlert() && *It != Sample->Shot && FVector::Dist2D(Here, It->GetActorLocation()) > From) return *It;
				}
				return nullptr;
			};
			auto IsAlert = [](const ADuckEnemyCharacter* Enemy)
			{
				const auto* Brain = Enemy ? Cast<ADuckEnemyAIController>(Enemy->GetController()) : nullptr;
				return Brain && Brain->IsAlert();
			};
			if (Sample->ShotAt == 0.f)
			{
				Sample->Shot = FindStroller(0.f);
				if (!Sample->Shot.IsValid())
				{
					if (Time < 24.f) return false;
					AddError(TEXT("No unaware enemy to shoot"));
					return true;
				}
				Sample->ShotAt = Time;
				Sample->ShotGap = FVector::Dist2D(Here, Sample->Shot->GetActorLocation());
				PC->GetPlayerState<ADuckPlayerState>()->GetDuckASC()->ApplyDamageToTarget(Sample->Shot.Get(), 1.f, 0.f, DuckTags::Damage_Physical, 0.f, PC->GetPawn());
				TestTrue(TEXT("A hit wakes it up"), IsAlert(Sample->Shot.Get()));
				return false;
			}
			if (Time < Sample->ShotAt + 3.5f) return false;
			if (Sample->NearAt == 0.f)
			{
				if (TestTrue(TEXT("The one that was hit is still there"), Sample->Shot.IsValid()))
				{
					const float Gap = FVector::Dist2D(Here, Sample->Shot->GetActorLocation());
					AddInfo(FString::Printf(TEXT("Shot %d from %.0f to %.0f"), Seed, Sample->ShotGap, Gap));
					TestTrue(TEXT("It comes for the player"), Gap < 1400.f || Gap < Sample->ShotGap - 250.f);
				}
				Sample->Near = FindStroller(1200.f);
				if (!Sample->Near.IsValid())
				{
					if (Time < 28.f) return false;
					AddError(TEXT("No unaware enemy to approach"));
					return true;
				}
				Sample->NearAt = Time;
				const FVector Spot = Sample->Near->GetActorLocation() + FVector(0., 0., 260.);
				PC->GetPawn()->SetActorLocation(Spot + Sample->Near->GetActorForwardVector() * -420., false, nullptr, ETeleportType::TeleportPhysics);
				return false;
			}
			if (Time < Sample->NearAt + .4f) return false;
			TestTrue(TEXT("A player up close is noticed"), IsAlert(Sample->Near.Get()));
			TestEqual(TEXT("Opening seed"), Layout->StageLayoutSeed, Seed);
			TestTrue(TEXT("Patrol entered"), Sample->Entries.Num() > 0);
			TestTrue(TEXT("Patrols stroll about"), Sample->Strolled > 250.f);
			TestTrue(TEXT("Patrol frame saved"), IFileManager::Get().FileSize(*Shot) > 0);
			AddInfo(FString::Printf(TEXT("Patrol %d travel %.0f entries %d sight %.2f strolled %.0f attack %.2f"),
				Seed, Travel, Sample->Entries.Num(), Sample->FirstSight, Sample->Strolled, Sample->FirstAttack));
			return true;
		}, [this, Layout]()
		{
			const auto* GS = Layout.IsValid() ? Layout->GetWorld()->GetGameState<ADuckGameState>() : nullptr;
			AddError(FString::Printf(TEXT("Timed out at the gate after %.1f s in phase %d"), GS ? GS->RunElapsedSeconds : -1.f, GS ? int32(GS->StagePhase) : -1));
			return true;
		}, 45.f));
	}
	return true;
}

#endif
