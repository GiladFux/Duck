#include "Core/DuckPlayerController.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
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
	ResetSandboxCombat();
	ToggleSandboxPanel();
}

void ADuckPlayerController::ToggleSandboxPanel()
{
	if (!IsSandbox() || ActiveMenuScreen != EDuckMenuScreen::None) return;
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
