#include "Core/DuckPlayerController.h"
#include "Core/DuckArrival.h"
#include "Core/DuckEnding.h"
#include "Core/DuckBossFilm.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckCommsComponent.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckSessionSubsystem.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Items/DuckItemData.h"
#include "UI/DuckCollectionCatalog.h"
#include "UI/DuckHUD.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckInteractableInterface.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "Components/StaticMeshComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "AudioDevice.h"
#include "GameFramework/GameUserSettings.h"
#include "Misc/ConfigCacheIni.h"
#include "Scalability.h"
#include "EngineUtils.h"
#include "Sound/SoundBase.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"

namespace
{
	const TCHAR* DuckOptionsSection = TEXT("Duck.Options");
	const TCHAR* DuckKeybindsSection = TEXT("Duck.Keybinds");

	FKey GetDefaultBindKey(EDuckBindableAction Action)
	{
		switch (Action)
		{
		case EDuckBindableAction::MoveForward:  return EKeys::W;
		case EDuckBindableAction::MoveBackward: return EKeys::S;
		case EDuckBindableAction::MoveLeft:     return EKeys::A;
		case EDuckBindableAction::MoveRight:    return EKeys::D;
		case EDuckBindableAction::Jump:         return EKeys::SpaceBar;
		case EDuckBindableAction::Sprint:       return EKeys::LeftControl;
		case EDuckBindableAction::Dash:         return EKeys::LeftShift;
		case EDuckBindableAction::Primary:      return EKeys::LeftMouseButton;
		case EDuckBindableAction::Secondary:    return EKeys::RightMouseButton;
		case EDuckBindableAction::Special:      return EKeys::R;
		case EDuckBindableAction::ActiveItem:   return EKeys::Q;
		case EDuckBindableAction::Interact:     return EKeys::E;
		case EDuckBindableAction::Inventory:    return EKeys::Tab;
		case EDuckBindableAction::ClassMenu:    return EKeys::C;
		case EDuckBindableAction::Ping:         return EKeys::MiddleMouseButton;
		case EDuckBindableAction::Emote:        return EKeys::T;
		default:                                return EKeys::Invalid;
		}
	}

	const TCHAR* GetKeybindConfigName(EDuckBindableAction Action)
	{
		switch (Action)
		{
		case EDuckBindableAction::MoveForward:  return TEXT("MoveForward");
		case EDuckBindableAction::MoveBackward: return TEXT("MoveBackward");
		case EDuckBindableAction::MoveLeft:     return TEXT("MoveLeft");
		case EDuckBindableAction::MoveRight:    return TEXT("MoveRight");
		case EDuckBindableAction::Jump:         return TEXT("Jump");
		case EDuckBindableAction::Sprint:       return TEXT("Sprint");
		case EDuckBindableAction::Dash:         return TEXT("Dash");
		case EDuckBindableAction::Primary:      return TEXT("Primary");
		case EDuckBindableAction::Secondary:    return TEXT("Secondary");
		case EDuckBindableAction::Special:      return TEXT("Special");
		case EDuckBindableAction::ActiveItem:   return TEXT("ActiveItem");
		case EDuckBindableAction::Interact:     return TEXT("Interact");
		case EDuckBindableAction::Inventory:    return TEXT("Inventory");
		case EDuckBindableAction::ClassMenu:    return TEXT("ClassMenu");
		case EDuckBindableAction::Ping:         return TEXT("Ping");
		case EDuckBindableAction::Emote:        return TEXT("Emote");
		default:                                return TEXT("");
		}
	}

	bool IsValidRebindableKey(const FKey& Key)
	{
		if (!Key.IsValid() || Key == EKeys::AnyKey || Key == EKeys::Escape || Key == EKeys::Pause)
		{
			return false;
		}
		if (Key == EKeys::MouseX || Key == EKeys::MouseY || Key == EKeys::Mouse2D || Key == EKeys::MouseWheelAxis)
		{
			return false;
		}
		if (Key.IsGamepadKey() || Key.IsTouch() || Key.IsGesture() || Key.IsAnalog() || Key.IsDeprecated() || Key.IsVirtual())
		{
			return false;
		}
		const FName Category = Key.GetMenuCategory();
		return Category == EKeys::NAME_KeyboardCategory || Category == EKeys::NAME_MouseCategory;
	}

	const TArray<FKey>& GetRebindableCandidateKeys()
	{
		static TArray<FKey> Candidates;
		if (Candidates.IsEmpty())
		{
			TArray<FKey> AllKeys;
			EKeys::GetAllKeys(AllKeys);
			Candidates.Reserve(AllKeys.Num());
			for (const FKey& Key : AllKeys)
			{
				if (IsValidRebindableKey(Key))
				{
					Candidates.Add(Key);
				}
			}
		}
		return Candidates;
	}
}

ADuckPlayerController::ADuckPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bShouldPerformFullTickWhenPaused = true;
	bShowMouseCursor = true;
	InitDefaultKeybinds();
}

void ADuckPlayerController::InitDefaultKeybinds()
{
	CustomKeybinds.Reset();
	for (uint8 Idx = 0; Idx < static_cast<uint8>(EDuckBindableAction::MAX); ++Idx)
	{
		const EDuckBindableAction Action = static_cast<EDuckBindableAction>(Idx);
		CustomKeybinds.Add(Action, GetDefaultBindKey(Action));
	}
}

FKey ADuckPlayerController::GetBoundKey(EDuckBindableAction Action) const
{
	if (const FKey* Found = CustomKeybinds.Find(Action))
	{
		if (Found->IsValid())
		{
			return *Found;
		}
	}
	return GetDefaultBindKey(Action);
}

FString ADuckPlayerController::GetBoundKeyLabel(EDuckBindableAction Action) const
{
	const FKey Key = GetBoundKey(Action);
	if (!Key.IsValid())
	{
		return TEXT("---");
	}

	if (Key == EKeys::LeftMouseButton)    return TEXT("LMB");
	if (Key == EKeys::RightMouseButton)   return TEXT("RMB");
	if (Key == EKeys::MiddleMouseButton)  return TEXT("MMB");
	if (Key == EKeys::ThumbMouseButton)   return TEXT("MB4");
	if (Key == EKeys::ThumbMouseButton2)  return TEXT("MB5");
	if (Key == EKeys::MouseScrollUp)      return TEXT("MWU");
	if (Key == EKeys::MouseScrollDown)    return TEXT("MWD");
	if (Key == EKeys::LeftShift)          return TEXT("SHIFT");
	if (Key == EKeys::RightShift)         return TEXT("RSHIFT");
	if (Key == EKeys::LeftControl)        return TEXT("CTRL");
	if (Key == EKeys::RightControl)       return TEXT("RCTRL");
	if (Key == EKeys::LeftAlt)            return TEXT("ALT");
	if (Key == EKeys::RightAlt)           return TEXT("RALT");
	if (Key == EKeys::SpaceBar)           return TEXT("SPACE");
	if (Key == EKeys::Tab)                return TEXT("TAB");
	if (Key == EKeys::Escape)             return TEXT("ESC");
	if (Key == EKeys::Enter)              return TEXT("ENTER");
	if (Key == EKeys::BackSpace)          return TEXT("BKSP");
	if (Key == EKeys::CapsLock)           return TEXT("CAPS");
	if (Key == EKeys::Delete)             return TEXT("DEL");
	if (Key == EKeys::Insert)             return TEXT("INS");
	if (Key == EKeys::Up)                 return TEXT("UP");
	if (Key == EKeys::Down)               return TEXT("DOWN");
	if (Key == EKeys::Left)               return TEXT("LEFT");
	if (Key == EKeys::Right)              return TEXT("RIGHT");
	if (Key == EKeys::Tilde)              return TEXT("~");

	return Key.GetDisplayName(false).ToString().ToUpper();
}

FString ADuckPlayerController::GetBindableActionDisplayName(EDuckBindableAction Action)
{
	switch (Action)
	{
	case EDuckBindableAction::MoveForward:  return TEXT("Move Forward");
	case EDuckBindableAction::MoveBackward: return TEXT("Move Backward");
	case EDuckBindableAction::MoveLeft:     return TEXT("Move Left");
	case EDuckBindableAction::MoveRight:    return TEXT("Move Right");
	case EDuckBindableAction::Jump:         return TEXT("Jump");
	case EDuckBindableAction::Sprint:       return TEXT("Sprint");
	case EDuckBindableAction::Dash:         return TEXT("Dash / Utility");
	case EDuckBindableAction::Primary:      return TEXT("Primary Attack");
	case EDuckBindableAction::Secondary:    return TEXT("Secondary Skill");
	case EDuckBindableAction::Special:      return TEXT("Special Ability");
	case EDuckBindableAction::ActiveItem:   return TEXT("Active Item");
	case EDuckBindableAction::Interact:     return TEXT("Interact");
	case EDuckBindableAction::Inventory:    return TEXT("Inventory");
	case EDuckBindableAction::ClassMenu:    return TEXT("Class Menu");
	case EDuckBindableAction::Ping:         return TEXT("Ping");
	case EDuckBindableAction::Emote:        return TEXT("Emote Wheel");
	default:                                return TEXT("Unknown");
	}
}

FString ADuckPlayerController::GetGamepadBindLabel(EDuckBindableAction Action)
{
	switch (Action)
	{
	case EDuckBindableAction::MoveForward:  return TEXT("L-Stick Up");
	case EDuckBindableAction::MoveBackward: return TEXT("L-Stick Down");
	case EDuckBindableAction::MoveLeft:     return TEXT("L-Stick Left");
	case EDuckBindableAction::MoveRight:    return TEXT("L-Stick Right");
	case EDuckBindableAction::Jump:         return TEXT("A / Cross");
	case EDuckBindableAction::Sprint:       return TEXT("L3");
	case EDuckBindableAction::Dash:         return TEXT("B / LB");
	case EDuckBindableAction::Primary:      return TEXT("RT");
	case EDuckBindableAction::Secondary:    return TEXT("LT");
	case EDuckBindableAction::Special:      return TEXT("RB");
	case EDuckBindableAction::ActiveItem:   return TEXT("Y / D-Up");
	case EDuckBindableAction::Interact:     return TEXT("X / Square");
	case EDuckBindableAction::Inventory:    return TEXT("View");
	case EDuckBindableAction::ClassMenu:    return TEXT("D-Left");
	case EDuckBindableAction::Ping:         return TEXT("R3");
	case EDuckBindableAction::Emote:        return TEXT("D-Down");
	default:                                return TEXT("---");
	}
}

