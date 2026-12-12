#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Items/DuckItemData.h"
#include "UI/DuckHUD.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckInteractableInterface.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "AudioDevice.h"
#include "EngineUtils.h"
#include "Sound/SoundBase.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"

ADuckPlayerController::ADuckPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
	bShowMouseCursor = true;
}

void ADuckPlayerController::BuildDefaultEnhancedInput()
{
	if (DefaultIMC) return;

	DefaultIMC = NewObject<UInputMappingContext>(this, TEXT("IMC_DuckDefault"));

	auto MakeAction = [&](const TCHAR* Name, EInputActionValueType ValType) -> UInputAction*
	{
		UInputAction* Act = NewObject<UInputAction>(this, Name);
		Act->ValueType = ValType;
		return Act;
	};

	IA_Move = MakeAction(TEXT("IA_DuckMove"), EInputActionValueType::Axis2D);
	IA_Look = MakeAction(TEXT("IA_DuckLook"), EInputActionValueType::Axis2D);
	IA_Jump = MakeAction(TEXT("IA_DuckJump"), EInputActionValueType::Boolean);
	IA_Sprint = MakeAction(TEXT("IA_DuckSprint"), EInputActionValueType::Boolean);
	IA_Primary = MakeAction(TEXT("IA_DuckPrimary"), EInputActionValueType::Boolean);
	IA_Secondary = MakeAction(TEXT("IA_DuckSecondary"), EInputActionValueType::Boolean);
	IA_Utility = MakeAction(TEXT("IA_DuckUtility"), EInputActionValueType::Boolean);
	IA_Special = MakeAction(TEXT("IA_DuckSpecial"), EInputActionValueType::Boolean);
	IA_Interact = MakeAction(TEXT("IA_DuckInteract"), EInputActionValueType::Boolean);
	IA_ActiveItem = MakeAction(TEXT("IA_DuckActiveItem"), EInputActionValueType::Boolean);
	IA_HoldInventory = MakeAction(TEXT("IA_DuckInv"), EInputActionValueType::Boolean);
	IA_ToggleClassMenu = MakeAction(TEXT("IA_DuckClass"), EInputActionValueType::Boolean);
	IA_Slot1 = MakeAction(TEXT("IA_DuckSlot1"), EInputActionValueType::Boolean);
	IA_Slot2 = MakeAction(TEXT("IA_DuckSlot2"), EInputActionValueType::Boolean);
	IA_Slot3 = MakeAction(TEXT("IA_DuckSlot3"), EInputActionValueType::Boolean);
	IA_Slot4 = MakeAction(TEXT("IA_DuckSlot4"), EInputActionValueType::Boolean);
	IA_Slot5 = MakeAction(TEXT("IA_DuckSlot5"), EInputActionValueType::Boolean);
	IA_DebugBoss = MakeAction(TEXT("IA_DuckDebugBoss"), EInputActionValueType::Boolean);
	IA_DebugRestart = MakeAction(TEXT("IA_DuckDebugRestart"), EInputActionValueType::Boolean);
	IA_DebugLoot = MakeAction(TEXT("IA_DuckDebugLoot"), EInputActionValueType::Boolean);

	// WASD -> 2D Axis (X = Right, Y = Forward)
	{
		FEnhancedActionKeyMapping& MapW = DefaultIMC->MapKey(IA_Move, EKeys::W);
		MapW.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));

		FEnhancedActionKeyMapping& MapS = DefaultIMC->MapKey(IA_Move, EKeys::S);
		MapS.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
		MapS.Modifiers.Add(NewObject<UInputModifierNegate>(this));

		DefaultIMC->MapKey(IA_Move, EKeys::D);

		FEnhancedActionKeyMapping& MapA = DefaultIMC->MapKey(IA_Move, EKeys::A);
		MapA.Modifiers.Add(NewObject<UInputModifierNegate>(this));
	}

	// Mouse Look
	{
		FEnhancedActionKeyMapping& MapLook = DefaultIMC->MapKey(IA_Look, EKeys::Mouse2D);
		UInputModifierNegate* NegY = NewObject<UInputModifierNegate>(this);
		NegY->bX = false;
		NegY->bY = true;
		NegY->bZ = false;
		MapLook.Modifiers.Add(NegY);
	}

	DefaultIMC->MapKey(IA_Jump, EKeys::SpaceBar);
	DefaultIMC->MapKey(IA_Sprint, EKeys::LeftControl);
	DefaultIMC->MapKey(IA_Primary, EKeys::LeftMouseButton);
	DefaultIMC->MapKey(IA_Secondary, EKeys::RightMouseButton);
	DefaultIMC->MapKey(IA_Utility, EKeys::LeftShift);
	DefaultIMC->MapKey(IA_Special, EKeys::R);
	DefaultIMC->MapKey(IA_ActiveItem, EKeys::Q);
	DefaultIMC->MapKey(IA_Interact, EKeys::E);
	DefaultIMC->MapKey(IA_HoldInventory, EKeys::Tab);
	DefaultIMC->MapKey(IA_ToggleClassMenu, EKeys::C);
	DefaultIMC->MapKey(IA_Slot1, EKeys::One);
	DefaultIMC->MapKey(IA_Slot2, EKeys::Two);
	DefaultIMC->MapKey(IA_Slot3, EKeys::Three);
	DefaultIMC->MapKey(IA_Slot4, EKeys::Four);
	DefaultIMC->MapKey(IA_Slot5, EKeys::Five);
	DefaultIMC->MapKey(IA_DebugBoss, EKeys::F8);
	DefaultIMC->MapKey(IA_DebugRestart, EKeys::F6);
	DefaultIMC->MapKey(IA_DebugLoot, EKeys::F7);
}

void ADuckPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		BuildDefaultEnhancedInput();
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			Sub->AddMappingContext(DefaultIMC, 0);
		}

		const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
		if (!GS || GS->StagePhase == EDuckStagePhase::MainMenu)
		{
			OpenMainMenu();
		}
		else
		{
			CloseMenusToGameplay();
		}
	}
}

void ADuckPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!IsLocalController())
	{
		return;
	}

	HandleMenuKeyboardNavigation();

	if (ActiveMenuScreen != EDuckMenuScreen::None)
	{
		UpdateMenuCamera(DeltaTime);
	}
}

void ADuckPlayerController::ApplyMenuInputMode(bool bMenuActive)
{
	if (!IsLocalController()) return;

	if (bMenuActive)
	{
		bShowInventoryOverlay = false;
		bShowClassSelectOverlay = false;
		HandleAbilityReleased(DuckTags::Ability_Primary);

		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Mode);
		bShowMouseCursor = true;
	}
	else
	{
		bShowMouseCursor = false;
		SetInputMode(FInputModeGameOnly());
	}
}

void ADuckPlayerController::EnsureMenuCamera()
{
	if (!IsLocalController() || !GetWorld()) return;
	if (!MenuCameraActor || !IsValid(MenuCameraActor))
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		MenuCameraActor = GetWorld()->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (MenuCameraActor && MenuCameraActor->GetCameraComponent())
		{
			MenuCameraActor->GetCameraComponent()->bConstrainAspectRatio = false;
			MenuCameraActor->GetCameraComponent()->SetFieldOfView(64.f);
		}
		bMenuCamInitialized = false;
	}
}

