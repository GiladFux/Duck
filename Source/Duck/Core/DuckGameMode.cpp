#include "Core/DuckGameMode.h"
#include "Core/DuckArrival.h"
#include "Core/DuckEnding.h"
#include "Core/DuckBossFilm.h"
#include "Boss/DuckCrowKing.h"
#include "Stage/DuckStageEvents.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckGameState.h"
#include "Core/DuckBalance.h"
#include "Core/DuckParty.h"
#include "Core/DuckProgression.h"
#include "Core/DuckSessionSubsystem.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlaytestSettings.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckStageThemeData.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckWorldBuilder.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckBossPortal.h"
#include "Haven/DuckHaven.h"
#include "Haven/DuckHavenComponent.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "World/DuckReviveTotem.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "UI/DuckHUD.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"

namespace DuckLayout
{
	TAutoConsoleVariable<int32> FixedSeed(TEXT("Duck.LayoutSeed"), 0,
		TEXT("For testing: every stage uses this layout instead of a random one. 0 picks at random."), ECVF_Cheat);

	int32 PickSeed()
	{
		if (const int32 Fixed = FixedSeed.GetValueOnGameThread(); Fixed > 0) return Fixed;
		const uint32 Raw = static_cast<uint32>(FPlatformTime::Cycles()) ^ (static_cast<uint32>(FMath::Rand()) << 7) ^ 2654435761u;
		return Raw == 0 ? 1337 : static_cast<int32>(Raw & 0x7FFFFFFFu);
	}
}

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
	StageEvents = CreateDefaultSubobject<UDuckStageEventComponent>(TEXT("StageEvents"));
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
	FActorSpawnParameters HavenParams;
	HavenParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Haven = GetWorld()->SpawnActor<ADuckHaven>(ADuckHaven::Center, FRotator::ZeroRotator, HavenParams);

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
	StartPlaytestStage();
}

void ADuckGameMode::StartPlaytestStage()
{
	const auto* Playtest = UDuckPlaytestSettings::GetActive();
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!Playtest || !GS) return;
	if (Playtest->StartingStage != GS->StageIndex || GS->StagePhase != EDuckStagePhase::Exploring) StartStage(Playtest->StartingStage);
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It)
	{
		It->GetHaven()->DuckPower = Playtest->StartingDuckPower;
	}
	if (Playtest->bStartInDuckHaven)
	{
		GS->StagePhase = EDuckStagePhase::StageCleared;
		AdvanceToNextStage();
	}
}

bool ADuckGameMode::IsRunInProgress() const
{
	const ADuckGameState* GS = GetGameState<ADuckGameState>();
	return GS && GS->StagePhase != EDuckStagePhase::MainMenu;
}

void ADuckGameMode::PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage)
{
	Super::PreLogin(Options, Address, UniqueId, ErrorMessage);
	if (ErrorMessage.IsEmpty() && GetNumPlayers() >= DuckParty::MaxPlayers) ErrorMessage = TEXT("This party is full.");
}

FString ADuckGameMode::InitNewPlayer(APlayerController* NewPlayerController, const FUniqueNetIdRepl& UniqueId, const FString& Options, const FString& Portal)
{
	const FString Error = Super::InitNewPlayer(NewPlayerController, UniqueId, Options, Portal);
	// PreLogin and login are separate steps, so two guests could race for the last place.
	if (Error.IsEmpty() && IsParty() && GetNumPlayers() > DuckParty::MaxPlayers) return TEXT("This party is full.");
	if (IsParty() && NewPlayerController && NewPlayerController->PlayerState)
	{
		FString Name = UDuckSessionSubsystem::DecodeName(UGameplayStatics::ParseOption(Options, TEXT("DuckName")));
		if (Name.IsEmpty()) Name = UDuckSessionSubsystem::SanitizeName(NewPlayerController->PlayerState->GetPlayerName());
		ChangeName(NewPlayerController, Name.IsEmpty() ? FString(TEXT("Duck")) : Name, false);
	}
	return Error;
}

void ADuckGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	ADuckPlayerState* PS = NewPlayer ? NewPlayer->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (PS && IsParty() && !NewPlayer->IsLocalController() && IsRunInProgress())
	{
		// No body until a champion is chosen, so enemies and wipes ignore the newcomer.
		PS->SetChoosingChampion(true);
		return;
	}
	Super::HandleStartingNewPlayer_Implementation(NewPlayer);
}

void ADuckGameMode::UpdatePartySize(const AController* Leaving)
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS) return;
	int32 Players = 0;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* PC = It->Get();
		const ADuckPlayerState* PS = PC && PC != Leaving ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
		if (PS && !PS->IsChoosingChampion()) ++Players;
	}
	GS->PartySize = FMath::Clamp(Players, 1, DuckParty::MaxPlayers);
}