void ADuckPlayerController::BeginRebind(EDuckBindableAction Action)
{
	if (Action == EDuckBindableAction::MAX)
	{
		return;
	}
	PendingRebindAction = Action;
	bAwaitingRebind = true;
	RebindStartFrame = GFrameCounter;
}

void ADuckPlayerController::CancelRebind()
{
	bAwaitingRebind = false;
}

void ADuckPlayerController::ResetKeybindsToDefault()
{
	CancelRebind();
	InitDefaultKeybinds();
	RebuildInputMappings();
	SaveOptions();
}

bool ADuckPlayerController::HandleKeyRebindCapture()
{
	if (!bAwaitingRebind)
	{
		return false;
	}

	// Ignore the frame BeginRebind() was invoked so the UI click/press isn't captured immediately
	if (GFrameCounter == RebindStartFrame)
	{
		return true;
	}

	if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right))
	{
		CancelRebind();
		return true;
	}

	for (const FKey& Key : GetRebindableCandidateKeys())
	{
		if (WasInputKeyJustPressed(Key))
		{
			const FKey PreviousKey = GetBoundKey(PendingRebindAction);
			for (uint8 Idx = 0; Idx < static_cast<uint8>(EDuckBindableAction::MAX); ++Idx)
			{
				const EDuckBindableAction OtherAction = static_cast<EDuckBindableAction>(Idx);
				if (OtherAction != PendingRebindAction && GetBoundKey(OtherAction) == Key)
				{
					CustomKeybinds.Add(OtherAction, PreviousKey);
					break;
				}
			}

			CustomKeybinds.Add(PendingRebindAction, Key);
			bAwaitingRebind = false;
			RebuildInputMappings();
			SaveOptions();

			if (USoundBase* ClickSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")))
			{
				UDuckMusicSubsystem::PlayScaledSfx2D(this, ClickSfx, 0.45f, 1.12f);
			}
			return true;
		}
	}

	return true;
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
	IA_Ping = MakeAction(TEXT("IA_DuckPing"), EInputActionValueType::Boolean);
	IA_Emote = MakeAction(TEXT("IA_DuckEmote"), EInputActionValueType::Boolean);
	IA_Slot1 = MakeAction(TEXT("IA_DuckSlot1"), EInputActionValueType::Boolean);
	IA_Slot2 = MakeAction(TEXT("IA_DuckSlot2"), EInputActionValueType::Boolean);
	IA_Slot3 = MakeAction(TEXT("IA_DuckSlot3"), EInputActionValueType::Boolean);
	IA_Slot4 = MakeAction(TEXT("IA_DuckSlot4"), EInputActionValueType::Boolean);
	IA_Slot5 = MakeAction(TEXT("IA_DuckSlot5"), EInputActionValueType::Boolean);
	IA_DebugBoss = MakeAction(TEXT("IA_DuckDebugBoss"), EInputActionValueType::Boolean);
	IA_DebugRestart = MakeAction(TEXT("IA_DuckDebugRestart"), EInputActionValueType::Boolean);
	IA_DebugLoot = MakeAction(TEXT("IA_DuckDebugLoot"), EInputActionValueType::Boolean);

	RebuildInputMappings();
}

void ADuckPlayerController::RebuildInputMappings()
{
	if (!DefaultIMC)
	{
		return;
	}

	DefaultIMC->UnmapAll();

	// Custom Keyboard/Mouse WASD -> 2D Axis (X = Right, Y = Forward)
	{
		FEnhancedActionKeyMapping& MapW = DefaultIMC->MapKey(IA_Move, GetBoundKey(EDuckBindableAction::MoveForward));
		MapW.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));

		FEnhancedActionKeyMapping& MapS = DefaultIMC->MapKey(IA_Move, GetBoundKey(EDuckBindableAction::MoveBackward));
		MapS.Modifiers.Add(NewObject<UInputModifierSwizzleAxis>(this));
		MapS.Modifiers.Add(NewObject<UInputModifierNegate>(this));

		DefaultIMC->MapKey(IA_Move, GetBoundKey(EDuckBindableAction::MoveRight));

		FEnhancedActionKeyMapping& MapA = DefaultIMC->MapKey(IA_Move, GetBoundKey(EDuckBindableAction::MoveLeft));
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

	// Custom Keyboard/Mouse Actions
	DefaultIMC->MapKey(IA_Jump, GetBoundKey(EDuckBindableAction::Jump));
	DefaultIMC->MapKey(IA_Sprint, GetBoundKey(EDuckBindableAction::Sprint));
	DefaultIMC->MapKey(IA_Primary, GetBoundKey(EDuckBindableAction::Primary));
	DefaultIMC->MapKey(IA_Secondary, GetBoundKey(EDuckBindableAction::Secondary));
	DefaultIMC->MapKey(IA_Utility, GetBoundKey(EDuckBindableAction::Dash));
	DefaultIMC->MapKey(IA_Special, GetBoundKey(EDuckBindableAction::Special));
	DefaultIMC->MapKey(IA_ActiveItem, GetBoundKey(EDuckBindableAction::ActiveItem));
	DefaultIMC->MapKey(IA_Interact, GetBoundKey(EDuckBindableAction::Interact));
	DefaultIMC->MapKey(IA_HoldInventory, GetBoundKey(EDuckBindableAction::Inventory));
	DefaultIMC->MapKey(IA_ToggleClassMenu, GetBoundKey(EDuckBindableAction::ClassMenu));

	DefaultIMC->MapKey(IA_Ping, GetBoundKey(EDuckBindableAction::Ping));
	DefaultIMC->MapKey(IA_Emote, GetBoundKey(EDuckBindableAction::Emote));

	// Fixed Class Slots & Debug Keys
	DefaultIMC->MapKey(IA_Slot1, EKeys::One);
	DefaultIMC->MapKey(IA_Slot2, EKeys::Two);
	DefaultIMC->MapKey(IA_Slot3, EKeys::Three);
	DefaultIMC->MapKey(IA_Slot4, EKeys::Four);
	DefaultIMC->MapKey(IA_Slot5, EKeys::Five);
	DefaultIMC->MapKey(IA_DebugBoss, EKeys::K);
	DefaultIMC->MapKey(IA_DebugRestart, EKeys::F6);
	DefaultIMC->MapKey(IA_DebugLoot, EKeys::L);

	// Gamepad Movement (Left Stick 2D with radial deadzone)
	{
		FEnhancedActionKeyMapping& MapPadMove = DefaultIMC->MapKey(IA_Move, EKeys::Gamepad_Left2D);
		UInputModifierDeadZone* MoveDeadZone = NewObject<UInputModifierDeadZone>(this);
		MoveDeadZone->LowerThreshold = 0.18f;
		MoveDeadZone->UpperThreshold = 1.0f;
		MoveDeadZone->Type = EDeadZoneType::Radial;
		MapPadMove.Modifiers.Add(MoveDeadZone);
	}

	// Gamepad Look (Right Stick 2D: radial deadzone, invert Y to match pitch convention, delta-time scaled)
	{
		FEnhancedActionKeyMapping& MapPadLook = DefaultIMC->MapKey(IA_Look, EKeys::Gamepad_Right2D);
		UInputModifierDeadZone* LookDeadZone = NewObject<UInputModifierDeadZone>(this);
		LookDeadZone->LowerThreshold = 0.18f;
		LookDeadZone->UpperThreshold = 1.0f;
		LookDeadZone->Type = EDeadZoneType::Radial;
		MapPadLook.Modifiers.Add(LookDeadZone);

		UInputModifierNegate* PadNegY = NewObject<UInputModifierNegate>(this);
		PadNegY->bX = false;
		PadNegY->bY = true;
		PadNegY->bZ = false;
		MapPadLook.Modifiers.Add(PadNegY);

		UInputModifierScalar* PadLookScale = NewObject<UInputModifierScalar>(this);
		PadLookScale->Scalar = FVector(95.f, 70.f, 1.f);
		MapPadLook.Modifiers.Add(PadLookScale);

		MapPadLook.Modifiers.Add(NewObject<UInputModifierScaleByDeltaTime>(this));
	}

	// Gamepad Action Bindings
	DefaultIMC->MapKey(IA_Jump, EKeys::Gamepad_FaceButton_Bottom);
	DefaultIMC->MapKey(IA_Sprint, EKeys::Gamepad_LeftThumbstick);
	DefaultIMC->MapKey(IA_Utility, EKeys::Gamepad_FaceButton_Right);
	DefaultIMC->MapKey(IA_Utility, EKeys::Gamepad_LeftShoulder);
	DefaultIMC->MapKey(IA_Primary, EKeys::Gamepad_RightTrigger);
	DefaultIMC->MapKey(IA_Secondary, EKeys::Gamepad_LeftTrigger);
	DefaultIMC->MapKey(IA_Special, EKeys::Gamepad_RightShoulder);
	DefaultIMC->MapKey(IA_ActiveItem, EKeys::Gamepad_DPad_Up);
	DefaultIMC->MapKey(IA_ActiveItem, EKeys::Gamepad_FaceButton_Top);
	DefaultIMC->MapKey(IA_Interact, EKeys::Gamepad_FaceButton_Left);
	DefaultIMC->MapKey(IA_HoldInventory, EKeys::Gamepad_Special_Left);
	DefaultIMC->MapKey(IA_ToggleClassMenu, EKeys::Gamepad_DPad_Left);
	DefaultIMC->MapKey(IA_Ping, EKeys::Gamepad_RightThumbstick);
	DefaultIMC->MapKey(IA_Emote, EKeys::Gamepad_DPad_Down);

	if (IsLocalController())
	{
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			if (Sub->HasMappingContext(DefaultIMC))
			{
				FModifyContextOptions ModifyOptions;
				ModifyOptions.bIgnoreAllPressedKeysUntilRelease = true;
				ModifyOptions.bForceImmediately = true;
				Sub->RequestRebuildControlMappings(ModifyOptions, EInputMappingRebuildType::RebuildWithFlush);
			}
		}
	}
}