void ADuckPlayerController::UpdateMenuCamera(float DeltaTime)
{
	if (!IsLocalController() || !GetWorld()) return;

	const bool bShowWorldCamera =
		(ActiveMenuScreen == EDuckMenuScreen::MainMenu) ||
		(ActiveMenuScreen == EDuckMenuScreen::CharacterSelect) ||
		(ActiveMenuScreen == EDuckMenuScreen::Options && OptionsReturnScreen == EDuckMenuScreen::MainMenu);

	if (!bShowWorldCamera)
	{
		return;
	}

	EnsureMenuCamera();
	if (!MenuCameraActor) return;

	MenuCamElapsed += DeltaTime;

	ADuckWorldBuilder* WB = nullptr;
	if (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It)
	{
		WB = *It;
	}

	const FVector SpawnLoc = WB ? WB->StageSpawnCenter : FVector(0.f, 0.f, 140.f);
	const FVector TreeLoc = WB ? WB->GreatTreeLocation : FVector(1440.f, 15400.f, 0.f);
	const FVector ArchLoc = (WB && !WB->SpawnArchLocation.IsNearlyZero()) ? WB->SpawnArchLocation : (SpawnLoc + FVector(0.f, 850.f, 0.f));
	const FVector SightDir = WB ? WB->SpawnFacingRotation.Vector().GetSafeNormal2D() : (TreeLoc - SpawnLoc).GetSafeNormal2D();
	const FVector SightRight = FVector::CrossProduct(FVector::UpVector, SightDir.IsNearlyZero() ? FVector::ForwardVector : SightDir).GetSafeNormal2D();

	FVector TargetCamLoc = SpawnLoc;
	FRotator TargetCamRot = FRotator::ZeroRotator;
	float TargetFov = 64.f;

	if (ActiveMenuScreen == EDuckMenuScreen::CharacterSelect)
	{
		// Crisp 3/4 Hero Showcase Angle: Hero stands LEFT-of-center with gleaming 3D weapon, Golden Great-Tree & ruins behind them!
		APawn* HeroPawn = GetPawn();
		const FVector HeroLoc = HeroPawn ? HeroPawn->GetActorLocation() : SpawnLoc;
		const FVector ToTree = (TreeLoc - HeroLoc).GetSafeNormal2D();
		const FVector CamFwd = ToTree.IsNearlyZero() ? FVector::ForwardVector : ToTree;
		const FVector CamRight = FVector::CrossProduct(FVector::UpVector, CamFwd).GetSafeNormal2D();

		// Keep hero cleanly facing 3/4 toward the showcase camera (update ControlRotation too since hero uses bUseControllerRotationYaw)
		if (HeroPawn)
		{
			const FRotator DesiredHeroRot(0.f, (-CamFwd).Rotation().Yaw + 22.f, 0.f);
			const FRotator SmoothedRot = FMath::RInterpTo(HeroPawn->GetActorRotation(), DesiredHeroRot, DeltaTime, 8.f);
			HeroPawn->SetActorRotation(SmoothedRot);
			SetControlRotation(SmoothedRot);
		}

		const float SubtleDrift = FMath::Sin(MenuCamElapsed * 0.45f) * 8.f;
		TargetCamLoc = HeroLoc - CamFwd * 340.f + CamRight * SubtleDrift + FVector(0.f, 0.f, 44.f);
		// Shift look target slightly right so Hero frames cleanly LEFT-of-center, leaving right 34% clear for Hero Dossier Panel!
		const FVector LookTarget = HeroLoc + CamRight * 108.f + FVector(0.f, 0.f, 64.f);
		TargetCamRot = (LookTarget - TargetCamLoc).Rotation();
		TargetFov = 52.f;
	}
	else
	{
		// Main Menu Elden Ring Landscape Vista: looking through the sunlit Sanctuary Archway & Braziers toward the 42m Golden Great-Tree!
		const float DriftLat = FMath::Sin(MenuCamElapsed * 0.24f) * 34.f;
		const float DriftVert = FMath::Sin(MenuCamElapsed * 0.17f) * 14.f;
		TargetCamLoc = SpawnLoc + SightDir * 150.f + SightRight * (-55.f + DriftLat) + FVector(0.f, 0.f, 185.f + DriftVert);
		const FVector VistaFocus = FMath::Lerp(ArchLoc + FVector(0.f, 0.f, 260.f), TreeLoc + FVector(0.f, 0.f, 1450.f), 0.32f);
		// Shift focus slightly left so the sunlit Archway & Golden Great-Tree shine across center-right while left vignette holds title!
		const FVector LookTarget = VistaFocus - SightRight * 180.f;
		TargetCamRot = (LookTarget - TargetCamLoc).Rotation();
		TargetFov = 64.f;
	}

	if (!bMenuCamInitialized)
	{
		bMenuCamInitialized = true;
		MenuCameraActor->SetActorLocationAndRotation(TargetCamLoc, TargetCamRot);
		if (MenuCameraActor->GetCameraComponent())
		{
			MenuCameraActor->GetCameraComponent()->SetFieldOfView(TargetFov);
		}
	}
	else
	{
		const FVector NewLoc = FMath::VInterpTo(MenuCameraActor->GetActorLocation(), TargetCamLoc, DeltaTime, 4.2f);
		const FRotator NewRot = FMath::RInterpTo(MenuCameraActor->GetActorRotation(), TargetCamRot, DeltaTime, 4.8f);
		MenuCameraActor->SetActorLocationAndRotation(NewLoc, NewRot);
		if (MenuCameraActor->GetCameraComponent())
		{
			const float CurFov = MenuCameraActor->GetCameraComponent()->FieldOfView;
			MenuCameraActor->GetCameraComponent()->SetFieldOfView(FMath::FInterpTo(CurFov, TargetFov, DeltaTime, 4.5f));
		}
	}

	if (GetViewTarget() != MenuCameraActor)
	{
		SetViewTarget(MenuCameraActor);
	}
}

