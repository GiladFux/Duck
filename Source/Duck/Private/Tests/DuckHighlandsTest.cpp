#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckProjectile.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DuckBalance.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Items/DuckItemData.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckRelicData.h"
#include "UObject/UnrealType.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/BodySetup.h"
#include "Stage/DuckHighlandPaths.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "World/DuckRiskShrine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckHighlandsTest, "Duck.Highlands.Opening",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

// Dedicated game only. Exercise equipment after the normal run captures and stage checks.
static void CheckDuckEquipment(FAutomationTestBase& Test, ADuckGameMode& Mode)
{
	UWorld* World = Mode.GetWorld();
	const auto* Registry = UDuckContentRegistry::Get(World);
	auto* PC = World->GetFirstPlayerController();
	auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!Registry || !PS || !PC->GetPawn() || Registry->GetAllEnemies().IsEmpty())
	{
		Test.AddError(TEXT("Missing equipment test context"));
		return;
	}
	auto* Inv = PS->GetInventoryComponent();
	auto* ASC = PS->GetDuckASC();
	auto* Relics = PS->GetRelicComponent();
	Mode.ThreatDirector->ClearAllNonBossEnemies();
	Relics->ClearRelics();
	Inv->ResetActiveItemCooldown();
	for (auto* Gear : Registry->GetAllItems())
	{
		if (Gear->ItemId != TEXT("StormcallerBell")) continue;
		Inv->SetActiveItem(Gear);
		Test.TestFalse(TEXT("Empty Bell cast refused"), Inv->UseActiveItem());
		Test.TestEqual(TEXT("Empty Bell keeps cooldown ready"), Inv->GetActiveItemCooldownRemaining(), 0.f);
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	TArray<ADuckEnemyCharacter*> Targets;
	for (float Distance : {200.f, 400.f, 600.f, 1500.f})
	{
		const FVector Point = PC->GetPawn()->GetActorLocation() + PC->GetPawn()->GetActorForwardVector() * Distance;
		auto* Target = World->SpawnActor<ADuckEnemyCharacter>(Point, FRotator::ZeroRotator, Params);
		if (!Test.TestNotNull(TEXT("Equipment target"), Target)) return;
		Target->InitializeEnemy(Registry->GetAllEnemies()[0], 100.f);
		Targets.Add(Target);
	}
	auto Hit = [&](int32 Index, FGameplayTag Tag = DuckTags::Event_Combat_OnHit)
	{
		FGameplayEventData Event;
		Event.EventTag = Tag;
		Event.Instigator = PC->GetPawn();
		Event.Target = Targets[Index];
		ASC->HandleGameplayEvent(Event.EventTag, &Event);
	};
	auto Health = [&]() { return Targets[1]->GetDuckAttributeSet()->GetHealth(); };
	for (auto* Relic : Registry->GetAllRelics())
	{
		const bool bCoil = Relic->RelicId == TEXT("VoltCoil");
		if (!bCoil && Relic->RelicId != TEXT("SunfireLantern")) continue;
		Relics->AddRelic(Relic, 1);
		const float Before = Health();
		Hit(bCoil ? 0 : 1);
		if (!bCoil) Hit(1);
		Test.TestEqual(TEXT("Incomplete combo deals no bonus damage"), Health(), Before);
		Hit(bCoil ? 2 : 1);
		Test.TestTrue(Relic->RelicId.ToString() + TEXT(" damages middle target"), Health() < Before);
		Relics->ClearRelics();
	}
	int32 Tested = 0;
	for (auto* Relic : Registry->GetAllRelics())
	{
		if (Relic->Procs.IsEmpty()) continue;
		const auto Type = Relic->Procs[0].ProcType;
		if (Type != EDuckRelicProcType::Undertow && Type != EDuckRelicProcType::DistantBounty &&
			Type != EDuckRelicProcType::BorrowedTime && Type != EDuckRelicProcType::AirRebound) continue;
		Test.TestTrue(Relic->RelicId.ToString() + TEXT(" has a replicated asset"), Relic->IsAsset());
		Relics->AddRelic(Relic, 2);
		if (Type == EDuckRelicProcType::DistantBounty)
		{
			const int32 Gold = Inv->Gold;
			Hit(0, DuckTags::Event_Combat_OnKill);
			Test.TestEqual(TEXT("No close bounty"), Inv->Gold, Gold);
			Hit(3, DuckTags::Event_Combat_OnKill);
			Test.TestEqual(TEXT("Distant bounty with two coins"), Inv->Gold, Gold + 6);
		}
		else if (Type == EDuckRelicProcType::BorrowedTime)
		{
			Inv->ActiveItemReadyTime = World->GetTimeSeconds() + 10.;
			Hit(3, DuckTags::Event_Combat_OnCrit);
			Test.TestEqual(TEXT("No distant refund"), Inv->GetActiveItemCooldownRemaining(), 10.f);
			Hit(0, DuckTags::Event_Combat_OnCrit);
			Hit(0, DuckTags::Event_Combat_OnCrit);
			Test.TestEqual(TEXT("One refund with two pearls"), Inv->GetActiveItemCooldownRemaining(), 7.f);
		}
		else if (Type == EDuckRelicProcType::Undertow)
		{
			Hit(0, DuckTags::Event_Combat_OnDodge);
			Test.TestTrue(TEXT("Comb stuns near targets"), Targets[0]->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Stunned));
			Test.TestFalse(TEXT("Comb excludes distant targets"), Targets[3]->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Stunned));
		}
		else
		{
			auto* Movement = PC->GetCharacter()->GetCharacterMovement();
			Movement->SetMovementMode(MOVE_Falling);
			Movement->Velocity.Z = -100.;
			Hit(0);
			Test.TestTrue(TEXT("Kite rebounds on descending hit"), Movement->HandlePendingLaunch() && Movement->Velocity.Z > 0.);
		}
		Relics->ClearRelics();
		++Tested;
	}
	Test.TestEqual(TEXT("New relic effects exercised"), Tested, 4);
	auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
	if (!Test.TestNotNull(TEXT("Relic test hero"), Hero)) return;
	auto Damaged = [&]()
	{
		FGameplayEventData Event;
		Event.EventTag = DuckTags::Event_Combat_OnDamaged;
		Event.Instigator = Targets[1];
		Event.Target = Hero;
		Event.EventMagnitude = 20.f;
		ASC->HandleGameplayEvent(Event.EventTag, &Event);
	};
	for (FName Id : {FName("GaleFan"), FName("GlassCrown"), FName("SpringDrum"), FName("AnchorBell"), FName("BriarMirror")})
	{
		const auto& All = Registry->GetAllRelics();
		const auto* Entry = All.FindByPredicate([Id](const UDuckRelicData* Data) { return Data && Data->RelicId == Id; });
		if (!Test.TestTrue(Id.ToString() + TEXT(" has a replicated asset"), Entry && (*Entry)->IsAsset())) continue;
		Relics->AddRelic(*Entry, 2);
		if (Id == TEXT("GaleFan"))
		{
			auto Shot = [&](float Height, bool bFriendly)
			{
				auto* Bolt = World->SpawnActor<ADuckProjectile>(Hero->GetActorLocation() + FVector::UpVector * Height, FRotator::ZeroRotator, Params);
				if (Bolt) Bolt->bFriendlyToPlayers = bFriendly;
				return Bolt;
			};
			auto* NearBolt = Shot(450.f, false);
			auto* FarBolt = Shot(550.f, false);
			auto* AllyBolt = Shot(300.f, true);
			Test.TestTrue(TEXT("Fan test bolts spawned"), IsValid(NearBolt) && IsValid(FarBolt) && IsValid(AllyBolt));
			Hit(0, DuckTags::Event_Combat_OnDodge);
			Test.TestFalse(TEXT("Second fan reaches 4.5 m"), IsValid(NearBolt));
			Test.TestTrue(TEXT("Fan spares distant and friendly shots"), IsValid(FarBolt) && IsValid(AllyBolt));
			for (auto* Bolt : {NearBolt, FarBolt, AllyBolt}) if (IsValid(Bolt)) Bolt->Destroy();
		}
		else if (Id == TEXT("GlassCrown"))
		{
			const auto* Stats = PS->GetDuckAttributeSet();
			const float SavedHealth = Stats->GetHealth();
			const FGameplayTag Tag = DuckTags::State_Invulnerable;
			ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(Tag));
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
			Damaged();
			Test.TestFalse(TEXT("Crown waits at full HP"), ASC->HasMatchingGameplayTag(Tag));
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth() * 0.25f);
			Damaged();
			float Remaining = 0.f, Duration = 0.f;
			Test.TestTrue(TEXT("Two crowns protect for 2s at quarter HP"),
				ASC->GetCooldownRemainingForTag(Tag, Remaining, Duration) && FMath::IsNearlyEqual(Duration, 2.f));
			ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(Tag));
			Damaged();
			Test.TestFalse(TEXT("Crown cooldown outlasts protection"), ASC->HasMatchingGameplayTag(Tag));
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), SavedHealth);
		}
		else if (Id == TEXT("SpringDrum"))
		{
			Hero->RefillDashCharges();
			Hero->ConsumeDashCharge();
			const float Before = Hero->GetDashRechargeRemaining();
			Hit(3, DuckTags::Event_Combat_OnKill);
			Test.TestEqual(TEXT("Distant kill leaves dash timer alone"), Hero->GetDashRechargeRemaining(), Before);
			Hit(0, DuckTags::Event_Combat_OnKill);
			Test.TestTrue(TEXT("Two drums refund 1.2s on close kill"),
				FMath::IsNearlyEqual(Hero->GetDashRechargeRemaining(), FMath::Max(0.f, Before - 1.2f)));
			Hero->RefillDashCharges();
		}
		else if (Id == TEXT("AnchorBell"))
		{
			Hit(0, DuckTags::Event_Combat_OnCrit);
			auto* Move = Targets[3]->GetCharacterMovement();
			const FVector TowardHero = (Hero->GetActorLocation() - Targets[3]->GetActorLocation()).GetSafeNormal2D();
			Hit(3, DuckTags::Event_Combat_OnCrit);
			Test.TestTrue(TEXT("Distant crit reels target toward two bells"),
				Move->HandlePendingLaunch() && FMath::IsNearlyEqual(FVector::DotProduct(Move->Velocity, TowardHero), 1500., 0.1));
			Hit(3, DuckTags::Event_Combat_OnCrit);
			Test.TestFalse(TEXT("Bell cooldown blocks repeat pull"), Move->HandlePendingLaunch());
		}
		else if (Id == TEXT("BriarMirror"))
		{
			const float Before = Health();
			Damaged();
			const float After = Health();
			Test.TestTrue(TEXT("Two mirrors reflect at least 225% to attacker"), Before - After >= 45.f);
			Damaged();
			Test.TestEqual(TEXT("Mirror cooldown blocks repeat reflection"), Health(), After);
		}
		Relics->ClearRelics();
	}
	int32 Activated = 0;
	for (auto* Gear : Registry->GetAllItems())
	{
		if (Gear->Category != EDuckItemCategory::Consumable) continue;
		Inv->ResetActiveItemCooldown();
		Inv->SetActiveItem(Gear);
		const float Before = Health();
		if (Test.TestTrue(Gear->ItemId.ToString() + TEXT(" activates"), Inv->UseActiveItem())) ++Activated;
		Test.TestFalse(TEXT("Cooldown prevents repeat use"), Inv->UseActiveItem());
		if (Gear->ActiveEffect != EDuckActiveItemEffect::StandardBuff)
			Test.TestTrue(Gear->ItemId.ToString() + TEXT(" hits the lane"), Health() < Before);
	}
	Test.TestEqual(TEXT("Active equipment exercised"), Activated, 6);
}