void ADuckGameMode::Logout(AController* Exiting)
{
	const ADuckPlayerState* PS = Exiting ? Exiting->GetPlayerState<ADuckPlayerState>() : nullptr;
	const FString Name = PS ? PS->GetPlayerName() : FString();
	if (PS && IsParty() && !GetWorld()->bIsTearingDown && !Exiting->IsLocalController()) RecordLeaver(PS);
	Super::Logout(Exiting);
	if (!IsParty() || !GetWorld() || GetWorld()->bIsTearingDown || Exiting->IsLocalController()) return;

	UpdatePartySize(Exiting);
	// A wipe keeps its own banner until the host restarts.
	if (!IsRunInProgress() || GetGameState<ADuckGameState>()->StagePhase == EDuckStagePhase::TeamWipe) return;
	GetGameState<ADuckGameState>()->SetStageBanner(Name + TEXT(" left the party"), TEXT(""), 3.f);
	// Their body is still in the world during this call.
	GetWorldTimerManager().SetTimerForNextTick(this, &ADuckGameMode::CheckTeamWipe);
}

void ADuckGameMode::SpawnLateJoiner(APlayerController* Joiner)
{
	ADuckPlayerState* PS = Joiner ? Joiner->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS || !PS->IsChoosingChampion() || Joiner->GetPawn() || !IsRunInProgress()) return;

	ADuckPlayerCharacter* Friend = nullptr;
	int32 Relics = 0, Members = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (!Friend && !It->IsDead()) Friend = *It;
		if (const ADuckPlayerState* Member = It->GetPlayerState<ADuckPlayerState>())
		{
			++Members;
			for (const FDuckRelicEntry& Entry : Member->GetRelicComponent()->Relics.Entries) Relics += Entry.StackCount;
		}
	}
	// After a wipe there is nobody to join. The champion screen waits for the host to restart.
	if (!Friend) return;

	// Take the first clear, level spot around the teammate.
	const UCapsuleComponent* Body = GetDefault<ADuckPlayerCharacter>()->GetCapsuleComponent();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Body->GetUnscaledCapsuleRadius(), Body->GetUnscaledCapsuleHalfHeight());
	FVector Spot = Friend->GetActorLocation() + FVector(0.f, 0.f, 20.f);
	for (int32 Turn = 0; Turn < 16; ++Turn)
	{
		const FVector Side = FRotator(0.f, Friend->GetActorRotation().Yaw + 90.f + Turn * 45.f, 0.f).Vector() * (Turn < 8 ? 170.f : 300.f);
		const FVector Try = Friend->GetActorLocation() + Side;
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByObjectType(Floor, Try + FVector(0.f, 0.f, 120.f), Try - FVector(0.f, 0.f, 320.f), FCollisionObjectQueryParams(ECC_WorldStatic)) || Floor.ImpactNormal.Z < .75f) continue;
		const FVector Stand = Floor.ImpactPoint + FVector(0.f, 0.f, Shape.GetCapsuleHalfHeight() + 6.f);
		if (GetWorld()->OverlapBlockingTestByChannel(Stand, FQuat::Identity, ECC_Pawn, Shape)) continue;
		Spot = Stand;
		break;
	}

	PS->SetChoosingChampion(false);
	PS->MatchPartyProgress();
	const FRotator Facing(0.f, Friend->GetControlRotation().Yaw, 0.f);
	RestartPlayerAtTransform(Joiner, FTransform(Facing, Spot));
	if (!Joiner->GetPawn())
	{
		PS->SetChoosingChampion(true);
		return;
	}
	Joiner->ClientSetRotation(Facing, true);

	const int32 CatchUp = Members > 0 ? FMath::FloorToInt(float(Relics) / Members * DuckParty::Get().LateJoinRelicFraction + KINDA_SMALL_NUMBER) : 0;
	if (const UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
	{
		for (int32 I = 0; I < CatchUp; ++I)
		{
			if (UDuckRelicData* Relic = Reg->GetRandomRelic(false)) PS->GetRelicComponent()->AddRelic(Relic, 1);
		}
	}
	// Refill health and shield now that level and relics are in place.
	PS->SelectCharacterClass(PS->GetSelectedClass());
	PS->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 3.5f, 1.0f);
	UpdatePartySize();
	PlaceTotemPole();	// A lone host has none yet
	const ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (GS->StagePhase == EDuckStagePhase::Haven)
	{
		// Their friend may be out on the race track, so newcomers start in the nest like everyone else.
		PS->GetHaven()->BeginVisit(StageChestPrice);
		PS->CountHavenVisit();
		MoveToHaven(Cast<ADuckPlayerCharacter>(Joiner->GetPawn()), GS->PlayerArray.IndexOfByKey(PS));
	}
	GetGameState<ADuckGameState>()->SetStageBanner(PS->GetPlayerName() + TEXT(" joined the party"), TEXT(""), 3.f);
	if (ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(Joiner)) DuckPC->ClientCloseMenusToGameplay();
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
		PS->SetPartyHost(IsParty() && NewPlayer->IsLocalController());
	}
	UpdatePartySize();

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
	StageEvents->EndStage();
	RemoveTotemPole();
	Haven->Close();
	if (GS)
	{
		GS->Travel = FDuckRealmTravel();
		GS->StageIndex = 1;
		GS->StagePhase = EDuckStagePhase::MainMenu;
		GS->RunElapsedSeconds = 0.f;
		GS->ThreatLevel = 1.0f;
		GS->EndingServerTime = 0.f;
	GS->BossFilmServerTime = 0.f;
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
		WorldBuilder->GenerateCampaignLayout(1, DuckLayout::PickSeed(), true);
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

void ADuckGameMode::StartPartyRun(int32 ClassIndex, ADuckPlayerState* Initiator, bool bAssisted, bool bOldMaps)
{
	if (bSandbox) return;
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!GS || !Reg) return;
	bAssistedRun = bAssisted || bOldMaps;
	bOldMapsRun = bOldMaps;

	// Nobody starts a run as a bare camera.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		const ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
		if (PS && !PS->IsChoosingChampion() && !PC->GetPawn()) RestartPlayer(PC);
	}

	ClearRunSummary();
	StageEvents->EndStage();

	GetWorldTimerManager().ClearTimer(PortalCountdownHandle);
	Haven->Close();
	StageChestPrice = 0;
	ClearRiftCountdown();

	// Clean up any leftover boss or enemies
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
	GS->ThreatLevel = DuckScaling::StartThreat(GS->PartySize);
	GS->StageIndex = 1;
	GS->StagePhase = EDuckStagePhase::Exploring;
	GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);

	UDuckCharacterClassData* ChosenClass = Reg->GetClassByIndex(ClassIndex);
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It)
	{
		// Embark supplies the caller's choice. Other players keep their previewed kits.
		ResetForNewRun(**It, Initiator && *It != Initiator ? It->GetSelectedClass() : ChosenClass);
	}

	// Only now: the resets above still sent what belongs to the last run.
	RunId = FGuid::NewGuid();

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
		TEXT("Stage 1: Gilded Highlands"),
		Theme ? Theme->Description.ToString() : TEXT("Find the hidden rift among the sunlit ruins"),
		ADuckArrival::IsWanted() ? 7.5f : 5.2f);

	if (WorldBuilder && (!bHasFreshMenuWorld || bOldMapsRun))
	{
		WorldBuilder->GenerateCampaignLayout(1, DuckLayout::PickSeed(), !bOldMapsRun);
	}
	bHasFreshMenuWorld = false;

	if (ThreatDirector)
	{
		ThreatDirector->ResetForNewStage(1);
		ThreatDirector->SetDirectorPaused(false);
	}

	TeleportPartyToStageStart();
	NoteArrival(true);
	RemoveTotemPole();
	PlaceTotemPole();
	StageEvents->BeginStage(1);

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(It->Get()))
		{
			DuckPC->ClientCloseMenusToGameplay();
		}
	}
}