void ADuckPlayerController::BeginPlay()
{
	Super::BeginPlay();

	if (IsLocalController())
	{
		LoadOptions();
		ApplySavedDifficulty();
		if (ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr)
		{
			UDuckMusicSubsystem::SyncForPhase(GetWorld(), GS->StagePhase, GS->StageIndex);
		}
		// The server keeps every champion's pick, so later class changes never show the default look first.
		if (const auto* Profile = UDuckProfileSubsystem::Get(this))
		{
			for (const FDuckSkinDef& Skin : DuckSkins::GetAll())
			{
				if (!Skin.IsDefault() && Profile->GetEquippedSkin(Skin.ClassId) == Skin.SkinId) ServerSetSkin(Skin.SkinId);
			}
		}
		BuildDefaultEnhancedInput();
		if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
		{
			if (!Sub->HasMappingContext(DefaultIMC))
			{
				Sub->AddMappingContext(DefaultIMC, 0);
			}
		}

		const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
		if (!GS || GS->StagePhase == EDuckStagePhase::MainMenu)
		{
			auto* Session = UDuckSessionSubsystem::Get(this);
			if (Session && !IsInParty() && Session->ConsumeReopenJoinScreen()) OpenMultiplayer();
			else OpenMainMenu();
		}
		else
		{
			CloseMenusToGameplay();
		}
	}
}

void ADuckPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelRebind();
	ClearSoloPause();

	// The editor may share its audio device with the game, so do not leave it turned down
	if (GIsEditor && IsLocalController() && GetWorld())
	{
		if (FAudioDeviceHandle AudioDevice = GetWorld()->GetAudioDevice())
		{
			AudioDevice->SetTransientPrimaryVolume(1.f);
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ADuckPlayerController::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	if (!IsLocalController())
	{
		return;
	}

	TickEnding(DeltaTime);
	TickBossFilm(DeltaTime);
	TickArrival();
	TickRaceLeave(DeltaTime);

	if (ActiveMenuScreen == EDuckMenuScreen::None && !Ending && !Arrival && WasInputKeyJustPressed(EKeys::Home))
	{
		const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
		if (GS && ((GS->StagePhase == EDuckStagePhase::StageCleared && DuckCampaign::IsFinale(GS->StageIndex)) ||
			(GS->StagePhase == EDuckStagePhase::TeamWipe && !IsSandbox() && (!IsInParty() || IsPartyHost()))))
		{
			ServerReturnToMainMenu();
			return;
		}
	}

	if (bSoloPauseActive && !CanSoloPause())
	{
		ClearSoloPause();
	}

	if (bIgnorePrimaryUntilReleased
		&& !IsInputKeyDown(EKeys::LeftMouseButton)
		&& !IsInputKeyDown(GetBoundKey(EDuckBindableAction::Primary)))
	{
		bIgnorePrimaryUntilReleased = false;
	}

	if (!HandleKeyRebindCapture())
	{
		HandleMenuKeyboardNavigation();
	}
	TickParty();
	TickRunSummary();
	TickEmoteWheel();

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
		ReleaseHeldInputs();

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

	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	const bool bShowWorldCamera =
		(ActiveMenuScreen == EDuckMenuScreen::MainMenu) ||
		(ActiveMenuScreen == EDuckMenuScreen::Multiplayer) ||
		(ActiveMenuScreen == EDuckMenuScreen::Collection) ||
		(ActiveMenuScreen == EDuckMenuScreen::CharacterSelect) ||
		(ActiveMenuScreen == EDuckMenuScreen::RunSummary && State && State->StagePhase == EDuckStagePhase::MainMenu) ||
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
	const FVector TreeLoc = WB ? WB->GreatTreeLocation : FVector(1440.f, -15400.f, 0.f);
	const FVector ArchLoc = (WB && !WB->SpawnArchLocation.IsNearlyZero()) ? WB->SpawnArchLocation : (SpawnLoc + FVector(0.f, 850.f, 0.f));
	const FVector SightDir = WB ? WB->SpawnFacingRotation.Vector().GetSafeNormal2D() : (TreeLoc - SpawnLoc).GetSafeNormal2D();
	const FVector SightRight = FVector::CrossProduct(FVector::UpVector, SightDir.IsNearlyZero() ? FVector::ForwardVector : SightDir).GetSafeNormal2D();

	FVector TargetCamLoc = SpawnLoc;
	FRotator TargetCamRot = FRotator::ZeroRotator;
	float TargetFov = 64.f;

	const bool bShowcase = ActiveMenuScreen == EDuckMenuScreen::CharacterSelect;
	UCameraComponent* MenuLens = MenuCameraActor->GetCameraComponent();
	const bool bLeavingShowcase = MenuLens && MenuLens->bOverrideAspectRatioAxisConstraint && !bShowcase;
	if (MenuLens)
	{
		MenuLens->bOverrideAspectRatioAxisConstraint = bShowcase;
		MenuLens->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
		MenuLens->SetPostProcessBlendWeight(bShowcase ? 1.f : 0.f);
	}

	// Hills and walls can stand close to the spawn. Keep the lens on the near side of them.
	auto KeepOutside = [this](const FVector& From, const FVector& To)
	{
		FHitResult Wall;
		const FCollisionQueryParams Query(SCENE_QUERY_STAT(DuckMenuCamera), false);
		if (!GetWorld()->SweepSingleByObjectType(Wall, From, To, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
			FCollisionShape::MakeSphere(26.f), Query) || Wall.bStartPenetrating) return To;
		return FVector(Wall.Location);
	};

	if (bShowcase)
	{
		ADuckPlayerCharacter* Hero = Cast<ADuckPlayerCharacter>(GetPawn());
		// The menu places the party at a common mark. Isolate this view, including late joins.
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			if (*It == Hero) HiddenActors.RemoveSwap(Hero);
			else HiddenActors.AddUnique(*It);
		}
		const FVector HeroLoc = Hero ? Hero->GetActorLocation() : SpawnLoc;
		const float Scale = Hero ? Hero->GetActorScale3D().Z : 1.f;
		ShowcaseTime = FMath::Min(1.05f, ShowcaseTime + DeltaTime);
		const float Progress = ShowcaseTime / 1.05f;
		const float Ease = FMath::SmoothStep(0.f, 0.82f, Progress);

		// A short arc and dolly settle on the champion. Compute the projection at
		// the torso plane so neither viewport aspect nor class scale crops the feet.
		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		const float Aspect = SizeX > 0 && SizeY > 0 ? float(SizeX) / SizeY : 16.f / 9.f;
		// Skins with tall headgear step back a little so it clears the title.
		const UStaticMesh* Body = Hero ? Hero->GetSculptedMesh() : nullptr;
		const float Tall = Body ? FMath::Clamp(Body->GetBoundingBox().Max.Z / 172.f, 1.f, 1.2f) : 1.f;
		const float Height = FMath::Max(314.f, 464.f / Aspect) * Scale * Tall * (1.1f - 0.1f * Ease);
		const float Width = Height * Aspect;
		const float Distance = 545.f * Scale;
		const double Yaw = SightDir.Rotation().Yaw;
		TargetCamRot = FRotator(-11.f, Yaw + 6.f * (1.f - Ease), 0.f);
		const FRotationMatrix Axes(TargetCamRot);
		const FVector Torso = HeroLoc - FVector::UpVector * (10.f * Scale);
		// Leave space on the left for the raised bracer and equipment, and move right of the party roster.
		TargetCamLoc = Torso - Axes.GetUnitAxis(EAxis::X) * Distance
			+ Axes.GetUnitAxis(EAxis::Y) * ((IsInParty() ? 0.11f : 0.15f) * Width)
			- Axes.GetUnitAxis(EAxis::Z) * ((0.09f - 0.25f * (Tall - 1.f)) * Height);
		// Closer up, a wider lens still shows the whole champion.
		TargetCamLoc = KeepOutside(Torso, TargetCamLoc);
		const float Depth = FMath::Clamp(float((Torso - TargetCamLoc) | Axes.GetUnitAxis(EAxis::X)), 200.f, Distance);
		TargetFov = FMath::RadiansToDegrees(2.f * FMath::Atan(Width / (2.f * Depth)));
		if (MenuLens)
		{
			FPostProcessSettings& Focus = MenuLens->PostProcessSettings;
			Focus.bOverride_DepthOfFieldFocalDistance = true;
			Focus.DepthOfFieldFocalDistance = Depth - 24.f * Scale;
			Focus.bOverride_DepthOfFieldFstop = true;
			Focus.DepthOfFieldFstop = 1.4f;
			Focus.bOverride_DepthOfFieldSensorWidth = true;
			Focus.DepthOfFieldSensorWidth = 58.f;
		}
		if (Hero)
		{
			// Keep both eyes visible with the equipped wing slightly forward.
			const FRotator Facing(0.f, (TargetCamLoc - HeroLoc).Rotation().Yaw - 15.f, 0.f);
			Hero->SetActorRotation(Facing);
			SetControlRotation(Facing);
			Hero->SetShowcasePose(ShowcaseClassId, Progress);

			// Soften backlighting in randomized spawn clearings. The light belongs
			// to this local camera and is disabled as soon as selection ends.
			if (!IsValid(ShowcaseFill))
			{
				ShowcaseFill = NewObject<UPointLightComponent>(MenuCameraActor);
				ShowcaseFill->SetMobility(EComponentMobility::Movable);
				ShowcaseFill->SetCastShadows(false);
				ShowcaseFill->SetIntensityUnits(ELightUnits::Candelas);
				ShowcaseFill->SetIntensity(10.f);
				ShowcaseFill->SetAttenuationRadius(260.f);
				ShowcaseFill->SetLightColor(FLinearColor(1.f, 0.88f, 0.74f));
				ShowcaseFill->RegisterComponent();
			}
			ShowcaseFill->SetWorldLocation(HeroLoc - SightDir * 130.f - SightRight * 55.f + FVector::UpVector * 92.f);
			ShowcaseFill->SetVisibility(true);
		}
	}
	else
	{
		// Main Menu Elden Ring Landscape Vista: looking through the sunlit Sanctuary Archway & Braziers toward the 42m Golden Great-Tree!
		const float DriftLat = FMath::Sin(MenuCamElapsed * 0.24f) * 34.f;
		const float DriftVert = FMath::Sin(MenuCamElapsed * 0.17f) * 14.f;
		TargetCamLoc = SpawnLoc + SightDir * 150.f + SightRight * (-55.f + DriftLat) + FVector(0.f, 0.f, 185.f + DriftVert);
		TargetCamLoc = KeepOutside(SpawnLoc + FVector(0.f, 0.f, 60.f), TargetCamLoc);
		const FVector VistaFocus = FMath::Lerp(ArchLoc + FVector(0.f, 0.f, 260.f), TreeLoc + FVector(0.f, 0.f, 1450.f), 0.32f);
		// Shift focus slightly left so the sunlit Archway & Golden Great-Tree shine across center-right while left vignette holds title!
		const FVector LookTarget = VistaFocus - SightRight * 180.f;
		TargetCamRot = (LookTarget - TargetCamLoc).Rotation();
		// Some seeds place the tree far off the arch axis. Keep the opening in frame
		// rather than aiming the center of the vista into a stone pillar.
		const double ArchYaw = (ArchLoc - TargetCamLoc).Rotation().Yaw;
		const double YawOffset = FMath::FindDeltaAngleDegrees(ArchYaw, TargetCamRot.Yaw);
		TargetCamRot.Yaw = ArchYaw + FMath::Clamp(YawOffset, -7.0, 5.0);
		TargetFov = 64.f;
	}

	if (!bMenuCamInitialized)
	{
		// The menu shares the playable level. Suppress loot markers for this view only.
		auto HideBeam = [this](UPrimitiveComponent* Beam)
		{
			if (Beam && !HiddenPrimitiveComponents.Contains(Beam))
			{
				HiddenPrimitiveComponents.Add(Beam);
				MenuHiddenBeams.Add(Beam);
			}
		};
		for (TActorIterator<ADuckLootChest> It(GetWorld()); It; ++It) HideBeam(It->RarityBeamMesh);
		for (TActorIterator<ADuckLootPickup> It(GetWorld()); It; ++It)
		{
			HideBeam(It->RarityBeamMesh);
			if (UMaterialBillboardComponent* Aura = It->FindComponentByClass<UMaterialBillboardComponent>())
			{
				HideBeam(Aura);
				HideBeam(It->CoreMesh);
			}
		}
	}
	// Cut straight to the portrait camera instead of sweeping through the pawn.
	if (!bMenuCamInitialized || bShowcase || bLeavingShowcase)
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

	if (ActiveMenuScreen == EDuckMenuScreen::Multiplayer)
	{
		HandleMultiplayerNavigation();
	}
	else if (ActiveMenuScreen == EDuckMenuScreen::Collection)
	{
		HandleCollectionNavigation();
	}
	else if (ActiveMenuScreen == EDuckMenuScreen::RunSummary)
	{
		HandleSummaryNavigation();
	}
	else if (ActiveMenuScreen == EDuckMenuScreen::MainMenu)
	{
		if (WasInputKeyJustPressed(EKeys::Up) || WasInputKeyJustPressed(EKeys::W)
			|| WasInputKeyJustPressed(EKeys::Gamepad_DPad_Up) || WasInputKeyJustPressed(EKeys::Gamepad_LeftStick_Up))
		{
			HoveredMainMenuIndex = (HoveredMainMenuIndex + 4) % 5;
		}
		else if (WasInputKeyJustPressed(EKeys::Down) || WasInputKeyJustPressed(EKeys::S)
			|| WasInputKeyJustPressed(EKeys::Gamepad_DPad_Down) || WasInputKeyJustPressed(EKeys::Gamepad_LeftStick_Down))
		{
			HoveredMainMenuIndex = (HoveredMainMenuIndex + 1) % 5;
		}
		else if (WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::SpaceBar)
			|| WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom))
		{
			if (HoveredMainMenuIndex == 0) OpenCharacterSelect();
			else if (HoveredMainMenuIndex == 1) OpenMultiplayer();
			else if (HoveredMainMenuIndex == 2) OpenCollection();
			else if (HoveredMainMenuIndex == 3) OpenOptionsFromMenu(EDuckMenuScreen::MainMenu);
			else QuitToDesktop();
		}
		else if (WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
		{
			OpenOptionsFromMenu(EDuckMenuScreen::MainMenu);
		}
	}
	else if (ActiveMenuScreen == EDuckMenuScreen::CharacterSelect)
	{
		if (WasInputKeyJustPressed(EKeys::B) && GetNetMode() == NM_Standalone)
		{
			EmbarkSandbox();
			return;
		}
		if (WasInputKeyJustPressed(EKeys::R))
		{
			EmbarkOldMaps();
			return;
		}
		UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
		const int32 NumClasses = Reg ? FMath::Max(1, Reg->GetAllClasses().Num()) : 5;

		if (WasInputKeyJustPressed(EKeys::Left) || WasInputKeyJustPressed(EKeys::A)
			|| WasInputKeyJustPressed(EKeys::Gamepad_DPad_Left) || WasInputKeyJustPressed(EKeys::Gamepad_LeftStick_Left)
			|| WasInputKeyJustPressed(EKeys::Gamepad_LeftShoulder))
		{
			PreviewMenuClass((SelectedMenuClassIndex + NumClasses - 1) % NumClasses);
		}
		else if (WasInputKeyJustPressed(EKeys::Right) || WasInputKeyJustPressed(EKeys::D)
			|| WasInputKeyJustPressed(EKeys::Gamepad_DPad_Right) || WasInputKeyJustPressed(EKeys::Gamepad_LeftStick_Right)
			|| WasInputKeyJustPressed(EKeys::Gamepad_RightShoulder))
		{
			PreviewMenuClass((SelectedMenuClassIndex + 1) % NumClasses);
		}
		else if (WasInputKeyJustPressed(EKeys::Up) || WasInputKeyJustPressed(EKeys::W)
			|| WasInputKeyJustPressed(EKeys::Gamepad_DPad_Up) || WasInputKeyJustPressed(EKeys::Gamepad_LeftStick_Up))
		{
			DuckCollection::CycleSkin(*this, -1);
		}
		else if (WasInputKeyJustPressed(EKeys::Down) || WasInputKeyJustPressed(EKeys::S)
			|| WasInputKeyJustPressed(EKeys::Gamepad_DPad_Down) || WasInputKeyJustPressed(EKeys::Gamepad_LeftStick_Down))
		{
			DuckCollection::CycleSkin(*this, 1);
		}
		else if (WasInputKeyJustPressed(EKeys::G) || WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Top))
		{
			const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
			if (GS) ChooseDifficulty(EDuckDifficulty((int32(GS->Difficulty) + 1) % (int32(EDuckDifficulty::Hard) + 1)));
		}
		else if (WasInputKeyJustPressed(EKeys::One))   PreviewMenuClass(0);
		else if (WasInputKeyJustPressed(EKeys::Two))   PreviewMenuClass(1);
		else if (WasInputKeyJustPressed(EKeys::Three)) PreviewMenuClass(2);
		else if (WasInputKeyJustPressed(EKeys::Four))  PreviewMenuClass(3);
		else if (WasInputKeyJustPressed(EKeys::Five))  PreviewMenuClass(4);
		else if (WasInputKeyJustPressed(EKeys::Enter) || WasInputKeyJustPressed(EKeys::SpaceBar)
			|| WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom))
		{
			ConfirmChampion();
		}
		else if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::BackSpace)
			|| WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right) || WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
		{
			// Options holds LEAVE PARTY, so one stray key cannot drop the connection.
			if (IsInParty()) OpenOptionsFromMenu(EDuckMenuScreen::MainMenu);
			else OpenMainMenu();
		}
	}
	else if (ActiveMenuScreen == EDuckMenuScreen::Options)
	{
		if (WasInputKeyJustPressed(EKeys::Gamepad_LeftShoulder))
		{
			ActiveOptionsTab = 0;
		}
		else if (WasInputKeyJustPressed(EKeys::Gamepad_RightShoulder))
		{
			ActiveOptionsTab = 1;
		}
		else if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::BackSpace)
			|| WasInputKeyJustPressed(EKeys::P)
			|| WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right)
			|| WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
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
		if (IsSandbox() && (WasInputKeyJustPressed(EKeys::B) ||
			(bSandboxPanelOpen && (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::P)))))
		{
			ToggleSandboxPanel();
			return;
		}
		if (bSandboxPanelOpen) return;
		if (Arrival && !Arrival->HasLanded()) return;	// Its own keys skip it.
		if (Ending)
		{
			if (bWinScreen && (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right))) CloseWinScreen();
			return;
		}
		if (HavenPanel.IsSet())
		{
			const auto* Hero = Cast<ADuckPlayerCharacter>(GetPawn());
			const bool bClose = GFrameCounter > HavenPanelFrame && (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::P) ||
				WasInputKeyJustPressed(GetBoundKey(EDuckBindableAction::Interact)) || WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right));
			// Also closes when the party moves on.
			if (bClose || !ADuckHaven::IsAtStation(Hero, *HavenPanel)) CloseHavenPanel();
			return;
		}
		// Gameplay: Esc, P, or Start opens Options pause overlay
		if (WasInputKeyJustPressed(EKeys::Escape) || WasInputKeyJustPressed(EKeys::P)
			|| WasInputKeyJustPressed(EKeys::Gamepad_Special_Right))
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
		else if (bShowClassSelectOverlay && WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Right))
		{
			bShowClassSelectOverlay = false;
		}
	}
}

void ADuckPlayerController::LeaveShowcase()
{
	HiddenActors.RemoveAllSwap([](const TObjectPtr<AActor>& Actor)
	{
		return Actor && Actor->IsA<ADuckPlayerCharacter>();
	});
	if (ShowcaseFill) ShowcaseFill->SetVisibility(false);
	if (ShowcaseHiddenFlowers.IsValid())
	{
		HiddenPrimitiveComponents.RemoveSwap(ShowcaseHiddenFlowers);
		ShowcaseHiddenFlowers.Reset();
	}
	if (ADuckPlayerCharacter* Hero = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Hero->SetShowcasePose(NAME_None, 0.f);
	}
}

