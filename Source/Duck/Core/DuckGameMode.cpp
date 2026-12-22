#include "Core/DuckGameMode.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlaytestSettings.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckStageThemeData.h"
#include "Stage/DuckWorldBuilder.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckBossPylon.h"
#include "World/DuckLootPickup.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "UI/DuckHUD.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"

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
	DuckScaling::Reload();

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

	// Boot directly into the sunlit live Elden Ring world in Main Menu state
	EnterMainMenuWorld(true);

	if (UDuckPlaytestSettings::GetActive())
	{
		// Skip the menus once the player's own BeginPlay has run
		GetWorldTimerManager().SetTimerForNextTick(this, &ADuckGameMode::StartPlaytestRun);
	}
}

void ADuckGameMode::StartPlaytestRun()
{
	const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive();
	const UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!Playtest || !Reg) return;

	const int32 ClassIndex = Reg->GetAllClasses().IndexOfByPredicate([Playtest](const UDuckCharacterClassData* Class)
	{
		return Class && Class->DisplayName.ToString() == Playtest->StartingClass.ToString();
	});
	StartSinglePlayerRun(FMath::Max(0, ClassIndex));
	if (Playtest->StartingStage > 1) StartStage(Playtest->StartingStage);
}

void ADuckGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);

	if (ADuckPlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<ADuckPlayerState>() : nullptr)
	{
		if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
		{
			PS->MatchPartyProgress();
			PS->SelectCharacterClass(Reg->GetClassByIndex(0));
		}
	}

	const ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (GS && GS->StagePhase == EDuckStagePhase::MainMenu)
	{
		PositionPlayersForMenuShowcase();
		if (ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(NewPlayer))
		{
			DuckPC->ClientOpenMainMenu();
		}
	}
}

void ADuckGameMode::EnterMainMenuWorld(bool bGenerateFreshWorld)
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (GS)
	{
		GS->StageIndex = 1;
		GS->StagePhase = EDuckStagePhase::MainMenu;
		GS->RunElapsedSeconds = 0.f;
		GS->ThreatLevel = 1.0f;
		GS->ActiveThemeName = TEXT("THE GILDED HIGHLANDS");
		GS->ActiveThemeDesc = TEXT("");
		GS->BannerTitle = TEXT("");
		GS->BannerSubtitle = TEXT("");
		GS->BannerExpireServerTime = 0.f;
		GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);
	}

	if (ThreatDirector)
	{
		ThreatDirector->SetDirectorPaused(true);
		ThreatDirector->ClearAllNonBossEnemies();
	}
	if (StageThemeComponent)
	{
		StageThemeComponent->SetActiveTheme(nullptr);
	}
	if (GS)
	{
		GS->OnRep_StageLighting();
	}

	if (WorldBuilder && (bGenerateFreshWorld || !bHasFreshMenuWorld))
	{
		const uint32 RawSeed = static_cast<uint32>(FPlatformTime::Cycles())
			^ (static_cast<uint32>(FMath::Rand()) << 7)
			^ 2654435761u;
		const int32 MenuSeed = (RawSeed == 0) ? 1337 : static_cast<int32>(RawSeed & 0x7FFFFFFFu);
		WorldBuilder->GenerateCampaignLayout(1, MenuSeed);
		bHasFreshMenuWorld = true;
	}

	PositionPlayersForMenuShowcase();
}

void ADuckGameMode::PositionPlayersForMenuShowcase()
{
	const FVector SpawnCenter = WorldBuilder ? WorldBuilder->StageSpawnCenter : FVector(0.f, 0.f, 140.f);
	const FVector TreeLoc = WorldBuilder ? WorldBuilder->GreatTreeLocation : FVector(1440.f, -15400.f, 0.f);
	const FVector ToTree = (TreeLoc - SpawnCenter).GetSafeNormal2D();
	// Face hero 3/4 toward the Character Select camera (which looks from in front of hero toward the Great-Tree behind them!)
	const FRotator ShowcaseRot = ToTree.IsNearlyZero()
		? FRotator::ZeroRotator
		: FRotator(0.f, (-ToTree).Rotation().Yaw + 22.f, 0.f);

	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (!Player) continue;
		if (Player->IsDead())
		{
			Player->ReviveAtLocation(SpawnCenter - FVector(0.f, 0.f, 100.f));
		}
		else
		{
			Player->SetActorLocationAndRotation(SpawnCenter, ShowcaseRot, false, nullptr, ETeleportType::TeleportPhysics);
		}
		if (AController* Ctrl = Player->GetController())
		{
			Ctrl->SetControlRotation(ShowcaseRot);
		}
	}
}

