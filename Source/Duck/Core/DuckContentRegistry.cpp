#include "Core/DuckContentRegistry.h"
#include "Character/DuckCharacterClassData.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Enemies/DuckEnemyData.h"
#include "Stage/DuckStageThemeData.h"
#include "GAS/DuckAbilities.h"
#include "GAS/DuckGameplayTags.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

UDuckContentRegistry* UDuckContentRegistry::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject) return nullptr;
	if (UWorld* World = WorldContextObject->GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UDuckContentRegistry>();
		}
	}
	return nullptr;
}

void UDuckContentRegistry::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ScanAssetDirectory();
	PopulateBuiltInFallbacks();
}

void UDuckContentRegistry::ScanAssetDirectory()
{
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
	TArray<FAssetData> FoundAssets;

	FARFilter Filter;
	Filter.PackagePaths.Add(FName(TEXT("/Game/Duck/Data")));
	Filter.bRecursivePaths = true;
	AssetRegistryModule.Get().GetAssets(Filter, FoundAssets);

	for (const FAssetData& Data : FoundAssets)
	{
		UObject* Loaded = Data.GetAsset();
		if (!Loaded) continue;

		if (UDuckCharacterClassData* Cls = Cast<UDuckCharacterClassData>(Loaded)) Classes.AddUnique(Cls);
		else if (UDuckItemData* Itm = Cast<UDuckItemData>(Loaded)) Items.AddUnique(Itm);
		else if (UDuckRelicData* Rel = Cast<UDuckRelicData>(Loaded)) Relics.AddUnique(Rel);
		else if (UDuckEnemyData* Enm = Cast<UDuckEnemyData>(Loaded)) Enemies.AddUnique(Enm);
		else if (UDuckStageThemeData* Thm = Cast<UDuckStageThemeData>(Loaded)) StageThemes.AddUnique(Thm);
	}

	// The registry returns assets in no fixed order. Class indices are sent over the network, so order must match everywhere
	Classes.Sort([](const UDuckCharacterClassData& A, const UDuckCharacterClassData& B) { return A.GetFName().LexicalLess(B.GetFName()); });
}