bool ADuckPlayerController::CanSoloPause() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	if (World->GetNetMode() == NM_Standalone)
	{
		return true;
	}
	if (World->GetNetMode() == NM_ListenServer)
	{
		const AGameStateBase* GS = World->GetGameState();
		return !GS || GS->PlayerArray.Num() <= 1;
	}
	return false;
}

bool ADuckPlayerController::IsSoloPaused() const
{
	const UWorld* World = GetWorld();
	return bSoloPauseActive && World && World->IsPaused();
}

void ADuckPlayerController::ClearSoloPause()
{
	const bool bWasPaused = bSoloPauseActive;
	bSoloPauseActive = false;
	if (bWasPaused || (GetWorld() && GetWorld()->IsPaused() && CanSoloPause()))
	{
		SetPause(false);
	}
}

void ADuckPlayerController::OpenMainMenu()
{
	DropEnding();
	DropArrival();
	HavenPanel.Reset();
	// Connected players have a lobby instead of a title screen.
	if (IsInParty())
	{
		OpenCharacterSelect();
		return;
	}
	ActiveTextField = EDuckTextField::None;
	bSandboxPanelOpen = false;
	bSandboxSearching = false;
	bSandboxLeftCtrlDown = false;
	bSandboxRightCtrlDown = false;
	bSandboxLeftAltDown = false;
	bSandboxRightAltDown = false;
	CancelRebind();
	ClearSoloPause();
	LeaveShowcase();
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
	DropEnding();
	DropArrival();
	CancelRebind();
	ClearSoloPause();
	ActiveMenuScreen = EDuckMenuScreen::CharacterSelect;
	if (IsInParty())
	{
		// The class may have been swapped during the last run.
		const auto* PS = GetPlayerState<ADuckPlayerState>();
		const auto* Registry = UDuckContentRegistry::Get(GetWorld());
		const int32 Current = PS && Registry ? Registry->GetAllClasses().IndexOfByKey(PS->GetSelectedClass()) : INDEX_NONE;
		if (Current != INDEX_NONE) SelectedMenuClassIndex = Current;
	}
	else if (auto* Session = UDuckSessionSubsystem::Get(this)) Session->ClearNotice();
	// Some seeds place tall blooms between the portrait lens and the champion.
	// Only this local view hides them. The generated landscape is unchanged.
	if (TActorIterator<ADuckWorldBuilder> Builder(GetWorld()); Builder)
	{
		UPrimitiveComponent* Flowers = Builder->WildflowersISM;
		if (Flowers && !HiddenPrimitiveComponents.Contains(Flowers))
		{
			ShowcaseHiddenFlowers = Flowers;
			HiddenPrimitiveComponents.Add(Flowers);
		}
	}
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
	CancelRebind();
	OptionsReturnScreen = ReturnTo;
	ActiveMenuScreen = EDuckMenuScreen::Options;
	ApplyMenuInputMode(true);

	if (ReturnTo == EDuckMenuScreen::None && CanSoloPause())
	{
		if (SetPause(true))
		{
			bSoloPauseActive = true;
		}
	}
}

void ADuckPlayerController::TickEnding(float DeltaTime)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	if (!GS || !PS || GS->EndingServerTime <= 0.f || GS->StagePhase != EDuckStagePhase::StageCleared)
	{
		// The party moved on while this player was still watching.
		if (Ending)
		{
			DropEnding();
			if (ActiveMenuScreen == EDuckMenuScreen::None) CloseMenusToGameplay();
		}
		SeenEnding = 0.f;
		return;
	}

	const float Since = GS->GetServerWorldTimeSeconds() - GS->EndingServerTime;
	if (!Ending && SeenEnding != GS->EndingServerTime && Since >= 0.f)
	{
		SeenEnding = GS->EndingServerTime;
		// Anyone who joins later only finds the morning it left behind.
		if (Since > 4.f || !GetPawn() || PS->IsChoosingChampion())
		{
			ADuckEnding::ApplyAftermath(GetWorld());
			return;
		}
		ReleaseHeldInputs();
		CloseMenusToGameplay();
		bShowInventoryOverlay = false;
		bShowClassSelectOverlay = false;
		EndingRunTime = GS->RunElapsedSeconds;
		FActorSpawnParameters Params;
		Params.Owner = this;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Ending = GetWorld()->SpawnActor<ADuckEnding>(Params);
		if (Ending) Ending->Begin(this);
	}
	if (!Ending || bWinScreen) return;

	// The keys were probably busy when the king fell, so skipping takes a hold.
	const bool bHeld = IsInputKeyDown(EKeys::SpaceBar) || IsInputKeyDown(EKeys::Escape) || IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
	Ending->SkipHold = bHeld && Ending->GetTime() > 0.8f ? Ending->SkipHold + DeltaTime / 0.8f : 0.f;
	if (Ending->SkipHold >= 1.f) SkipEnding();
	if (Ending->IsFinished())
	{
		bWinScreen = true;
		ApplyMenuInputMode(true);
	}
}

void ADuckPlayerController::TickBossFilm(float DeltaTime)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;
	const float Start = GS->StagePhase == EDuckStagePhase::BossFight ? GS->BossFilmServerTime : 0.f;
	if (BossFilm)
	{
		// It holds its last picture until the host has put the real one in his place.
		const bool bHeld = IsInputKeyDown(EKeys::SpaceBar) || IsInputKeyDown(EKeys::Escape) || IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
		BossFilm->SkipHold = bHeld && BossFilm->GetTime() > .5f ? BossFilm->SkipHold + DeltaTime / .6f : 0.f;
		const bool bSkip = BossFilm->SkipHold >= 1.f;
		if (Start == SeenBossFilm && !bSkip && ActiveMenuScreen == EDuckMenuScreen::None && BossFilm->GetTime() < ADuckBossFilm::Length + 2.f) return;
		const bool bWatched = Start != SeenBossFilm && GetPawn();
		BossFilm->Retire();
		if (GetViewTarget() == BossFilm && GetPawn()) SetViewTargetWithBlend(GetPawn(), bWatched ? .7f : .25f, VTBlend_EaseInOut, 2.f);
		BossFilm = nullptr;
		if (Start == SeenBossFilm) ServerBossFilmDone();
		return;
	}
	if (Start <= 0.f || Start == SeenBossFilm || !GetPawn()) return;
	const TActorIterator<ADuckWorldBuilder> Land(GetWorld());
	const float Since = GS->GetServerWorldTimeSeconds() - Start;
	if (!Land || (Since < 3.f && !Land->IsNearBossArena(GetPawn()->GetActorLocation()))) return;
	SeenBossFilm = Start;
	// Who joins in the middle just waits for the fight.
	if (Since >= 3.f) { ServerBossFilmDone(); return; }
	ReleaseHeldInputs();
	bShowInventoryOverlay = false;
	bShowClassSelectOverlay = false;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	BossFilm = GetWorld()->SpawnActor<ADuckBossFilm>(Params);
	if (BossFilm) BossFilm->Begin(this, FMath::Max(0.f, Since));
}

bool ADuckPlayerController::IsWaitingForBossFilm() const
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	return GS && !BossFilm && GS->StagePhase == EDuckStagePhase::BossFight && GS->BossFilmServerTime > 0.f && SeenBossFilm == GS->BossFilmServerTime;
}

void ADuckPlayerController::ServerBossFilmDone_Implementation()
{
	if (auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>()) Mode->NoteBossFilmDone(this);
}

bool ADuckPlayerController::IsPanelOpen() const
{
	return bSandboxPanelOpen || HavenPanel.IsSet() || Ending || BossFilm || (Arrival && !Arrival->HasLanded());
}

bool ADuckPlayerController::IsArrivalDue() const
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	if (Arrival || !GS || !PS || !GS->Travel.bFilm || GS->Travel.Arrive <= 0.f || GS->Travel.Arrive == SeenArrival) return false;
	// Who joins later just starts to play.
	return GS->StagePhase == EDuckStagePhase::Exploring && GS->GetServerWorldTimeSeconds() - GS->Travel.Arrive < 8.f &&
		ActiveMenuScreen == EDuckMenuScreen::None && !PS->IsChoosingChampion() && !PS->IsDowned() && Cast<ADuckPlayerCharacter>(GetPawn());
}

void ADuckPlayerController::ServerReportLand_Implementation(int32 Seed, const TArray<float>& Heights)
{
	const TActorIterator<ADuckWorldBuilder> Land(GetWorld());
	if (!Land || Land->StageLayoutSeed != Seed || Heights.Num() != ADuckWorldBuilder::LandPoints) return;
	const TArray<float> Mine = Land->MeasureLand();
	int32 Off = 0;
	float Most = 0.f;
	for (int32 I = 0; I < Mine.Num(); ++I)
	{
		const float Apart = FMath::Abs(Mine[I] - Heights[I]);
		if (Apart < 5.f) continue;
		++Off;
		Most = FMath::Max(Most, Apart);
	}
	if (Off > 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("Land %d is DIFFERENT for a guest: %d of %d points, up to %.0f cm"), Seed, Off, Mine.Num(), Most);
	}
	else
	{
		UE_LOG(LogTemp, Display, TEXT("Land %d is the same for a guest"), Seed);
	}
}

void ADuckPlayerController::TickArrival()
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;
	if (!HasAuthority())
	{
		const TActorIterator<ADuckWorldBuilder> Built(GetWorld());
		if (Built && Built->StageLayoutSeed != ReportedLand && Built->IsShowing(Built->StageLayoutSeed))
		{
			ReportedLand = Built->StageLayoutSeed;
			ServerReportLand(ReportedLand, Built->MeasureLand());
		}
	}
	if (GS->Travel.Leave > 0.f && GS->Travel.Leave != SeenLeave && GS->Travel.Leave - GS->GetServerWorldTimeSeconds() < ADuckArrival::LeaveSeconds)
	{
		SeenLeave = GS->Travel.Leave;
		UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_RiftLeave.SFX_RiftLeave")), 0.9f);
	}
	if (Arrival)
	{
		const auto* Hero = Cast<ADuckPlayerCharacter>(GetPawn());
		if (Arrival->IsFinished() || GS->Travel.Arrive != SeenArrival || ActiveMenuScreen != EDuckMenuScreen::None || !Hero || Hero->IsDead())
		{
			DropArrival();
			return;
		}
		if (Arrival->HasLanded()) return;	// These keys play the game again.
		for (const FKey& Key : { EKeys::SpaceBar, EKeys::Escape, EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_Special_Right })
		{
			if (Arrival->GetTime() > 0.3f && WasInputKeyJustPressed(Key)) Arrival->Skip();
		}
		return;
	}
	if (!IsArrivalDue()) return;
	const TActorIterator<ADuckWorldBuilder> Land(GetWorld());
	if (!Land || !Land->IsShowing(GS->Travel.LayoutSeed)) return;
	SeenArrival = GS->Travel.Arrive;
	ReleaseHeldInputs();
	bShowInventoryOverlay = false;
	bShowClassSelectOverlay = false;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Arrival = GetWorld()->SpawnActor<ADuckArrival>(Params);
	if (Arrival) Arrival->Begin(this);
}