void ADuckGameMode::ResetForNewRun(ADuckPlayerState& Player, UDuckCharacterClassData* Class)
{
	auto* Hero = Cast<ADuckPlayerCharacter>(Player.GetPawn());
	// On their feet first, so that the champion below starts with full health.
	if (Hero && Hero->IsDead()) Hero->ReviveAtLocation(Hero->GetActorLocation());
	Player.SetReady(false);
	Player.ResetRunStats();
	if (UDuckRelicComponent* Relics = Player.GetRelicComponent()) Relics->ClearRelics();
	if (UDuckInventoryComponent* Bag = Player.GetInventoryComponent()) Bag->ResetForNewRun();
	if (Class) Player.SelectCharacterClass(Class);
	if (Hero) Hero->RefillDashCharges();
}

bool ADuckGameMode::StartSandbox(int32 ClassIndex)
{
	auto* GS = GetGameState<ADuckGameState>();
	auto* Registry = UDuckContentRegistry::Get(GetWorld());
	if (GetNetMode() != NM_Standalone || !GS || GS->PlayerArray.Num() != 1 ||
		GS->StagePhase != EDuckStagePhase::MainMenu || !Registry || !Registry->GetClassByIndex(ClassIndex)) return false;

	DifficultyBeforeSandbox = GS->Difficulty;
	GS->Difficulty = EDuckDifficulty::Normal;
	StartPartyRun(ClassIndex, nullptr, true);
	bSandbox = true;
	GS->Travel = FDuckRealmTravel();	// Straight to the testing
	StageEvents->EndStage();
	GS->ActiveThemeName = TEXT("SANDBOX");
	GS->BannerExpireServerTime = 0.f;
	// Keep explicit shrine/pack summons available without automatic patrols or weather.
	ThreatDirector->SetComponentTickEnabled(false);
	StageThemeComponent->SetComponentTickEnabled(false);
	if (WorldBuilder) WorldBuilder->CloseStageRifts();
	return true;
}