void UDuckContentRegistry::PopulateBuiltInFallbacks()
{
	// --- 1. NORMAL ITEMS ---
	UDuckItemData* StarCarbine = nullptr;
	UDuckItemData* ThunderSword = nullptr;

	if (Items.Num() == 0)
	{
		StarCarbine = NewObject<UDuckItemData>(this, TEXT("Item_StarforgedCarbine"));
		StarCarbine->ItemId = TEXT("StarforgedCarbine");
		StarCarbine->DisplayName = FText::FromString(TEXT("Starforged Carbine"));
		StarCarbine->Description = FText::FromString(TEXT("Rapid arcane pulse rifle imbued with starlight."));
		StarCarbine->Category = EDuckItemCategory::Weapon;
		StarCarbine->Rarity = EDuckRarity::Common;
		StarCarbine->EquipStatBonus.AttackPower = 8.f;
		StarCarbine->EquipStatBonus.AttackSpeed = 0.12f;
		StarCarbine->PerUpgradeLevelBonus.AttackPower = 7.f;
		StarCarbine->PerUpgradeLevelBonus.CritChance = 0.03f;
		Items.Add(StarCarbine);

		ThunderSword = NewObject<UDuckItemData>(this, TEXT("Item_ThundercladBlade"));
		ThunderSword->ItemId = TEXT("ThundercladBlade");
		ThunderSword->DisplayName = FText::FromString(TEXT("Thunderclad Greatsword"));
		ThunderSword->Description = FText::FromString(TEXT("Heavy rift-forged blade with armor penetration."));
		ThunderSword->Category = EDuckItemCategory::Weapon;
		ThunderSword->Rarity = EDuckRarity::Uncommon;
		ThunderSword->EquipStatBonus.AttackPower = 14.f;
		ThunderSword->EquipStatBonus.ArmorPenetration = 10.f;
		ThunderSword->PerUpgradeLevelBonus.AttackPower = 9.f;
		ThunderSword->PerUpgradeLevelBonus.ArmorPenetration = 4.f;
		Items.Add(ThunderSword);

		UDuckItemData* Voidfang = NewObject<UDuckItemData>(this, TEXT("Item_VoidfangEdge"));
		Voidfang->ItemId = TEXT("VoidfangEdge");
		Voidfang->DisplayName = FText::FromString(TEXT("Voidfang Catalyst"));
		Voidfang->Description = FText::FromString(TEXT("High-crit weapon infused with void lifesteal."));
		Voidfang->Category = EDuckItemCategory::Weapon;
		Voidfang->Rarity = EDuckRarity::Rare;
		Voidfang->EquipStatBonus.AttackPower = 16.f;
		Voidfang->EquipStatBonus.CritChance = 0.14f;
		Voidfang->EquipStatBonus.LifeSteal = 0.06f;
		Voidfang->PerUpgradeLevelBonus.AttackPower = 8.f;
		Voidfang->PerUpgradeLevelBonus.CritMultiplier = 0.15f;
		Items.Add(Voidfang);

		UDuckItemData* AegisPlate = NewObject<UDuckItemData>(this, TEXT("Item_AegisPlate"));
		AegisPlate->ItemId = TEXT("AegisPlate");
		AegisPlate->DisplayName = FText::FromString(TEXT("Aegis Riftplate"));
		AegisPlate->Description = FText::FromString(TEXT("Reinforced guardian armor (+50 HP, +22 Armor, +30 Shield)."));
		AegisPlate->Category = EDuckItemCategory::Armor;
		AegisPlate->Rarity = EDuckRarity::Uncommon;
		AegisPlate->EquipStatBonus.MaxHealth = 50.f;
		AegisPlate->EquipStatBonus.Armor = 22.f;
		AegisPlate->EquipStatBonus.MaxShield = 30.f;
		Items.Add(AegisPlate);

		UDuckItemData* Elixir = NewObject<UDuckItemData>(this, TEXT("Item_ElixirMending"));
		Elixir->ItemId = TEXT("ElixirMending");
		Elixir->DisplayName = FText::FromString(TEXT("Elixir of Mending"));
		Elixir->Description = FText::FromString(TEXT("Restores 85 Health and grants 35 Shield."));
		Elixir->Category = EDuckItemCategory::Consumable;
		Elixir->Rarity = EDuckRarity::Common;
		Elixir->ConsumableHealAmount = 85.f;
		Elixir->ConsumableShieldAmount = 35.f;
		Items.Add(Elixir);

		UDuckItemData* Tonic = NewObject<UDuckItemData>(this, TEXT("Item_BerserkTonic"));
		Tonic->ItemId = TEXT("BerserkTonic");
		Tonic->DisplayName = FText::FromString(TEXT("Berserk Tonic"));
		Tonic->Description = FText::FromString(TEXT("+45% Attack Speed, +20% Crit, +140 Move Speed for 12s."));
		Tonic->Category = EDuckItemCategory::Consumable;
		Tonic->Rarity = EDuckRarity::Uncommon;
		Tonic->ConsumableTempBuff.AttackSpeed = 0.45f;
		Tonic->ConsumableTempBuff.CritChance = 0.20f;
		Tonic->ConsumableTempBuff.MoveSpeed = 140.f;
		Tonic->ConsumableBuffDuration = 12.f;
		Items.Add(Tonic);
	}

	// --- 2. STACKABLE ROGUELIKE RELICS ---
	if (Relics.Num() == 0)
	{
		// 1. Volt Coil (Chain Lightning on Hit)
		UDuckRelicData* VoltCoil = NewObject<UDuckRelicData>(this, TEXT("Relic_VoltCoil"));
		VoltCoil->RelicId = TEXT("VoltCoil");
		VoltCoil->DisplayName = FText::FromString(TEXT("Volt Coil"));
		VoltCoil->Description = FText::FromString(TEXT("+10% Attack Speed. Hits have 35% chance to arc Chain Lightning to nearby foes."));
		VoltCoil->ShortGlyph = TEXT("VC");
		VoltCoil->Rarity = EDuckRarity::Rare;
		VoltCoil->AccentColor = FLinearColor(0.20f, 0.85f, 1.0f, 1.f);
		VoltCoil->PassiveStatBonus.AttackSpeed = 0.10f;
		FDuckRelicProcDefinition VoltProc;
		VoltProc.TriggerEventTag = DuckTags::Event_Combat_OnHit;
		VoltProc.ProcType = EDuckRelicProcType::ChainLightning;
		VoltProc.BaseProcChance = 0.35f;
		VoltProc.ChancePerExtraStack = 0.12f;
		VoltProc.BaseMagnitude = 0.90f;
		VoltProc.MagnitudePerExtraStack = 0.40f;
		VoltProc.Radius = 650.f;
		VoltProc.InternalCooldown = 0.35f;
		VoltProc.VfxColor = FLinearColor(0.25f, 0.92f, 1.0f, 1.f);
		VoltCoil->Procs.Add(VoltProc);
		Relics.Add(VoltCoil);

		// 2. Ember Core (Explosive Nova on Kill)
		UDuckRelicData* EmberCore = NewObject<UDuckRelicData>(this, TEXT("Relic_EmberCore"));
		EmberCore->RelicId = TEXT("EmberCore");
		EmberCore->DisplayName = FText::FromString(TEXT("Ember Core"));
		EmberCore->Description = FText::FromString(TEXT("+8 Attack Power. Kills detonate a fiery shockwave around the enemy."));
		EmberCore->ShortGlyph = TEXT("EC");
		EmberCore->Rarity = EDuckRarity::Rare;
		EmberCore->AccentColor = FLinearColor(1.0f, 0.42f, 0.12f, 1.f);
		EmberCore->PassiveStatBonus.AttackPower = 8.f;
		FDuckRelicProcDefinition EmberProc;
		EmberProc.TriggerEventTag = DuckTags::Event_Combat_OnKill;
		EmberProc.ProcType = EDuckRelicProcType::ExplosiveNova;
		EmberProc.BaseProcChance = 1.0f;
		EmberProc.BaseMagnitude = 1.65f;
		EmberProc.MagnitudePerExtraStack = 0.75f;
		EmberProc.Radius = 460.f;
		EmberProc.InternalCooldown = 0.2f;
		EmberProc.VfxColor = FLinearColor(1.0f, 0.40f, 0.10f, 1.f);
		EmberCore->Procs.Add(EmberProc);
		Relics.Add(EmberCore);

		// 3. Crimson Fang (Crit + Vampiric Heal)
		UDuckRelicData* CrimsonFang = NewObject<UDuckRelicData>(this, TEXT("Relic_CrimsonFang"));
		CrimsonFang->RelicId = TEXT("CrimsonFang");
		CrimsonFang->DisplayName = FText::FromString(TEXT("Crimson Fang"));
		CrimsonFang->Description = FText::FromString(TEXT("+12% Crit Chance, +4% Lifesteal. Crits heal you instantly."));
		CrimsonFang->ShortGlyph = TEXT("CF");
		CrimsonFang->Rarity = EDuckRarity::Uncommon;
		CrimsonFang->AccentColor = FLinearColor(0.95f, 0.16f, 0.30f, 1.f);
		CrimsonFang->PassiveStatBonus.CritChance = 0.12f;
		CrimsonFang->PassiveStatBonus.LifeSteal = 0.04f;
		FDuckRelicProcDefinition FangProc;
		FangProc.TriggerEventTag = DuckTags::Event_Combat_OnCrit;
		FangProc.ProcType = EDuckRelicProcType::VampiricHeal;
		FangProc.BaseProcChance = 0.65f;
		FangProc.BaseMagnitude = 1.0f;
		FangProc.MagnitudePerExtraStack = 0.6f;
		FangProc.InternalCooldown = 0.6f;
		FangProc.VfxColor = FLinearColor(1.0f, 0.20f, 0.35f, 1.f);
		CrimsonFang->Procs.Add(FangProc);
		Relics.Add(CrimsonFang);

		// 4. Phantom Feather (Extra Air Jump + Dodge Frenzy)
		UDuckRelicData* Feather = NewObject<UDuckRelicData>(this, TEXT("Relic_PhantomFeather"));
		Feather->RelicId = TEXT("PhantomFeather");
		Feather->DisplayName = FText::FromString(TEXT("Phantom Feather"));
		Feather->Description = FText::FromString(TEXT("+1 Air Jump, +55 Move Speed. Dashing triggers Attack Speed Frenzy."));
		Feather->ShortGlyph = TEXT("PF");
		Feather->Rarity = EDuckRarity::Common;
		Feather->AccentColor = FLinearColor(0.35f, 1.0f, 0.72f, 1.f);
		Feather->PassiveStatBonus.BonusJumps = 1.f;
		Feather->PassiveStatBonus.MoveSpeed = 55.f;
		FDuckRelicProcDefinition FeatherProc;
		FeatherProc.TriggerEventTag = DuckTags::Event_Combat_OnDodge;
		FeatherProc.ProcType = EDuckRelicProcType::TempFrenzyBuff;
		FeatherProc.BaseProcChance = 1.0f;
		FeatherProc.Duration = 4.5f;
		FeatherProc.InternalCooldown = 0.5f;
		FeatherProc.TempBuffStats.AttackSpeed = 0.35f;
		FeatherProc.TempBuffStats.MoveSpeed = 90.f;
		FeatherProc.VfxColor = FLinearColor(0.35f, 1.0f, 0.72f, 1.f);
		Feather->Procs.Add(FeatherProc);
		Relics.Add(Feather);

		// 5. Aether Prism (Homing Arcane Shards on Ability Use)
		UDuckRelicData* AetherPrism = NewObject<UDuckRelicData>(this, TEXT("Relic_AetherPrism"));
		AetherPrism->RelicId = TEXT("AetherPrism");
		AetherPrism->DisplayName = FText::FromString(TEXT("Aether Prism"));
		AetherPrism->Description = FText::FromString(TEXT("+10% Cooldown Reduction. Using abilities launches homing arcane missiles."));
		AetherPrism->ShortGlyph = TEXT("AP");
		AetherPrism->Rarity = EDuckRarity::Epic;
		AetherPrism->AccentColor = FLinearColor(0.78f, 0.32f, 1.0f, 1.f);
		AetherPrism->StackingMode = EDuckRelicStackingMode::Hyperbolic;
		AetherPrism->PassiveStatBonus.CooldownReduction = 0.10f;
		FDuckRelicProcDefinition PrismProc;
		PrismProc.TriggerEventTag = DuckTags::Event_Combat_OnAbilityUsed;
		PrismProc.ProcType = EDuckRelicProcType::HomingMissiles;
		PrismProc.BaseProcChance = 0.55f;
		PrismProc.ChancePerExtraStack = 0.15f;
		PrismProc.BaseMagnitude = 0.85f;
		PrismProc.MagnitudePerExtraStack = 0.35f;
		PrismProc.InternalCooldown = 1.1f;
		PrismProc.VfxColor = FLinearColor(0.82f, 0.35f, 1.0f, 1.f);
		AetherPrism->Procs.Add(PrismProc);
		Relics.Add(AetherPrism);

		// 6. Glacial Heart (Frost Zone on Hit)
		UDuckRelicData* GlacialHeart = NewObject<UDuckRelicData>(this, TEXT("Relic_GlacialHeart"));
		GlacialHeart->RelicId = TEXT("GlacialHeart");
		GlacialHeart->DisplayName = FText::FromString(TEXT("Glacial Heart"));
		GlacialHeart->Description = FText::FromString(TEXT("+30 Max Health, +10 Armor. Hits can summon chilling Frost Zones."));
		GlacialHeart->ShortGlyph = TEXT("GH");
		GlacialHeart->Rarity = EDuckRarity::Uncommon;
		GlacialHeart->AccentColor = FLinearColor(0.45f, 0.90f, 1.0f, 1.f);
		GlacialHeart->PassiveStatBonus.MaxHealth = 30.f;
		GlacialHeart->PassiveStatBonus.Armor = 10.f;
		FDuckRelicProcDefinition FrostProc;
		FrostProc.TriggerEventTag = DuckTags::Event_Combat_OnHit;
		FrostProc.ProcType = EDuckRelicProcType::FrostZone;
		FrostProc.BaseProcChance = 0.22f;
		FrostProc.ChancePerExtraStack = 0.08f;
		FrostProc.BaseMagnitude = 1.0f;
		FrostProc.Radius = 310.f;
		FrostProc.Duration = 3.5f;
		FrostProc.InternalCooldown = 2.2f;
		FrostProc.VfxColor = FLinearColor(0.45f, 0.92f, 1.0f, 1.f);
		GlacialHeart->Procs.Add(FrostProc);
		Relics.Add(GlacialHeart);

		// 7. Bastion Sigil (Barrier on Kill/Dodge)
		UDuckRelicData* Bastion = NewObject<UDuckRelicData>(this, TEXT("Relic_BastionSigil"));
		Bastion->RelicId = TEXT("BastionSigil");
		Bastion->DisplayName = FText::FromString(TEXT("Bastion Sigil"));
		Bastion->Description = FText::FromString(TEXT("+35 Max Shield. Kills grant a protective Shield Barrier."));
		Bastion->ShortGlyph = TEXT("BS");
		Bastion->Rarity = EDuckRarity::Common;
		Bastion->AccentColor = FLinearColor(0.28f, 0.65f, 1.0f, 1.f);
		Bastion->PassiveStatBonus.MaxShield = 35.f;
		FDuckRelicProcDefinition BarrierProc;
		BarrierProc.TriggerEventTag = DuckTags::Event_Combat_OnKill;
		BarrierProc.ProcType = EDuckRelicProcType::GrantBarrier;
		BarrierProc.BaseProcChance = 1.0f;
		BarrierProc.BaseMagnitude = 1.0f;
		BarrierProc.MagnitudePerExtraStack = 0.6f;
		BarrierProc.InternalCooldown = 0.5f;
		BarrierProc.VfxColor = FLinearColor(0.30f, 0.72f, 1.0f, 1.f);
		Bastion->Procs.Add(BarrierProc);
		Relics.Add(Bastion);

		// 8. Golden Idol (Gold & Crit Multiplier)
		UDuckRelicData* Idol = NewObject<UDuckRelicData>(this, TEXT("Relic_GoldenIdol"));
		Idol->RelicId = TEXT("GoldenIdol");
		Idol->DisplayName = FText::FromString(TEXT("Gilded Duck Idol"));
		Idol->Description = FText::FromString(TEXT("+35% Gold earned & +25% Crit Damage Multiplier."));
		Idol->ShortGlyph = TEXT("GI");
		Idol->Rarity = EDuckRarity::Common;
		Idol->AccentColor = FLinearColor(1.0f, 0.84f, 0.16f, 1.f);
		Idol->PassiveStatBonus.GoldMultiplier = 0.35f;
		Idol->PassiveStatBonus.CritMultiplier = 0.25f;
		Relics.Add(Idol);
	}

	// --- 3. PICKABLE CLASSES ---
	if (Classes.Num() == 0)
	{
		UDuckCharacterClassData* Strider = NewObject<UDuckCharacterClassData>(this, TEXT("Class_Strider"));
		Strider->ClassId = TEXT("Strider");
		Strider->DisplayName = FText::FromString(TEXT("STRIDER"));
		Strider->RoleTitle = FText::FromString(TEXT("Arcane Ranger"));
		Strider->Description = FText::FromString(TEXT("Agile ranged skirmisher with rapid Arcane Bolts, piercing Chrono-Rail, Phase Dash, and an autonomous Rift Sentinel Turret."));
		Strider->PrimaryColor = FLinearColor(0.14f, 0.72f, 0.96f, 1.f);
		Strider->AccentColor = FLinearColor(0.35f, 1.0f, 0.92f, 1.f);
		Strider->BaseMaxHealth = 145.f;
		Strider->BaseMaxShield = 45.f;
		Strider->BaseAttackPower = 24.f;
		Strider->BaseAttackSpeed = 1.10f;
		Strider->BaseCritChance = 0.15f;
		Strider->BaseArmor = 10.f;
		Strider->BaseMoveSpeed = 660.f;
		Strider->PrimaryAbility = UGA_DuckProjectileAttack::StaticClass();
		Strider->SecondaryAbility = UGA_DuckChronoRail::StaticClass();
		Strider->UtilityAbility = UGA_DuckDash::StaticClass();
		Strider->SpecialAbility = UGA_DuckDeployTurret::StaticClass();
		Strider->StartingWeapon = StarCarbine ? StarCarbine : (Items.Num() > 0 ? Items[0].Get() : nullptr);
		Classes.Add(Strider);

		UDuckCharacterClassData* Aegis = NewObject<UDuckCharacterClassData>(this, TEXT("Class_Aegis"));
		Aegis->ClassId = TEXT("Aegis");
		Aegis->DisplayName = FText::FromString(TEXT("AEGIS"));
		Aegis->RoleTitle = FText::FromString(TEXT("Storm Vanguard"));
		Aegis->Description = FText::FromString(TEXT("Heavy melee juggernaut with a 3-hit Storm Cleave combo, stunning Aegis Shockwave, Phase Dash, and Skybreaker Leap Slam."));
		Aegis->PrimaryColor = FLinearColor(0.92f, 0.45f, 0.14f, 1.f);
		Aegis->AccentColor = FLinearColor(1.0f, 0.86f, 0.22f, 1.f);
		Aegis->CharacterScale = 1.12f;
		Aegis->BaseMaxHealth = 220.f;
		Aegis->BaseMaxShield = 65.f;
		Aegis->BaseAttackPower = 28.f;
		Aegis->BaseAttackSpeed = 1.0f;
		Aegis->BaseCritChance = 0.10f;
		Aegis->BaseArmor = 24.f;
		Aegis->BaseMoveSpeed = 620.f;
		Aegis->PrimaryAbility = UGA_DuckMeleeCombo::StaticClass();
		Aegis->SecondaryAbility = UGA_DuckAoEBlast::StaticClass();
		Aegis->UtilityAbility = UGA_DuckDash::StaticClass();
		Aegis->SpecialAbility = UGA_DuckLeapSlam::StaticClass();
		Aegis->StartingWeapon = ThunderSword ? ThunderSword : (Items.Num() > 1 ? Items[1].Get() : nullptr);
		Classes.Insert(Aegis, 0); // Same order as the data assets
	}

	// --- 4. ENEMY ARCHETYPES ---
	if (Enemies.Num() == 0)
	{
		UDuckEnemyData* Swarmer = NewObject<UDuckEnemyData>(this, TEXT("Enemy_RiftSwarmer"));
		Swarmer->EnemyId = TEXT("RiftSwarmer");
		Swarmer->DisplayName = FText::FromString(TEXT("Rift Stalker"));
		Swarmer->BehaviorType = EDuckEnemyBehavior::Swarmer;
		Swarmer->MinThreatLevel = 1.0f;
		Swarmer->DirectorCreditCost = 10.f;
		Swarmer->BaseHealth = 70.f;
		Swarmer->BaseAttackPower = 12.f;
		Swarmer->MoveSpeed = 520.f;
		Swarmer->AttackRange = 220.f;
		Swarmer->AttackCooldown = 1.15f;
		Swarmer->GoldReward = 12;
		Swarmer->PrimaryColor = FLinearColor(0.82f, 0.18f, 0.24f, 1.f);
		Swarmer->AccentColor = FLinearColor(1.0f, 0.52f, 0.12f, 1.f);
		Swarmer->Scale = 0.95f;
		Enemies.Add(Swarmer);

		UDuckEnemyData* Spitter = NewObject<UDuckEnemyData>(this, TEXT("Enemy_PrismSpitter"));
		Spitter->EnemyId = TEXT("PrismSpitter");
		Spitter->DisplayName = FText::FromString(TEXT("Jade Seraph"));
		Spitter->BehaviorType = EDuckEnemyBehavior::Spitter;
		Spitter->MinThreatLevel = 1.0f;
		Spitter->DirectorCreditCost = 14.f;
		Spitter->BaseHealth = 85.f;
		Spitter->BaseAttackPower = 15.f;
		Spitter->MoveSpeed = 420.f;
		Spitter->AttackRange = 1350.f;
		Spitter->AttackCooldown = 1.85f;
		Spitter->GoldReward = 16;
		Spitter->PrimaryColor = FLinearColor(0.22f, 0.65f, 0.35f, 1.f);
		Spitter->AccentColor = FLinearColor(0.55f, 1.0f, 0.25f, 1.f);
		Spitter->Scale = 1.02f;
		Enemies.Add(Spitter);

		UDuckEnemyData* Charger = NewObject<UDuckEnemyData>(this, TEXT("Enemy_ObsidianCharger"));
		Charger->EnemyId = TEXT("ObsidianCharger");
		Charger->DisplayName = FText::FromString(TEXT("Obsidian Behemoth"));
		Charger->BehaviorType = EDuckEnemyBehavior::Charger;
		Charger->MinThreatLevel = 1.45f;
		Charger->DirectorCreditCost = 24.f;
		Charger->BaseHealth = 210.f;
		Charger->BaseAttackPower = 24.f;
		Charger->BaseArmor = 18.f;
		Charger->MoveSpeed = 450.f;
		Charger->AttackRange = 850.f;
		Charger->AttackCooldown = 3.1f;
		Charger->GoldReward = 28;
		Charger->ShardDropChance = 0.28f;
		Charger->RelicDropChance = 0.14f;
		Charger->PrimaryColor = FLinearColor(0.22f, 0.18f, 0.28f, 1.f);
		Charger->AccentColor = FLinearColor(1.0f, 0.22f, 0.12f, 1.f);
		Charger->Scale = 1.18f;
		Enemies.Add(Charger);

		UDuckEnemyData* Weaver = NewObject<UDuckEnemyData>(this, TEXT("Enemy_HexWeaver"));
		Weaver->EnemyId = TEXT("HexWeaver");
		Weaver->DisplayName = FText::FromString(TEXT("Void Oracle"));
		Weaver->BehaviorType = EDuckEnemyBehavior::Weaver;
		Weaver->MinThreatLevel = 1.85f;
		Weaver->DirectorCreditCost = 28.f;
		Weaver->BaseHealth = 155.f;
		Weaver->BaseAttackPower = 22.f;
		Weaver->MoveSpeed = 400.f;
		Weaver->AttackRange = 1450.f;
		Weaver->AttackCooldown = 2.6f;
		Weaver->GoldReward = 32;
		Weaver->ShardDropChance = 0.32f;
		Weaver->RelicDropChance = 0.18f;
		Weaver->PrimaryColor = FLinearColor(0.42f, 0.14f, 0.62f, 1.f);
		Weaver->AccentColor = FLinearColor(0.92f, 0.35f, 1.0f, 1.f);
		Weaver->Scale = 1.05f;
		Enemies.Add(Weaver);
	}

	// --- 5. STAGE THEMES ---
	if (StageThemes.Num() == 0)
	{
		UDuckStageThemeData* Meteor = NewObject<UDuckStageThemeData>(this, TEXT("Theme_MeteorStorm"));
		Meteor->ThemeId = TEXT("MeteorStorm");
		Meteor->DisplayName = FText::FromString(TEXT("METEOR STORM"));
		Meteor->Description = FText::FromString(TEXT("Blazing meteors strike telegraphed zones — bait enemies into the blast!"));
		Meteor->Mechanic = EDuckStageThemeMechanic::MeteorStorm;
		Meteor->AccentColor = FLinearColor(1.0f, 0.42f, 0.10f, 1.f);
		Meteor->SunTintColor = FLinearColor(1.0f, 0.80f, 0.56f, 1.f);
		Meteor->FogTintColor = FLinearColor(0.35f, 0.16f, 0.08f, 1.f);
		Meteor->EventIntervalSeconds = 7.5f;
		Meteor->BaseHazardDamage = 36.f;
		StageThemes.Add(Meteor);

		UDuckStageThemeData* BloodMoon = NewObject<UDuckStageThemeData>(this, TEXT("Theme_BloodMoon"));
		BloodMoon->ThemeId = TEXT("BloodMoon");
		BloodMoon->DisplayName = FText::FromString(TEXT("BLOOD MOON"));
		BloodMoon->Description = FText::FromString(TEXT("Enemies frenzy under crimson skies while players surge with +20% Crit & Lifesteal!"));
		BloodMoon->Mechanic = EDuckStageThemeMechanic::BloodMoon;
		BloodMoon->AccentColor = FLinearColor(0.95f, 0.14f, 0.25f, 1.f);
		BloodMoon->SunTintColor = FLinearColor(1.0f, 0.42f, 0.42f, 1.f);
		BloodMoon->FogTintColor = FLinearColor(0.32f, 0.05f, 0.08f, 1.f);
		BloodMoon->EventIntervalSeconds = 8.5f;
		StageThemes.Add(BloodMoon);

		UDuckStageThemeData* Tempest = NewObject<UDuckStageThemeData>(this, TEXT("Theme_ArcaneTempest"));
		Tempest->ThemeId = TEXT("ArcaneTempest");
		Tempest->DisplayName = FText::FromString(TEXT("ARCANE TEMPEST"));
		Tempest->Description = FText::FromString(TEXT("Crackling lightning pillars rain down and supercharge player attack & cooldown speed!"));
		Tempest->Mechanic = EDuckStageThemeMechanic::ArcaneTempest;
		Tempest->AccentColor = FLinearColor(0.65f, 0.35f, 1.0f, 1.f);
		Tempest->SunTintColor = FLinearColor(0.70f, 0.65f, 1.0f, 1.f);
		Tempest->FogTintColor = FLinearColor(0.14f, 0.10f, 0.32f, 1.f);
		Tempest->EventIntervalSeconds = 6.8f;
		Tempest->BaseHazardDamage = 40.f;
		StageThemes.Add(Tempest);
	}
}