void ADuckPlayerController::DropArrival()
{
	if (!Arrival) return;
	Arrival->Retire();
	// The film ends exactly where the hero's own camera is.
	if (GetViewTarget() == Arrival && GetPawn()) SetViewTarget(GetPawn());
	Arrival = nullptr;
}

void ADuckPlayerController::TickRaceLeave(float DeltaTime)
{
	const auto* PS = GetPlayerState<ADuckPlayerState>();
	UDuckHavenComponent* Haven = PS ? PS->GetHaven() : nullptr;
	if (!Haven) return;
	const bool bHeld = Haven->IsRacing() && ActiveMenuScreen == EDuckMenuScreen::None && !IsPanelOpen() && !bShowInventoryOverlay &&
		(IsInputKeyDown(GetBoundKey(EDuckBindableAction::Interact)) || IsInputKeyDown(EKeys::Gamepad_FaceButton_Left));
	const float Before = Haven->LeaveHold;
	// The press that opened the race must be let go first.
	if (!bHeld) bRaceLeaveArmed = Haven->IsRacing();
	Haven->LeaveHold = bHeld && bRaceLeaveArmed ? FMath::Min(1.f, Before + DeltaTime / 0.8f) : 0.f;
	if (Haven->LeaveHold >= 1.f && Before < 1.f) Haven->ServerLeaveRace();
}

void ADuckPlayerController::SkipEnding()
{
	if (Ending) Ending->Finish();
}

void ADuckPlayerController::CloseWinScreen()
{
	if (!bWinScreen) return;
	DropEnding();
	CloseMenusToGameplay();
}

void ADuckPlayerController::DropEnding()
{
	bWinScreen = false;
	if (!Ending) return;
	Ending->Retire();
	Ending = nullptr;
}

void ADuckPlayerController::ClientOpenHavenPanel_Implementation(EDuckHavenStation Station)
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	ReleaseHeldInputs();
	bShowInventoryOverlay = false;
	bShowClassSelectOverlay = false;
	ApplyMenuInputMode(true);
	HavenPanel = Station;
	HavenPanelFrame = GFrameCounter;
}

void ADuckPlayerController::CloseHavenPanel()
{
	if (HavenPanel.IsSet()) CloseMenusToGameplay();
}

