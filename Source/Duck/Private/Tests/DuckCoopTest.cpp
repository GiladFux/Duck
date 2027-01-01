#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Boss/DuckBossBlock.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckCalderaKing.h"
#include "Boss/DuckCrowKing.h"
#include "Boss/DuckEclipseVeil.h"
#include "Boss/DuckFoxBoss.h"
#include "Boss/DuckFoxMark.h"
#include "Boss/DuckFoxMirage.h"
#include "Boss/DuckFoxBody.h"
#include "Boss/DuckGlacierRook.h"
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "UI/DuckHUD.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Character/DuckPlayerMovement.h"
#include "Core/DuckBalance.h"
#include "Core/DuckCommsComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "World/DuckInteractableInterface.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Engine/World.h"
#include "World/DuckReviveTotem.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckParty.h"
#include "Core/DuckSessionSubsystem.h"
#include "Core/DuckSkins.h"
#include "Engine/StaticMesh.h"
#include "Containers/Ticker.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "HAL/PlatformOutputDevices.h"
#include "Misc/FileHelper.h"
#include "ActiveSound.h"
#include "AudioDevice.h"
#include "AudioThread.h"
#include "Sound/SoundBase.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"
#include "RenderCore.h"
#include "Misc/Paths.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Engine/GameViewportClient.h"
#include "Enemies/DuckRivalDuck.h"
#include "EngineUtils.h"
#include "Stage/DuckStageEvents.h"
#include "Enemies/DuckMiniboss.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "HAL/IConsoleManager.h"
#include "Haven/DuckHaven.h"
#include "Haven/DuckHavenComponent.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckShop.h"

namespace DuckCoopQA
{
	enum class EStep { Join, Select, Refused, Launch, Embark, Buff, Expire, Offer, Copy, Gold, Downed, Revive, RefusedRestart, Wipe, Restart, Victory, Lobby, Farewell, Done };

	double Now() { return FPlatformTime::Seconds(); }

	/** The one in every stage, or the small one beside someone who fell */
	ADuckReviveTotem* FindTotem(UWorld* World, bool bPole)
	{
		for (TActorIterator<ADuckReviveTotem> It(World); It; ++It) if (It->IsA<ADuckTotemPole>() == bPole) return *It;
		return nullptr;
	}

	bool Wears(const APawn* Pawn, FName SkinId)
	{
		const auto* Hero = Cast<ADuckPlayerCharacter>(Pawn);
		return Hero && Hero->GetSculptedMesh() && Hero->GetSculptedMesh()->GetPathName() == DuckSkins::Find(SkinId)->GetMeshPath();
	}

	// The owning client drives real RPCs. The host observes its remote player
	// state, applies test effects and waits for the client's menu acknowledgement.
	struct FScenario
	{
		bool bHost;
		EStep Step = EStep::Join;
		int32 InitialSeed = 0;
		int32 Selection = 0;
		double Deadline = Now() + 110.;
		double StepTime = 0.;
		int32 GoldBefore[2] = {};
		int32 Films = 0;
		bool bInFilm = false;

		static void Check(bool bOk, const TCHAR* What)
		{
			if (!bOk)
			{
				UE_LOG(LogTemp, Error, TEXT("DuckCoop failed: %s"), What);
			}
		}

		void Advance(EStep Next)
		{
			Step = Next;
			StepTime = Now();
		}