bool ADuckGameMode::GoToSandboxStage(int32 Stage)
{
	auto* GS = GetGameState<ADuckGameState>();
	const auto* Registry = UDuckContentRegistry::Get(GetWorld());
	auto* Theme = Registry ? Registry->GetThemeForStage(Stage) : nullptr;
	if (!bSandbox || !GS || !Theme || !WorldBuilder || Stage < 1 || Stage > DuckCampaign::Length) return false;
	EndSandboxBoss();

	GS->StageIndex = Stage;
	GS->StagePhase = EDuckStagePhase::Exploring;
	GS->ActiveThemeName = TEXT("SANDBOX");
	GS->ActiveThemeDesc = Theme->Description.ToString();
	GS->ActiveThemeColor = Theme->AccentColor;
	StageThemeComponent->SetActiveTheme(Theme);
	GS->OnRep_StageLighting();
	WorldBuilder->GenerateCampaignLayout(Stage, DuckLayout::PickSeed(), true);
	bHasFreshMenuWorld = false;
	ThreatDirector->ResetForNewStage(Stage);
	WorldBuilder->CloseStageRifts();
	TeleportPartyToStageStart();
	return true;
}

bool ADuckGameMode::FightSandboxBoss()
{
	const auto* GS = GetGameState<ADuckGameState>();
	if (!bSandbox || !GS || !WorldBuilder || GS->StagePhase == EDuckStagePhase::TeamWipe) return false;
	EndSandboxBoss();
	bSandboxBoss = true;
	TeleportPartyToBossArena();
	return ActiveBoss.IsValid();
}

void ADuckGameMode::EndSandboxBoss()
{
	auto* GS = GetGameState<ADuckGameState>();
	if (!bSandboxBoss || !GS) return;
	bSandboxBoss = false;
	GetWorldTimerManager().ClearTimer(PortalCountdownHandle);
	// It takes its marks, blocks and helpers along.
	if (ActiveBoss.IsValid()) ActiveBoss->Destroy();
	ActiveBoss.Reset();
	GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);
	GS->StagePhase = EDuckStagePhase::Exploring;
	GS->OnRep_StageLighting();
	TeleportPartyToStageStart();
}

void ADuckGameMode::ReturnToMainMenu()
{
	const ADuckGameState* Finished = GetGameState<ADuckGameState>();
	if (Finished && Finished->StagePhase == EDuckStagePhase::StageCleared && DuckCampaign::IsFinale(Finished->StageIndex)) FinishRun(true);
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
		if (auto* GS = GetGameState<ADuckGameState>()) GS->Difficulty = DifficultyBeforeSandbox;
		ThreatDirector->SetComponentTickEnabled(true);
		StageThemeComponent->SetComponentTickEnabled(true);
	}
	GetWorldTimerManager().ClearTimer(PortalCountdownHandle);
	ClearRiftCountdown();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ADuckPlayerState* PS = It->Get() ? It->Get()->GetPlayerState<ADuckPlayerState>() : nullptr;
		if (!PS) continue;
		PS->SetReady(false);
		if (PS->IsChoosingChampion())
		{
			// The run they were joining is over. They become a regular lobby member.
			PS->SetChoosingChampion(false);
			RestartPlayer(It->Get());
		}
	}
	UpdatePartySize();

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
		// Risk of Rain 2 difficulty: steady over time, multiplied by each stage
		GS->ThreatLevel = DuckScaling::ComputeThreatLevel(GS->StageIndex, GS->RunElapsedSeconds, GS->PartySize, GS->Difficulty);
		if (const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive(); Playtest && Playtest->bOverrideDifficulty)
		{
			GS->ThreatLevel = Playtest->Difficulty;
		}
	}
	else if (GS->StagePhase == EDuckStagePhase::Haven)
	{
		// Checked every tick, so a player who disconnects cannot hold the others back.
		int32 Ready = 0, Total = 0;
		UDuckHavenComponent::CountReady(GS, Ready, Total);
		if (Total > 0 && Ready == Total) AdvanceToNextStage();
	}
}

void ADuckGameMode::StartStage(int32 NewStageIndex)
{
	if (bSandbox) return;
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!GS || !Reg) return;
	StageEvents->EndStage();

	Haven->Close();
	StageChestPrice = 0;
	GetWorldTimerManager().ClearTimer(PortalCountdownHandle);
	ClearRiftCountdown();
	GS->StageIndex = FMath::Max(1, NewStageIndex);
	GS->StagePhase = EDuckStagePhase::Exploring;
	GS->EndingServerTime = 0.f;
	GS->BossFilmServerTime = 0.f;
	// Refresh ThreatLevel immediately so newly spawned chests & anvils use this stage's prices
	GS->ThreatLevel = DuckScaling::ComputeThreatLevel(GS->StageIndex, GS->RunElapsedSeconds, GS->PartySize, GS->Difficulty);
	if (const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive(); Playtest && Playtest->bOverrideDifficulty)
	{
		GS->ThreatLevel = Playtest->Difficulty;
	}
	GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It) It->ReportFeat(EDuckFeat::ReachStage, GS->StageIndex);

	UDuckStageThemeData* Theme = Reg->GetThemeForStage(GS->StageIndex);
	if (Theme && StageThemeComponent)
	{
		StageThemeComponent->SetActiveTheme(Theme);
		GS->ActiveThemeName = Theme->DisplayName.ToString();
		GS->ActiveThemeDesc = GS->StageIndex > 1 && DuckCampaign::Stage(GS->StageIndex) == 1	// A new loop, not a new run
			? TEXT("Find the hidden rift once more. Your relics endure and the patrols grow stronger.")
			: Theme->Description.ToString();
		GS->ActiveThemeColor = Theme->AccentColor;
		GS->SetStageBanner(
			FString::Printf(TEXT("Stage %d: %s"), GS->StageIndex, *GS->ActiveThemeName),
			GS->ActiveThemeDesc,
			ADuckArrival::IsWanted() ? 7.5f : 5.f);
	}
	GS->OnRep_StageLighting();

	if (WorldBuilder)
	{
		WorldBuilder->GenerateCampaignLayout(GS->StageIndex, DuckLayout::PickSeed(), !bOldMapsRun);
	}
	bHasFreshMenuWorld = false;
	if (ThreatDirector)
	{
		ThreatDirector->ResetForNewStage(GS->StageIndex);
		ThreatDirector->SetDirectorPaused(false);
	}

	TeleportPartyToStageStart();
	NoteArrival(true);
	RemoveTotemPole();
	PlaceTotemPole();	// Before the events, which keep their distance from it
	StageEvents->BeginStage(GS->StageIndex);
}