void ADuckPlayerController::CloseMenusToGameplay()
{
	HavenPanel.Reset();
	bSandboxPanelOpen = false;
	bSandboxSearching = false;
	bSandboxLeftCtrlDown = false;
	bSandboxRightCtrlDown = false;
	bSandboxLeftAltDown = false;
	bSandboxRightAltDown = false;
	CancelRebind();
	ClearSoloPause();
	LeaveShowcase();
	for (const auto& Beam : MenuHiddenBeams)
	{
		HiddenPrimitiveComponents.RemoveSwap(Beam);
	}
	MenuHiddenBeams.Reset();
	bMenuCamInitialized = false;
	ActiveMenuScreen = EDuckMenuScreen::None;
	bIgnorePrimaryUntilReleased = IsInputKeyDown(EKeys::LeftMouseButton) || IsInputKeyDown(GetBoundKey(EDuckBindableAction::Primary));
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

	const UDuckCharacterClassData* ClassData = Reg ? Reg->GetClassByIndex(SelectedMenuClassIndex) : nullptr;
	ShowcaseClassId = ClassData ? ClassData->ClassId : NAME_None;
	ShowcaseTime = 0.f;
	UpdateMenuCamera(0.f);

	if (USoundBase* ClickSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")))
	{
		UDuckMusicSubsystem::PlayScaledSfx2D(this, ClickSfx, 0.50f, 0.96f + SelectedMenuClassIndex * 0.04f);
	}
}

void ADuckPlayerController::EmbarkOldMaps()
{
	if (ActiveMenuScreen != EDuckMenuScreen::CharacterSelect || (IsInParty() && !(IsPartyHost() && CanStartRun()))) return;
	CancelRebind();
	ClearSoloPause();
	if (USoundBase* EmbarkSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_ShrineActivate.SFX_ShrineActivate")))
	{
		UDuckMusicSubsystem::PlayScaledSfx2D(this, EmbarkSfx, 0.80f, 1.2f);
	}
	ServerStartSinglePlayerRun(SelectedMenuClassIndex, true);
}

void ADuckPlayerController::EmbarkSelectedClass()
{
	CancelRebind();
	ClearSoloPause();
	if (USoundBase* EmbarkSfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_ShrineActivate.SFX_ShrineActivate")))
	{
		UDuckMusicSubsystem::PlayScaledSfx2D(this, EmbarkSfx, 0.80f, 1.05f);
	}
	ServerStartSinglePlayerRun(SelectedMenuClassIndex);
}

void ADuckPlayerController::QuitToDesktop()
{
	UKismetSystemLibrary::QuitGame(GetWorld(), this, EQuitPreference::Quit, false);
}

void ADuckPlayerController::ApplyMasterVolumeOption()
{
	ApplyAudioOptions();
}

void ADuckPlayerController::ApplyAudioOptions()
{
	OptionMasterVolume = FMath::Clamp(OptionMasterVolume, 0.f, 1.f);
	OptionMusicVolume = FMath::Clamp(OptionMusicVolume, 0.f, 1.f);
	OptionSfxVolume = FMath::Clamp(OptionSfxVolume, 0.f, 1.f);

	UDuckMusicSubsystem::SyncMusicVolume(GetWorld(), OptionMusicVolume);
	UDuckMusicSubsystem::SetGlobalSfxVolume(OptionSfxVolume);

#if WITH_EDITOR
	// Keep the editor's own game-sound mute. Read by name, because game code cannot link against UnrealEd.
	if (const UClass* PlaySettings = GIsEditor ? FindObject<UClass>(nullptr, TEXT("/Script/UnrealEd.LevelEditorPlaySettings")) : nullptr)
	{
		const FBoolProperty* GameSound = FindFProperty<FBoolProperty>(PlaySettings, TEXT("EnableGameSound"));
		if (GameSound && !GameSound->GetPropertyValue_InContainer(PlaySettings->GetDefaultObject())) return;
	}
#endif

	if (UWorld* World = GetWorld())
	{
		if (FAudioDeviceHandle AudioDevice = World->GetAudioDevice())
		{
			AudioDevice->SetTransientPrimaryVolume(OptionMasterVolume);
		}
	}
}

float ADuckPlayerController::GetGlobalSfxVolume()
{
	return UDuckMusicSubsystem::GetGlobalSfxVolume();
}

void ADuckPlayerController::LoadOptions()
{
	ApplyEdgeSmoothing();
	// Options missing from the file keep their defaults
	GConfig->GetFloat(DuckOptionsSection, TEXT("MouseSensitivity"), OptionMouseSensitivity, GGameUserSettingsIni);
	GConfig->GetFloat(DuckOptionsSection, TEXT("FieldOfView"), OptionFieldOfView, GGameUserSettingsIni);
	GConfig->GetFloat(DuckOptionsSection, TEXT("MasterVolume"), OptionMasterVolume, GGameUserSettingsIni);
	GConfig->GetFloat(DuckOptionsSection, TEXT("MusicVolume"), OptionMusicVolume, GGameUserSettingsIni);
	GConfig->GetFloat(DuckOptionsSection, TEXT("SfxVolume"), OptionSfxVolume, GGameUserSettingsIni);
	GConfig->GetBool(DuckOptionsSection, TEXT("DamageNumbers"), OptionShowDamageNumbers, GGameUserSettingsIni);
	GConfig->GetBool(DuckOptionsSection, TEXT("CameraShake"), OptionCameraShake, GGameUserSettingsIni);
	GConfig->GetBool(DuckOptionsSection, TEXT("MotionBlur"), OptionMotionBlur, GGameUserSettingsIni);
	GConfig->GetBool(DuckOptionsSection, TEXT("InvertLook"), OptionInvertLook, GGameUserSettingsIni);
	int32 SavedDifficulty = int32(OptionDifficulty);
	GConfig->GetInt(DuckOptionsSection, TEXT("Difficulty"), SavedDifficulty, GGameUserSettingsIni);
	OptionDifficulty = SavedDifficulty >= 0 && SavedDifficulty <= int32(EDuckDifficulty::Hard) ? EDuckDifficulty(SavedDifficulty) : EDuckDifficulty::Normal;

	OptionMouseSensitivity = FMath::Clamp(OptionMouseSensitivity, 0.2f, 1.6f);
	OptionFieldOfView = FMath::Clamp(OptionFieldOfView, 75.f, 110.f);
	OptionMasterVolume = FMath::Clamp(OptionMasterVolume, 0.f, 1.f);
	OptionMusicVolume = FMath::Clamp(OptionMusicVolume, 0.f, 1.f);
	OptionSfxVolume = FMath::Clamp(OptionSfxVolume, 0.f, 1.f);
	ApplyAudioOptions();

	InitDefaultKeybinds();
	TArray<EDuckBindableAction> Unsaved;
	for (uint8 Idx = 0; Idx < static_cast<uint8>(EDuckBindableAction::MAX); ++Idx)
	{
		const EDuckBindableAction Action = static_cast<EDuckBindableAction>(Idx);
		FString KeyNameStr;
		if (!GConfig->GetString(DuckKeybindsSection, GetKeybindConfigName(Action), KeyNameStr, GGameUserSettingsIni)) Unsaved.Add(Action);
		else if (!KeyNameStr.IsEmpty())
		{
			const FKey LoadedKey(*KeyNameStr);
			if (IsValidRebindableKey(LoadedKey))
			{
				CustomKeybinds.Add(Action, LoadedKey);
			}
		}
	}
	SettleNewKeybinds(Unsaved);

	if (DefaultIMC)
	{
		RebuildInputMappings();
	}
}

void ADuckPlayerController::SaveOptions() const
{
	GConfig->SetFloat(DuckOptionsSection, TEXT("MouseSensitivity"), OptionMouseSensitivity, GGameUserSettingsIni);
	GConfig->SetFloat(DuckOptionsSection, TEXT("FieldOfView"), OptionFieldOfView, GGameUserSettingsIni);
	GConfig->SetFloat(DuckOptionsSection, TEXT("MasterVolume"), OptionMasterVolume, GGameUserSettingsIni);
	GConfig->SetFloat(DuckOptionsSection, TEXT("MusicVolume"), OptionMusicVolume, GGameUserSettingsIni);
	GConfig->SetFloat(DuckOptionsSection, TEXT("SfxVolume"), OptionSfxVolume, GGameUserSettingsIni);
	GConfig->SetBool(DuckOptionsSection, TEXT("DamageNumbers"), OptionShowDamageNumbers, GGameUserSettingsIni);
	GConfig->SetBool(DuckOptionsSection, TEXT("CameraShake"), OptionCameraShake, GGameUserSettingsIni);
	GConfig->SetBool(DuckOptionsSection, TEXT("MotionBlur"), OptionMotionBlur, GGameUserSettingsIni);
	GConfig->SetBool(DuckOptionsSection, TEXT("InvertLook"), OptionInvertLook, GGameUserSettingsIni);
	GConfig->SetInt(DuckOptionsSection, TEXT("Difficulty"), int32(OptionDifficulty), GGameUserSettingsIni);

	for (uint8 Idx = 0; Idx < static_cast<uint8>(EDuckBindableAction::MAX); ++Idx)
	{
		const EDuckBindableAction Action = static_cast<EDuckBindableAction>(Idx);
		const FKey BoundKey = GetBoundKey(Action);
		if (BoundKey.IsValid())
		{
			GConfig->SetString(DuckKeybindsSection, GetKeybindConfigName(Action), *BoundKey.GetFName().ToString(), GGameUserSettingsIni);
		}
	}

	if (UGameUserSettings* User = !GIsEditor && GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		// Writes the file's version too. Without it the engine wipes the file on the next launch.
		User->SaveSettings();
	}
	GConfig->Flush(false, GGameUserSettingsIni);
}

int32 ADuckPlayerController::GetGraphicsQuality()
{
	Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
	Scalability::FQualityLevels Preset = Levels;
	Preset.SetFromSingleQualityLevel(Levels.ViewDistanceQuality);
	Levels.ResolutionQuality = Preset.ResolutionQuality;
	return Levels == Preset ? Levels.ViewDistanceQuality : INDEX_NONE;
}

static void ApplyQualityLevels(const Scalability::FQualityLevels& Levels)
{
	Scalability::SetQualityLevels(Levels);
	ADuckPlayerController::ApplyEdgeSmoothing();

	// Inside the editor this is the editor's own quality, which is not the game's to save
	if (UGameUserSettings* User = !GIsEditor && GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		User->ScalabilityQuality = Levels;
		User->SaveSettings();
	}
}

void ADuckPlayerController::SetGraphicsQuality(int32 Level)
{
	Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
	const float ResolutionQuality = Levels.ResolutionQuality;
	Levels.SetFromSingleQualityLevel(Level);
	Levels.ResolutionQuality = ResolutionQuality;
	ApplyQualityLevels(Levels);
}

void ADuckPlayerController::ApplyEdgeSmoothing()
{
	if (GIsEditor) return;
	if (IConsoleVariable* Method = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		Method->Set(int32(Scalability::GetQualityLevels().AntiAliasingQuality <= 0 ? AAM_TemporalAA : AAM_TSR), ECVF_SetByGameSetting);
	}
}

float ADuckPlayerController::GetRenderResolution()
{
	return Scalability::GetQualityLevels().ResolutionQuality;
}

void ADuckPlayerController::SetRenderResolution(float Percent)
{
	Scalability::FQualityLevels Levels = Scalability::GetQualityLevels();
	Levels.ResolutionQuality = Percent;
	ApplyQualityLevels(Levels);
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

		// Letting go matters too: it releases the hook and throws the punch.
		struct FHeldAbility { UInputAction* Key; FGameplayTag Value; };
		const FHeldAbility HeldAbilities[] = {
			{IA_Secondary, DuckTags::Ability_Secondary}, {IA_Utility, DuckTags::Ability_Utility}, {IA_Special, DuckTags::Ability_Special}};
		for (const auto& Held : HeldAbilities)
		{
			EIC->BindAction(Held.Key, ETriggerEvent::Started, this, &ADuckPlayerController::HandleAbilityPressed, Held.Value);
			EIC->BindAction(Held.Key, ETriggerEvent::Completed, this, &ADuckPlayerController::HandleAbilityReleased, Held.Value);
			EIC->BindAction(Held.Key, ETriggerEvent::Canceled, this, &ADuckPlayerController::HandleAbilityReleased, Held.Value);
		}

		EIC->BindAction(IA_Interact, ETriggerEvent::Started, this, &ADuckPlayerController::HandleInteract);
		EIC->BindAction(IA_ActiveItem, ETriggerEvent::Started, this, &ADuckPlayerController::HandleActiveItem);
		EIC->BindAction(IA_HoldInventory, ETriggerEvent::Started, this, &ADuckPlayerController::HandleInventoryPressed);
		EIC->BindAction(IA_HoldInventory, ETriggerEvent::Completed, this, &ADuckPlayerController::HandleInventoryReleased);
		EIC->BindAction(IA_HoldInventory, ETriggerEvent::Canceled, this, &ADuckPlayerController::HandleInventoryReleased);
		EIC->BindAction(IA_ToggleClassMenu, ETriggerEvent::Started, this, &ADuckPlayerController::HandleToggleClassMenu);
		EIC->BindAction(IA_Ping, ETriggerEvent::Started, this, &ADuckPlayerController::HandlePing);
		EIC->BindAction(IA_Emote, ETriggerEvent::Started, this, &ADuckPlayerController::HandleEmotePressed);
		EIC->BindAction(IA_Emote, ETriggerEvent::Completed, this, &ADuckPlayerController::HandleEmoteReleased);
		EIC->BindAction(IA_Emote, ETriggerEvent::Canceled, this, &ADuckPlayerController::HandleEmoteCanceled);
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
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;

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
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;

	// The mouse drives the cursor while Tab is held
	if (bShowInventoryOverlay) return;

	const FVector2D Axis = Value.Get<FVector2D>();
	if (bEmoteHeld)
	{
		// The camera rests while the emote wheel is aimed.
		WheelAim = (WheelAim + Axis).GetClampedToMaxSize(WheelReach);
		return;
	}
	AddYawInput(Axis.X * OptionMouseSensitivity);
	AddPitchInput(Axis.Y * OptionMouseSensitivity * (OptionInvertLook ? -1.f : 1.f));
}

void ADuckPlayerController::HandleJump()
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;

	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Char->GetDuckMovement()->SetHeld(EDuckHeld::Jump, true);
		Char->DoDuckJump();
	}
}

void ADuckPlayerController::HandleJumpReleased()
{
	if (auto* Char = Cast<ADuckPlayerCharacter>(GetPawn())) Char->GetDuckMovement()->SetHeld(EDuckHeld::Jump, false);
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;

	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Char->DoDuckJumpReleased();
	}
}

void ADuckPlayerController::HandleSprintToggle()
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;

	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Char->ToggleSprint();
	}
}

void ADuckPlayerController::SetMoveHeld(const FGameplayTag& InputTag, bool bHeld)
{
	auto* Char = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Char) return;
	if (InputTag == DuckTags::Ability_Utility) Char->GetDuckMovement()->SetHeld(EDuckHeld::Dash, bHeld);
	else if (InputTag == DuckTags::Ability_Secondary) Char->GetDuckMovement()->SetHeld(EDuckHeld::Hook, bHeld);
}

void ADuckPlayerController::ReleaseHeldInputs()
{
	for (const FGameplayTag Tag : {FGameplayTag(DuckTags::Ability_Primary), FGameplayTag(DuckTags::Ability_Secondary),
		FGameplayTag(DuckTags::Ability_Utility), FGameplayTag(DuckTags::Ability_Special)})
	{
		HandleAbilityReleased(Tag);
	}
	if (auto* Char = Cast<ADuckPlayerCharacter>(GetPawn())) Char->GetDuckMovement()->SetHeld(EDuckHeld::Jump, false);
}

void ADuckPlayerController::UpdateRotation(float DeltaTime)
{
	Super::UpdateRotation(DeltaTime);
	// The camera only turns a little to the sides of a flying punch.
	const auto* Char = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Char || !IsLocalController() || Char->GetDuckMovement()->GetMove() != EDuckMove::Punch) return;
	const FVector Flight = Char->GetDuckMovement()->GetPunchDirection();
	if (Flight.Size2D() < 0.2) return;
	const float Middle = Flight.Rotation().Yaw;
	FRotator View = GetControlRotation();
	const float Side = FMath::FindDeltaAngleDegrees(Middle, View.Yaw);
	if (FMath::Abs(Side) <= UDuckPlayerMovement::PunchLookDegrees) return;
	View.Yaw = Middle + FMath::Clamp(Side, -UDuckPlayerMovement::PunchLookDegrees, UDuckPlayerMovement::PunchLookDegrees);
	SetControlRotation(View);
}