		// Only the server drives the fight. The guest records its own rendered
		// state. Screenshot completion synchronizes the two local test processes.
		int32 Chapter = 1;
		int32 Beat = 0;
		double Since = 0.;
		bool bDash = false, bHidden = false;
		uint8 Serial = 0;
		double PoseStart = 0.;
		TWeakObjectPtr<ACameraActor> Overview;
		struct FDirector : ADuckFoxBoss
		{
			static void Dash(ADuckFoxBoss& Fox)
			{
				(Fox.*(&FDirector::ResetMove))(1.f);
				(Fox.*(&FDirector::StartAttack))(EDuckFoxAttack::EmberDash);
			}
		};
		int32 Kind = 0;		// Minibosses shown to the guest
		TWeakObjectPtr<ADuckEnemyCharacter> Mini;
		EDuckMinibossAct Seen = EDuckMinibossAct::None;
		bool Visuals(UWorld* World, ADuckGameState* GS, ADuckGameMode* Mode, ADuckPlayerController* Guest, int32 Seed)
		{
			const FString Dir = FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename()));
			auto Path = [&](FString Name) { return Dir / (TEXT("guest-") + Name + TEXT(".png")); };
			auto Done = [&](FString Name) { return IFileManager::Get().FileSize(*Path(Name)) > 0; };
			auto Shot = [&](FString Name)
			{
				if (!Done(Name) && !FScreenshotRequest::IsScreenshotRequested()) FScreenshotRequest::RequestScreenshot(Path(Name), true, false);
			};
			auto Next = [&]() { ++Beat; Since = Now(); };
			static const FName Kinds[] = {TEXT("EmberscaleElder"), TEXT("GlacierTortoise"), TEXT("MoonbladeMantis"), TEXT("ThunderToad")};
			if (Kind < 4)
			{
				if (GS->StageIndex != 1 || GS->StagePhase != EDuckStagePhase::Exploring || !Guest || !Guest->GetPawn()) return true;
				const FString Name = TEXT("mini-") + Kinds[Kind].ToString();
				if (Done(Name))
				{
					if (bHost && Mini.IsValid()) Mini->Destroy();
					++Kind;
					Since = Now();
					return true;
				}
				if (bHost)
				{
					if (Mini.IsValid() || Now() - Since < 1.5) return true;
					Mode->ThreatDirector->SetDirectorPaused(true);
					Mode->ThreatDirector->ClearAllNonBossEnemies();
					for (TActorIterator<ADuckPlayerCharacter> Hero(World); Hero; ++Hero)
						if (!Hero->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable)) Hero->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
					const FVector From = Guest->GetPawn()->GetActorLocation();
					const FVector Way = Guest->GetPawn()->GetActorForwardVector().GetSafeNormal2D();
					FVector Spot = From + Way * 620.;
					FHitResult Ground;
					if (World->LineTraceSingleByObjectType(Ground, Spot + FVector(0, 0, 500), Spot - FVector(0, 0, 900), FCollisionObjectQueryParams(ECC_WorldStatic))) Spot.Z = Ground.ImpactPoint.Z + 160.;
					for (UDuckEnemyData* Data : UDuckContentRegistry::Get(World)->GetAllEnemies())
					{
						if (Data->EnemyId != Kinds[Kind]) continue;
						Mini = ADuckMiniboss::Spawn(World, Data, Spot, (-Way).Rotation());
						if (Mini.IsValid()) Mini->InitializeEnemy(Data, 1.f);
					}
					Guest->ClientSetRotation(FRotator(-6., Way.Rotation().Yaw, 0.), true);
					return true;
				}
				for (TActorIterator<ADuckMiniboss> It(World); It; ++It)
				{
					if (!It->EnemyData || It->EnemyData->EnemyId != Kinds[Kind]) continue;
					if (It->GetAct() != Seen) { Seen = It->GetAct(); Since = Now(); }
					if (Seen == EDuckMinibossAct::None || Seen == EDuckMinibossAct::Gone || Now() - Since < .3) continue;
					if (FScreenshotRequest::IsScreenshotRequested()) continue;
					UE_LOG(LogTemp, Display, TEXT("DuckVisual guest sees %s in act %d"), *Kinds[Kind].ToString(), int32(Seen));
					Shot(Name);
				}
				return true;
			}
			if (Chapter <= 5)
			{
				if (GS->StageIndex != Chapter || GS->StagePhase != EDuckStagePhase::Exploring) return true;
				const FString Far = FString::Printf(TEXT("start%d"), Chapter);
				const FString Near = FString::Printf(TEXT("gate%d"), Chapter);
				if (bHost)
				{
					Mode->ThreatDirector->SetDirectorPaused(true);
					Mode->ThreatDirector->ClearAllNonBossEnemies();
				}
				if (!Done(Far))
				{
					if (!bHost && Now() - Since > 1.5 && !ADuckHUD::FindCompassTarget(World)) Shot(Far);
					return true;
				}
				for (TActorIterator<ADuckBossPortal> It(World); It; ++It)
				{
					if (It->PortalMode != EDuckPortalMode::EnterBossArena || !It->bPortalActive || int32(It->Look) != Chapter - 1) continue;
					if (!Beat)
					{
						if (bHost)
						{
							const FVector Spot = It->GetActorTransform().TransformPosition(FVector(570., 0., 135.));
							Guest->GetPawn()->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
							Guest->ClientSetRotation(FRotator(1., (It->GetActorLocation() - Spot).Rotation().Yaw, 0.), true);
						}
						if (FVector::Dist2D(Guest->GetPawn()->GetActorLocation(), It->GetActorLocation()) > 1100.) return true;
						Next();
					}
					if (Now() - Since < 1.4 || It->GetOpenAmount() < .99f) return true;
					if (!bHost && !Done(Near))
					{
						const TCHAR* Names[] = {TEXT("Highlands"),TEXT("Mire"),TEXT("Cliffs"),TEXT("Caldera"),TEXT("Spire")};
						const FString Name = Names[Chapter - 1];
						auto* Mat = Cast<UMaterialInstanceDynamic>(It->SurfaceMesh->GetMaterial(0));
						FLinearColor Color, Accent;
						ADuckBossPortal::GetRiftColors(It->PortalMode, It->Look, Color, Accent);
						Check(It->GateMesh->IsVisible() && GetNameSafe(It->GateMesh->GetStaticMesh()) == TEXT("SM_RiftGate_") + Name &&
							GetNameSafe(It->DressMesh->GetStaticMesh()) == TEXT("SM_RiftDress_") + Name &&
							GetNameSafe(It->ShardsMesh->GetStaticMesh()) == TEXT("SM_RiftShards_") + Name, TEXT("guest stage meshes"));
						Check(Mat && Mat->K2_GetVectorParameterValue(TEXT("PortalColor")).Equals(Color, .01f) &&
							Mat->K2_GetScalarParameterValue(TEXT("HideFar")) > .99f && It->SurfaceMesh->IsVisible() &&
							!It->BeamMesh->IsVisible() && !ADuckHUD::FindCompassTarget(World), TEXT("guest portal color and concealment"));
						Shot(Near);
					}
					if (!Done(Near)) return true;
					UE_LOG(LogTemp, Display, TEXT("DuckVisual gate %d seed %d %s"), Chapter, Seed, *It->GetActorLocation().ToCompactString());
					++Chapter;
					Beat = 0;
					Since = Now();
					if (bHost)
					{
						Mode->StartStage(Chapter <= 5 ? Chapter : 1);
						if (Chapter == 6) Mode->ActivateBossPortal();
					}
					return true;
				}
				return true;
			}

			TActorIterator<ADuckFoxBoss> Fox(World);
			if (!Fox || GS->StagePhase != EDuckStagePhase::BossFight) return true;
			auto* Body = Fox->GetBody();
			const auto& Look = Body->GetLook();
			const double Age = Now() - Since;
			if (bHost)
			{
				if (!Beat)
				{
					for (TActorIterator<ADuckPlayerCharacter> Hero(World); Hero; ++Hero)
						Hero->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
					Next();
				}
				else if (Beat == 1 && Age > .85) { FDirector::Dash(**Fox); Next(); }
				else if ((Beat == 2 && Age > 2.6) || (Beat == 3 && Age > 5.))
				{
					Fox->AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Fox->AttributeSet->GetMaxHealth() * (Beat == 2 ? .5f : .1f));
					Fox->AttributeSet->OnDamageTaken.Broadcast(Guest->GetPawn(), 1.f, false, Fox->GetActorLocation());
					Next();
				}
				if (!Done(TEXT("trick3"))) return true;
			}
			else
			{
				if (Look.Pose != Body->GetPose()) return true;
				if (Serial != Look.Serial) { Serial = Look.Serial; PoseStart = Now(); }
				if (Body->IsGone() && !Overview.IsValid())
				{
					// Frame the whole ring of illusions on the guest.
					const FVector Center = Guest->GetPawn()->GetActorLocation();
					const FVector Eye = Center + FVector(-1800., 0., 2450.);
					Overview = World->SpawnActor<ACameraActor>(Eye, (Center - Eye).Rotation());
					Guest->SetViewTarget(Overview.Get());
				}
				if (Look.LitTails == 3 && Look.Pose == EDuckFoxPose::Crouch && Now() - PoseStart > .3) Shot(TEXT("crouch"));
				if (Look.LitTails == 3 && Look.Pose == EDuckFoxPose::Dash && Now() - PoseStart > .1) { bDash = true; Shot(TEXT("dash")); }
				if (Body->IsGone()) bHidden = true;
				int32 Count = 0;
				for (TActorIterator<ADuckFoxMirage> It(World); It; ++It)
				{
					const auto* Mirage = It->GetBody();
					if (!Mirage->IsGone() && Mirage->GetLook().bMirage && Mirage->GetLook().LitTails == Look.LitTails &&
						Mirage->GetPose() == Mirage->GetLook().Pose && Mirage->IsVisible()) ++Count;
				}
				const int32 Phase = Look.LitTails / 3;
				if (Phase >= 2 && !Body->IsGone() && Now() - PoseStart > .38 && Count == ADuckFoxBoss::MirageCount(Phase, 2))
				{
					const FString Name = FString::Printf(TEXT("trick%d"), Phase);
					if (!Done(Name))
					{
						UE_LOG(LogTemp, Display, TEXT("DuckVisual phase %d guest illusions %d"), Phase, Count);
						Shot(Name);
					}
				}
				if (!Done(TEXT("trick3"))) return true;
				Check(bDash && bHidden && Done(TEXT("crouch")) && Done(TEXT("dash")) && Done(TEXT("trick2")), TEXT("guest fox attack and both illusions"));
			}
			UE_LOG(LogTemp, Display, TEXT("DuckCoop PASS"));
			Step = EStep::Done;
			return true;
		}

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
			if (Step == EStep::Farewell && World && !bHost)
			{
				// The host closed the party: a guest must land on its own title screen and be told why.
				const auto* Session = UDuckSessionSubsystem::Get(World);
				const auto* Local = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
				if (World->GetNetMode() != NM_Standalone || !Local || !Session || Session->IsOnline() || Session->IsBusy()) return true;
				if (Local->ActiveMenuScreen != EDuckMenuScreen::MainMenu && Local->ActiveMenuScreen != EDuckMenuScreen::Multiplayer) return true;
				Check(Session->GetNotice().Contains(TEXT("host closed")), TEXT("guest is told the host closed the game"));
				UE_LOG(LogTemp, Display, TEXT("DuckCoop PASS"));
				Step = EStep::Done;
				return true;
			}
			if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client)) return true;
			ADuckGameState* GS = World->GetGameState<ADuckGameState>();
			if (!GS || GS->PlayerArray.Num() != 2) return true;
			ADuckPlayerController* PC = nullptr;
			auto* Local = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
			auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
			for (auto It = World->GetPlayerControllerIterator(); It; ++It)
			{
				auto* Candidate = Cast<ADuckPlayerController>(It->Get());
				if (Candidate && Candidate->IsLocalController() != bHost) PC = Candidate;
			}
			ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
			TActorIterator<ADuckWorldBuilder> Layout(World);
			if (!PS || !PC->GetPawn() || !PS->GetSelectedClass() || !Layout || !Layout->StageLayoutSeed) return true;
			if (Step == EStep::Embark && FParse::Param(FCommandLine::Get(), TEXT("DuckCoopVisuals")))
			{
				if (!Since) Since = Now();
				return Visuals(World, GS, Mode, PC, Layout->StageLayoutSeed);
			}
			const UDuckCharacterClassData* Class = PS->GetSelectedClass();
			const FName ClassId = Class->ClassId;
			const UDuckItemData* Weapon = PS->GetInventoryComponent()->EquippedWeapon;
			if (!Weapon || Weapon != Class->StartingWeapon) return true;
			const bool bMenu = GS->StagePhase == EDuckStagePhase::MainMenu;
			const int32 Seed = Layout->StageLayoutSeed;
			UDuckAbilitySystemComponent* ASC = PS->GetDuckASC();
			const UDuckAttributeSet* Stats = PS->GetDuckAttributeSet();
			const bool bChilled = ASC->HasMatchingGameplayTag(DuckTags::State_Chilled);
			if (const bool bFilm = Local && Local->GetArrival(); bFilm != bInFilm)
			{
				bInFilm = bFilm;
				Films += bFilm;
			}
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
				if (!Local || !Local->IsInLobby() || Local->ActiveMenuScreen != EDuckMenuScreen::CharacterSelect || GS->PartySize != 2) break;
				Check(Local->IsPartyHost() == bHost && Local->IsInParty(), TEXT("host flag"));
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
				// A guest cannot launch the run, and the host cannot leave an unready guest behind.
				if (!bHost)
				{
					PC->ServerSetDifficulty(EDuckDifficulty::Hard);
					PC->ServerStartSinglePlayerRun(1);
				}
				else
				{
					Check(!Local->CanStartRun(), TEXT("host blocked until the guest is ready"));
					Local->ConfirmChampion();
				}
				Advance(EStep::Refused);
				break;
			case EStep::Refused:
				if (!bMenu)
				{
					Check(false, TEXT("run started before everyone was ready"));
					Advance(EStep::Embark);
					break;
				}
				if (Now() - StepTime < 1.5) break;
				if (bHost)
				{
					Check(GS->Difficulty == EDuckDifficulty::Normal, TEXT("guest cannot change the difficulty"));
					Local->ChooseDifficulty(EDuckDifficulty::Easy);
				}
				else
				{
					if (GS->Difficulty != EDuckDifficulty::Easy) break;	// Ready once the host's choice arrives
					PC->ConfirmChampion();
				}
				Advance(EStep::Launch);
				break;
			case EStep::Launch:
				if (!bHost) { Advance(EStep::Embark); break; }
				if (!PS->IsReady() || !Local->CanStartRun()) break;
				Local->ChooseDifficulty(EDuckDifficulty::Normal);
				Local->ConfirmChampion();
				Advance(EStep::Embark);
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
					int32 Chests = 0;
					for (TActorIterator<ADuckLootChest> It(World); It; ++It) ++Chests;
					const auto& Rules = DuckBalance::RewardRules();
					Check(Chests >= DuckParty::ChestCount(Rules.MinChests, 2) && Chests <= DuckParty::ChestCount(Rules.MaxChests, 2), TEXT("stage one chests match a party of two"));
					Check(FVector::Dist2D(Local->GetPawn()->GetActorLocation(), PC->GetPawn()->GetActorLocation()) > 80.f, TEXT("party spawns side by side"));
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
						if (Relic->RelicId == TEXT("KingfisherBeak")) PS->GetRelicComponent()->AddRelic(Relic);
					}
					if (PS->GetRelicComponent()->GetSynergyProfile().PierceCount != 1)
					{
						UE_LOG(LogTemp, Error, TEXT("DuckCoop expected 1 Synergy pierce for 1x KingfisherBeak"));
					}
					PS->GetInventoryComponent()->AddGold(100);
					World->SpawnActor<ADuckLootChest>(PC->GetPawn()->GetActorLocation() + FVector(0, 80, 0), FRotator::ZeroRotator)->SacrificeChance = 0.f;
				}
				Step = bHost ? EStep::Copy : EStep::Offer;
				break;
			case EStep::Offer:
			{
				if (PS->GetRelicComponent()->GetRelicStacksById(TEXT("KingfisherBeak")) != 1 ||
					PS->GetRelicComponent()->GetSynergyProfile().PierceCount != 1) break;
				auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
				FText Prompt;
				int32 Cost = 0;
				auto* Chest = Hero ? Cast<ADuckLootChest>(Hero->FindFocusedInteractable(Prompt, Cost)) : nullptr;
				const auto* Offer = Chest ? Chest->GetStackOffer(Hero) : nullptr;
				if (!Offer || Offer->RelicId != TEXT("KingfisherBeak")) break;
				PC->ServerStackRelic(Chest, Offer->RelicId, 1, Cost);
				Step = EStep::Copy;
				break;
			}
			case EStep::Copy:
				if (PS->GetRelicComponent()->GetRelicStacksById(TEXT("KingfisherBeak")) != 2 ||
					PS->GetRelicComponent()->GetSynergyProfile().PierceCount != 2) break;
				UE_LOG(LogTemp, Display, TEXT("DuckCoop verified chest copy and 2 Synergy pierces"));
				Advance(EStep::Gold);
				if (bHost)
				{
					GoldBefore[0] = Local->GetPlayerState<ADuckPlayerState>()->GetInventoryComponent()->Gold;
					GoldBefore[1] = PS->GetInventoryComponent()->Gold;
					Mode->ThreatDirector->SetDirectorPaused(true);
					Mode->ThreatDirector->ClearAllNonBossEnemies();
					if (auto* Coin = World->SpawnActor<ADuckLootPickup>(PC->GetPawn()->GetActorLocation() + FVector(0, 0, 60), FRotator::ZeroRotator)) Coin->InitAsGold(100);
				}
				break;
			case EStep::Gold:
			{
				if (!bHost) { Advance(EStep::Downed); break; }
				const int32 Share = DuckParty::GoldPerMember(100, 2);
				if (PS->GetInventoryComponent()->Gold < GoldBefore[1] + Share && Now() - StepTime < 6.) break;
				Check(PS->GetInventoryComponent()->Gold == GoldBefore[1] + Share
					&& Local->GetPlayerState<ADuckPlayerState>()->GetInventoryComponent()->Gold == GoldBefore[0] + Share, TEXT("both players paid once"));
				if (auto* Guest = Cast<ADuckPlayerCharacter>(PC->GetPawn())) Guest->EnterDownedState(nullptr);
				Advance(EStep::Downed);
				break;
			}
			case EStep::Downed:
				if (!PS->IsDowned()) break;
				if (!bHost)
				{
					if (!Local->GetSpectateTarget()) break;
					Check(Local->GetSpectateTarget() != Local->GetPawn(), TEXT("downed guest spectates the host"));
					UE_LOG(LogTemp, Display, TEXT("DuckCoop verified spectating"));
					Advance(EStep::Revive);
					break;
				}
				Check(GS->StagePhase == EDuckStagePhase::Exploring, TEXT("one downed player is not a wipe"));
				if (Now() - StepTime < 2.5) break; // Let the guest observe the spectator camera.
				Check(!!FindTotem(World, false), TEXT("a small totem stands beside the fallen"));
				if (ADuckReviveTotem* Totem = FindTotem(World, true))
				{
					if (Totem->bInBattle)
					{
						// Nobody is helped up in a battle
						for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It) It->Destroy();
						break;
					}
					IDuckInteractableInterface::Execute_Interact(Totem, Cast<ADuckPlayerCharacter>(Local->GetPawn()));
				}
				else Check(false, TEXT("the stage has its revive totem"));
				Advance(EStep::Revive);
				break;
			case EStep::Revive:
			{
				if (PS->IsDowned() || (!bHost && Local->GetSpectateTarget())) break;
				const auto* Pole = Cast<ADuckTotemPole>(FindTotem(World, true));
				if (!Pole || !Pole->IsUsed() || FindTotem(World, false)) break;	// Both see it spent, and the small one gone.
				UE_LOG(LogTemp, Display, TEXT("DuckCoop verified revive"));
				if (!bHost)
				{
					PC->ServerSetDifficulty(EDuckDifficulty::Hard);
					PC->ServerRestartRun();
					PC->ServerWarpToBossDebug();
				}
				Advance(EStep::RefusedRestart);
				break;
			}
			case EStep::RefusedRestart:
				if (!bHost) { Advance(EStep::Wipe); break; }
				if (Now() - StepTime < 2.) break;
				Check(Seed == InitialSeed && GS->StagePhase == EDuckStagePhase::Exploring, TEXT("guest cannot restart or warp the run"));
				Check(GS->Difficulty == EDuckDifficulty::Normal, TEXT("nobody changes the difficulty during a run"));
				PS->RunStats.DamageDealt = 5000.f;
				PS->RelicDamage.Add("VoltCoil", 1200.f);
				Local->GetPlayerState<ADuckPlayerState>()->RunStats.DamageDealt = 3000.f;
				for (const auto* Player : { Local, PC }) CastChecked<ADuckPlayerCharacter>(Player->GetPawn())->EnterDownedState(nullptr);
				Advance(EStep::Wipe);
				break;
			case EStep::Wipe:
			{
				// The same page reaches both, and the host's restart takes it away from both.
				if (Local->ActiveMenuScreen != EDuckMenuScreen::RunSummary) break;
				if (bHost && Now() - StepTime < 5.) break;	// Let the guest see it
				const auto& Rows = GS->LastRun.Rows;
				Check(Rows.Num() == 2 && Rows[0].PlayerId == PS->GetPlayerId() && Rows[0].Stats.DamageDealt == 5000.f && Rows[0].Stats.Downs == 2
					&& Rows[0].BestRelic == FName("VoltCoil") && Rows[0].BestRelicDamage == 1200.f && Rows[1].Stats.DamageDealt == 3000.f, TEXT("run summary rows"));
				UE_LOG(LogTemp, Display, TEXT("DuckCoop verified wipe summary"));
				if (bHost) Local->ActivateSummaryAction(EDuckSummaryAction::RiseAgain);
				Advance(EStep::Restart);
				break;
			}
			case EStep::Restart:
				if (Seed == InitialSeed || GS->StageIndex != 1 || GS->StagePhase != EDuckStagePhase::Exploring ||
					ClassId != TEXT("Strider")) break;
				if (Local->GetArrival() || Local->IsArrivalDue() || (bHost && Now() - StepTime < 6.)) break; // Let the guest see the restarted stage.
				Record(TEXT("restarted"));
				Check(Local->ActiveMenuScreen == EDuckMenuScreen::None && GS->LastRun.Rows.IsEmpty(), TEXT("restart clears the summary"));
				Check(Films >= 2, TEXT("both runs began with the film of the arrival"));
				if (bHost)
				{
					GS->StageIndex = 5;
					GS->StagePhase = EDuckStagePhase::StageCleared;
					Local->ServerReturnToMainMenu();
				}
				Advance(EStep::Victory);
				break;
			case EStep::Victory:
				if (!bMenu || Local->ActiveMenuScreen != EDuckMenuScreen::RunSummary) break;
				Check(GS->LastRun.bVictory && GS->LastRun.Rows.Num() == 2, TEXT("victory summary"));
				UE_LOG(LogTemp, Display, TEXT("DuckCoop verified victory summary"));
				Local->ActivateSummaryAction(EDuckSummaryAction::Close);
				Advance(EStep::Lobby);
				break;
			case EStep::Lobby:
				if (!bMenu || !Local->IsInLobby() || Local->ActiveMenuScreen != EDuckMenuScreen::CharacterSelect || PS->IsReady()) break;
				if (!bHost) { Advance(EStep::Farewell); break; }
				if (Now() - StepTime < 12.) break;	// The guest builds the menu's land first, 4 s with six games on one machine
				UE_LOG(LogTemp, Display, TEXT("DuckCoop PASS"));
				Step = EStep::Done;
				Local->LeaveParty();
				FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoopExit"), 4.f, [](float)
				{
					FPlatformMisc::RequestExit(false);
					return false;
				});
				return false;
			default: break;
			}
			return true;
		}
	};

	// The host is already exploring when the guest connects.
	struct FLateScenario
	{
		bool bHost;
		int32 Step = 0;
		int32 RelicsGiven = 0;
		bool bSawSkin = false;
		bool bTalked = false, bSawPing = false, bSawEmote = false, bSawRival = false;

		/** Sends one ping and one emote, and notes when the other player's arrive. */
		void Talk(ADuckPlayerController* Local, const AGameStateBase* State, EDuckEmote Say, EDuckEmote Hear, bool bSpeak = true)
		{
			const auto* Mine = Local->GetPlayerState<ADuckPlayerState>();
			if (!bTalked && bSpeak)
			{
				FRotator Look = Local->GetControlRotation();
				Look.Pitch = -20.f;
				Local->SetControlRotation(Look);
				bTalked = Mine->GetComms()->PingAim() && Mine->GetComms()->SendEmote(Say);
			}
			for (const APlayerState* Member : State->PlayerArray)
			{
				const auto* Other = Cast<ADuckPlayerState>(Member);
				if (!Other || Other == Mine) continue;
				float Age = 0.f;
				bSawPing |= Other->GetComms()->GetPing() != nullptr;
				bSawEmote |= Other->GetComms()->GetEmote(Age) == Hear;
			}
		}
		double StepTime = 0.;
		double Deadline = Now() + 100.;

		/** From the lobby into a run: the guest takes this champion, the host starts. Step is 2 once both are there. */
		void Embark(ADuckPlayerController* Local, const ADuckGameState* State, int32 ClassIndex, FName ClassId)
		{
			const auto* Mine = Local->GetPlayerState<ADuckPlayerState>();
			if (State->StagePhase == EDuckStagePhase::Exploring) { Step = 2; StepTime = Now(); }
			else if (State->PlayerArray.Num() != 2 || State->PartySize != 2 || !Local->IsInLobby() || !Mine->GetSelectedClass()) return;
			else if (bHost && Step == 0 && Local->CanStartRun()) { Local->ConfirmChampion(); Step = 1; }
			else if (!bHost && Step == 0) { Local->ServerSelectClassByIndex(ClassIndex); Step = 1; }
			else if (!bHost && !Mine->IsReady() && Mine->GetSelectedClass()->ClassId == ClassId) Local->ConfirmChampion();
		}

		bool Finish(bool bOk)
		{
			if (bOk)
			{
				UE_LOG(LogTemp, Display, TEXT("DuckCoop PASS"));
			}
			else
			{
				UE_LOG(LogTemp, Error, TEXT("DuckCoop late join timeout at step %d"), Step);
			}
			FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoopExit"), bHost ? 4.f : 1.f, [bOk](float)
			{
				FPlatformMisc::RequestExitWithStatus(false, bOk ? 0 : 1);
				return false;
			});
			return false;
		}

		bool Tick()
		{
			if (Now() > Deadline) return Finish(false);
			UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client)) return true;
			auto* GS = World->GetGameState<ADuckGameState>();
			auto* Local = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
			auto* PS = Local ? Local->GetPlayerState<ADuckPlayerState>() : nullptr;
			if (!GS || !PS) return true;

			if (bHost)
			{
				ADuckPlayerController* Guest = nullptr;
				for (auto It = World->GetPlayerControllerIterator(); It; ++It)
				{
					if (!It->Get()->IsLocalController()) Guest = Cast<ADuckPlayerController>(It->Get());
				}
				if (Step == 0 && Local->IsInLobby() && PS->GetSelectedClass() && Local->CanStartRun())
				{
					Local->ServerSetSkin("Aegis_DeepDiver");
					Local->ConfirmChampion();
					Step = 1;
				}
				else if (Step == 1 && GS->StagePhase == EDuckStagePhase::Exploring)
				{
					if (const auto* Registry = UDuckContentRegistry::Get(World))
					{
						for (int32 I = 0; I < 5; ++I, ++RelicsGiven) PS->GetRelicComponent()->AddRelic(Registry->GetAllRelics()[I]);
					}
					PS->AddRunXP(500);
					// Nobody plays the host while the guest loads, and a wiped party cannot be joined.
					// Added on top of the spawn protection, whose end would take a count of one back to zero.
					PS->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
					FFileHelper::SaveStringToFile(TEXT("ready"), *(FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename())) / TEXT("in-run")));
					Step = 2;
				}
				else if (Step == 2 && Guest && Guest->GetPlayerState<ADuckPlayerState>() && Guest->GetPlayerState<ADuckPlayerState>()->IsChoosingChampion())
				{
					FScenario::Check(!Guest->GetPawn() && GS->PartySize == 1, TEXT("choosing guest has no body and does not scale the run"));
					Step = 3;
				}
				else if (Step == 3 && Guest && Guest->GetPawn() && GS->PartySize == 2)
				{
					const auto* GuestState = Guest->GetPlayerState<ADuckPlayerState>();
					int32 Relics = 0;
					for (const FDuckRelicEntry& Entry : GuestState->GetRelicComponent()->Relics.Entries) Relics += Entry.StackCount;
					FScenario::Check(Wears(Guest->GetPawn(), "UmbraBlade_SnowFox"), TEXT("host sees the guest's skin"));
					FScenario::Check(Relics == FMath::FloorToInt(RelicsGiven * DuckParty::Get().LateJoinRelicFraction), TEXT("late joiner catch-up relics"));
					FScenario::Check(GuestState->GetRunLevel() == PS->GetRunLevel() && PS->GetRunLevel() > 1, TEXT("late joiner matches party level"));
					FScenario::Check(FVector::Dist2D(Guest->GetPawn()->GetActorLocation(), Local->GetPawn()->GetActorLocation()) < 1500.f, TEXT("late joiner arrives beside the party"));
					StepTime = Now();
					Step = 4;
				}
				else if (Step == 4 && Guest && Guest->GetPawn() && Now() - StepTime < 6.)
				{
					// The guest speaks as soon as it lands, so listen from the start.
					Talk(Local, GS, EDuckEmote::Heart, EDuckEmote::Dance, Now() - StepTime > 3.);
					if (Now() - StepTime > 3. && GS->Event.State == EDuckEventState::Idle)
					{
						World->GetAuthGameMode<ADuckGameMode>()->StageEvents->ForceEvent(EDuckStageEvent::RivalDuck, Local->GetPawn()->GetActorLocation());
					}
				}
				else if (Step == 4 && Guest && Guest->GetPawn())
				{
					UE_LOG(LogTemp, Display, TEXT("DuckCoop talk sent=%d ping=%d emote=%d"), bTalked, bSawPing, bSawEmote);
					FScenario::Check(bTalked && bSawPing && bSawEmote, TEXT("host gets the guest's ping and emote"));
					// The guest quits as soon as it sees itself downed.
					CastChecked<ADuckPlayerCharacter>(Guest->GetPawn())->EnterDownedState(nullptr);
					FScenario::Check(!!FindTotem(World, false), TEXT("downed guest leaves a totem"));
					Guest->GetPlayerState<ADuckPlayerState>()->RunStats.DamageDealt = 777.f;
					Step = 5;
				}
				else if (Step == 5 && !Guest)
				{
					StepTime = Now();
					Step = 6;
				}
				else if (Step == 6 && Now() - StepTime > .5)
				{
					FScenario::Check(!FindTotem(World, false), TEXT("totem leaves with its player"));
					FScenario::Check(GS->PartySize == 1 && GS->StagePhase == EDuckStagePhase::Exploring, TEXT("host plays on alone"));
					CastChecked<ADuckPlayerCharacter>(Local->GetPawn())->EnterDownedState(nullptr);
					const auto& Rows = GS->LastRun.Rows;
					FScenario::Check(Rows.Num() == 2 && Rows.ContainsByPredicate([](const FDuckRunSummaryRow& Row) { return Row.bLeft && Row.Stats.DamageDealt == 777.f; }), TEXT("the summary keeps who left"));
					return Finish(true);
				}
				return true;
			}

			if (Step == 0 && Local->IsChoosingChampion() && Local->ActiveMenuScreen == EDuckMenuScreen::CharacterSelect)
			{
				FScenario::Check(!Local->GetPawn(), TEXT("no pawn while choosing"));
				Local->ServerSetSkin("UmbraBlade_SnowFox");
				Local->PreviewMenuClass(3);
				StepTime = Now();
				Step = 1;
			}
			else if (Step == 1 && PS->GetSelectedClass() && PS->GetSelectedClass()->ClassId == TEXT("UmbraBlade") && Now() - StepTime > 1.)
			{
				Local->ConfirmChampion();
				Step = 2;
			}
			else if (Step == 2 && Local->GetPawn() && !Local->IsChoosingChampion() && Local->ActiveMenuScreen == EDuckMenuScreen::None)
			{
				FScenario::Check(PS->GetSelectedClass() && PS->GetSelectedClass()->ClassId == TEXT("UmbraBlade"), TEXT("late joiner keeps the chosen champion"));
				Step = 3;
			}
			else if (Step == 3 && !bSawSkin)
			{
				// Bodies replicate a moment after the player states.
				for (TActorIterator<ADuckPlayerCharacter> It(World); It; ++It) bSawSkin |= *It != Local->GetPawn() && Wears(*It, "Aegis_DeepDiver");
				if (bSawSkin) FScenario::Check(Wears(Local->GetPawn(), "UmbraBlade_SnowFox"), TEXT("guest wears its own skin"));
			}
			else if (Step == 3 && PS->IsDowned())
			{
				FScenario::Check(bTalked && bSawPing && bSawEmote, TEXT("guest gets the host's ping and emote"));
				FScenario::Check(bSawRival, TEXT("guest sees the rival, its skin and the event card"));
				return Finish(true);
			}
			else if (Step == 3)
			{
				Talk(Local, GS, EDuckEmote::Dance, EDuckEmote::Heart);
				const auto* Rival = Cast<ADuckRivalDuck>(GS->Event.Marker);
				bSawRival |= GS->Event.State == EDuckEventState::Active && Rival && Rival->GetSculptedMesh() && Rival->GetSculptedMesh()->GetName().StartsWith(TEXT("SM_DuckSkin_"));
			}
			return true;
		}
	};

	// The guest joins while the host is in Duck Haven, uses every station, leaves together with the host
	// and comes back through the party's rift countdown.
	struct FHavenScenario : FLateScenario
	{
		bool bSent = false;

		void Next()
		{
			++Step;
			StepTime = Now();
			bSent = false;
		}

		void Shot(const TCHAR* Name) const
		{
			FScreenshotRequest::RequestScreenshot(FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename()))
				/ FString::Printf(TEXT("%s-%s.png"), bHost ? TEXT("host") : TEXT("guest"), Name), true, false);
		}

		/** Puts the guest in front of something on the host. +X faces the visitor. */
		static void Visit(ADuckPlayerController* PC, const AActor* Target, float Distance)
		{
			const FVector Spot = Target->GetActorTransform().TransformPosition(FVector(Distance, 0., 115.));
			PC->GetPawn()->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			PC->ClientSetRotation(FRotator(0., (Target->GetActorLocation() - Spot).Rotation().Yaw, 0.), true);
		}

		static void VisitStation(ADuckPlayerController* PC, EDuckHavenStation Kind, float Distance)
		{
			for (TActorIterator<ADuckHavenStation> It(PC->GetWorld()); It; ++It) if (It->Kind == Kind) Visit(PC, *It, Distance);
		}

		/** The guest interacts once with the first thing of this class in reach, like the E key does */
		template <typename T> void InteractWith(ADuckPlayerController* PC)
		{
			FText Prompt;
			int32 Cost = 0;
			auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
			if (bHost || bSent || !Hero || !Cast<T>(Hero->FindFocusedInteractable(Prompt, Cost))) return;
			PC->ServerInteract();
			bSent = true;
		}

		static void ClearStage(ADuckGameMode* Mode, ADuckGameState* GS, int32 Stage)
		{
			Mode->ThreatDirector->SetDirectorPaused(true);
			Mode->ThreatDirector->ClearAllNonBossEnemies();
			GS->StageIndex = Stage;
			GS->StagePhase = EDuckStagePhase::StageCleared;
			Mode->AdvanceToNextStage();
		}

		bool Tick()
		{
			if (Now() > Deadline) return Finish(false);
			UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client)) return true;
			auto* GS = World->GetGameState<ADuckGameState>();
			auto* Local = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
			auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
			// The guest's controller on both sides
			ADuckPlayerController* PC = bHost ? nullptr : Local;
			for (auto It = World->GetPlayerControllerIterator(); It && bHost; ++It)
			{
				if (!It->Get()->IsLocalController()) PC = Cast<ADuckPlayerController>(It->Get());
			}
			auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
			if (!GS || !Local) return true;

			if (bHost && Step == 0)
			{
				const auto* Own = Local->GetPlayerState<ADuckPlayerState>();
				if (!Local->IsInLobby() || !Own || !Own->GetSelectedClass() || !Local->CanStartRun()) return true;
				Local->ConfirmChampion();
				Next();
				return true;
			}
			if (bHost && Step == 1)
			{
				if (!bSent)
				{
					if (GS->StagePhase != EDuckStagePhase::Exploring) return true;
					// The visit after stage 6 has every station open.
					ClearStage(Mode, GS, 6);
					FScenario::Check(GS->RiftDepartServerTime <= 0.f, TEXT("a lone host travels without a countdown"));
					StepTime = Now();
					bSent = true;
				}
				if (GS->StagePhase != EDuckStagePhase::Haven) return true;
				FScenario::Check(Now() - StepTime < 3., TEXT("a lone host is in Haven as soon as the rift has closed"));
				FFileHelper::SaveStringToFile(TEXT("ready"), *(FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename())) / TEXT("in-run")));
				Next();
				return true;
			}
			if (!PS) return bHost && Step == 11 ? Finish(true) : true;	// The guest is done and may be gone already.
			auto* Haven = PS->GetHaven();
			const float Power = PS->GetDuckAttributeSet()->GetAttackPower();

			if (Step <= 2)
			{
				if (!PS->IsChoosingChampion() || (!bHost && Local->ActiveMenuScreen != EDuckMenuScreen::CharacterSelect)) return true;
				if (bHost)
				{
					int32 Ready = 0, Total = 0;
					UDuckHavenComponent::CountReady(GS, Ready, Total);
					FScenario::Check(!PC->GetPawn() && Total == 1, TEXT("a choosing guest does not hold the party in Haven"));
				}
				Step = 2;
				Next();
				return true;
			}
			switch (Step)
			{
			case 3:	// Arrival
				if (!bHost && !bSent && Now() - StepTime > 1.5)
				{
					Local->ConfirmChampion();
					bSent = true;
				}
				if (PS->IsChoosingChampion() || !PC->GetPawn() || GS->PartySize != 2 || Haven->ChestPrice <= 0) break;
				if (Now() - StepTime < 4.) break;	// Both sides get to see the garden.
				FScenario::Check(ADuckHaven::IsInGarden(PC->GetPawn()->GetActorLocation()), TEXT("late joiner arrives in the garden"));
				for (TActorIterator<ADuckPlayerCharacter> It(World); It; ++It)
				{
					FScenario::Check(ADuckHaven::IsInGarden(It->GetActorLocation()), TEXT("both players see each other in the garden"));
				}
				Shot(TEXT("1-garden"));
				if (bHost)
				{
					Haven->DuckPower = 10;
					VisitStation(PC, EDuckHavenStation::Stats, 310.f);
				}
				PowerBefore = Power;
				Next();
				break;
			case 4:	// Fountain
				if (!bHost && !bSent && Haven->DuckPower > 0 && ADuckHaven::IsAtStation(Cast<ADuckPlayerCharacter>(PC->GetPawn()), EDuckHavenStation::Stats))
				{
					Haven->ServerBuyStat(EDuckHavenStat::Attack, 1);
					bSent = true;
				}
				if (Haven->Bonus[1] <= 0.f || Power <= PowerBefore + 0.01f) break;
				UE_LOG(LogTemp, Display, TEXT("DuckCoop haven seed=0 max_health=%.3f speed=%.3f power=%.3f"),
					PS->GetDuckAttributeSet()->GetMaxHealth(), PS->GetDuckAttributeSet()->GetMoveSpeed(), Power);
				// One Duck Power adds 2% of the hero's own attack. The weapon's share does not count.
				FScenario::Check(FMath::IsNearlyEqual(Haven->Bonus[1], PS->GetSelectedClass()->BaseAttackPower * 0.02f, 0.001f), TEXT("fountain adds 2% of the base attack"));
				if (bHost)
				{
					for (TActorIterator<ADuckShop> It(World); It; ++It) if (It->bDuckPower && It->Rarity == EDuckRarity::Common) Visit(PC, *It, 190.f);
				}
				Next();
				break;
			case 5:	// Shop
				InteractWith<ADuckShopOffer>(PC);
				if (!Haven->BoughtOffers) break;
				if (bHost)
				{
					FScenario::Check(!Local->GetPlayerState<ADuckPlayerState>()->GetHaven()->BoughtOffers, TEXT("the relic is still for sale to the host"));
					VisitStation(PC, EDuckHavenStation::Race, 190.f);
				}
				Next();
				break;
			case 6:	// Race board
				InteractWith<ADuckHavenStation>(PC);
				if (Haven->RacePhase == EDuckRacePhase::Idle) break;
				if (Now() - StepTime < 2.) break;
				if (!bHost || !bSent) Shot(TEXT("2-race"));
				if (bHost && !bSent)
				{
					// Into the lagoon and back to the deck, seen from both sides
					Haven->RacePhase = EDuckRacePhase::Running;
					Haven->NextGate = 3;
					PC->GetPawn()->SetActorLocation(ADuckHaven::GetGate(2).GetLocation() + FVector(0., 0., -150.), false, nullptr, ETeleportType::TeleportPhysics);
				}
				bSent = true;
				if (Now() - StepTime < 3.5) break;
				FScenario::Check(Haven->RaceFalls == 1 && FVector::Dist(PC->GetPawn()->GetActorLocation(), ADuckHaven::GetGate(2).GetLocation()) < 400.,
					TEXT("a fall leads back to the last gate"));
				if (bHost) Haven->FinishRace(9.9f);
				if (bHost && Haven->RacePhase != EDuckRacePhase::Finished) break;
				Next();
				break;
			case 7:	// The payout, then the way back to the garden
				if (Haven->RacePhase != EDuckRacePhase::Finished || !ADuckHaven::IsInGarden(PC->GetPawn()->GetActorLocation())) break;
				FScenario::Check(Haven->RacePowerWon == 15 && Haven->RaceRelicsWon == 2, TEXT("race payout"));
				if (bHost)
				{
					Local->GetPlayerState<ADuckPlayerState>()->GetHaven()->bReady = true;
					for (TActorIterator<ADuckBossPortal> It(World); It; ++It) if (It->PortalMode == EDuckPortalMode::LeaveHaven) Visit(PC, *It, 290.f);
				}
				Next();
				break;
			case 8:	// Everyone is ready
				InteractWith<ADuckBossPortal>(PC);
				if (GS->StageIndex != 7 || GS->StagePhase != EDuckStagePhase::Exploring) break;
				Next();
				break;
			case 9:	// Shared countdown, once the guest has seen the new stage
				if (bHost && !bSent)
				{
					if (Now() - StepTime < 2.) break;
					PS->GetInventoryComponent()->AddGold(5000);
					Mode->SetRiftOpener(PC->GetPawn());
					ClearStage(Mode, GS, 7);
					FScenario::Check(GS->StagePhase == EDuckStagePhase::StageCleared, TEXT("a party gets a countdown before Haven"));
					bSent = true;
				}
				if (GS->RiftDepartServerTime <= 0.f) break;
				if (GS->RiftDepartServerTime - GS->GetServerWorldTimeSeconds() > 6.) break;
				Shot(TEXT("3-countdown"));
				Next();
				break;
			case 10:	// Second visit
				if (GS->StagePhase != EDuckStagePhase::Haven || Haven->ConvertedPower <= 0) break;
				if (Now() - StepTime < 9.) break;
				FScenario::Check(!Haven->BoughtOffers && !Haven->bReady && Haven->RacePhase == EDuckRacePhase::Idle, TEXT("a new visit starts fresh"));
				FScenario::Check(GS->RiftDepartServerTime <= 0.f, TEXT("the countdown is over"));
				FScenario::Check(ADuckHaven::IsInGarden(PC->GetPawn()->GetActorLocation()), TEXT("the party travels together"));
				Shot(TEXT("4-second-visit"));
				Next();
				break;
			case 11:
				if (Now() - StepTime > 1.) return Finish(true);
				break;
			default: break;
			}
			return true;
		}

		float PowerBefore = 0.f;
	};

	// Both players start on the title and use only the co-op screen.
	struct FMenuScenario
	{
		bool bHost;
		int32 Step = 0;
		double StepTime = Now();
		double Deadline = Now() + 100.;

		void Next() { ++Step; StepTime = Now(); }

		static void Press(ADuckPlayerController* PC, const FKey& Key) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f)); }

		void Shot(const TCHAR* Name) const
		{
			FScreenshotRequest::RequestScreenshot(FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename()))
				/ FString::Printf(TEXT("%s-%s.png"), bHost ? TEXT("host") : TEXT("guest"), Name), true, false);
		}

		bool Tick()
		{
			UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			auto* PC = World ? Cast<ADuckPlayerController>(World->GetFirstPlayerController()) : nullptr;
			auto* Session = UDuckSessionSubsystem::Get(PC);
			if (Now() > Deadline)
			{
				UE_LOG(LogTemp, Error, TEXT("DuckCoop menu timeout at step %d, notice '%s'"), Step, Session ? *Session->GetNotice() : TEXT("none"));
				FPlatformMisc::RequestExitWithStatus(false, 1);
				return false;
			}
			const auto* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
			if (!PC || !Session || !GS || Now() - StepTime < 1.) return true;
			const auto* PS = PC->GetPlayerState<ADuckPlayerState>();

			switch (Step)
			{
			case 0:
				if (PC->ActiveMenuScreen != EDuckMenuScreen::MainMenu) break;
				if (!bHost)
				{
					FString Host;
					int32 Port = 0;
					FScenario::Check(UDuckSessionSubsystem::ParseAddress(TEXT(" 192.168.1.20 "), Host, Port) && Host == TEXT("192.168.1.20") && Port == 7777, TEXT("plain address"));
					FScenario::Check(UDuckSessionSubsystem::ParseAddress(TEXT("duck-pc.local:7780"), Host, Port) && Port == 7780, TEXT("host name and port"));
					for (const TCHAR* Bad : { TEXT(""), TEXT("1.2.3"), TEXT("1.2.3.400"), TEXT("1.2.3.4:"), TEXT("1.2.3.4:99999"), TEXT("host?listen"), TEXT("a/b"), TEXT("a b"), TEXT("a#b"), TEXT("::1") })
					{
						FScenario::Check(!UDuckSessionSubsystem::ParseAddress(Bad, Host, Port), Bad);
					}
				}
				Session->SetPlayerName(bHost ? TEXT("Host Duck") : TEXT("Guest Duck"));
				PC->OpenMultiplayer();
				Next();
				break;
			case 1:
				Shot(TEXT("join-screen"));
				if (bHost) PC->ActivateMultiplayerRow(0);
				else
				{
					// Type an address nobody is hosting on, including keys that double as shortcuts elsewhere.
					PC->BeginTextEdit(EDuckTextField::JoinAddress);
					Press(PC, EKeys::Delete);
					for (const TCHAR* C = TEXT("127.0/.0.1:9p"); *C; ++C) GEngine->GameViewport->InputChar(GEngine->GameViewport->Viewport, 0, *C);
					Press(PC, EKeys::BackSpace);
					FScenario::Check(PC->GetTextField(EDuckTextField::JoinAddress) == TEXT("127.0.0.1:9"), TEXT("typed address"));
					Press(PC, EKeys::Enter);
					FScenario::Check(Session->GetConnection() == EDuckConnection::Joining, TEXT("Enter joins"));
				}
				Next();
				break;
			case 2:
				if (bHost)
				{
					if (!PC->IsInLobby() || GS->PlayerArray.Num() != 2 || !PC->CanStartRun()) break;
					for (const APlayerState* Member : GS->PlayerArray)
					{
						FScenario::Check(Member->GetPlayerName() == (Member == PS ? TEXT("Host Duck") : TEXT("Guest Duck")), TEXT("chosen names reach the host"));
					}
					Shot(TEXT("lobby"));
					Next();
					break;
				}
				if (Session->GetConnection() != EDuckConnection::Offline || PC->ActiveMenuScreen != EDuckMenuScreen::Multiplayer) break;
				FScenario::Check(Session->GetNotice().Contains(TEXT("127.0.0.1:9")), TEXT("failed join explains itself"));
				Shot(TEXT("failed-join"));
				Next();
				break;
			case 3:
				if (bHost)
				{
					PC->ConfirmChampion();
					Next();
					break;
				}
				{
					// The screen searches on its own. Other test pairs may be hosting too, so match our host's port.
					FString Port;
					FParse::Value(FCommandLine::Get(), TEXT("DuckCoopPort="), Port);
					if (const int32 Found = Session->GetFoundGames().IndexOfByPredicate([&](const FDuckFoundGame& Game) { return Game.Address.EndsWith(TEXT(":") + Port); }); Found != INDEX_NONE)
					{
						FScenario::Check(Session->GetFoundGames()[Found].HostName == TEXT("Host Duck"), TEXT("host name in the list"));
						FScenario::Check(Session->GetFoundGames()[Found].StageIndex == 0 && Session->GetFoundGames()[Found].Players == 1, TEXT("listed as an open lobby"));
						PC->ActivateMultiplayerRow(ADuckPlayerController::FirstFoundGameRow + Found);
						Next();
					}
				}
				break;
			case 4:
				if (bHost)
				{
					if (GS->StagePhase != EDuckStagePhase::Exploring || Now() - StepTime < 4.) break;
					Shot(TEXT("run"));
				}
				else
				{
					if (Session->GetConnection() != EDuckConnection::Joined)
					{
						FScenario::Check(!PC->IsInParty(), TEXT("no lobby before the connection is live"));
						break;
					}
					if (!PC->IsInLobby() || !PS || PC->ActiveMenuScreen != EDuckMenuScreen::CharacterSelect || !PC->GetPawn()) break;
					PC->PreviewMenuClass(3);
					PC->ConfirmChampion();
				}
				Next();
				break;
			case 5:
				if (!bHost && (!PS || !PS->IsReady() || GS->PlayerArray.Num() != 2)) break;
				if (!bHost) Shot(TEXT("lobby"));
				Next();
				break;
			case 6:
				if (!bHost && (GS->StagePhase != EDuckStagePhase::Exploring || PC->ActiveMenuScreen != EDuckMenuScreen::None || Now() - StepTime < 4.)) break;
				if (!bHost) Shot(TEXT("run"));
				Next();
				break;
			case 7:
				if (Now() - StepTime < (bHost ? 6. : 1.5)) break;
				UE_LOG(LogTemp, Display, TEXT("DuckCoop PASS"));
				FPlatformMisc::RequestExitWithStatus(false, 0);
				return false;
			}
			return true;
		}
	};

	// The guest throws Comet Punch on a slow connection. Both sides must see it go off after the same half second.
	struct FPunchScenario : FLateScenario
	{
		static constexpr int32 Wanted = 5;
		static constexpr double Each = 3.;
		int32 At = 0, Thrown = 0, Good = 0, Pulls = 0;
		bool bCharging = false;
		double Since = 0.;
		FVector Before = FVector::ZeroVector;

		bool Tick()
		{
			if (Now() > Deadline) return Finish(false);
			UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client)) return !(bHost && Step > 3);
			auto* GS = World->GetGameState<ADuckGameState>();
			auto* Local = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
			auto* PS = Local ? Local->GetPlayerState<ADuckPlayerState>() : nullptr;
			if (!GS || !PS) return true;
			if (Step < 2)
			{
				Embark(Local, GS, 0, TEXT("Aegis"));
				return true;
			}
			if (Now() - StepTime < 6.) return true;
			ADuckPlayerController* Guest = bHost ? nullptr : Local;
			if (bHost)
			{
				auto* Director = World->GetAuthGameMode<ADuckGameMode>()->ThreatDirector.Get();
				Director->SetDirectorPaused(true);
				Director->ClearAllNonBossEnemies();
				for (auto It = World->GetPlayerControllerIterator(); It; ++It) if (!It->Get()->IsLocalController()) Guest = Cast<ADuckPlayerController>(It->Get());
				if (!Guest)
				{
					FScenario::Check(Good == Wanted, TEXT("the host sees every punch after half a second"));
					return Finish(true);
				}
			}
			auto* Hero = Cast<ADuckPlayerCharacter>(Guest->GetPawn());
			if (!Hero) return true;
			auto* Move = Hero->GetDuckMovement();
			auto* ASC = Hero->GetDuckASC();
			const FVector Place = Hero->GetActorLocation();
			// Steps that the speed does not explain are corrections from the host.
			if (!Before.IsZero() && FVector::Dist(Place, Before) > FMath::Max<double>(Move->Velocity.Size(), 640.) * .1 + 60.) ++Pulls;
			Before = Place;

			if (Move->IsChargingPunch() && !bCharging) Since = Now();
			if (bCharging && !Move->IsChargingPunch())
			{
				const double Held = Now() - Since;
				const bool bPunch = Move->GetMove() == EDuckMove::Punch;
				// The host hears of both ends over a connection that is not always equally slow.
				Good += bPunch && FMath::Abs(Held - .5) < (bHost ? .12 : .05);
				UE_LOG(LogTemp, Display, TEXT("DuckCoop punch %d: %s after %.3f s, strength %.2f, speed %.0f"), Thrown++, bPunch ? TEXT("thrown") : TEXT("lost"), Held, Move->GetPunchScore(), Move->Velocity.Size());
			}
			bCharging = Move->IsChargingPunch();
			if (bHost)
			{
				if (!bCharging && Move->GetMove() == EDuckMove::None) ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::Cooldown_Special));
				return true;
			}

			// Standing at first, then running back and forth, every other time with a jump
			const double Turn = Now() - StepTime - 6.;
			if (At > 0 && Turn > At * Each) Hero->AddMovementInput(Local->GetControlRotation().Vector().GetSafeNormal2D(), At % 2 ? 1.f : -1.f);
			else if (At > 1) Hero->AddMovementInput(Local->GetControlRotation().Vector().GetSafeNormal2D(), At % 2 ? -1.f : 1.f);
			if (At < Wanted && Turn > At * Each + 1.)
			{
				if (At && At % 2 == 0) Hero->DoDuckJump();
				ASC->AbilityInputTagPressed(DuckTags::Ability_Special);
				ASC->AbilityInputTagReleased(DuckTags::Ability_Special);
				++At;
			}
			if (Turn < Wanted * Each + 1.) return true;
			UE_LOG(LogTemp, Display, TEXT("DuckCoop punches %d of %d, %d pulls, ping %.0f ms"), Good, Wanted, Pulls, PS->GetPingInMilliseconds());
			FScenario::Check(Good == Wanted, TEXT("the guest throws every punch after half a second"));
			FScenario::Check(Pulls == 0, TEXT("the host accepts where the guest flies"));
			return Finish(true);
		}
	};

	// Both players fight without a pause for -DuckSoak=seconds. A frame has to take as long at the end as in the beginning.
	struct FSoakScenario : FLateScenario
	{
		TMap<FName, int32> First;
		double Since = 0., NextPack = 0.;
		uint64 SinceFrame = 0;
		float Early = 0.f;
		int32 Part = 0;
		// The host sends both to the boss island and back, the way the rift does, whatever the guest is doing.
		FVector Home = FVector::ZeroVector, Goal = FVector::ZeroVector;
		double SentAt = 0.;
		int32 Trips = 0, Lost = 0;
		bool bAway = false;
		TArray<TWeakObjectPtr<UNiagaraComponent>> Bursts;
		int32 Endless = 0;
		int32 EarlyEffects = 0, Playing = 0;

		void Travel(UWorld* World)
		{
			const TActorIterator<ADuckWorldBuilder> Land(World);
			if (!Land) return;
			if (SentAt > 0. && Now() - SentAt > 1.5)
			{
				SentAt = 0.;
				for (TActorIterator<ADuckPlayerCharacter> It(World); It; ++It)
				{
					if (It->IsLocallyControlled()) continue;
					const double Off = FVector::Dist2D(It->GetActorLocation(), Goal);
					Lost += Off > 6000.;
					if (Off > 6000.) UE_LOG(LogTemp, Warning, TEXT("DuckCoop soak: the guest was left behind, %.0f m away"), Off / 100.);
				}
			}
			if (SentAt > 0. || Now() - Since < (bAway ? 6. : 3.) || (!bAway && Now() - Since > 5.)) return;
			bAway = !bAway;
			Goal = bAway ? Land->GetIslandEntryPoint(Land->BossArenaCenter) : Home;
			SentAt = Now();
			++Trips;
			for (TActorIterator<ADuckPlayerCharacter> It(World); It; ++It)
			{
				It->GetCharacterMovement()->StopMovementImmediately();
				It->SetActorLocation(Goal, false, nullptr, ETeleportType::TeleportPhysics);
			}
		}

		/** Every effect we have, played once as a burst. None may still run half a minute later. */
		void TryBursts(UWorld* World, const FVector& Place)
		{
			TSet<UNiagaraComponent*> Known;
			for (TObjectIterator<UNiagaraComponent> It; It; ++It) Known.Add(*It);
			for (const TCHAR* Name : {TEXT("ArcaneBoltBurst"), TEXT("CritExplosion"), TEXT("DashBurst"), TEXT("EnemyAura_Cinder"), TEXT("EnemyAura_Jade"), TEXT("EnemyAura_Magma"),
				TEXT("EnemyAura_Void"), TEXT("EnemyAura_Voltaic"), TEXT("FireNovaBurst"), TEXT("FootstepDust"), TEXT("FrostShatterBurst"), TEXT("HitImpact"), TEXT("ItemReceive"),
				TEXT("LightningStrikeBurst"), TEXT("MeteorImpact"), TEXT("ShockwaveBurst"), TEXT("SlashSparks"), TEXT("VoidImplosionBurst"), TEXT("WorldGoldenMotes")})
			{
				const FString Path = FString::Printf(TEXT("/Game/Duck/VFX/NS_%s.NS_%s"), Name, Name);
				ADuckVfxBurst::SpawnNiagaraEffect(World, *Path, Place + FVector(0., 0., 300.));
				ADuckVfxBurst::SpawnColoredNiagaraEffect(World, *Path, Place + FVector(0., 0., 300.), FRotator::ZeroRotator, FVector::OneVector, FLinearColor::White);
			}
			for (TObjectIterator<UNiagaraComponent> It; It; ++It) if (!Known.Contains(*It) && It->GetWorld() == World) Bursts.Add(*It);
		}

		void Measure(UWorld* World)
		{
			if (Part == 1)
			{
				// Pooled ones may have been handed to another burst since, so only the loops count here.
				for (const auto& Burst : Bursts)
				{
					if (!Burst.IsValid() || !Burst->IsActive() || !Burst->GetAsset()) continue;
					const FString Name = Burst->GetAsset()->GetName();
					if (FVector::Dist(Burst->GetComponentLocation(), Home + FVector(0., 0., 300.)) > 1.) continue;
					++Endless;
					UE_LOG(LogTemp, Warning, TEXT("DuckCoop soak: %s never ends"), *Name);
				}
				UE_LOG(LogTemp, Display, TEXT("DuckCoop soak: tried %d bursts, %d never end"), Bursts.Num(), Endless);
			}
			Playing = 0;
			for (TObjectIterator<UNiagaraComponent> It; It; ++It) Playing += It->GetWorld() == World && It->IsRegistered() && It->IsActive();
			if (Part == 1) EarlyEffects = Playing;
			const double Ms = (Now() - Since) * 1000. / FMath::Max<uint64>(1, GFrameCounter - SinceFrame);
			if (Part == 1) Early = Ms;
			TMap<FName, int32> Count;
			for (TObjectIterator<UObject> It; It; ++It) ++Count.FindOrAdd(It->GetClass()->GetFName());
			TArray<TPair<int32, FName>> Grown;
			for (const auto& Pair : Count) Grown.Emplace(Pair.Value - (Part < 2 ? 0 : First.FindRef(Pair.Key)), Pair.Key);
			if (Part == 1) First = Count;
			Grown.Sort([](const auto& A, const auto& B) { return A.Key > B.Key; });
			FString Text;
			for (int32 I = 0; I < 9 && I < Grown.Num(); ++I) Text += FString::Printf(TEXT(" %s %+d"), *Grown[I].Value.ToString(), Grown[I].Key);
			int32 Actors = 0, Effects = 0;
			for (TActorIterator<AActor> It(World); It; ++It) ++Actors;
			for (TActorIterator<ADuckPlayerState> It(World); It; ++It) Effects += It->GetDuckASC()->GetActiveEffects(FGameplayEffectQuery()).Num();
			TMap<FName, int32> ByName;
			for (TObjectIterator<UNiagaraComponent> It; It; ++It) if (It->GetWorld() == World && It->IsRegistered() && It->GetAsset()) ++ByName.FindOrAdd(It->GetAsset()->GetFName());
			ByName.ValueSort([](int32 A, int32 B) { return A > B; });
			FString Vfx;
			for (const auto& Pair : ByName) if (Vfx.Len() < 200) Vfx += FString::Printf(TEXT(" %s %d"), *Pair.Key.ToString(), Pair.Value);
			float Damage = 0.f;
			for (TActorIterator<ADuckPlayerState> It(World); It; ++It) Damage += It->RunStats.DamageDealt;
			UE_LOG(LogTemp, Display, TEXT("DuckCoop soak %d: %.2f ms, %d effects running (game %.2f, render %.2f, GPU %.2f), %.0f damage, %d actors, %d effects on players, VFX:%s, grown:%s"), Part, Ms, Playing,
				FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()), Damage, Actors, Effects, *Vfx, *Text);
			if (FAudioDevice* Audio = World->GetAudioDeviceRaw())
			{
				FAudioThread::RunCommandOnAudioThread([Audio, Number = Part]()
				{
					TMap<FName, int32> Heard;
					for (const FActiveSound* Active : Audio->GetActiveSounds()) if (Active && Active->GetSound()) ++Heard.FindOrAdd(Active->GetSound()->GetFName());
					Heard.ValueSort([](int32 A, int32 B) { return A > B; });
					FString Names;
					for (const auto& Pair : Heard) if (Names.Len() < 300) Names += FString::Printf(TEXT(" %s %d"), *Pair.Key.ToString(), Pair.Value);
					UE_LOG(LogTemp, Display, TEXT("DuckCoop soak %d sounds: %d alive:%s"), Number, Audio->GetActiveSounds().Num(), *Names);
				});
			}
			++Part;
			Since = Now();
			SinceFrame = GFrameCounter;
		}

		bool Tick()
		{
			UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			float Length = 300.f;
			FParse::Value(FCommandLine::Get(), TEXT("DuckSoak="), Length);
			if (Step < 2 && Now() > Deadline) return Finish(false);
			if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client)) return Step < 2 || Finish(true);
			auto* GS = World->GetGameState<ADuckGameState>();
			auto* Local = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
			auto* PS = Local ? Local->GetPlayerState<ADuckPlayerState>() : nullptr;
			if (!GS || !PS) return true;
			if (Step < 2)
			{
				int32 Mine = 1;
				int32 Theirs = 2;
				FParse::Value(FCommandLine::Get(), TEXT("DuckSoakHost="), Mine);
				FParse::Value(FCommandLine::Get(), TEXT("DuckSoakGuest="), Theirs);
				const auto* Registry = UDuckContentRegistry::Get(World);
				if (!Registry) return true;
				if (bHost && Step == 0 && PS->GetSelectedClass() != Registry->GetClassByIndex(Mine)) Local->ServerSelectClassByIndex(Mine);
				else Embark(Local, GS, Theirs, Registry->GetClassByIndex(Theirs)->ClassId);
				return true;
			}
			if (Now() - StepTime < 8. || !Local->GetPawn()) return true;
			if (Since == 0.)
			{
				Since = Now();
				SinceFrame = GFrameCounter;
				Home = Local->GetPawn()->GetActorLocation();
				if (bHost) TryBursts(World, Home);
				// One of everything, as late in a run
				if (bHost) for (TActorIterator<ADuckPlayerState> It(World); It; ++It)
				{
					for (auto* Relic : UDuckContentRegistry::Get(World)->GetAllRelics()) It->GetRelicComponent()->AddRelic(Relic);
				}
			}
			if (Now() - Since > 15.) Measure(World);
			if (bHost)
			{
				auto* Director = World->GetAuthGameMode<ADuckGameMode>()->ThreatDirector.Get();
				Director->SetDirectorPaused(true);
				for (TActorIterator<ADuckPlayerState> It(World); It; ++It)
				{
					auto* ASC = It->GetDuckASC();
					ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), ASC->GetNumericAttribute(UDuckAttributeSet::GetMaxHealthAttribute()));
				}
				Travel(World);
				int32 Foes = 0;
				for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It) ++Foes;
				if (Now() > NextPack && Foes < 12)
				{
					NextPack = Now() + 2.;
					Director->SetDirectorPaused(false);
					Director->SpawnAmbushPack(Local->GetPawn()->GetActorLocation(), 1.f);
					Director->SetDirectorPaused(true);
				}
			}
			// Aim at the nearest foe and keep every button down.
			const AActor* Nearest = nullptr;
			for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
			{
				if (!Nearest || Local->GetPawn()->GetSquaredDistanceTo(*It) < Local->GetPawn()->GetSquaredDistanceTo(Nearest)) Nearest = *It;
			}
			if (Nearest) Local->SetControlRotation((Nearest->GetActorLocation() - Local->PlayerCameraManager->GetCameraLocation()).Rotation());
			for (const FGameplayTag Tag : {FGameplayTag(DuckTags::Ability_Primary), FGameplayTag(DuckTags::Ability_Secondary), FGameplayTag(DuckTags::Ability_Utility), FGameplayTag(DuckTags::Ability_Special)})
			{
				PS->GetDuckASC()->AbilityInputTagPressed(Tag);
				PS->GetDuckASC()->AbilityInputTagReleased(Tag);
			}
			// In circles, with a jump now and then
			if (auto* Hero = Cast<ADuckPlayerCharacter>(Local->GetPawn()))
			{
				Hero->AddMovementInput(FRotator(0., Now() * 60., 0.).Vector(), 1.f);
				if (FMath::Frac(Now() / 3.) < .02) Hero->DoDuckJump();
			}
			if (Now() - StepTime < Length + 8.) return true;
			Measure(World);
			if (!bHost) return Finish(true);
			const bool bSteady = Endless == 0 && Playing <= EarlyEffects * 2 + 20;
			UE_LOG(LogTemp, Display, TEXT("DuckCoop soak over: %.2f ms per frame at first, %d effects at first and %d now, %d trips, the guest was left behind on %d"), Early, EarlyEffects, Playing, Trips, Lost);
			return Finish(bSteady && Lost == 0 && Trips > 2);
		}
	};

	// The guest walks or jumps onto jump pads as Bramble, with a slow connection, and must land where they lead.
	struct FPadScenario : FLateScenario
	{
		struct FTry { FDuckJumpPad Pad; FVector Start; };
		static constexpr int32 Wanted = 6;
		static constexpr double Each = 8.;
		TArray<FTry> Tries;
		int32 At = 0, Flights = 0, Pulls = 0, Good = 0;
		bool bFlying = false, bJumped = false, bWalking = false;
		FVector Before = FVector::ZeroVector;

		/** Both sides build the same land, so they find the same pads and the same ways onto them. */
		void FindTries(const ADuckWorldBuilder& Land)
		{
			for (const FDuckJumpPad& Pad : Land.GetRegion()->Pads)
			{
				for (int32 I = 0; I < 12 && Tries.Num() < Wanted; ++I)
				{
					const FVector Way = FVector(Pad.From - Pad.To).GetSafeNormal2D().RotateAngleAxis((I + 1) / 2 * (I % 2 ? 30. : -30.), FVector::UpVector);
					bool bOpen = true;
					FVector Spot = Pad.From;
					for (double Away = 100.; Away <= 500. && bOpen; Away += 50.)
					{
						Spot = Pad.From + Way * Away;
						Spot.Z = Land.SampleFloorZ(Spot, -10000.f);
						bOpen = FMath::Abs(Spot.Z - Pad.From.Z) < 60. && Land.IsClearOfFoliage(Spot, 130.f) && Land.IsReachable(FVector2D(Spot));
					}
					if (!bOpen) continue;
					Tries.Add({Pad, Spot});
					break;
				}
			}
		}

		bool Tick()
		{
			if (Now() > Deadline) return Finish(false);
			UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client)) return !(bHost && Step > 3);
			auto* GS = World->GetGameState<ADuckGameState>();
			auto* Local = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
			auto* PS = Local ? Local->GetPlayerState<ADuckPlayerState>() : nullptr;
			if (!GS || !PS) return true;
			if (Step < 2)
			{
				Embark(Local, GS, 4, TEXT("VerdantWarden"));
				return true;
			}
			TActorIterator<ADuckWorldBuilder> Land(World);
			if (!Land || !Land->GetRegion() || Now() - StepTime < 4.) return true;
			if (Step == 2)
			{
				FindTries(**Land);
				FScenario::Check(Tries.Num() >= 3, TEXT("jump pads with a way onto them"));
				if (Tries.IsEmpty()) return Finish(false);
				UE_LOG(LogTemp, Display, TEXT("DuckCoop pads %d of %d, ping %.0f ms"), Tries.Num(), Land->GetRegion()->Pads.Num(), PS->GetPingInMilliseconds());
				At = bHost ? INDEX_NONE : 0;
				Step = 3;
				if (bHost) World->GetAuthGameMode<ADuckGameMode>()->ThreatDirector->SetDirectorPaused(true);
				return true;
			}

			if (bHost)
			{
				World->GetAuthGameMode<ADuckGameMode>()->ThreatDirector->ClearAllNonBossEnemies();
				ADuckPlayerController* Guest = nullptr;
				for (auto It = World->GetPlayerControllerIterator(); It; ++It) if (!It->Get()->IsLocalController()) Guest = Cast<ADuckPlayerController>(It->Get());
				if (!Guest) return Finish(At == Tries.Num() - 1);
				const int32 Turn = FMath::Min(Tries.Num() - 1, int32((Now() - StepTime - 4.) / Each));
				if (Turn == At || !Guest->GetPawn()) return true;
				At = Turn;
				auto* Hero = CastChecked<ADuckPlayerCharacter>(Guest->GetPawn());
				Hero->GetDuckMovement()->StopMovementImmediately();
				Hero->SetActorLocation(Tries[At].Start + FVector(0., 0., Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.), false, nullptr, ETeleportType::TeleportPhysics);
				return true;
			}

			auto* Hero = Cast<ADuckPlayerCharacter>(Local->GetPawn());
			if (!Hero) return true;
			auto* Move = Hero->GetDuckMovement();
			const FTry& Try = Tries[At];
			const FVector Feet = Move->GetActorFeetLocation();
			const bool bFly = Move->GetMove() == EDuckMove::Flight;
			if (!bWalking && !Flights)
			{
				bWalking = Move->IsMovingOnGround() && FVector::Dist(Feet, Try.Start) < 60.;
				return true;
			}
			if (bWalking)
			{
				const FVector Way = (Try.Pad.From - Feet).GetSafeNormal2D();
				Hero->AddMovementInput(Way, 1.f);
				// Every other time it jumps onto the pad.
				if (At % 2 && !bJumped && FVector::Dist2D(Feet, Try.Pad.From) < 330.) { bJumped = true; Hero->DoDuckJump(); }
				if (bJumped) Hero->StopJumping();
			}
			if (bFly && !bFlying) { ++Flights; bWalking = false; }
			// The way moved since the last look must fit the speed, or the server has pulled.
			else if (bFlying && FVector::Dist(Feet, Before) > Move->Velocity.Size() * .1 + 60.) ++Pulls;
			bFlying = bFly;
			Before = Feet;
			if (bFly || !Flights || !Move->IsMovingOnGround())
			{
				if (Now() - StepTime - 4. < (At + 1) * Each + 2.) return true;
			}
			const bool bLanded = Flights == 1 && !Pulls && FVector::Dist2D(Feet, Try.Pad.To) < 200. && FMath::Abs(Feet.Z - Try.Pad.To.Z) < 90.;
			UE_LOG(LogTemp, Display, TEXT("DuckCoop pad %d %s: %d flights, %d pulls, ended %.0f beside and %.0f above the goal"), At, At % 2 ? TEXT("jumping") : TEXT("walking"),
				Flights, Pulls, FVector::Dist2D(Feet, Try.Pad.To), Feet.Z - Try.Pad.To.Z);
			Good += bLanded;
			Flights = Pulls = 0;
			bFlying = bJumped = bWalking = false;
			if (++At < Tries.Num()) return true;
			FScenario::Check(Good == Tries.Num(), TEXT("every jump pad carries the guest to its goal"));
			return Finish(true);
		}
	};

	// Deterministic co-op verification of Stages 2-5 bosses, arenas, hazards, crown swap and multi-player targeting.
	struct FBossesScenario : FLateScenario
	{
		struct FBossAccess : ADuckBossCharacter
		{
			static ADuckPlayerCharacter* Focus(const ADuckBossCharacter& Boss) { return (Boss.*(&FBossAccess::GetFocusTarget))(); }
		};

		bool bExtended = false;
		int32 Stage = 2;
		int32 Beat = 0;
		double BeatTime = 0.;
		bool bHostMarked = false, bGuestMarked = false;
		bool bMalcorHitFocus = false, bShadeHitOther = false;
		bool bSawFilm = false;		// Of Malcor's entrance, while the real one was out of sight
		float MinHostMark = 1e9f, MinGuestMark = 1e9f;

		static FString SentinelPath(const TCHAR* Name)
		{
			return FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename())) / Name;
		}
		static void Signal(const TCHAR* Name) { FFileHelper::SaveStringToFile(TEXT("ok"), *SentinelPath(Name)); }
		static bool HasSignal(const TCHAR* Name) { return IFileManager::Get().FileSize(*SentinelPath(Name)) > 0; }

		void SetBeat(int32 Next)
		{
			Beat = Next;
			BeatTime = Now();
		}

		static void ProtectAndPlace(const ADuckWorldBuilder& Land, ADuckPlayerController* Local, ADuckPlayerController* Guest)
		{
			const FVector Floor = Land.BossArenaCenter - FVector(0., 0., 140.);
			auto Put = [](ADuckPlayerController* PC, const FVector& Spot)
			{
				auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
				if (!Hero) return;
				if (auto* ASC = Hero->GetDuckASC())
				{
					if (!ASC->HasMatchingGameplayTag(DuckTags::State_Invulnerable)) ASC->AddLooseGameplayTag(DuckTags::State_Invulnerable);
					ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), ASC->GetNumericAttribute(UDuckAttributeSet::GetMaxHealthAttribute()));
				}
				Hero->GetCharacterMovement()->StopMovementImmediately();
				Hero->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
			};
			Put(Local, Floor + FVector(-1400., -550., 95.));
			Put(Guest, Floor + FVector(-1400., 550., 95.));
		}

		void LaunchStage(UWorld* World, ADuckGameMode* Mode, int32 NextStage)
		{
			TArray<ADuckBossCharacter*> Old;
			for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) Old.Add(*It);
			for (ADuckBossCharacter* Boss : Old) Boss->Destroy();
			Stage = NextStage;
			SetBeat(0);
			bHostMarked = bGuestMarked = false;
			bMalcorHitFocus = bShadeHitOther = false;
			MinHostMark = MinGuestMark = 1e9f;
			Mode->StartStage(NextStage);
			if (Mode->ThreatDirector)
			{
				Mode->ThreatDirector->SetDirectorPaused(true);
				Mode->ThreatDirector->ClearAllNonBossEnemies();
			}
			Mode->ActivateBossPortal();
		}

		bool Tick()
		{
			if (!bExtended)
			{
				bExtended = true;
				Deadline = Now() + 125.;
			}
			if (Now() > Deadline)
			{
				UE_LOG(LogTemp, Error, TEXT("DuckCoop bosses timeout on %s stage %d beat %d step %d"),
					bHost ? TEXT("host") : TEXT("guest"), Stage, Beat, Step);
				return Finish(false);
			}
			UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
			if (!World || World->GetNetMode() != (bHost ? NM_ListenServer : NM_Client)) return !(bHost && Step > 2);
			auto* GS = World->GetGameState<ADuckGameState>();
			auto* Local = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
			auto* PS = Local ? Local->GetPlayerState<ADuckPlayerState>() : nullptr;
			if (!GS || !PS) return true;
			if (Step < 2)
			{
				Embark(Local, GS, 1, TEXT("Strider"));
				return true;
			}
			TActorIterator<ADuckWorldBuilder> LandIt(World);
			ADuckWorldBuilder* Land = LandIt ? *LandIt : nullptr;
			if (!Land || !Land->StageLayoutSeed || !Land->IsShowing(Land->StageLayoutSeed)) return true;

			if (bHost)
			{
				if (Stage == 5 && Beat == 3 && HasSignal(TEXT("guest-s5-done"))) return Finish(true);
				auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
				ADuckPlayerController* Guest = nullptr;
				for (auto It = World->GetPlayerControllerIterator(); It; ++It)
					if (!It->Get()->IsLocalController()) Guest = Cast<ADuckPlayerController>(It->Get());
				if (!Mode || !Local->GetPawn() || !Guest || !Guest->GetPawn()) return true;

				if (Step == 2)
				{
					ProtectAndPlace(*Land, Local, Guest);
					LaunchStage(World, Mode, 2);
					Step = 3;
					return true;
				}
				if (GS->StageIndex != Stage || GS->StagePhase != EDuckStagePhase::BossFight) return true;
				auto* HostHero = Cast<ADuckPlayerCharacter>(Local->GetPawn());
				auto* GuestHero = Cast<ADuckPlayerCharacter>(Guest->GetPawn());
				if (!HostHero || !GuestHero || HostHero->IsDead() || GuestHero->IsDead()) return true;

				if (Stage == 2)
				{
					TActorIterator<ADuckGlacierRook> RookIt(World);
					ADuckGlacierRook* Rook = RookIt ? *RookIt : nullptr;
					if (!Rook) return true;
					if (Beat == 0)
					{
						ProtectAndPlace(*Land, Local, Guest);
						FScenario::Check(Rook->ForceAttack(int32(EDuckRookAttack::Spit)), TEXT("Host forces Rook Spit"));
						SetBeat(1);
					}
					else if (Beat == 1)
					{
						const FVector HostPos = HostHero->GetActorLocation();
						const FVector GuestPos = GuestHero->GetActorLocation();
						for (TActorIterator<ADuckFoxMark> It(World); It; ++It)
						{
							if (It->GetOwner() != Rook) continue;
							const float DHost = float(FVector::Dist2D(It->GetActorLocation(), HostPos));
							const float DGuest = float(FVector::Dist2D(It->GetActorLocation(), GuestPos));
							MinHostMark = FMath::Min(MinHostMark, DHost);
							MinGuestMark = FMath::Min(MinGuestMark, DGuest);
							bHostMarked |= DHost < 500.f;
							bGuestMarked |= DGuest < 500.f;
						}
						if ((bHostMarked && bGuestMarked) || Now() - BeatTime > 2.4)
						{
							UE_LOG(LogTemp, Display, TEXT("DuckCoop boss stage 2 spit min dist host=%.0f guest=%.0f"), MinHostMark, MinGuestMark);
							FScenario::Check(MinHostMark < 500.f && MinGuestMark < 500.f, TEXT("Rook Spit marks both host and guest"));
							Rook->ForcePhase(2);
							SetBeat(2);
						}
					}
					else if (Beat == 2 && Rook->BossPhase == 2)
					{
						Rook->ForcePhase(3);
						SetBeat(3);
					}
					else if (Beat == 3 && HasSignal(TEXT("guest-s2-done")))
					{
						LaunchStage(World, Mode, 3);
					}
				}
				else if (Stage == 3)
				{
					TActorIterator<ADuckEclipseVeil> VeilIt(World);
					ADuckEclipseVeil* Veil = VeilIt ? *VeilIt : nullptr;
					if (!Veil) return true;
					if (Beat == 0)
					{
						ProtectAndPlace(*Land, Local, Guest);
						Veil->ForcePhase(2);
						SetBeat(1);
					}
					else if (Beat == 1 && HasSignal(TEXT("guest-s3-act1")))
					{
						Veil->ForcePhase(3);
						SetBeat(2);
					}
					else if (Beat == 2 && HasSignal(TEXT("guest-s3-done")))
					{
						LaunchStage(World, Mode, 4);
					}
				}
				else if (Stage == 4)
				{
					TActorIterator<ADuckCalderaKing> KingIt(World);
					ADuckCalderaKing* Caldera = KingIt ? *KingIt : nullptr;
					if (!Caldera) return true;
					if (Beat == 0)
					{
						ProtectAndPlace(*Land, Local, Guest);
						FScenario::Check(Caldera->ForceAttack(int32(EDuckKingAttack::Boulders)), TEXT("Host forces Caldera Boulders"));
						SetBeat(1);
					}
					else if (Beat == 1 && (HasSignal(TEXT("guest-s4-boulder")) || Now() - BeatTime > 5.))
					{
						FScenario::Check(HasSignal(TEXT("guest-s4-boulder")), TEXT("Guest observed replicated Caldera boulder"));
						Caldera->ForcePhase(2);
						SetBeat(2);
					}
					else if (Beat == 2 && Caldera->BossPhase == 2)
					{
						Caldera->ForcePhase(3);
						SetBeat(3);
					}
					else if (Beat == 3 && HasSignal(TEXT("guest-s4-done")))
					{
						LaunchStage(World, Mode, 5);
					}
				}
				else if (Stage == 5)
				{
					TActorIterator<ADuckCrowKing> KingIt(World);
					ADuckCrowKing* Malcor = KingIt ? *KingIt : nullptr;
					if (!Malcor) return true;
					bSawFilm |= Local->GetBossFilm() && Malcor->IsHeld() && Malcor->IsBurrowed();
					if (Malcor->IsHeld()) return true;
					if (Beat == 0)
					{
						FScenario::Check(bSawFilm, TEXT("Host sees Malcor come down from his throne"));
						ProtectAndPlace(*Land, Local, Guest);
						Malcor->ForcePhase(3);
						SetBeat(1);
					}
					else if (Beat == 1 && Malcor->BossPhase == 3 && Malcor->GetShade())
					{
						const ADuckPlayerCharacter* Focus = FBossAccess::Focus(*Malcor);
						const ADuckPlayerCharacter* Other = Focus == HostHero ? GuestHero : HostHero;
						for (TActorIterator<ADuckFoxMark> It(World); It; ++It)
						{
							if (It->GetOwner() != Malcor) continue;
							if (It->Shape == EDuckFoxMarkShape::Fan && Focus)
							{
								const FVector ToFocus = Focus->GetActorLocation() - It->GetActorLocation();
								if (ToFocus.Size2D() < 900. && FVector::DotProduct(ToFocus.GetSafeNormal2D(), It->GetActorForwardVector()) > .85)
									bMalcorHitFocus = true;
							}
							else if (It->Shape == EDuckFoxMarkShape::Lane && It->Length > 1000.f && Other)
							{
								const FVector A = It->GetActorLocation();
								const FVector B = A + It->GetActorForwardVector() * It->Length;
								const FVector Near = FMath::ClosestPointOnSegment(
									FVector(Other->GetActorLocation().X, Other->GetActorLocation().Y, 0.),
									FVector(A.X, A.Y, 0.), FVector(B.X, B.Y, 0.));
								if (FVector::Dist2D(Other->GetActorLocation(), Near) < 300.) bShadeHitOther = true;
							}
						}
						if (HasSignal(TEXT("guest-s5-p3")) && ((bMalcorHitFocus && bShadeHitOther) || Now() - BeatTime > 7.5))
						{
							UE_LOG(LogTemp, Display, TEXT("DuckCoop boss stage 5 pincer malcor=%d shade=%d"), bMalcorHitFocus, bShadeHitOther);
							FScenario::Check(bMalcorHitFocus && bShadeHitOther, TEXT("Malcor and Shade target different players during Pincer"));
							FScenario::Check(Malcor->ForceAttack(int32(ECrowAttack::Swap)), TEXT("Host forces Malcor Swap"));
							SetBeat(2);
						}
					}
					else if (Beat == 2 && HasSignal(TEXT("guest-s5-swap")))
					{
						Malcor->ForcePhase(4);
						SetBeat(3);
					}
					else if (Beat == 3 && HasSignal(TEXT("guest-s5-done")))
					{
						return Finish(true);
					}
				}
				return true;
			}

			// Guest verification
			if (!Local->GetPawn()) return true;
			if (Step == 2)
			{
				Stage = 2;
				SetBeat(0);
				Step = 3;
				return true;
			}
			if (GS->StageIndex != Stage || GS->StagePhase != EDuckStagePhase::BossFight) return true;
			const FVector Floor = Land->BossArenaCenter - FVector(0., 0., 140.);

			if (Stage == 2)
			{
				TActorIterator<ADuckGlacierRook> RookIt(World);
				ADuckGlacierRook* Rook = RookIt ? *RookIt : nullptr;
				if (!Rook || Rook->BossPhase != 3 || Land->GetArenaAct() != 2) return true;
				const UDuckBossBody* Body = Rook->GetBody();
				const int32 ChestIdx = Body ? Body->FindJoint(TEXT("Chest")) : INDEX_NONE;
				const UStaticMeshComponent* Chest = Body ? Body->GetPart(ChestIdx) : nullptr;
				FScenario::Check(Body && !Body->IsGone() && Chest && Chest->GetStaticMesh() && Body->GetPose() <= uint8(EDuckRookPose::Death),
					TEXT("Stage 2 Rook body mesh and pose valid on guest"));
				FScenario::Check(FMath::IsNearlyEqual(Rook->GetCapsuleComponent()->GetUnscaledCapsuleRadius(), UDuckRookBody::KnightRadius, 1.f),
					TEXT("Stage 2 Rook transitioned to Knight capsule on guest"));
				UE_LOG(LogTemp, Display, TEXT("DuckCoop boss stage 2 guest ok"));
				Signal(TEXT("guest-s2-done"));
				Stage = 3;
				SetBeat(0);
			}
			else if (Stage == 3)
			{
				TActorIterator<ADuckEclipseVeil> VeilIt(World);
				ADuckEclipseVeil* Veil = VeilIt ? *VeilIt : nullptr;
				if (!Veil) return true;
				if (Beat == 0 && Land->GetArenaAct() == 1)
				{
					FScenario::Check(Land->IsInLight(Floor + FVector(700., 700., 0.)), TEXT("Stage 3 Act 1 (+700,+700) lit on guest"));
					FScenario::Check(!Land->IsInLight(Floor + FVector(700., -700., 0.)), TEXT("Stage 3 Act 1 (+700,-700) dark on guest"));
					FScenario::Check(Land->IsInLight(Floor + FVector(-700., -700., 0.)), TEXT("Stage 3 Act 1 (-700,-700) lit on guest"));
					FScenario::Check(!Land->IsInLight(Floor + FVector(-700., 700., 0.)), TEXT("Stage 3 Act 1 (-700,+700) dark on guest"));
					Signal(TEXT("guest-s3-act1"));
					SetBeat(1);
				}
				else if (Beat == 1 && Veil->BossPhase == 3 && Land->GetArenaAct() == 2)
				{
					FScenario::Check(!Land->IsInLight(Floor), TEXT("Stage 3 Act 2 center dark on guest"));
					const TArray<FVector> Pools = Land->GetLightPools();
					FScenario::Check(Pools.Num() == 3, TEXT("Stage 3 Act 2 has 3 light pools on guest"));
					for (const FVector& Pool : Pools)
						FScenario::Check(Land->IsInLight(Pool), TEXT("Stage 3 Act 2 light pool lit on guest"));
					UE_LOG(LogTemp, Display, TEXT("DuckCoop boss stage 3 guest ok"));
					Signal(TEXT("guest-s3-done"));
					Stage = 4;
					SetBeat(0);
				}
			}
			else if (Stage == 4)
			{
				TActorIterator<ADuckCalderaKing> KingIt(World);
				ADuckCalderaKing* Caldera = KingIt ? *KingIt : nullptr;
				if (!Caldera) return true;
				if (Beat == 0)
				{
					for (TActorIterator<ADuckBossBlock> It(World); It; ++It)
					{
						if (It->GetKind() != EDuckBossBlock::Boulder) continue;
						Signal(TEXT("guest-s4-boulder"));
						SetBeat(1);
						break;
					}
				}
				else if (Beat == 1 && Caldera->BossPhase == 3 && Land->GetArenaAct() == 2)
				{
					SetBeat(2);
				}
				else if (Beat == 2)
				{
					const FVector ChannelPoint = Floor + FRotator(0., 45., 0.).Vector() * 1500. + FVector(0., 0., -70.);
					if (!Land->IsArenaDeadly(ChannelPoint) && Now() - BeatTime <= 3.8) return true;
					FScenario::Check(Caldera->GetBody() && !Caldera->GetBody()->IsGone(), TEXT("Stage 4 Caldera body valid on guest"));
					FScenario::Check(Land->IsArenaDeadly(ChannelPoint), TEXT("Stage 4 sunken channel deadly on guest"));
					FScenario::Check(!Land->IsArenaDeadly(Floor), TEXT("Stage 4 floor center safe on guest"));
					UE_LOG(LogTemp, Display, TEXT("DuckCoop boss stage 4 guest ok"));
					Signal(TEXT("guest-s4-done"));
					Stage = 5;
					SetBeat(0);
				}
			}
			else if (Stage == 5)
			{
				TActorIterator<ADuckCrowKing> KingIt(World);
				ADuckCrowKing* Malcor = KingIt ? *KingIt : nullptr;
				TActorIterator<ADuckCrowShade> ShadeIt(World);
				ADuckCrowShade* Shade = ShadeIt ? *ShadeIt : nullptr;
				const FVector OutsideStorm = Floor + FVector(4500., 0., 0.);
				bSawFilm |= Local->GetBossFilm() && Malcor && Malcor->IsBurrowed();
				if (Beat == 0 && Malcor && Malcor->BossPhase == 3 && Land->GetArenaAct() == 2 && Shade && Malcor->GetCrowned() == Malcor)
				{
					FScenario::Check(bSawFilm, TEXT("Guest sees Malcor come down from his throne"));
					FScenario::Check(!Local->GetBossFilm() && !Malcor->IsBurrowed(), TEXT("The film is over for the guest and Malcor is there"));
					SetBeat(1);
				}
				else if (Beat == 1)
				{
					const bool bStormReady = Land->IsArenaDeadly(OutsideStorm)
						&& Shade && Shade->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable);
					if (!bStormReady && Now() - BeatTime <= 3.8) return true;
					FScenario::Check(Land->IsArenaDeadly(OutsideStorm), TEXT("Stage 5 outside storm deadly on guest"));
					FScenario::Check(!Land->IsArenaDeadly(Floor), TEXT("Stage 5 center safe on guest"));
					FScenario::Check(Shade && Shade->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable),
						TEXT("Stage 5 uncrowned shade is invulnerable on guest"));
					Signal(TEXT("guest-s5-p3"));
					SetBeat(2);
				}
				else if (Beat == 2)
				{
					const bool bSwapped = Malcor && Shade && Malcor->GetCrowned() == Shade
						&& Malcor->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable)
						&& !Shade->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Invulnerable);
					if (!bSwapped && Now() - BeatTime <= 8.) return true;
					FScenario::Check(Malcor && Shade && Malcor->GetCrowned() == Shade, TEXT("Stage 5 crown swapped to shade on guest"));
					FScenario::Check(bSwapped, TEXT("Stage 5 invulnerability flipped after Swap on guest"));
					Signal(TEXT("guest-s5-swap"));
					SetBeat(3);
				}
				else if (Beat == 3)
				{
					TActorIterator<ADuckCrowDawn> DawnIt(World);
					ADuckCrowDawn* Dawn = DawnIt ? *DawnIt : nullptr;
					if (!Malcor || Malcor->BossPhase != 4 || Land->GetArenaAct() != 3 || !Dawn || Dawn->Lit <= 0) return true;
					FScenario::Check(!Land->IsArenaDeadly(OutsideStorm), TEXT("Stage 5 Act 3 storm cleared on guest"));
					UE_LOG(LogTemp, Display, TEXT("DuckCoop boss stage 5 guest ok"));
					Signal(TEXT("guest-s5-done"));
					return Finish(true);
				}
			}
			return true;
		}
	};

	static FAutoConsoleCommand Start(TEXT("Duck.CoopQA"), TEXT("Local co-op smoke test via Tools/qa/coop.py"),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			if (GIsEditor || !FParse::Param(FCommandLine::Get(), TEXT("DuckCoopQA"))) return;
			const bool bHost = FParse::Param(FCommandLine::Get(), TEXT("DuckCoopHost"));
			if (FParse::Param(FCommandLine::Get(), TEXT("DuckCoopMenu")))
			{
				FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
					[Scenario = FMenuScenario{bHost}](float) mutable { return Scenario.Tick(); });
			}
			else if (FParse::Param(FCommandLine::Get(), TEXT("DuckCoopLate")))
			{
				FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
					[Scenario = FLateScenario{bHost}](float) mutable { return Scenario.Tick(); });
			}
			else if (FParse::Param(FCommandLine::Get(), TEXT("DuckCoopPads")))
			{
				FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
					[Scenario = FPadScenario{{bHost}}](float) mutable { return Scenario.Tick(); });
			}
			else if (FParse::Param(FCommandLine::Get(), TEXT("DuckCoopSoak")))
			{
				FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
					[Scenario = FSoakScenario{{bHost}}](float) mutable { return Scenario.Tick(); });
			}
			else if (FParse::Param(FCommandLine::Get(), TEXT("DuckCoopPunch")))
			{
				FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
					[Scenario = FPunchScenario{{bHost}}](float) mutable { return Scenario.Tick(); });
			}
			else if (FParse::Param(FCommandLine::Get(), TEXT("DuckCoopHaven")))
			{
				FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
					[Scenario = FHavenScenario{{bHost}}](float) mutable { return Scenario.Tick(); });
			}
			else if (FParse::Param(FCommandLine::Get(), TEXT("DuckCoopBosses")))
			{
				FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
					[Scenario = FBossesScenario{{bHost}}](float) mutable { return Scenario.Tick(); });
			}
			else FTSTicker::GetCoreTicker().AddTicker(TEXT("DuckCoop"), 0.f,
				[Scenario = FScenario{bHost}](float) mutable { return Scenario.Tick(); });
			UE_LOG(LogTemp, Display, TEXT("DuckCoop ready"));
		}));
}
#endif
