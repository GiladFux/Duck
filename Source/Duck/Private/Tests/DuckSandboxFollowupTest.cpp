#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "InputKeyEventArgs.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "UI/DuckSandboxCatalog.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckSandboxFollowupTest, "Duck.Sandbox.Followup",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace DuckSandboxFollowupHelpers
{
	static UWorld* FindGameWorld()
	{
		if (GEngine && GEngine->GameViewport && GEngine->GameViewport->GetWorld())
		{
			return GEngine->GameViewport->GetWorld();
		}
		if (GEngine)
		{
			for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
			{
				if (Ctx.World() && (Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE))
				{
					return Ctx.World();
				}
			}
		}
		return nullptr;
	}

	static UDuckRelicData* FindRelicById(const UDuckContentRegistry* Registry, FName RelicId)
	{
		if (!Registry) return nullptr;
		for (UDuckRelicData* Relic : Registry->GetAllRelics())
		{
			if (Relic && Relic->RelicId == RelicId)
			{
				return Relic;
			}
		}
		return nullptr;
	}

	static UDuckItemData* FindItemById(const UDuckContentRegistry* Registry, FName ItemId)
	{
		if (!Registry) return nullptr;
		for (UDuckItemData* Item : Registry->GetAllItems())
		{
			if (Item && Item->ItemId == ItemId)
			{
				return Item;
			}
		}
		return nullptr;
	}

	static int32 IndexOfRelic(const TArray<DuckSandbox::FChoice>& Choices, FName RelicId)
	{
		for (int32 I = 0; I < Choices.Num(); ++I)
		{
			if (Choices[I].Relic && Choices[I].Relic->RelicId == RelicId)
			{
				return I;
			}
		}
		return INDEX_NONE;
	}

	static void TapKey(ADuckPlayerController* PC, const FKey& Key)
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
	}
}

