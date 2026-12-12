#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckStageThemeData.h"
#include "Stage/DuckWorldBuilder.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckBossPortal.h"
#include "World/DuckLootPickup.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "UI/DuckHUD.h"
#include "EngineUtils.h"
#include "TimerManager.h"

ADuckGameMode::ADuckGameMode()
{
	PrimaryActorTick.bCanEverTick = true;

	GameStateClass = ADuckGameState::StaticClass();
	PlayerStateClass = ADuckPlayerState::StaticClass();
	PlayerControllerClass = ADuckPlayerController::StaticClass();
	DefaultPawnClass = ADuckPlayerCharacter::StaticClass();
	HUDClass = ADuckHUD::StaticClass();

	ThreatDirector = CreateDefaultSubobject<UDuckThreatDirectorComponent>(TEXT("ThreatDirector"));
	StageThemeComponent = CreateDefaultSubobject<UDuckStageThemeComponent>(TEXT("StageThemeComponent"));
}

void ADuckGameMode::BeginPlay()
{
	Super::BeginPlay();

	// Find or create WorldBuilder (builds Stylized Stage + Isolated Boss Arena if needed)
	if (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It)
	{
		WorldBuilder = *It;
	}
	if (!WorldBuilder)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		WorldBuilder = GetWorld()->SpawnActor<ADuckWorldBuilder>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	}
	if (WorldBuilder)
	{
		WorldBuilder->BuildWorldIfNeeded();
	}

	StartStage(1);
}

void ADuckGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	if (ADuckPlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<ADuckPlayerState>() : nullptr)
	{
		if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
		{
			PS->SelectCharacterClass(Reg->GetClassByIndex(0));
		}
	}
}

void ADuckGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS) return;

	if (GS->StagePhase == EDuckStagePhase::Exploring || GS->StagePhase == EDuckStagePhase::BossFight)
	{
		GS->RunElapsedSeconds += DeltaTime;
		// Smooth continuous time-based threat escalation + stage offset
		GS->ThreatLevel = 1.0f + (GS->StageIndex - 1) * 0.85f + (GS->RunElapsedSeconds / 75.f);
	}
}

void ADuckGameMode::StartStage(int32 NewStageIndex)
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!GS || !Reg) return;

	GS->StageIndex = FMath::Max(1, NewStageIndex);
	GS->StagePhase = EDuckStagePhase::Exploring;
	GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);

	UDuckStageThemeData* Theme = Reg->GetThemeForStage(GS->StageIndex);
	if (Theme && StageThemeComponent)
	{
		StageThemeComponent->SetActiveTheme(Theme);
		GS->ActiveThemeName = Theme->DisplayName.ToString();
		GS->ActiveThemeDesc = Theme->Description.ToString();
		GS->ActiveThemeColor = Theme->AccentColor;
		GS->SetStageBanner(
			FString::Printf(TEXT("STAGE %d — %s"), GS->StageIndex, *GS->ActiveThemeName),
			GS->ActiveThemeDesc,
			5.0f);
	}

	if (WorldBuilder)
	{
		const uint32 RawSeed = static_cast<uint32>(FPlatformTime::Cycles())
			^ (static_cast<uint32>(FMath::Rand()) << 7)
			^ (static_cast<uint32>(GS->StageIndex) * 2654435761u);
		const int32 NewSeed = (RawSeed == 0) ? 1337 : static_cast<int32>(RawSeed & 0x7FFFFFFFu);
		WorldBuilder->GenerateStageLayout(GS->StageIndex, NewSeed);
	}
	if (ThreatDirector)
	{
		ThreatDirector->ResetForNewStage(GS->StageIndex);
	}

	TeleportPartyToStageStart();
}

void ADuckGameMode::ActivateBossPortal()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || GS->StagePhase != EDuckStagePhase::Exploring) return;

	GS->StagePhase = EDuckStagePhase::PortalCountdown;
	GS->SetStageBanner(TEXT("ENTERING BOSS ARENA"), TEXT("Brace for combat"), 2.2f);

	if (WorldBuilder && WorldBuilder->StageBossPortal)
	{
		WorldBuilder->StageBossPortal->SetPortalActive(false);
	}
	if (ThreatDirector)
	{
		ThreatDirector->SetDirectorPaused(true);
	}

	GetWorldTimerManager().SetTimer(PortalCountdownHandle, this, &ADuckGameMode::TeleportPartyToBossArena, 2.0f, false);
}

void ADuckGameMode::TeleportPartyToBossArena()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || !WorldBuilder) return;

	if (ThreatDirector)
	{
		ThreatDirector->ClearAllNonBossEnemies();
	}

	GS->StagePhase = EDuckStagePhase::BossFight;
	const FVector ArenaCenter = WorldBuilder->BossArenaCenter;

	int32 PlayerIdx = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (!Player) continue;

		const float OffsetY = (PlayerIdx - 0.5f) * 180.f;
		const FVector Dest = ArenaCenter + FVector(-1150.f, OffsetY, 40.f);
		if (Player->IsDead())
		{
			Player->ReviveAtLocation(Dest);
		}
		else
		{
			Player->SetActorLocation(Dest, false, nullptr, ETeleportType::TeleportPhysics);
		}
		PlayerIdx++;
	}

	// Spawn Stage Boss: THE PRISM WARDEN
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ADuckBossCharacter* Boss = GetWorld()->SpawnActor<ADuckBossCharacter>(ArenaCenter + FVector(300.f, 0.f, 120.f), FRotator(0.f, 180.f, 0.f), Params))
	{
		TArray<ADuckBossPylon*> Pylons;
		for (ADuckBossPylon* P : WorldBuilder->BossPylons)
		{
			if (P) Pylons.Add(P);
		}
		Boss->InitBossForStage(GS->StageIndex, GS->ThreatLevel, ArenaCenter, Pylons);
		ActiveBoss = Boss;
	}

	GS->SetStageBanner(TEXT("THE PRISM WARDEN"), TEXT("Shatter the Resonance Pylons"), 5.0f);
}

