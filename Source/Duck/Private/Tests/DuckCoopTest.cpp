#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckContentRegistry.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "World/DuckLootChest.h"
#include "Containers/Ticker.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "HAL/IConsoleManager.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckCoopQA
{
	enum class EStep { Join, Select, Embark, Buff, Expire, Offer, Copy, Restart, Menu, Done };

	// The owning client drives real RPCs. The host observes its remote player
	// state, applies test effects and waits for the client's menu acknowledgement.
	struct FScenario
	{
		bool bHost;
		EStep Step = EStep::Join;
		int32 InitialSeed = 0;
		int32 Selection = 0;
		double Deadline = FPlatformTime::Seconds() + 100.;

		bool Tick()
		{
			if (Step == EStep::Done || FPlatformTime::Seconds() > Deadline)
			{
				if (Step != EStep::Done)
				{
					UE_LOG(LogTemp, Error, TEXT("DuckCoop timeout at step %d"), int32(Step));
				}
				FPlatformMisc::RequestExitWithStatus(false, Step == EStep::Done ? 0 : 1);
				return false;
			}

			UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client)) return true;
			ADuckGameState* GS = World->GetGameState<ADuckGameState>();
			if (!GS || GS->PlayerArray.Num() != 2) return true;
			ADuckPlayerController* PC = nullptr;
			for (auto It = World->GetPlayerControllerIterator(); It; ++It)
			{
				auto* Candidate = Cast<ADuckPlayerController>(It->Get());
				if (Candidate && Candidate->IsLocalController() != bHost) PC = Candidate;
			}
			ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
			TActorIterator<ADuckWorldBuilder> Layout(World);
			if (!PS || !PC->GetPawn() || !PS->GetSelectedClass() || !Layout || !Layout->StageLayoutSeed) return true;
			const UDuckCharacterClassData* Class = PS->GetSelectedClass();
			const FName ClassId = Class->ClassId;
			const UDuckItemData* Weapon = PS->GetInventoryComponent()->EquippedWeapon;
			if (!Weapon || Weapon != Class->StartingWeapon) return true;
			const bool bMenu = GS->StagePhase == EDuckStagePhase::MainMenu;
			const int32 Seed = Layout->StageLayoutSeed;
			UDuckAbilitySystemComponent* ASC = PS->GetDuckASC();
			const UDuckAttributeSet* Stats = PS->GetDuckAttributeSet();
			const bool bChilled = ASC->HasMatchingGameplayTag(DuckTags::State_Chilled);
			auto Record = [&](const TCHAR* Phase)
			{
				UE_LOG(LogTemp, Display, TEXT("DuckCoop %s seed=%d max_health=%.3f speed=%.3f power=%.3f"),
					Phase, Seed, Stats->GetMaxHealth(), Stats->GetMoveSpeed(), Stats->GetAttackPower());
			};

			// Visit both asset-backed and local fallback loadouts before Embark.
			constexpr int32 ClassIndices[] = {2, 3, 4, 1};
			const TCHAR* ClassNames[] = {TEXT("PyreSeer"), TEXT("UmbraBlade"), TEXT("VerdantWarden"), TEXT("Strider")};
			switch (Step)
			{
			case EStep::Join:
				if (!bMenu || ClassId != TEXT("Aegis")) break;
				Record(TEXT("joined"));
				if (!bHost) PC->ServerSelectClassByIndex(ClassIndices[Selection]);
				Step = EStep::Select;
				break;
			case EStep::Select:
				if (ClassId != ClassNames[Selection]) break;
				if (!FMath::IsNearlyEqual(Stats->GetAttackPower(), Class->BaseAttackPower + Weapon->EquipStatBonus.AttackPower, 0.01f))
				{
					UE_LOG(LogTemp, Error, TEXT("DuckCoop stale equipment bonus for %s"), ClassNames[Selection]);
				}
				Record(ClassNames[Selection]);
				if (++Selection < UE_ARRAY_COUNT(ClassIndices))
				{
					if (!bHost) PC->ServerSelectClassByIndex(ClassIndices[Selection]);
					break;
				}
				if (!bHost) PC->ServerStartSinglePlayerRun(1);
				Step = EStep::Embark;
				break;
			case EStep::Embark:
				if (GS->StagePhase != EDuckStagePhase::Exploring || ClassId != TEXT("Strider")) break;
				if (bHost)
				{
					const auto* Host = World->GetFirstPlayerController()->GetPlayerState<ADuckPlayerState>();
					if (!Host || !Host->GetSelectedClass() || Host->GetSelectedClass()->ClassId != TEXT("Aegis"))
					{
						UE_LOG(LogTemp, Error, TEXT("DuckCoop Embark overwrote host class"));
					}
				}
				InitialSeed = Seed;
				if (bHost)
				{
					FDuckStatBonus Bonus;
					Bonus.MaxHealth = 11.f;
					ASC->ApplyStatBonusesEffect(Bonus, 2.f, 2.5f);
					ASC->ApplyTimedTagEffect(DuckTags::State_Chilled, 2.5f, 0.75f);
				}
				Step = EStep::Buff;
				break;
			case EStep::Buff:
				if (!bChilled) break;
				Record(TEXT("buff"));
				Step = EStep::Expire;
				break;
			case EStep::Expire:
				if (bChilled) break;
				Record(TEXT("expired"));
				if (bHost)
				{
					PS->GetRelicComponent()->ClearRelics();
					for (auto* Relic : UDuckContentRegistry::Get(World)->GetAllRelics())
					{
						if (Relic->RelicId == TEXT("IronKnuckle")) PS->GetRelicComponent()->AddRelic(Relic);
					}
					if (PS->GetRelicComponent()->GetSynergyProfile().BlastRadius != 240.f)
					{
						UE_LOG(LogTemp, Error, TEXT("DuckCoop expected 240cm Synergy blast radius for 1x IronKnuckle"));
					}
					PS->GetInventoryComponent()->AddGold(100);
					World->SpawnActor<ADuckLootChest>(PC->GetPawn()->GetActorLocation() + FVector(0, 80, 0), FRotator::ZeroRotator);
				}
				Step = bHost ? EStep::Copy : EStep::Offer;
				break;
			case EStep::Offer:
			{
				if (PS->GetRelicComponent()->GetRelicStacksById(TEXT("IronKnuckle")) != 1 ||
					PS->GetRelicComponent()->GetSynergyProfile().BlastRadius != 240.f) break;
				auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
				FText Prompt;
				int32 Cost = 0;
				auto* Chest = Hero ? Cast<ADuckLootChest>(Hero->FindFocusedInteractable(Prompt, Cost)) : nullptr;
				const auto* Offer = Chest ? Chest->GetStackOffer(Hero) : nullptr;
				if (!Offer || Offer->RelicId != TEXT("IronKnuckle")) break;
				PC->ServerStackRelic(Chest, Offer->RelicId, 1, Cost);
				Step = EStep::Copy;
				break;
			}
			case EStep::Copy:
				if (PS->GetRelicComponent()->GetRelicStacksById(TEXT("IronKnuckle")) != 2 ||
					PS->GetRelicComponent()->GetSynergyProfile().BlastRadius != 300.f) break;
				UE_LOG(LogTemp, Display, TEXT("DuckCoop verified chest copy and 300cm Synergy blast radius"));
				if (!bHost) PC->ServerRestartRun();
				Step = EStep::Restart;
				break;
			case EStep::Restart:
				if (Seed == InitialSeed || GS->StageIndex != 1 || GS->StagePhase != EDuckStagePhase::Exploring ||
					ClassId != TEXT("Strider")) break;
				Record(TEXT("restarted"));
				if (!bHost) PC->ServerReturnToMainMenu();
				Step = EStep::Menu;
				break;
			case EStep::Menu:
				if (!bMenu) break;
				UE_LOG(LogTemp, Display, TEXT("DuckCoop PASS"));
				Step = EStep::Done;
				// Give the client time to observe the menu before the host leaves.
				if (bHost)
				{
					FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoopExit"), 2.f, [](float)
					{
						FPlatformMisc::RequestExit(false);
						return false;
					});
					return false;
				}
				break;
			default: break;
			}
			return true;
		}
	};

	static FAutoConsoleCommand Start(TEXT("Duck.CoopQA"), TEXT("Local co-op smoke test via Tools/qa/coop.py"),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (GIsEditor || !FParse::Param(FCommandLine::Get(), TEXT("DuckCoopQA"))) return;
			const bool bHost = FParse::Param(FCommandLine::Get(), TEXT("DuckCoopHost"));
			FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
				[Scenario = FScenario{bHost}](float) mutable { return Scenario.Tick(); });
			UE_LOG(LogTemp, Display, TEXT("DuckCoop ready"));
		}));
}
#endif