void ADuckGameMode::StartSinglePlayerRun(int32 ClassIndex)
{
	StartPartyRun(ClassIndex, nullptr);
}

void ADuckGameMode::StartPartyRun(int32 ClassIndex, ADuckPlayerState* Initiator)
{
	if (bSandbox) return;
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!GS || !Reg) return;

	GetWorldTimerManager().ClearTimer(PortalCountdownHandle);

	// Clean up any leftover boss, pylons, or enemies
	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		if (ADuckBossPylon* Pylon = *It) Pylon->DeactivatePylon();
	}
	if (ActiveBoss.IsValid())
	{
		ActiveBoss->Destroy();
		ActiveBoss.Reset();
	}
	if (ThreatDirector)
	{
		ThreatDirector->ClearAllNonBossEnemies();
	}

	GS->RunElapsedSeconds = 0.f;
	GS->ThreatLevel = 1.0f;
	GS->StageIndex = 1;
	GS->StagePhase = EDuckStagePhase::Exploring;
	GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);

	UDuckCharacterClassData* ChosenClass = Reg->GetClassByIndex(ClassIndex);
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It)
	{
		ADuckPlayerState* PS = *It;
		if (!PS) continue;
		PS->ResetRunStats();
		if (UDuckRelicComponent* Rel = PS->GetRelicComponent())
		{
			Rel->ClearRelics();
		}
		if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
		{
			Inv->ResetForNewRun();
		}
		// Embark supplies the caller's choice. Other players keep their previewed kits.
		UDuckCharacterClassData* PartyClass = Initiator && PS != Initiator ? PS->GetSelectedClass() : ChosenClass;
		if (PartyClass)
		{
			PS->SelectCharacterClass(PartyClass);
		}
	}

	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (ADuckPlayerCharacter* Player = *It)
		{
			Player->RefillDashCharges();
		}
	}

	// Start Stage 1 Theme (smoothly reusing the freshly generated sunlit menu world if available)
	UDuckStageThemeData* Theme = Reg->GetThemeForStage(1);
	if (Theme && StageThemeComponent)
	{
		StageThemeComponent->SetActiveTheme(Theme);
		GS->ActiveThemeName = Theme->DisplayName.ToString();
		GS->ActiveThemeDesc = Theme->Description.ToString();
		GS->ActiveThemeColor = Theme->AccentColor;
	}
	GS->OnRep_StageLighting();

	GS->SetStageBanner(
		TEXT("THE GILDED HIGHLANDS — STAGE I"),
		Theme ? Theme->Description.ToString() : TEXT("Seek the Boss Rift across the sunlit ruins"),
		5.2f);

	if (WorldBuilder && !bHasFreshMenuWorld)
	{
		const uint32 RawSeed = static_cast<uint32>(FPlatformTime::Cycles())
			^ (static_cast<uint32>(FMath::Rand()) << 7)
			^ 2654435761u;
		const int32 NewSeed = (RawSeed == 0) ? 1337 : static_cast<int32>(RawSeed & 0x7FFFFFFFu);
		WorldBuilder->GenerateCampaignLayout(1, NewSeed);
	}
	bHasFreshMenuWorld = false;

	if (ThreatDirector)
	{
		ThreatDirector->ResetForNewStage(1);
		ThreatDirector->SetDirectorPaused(false);
	}

	TeleportPartyToStageStart();

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(It->Get()))
		{
			DuckPC->ClientCloseMenusToGameplay();
		}
	}
}

bool ADuckGameMode::StartSandbox(int32 ClassIndex)
{
	auto* GS = GetGameState<ADuckGameState>();
	auto* Registry = UDuckContentRegistry::Get(GetWorld());
	if (GetNetMode() != NM_Standalone || !GS || GS->PlayerArray.Num() != 1 ||
		GS->StagePhase != EDuckStagePhase::MainMenu || !Registry || !Registry->GetClassByIndex(ClassIndex)) return false;

	StartSinglePlayerRun(ClassIndex);
	bSandbox = true;
	GS->ActiveThemeName = TEXT("SANDBOX");
	GS->BannerExpireServerTime = 0.f;
	// Keep explicit shrine/pack summons available without automatic patrols or weather.
	ThreatDirector->SetComponentTickEnabled(false);
	StageThemeComponent->SetComponentTickEnabled(false);
	if (WorldBuilder && WorldBuilder->StageBossPortal) WorldBuilder->StageBossPortal->SetPortalActive(false);
	return true;
}