void ADuckPlayerController::HandleMenuKeyboardNavigation()
{
	if (!IsLocalController()) return;

	if (ActiveMenuScreen == EDuckMenuScreen::MainMenu)
	{
		if (WasInputKeyJustPressed(EKeys::Up) || WasInputKeyJustPressed(EKeys::W))
		{
			HoveredMainMenuIndex = (HoveredMainMenuIndex + 2) % 3;
		}
		else if (WasInputKeyJustPressed(EKeys::Down) || WasInputKeyJustPressed(EKeys::S))
		{
			HoveredMainMenuIndex = (HoveredMainMenuIndex + 1) % 3;
		}
		else if (WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::SpaceBar))
		{
			if (HoveredMainMenuIndex == 0) OpenCharacterSelect();
			else if (HoveredMainMenuIndex == 1) OpenOptionsFromMenu(EDuckMenuScreen::MainMenu);
			else QuitToDesktop();
		}
	}
	else if (ActiveMenuScreen == EDuckMenuScreen::CharacterSelect)
	{
		UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
		const int32 NumClasses = Reg ? FMath::Max(1, Reg->GetAllClasses().Num()) : 5;

		if (WasInputKeyJustPressed(EKeys::Left) || WasInputKeyJustPressed(EKeys::A))
		{
			PreviewMenuClass((SelectedMenuClassIndex + NumClasses - 1) % NumClasses);
		}
		else if (WasInputKeyJustPressed(EKeys::Right) || WasInputKeyJustPressed(EKeys::D))
		{
			PreviewMenuClass((SelectedMenuClassIndex + 1) % NumClasses);
		}
		else if (WasInputKeyJustPressed(EKeys::One))   PreviewMenuClass(0);
		else if (WasInputKeyJustPressed(EKeys::Two))   PreviewMenuClass(1);
		else if (WasInputKeyJustPressed(EKeys::Three)) PreviewMenuClass(2);
		else if (WasInputKeyJustPressed(EKeys::Four))  PreviewMenuClass(3);
		else if (WasInputKeyJustPressed(EKeys::Five))  PreviewMenuClass(4);
		else if (WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::SpaceBar))
		{
			EmbarkSelectedClass();
		}
		else if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::BackSpace))
		{
			OpenMainMenu();
		}
	}
	else if (ActiveMenuScreen == EDuckMenuScreen::Options)
	{
		if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::BackSpace) || WasInputKeyJustPressed(EKeys::P))
		{
			if (OptionsReturnScreen == EDuckMenuScreen::MainMenu)
			{
				OpenMainMenu();
			}
			else
			{
				CloseMenusToGameplay();
			}
		}
	}
	else
	{
		// Gameplay: Esc or P opens Options pause overlay
		if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::P))
		{
			if (bShowClassSelectOverlay)
			{
				bShowClassSelectOverlay = false;
			}
			else
			{
				OpenOptionsFromMenu(EDuckMenuScreen::None);
			}
		}
	}
}

void ADuckPlayerController::OpenMainMenu()
{
	ActiveMenuScreen = EDuckMenuScreen::MainMenu;
	OptionsReturnScreen = EDuckMenuScreen::MainMenu;
	HoveredMainMenuIndex = 0;
	ApplyMenuInputMode(true);
	EnsureMenuCamera();
	if (MenuCameraActor)
	{
		SetViewTarget(MenuCameraActor);
	}
}