void ADuckGameMode::PlaceTotemPole()
{
	const auto* GS = GetGameState<ADuckGameState>();
	if (!GS || bSandbox || !WorldBuilder || GS->PartySize <= 1 || GS->StagePhase != EDuckStagePhase::Exploring || TotemPole.IsValid()) return;
	FVector Ground;
	if (!StageEvents->FindSpot(Ground))
	{
		UE_LOG(LogTemp, Warning, TEXT("No room for the revive totem in stage %d, seed %d"), GS->StageIndex, WorldBuilder->StageLayoutSeed);
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	TotemPole = GetWorld()->SpawnActor<ADuckTotemPole>(Ground, FRotator(0.f, (WorldBuilder->StageSpawnCenter - Ground).Rotation().Yaw, 0.f), Params);
	if (auto* Paths = UDuckPathfinder::Get(GetWorld())) Paths->InvalidateObstacles();
}

void ADuckGameMode::RemoveTotemPole()
{
	if (TotemPole.IsValid()) TotemPole->Destroy();
	TotemPole.Reset();
}

void ADuckGameMode::ActivateBossPortal()
{
	if (bSandbox)
	{
		FightSandboxBoss();
		return;
	}
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || GS->StagePhase != EDuckStagePhase::Exploring || GetWorldTimerManager().IsTimerActive(PortalCountdownHandle)) return;
	StageEvents->EndStage();

	StageChestPrice = DuckScaling::ComputeChestCost(GetDefault<ADuckLootChest>()->BaseGoldCost, GS->ThreatLevel);
	GS->StagePhase = EDuckStagePhase::PortalCountdown;
	GS->OnRep_StageLighting();
	GS->SetStageBanner(ADuckBossCharacter::GetStageBossTitle(GS->StageIndex),
		ADuckBossCharacter::GetStageBossHint(GS->StageIndex), 2.5f);

	if (WorldBuilder) WorldBuilder->CloseStageRifts();
	if (ThreatDirector)
	{
		ThreatDirector->SetDirectorPaused(true);
	}

	const float Delay = GS->PartySize > 1 ? 5.f : 2.f;
	BeginRiftCountdown(Delay);
	if (ADuckArrival::IsWanted()) GS->Travel.Leave = GS->GetServerWorldTimeSeconds() + Delay;
	GetWorldTimerManager().SetTimer(PortalCountdownHandle, this, &ADuckGameMode::TeleportPartyToBossArena, Delay, false);
}

void ADuckGameMode::SetRiftOpener(const APawn* Opener)
{
	RiftOpener = Opener && Opener->GetPlayerState() ? Opener->GetPlayerState()->GetPlayerName() : FString();
}

void ADuckGameMode::BeginRiftCountdown(float Seconds)
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || GS->PartySize <= 1) return;
	GS->RiftOpenedBy = RiftOpener;
	GS->RiftDepartServerTime = GS->GetServerWorldTimeSeconds() + Seconds;
}

void ADuckGameMode::ClearRiftCountdown()
{
	RiftOpener.Reset();
	if (ADuckGameState* GS = GetGameState<ADuckGameState>())
	{
		GS->Travel.Leave = 0.f;
		GS->RiftOpenedBy.Reset();
		GS->RiftDepartServerTime = 0.f;
	}
}

void ADuckGameMode::LeaveRealm(void (ADuckGameMode::*Go)())
{
	if (!ADuckArrival::IsWanted())
	{
		(this->*Go)();
		return;
	}
	GetGameState<ADuckGameState>()->Travel.Leave = GetWorld()->GetGameState()->GetServerWorldTimeSeconds() + ADuckArrival::LeaveSeconds;
	GetWorldTimerManager().SetTimer(PortalCountdownHandle, this, Go, ADuckArrival::LeaveSeconds, false);
}

void ADuckGameMode::NoteArrival(bool bFilm)
{
	auto* GS = GetGameState<ADuckGameState>();
	GS->Travel = FDuckRealmTravel();
	if (!ADuckArrival::IsWanted() || !WorldBuilder) return;
	GS->Travel.Arrive = FMath::Max(0.001f, float(GS->GetServerWorldTimeSeconds()));
	GS->Travel.bFilm = bFilm;
	GS->Travel.LayoutSeed = WorldBuilder->StageLayoutSeed;
}

