#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckCommsComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Stage/DuckStageEvents.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "World/DuckReviveTotem.h"
#include "World/DuckRiskShrine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckCommsTest, "Duck.Comms",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Pings and emotes through the real keys, with three stand-in teammates for the pictures. Networking is covered by Duck.CoopQA. */
bool FDuckCommsTest::RunTest(const FString& Parameters)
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
	auto* HUD = PC ? Cast<ADuckHUD>(PC->GetHUD()) : nullptr;
	const auto* Registry = UDuckContentRegistry::Get(World);
	if (!Mode || !State || !HUD || !Registry) return false;
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);

	// --- Rules that need no world ---
	FDuckCommsLimiter Limit;
	TestTrue(TEXT("Three in a row are fine"), Limit.Allow(10.) && Limit.Allow(10.1) && Limit.Allow(10.2));
	TestFalse(TEXT("The fourth within two seconds is refused"), Limit.Allow(11.9));
	TestTrue(TEXT("Room again after two seconds"), Limit.Allow(12.01));
	TestFalse(TEXT("But only for one"), Limit.Allow(12.05));

	PC->ResetKeybindsToDefault();
	TMap<FKey, int32> Uses;
	TMap<FString, int32> PadUses;
	for (int32 I = 0; I < static_cast<int32>(EDuckBindableAction::MAX); ++I)
	{
		++Uses.FindOrAdd(PC->GetBoundKey(static_cast<EDuckBindableAction>(I)));
		++PadUses.FindOrAdd(ADuckPlayerController::GetGamepadBindLabel(static_cast<EDuckBindableAction>(I)));
	}
	TestEqual(TEXT("Every action has its own key"), Uses.Num(), static_cast<int32>(EDuckBindableAction::MAX));
	TestEqual(TEXT("Every action has its own pad button"), PadUses.Num(), static_cast<int32>(EDuckBindableAction::MAX));
	TestEqual(TEXT("Ping key"), PC->GetBoundKeyLabel(EDuckBindableAction::Ping), FString(TEXT("MMB")));
	TestEqual(TEXT("Emote key"), PC->GetBoundKeyLabel(EDuckBindableAction::Emote), FString(TEXT("T")));
	{
		// A player who already uses T from before this update keeps it.
		const FString Ini = GGameUserSettingsIni;
		GConfig->SetString(TEXT("Duck.Keybinds"), TEXT("Special"), TEXT("T"), Ini);
		GConfig->RemoveKey(TEXT("Duck.Keybinds"), TEXT("Emote"), Ini);
		PC->LoadOptions();
		TestTrue(TEXT("An old binding on T survives"), PC->GetBoundKey(EDuckBindableAction::Special) == EKeys::T);
		TestTrue(TEXT("The new action moves aside"), PC->GetBoundKey(EDuckBindableAction::Emote) == EKeys::G);
		PC->ResetKeybindsToDefault();
	}

	Mode->StartSinglePlayerRun(0);
	Mode->ThreatDirector->SetDirectorPaused(true);
	Mode->ThreatDirector->ClearAllNonBossEnemies();

	struct FScene
	{
		FVector Home = FVector::ZeroVector;
		FVector Ahead = FVector::ForwardVector;
		TWeakObjectPtr<ADuckEnemyCharacter> Enemy;
		TWeakObjectPtr<ADuckLootChest> Chest;
		TWeakObjectPtr<ADuckRiskShrine> Shrine;
		TWeakObjectPtr<ADuckReviveTotem> Totem;
		TArray<TWeakObjectPtr<ADuckPlayerState>> Mates;
		TArray<TWeakObjectPtr<ADuckPlayerCharacter>> Bodies;
		TWeakObjectPtr<ACameraActor> Camera;
		FRotator Look = FRotator::ZeroRotator;
	};
	const TSharedRef<FScene> Scene = MakeShared<FScene>();
	auto GetHero = [PC]() { return CastChecked<ADuckPlayerCharacter>(PC->GetPawn()); };
	auto Comms = [PC]() { return PC->GetPlayerState<ADuckPlayerState>()->GetComms(); };
	auto Step = [this](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto Shot = [&, this](float Delay, const FString& Name)
	{
		const FString Path = Output / Name + TEXT(".png");
		Step(Delay, [Path]() { FScreenshotRequest::RequestScreenshot(Path, true, false); });
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Path]() { return IFileManager::Get().FileSize(*Path) > 0; },
			[this, Path]() { AddError(TEXT("Missing screenshot ") + Path); return true; }, 10.f));
	};
	auto Key = [PC](const FKey& Which, bool bDown) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Which, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f)); };
	auto Tap = [&](const FKey& Which, float Delay = 0.06f)
	{
		Step(Delay, [=]() { Key(Which, true); });
		Step(0.05f, [=]() { Key(Which, false); });
	};
	auto Mouse = [PC](float X, float Y)
	{
		for (const auto& Axis : { TPair<FKey, float>(EKeys::MouseX, X), TPair<FKey, float>(EKeys::MouseY, Y) })
		{
			PC->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Axis.Key, Axis.Value, 0.016f, 1, 0));
		}
	};
	auto LookAt = [PC](const AActor* Target)
	{
		// Called a few times in a row: the camera swings around the hero as it turns.
		const auto* Hero = CastChecked<ADuckPlayerCharacter>(PC->GetPawn());
		PC->SetControlRotation((UDuckCommsComponent::GetPingBox(Target).GetCenter() - Hero->FollowCamera->GetComponentLocation()).Rotation());
	};
	auto Ground = [World](const FVector& Spot)
	{
		FHitResult Hit;
		return World->LineTraceSingleByObjectType(Hit, Spot + FVector(0., 0., 220.), Spot - FVector(0., 0., 1500.), FCollisionObjectQueryParams(ECC_WorldStatic)) ? FVector(Hit.ImpactPoint) : Spot;
	};
	auto SetPing = [World](ADuckPlayerState* Sender, EDuckPing Kind, AActor* Target, const FVector& Spot)
	{
		// What a client would have received
		FDuckPing* Ping = CastFieldChecked<FStructProperty>(UDuckCommsComponent::StaticClass()->FindPropertyByName(TEXT("Ping")))->ContainerPtrToValuePtr<FDuckPing>(Sender->GetComms());
		FString Name;
		EDuckPing Found = Kind;
		if (Target) UDuckCommsComponent::Classify(Target, Found, Name);
		Ping->bLive = true;
		Ping->Kind = Kind;
		Ping->Target = Target;
		Ping->Location = Target ? UDuckCommsComponent::GetPingAnchor(Target) : Spot;
		Ping->Name = Name;
		Ping->StartServerTime = World->GetGameState()->GetServerWorldTimeSeconds();
	};
	auto CallServer = [Comms](const TCHAR* Function, void* Params) { Comms()->ProcessEvent(Comms()->FindFunctionChecked(Function), Params); };
	struct FPingParams { AActor* Target; FVector_NetQuantize Point; };

	// --- A small stage: one of everything ---
	Step(1.5f, [=, this]()
	{
		State->BannerExpireServerTime = 0.f;
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		Mode->StageEvents->EndStage();	// No rival either
		auto* Hero = GetHero();
		Scene->Home = Hero->GetActorLocation();
		Scene->Ahead = Hero->GetActorForwardVector();
		const FVector Side = Hero->GetActorRightVector();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FRotator Back = (-Scene->Ahead).Rotation();
		auto Put = [&](double X, double Y) { return Ground(Scene->Home + Scene->Ahead * X + Side * Y); };
		Scene->Enemy = World->SpawnActor<ADuckEnemyCharacter>(Put(600., 330.) + FVector(0., 0., 100.), Back, Params);
		Scene->Enemy->InitializeEnemy(Registry->GetAllEnemies()[0], 1.f, EDuckEliteAffix::Blazing);
		Scene->Enemy->GetCharacterMovement()->DisableMovement();
		if (AController* Brain = Scene->Enemy->GetController()) Brain->UnPossess();
		// A target only: its attacks would kill the stand-ins, and a wipe ends all talk.
		Scene->Enemy->DetachFromControllerPendingDestroy();
		Scene->Enemy->SetActorTickEnabled(false);
		Scene->Chest = World->SpawnActor<ADuckLootChest>(Put(520., -150.), Back, Params);
		Scene->Shrine = World->SpawnActor<ADuckRiskShrine>(Put(660., -390.), Back, Params);

		EDuckPing Kind = EDuckPing::Go;
		FString Name;
		auto Is = [&](const AActor* Actor, EDuckPing Wanted, const TCHAR* WantedName)
		{
			const bool bFound = UDuckCommsComponent::Classify(Actor, Kind, Name);
			TestTrue(FString::Printf(TEXT("%s is recognised as %s (%s)"), *GetNameSafe(Actor), WantedName, *Name), bFound && Kind == Wanted && Name.Contains(WantedName));
		};
		Is(Scene->Enemy.Get(), EDuckPing::Danger, TEXT("Blazing"));
		Is(Scene->Chest.Get(), EDuckPing::Loot, TEXT("Chest"));
		Is(Scene->Shrine.Get(), EDuckPing::Interact, TEXT("Blood Shrine"));
		auto* Gold = World->SpawnActor<ADuckLootPickup>(Put(-900., 0.), Back, Params);
		Gold->InitAsGold(5);
		Is(Gold, EDuckPing::Loot, TEXT("Gold"));
		Gold->SetActorHiddenInGame(true);
		TestFalse(TEXT("Hidden things cannot be pinged"), UDuckCommsComponent::Classify(Gold, Kind, Name));
		Gold->Destroy();
		auto* Station = World->SpawnActor<ADuckCraftingStation>(Put(-900., 300.), Back, Params);
		Is(Station, EDuckPing::Interact, TEXT("Forge"));
		Station->Destroy();
		for (TActorIterator<ADuckBossPortal> It(World); It; ++It)
		{
			if (It->bPortalActive && !It->IsHidden()) Is(*It, EDuckPing::Interact, TEXT("Rift"));
		}
		TestFalse(TEXT("The hero is not a target"), UDuckCommsComponent::Classify(Hero, Kind, Name));
		TestFalse(TEXT("Nothing is not a target"), UDuckCommsComponent::Classify(nullptr, Kind, Name));
	});

	// --- Pings through the middle mouse button ---
	auto PingAt = [&](TFunction<AActor*()> Target, EDuckPing Kind, const TCHAR* Name)
	{
		for (int32 I = 0; I < 3; ++I) Step(0.25f, [=]() { LookAt(Target()); });
		Tap(EKeys::MiddleMouseButton, 0.1f);
		Step(0.1f, [=, this]()
		{
			const FDuckPing* Ping = Comms()->GetPing();
			TestTrue(FString::Printf(TEXT("The key pings the %s"), Name), Ping && Ping->Kind == Kind && Ping->Target == Target() && !Ping->Name.IsEmpty());
		});
		Shot(0.5f, FString::Printf(TEXT("1-ping-%s"), Name));
	};
	PingAt([=]() { return Scene->Enemy.Get(); }, EDuckPing::Danger, TEXT("danger"));
	PingAt([=]() { return Scene->Chest.Get(); }, EDuckPing::Loot, TEXT("loot"));
	Step(0.05f, [=, this]() { Scene->Chest->bIsOpened = true; });
	Step(0.3f, [=, this]()
	{
		TestNull(TEXT("The ping goes when the chest is opened"), Comms()->GetPing());
		Scene->Chest->bIsOpened = false;
	});
	PingAt([=]() { return Scene->Shrine.Get(); }, EDuckPing::Interact, TEXT("interact"));
	for (int32 I = 0; I < 3; ++I) Step(0.25f, [=]()
	{
		const FVector Spot = Ground(Scene->Home + Scene->Ahead * 150. + FVector::CrossProduct(FVector::UpVector, Scene->Ahead) * 750.);
		PC->SetControlRotation((Spot - GetHero()->FollowCamera->GetComponentLocation()).Rotation());
	});
	Tap(EKeys::MiddleMouseButton, 0.4f);
	Step(0.1f, [=, this]()
	{
		const FDuckPing* Ping = Comms()->GetPing();
		TestTrue(TEXT("Bare ground is a plain ping"), Ping && Ping->Kind == EDuckPing::Go && !Ping->Target && Ping->Name.IsEmpty());
	});
	Shot(0.5f, TEXT("1-ping-go"));
	Step(3.6f, [=, this]() { TestNotNull(TEXT("Still up after four seconds"), Comms()->GetPing()); });
	Step(2.4f, [=, this]() { TestNull(TEXT("Gone after six"), Comms()->GetPing()); });
	Step(0.1f, [=]() { PC->SetControlRotation(FRotator(80., PC->GetControlRotation().Yaw, 0.)); });
	Tap(EKeys::MiddleMouseButton, 0.4f);
	Step(0.1f, [=, this]() { TestNull(TEXT("The sky is not a place"), Comms()->GetPing()); });

	// --- What the server refuses ---
	Step(2.2f, [=, this]()
	{
		PC->SetControlRotation(Scene->Ahead.Rotation());
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Buried = World->SpawnActor<ADuckLootChest>(Ground(Scene->Home) - FVector(0., 0., 900.), FRotator::ZeroRotator, Params);
		FPingParams Cheat{ Buried, FVector_NetQuantize(Scene->Home) };
		CallServer(TEXT("ServerPing"), &Cheat);
		const FDuckPing* Ping = Comms()->GetPing();
		TestTrue(TEXT("A target out of sight gives nothing away"), Ping && Ping->Kind == EDuckPing::Go && !Ping->Target && Ping->Name.IsEmpty());
		Buried->Destroy();
		const uint8 Serial = Ping ? Ping->Serial : 0;
		FPingParams Far{ nullptr, FVector_NetQuantize(Scene->Home + FVector(90000., 0., 0.)) };
		CallServer(TEXT("ServerPing"), &Far);
		TestTrue(TEXT("Too far away is ignored"), Comms()->GetPing() && Comms()->GetPing()->Serial == Serial);
	});
	Step(2.2f, [=, this]()
	{
		uint8 Bad = 200;
		float Age;
		CallServer(TEXT("ServerEmote"), &Bad);
		TestTrue(TEXT("Unknown emotes are ignored"), Comms()->GetEmote(Age) == EDuckEmote::MAX);
		uint8 Wave = 1, Dance = 2;
		for (int32 I = 0; I < 3; ++I) CallServer(TEXT("ServerEmote"), &Wave);
		CallServer(TEXT("ServerEmote"), &Dance);
		TestTrue(TEXT("The server drops the fourth emote"), Comms()->GetEmote(Age) == EDuckEmote::Wave);
	});

	// --- The wheel ---
	Step(2.9f, [=]() { Scene->Look = PC->GetControlRotation(); Key(EKeys::T, true); });
	Shot(0.4f, TEXT("2-wheel-open"));
	Step(0.1f, [=, this]()
	{
		TestTrue(TEXT("Holding the key opens the wheel"), PC->IsEmoteWheelOpen());
		TestTrue(TEXT("Nothing is chosen yet"), PC->GetWheelEmote() == EDuckEmote::MAX);
		Mouse(400.f, 0.f);
	});
	Step(0.2f, [=, this]()
	{
		TestTrue(TEXT("Right is Dance"), PC->GetWheelEmote() == EDuckEmote::Dance);
		TestTrue(TEXT("The camera rests"), PC->GetControlRotation().Equals(Scene->Look, 0.01f));
	});
	Shot(0.05f, TEXT("2-wheel-pick"));
	Step(0.1f, [=]() { Key(EKeys::T, false); });
	Step(0.15f, [=, this]()
	{
		float Age;
		TestTrue(TEXT("Letting go sends it"), !PC->IsEmoteWheelOpen() && Comms()->GetEmote(Age) == EDuckEmote::Dance);
		TestTrue(TEXT("The hero dances"), GetHero()->IsEmoting());
		GetHero()->MulticastPlayAnimAction(EDuckAnimAction::MeleeSwing1, 0.2f);
	});
	Step(0.1f, [=, this]() { TestFalse(TEXT("An attack ends the gesture"), GetHero()->IsEmoting()); });
	Tap(EKeys::T, 2.8f);
	Step(0.1f, [=, this]()
	{
		float Age;
		TestTrue(TEXT("A tap repeats the last one"), Comms()->GetEmote(Age) == EDuckEmote::Dance);
	});
	Step(2.8f, [=]() { Key(EKeys::T, true); });
	Step(0.4f, [=]() { Key(EKeys::T, false); });
	Step(0.1f, [=, this]()
	{
		float Age;
		TestTrue(TEXT("Letting go in the middle sends nothing"), Comms()->GetEmote(Age) == EDuckEmote::MAX);
	});
	Step(0.1f, [=]() { Key(EKeys::Gamepad_DPad_Down, true); });
	Step(0.3f, [=, this]() { TestTrue(TEXT("The pad opens the wheel"), PC->IsEmoteWheelOpen()); });
	Step(0.1f, [=]() { Key(EKeys::Gamepad_DPad_Down, false); });

	// --- No conflicts with menus and overlays ---
	auto Quiet = [&](const TCHAR* Where)
	{
		Tap(EKeys::T, 0.1f);
		Tap(EKeys::MiddleMouseButton, 0.05f);
		Step(0.1f, [=, this]()
		{
			float Age;
			TestTrue(FString::Printf(TEXT("Pings and emotes stay quiet in %s"), Where), !Comms()->GetPing() && Comms()->GetEmote(Age) == EDuckEmote::MAX && !PC->IsEmoteWheelOpen());
		});
	};
	Step(0.1f, [=]() { Key(EKeys::T, true); });
	Step(0.3f, [=]() { Mouse(400.f, 0.f); });
	Step(0.1f, [=]() { Key(EKeys::Tab, true); });
	Step(0.15f, [=, this]() { TestTrue(TEXT("Tab closes the wheel"), PC->bShowInventoryOverlay && !PC->IsEmoteWheelOpen()); });
	Step(0.05f, [=]() { Key(EKeys::T, false); });
	Quiet(TEXT("the dashboard"));
	Step(0.05f, [=]() { Key(EKeys::Tab, false); });
	Tap(EKeys::C, 0.1f);
	Quiet(TEXT("the class menu"));
	Tap(EKeys::C, 0.1f);
	Step(0.1f, [=]() { PC->OpenOptionsFromMenu(EDuckMenuScreen::None); PC->ActiveOptionsTab = 1; });
	Quiet(TEXT("Options"));
	Shot(0.3f, TEXT("5-controls"));
	Step(0.1f, [=]() { PC->BeginRebind(EDuckBindableAction::Emote); });
	Shot(0.2f, TEXT("5-controls-rebind"));
	Tap(EKeys::R, 0.1f);
	Step(0.1f, [=, this]()
	{
		TestTrue(TEXT("Emote moved to R"), PC->GetBoundKey(EDuckBindableAction::Emote) == EKeys::R);
		TestTrue(TEXT("Special took T in exchange"), PC->GetBoundKey(EDuckBindableAction::Special) == EKeys::T);
		PC->LoadOptions();
		TestTrue(TEXT("The new key is saved"), PC->GetBoundKey(EDuckBindableAction::Emote) == EKeys::R);
		PC->ResetKeybindsToDefault();
		PC->CloseMenusToGameplay();
	});

	// --- A party of four ---
	Step(0.6f, [=]()
	{
		const TCHAR* Names[] = { TEXT("Mira"), TEXT("Ash"), TEXT("Fitzgerald") };
		const FVector Side = FVector::CrossProduct(FVector::UpVector, Scene->Ahead);
		const FVector Spots[] = { Scene->Ahead * 430. + Side * 150., Scene->Ahead * 420. - Side * 330., Scene->Ahead * -1500. };
		for (int32 I = 0; I < 3; ++I)
		{
			auto* Mate = World->SpawnActor<ADuckPlayerState>();
			Mate->SetPlayerName(Names[I]);
			Mate->SetPlayerId(9000 + I);
			Mate->SelectCharacterClass(Registry->GetClassByIndex(I + 1));
			Scene->Mates.Add(Mate);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Body = World->SpawnActor<ADuckPlayerCharacter>(Ground(Scene->Home + Spots[I]) + FVector(0., 0., 95.), (-Scene->Ahead).Rotation(), Params);
			Body->SetPlayerState(Mate);
			Body->OnRep_PlayerState();
			Body->RefreshVisualsFromClass();
			Body->GetCharacterMovement()->DisableMovement();
			Scene->Bodies.Add(Body);
		}
		PC->PlayerState->SetPlayerName(TEXT("Robin"));
		PC->GetPlayerState<ADuckPlayerState>()->SetPartyHost(true);
		FDuckPartyView View;
		View.bInParty = View.bHost = true;
		HUD->PartyPreview = View;
		PC->SetControlRotation(FRotator(-9., Scene->Ahead.Rotation().Yaw, 0.));
	});
	Step(1.f, [=]()
	{
		Scene->Totem = nullptr;
		SetPing(Scene->Mates[0].Get(), EDuckPing::Danger, Scene->Enemy.Get(), FVector::ZeroVector);
		SetPing(Scene->Mates[1].Get(), EDuckPing::Loot, Scene->Chest.Get(), FVector::ZeroVector);
		SetPing(Scene->Mates[2].Get(), EDuckPing::Interact, Scene->Shrine.Get(), FVector::ZeroVector);
		SetPing(PC->GetPlayerState<ADuckPlayerState>(), EDuckPing::Go, nullptr, Ground(Scene->Home + Scene->Ahead * 1500.));
	});
	Shot(0.6f, TEXT("3-party-pings"));
	Step(0.1f, [=]() { PC->SetControlRotation(FRotator(-9., Scene->Ahead.Rotation().Yaw + 150., 0.)); });
	Shot(0.6f, TEXT("3-party-pings-behind"));
	Step(0.1f, [=, this]()
	{
		const TArray<FBox2D>& Rects = HUD->GetMarkerRectsForTest();
		for (int32 A = 0; A < Rects.Num(); ++A)
		{
			for (int32 B = A + 1; B < Rects.Num(); ++B) TestFalse(TEXT("Markers overlap"), Rects[A].Intersect(Rects[B]));
		}
		TestTrue(TEXT("Pings behind the camera stay on the screen's edge"), Rects.Num() >= 8);
		PC->SetControlRotation(FRotator(-9., Scene->Ahead.Rotation().Yaw, 0.));
	});
	auto Emote = [=](ADuckPlayerState* Player, EDuckEmote Which)
	{
		uint8 Value = static_cast<uint8>(Which);
		Player->GetComms()->ProcessEvent(Player->GetComms()->FindFunctionChecked(TEXT("MulticastEmote")), &Value);
	};
	Step(5.8f, [=]()
	{
		for (const auto& Mate : Scene->Mates)
		{
			CastFieldChecked<FStructProperty>(UDuckCommsComponent::StaticClass()->FindPropertyByName(TEXT("Ping")))->ContainerPtrToValuePtr<FDuckPing>(Mate->GetComms())->bLive = false;
		}
		Emote(PC->GetPlayerState<ADuckPlayerState>(), EDuckEmote::Quack);
		Emote(Scene->Mates[0].Get(), EDuckEmote::Heart);
		Emote(Scene->Mates[1].Get(), EDuckEmote::Laugh);
		Emote(Scene->Mates[2].Get(), EDuckEmote::Angry);
	});
	Shot(0.8f, TEXT("3-party-emotes"));

	// --- A friend goes down ---
	Step(2.4f, [=]() { Scene->Enemy->Destroy(); Scene->Bodies[1]->EnterDownedState(nullptr); });
	Step(0.5f, [=, this]()
	{
		for (TActorIterator<ADuckReviveTotem> It(World); It; ++It) Scene->Totem = *It;
		EDuckPing Kind;
		FString Name;
		TestTrue(TEXT("A downed friend is a call for help"), UDuckCommsComponent::Classify(Scene->Totem.Get(), Kind, Name) && Kind == EDuckPing::Help && Name == TEXT("Ash needs help"));
	});
	PingAt([=]() { return Scene->Totem.Get(); }, EDuckPing::Help, TEXT("help"));
	Step(0.1f, [=]() { Emote(Scene->Mates[1].Get(), EDuckEmote::Cry); PC->SetControlRotation(FRotator(-9., Scene->Ahead.Rotation().Yaw, 0.)); });
	Shot(0.7f, TEXT("3-downed-emote"));

	// --- The gestures, seen from the front ---
	Step(2.5f, [=]()
	{
		HUD->PartyPreview.Reset();
		HUD->bShowHUD = false;
		PC->GetPlayerState<ADuckPlayerState>()->SelectCharacterClass(Registry->GetClassByIndex(1));
		const auto* Hero = GetHero();
		const FVector Eye = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 330. + Hero->GetActorRightVector() * -90. + FVector(0., 0., 55.);
		Scene->Camera = World->SpawnActor<ACameraActor>(Eye, (Hero->GetActorLocation() - Eye).Rotation());
		Scene->Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		Scene->Camera->GetCameraComponent()->SetFieldOfView(60.f);
		PC->SetViewTarget(Scene->Camera.Get());
	});
	for (int32 I = 0; I < UDuckCommsComponent::NumEmotes; ++I)
	{
		Step(2.f, [=]() { Emote(PC->GetPlayerState<ADuckPlayerState>(), static_cast<EDuckEmote>(I)); });
		Shot(0.45f, FString::Printf(TEXT("4-gesture-%d-%s"), I, *FString(UDuckCommsComponent::GetEmoteName(static_cast<EDuckEmote>(I))).Replace(TEXT(" "), TEXT(""))));
	}

	// --- Down, but not silent ---
	Step(2.8f, [=]()
	{
		HUD->bShowHUD = true;
		PC->SetViewTarget(GetHero());
		PC->SetControlRotation(FRotator(80., Scene->Ahead.Rotation().Yaw, 0.));
		GetHero()->EnterDownedState(nullptr);
	});
	Tap(EKeys::T, 0.5f);
	Tap(EKeys::MiddleMouseButton, 0.1f);
	Step(0.2f, [=, this]()
	{
		float Age;
		const auto* Player = PC->GetPlayerState<ADuckPlayerState>();
		TestTrue(TEXT("The hero is down"), Player->IsDowned());
		TestTrue(TEXT("A downed player can emote"), Comms()->GetEmote(Age) != EDuckEmote::MAX);
		TestTrue(TEXT("A downed player pinging nothing calls for help"), Comms()->GetPing() && Comms()->GetPing()->Kind == EDuckPing::Help);
	});
	Shot(0.3f, TEXT("6-self-downed"));
	return true;
}
#endif
