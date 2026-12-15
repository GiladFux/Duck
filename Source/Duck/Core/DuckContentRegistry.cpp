#include "Core/DuckContentRegistry.h"
#include "Core/DuckBalance.h"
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
	// The playtest panel also constructs a temporary registry without a world context.
	if (GetGameInstance()->GetWorldContext())
	{
		DuckBalance::Apply(*this);
	}
}

void UDuckContentRegistry::ScanAssetDirectory()
{
	FAssetRegistryModule& AssetRegistryModule = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
#if WITH_EDITOR
	// Uncooked -game sessions can initialize the game instance before the
	// background registry scan reaches Duck. Both peers need the same assets.
	AssetRegistryModule.Get().ScanPathsSynchronous({TEXT("/Game/Duck/Data")});
#endif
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

	// Match the built-in cycle (Meteor Storm, Blood Moon, Arcane Tempest).
	// Classes are sorted after merging all fallbacks below.
	StageThemes.Sort([](const UDuckStageThemeData& A, const UDuckStageThemeData& B)
	{
		if (A.Mechanic != B.Mechanic) return A.Mechanic < B.Mechanic;
		return A.GetFName().LexicalLess(B.GetFName());
	});
}

void UDuckContentRegistry::PopulateBuiltInFallbacks()
{
	auto HasClassId = [&](FName Id) -> bool
	{
		for (const UDuckCharacterClassData* Existing : Classes)
		{
			if (Existing && Existing->ClassId == Id) return true;
		}
		return false;
	};
	auto FindItemById = [&](FName Id) -> UDuckItemData*
	{
		for (UDuckItemData* Existing : Items)
		{
			if (Existing && Existing->ItemId == Id) return Existing;
		}
		return nullptr;
	};
	auto HasRelicId = [&](FName Id) -> bool
	{
		for (const UDuckRelicData* Existing : Relics)
		{
			if (Existing && Existing->RelicId == Id) return true;
		}
		return false;
	};
	auto HasEnemyId = [&](FName Id) -> bool
	{
		for (const UDuckEnemyData* Existing : Enemies)
		{
			if (Existing && Existing->EnemyId == Id) return true;
		}
		return false;
	};

	// --- 1. NORMAL ITEMS & ACTIVE ITEMS (merge missing by ItemId so DataAssets keep precedence!) ---
	UDuckItemData* StarCarbine = FindItemById(TEXT("StarforgedCarbine"));
	if (!StarCarbine)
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
	}

	UDuckItemData* ThunderSword = FindItemById(TEXT("ThundercladBlade"));
	if (!ThunderSword)
	{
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
	}

	UDuckItemData* Voidfang = FindItemById(TEXT("VoidfangEdge"));
	if (!Voidfang)
	{
		Voidfang = NewObject<UDuckItemData>(this, TEXT("Item_VoidfangEdge"));
		Voidfang->ItemId = TEXT("VoidfangEdge");
		Voidfang->DisplayName = FText::FromString(TEXT("Voidfang Edge"));
		Voidfang->Description = FText::FromString(TEXT("High-crit shadow blade infused with void lifesteal."));
		Voidfang->Category = EDuckItemCategory::Weapon;
		Voidfang->Rarity = EDuckRarity::Rare;
		Voidfang->EquipStatBonus.AttackPower = 12.f;
		Voidfang->EquipStatBonus.CritChance = 0.08f;
		Voidfang->EquipStatBonus.LifeSteal = 0.04f;
		Voidfang->PerUpgradeLevelBonus.AttackPower = 8.f;
		Voidfang->PerUpgradeLevelBonus.CritMultiplier = 0.15f;
		Items.Add(Voidfang);
	}

	UDuckItemData* SolarStaff = FindItemById(TEXT("Weapon_SolarStaff"));
	if (!SolarStaff)
	{
		SolarStaff = NewObject<UDuckItemData>(this, TEXT("Item_SolarStaff"));
		SolarStaff->ItemId = TEXT("Weapon_SolarStaff");
		SolarStaff->DisplayName = FText::FromString(TEXT("Solaris Emberstaff"));
		SolarStaff->Description = FText::FromString(TEXT("Gilded sun-forged staff channeling molten starlight."));
		SolarStaff->Category = EDuckItemCategory::Weapon;
		SolarStaff->Rarity = EDuckRarity::Uncommon;
		SolarStaff->EquipStatBonus.AttackPower = 11.f;
		SolarStaff->EquipStatBonus.CritChance = 0.05f;
		SolarStaff->PerUpgradeLevelBonus.AttackPower = 8.f;
		SolarStaff->PerUpgradeLevelBonus.CritChance = 0.03f;
		Items.Add(SolarStaff);
	}

	UDuckItemData* GroveHalberd = FindItemById(TEXT("Weapon_GroveHalberd"));
	if (!GroveHalberd)
	{
		GroveHalberd = NewObject<UDuckItemData>(this, TEXT("Item_GroveHalberd"));
		GroveHalberd->ItemId = TEXT("Weapon_GroveHalberd");
		GroveHalberd->DisplayName = FText::FromString(TEXT("Grovekeeper Halberd"));
		GroveHalberd->Description = FText::FromString(TEXT("Emerald-inlaid sacred polearm of the ancient sanctuaries."));
		GroveHalberd->Category = EDuckItemCategory::Weapon;
		GroveHalberd->Rarity = EDuckRarity::Uncommon;
		GroveHalberd->EquipStatBonus.AttackPower = 10.f;
		GroveHalberd->EquipStatBonus.MaxShield = 15.f;
		GroveHalberd->PerUpgradeLevelBonus.AttackPower = 7.f;
		GroveHalberd->PerUpgradeLevelBonus.MaxHealth = 15.f;
		Items.Add(GroveHalberd);
	}

	if (!FindItemById(TEXT("AegisPlate")))
	{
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
	}

	if (!FindItemById(TEXT("ElixirMending")))
	{
		UDuckItemData* Elixir = NewObject<UDuckItemData>(this, TEXT("Item_ElixirMending"));
		Elixir->ItemId = TEXT("ElixirMending");
		Elixir->DisplayName = FText::FromString(TEXT("Elixir of Mending"));
		Elixir->Description = FText::FromString(TEXT("Restores 85 Health and grants 35 Shield."));
		Elixir->Category = EDuckItemCategory::Consumable;
		Elixir->Rarity = EDuckRarity::Common;
		Elixir->ActiveCooldown = 45.f;
		Elixir->ConsumableHealAmount = 85.f;
		Elixir->ConsumableShieldAmount = 35.f;
		Items.Add(Elixir);
	}

	if (!FindItemById(TEXT("BerserkTonic")))
	{
		UDuckItemData* Tonic = NewObject<UDuckItemData>(this, TEXT("Item_BerserkTonic"));
		Tonic->ItemId = TEXT("BerserkTonic");
		Tonic->DisplayName = FText::FromString(TEXT("Berserk Tonic"));
		Tonic->Description = FText::FromString(TEXT("+45% Attack Speed, +20% Crit, +140 Move Speed for 12s."));
		Tonic->Category = EDuckItemCategory::Consumable;
		Tonic->Rarity = EDuckRarity::Uncommon;
		Tonic->ActiveCooldown = 45.f;
		Tonic->ConsumableTempBuff.AttackSpeed = 0.45f;
		Tonic->ConsumableTempBuff.CritChance = 0.20f;
		Tonic->ConsumableTempBuff.MoveSpeed = 140.f;
		Tonic->ConsumableBuffDuration = 12.f;
		Items.Add(Tonic);
	}

	// --- 4 NEW ACTIVE ITEMS ([Q]) ---
	if (!FindItemById(TEXT("StormcallerBell")))
	{
		UDuckItemData* Bell = NewObject<UDuckItemData>(this, TEXT("Item_StormcallerBell"));
		Bell->ItemId = TEXT("StormcallerBell");
		Bell->DisplayName = FText::FromString(TEXT("Stormcaller Bell"));
		Bell->Description = FText::FromString(TEXT("Strikes up to 5 nearby enemies and active boss pylons with sky lightning for 260% Attack Power and brief stagger."));
		Bell->Category = EDuckItemCategory::Consumable;
		Bell->Rarity = EDuckRarity::Rare;
		Bell->AccentColor = FLinearColor(0.28f, 0.90f, 1.0f, 1.f);
		Bell->ActiveEffect = EDuckActiveItemEffect::StormcallerBolts;
		Bell->ActiveEffectRadius = 1200.f;
		Bell->ActiveEffectMagnitude = 2.6f;
		Bell->ActiveCooldown = 38.f;
		Items.Add(Bell);
	}

	if (!FindItemById(TEXT("JadeMirror")))
	{
		UDuckItemData* Mirror = NewObject<UDuckItemData>(this, TEXT("Item_JadeMirror"));
		Mirror->ItemId = TEXT("JadeMirror");
		Mirror->DisplayName = FText::FromString(TEXT("Jade Aegis Mirror"));
		Mirror->Description = FText::FromString(TEXT("Grants 3.0s invulnerability, +90 Shield, and unleashes an emerald knockback shockwave for 120% Attack Power."));
		Mirror->Category = EDuckItemCategory::Consumable;
		Mirror->Rarity = EDuckRarity::Epic;
		Mirror->AccentColor = FLinearColor(0.18f, 0.96f, 0.62f, 1.f);
		Mirror->ActiveEffect = EDuckActiveItemEffect::JadeAegisMirror;
		Mirror->ActiveEffectRadius = 520.f;
		Mirror->ActiveEffectMagnitude = 90.f;
		Mirror->ActiveCooldown = 42.f;
		Items.Add(Mirror);
	}

	if (!FindItemById(TEXT("GalewingTalisman")))
	{
		UDuckItemData* Gale = NewObject<UDuckItemData>(this, TEXT("Item_GalewingTalisman"));
		Gale->ItemId = TEXT("GalewingTalisman");
		Gale->DisplayName = FText::FromString(TEXT("Galewing Talisman"));
		Gale->Description = FText::FromString(TEXT("Refills Dash charges, vaults you forward on a gust of wind, and grants +35% Move Speed & +2 Bonus Jumps for 8s."));
		Gale->Category = EDuckItemCategory::Consumable;
		Gale->Rarity = EDuckRarity::Uncommon;
		Gale->AccentColor = FLinearColor(0.40f, 1.0f, 0.85f, 1.f);
		Gale->ActiveEffect = EDuckActiveItemEffect::GalewingSurge;
		Gale->ActiveEffectRadius = 300.f;
		Gale->ActiveEffectMagnitude = 0.35f;
		Gale->ActiveCooldown = 28.f;
		Items.Add(Gale);
	}

	if (!FindItemById(TEXT("CinderCenser")))
	{
		UDuckItemData* Censer = NewObject<UDuckItemData>(this, TEXT("Item_CinderCenser"));
		Censer->ItemId = TEXT("CinderCenser");
		Censer->DisplayName = FText::FromString(TEXT("Cinder Censer"));
		Censer->Description = FText::FromString(TEXT("Surrounds you in a pulsing 6s solar firestorm that sears enemies and boss pylons every 0.5s for 65% Attack Power."));
		Censer->Category = EDuckItemCategory::Consumable;
		Censer->Rarity = EDuckRarity::Epic;
		Censer->AccentColor = FLinearColor(1.0f, 0.42f, 0.08f, 1.f);
		Censer->ActiveEffect = EDuckActiveItemEffect::CinderFirestorm;
		Censer->ActiveEffectRadius = 480.f;
		Censer->ActiveEffectMagnitude = 0.65f;
		Censer->ActiveCooldown = 45.f;
		Items.Add(Censer);
	}

	// --- 2. STACKABLE ROGUELIKE RELICS (merge missing by RelicId) ---
	if (!HasRelicId(TEXT("VoltCoil")) && !HasRelicId(TEXT("ChainFeather")))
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
	}

	if (!HasRelicId(TEXT("EmberCore")) && !HasRelicId(TEXT("NovaEgg")))
	{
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
	}

	if (!HasRelicId(TEXT("CrimsonFang")) && !HasRelicId(TEXT("VampiricFang")))
	{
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
	}

	if (!HasRelicId(TEXT("PhantomFeather")))
	{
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
	}

	if (!HasRelicId(TEXT("AetherPrism")))
	{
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
	}

	if (!HasRelicId(TEXT("GlacialHeart")) && !HasRelicId(TEXT("FrostQuill")))
	{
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
	}

	if (!HasRelicId(TEXT("BastionSigil")))
	{
		// 7. Bastion Sigil (Barrier on Kill)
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
	}

	if (!HasRelicId(TEXT("GoldenIdol")))
	{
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

	// --- 6 NEW DARK-MYTHIC RELICS ---
	if (!HasRelicId(TEXT("WindrunnerBell")))
	{
		UDuckRelicData* WindBell = NewObject<UDuckRelicData>(this, TEXT("Relic_WindrunnerBell"));
		WindBell->RelicId = TEXT("WindrunnerBell");
		WindBell->DisplayName = FText::FromString(TEXT("Windrunner Bell"));
		WindBell->Description = FText::FromString(TEXT("+65 Move Speed, +8% Attack Speed. Using any ability chimes a burst of wind haste."));
		WindBell->ShortGlyph = TEXT("WB");
		WindBell->Rarity = EDuckRarity::Common;
		WindBell->AccentColor = FLinearColor(0.42f, 0.96f, 0.84f, 1.f);
		WindBell->PassiveStatBonus.MoveSpeed = 65.f;
		WindBell->PassiveStatBonus.AttackSpeed = 0.08f;
		FDuckRelicProcDefinition WindProc;
		WindProc.TriggerEventTag = DuckTags::Event_Combat_OnAbilityUsed;
		WindProc.ProcType = EDuckRelicProcType::TempFrenzyBuff;
		WindProc.BaseProcChance = 1.0f;
		WindProc.Duration = 4.0f;
		WindProc.InternalCooldown = 1.2f;
		WindProc.TempBuffStats.MoveSpeed = 110.f;
		WindProc.TempBuffStats.AttackSpeed = 0.20f;
		WindProc.VfxColor = FLinearColor(0.42f, 0.96f, 0.84f, 1.f);
		WindBell->Procs.Add(WindProc);
		Relics.Add(WindBell);
	}

	if (!HasRelicId(TEXT("ExecutionerSeal")))
	{
		UDuckRelicData* ExecSeal = NewObject<UDuckRelicData>(this, TEXT("Relic_ExecutionerSeal"));
		ExecSeal->RelicId = TEXT("ExecutionerSeal");
		ExecSeal->DisplayName = FText::FromString(TEXT("Executioner's Seal"));
		ExecSeal->Description = FText::FromString(TEXT("+10 Attack Power, +10% Crit Chance. Deals +40% bonus execute damage (+20% per stack) to enemies and pylons below 35% HP."));
		ExecSeal->ShortGlyph = TEXT("ES");
		ExecSeal->Rarity = EDuckRarity::Rare;
		ExecSeal->AccentColor = FLinearColor(0.95f, 0.22f, 0.20f, 1.f);
		ExecSeal->PassiveStatBonus.AttackPower = 10.f;
		ExecSeal->PassiveStatBonus.CritChance = 0.10f;
		Relics.Add(ExecSeal);
	}

	if (!HasRelicId(TEXT("SunfireLantern")))
	{
		UDuckRelicData* Lantern = NewObject<UDuckRelicData>(this, TEXT("Relic_SunfireLantern"));
		Lantern->RelicId = TEXT("SunfireLantern");
		Lantern->DisplayName = FText::FromString(TEXT("Sunfire Lantern"));
		Lantern->Description = FText::FromString(TEXT("+12 Attack Power. Hits have a 28% chance to erupt in a blazing solar burst."));
		Lantern->ShortGlyph = TEXT("SL");
		Lantern->Rarity = EDuckRarity::Rare;
		Lantern->AccentColor = FLinearColor(1.0f, 0.56f, 0.14f, 1.f);
		Lantern->PassiveStatBonus.AttackPower = 12.f;
		FDuckRelicProcDefinition SunProc;
		SunProc.TriggerEventTag = DuckTags::Event_Combat_OnHit;
		SunProc.ProcType = EDuckRelicProcType::ExplosiveNova;
		SunProc.BaseProcChance = 0.28f;
		SunProc.ChancePerExtraStack = 0.10f;
		SunProc.BaseMagnitude = 0.85f;
		SunProc.MagnitudePerExtraStack = 0.35f;
		SunProc.Radius = 340.f;
		SunProc.InternalCooldown = 0.70f;
		SunProc.VfxColor = FLinearColor(1.0f, 0.56f, 0.14f, 1.f);
		Lantern->Procs.Add(SunProc);
		Relics.Add(Lantern);
	}

	if (!HasRelicId(TEXT("LotusWard")))
	{
		UDuckRelicData* Lotus = NewObject<UDuckRelicData>(this, TEXT("Relic_LotusWard"));
		Lotus->RelicId = TEXT("LotusWard");
		Lotus->DisplayName = FText::FromString(TEXT("Lotus Ward"));
		Lotus->Description = FText::FromString(TEXT("+35 Max Health, +12 Armor, +25 Max Shield. Taking damage blooms a protective jade barrier."));
		Lotus->ShortGlyph = TEXT("LW");
		Lotus->Rarity = EDuckRarity::Uncommon;
		Lotus->AccentColor = FLinearColor(0.22f, 0.92f, 0.62f, 1.f);
		Lotus->PassiveStatBonus.MaxHealth = 35.f;
		Lotus->PassiveStatBonus.Armor = 12.f;
		Lotus->PassiveStatBonus.MaxShield = 25.f;
		FDuckRelicProcDefinition WardProc;
		WardProc.TriggerEventTag = DuckTags::Event_Combat_OnDamaged;
		WardProc.ProcType = EDuckRelicProcType::GrantBarrier;
		WardProc.BaseProcChance = 1.0f;
		WardProc.BaseMagnitude = 2.0f;
		WardProc.MagnitudePerExtraStack = 1.1f;
		WardProc.InternalCooldown = 5.0f;
		WardProc.VfxColor = FLinearColor(0.22f, 0.92f, 0.62f, 1.f);
		Lotus->Procs.Add(WardProc);
		Relics.Add(Lotus);
	}

	if (!HasRelicId(TEXT("TempestQuiver")))
	{
		UDuckRelicData* Quiver = NewObject<UDuckRelicData>(this, TEXT("Relic_TempestQuiver"));
		Quiver->RelicId = TEXT("TempestQuiver");
		Quiver->DisplayName = FText::FromString(TEXT("Tempest Quiver"));
		Quiver->Description = FText::FromString(TEXT("+16% Attack Speed, +10% Crit Chance. Critical strikes loose homing storm bolts."));
		Quiver->ShortGlyph = TEXT("TQ");
		Quiver->Rarity = EDuckRarity::Epic;
		Quiver->AccentColor = FLinearColor(0.32f, 0.86f, 1.0f, 1.f);
		Quiver->PassiveStatBonus.AttackSpeed = 0.16f;
		Quiver->PassiveStatBonus.CritChance = 0.10f;
		FDuckRelicProcDefinition QuiverProc;
		QuiverProc.TriggerEventTag = DuckTags::Event_Combat_OnCrit;
		QuiverProc.ProcType = EDuckRelicProcType::HomingMissiles;
		QuiverProc.BaseProcChance = 0.55f;
		QuiverProc.ChancePerExtraStack = 0.15f;
		QuiverProc.BaseMagnitude = 0.95f;
		QuiverProc.MagnitudePerExtraStack = 0.40f;
		QuiverProc.InternalCooldown = 0.65f;
		QuiverProc.VfxColor = FLinearColor(0.32f, 0.86f, 1.0f, 1.f);
		Quiver->Procs.Add(QuiverProc);
		Relics.Add(Quiver);
	}

	if (!HasRelicId(TEXT("SoulChalice")))
	{
		UDuckRelicData* Chalice = NewObject<UDuckRelicData>(this, TEXT("Relic_SoulChalice"));
		Chalice->RelicId = TEXT("SoulChalice");
		Chalice->DisplayName = FText::FromString(TEXT("Soul Chalice"));
		Chalice->Description = FText::FromString(TEXT("+40 Max Health, +5% Lifesteal. Kills siphon vitality to heal you and nearby co-op allies."));
		Chalice->ShortGlyph = TEXT("SC");
		Chalice->Rarity = EDuckRarity::Legendary;
		Chalice->AccentColor = FLinearColor(0.28f, 1.0f, 0.54f, 1.f);
		Chalice->PassiveStatBonus.MaxHealth = 40.f;
		Chalice->PassiveStatBonus.LifeSteal = 0.05f;
		FDuckRelicProcDefinition ChaliceProc;
		ChaliceProc.TriggerEventTag = DuckTags::Event_Combat_OnKill;
		ChaliceProc.ProcType = EDuckRelicProcType::VampiricHeal;
		ChaliceProc.BaseProcChance = 1.0f;
		ChaliceProc.BaseMagnitude = 1.5f;
		ChaliceProc.MagnitudePerExtraStack = 0.7f;
		ChaliceProc.InternalCooldown = 0.6f;
		ChaliceProc.VfxColor = FLinearColor(0.28f, 1.0f, 0.54f, 1.f);
		Chalice->Procs.Add(ChaliceProc);
		Relics.Add(Chalice);
	}

	// --- 3. PICKABLE CLASSES (All 5 Champions merged by ClassId, deterministically sorted 0..4!) ---
	if (!HasClassId(TEXT("Aegis")))
	{
		UDuckCharacterClassData* Aegis = NewObject<UDuckCharacterClassData>(this, TEXT("Class_Aegis"));
		Aegis->ClassId = TEXT("Aegis");
		Aegis->DisplayName = FText::FromString(TEXT("Aegis Vanguard"));
		Aegis->RoleTitle = FText::FromString(TEXT("Storm Vanguard"));
		Aegis->Description = FText::FromString(TEXT("Heavy melee juggernaut with a 3-hit Storm Cleave combo, stunning Aegis Shockwave, Phase Dash, and Skybreaker Leap Slam."));
		Aegis->PrimaryColor = FLinearColor(0.92f, 0.45f, 0.14f, 1.f);
		Aegis->AccentColor = FLinearColor(1.0f, 0.86f, 0.22f, 1.f);
		Aegis->CharacterScale = 1.12f;
		Aegis->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_ThundercladBlade.SM_Weapon_ThundercladBlade");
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
		Classes.Add(Aegis);
	}

	if (!HasClassId(TEXT("Strider")))
	{
		UDuckCharacterClassData* Strider = NewObject<UDuckCharacterClassData>(this, TEXT("Class_Strider"));
		Strider->ClassId = TEXT("Strider");
		Strider->DisplayName = FText::FromString(TEXT("Strider Ranger"));
		Strider->RoleTitle = FText::FromString(TEXT("Arcane Ranger"));
		Strider->Description = FText::FromString(TEXT("Agile ranged skirmisher with rapid Arcane Bolts, piercing Chrono-Rail, Phase Dash, and an autonomous Rift Sentinel Turret."));
		Strider->PrimaryColor = FLinearColor(0.14f, 0.72f, 0.96f, 1.f);
		Strider->AccentColor = FLinearColor(0.35f, 1.0f, 0.92f, 1.f);
		Strider->CharacterScale = 1.0f;
		Strider->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_StarforgedCarbine.SM_Weapon_StarforgedCarbine");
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
	}

	if (!HasClassId(TEXT("PyreSeer")))
	{
		UDuckCharacterClassData* PyreSeer = NewObject<UDuckCharacterClassData>(this, TEXT("Class_PyreSeer"));
		PyreSeer->ClassId = TEXT("PyreSeer");
		PyreSeer->DisplayName = FText::FromString(TEXT("Pyre Seer"));
		PyreSeer->RoleTitle = FText::FromString(TEXT("Ember Spellblade"));
		PyreSeer->Description = FText::FromString(TEXT("Sun-sworn pyromancer commanding explosive Ember Firebolts, volcanic Solar Eruptions, and a scorching Supernova Ring."));
		PyreSeer->PrimaryColor = FLinearColor(1.0f, 0.42f, 0.12f, 1.f);
		PyreSeer->AccentColor = FLinearColor(1.0f, 0.85f, 0.28f, 1.f);
		PyreSeer->CharacterScale = 1.02f;
		PyreSeer->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_SolarStaff.SM_Weapon_SolarStaff");
		PyreSeer->BaseMaxHealth = 150.f;
		PyreSeer->BaseMaxShield = 55.f;
		PyreSeer->BaseAttackPower = 30.f;
		PyreSeer->BaseAttackSpeed = 1.05f;
		PyreSeer->BaseCritChance = 0.15f;
		PyreSeer->BaseArmor = 10.f;
		PyreSeer->BaseMoveSpeed = 640.f;
		PyreSeer->PrimaryAbility = UGA_DuckFirebolt::StaticClass();
		PyreSeer->SecondaryAbility = UGA_DuckSolarEruption::StaticClass();
		PyreSeer->UtilityAbility = UGA_DuckDash::StaticClass();
		PyreSeer->SpecialAbility = UGA_DuckSupernovaRing::StaticClass();
		PyreSeer->StartingWeapon = SolarStaff;
		Classes.Add(PyreSeer);
	}

	if (!HasClassId(TEXT("UmbraBlade")))
	{
		UDuckCharacterClassData* UmbraBlade = NewObject<UDuckCharacterClassData>(this, TEXT("Class_UmbraBlade"));
		UmbraBlade->ClassId = TEXT("UmbraBlade");
		UmbraBlade->DisplayName = FText::FromString(TEXT("Umbra Blade"));
		UmbraBlade->RoleTitle = FText::FromString(TEXT("Shadow Assassin"));
		UmbraBlade->Description = FText::FromString(TEXT("Lethal dusk-walker gifted with an innate double-jump, rapid Shadow Flurry combos, piercing Shadow Fans, and Eclipse Blink."));
		UmbraBlade->PrimaryColor = FLinearColor(0.58f, 0.24f, 0.96f, 1.f);
		UmbraBlade->AccentColor = FLinearColor(0.86f, 0.90f, 1.0f, 1.f);
		UmbraBlade->CharacterScale = 0.96f;
		UmbraBlade->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_VoidfangEdge.SM_Weapon_VoidfangEdge");
		UmbraBlade->BaseMaxHealth = 130.f;
		UmbraBlade->BaseMaxShield = 35.f;
		UmbraBlade->BaseAttackPower = 27.f;
		UmbraBlade->BaseAttackSpeed = 1.25f;
		UmbraBlade->BaseCritChance = 0.24f;
		UmbraBlade->BaseArmor = 6.f;
		UmbraBlade->BaseMoveSpeed = 700.f;
		UmbraBlade->BaseBonusJumps = 1.f;
		UmbraBlade->PrimaryAbility = UGA_DuckShadowFlurry::StaticClass();
		UmbraBlade->SecondaryAbility = UGA_DuckShadowFan::StaticClass();
		UmbraBlade->UtilityAbility = UGA_DuckDash::StaticClass();
		UmbraBlade->SpecialAbility = UGA_DuckEclipseBlink::StaticClass();
		UmbraBlade->StartingWeapon = Voidfang;
		Classes.Add(UmbraBlade);
	}

	if (!HasClassId(TEXT("VerdantWarden")))
	{
		UDuckCharacterClassData* Verdant = NewObject<UDuckCharacterClassData>(this, TEXT("Class_VerdantWarden"));
		Verdant->ClassId = TEXT("VerdantWarden");
		Verdant->DisplayName = FText::FromString(TEXT("Verdant Warden"));
		Verdant->RoleTitle = FText::FromString(TEXT("Grove Mystic"));
		Verdant->Description = FText::FromString(TEXT("Ancient sanctuary keeper wielding homing Thorn Lances, restorative Gale Cyclones, and a healing Sanctuary Spire."));
		Verdant->PrimaryColor = FLinearColor(0.16f, 0.84f, 0.50f, 1.f);
		Verdant->AccentColor = FLinearColor(0.96f, 0.80f, 0.30f, 1.f);
		Verdant->CharacterScale = 1.06f;
		Verdant->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_GroveHalberd.SM_Weapon_GroveHalberd");
		Verdant->BaseMaxHealth = 195.f;
		Verdant->BaseMaxShield = 75.f;
		Verdant->BaseAttackPower = 23.f;
		Verdant->BaseAttackSpeed = 1.05f;
		Verdant->BaseCritChance = 0.12f;
		Verdant->BaseArmor = 15.f;
		Verdant->BaseMoveSpeed = 635.f;
		Verdant->PrimaryAbility = UGA_DuckThornLance::StaticClass();
		Verdant->SecondaryAbility = UGA_DuckGaleCyclone::StaticClass();
		Verdant->UtilityAbility = UGA_DuckDash::StaticClass();
		Verdant->SpecialAbility = UGA_DuckSanctuaryTotem::StaticClass();
		Verdant->StartingWeapon = GroveHalberd;
		Classes.Add(Verdant);
	}

	// Deterministic contract sort order: 0=Aegis, 1=Strider, 2=PyreSeer, 3=UmbraBlade, 4=VerdantWarden
	auto GetClassSortRank = [](const UDuckCharacterClassData& C) -> int32
	{
		const FName Id = C.ClassId;
		if (Id == FName(TEXT("Aegis")))         return 0;
		if (Id == FName(TEXT("Strider")))       return 1;
		if (Id == FName(TEXT("PyreSeer")))      return 2;
		if (Id == FName(TEXT("UmbraBlade")))    return 3;
		if (Id == FName(TEXT("VerdantWarden"))) return 4;
		return 100;
	};
	Classes.Sort([&](const UDuckCharacterClassData& A, const UDuckCharacterClassData& B)
	{
		const int32 RankA = GetClassSortRank(A);
		const int32 RankB = GetClassSortRank(B);
		if (RankA != RankB) return RankA < RankB;
		return A.GetFName().LexicalLess(B.GetFName());
	});

	// --- 4. ENEMY ARCHETYPES (merge missing by EnemyId so DataAssets take precedence!) ---
	if (!HasEnemyId(TEXT("RiftSwarmer")))
	{
		UDuckEnemyData* Swarmer = NewObject<UDuckEnemyData>(this, TEXT("Enemy_RiftSwarmer"));
		Swarmer->EnemyId = TEXT("RiftSwarmer");
		Swarmer->DisplayName = FText::FromString(TEXT("Rift Stalker"));
		Swarmer->BehaviorType = EDuckEnemyBehavior::Swarmer;
		Swarmer->MinThreatLevel = 1.0f;
		Swarmer->DirectorCreditCost = 10.f;
		Swarmer->SpawnWeight = 1.20f;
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
	}

	if (!HasEnemyId(TEXT("PrismSpitter")))
	{
		UDuckEnemyData* Spitter = NewObject<UDuckEnemyData>(this, TEXT("Enemy_PrismSpitter"));
		Spitter->EnemyId = TEXT("PrismSpitter");
		Spitter->DisplayName = FText::FromString(TEXT("Jade Seraph"));
		Spitter->BehaviorType = EDuckEnemyBehavior::Spitter;
		Spitter->MinThreatLevel = 1.0f;
		Spitter->DirectorCreditCost = 14.f;
		Spitter->SpawnWeight = 1.05f;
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
	}

	if (!HasEnemyId(TEXT("ObsidianCharger")))
	{
		UDuckEnemyData* Charger = NewObject<UDuckEnemyData>(this, TEXT("Enemy_ObsidianCharger"));
		Charger->EnemyId = TEXT("ObsidianCharger");
		Charger->DisplayName = FText::FromString(TEXT("Obsidian Behemoth"));
		Charger->BehaviorType = EDuckEnemyBehavior::Charger;
		Charger->MinThreatLevel = 1.45f;
		Charger->DirectorCreditCost = 24.f;
		Charger->SpawnWeight = 0.80f;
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
	}

	if (!HasEnemyId(TEXT("HexWeaver")))
	{
		UDuckEnemyData* Weaver = NewObject<UDuckEnemyData>(this, TEXT("Enemy_HexWeaver"));
		Weaver->EnemyId = TEXT("HexWeaver");
		Weaver->DisplayName = FText::FromString(TEXT("Void Oracle"));
		Weaver->BehaviorType = EDuckEnemyBehavior::Weaver;
		Weaver->MinThreatLevel = 1.85f;
		Weaver->DirectorCreditCost = 28.f;
		Weaver->SpawnWeight = 0.72f;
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

	// --- 3 NEW DARK-MYTHIC ENEMIES ---
	if (!HasEnemyId(TEXT("AshenWraith")))
	{
		UDuckEnemyData* Wraith = NewObject<UDuckEnemyData>(this, TEXT("Enemy_AshenWraith"));
		Wraith->EnemyId = TEXT("AshenWraith");
		Wraith->DisplayName = FText::FromString(TEXT("Ashen Wraith"));
		Wraith->BehaviorType = EDuckEnemyBehavior::LanternWraith;
		Wraith->MinThreatLevel = 1.10f;
		Wraith->DirectorCreditCost = 18.f;
		Wraith->SpawnWeight = 0.95f;
		Wraith->BaseHealth = 105.f;
		Wraith->BaseAttackPower = 16.f;
		Wraith->BaseArmor = 6.f;
		Wraith->MoveSpeed = 460.f;
		Wraith->AttackRange = 1250.f;
		Wraith->AttackCooldown = 2.15f;
		Wraith->GoldReward = 20;
		Wraith->ShardDropChance = 0.20f;
		Wraith->RelicDropChance = 0.11f;
		Wraith->PrimaryColor = FLinearColor(0.24f, 0.18f, 0.16f, 1.f);
		Wraith->AccentColor = FLinearColor(1.0f, 0.72f, 0.18f, 1.f);
		Wraith->Scale = 1.04f;
		Enemies.Add(Wraith);
	}

	if (!HasEnemyId(TEXT("StoneSentinel")))
	{
		UDuckEnemyData* Sentinel = NewObject<UDuckEnemyData>(this, TEXT("Enemy_StoneSentinel"));
		Sentinel->EnemyId = TEXT("StoneSentinel");
		Sentinel->DisplayName = FText::FromString(TEXT("Stone Sentinel"));
		Sentinel->BehaviorType = EDuckEnemyBehavior::TerracottaSentinel;
		Sentinel->MinThreatLevel = 1.40f;
		Sentinel->DirectorCreditCost = 26.f;
		Sentinel->SpawnWeight = 0.78f;
		Sentinel->BaseHealth = 265.f;
		Sentinel->BaseAttackPower = 24.f;
		Sentinel->BaseArmor = 24.f;
		Sentinel->MoveSpeed = 390.f;
		Sentinel->AttackRange = 360.f;
		Sentinel->AttackCooldown = 2.45f;
		Sentinel->GoldReward = 30;
		Sentinel->ShardDropChance = 0.30f;
		Sentinel->RelicDropChance = 0.16f;
		Sentinel->PrimaryColor = FLinearColor(0.32f, 0.30f, 0.28f, 1.f);
		Sentinel->AccentColor = FLinearColor(0.18f, 0.96f, 0.58f, 1.f);
		Sentinel->Scale = 1.22f;
		Enemies.Add(Sentinel);
	}

	if (!HasEnemyId(TEXT("StormTengu")))
	{
		UDuckEnemyData* Tengu = NewObject<UDuckEnemyData>(this, TEXT("Enemy_StormTengu"));
		Tengu->EnemyId = TEXT("StormTengu");
		Tengu->DisplayName = FText::FromString(TEXT("Storm Tengu"));
		Tengu->BehaviorType = EDuckEnemyBehavior::StormTengu;
		Tengu->MinThreatLevel = 1.20f;
		Tengu->DirectorCreditCost = 20.f;
		Tengu->SpawnWeight = 0.92f;
		Tengu->BaseHealth = 120.f;
		Tengu->BaseAttackPower = 20.f;
		Tengu->BaseArmor = 8.f;
		Tengu->MoveSpeed = 610.f;
		Tengu->AttackRange = 760.f;
		Tengu->AttackCooldown = 3.0f;
		Tengu->GoldReward = 24;
		Tengu->ShardDropChance = 0.24f;
		Tengu->RelicDropChance = 0.13f;
		Tengu->PrimaryColor = FLinearColor(0.16f, 0.22f, 0.36f, 1.f);
		Tengu->AccentColor = FLinearColor(0.25f, 0.88f, 1.0f, 1.f);
		Tengu->Scale = 1.02f;
		Enemies.Add(Tengu);
	}

	if (!HasEnemyId(TEXT("EmberJackal")))
	{
		UDuckEnemyData* Jackal = NewObject<UDuckEnemyData>(this, TEXT("Enemy_EmberJackal"));
		Jackal->EnemyId = TEXT("EmberJackal");
		Jackal->DisplayName = FText::FromString(TEXT("Ember Jackal"));
		Jackal->BehaviorType = EDuckEnemyBehavior::EmberJackal;
		Jackal->MinThreatLevel = 1.f;
		Jackal->DirectorCreditCost = 13.f;
		Jackal->SpawnWeight = 1.16f;
		Jackal->BaseHealth = 82.f;
		Jackal->BaseAttackPower = 14.f;
		Jackal->MoveSpeed = 558.f;
		Jackal->AttackRange = 640.f;
		Jackal->AttackCooldown = 2.4f;
		Jackal->GoldReward = 15;
		Jackal->PrimaryColor = FLinearColor(.17f, .052f, .023f);
		Jackal->AccentColor = FLinearColor(1.f, .28f, .042f);
		Enemies.Add(Jackal);
	}

	if (!HasEnemyId(TEXT("MoonMoth")))
	{
		UDuckEnemyData* Moth = NewObject<UDuckEnemyData>(this, TEXT("Enemy_MoonMoth"));
		Moth->EnemyId = TEXT("MoonMoth");
		Moth->DisplayName = FText::FromString(TEXT("Moonsilk Moth"));
		Moth->BehaviorType = EDuckEnemyBehavior::MoonMoth;
		Moth->MinThreatLevel = 1.15f;
		Moth->DirectorCreditCost = 19.f;
		Moth->SpawnWeight = .97f;
		Moth->BaseHealth = 96.f;
		Moth->BaseAttackPower = 17.f;
		Moth->MoveSpeed = 365.f;
		Moth->AttackRange = 1420.f;
		Moth->AttackCooldown = 3.85f;
		Moth->GoldReward = 21;
		Moth->RelicDropChance = .12f;
		Moth->ShardDropChance = .22f;
		Moth->PrimaryColor = FLinearColor(.085f, .072f, .24f);
		Moth->AccentColor = FLinearColor(.45f, .81f, 1.f);
		Enemies.Add(Moth);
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