void ADuckGameMode::ReturnToMainMenu()
{
	if (bSandbox)
	{
		if (auto* PC = Cast<ADuckPlayerController>(GetWorld()->GetFirstPlayerController()))
		{
			PC->ResetSandboxCombat();
			if (auto* PS = PC->GetPlayerState<ADuckPlayerState>())
			{
				PS->GetRelicComponent()->ClearRelics();
				PS->GetInventoryComponent()->ResetForNewRun();
				PS->ResetRunStats();
				PS->SelectCharacterClass(PS->GetSelectedClass());
			}
		}
		bSandbox = false;
		ThreatDirector->SetComponentTickEnabled(true);
		StageThemeComponent->SetComponentTickEnabled(true);
	}
	GetWorldTimerManager().ClearTimer(PortalCountdownHandle);

	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		if (ADuckBossPylon* Pylon = *It) Pylon->DeactivatePylon();
	}
	if (ActiveBoss.IsValid())
	{
		ActiveBoss->Destroy();
		ActiveBoss.Reset();
	}

	EnterMainMenuWorld(true);

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(It->Get()))
		{
			DuckPC->ClientOpenMainMenu();
		}
	}
}

void ADuckGameMode::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bSandbox) return;

	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS) return;

	if (GS->StagePhase == EDuckStagePhase::Exploring || GS->StagePhase == EDuckStagePhase::BossFight)
	{
		GS->RunElapsedSeconds += DeltaTime;
		// Exponential time + stage threat escalation (Risk of Rain style)
		GS->ThreatLevel = DuckScaling::ComputeThreatLevel(GS->StageIndex, GS->RunElapsedSeconds);
		if (const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive(); Playtest && Playtest->bOverrideDifficulty)
		{
			GS->ThreatLevel = Playtest->Difficulty;
		}
	}
}

void ADuckGameMode::StartStage(int32 NewStageIndex)
{
	if (bSandbox) return;
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!GS || !Reg) return;

	GS->StageIndex = FMath::Max(1, NewStageIndex);
	GS->StagePhase = EDuckStagePhase::Exploring;
	// Refresh ThreatLevel immediately so newly spawned chests & anvils inherit this floor's exponential scale
	GS->ThreatLevel = DuckScaling::ComputeThreatLevel(GS->StageIndex, GS->RunElapsedSeconds);
	if (const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive(); Playtest && Playtest->bOverrideDifficulty)
	{
		GS->ThreatLevel = Playtest->Difficulty;
	}
	GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);

	UDuckStageThemeData* Theme = Reg->GetThemeForStage(GS->StageIndex);
	if (Theme && StageThemeComponent)
	{
		StageThemeComponent->SetActiveTheme(Theme);
		GS->ActiveThemeName = Theme->DisplayName.ToString();
		GS->ActiveThemeDesc = DuckCampaign::Stage(GS->StageIndex) == 1
			? TEXT("A new Rift opens at the Abbey Gate. Your relics endure and the patrols grow stronger.")
			: Theme->Description.ToString();
		GS->ActiveThemeColor = Theme->AccentColor;
		GS->SetStageBanner(
			FString::Printf(TEXT("STAGE %d — %s"), GS->StageIndex, *GS->ActiveThemeName),
			GS->ActiveThemeDesc,
			5.0f);
	}
	GS->OnRep_StageLighting();

	if (WorldBuilder)
	{
		const uint32 RawSeed = static_cast<uint32>(FPlatformTime::Cycles())
			^ (static_cast<uint32>(FMath::Rand()) << 7)
			^ (static_cast<uint32>(GS->StageIndex) * 2654435761u);
		const int32 NewSeed = (RawSeed == 0) ? 1337 : static_cast<int32>(RawSeed & 0x7FFFFFFFu);
		WorldBuilder->GenerateCampaignLayout(GS->StageIndex, NewSeed);
	}
	bHasFreshMenuWorld = false;
	if (ThreatDirector)
	{
		ThreatDirector->ResetForNewStage(GS->StageIndex);
		ThreatDirector->SetDirectorPaused(false);
	}

	TeleportPartyToStageStart();
}