void ADuckPlayerController::OpenCharacterSelect()
{
	ActiveMenuScreen = EDuckMenuScreen::CharacterSelect;
	ApplyMenuInputMode(true);
	EnsureMenuCamera();
	if (MenuCameraActor)
	{
		SetViewTarget(MenuCameraActor);
	}
	PreviewMenuClass(SelectedMenuClassIndex);
}

void ADuckPlayerController::OpenOptionsFromMenu(EDuckMenuScreen ReturnTo)
{
	OptionsReturnScreen = ReturnTo;
	ActiveMenuScreen = EDuckMenuScreen::Options;
	ApplyMenuInputMode(true);
}

void ADuckPlayerController::CloseMenusToGameplay()
{
	ActiveMenuScreen = EDuckMenuScreen::None;
	ApplyMenuInputMode(false);

	if (APawn* MyPawn = GetPawn())
	{
		if (GetViewTarget() != MyPawn)
		{
			SetViewTargetWithBlend(MyPawn, 0.45f, VTBlend_Cubic);
		}
	}
}

void ADuckPlayerController::PreviewMenuClass(int32 ClassIndex)
{
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	const int32 MaxIdx = Reg ? FMath::Max(0, Reg->GetAllClasses().Num() - 1) : 4;
	SelectedMenuClassIndex = FMath::Clamp(ClassIndex, 0, MaxIdx);

	ServerSelectClassByIndex(SelectedMenuClassIndex);

	// Immediate local visual flourish on the 3D showcase pawn
	if (ADuckPlayerCharacter* Hero = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		FLinearColor Accent = FLinearColor(1.0f, 0.85f, 0.35f, 1.f);
		if (Reg)
		{
			if (const UDuckCharacterClassData* Cls = Reg->GetClassByIndex(SelectedMenuClassIndex))
			{
				Accent = Cls->AccentColor;
			}
		}
		Hero->PlayAttackPulse(Accent);
		Hero->MulticastPlayAnimAction(EDuckAnimAction::ItemReceive, 0.42f, Accent);
	}

	if (USoundBase* ClickSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")))
	{
		UGameplayStatics::PlaySound2D(this, ClickSfx, 0.50f * OptionMasterVolume, 0.96f + SelectedMenuClassIndex * 0.04f);
	}
}

void ADuckPlayerController::EmbarkSelectedClass()
{
	if (USoundBase* EmbarkSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_ShrineActivate.SFX_ShrineActivate")))
	{
		UGameplayStatics::PlaySound2D(this, EmbarkSfx, 0.80f * OptionMasterVolume, 1.05f);
	}
	ServerStartSinglePlayerRun(SelectedMenuClassIndex);
}

void ADuckPlayerController::QuitToDesktop()
{
	UKismetSystemLibrary::QuitGame(GetWorld(), this, EQuitPreference::Quit, false);
}

void ADuckPlayerController::ApplyMasterVolumeOption()
{
	OptionMasterVolume = FMath::Clamp(OptionMasterVolume, 0.f, 1.f);
	if (UWorld* World = GetWorld())
	{
		if (FAudioDeviceHandle AudioDevice = World->GetAudioDevice())
		{
			AudioDevice->SetTransientPrimaryVolume(OptionMasterVolume);
		}
	}
}

void ADuckPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	BuildDefaultEnhancedInput();

	if (UEnhancedInputComponent* EIC = Cast<UEnhancedInputComponent>(InputComponent))
	{
		EIC->BindAction(IA_Move, ETriggerEvent::Triggered, this, &ADuckPlayerController::HandleMove);
		EIC->BindAction(IA_Look, ETriggerEvent::Triggered, this, &ADuckPlayerController::HandleLook);
		EIC->BindAction(IA_Jump, ETriggerEvent::Started, this, &ADuckPlayerController::HandleJump);
		EIC->BindAction(IA_Jump, ETriggerEvent::Completed, this, &ADuckPlayerController::HandleJumpReleased);
		EIC->BindAction(IA_Sprint, ETriggerEvent::Started, this, &ADuckPlayerController::HandleSprintToggle);

		EIC->BindAction(IA_Primary, ETriggerEvent::Triggered, this, &ADuckPlayerController::HandleAbilityPressed, FGameplayTag(DuckTags::Ability_Primary));
		EIC->BindAction(IA_Primary, ETriggerEvent::Completed, this, &ADuckPlayerController::HandleAbilityReleased, FGameplayTag(DuckTags::Ability_Primary));

		EIC->BindAction(IA_Secondary, ETriggerEvent::Started, this, &ADuckPlayerController::HandleAbilityPressed, FGameplayTag(DuckTags::Ability_Secondary));
		EIC->BindAction(IA_Utility, ETriggerEvent::Started, this, &ADuckPlayerController::HandleAbilityPressed, FGameplayTag(DuckTags::Ability_Utility));
		EIC->BindAction(IA_Special, ETriggerEvent::Started, this, &ADuckPlayerController::HandleAbilityPressed, FGameplayTag(DuckTags::Ability_Special));

		EIC->BindAction(IA_Interact, ETriggerEvent::Started, this, &ADuckPlayerController::HandleInteract);
		EIC->BindAction(IA_ActiveItem, ETriggerEvent::Started, this, &ADuckPlayerController::HandleActiveItem);
		EIC->BindAction(IA_HoldInventory, ETriggerEvent::Started, this, &ADuckPlayerController::HandleInventoryPressed);
		EIC->BindAction(IA_HoldInventory, ETriggerEvent::Completed, this, &ADuckPlayerController::HandleInventoryReleased);
		EIC->BindAction(IA_HoldInventory, ETriggerEvent::Canceled, this, &ADuckPlayerController::HandleInventoryReleased);
		EIC->BindAction(IA_ToggleClassMenu, ETriggerEvent::Started, this, &ADuckPlayerController::HandleToggleClassMenu);
		EIC->BindAction(IA_Slot1, ETriggerEvent::Started, this, &ADuckPlayerController::HandleSlotSelect, 0);
		EIC->BindAction(IA_Slot2, ETriggerEvent::Started, this, &ADuckPlayerController::HandleSlotSelect, 1);
		EIC->BindAction(IA_Slot3, ETriggerEvent::Started, this, &ADuckPlayerController::HandleSlotSelect, 2);
		EIC->BindAction(IA_Slot4, ETriggerEvent::Started, this, &ADuckPlayerController::HandleSlotSelect, 3);
		EIC->BindAction(IA_Slot5, ETriggerEvent::Started, this, &ADuckPlayerController::HandleSlotSelect, 4);
		EIC->BindAction(IA_DebugBoss, ETriggerEvent::Started, this, &ADuckPlayerController::HandleDebugBoss);
		EIC->BindAction(IA_DebugRestart, ETriggerEvent::Started, this, &ADuckPlayerController::HandleDebugRestart);
		EIC->BindAction(IA_DebugLoot, ETriggerEvent::Started, this, &ADuckPlayerController::HandleDebugLoot);
	}
}

void ADuckPlayerController::HandleMove(const FInputActionValue& Value)
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;

	APawn* P = GetPawn();
	if (!P) return;

	const FVector2D Axis = Value.Get<FVector2D>();
	const FRotator YawRot(0.f, GetControlRotation().Yaw, 0.f);
	const FVector Forward = FRotationMatrix(YawRot).GetUnitAxis(EAxis::X);
	const FVector Right = FRotationMatrix(YawRot).GetUnitAxis(EAxis::Y);

	P->AddMovementInput(Forward, Axis.Y);
	P->AddMovementInput(Right, Axis.X);
}