bool FDuckSandboxFollowupTest::RunTest(const FString& Parameters)
{
	using namespace DuckSandbox;
	using namespace DuckSandboxFollowupHelpers;

	UWorld* World = FindGameWorld();
	if (!World || World->GetNetMode() != NM_Standalone)
	{
		AddError(TEXT("Run Duck.Sandbox.Followup in a standalone or PIE game world on /Game/Duck/Maps/L_DuckArena."));
		return false;
	}

	ADuckGameMode* Mode = World->GetAuthGameMode<ADuckGameMode>();
	ADuckGameState* State = World->GetGameState<ADuckGameState>();
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(World);
	if (!TestNotNull(TEXT("Game mode"), Mode) ||
		!TestNotNull(TEXT("Game state"), State) ||
		!TestNotNull(TEXT("Content registry"), Registry))
	{
		return false;
	}

	const FString OutputDir = Parameters.IsEmpty()
		? FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA/sandbox-followup"))
		: Parameters;
	IFileManager::Get().MakeDirectory(*OutputDir, true);

	TWeakObjectPtr<ADuckGameState> WeakState(State);

	auto QueueCapture = [this, OutputDir](const FString& FileName, float DelaySeconds)
	{
		const FString ShotPath = OutputDir / FileName;
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([ShotPath]()
		{
			IFileManager::Get().Delete(*ShotPath, false, true);
			FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
		}, DelaySeconds));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([ShotPath]()
		{
			return IFileManager::Get().FileSize(*ShotPath) > 0;
		}, [this, ShotPath]()
		{
			AddError(TEXT("Missing sandbox followup screenshot: ") + ShotPath);
			return true;
		}, 10.f));
	};

	// =========================================================================
	// 1. Enter Sandbox on L_DuckArena & Capture Default Layout
	// =========================================================================
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		if (!TestNotNull(TEXT("PlayerController"), PC)) return;

		PC->ServerReturnToMainMenu();
		PC->OpenCharacterSelect();
		PC->EmbarkSandbox();

		TestTrue(TEXT("Entered Sandbox with panel open and paused"),
			PC->IsSandbox() && PC->bSandboxPanelOpen && PC->IsSoloPaused());
		TestFalse(TEXT("Search input starts unfocused"), PC->bSandboxSearching);
	}, 0.2f));
	QueueCapture(TEXT("sandbox-default.png"), 0.35f);

	// =========================================================================
	// 2. Search Input Focus: '/', typing B/R/I/A/R, Enter, Ctrl+F, typing P
	// =========================================================================
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		if (!TestNotNull(TEXT("PlayerController for slash search"), PC)) return true;

		TapKey(PC, EKeys::Slash);
		TestTrue(TEXT("Slash focuses search box"), PC->bSandboxSearching);

		TapKey(PC, EKeys::B);
		TapKey(PC, EKeys::R);
		TapKey(PC, EKeys::I);
		TapKey(PC, EKeys::A);
		TapKey(PC, EKeys::R);

		TestEqual(TEXT("Typed 'briar' into Relics search"), PC->SandboxFilters[0].Query, FString(TEXT("briar")));
		TestTrue(TEXT("Typing B did not close Sandbox immediately"), PC->bSandboxPanelOpen);
		return true;
	}));

	// Let PlayerController tick a frame to confirm 'B' was consumed before HandleMenuKeyboardNavigation.
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		if (!TestNotNull(TEXT("PlayerController after B tick"), PC)) return;

		TestTrue(TEXT("Sandbox remains open after typing B while focused"), PC->bSandboxPanelOpen);
		TestTrue(TEXT("Search remains focused before Enter"), PC->bSandboxSearching);

		TapKey(PC, EKeys::Enter);
		TestFalse(TEXT("Enter ends search editing"), PC->bSandboxSearching);

		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftControl, IE_Pressed, 1.f));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Pressed, 1.f));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F, IE_Released, 0.f));
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftControl, IE_Released, 0.f));
		TestTrue(TEXT("Ctrl+F focuses search box"), PC->bSandboxSearching);

		TapKey(PC, EKeys::P);
		TestEqual(TEXT("Typing P appends to query"), PC->SandboxFilters[0].Query, FString(TEXT("briarp")));
		TestTrue(TEXT("Typing P does not open Pause immediately"), PC->ActiveMenuScreen == EDuckMenuScreen::None);
	}, 0.1f));

	// Let PlayerController tick a frame to confirm 'P' did not open Pause or close Sandbox.
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
		const auto* Reg = Game ? UDuckContentRegistry::Get(Game) : nullptr;
		const auto* Relics = PS ? PS->GetRelicComponent() : nullptr;
		const auto* Inv = PS ? PS->GetInventoryComponent() : nullptr;
		if (!TestNotNull(TEXT("PC"), PC) || !TestNotNull(TEXT("Reg"), Reg) ||
			!TestNotNull(TEXT("Relics"), Relics) || !TestNotNull(TEXT("Inv"), Inv))
		{
			return;
		}

		TestTrue(TEXT("Typing P did not open Pause menu"), PC->ActiveMenuScreen == EDuckMenuScreen::None);
		TestTrue(TEXT("Typing P kept Sandbox panel open"), PC->bSandboxPanelOpen);

		// =====================================================================
		// 3. Search Relevance Ranking & False-Positive Rules
		// =====================================================================
		auto QueryRelics = [&](const TCHAR* Q, ESort SortOrder = ESort::Name)
		{
			FFilter F;
			F.Query = Q;
			F.Sort = SortOrder;
			return BuildChoices(*Reg, Relics, 0, F, Inv);
		};

		// "briar" -> #1 Briar Mirror
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("briar"));
			TestEqual(TEXT("'briar' returns 1 match"), Res.Num(), 1);
			if (Res.Num() >= 1)
			{
				TestEqual(TEXT("'briar' #1 is Briar Mirror"), Res[0].Relic->RelicId, FName(TEXT("BriarMirror")));
			}
		}

		// "prism" -> #1 Aether Prism (+ Soul Chalice) regardless of Name / Rarity / Synergy sort
		for (const ESort Order : { ESort::Name, ESort::Rarity, ESort::Synergy })
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("prism"), Order);
			TestTrue(TEXT("'prism' returns at least 2 matches"), Res.Num() >= 2);
			if (Res.Num() >= 1)
			{
				TestEqual(TEXT("'prism' #1 is Aether Prism regardless of sort"), Res[0].Relic->RelicId, FName(TEXT("AetherPrism")));
			}
			TestTrue(TEXT("'prism' includes Soul Chalice"), IndexOfRelic(Res, TEXT("SoulChalice")) != INDEX_NONE);
		}

		// "thermal shatter" -> all 6 Fire/Frost relics (2 Fire + 4 Frost)
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("thermal shatter"));
			TestEqual(TEXT("'thermal shatter' matches all 6 Fire/Frost relics"), Res.Num(), 6);
			const uint32 FireOrFrost = Bit(ETag::Fire) | Bit(ETag::Frost);
			for (const FChoice& C : Res)
			{
				TestTrue(TEXT("'thermal shatter' match is Fire or Frost"), (C.Tags & FireOrFrost) != 0);
			}
		}

		// "overload" -> all 4 Fire/Lightning relics (2 Fire + 2 Lightning)
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("overload"));
			TestEqual(TEXT("'overload' matches all 4 Fire/Lightning relics"), Res.Num(), 4);
			const uint32 FireOrLightning = Bit(ETag::Fire) | Bit(ETag::Lightning);
			for (const FChoice& C : Res)
			{
				TestTrue(TEXT("'overload' match is Fire or Lightning"), (C.Tags & FireOrLightning) != 0);
			}
		}

		// "fire" -> Sunfire Lantern #1, Fire-tagged Ember Core #2, ahead of description-only mentions, no "fires" verb false-positives
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("fire"));
			TestTrue(TEXT("'fire' returns at least 2 Fire relics"), Res.Num() >= 2);
			if (Res.Num() >= 2)
			{
				TestEqual(TEXT("'fire' #1 is Sunfire Lantern"), Res[0].Relic->RelicId, FName(TEXT("SunfireLantern")));
				TestEqual(TEXT("'fire' #2 is Ember Core"), Res[1].Relic->RelicId, FName(TEXT("EmberCore")));
				TestTrue(TEXT("'fire' #2 is a Fire-tagged relic"), (Res[1].Tags & Bit(ETag::Fire)) != 0);
			}
			const int32 GlacialIdx = IndexOfRelic(Res, TEXT("GlacialHeart"));
			if (GlacialIdx != INDEX_NONE)
			{
				TestTrue(TEXT("'fire' ranks Glacial Heart behind both Fire relics"), GlacialIdx >= 2);
			}
			TestEqual(TEXT("'fire' does not match Crimson Fang (no longer Fire)"), IndexOfRelic(Res, TEXT("CrimsonFang")), INDEX_NONE);
			TestEqual(TEXT("'fire' does not match Hourglass Pearl ('fires')"), IndexOfRelic(Res, TEXT("HourglassPearl")), INDEX_NONE);
			TestEqual(TEXT("'fire' does not match Lucky Abacus ('fires')"), IndexOfRelic(Res, TEXT("LuckyAbacus")), INDEX_NONE);
			TestEqual(TEXT("'fire' does not match Swift Spool ('fires')"), IndexOfRelic(Res, TEXT("SwiftSpool")), INDEX_NONE);
		}

		// "lightning" -> Volt Coil & Lucky Abacus strictly ahead of Glacial Heart
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("lightning"));
			const int32 VoltIdx = IndexOfRelic(Res, TEXT("VoltCoil"));
			const int32 AbacusIdx = IndexOfRelic(Res, TEXT("LuckyAbacus"));
			const int32 GlacialIdx = IndexOfRelic(Res, TEXT("GlacialHeart"));
			TestTrue(TEXT("'lightning' matches Volt Coil in top 2"), VoltIdx != INDEX_NONE && VoltIdx < 2);
			TestTrue(TEXT("'lightning' matches Lucky Abacus in top 2"), AbacusIdx != INDEX_NONE && AbacusIdx < 2);
			if (GlacialIdx != INDEX_NONE)
			{
				TestTrue(TEXT("'lightning' ranks Volt Coil and Lucky Abacus ahead of Glacial Heart"),
					VoltIdx < GlacialIdx && AbacusIdx < GlacialIdx);
			}
		}

		// "shard" -> Shard Urchin #1, Briar Mirror, Glass Crown (3 total; Phantom Feather no longer splits)
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("shard"));
			TestEqual(TEXT("'shard' returns 3 matches"), Res.Num(), 3);
			if (Res.Num() >= 1)
			{
				TestEqual(TEXT("'shard' #1 is Shard Urchin"), Res[0].Relic->RelicId, FName(TEXT("ShardUrchin")));
			}
			TestEqual(TEXT("'shard' does not match pure-passive Phantom Feather"), IndexOfRelic(Res, TEXT("PhantomFeather")), INDEX_NONE);
		}

		// "ice" -> 4 Frost relics (Glacial Heart, Riptide Comb, Hourglass Pearl, Soul Chalice), NOT non-Frost relics
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("ice"));
			TestEqual(TEXT("'ice' matches all 4 Frost relics"), Res.Num(), 4);
			for (const FChoice& C : Res)
			{
				TestTrue(TEXT("'ice' match has Frost tag"), (C.Tags & Bit(ETag::Frost)) != 0);
			}
			TestTrue(TEXT("'ice' matches Frost-tagged Soul Chalice"), IndexOfRelic(Res, TEXT("SoulChalice")) != INDEX_NONE);
			TestEqual(TEXT("'ice' does not match non-Frost Bastion Sigil"), IndexOfRelic(Res, TEXT("BastionSigil")), INDEX_NONE);
			TestEqual(TEXT("'ice' does not match non-Frost Aether Prism"), IndexOfRelic(Res, TEXT("AetherPrism")), INDEX_NONE);
		}

		// "common" -> ONLY Common relics, NOT Uncommon
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("common"));
			TestEqual(TEXT("'common' matches all 10 Common relics"), Res.Num(), 10);
			for (const FChoice& C : Res)
			{
				TestEqual(TEXT("'common' match has Common rarity"), C.Rarity, EDuckRarity::Common);
			}
		}

		// 4-char description stem ("crit" -> "crits")
		{
			const TArray<FChoice> Res = QueryRelics(TEXT("crit"));
			TestTrue(TEXT("'crit' stem matches Tempest Quiver ('Crits')"), IndexOfRelic(Res, TEXT("TempestQuiver")) != INDEX_NONE);
			TestTrue(TEXT("'crit' stem matches Hourglass Pearl ('crits')"), IndexOfRelic(Res, TEXT("HourglassPearl")) != INDEX_NONE);
			TestTrue(TEXT("'crit' stem matches Anchor Bell ('Crits')"), IndexOfRelic(Res, TEXT("AnchorBell")) != INDEX_NONE);
		}

		// Gear search "weapons" -> all 5 weapons on the Gear tab
		{
			FFilter WeaponFilter;
			WeaponFilter.Query = TEXT("weapons");
			const TArray<FChoice> GearRes = BuildChoices(*Reg, Relics, 1, WeaponFilter, Inv);
			TestEqual(TEXT("Gear search 'weapons' returns all 5 weapons"), GearRes.Num(), 5);
			for (const FChoice& C : GearRes)
			{
				TestTrue(TEXT("Gear search 'weapons' match is a Weapon"),
					C.Item && C.Item->Category == EDuckItemCategory::Weapon);
			}
		}

		// Set live UI to "fire" search for screenshot capture
		TapKey(PC, EKeys::Enter);
		PC->SandboxFilters[0] = {};
		PC->SandboxFilters[0].Query = TEXT("fire");
	}, 0.1f));
	QueueCapture(TEXT("sandbox-search-fire.png"), 0.35f);

	// =========================================================================
	// 4. Separate Per-Tab Queries + Enter Ends Editing + B Resumes Gameplay
	// =========================================================================
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
		const auto* Reg = Game ? UDuckContentRegistry::Get(Game) : nullptr;
		if (!PC || !PS || !Reg) return true;

		PC->SandboxTab = 1;
		PC->SandboxFilters[1].Query = TEXT("bell");
		const TArray<FChoice> GearRes = BuildChoices(*Reg, PS->GetRelicComponent(), 1, PC->SandboxFilters[1], PS->GetInventoryComponent());
		TestEqual(TEXT("Gear search 'bell' returns 1 match"), GearRes.Num(), 1);
		if (GearRes.Num() >= 1 && GearRes[0].Item)
		{
			TestEqual(TEXT("Gear search 'bell' matches StormcallerBell"), GearRes[0].Item->ItemId, FName(TEXT("StormcallerBell")));
		}

		PC->SandboxTab = 0;
		TestEqual(TEXT("Relics tab kept separate query 'fire'"), PC->SandboxFilters[0].Query, FString(TEXT("fire")));
		TestEqual(TEXT("Gear tab kept separate query 'bell'"), PC->SandboxFilters[1].Query, FString(TEXT("bell")));

		// Focus search, press Enter to exit editing, then press B to resume gameplay.
		TapKey(PC, EKeys::Slash);
		TestTrue(TEXT("Slash re-focuses search"), PC->bSandboxSearching);
		TapKey(PC, EKeys::Enter);
		TestFalse(TEXT("Enter ends editing before B resume"), PC->bSandboxSearching);

		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::B, IE_Pressed, 1.f));
		return true;
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		if (!PC) return;

		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::B, IE_Released, 0.f));
		TestFalse(TEXT("B closes Sandbox panel after Enter"), PC->bSandboxPanelOpen);
		TestFalse(TEXT("B resumes solo pause"), PC->IsSoloPaused());

		// Reopen Sandbox via B for filter & gear tests.
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::B, IE_Pressed, 1.f));
	}, 0.15f));

	// =========================================================================
	// 5. Filter Any/All, No-Results State, Owned + Longest Desc, Sorts, Clear
	// =========================================================================
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
		const auto* Reg = Game ? UDuckContentRegistry::Get(Game) : nullptr;
		if (!PC || !PS || !Reg) return;

		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::B, IE_Released, 0.f));
		TestTrue(TEXT("B reopens Sandbox panel"), PC->bSandboxPanelOpen && PC->IsSoloPaused());

		// Verify closing clears bSandboxSearching cleanly.
		PC->bSandboxSearching = true;
		PC->CloseMenusToGameplay();
		TestFalse(TEXT("CloseMenusToGameplay clears bSandboxSearching"), PC->bSandboxSearching);
		PC->ToggleSandboxPanel();
		TestTrue(TEXT("Reopened Sandbox for filter tests"), PC->bSandboxPanelOpen && !PC->bSandboxSearching);

		const auto* Relics = PS->GetRelicComponent();
		const auto* Inv = PS->GetInventoryComponent();
		PC->ClearSandboxRelics();
		PC->SandboxTab = 0;

		// Fire | Frost with Any -> 6 matches (2 Fire + 4 Frost)
		auto& Filter = PC->SandboxFilters[0];
		Filter = {};
		Filter.Tags = Bit(ETag::Fire) | Bit(ETag::Frost);
		Filter.bMatchAll = false;
		{
			const TArray<FChoice> AnyRes = BuildChoices(*Reg, Relics, 0, Filter, Inv);
			TestEqual(TEXT("Fire | Frost with Any returns 6 relics"), AnyRes.Num(), 6);
			for (const FChoice& C : AnyRes)
			{
				TestTrue(TEXT("Any match has Fire or Frost"), (C.Tags & Filter.Tags) != 0);
			}
		}

		// Fire | Frost with All -> 0 matches
		Filter.bMatchAll = true;
		{
			const TArray<FChoice> AllRes = BuildChoices(*Reg, Relics, 0, Filter, Inv);
			TestEqual(TEXT("Fire | Frost with All returns 0 relics"), AllRes.Num(), 0);
		}
	}, 0.15f));
	QueueCapture(TEXT("sandbox-no-results.png"), 0.35f);

	// Owned filter with LotusWard (longest 180-char description)
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
		const auto* Reg = Game ? UDuckContentRegistry::Get(Game) : nullptr;
		if (!PC || !PS || !Reg) return true;

		const auto* Relics = PS->GetRelicComponent();
		const auto* Inv = PS->GetInventoryComponent();
		auto& Filter = PC->SandboxFilters[0];
		Filter = {};
		Filter.Tags = Bit(ETag::Owned);

		TestEqual(TEXT("Owned filter returns 0 before adding relics"),
			BuildChoices(*Reg, Relics, 0, Filter, Inv).Num(), 0);

		UDuckRelicData* LotusWard = FindRelicById(Reg, TEXT("LotusWard"));
		if (TestNotNull(TEXT("LotusWard relic asset"), LotusWard))
		{
			PC->AdjustSandboxRelic(LotusWard, 1);
			const TArray<FChoice> OwnedRes = BuildChoices(*Reg, Relics, 0, Filter, Inv);
			TestEqual(TEXT("Owned filter returns 1 after adding LotusWard"), OwnedRes.Num(), 1);
			if (OwnedRes.Num() >= 1)
			{
				TestEqual(TEXT("Owned filter shows LotusWard"), OwnedRes[0].Relic->RelicId, FName(TEXT("LotusWard")));
			}
		}
		return true;
	}));
	QueueCapture(TEXT("sandbox-longest-owned.png"), 0.35f);

	// Remove LotusWard, verify sorts & clear filters, then test Gear tab equip
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
		auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
		const auto* Reg = Game ? UDuckContentRegistry::Get(Game) : nullptr;
		if (!PC || !PS || !Reg) return true;

		const auto* Relics = PS->GetRelicComponent();
		const auto* Inv = PS->GetInventoryComponent();
		auto& Filter = PC->SandboxFilters[0];

		if (UDuckRelicData* LotusWard = FindRelicById(Reg, TEXT("LotusWard")))
		{
			PC->AdjustSandboxRelic(LotusWard, -1);
			TestEqual(TEXT("LotusWard disappears from Owned filter at 0 stacks"),
				BuildChoices(*Reg, Relics, 0, Filter, Inv).Num(), 0);
		}

		// Clear filters -> restores all 31 relics
		Filter = {};
		const int32 TotalRelics = Reg->GetAllRelics().Num();
		TestEqual(TEXT("Registry contains 31 relics"), TotalRelics, 31);

		// ESort::Name (A-Z)
		Filter.Sort = ESort::Name;
		{
			const TArray<FChoice> Sorted = BuildChoices(*Reg, Relics, 0, Filter, Inv);
			TestEqual(TEXT("Clear filters restores all 31 relics"), Sorted.Num(), 31);
			for (int32 I = 0; I + 1 < Sorted.Num(); ++I)
			{
				TestTrue(TEXT("ESort::Name ordered A-Z"),
					Sorted[I].Name.Compare(Sorted[I + 1].Name, ESearchCase::IgnoreCase) <= 0);
			}
		}

		// ESort::Rarity (both Legendary relics first, descending rarity)
		Filter.Sort = ESort::Rarity;
		{
			const TArray<FChoice> Sorted = BuildChoices(*Reg, Relics, 0, Filter, Inv);
			TestEqual(TEXT("ESort::Rarity keeps all 31 relics"), Sorted.Num(), 31);
			if (Sorted.Num() >= 3)
			{
				TestEqual(TEXT("ESort::Rarity #1 is Legendary"), Sorted[0].Rarity, EDuckRarity::Legendary);
				TestEqual(TEXT("ESort::Rarity #2 is Legendary"), Sorted[1].Rarity, EDuckRarity::Legendary);
				TestEqual(TEXT("ESort::Rarity #1 is Aether Prism"), Sorted[0].Relic->RelicId, FName(TEXT("AetherPrism")));
				TestEqual(TEXT("ESort::Rarity #2 is Soul Chalice"), Sorted[1].Relic->RelicId, FName(TEXT("SoulChalice")));
				TestEqual(TEXT("ESort::Rarity #3 is Epic"), Sorted[2].Rarity, EDuckRarity::Epic);
			}
			for (int32 I = 0; I + 1 < Sorted.Num(); ++I)
			{
				TestTrue(TEXT("ESort::Rarity non-increasing"), Sorted[I].Rarity >= Sorted[I + 1].Rarity);
				if (Sorted[I].Rarity == Sorted[I + 1].Rarity)
				{
					TestTrue(TEXT("ESort::Rarity tie-breaks A-Z"),
						Sorted[I].Name.Compare(Sorted[I + 1].Name, ESearchCase::IgnoreCase) <= 0);
				}
			}
		}

		// ESort::Synergy (grouped by first synergy bit, 0-tag passives cleanly at bottom, tie-broken A-Z)
		Filter.Sort = ESort::Synergy;
		{
			const TArray<FChoice> Sorted = BuildChoices(*Reg, Relics, 0, Filter, Inv);
			TestEqual(TEXT("ESort::Synergy keeps all 31 relics"), Sorted.Num(), 31);
			int32 FirstUntaggedIdx = Sorted.Num();
			for (int32 I = 0; I < Sorted.Num(); ++I)
			{
				if ((Sorted[I].Tags & ~Bit(ETag::Owned)) == 0u)
				{
					FirstUntaggedIdx = I;
					break;
				}
			}
			for (int32 I = 0; I + 1 < Sorted.Num(); ++I)
			{
				const uint32 Left = FMath::CountTrailingZeros(Sorted[I].Tags & ~Bit(ETag::Owned));
				const uint32 Right = FMath::CountTrailingZeros(Sorted[I + 1].Tags & ~Bit(ETag::Owned));
				TestTrue(TEXT("ESort::Synergy non-decreasing primary tag"), Left <= Right);
				if (Left == Right)
				{
					TestTrue(TEXT("ESort::Synergy tie-breaks A-Z"),
						Sorted[I].Name.Compare(Sorted[I + 1].Name, ESearchCase::IgnoreCase) <= 0);
				}
			}
			const int32 BastionIdx = IndexOfRelic(Sorted, TEXT("BastionSigil"));
			const int32 HawksIdx = IndexOfRelic(Sorted, TEXT("HawksEye"));
			TestTrue(TEXT("0-tag Bastion Sigil sorts to the bottom under ESort::Synergy"),
				BastionIdx != INDEX_NONE && BastionIdx >= FirstUntaggedIdx && (Sorted[BastionIdx].Tags & ~Bit(ETag::Owned)) == 0u);
			TestTrue(TEXT("0-tag Hawk's Eye sorts to the bottom under ESort::Synergy"),
				HawksIdx != INDEX_NONE && HawksIdx >= FirstUntaggedIdx && (Sorted[HawksIdx].Tags & ~Bit(ETag::Owned)) == 0u);
		}

		// 0-tag Common passives still appear under ETag::Owned when added
		{
			UDuckRelicData* Bastion = FindRelicById(Reg, TEXT("BastionSigil"));
			UDuckRelicData* Hawks = FindRelicById(Reg, TEXT("HawksEye"));
			if (TestNotNull(TEXT("BastionSigil asset"), Bastion) && TestNotNull(TEXT("HawksEye asset"), Hawks))
			{
				PC->AdjustSandboxRelic(Bastion, 1);
				PC->AdjustSandboxRelic(Hawks, 1);
				FFilter OwnedFilter;
				OwnedFilter.Tags = Bit(ETag::Owned);
				const TArray<FChoice> OwnedPassives = BuildChoices(*Reg, Relics, 0, OwnedFilter, Inv);
				TestEqual(TEXT("Owned filter returns both 0-tag Common passives"), OwnedPassives.Num(), 2);
				TestTrue(TEXT("Owned filter includes Bastion Sigil"), IndexOfRelic(OwnedPassives, TEXT("BastionSigil")) != INDEX_NONE);
				TestTrue(TEXT("Owned filter includes Hawk's Eye"), IndexOfRelic(OwnedPassives, TEXT("HawksEye")) != INDEX_NONE);
				PC->ClearSandboxRelics();
			}
		}

		// Switch to Gear tab, clear query, equip VoidfangEdge & StormcallerBell
		PC->SandboxTab = 1;
		PC->SandboxFilters[1] = {};
		UDuckItemData* Weapon = FindItemById(Reg, TEXT("VoidfangEdge"));
		UDuckItemData* Active = FindItemById(Reg, TEXT("StormcallerBell"));
		if (TestNotNull(TEXT("VoidfangEdge asset"), Weapon))
		{
			PC->EquipSandboxItem(Weapon);
		}
		if (TestNotNull(TEXT("StormcallerBell asset"), Active))
		{
			PC->EquipSandboxItem(Active);
		}
		TestTrue(TEXT("EquippedWeapon updated to VoidfangEdge"),
			Inv->EquippedWeapon && Inv->EquippedWeapon->ItemId == TEXT("VoidfangEdge"));
		TestTrue(TEXT("ActiveItem updated to StormcallerBell"),
			Inv->ActiveItem && Inv->ActiveItem->ItemId == TEXT("StormcallerBell"));

		const TArray<FChoice> GearChoices = BuildChoices(*Reg, Relics, 1, PC->SandboxFilters[1], Inv);
		int32 OwnedGearCount = 0;
		for (const FChoice& C : GearChoices)
		{
			if ((C.Tags & Bit(ETag::Owned)) != 0)
			{
				++OwnedGearCount;
			}
		}
		TestEqual(TEXT("Gear choices mark both equipped items as Owned"), OwnedGearCount, 2);
		return true;
	}));
	QueueCapture(TEXT("sandbox-gear.png"), 0.35f);

	// Clean up Sandbox state
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (auto* PC = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr)
		{
			PC->ClearSandboxRelics();
			if (PC->bSandboxPanelOpen)
			{
				PC->ToggleSandboxPanel();
			}
		}
		return true;
	}));

	return true;
}

#endif