void ADuckGameMode::OnBossDefeated(const FVector& BossDeathLocation)
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!GS || !Reg) return;

	GS->StagePhase = EDuckStagePhase::StageCleared;
	GS->SetStageBanner(TEXT("WARDEN VANQUISHED"), FString::Printf(TEXT("Claim loot · Enter Rift to Stage %d"), GS->StageIndex + 1), 6.0f);

	// Spawn Boss Loot Fountain (2 Rare/Epic Relics + 3 Rift Shards + Gold)
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	for (int32 i = 0; i < 2; ++i)
	{
		if (UDuckRelicData* Relic = Reg->GetRandomRelic(true))
		{
			if (ADuckLootPickup* P = GetWorld()->SpawnActor<ADuckLootPickup>(BossDeathLocation + FVector((i == 0 ? -90.f : 90.f), 0.f, 60.f), FRotator::ZeroRotator, Params))
			{
				P->InitAsRelic(Relic);
			}
		}
	}
	if (ADuckLootPickup* Shards = GetWorld()->SpawnActor<ADuckLootPickup>(BossDeathLocation + FVector(0.f, 95.f, 60.f), FRotator::ZeroRotator, Params))
	{
		Shards->InitAsRiftShard(2 + GS->StageIndex);
	}
	if (ADuckLootPickup* Gold = GetWorld()->SpawnActor<ADuckLootPickup>(BossDeathLocation + FVector(0.f, -95.f, 60.f), FRotator::ZeroRotator, Params))
	{
		Gold->InitAsGold(100 + GS->StageIndex * 50);
	}

	if (WorldBuilder && WorldBuilder->NextStagePortal)
	{
		WorldBuilder->NextStagePortal->SetPortalActive(true);
	}

	// A turret or stray bolt can finish the boss after the whole party is down: nobody could use the rift then
	CheckTeamWipe();
}

void ADuckGameMode::AdvanceToNextStage()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS) return;
	StartStage(GS->StageIndex + 1);
}

void ADuckGameMode::TeleportPartyToStageStart()
{
	const FVector SpawnCenter = WorldBuilder ? WorldBuilder->StageSpawnCenter : FVector(0.f, 0.f, 140.f);
	const FVector InwardDir = (FVector(0.f, 0.f, SpawnCenter.Z) - SpawnCenter).GetSafeNormal2D();
	const FRotator InwardRot = InwardDir.IsNearlyZero() ? FRotator::ZeroRotator : InwardDir.Rotation();
	const FVector RightDir = FVector::CrossProduct(FVector::UpVector, InwardDir.IsNearlyZero() ? FVector::ForwardVector : InwardDir).GetSafeNormal2D();

	int32 Idx = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (!Player) continue;

		const float Lateral = (Idx == 0) ? 0.f : ((Idx % 2 == 1 ? 1.f : -1.f) * ((Idx + 1) / 2) * 165.f);
		FVector Dest = SpawnCenter + RightDir * Lateral;
		if (WorldBuilder)
		{
			Dest.Z = WorldBuilder->SampleGroundZ(FVector2D(Dest.X, Dest.Y), SpawnCenter.Z - 115.f) + 115.f;
		}

		if (Player->IsDead())
		{
			Player->ReviveAtLocation(Dest - FVector(0.f, 0.f, 100.f));
		}
		else
		{
			Player->SetActorLocationAndRotation(Dest, InwardRot, false, nullptr, ETeleportType::TeleportPhysics);
		}

		if (AController* Ctrl = Player->GetController())
		{
			Ctrl->SetControlRotation(InwardRot);
		}

		if (UDuckAbilitySystemComponent* ASC = Player->GetDuckASC())
		{
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 3.5f, 1.0f);
		}

		Idx++;
	}
}

void ADuckGameMode::CheckTeamWipe()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS) return;

	int32 TotalPlayers = 0;
	int32 LivingPlayers = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (*It)
		{
			TotalPlayers++;
			if (!(*It)->IsDead()) LivingPlayers++;
		}
	}

	if (TotalPlayers > 0 && LivingPlayers == 0)
	{
		GS->StagePhase = EDuckStagePhase::TeamWipe;
		GS->SetStageBanner(TEXT("FALLEN"), TEXT("Press [F6] to Rise Again"), 30.f);
		if (ThreatDirector) ThreatDirector->SetDirectorPaused(true);
	}
}

void ADuckGameMode::RestartRun()
{
	if (ActiveBoss.IsValid())
	{
		ActiveBoss->Destroy();
		ActiveBoss.Reset();
	}
	if (ADuckGameState* GS = GetGameState<ADuckGameState>())
	{
		GS->RunElapsedSeconds = 0.f;
		GS->ThreatLevel = 1.0f;
	}
	StartStage(1);
}

TArray<TWeakObjectPtr<ADuckEnemyCharacter>> ADuckGameMode::SpawnShrineAmbush(const FVector& Location)
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	const float Threat = GS ? GS->ThreatLevel : 1.5f;
	if (ThreatDirector)
	{
		return ThreatDirector->SpawnAmbushPack(Location, Threat, true);
	}
	return {};
}