void ADuckGameMode::TeleportPartyToBossArena()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || !WorldBuilder) return;
	ClearRiftCountdown();

	if (ThreatDirector)
	{
		ThreatDirector->ClearAllNonBossEnemies();
	}

	GS->StagePhase = EDuckStagePhase::BossFight;
	GS->OnRep_StageLighting();
	RemoveTotemPole();
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It)
	{
		if (It->GetPawn() && !It->IsDowned()) It->BeginBossFight();
	}
	const FVector ArenaCenter = WorldBuilder->BossArenaCenter;

	int32 PlayerIdx = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (!Player) continue;

		const float OffsetY = (PlayerIdx % 2 ? 1.f : -1.f) * ((PlayerIdx + 1) / 2) * 180.f;
		const FVector Dest = WorldBuilder->GetIslandEntryPoint(ArenaCenter) + FVector(0.f, OffsetY, 0.f);
		Player->GetCharacterMovement()->StopMovementImmediately();
		// The rift heals nobody. Who is down stays down until the boss is beaten, and their totem waits by the way in.
		if (Player->IsDead()) Player->CarryFallen(Dest);
		else Player->SetActorLocation(Dest, false, nullptr, ETeleportType::TeleportPhysics);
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
	if (ADuckBossCharacter* Boss = GetWorld()->SpawnActor<ADuckBossCharacter>(ADuckBossCharacter::GetStageBossClass(GS->StageIndex), ArenaCenter + FVector(300.f, 0.f, 120.f), FRotator(0.f, 180.f, 0.f), Params))
	{
		Boss->InitBossForStage(GS->StageIndex, GS->ThreatLevel, ArenaCenter);
		ActiveBoss = Boss;
		BossFilmDone.Reset();
		GS->BossFilmServerTime = 0.f;
		GetWorldTimerManager().ClearTimer(BossFilmHandle);
		if (auto* King = Cast<ADuckCrowKing>(Boss); King && ADuckBossFilm::IsWanted())
		{
			King->Hold();
			GS->BossFilmServerTime = GS->GetServerWorldTimeSeconds();
			GetWorldTimerManager().SetTimer(BossFilmHandle, this, &ADuckGameMode::EndBossFilm, ADuckBossFilm::Length, false);
		}
	}
	if (!bSandbox) NoteArrival(false);
}

void ADuckGameMode::NoteBossFilmDone(ADuckPlayerController* Player)
{
	const auto* GS = GetGameState<ADuckGameState>();
	if (!Player || !GS || GS->BossFilmServerTime <= 0.f) return;
	BossFilmDone.Add(Player);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* Other = Cast<ADuckPlayerController>(It->Get());
		if (Other && Other->GetPawn() && !BossFilmDone.Contains(Other)) return;
	}
	EndBossFilm();
}

void ADuckGameMode::EndBossFilm()
{
	GetWorldTimerManager().ClearTimer(BossFilmHandle);
	auto* GS = GetGameState<ADuckGameState>();
	if (!GS || GS->BossFilmServerTime <= 0.f) return;
	const bool bSeen = GS->GetServerWorldTimeSeconds() - GS->BossFilmServerTime > ADuckBossFilm::Length - .3f;
	GS->BossFilmServerTime = 0.f;
	if (auto* King = Cast<ADuckCrowKing>(ActiveBoss.Get())) King->Release(bSeen);
}

