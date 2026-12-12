#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Items/DuckItemData.h"
#include "UI/DuckHUD.h"
#include "World/DuckInteractableInterface.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "InputModifiers.h"

ADuckPlayerController::ADuckPlayerController()
{
	bShowMouseCursor = false;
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
		SetInputMode(FInputModeGameOnly());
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
		EIC->BindAction(IA_Slot1, ETriggerEvent::Started, this, &ADuckPlayerController::HandleSlot1);
		EIC->BindAction(IA_Slot2, ETriggerEvent::Started, this, &ADuckPlayerController::HandleSlot2);
		EIC->BindAction(IA_DebugBoss, ETriggerEvent::Started, this, &ADuckPlayerController::HandleDebugBoss);
		EIC->BindAction(IA_DebugRestart, ETriggerEvent::Started, this, &ADuckPlayerController::HandleDebugRestart);
		EIC->BindAction(IA_DebugLoot, ETriggerEvent::Started, this, &ADuckPlayerController::HandleDebugLoot);
	}
}

void ADuckPlayerController::HandleMove(const FInputActionValue& Value)
{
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
	// The mouse drives the cursor while Tab is held
	if (bShowInventoryOverlay) return;

	const FVector2D Axis = Value.Get<FVector2D>();
	AddYawInput(Axis.X * 0.65f);
	AddPitchInput(Axis.Y * 0.65f);
}

void ADuckPlayerController::HandleJump()
{
	if (ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(GetPawn()))
	{
		Char->DoDuckJump();
	}
}

void ADuckPlayerController::HandleAbilityPressed(FGameplayTag InputTag)
{
	// Mouse buttons belong to the cursor while Tab is held; movement skills still work
	if (bShowInventoryOverlay && (InputTag == DuckTags::Ability_Primary || InputTag == DuckTags::Ability_Secondary)) return;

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
	ServerInteract();
}

void ADuckPlayerController::HandleActiveItem()
{
	ServerUseActiveItem();
}

void ADuckPlayerController::HandleInventoryPressed()
{
	SetInventoryOverlay(true);
}

void ADuckPlayerController::HandleInventoryReleased()
{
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

void ADuckPlayerController::HandleSlot1()
{
	if (bShowClassSelectOverlay)
	{
		ServerSelectClassByIndex(0);
		bShowClassSelectOverlay = false;
	}
}

void ADuckPlayerController::HandleSlot2()
{
	if (bShowClassSelectOverlay)
	{
		ServerSelectClassByIndex(1);
		bShowClassSelectOverlay = false;
	}
}

void ADuckPlayerController::HandleDebugBoss()
{
	ServerWarpToBossDebug();
}

void ADuckPlayerController::HandleDebugRestart()
{
	ServerRestartRun();
}

void ADuckPlayerController::HandleDebugLoot()
{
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