void ADuckPlayerController::HandleAbilityPressed(FGameplayTag InputTag)
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	if (bIgnorePrimaryUntilReleased && InputTag == DuckTags::Ability_Primary) return;

	// Mouse buttons belong to the cursor while Tab is held; movement skills still work
	if (bShowInventoryOverlay && (InputTag == DuckTags::Ability_Primary || InputTag == DuckTags::Ability_Secondary)) return;

	SetMoveHeld(InputTag, true);

	// Attacking/casting cancels sprint (RoR2 style!)
	const auto* Member = GetPlayerState<ADuckPlayerState>();
	const UDuckCharacterClassData* Kit = Member ? Member->GetSelectedClass() : nullptr;
	const bool bRunsOn = InputTag == DuckTags::Ability_Special && Kit && Kit->SpecialAbility && Kit->SpecialAbility.GetDefaultObject()->bKeepsSprint;
	if (!bRunsOn && (InputTag == DuckTags::Ability_Primary || InputTag == DuckTags::Ability_Secondary || InputTag == DuckTags::Ability_Special))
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
	SetMoveHeld(InputTag, false);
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
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	// Enhanced Input may dispatch Interact before Inventory when both start on the same frame.
	if (bShowInventoryOverlay || IsInputKeyDown(GetBoundKey(EDuckBindableAction::Inventory)) ||
		IsInputKeyDown(EKeys::Gamepad_Special_Left))
	{
		auto* Char = Cast<ADuckPlayerCharacter>(GetPawn());
		FText Prompt;
		int32 Cost = 0;
		auto* Chest = Char ? Cast<ADuckLootChest>(Char->FindFocusedInteractable(Prompt, Cost)) : nullptr;
		if (const auto* Offer = Chest ? Chest->GetStackOffer(Char) : nullptr)
		{
			const auto* Relics = Char->GetPlayerState<ADuckPlayerState>()->GetRelicComponent();
			ServerStackRelic(Chest, Offer->RelicId, Relics->GetRelicStacks(Offer), Cost);
		}
		// Never turn a missed copy request into a purchase of whatever is now in reach.
		return;
	}
	ServerInteract();
}

void ADuckPlayerController::HandlePing()
{
	if (IsCommsBlocked()) return;
	auto* PS = GetPlayerState<ADuckPlayerState>();
	if (PS && !PS->GetComms()->PingAim()) ClientNotifyItemRefused_Implementation();
}

void ADuckPlayerController::HandleEmotePressed()
{
	if (IsCommsBlocked()) return;
	bEmoteHeld = true;
	EmoteHeldSince = FPlatformTime::Seconds();
	WheelAim = FVector2D::ZeroVector;
}

EDuckEmote ADuckPlayerController::GetWheelEmote() const
{
	if (WheelAim.Size() < WheelReach * 0.35) return EDuckEmote::MAX;
	// The first emote sits at the top and the rest follow clockwise.
	const double Turn = FMath::Atan2(WheelAim.X, -WheelAim.Y) / UE_DOUBLE_TWO_PI;
	constexpr int32 Num = UDuckCommsComponent::NumEmotes;
	return static_cast<EDuckEmote>((FMath::RoundToInt(Turn * Num) + Num) % Num);
}

void ADuckPlayerController::HandleEmoteReleased()
{
	const bool bWasHeld = bEmoteHeld;
	const bool bTap = !IsEmoteWheelOpen();
	bEmoteHeld = false;
	auto* PS = GetPlayerState<ADuckPlayerState>();
	if (!bWasHeld || IsCommsBlocked() || !PS) return;
	EDuckEmote Pick = GetWheelEmote();
	if (Pick == EDuckEmote::MAX)
	{
		// Letting go in the middle of the open wheel sends nothing.
		if (!bTap) return;
		Pick = PS->GetComms()->LastEmote;
	}
	if (!PS->GetComms()->SendEmote(Pick)) ClientNotifyItemRefused_Implementation();
}

void ADuckPlayerController::TickEmoteWheel()
{
	if (!bEmoteHeld) return;
	if (IsCommsBlocked())
	{
		bEmoteHeld = false;
		return;
	}
	float X = 0.f, Y = 0.f;
	GetInputAnalogStickState(EControllerAnalogStick::CAS_RightStick, X, Y);
	const FVector2D Stick(X, -Y);
	if (Stick.Size() > 0.5) WheelAim = Stick.GetSafeNormal() * WheelReach;
}

void ADuckPlayerController::SettleNewKeybinds(const TArray<EDuckBindableAction>& Unsaved)
{
	for (const EDuckBindableAction Action : Unsaved)
	{
		auto IsTaken = [&](const FKey& Key)
		{
			for (const auto& Bind : CustomKeybinds) if (Bind.Key != Action && Bind.Value == Key) return true;
			return false;
		};
		if (!IsTaken(GetBoundKey(Action))) continue;
		for (const FKey& Free : { EKeys::T, EKeys::G, EKeys::V, EKeys::X, EKeys::Z, EKeys::H, EKeys::MiddleMouseButton })
		{
			if (IsTaken(Free)) continue;
			CustomKeybinds.Add(Action, Free);
			break;
		}
	}
}

void ADuckPlayerController::HandleActiveItem()
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerUseActiveItem();
}

void ADuckPlayerController::HandleInventoryPressed()
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	SetInventoryOverlay(true);
}

void ADuckPlayerController::HandleInventoryReleased()
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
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
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;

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
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;

	if (bShowClassSelectOverlay)
	{
		ServerSelectClassByIndex(SlotIndex);
		bShowClassSelectOverlay = false;
	}
}

void ADuckPlayerController::HandleDebugBoss()
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerWarpToBossDebug();
}

void ADuckPlayerController::HandleDebugRestart()
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerRestartRun();
}

void ADuckPlayerController::HandleDebugLoot()
{
	if (IsPanelOpen() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	ServerGrantTestLootDebug();
}

void ADuckPlayerController::ServerStackRelic_Implementation(ADuckLootChest* Chest, FName RelicId, int32 ExpectedStacks, int32 ExpectedCost)
{
	auto* Char = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Char || Char->IsDead() || !IsValid(Chest)) return;
	FText Prompt;
	int32 Cost = 0;
	if (Char->FindFocusedInteractable(Prompt, Cost) != Chest) return;
	Chest->TryStackRelic(Char, RelicId, ExpectedStacks, ExpectedCost);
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
	if (GS && GS->StagePhase == EDuckStagePhase::TeamWipe && !IsChoosingChampion())
	{
		return;
	}

	// A late joiner picks before getting a body.
	const ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!IsChoosingChampion() && (!Char || Char->IsDead()))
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
			if (PS->GetSelectedClass() != Cls) PS->SetReady(false);
			PS->SelectCharacterClass(Cls);
		}
	}
}

void ADuckPlayerController::ServerStartSinglePlayerRun_Implementation(int32 ClassIndex, bool bOldMaps)
{
	if (!MayCommandRun() || (IsInParty() && !CanStartRun())) return;
	if (ADuckGameMode* GM = GetWorld() ? GetWorld()->GetAuthGameMode<ADuckGameMode>() : nullptr)
	{
		if (ADuckPlayerState* Initiator = GetPlayerState<ADuckPlayerState>())
		{
			GM->StartPartyRun(ClassIndex, Initiator, false, bOldMaps);
		}
	}
}

void ADuckPlayerController::ServerReturnToMainMenu_Implementation()
{
	if (!MayCommandRun()) return;
	ClearSoloPause();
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
	if (!MayCommandRun() || IsInLobby()) return;
	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->MarkAssistedRun();
		GM->ActivateBossPortal();
	}
}

void ADuckPlayerController::ServerRestartRun_Implementation()
{
	if (!MayCommandRun() || IsInLobby()) return;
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
		case EDuckRarity::Rare:      return 1.09f;
		case EDuckRarity::Epic:      return 1.16f;
		case EDuckRarity::Legendary: return 1.22f;
		default:                     return 1.00f;
		}
	}
}

void ADuckPlayerController::ServerGrantTestLootDebug_Implementation()
{
	if (!MayCommandRun() || IsInLobby()) return;
	ADuckPlayerState* PS = GetPlayerState<ADuckPlayerState>();
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!PS || !Reg) return;
	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>()) GM->MarkAssistedRun();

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

		if (UDuckItemData* TestItem = Reg->GetRandomActiveItem(Inv->ActiveItem))
		{
			Inv->SetActiveItem(TestItem);
			ClientNotifyItemAcquired(TestItem);
		}
	}
}

void ADuckPlayerController::ClientReportFeat_Implementation(const FDuckFeatReport& Report)
{
	if (auto* Profile = UDuckProfileSubsystem::Get(this)) Profile->Report(Report);
}

void ADuckPlayerController::ClientDiscover_Implementation(FName Id, bool bRelic)
{
	auto* Profile = UDuckProfileSubsystem::Get(this);
	const auto* Registry = UDuckContentRegistry::Get(this);
	if (!Profile || !Registry) return;
	if (bRelic)
	{
		for (const UDuckRelicData* Relic : Registry->GetAllRelics()) if (Relic && Relic->RelicId == Id) return Profile->Discover(Relic);
	}
	else
	{
		for (const UDuckItemData* Item : Registry->GetAllItems()) if (Item && Item->ItemId == Id) return Profile->Discover(Item);
	}
}

void ADuckPlayerController::ClientNotifyRelicAcquired_Implementation(UDuckRelicData* Relic, int32 NewStackCount)
{
	if (!Relic) return;

	if (ADuckHUD* DuckHUD = Cast<ADuckHUD>(GetHUD()))
	{
		DuckHUD->EnqueueRelicReveal(Relic, NewStackCount);
	}

	const bool bSacrifice = Relic->IsSacrifice();
	if (USoundBase* PickupSfx = LoadObject<USoundBase>(nullptr, bSacrifice
		? TEXT("/Game/Duck/Audio/SFX_SacrificeClaim.SFX_SacrificeClaim") : TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup")))
	{
		UDuckMusicSubsystem::PlayScaledSfx2D(this, PickupSfx, 0.85f, bSacrifice ? 1.f : GetLootRarityPitch(Relic->Rarity));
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
		UDuckMusicSubsystem::PlayScaledSfx2D(this, PickupSfx, 0.80f, GetLootRarityPitch(Item->Rarity));
	}
}

void ADuckPlayerController::ClientNotifyItemRefused_Implementation()
{
	if (USoundBase* Sfx = LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_JumpPop.SFX_JumpPop")))
	{
		UDuckMusicSubsystem::PlayScaledSfx2D(this, Sfx, 0.35f, 0.6f);
	}
}
