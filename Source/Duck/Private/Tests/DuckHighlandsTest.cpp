#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Combat/DuckProjectile.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckCampaign.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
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
#include "InputKeyEventArgs.h"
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
	const auto* StatsBefore = PS->GetDuckAttributeSet();
	const float BaseHP = StatsBefore->GetMaxHealth();
	const float SavedBarrierAmount = StatsBefore->GetShield();
	Test.TestEqual(TEXT("Barrier cap matches max HP"), ASC->GetTemporaryShieldCap(), BaseHP);
	const auto* Sigil = Registry->GetAllRelics().FindByPredicate([](const UDuckRelicData* Data)
	{
		return Data && Data->RelicId == TEXT("BastionSigil");
	});
	if (Test.TestTrue(TEXT("Bastion Sigil is available"), Sigil != nullptr))
	{
		Relics->AddRelic(*Sigil, 1);
		Test.TestEqual(TEXT("Sigil adds 35 max HP"), StatsBefore->GetMaxHealth(), BaseHP + 35.f);
		Test.TestEqual(TEXT("Sigil grants no current Barrier"), StatsBefore->GetShield(), SavedBarrierAmount);
		ASC->GrantTemporaryShield(BaseHP * 3.f);
		Test.TestEqual(TEXT("Barrier stops at boosted HP"), StatsBefore->GetShield(), BaseHP + 35.f);
		Relics->AddRelic(*Sigil, 1);
		Test.TestEqual(TEXT("Stacking keeps current Barrier"), StatsBefore->GetShield(), BaseHP + 35.f);
		Test.TestEqual(TEXT("Two sigils add 70 capacity"), ASC->GetTemporaryShieldCap(), BaseHP + 70.f);
		Relics->ClearRelics();
		Test.TestEqual(TEXT("Removing sigils trims excess Barrier"), StatsBefore->GetShield(), BaseHP);
		ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), SavedBarrierAmount);
	}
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
	auto ClearProjectiles = [&]()
	{
		TArray<ADuckProjectile*> Existing;
		for (TActorIterator<ADuckProjectile> It(World); It; ++It) Existing.Add(*It);
		for (ADuckProjectile* Proj : Existing) if (IsValid(Proj)) Proj->Destroy();
	};
	auto CollectFriendlyProjectiles = [&]()
	{
		TArray<ADuckProjectile*> Out;
		for (TActorIterator<ADuckProjectile> It(World); It; ++It)
		{
			if (IsValid(*It) && !It->IsActorBeingDestroyed() && It->bFriendlyToPlayers) Out.Add(*It);
		}
		return Out;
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
			const auto Chance = UDuckAttributeSet::GetCritChanceAttribute();
			const float SavedChance = ASC->GetNumericAttributeBase(Chance);
			ASC->SetNumericAttributeBase(Chance, -1.f);
			Movement->SetMovementMode(MOVE_Falling);
			ClearProjectiles();
			Movement->Velocity.Z = 100.;
			Hit(1);
			Test.TestEqual(TEXT("Kite ignores ascending hits"), CollectFriendlyProjectiles().Num(), 0);
			Movement->Velocity.Z = -100.;
			Hit(1);
			Test.TestTrue(TEXT("Kite rebounds on descending hit"), Movement->HandlePendingLaunch() && Movement->Velocity.Z > 0.);
			const TArray<ADuckProjectile*> DiveWaves = CollectFriendlyProjectiles();
			Test.TestEqual(TEXT("Two kites unleash 2 dive Crescent Waves"), DiveWaves.Num(), 2);
			for (const ADuckProjectile* Wave : DiveWaves)
			{
				Test.TestTrue(TEXT("Kite dive wave uses CrescentWave style and Proc=0"),
					Wave->VisualStyle == EDuckProjectileStyle::CrescentWave && Wave->ProcCoefficient == 0.f);
			}
			ClearProjectiles();
			ASC->SetNumericAttributeBase(Chance, SavedChance);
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
	for (FName Id : {FName("GaleFan"), FName("GlassCrown"), FName("SpringDrum"), FName("AnchorBell"), FName("BriarMirror"),
		FName("MeteorBoot"), FName("HoneyKey"), FName("FoxMask"), FName("ShardUrchin"), FName("LuckyAbacus"),
		FName("SoulChalice"), FName("LotusWard")})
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
		else if (Id == TEXT("MeteorBoot"))
		{
			auto Land = [&](float Speed)
			{
				FGameplayEventData Event;
				Event.EventTag = DuckTags::Event_Combat_OnLand;
				Event.Instigator = Hero;
				Event.Target = Hero;
				Event.EventMagnitude = Speed;
				ASC->HandleGameplayEvent(Event.EventTag, &Event);
			};
			auto* NearMove = Targets[0]->GetCharacterMovement();
			auto* FarMove = Targets[2]->GetCharacterMovement();
			// Discard any pending launches from earlier combo tests.
			NearMove->HandlePendingLaunch();
			FarMove->HandlePendingLaunch();
			ClearProjectiles();
			Land(599.f);
			Test.TestFalse(TEXT("Soft landing does not launch"), NearMove->HandlePendingLaunch());
			Test.TestEqual(TEXT("Soft landing spawns no shockwaves"), CollectFriendlyProjectiles().Num(), 0);
			Land(600.f);
			Test.TestTrue(TEXT("Two boots launch at threshold"), NearMove->HandlePendingLaunch() &&
				FMath::IsNearlyEqual(NearMove->Velocity.Z, 750., 0.1));
			Test.TestFalse(TEXT("Boots spare targets at six metres"), FarMove->HandlePendingLaunch());
			Test.TestEqual(TEXT("Two boots unleash 6 radial Shockwave Crescents"), CollectFriendlyProjectiles().Num(), 6);
			ClearProjectiles();
			Land(900.f);
			Test.TestFalse(TEXT("Boot cooldown blocks repeat launch"), NearMove->HandlePendingLaunch());
			Test.TestEqual(TEXT("Boot cooldown blocks repeat waves"), CollectFriendlyProjectiles().Num(), 0);
		}
		else if (Id == TEXT("HoneyKey"))
		{
			const auto* Stats = PS->GetDuckAttributeSet();
			const float SavedHealth = Stats->GetHealth();
			auto* Chest = World->SpawnActor<ADuckLootChest>(Hero->GetActorLocation() + FVector(0, 1000, 0), FRotator::ZeroRotator, Params);
			if (Test.TestNotNull(TEXT("Honey Key test chest"), Chest))
			{
				ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth() * 0.5f);
				Inv->AddGold(Chest->GoldCost);
				Chest->Interact_Implementation(Hero);
				Test.TestTrue(TEXT("Two keys heal 35% of missing HP"), FMath::IsNearlyEqual(Stats->GetHealth(), Stats->GetMaxHealth() * 0.675f, 0.01f));
				const float After = Stats->GetHealth();
				Chest->Interact_Implementation(Hero);
				Test.TestEqual(TEXT("Opened chest cannot heal twice"), Stats->GetHealth(), After);
				ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), SavedHealth);
				Chest->Destroy();
			}
		}
		else if (Id == TEXT("FoxMask"))
		{
			if (Test.TestEqual(TEXT("Fox Mask has one effect"), (*Entry)->Procs.Num(), 1))
			{
				const auto& Mask = (*Entry)->Procs[0];
				Test.TestEqual(TEXT("One mask recharges in two seconds"), Mask.GetCooldown(1), 2.f);
				Test.TestTrue(TEXT("Two masks recharge in 1.95 seconds"), FMath::IsNearlyEqual(Mask.GetCooldown(2), 1.95f));
				Test.TestTrue(TEXT("Mask cooldown cannot turn negative"), Mask.GetCooldown(50) >= 0.f);
			}
			const FRotator SavedRotation = Targets[1]->GetActorRotation();
			const auto TowardHero = (Hero->GetActorLocation() - Targets[1]->GetActorLocation()).GetSafeNormal2D();
			Targets[1]->SetActorRotation(TowardHero.Rotation());
			ClearProjectiles();
			Hit(1);
			Test.TestEqual(TEXT("Front hit gives no mask waves"), CollectFriendlyProjectiles().Num(), 0);
			Targets[1]->SetActorRotation((-TowardHero).Rotation());
			Hit(1);
			const TArray<ADuckProjectile*> MaskWaves = CollectFriendlyProjectiles();
			Test.TestEqual(TEXT("Two masks unleash 3 piercing Crescent Waves from behind"), MaskWaves.Num(), 3);
			for (const ADuckProjectile* Wave : MaskWaves)
			{
				Test.TestTrue(TEXT("Mask wave is piercing CrescentWave with Proc=0"),
					Wave->VisualStyle == EDuckProjectileStyle::CrescentWave && Wave->RemainingPierces >= 1 && Wave->ProcCoefficient == 0.f);
			}
			ClearProjectiles();
			Hit(1);
			Test.TestEqual(TEXT("Mask cooldown blocks repeat backstab"), CollectFriendlyProjectiles().Num(), 0);
			Targets[1]->SetActorRotation(SavedRotation);
		}
		else if (Id == TEXT("ShardUrchin"))
		{
			const auto* Stats = PS->GetDuckAttributeSet();
			const float SavedBarrier = Stats->GetShield();
			const float Before = Health();
			const float FarHealth = Targets[3]->GetDuckAttributeSet()->GetHealth();
			auto DamageBarrier = [&]()
			{
				Targets[1]->GetDuckASC()->ApplyDamageToTarget(Hero, 10.f, 0.f, DuckTags::Damage_Physical);
			};
			ClearProjectiles();
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), 20.f);
			DamageBarrier();
			Test.TestEqual(TEXT("Partial barrier loss does not burst"), Health(), Before);
			Test.TestEqual(TEXT("Partial barrier loss spawns no shards"), CollectFriendlyProjectiles().Num(), 0);
			DamageBarrier();
			Test.TestEqual(TEXT("Enemy hit broke the barrier"), Stats->GetShield(), 0.f);
			const float After = Health();
			Test.TestTrue(TEXT("Two urchins burst for at least 270% AP"), Before - After >= FMath::RoundToFloat(Stats->GetAttackPower() * 2.7f));
			Test.TestEqual(TEXT("Urchin excludes distant enemies"), Targets[3]->GetDuckAttributeSet()->GetHealth(), FarHealth);
			Test.TestEqual(TEXT("Two urchins fire 8 radial Crystal Shards"), CollectFriendlyProjectiles().Num(), 8);
			ClearProjectiles();
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), 10.f);
			DamageBarrier();
			Test.TestEqual(TEXT("Urchin cooldown blocks second break"), Health(), After);
			Test.TestEqual(TEXT("Urchin cooldown blocks repeat shards"), CollectFriendlyProjectiles().Num(), 0);
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), SavedBarrier);
		}
		else if (Id == TEXT("LuckyAbacus"))
		{
			const int32 Before = Inv->Gold;
			Hit(0, DuckTags::Event_Combat_OnKill);
			Hit(1, DuckTags::Event_Combat_OnKill);
			Damaged();
			Hit(0, DuckTags::Event_Combat_OnKill);
			Hit(1, DuckTags::Event_Combat_OnKill);
			Test.TestEqual(TEXT("Damage resets kill streak"), Inv->Gold, Before);
			Hit(2, DuckTags::Event_Combat_OnKill);
			Test.TestEqual(TEXT("Two abacuses pay on third kill"), Inv->Gold, Before + 12);
			Hit(3, DuckTags::Event_Combat_OnKill);
			Test.TestEqual(TEXT("Payout resets kill streak"), Inv->Gold, Before + 12);
		}
		else if (Id == TEXT("SoulChalice"))
		{
			const auto HP = UDuckAttributeSet::GetHealthAttribute();
			const float SavedHP = ASC->GetNumericAttributeBase(HP);
			ASC->SetNumericAttributeBase(HP, 40.f);
			Hit(0, DuckTags::Event_Combat_OnKill);
			Test.TestTrue(TEXT("Two chalices heal 18 + 8.4 HP"), FMath::IsNearlyEqual(StatsBefore->GetHealth(), 66.4f, 0.001f));
			Hit(1, DuckTags::Event_Combat_OnKill);
			Test.TestTrue(TEXT("Chalice cooldown blocks an immediate second heal"), FMath::IsNearlyEqual(StatsBefore->GetHealth(), 66.4f, 0.001f));
			if (Test.TestEqual(TEXT("Chalice has one effect"), (*Entry)->Procs.Num(), 1))
			{
				const auto& Heal = (*Entry)->Procs[0];
				Test.TestEqual(TEXT("Chalice cooldown in seconds"), Heal.InternalCooldown, 0.6f);
				Test.TestEqual(TEXT("Chalice ally range in cm"), Heal.Radius, 1600.f);
			}
			ASC->SetNumericAttributeBase(HP, SavedHP);
		}
		else if (Id == TEXT("LotusWard"))
		{
			const auto Barrier = UDuckAttributeSet::GetShieldAttribute();
			const float SavedBarrier = ASC->GetNumericAttributeBase(Barrier);
			ASC->SetNumericAttributeBase(Barrier, 0.f);
			Damaged();
			Test.TestTrue(TEXT("Two wards grant 44 + 24.2 Barrier"), FMath::IsNearlyEqual(StatsBefore->GetShield(), 68.2f, 0.001f));
			ASC->SetNumericAttributeBase(Barrier, SavedBarrier);
		}
		Relics->ClearRelics();
	}
	FConfigFile RelicSettings;
	const FString RelicPath = FPaths::ProjectConfigDir() / TEXT("Balance/Relics.ini");
	FString RelicText;
	Test.TestTrue(TEXT("Read relic tuning"), FFileHelper::LoadFileToString(RelicText, *RelicPath));
	RelicSettings.ProcessInputFileContents(RelicText, RelicPath);
	auto CommonPercent = [&](FName Id, const TCHAR* Key)
	{
		float Percent = 0.f;
		const FString Section = TEXT("Relic.") + Id.ToString();
		Test.TestTrue(Section + TEXT(" has a positive bonus"), RelicSettings.GetFloat(*Section, Key, Percent) && Percent > 0.f);
		return Percent;
	};
	auto CommonRelic = [&](FName Id) -> UDuckRelicData*
	{
		const auto* Entry = Registry->GetAllRelics().FindByPredicate([Id](const UDuckRelicData* Data) { return Data && Data->RelicId == Id; });
		if (!Test.TestTrue(Id.ToString() + TEXT(" has a common relic asset"), Entry && (*Entry)->IsAsset() &&
			(*Entry)->Rarity == EDuckRarity::Common && (*Entry)->Procs.IsEmpty())) return nullptr;
		return *Entry;
	};
	for (FName Id : {FName("SwiftSpool"), FName("HawksEye")})
	{
		auto* Relic = CommonRelic(Id);
		if (!Relic) continue;
		auto Value = [&]() { return Id == TEXT("SwiftSpool") ? StatsBefore->GetAttackSpeed() : StatsBefore->GetCritChance(); };
		const float Bonus = CommonPercent(Id, Id == TEXT("SwiftSpool") ? TEXT("AttackSpeedPercent") : TEXT("CritChancePercent")) / 100.f;
		const float Before = Value();
		for (int32 Count = 1; Count <= 2; ++Count)
		{
			Relics->AddRelic(Relic, 1);
			Test.TestTrue(FString::Printf(TEXT("%s adds its configured bonus at %d copies"), *Id.ToString(), Count),
				FMath::IsNearlyEqual(Value(), Before + Bonus * Count, 0.0001f));
		}
		Relics->ClearRelics();
		Test.TestTrue(Id.ToString() + TEXT(" removal restores the base stat"), FMath::IsNearlyEqual(Value(), Before, 0.0001f));
	}
	const auto* Seal = Registry->GetAllRelics().FindByPredicate([](const UDuckRelicData* Data)
	{
		return Data && Data->RelicId == TEXT("ExecutionerSeal");
	});
	if (Test.TestTrue(TEXT("Executioner's Seal asset is available"), Seal && (*Seal)->IsAsset()))
	{
		const auto Chance = UDuckAttributeSet::GetCritChanceAttribute();
		const float SavedChance = ASC->GetNumericAttributeBase(Chance);
		ASC->SetNumericAttributeBase(Chance, -1.f);
		auto* Victim = Targets[0];
		auto* EnemyASC = Victim->GetDuckASC();
		const auto HP = UDuckAttributeSet::GetHealthAttribute();
		const auto MaxHP = UDuckAttributeSet::GetMaxHealthAttribute();
		const float SavedMax = EnemyASC->GetNumericAttributeBase(MaxHP);
		const float SavedHP = EnemyASC->GetNumericAttributeBase(HP);
		EnemyASC->SetNumericAttributeBase(MaxHP, 1000.f);
		auto CheckDamage = [&](float StartHP, float ExpectedDamage, const TCHAR* Label)
		{
			EnemyASC->SetNumericAttributeBase(HP, StartHP);
			ASC->ApplyDamageToTarget(Victim, 100.f, 0.f, DuckTags::Damage_Physical);
			Test.TestEqual(Label, StartHP - Victim->GetDuckAttributeSet()->GetHealth(), ExpectedDamage);
		};
		CheckDamage(349.f, 100.f, TEXT("No Seal gives no finisher"));
		Relics->AddRelic(*Seal, 1);
		CheckDamage(350.f, 100.f, TEXT("One Seal excludes exactly 35%"));
		CheckDamage(349.f, 140.f, TEXT("One Seal adds 40% below 35%"));
		Relics->AddRelic(*Seal, 1);
		CheckDamage(360.f, 100.f, TEXT("Two Seals exclude exactly 36%"));
		CheckDamage(359.f, 160.f, TEXT("Two Seals add 60% below 36%"));
		Relics->AddRelic(*Seal, 1);
		CheckDamage(370.f, 100.f, TEXT("Three Seals exclude exactly 37%"));
		CheckDamage(369.f, 180.f, TEXT("Three Seals add 80% below 37%"));
		Relics->ClearRelics();
		if (auto* Knuckle = CommonRelic(TEXT("IronKnuckle")))
		{
			const float AttackPower = StatsBefore->GetAttackPower();
			const float Percent = CommonPercent(Knuckle->RelicId, TEXT("OutgoingDamagePercent"));
			Relics->AddRelic(Knuckle, 1);
			Test.TestTrue(TEXT("One knuckle preserves fractional bonuses"), FMath::IsNearlyEqual(StatsBefore->GetDamageBonus(), Percent / 100.f));
			CheckDamage(900.f, FMath::RoundToFloat(100.f + Percent), TEXT("One knuckle boosts outgoing damage"));
			Relics->AddRelic(Knuckle, 1);
			CheckDamage(900.f, FMath::RoundToFloat(100.f + Percent * 2.f), TEXT("Two knuckles double the damage bonus"));
			EnemyASC->SetNumericAttributeBase(HP, 900.f);
			ASC->ApplyDamageToTarget(Victim, 0.f, 2.f, DuckTags::Damage_Physical);
			Test.TestEqual(TEXT("Knuckles also amplify AP-scaled hits"), 900.f - Victim->GetDuckAttributeSet()->GetHealth(),
				FMath::RoundToFloat(AttackPower * 2.f * (1.f + Percent * 2.f / 100.f)));
			Test.TestEqual(TEXT("Knuckles leave Attack Power unchanged"), StatsBefore->GetAttackPower(), AttackPower);
			Relics->ClearRelics();
			CheckDamage(900.f, 100.f, TEXT("Removing knuckles restores outgoing damage"));
		}
		EnemyASC->SetNumericAttributeBase(MaxHP, SavedMax);
		EnemyASC->SetNumericAttributeBase(HP, SavedHP);
		ASC->SetNumericAttributeBase(Chance, SavedChance);
	}
	// Attack-Weave Synergy: composable projectile forms, modifiers, order independence and chest stacking.
	{
		const auto Chance = UDuckAttributeSet::GetCritChanceAttribute();
		const float SavedChance = ASC->GetNumericAttributeBase(Chance);
		ASC->SetNumericAttributeBase(Chance, -1.f);
		auto Give = [&](FName Id, int32 Count = 1)
		{
			const auto* Entry = Registry->GetAllRelics().FindByPredicate([Id](const UDuckRelicData* Data)
			{
				return Data && Data->RelicId == Id;
			});
			if (Test.TestTrue(Id.ToString() + TEXT(" Synergy asset"), Entry != nullptr)) Relics->AddRelic(*Entry, Count);
		};
		auto Strike = [&]() { ASC->ApplyDamageToTarget(Targets[0], 10.f, 0.f, DuckTags::Damage_Physical); };
		ClearProjectiles();
		Give(TEXT("ExecutionerSeal"), 2);
		Give(TEXT("IronKnuckle"));
		{
			const FDuckSynergyProfile SealProfile = Relics->GetSynergyProfile();
			Test.TestTrue(TEXT("ExecutionerSeal activates wave trigger"), SealProfile.bHasWaveTrigger);
			Test.TestEqual(TEXT("ExecutionerSeal requires 3 hits"), SealProfile.WaveHitsRequired, 3);
			Test.TestEqual(TEXT("Two ExecutionerSeals launch 2 waves"), SealProfile.WaveCount, 2);
			Test.TestEqual(TEXT("One IronKnuckle grants 180cm blast radius"), SealProfile.BlastRadius, 180.f);
		}
		Strike();
		Strike();
		Test.TestEqual(TEXT("No synergy waves before third hit"), CollectFriendlyProjectiles().Num(), 0);
		Strike();
		{
			const TArray<ADuckProjectile*> Waves = CollectFriendlyProjectiles();
			Test.TestEqual(TEXT("Two ExecutionerSeals launch 2 Crescent Waves on third hit"), Waves.Num(), 2);
			for (const ADuckProjectile* Wave : Waves)
			{
				Test.TestTrue(TEXT("Wave carries CrescentWave style, 180cm blast and Proc=0"),
					Wave->VisualStyle == EDuckProjectileStyle::CrescentWave
					&& Wave->ExplosionRadius == 180.f
					&& Wave->ProcCoefficient == 0.f);
			}
		}
		ClearProjectiles();
		Strike();
		Strike();
		Test.TestEqual(TEXT("Pending hits below 3 spawn no waves"), CollectFriendlyProjectiles().Num(), 0);
		Relics->ClearRelics();
		Give(TEXT("ExecutionerSeal"));
		Give(TEXT("IronKnuckle"));
		Strike();
		Test.TestEqual(TEXT("ClearRelics resets pending wave counter"), CollectFriendlyProjectiles().Num(), 0);
		Relics->ClearRelics();

		const FVector SavedDirection = Hero->LastDashDirection;
		Hero->LastDashDirection = Hero->GetActorForwardVector();
		FDuckSynergyProfile ForwardProfile;
		for (bool bReverse : {false, true})
		{
			ClearProjectiles();
			if (bReverse)
			{
				Give(TEXT("GaleFan"));
				Give(TEXT("WindrunnerBell"), 2);
			}
			Give(TEXT("GlacialHeart"));
			Give(TEXT("VoltCoil"));
			Give(TEXT("IronKnuckle"));
			if (!bReverse)
			{
				Give(TEXT("WindrunnerBell"), 2);
				Give(TEXT("GaleFan"));
			}
			const FDuckSynergyProfile Profile = Relics->GetSynergyProfile();
			Test.TestTrue(TEXT("GaleFan activates dash trigger with 2 crescents"), Profile.bHasDashTrigger && Profile.DashCount == 2);
			Test.TestEqual(TEXT("Synergy Pierce count"), Profile.PierceCount, 1);
			Test.TestEqual(TEXT("Synergy Bounce count"), Profile.BounceCount, 1);
			Test.TestEqual(TEXT("Synergy Blast radius"), Profile.BlastRadius, 180.f);
			Test.TestEqual(TEXT("Synergy Chill duration"), Profile.ChillDuration, 1.0f);
			Test.TestEqual(TEXT("Synergy Frost+Lightning elements"), static_cast<int32>(Profile.ElementFlags),
				static_cast<int32>(DuckSynergyElement::Frost | DuckSynergyElement::Lightning));
			if (!bReverse)
			{
				ForwardProfile = Profile;
			}
			else
			{
				Test.TestEqual(TEXT("Order-independent DashCount"), Profile.DashCount, ForwardProfile.DashCount);
				Test.TestEqual(TEXT("Order-independent Pierce"), Profile.PierceCount, ForwardProfile.PierceCount);
				Test.TestEqual(TEXT("Order-independent Bounce"), Profile.BounceCount, ForwardProfile.BounceCount);
				Test.TestEqual(TEXT("Order-independent Blast"), Profile.BlastRadius, ForwardProfile.BlastRadius);
				Test.TestEqual(TEXT("Order-independent Chill"), Profile.ChillDuration, ForwardProfile.ChillDuration);
				Test.TestEqual(TEXT("Order-independent Elements"), static_cast<int32>(Profile.ElementFlags), static_cast<int32>(ForwardProfile.ElementFlags));
			}

			Hit(0, DuckTags::Event_Combat_OnDodge);
			const TArray<ADuckProjectile*> DashWaves = CollectFriendlyProjectiles();
			if (Test.TestEqual(FString::Printf(TEXT("Dash spawns 2 composed synergy waves (reverse=%d)"), bReverse), DashWaves.Num(), 2))
			{
				for (const ADuckProjectile* Wave : DashWaves)
				{
					Test.TestTrue(TEXT("Dash wave style"), Wave->VisualStyle == EDuckProjectileStyle::CrescentWave);
					Test.TestEqual(TEXT("Dash wave pierce"), Wave->RemainingPierces, Profile.PierceCount);
					Test.TestEqual(TEXT("Dash wave bounce"), Wave->RemainingBounces, Profile.BounceCount);
					Test.TestEqual(TEXT("Dash wave blast"), Wave->ExplosionRadius, Profile.BlastRadius);
					Test.TestEqual(TEXT("Dash wave chill"), Wave->ChillDuration, Profile.ChillDuration);
					Test.TestEqual(TEXT("Dash wave elements"), static_cast<int32>(Wave->ReplicatedElementFlags), static_cast<int32>(Profile.ElementFlags));
					Test.TestEqual(TEXT("Dash wave loop-safe Proc=0"), Wave->ProcCoefficient, 0.f);
				}
			}
			ClearProjectiles();
			Relics->ClearRelics();
		}
		Hero->LastDashDirection = SavedDirection;
		ASC->SetNumericAttributeBase(Chance, SavedChance);

		Give(TEXT("SwiftSpool"));
		auto* Chest = World->SpawnActor<ADuckLootChest>(Hero->GetActorLocation() + FVector(0, 950, 0), FRotator::ZeroRotator, Params);
		if (Test.TestNotNull(TEXT("Stack test chest"), Chest))
		{
			Chest->bEquipmentChest = true;
			Test.TestNull(TEXT("Equipment cannot copy"), Chest->GetStackOffer(Hero));
			Chest->bEquipmentChest = false;
			Chest->bGuaranteedRareOrBetter = true;
			Test.TestNull(TEXT("Vault cannot copy"), Chest->GetStackOffer(Hero));
			Chest->bGuaranteedRareOrBetter = false;
			const FName Id(TEXT("SwiftSpool"));
			Inv->AddGold(Chest->GoldCost);
			const int32 Gold = Inv->Gold;
			Chest->TryStackRelic(Hero, Id, 2, Chest->GoldCost);
			Chest->TryStackRelic(Hero, Id, 1, Chest->GoldCost + 1);
			Chest->TryStackRelic(Hero, TEXT("IronKnuckle"), 1, Chest->GoldCost);
			Test.TestEqual(TEXT("Stale offers never spend gold"), Inv->Gold, Gold);
			Chest->TryStackRelic(Hero, Id, 1, Chest->GoldCost);
			Chest->TryStackRelic(Hero, Id, 2, Chest->GoldCost);
			Test.TestEqual(TEXT("One chest grants one direct copy"), Relics->GetRelicStacksById(Id), 2);
			Test.TestEqual(TEXT("Copy pays once"), Inv->Gold, Gold - Chest->GoldCost);
			Chest->Destroy();
		}
		Relics->ClearRelics();
	}
	// Use the real damage calculation so crit scaling, rounding and killing blows are tested together.
	const auto* Fang = Registry->GetAllRelics().FindByPredicate([](const UDuckRelicData* Data)
	{
		return Data && Data->RelicId == TEXT("CrimsonFang");
	});
	if (Test.TestTrue(TEXT("Crimson Fang asset is available"), Fang && (*Fang)->IsAsset()))
	{
		PS->ResetRunStats();
		const auto* Stats = PS->GetDuckAttributeSet();
		const auto* Class = PS->GetSelectedClass();
		if (!Test.TestNotNull(TEXT("Progression test class"), Class)) return;
		const float InitialMaxHP = Stats->GetMaxHealth();
		const float InitialPower = Stats->GetAttackPower();
		Test.TestEqual(TEXT("New run starts at level one"), PS->GetRunLevel(), 1);
		Test.TestEqual(TEXT("New run has no XP"), PS->GetRunXP(), 0);
		Test.TestEqual(TEXT("First level requires 50 XP"), PS->GetXPToNextLevel(), 50);
		Test.TestEqual(TEXT("Base health regen"), PS->GetHealthRegenPerSecond(), 1.f);
		const auto Chance = UDuckAttributeSet::GetCritChanceAttribute();
		const auto Multiplier = UDuckAttributeSet::GetCritMultiplierAttribute();
		const auto HP = UDuckAttributeSet::GetHealthAttribute();
		const float SavedChance = ASC->GetNumericAttributeBase(Chance);
		const float SavedMultiplier = ASC->GetNumericAttributeBase(Multiplier);
		const float SavedHP = Stats->GetHealth();
		const float CritBefore = Stats->GetCritChance();
		const float StealBefore = Stats->GetLifeSteal();
		Relics->AddRelic(*Fang, 1);
		Test.TestTrue(TEXT("Fang adds six points of crit"), FMath::IsNearlyEqual(Stats->GetCritChance(), CritBefore + 0.06f));
		Test.TestEqual(TEXT("Fang gives no passive lifesteal"), Stats->GetLifeSteal(), StealBefore);
		ASC->SetNumericAttributeBase(Multiplier, 2.f);
		ASC->SetNumericAttributeBase(HP, 40.f);
		auto Strike = [&](float Scale, bool bCrit, bool bLethal, float ExpectedHeal, const TCHAR* Label)
		{
			auto* Victim = World->SpawnActor<ADuckEnemyCharacter>(Hero->GetActorLocation() + FVector(0, 900, 0), FRotator::ZeroRotator, Params);
			if (!Test.TestNotNull(TEXT("Fang target"), Victim)) return;
			Victim->InitializeEnemy(Registry->GetAllEnemies()[0], 100.f);
			if (bLethal) Victim->GetDuckASC()->SetNumericAttributeBase(HP, 1.f);
			// Offset passive crit bonuses so the noncrit cases are deterministic.
			ASC->SetNumericAttributeBase(Chance, bCrit ? 1.f : -1.f);
			Test.TestEqual(TEXT("Forced crit chance"), Stats->GetCritChance(), bCrit ? 1.f : 0.f);
			const float Before = Stats->GetHealth();
			ASC->ApplyDamageToTarget(Victim, 0.f, Scale, DuckTags::Damage_Physical);
			Test.TestEqual(TEXT("Fang test killing blow"), Victim->IsDead(), bLethal);
			Test.TestTrue(Label, FMath::IsNearlyEqual(Stats->GetHealth() - Before, ExpectedHeal, 0.001f));
			if (!bLethal) Victim->Destroy();
		};
		Strike(4.f, false, false, 0.f, TEXT("A heavy nonlethal hit does not heal"));
		Test.TestEqual(TEXT("Nonlethal hits and despawns give no XP"), PS->GetRunXP(), 0);
		Strike(2.999f, false, true, 0.f, TEXT("Rounding cannot qualify a sub-300% kill"));
		Test.TestEqual(TEXT("Standard enemy awards 10 XP"), PS->GetRunXP(), 10);
		if (auto* Knuckle = CommonRelic(TEXT("IronKnuckle")))
		{
			Relics->AddRelic(Knuckle, 1);
			Strike(2.99f, false, true, 0.f, TEXT("Iron Knuckle cannot qualify a 299% attack for Fang"));
		}
		Relics->ClearRelics();
		Relics->AddRelic(*Fang, 1);
		if (Seal && *Seal)
		{
			Relics->AddRelic(*Seal, 1);
			Strike(2.99f, false, true, 0.f, TEXT("Executioner's Seal cannot qualify a 299% attack for Fang"));
		}
		Strike(1.49f, true, true, 0.f, TEXT("A 298% crit kill does not heal"));
		Test.TestEqual(TEXT("Four kills are short of level two"), PS->GetRunXP(), 40);
		const float FangHeal = 6.f + Stats->GetMaxHealth() * 0.006f;
		Strike(1.5f, true, true, FangHeal, TEXT("A doubled 150% kill heals 6 plus 0.6% of max HP"));
		Test.TestEqual(TEXT("Fifth kill grants a level"), PS->GetRunLevel(), 2);
		Test.TestEqual(TEXT("Exact threshold consumes earned XP"), PS->GetRunXP(), 0);
		Test.TestEqual(TEXT("Next threshold increases"), PS->GetXPToNextLevel(), 75);
		Test.TestTrue(TEXT("Level adds 15% of class HP"), FMath::IsNearlyEqual(Stats->GetMaxHealth(), InitialMaxHP + Class->BaseMaxHealth * 0.15f, 0.01f));
		Test.TestTrue(TEXT("Level adds 10% of class power, excluding weapon"), FMath::IsNearlyEqual(Stats->GetAttackPower(), InitialPower + Class->BaseAttackPower * 0.1f, 0.01f));
		Test.TestEqual(TEXT("Level increases regen"), PS->GetHealthRegenPerSecond(), 1.5f);
		PS->AddRunXP(75 + 100 + 7);
		Test.TestEqual(TEXT("One XP grant can cross two thresholds"), PS->GetRunLevel(), 4);
		Test.TestEqual(TEXT("Extra XP carries over"), PS->GetRunXP(), 7);
		Test.TestEqual(TEXT("Regen stacks with each level"), PS->GetHealthRegenPerSecond(), 2.5f);
		PS->ResetRunStats();
		Test.TestEqual(TEXT("Reset removes levels"), PS->GetRunLevel(), 1);
		Test.TestEqual(TEXT("Reset removes partial XP"), PS->GetRunXP(), 0);
		Test.TestEqual(TEXT("Reset restores original power"), Stats->GetAttackPower(), InitialPower);
		Test.TestEqual(TEXT("Reset restores original HP cap"), Stats->GetMaxHealth(), InitialMaxHP);
		Relics->ClearRelics();
		Relics->AddRelic(*Fang, 1);
		Strike(3.f, false, true, FangHeal, TEXT("A 300% noncrit kill gives the same heal"));
		ASC->SetNumericAttributeBase(Chance, SavedChance);
		Relics->AddRelic(*Fang, 1);
		Test.TestTrue(TEXT("Two fangs add twelve points of crit"), FMath::IsNearlyEqual(Stats->GetCritChance(), CritBefore + 0.12f));
		Strike(3.5f, false, true, 2.f * FangHeal, TEXT("Two fangs double both parts of the heal"));
		Relics->ClearRelics();
		ASC->SetNumericAttributeBase(Chance, SavedChance);
		ASC->SetNumericAttributeBase(Multiplier, SavedMultiplier);
		ASC->SetNumericAttributeBase(HP, SavedHP);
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
	int32 RarityCounts[5] = {0, 0, 0, 0, 0};
	for (const UDuckRelicData* Relic : Registry->GetAllRelics())
	{
		if (static_cast<uint8>(Relic->Rarity) < UE_ARRAY_COUNT(RarityCounts))
		{
			++RarityCounts[static_cast<uint8>(Relic->Rarity)];
		}
		TSet<FName> Stats;
		CollectStats(Stats, Relic->PassiveStatBonus);
		const bool bEffect = !Relic->Procs.IsEmpty() || Relic->RelicId == TEXT("ExecutionerSeal");
		if (Relic->RelicId == TEXT("CrimsonFang"))
		{
			TestTrue(TEXT("Crimson Fang grants only crit chance and one kill heal"),
				Stats.Num() == 1 && FMath::IsNearlyEqual(Relic->PassiveStatBonus.CritChance, 0.06f) &&
				Relic->Procs.Num() == 1 && Relic->Procs[0].TriggerEventTag == DuckTags::Event_Combat_OnKill &&
				Relic->Procs[0].ProcType == EDuckRelicProcType::VampiricHeal);
		}
		else
		{
			TestTrue(Relic->RelicId.ToString() + TEXT(" has either stats or an effect"), Stats.IsEmpty() == bEffect);
		}
		for (const auto& Proc : Relic->Procs) CollectStats(Stats, Proc.TempBuffStats);
		TestTrue(Relic->RelicId.ToString() + TEXT(" grants at most two bonus stats"), Stats.Num() <= 2);
	}
	TestEqual(TEXT("Relic catalog holds 31 relics"), Registry->GetAllRelics().Num(), 31);
	TestEqual(TEXT("Common relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Common)], 10);
	TestEqual(TEXT("Uncommon relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Uncommon)], 8);
	TestEqual(TEXT("Rare relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Rare)], 7);
	TestEqual(TEXT("Epic relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Epic)], 4);
	TestEqual(TEXT("Legendary relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Legendary)], 2);
	{
		bool bAllRareOrBetter = true;
		for (int32 Roll = 0; Roll < 50; ++Roll)
		{
			const UDuckRelicData* Pick = Registry->GetRandomRelic(true);
			if (!Pick || Pick->Rarity < EDuckRarity::Rare)
			{
				bAllRareOrBetter = false;
				break;
			}
		}
		TestTrue(TEXT("GetRandomRelic(true) always returns Rare or better"), bAllRareOrBetter);

		int32 CommonRolls = 0;
		int32 LegendaryRolls = 0;
		bool bAllValid = true;
		for (int32 Roll = 0; Roll < 200; ++Roll)
		{
			const UDuckRelicData* Pick = Registry->GetRandomRelic(false);
			if (!Pick)
			{
				bAllValid = false;
				break;
			}
			if (Pick->Rarity == EDuckRarity::Common) ++CommonRolls;
			else if (Pick->Rarity == EDuckRarity::Legendary) ++LegendaryRolls;
		}
		TestTrue(TEXT("GetRandomRelic(false) returns valid relics and weights Common above Legendary"),
			bAllValid && CommonRolls > LegendaryRolls);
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
	// Capture the copy choice and the resolved Synergy build on the regular player camera.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Stage]()
	{
		if (!Stage.IsValid()) return true;
		auto* Game = Stage->GetWorld();
		auto* PC = Game->GetFirstPlayerController();
		auto* Hero = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		if (!Hero) return true;
		for (TActorIterator<ADuckLootChest> It(Game); It; ++It)
		{
			if (It->bEquipmentChest || It->bGuaranteedRareOrBetter) continue;
			const FVector Eye = It->GetActorLocation() + FVector(200, 0, 110);
			Hero->SetActorLocationAndRotation(Eye, FRotator(0, 180, 0), false, nullptr, ETeleportType::TeleportPhysics);
			PC->SetControlRotation(FRotator(-18, 180, 0));
			break;
		}
		auto* Relics = PC->GetPlayerState<ADuckPlayerState>()->GetRelicComponent();
		Relics->ClearRelics();
		for (auto* R : UDuckContentRegistry::Get(Game)->GetAllRelics())
		{
			if (R->RelicId == TEXT("GaleFan") || R->RelicId == TEXT("WindrunnerBell") || R->RelicId == TEXT("IronKnuckle") ||
				R->RelicId == TEXT("VoltCoil") || R->RelicId == TEXT("GlacialHeart")) Relics->AddRelic(R);
		}
		return true;
	}));
	for (bool bInventory : {false, true})
	{
		const FString Shot = Output / (bInventory ? TEXT("synergy-inventory.png") : TEXT("synergy-chest.png"));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Stage, bInventory]()
		{
			if (!Stage.IsValid()) return;
			auto* PC = CastChecked<ADuckPlayerController>(Stage->GetWorld()->GetFirstPlayerController());
			PC->bShowInventoryOverlay = bInventory;
			if (!bInventory)
			{
				FGameplayEventData Event;
				Event.EventTag = DuckTags::Event_Combat_OnDodge;
				Event.Target = PC->GetPawn();
				PC->GetPlayerState<ADuckPlayerState>()->GetDuckASC()->HandleGameplayEvent(Event.EventTag, &Event);
			}
		}, 0.6f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Shot]()
		{
			FScreenshotRequest::RequestScreenshot(Shot, false, false);
		}, 0.08f));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Shot](){ return IFileManager::Get().FileSize(*Shot) > 0; },
			[this](){ AddError(TEXT("Missing Synergy capture")); return true; }, 10.f));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Stage]()
	{
		if (!Stage.IsValid()) return true;
		auto* PC = CastChecked<ADuckPlayerController>(Stage->GetWorld()->GetFirstPlayerController());
		PC->bShowInventoryOverlay = false;
		PC->GetPlayerState<ADuckPlayerState>()->GetRelicComponent()->ClearRelics();
		return true;
	}));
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
			int32 Drops = 0;
			for (TActorIterator<ADuckLootPickup> It(Game); It; ++It)
			{
				if (Seen.Contains(*It)) continue;
				Seen.Add(*It);
				++Drops;
				if (Chest->bEquipmentChest)
					TestTrue(TEXT("Equipment only, excluding held gear"), It->ItemData && It->ItemData != Inv->ActiveItem && !It->RelicData);
				else
					TestTrue(TEXT("Relic only, respecting vault rarity"), It->RelicData && !It->ItemData &&
						(!Chest->bGuaranteedRareOrBetter || It->RelicData->Rarity >= EDuckRarity::Rare));
			}
			TestEqual(TEXT("One main reward"), Drops, 1);
		}
		for (int32 Index = 1; Index <= DuckCampaign::Length + 1; ++Index)
		{
			if (Index > 1) GameMode->StartStage(Index);
			const auto Roster = DuckBalance::StageEnemies(Index);
			const bool bHighlands = DuckCampaign::Stage(Index) == 1;
			TestEqual(TEXT("Stage roster size"), Roster.Num(), bHighlands ? 4 : (Index == 5 ? 5 : 3));
			TestEqual(TEXT("Borer joins the Highlands rotation"), Roster.Contains(FName(TEXT("RiftBorer"))), bHighlands);
			// High threat would unlock every type without the roster filter.
			const auto Pack = GameMode->ThreatDirector->SpawnAmbushPack(Layout->StageSpawnCenter, 10.f);
			TestFalse(TEXT("Shrine summoned guardians"), Pack.IsEmpty());
			for (const auto& Enemy : Pack)
			{
				if (!TestTrue(TEXT("Live guardian"), Enemy.IsValid())) continue;
				TestEqual(TEXT("Guardian variant"), int32(Enemy->EncounterStage), DuckCampaign::Stage(Index));
				AddInfo(FString::Printf(TEXT("Guardian %d %s"), Index, *Enemy->EnemyId.ToString()));
				TestTrue(TEXT("Guardian belongs to stage roster"), Roster.Contains(Enemy->EnemyId));
			}
		}
		CheckDuckEquipment(*this, *GameMode);
	}, 0.f));
	// Exercise the same entry, build editing and exit paths as the solo sandbox HUD.
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Stage]()
	{
		if (!Stage.IsValid()) return;
		auto* PC = CastChecked<ADuckPlayerController>(Stage->GetWorld()->GetFirstPlayerController());
		PC->ServerReturnToMainMenu();
		PC->OpenCharacterSelect();
	}, 0.1f));
	auto SandboxShot = [this, Output](const FString& Name)
	{
		const FString Shot = Output / (Name + TEXT(".png"));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Shot]()
		{
			FScreenshotRequest::RequestScreenshot(Shot, false, false);
		}, 0.3f));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Shot](){ return IFileManager::Get().FileSize(*Shot) > 0; },
			[this](){ AddError(TEXT("Missing sandbox screenshot")); return true; }, 10.f));
	};
	SandboxShot(TEXT("sandbox-select"));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Stage]()
	{
		if (!Stage.IsValid()) return true;
		auto* PC = Stage->GetWorld()->GetFirstPlayerController();
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::B, IE_Pressed, 1.f));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, Stage]()
	{
		if (!Stage.IsValid()) return;
		auto* PC = CastChecked<ADuckPlayerController>(Stage->GetWorld()->GetFirstPlayerController());
		PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::B, IE_Released, 0.f));
		if (!TestTrue(TEXT("B starts paused sandbox"), PC->IsSandbox() && PC->bSandboxPanelOpen && PC->IsSoloPaused())) return;
		auto* PS = PC->GetPlayerState<ADuckPlayerState>();
		auto* Relics = PS->GetRelicComponent();
		for (auto* Relic : UDuckContentRegistry::Get(PC)->GetAllRelics())
		{
			if (Relic->RelicId == TEXT("IronKnuckle"))
			{
				for (int32 i = 0; i < 3; ++i) PC->AdjustSandboxRelic(Relic, 1);
				PC->AdjustSandboxRelic(Relic, -1);
			}
			if (Relic->RelicId == TEXT("WindrunnerBell") || Relic->RelicId == TEXT("GlacialHeart") ||
				Relic->RelicId == TEXT("VoltCoil")) PC->AdjustSandboxRelic(Relic, 1);
		}
		TestEqual(TEXT("Sandbox stacks after decrement"), Relics->GetTotalRelicCount(), 5);
		TestEqual(TEXT("Sandbox live Synergy blast radius"), Relics->GetSynergyProfile().BlastRadius, 225.f);
		TestTrue(TEXT("Sandbox passives updated"), FMath::IsNearlyEqual(PS->GetDuckAttributeSet()->GetDamageBonus(), 0.15f));
	}, 0.15f));
	SandboxShot(TEXT("sandbox-relics"));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Stage]()
	{
		if (!Stage.IsValid()) return true;
		auto* PC = CastChecked<ADuckPlayerController>(Stage->GetWorld()->GetFirstPlayerController());
		if (!PC->IsSandbox()) return true;
		PC->SandboxTab = 1;
		auto* Inv = PC->GetPlayerState<ADuckPlayerState>()->GetInventoryComponent();
		for (auto* Item : UDuckContentRegistry::Get(PC)->GetAllItems())
		{
			if (Item->ItemId == TEXT("StormcallerBell") || Item->ItemId == TEXT("VoidfangEdge")) PC->EquipSandboxItem(Item);
		}
		TestTrue(TEXT("Sandbox gear slots"), Inv->EquippedWeapon && Inv->EquippedWeapon->ItemId == TEXT("VoidfangEdge") &&
			Inv->ActiveItem && Inv->ActiveItem->ItemId == TEXT("StormcallerBell"));
		return true;
	}));
	SandboxShot(TEXT("sandbox-gear"));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Stage]()
	{
		if (!Stage.IsValid()) return true;
		auto* Game = Stage->GetWorld();
		auto* PC = CastChecked<ADuckPlayerController>(Game->GetFirstPlayerController());
		if (!PC->IsSandbox()) return true;
		auto* PS = PC->GetPlayerState<ADuckPlayerState>();
		auto* Relics = PS->GetRelicComponent();
		PC->SpawnSandboxPack();
		TActorIterator<ADuckEnemyCharacter> Enemy(Game);
		TestTrue(TEXT("Sandbox pack resumes action"), Enemy && !Game->IsPaused() && !PC->bSandboxPanelOpen);
		if (Enemy)
		{
			Enemy->GetDuckASC()->ApplyDamageToTarget(PC->GetPawn(), 100000.f, 0.f, DuckTags::Damage_Physical);
			TestEqual(TEXT("Sandbox death protection"), PS->GetDuckAttributeSet()->GetHealth(), 1.f);
			PC->bSandboxImmortal = false;
			Enemy->GetDuckASC()->ApplyDamageToTarget(PC->GetPawn(), 100000.f, 0.f, DuckTags::Damage_Physical);
			TestTrue(TEXT("Unprotected sandbox can be downed"), PS->IsDowned());
		}
		PC->ServerRestartRun();
		TestTrue(TEXT("Sandbox F6 clears enemies and keeps build"), PC->IsSandbox() &&
			!TActorIterator<ADuckEnemyCharacter>(Game) && !PS->IsDowned() && Relics->GetTotalRelicCount() == 5);
		TestEqual(TEXT("Reset restores HP"), PS->GetDuckAttributeSet()->GetHealth(), PS->GetDuckAttributeSet()->GetMaxHealth());
		PC->ToggleSandboxPanel();
		PC->ClearSandboxRelics();
		TestEqual(TEXT("Sandbox clears passives"), PS->GetDuckAttributeSet()->GetDamageBonus(), 0.f);
		auto* Sample = UDuckContentRegistry::Get(PC)->GetAllRelics()[0];
		PC->AdjustSandboxRelic(Sample, 1);
		PC->ServerReturnToMainMenu();
		PC->EmbarkSelectedClass();
		PC->AdjustSandboxRelic(Sample, 1);
		TestTrue(TEXT("Normal run is isolated from sandbox"), !PC->IsSandbox() && !PC->bSandboxPanelOpen &&
			!Game->IsPaused() && !Relics->GetTotalRelicCount() && Game->GetAuthGameMode<ADuckGameMode>()->ThreatDirector->IsComponentTickEnabled());
		return true;
	}));
	return true;
}

#endif