void ADuckPlayerController::HandleLook(const FInputActionValue& Value)
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;

	// The mouse drives the cursor while Tab is held
	if (bShowInventoryOverlay) return;

	const FVector2D Axis = Value.Get<FVector2D>();
	AddYawInput(Axis.X * OptionMouseSensitivity);
	AddPitchInput(Axis.Y * OptionMouseSensitivity);
}

void ADuckPlayerController::HandleJump()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;

	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Char->DoDuckJump();
	}
}

void ADuckPlayerController::HandleJumpReleased()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;

	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Char->DoDuckJumpReleased();
	}
}

void ADuckPlayerController::HandleSprintToggle()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;

	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Char->ToggleSprint();
	}
}

void ADuckPlayerController::HandleAbilityPressed(FGameplayTag InputTag)
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;

	// Mouse buttons belong to the cursor while Tab is held; movement skills still work
	if (bShowInventoryOverlay && (InputTag == DuckTags::Ability_Primary || InputTag == DuckTags::Ability_Secondary)) return;

	// Attacking/casting cancels sprint (RoR2 style!)
	if (InputTag == DuckTags::Ability_Primary || InputTag == DuckTags::Ability_Secondary || InputTag == DuckTags::Ability_Special)
	{
		if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
		{
			Char->CancelSprint();
		}
	}

	if (ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		if (UDuckAbilitySystemComponent* ASC = PS->GetDuckASC())
		{
			ASC->AbilityInputTagPressed(InputTag);
		}
	}
}

