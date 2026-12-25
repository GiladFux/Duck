#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Haven/DuckHaven.h"
#include "Haven/DuckHavenComponent.h"
#include "InputKeyEventArgs.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Core/DuckProgression.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"
#include "World/DuckLootChest.h"
#include "World/DuckShop.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckHavenTest, "Duck.Haven",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Plays one visit: gold, stats, shop, altar with the gamepad, a full lap at sprint speed, and leaving. */
bool FDuckHavenTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	FString Run;
	FGuid Id;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone ||
		World->GetPackage()->GetName() != TEXT("/Game/Duck/Maps/L_DuckArena") ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* State = World->GetGameState<ADuckGameState>();
	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	const auto* Registry = UDuckContentRegistry::Get(World);
	if (!Mode || !State || !PC || !Registry || State->StagePhase != EDuckStagePhase::MainMenu) return false;
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);

	const auto& Rules = DuckBalance::RewardRules();
	const struct { float Seconds; int32 Power; int32 Relics; } Tiers[] = {
		{30.f, 1, 0}, {25.01f, 1, 0}, {25.f, 3, 0}, {20.f, 7, 0}, {15.01f, 7, 0}, {15.f, 10, 1}, {10.f, 15, 2}, {5.f, 20, 3}, {2.f, 20, 3}};
	for (const auto& Tier : Tiers)
	{
		const auto* Reward = Rules.RaceReward(Tier.Seconds);
		TestTrue(FString::Printf(TEXT("Race reward for %.2f s"), Tier.Seconds), Reward && Reward->DuckPower == Tier.Power && Reward->Relics == Tier.Relics);
	}
	TestNull(TEXT("No reward above 30 s"), Rules.RaceReward(30.01f));

	Mode->StartSinglePlayerRun(0);
	Mode->ThreatDirector->SetDirectorPaused(true);
	Mode->ThreatDirector->ClearAllNonBossEnemies();

	// Shared by the steps below
	struct FVisit
	{
		int32 Price = 0;
		int32 Gate = 0;
		float Lap = 0.f;
		TArray<FName> Common;
		int32 RelicsBefore = 0;
	};
	const TSharedRef<FVisit> Visit = MakeShared<FVisit>();
	auto GetHero = [PC]() { return CastChecked<ADuckPlayerCharacter>(PC->GetPawn()); };
	auto GetPlayer = [PC]() { return PC->GetPlayerState<ADuckPlayerState>(); };
	auto CountRelics = [GetPlayer]()
	{
		int32 Count = 0;
		for (const auto& Entry : GetPlayer()->GetRelicComponent()->Relics.Entries) Count += Entry.StackCount;
		return Count;
	};
	auto Step = [this](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto Shot = [&, this](float Delay, const TCHAR* Name)
	{
		const FString Path = Output / Name + TEXT(".png");
		Step(Delay, [Path]() { FScreenshotRequest::RequestScreenshot(Path, true, false); });
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Path]() { return IFileManager::Get().FileSize(*Path) > 0; },
			[this, Path]() { AddError(TEXT("Missing screenshot ") + Path); return true; }, 10.f));
	};
	auto Stand = [GetHero, PC](const FVector& Spot, const FVector& LookAt, float Pitch = -10.f)
	{
		GetHero()->GetCharacterMovement()->StopMovementImmediately();
		const FRotator Aim(Pitch, (LookAt - Spot).Rotation().Yaw, 0.f);
		GetHero()->SetActorLocationAndRotation(Spot, FRotator(0.f, Aim.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(Aim);
	};
	auto FindStation = [World](EDuckHavenStation Kind) -> ADuckHavenStation*
	{
		for (TActorIterator<ADuckHavenStation> It(World); It; ++It) if (It->Kind == Kind) return *It;
		return nullptr;
	};
	// Stands where a player would and presses the interact key.
	auto Visitor = [=, this](EDuckHavenStation Kind)
	{
		if (auto* Station = FindStation(Kind); TestNotNull(TEXT("Haven station"), Station))
		{
			const FVector Spot = Station->GetActorTransform().TransformPosition(FVector(Kind == EDuckHavenStation::Race ? 190.f : 310.f, 0.f, 115.f));
			Stand(Spot, Station->GetActorLocation());
		}
	};
	auto Press = [&, PC](const FKey& Key, float Delay = 0.06f)
	{
		Step(Delay, [PC, Key]() { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f)); });
		Step(0.03f, [PC, Key]() { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f)); });
	};

	// --- Arrival ---
	Step(0.5f, [=, this]()
	{
		auto* Player = GetPlayer();
		Player->AddRunXP(900);
		State->StageIndex = 6;
		Visit->Price = DuckScaling::ComputeChestCost(GetDefault<ADuckLootChest>()->BaseGoldCost, State->ThreatLevel);
		auto* Inventory = Player->GetInventoryComponent();
		Inventory->SpendGold(Inventory->Gold);
		Inventory->AddGold(Visit->Price * 14 + Visit->Price / 2);
		for (UDuckRelicData* Relic : Registry->GetAllRelics())
		{
			if (Relic->Rarity == EDuckRarity::Common && Visit->Common.Num() < 2) Visit->Common.Add(Relic->RelicId);
		}
		Player->GetRelicComponent()->AddRelic(Registry->FindRelic(Visit->Common[0]), 2);
		Player->GetRelicComponent()->AddRelic(Registry->FindRelic(Visit->Common[1]), 1);
		Player->GetRelicComponent()->AddRelic(Registry->GetSacrifice(EDuckRarity::Legendary), 1);
		State->StagePhase = EDuckStagePhase::StageCleared;
		Mode->AdvanceToNextStage();
	});
	Shot(2.2f, TEXT("1-arrival"));
	Step(0.8f, [=, this]()
	{
		const auto* Haven = GetPlayer()->GetHaven();
		TestTrue(TEXT("In Duck Haven"), State->StagePhase == EDuckStagePhase::Haven);
		TestEqual(TEXT("Chest price sets the rate"), Haven->ChestPrice, Visit->Price);
		TestEqual(TEXT("Gold became Duck Power"), Haven->DuckPower, 14);
		TestEqual(TEXT("The rest of the gold stays"), GetPlayer()->GetInventoryComponent()->Gold, Visit->Price / 2);
		TestTrue(TEXT("Hero stands on the plaza"), GetHero()->GetCharacterMovement()->IsMovingOnGround() &&
			FVector::Dist2D(GetHero()->GetActorLocation(), ADuckHaven::GetEntry()) < 200.);

		int32 Offers = 0;
		for (TActorIterator<ADuckShopOffer> It(World); It; ++It)
		{
			Offers += It->bDuckPower && It->Price == 3 && It->Relic && !It->Relic->IsSacrifice();
		}
		TestEqual(TEXT("Six relics for 3 Duck Power"), Offers, 6);
		for (const auto Kind : {EDuckHavenStation::Stats, EDuckHavenStation::Altar, EDuckHavenStation::Race})
		{
			const auto* Station = FindStation(Kind);
			TestTrue(FString::Printf(TEXT("%s is open after stage 6"), ADuckHavenStation::GetTitle(Kind)), Station && Station->OpensAfterStage == 0);
		}
		// The modelled road has to match the course the game times.
		for (int32 I = 0; I < ADuckHaven::NumGates * 4; ++I)
		{
			const FVector Point = ADuckHaven::TrackPoint(UE_DOUBLE_TWO_PI * I / (ADuckHaven::NumGates * 4));
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByObjectType(Hit, Point + FVector(0., 0., 700.), Point - FVector(0., 0., 700.),
				FCollisionObjectQueryParams(ECC_WorldStatic));
			if (!bHit || FMath::Abs(Hit.ImpactPoint.Z - Point.Z) > 25.)
			{
				AddError(FString::Printf(TEXT("Road %d is at %.0f, expected %.0f"), I, bHit ? Hit.ImpactPoint.Z : -9999., Point.Z));
				break;
			}
		}
	});

	// --- Overview ---
	Step(0.1f, [=]()
	{
		const FVector Eye = ADuckHaven::Center + FVector(-7600., -2600., 4300.);
		auto* Camera = World->SpawnActor<ACameraActor>(Eye, (ADuckHaven::Center - Eye).Rotation());
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		PC->SetViewTarget(Camera);
	});
	Shot(1.2f, TEXT("2-island"));
	Step(0.1f, [=]()
	{
		const FVector Eye = ADuckHaven::Center + FVector(-1350., -1050., 900.);
		PC->GetViewTarget()->SetActorLocationAndRotation(Eye, (ADuckHaven::Center + FVector(150., 100., 0.) - Eye).Rotation());
	});
	Shot(0.4f, TEXT("2b-garden"));
	Step(0.1f, [=]() { PC->SetViewTarget(GetHero()); });

	// --- Duck Power fountain ---
	Step(0.1f, [=]() { Visitor(EDuckHavenStation::Stats); });
	Press(EKeys::E, 0.5f);
	Shot(0.4f, TEXT("3-stats"));
	Step(0.1f, [=, this]()
	{
		TestTrue(TEXT("The fountain opens its panel"), PC->IsPanelOpen());
		auto* Player = GetPlayer();
		auto* Haven = Player->GetHaven();
		auto* ASC = Player->GetDuckASC();
		const FGameplayAttribute Stats[] = {UDuckAttributeSet::GetMaxHealthAttribute(), UDuckAttributeSet::GetAttackPowerAttribute(), UDuckAttributeSet::GetMoveSpeedAttribute()};
		TestTrue(TEXT("The hero has levels"), Player->GetRunLevel() > 1);
		for (int32 I = 0; I < UDuckHavenComponent::NumStats; ++I)
		{
			const float Base = ASC->GetNumericAttributeBase(Stats[I]);
			TestEqual(TEXT("Gain is 2% of the base stat at this level"), Haven->Gain[I], Base * 0.02f, 0.01f);
			TestTrue(TEXT("Bought"), Haven->BuyStat(static_cast<EDuckHavenStat>(I), 1));
			const float Once = ASC->GetNumericAttributeBase(Stats[I]);
			TestEqual(TEXT("Added to the base stat"), Once, Base * 1.02f, 0.02f);
			TestTrue(TEXT("Bought again"), Haven->BuyStat(static_cast<EDuckHavenStat>(I), 1));
			TestEqual(TEXT("Bought stats do not raise the next gain"), ASC->GetNumericAttributeBase(Stats[I]) - Once, Once - Base, 0.02f);
		}
		TestEqual(TEXT("Six Duck Power spent"), Haven->DuckPower, 8);
		const float Attack = ASC->GetNumericAttributeBase(Stats[1]);
		const float Bonus = Haven->Bonus[1];
		Player->AddRunXP(400);
		TestTrue(TEXT("A new level keeps the bought attack"), ASC->GetNumericAttributeBase(Stats[1]) > Attack && Haven->Bonus[1] == Bonus);
		TestFalse(TEXT("Cannot overspend"), Haven->SpendDuckPower(9));
	});
	Shot(0.12f, TEXT("4-stats-bought"));
	// The first press of the pad shows the focus on +1 Health, the next one buys it.
	Press(EKeys::Gamepad_FaceButton_Bottom, 0.8f);
	Press(EKeys::Gamepad_FaceButton_Bottom);
	Step(0.2f, [=, this]() { TestEqual(TEXT("Bought with the gamepad"), GetPlayer()->GetHaven()->DuckPower, 7); });
	Press(EKeys::Escape);
	Step(0.2f, [=, this]() { TestFalse(TEXT("Escape closes the panel"), PC->IsPanelOpen()); });

	// --- Shop ---
	Step(0.1f, [=]()
	{
		for (TActorIterator<ADuckShop> It(World); It; ++It)
		{
			if (!ADuckHaven::IsNear(It->GetActorLocation())) continue;
			const FTransform Pose = It->GetActorTransform();
			Stand(Pose.TransformPosition(FVector(190., 0., 115.)), Pose.GetLocation());
			break;
		}
	});
	Shot(0.8f, TEXT("5-shop"));
	Step(0.1f, [=]() { Visit->RelicsBefore = CountRelics(); });
	Press(EKeys::E);
	Step(0.2f, [=, this]()
	{
		TestEqual(TEXT("The relic cost 3 Duck Power"), GetPlayer()->GetHaven()->DuckPower, 4);
		TestEqual(TEXT("One relic bought"), CountRelics(), Visit->RelicsBefore + 1);
	});
	Step(0.1f, [=, this]()
	{
		int32 Sold = 0;
		for (TActorIterator<ADuckShopOffer> It(World); It; ++It)
		{
			if (!It->IsSoldTo(GetPlayer())) continue;
			++Sold;
			IDuckInteractableInterface::Execute_Interact(*It, GetHero());
		}
		TestEqual(TEXT("One offer is sold"), Sold, 1);
		TestEqual(TEXT("Each relic sells once per player"), GetPlayer()->GetHaven()->DuckPower, 4);
	});
	Shot(0.2f, TEXT("6-shop-sold"));

	// --- Altar ---
	Step(0.1f, [=, this]()
	{
		// Only the test relics, whatever the shop sold. The gamepad path below depends on them.
		auto* Relics = GetPlayer()->GetRelicComponent();
		Relics->ClearRelics();
		Relics->AddRelic(Registry->FindRelic(Visit->Common[0]), 2);
		Relics->AddRelic(Registry->FindRelic(Visit->Common[1]), 1);
		Relics->AddRelic(Registry->GetSacrifice(EDuckRarity::Legendary), 1);

		// Rejected offers must not cost anything.
		auto* Haven = GetPlayer()->GetHaven();
		const FName A = Visit->Common[0], B = Visit->Common[1];
		FName Reward, Rare;
		for (UDuckRelicData* Relic : Registry->GetAllRelics())
		{
			if (Relic->Rarity == EDuckRarity::Common && !Visit->Common.Contains(Relic->RelicId)) Reward = Relic->RelicId;
			if (Relic->Rarity == EDuckRarity::Rare) Rare = Relic->RelicId;
		}
		Visit->RelicsBefore = CountRelics();
		TestFalse(TEXT("Two relics are not enough"), Haven->Sacrifice(EDuckRarity::Common, {A, A}, {Reward, Reward}));
		TestFalse(TEXT("Cannot give more than owned"), Haven->Sacrifice(EDuckRarity::Common, {A, B, B}, {Reward, Reward}));
		TestFalse(TEXT("Rewards keep the rarity"), Haven->Sacrifice(EDuckRarity::Common, {A, A, B}, {Reward, Rare}));
		TestFalse(TEXT("The Sacrifice of another rarity does not count"), Haven->Sacrifice(EDuckRarity::Common, {TEXT("LegendarySacrifice")}, {Reward, Reward}));
		TestEqual(TEXT("Nothing was taken"), CountRelics(), Visit->RelicsBefore);
		Visitor(EDuckHavenStation::Altar);
	});
	Press(EKeys::E, 0.5f);
	// Down to the second relic, back to the first for both copies, then two rewards on the right.
	for (const FKey& Key : {EKeys::Gamepad_DPad_Down, EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_FaceButton_Bottom,
		EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_FaceButton_Bottom,
		EKeys::Gamepad_DPad_Right, EKeys::Gamepad_FaceButton_Bottom}) Press(Key, 0.12f);
	Shot(0.2f, TEXT("7-altar"));
	for (int32 I = 0; I < 3; ++I) Press(EKeys::Gamepad_DPad_Down, 0.12f);
	Press(EKeys::Gamepad_FaceButton_Bottom, 0.12f);
	Step(0.1f, [=, this]()
	{
		auto* Haven = GetPlayer()->GetHaven();
		const auto* Relics = GetPlayer()->GetRelicComponent();
		TestTrue(TEXT("The gamepad sacrificed three commons"), Haven->HasUsedAltar(EDuckRarity::Common) &&
			Relics->GetRelicStacksById(Visit->Common[0]) == 0 && Relics->GetRelicStacksById(Visit->Common[1]) == 0);
		TestEqual(TEXT("Three given, two gained"), CountRelics(), Visit->RelicsBefore - 1);

		TArray<FName> Rewards;
		for (UDuckRelicData* Relic : Haven->GetAltarRewards(EDuckRarity::Common, Visit->Common)) Rewards.Add(Relic->RelicId);
		TestTrue(TEXT("The given relics are not offered"), Rewards.Num() >= 2 && !Rewards.Contains(Visit->Common[0]) && !Rewards.Contains(Visit->Common[1]));
		GetPlayer()->GetRelicComponent()->AddRelic(Registry->FindRelic(Rewards[0]), 3);
		TestFalse(TEXT("Once per rarity"), Haven->Sacrifice(EDuckRarity::Common, {Rewards[0], Rewards[0], Rewards[0]}, Visit->Common));

		Rewards.Reset();
		for (UDuckRelicData* Relic : Haven->GetAltarRewards(EDuckRarity::Legendary, {})) Rewards.Add(Relic->RelicId);
		Rewards.SetNum(2);
		TestTrue(TEXT("One Sacrifice pays for a rarity"), Haven->Sacrifice(EDuckRarity::Legendary, {TEXT("LegendarySacrifice")}, Rewards));
		TestEqual(TEXT("The Sacrifice is gone"), Relics->GetRelicStacksById(TEXT("LegendarySacrifice")), 0);
	});
	Shot(0.5f, TEXT("8-altar-used"));
	Press(EKeys::Escape);

	// --- Race: hold sprint along the middle of the road ---
	Step(0.2f, [=]() { Visitor(EDuckHavenStation::Race); });
	Shot(0.6f, TEXT("9-race-board"));
	Press(EKeys::E);
	Shot(0.6f, TEXT("10-race-start"));
	Step(0.1f, [=, this]()
	{
		TestTrue(TEXT("On the start line"), GetPlayer()->GetHaven()->RacePhase == EDuckRacePhase::Ready);
		// Measure the hero without the stats and relics from the steps above.
		GetPlayer()->GetRelicComponent()->ClearRelics();
		for (float& Bonus : GetPlayer()->GetHaven()->Bonus) Bonus = 0.f;
		GetPlayer()->ApplyLevelStats();
	});
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]()
	{
		auto* Hero = GetHero();
		auto* Haven = GetPlayer()->GetHaven();
		if (Haven->RacePhase == EDuckRacePhase::Finished || Haven->RacePhase == EDuckRacePhase::TooSlow) return true;
		const FVector Place = Hero->GetActorLocation() - ADuckHaven::Center;
		const FVector Ahead = ADuckHaven::TrackPoint(FMath::Atan2(Place.Y, Place.X) + 0.11);
		const FVector Way = (Ahead - Hero->GetActorLocation()).GetSafeNormal2D();
		PC->SetControlRotation(FRotator(-8., Way.Rotation().Yaw, 0.));
		Hero->AddMovementInput(Way, 1.f);
		if (!Hero->IsSprinting()) Hero->ToggleSprint();
		if (Haven->NextGate == 6 && Visit->Gate < 6) FScreenshotRequest::RequestScreenshot(Output / TEXT("11-race.png"), true, false);
		Visit->Gate = Haven->NextGate;
		return false;
	}, [this]() { AddError(TEXT("The lap never ended")); return true; }, 45.f));
	Step(0.1f, [=, this]()
	{
		auto* Haven = GetPlayer()->GetHaven();
		Visit->Lap = Haven->RaceTime;
		AddInfo(FString::Printf(TEXT("Lap of the slowest hero: %.2f s"), Visit->Lap));
		TestTrue(FString::Printf(TEXT("The slowest hero finishes near 30 s (%.2f)"), Visit->Lap),
			Haven->RacePhase == EDuckRacePhase::Finished && Visit->Lap > 26.f && Visit->Lap <= 30.f);
		TestEqual(TEXT("Paid one Duck Power"), Haven->DuckPower, 5);
	});
	Shot(0.5f, TEXT("12-race-finish"));
	Step(5.f, [=, this]() { TestTrue(TEXT("Racers come back to the garden"), ADuckHaven::IsInGarden(GetHero()->GetActorLocation())); });
	Shot(0.6f, TEXT("12b-race-return"));
	Step(0.1f, [=, this]()
	{
		auto* Haven = GetPlayer()->GetHaven();
		Haven->StartRace();
		TestTrue(TEXT("One paid lap per visit"), Haven->RacePhase == EDuckRacePhase::Finished);
		Haven->RacePhase = EDuckRacePhase::Running;
		const int32 Relics = CountRelics();
		Haven->FinishRace(9.9f);
		TestTrue(TEXT("A fast lap pays relics too"), Haven->DuckPower == 20 && CountRelics() == Relics + 2);
	});

	// --- Leave ---
	Step(0.1f, [=]() { 
		for (TActorIterator<ADuckBossPortal> It(World); It; ++It)
		{
			if (It->PortalMode == EDuckPortalMode::LeaveHaven) Stand(It->GetActorTransform().TransformPosition(FVector(290., 0., 115.)), It->GetActorLocation());
		}
	 });
	Shot(0.8f, TEXT("13-rift"));
	Press(EKeys::E);
	Step(1.2f, [=, this]()
	{
		TestTrue(TEXT("On to stage 7"), State->StagePhase == EDuckStagePhase::Exploring && State->StageIndex == 7);
		TestEqual(TEXT("Unspent Duck Power stays"), GetPlayer()->GetHaven()->DuckPower, 20);
		TestFalse(TEXT("Away from Duck Haven"), ADuckHaven::IsNear(GetHero()->GetActorLocation()));
		TActorIterator<ADuckHavenStation> Left(World);
		TestFalse(TEXT("The stations are gone"), !!Left);
		Mode->ThreatDirector->SetDirectorPaused(true);
		Mode->ThreatDirector->ClearAllNonBossEnemies();
	});

	// --- What the next stage sells ---
	Step(0.2f, [=, this]()
	{
		for (TActorIterator<ADuckShop> It(World); It; ++It)
		{
			const FTransform Pose = It->GetActorTransform();
			Stand(Pose.TransformPosition(FVector(230., 0., 130.)), Pose.GetLocation());
			return;
		}
		AddError(TEXT("Stage 7 has no shop"));
	});
	Shot(1.2f, TEXT("14-stage-shop"));
	static const TCHAR* Kinds[] = {TEXT("15-chest"), TEXT("16-twin"), TEXT("17-cursed"), TEXT("18-gamble")};
	for (int32 Kind = 0; Kind < UE_ARRAY_COUNT(Kinds); ++Kind)
	{
		Step(0.1f, [=, this]()
		{
			for (TActorIterator<ADuckLootChest> It(World); It; ++It)
			{
				if (static_cast<int32>(It->Kind) != Kind || It->bEquipmentChest || It->bIsOpened) continue;
				const FTransform Pose = It->GetActorTransform();
				Stand(Pose.TransformPosition(FVector(150., 90., 130.)), Pose.TransformPosition(FVector(0., 90., 0.)), -16.f);
				return;
			}
			AddInfo(FString::Printf(TEXT("Stage 7 has no %s"), Kinds[Kind]));
		});
		Shot(0.9f, Kinds[Kind]);
	}

	// --- Stages that do not open everything ---
	Step(0.1f, [=, this]()
	{
		State->StagePhase = EDuckStagePhase::StageCleared;
		Mode->AdvanceToNextStage();
		const auto* Altar = FindStation(EDuckHavenStation::Altar);
		const auto* Race = FindStation(EDuckHavenStation::Race);
		TestTrue(TEXT("After stage 7 the altar waits for 8 and the race for 9"), Altar && Race && Altar->OpensAfterStage == 8 && Race->OpensAfterStage == 9);
		Visitor(EDuckHavenStation::Altar);
	});
	Shot(0.8f, TEXT("19-altar-closed"));
	Press(EKeys::E);
	Step(0.2f, [=, this]()
	{
		TestFalse(TEXT("A closed altar has no panel"), PC->IsPanelOpen());
		// Falling off the island puts the hero back on the plaza.
		GetHero()->SetActorLocation(ADuckHaven::Center + FVector(6500., 0., -2500.), false, nullptr, ETeleportType::TeleportPhysics);
	});
	Step(1.5f, [=, this]()
	{
		TestTrue(TEXT("Rescued onto the island"), ADuckHaven::IsInGarden(GetHero()->GetActorLocation()) && GetHero()->GetActorLocation().Z > 0.);
		TestTrue(TEXT("Still in Duck Haven"), State->StagePhase == EDuckStagePhase::Haven);
	});
	return true;
}
#endif