void ADuckGameMode::OnBossDefeated(const FVector& BossDeathLocation)
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!GS || !Reg || GS->StagePhase != EDuckStagePhase::BossFight) return;
	if (bSandbox)
	{
		// The stage is not cleared and nothing is won. He falls, then the hero goes back.
		GS->SetStageBanner(TEXT("You beat ") + ADuckBossCharacter::GetStageBossTitle(GS->StageIndex), TEXT("Back to the sandbox in a moment"), 4.f);
		GetWorldTimerManager().SetTimer(PortalCountdownHandle, this, &ADuckGameMode::EndSandboxBoss, 4.f, false);
		return;
	}

	GS->StagePhase = EDuckStagePhase::StageCleared;
	const bool bFinale = DuckCampaign::IsFinale(GS->StageIndex);
	if (bFinale) GS->EndingServerTime = GS->GetServerWorldTimeSeconds() + ADuckEnding::Prelude;
	GS->OnRep_StageLighting();
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It) It->CreditBoss(DuckCampaign::Stage(GS->StageIndex), GS->PartySize > 1);
	FVector LootPlace = BossDeathLocation;
	if (bFinale)
	{
		// Everyone watches the ending from the foot of the egg, so the reward waits there as well.
		GetWorldTimerManager().SetTimer(EndingHandle, this, &ADuckGameMode::GatherPartyForEnding, ADuckEnding::Prelude + 0.15f, false);
		if (ThreatDirector) ThreatDirector->ClearAllNonBossEnemies();
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->IsDead()) It->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Invulnerable, ADuckEnding::Prelude + ADuckEnding::Length + 1.f, 1.f);
		}
		if (WorldBuilder)
		{
			LootPlace = WorldBuilder->BossArenaCenter + ADuckEnding::GetPartyPlace() + FVector(380., 0., 0.);
			LootPlace.Z = WorldBuilder->SampleGroundZ(FVector2D(LootPlace), LootPlace.Z - 140.f);
		}
		GS->BannerExpireServerTime = 0.f;
	}
	else
	{
		GS->SetStageBanner(TEXT("You beat ") + ADuckBossCharacter::GetStageBossTitle(GS->StageIndex),
			TEXT("Claim your loot, then take the rift to Duck Haven"), 6.f);
	}

	// One relic for each player, and gold.
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	const int32 RelicCount = DuckParty::RewardRelics(1, GS->PartySize);
	for (int32 i = 0; i < RelicCount; ++i)
	{
		if (UDuckRelicData* Relic = Reg->RollRelic(DuckBalance::RelicRules().BossChances))
		{
			if (ADuckLootPickup* P = GetWorld()->SpawnActor<ADuckLootPickup>(LootPlace + (bFinale ? FVector(0.f, (i - (RelicCount - 1) * 0.5f) * 360.f, 60.f) : FVector((i - (RelicCount - 1) * 0.5f) * 180.f, 0.f, 60.f)), FRotator::ZeroRotator, Params))
			{
				P->InitAsRelic(Relic);
			}
		}
	}
	if (ADuckLootPickup* Gold = GetWorld()->SpawnActor<ADuckLootPickup>(LootPlace + FVector(0.f, bFinale ? 0.f : -95.f, 60.f), FRotator::ZeroRotator, Params))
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

void ADuckGameMode::GatherPartyForEnding()
{
	const ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || !WorldBuilder || GS->StagePhase != EDuckStagePhase::StageCleared || GS->EndingServerTime <= 0.f) return;
	const FVector Middle = WorldBuilder->BossArenaCenter + ADuckEnding::GetPartyPlace();
	int32 Lane = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It, ++Lane)
	{
		ADuckPlayerCharacter* Player = *It;
		FVector Dest = Middle + FVector(0.f, (Lane % 2 ? 1.f : -1.f) * ((Lane + 1) / 2) * 190.f, 0.f);
		Dest.Z = WorldBuilder->SampleGroundZ(FVector2D(Dest), Dest.Z - 140.f) + 115.f;
		Player->GetCharacterMovement()->StopMovementImmediately();
		// Nobody misses the end of the story.
		if (Player->IsDead()) Player->ReviveAtLocation(Dest - FVector::UpVector * 100.f);
		Player->SetActorLocationAndRotation(Dest, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* Controller = Player->GetController())
		{
			Controller->SetControlRotation(FRotator(8.f, 0.f, 0.f));
			Controller->ClientSetRotation(FRotator(8.f, 0.f, 0.f), true);
		}
	}
}

void ADuckGameMode::LoopWithoutBoss()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || bSandbox || GS->StagePhase != EDuckStagePhase::Exploring || !DuckCampaign::IsFinale(GS->StageIndex) ||
		GetWorldTimerManager().IsTimerActive(PortalCountdownHandle)) return;
	StageChestPrice = DuckScaling::ComputeChestCost(GetDefault<ADuckLootChest>()->BaseGoldCost, GS->ThreatLevel);
	if (GS->PartySize <= 1)
	{
		LeaveRealm(&ADuckGameMode::LeaveWithoutBoss);
		return;
	}
	if (WorldBuilder) WorldBuilder->CloseStageRifts();
	BeginRiftCountdown(5.f);
	if (ADuckArrival::IsWanted()) GS->Travel.Leave = GS->GetServerWorldTimeSeconds() + 5.f;
	GetWorldTimerManager().SetTimer(PortalCountdownHandle, this, &ADuckGameMode::LeaveWithoutBoss, 5.f, false);
}

void ADuckGameMode::LeaveWithoutBoss()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	// The party may have fallen during the countdown.
	if (!GS || GS->StagePhase != EDuckStagePhase::Exploring) return;
	GS->StagePhase = EDuckStagePhase::StageCleared;
	EnterHaven();
}

void ADuckGameMode::AdvanceToNextStage()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || bSandbox) return;
	// Already on the way
	if (GetWorldTimerManager().IsTimerActive(PortalCountdownHandle)) return;
	if (GS->StagePhase == EDuckStagePhase::Haven)
	{
		LeaveRealm(&ADuckGameMode::EnterNextStage);
		return;
	}
	if (GS->StagePhase != EDuckStagePhase::StageCleared) return;
	if (GS->PartySize <= 1)
	{
		LeaveRealm(&ADuckGameMode::EnterHaven);
		return;
	}
	// Leave teammates time to pick up their boss loot.
	BeginRiftCountdown(8.f);
	if (ADuckArrival::IsWanted()) GS->Travel.Leave = GS->GetServerWorldTimeSeconds() + 8.f;
	GetWorldTimerManager().SetTimer(PortalCountdownHandle, this, &ADuckGameMode::EnterHaven, 8.f, false);
}