void ADuckPlayerController::HandleAbilityReleased(FGameplayTag InputTag)
{
	if (ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		if (UDuckAbilitySystemComponent* ASC = PS->GetDuckASC())
		{
			ASC->AbilityInputTagReleased(InputTag);
		}
	}
}

void ADuckPlayerController::HandleInteract()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerInteract();
}

void ADuckPlayerController::HandleActiveItem()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerUseActiveItem();
}

void ADuckPlayerController::HandleInventoryPressed()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;
	SetInventoryOverlay(true);
}

void ADuckPlayerController::HandleInventoryReleased()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;
	SetInventoryOverlay(false);
}

void ADuckPlayerController::SetInventoryOverlay(bool bShow)
{
	if (bShowInventoryOverlay == bShow) return;
	bShowInventoryOverlay = bShow;

	if (bShow)
	{
		bShowClassSelectOverlay = false;
		HandleAbilityReleased(DuckTags::Ability_Primary);

		// Free the cursor so relics and abilities can be hovered
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		SetInputMode(Mode);
		bShowMouseCursor = true;

		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		SetMouseLocation(SizeX / 2, SizeY / 2);
	}
	else
	{
		bShowMouseCursor = false;
		SetInputMode(FInputModeGameOnly());
	}
}

void ADuckPlayerController::HandleToggleClassMenu()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;

	const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	const ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn());
	const ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();

	// Prevent opening class swap during defeat/team-wipe or while dead/downed
	if ((GS && GS->StagePhase == EDuckStagePhase::TeamWipe) || !Char || Char->IsDead() || (PS && PS->IsDowned()))
	{
		bShowClassSelectOverlay = false;
		return;
	}

	bShowClassSelectOverlay = !bShowClassSelectOverlay;
	if (bShowClassSelectOverlay)
	{
		SetInventoryOverlay(false);
	}
}

void ADuckPlayerController::HandleSlotSelect(int32 SlotIndex)
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;

	if (bShowClassSelectOverlay)
	{
		ServerSelectClassByIndex(SlotIndex);
		bShowClassSelectOverlay = false;
	}
}

void ADuckPlayerController::HandleDebugBoss()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerWarpToBossDebug();
}

void ADuckPlayerController::HandleDebugRestart()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerRestartRun();
}

void ADuckPlayerController::HandleDebugLoot()
{
	if (ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerGrantTestLootDebug();
}

void ADuckPlayerController::ServerInteract_Implementation()
{
	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Char || Char->IsDead()) return;

	FText DummyPrompt;
	int32 DummyCost = 0;
	if (AActor* Target = Char->FindFocusedInteractable(DummyPrompt, DummyCost))
	{
		if (Target->Implements<UDuckInteractableInterface>())
		{
			IDuckInteractableInterface::Execute_Interact(Target, Char);
		}
	}
}

void ADuckPlayerController::ServerSelectClassByIndex_Implementation(int32 ClassIndex)
{
	const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	if (GS && GS->StagePhase == EDuckStagePhase::TeamWipe)
	{
		return;
	}

	const ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Char || Char->IsDead())
	{
		return;
	}

	ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();
	if (!PS || PS->IsDowned())
	{
		return;
	}

	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (Reg)
	{
		if (UDuckCharacterClassData* Cls = Reg->GetClassByIndex(ClassIndex))
		{
			PS->SelectCharacterClass(Cls);
		}
	}
}