void ADuckGameMode::ActivateBossPortal()
{
	if (bSandbox) return;
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || GS->StagePhase != EDuckStagePhase::Exploring) return;

	GS->StagePhase = EDuckStagePhase::PortalCountdown;
	GS->OnRep_StageLighting();
	GS->SetStageBanner(ADuckBossCharacter::GetStageBossTitle(GS->StageIndex),
		ADuckBossCharacter::GetStageBossHint(GS->StageIndex), 2.5f);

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
	GS->OnRep_StageLighting();
	const FVector ArenaCenter = WorldBuilder->BossArenaCenter;

	int32 PlayerIdx = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (!Player) continue;

		const float OffsetY = (PlayerIdx % 2 ? 1.f : -1.f) * ((PlayerIdx + 1) / 2) * 180.f;
		const FVector Dest = WorldBuilder->GetIslandEntryPoint(ArenaCenter) + FVector(0.f, OffsetY, 0.f);
		Player->GetCharacterMovement()->StopMovementImmediately();
		if (Player->IsDead())
		{
			Player->ReviveAtLocation(Dest - FVector::UpVector * 100.f);
		}
		else
		{
			Player->SetActorLocation(Dest, false, nullptr, ETeleportType::TeleportPhysics);
		}
		FRotator Facing = (ArenaCenter - Dest).Rotation();
		Facing.Pitch = -6.f;
		if (AController* Controller = Player->GetController())
		{
			Controller->SetControlRotation(Facing);
			Controller->ClientSetRotation(Facing, true);
		}
		PlayerIdx++;
	}

	// The current stage selects the boss and its moveset.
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

}

void ADuckGameMode::OnBossDefeated(const FVector& BossDeathLocation)
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!GS || !Reg || GS->StagePhase != EDuckStagePhase::BossFight) return;

	GS->StagePhase = EDuckStagePhase::StageCleared;
	GS->OnRep_StageLighting();
	if (DuckCampaign::IsFinale(GS->StageIndex))
	{
		GS->SetStageBanner(TEXT("DAWN RESTORED"),
			TEXT("Malcor has fallen. [Home] Bring the Egg home or take the Rift for a harder loop."), 12.f);
	}
	else
	{
		const UDuckStageThemeData* Next = Reg->GetThemeForStage(GS->StageIndex + 1);
		GS->SetStageBanner(ADuckBossCharacter::GetStageBossTitle(GS->StageIndex) + TEXT(" VANQUISHED"),
			FString::Printf(TEXT("Claim your loot · Enter the Rift to %s"), *Next->DisplayName.ToString()), 6.f);
	}

	// Spawn Boss Loot Fountain (2 Rare/Epic Relics + Gold)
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
	if (ADuckLootPickup* Gold = GetWorld()->SpawnActor<ADuckLootPickup>(BossDeathLocation + FVector(0.f, -95.f, 60.f), FRotator::ZeroRotator, Params))
	{
		Gold->InitAsGold(DuckScaling::ComputeGoldReward(150, GS->ThreatLevel, false));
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
	if (!GS || GS->StagePhase != EDuckStagePhase::StageCleared) return;
	StartStage(GS->StageIndex + 1);
}

void ADuckGameMode::TeleportPartyToStageStart()
{
	const FVector SpawnCenter = WorldBuilder ? WorldBuilder->StageSpawnCenter : FVector(0.f, 0.f, 140.f);
	const FRotator InwardRot = WorldBuilder ? WorldBuilder->SpawnFacingRotation : FRotator::ZeroRotator;
	const FVector InwardDir = InwardRot.Vector().GetSafeNormal2D();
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
		GS->OnRep_StageLighting();
		GS->SetStageBanner(TEXT("FALLEN"), TEXT("Press [F6] to Rise Again"), 30.f);
		if (ThreatDirector) ThreatDirector->SetDirectorPaused(true);
	}
}

void ADuckGameMode::RestartRun()
{
	if (bSandbox)
	{
		if (auto* PC = Cast<ADuckPlayerController>(GetWorld()->GetFirstPlayerController())) PC->ResetSandboxCombat();
		return;
	}
	// Reset all Resonance Pylons cleanly before destroying the boss
	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		if (ADuckBossPylon* Pylon = *It)
		{
			Pylon->DeactivatePylon();
		}
	}

	// F6 preserves the loadout but starts fresh progression.
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It)
	{
		if (ADuckPlayerState* PS = *It)
		{
			PS->ResetRunStats();
			if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
			{
				Inv->ResetActiveItemCooldown();
			}
		}
	}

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
	const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive();
	StartStage(Playtest ? Playtest->StartingStage : 1);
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