void ADuckGameMode::EnterNextStage()
{
	const auto* GS = GetGameState<ADuckGameState>();
	if (GS && GS->StagePhase == EDuckStagePhase::Haven) StartStage(GS->StageIndex + 1);
}

void ADuckGameMode::EnterHaven()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || GS->StagePhase != EDuckStagePhase::StageCleared) return;
	StageEvents->EndStage();
	ClearRiftCountdown();
	if (StageChestPrice <= 0)
	{
		StageChestPrice = DuckScaling::ComputeChestCost(GetDefault<ADuckLootChest>()->BaseGoldCost, GS->ThreatLevel);
	}
	ThreatDirector->SetDirectorPaused(true);
	ThreatDirector->ClearAllNonBossEnemies();
	StageThemeComponent->SetActiveTheme(nullptr);
	if (WorldBuilder)
	{
		// The stage left behind must not open its boss gate or its rift while everyone is away.
		if (WorldBuilder->NextStagePortal) WorldBuilder->NextStagePortal->SetPortalActive(false);
		WorldBuilder->CloseStageRifts();
	}

	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It) It->GetHaven()->BeginVisit(StageChestPrice);

	GS->StagePhase = EDuckStagePhase::Haven;
	GS->EndingServerTime = 0.f;
	GS->BossFilmServerTime = 0.f;
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It) It->CountHavenVisit();
	GS->ActiveThemeName = TEXT("Duck Haven");
	GS->ActiveThemeDesc = TEXT("A quiet island between the stages");
	GS->ActiveThemeColor = FLinearColor(1.f, 0.78f, 0.25f);
	GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);
	GS->SetStageBanner(TEXT("Duck Haven"), TEXT("Spend your Duck Power, then take the Rift to the next stage"), 5.f);
	GS->OnRep_StageLighting();
	Haven->Open(GS->StageIndex);

	int32 Lane = 0;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It) MoveToHaven(*It, Lane++);
	NoteArrival(false);
}

void ADuckGameMode::MoveToHaven(ADuckPlayerCharacter* Player, int32 Lane)
{
	if (!Player) return;
	const FVector Dest = ADuckHaven::GetEntry() + FVector(0.f, (Lane % 2 ? 1.f : -1.f) * ((Lane + 1) / 2) * 170.f, 0.f);
	Player->GetCharacterMovement()->StopMovementImmediately();
	if (Player->IsDead())
	{
		Player->ReviveAtLocation(Dest - FVector::UpVector * 100.f);
	}
	Player->SetActorLocationAndRotation(Dest, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Controller = Player->GetController())
	{
		const FRotator Facing(-6.f, 0.f, 0.f);
		Controller->SetControlRotation(Facing);
		Controller->ClientSetRotation(Facing, true);
	}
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
			if (IsParty()) Ctrl->ClientSetRotation(InwardRot, true);
		}

		if (UDuckAbilitySystemComponent* ASC = Player->GetDuckASC())
		{
			// The film first, then a moment to look around
			ASC->ApplyTimedTagEffect(DuckTags::State_Invulnerable, ADuckArrival::IsWanted() ? ADuckArrival::Length + 2.7f : 3.5f, 1.0f);
		}

		Idx++;
	}
}

void ADuckGameMode::CheckTeamWipe()
{
	ADuckGameState* GS = GetGameState<ADuckGameState>();
	if (!GS || (IsParty() && (!IsRunInProgress() || GS->StagePhase == EDuckStagePhase::TeamWipe))) return;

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
		if (IsParty())
		{
			// A pending rift would otherwise still take the party along after the defeat.
			GetWorldTimerManager().ClearTimer(PortalCountdownHandle);
			ClearRiftCountdown();
		}
		if (GS->StagePhase != EDuckStagePhase::TeamWipe) FinishRun(false);
		GS->StagePhase = EDuckStagePhase::TeamWipe;
		// Next tick: an event enemy may have landed the last blow and is still inside its attack.
		GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			const auto* State = GetGameState<ADuckGameState>();
			if (State && State->StagePhase == EDuckStagePhase::TeamWipe) StageEvents->EndStage();
		}));
		GS->OnRep_StageLighting();
		GS->SetStageBanner(TEXT("You fell"), bSandbox ? TEXT("Press [F6] to try again") : TEXT("Press [F6] to try again, or [Home] for the main menu"), 30.f);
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

	ClearRunSummary();
	StageEvents->EndStage();
	// A new run like after Embark, with the same champions: no relics, no item, no gold, level 1.
	for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It) ResetForNewRun(**It, It->GetSelectedClass());
	RunId = FGuid::NewGuid();
	bAssistedRun = bOldMapsRun;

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
	if (Playtest)
	{
		StartPlaytestStage();
		// It keeps the current stage when that is the one to test.
		const auto* State = GetGameState<ADuckGameState>();
		if (State && State->StagePhase == EDuckStagePhase::Exploring && !StageEvents->IsStageOpen()) StageEvents->BeginStage(State->StageIndex);
	}
	else StartStage(1);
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