void ADuckPlayerController::ServerStartSinglePlayerRun_Implementation(int32 ClassIndex)
{
	if (ADuckGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuckGameMode>() : nullptr)
	{
		GM->StartSinglePlayerRun(ClassIndex);
	}
}

void ADuckPlayerController::ServerReturnToMainMenu_Implementation()
{
	if (ADuckGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuckGameMode>() : nullptr)
	{
		GM->ReturnToMainMenu();
	}
}

void ADuckPlayerController::ClientCloseMenusToGameplay_Implementation()
{
	CloseMenusToGameplay();
}

void ADuckPlayerController::ClientOpenMainMenu_Implementation()
{
	OpenMainMenu();
}

void ADuckPlayerController::ServerUseActiveItem_Implementation()
{
	ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Char || Char->IsDead()) return;

	if (ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>())
	{
		if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
		{
			const UDuckItemData* Item = Inv->ActiveItem;
			if (Inv->UseActiveItem())
			{
				Char->MulticastPlayItemUsed(DuckColors::GetRarityColor(Item->Rarity), Item->ConsumableHealAmount > 0.f);
			}
			else if (Item)
			{
				ClientNotifyItemRefused();
			}
		}
	}
}

void ADuckPlayerController::ServerWarpToBossDebug_Implementation()
{
	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->ActivateBossPortal();
	}
}

void ADuckPlayerController::ServerRestartRun_Implementation()
{
	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->RestartRun();
	}
}

namespace
{
	float GetLootRarityPitch(EDuckRarity Rarity)
	{
		switch (Rarity)
		{
		case EDuckRarity::Common:    return 0.95f;
		case EDuckRarity::Uncommon:  return 1.02f;
		case EDuckRarity::Rare:      return 1.09f;
		case EDuckRarity::Epic:      return 1.16f;
		case EDuckRarity::Legendary: return 1.22f;
		default:                     return 1.00f;
		}
	}
}

void ADuckPlayerController::ServerGrantTestLootDebug_Implementation()
{
	ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!PS || !Reg) return;

	if (UDuckRelicComponent* Rel = PS->GetRelicComponent())
	{
		if (UDuckRelicData* R = Reg->GetRandomRelic(false))
		{
			Rel->AddRelic(R, 1);
			const int32 NewStacks = Rel->GetRelicStacks(R);
			ClientNotifyRelicAcquired(R, NewStacks);
		}
	}

	if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
	{
		Inv->AddGold(120);
		Inv->AddRiftShards(2);

		if (UDuckItemData* TestItem = Reg->GetRandomActiveItem(Inv->ActiveItem))
		{
			Inv->SetActiveItem(TestItem);
			ClientNotifyItemAcquired(TestItem);
		}
	}
}

void ADuckPlayerController::ClientNotifyRelicAcquired_Implementation(UDuckRelicData* Relic, int32 NewStackCount)
{
	if (!Relic) return;

	if (ADuckHUD* DuckHUD = Cast<ADuckHUD>(GetHUD()))
	{
		DuckHUD->EnqueueRelicReveal(Relic, NewStackCount);
	}

	if (USoundBase* PickupSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")))
	{
		UGameplayStatics::PlaySound2D(this, PickupSfx, 0.85f, GetLootRarityPitch(Relic->Rarity));
	}
}

void ADuckPlayerController::ClientNotifyItemAcquired_Implementation(UDuckItemData* Item)
{
	if (!Item) return;

	if (ADuckHUD* DuckHUD = Cast<ADuckHUD>(GetHUD()))
	{
		DuckHUD->EnqueueItemReveal(Item);
	}

	if (USoundBase* PickupSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")))
	{
		UGameplayStatics::PlaySound2D(this, PickupSfx, 0.80f, GetLootRarityPitch(Item->Rarity));
	}
}

void ADuckPlayerController::ClientNotifyItemRefused_Implementation()
{
	if (USoundBase* Sfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_JumpPop.SFX_JumpPop")))
	{
		UGameplayStatics::PlaySound2D(this, Sfx, 0.35f, 0.6f);
	}
}
