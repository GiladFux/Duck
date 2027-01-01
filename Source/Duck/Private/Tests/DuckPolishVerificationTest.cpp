#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAttributeSet.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckWorldBuilder.h"
#include "UI/DuckHUD.h"
#include "UnrealClient.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckLootPickup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckPolishVerificationTest, "Duck.Polish.Verification",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace
{
	struct FDuckPolishState
	{
		int32 Step = 0;
		double WaitUntil = 0.0;
		FString CaptureDir;
		TWeakObjectPtr<ADuckCraftingStation> HighlandForge;
		int32 GoldBeforeRemoteDrop = 0;
		TArray<TWeakObjectPtr<ADuckPlayerState>> Teammates;
	};

	static UWorld* FindPolishGameWorld()
	{
		if (!GEngine) return nullptr;
		for (const FWorldContext& Ctx : GEngine->GetWorldContexts())
		{
			if (Ctx.World() && (Ctx.WorldType == EWorldType::Game || Ctx.WorldType == EWorldType::PIE))
			{
				return Ctx.World();
			}
		}
		return nullptr;
	}

	static void RequestUiShot(const FString& Path)
	{
		FScreenshotRequest::RequestScreenshot(Path, true, false);
	}
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDuckPolishStepCommand, FAutomationTestBase*, Test, TSharedRef<FDuckPolishState>, State);

