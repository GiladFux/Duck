#include "Core/DuckPlayerController.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckMiniboss.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckLootPickup.h"
#include "EngineUtils.h"
#include "InputKeyEventArgs.h"
#include "Framework/Application/SlateApplication.h"

bool ADuckPlayerController::WantsDetails() const
{
	return bSandboxLeftAltDown || bSandboxRightAltDown || IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt)
		|| (FSlateApplication::IsInitialized() && FSlateApplication::Get().IsActive() && FSlateApplication::Get().GetModifierKeys().IsAltDown());
}

bool ADuckPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (HandleTextFieldKey(Params)) return true;
	const FKey& Key = Params.Key;
	if (Params.Event == IE_Pressed || Params.Event == IE_Repeat)
	{
		if (Key == EKeys::LeftControl) bSandboxLeftCtrlDown = true;
		else if (Key == EKeys::RightControl) bSandboxRightCtrlDown = true;
		else if (Key == EKeys::LeftAlt) bSandboxLeftAltDown = true;
		else if (Key == EKeys::RightAlt) bSandboxRightAltDown = true;
	}
	else if (Params.Event == IE_Released)
	{
		if (Key == EKeys::LeftControl) bSandboxLeftCtrlDown = false;
		else if (Key == EKeys::RightControl) bSandboxRightCtrlDown = false;
		else if (Key == EKeys::LeftAlt) bSandboxLeftAltDown = false;
		else if (Key == EKeys::RightAlt) bSandboxRightAltDown = false;
	}

	// Capture typed letters before menu shortcuts (B, P) or ability bindings can fire.
	if (bSandboxPanelOpen && SandboxTab < UE_ARRAY_COUNT(SandboxFilters) && ActiveMenuScreen == EDuckMenuScreen::None &&
		(Params.Event == IE_Pressed || Params.Event == IE_Repeat))
	{
		const bool bCtrl = bSandboxLeftCtrlDown || bSandboxRightCtrlDown
			|| IsInputKeyDown(EKeys::LeftControl) || IsInputKeyDown(EKeys::RightControl);
		const bool bAlt = bSandboxLeftAltDown || bSandboxRightAltDown
			|| IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt);
		if (Key == EKeys::Slash || (bCtrl && !bAlt && Key == EKeys::F))
		{
			bSandboxSearching = true;
			return true;
		}
		if (bSandboxSearching && !Key.IsMouseButton() && !Key.IsGamepadKey() && !Key.IsModifierKey())
		{
			FString& Text = SandboxFilters[SandboxTab].Query;
			if (Key == EKeys::Escape || Key == EKeys::Enter || Key == EKeys::Tab)
				bSandboxSearching = false;
			else if (Key == EKeys::Delete || (bCtrl && Key == EKeys::BackSpace))
				Text.Reset();
			else if (Key == EKeys::BackSpace)
				Text.LeftChopInline(1, EAllowShrinking::No);
			else if (!bCtrl && !bAlt && Text.Len() < 48)
			{
				const FString Name = Key.GetFName().ToString();
				if (Name.Len() == 1 && FChar::IsAlpha(Name[0])) Text += Name.ToLower();
				else if (Key == EKeys::SpaceBar || Key == EKeys::Hyphen) Text += TEXT(" ");
				else if (Key == EKeys::Apostrophe) Text += TEXT("'");
				else
				{
					const FString Digit = Key.GetDisplayName(false).ToString();
					if (Digit.Len() == 1 && FChar::IsDigit(Digit[0])) Text += Digit;
				}
			}
			return true;
		}
	}
	return Super::InputKey(Params);
}

bool ADuckPlayerController::IsSandbox() const
{
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ADuckGameMode>() : nullptr;
	return Mode && Mode->IsSandbox() && IsLocalController() && GetNetMode() == NM_Standalone;
}

void ADuckPlayerController::EmbarkSandbox()
{
	auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	if (!Mode || !IsLocalController() || ActiveMenuScreen != EDuckMenuScreen::CharacterSelect ||
		!Mode->StartSandbox(SelectedMenuClassIndex)) return;

	bSandboxImmortal = true;
	SandboxTab = 0;
	for (auto& Filter : SandboxFilters) Filter = {};
	ResetSandboxCombat();
	ToggleSandboxPanel();
}

void ADuckPlayerController::ToggleSandboxPanel()
{
	if (!IsSandbox() || ActiveMenuScreen != EDuckMenuScreen::None) return;
	bSandboxSearching = false;
	bSandboxLeftCtrlDown = false;
	bSandboxRightCtrlDown = false;
	bSandboxLeftAltDown = false;
	bSandboxRightAltDown = false;
	SandboxFeedback.Reset();
	if (bSandboxPanelOpen)
	{
		CloseMenusToGameplay();
		return;
	}

	HandleAbilityReleased(DuckTags::Ability_Secondary);
	ApplyMenuInputMode(true);
	bSandboxPanelOpen = true;
	bSoloPauseActive = SetPause(true);
}

void ADuckPlayerController::AdjustSandboxRelic(UDuckRelicData* Relic, int32 Delta)
{
	if (!IsSandbox() || !bSandboxPanelOpen || !Relic) return;
	auto* PS = GetPlayerState<ADuckPlayerState>();
	const auto* Registry = UDuckContentRegistry::Get(GetWorld());
	if (!PS || !Registry || !Registry->GetAllRelics().Contains(Relic)) return;
	auto* Relics = PS->GetRelicComponent();
	SandboxFeedback.Reset();
	if (Delta < 0) Relics->RemoveOneRelic(Relic);
	else if (Delta > 0) Relics->AddRelic(Relic);
}