UDuckCharacterClassData* UDuckContentRegistry::GetClassByIndex(int32 Index) const
{
	if (Classes.Num() == 0) return nullptr;
	return Classes[FMath::Clamp(Index, 0, Classes.Num() - 1)];
}

UDuckRelicData* UDuckContentRegistry::GetRandomRelic(bool bRareOrBetter) const
{
	if (Relics.Num() == 0) return nullptr;

	TArray<UDuckRelicData*> Pool;
	for (UDuckRelicData* R : Relics)
	{
		if (!R) continue;
		if (!bRareOrBetter || R->Rarity >= EDuckRarity::Rare)
		{
			Pool.Add(R);
		}
	}
	if (Pool.Num() == 0) Pool = Relics;
	return Pool[FMath::RandRange(0, Pool.Num() - 1)];
}

UDuckItemData* UDuckContentRegistry::GetRandomActiveItem(const UDuckItemData* Exclude) const
{
	// Weapons are tied to the class, so only active items ever drop
	TArray<UDuckItemData*> Pool;
	for (UDuckItemData* Item : Items)
	{
		if (Item && Item != Exclude && Item->Category == EDuckItemCategory::Consumable)
		{
			Pool.Add(Item);
		}
	}
	return Pool.Num() > 0 ? Pool[FMath::RandRange(0, Pool.Num() - 1)] : nullptr;
}

UDuckItemData* UDuckContentRegistry::GetHealthPotionItem() const
{
	for (UDuckItemData* Item : Items)
	{
		if (Item && Item->Category == EDuckItemCategory::Consumable && Item->ConsumableHealAmount > 0.f)
		{
			return Item;
		}
	}
	return Items.Num() > 0 ? Items[0] : nullptr;
}

UDuckStageThemeData* UDuckContentRegistry::GetThemeForStage(int32 StageIndex) const
{
	if (StageThemes.Num() == 0) return nullptr;
	return StageThemes[(FMath::Max(1, StageIndex) - 1) % StageThemes.Num()];
}