bool FDuckHighlandsTest::RunTest(const FString& Parameters)
{
	using namespace DuckStageLandmarks;

	// Layout regeneration destroys run loot. Only operate in a dedicated game process.
	FString Run;
	FGuid Id;
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone ||
		World->GetPackage()->GetName() != TEXT("/Game/Duck/Maps/L_DuckArena") ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) ||
		!FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Run Tools/qa/highlands.py in a fresh standalone Duck game."));
		return false;
	}

	ADuckGameMode* Mode = World->GetAuthGameMode<ADuckGameMode>();
	ADuckGameState* State = World->GetGameState<ADuckGameState>();
	ADuckWorldBuilder* Builder = nullptr;
	for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It)
	{
		if (Mode && Mode->GetWorldBuilder() == *It) Builder = *It;
	}
	if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Game state"), State) ||
		!TestNotNull(TEXT("World builder"), Builder) ||
		!TestTrue(TEXT("Fresh menu"), State->StagePhase == EDuckStagePhase::MainMenu))
	{
		return false;
	}

	// Cross-check the actual component (including its fallback path) with the staged GLB.
	const UStaticMesh* Mesh = Builder->WatchtowersISM ? Builder->WatchtowersISM->GetStaticMesh() : nullptr;
	if (!TestNotNull(TEXT("Watchtower mesh"), Mesh)) return false;
	TestEqual(TEXT("Belfry package"), Mesh->GetPackage()->GetName(), FString(TEXT("/Game/Duck/Meshes/SM_Belfry")));
	TestTrue(TEXT("Belfry complex collision"), Mesh->GetBodySetup() &&
		Mesh->GetBodySetup()->CollisionTraceFlag == CTF_UseComplexAsSimple);
	const FVector Size = Mesh->GetBounds().BoxExtent * 2.;
	AddInfo(FString::Printf(TEXT("BelfryCm %.4f %.4f %.4f"), Size.X, Size.Y, Size.Z));
	for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
	{
		const FString Key = Slot.ImportedMaterialSlotName.ToString();
		AddInfo(TEXT("BelfrySlot ") + Key);
		TestEqual(*Key, Slot.MaterialInterface ? Slot.MaterialInterface->GetPackage()->GetName() : FString(),
			TEXT("/Game/Duck/Materials/Highlands/MI_") + Key.RightChop(2));
	}

	// Stage 2 admits every journey. Stage 1 must fold the last four slots back
	// to the first four. Finish on seed 32 so Embark reuses that menu world.
	if (!TestEqual(TEXT("Journey count"), int32(UE_ARRAY_COUNT(Journeys)), 16) ||
		!TestEqual(TEXT("Opening count"), OpeningCount, 4)) return false;
	for (int32 Step = 0; Step < 20; ++Step)
	{
		const int32 Stage = Step < 16 ? 2 : 1;
		const int32 Slot = Step < 16 ? Step : 19 - Step;
		const int32 Seed = (Stage == 2 ? 16 : 44) + Slot;
		const FJourney Journey = Journeys[Slot];
		const FString Label = FString::Printf(TEXT("Stage %d seed %d"), Stage, Seed);
		if (!TestTrue(*(Label + TEXT(" valid endpoints")), Journey.Start >= 0 && Journey.Start < NumClearings &&
			Journey.Rift >= 0 && Journey.Rift < NumClearings && Journey.Start != Journey.Rift)) return false;
		int32 Node = Journey.Start;
		for (const FRoad* Road : RouteToRift(Journey.Start, Journey.Rift))
		{
			if (!TestTrue(*(Label + TEXT(" continuous route")), Node == Road->A || Node == Road->B)) return false;
			Node = Node == Road->A ? Road->B : Road->A;
		}
		if (!TestEqual(*(Label + TEXT(" reaches rift")), Node, Journey.Rift)) return false;
		Builder->GenerateStageLayout(Stage, Seed);
		ADuckBossPortal* Portal = Builder->StageBossPortal;
		if (!TestNotNull(*(Label + TEXT(" rift")), Portal)) return false;
		TestEqual(*(Label + TEXT(" encoded seed")), Builder->StageLayoutSeed, (Stage == 2 ? 16 : 32) + Slot);
		TestTrue(*(Label + TEXT(" active boss rift")), Portal->bPortalActive && Portal->PortalMode == EDuckPortalMode::EnterBossArena);
		auto CheckGround = [&](const TCHAR* Kind, int32 Index, FVector Location, double Height)
		{
			const FVector2D XY = Clearings[Index];
			const float Z = Builder->SampleGroundZ(XY, -1000.f);
			TestTrue(*(Label + Kind), Z >= ADuckWorldBuilder::MinLandZ && Location.Equals(FVector(XY, Z + Height), 1.));
		};
		CheckGround(TEXT(" spawn"), Journey.Start, Builder->StageSpawnCenter, 115.);
		CheckGround(TEXT(" portal"), Journey.Rift, Portal->GetActorLocation(), 0.);

		int32 Chests = 0, Vaults = 0, Shrines = 0, Equipment = 0;
		for (TActorIterator<ADuckLootChest> It(World); It; ++It)
		{
			++Chests;
			if (It->bGuaranteedRareOrBetter) ++Vaults;
			if (It->bEquipmentChest)
			{
				++Equipment;
				TestFalse(TEXT("Vault excluded from equipment pool"), It->bGuaranteedRareOrBetter);
				TestEqual(TEXT("Equipment chest base"), GetNameSafe(It->BaseMesh->GetStaticMesh()), FString(TEXT("SM_EquipmentChest_Base")));
				TestEqual(TEXT("Equipment chest lid"), GetNameSafe(It->LidMesh->GetStaticMesh()), FString(TEXT("SM_EquipmentChest_Lid")));
			}
		}
		AddInfo(FString::Printf(TEXT("Equipment chests %d of %d"), Equipment, Chests));
		const float Expected = FMath::Min(float(Chests - Vaults), Chests * DuckBalance::EquipmentChestFraction());
		TestTrue(TEXT("Equipment share rounded to whole chests"), Equipment == FMath::FloorToInt(Expected) || Equipment == FMath::CeilToInt(Expected));
		for (TActorIterator<ADuckRiskShrine> It(World); It; ++It) ++Shrines;
		AddInfo(FString::Printf(TEXT("%s encoded %d route %d->%d chests %d vaults %d shrines %d"),
			*Label, Builder->StageLayoutSeed, Journey.Start, Journey.Rift, Chests, Vaults, Shrines));
		TestTrue(*(Label + TEXT(" chests")), Chests >= 16 && Chests <= 20);
		TestEqual(*(Label + TEXT(" vaults")), Vaults, 4);
		TestTrue(*(Label + TEXT(" shrines")), Shrines >= 5 && Shrines <= 6);
	}

	Mode->StartSinglePlayerRun(0);
	const APlayerController* Controller = World->GetFirstPlayerController();
	const ADuckPlayerState* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(World);
	if (!TestNotNull(TEXT("Loaded equipment registry"), Registry)) return false;
	// Inspect resolved data so an omitted INI key cannot hide a bonus from a cooked asset.
	auto CollectStats = [](TSet<FName>& Stats, const FDuckStatBonus& Bonus)
	{
		for (TFieldIterator<FFloatProperty> It(FDuckStatBonus::StaticStruct()); It; ++It)
		{
			if (It->GetPropertyValue_InContainer(&Bonus) != 0.f) Stats.Add(It->GetFName());
		}
	};
	for (const UDuckItemData* Item : Registry->GetAllItems())
	{
		TSet<FName> Stats;
		CollectStats(Stats, Item->EquipStatBonus);
		CollectStats(Stats, Item->PerUpgradeLevelBonus);
		CollectStats(Stats, Item->ConsumableTempBuff);
		TestTrue(Item->ItemId.ToString() + TEXT(" grants at most two bonus stats"), Stats.Num() <= 2);
	}
	for (const UDuckRelicData* Relic : Registry->GetAllRelics())
	{
		TSet<FName> Stats;
		CollectStats(Stats, Relic->PassiveStatBonus);
		const bool bEffect = !Relic->Procs.IsEmpty() || Relic->RelicId == TEXT("ExecutionerSeal");
		TestTrue(Relic->RelicId.ToString() + TEXT(" has either stats or an effect"), Stats.IsEmpty() == bEffect);
		for (const auto& Proc : Relic->Procs) CollectStats(Stats, Proc.TempBuffStats);
		TestTrue(Relic->RelicId.ToString() + TEXT(" grants at most two bonus stats"), Stats.Num() <= 2);
	}
	TestTrue(TEXT("Embark selected class zero"), Registry && PlayerState && PlayerState->GetSelectedClass() &&
		PlayerState->GetSelectedClass() == Registry->GetClassByIndex(0));
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	TWeakObjectPtr<ADuckGameState> Stage(State);
	TWeakObjectPtr<ADuckWorldBuilder> Layout(Builder);
	// Sample the opening grant before patrols or weather can cause damage.
	TWeakObjectPtr<UDuckAttributeSet> Vitals(PlayerState ? PlayerState->GetDuckAttributeSet() : nullptr);
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([this, Stage, Vitals, Start = -1.0, Initial = 0.f]() mutable
	{
		if (!Stage.IsValid() || !Vitals.IsValid()) return false;
		const double Now = Stage->GetWorld()->GetTimeSeconds();
		if (Start < 0.)
		{
			Start = Now;
			Initial = Vitals->GetShield();
			return false;
		}
		const float Elapsed = static_cast<float>(Now - Start);
		if (Elapsed < 1.f) return false;
		const float Expected = FMath::Max(0.f, Initial - Vitals->GetMaxHealth() * 0.05f * Elapsed);
		AddInfo(FString::Printf(TEXT("Barrier %.3f to %.3f over %.3fs at %.0f max HP"), Initial, Vitals->GetShield(), Elapsed, Vitals->GetMaxHealth()));
		TestTrue(TEXT("Barrier loses 5% of max HP per second"), Initial > 0.f && FMath::IsNearlyEqual(Vitals->GetShield(), Expected, 0.05f));
		return true;
	}, [this]()
	{
		AddError(TEXT("Unable to sample barrier decay"));
		return true;
	}, 5.f));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Stage]()
	{
		return Stage.IsValid() && Stage->GetServerWorldTimeSeconds() > Stage->BannerExpireServerTime + 0.1;
	}, [this]()
	{
		AddError(TEXT("Stage banner did not expire"));
		return true;
	}, 15.f));

	auto QueueCapture = [this, Stage, Layout, Output](FString Name)
	{
		const FString Shot = Output / (Name + TEXT(".png"));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, Name, Shot, Stage, Layout]()
		{
			UWorld* Game = Stage.IsValid() ? Stage->GetWorld() : nullptr;
			APlayerController* Player = Game ? Game->GetFirstPlayerController() : nullptr;
			if (!Player || !Player->GetPawn() || !Player->PlayerCameraManager || !Layout.IsValid())
			{
				AddError(TEXT("Missing player, camera or stage after Embark"));
				return;
			}
			TestTrue(TEXT("Exploration"), Stage->StagePhase == EDuckStagePhase::Exploring && Stage->StageIndex == 1);
			TestTrue(TEXT("Gameplay camera"), Player->GetViewTarget() == Player->GetPawn());
			TestEqual(TEXT("Embark retained menu layout"), Layout->StageLayoutSeed, 32);
			if (Name == TEXT("opening"))
			{
				TestTrue(TEXT("Player at spawn"), FVector::Dist2D(Player->GetPawn()->GetActorLocation(), Layout->StageSpawnCenter) < 100.);
				for (TActorIterator<ADuckLootPickup> It(Game); It; ++It)
				{
					if (It->RelicData) AddInfo(TEXT("Pickup ") + It->RelicData->DisplayName.ToString());
				}
			}
			const APlayerCameraManager* Camera = Player->PlayerCameraManager;
			AddInfo(FString::Printf(TEXT("%s seed %d class 0 camera %s rotation %s FOV %.2f theme %s"),
				*Name, Layout->StageLayoutSeed, *Camera->GetCameraLocation().ToString(),
				*Camera->GetCameraRotation().ToString(), Camera->GetFOVAngle(), *Stage->ActiveThemeName));
			FScreenshotRequest::RequestScreenshot(Shot, false, false);
		}, 0.6f));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Shot]()
		{
			return IFileManager::Get().FileSize(*Shot) > 0;
		}, [this, Shot]()
		{
			AddError(TEXT("Missing gameplay screenshot ") + Shot);
			return true;
		}, 10.f));
	};
	QueueCapture(TEXT("opening"));

	// Reposition only after the spawn assertion and capture. Keep the pawn's regular camera.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Layout]()
	{
		APlayerController* PC = Layout.IsValid() ? Layout->GetWorld()->GetFirstPlayerController() : nullptr;
		FTransform Tower;
		if (!PC || !PC->GetPawn() || !Layout->WatchtowersISM ||
			!Layout->WatchtowersISM->GetInstanceTransform(0, Tower, true))
		{
			AddError(TEXT("Missing player or live Belfry instance"));
			return true;
		}
		FVector Spot = Tower.GetLocation() + Tower.GetRotation().GetForwardVector() * 2000.;
		Spot.Z = Layout->SampleGroundZ(FVector2D(Spot), -1000.f) + 115.;
		if (!TestTrue(TEXT("Belfry viewpoint on land"), Spot.Z >= ADuckWorldBuilder::MinLandZ + 115.)) return true;
		const FVector Target = Tower.TransformPosition(FVector(0., 0., 650.));
		const FRotator Aim = (Target - Spot).Rotation();
		TestTrue(TEXT("Move to Belfry"), PC->GetPawn()->SetActorLocationAndRotation(Spot,
			FRotator(0., Aim.Yaw, 0.), false, nullptr, ETeleportType::TeleportPhysics));
		PC->SetControlRotation(Aim);
		return true;
	}));
	QueueCapture(TEXT("belfry"));
	// Inspect a real generated equipment chest from its front, before opening it.
	const FString ChestShot = Output / TEXT("equipment-chest.png");
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Stage]()
	{
		if (!Stage.IsValid()) return true;
		UWorld* Game = Stage->GetWorld();
		for (TActorIterator<ADuckLootChest> It(Game); It; ++It)
		{
			if (!It->bEquipmentChest) continue;
			const FVector Focus = It->GetActorLocation() + FVector(0,0,55);
			const FVector Eye = Focus + It->GetActorRotation().RotateVector(FVector(155,85,60));
			if (auto* View = Game->SpawnActor<ACameraActor>(Eye, (Focus - Eye).Rotation()))
				Game->GetFirstPlayerController()->SetViewTarget(View);
			break;
		}
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([ChestShot]()
	{
		FScreenshotRequest::RequestScreenshot(ChestShot, false, false);
	}, 0.5f));
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([ChestShot](){ return IFileManager::Get().FileSize(*ChestShot) > 0; },
		[this](){ AddError(TEXT("Missing equipment chest capture")); return true; }, 10.f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, Stage, Layout]()
	{
		ADuckGameMode* GameMode = Stage.IsValid() ? Stage->GetWorld()->GetAuthGameMode<ADuckGameMode>() : nullptr;
		if (!GameMode || !GameMode->ThreatDirector || !Layout.IsValid())
		{
			AddError(TEXT("Missing encounter director or layout"));
			return;
		}
		UWorld* Game = Stage->GetWorld();
		auto* PC = Game->GetFirstPlayerController();
		auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		PC->SetViewTarget(Hero);
		auto* Inv = PC->GetPlayerState<ADuckPlayerState>()->GetInventoryComponent();
		TSet<ADuckLootPickup*> Seen;
		for (TActorIterator<ADuckLootPickup> It(Game); It; ++It) Seen.Add(*It);
		for (TActorIterator<ADuckLootChest> Chest(Game); Chest; ++Chest)
		{
			Inv->AddGold(Chest->GoldCost);
			const int32 Before = Inv->Gold;
			Chest->Interact_Implementation(Hero);
			Chest->Interact_Implementation(Hero);
			TestEqual(TEXT("One payment per chest"), Inv->Gold, Before - Chest->GoldCost);
			int32 Drops = 0, Shards = 0;
			for (TActorIterator<ADuckLootPickup> It(Game); It; ++It)
			{
				if (Seen.Contains(*It)) continue;
				Seen.Add(*It);
				if (It->PickupKind == EDuckPickupKind::RiftShard) { ++Shards; continue; }
				++Drops;
				if (Chest->bEquipmentChest)
					TestTrue(TEXT("Equipment only, excluding held gear"), It->ItemData && It->ItemData != Inv->ActiveItem && !It->RelicData);
				else
					TestTrue(TEXT("Relic only, respecting vault rarity"), It->RelicData && !It->ItemData &&
						(!Chest->bGuaranteedRareOrBetter || It->RelicData->Rarity >= EDuckRarity::Rare));
			}
			TestEqual(TEXT("One main reward"), Drops, 1);
			TestEqual(TEXT("Vault shard"), Shards, Chest->bGuaranteedRareOrBetter ? 1 : 0);
		}
		for (int32 Index = 1; Index <= 4; ++Index)
		{
			if (Index > 1) GameMode->StartStage(Index);
			const auto Roster = DuckBalance::StageEnemies(Index);
			TestEqual(TEXT("Three enemy types per stage"), Roster.Num(), 3);
			// High threat would unlock every type without the roster filter.
			const auto Pack = GameMode->ThreatDirector->SpawnAmbushPack(Layout->StageSpawnCenter, 10.f);
			TestFalse(TEXT("Shrine summoned guardians"), Pack.IsEmpty());
			for (const auto& Enemy : Pack)
			{
				if (!TestTrue(TEXT("Live guardian"), Enemy.IsValid())) continue;
				AddInfo(FString::Printf(TEXT("Guardian %d %s"), Index, *Enemy->EnemyId.ToString()));
				TestTrue(TEXT("Guardian belongs to stage roster"), Roster.Contains(Enemy->EnemyId));
			}
		}
		CheckDuckEquipment(*this, *GameMode);
	}, 0.f));
	return true;
}

#endif
