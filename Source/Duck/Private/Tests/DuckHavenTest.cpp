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

/** Plays one visit: gold, stats, shop, altar with the gamepad, the whole race course with plain jumps, and leaving. */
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
		int32 Falls = 0;
		int32 Power = 0;
		int32 Goal = 0;		// Next point of the runner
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

		const int32 Costs[] = {3, 5, 10, 25}, Items[] = {3, 3, 3, 1};
		int32 Shops = 0;
		TSet<int32> Numbers;
		TSet<const UDuckRelicData*> Goods;
		for (TActorIterator<ADuckShop> It(World); It; ++It)
		{
			if (!It->bDuckPower) continue;
			++Shops;
			const int32 Tier = static_cast<int32>(It->Rarity);
			TestEqual(TEXT("Items in the shop of this rarity"), It->GetOffers().Num(), Items[Tier]);
			for (const ADuckShopOffer* Offer : It->GetOffers())
			{
				TestTrue(TEXT("Rarity and price of the shop"), Offer->bDuckPower && Offer->Relic && !Offer->Relic->IsSacrifice() &&
					Offer->Relic->Rarity == It->Rarity && Offer->Price == Costs[Tier]);
				Numbers.Add(Offer->OfferIndex);
				Goods.Add(Offer->Relic);
			}
		}
		TestEqual(TEXT("One shop for each rarity"), Shops, 4);
		TestTrue(TEXT("Ten different relics"), Numbers.Num() == 10 && Goods.Num() == 10);
		for (const auto Kind : {EDuckHavenStation::Stats, EDuckHavenStation::Altar, EDuckHavenStation::Race})
		{
			const auto* Station = FindStation(Kind);
			TestTrue(FString::Printf(TEXT("%s is open after stage 6"), ADuckHavenStation::GetTitle(Kind)), Station && Station->IsOpen());
		}
		// The modelled decks have to match the gates.
		for (int32 I = 0; I <= ADuckHaven::NumSections; ++I)
		{
			const FVector Point = ADuckHaven::GetGate(I).GetLocation();
			TestFalse(TEXT("Gates are on the course"), ADuckHaven::IsOffCourse(Point + FVector(0., 0., 90.)));
			FHitResult Hit;
			const bool bHit = World->LineTraceSingleByObjectType(Hit, Point + FVector(0., 0., 700.), Point - FVector(0., 0., 700.),
				FCollisionObjectQueryParams(ECC_WorldStatic));
			if (!bHit || FMath::Abs(Hit.ImpactPoint.Z - Point.Z) > 5.)
			{
				AddError(FString::Printf(TEXT("Deck %d is at %.0f, expected %.0f"), I, bHit ? Hit.ImpactPoint.Z : -9999., Point.Z));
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
	Step(0.1f, [=]()
	{
		const FVector Eye = ADuckHaven::Center + FVector(-60., -150., 520.);
		PC->GetViewTarget()->SetActorLocationAndRotation(Eye, (ADuckHaven::Center + FVector(0., -1500., 60.) - Eye).Rotation());
	});
	Shot(0.4f, TEXT("2c-shops"));
	Step(0.1f, [=]()
	{
		const FVector Eye = ADuckHaven::Center + FVector(-60., 250., 620.);
		PC->GetViewTarget()->SetActorLocationAndRotation(Eye, (ADuckHaven::Center + FVector(0., 1500., 60.) - Eye).Rotation());
	});
	Shot(0.4f, TEXT("2d-pens"));
	static const TCHAR* Views[] = {TEXT("2e-course"), TEXT("2f-course"), TEXT("2g-course"), TEXT("2h-course")};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Views); ++I)
	{
		Step(0.1f, [=]()
		{
			// Two sections from the sea side
			const FVector Middle = ADuckHaven::GetGate(I * 2 + 1).GetLocation();
			const FVector Out = (Middle - ADuckHaven::Center).GetSafeNormal2D();
			const FVector Eye = Middle + Out * 2500. + FVector(0., 0., 1500. - Middle.Z + ADuckHaven::Center.Z);
			PC->GetViewTarget()->SetActorLocationAndRotation(Eye, (Middle - Eye).Rotation());
		});
		Shot(0.4f, Views[I]);
	}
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
			if (!It->bDuckPower || It->Rarity != EDuckRarity::Common) continue;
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

	// --- Race: sprint and plain jumps, without dash, abilities or relics ---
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
		Visit->Power = GetPlayer()->GetHaven()->DuckPower;
		Visit->Goal = 0;
	});
	// Where to step: section, distance along it and to the side. The same numbers as in build_haven.py.
	struct FFoothold { int32 Section; double Along, Aside; };
	static const FFoothold Footholds[] = {
		{0, 0, 0}, {0, 630, 130}, {0, 1050, -130}, {0, 1470, 130}, {0, 1890, -130},
		{1, 0, 0}, {1, 480, 0}, {1, 740, -85}, {1, 1160, 85}, {1, 1330, 0}, {1, 1500, -85}, {1, 1960, 0},
		{2, 0, 0}, {2, 590, 150}, {2, 925, -150}, {2, 1260, 150}, {2, 1595, -150}, {2, 1930, 150},
		{3, 0, 0}, {3, 735, -120}, {3, 1260, 120}, {3, 1785, -120},
		{4, 0, 0}, {4, 250, 0}, {4, 900, -190}, {4, 1120, -80}, {4, 1290, 20}, {4, 1560, 190}, {4, 2275, 0},
		{5, 0, 0}, {5, 620, 110}, {5, 1050, -110}, {5, 1480, 110}, {5, 1900, -110},
		{6, 0, 0}, {6, 520, 0}, {6, 800, 52}, {6, 1080, -34}, {6, 1360, -30}, {6, 1640, 53}, {6, 1920, -4},
		{7, 0, 0}, {7, 700, 0}, {7, 1330, 0}, {7, 2100, 0}, {8, 0, 0}, {8, 150, 0}};
	auto GetFoothold = [](int32 Index)
	{
		const FFoothold& Foot = Footholds[Index];
		const double Angle = ADuckHaven::FirstGateAngle + ADuckHaven::SectionAngle * Foot.Section + FMath::RadiansToDegrees(Foot.Along / ADuckHaven::CourseRadius);
		return ADuckHaven::Center + FRotator(0., Angle, 0.).Vector() * (ADuckHaven::CourseRadius + Foot.Aside);
	};
	ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this]()
	{
		auto* Hero = GetHero();
		auto* Haven = GetPlayer()->GetHaven();
		if (Haven->RacePhase == EDuckRacePhase::Finished || Haven->RacePhase == EDuckRacePhase::TooSlow) return true;
		if (Haven->RaceFalls != Visit->Falls)
		{
			Visit->Falls = Haven->RaceFalls;
			AddInfo(FString::Printf(TEXT("The runner fell on the way to %d in section %d"), Visit->Goal, Haven->NextGate));
			Visit->Goal = 0;
			while (Footholds[Visit->Goal].Section < Haven->NextGate - 1) ++Visit->Goal;
		}
		const auto* Movement = Hero->GetCharacterMovement();
		const FVector Place = Hero->GetActorLocation();
		const FVector Feet = Place - FVector(0., 0., Hero->GetSimpleCollisionHalfHeight());
		const bool bGround = Movement->IsMovingOnGround();
		if (bGround && FVector::Dist2D(Place, GetFoothold(Visit->Goal)) < 45. && Visit->Goal + 1 < UE_ARRAY_COUNT(Footholds)) ++Visit->Goal;
		const FVector Goal = GetFoothold(Visit->Goal);
		const FVector Way = (Goal - Place).GetSafeNormal2D();
		PC->SetControlRotation(FRotator(-14., Way.Rotation().Yaw, 0.));
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DuckRunner), false, Hero);
		auto Blocked = [&](const FVector& From, const FVector& To)
		{
			FHitResult Hit;
			return World->LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params);
		};
		if (bGround)
		{
			Hero->AddMovementInput(Way, 1.f);
			const FVector Next = Feet + Way * 30.;
			const bool bEdge = !Blocked(Next + FVector(0., 0., 40.), Next - FVector(0., 0., 70.));
			const FVector Knee = Feet + FVector(0., 0., 70.);
			if (bEdge || Blocked(Knee, Knee + Way * 170.)) Hero->DoDuckJump();
		}
		else
		{
			// Steer so that the landing is on the foothold.
			FHitResult Floor;
			World->LineTraceSingleByObjectType(Floor, Goal + FVector(0., 0., 700.), Goal - FVector(0., 0., 200.), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
			const double Drop = Feet.Z - Floor.ImpactPoint.Z, Up = Movement->Velocity.Z;
			const double Rise = FMath::Max(0., Up) / 1421.;
			const double Left = Rise + FMath::Sqrt(FMath::Max(0., 2. * (Drop + FMath::Max(0., Up) * Rise * 0.5) / 2058.)) + 0.03;
			const FVector Wanted = (Goal - Place).GetSafeNormal2D() * FMath::Min(FVector::Dist2D(Goal, Place) / Left, 900.);
			Hero->AddMovementInput(((Wanted - Movement->Velocity) * FVector(1., 1., 0.) / 150.).GetClampedToMaxSize(1.));
		}
		if (Haven->NextGate != Visit->Gate && Haven->NextGate > 0)
		{
			FScreenshotRequest::RequestScreenshot(Output / FString::Printf(TEXT("11-race-%d.png"), Haven->NextGate), true, false);
		}
		Visit->Gate = Haven->NextGate;
		return false;
	}, [this]() { AddError(TEXT("The race never ended")); return true; }, 150.f));
	Step(0.1f, [=, this]()
	{
		auto* Haven = GetPlayer()->GetHaven();
		const auto* Reward = Rules.RaceReward(Haven->RaceTime);
		AddInfo(FString::Printf(TEXT("Course with plain jumps: %.2f s, %d falls"), Haven->RaceTime, Haven->RaceFalls));
		TestTrue(TEXT("Every section can be cleared without dash or abilities"), Haven->RaceTime > 0.f && Haven->NextGate == ADuckHaven::NumSections);
		TestTrue(TEXT("The end fits the time"), Haven->RacePhase == (Reward ? EDuckRacePhase::Finished : EDuckRacePhase::TooSlow));
		TestEqual(TEXT("Pays what the time is worth"), Haven->DuckPower, Visit->Power + (Reward ? Reward->DuckPower : 0));
	});
	Shot(0.5f, TEXT("12-race-finish"));
	Step(5.f, [=, this]() { TestTrue(TEXT("Racers come back to the garden"), ADuckHaven::IsInGarden(GetHero()->GetActorLocation())); });
	Shot(0.6f, TEXT("12b-race-return"));

	// --- Falls and shortcuts lead back to the last gate ---
	static const FVector Lost[] = {FVector(3800., 0., -40.), FVector(3240., 0., 120.), FVector(4400., 0., 150.)};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Lost); ++I)
	{
		Step(0.1f, [=]()
		{
			auto* Haven = GetPlayer()->GetHaven();
			Haven->RacePhase = EDuckRacePhase::Idle;
			Haven->StartRace();
			Haven->RacePhase = EDuckRacePhase::Running;
			Haven->RaceStartTime = State->GetServerWorldTimeSeconds() - 12.;
			Haven->NextGate = 4;
			GetHero()->SetActorLocation(ADuckHaven::Center + FRotator(0., 200., 0.).RotateVector(Lost[I]), false, nullptr, ETeleportType::TeleportPhysics);
		});
		Step(0.4f, [=, this]()
		{
			const auto* Haven = GetPlayer()->GetHaven();
			TestTrue(FString::Printf(TEXT("Back at the last gate from %s"), *Lost[I].ToCompactString()),
				FVector::Dist(GetHero()->GetActorLocation(), ADuckHaven::GetGate(3).GetLocation()) < 260.);
			TestTrue(TEXT("The clock keeps running after a fall"), Haven->RacePhase == EDuckRacePhase::Running && Haven->NextGate == 4 &&
				Haven->RaceFalls == 1 && Haven->GetRaceClock() > 12.f);
		});
	}
	Shot(0.2f, TEXT("12c-race-fall"));
	Step(0.1f, [PC]() { PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::E, IE_Pressed, 1.f)); });
	Step(1.2f, [=, this]()
	{
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::E, IE_Released, 0.f));
		TestTrue(TEXT("Holding E leaves the race"), GetPlayer()->GetHaven()->RacePhase == EDuckRacePhase::Idle && ADuckHaven::IsInGarden(GetHero()->GetActorLocation()));
	});
	Step(0.1f, [=, this]()
	{
		auto* Haven = GetPlayer()->GetHaven();
		Haven->RacePhase = EDuckRacePhase::Running;
		Haven->FinishRace(100.f);
		TestTrue(TEXT("A slow finish earns nothing and may try again"), Haven->RacePhase == EDuckRacePhase::TooSlow && Haven->DuckPower == Visit->Power);
		Haven->RacePhase = EDuckRacePhase::Finished;
		Haven->StartRace();
		TestTrue(TEXT("One paid lap per visit"), Haven->RacePhase == EDuckRacePhase::Finished);
		Haven->RacePhase = EDuckRacePhase::Running;
		const int32 Relics = CountRelics();
		Haven->FinishRace(9.9f);
		TestTrue(TEXT("A fast lap pays relics too"), Haven->DuckPower == Visit->Power + 15 && CountRelics() == Relics + 2);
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
		TestEqual(TEXT("Unspent Duck Power stays"), GetPlayer()->GetHaven()->DuckPower, Visit->Power + 15);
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
	Step(0.1f, [=]()
	{
		GetPlayer()->GetInventoryComponent()->AddGold(100000);
		Visit->RelicsBefore = CountRelics();
	});
	Press(EKeys::E);
	Step(0.2f, [=, this]()
	{
		TestEqual(TEXT("Bought one relic from the cart"), CountRelics(), Visit->RelicsBefore + 1);
		for (TActorIterator<ADuckShop> It(World); It; ++It)
		{
			int32 Sold = 0;
			for (ADuckShopOffer* Offer : It->GetOffers())
			{
				TestTrue(TEXT("A cart has one rarity"), Offer->Relic->Rarity == It->Rarity);
				Sold += Offer->bSold;
				if (Offer->bSold) IDuckInteractableInterface::Execute_Interact(Offer, GetHero());
			}
			TestTrue(TEXT("One sale closes the cart and leaves the others open"), Sold == 0 || Sold == It->GetOffers().Num());
		}
		TestEqual(TEXT("A closed cart sells nothing"), CountRelics(), Visit->RelicsBefore + 1);
	});
	Shot(0.4f, TEXT("14b-stage-shop-sold"));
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
		TestTrue(TEXT("After stage 7 the altar opens in one stage and the race in two"), Altar && Race && Altar->OpensInStages == 1 && Race->OpensInStages == 2);
		Stand(Altar->GetActorTransform().TransformPosition(FVector(620., -150., 115.)), Altar->GetActorTransform().TransformPosition(FVector(300., -40., 0.)), 0.f);
	});
	Shot(0.8f, TEXT("19-altar-closed"));
	Step(0.1f, [=]()
	{
		const auto* Race = FindStation(EDuckHavenStation::Race);
		Stand(Race->GetActorTransform().TransformPosition(FVector(620., -150., 115.)), Race->GetActorTransform().TransformPosition(FVector(300., -40., 0.)), 0.f);
	});
	Shot(7.f, TEXT("20-race-closed"));
	Step(0.1f, [=]() { Visitor(EDuckHavenStation::Altar); });
	Press(EKeys::E, 0.05f);
	Step(0.5f, [=, this]()
	{
		TestFalse(TEXT("A closed altar has no panel"), PC->IsPanelOpen());
	});
	Step(0.1f, [=]() { GetHero()->SetActorLocation(FindStation(EDuckHavenStation::Race)->GetActorTransform().TransformPosition(FVector(150., 0., 115.)), false, nullptr, ETeleportType::TeleportPhysics); });
	Step(0.6f, [=, this]()
	{
		const auto* Race = FindStation(EDuckHavenStation::Race);
		TestTrue(TEXT("Nobody stays inside a closed pen"), Race->GetActorTransform().InverseTransformPosition(GetHero()->GetActorLocation()).X > 300.);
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