bool FDuckPolishStepCommand::Update()
{
	UWorld* World = FindPolishGameWorld();
	if (!World)
	{
		return false;
	}

	ADuckGameMode* Mode = World->GetAuthGameMode<ADuckGameMode>();
	ADuckPlayerController* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!Mode || !PC || !PS)
	{
		return false;
	}

	const double Now = FPlatformTime::Seconds();
	if (Now < State->WaitUntil)
	{
		return false;
	}

	switch (State->Step)
	{
	case 0:
	{
		// Start a clean run on seed 32 with Aegis (class 0)
		Mode->StartSinglePlayerRun(0);
		State->WaitUntil = Now + 1.5;
		State->Step = 1;
		return false;
	}
	case 1:
	{
		// 1. Verify Forges (2 Highland + 1 Sanctum) & Gold-only weapon upgrade economy
		int32 UpgradeForges = 0;
		int32 RelicForges = 0;
		ADuckCraftingStation* BestHighlandForge = nullptr;
		for (TActorIterator<ADuckCraftingStation> It(World); It; ++It)
		{
			ADuckCraftingStation* Station = *It;
			if (!Station) continue;
			if (Station->StationAction == EDuckStationAction::UpgradeWeapon)
			{
				++UpgradeForges;
				if (!BestHighlandForge && Station->GetActorLocation().X < 40000.f)
				{
					BestHighlandForge = Station;
				}
			}
			else if (Station->StationAction == EDuckStationAction::ForgeRandomRelic)
			{
				++RelicForges;
			}
		}
		Test->TestTrue(TEXT("At least 2 UpgradeWeapon forges (Highlands + Sanctum)"), UpgradeForges >= 2);
		Test->TestTrue(TEXT("At least 1 ForgeRandomRelic Rift Anvil in Highlands"), RelicForges >= 1);
		State->HighlandForge = BestHighlandForge;

		UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
		UDuckAttributeSet* AS = PS->GetDuckAttributeSet();
		if (Test->TestNotNull(TEXT("Inventory"), Inv) && Test->TestNotNull(TEXT("AttributeSet"), AS))
		{
			Inv->AddGold(200);
			const int32 GoldBefore = Inv->Gold;
			const float PowerBefore = AS->GetAttackPower();
			const int32 LvlBefore = Inv->WeaponUpgradeLevel;

			Test->TestTrue(TEXT("CanAffordWeaponUpgrade returns true"), Inv->CanAffordWeaponUpgrade());
			Test->TestTrue(TEXT("UpgradeEquippedWeapon succeeds"), Inv->UpgradeEquippedWeapon());
			Test->TestEqual(TEXT("WeaponUpgradeLevel incremented"), Inv->WeaponUpgradeLevel, LvlBefore + 1);
			Test->TestTrue(TEXT("Gold deducted on weapon upgrade"), Inv->Gold < GoldBefore);
			Test->TestTrue(TEXT("AttackPower increased after upgrade"), AS->GetAttackPower() > PowerBefore);

			// Verify Gold auto-collects from 25 m away without pressing [E]
			State->GoldBeforeRemoteDrop = Inv->Gold;
			if (ADuckPlayerCharacter* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn()))
			{
				FActorSpawnParameters GoldParams;
				GoldParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				const FVector FarLoc = Hero->GetActorLocation() + Hero->GetActorForwardVector() * 2500.f + FVector(0.f, 0.f, 80.f);
				if (ADuckLootPickup* RemoteGold = World->SpawnActor<ADuckLootPickup>(FarLoc, FRotator::ZeroRotator, GoldParams))
				{
					RemoteGold->InitAsGold(37);
					Test->TestFalse(TEXT("Gold does not consume [E] interact focus"), RemoteGold->CanInteract_Implementation(Hero));
				}
			}
		}

		// Populate 8 varied relics so the redesigned Tab Inventory Vault is rich for visual review
		if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(World))
		{
			if (UDuckRelicComponent* Rel = PS->GetRelicComponent())
			{
				const TArray<UDuckRelicData*>& AllRelics = Reg->GetAllRelics();
				const int32 Count = FMath::Min(9, AllRelics.Num());
				for (int32 i = 0; i < Count; ++i)
				{
					if (AllRelics[i])
					{
						Rel->AddRelic(AllRelics[i], (i % 3) + 1);
					}
				}
			}
		}

		// Position hero next to the Highland Forge facing it for forge.png
		if (BestHighlandForge && PC->GetPawn())
		{
			const FVector ForgeLoc = BestHighlandForge->GetActorLocation();
			const FVector HeroLoc = ForgeLoc + BestHighlandForge->GetActorForwardVector() * 240.f + FVector(0.f, 0.f, 110.f);
			const FRotator LookRot = (ForgeLoc + FVector(0.f, 0.f, 70.f) - HeroLoc).Rotation();
			PC->GetPawn()->SetActorLocationAndRotation(HeroLoc, FRotator(0.f, LookRot.Yaw, 0.f));
			PC->SetControlRotation(FRotator(-10.f, LookRot.Yaw, 0.f));
		}

		State->WaitUntil = Now + 1.8;
		State->Step = 2;
		return false;
	}
	case 2:
	{
		if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
		{
			Test->TestTrue(TEXT("Remote 25m Gold auto-collected without interaction"), Inv->Gold >= State->GoldBeforeRemoteDrop + 37);
		}
		RequestUiShot(FPaths::Combine(State->CaptureDir, TEXT("forge.png")));
		State->WaitUntil = Now + 0.4;
		State->Step = 3;
		return false;
	}
	case 3:
	{
		// 2. Open Tab Inventory Dashboard and capture
		PC->bShowInventoryOverlay = true;
		State->WaitUntil = Now + 0.3;
		State->Step = 4;
		return false;
	}
	case 4:
	{
		RequestUiShot(FPaths::Combine(State->CaptureDir, TEXT("inventory-tab.png")));
		State->WaitUntil = Now + 0.4;
		State->Step = 40;
		return false;
	}
	case 40:
	{
		// The same menu late in a run of four: everybody's relics are on it.
		auto* HUD = Cast<ADuckHUD>(PC->GetHUD());
		const auto* Reg = UDuckContentRegistry::Get(World);
		if (!Test->TestTrue(TEXT("HUD and content for the party"), HUD && Reg)) return true;
		FDuckPartyView View;
		View.bInParty = true;
		View.Members.Add(PS);
		const TCHAR* Names[] = {TEXT("Mira"), TEXT("Ash"), TEXT("Fitzgerald")};
		for (int32 I = 0; I < 3; ++I)
		{
			auto* Mate = World->SpawnActor<ADuckPlayerState>();
			Mate->SetPlayerName(Names[I]);
			Mate->SelectCharacterClass(Reg->GetClassByIndex(I + 1));
			const auto& All = Reg->GetAllRelics();
			for (int32 R = 0; R < 14 + I * 10 && R < All.Num(); ++R) Mate->GetRelicComponent()->AddRelic(All[(R * 3 + I) % All.Num()], 1 + R % 4);
			State->Teammates.Add(Mate);
			View.Members.Add(Mate);
		}
		HUD->PartyPreview = View;
		State->WaitUntil = Now + 0.3;
		State->Step = 41;
		return false;
	}
	case 41:
	{
		RequestUiShot(FPaths::Combine(State->CaptureDir, TEXT("inventory-tab-party.png")));
		State->WaitUntil = Now + 0.4;
		State->Step = 42;
		return false;
	}
	case 42:
	{
		// One of every relic still fits.
		for (auto* Relic : UDuckContentRegistry::Get(World)->GetAllRelics()) PS->GetRelicComponent()->AddRelic(Relic, 1);
		State->WaitUntil = Now + 0.5;
		State->Step = 43;
		return false;
	}
	case 43:
	{
		RequestUiShot(FPaths::Combine(State->CaptureDir, TEXT("inventory-tab-full.png")));
		State->WaitUntil = Now + 0.4;
		State->Step = 5;
		return false;
	}
	case 5:
	{
		if (auto* HUD = Cast<ADuckHUD>(PC->GetHUD())) HUD->PartyPreview.Reset();
		for (const auto& Mate : State->Teammates) if (Mate.IsValid()) Mate->Destroy();
		State->Teammates.Reset();
		// 3. Close Tab, open Options from gameplay -> verify Solo Pause & Audio options
		PC->bShowInventoryOverlay = false;
		PC->OpenOptionsFromMenu(EDuckMenuScreen::None);
		Test->TestTrue(TEXT("CanSoloPause in single-player"), PC->CanSoloPause());
		Test->TestTrue(TEXT("IsSoloPaused active when Options opened"), PC->IsSoloPaused());
		Test->TestTrue(TEXT("World is paused during solo Options"), World->IsPaused());

		// Audio controls: mute music to 0.0 -> verify true mute, then restore
		PC->OptionMusicVolume = 0.0f;
		PC->OptionSfxVolume = 0.75f;
		PC->ApplyAudioOptions();
		if (UDuckMusicSubsystem* Music = World->GetSubsystem<UDuckMusicSubsystem>())
		{
			Test->TestFalse(TEXT("Music true-muted at 0.0"), Music->IsMusicPlaying());
		}
		PC->OptionMusicVolume = 0.80f;
		PC->ApplyAudioOptions();
		Test->TestEqual(TEXT("Global SFX volume updated"), ADuckPlayerController::GetGlobalSfxVolume(), 0.75f);

		PC->ActiveOptionsTab = 0;
		State->WaitUntil = Now + 0.3;
		State->Step = 6;
		return false;
	}
	case 6:
	{
		RequestUiShot(FPaths::Combine(State->CaptureDir, TEXT("options-general.png")));
		State->WaitUntil = Now + 0.4;
		State->Step = 7;
		return false;
	}
	case 7:
	{
		// 4. Switch to Controls & Keybinds tab, verify keybind API & gamepad labels, capture
		PC->ActiveOptionsTab = 1;
		Test->TestEqual(TEXT("Default Interact label is E"), PC->GetBoundKeyLabel(EDuckBindableAction::Interact), FString(TEXT("E")));
		Test->TestFalse(TEXT("Gamepad label populated for Dash"), ADuckPlayerController::GetGamepadBindLabel(EDuckBindableAction::Dash).IsEmpty());
		PC->BeginRebind(EDuckBindableAction::Interact);
		Test->TestTrue(TEXT("bAwaitingRebind set"), PC->bAwaitingRebind);
		PC->CancelRebind();
		Test->TestFalse(TEXT("CancelRebind clears bAwaitingRebind"), PC->bAwaitingRebind);
		PC->ResetKeybindsToDefault();

		State->WaitUntil = Now + 0.3;
		State->Step = 8;
		return false;
	}
	case 8:
	{
		RequestUiShot(FPaths::Combine(State->CaptureDir, TEXT("options-controls.png")));
		State->WaitUntil = Now + 0.4;
		State->Step = 9;
		return false;
	}
	case 9:
	{
		// 5. Close Options -> verify unpause cleanly
		PC->CloseMenusToGameplay();
		Test->TestFalse(TEXT("IsSoloPaused cleared on close"), PC->IsSoloPaused());
		Test->TestFalse(TEXT("World unpaused on close"), World->IsPaused());
		return true;
	}
	default:
		return true;
	}
}

bool FDuckPolishVerificationTest::RunTest(const FString& Parameters)
{
	TSharedRef<FDuckPolishState> State = MakeShared<FDuckPolishState>();
	State->CaptureDir = Parameters.IsEmpty()
		? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DuckQA/polish-verify"))
		: Parameters;
	IFileManager::Get().MakeDirectory(*State->CaptureDir, true);
	ADD_LATENT_AUTOMATION_COMMAND(FDuckPolishStepCommand(this, State));
	return true;
}

#endif
