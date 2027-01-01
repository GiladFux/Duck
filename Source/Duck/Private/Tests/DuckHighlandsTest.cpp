#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Components/StaticMeshComponent.h"
#include "UI/DuckIconPaths.h"
#include "GAS/DuckAbilities.h"
#include "Combat/DuckEmberOrb.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "Combat/DuckHazardZone.h"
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
#include "GAS/DuckDamageDetails.h"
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
#include "World/DuckShop.h"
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
		Test.TestEqual(TEXT("Sigil adds 20 max HP"), StatsBefore->GetMaxHealth(), BaseHP + 20.f);
		Test.TestEqual(TEXT("Sigil grants no current Barrier"), StatsBefore->GetShield(), SavedBarrierAmount);
		ASC->GrantTemporaryShield(BaseHP * 3.f);
		Test.TestEqual(TEXT("Barrier stops at boosted HP"), StatsBefore->GetShield(), BaseHP + 20.f);
		Relics->AddRelic(*Sigil, 1);
		Test.TestEqual(TEXT("Stacking keeps current Barrier"), StatsBefore->GetShield(), BaseHP + 20.f);
		Test.TestEqual(TEXT("Two sigils add 40 capacity"), ASC->GetTemporaryShieldCap(), BaseHP + 40.f);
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
		if (Relic->RelicId != TEXT("SunfireLantern")) continue;
		Relics->AddRelic(Relic, 1);
		const float Before = Health();
		for (int32 I = 0; I < 5; ++I) Hit(1);
		Test.TestEqual(TEXT("Lantern itself deals no damage"), Health(), Before);
		Test.TestTrue(TEXT("Five hits add up to 5%"), FMath::IsNearlyEqual(Targets[1]->GetBonusDamageTaken(), 0.05f, 0.0001f));
		Relics->AddRelic(Relic, 1);
		Hit(0);
		Test.TestTrue(TEXT("Two lanterns mark for 2%"), FMath::IsNearlyEqual(Targets[0]->GetBonusDamageTaken(), 0.02f, 0.0001f));
		Relics->ClearRelics();
		// Later checks need clean targets.
		for (int32 I : {0, 1})
		{
			const FVector Place = Targets[I]->GetActorLocation();
			Targets[I]->Destroy();
			Targets[I] = World->SpawnActor<ADuckEnemyCharacter>(Place, FRotator::ZeroRotator, Params);
			Targets[I]->InitializeEnemy(Registry->GetAllEnemies()[0], 100.f);
		}
	}
	// Maestro's Lyre boosts every kind of relic damage by 15% per copy, and nothing else.
	{
		auto Find = [&](FName Id)
		{
			auto* const* Entry = Registry->GetAllRelics().FindByPredicate([Id](const UDuckRelicData* Data) { return Data && Data->RelicId == Id; });
			return Entry ? *Entry : nullptr;
		};
		auto* Lyre = Find(TEXT("MaestroLyre"));
		Test.TestTrue(TEXT("Maestro's Lyre has a replicated asset"), Lyre && Lyre->IsAsset());
		const auto Chance = UDuckAttributeSet::GetCritChanceAttribute();
		const float SavedChance = ASC->GetNumericAttributeBase(Chance);
		ASC->SetNumericAttributeBase(Chance, -1.f);
		auto HealthOf = [&](int32 I) { return Targets[I]->GetDuckAttributeSet()->GetHealth(); };
		auto ShotScale = [&]()
		{
			const auto Shots = CollectFriendlyProjectiles();
			return Shots.IsEmpty() ? 0.f : Shots[0]->AttackPowerScale;
		};
		auto Check = [&](const TCHAR* Label, FName Id, float ExpectedPerLyre, TFunctionRef<float()> Measure)
		{
			float Results[3] = {};
			for (int32 Copies = 0; Copies < 3; ++Copies)
			{
				Relics->ClearRelics();
				Relics->ResetProcState();
				ClearProjectiles();
				if (!Id.IsNone()) Relics->AddRelic(Find(Id), 1);
				if (Copies > 0) Relics->AddRelic(Lyre, Copies);
				Results[Copies] = Measure();
			}
			ClearProjectiles();
			for (int32 Copies = 1; Copies < 3; ++Copies)
			{
				Test.TestTrue(FString::Printf(TEXT("%s with %d lyres: %.3f from %.3f"), Label, Copies, Results[Copies], Results[0]),
					Results[0] > 0.f && FMath::IsNearlyEqual(Results[Copies] / Results[0], 1.f + ExpectedPerLyre * Copies, 0.02f));
			}
		};
		auto DamageTo = [&](int32 Victim, TFunctionRef<void()> Act)
		{
			const float Before = HealthOf(Victim);
			Act();
			return Before - HealthOf(Victim);
		};
		// Ember Core: a 15% chance per kill, checked on its own, then made certain to measure the damage.
		auto Orbs = [&]()
		{
			TArray<ADuckEmberOrb*> Out;
			for (TActorIterator<ADuckEmberOrb> It(World); It; ++It) if (!It->IsActorBeingDestroyed()) Out.Add(*It);
			return Out;
		};
		auto ClearOrbs = [&]() { for (auto* Orb : Orbs()) Orb->Destroy(); };
		if (auto* Ember = Find(TEXT("EmberCore")); Test.TestTrue(TEXT("Ember Core has its proc"), Ember && Ember->Procs.Num() == 1))
		{
			auto& Proc = Ember->Procs[0];
			Test.TestTrue(TEXT("Ember Core is 22%, 100% [+100%] damage, always 8 m, no cooldown"),
				FMath::IsNearlyEqual(Proc.BaseProcChance, 0.22f) && Proc.ChancePerExtraStack == 0.f &&
				FMath::IsNearlyEqual(Proc.BaseMagnitude, 1.f) && FMath::IsNearlyEqual(Proc.MagnitudePerExtraStack, 1.f) &&
				Proc.Radius == 800.f && Proc.RadiusPerExtraStack == 0.f && Proc.InternalCooldown == 0.f && Proc.Duration == 2.f);
			Relics->AddRelic(Ember, 1);
			// Some 130 blasts follow, and the later checks need everyone alive.
			for (auto* Target : Targets)
			{
				Target->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 1000000.f);
				Target->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 1000000.f);
			}
			for (auto* Target : Targets) Target->SetActorLocation(Target->GetActorLocation() + FVector(0.f, 0.f, 20000.f));
			for (int32 I = 0; I < 600; ++I) Hit(0, DuckTags::Event_Combat_OnKill);
			const int32 Seen = Orbs().Num();
			Test.TestTrue(FString::Printf(TEXT("Ember Core triggers on about 132 of 600 kills (%d)"), Seen), Seen > 92 && Seen < 172);
			ClearOrbs();
			for (auto* Target : Targets) Target->SetActorLocation(Target->GetActorLocation() - FVector(0.f, 0.f, 20000.f));

			TGuardValue<float> Certain(Proc.BaseProcChance, 1.f);
			// Damage lands in whole points, so use enough Attack Power to see the percentages.
			const auto Power = UDuckAttributeSet::GetAttackPowerAttribute();
			const float SavedPower = ASC->GetNumericAttributeBase(Power);
			ASC->SetNumericAttributeBase(Power, 1000.f);
			Check(TEXT("Ember Core blast"), TEXT("EmberCore"), 0.15f, [&]() { return DamageTo(1, [&]() { Hit(0, DuckTags::Event_Combat_OnKill); }); });
			ClearOrbs();
			auto OrbValue = [&](TFunctionRef<float(ADuckEmberOrb&)> Read)
			{
				Hit(0, DuckTags::Event_Combat_OnKill);
				const auto Found = Orbs();
				const float Value = Found.Num() == 1 ? Read(*Found[0]) : 0.f;
				ClearOrbs();
				return Value;
			};
			Check(TEXT("Ember Core orb"), TEXT("EmberCore"), 0.15f, [&]() { return OrbValue([](ADuckEmberOrb& Orb) { return Orb.DamagePerSecond; }); });

			Relics->ClearRelics();
			Relics->AddRelic(Ember, 2);
			Test.TestEqual(TEXT("Two cores burn for 160% per second"), OrbValue([](ADuckEmberOrb& Orb) { return Orb.DamagePerSecond; }), 1.6f, 0.001f);
			Test.TestEqual(TEXT("Two cores still reach 8 m"), OrbValue([](ADuckEmberOrb& Orb) { return Orb.Radius; }), 800.f);

			// Burn a target through a whole orb: 2 s at 80% must equal one 160% hit, however long it lasts per tick.
			Relics->ClearRelics();
			const float Reference = DamageTo(1, [&]() { ASC->ApplyDamageToTarget(Targets[1], 0.f, 1.6f, DuckTags::Damage_Fire, 0.f); });
			auto BurnThrough = [&](float Duration)
			{
				auto* Orb = World->SpawnActorDeferred<ADuckEmberOrb>(ADuckEmberOrb::StaticClass(), FTransform(Targets[1]->GetActorLocation()), PC->GetPawn(), PC->GetPawn(), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
				Orb->Duration = Duration;
				Orb->FinishSpawning(FTransform(Targets[1]->GetActorLocation()));
				return DamageTo(1, [&]() { for (int32 I = 0; I < 200 && !Orb->IsActorBeingDestroyed(); ++I) Orb->Tick(0.05f); });
			};
			const float Full = BurnThrough(2.f), Longer = BurnThrough(2.4f);
			Test.TestTrue(FString::Printf(TEXT("A 2 s orb deals 160%% Attack Power (%.2f vs %.2f)"), Full, Reference), Full > 0.f && FMath::IsNearlyEqual(Full, Reference, Reference * 0.05f));
			Test.TestTrue(FString::Printf(TEXT("20%% more time deals 20%% more (%.2f vs %.2f)"), Longer, Full), FMath::IsNearlyEqual(Longer / Full, 1.2f, 0.03f));

			ASC->SetNumericAttributeBase(Power, SavedPower);

			// Evergreen Bonsai lengthens relic and ability effects by 20% per copy.
			TGuardValue<UDuckRelicData*> UseBonsai(Lyre, Find(TEXT("EvergreenBonsai")));
			Test.TestTrue(TEXT("Evergreen Bonsai has a replicated asset"), Lyre && Lyre->IsAsset());
			auto TagTime = [](ADuckCharacterBase* Who, FGameplayTag Tag)
			{
				float Left = 0.f, Total = 0.f;
				Who->GetDuckASC()->GetCooldownRemainingForTag(Tag, Left, Total);
				Who->GetDuckASC()->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(Tag));
				return Total;
			};
			auto Scythe = [&](TFunctionRef<float(ADuckProjectile&)> Measure)
			{
				FGameplayAbilitySpec Spec(UGA_DuckShadowFan::StaticClass());
				ASC->GiveAbilityAndActivateOnce(Spec);
				float Value = 0.f;
				for (auto* Shot : CollectFriendlyProjectiles()) if (Shot->VisualStyle == EDuckProjectileStyle::Scythe) Value = Measure(*Shot);
				ClearProjectiles();
				ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(GetDefault<UGA_DuckShadowFan>()->CooldownTag));
				return Value;
			};
			Check(TEXT("Bonsai: fire orb"), TEXT("EmberCore"), 0.2f, [&]() { return OrbValue([](ADuckEmberOrb& Orb) { return Orb.Duration; }); });
			Check(TEXT("Bonsai: orb damage stays"), TEXT("EmberCore"), 0.f, [&]() { return OrbValue([](ADuckEmberOrb& Orb) { return Orb.DamagePerSecond; }); });
			Check(TEXT("Bonsai: Riptide Comb stun"), TEXT("RiptideComb"), 0.2f, [&]()
			{
				Hit(0, DuckTags::Event_Combat_OnDodge);
				return TagTime(Targets[0], DuckTags::State_Stunned);
			});
			Check(TEXT("Bonsai: Glacial Heart slow"), TEXT("GlacialHeart"), 0.2f, [&]() { return Relics->GetSynergyProfile().SlowDuration; });
			Check(TEXT("Bonsai: Glacial Heart field"), TEXT("GlacialHeart"), 0.2f, [&]()
			{
				Hit(1);
				float Time = 0.f;
				TArray<ADuckHazardZone*> Zones;
				for (TActorIterator<ADuckHazardZone> It(World); It; ++It) if (It->bDamagesEnemies && !It->bDamagesPlayers) Zones.Add(*It);
				for (auto* Zone : Zones) { Time = Zone->ActiveDuration; Zone->Destroy(); }
				return Time;
			});
			Check(TEXT("Bonsai: Whirling Scythe"), NAME_None, 0.2f, [&]() { return Scythe([](ADuckProjectile& Shot) { return Shot.GetHuntDuration(); }); });
			Relics->ClearRelics();
			Test.TestEqual(TEXT("Nothing is longer without it"), UDuckRelicComponent::GetDurationScale(PC->GetPawn()), 1.f);
			Test.TestEqual(TEXT("Enemies are not affected"), UDuckRelicComponent::GetDurationScale(Targets[0]), 1.f);

			// Brass Spyglass widens relics and abilities by 20% per copy.
			TGuardValue<UDuckRelicData*> UseSpyglass(Lyre, Find(TEXT("BrassSpyglass")));
			Test.TestTrue(TEXT("Brass Spyglass has a replicated asset"), Lyre && Lyre->IsAsset());
			Check(TEXT("Spyglass: fire orb radius"), TEXT("EmberCore"), 0.2f, [&]() { return OrbValue([](ADuckEmberOrb& Orb) { return Orb.Radius; }); });
			Check(TEXT("Spyglass: orb damage stays"), TEXT("EmberCore"), 0.f, [&]() { return OrbValue([](ADuckEmberOrb& Orb) { return Orb.DamagePerSecond; }); });
			Check(TEXT("Spyglass: frost field radius"), TEXT("GlacialHeart"), 0.2f, [&]()
			{
				Hit(1);
				float Size = 0.f;
				TArray<ADuckHazardZone*> Zones;
				for (TActorIterator<ADuckHazardZone> It(World); It; ++It) if (It->bDamagesEnemies && !It->bDamagesPlayers) Zones.Add(*It);
				for (auto* Zone : Zones) { Size = Zone->Radius; Zone->Destroy(); }
				return Size;
			});
			Check(TEXT("Spyglass: Whirling Scythe radius"), NAME_None, 0.2f, [&]() { return Scythe([](ADuckProjectile& Shot) { return Shot.GetHuntRadius(); }); });
			{
				// How far the sword reaches, measured with a foe that steps away.
				APawn* Hero = PC->GetPawn();
				auto SwordReach = [&](int32 Copies)
				{
					Relics->ClearRelics();
					if (Copies > 0) Relics->AddRelic(Lyre, Copies);
					float Best = 0.f;
					for (float Distance = 100.f; Distance < 1200.f; Distance += 10.f)
					{
						auto* Foe = World->SpawnActor<ADuckEnemyCharacter>(Hero->GetActorLocation() + Hero->GetActorForwardVector() * Distance, FRotator::ZeroRotator, Params);
						if (!Foe) continue;
						Foe->InitializeEnemy(Registry->GetAllEnemies()[0], 100.f);
						const float Before = Foe->GetDuckAttributeSet()->GetHealth() + Foe->GetDuckAttributeSet()->GetShield();
						FGameplayAbilitySpec Spec(UGA_DuckMeleeCombo::StaticClass());
						ASC->GiveAbilityAndActivateOnce(Spec);
						ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(GetDefault<UGA_DuckMeleeCombo>()->CooldownTag));
						if (Foe->GetDuckAttributeSet()->GetHealth() + Foe->GetDuckAttributeSet()->GetShield() < Before) Best = Distance;
						Foe->Destroy();
					}
					return Best;
				};
				const float Bare = SwordReach(0), Long = SwordReach(2);
				Test.TestTrue(FString::Printf(TEXT("Two spyglasses lengthen the sword (%.0f to %.0f cm)"), Bare, Long), Bare > 0.f && Long > Bare * 1.25f && Long < Bare * 1.55f);
				ClearProjectiles();
			}
			Relics->ClearRelics();
			Test.TestEqual(TEXT("Nothing is wider without it"), UDuckRelicComponent::GetAreaScale(PC->GetPawn()), 1.f);
			Test.TestEqual(TEXT("Enemies keep their size"), UDuckRelicComponent::GetAreaScale(Targets[0]), 1.f);
		}
		Check(TEXT("Meteor Boot shockwave"), TEXT("MeteorBoot"), 0.15f, [&]()
		{
			return DamageTo(0, [&]()
			{
				FGameplayEventData Event;
				Event.EventTag = DuckTags::Event_Combat_OnLand;
				Event.Instigator = Event.Target = PC->GetPawn();
				Event.EventMagnitude = 1200.f;
				ASC->HandleGameplayEvent(Event.EventTag, &Event);
			});
		});
		Check(TEXT("Volt Coil shock"), TEXT("VoltCoil"), 0.15f, [&]() { return DamageTo(0, [&]() { Hit(0); }); });
		Check(TEXT("Volt Coil orb"), TEXT("VoltCoil"), 0.15f, [&]() { Hit(0); return ShotScale(); });
		Check(TEXT("Aether Prism shot"), TEXT("AetherPrism"), 0.15f, [&]()
		{
			Relics->TryLaunchReadyOrbitals(PC->GetPawn()->GetActorLocation(), PC->GetPawn()->GetActorForwardVector());
			return ShotScale();
		});
		Check(TEXT("Glacial Heart frost"), TEXT("GlacialHeart"), 0.15f, [&]()
		{
			Hit(1);
			float Damage = 0.f;
			TArray<ADuckHazardZone*> Zones;
			for (TActorIterator<ADuckHazardZone> It(World); It; ++It)
			{
				if (It->bDamagesEnemies && !It->bDamagesPlayers) Zones.Add(*It);
			}
			for (auto* Zone : Zones)
			{
				Damage = Zone->DamageAmount;
				Zone->Destroy();
			}
			return Damage;
		});
		Check(TEXT("Briar Mirror split"), TEXT("BriarMirror"), 0.15f, [&]()
		{
			auto* Shot = World->SpawnActor<ADuckProjectile>(PC->GetPawn()->GetActorLocation() + FVector(0.f, 0.f, 400.f), FRotator::ZeroRotator, Params);
			Relics->StampRangedProjectile(Shot);
			return Shot->SplitDamageRatio;
		});
		// Relic shots are boosted once, so their own splits keep the plain share.
		Check(TEXT("Split share of a relic shot"), TEXT("BriarMirror"), 0.f, [&]()
		{
			Relics->AddRelic(Find(TEXT("AetherPrism")), 1);
			Relics->TryLaunchReadyOrbitals(PC->GetPawn()->GetActorLocation(), PC->GetPawn()->GetActorForwardVector());
			const auto Shots = CollectFriendlyProjectiles();
			return Shots.IsEmpty() ? 0.f : Shots[0]->SplitDamageRatio;
		});
		auto Attack = [&]() { return DamageTo(1, [&]() { ASC->ApplyDamageToTarget(Targets[1], 0.f, 1.f, DuckTags::Damage_Physical, 0.f); }); };
		Check(TEXT("Your own attack"), NAME_None, 0.f, Attack);
		Check(TEXT("Attack with Iron Knuckle"), TEXT("IronKnuckle"), 0.f, Attack);
		// The knuckle is for attacks and abilities, the lyre for relics. A big foe counts for both.
		{
			auto HitFrom = [&](FName Source) { return DamageTo(1, [&]() { ASC->ApplyDamageToTarget(Targets[1], 0.f, 4.f, DuckTags::Damage_Physical, 0.f, nullptr, nullptr, nullptr, Source); }); };
			auto Compare = [&](const TCHAR* Label, FName Id, FName Source, float Expected)
			{
				Relics->ClearRelics();
				const float Plain = HitFrom(Source);
				Relics->AddRelic(Find(Id), 1);
				const float Boosted = HitFrom(Source);
				Test.TestTrue(FString::Printf(TEXT("%s: %.0f from %.0f"), Label, Boosted, Plain), Plain > 0.f && FMath::IsNearlyEqual(Boosted / Plain, Expected, 0.02f));
			};
			Compare(TEXT("Iron Knuckle boosts an attack"), TEXT("IronKnuckle"), NAME_None, 1.15f);
			Compare(TEXT("Iron Knuckle boosts a shot that Kingfisher Beak carries on"), TEXT("IronKnuckle"), TEXT("KingfisherBeak"), 1.15f);
			Compare(TEXT("Iron Knuckle leaves relic damage alone"), TEXT("IronKnuckle"), TEXT("GaleFan"), 1.f);
			Compare(TEXT("Giantsbane Arrow ignores common foes"), TEXT("CometFletching"), NAME_None, 1.f);
			TGuardValue<EDuckEliteAffix> Elite(Targets[1]->EliteAffix, EDuckEliteAffix::Voltaic);
			Compare(TEXT("Giantsbane Arrow boosts attacks on an elite"), TEXT("CometFletching"), NAME_None, 1.125f);
			Compare(TEXT("Giantsbane Arrow boosts relics on an elite"), TEXT("CometFletching"), TEXT("GaleFan"), 1.125f);
		}
		Relics->ClearRelics();
		Relics->ResetProcState();
		for (auto* Target : Targets) Target->GetCharacterMovement()->StopMovementImmediately();
		ASC->SetNumericAttributeBase(Chance, SavedChance);
	}
	int32 Tested = 0;
	for (auto* Relic : Registry->GetAllRelics())
	{
		if (Relic->Procs.IsEmpty()) continue;
		const auto Type = Relic->Procs[0].ProcType;
		if (Type != EDuckRelicProcType::Undertow && Type != EDuckRelicProcType::AirRebound) continue;
		Test.TestTrue(Relic->RelicId.ToString() + TEXT(" has a replicated asset"), Relic->IsAsset());
		Relics->AddRelic(Relic, 2);
		if (Type == EDuckRelicProcType::Undertow)
		{
			auto Dodges = [&](int32 Rolls)
			{
				int32 Count = 0;
				for (int32 I = 0; I < Rolls; ++I) Count += Relics->TryDodgeHit();
				return Count;
			};
			Test.TestEqual(TEXT("Comb dodges nothing before a dash"), Dodges(20), 0);
			Hit(0, DuckTags::Event_Combat_OnDodge);
			const int32 Dodged = Dodges(200);
			Test.TestTrue(FString::Printf(TEXT("Comb dodges about half of 200 hits (%d)"), Dodged), Dodged > 60 && Dodged < 140);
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
			Test.TestEqual(TEXT("Two kites still fire one crescent"), DiveWaves.Num(), 1);
			for (const ADuckProjectile* Wave : DiveWaves)
			{
				Test.TestTrue(TEXT("Kite crescent triggers on-hit relics, but not the Kite again"),
					Wave->VisualStyle == EDuckProjectileStyle::CrescentWave && Wave->ProcCoefficient == 1.f && Wave->ProcChain.Contains(TEXT("KingsKite")));
			}
			ClearProjectiles();
			ASC->SetNumericAttributeBase(Chance, SavedChance);
		}
		Relics->ClearRelics();
		++Tested;
	}
	Test.TestEqual(TEXT("New relic effects exercised"), Tested, 2);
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
	for (FName Id : {FName("GaleFan"), FName("GlassCrown"), FName("SpringDrum"), FName("AnchorBell"),
		FName("MeteorBoot"), FName("HoneyKey"), FName("FoxMask"), FName("LuckyAbacus"),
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
			Test.TestTrue(TEXT("Two crowns protect for 1.5s at quarter HP"),
				ASC->GetCooldownRemainingForTag(Tag, Remaining, Duration) && FMath::IsNearlyEqual(Duration, 1.5f));
			Test.TestTrue(TEXT("Crown heals back to 40% HP"), FMath::IsNearlyEqual(Stats->GetHealth(), Stats->GetMaxHealth() * 0.4f, 0.1f));
			Test.TestTrue(TEXT("Crown waits 2 minutes, 20% less per copy"), FMath::IsNearlyEqual((*Entry)->Procs[0].GetCooldown(1), 120.f, 0.001f) &&
				FMath::IsNearlyEqual((*Entry)->Procs[0].GetCooldown(2), 96.f, 0.001f) && FMath::IsNearlyEqual((*Entry)->Procs[0].GetCooldown(3), 76.8f, 0.001f));
			ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(Tag));
			Damaged();
			Test.TestFalse(TEXT("Crown cooldown outlasts protection"), ASC->HasMatchingGameplayTag(Tag));
			ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), SavedHealth);
		}
		else if (Id == TEXT("SpringDrum"))
		{
			const auto* Stats = PS->GetDuckAttributeSet();
			Test.TestTrue(TEXT("Two drums cut 7% twice"), FMath::IsNearlyEqual(Stats->GetCooldownReduction(), 1.f - 0.93f * 0.93f, 0.0001f));
			const auto* Special = GetDefault<UGA_DuckSupernovaRing>();
			Test.TestTrue(TEXT("Drums shorten abilities"), FMath::IsNearlyEqual(Special->GetEffectiveCooldown(ASC), Special->BaseCooldown * 0.93f * 0.93f, 0.001f));
			Relics->AddRelic(*Entry, 12);
			Test.TestTrue(TEXT("Fourteen drums leave a third of the cooldown"), FMath::IsNearlyEqual(1.f - Stats->GetCooldownReduction(), 0.362f, 0.001f));
		}
		else if (Id == TEXT("AnchorBell"))
		{
			const auto Barrier = UDuckAttributeSet::GetShieldAttribute();
			const float SavedBarrier = ASC->GetNumericAttributeBase(Barrier);
			ASC->SetNumericAttributeBase(Barrier, 0.f);
			auto* Move = Targets[3]->GetCharacterMovement();
			const FVector TowardHero = (Hero->GetActorLocation() - Targets[3]->GetActorLocation()).GetSafeNormal2D();
			Hit(3, DuckTags::Event_Combat_OnCrit);
			Test.TestTrue(TEXT("Distant crit reels target toward two bells"),
				Move->HandlePendingLaunch() && FMath::IsNearlyEqual(FVector::DotProduct(Move->Velocity, TowardHero), 1500., 0.1));
			Hit(3, DuckTags::Event_Combat_OnCrit);
			Test.TestFalse(TEXT("Bell cooldown blocks repeat pull"), Move->HandlePendingLaunch());
			Test.TestTrue(TEXT("Two bells grant 25 Barrier once"), FMath::IsNearlyEqual(StatsBefore->GetShield(), 25.f, 0.001f));
			ASC->SetNumericAttributeBase(Barrier, SavedBarrier);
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
			const float Before = Targets[0]->GetDuckAttributeSet()->GetHealth();
			Land(1200.f);
			Test.TestTrue(TEXT("Two boots launch foes"), NearMove->HandlePendingLaunch() &&
				FMath::IsNearlyEqual(NearMove->Velocity.Z, 650., 0.1));
			Test.TestFalse(TEXT("Boots spare targets at six metres"), FarMove->HandlePendingLaunch());
			Test.TestTrue(TEXT("A double-speed landing deals double 240% AP"),
				Before - Targets[0]->GetDuckAttributeSet()->GetHealth() >= FMath::RoundToFloat(StatsBefore->GetAttackPower() * 4.8f) - 1.f);
			Test.TestEqual(TEXT("Boots fire no crescents"), CollectFriendlyProjectiles().Num(), 0);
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
				const auto Barrier = UDuckAttributeSet::GetShieldAttribute();
				const float SavedBarrier = ASC->GetNumericAttributeBase(Barrier);
				ASC->SetNumericAttributeBase(Barrier, 0.f);
				const int32 GoldBefore = Inv->Gold;
				Inv->AddGold(Chest->GoldCost);
				Chest->Interact_Implementation(Hero);
				Test.TestEqual(TEXT("Two keys return 10 gold"), Inv->Gold, GoldBefore + 10);
				Test.TestTrue(TEXT("Two keys grant 30 Barrier"), FMath::IsNearlyEqual(Stats->GetShield(), 30.f, 0.001f));
				ASC->SetNumericAttributeBase(Barrier, SavedBarrier);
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
				Test.TestEqual(TEXT("One mask has no cooldown"), Mask.GetCooldown(1), 0.f);
				Test.TestEqual(TEXT("More masks have none either"), Mask.GetCooldown(5), 0.f);
			}
			const FRotator SavedRotation = Targets[1]->GetActorRotation();
			const auto TowardHero = (Hero->GetActorLocation() - Targets[1]->GetActorLocation()).GetSafeNormal2D();
			Targets[1]->SetActorRotation(TowardHero.Rotation());
			ClearProjectiles();
			auto Stab = [&](float Coefficient = 1.f) { ASC->ApplyDamageToTarget(Targets[1], 1.f, 0.f, DuckTags::Damage_Physical, Coefficient, nullptr, nullptr, nullptr, NAME_None, true); };
			Stab();
			Test.TestEqual(TEXT("Front hit gives no mask waves"), CollectFriendlyProjectiles().Num(), 0);
			Targets[1]->SetActorRotation((-TowardHero).Rotation());
			Hit(1);
			Test.TestEqual(TEXT("Only left clicks trigger the mask"), CollectFriendlyProjectiles().Num(), 0);
			Stab();
			const TArray<ADuckProjectile*> MaskWaves = CollectFriendlyProjectiles();
			Test.TestEqual(TEXT("Two masks fire 2 crescents from behind"), MaskWaves.Num(), 2);
			const float FullScale = MaskWaves.IsEmpty() ? 0.f : MaskWaves[0]->AttackPowerScale;
			for (const ADuckProjectile* Wave : MaskWaves)
			{
				Test.TestTrue(TEXT("Mask wave is a plain CrescentWave with Proc=0.5"),
					Wave->VisualStyle == EDuckProjectileStyle::CrescentWave && Wave->RemainingPierces == 0 && Wave->ProcCoefficient == 0.5f);
			}
			ClearProjectiles();
			Stab();
			Test.TestEqual(TEXT("The next backstab fires again at once"), CollectFriendlyProjectiles().Num(), 2);
			ClearProjectiles();
			Stab(0.3f);
			const TArray<ADuckProjectile*> WeakWaves = CollectFriendlyProjectiles();
			Test.TestEqual(TEXT("A weak backstab always fires"), WeakWaves.Num(), 2);
			for (const ADuckProjectile* Wave : WeakWaves)
			{
				Test.TestTrue(TEXT("Its coefficient scales the damage"), FMath::IsNearlyEqual(Wave->AttackPowerScale, FullScale * 0.3f, 0.001f) &&
					FMath::IsNearlyEqual(Wave->ProcCoefficient, 0.15f, 0.001f));
			}
			ClearProjectiles();
			Stab(0.f);
			Test.TestEqual(TEXT("Hits without a coefficient do nothing"), CollectFriendlyProjectiles().Num(), 0);
			ClearProjectiles();
			Targets[1]->SetActorRotation(SavedRotation);
		}
		else if (Id == TEXT("LuckyAbacus"))
		{
			const float Before = StatsBefore->GetAttackPower();
			for (int32 Kill = 0; Kill < 9; ++Kill) Hit(Kill % 4, DuckTags::Event_Combat_OnKill);
			Test.TestEqual(TEXT("Nine kills change nothing"), StatsBefore->GetAttackPower(), Before);
			Hit(0, DuckTags::Event_Combat_OnKill);
			Test.TestTrue(TEXT("Two abacuses add 2 Attack Power on the tenth kill"), FMath::IsNearlyEqual(StatsBefore->GetAttackPower(), Before + 2.f, 0.001f));
			for (int32 Kill = 0; Kill < 300; ++Kill) Hit(Kill % 4, DuckTags::Event_Combat_OnKill);
			Test.TestTrue(TEXT("Two abacuses stop at 30 Attack Power"), FMath::IsNearlyEqual(StatsBefore->GetAttackPower(), Before + 30.f, 0.001f));
			Relics->ClearRelics();
			Test.TestEqual(TEXT("A new run clears the tally"), StatsBefore->GetAttackPower(), Before);
		}
		else if (Id == TEXT("SoulChalice"))
		{
			const auto Profile = Relics->GetSynergyProfile();
			Test.TestTrue(TEXT("Two chalices hold 3 prisms at 170% AP and do nothing else"), Profile.OrbitalCount == 3 &&
				FMath::IsNearlyEqual(Profile.OrbitalDamageScale, 1.7f, 0.0001f) && (*Entry)->Procs.IsEmpty());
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
	auto StatRelic = [&](FName Id, EDuckRarity Rarity = EDuckRarity::Common) -> UDuckRelicData*
	{
		const auto* Entry = Registry->GetAllRelics().FindByPredicate([Id](const UDuckRelicData* Data) { return Data && Data->RelicId == Id; });
		if (!Test.TestTrue(Id.ToString() + TEXT(" has an asset of its rarity"), Entry && (*Entry)->IsAsset() &&
			(*Entry)->Rarity == Rarity && (*Entry)->Procs.IsEmpty())) return nullptr;
		return *Entry;
	};
	for (FName Id : {FName("SwiftSpool"), FName("HawksEye")})
	{
		auto* Relic = StatRelic(Id);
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
		CheckDamage(349.f, 100.f, TEXT("No Seal gives no bonus"));
		Relics->AddRelic(*Seal, 1);
		CheckDamage(1000.f, 100.f, TEXT("The Seal ignores foes at full health"));
		CheckDamage(675.f, 115.f, TEXT("Half way to the threshold gives half of the bonus"));
		CheckDamage(350.f, 130.f, TEXT("One Seal adds 30% at 35%"));
		CheckDamage(200.f, 130.f, TEXT("The bonus stops growing at the threshold"));
		Relics->AddRelic(*Seal, 1);
		CheckDamage(1000.f, 100.f, TEXT("Two Seals ignore foes at full health"));
		CheckDamage(360.f, 145.f, TEXT("Two Seals add 45% at 36%"));
		Relics->AddRelic(*Seal, 1);
		CheckDamage(370.f, 160.f, TEXT("Three Seals add 60% at 37%"));
		Test.TestFalse(TEXT("The Seal fires no waves"), Relics->GetSynergyProfile().bHasWaveTrigger);
		Relics->ClearRelics();
		if (auto* Knuckle = StatRelic(TEXT("IronKnuckle"), EDuckRarity::Rare))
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
		auto Strike = [&]() { Relics->NotifyPrimaryAttackFired(Hero->GetActorLocation(), Hero->GetActorForwardVector(), true, 1.f, nullptr); };
		ClearProjectiles();
		// Proc coefficients: chances scale with the hit, and a relic never triggers itself.
		{
			auto* Dummy = World->SpawnActor<ADuckEnemyCharacter>(Hero->GetActorLocation() + FVector(0.f, 0.f, 2500.f), FRotator::ZeroRotator, Params);
			Dummy->InitializeEnemy(Registry->GetAllEnemies()[0], 100.f);
			Dummy->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 1.e6f);
			Dummy->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 1.e6f);
			Relics->ClearRelics();
			Give(TEXT("SunfireLantern"));
			auto Marks = [&](int32 Hits, float Coefficient, const FDuckProcChain& Chain = FDuckProcChain())
			{
				const float Before = Dummy->GetBonusDamageTaken();
				for (int32 I = 0; I < Hits; ++I) ASC->ApplyDamageToTarget(Dummy, 1.f, 0.f, DuckTags::Damage_Physical, Coefficient, nullptr, nullptr, &Chain);
				return FMath::RoundToInt((Dummy->GetBonusDamageTaken() - Before) / 0.01f);
			};
			Test.TestEqual(TEXT("Coefficient 0 never marks"), Marks(100, 0.f), 0);
			Test.TestEqual(TEXT("Coefficient 1 always marks"), Marks(20, 1.f), 20);
			const int32 Partial = Marks(400, 0.3f);
			Test.TestTrue(FString::Printf(TEXT("Coefficient 0.3 marks about 120 of 400 (%d)"), Partial), Partial > 80 && Partial < 160);
			Test.TestEqual(TEXT("A relic already in the chain stays quiet"), Marks(20, 1.f, {FName(TEXT("SunfireLantern"))}), 0);
			Test.TestEqual(TEXT("Another relic's hit still marks"), Marks(20, 1.f, {FName(TEXT("KingsKite"))}), 20);

			Relics->ClearRelics();
			Give(TEXT("AetherPrism"));
			const FDuckProcChain PrismChain{FName(TEXT("AetherPrism"))};
			ASC->SetNumericAttributeBase(Chance, 1.f);
			ASC->ApplyDamageToTarget(Dummy, 1.f, 0.f, DuckTags::Damage_Physical, 0.f);
			ASC->ApplyDamageToTarget(Dummy, 1.f, 0.f, DuckTags::Damage_Physical, 1.f, nullptr, nullptr, &PrismChain);
			Test.TestEqual(TEXT("Area crits and prism crits launch no prisms"), CollectFriendlyProjectiles().Num(), 0);
			ASC->ApplyDamageToTarget(Dummy, 1.f, 0.f, DuckTags::Damage_Physical, 1.f);
			const auto Prisms = CollectFriendlyProjectiles();
			Test.TestEqual(TEXT("A full crit launches both prisms"), Prisms.Num(), 2);
			for (const auto* Prism : Prisms) Test.TestTrue(TEXT("Prisms carry 0.3 and their chain"),
				FMath::IsNearlyEqual(Prism->ProcCoefficient, 0.3f) && Prism->ProcChain.Contains(TEXT("AetherPrism")));
			ASC->SetNumericAttributeBase(Chance, -1.f);
			ClearProjectiles();
			Dummy->Destroy();
			Relics->ClearRelics();

			// Only left clicks count toward "every Nth attack".
			Give(TEXT("HourglassPearl"));
			for (int32 I = 0; I < 9; ++I) ASC->ApplyDamageToTarget(Targets[0], 1.f, 0.f, DuckTags::Damage_Lightning, 1.f, Hero);
			for (int32 I = 0; I < 3; ++I) Strike();
			Test.TestEqual(TEXT("Ability hits do not count as attacks"), CollectFriendlyProjectiles().Num(), 0);
			Strike();
			Test.TestEqual(TEXT("The fourth left click fires"), CollectFriendlyProjectiles().Num(), 2);
			ClearProjectiles();
			Relics->ClearRelics();

			// The Alt details match real hits.
			auto* HeroState = Hero->GetPlayerState<ADuckPlayerState>();
			Give(TEXT("IronKnuckle"), 2);
			Give(TEXT("MaestroLyre"));
			Give(TEXT("HourglassPearl"));
			Give(TEXT("BriarMirror"));
			Give(TEXT("TempestQuiver"));
			auto* Target = World->SpawnActor<ADuckEnemyCharacter>(Hero->GetActorLocation() + FVector(0.f, 0.f, 2500.f), FRotator::ZeroRotator, Params);
			Target->InitializeEnemy(Registry->GetAllEnemies()[0], 100.f);
			Target->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), 1.e5f);
			auto Dealt = [&](float Scale, float Flat, float Coefficient = 0.001f)	// Too small to trigger relics, but it can crit
			{
				Target->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(), 0.f);
				Target->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), 1.e5f);
				ASC->ApplyDamageToTarget(Target, Flat, Scale, DuckTags::Damage_Physical, Coefficient);
				return 1.e5f - Target->GetDuckAttributeSet()->GetHealth();
			};
			Test.TestEqual(TEXT("Shown damage matches a hit"), DuckDetails::HitDamage(HeroState, 1.95f), Dealt(1.95f, 0.f), 0.05f);
			Test.TestEqual(TEXT("Shown damage matches a flat hit"), DuckDetails::HitDamage(HeroState, 0.f, 18.f), Dealt(0.f, 18.f), 0.05f);
			ASC->SetNumericAttributeBase(Chance, 1.f);
			Test.TestEqual(TEXT("Shown damage matches a crit"), DuckDetails::HitDamage(HeroState, 0.95f, 0.f, true), Dealt(0.95f, 0.f), 0.05f);
			Test.TestEqual(TEXT("A hit with a proc coefficient of 0 never crits"), Dealt(0.95f, 0.f, 0.f), DuckDetails::HitDamage(HeroState, 0.95f), 0.05f);
			ASC->SetNumericAttributeBase(Chance, -1.f);
			Target->Destroy();
			auto RelicDetails = [&](const TCHAR* Id)
			{
				const auto* Relic = Registry->GetAllRelics().FindByPredicate([Id](const auto& Item) { return Item && Item->RelicId == Id; });
				return Relic ? FString::Join(DuckDetails::ForRelic(*Relic, HeroState), TEXT(" | ")) : FString();
			};
			for (int32 I = 0; I < 4; ++I) Strike();
			if (const auto Shots = CollectFriendlyProjectiles(); Test.TestTrue(TEXT("Hourglass Pearl fired"), Shots.Num() == 2))
			{
				Test.TestTrue(TEXT("Shown relic damage matches its shots"), RelicDetails(TEXT("HourglassPearl")).Contains(
					FString::Printf(TEXT("2 × %.0f"), DuckDetails::HitDamage(HeroState, Shots[0]->AttackPowerScale, 0.f, false, true))));
			}
			ClearProjectiles();
			Test.TestTrue(TEXT("The whistle says that it cannot crit"), RelicDetails(TEXT("EarlyWhistle")).Contains(TEXT("Cannot crit")));
			Test.TestTrue(TEXT("A relic the player lacks is shown as one copy"), RelicDetails(TEXT("GaleFan")).StartsWith(TEXT("With 1 copy:")));
			Test.TestTrue(TEXT("A relic without damage adds nothing"), RelicDetails(TEXT("GoldenIdol")).IsEmpty());

			// Descriptions stay short. The details name damage and coefficient.
			for (const auto* Class : Registry->GetAllClasses())
			{
				for (const auto& Ability : {Class->PrimaryAbility, Class->SecondaryAbility, Class->UtilityAbility, Class->SpecialAbility})
				{
					const auto* CDO = Ability ? Ability->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
					if (!CDO) continue;
					const FString Name = CDO->AbilityDisplayName.ToString();
					const FString Text = FString::Join(DuckDetails::ForAbility(CDO, HeroState), TEXT(" | "));
					Test.TestFalse(Name + TEXT(" hides its proc coefficient until Alt"), CDO->GetFormattedDescription().ToString().Contains(TEXT("Proc coefficient")));
					// The roll and the healing flask deal no damage, so they have nothing to list.
					const bool bHurts = !CDO->IsA<UGA_DuckSmokebombVanish>() && !CDO->IsA<UGA_DuckGaleCyclone>();
					Test.TestTrue(Name + TEXT(" details damage and proc coefficient"),
						CDO->GetDamageParts(1.f).IsEmpty() != bHurts && Text.Contains(TEXT("Proc coefficient: ")) == bHurts && !Text.Contains(TEXT("{")));
					Test.TestFalse(Name + TEXT(" fills in its description"), CDO->GetFormattedDescription(1.2f).ToString().Contains(TEXT("{")));
					UE_LOG(LogTemp, Display, TEXT("DETAILS %s | %s"), *Name, *Text);
				}
			}
			for (const auto& Relic : Registry->GetAllRelics())
			{
				if (Relic) UE_LOG(LogTemp, Display, TEXT("DETAILS %s | %s"), *Relic->DisplayName.ToString(), *FString::Join(DuckDetails::ForRelic(Relic, HeroState), TEXT(" | ")));
			}
			for (const auto& Item : Registry->GetAllItems())
			{
				if (Item) UE_LOG(LogTemp, Display, TEXT("DETAILS %s | %s"), *Item->DisplayName.ToString(), *FString::Join(DuckDetails::ForItem(Item, HeroState), TEXT(" | ")));
			}
			Relics->ClearRelics();
		}
		Give(TEXT("HourglassPearl"), 2);
		Give(TEXT("KingfisherBeak"));
		{
			const FDuckSynergyProfile PearlProfile = Relics->GetSynergyProfile();
			Test.TestTrue(TEXT("HourglassPearl activates wave trigger"), PearlProfile.bHasWaveTrigger);
			Test.TestEqual(TEXT("HourglassPearl requires 4 hits"), PearlProfile.WaveHitsRequired, 4);
			Test.TestEqual(TEXT("Two HourglassPearls launch 2 waves"), PearlProfile.WaveCount, 2);
			Test.TestEqual(TEXT("One KingfisherBeak grants 1 pierce"), PearlProfile.PierceCount, 1);
		}
		for (int32 I = 0; I < 3; ++I) Strike();
		Test.TestEqual(TEXT("No synergy waves before fourth hit"), CollectFriendlyProjectiles().Num(), 0);
		Strike();
		{
			const TArray<ADuckProjectile*> Waves = CollectFriendlyProjectiles();
			Test.TestEqual(TEXT("Two HourglassPearls launch 2 Crescent Waves on fourth hit"), Waves.Num(), 2);
			for (const ADuckProjectile* Wave : Waves)
			{
				Test.TestTrue(TEXT("Wave carries CrescentWave style, 1 pierce and Proc=0.3"),
					Wave->VisualStyle == EDuckProjectileStyle::CrescentWave
					&& Wave->RemainingPierces == 1
					&& Wave->ProcCoefficient == 0.3f);
			}
		}
		ClearProjectiles();
		for (int32 I = 0; I < 3; ++I) Strike();
		Test.TestEqual(TEXT("Pending hits below 4 spawn no waves"), CollectFriendlyProjectiles().Num(), 0);
		Relics->ClearRelics();
		Give(TEXT("HourglassPearl"));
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
				Give(TEXT("KingfisherBeak"));
			}
			Give(TEXT("GlacialHeart"));
			Give(TEXT("BriarMirror"));
			if (!bReverse)
			{
				Give(TEXT("KingfisherBeak"));
				Give(TEXT("GaleFan"));
			}
			const FDuckSynergyProfile Profile = Relics->GetSynergyProfile();
			Test.TestTrue(TEXT("GaleFan activates dash trigger with 1 crescent"), Profile.bHasDashTrigger && Profile.DashCount == 1);
			Test.TestEqual(TEXT("Synergy Pierce count"), Profile.PierceCount, 1);
			Test.TestEqual(TEXT("Synergy Split count"), Profile.SplitCount, 2);
			Test.TestEqual(TEXT("Synergy Speed"), Profile.SpeedMultiplier, 1.25f);
			Test.TestEqual(TEXT("Synergy Slow"), Profile.SlowFraction, 0.35f);
			if (!bReverse)
			{
				ForwardProfile = Profile;
			}
			else
			{
				Test.TestEqual(TEXT("Order-independent DashCount"), Profile.DashCount, ForwardProfile.DashCount);
				Test.TestEqual(TEXT("Order-independent Pierce"), Profile.PierceCount, ForwardProfile.PierceCount);
				Test.TestEqual(TEXT("Order-independent Split"), Profile.SplitCount, ForwardProfile.SplitCount);
				Test.TestEqual(TEXT("Order-independent Speed"), Profile.SpeedMultiplier, ForwardProfile.SpeedMultiplier);
				Test.TestEqual(TEXT("Order-independent Slow"), Profile.SlowFraction, ForwardProfile.SlowFraction);
			}

			Hit(0, DuckTags::Event_Combat_OnDodge);
			const TArray<ADuckProjectile*> DashWaves = CollectFriendlyProjectiles();
			if (Test.TestEqual(FString::Printf(TEXT("Dash spawns 1 composed synergy wave (reverse=%d)"), bReverse), DashWaves.Num(), 1))
			{
				for (const ADuckProjectile* Wave : DashWaves)
				{
					Test.TestTrue(TEXT("Dash wave style"), Wave->VisualStyle == EDuckProjectileStyle::CrescentWave);
					Test.TestEqual(TEXT("Dash wave pierce"), Wave->RemainingPierces, Profile.PierceCount);
					Test.TestEqual(TEXT("Dash wave split"), Wave->SplitCount, Profile.SplitCount);
					Test.TestEqual(TEXT("Dash wave split damage"), Wave->SplitDamageRatio, Profile.SplitDamage);
					Test.TestEqual(TEXT("Gale Fan crescent is a full hit"), Wave->ProcCoefficient, 1.f);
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
	// Use the real damage calculation so crit scaling, healing and killing blows are tested together.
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
		Test.TestEqual(TEXT("Regen heals 0.75% of max HP and 1 HP per second"), PS->GetHealthRegenPerSecond(), InitialMaxHP * 0.0075f + 1.f, 0.001f);
		Test.TestEqual(TEXT("Every champion starts at 1% crit chance"), Class->BaseCritChance, 0.01f);
		const auto Chance = UDuckAttributeSet::GetCritChanceAttribute();
		const auto Multiplier = UDuckAttributeSet::GetCritMultiplierAttribute();
		const auto HP = UDuckAttributeSet::GetHealthAttribute();
		const float SavedChance = ASC->GetNumericAttributeBase(Chance);
		const float SavedMultiplier = ASC->GetNumericAttributeBase(Multiplier);
		const float SavedHP = Stats->GetHealth();
		const float CritBefore = Stats->GetCritChance();
		const float MultiplierBefore = Stats->GetCritMultiplier();
		const float StealBefore = Stats->GetLifeSteal();
		const float BaseCrit = GetDefault<UDuckAttributeSet>()->GetCritMultiplier();
		for (int32 Copies = 1; Copies <= 2; ++Copies)
		{
			Relics->AddRelic(*Fang, 1);
			Test.TestEqual(TEXT("Fang adds 25% of the base crit damage per copy"), Stats->GetCritMultiplier(), MultiplierBefore + BaseCrit * 0.25f * Copies, 0.001f);
		}
		Test.TestEqual(TEXT("Fang gives no crit chance"), Stats->GetCritChance(), CritBefore);
		Test.TestEqual(TEXT("Fang gives no lifesteal"), Stats->GetLifeSteal(), StealBefore);
		Relics->ClearRelics();
		auto Strike = [&](float Scale, bool bCrit, bool bLethal, float ExpectedHeal, const TCHAR* Label)
		{
			auto* Victim = World->SpawnActor<ADuckEnemyCharacter>(Hero->GetActorLocation() + FVector(0, 900, 0), FRotator::ZeroRotator, Params);
			if (!Test.TestNotNull(TEXT("Heal test target"), Victim)) return 0.f;
			Victim->InitializeEnemy(Registry->GetAllEnemies()[0], 100.f);
			Victim->GetDuckASC()->SetNumericAttributeBase(HP, bLethal ? 1.f : Victim->GetDuckAttributeSet()->GetMaxHealth());
			// Offset passive crit bonuses so the noncrit cases are deterministic.
			ASC->SetNumericAttributeBase(Chance, bCrit ? 1.f : -1.f);
			Test.TestEqual(TEXT("Forced crit chance"), Stats->GetCritChance(), bCrit ? 1.f : 0.f);
			ASC->SetNumericAttributeBase(HP, 20.f);
			const float FoeBefore = Victim->GetDuckAttributeSet()->GetHealth();
			ASC->ApplyDamageToTarget(Victim, 0.f, Scale, DuckTags::Damage_Physical, 0.001f);	// Above 0, so it can crit
			const float Dealt = FoeBefore - Victim->GetDuckAttributeSet()->GetHealth();
			Test.TestEqual(TEXT("Killing blow"), Victim->IsDead(), bLethal);
			Test.TestEqual(Label, Stats->GetHealth() - 20.f, ExpectedHeal, 0.001f);
			if (!bLethal) Victim->Destroy();
			return Dealt;
		};
		{
			// Enough Attack Power to see the percentage behind whole points of damage.
			const auto Power = UDuckAttributeSet::GetAttackPowerAttribute();
			const float SavedPower = ASC->GetNumericAttributeBase(Power);
			ASC->SetNumericAttributeBase(Power, 1000.f);
			const float Plain = Strike(1.f, false, false, 0.f, TEXT("A plain hit does not heal"));
			const float Crit = Strike(1.f, true, false, 0.f, TEXT("A crit does not heal"));
			Relics->AddRelic(*Fang, 1);
			Test.TestEqual(TEXT("Fang leaves plain hits alone"), Strike(1.f, false, false, 0.f, TEXT("A plain Fang hit does not heal")), Plain);
			const float FangCrit = Strike(1.f, true, false, 0.f, TEXT("A Fang crit does not heal"));
			Test.TestEqual(TEXT("Fang crits deal 25% more"), FangCrit / Crit, 1.f + 0.25f * BaseCrit / MultiplierBefore, 0.005f);
			ASC->SetNumericAttributeBase(Power, SavedPower);
		}
		Test.TestEqual(TEXT("Nonlethal hits and despawns give no XP"), PS->GetRunXP(), 0);
		// XP follows threat, which has climbed a little by now. The checks below run in this frame.
		PS->GetWorld()->GetGameState<ADuckGameState>()->ThreatLevel = 1.f;
		Strike(4.f, true, true, 0.f, TEXT("Fang kills no longer heal"));
		Test.TestEqual(TEXT("Standard enemy awards 3 XP"), PS->GetRunXP(), 3);
		Relics->ClearRelics();
		// These two heal through a proc, unlike the plain stat relics above.
		auto HealRelic = [&](FName Id) -> UDuckRelicData*
		{
			const auto* Entry = Registry->GetAllRelics().FindByPredicate([Id](const UDuckRelicData* Data) { return Data && Data->RelicId == Id; });
			const bool bReady = Entry && (*Entry)->IsAsset() && (*Entry)->Rarity == EDuckRarity::Common && (*Entry)->Procs.Num() == 1 &&
				(*Entry)->Procs[0].ProcType == EDuckRelicProcType::VampiricHeal;
			return Test.TestTrue(Id.ToString() + TEXT(" is a common healing relic"), bReady) ? *Entry : nullptr;
		};
		if (auto* Tart = HealRelic(TEXT("BerryTart")))
		{
			Relics->AddRelic(Tart, 1);
			Strike(1.f, false, true, 8.f, TEXT("One Berry Tart heals 8 per kill"));
			Relics->AddRelic(Tart, 1);
			Strike(1.f, false, true, 16.f, TEXT("Two Berry Tarts heal 16 per kill"));
			auto* const* Yolk = Registry->GetAllRelics().FindByPredicate([](const UDuckRelicData* Data) { return Data && Data->RelicId == TEXT("GoldenYolk"); });
			if (Test.TestTrue(TEXT("Golden Yolk asset is available"), Yolk && (*Yolk)->IsAsset()))
			{
				Relics->AddRelic(*Yolk, 2);
				Strike(1.f, false, true, 25.6f, TEXT("Two Golden Yolks raise a heal by 60%"));
				Test.TestEqual(TEXT("They raise regeneration too"), PS->GetHealthRegenPerSecond(), (InitialMaxHP * 0.0075f + 1.f) * 1.6f, 0.001f);
			}
			Relics->ClearRelics();
		}
		if (auto* Boots = HealRelic(TEXT("PuddleBoots")))
		{
			for (int32 Copies = 1; Copies <= 2; ++Copies)
			{
				Relics->AddRelic(Boots, 1);
				ASC->SetNumericAttributeBase(HP, 20.f);
				FGameplayEventData Event;
				Event.EventTag = DuckTags::Event_Combat_OnDodge;
				Event.Instigator = Event.Target = Hero;
				ASC->HandleGameplayEvent(Event.EventTag, &Event);
				Test.TestEqual(TEXT("Puddle Boots heal 10 per copy on a dash"), Stats->GetHealth() - 20.f, 10.f * Copies, 0.001f);
			}
			Relics->ClearRelics();
		}
		if (auto* Nest = StatRelic(TEXT("DownyNest")))
		{
			Relics->AddRelic(Nest, 2);
			Test.TestEqual(TEXT("Two Downy Nests add 132% regeneration"), PS->GetHealthRegenPerSecond(), (InitialMaxHP * 0.0075f + 1.f) * 2.32f, 0.001f);
			Relics->ClearRelics();
		}
		Test.TestEqual(TEXT("An early kill gives 3 XP"), PS->GetRunXP(), 12);
		Test.TestEqual(TEXT("Still level one"), PS->GetRunLevel(), 1);
		Strike(1.f, false, true, 0.f, TEXT("A kill without relics does not heal"));
		Test.TestEqual(TEXT("Fifth kill counts as well"), PS->GetRunXP(), 15);
		PS->AddRunXP(35);
		Test.TestEqual(TEXT("50 XP grant a level"), PS->GetRunLevel(), 2);
		Test.TestEqual(TEXT("Exact threshold consumes earned XP"), PS->GetRunXP(), 0);
		Test.TestEqual(TEXT("Next threshold is 1.55 times as high"), PS->GetXPToNextLevel(), 78);
		Test.TestTrue(TEXT("Level adds 30% of class HP"), FMath::IsNearlyEqual(Stats->GetMaxHealth(), InitialMaxHP + Class->BaseMaxHealth * 0.30f, 0.01f));
		Test.TestTrue(TEXT("Level adds 20% of class power, excluding weapon"), FMath::IsNearlyEqual(Stats->GetAttackPower(), InitialPower + Class->BaseAttackPower * 0.2f, 0.01f));
		Test.TestEqual(TEXT("Regen follows max HP"), PS->GetHealthRegenPerSecond(), Stats->GetMaxHealth() * 0.0075f + 1.f, 0.001f);
		PS->AddRunXP(78 + 120 + 7);
		Test.TestEqual(TEXT("One XP grant can cross two thresholds"), PS->GetRunLevel(), 4);
		Test.TestEqual(TEXT("Extra XP carries over"), PS->GetRunXP(), 7);
		Test.TestEqual(TEXT("Thresholds keep growing"), PS->GetXPToNextLevel(), 186);
		PS->ResetRunStats();
		Test.TestEqual(TEXT("Reset removes levels"), PS->GetRunLevel(), 1);
		Test.TestEqual(TEXT("Reset removes partial XP"), PS->GetRunXP(), 0);
		Test.TestEqual(TEXT("Reset restores original power"), Stats->GetAttackPower(), InitialPower);
		Test.TestEqual(TEXT("Reset restores original HP cap"), Stats->GetMaxHealth(), InitialMaxHP);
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
		// The Mending Elixir is kept for a hero who has something to heal.
		ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), PS->GetDuckAttributeSet()->GetMaxHealth() * 0.5f);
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

		int32 Chests = 0, Vaults = 0, Shrines = 0, Equipment = 0, Kinds[4] = {};
		for (TActorIterator<ADuckLootChest> It(World); It; ++It)
		{
			++Chests;
			if (It->bGuaranteedRareOrBetter)
			{
				++Vaults;
				TestEqual(TEXT("Large chest base"), GetNameSafe(It->BaseMesh->GetStaticMesh()), FString(TEXT("SM_LargeChest_Base")));
				TestEqual(TEXT("Large chest lid"), GetNameSafe(It->LidMesh->GetStaticMesh()), FString(TEXT("SM_LargeChest_Lid")));
			}
			++Kinds[static_cast<uint8>(It->Kind)];
			TestNotNull(TEXT("Chest base model"), It->BaseMesh->GetStaticMesh().Get());
			if (It->Kind != EDuckChestKind::Relic)
			{
				TestFalse(TEXT("Special chests are neither vaults nor equipment chests"), It->bGuaranteedRareOrBetter || It->bEquipmentChest);
				TestEqual(TEXT("Only cursed chests are free"), It->GoldCost == 0, It->Kind == EDuckChestKind::Cursed);
			}
			if (It->bEquipmentChest)
			{
				++Equipment;
				TestFalse(TEXT("Vault excluded from equipment pool"), It->bGuaranteedRareOrBetter);
				TestEqual(TEXT("Equipment chest base"), GetNameSafe(It->BaseMesh->GetStaticMesh()), FString(TEXT("SM_EquipmentChest_Base")));
				TestEqual(TEXT("Equipment chest lid"), GetNameSafe(It->LidMesh->GetStaticMesh()), FString(TEXT("SM_EquipmentChest_Lid")));
			}
		}
		AddInfo(FString::Printf(TEXT("Equipment chests %d of %d"), Equipment, Chests));
		const auto& Rules = DuckBalance::RewardRules();
		auto CheckShare = [&](const TCHAR* Name, int32 Count, float Fraction)
		{
			TestTrue(FString::Printf(TEXT("%s: %d of %d chests"), Name, Count, Chests),
				Count == FMath::FloorToInt(Chests * Fraction) || Count == FMath::CeilToInt(Chests * Fraction));
		};
		CheckShare(TEXT("Equipment"), Equipment, Rules.EquipmentChestFraction);
		CheckShare(TEXT("Twin"), Kinds[static_cast<uint8>(EDuckChestKind::Twin)], Rules.TwinChestFraction);
		CheckShare(TEXT("Cursed"), Kinds[static_cast<uint8>(EDuckChestKind::Cursed)], Rules.CursedChestFraction);
		CheckShare(TEXT("Gamble"), Kinds[static_cast<uint8>(EDuckChestKind::Gamble)], Rules.GambleChestFraction);
		int32 Shops = 0;
		for (TActorIterator<ADuckShop> It(World); It; ++It)
		{
			++Shops;
			TestEqual(*(Label + TEXT(" shop stock")), It->GetOffers().Num(), ADuckShop::Slots);
			TSet<FName> Sold;
			for (const ADuckShopOffer* Offer : It->GetOffers())
			{
				Sold.Add(Offer->Relic->RelicId);
				TestTrue(TEXT("A shop has one rarity"), Offer->Relic->Rarity == It->Rarity);
				TestTrue(TEXT("Shop offer has a price and is no Sacrifice"), Offer->Price > 0 && !Offer->bDuckPower && !Offer->Relic->IsSacrifice());
			}
			TestEqual(TEXT("Shop offers differ"), Sold.Num(), ADuckShop::Slots);
		}
		TestEqual(*(Label + TEXT(" shops")), Shops, 2);	// The classic map keeps its old counts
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
	int32 RarityCounts[4] = {};
	for (const UDuckRelicData* Relic : Registry->GetAllRelics())
	{
		if (static_cast<uint8>(Relic->Rarity) < UE_ARRAY_COUNT(RarityCounts))
		{
			++RarityCounts[static_cast<uint8>(Relic->Rarity)];
		}
		TSet<FName> Stats;
		CollectStats(Stats, Relic->PassiveStatBonus);
		// The damage calculation reads the Seal's own rule.
		const bool bEffect = !Relic->Procs.IsEmpty() || Relic->Synergy.HasAny() || Relic->RelicId == TEXT("ExecutionerSeal");
		TestTrue(Relic->RelicId.ToString() + TEXT(" has stats or an effect"), !Stats.IsEmpty() || bEffect);
		if (Relic->RelicId == TEXT("CrimsonFang") || Relic->RelicId == TEXT("ExecutionerSeal"))
		{
			TestTrue(Relic->RelicId.ToString() + TEXT(" keeps none of its old extra effects"), Stats.IsEmpty() && Relic->Procs.IsEmpty() && Relic->Synergy.WaveCount == 0);
		}
		for (const auto& Proc : Relic->Procs) CollectStats(Stats, Proc.TempBuffStats);
		TestTrue(Relic->RelicId.ToString() + TEXT(" grants at most two bonus stats"), Stats.Num() <= 2);
	}
	TestEqual(TEXT("Relic catalog holds 40 relics"), Registry->GetAllRelics().Num(), 40);
	TestEqual(TEXT("Common relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Common)], 14);
	TestEqual(TEXT("Rare relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Rare)], 16);
	TestEqual(TEXT("Epic relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Epic)], 7);
	TestEqual(TEXT("Legendary relic count"), RarityCounts[static_cast<uint8>(EDuckRarity::Legendary)], 3);
	TArray<UDuckRelicData*> Shown = Registry->GetAllRelics();
	Shown.Append(Registry->GetSacrifices());
	TestEqual(TEXT("Every rarity has a Sacrifice"), Shown.Num(), 40 + 4);
	for (int32 Tier = 0; Tier < 4; ++Tier)
	{
		const auto* Token = Registry->GetSacrifice(static_cast<EDuckRarity>(Tier));
		TestTrue(TEXT("Sacrifice is a saved asset of its own rarity"), Token && Token->IsAsset() && Token->IsSacrifice() && Token->Rarity == static_cast<EDuckRarity>(Tier));
		TestTrue(TEXT("Sacrifice is found by ID only"), Token && Registry->FindRelic(Token->RelicId) == Token && !Registry->GetAllRelics().Contains(Token));
	}
	for (const UDuckRelicData* Relic : Shown)
	{
		const FString Icon = DuckIconPaths::ForRelic(Relic);
		FString Key = FPackageName::ObjectPathToObjectName(Icon);
		Key.RemoveFromStart(TEXT("T_Icon_"));
		TestTrue(Relic->RelicId.ToString() + TEXT(" has its own icon and model"), Icon != DuckIconPaths::Missing &&
			FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Icon)) && FPackageName::DoesPackageExist(TEXT("/Game/Duck/Meshes/SM_Loot_") + Key));
	}
	{
		auto* Unknown = NewObject<UDuckRelicData>();
		Unknown->RelicId = TEXT("NotARealRelic");
		TestEqual(TEXT("An unknown relic shows the missing icon"), FString(DuckIconPaths::ForRelic(Unknown)), FString(DuckIconPaths::Missing));
		auto* Drop = World->SpawnActor<ADuckLootPickup>();
		Drop->InitAsRelic(Unknown);
		TestEqual(TEXT("An unknown relic drops as the missing block"), Drop->CoreMesh->GetStaticMesh()->GetName(), FString(TEXT("SM_Loot_Missing")));
		Drop->Destroy();
	}
	{
		// 70 / 22 / 7 / 1, within about five standard deviations of 20000 rolls.
		constexpr int32 Rolls = 20000;
		int32 Seen[4] = {}, RareSeen[4] = {}, LargeSeen[4] = {}, BossSeen[4] = {};
		for (int32 I = 0; I < Rolls; ++I)
		{
			++Seen[static_cast<uint8>(Registry->GetRandomRelic(false)->Rarity)];
			++RareSeen[static_cast<uint8>(Registry->GetRandomRelic(true)->Rarity)];
			++LargeSeen[static_cast<uint8>(Registry->RollRelic(DuckBalance::RelicRules().LargeChestChances)->Rarity)];
			++BossSeen[static_cast<uint8>(Registry->RollRelic(DuckBalance::RelicRules().BossChances)->Rarity)];
		}
		auto CheckOdds = [this](const TCHAR* Source, const int32 (&Drops)[4], const float (&Expected)[4])
		{
			for (int32 I = 0; I < 4; ++I)
			{
				const float Share = Drops[I] / float(Rolls);
				TestTrue(FString::Printf(TEXT("%s: rarity %d drops %.1f%% of the time"), Source, I, Share * 100.f),
					FMath::Abs(Share - Expected[I]) <= 5.f * FMath::Sqrt(Expected[I] * (1.f - Expected[I]) / Rolls));
			}
		};
		CheckOdds(TEXT("Normal chest"), Seen, {.70f, .22f, .07f, .01f});
		CheckOdds(TEXT("Rare or better"), RareSeen, {0.f, 22.f / 30.f, 7.f / 30.f, 1.f / 30.f});
		CheckOdds(TEXT("Large chest"), LargeSeen, {0.f, .75f, .21f, .04f});
		CheckOdds(TEXT("Boss"), BossSeen, {.75f, .25f, 0.f, 0.f});
	}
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
			if (It->bEquipmentChest || It->bGuaranteedRareOrBetter || It->Kind != EDuckChestKind::Relic) continue;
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
			auto* Stats = PC->GetPlayerState<ADuckPlayerState>();
			const float Health = Stats->GetDuckAttributeSet()->GetMaxHealth();
			Stats->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Health);
			const float HealthCost = Chest->GetHealthCost(Hero);
			TestEqual(TEXT("Only cursed chests cost health"), HealthCost > 0.f, Chest->Kind == EDuckChestKind::Cursed);
			Chest->Interact_Implementation(Hero);
			Chest->Interact_Implementation(Hero);
			TestEqual(TEXT("One payment per chest"), Inv->Gold, Before - Chest->GoldCost);
			TestEqual(TEXT("One health payment per chest"), Stats->GetDuckAttributeSet()->GetHealth(), Health - HealthCost, 0.6f);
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
			if (Chest->Kind == EDuckChestKind::Gamble) TestTrue(TEXT("A gamble holds up to two relics"), Drops <= 2);
			else TestEqual(TEXT("Main reward count"), Drops, Chest->Kind == EDuckChestKind::Twin ? 2 : 1);
		}
		for (int32 Index = 1; Index <= DuckCampaign::Length + 1; ++Index)
		{
			if (Index > 1) GameMode->StartStage(Index);
			const auto Roster = DuckBalance::StageEnemies(Index);
			const bool bHighlands = DuckCampaign::Stage(Index) == 1;
			constexpr int32 Sizes[] = {5, 4, 4, 5, 7};
			TestEqual(TEXT("Stage roster size"), Roster.Num(), Sizes[DuckCampaign::Stage(Index) - 1]);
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
	auto HoldAlt = [Stage](bool bDown)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Stage, bDown]()
		{
			if (Stage.IsValid()) Stage->GetWorld()->GetFirstPlayerController()->InputKey(
				FInputKeyEventArgs::CreateSimulated(EKeys::LeftAlt, bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
			return true;
		}));
	};
	HoldAlt(true);
	SandboxShot(TEXT("sandbox-select-details"));
	//TMPHEROES
	HoldAlt(false);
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
			if (Relic->RelicId == TEXT("KingfisherBeak") || Relic->RelicId == TEXT("GlacialHeart") ||
				Relic->RelicId == TEXT("VoltCoil")) PC->AdjustSandboxRelic(Relic, 1);
		}
		TestEqual(TEXT("Sandbox stacks after decrement"), Relics->GetTotalRelicCount(), 5);
		TestEqual(TEXT("Sandbox live Synergy pierce"), Relics->GetSynergyProfile().PierceCount, 1);
		TestTrue(TEXT("Sandbox passives updated"), FMath::IsNearlyEqual(PS->GetDuckAttributeSet()->GetDamageBonus(), 0.3f));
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
		PC->SpawnSandboxMiniboss();
		TActorIterator<ADuckEnemyCharacter> Miniboss(Game);
		TestTrue(TEXT("Sandbox miniboss resumes action"), Miniboss && Miniboss->IsMiniboss() && !PC->bSandboxPanelOpen);
		PC->ServerRestartRun();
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
