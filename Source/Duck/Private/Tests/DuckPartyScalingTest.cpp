#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckBossPylon.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckParty.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckShop.h"
#include "Haven/DuckHaven.h"
#include "Core/DuckBalance.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "Items/DuckRelicData.h"
#include "World/DuckReviveTotem.h"
#include "World/DuckRiskShrine.h"

namespace
{
	// Documented in DuckHighlandRewards.cpp. Solo Highlands layouts keep 1800.
	constexpr double MinChestSpacing = 1050.;

	/** Reaches the boss's turn taking without widening its interface. Never instantiated. */
	struct FBossFocus : ADuckBossCharacter
	{
		static ADuckPlayerCharacter* Get(const ADuckBossCharacter& Boss) { return (Boss.*(&FBossFocus::GetFocusTarget))(); }
		static void Advance(ADuckBossCharacter& Boss) { (Boss.*(&FBossFocus::AdvanceFocus))(); }
	};

	template <typename T> TArray<T*> Live(UWorld* World)
	{
		TArray<T*> Found;
		for (TActorIterator<T> It(World); It; ++It) if (IsValid(*It)) Found.Add(*It);
		return Found;
	}

	/** Everywhere a hero can walk from the spawn, on a 300 cm grid. Scenery is ignored. */
	struct FWalkable
	{
		static constexpr int32 Half = 60;
		static constexpr int32 Side = Half * 2 + 1;
		static constexpr double Cell = 300.;
		TBitArray<> Reached;

		explicit FWalkable(const ADuckWorldBuilder& Land)
		{
			TArray<float> Height;
			Height.Init(-BIG_NUMBER, Side * Side);
			for (int32 I = 0; I < Side * Side; ++I)
			{
				FVector Normal;
				const float Z = Land.SampleGroundZWithNormal(FVector2D(I % Side - Half, I / Side - Half) * Cell, -1000.f, Normal);
				if (Z >= ADuckWorldBuilder::MinLandZ && Normal.Z >= .71f) Height[I] = Z;
			}
			Reached.Init(false, Side * Side);
			TArray<int32> Open;
			Open.Add(Index(FVector2D(Land.StageSpawnCenter)));
			while (!Open.IsEmpty())
			{
				const int32 I = Open.Pop();
				if (Reached[I]) continue;
				Reached[I] = true;
				for (const FIntPoint Step : {FIntPoint(1, 0), FIntPoint(-1, 0), FIntPoint(0, 1), FIntPoint(0, -1)})
				{
					const int32 X = I % Side + Step.X, Y = I / Side + Step.Y;
					if (X < 0 || Y < 0 || X >= Side || Y >= Side) continue;
					const int32 Next = Y * Side + X;
					if (Height[Next] > -BIG_NUMBER && FMath::Abs(Height[Next] - Height[I]) < 290.f) Open.Add(Next);
				}
			}
		}

		static int32 Index(const FVector2D& XY)
		{
			const int32 X = FMath::Clamp(FMath::RoundToInt(XY.X / Cell) + Half, 0, Side - 1);
			const int32 Y = FMath::Clamp(FMath::RoundToInt(XY.Y / Cell) + Half, 0, Side - 1);
			return Y * Side + X;
		}