void ADuckPlayerController::ClearSandboxRelics()
{
	if (!IsSandbox() || !bSandboxPanelOpen) return;
	if (auto* PS = GetPlayerState<ADuckPlayerState>())
	{
		PS->GetRelicComponent()->ClearRelics();
		SandboxFeedback = TEXT("Relics cleared. Gear kept.");
	}
}

void ADuckPlayerController::EquipSandboxItem(UDuckItemData* Item)
{
	if (!IsSandbox() || !bSandboxPanelOpen || !Item) return;
	auto* PS = GetPlayerState<ADuckPlayerState>();
	const auto* Registry = UDuckContentRegistry::Get(GetWorld());
	if (!PS || !Registry || !Registry->GetAllItems().Contains(Item)) return;
	auto* Inventory = PS->GetInventoryComponent();
	if (Item->Category == EDuckItemCategory::Weapon)
	{
		Inventory->EquipWeaponDirect(Item);
	}
	else if (Item->Category == EDuckItemCategory::Consumable)
	{
		Inventory->SetActiveItem(Item);
		Inventory->ResetActiveItemCooldown();
	}
	else return;
	SandboxFeedback = FString::Printf(TEXT("Equipped %s"), *Item->DisplayName.ToString());
}

void ADuckPlayerController::ResetSandboxCombat()
{
	if (!IsSandbox()) return;
	auto* Hero = Cast<ADuckPlayerCharacter>(GetPawn());
	auto* PS = GetPlayerState<ADuckPlayerState>();
	auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!PS || !Hero || !GS || !PS->GetSelectedClass()) return;

	Mode->EndSandboxBoss();
	Mode->ThreatDirector->ClearAllNonBossEnemies();
	Mode->ThreatDirector->SetDirectorPaused(false);
	for (TActorIterator<ADuckProjectile> It(GetWorld()); It; ++It) It->Destroy();
	for (TActorIterator<ADuckHazardZone> It(GetWorld()); It; ++It) It->Destroy();
	for (TActorIterator<ADuckLootPickup> It(GetWorld()); It; ++It) It->Destroy();
	if (Hero->IsDead() || PS->IsDowned())
	{
		const auto* Land = Mode->GetWorldBuilder();
		Hero->ReviveAtLocation(Land ? Land->StageSpawnCenter : Hero->GetActorLocation());
	}
	GS->StagePhase = EDuckStagePhase::Exploring;
	GS->BannerExpireServerTime = 0.f;
	auto* ASC = PS->GetDuckASC();
	ASC->CancelAllAbilities();
	// Timed effects include cooldowns, enemy slows and equipment buffs. Keep
	// infinite weapon and passive relic effects attached to their owners.
	for (const auto& Handle : ASC->GetActiveEffects(FGameplayEffectQuery()))
	{
		const auto* Effect = ASC->GetActiveGameplayEffect(Handle);
		if (Effect && Effect->Spec.GetDuration() > 0.f) ASC->RemoveActiveGameplayEffect(Handle);
	}
	PS->GetRelicComponent()->ResetProcState();
	PS->GetInventoryComponent()->ResetActiveItemCooldown();
	Hero->ResetSandboxMovement();
	ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), PS->GetDuckAttributeSet()->GetMaxHealth());
	ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), PS->GetSelectedClass()->BaseMaxShield * 0.5f);
	SandboxFeedback = TEXT("Combat reset. Your build is ready.");
}

void ADuckPlayerController::GoToSandboxStage(int32 Stage)
{
	if (!IsSandbox() || !bSandboxPanelOpen) return;
	ResetSandboxCombat();
	// Resume first: the new map settles while the game runs.
	ToggleSandboxPanel();
	GetWorld()->GetAuthGameMode<ADuckGameMode>()->GoToSandboxStage(Stage);
}

void ADuckPlayerController::FightSandboxBoss()
{
	if (!IsSandbox() || !bSandboxPanelOpen) return;
	ResetSandboxCombat();
	ToggleSandboxPanel();
	GetWorld()->GetAuthGameMode<ADuckGameMode>()->FightSandboxBoss();
}

void ADuckPlayerController::SpawnSandboxPack()
{
	if (!IsSandbox() || !bSandboxPanelOpen) return;
	auto* Hero = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Hero) return;
	if (Hero->IsDead()) ResetSandboxCombat();
	auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	if (Mode->ThreatDirector->SpawnAmbushPack(Hero->GetActorLocation(), 1.f, false).IsEmpty())
	{
		SandboxFeedback = TEXT("No room for a pack. Reset combat or move to open ground.");
		return;
	}
	ToggleSandboxPanel();
}

void ADuckPlayerController::SpawnSandboxMiniboss()
{
	if (!IsSandbox() || !bSandboxPanelOpen) return;
	auto* Hero = Cast<ADuckPlayerCharacter>(GetPawn());
	if (!Hero) return;
	if (Hero->IsDead()) ResetSandboxCombat();
	TArray<UDuckEnemyData*> Kinds = UDuckContentRegistry::Get(GetWorld())->GetAllEnemies().FilterByPredicate(
		[](const UDuckEnemyData* Data) { return Data && ADuckMiniboss::IsKind(Data->BehaviorType); });
	if (Kinds.IsEmpty()) return;
	if (!GetWorld()->GetAuthGameMode<ADuckGameMode>()->ThreatDirector->SpawnMiniboss(1.f, Kinds[NextSandboxMiniboss % Kinds.Num()]))
	{
		SandboxFeedback = TEXT("No room for a miniboss. Move to open ground.");
		return;
	}
	++NextSandboxMiniboss;
	ToggleSandboxPanel();
}