		bool Contains(const FVector2D& XY) const
		{
			for (const FVector2D& Offset : {FVector2D(0.), FVector2D(Cell, 0.), FVector2D(-Cell, 0.), FVector2D(0., Cell), FVector2D(0., -Cell)})
			{
				if (Reached[Index(XY + Offset)]) return true;
			}
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckPartyScalingTest, "Duck.PartyScaling",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckPartyScalingTest::RunTest(const FString& Parameters)
{
	using namespace DuckParty;
	DuckScaling::Reload();

	// 1. A party of one is exactly the solo game.
	for (const float Mult : {EnemyHealthMult(1), EnemyDamageMult(1), BossHealthMult(1), BossDamageMult(1), DirectorIncomeMult(1)})
	{
		TestTrue(TEXT("Solo multiplier is exactly 1"), Mult == 1.f);
	}
	TestTrue(TEXT("Solo adds no enemies"), ExtraRoamingEnemies(1) == 0 && ExtraActiveEnemies(1) == 0);
	for (int32 Count = 1; Count <= 20; ++Count)
	{
		TestTrue(TEXT("Solo counts unchanged"), ChestCount(Count, 1) == Count && VaultCount(Count, 1) == Count &&
			ShrineCount(Count, 1) == Count && ShrineGuards(Count, 1) == Count && RewardRelics(Count, 1) == Count);
	}
	for (const int32 Gold : {1, 12, 60, 150, 99999, 250000}) TestEqual(TEXT("Solo gold unchanged"), GoldPerMember(Gold, 1), Gold);

	// 2. Every rule grows with the party, and a drop is worth more in total but less to each member.
	for (int32 P = 2; P <= MaxPlayers; ++P)
	{
		TestTrue(TEXT("Multipliers grow"), EnemyHealthMult(P) > EnemyHealthMult(P - 1) && EnemyDamageMult(P) > EnemyDamageMult(P - 1) &&
			BossHealthMult(P) > BossHealthMult(P - 1) && BossDamageMult(P) > BossDamageMult(P - 1) &&
			DirectorIncomeMult(P) > DirectorIncomeMult(P - 1));
		TestTrue(TEXT("Counts grow"), ChestCount(16, P) > ChestCount(16, P - 1) && VaultCount(4, P) > VaultCount(4, P - 1) &&
			ShrineCount(5, P) > ShrineCount(5, P - 1) && ShrineGuards(4, P) > ShrineGuards(4, P - 1) &&
			RewardRelics(2, P) > RewardRelics(2, P - 1) && ExtraRoamingEnemies(P) > ExtraRoamingEnemies(P - 1));
		TestTrue(TEXT("Gold share falls while the total rises"), GoldPerMember(100, P) < GoldPerMember(100, P - 1) &&
			GoldPerMember(100, P) * P > GoldPerMember(100, P - 1) * (P - 1));
	}
	TestEqual(TEXT("Most chests in a stage"), ChestCount(20, 4), 50);
	TestTrue(TEXT("Out of range sizes clamp"), BossHealthMult(0) == 1.f && BossHealthMult(9) == BossHealthMult(4));

	// 3. The live game.
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	auto* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(World);
	ADuckWorldBuilder* Land = nullptr;
	if (World) for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It) Land = *It;
	if (GIsEditor || !Mode || !GS || !Registry || !Land || World->GetNetMode() != NM_Standalone ||
		GS->StagePhase != EDuckStagePhase::MainMenu)
	{
		AddError(TEXT("Run in a fresh standalone arena game"));
		return false;
	}

	// Rewards. Each party size reuses one terrain, so solo stops must reappear in every larger party.
	// -DuckPartySeeds=N widens the sweep.
	TArray<int32> Seeds = {33, 1234, 98767};
	int32 ExtraSeeds = 0;
	FParse::Value(FCommandLine::Get(), TEXT("DuckPartySeeds="), ExtraSeeds);
	for (int32 I = 0; I < ExtraSeeds; ++I) Seeds.Add(7919 * (I + 1) + I);
	for (int32 Stage = 1; Stage <= DuckCampaign::Length; ++Stage)
	{
		for (const int32 Seed : Seeds)
		{
			GS->PartySize = 1;
			Land->GenerateCampaignLayout(Stage, Seed);
			const FWalkable Walkable(*Land);
			// Guards the check itself: open sea and cliffs must stay out of reach.
			const int32 WalkableCells = Walkable.Reached.CountSetBits();
			TestTrue(FString::Printf(TEXT("Stage %d walkable area is plausible (%d cells)"), Stage, WalkableCells),
				WalkableCells > 1200 && WalkableCells < Walkable.Side * Walkable.Side * 9 / 10);
			AddInfo(FString::Printf(TEXT("Stage %d walkable %d of %d"), Stage, WalkableCells, Walkable.Side * Walkable.Side));
			TArray<FVector2D> SoloChests;
			int32 SoloVaults = 0, SoloShrines = 0;
			for (int32 P = 1; P <= MaxPlayers; ++P)
			{
				GS->PartySize = P;
				Land->RefreshRewardsForParty();
				const FString Label = FString::Printf(TEXT("Stage %d seed %d party %d"), Stage, Seed, P);
				TArray<FVector2D> Chests, Shrines;
				int32 Vaults = 0;
				for (const ADuckLootChest* Chest : Live<ADuckLootChest>(World))
				{
					Chests.Add(FVector2D(Chest->GetActorLocation()));
					Vaults += Chest->bGuaranteedRareOrBetter;
				}
				for (const ADuckRiskShrine* Shrine : Live<ADuckRiskShrine>(World)) Shrines.Add(FVector2D(Shrine->GetActorLocation()));

				if (P == 1)
				{
					SoloChests = Chests;
					SoloVaults = Vaults;
					SoloShrines = Shrines.Num();
					TestTrue(Label + TEXT(" solo ranges"), Chests.Num() >= 16 && Chests.Num() <= 20 && Vaults == 4 && Shrines.Num() >= 5 && Shrines.Num() <= 6);
				}
				TestEqual(Label + TEXT(" chests"), Chests.Num(), ChestCount(SoloChests.Num(), P));
				TestEqual(Label + TEXT(" vaults"), Vaults, VaultCount(SoloVaults, P));
				TestEqual(Label + TEXT(" shrines"), Shrines.Num(), ShrineCount(SoloShrines, P));
				for (const FVector2D& Stop : SoloChests)
				{
					TestTrue(Label + TEXT(" keeps the solo layout"), Chests.ContainsByPredicate([&](const FVector2D& XY) { return XY.Equals(Stop, 1.); }));
				}

				double Closest = UE_BIG_NUMBER;
				int32 Unreachable = 0;
				for (int32 I = 0; I < Chests.Num(); ++I)
				{
					for (int32 J = 0; J < I; ++J) Closest = FMath::Min(Closest, FVector2D::Distance(Chests[I], Chests[J]));
					for (const FVector2D& Shrine : Shrines) Closest = FMath::Min(Closest, FVector2D::Distance(Chests[I], Shrine));
					if (!Walkable.Contains(Chests[I])) ++Unreachable;
				}
				for (const FVector2D& Shrine : Shrines) if (!Walkable.Contains(Shrine)) ++Unreachable;
				TestTrue(FString::Printf(TEXT("%s spacing %.0f"), *Label, Closest), Closest >= MinChestSpacing - 1.);
				TestEqual(Label + TEXT(" unreachable stops"), Unreachable, 0);
				AddInfo(FString::Printf(TEXT("%s: %d chests, %d vaults, %d shrines, closest %.0f"), *Label, Chests.Num(), Vaults, Shrines.Num(), Closest));

				// Shops move aside for the extra chests and restock without leaving the old goods behind.
				int32 Shops = 0, Offers = 0;
				for (const ADuckShop* Shop : Live<ADuckShop>(World))
				{
					if (ADuckHaven::IsNear(Shop->GetActorLocation())) continue;
					++Shops;
					const FVector2D Spot(Shop->GetActorLocation());
					TestTrue(Label + TEXT(" shop has room"), !Chests.ContainsByPredicate([&](const FVector2D& XY) { return FVector2D::Distance(XY, Spot) < 400.; }));
				}
				for (const ADuckShopOffer* Offer : Live<ADuckShopOffer>(World)) Offers += !ADuckHaven::IsNear(Offer->GetActorLocation());
				TestEqual(Label + TEXT(" shops"), Shops, DuckBalance::RewardRules().ShopsPerStage);
				TestEqual(Label + TEXT(" shop relics"), Offers, Shops * ADuckShop::Slots);

				TestEqual(Label + TEXT(" starts without free loot"), Live<ADuckLootPickup>(World).Num(), 0);
			}
		}
	}

	// Enemies and bosses at party size 1 and 4.
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	UDuckEnemyData* Sample = Registry->GetAllEnemies()[0];
	float Health[2] = {}, Attack[2] = {};
	for (int32 I = 0; I < 2; ++I)
	{
		GS->PartySize = I ? 4 : 1;
		auto* Enemy = World->SpawnActor<ADuckEnemyCharacter>(FVector(0.f, 0.f, 9000.f), FRotator::ZeroRotator, Params);
		Enemy->InitializeEnemy(Sample, 1.f);
		Health[I] = Enemy->AttributeSet->GetMaxHealth();
		Attack[I] = Enemy->AttributeSet->GetAttackPower();
		Enemy->Destroy();
	}
	TestEqual(TEXT("Solo enemy health is its base"), Health[0], FMath::RoundToFloat(Sample->BaseHealth));
	TestEqual(TEXT("Solo enemy attack is its base"), Attack[0], Sample->BaseAttackPower);
	TestEqual(TEXT("Enemy health for four"), Health[1], Health[0] * EnemyHealthMult(4), 1.f);
	TestEqual(TEXT("Enemy attack for four"), Attack[1], Attack[0] * EnemyDamageMult(4), .01f);

	APlayerController* FirstPC = World->GetFirstPlayerController();
	// A real second player, joined before the run as from the lobby.
	APlayerController* SecondPC = UGameplayStatics::CreatePlayer(World, -1, true);
	auto* First = FirstPC ? Cast<ADuckPlayerCharacter>(FirstPC->GetPawn()) : nullptr;
	auto* Second = SecondPC ? Cast<ADuckPlayerCharacter>(SecondPC->GetPawn()) : nullptr;
	if (!TestNotNull(TEXT("First hero"), First) || !TestNotNull(TEXT("Second hero"), Second)) return false;
	auto* FirstPS = First->GetPlayerState<ADuckPlayerState>();
	auto* SecondPS = Second->GetPlayerState<ADuckPlayerState>();

	TArray<ADuckBossPylon*> Pylons;
	for (ADuckBossPylon* Pylon : Land->BossPylons) if (Pylon) Pylons.Add(Pylon);
	float PylonHealth[2] = {};
	for (int32 I = 0; I < 2; ++I)
	{
		GS->PartySize = I ? 4 : 1;
		auto* Boss = World->SpawnActor<ADuckBossCharacter>(Land->BossArenaCenter + FVector(300.f, 0.f, 120.f), FRotator::ZeroRotator, Params);
		Boss->InitBossForStage(1, 1.f, Land->BossArenaCenter, Pylons);
		Health[I] = Boss->AttributeSet->GetMaxHealth();
		Attack[I] = Boss->AttributeSet->GetAttackPower();
		// Drop it to half health and report the hit to raise the barrier.
		Boss->AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Health[I] * .5f);
		Boss->AttributeSet->OnDamageTaken.Broadcast(First, 1.f, false, Boss->GetActorLocation());
		TestEqual(TEXT("Barrier uses two pylons"), Boss->RemainingActivePylons, 2);
		for (const ADuckBossPylon* Pylon : Pylons) if (Pylon->IsPylonActive()) PylonHealth[I] = Pylon->AttributeSet->GetMaxHealth();

		if (I)
		{
			// The boss takes turns rather than fixing on whoever stands closest.
			ADuckPlayerCharacter* Previous = nullptr;
			for (int32 Turn = 0; Turn < 6; ++Turn)
			{
				FBossFocus::Advance(*Boss);
				ADuckPlayerCharacter* Focus = FBossFocus::Get(*Boss);
				TestTrue(TEXT("Boss alternates targets"), Focus && Focus != Previous);
				Previous = Focus;
			}
			Previous->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Downed, 1);
			TestTrue(TEXT("Boss drops a downed target"), FBossFocus::Get(*Boss) == (Previous == First ? Second : First));
			Previous->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Downed, 0);
		}
		for (ADuckBossPylon* Pylon : Pylons) Pylon->DeactivatePylon();
		Boss->Destroy();
	}
	GS->UpdateBossHudState(false, FString(), FString(), 0.f, false);
	TestEqual(TEXT("Boss health for four"), Health[1], Health[0] * BossHealthMult(4), 2.f);
	TestEqual(TEXT("Boss attack for four"), Attack[1], Attack[0] * BossDamageMult(4), .01f);
	TestEqual(TEXT("Solo pylon health"), PylonHealth[0], 180.f);
	TestEqual(TEXT("Pylon health for four"), PylonHealth[1], 180.f * BossHealthMult(4), .1f);

	// 4. One coin pays everyone once, downed or not.
	auto* Third = World->SpawnActor<ADuckPlayerState>(Params);
	auto* Joining = World->SpawnActor<ADuckPlayerState>(Params);
	Third->SetIsDowned(true);
	Joining->SetChoosingChampion(true);
	TestTrue(TEXT("Test members registered"), GS->PlayerArray.Contains(Third) && GS->PlayerArray.Contains(Joining));
	for (const int32 P : {1, 4})
	{
		GS->PartySize = P;
		const int32 Share = GoldPerMember(80, P);
		const ADuckPlayerState* Paid[] = {FirstPS, SecondPS, Third};
		int32 Before[3];
		for (int32 I = 0; I < 3; ++I) Before[I] = Paid[I]->GetInventoryComponent()->Gold;
		auto* Coin = World->SpawnActor<ADuckLootPickup>(First->GetActorLocation() + FVector(700.f, 0.f, 100.f), FRotator::ZeroRotator, Params);
		Coin->InitAsGold(80);
		for (int32 Step = 0; Step < 60 && IsValid(Coin); ++Step) Coin->Tick(.05f);
		TestFalse(TEXT("Coin collected"), IsValid(Coin));
		if (P == 4) IDuckInteractableInterface::Execute_Interact(Coin, First);
		for (int32 I = 0; I < 3; ++I) TestEqual(TEXT("Paid once"), Paid[I]->GetInventoryComponent()->Gold - Before[I], Share);
		TestEqual(TEXT("Nobody is paid while choosing a champion"), Joining->GetInventoryComponent()->Gold, 0);
	}
	Third->Destroy();
	Joining->Destroy();

	// 5. Two players reaching for one thing.
	GS->PartySize = 2;
	auto* Chest = World->SpawnActor<ADuckLootChest>(First->GetActorLocation(), FRotator::ZeroRotator, Params);
	for (ADuckPlayerState* PS : {FirstPS, SecondPS}) PS->GetInventoryComponent()->AddGold(1000);
	const int32 ChestPurse = SecondPS->GetInventoryComponent()->Gold;
	IDuckInteractableInterface::Execute_Interact(Chest, First);
	IDuckInteractableInterface::Execute_Interact(Chest, Second);
	TestTrue(TEXT("Chest opened"), Chest->bIsOpened);
	TestEqual(TEXT("Second player keeps their gold"), SecondPS->GetInventoryComponent()->Gold, ChestPurse);
	Chest->Destroy();

	auto* Totem = World->SpawnActor<ADuckReviveTotem>(Second->GetActorLocation(), FRotator::ZeroRotator, Params);
	Totem->BindToDownedPlayer(Second);
	Second->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Downed, 1);
	SecondPS->SetIsDowned(true);
	auto* Purse = FirstPS->GetInventoryComponent();
	TestFalse(TEXT("Paid revive shows its price"), IDuckInteractableInterface::Execute_GetInteractPrompt(Totem, First).ToString().Contains(TEXT("Free")));
	const int32 Rich = Purse->Gold;
	Purse->SpendGold(Rich);
	TestTrue(TEXT("Free revive says so"), IDuckInteractableInterface::Execute_GetInteractPrompt(Totem, First).ToString().Contains(TEXT("Free")));
	Purse->AddGold(Rich);
	const int32 BeforeRevive = Purse->Gold;
	const int32 RevivePrice = Totem->ReviveGoldCost;
	IDuckInteractableInterface::Execute_Interact(Totem, First);
	IDuckInteractableInterface::Execute_Interact(Totem, First);
	TestFalse(TEXT("Teammate revived"), Second->IsDead());
	TestEqual(TEXT("Revive charged once"), BeforeRevive - Purse->Gold, RevivePrice);

	for (const int32 P : {1, 4})
	{
		GS->PartySize = P;
		for (ADuckLootPickup* Loot : Live<ADuckLootPickup>(World)) Loot->Destroy();
		auto* Shrine = World->SpawnActor<ADuckRiskShrine>(FVector(0.f, 0.f, 9000.f), FRotator::ZeroRotator, Params);
		Shrine->bActivated = true;
		Shrine->Tick(.01f);
		auto DroppedRelics = [World]
		{
			TArray<ADuckLootPickup*> Relics = Live<ADuckLootPickup>(World);
			Relics.RemoveAll([](const ADuckLootPickup* Loot) { return Loot->PickupKind != EDuckPickupKind::Relic; });
			return Relics;
		};
		TestEqual(TEXT("A shrine drops one relic"), DroppedRelics().Num(), 1);
		for (ADuckLootPickup* Loot : Live<ADuckLootPickup>(World)) Loot->Destroy();
		Shrine->Destroy();

		GS->StagePhase = EDuckStagePhase::BossFight;
		Mode->OnBossDefeated(FVector(0.f, 0.f, 9000.f));
		const TArray<ADuckLootPickup*> Relics = DroppedRelics();
		TestEqual(TEXT("A boss drops one relic for each player"), Relics.Num(), P);
		for (int32 I = 0; I < Relics.Num(); ++I)
		{
			TestTrue(TEXT("Boss relics are Common or Rare"), Relics[I]->RelicData->Rarity <= EDuckRarity::Rare);
			for (int32 J = 0; J < I; ++J) TestTrue(TEXT("Boss relics apart"), FVector::Dist2D(Relics[I]->GetActorLocation(), Relics[J]->GetActorLocation()) > 150.);
		}
		for (ADuckLootPickup* Loot : Live<ADuckLootPickup>(World)) Loot->Destroy();
	}

	// 6. The stage built behind the menu is topped up for the party that starts the run,
	// then patrols go to both of two players who split up.
	GS->PartySize = 1;
	Land->GenerateCampaignLayout(1, 33);
	GS->PartySize = 2;
	const int32 MenuChests = Live<ADuckLootChest>(World).Num();
	Mode->StartSinglePlayerRun(0);
	TestEqual(TEXT("Run start tops up the menu stage"), Live<ADuckLootChest>(World).Num(), ChestCount(MenuChests, 2));

	const auto Pack = Mode->ThreatDirector->SpawnAmbushPack(Land->StageSpawnCenter, 1.f);
	TestTrue(FString::Printf(TEXT("Shrine guards for two (%d)"), Pack.Num()), Pack.Num() >= 4 && Pack.Num() <= ShrineGuards(4, 2));
	Mode->ThreatDirector->ClearAllNonBossEnemies();

	for (ADuckPlayerCharacter* Hero : {First, Second}) Hero->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	const FVector Away = Land->StageBossPortal->GetActorLocation();
	Second->SetActorLocation(Away + (Land->StageSpawnCenter - Away).GetSafeNormal2D() * 900. + FVector(0., 0., 400.), false, nullptr, ETeleportType::TeleportPhysics);
	TSharedRef<TSet<TWeakObjectPtr<ADuckEnemyCharacter>>> NearFirst = MakeShared<TSet<TWeakObjectPtr<ADuckEnemyCharacter>>>();
	TSharedRef<TSet<TWeakObjectPtr<ADuckEnemyCharacter>>> NearSecond = MakeShared<TSet<TWeakObjectPtr<ADuckEnemyCharacter>>>();
	const double Start = World->GetTimeSeconds();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		for (ADuckEnemyCharacter* Enemy : Live<ADuckEnemyCharacter>(World))
		{
			const double A = FVector::Dist2D(Enemy->GetActorLocation(), First->GetActorLocation());
			const double B = FVector::Dist2D(Enemy->GetActorLocation(), Second->GetActorLocation());
			(A < B ? NearFirst : NearSecond)->Add(Enemy);
		}
		if (World->GetTimeSeconds() - Start < 32.) return false;
		AddInfo(FString::Printf(TEXT("Patrol members sent to each player in 32 s: %d and %d"), NearFirst->Num(), NearSecond->Num()));
		TestTrue(TEXT("Split players both draw patrols"), NearFirst->Num() >= 2 && NearSecond->Num() >= 2);
		return true;
	}));
	return true;
}

#endif
