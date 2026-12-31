#include "Core/DuckContentRegistry.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckBalance.h"
#include "Character/DuckCharacterClassData.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Enemies/DuckEnemyData.h"
#include "Stage/DuckStageThemeData.h"
#include "GAS/DuckAbilities.h"
#include "GAS/DuckGameplayTags.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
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
		if (!GIsEditor && !IsRunningDedicatedServer()) PreloadCombatAssets();
	}
}

void UDuckContentRegistry::PreloadCombatAssets()
{
	FARFilter Filter;
	Filter.bRecursivePaths = true;
	for (const TCHAR* Folder : {TEXT("Meshes"), TEXT("Materials"), TEXT("VFX"), TEXT("Audio"), TEXT("Textures/Icons"), TEXT("Textures/UI")})
	{
		Filter.PackagePaths.Add(FName(FString(TEXT("/Game/Duck/")) + Folder));
	}
	TArray<FAssetData> Found;
	IAssetRegistry& AssetRegistry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
#if WITH_EDITOR
	AssetRegistry.ScanPathsSynchronous({TEXT("/Game/Duck")});
#endif
	AssetRegistry.GetAssets(Filter, Found);

	TArray<FSoftObjectPath> Paths;
	for (const FAssetData& Asset : Found) Paths.Add(Asset.GetSoftObjectPath());
	if (!Paths.IsEmpty()) CombatAssets = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate());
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

	// --- 1. EQUIPMENT (merge missing by ItemId so DataAssets keep precedence!) ---
	UDuckItemData* StarCarbine = FindItemById(TEXT("StarforgedCarbine"));
	if (!StarCarbine)
	{
		StarCarbine = NewObject<UDuckItemData>(this, TEXT("Item_StarforgedCarbine"));
		StarCarbine->ItemId = TEXT("StarforgedCarbine");
		StarCarbine->DisplayName = FText::FromString(TEXT("Starforged Carbine"));
		StarCarbine->Description = FText::FromString(TEXT("Rapid arcane rifle. Grants Attack Power and Attack Speed. Upgrades increase Attack Power."));
		StarCarbine->Category = EDuckItemCategory::Weapon;
		StarCarbine->Rarity = EDuckRarity::Common;
		StarCarbine->EquipStatBonus.AttackPower = 8.f;
		StarCarbine->EquipStatBonus.AttackSpeed = 0.12f;
		StarCarbine->PerUpgradeLevelBonus.AttackPower = 7.f;
		Items.Add(StarCarbine);
	}

	UDuckItemData* ThunderSword = FindItemById(TEXT("ThundercladBlade"));
	if (!ThunderSword)
	{
		ThunderSword = NewObject<UDuckItemData>(this, TEXT("Item_ThundercladBlade"));
		ThunderSword->ItemId = TEXT("ThundercladBlade");
		ThunderSword->DisplayName = FText::FromString(TEXT("Thunderclad Greatsword"));
		ThunderSword->Description = FText::FromString(TEXT("Heavy rift-forged blade. Upgrades increase Attack Power."));
		ThunderSword->Category = EDuckItemCategory::Weapon;
		ThunderSword->Rarity = EDuckRarity::Rare;
		ThunderSword->EquipStatBonus.AttackPower = 14.f;
		ThunderSword->PerUpgradeLevelBonus.AttackPower = 9.f;
		Items.Add(ThunderSword);
	}

	UDuckItemData* Voidfang = FindItemById(TEXT("VoidfangEdge"));
	if (!Voidfang)
	{
		Voidfang = NewObject<UDuckItemData>(this, TEXT("Item_VoidfangEdge"));
		Voidfang->ItemId = TEXT("VoidfangEdge");
		Voidfang->DisplayName = FText::FromString(TEXT("Voidfang Edge"));
		Voidfang->Description = FText::FromString(TEXT("Void blade. Grants Attack Power and crit chance. Upgrades increase both."));
		Voidfang->Category = EDuckItemCategory::Weapon;
		Voidfang->Rarity = EDuckRarity::Rare;
		Voidfang->EquipStatBonus.AttackPower = 12.f;
		Voidfang->EquipStatBonus.CritChance = 0.08f;
		Voidfang->PerUpgradeLevelBonus.AttackPower = 8.f;
		Voidfang->PerUpgradeLevelBonus.CritChance = 0.02f;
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
		SolarStaff->Rarity = EDuckRarity::Rare;
		SolarStaff->EquipStatBonus.AttackPower = 11.f;
		SolarStaff->EquipStatBonus.PrimaryBlast = 0.1f;
		SolarStaff->PerUpgradeLevelBonus.AttackPower = 8.f;
		SolarStaff->PerUpgradeLevelBonus.PrimaryBlast = 0.08f;
		Items.Add(SolarStaff);
	}

	UDuckItemData* GroveHalberd = FindItemById(TEXT("Weapon_GroveHalberd"));
	if (!GroveHalberd)
	{
		GroveHalberd = NewObject<UDuckItemData>(this, TEXT("Item_GroveHalberd"));
		GroveHalberd->ItemId = TEXT("Weapon_GroveHalberd");
		GroveHalberd->DisplayName = FText::FromString(TEXT("Grovekeeper Halberd"));
		GroveHalberd->Description = FText::FromString(TEXT("Sacred polearm. Grants Attack Power and stronger healing, received and given. Upgrades increase both."));
		GroveHalberd->Category = EDuckItemCategory::Weapon;
		GroveHalberd->Rarity = EDuckRarity::Rare;
		GroveHalberd->EquipStatBonus.AttackPower = 10.f;
		GroveHalberd->EquipStatBonus.HealingBonus = 0.05f;
		GroveHalberd->PerUpgradeLevelBonus.AttackPower = 7.f;
		GroveHalberd->PerUpgradeLevelBonus.HealingBonus = 0.02f;
		Items.Add(GroveHalberd);
	}

	if (!FindItemById(TEXT("AegisPlate")))
	{
		UDuckItemData* AegisPlate = NewObject<UDuckItemData>(this, TEXT("Item_AegisPlate"));
		AegisPlate->ItemId = TEXT("AegisPlate");
		AegisPlate->DisplayName = FText::FromString(TEXT("Aegis Riftplate"));
		AegisPlate->Description = FText::FromString(TEXT("Guardian plate (+50 HP, +30 Barrier)."));
		AegisPlate->Category = EDuckItemCategory::Defense;
		AegisPlate->Rarity = EDuckRarity::Rare;
		AegisPlate->EquipStatBonus.MaxHealth = 50.f;
		AegisPlate->EquipStatBonus.MaxShield = 30.f;
		Items.Add(AegisPlate);
	}

	if (!FindItemById(TEXT("ElixirMending")))
	{
		UDuckItemData* Elixir = NewObject<UDuckItemData>(this, TEXT("Item_ElixirMending"));
		Elixir->ItemId = TEXT("ElixirMending");
		Elixir->DisplayName = FText::FromString(TEXT("Elixir of Mending"));
		Elixir->Description = FText::FromString(TEXT("Heal yourself and allies within 10 m for 110 HP. Excess healing becomes Barrier."));
		Elixir->Category = EDuckItemCategory::Consumable;
		Elixir->Rarity = EDuckRarity::Common;
		Elixir->ActiveEffectRadius = 1000.f;
		Elixir->ActiveCooldown = 30.f;
		Elixir->ConsumableHealAmount = 110.f;
		Items.Add(Elixir);
	}

	if (!FindItemById(TEXT("BerserkTonic")))
	{
		UDuckItemData* Tonic = NewObject<UDuckItemData>(this, TEXT("Item_BerserkTonic"));
		Tonic->ItemId = TEXT("BerserkTonic");
		Tonic->DisplayName = FText::FromString(TEXT("Berserk Tonic"));
		Tonic->Description = FText::FromString(TEXT("+100% Attack Speed for 10s."));
		Tonic->Category = EDuckItemCategory::Consumable;
		Tonic->Rarity = EDuckRarity::Rare;
		Tonic->ActiveCooldown = 32.f;
		Tonic->ConsumableTempBuff.AttackSpeed = 1.f;
		Tonic->ConsumableBuffDuration = 10.f;
		Items.Add(Tonic);
	}

	// --- ACTIVE EQUIPMENT ([Q]) ---
	if (!FindItemById(TEXT("StormcallerBell")))
	{
		UDuckItemData* Bell = NewObject<UDuckItemData>(this, TEXT("Item_StormcallerBell"));
		Bell->ItemId = TEXT("StormcallerBell");
		Bell->DisplayName = FText::FromString(TEXT("Stormcaller Bell"));
		Bell->Description = FText::FromString(TEXT("Split 800% Attack Power across up to five targets within 14 m and stagger foes. A lone target takes it all."));
		Bell->Category = EDuckItemCategory::Consumable;
		Bell->Rarity = EDuckRarity::Rare;
		Bell->AccentColor = FLinearColor(0.28f, 0.90f, 1.0f, 1.f);
		Bell->ActiveEffect = EDuckActiveItemEffect::StormcallerBolts;
		Bell->ActiveEffectRadius = 1400.f;
		Bell->ActiveEffectMagnitude = 8.f;
		Bell->ActiveCooldown = 25.f;
		Items.Add(Bell);
	}

	if (!FindItemById(TEXT("JadeMirror")))
	{
		UDuckItemData* Mirror = NewObject<UDuckItemData>(this, TEXT("Item_JadeMirror"));
		Mirror->ItemId = TEXT("JadeMirror");
		Mirror->DisplayName = FText::FromString(TEXT("Jade Aegis Mirror"));
		Mirror->Description = FText::FromString(TEXT("Become invulnerable for 3s. Shatter nearby shots to power a shockwave from 150% up to 650% Attack Power."));
		Mirror->Category = EDuckItemCategory::Consumable;
		Mirror->Rarity = EDuckRarity::Epic;
		Mirror->AccentColor = FLinearColor(0.18f, 0.96f, 0.62f, 1.f);
		Mirror->ActiveEffect = EDuckActiveItemEffect::JadeAegisMirror;
		Mirror->ActiveEffectRadius = 900.f;
		Mirror->ActiveEffectMagnitude = 1.5f;
		Mirror->ActiveCooldown = 28.f;
		Items.Add(Mirror);
	}

	if (!FindItemById(TEXT("GalewingTalisman")))
	{
		UDuckItemData* Gale = NewObject<UDuckItemData>(this, TEXT("Item_GalewingTalisman"));
		Gale->ItemId = TEXT("GalewingTalisman");
		Gale->DisplayName = FText::FromString(TEXT("Galewing Talisman"));
		Gale->Description = FText::FromString(TEXT("Refill Dash and vault forward. Launch foes in a 12 m lane for 300% Attack Power."));
		Gale->Category = EDuckItemCategory::Consumable;
		Gale->Rarity = EDuckRarity::Rare;
		Gale->AccentColor = FLinearColor(0.40f, 1.0f, 0.85f, 1.f);
		Gale->ActiveEffect = EDuckActiveItemEffect::GalewingSurge;
		Gale->ActiveEffectRadius = 1200.f;
		Gale->ActiveEffectMagnitude = 3.f;
		Gale->ActiveCooldown = 18.f;
		Items.Add(Gale);
	}

	if (!FindItemById(TEXT("CinderCenser")))
	{
		UDuckItemData* Censer = NewObject<UDuckItemData>(this, TEXT("Item_CinderCenser"));
		Censer->ItemId = TEXT("CinderCenser");
		Censer->DisplayName = FText::FromString(TEXT("Cinder Censer"));
		Censer->Description = FText::FromString(TEXT("Plant a vortex that pulls foes in for six pulses of 80% Attack Power. The last pulse hits three times harder."));
		Censer->Category = EDuckItemCategory::Consumable;
		Censer->Rarity = EDuckRarity::Epic;
		Censer->AccentColor = FLinearColor(1.0f, 0.42f, 0.08f, 1.f);
		Censer->ActiveEffect = EDuckActiveItemEffect::CinderFirestorm;
		Censer->ActiveEffectRadius = 600.f;
		Censer->ActiveEffectMagnitude = 0.8f;
		Censer->ActiveCooldown = 26.f;
		Items.Add(Censer);
	}

	// --- 2. STACKABLE ROGUELIKE RELICS (merge missing by RelicId) ---
	if (!HasRelicId(TEXT("VoltCoil")) && !HasRelicId(TEXT("ChainFeather")))
	{
		UDuckRelicData* VoltCoil = NewObject<UDuckRelicData>(this, TEXT("Relic_VoltCoil"));
		VoltCoil->RelicId = TEXT("VoltCoil");
		VoltCoil->DisplayName = FText::FromString(TEXT("Volt Coil"));
		VoltCoil->Description = FText::FromString(TEXT("Every 4s, the next enemy you hit releases an orb that shocks it, a random nearby enemy and all between."));
		VoltCoil->ShortGlyph = TEXT("VC");
		VoltCoil->Rarity = EDuckRarity::Rare;
		VoltCoil->AccentColor = FLinearColor(0.20f, 0.85f, 1.0f, 1.f);
		FDuckRelicProcDefinition VoltProc;
		VoltProc.TriggerEventTag = DuckTags::Event_Combat_OnHit;
		VoltProc.ProcType = EDuckRelicProcType::ChainLightning;
		VoltProc.BaseProcChance = 1.f;
		VoltProc.ChancePerExtraStack = 0.f;
		VoltProc.BaseMagnitude = 0.90f;
		VoltProc.MagnitudePerExtraStack = 0.20f;
		VoltProc.InternalCooldown = 4.f;
		VoltProc.CooldownCutPerExtraStack = 0.2f;
		VoltProc.VfxColor = FLinearColor(0.25f, 0.92f, 1.0f, 1.f);
		VoltCoil->Procs.Add(VoltProc);
		Relics.Add(VoltCoil);
	}

	if (!HasRelicId(TEXT("EmberCore")) && !HasRelicId(TEXT("NovaEgg")))
	{
		UDuckRelicData* EmberCore = NewObject<UDuckRelicData>(this, TEXT("Relic_EmberCore"));
		EmberCore->RelicId = TEXT("EmberCore");
		EmberCore->DisplayName = FText::FromString(TEXT("Ember Core"));
		EmberCore->Description = FText::FromString(TEXT("Kills have a 22% chance to pull nearby non-boss enemies inward for 100% [+100% per stack] Attack Power. A fire orb stays for 2s and burns for 80% [+80% per stack] per second."));
		EmberCore->ShortGlyph = TEXT("EC");
		EmberCore->Rarity = EDuckRarity::Rare;
		EmberCore->AccentColor = FLinearColor(1.0f, 0.42f, 0.12f, 1.f);
		FDuckRelicProcDefinition EmberProc;
		EmberProc.TriggerEventTag = DuckTags::Event_Combat_OnKill;
		EmberProc.ProcType = EDuckRelicProcType::ExplosiveNova;
		EmberProc.BaseProcChance = 0.22f;
		EmberProc.ChancePerExtraStack = 0.f;
		EmberProc.BaseMagnitude = 1.f;
		EmberProc.MagnitudePerExtraStack = 1.f;
		EmberProc.Radius = 800.f;
		EmberProc.InternalCooldown = 0.f;
		EmberProc.Duration = 2.f;
		EmberProc.VfxColor = FLinearColor(1.0f, 0.40f, 0.10f, 1.f);
		EmberCore->Procs.Add(EmberProc);
		Relics.Add(EmberCore);
	}

	if (!HasRelicId(TEXT("CrimsonFang")) && !HasRelicId(TEXT("VampiricFang")))
	{
		UDuckRelicData* CrimsonFang = NewObject<UDuckRelicData>(this, TEXT("Relic_CrimsonFang"));
		CrimsonFang->RelicId = TEXT("CrimsonFang");
		CrimsonFang->DisplayName = FText::FromString(TEXT("Crimson Fang"));
		CrimsonFang->Description = FText::FromString(TEXT("Crits deal 35% [+35% per stack] more damage."));
		CrimsonFang->ShortGlyph = TEXT("CF");
		CrimsonFang->Rarity = EDuckRarity::Epic;
		CrimsonFang->AccentColor = FLinearColor(0.95f, 0.16f, 0.30f, 1.f);
		CrimsonFang->Synergy.BaseCritDamage = 0.35f;
		Relics.Add(CrimsonFang);
	}

	if (!HasRelicId(TEXT("PhantomFeather")))
	{
		UDuckRelicData* Feather = NewObject<UDuckRelicData>(this, TEXT("Relic_PhantomFeather"));
		Feather->RelicId = TEXT("PhantomFeather");
		Feather->DisplayName = FText::FromString(TEXT("Phantom Feather"));
		Feather->Description = FText::FromString(TEXT("Gain 1 [+1 per stack] extra jump in midair. All your jumps go 20% [+20% per stack] higher."));
		Feather->ShortGlyph = TEXT("PF");
		Feather->Rarity = EDuckRarity::Rare;
		Feather->AccentColor = FLinearColor(0.35f, 1.0f, 0.72f, 1.f);
		Feather->PassiveStatBonus.BonusJumps = 1.f;
		Feather->Synergy.JumpHeight = Feather->Synergy.JumpHeightPerExtraStack = 0.2f;
		Relics.Add(Feather);
	}

	if (!HasRelicId(TEXT("AetherPrism")))
	{
		UDuckRelicData* AetherPrism = NewObject<UDuckRelicData>(this, TEXT("Relic_AetherPrism"));
		AetherPrism->RelicId = TEXT("AetherPrism");
		AetherPrism->DisplayName = FText::FromString(TEXT("Aether Prism"));
		AetherPrism->Description = FText::FromString(TEXT("Gain 8% Cooldown Reduction [+4% on the second stack, then smaller gains toward 24%]."));
		AetherPrism->ShortGlyph = TEXT("AP");
		AetherPrism->Rarity = EDuckRarity::Legendary;
		AetherPrism->AccentColor = FLinearColor(0.78f, 0.32f, 1.0f, 1.f);
		AetherPrism->StackingMode = EDuckRelicStackingMode::Hyperbolic;
		AetherPrism->PassiveStatBonus.CooldownReduction = 0.08f;
		Relics.Add(AetherPrism);
	}

	if (!HasRelicId(TEXT("GlacialHeart")) && !HasRelicId(TEXT("FrostQuill")))
	{
		UDuckRelicData* GlacialHeart = NewObject<UDuckRelicData>(this, TEXT("Relic_GlacialHeart"));
		GlacialHeart->RelicId = TEXT("GlacialHeart");
		GlacialHeart->DisplayName = FText::FromString(TEXT("Glacial Heart"));
		GlacialHeart->Description = FText::FromString(TEXT("Every 3.5s a hit leaves a frost field that slows and deals 60% [+60% per stack] Attack Power per second."));
		GlacialHeart->ShortGlyph = TEXT("GH");
		GlacialHeart->Rarity = EDuckRarity::Rare;
		GlacialHeart->AccentColor = FLinearColor(0.45f, 0.90f, 1.0f, 1.f);
		FDuckRelicProcDefinition FrostProc;
		FrostProc.TriggerEventTag = DuckTags::Event_Combat_OnHit;
		FrostProc.ProcType = EDuckRelicProcType::FrostZone;
		FrostProc.BaseProcChance = 1.f;
		FrostProc.ChancePerExtraStack = 0.f;
		FrostProc.BaseMagnitude = 0.6f;
		FrostProc.MagnitudePerExtraStack = 0.6f;
		FrostProc.Radius = 250.f;
		FrostProc.Duration = 3.5f;
		FrostProc.InternalCooldown = 3.5f;
		FrostProc.VfxColor = FLinearColor(0.45f, 0.92f, 1.0f, 1.f);
		GlacialHeart->Procs.Add(FrostProc);
		Relics.Add(GlacialHeart);
	}

	if (!HasRelicId(TEXT("BastionSigil")))
	{
		UDuckRelicData* Bastion = NewObject<UDuckRelicData>(this, TEXT("Relic_BastionSigil"));
		Bastion->RelicId = TEXT("BastionSigil");
		Bastion->DisplayName = FText::FromString(TEXT("Bastion Sigil"));
		Bastion->Description = FText::FromString(TEXT("Gain 20 [+20 per stack] Max HP."));
		Bastion->ShortGlyph = TEXT("BS");
		Bastion->Rarity = EDuckRarity::Common;
		Bastion->AccentColor = FLinearColor(0.28f, 0.65f, 1.0f, 1.f);
		Bastion->PassiveStatBonus.MaxHealth = 20.f;
		Relics.Add(Bastion);
	}

	if (!HasRelicId(TEXT("GoldenIdol")))
	{
		UDuckRelicData* Idol = NewObject<UDuckRelicData>(this, TEXT("Relic_GoldenIdol"));
		Idol->RelicId = TEXT("GoldenIdol");
		Idol->DisplayName = FText::FromString(TEXT("Gilded Duck Idol"));
		Idol->Description = FText::FromString(TEXT("Earn 10% [+10% per stack] more gold."));
		Idol->ShortGlyph = TEXT("GI");
		Idol->Rarity = EDuckRarity::Common;
		Idol->AccentColor = FLinearColor(1.0f, 0.84f, 0.16f, 1.f);
		Idol->PassiveStatBonus.GoldMultiplier = 0.1f;
		Relics.Add(Idol);
	}

	// --- 6 NEW DARK-MYTHIC RELICS ---
	if (!HasRelicId(TEXT("WindrunnerBell")))
	{
		UDuckRelicData* WindBell = NewObject<UDuckRelicData>(this, TEXT("Relic_WindrunnerBell"));
		WindBell->RelicId = TEXT("WindrunnerBell");
		WindBell->DisplayName = FText::FromString(TEXT("Windrunner Bell"));
		WindBell->Description = FText::FromString(TEXT("Gain 15% [+15% per stack] of your base Move Speed."));
		WindBell->ShortGlyph = TEXT("WB");
		WindBell->Rarity = EDuckRarity::Common;
		WindBell->AccentColor = FLinearColor(0.42f, 0.96f, 0.84f, 1.f);
		WindBell->Synergy.BaseMoveSpeed = 0.15f;
		Relics.Add(WindBell);
	}

	if (!HasRelicId(TEXT("ExecutionerSeal")))
	{
		UDuckRelicData* ExecSeal = NewObject<UDuckRelicData>(this, TEXT("Relic_ExecutionerSeal"));
		ExecSeal->RelicId = TEXT("ExecutionerSeal");
		ExecSeal->DisplayName = FText::FromString(TEXT("Executioner's Seal"));
		ExecSeal->Description = FText::FromString(TEXT("Deal more damage the lower a target's HP, up to 30% [+15% per stack] at 35% [+1 per stack] HP."));
		ExecSeal->ShortGlyph = TEXT("ES");
		ExecSeal->Rarity = EDuckRarity::Rare;
		ExecSeal->AccentColor = FLinearColor(0.95f, 0.22f, 0.20f, 1.f);
		Relics.Add(ExecSeal);
	}

	if (!HasRelicId(TEXT("SunfireLantern")))
	{
		UDuckRelicData* Lantern = NewObject<UDuckRelicData>(this, TEXT("Relic_SunfireLantern"));
		Lantern->RelicId = TEXT("SunfireLantern");
		Lantern->DisplayName = FText::FromString(TEXT("Sunfire Lantern"));
		Lantern->Description = FText::FromString(TEXT("Every hit makes the enemy take 1% [+1% per stack] more damage for 4s."));
		Lantern->ShortGlyph = TEXT("SL");
		Lantern->Rarity = EDuckRarity::Epic;
		Lantern->AccentColor = FLinearColor(1.0f, 0.56f, 0.14f, 1.f);
		FDuckRelicProcDefinition SunProc;
		SunProc.TriggerEventTag = DuckTags::Event_Combat_OnHit;
		SunProc.ProcType = EDuckRelicProcType::ExplosiveNova;
		SunProc.BaseProcChance = 1.f;
		SunProc.ChancePerExtraStack = 0.f;
		SunProc.InternalCooldown = 0.f;
		SunProc.VfxColor = FLinearColor(1.0f, 0.56f, 0.14f, 1.f);
		Lantern->Procs.Add(SunProc);
		Relics.Add(Lantern);
	}

	if (!HasRelicId(TEXT("LotusWard")))
	{
		UDuckRelicData* Lotus = NewObject<UDuckRelicData>(this, TEXT("Relic_LotusWard"));
		Lotus->RelicId = TEXT("LotusWard");
		Lotus->DisplayName = FText::FromString(TEXT("Lotus Ward"));
		Lotus->Description = FText::FromString(TEXT("When hit, repel nearby non-boss enemies and grant 44 [+24.2 per stack] Barrier to yourself and allies within 6.2 m. Recharges in 6s."));
		Lotus->ShortGlyph = TEXT("LW");
		Lotus->Rarity = EDuckRarity::Rare;
		Lotus->AccentColor = FLinearColor(0.22f, 0.92f, 0.62f, 1.f);
		FDuckRelicProcDefinition WardProc;
		WardProc.TriggerEventTag = DuckTags::Event_Combat_OnDamaged;
		WardProc.ProcType = EDuckRelicProcType::GrantBarrier;
		WardProc.BaseProcChance = 1.0f;
		WardProc.BaseMagnitude = 44.f;
		WardProc.MagnitudePerExtraStack = 24.2f;
		WardProc.InternalCooldown = 6.0f;
		WardProc.VfxColor = FLinearColor(0.22f, 0.92f, 0.62f, 1.f);
		WardProc.Radius = 620.f;
		Lotus->Procs.Add(WardProc);
		Relics.Add(Lotus);
	}

	if (!HasRelicId(TEXT("TempestQuiver")))
	{
		UDuckRelicData* Quiver = NewObject<UDuckRelicData>(this, TEXT("Relic_TempestQuiver"));
		Quiver->RelicId = TEXT("TempestQuiver");
		Quiver->DisplayName = FText::FromString(TEXT("Tempest Quiver"));
		Quiver->Description = FText::FromString(TEXT("Crits have a 55% [+15% per stack] chance to fire 2 [+1 per stack, up to 5] homing bolts for 95% [+40% per stack] Attack Power each. Recharges in 0.65s."));
		Quiver->ShortGlyph = TEXT("TQ");
		Quiver->Rarity = EDuckRarity::Epic;
		Quiver->AccentColor = FLinearColor(0.32f, 0.86f, 1.0f, 1.f);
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
		Chalice->Description = FText::FromString(TEXT("Orbiting prisms launch when you use an ability."));
		Chalice->ShortGlyph = TEXT("SC");
		Chalice->Rarity = EDuckRarity::Legendary;
		Chalice->AccentColor = FLinearColor(0.28f, 1.0f, 0.54f, 1.f);
		Chalice->Synergy.OrbitalCount = 2;
		Chalice->Synergy.OrbitalCountPerExtraStack = 1.f;
		Chalice->Synergy.OrbitalDamage = 0.85f;
		Chalice->Synergy.DamagePerExtraStack = 0.85f;
		Relics.Add(Chalice);
	}

	auto AddStatRelic = [&](FName Id, const TCHAR* Name, const TCHAR* Glyph, const TCHAR* Description,
		FLinearColor Color, float FDuckStatBonus::* Stat, float Amount, EDuckRarity Rarity = EDuckRarity::Common)
	{
		if (HasRelicId(Id)) return;
		auto* Relic = NewObject<UDuckRelicData>(this, FName(*(TEXT("Relic_") + Id.ToString())));
		Relic->RelicId = Id;
		Relic->DisplayName = FText::FromString(Name);
		Relic->ShortGlyph = Glyph;
		Relic->Description = FText::FromString(Description);
		Relic->Rarity = Rarity;
		Relic->AccentColor = Color;
		Relic->PassiveStatBonus.*Stat = Amount;
		Relics.Add(Relic);
	};
	AddStatRelic(TEXT("IronKnuckle"), TEXT("Iron Knuckle"), TEXT("IK"), TEXT("Your attacks and abilities deal 15% [+15% per stack] more damage."),
		FLinearColor(1.f, 0.12f, 0.04f), &FDuckStatBonus::DamageBonus, 0.15f, EDuckRarity::Rare);
	AddStatRelic(TEXT("SwiftSpool"), TEXT("Swift Spool"), TEXT("SS"), TEXT("Gain 10% [+10% per stack] Attack Speed."),
		FLinearColor(0.09f, 0.58f, 1.f), &FDuckStatBonus::AttackSpeed, 0.1f);
	AddStatRelic(TEXT("HawksEye"), TEXT("Hawk's Eye"), TEXT("HE"), TEXT("Gain 10% [+10% per stack] Crit Chance."),
		FLinearColor(0.36f, 1.f, 0.18f), &FDuckStatBonus::CritChance, 0.1f);

	if (!HasRelicId(TEXT("EchoArmory")))
	{
		auto* Relic = NewObject<UDuckRelicData>(this, TEXT("Relic_EchoArmory"));
		Relic->RelicId = TEXT("EchoArmory");
		Relic->DisplayName = FText::FromString(TEXT("Echoing Armory"));
		Relic->Description = FText::FromString(TEXT("Attacks also fire a shot that depends on your weapon."));
		Relic->ShortGlyph = TEXT("EA");
		Relic->Rarity = EDuckRarity::Legendary;
		Relic->AccentColor = FLinearColor(0.30f, 0.95f, 0.85f);
		Relics.Add(Relic);
	}

	// Relics without a stat or proc. Relics.ini sets their numbers.
	auto AddShotRelic = [&](FName Id, const TCHAR* Name, const TCHAR* Glyph, EDuckRarity Rarity,
		const TCHAR* Description, FLinearColor Color) -> FDuckSynergyContrib*
	{
		if (HasRelicId(Id)) return nullptr;
		auto* Relic = NewObject<UDuckRelicData>(this, FName(*(TEXT("Relic_") + Id.ToString())));
		Relic->RelicId = Id;
		Relic->DisplayName = FText::FromString(Name);
		Relic->ShortGlyph = Glyph;
		Relic->Description = FText::FromString(Description);
		Relic->Rarity = Rarity;
		Relic->AccentColor = Color;
		Relics.Add(Relic);
		return &Relic->Synergy;
	};
	// Once Comet Fletching. The ID stays for saved collections, the icon and the model.
	if (auto* Syn = AddShotRelic(TEXT("CometFletching"), TEXT("Giantsbane Arrow"), TEXT("GA"), EDuckRarity::Common,
		TEXT("Deal 15% [+15% per stack] more damage to elites, minibosses and bosses."), FLinearColor(1.f, 0.55f, 0.06f)))
	{
		Syn->BigFoeDamage = Syn->BigFoeDamagePerExtraStack = 0.15f;
	}
	if (auto* Syn = AddShotRelic(TEXT("KingfisherBeak"), TEXT("Kingfisher Beak"), TEXT("KB"), EDuckRarity::Rare,
		TEXT("Shots pierce 1 [+1 per stack] more enemy and fly 25% [+25% per stack] faster."), FLinearColor(0.06f, 0.82f, 1.f)))
	{
		Syn->Pierce = Syn->PiercePerExtraStack = 1.f;
		Syn->SpeedBonus = Syn->SpeedBonusPerExtraStack = 0.25f;
	}
	if (auto* Syn = AddShotRelic(TEXT("MaestroLyre"), TEXT("Maestro's Lyre"), TEXT("ML"), EDuckRarity::Rare,
		TEXT("Your other relics deal 15% [+15% per stack] more damage."), FLinearColor(1.f, 0.36f, 0.62f)))
	{
		Syn->RelicDamage = Syn->RelicDamagePerExtraStack = 0.15f;
	}
	if (auto* Syn = AddShotRelic(TEXT("EvergreenBonsai"), TEXT("Evergreen Bonsai"), TEXT("EB"), EDuckRarity::Common,
		TEXT("Your relic and ability effects last 20% [+20% per stack] longer."), FLinearColor(0.16f, 0.9f, 0.5f)))
	{
		Syn->EffectDuration = Syn->EffectDurationPerExtraStack = 0.2f;
	}
	if (auto* Syn = AddShotRelic(TEXT("BrassSpyglass"), TEXT("Brass Spyglass"), TEXT("BY"), EDuckRarity::Common,
		TEXT("Your relics and abilities have 20% [+20% per stack] more range and radius."), FLinearColor(1.f, 0.66f, 0.2f)))
	{
		Syn->Area = Syn->AreaPerExtraStack = 0.2f;
	}
	if (auto* Syn = AddShotRelic(TEXT("DownyNest"), TEXT("Downy Nest"), TEXT("DN"), EDuckRarity::Common,
		TEXT("Gain 66% [+66% per stack] more base health regeneration."), FLinearColor(0.55f, 0.95f, 0.62f)))
	{
		Syn->Regen = Syn->RegenPerExtraStack = 0.66f;
	}
	if (auto* Syn = AddShotRelic(TEXT("GoldenYolk"), TEXT("Golden Yolk"), TEXT("GY"), EDuckRarity::Epic,
		TEXT("Receive 30% [+30% per stack] more healing."), FLinearColor(1.f, 0.72f, 0.1f)))
	{
		Syn->Healing = Syn->HealingPerExtraStack = 0.3f;
	}
	if (auto* Syn = AddShotRelic(TEXT("HourglassPearl"), TEXT("Hourglass Pearl"), TEXT("HP"), EDuckRarity::Epic,
		TEXT("Every 4th left-click attack fires 2 extra shots."), FLinearColor(0.63f, 0.28f, 1.f)))
	{
		Syn->WaveHitsRequired = 4;
		Syn->WaveCount = 2;
		Syn->WaveDamage = Syn->DamagePerExtraStack = 0.75f;
	}
	if (auto* Syn = AddShotRelic(TEXT("BriarMirror"), TEXT("Briar Mirror"), TEXT("BM"), EDuckRarity::Epic,
		TEXT("Shots split in two on the first hit. Sword hits strike one extra time."), FLinearColor(0.18f, 1.f, 0.28f)))
	{
		Syn->Splits = 2.f;
		Syn->SplitDamage = 0.55f;
		Syn->SplitDamagePerExtraStack = 0.55f;
	}

	auto AddEventRelic = [&](FName Id, const TCHAR* Name, const TCHAR* Glyph, EDuckRarity Rarity,
		const TCHAR* Description, FLinearColor Color, FGameplayTag Event, EDuckRelicProcType Type,
		float Magnitude, float PerStack, float Radius, float Cooldown, float CooldownCutPerStack = 0.f)
	{
		if (HasRelicId(Id)) return;
		auto* Relic = NewObject<UDuckRelicData>(this, FName(*(TEXT("Relic_") + Id.ToString())));
		Relic->RelicId = Id;
		Relic->DisplayName = FText::FromString(Name);
		Relic->ShortGlyph = Glyph;
		Relic->Description = FText::FromString(Description);
		Relic->Rarity = Rarity;
		Relic->AccentColor = Color;
		auto& Proc = Relic->Procs.AddDefaulted_GetRef();
		Proc.TriggerEventTag = Event;
		Proc.ProcType = Type;
		Proc.BaseProcChance = 1.f;
		Proc.ChancePerExtraStack = 0.f;
		Proc.BaseMagnitude = Magnitude;
		Proc.MagnitudePerExtraStack = PerStack;
		Proc.Radius = Radius;
		Proc.InternalCooldown = Cooldown;
		Proc.CooldownCutPerExtraStack = CooldownCutPerStack;
		Proc.VfxColor = Color;
		Relics.Add(Relic);
	};
	AddEventRelic(TEXT("RiptideComb"), TEXT("Riptide Comb"), TEXT("RC"), EDuckRarity::Rare,
		TEXT("Dashing stuns non-boss enemies within 4.5 m and gives you a 50% chance to dodge attacks for 0.35s."),
		FLinearColor(0.04f, 0.92f, 0.78f), DuckTags::Event_Combat_OnDodge, EDuckRelicProcType::Undertow,
		1.f, 0.35f, 450.f, 1.f);
	AddEventRelic(TEXT("KingsKite"), TEXT("King's Kite"), TEXT("KK"), EDuckRarity::Rare,
		TEXT("Hit an enemy while falling to bounce upward at 5.8 m/s and deal 180% damage [+180% per stack]. Recharges in 3s."),
		FLinearColor(1.f, 0.08f, 0.13f), DuckTags::Event_Combat_OnHit, EDuckRelicProcType::AirRebound,
		1.8f, 1.8f, 0.f, 3.f);
	AddEventRelic(TEXT("PuddleBoots"), TEXT("Puddle Boots"), TEXT("PB"), EDuckRarity::Common,
		TEXT("Dashing heals 10 [+10 per stack] HP."),
		FLinearColor(0.25f, 0.8f, 1.f), DuckTags::Event_Combat_OnDodge, EDuckRelicProcType::VampiricHeal,
		10.f, 10.f, 0.f, 0.f);
	AddEventRelic(TEXT("BerryTart"), TEXT("Berry Tart"), TEXT("BT"), EDuckRarity::Common,
		TEXT("Kills heal 8 [+8 per stack] HP."),
		FLinearColor(1.f, 0.2f, 0.36f), DuckTags::Event_Combat_OnKill, EDuckRelicProcType::VampiricHeal,
		8.f, 8.f, 0.f, 0.f);
	AddEventRelic(TEXT("EarlyWhistle"), TEXT("Early Bird Whistle"), TEXT("EW"), EDuckRarity::Common,
		TEXT("Hitting an enemy at full health strikes it again for 90% [+90% per stack] Attack Power."),
		FLinearColor(1.f, 0.86f, 0.3f), DuckTags::Event_Combat_OnHit, EDuckRelicProcType::OpeningStrike,
		0.9f, 0.9f, 0.f, 0.f);
	AddEventRelic(TEXT("GaleFan"), TEXT("Gale Fan"), TEXT("GF"), EDuckRarity::Rare,
		TEXT("Dash to erase hostile shots within 4 m [+1 m per stack]. Also fires a crescent."),
		FLinearColor(0.03f, 0.95f, 0.78f), DuckTags::Event_Combat_OnDodge, EDuckRelicProcType::WindSweep,
		400.f, 100.f, 0.f, 0.f);
	AddEventRelic(TEXT("GlassCrown"), TEXT("Glass Crown"), TEXT("GC"), EDuckRarity::Epic,
		TEXT("Survive a hit at or below 40% HP to heal back to 40% and become invulnerable for 1.5s."),
		FLinearColor(0.65f, 0.22f, 1.f), DuckTags::Event_Combat_OnDamaged, EDuckRelicProcType::LastGleam,
		1.5f, 0.f, 0.f, 120.f, 0.2f);
	if (auto* Drum = AddShotRelic(TEXT("SpringDrum"), TEXT("Spring Drum"), TEXT("SD"), EDuckRarity::Common,
		TEXT("Your abilities cool down 7% faster. Each extra copy cuts another 7% of what is left."), FLinearColor(1.f, 0.12f, 0.04f)))
	{
		Drum->AbilityCooldownCut = 0.07f;
	}
	AddEventRelic(TEXT("AnchorBell"), TEXT("Anchor Bell"), TEXT("AB"), EDuckRarity::Rare,
		TEXT("Crits pull non-boss enemies toward you and grant Barrier."),
		FLinearColor(0.08f, 0.48f, 1.f), DuckTags::Event_Combat_OnCrit, EDuckRelicProcType::ReelIn,
		1250.f, 250.f, 0.f, 4.f);
	AddEventRelic(TEXT("MeteorBoot"), TEXT("Meteor Boot"), TEXT("MB"), EDuckRarity::Rare,
		TEXT("Heavy landings launch and damage enemies within 5 m. Faster falls hit harder."),
		FLinearColor(1.f, 0.24f, 0.04f), DuckTags::Event_Combat_OnLand, EDuckRelicProcType::ImpactLaunch,
		1.2f, 1.2f, 500.f, 3.f);
	AddEventRelic(TEXT("HoneyKey"), TEXT("Honey Key"), TEXT("HK"), EDuckRarity::Common,
		TEXT("Opening a chest restores 25% [+10% per stack] of your missing HP and grants Barrier and gold."),
		FLinearColor(1.f, 0.58f, 0.02f), DuckTags::Event_Combat_OnChestOpened, EDuckRelicProcType::HoneyHeal,
		0.25f, 0.1f, 0.f, 0.f);
	AddEventRelic(TEXT("FoxMask"), TEXT("Fox Mask"), TEXT("FM"), EDuckRarity::Rare,
		TEXT("Hit an enemy from behind with your left click to fire 2 crescents."),
		FLinearColor(1.f, 0.05f, 0.12f), DuckTags::Event_Combat_OnHit, EDuckRelicProcType::RearStrike,
		0.4f, 0.4f, 0.f, 0.f);
	AddEventRelic(TEXT("LuckyAbacus"), TEXT("Lucky Abacus"), TEXT("LA"), EDuckRarity::Rare,
		TEXT("Every 10 kills grant 1 [+1 per stack] Attack Power for the run."),
		FLinearColor(0.08f, 1.f, 0.53f), DuckTags::Event_Combat_OnKill, EDuckRelicProcType::KillTally,
		1.f, 1.f, 0.f, 0.f);

	for (EDuckRarity Rarity : {EDuckRarity::Common, EDuckRarity::Rare, EDuckRarity::Epic, EDuckRarity::Legendary})
	{
		const FString Tier = DuckColors::GetRarityName(Rarity);
		AddShotRelic(FName(*(Tier + TEXT("Sacrifice"))), *(Tier + TEXT(" Sacrifice")), *(Tier.Left(1) + TEXT("S")), Rarity,
			*FString::Printf(TEXT("Give this at the Altar of Sacrifice in Duck Haven instead of 3 %s relics."), *Tier),
			DuckColors::GetRarityColor(Rarity));
	}
	// The rarity in the ID decides the slot, whatever the asset says.
	Sacrifices.SetNum(static_cast<int32>(EDuckRarity::Legendary) + 1);
	for (int32 I = Relics.Num() - 1; I >= 0; --I)
	{
		if (!Relics[I]->IsSacrifice()) continue;
		const FString Id = Relics[I]->RelicId.ToString();
		for (int32 Tier = 0; Tier < Sacrifices.Num(); ++Tier)
		{
			const auto Rarity = static_cast<EDuckRarity>(Tier);
			if (!Id.StartsWith(DuckColors::GetRarityName(Rarity))) continue;
			Relics[I]->Rarity = Rarity;
			Sacrifices[Tier] = Relics[I];
		}
		Relics.RemoveAt(I);
	}

	// --- 3. PICKABLE CLASSES (All 5 Champions merged by ClassId, deterministically sorted 0..4!) ---
	if (!HasClassId(TEXT("Aegis")))
	{
		UDuckCharacterClassData* Aegis = NewObject<UDuckCharacterClassData>(this, TEXT("Class_Aegis"));
		Aegis->ClassId = TEXT("Aegis");
		Aegis->DisplayName = FText::FromString(TEXT("Ironbeak"));
		Aegis->RoleTitle = FText::FromString(TEXT("Juggernaut Grappler"));
		Aegis->Description = FText::FromString(TEXT("Swing from a hook, dive with a fist first and charge a Comet Punch that hits harder the faster you move."));
		Aegis->PrimaryColor = FLinearColor(0.88f, 0.46f, 0.14f, 1.f);
		Aegis->AccentColor = FLinearColor(0.20f, 0.88f, 1.0f, 1.f);
		Aegis->CharacterScale = 1.16f;
		Aegis->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_ThundercladBlade.SM_Weapon_ThundercladBlade");
		Aegis->BaseMaxHealth = 120.f;
		Aegis->BaseMaxShield = 80.f;
		Aegis->BaseAttackPower = 27.0f;
		Aegis->BaseAttackSpeed = 1.0f;
		Aegis->BaseCritChance = 0.10f;
		Aegis->BaseMoveSpeed = 630.f;
		Aegis->StartingWeapon = ThunderSword ? ThunderSword : (Items.Num() > 1 ? Items[1].Get() : nullptr);
		Classes.Add(Aegis);
	}

	if (!HasClassId(TEXT("Strider")))
	{
		UDuckCharacterClassData* Strider = NewObject<UDuckCharacterClassData>(this, TEXT("Class_Strider"));
		Strider->ClassId = TEXT("Strider");
		Strider->DisplayName = FText::FromString(TEXT("Ricochet"));
		Strider->RoleTitle = FText::FromString(TEXT("Cyborg Desperado"));
		Strider->Description = FText::FromString(TEXT("Slow, heavy revolver shots. Roll to fan six quick rounds, throw a bouncing glaive and finish weak foes with Deadeye Mark."));
		Strider->PrimaryColor = FLinearColor(0.14f, 0.78f, 0.98f, 1.f);
		Strider->AccentColor = FLinearColor(1.0f, 0.76f, 0.18f, 1.f);
		Strider->CharacterScale = 0.98f;
		Strider->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_StarforgedCarbine.SM_Weapon_StarforgedCarbine");
		Strider->BaseMaxHealth = 70.f;
		Strider->BaseMaxShield = 40.f;
		Strider->BaseAttackPower = 23.4f;
		Strider->BaseAttackSpeed = 1.12f;
		Strider->BaseCritChance = 0.20f;
		Strider->BaseMoveSpeed = 685.f;
		Strider->StartingWeapon = StarCarbine ? StarCarbine : (Items.Num() > 0 ? Items[0].Get() : nullptr);
		Classes.Add(Strider);
	}

	if (!HasClassId(TEXT("PyreSeer")))
	{
		UDuckCharacterClassData* PyreSeer = NewObject<UDuckCharacterClassData>(this, TEXT("Class_PyreSeer"));
		PyreSeer->ClassId = TEXT("PyreSeer");
		PyreSeer->DisplayName = FText::FromString(TEXT("Solaris"));
		PyreSeer->RoleTitle = FText::FromString(TEXT("Astral Gravity Mage"));
		PyreSeer->Description = FText::FromString(TEXT("Bounce into the air on a sun bolt, hold Space to hover and rain burning stars. Singularity Well gathers foes for your blasts."));
		PyreSeer->PrimaryColor = FLinearColor(1.0f, 0.52f, 0.14f, 1.f);
		PyreSeer->AccentColor = FLinearColor(0.58f, 0.32f, 1.0f, 1.f);
		PyreSeer->CharacterScale = 1.04f;
		PyreSeer->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_SolarStaff.SM_Weapon_SolarStaff");
		PyreSeer->BaseMaxHealth = 73.f;
		PyreSeer->BaseMaxShield = 75.f;
		PyreSeer->BaseAttackPower = 28.8f;
		PyreSeer->BaseAttackSpeed = 1.05f;
		PyreSeer->BaseCritChance = 0.14f;
		PyreSeer->BaseMoveSpeed = 650.f;
		PyreSeer->BaseBonusJumps = 1.f;
		PyreSeer->StartingWeapon = SolarStaff;
		Classes.Add(PyreSeer);
	}

	if (!HasClassId(TEXT("UmbraBlade")))
	{
		UDuckCharacterClassData* UmbraBlade = NewObject<UDuckCharacterClassData>(this, TEXT("Class_UmbraBlade"));
		UmbraBlade->ClassId = TEXT("UmbraBlade");
		UmbraBlade->DisplayName = FText::FromString(TEXT("Vex"));
		UmbraBlade->RoleTitle = FText::FromString(TEXT("Phantom Scythe-Reaper"));
		UmbraBlade->Description = FText::FromString(TEXT("Teleport into a pack, cut it down in combos and let your thrown scythe hunt the rest. Finish with an untouchable flurry of strikes."));
		UmbraBlade->PrimaryColor = FLinearColor(0.58f, 0.20f, 0.96f, 1.f);
		UmbraBlade->AccentColor = FLinearColor(0.94f, 0.78f, 1.0f, 1.f);
		UmbraBlade->CharacterScale = 0.94f;
		UmbraBlade->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_VoidfangEdge.SM_Weapon_VoidfangEdge");
		UmbraBlade->BaseMaxHealth = 68.f;
		UmbraBlade->BaseMaxShield = 40.f;
		UmbraBlade->BaseAttackPower = 22.f;
		UmbraBlade->BaseAttackSpeed = 1.28f;
		UmbraBlade->BaseCritChance = 0.26f;
		UmbraBlade->BaseMoveSpeed = 735.f;
		UmbraBlade->BaseBonusJumps = 1.f;
		UmbraBlade->StartingWeapon = Voidfang;
		Classes.Add(UmbraBlade);
	}

	if (!HasClassId(TEXT("VerdantWarden")))
	{
		UDuckCharacterClassData* Verdant = NewObject<UDuckCharacterClassData>(this, TEXT("Class_VerdantWarden"));
		Verdant->ClassId = TEXT("VerdantWarden");
		Verdant->DisplayName = FText::FromString(TEXT("Bramble"));
		Verdant->RoleTitle = FText::FromString(TEXT("Bio-Alchemist Beast"));
		Verdant->Description = FText::FromString(TEXT("Spit seeking spores, throw a flask that heals allies and slows foes, leap in with a stunning slam and heal the whole team at once."));
		Verdant->PrimaryColor = FLinearColor(0.18f, 0.86f, 0.42f, 1.f);
		Verdant->AccentColor = FLinearColor(0.72f, 1.0f, 0.22f, 1.f);
		Verdant->CharacterScale = 1.10f;
		Verdant->WeaponMeshPath = TEXT("/Game/Duck/Meshes/SM_Weapon_GroveHalberd.SM_Weapon_GroveHalberd");
		Verdant->BaseMaxHealth = 108.f;
		Verdant->BaseMaxShield = 60.f;
		Verdant->BaseAttackPower = 22.5f;
		Verdant->BaseAttackSpeed = 1.08f;
		Verdant->BaseCritChance = 0.12f;
		Verdant->BaseMoveSpeed = 645.f;
		Verdant->StartingWeapon = GroveHalberd;
		Classes.Add(Verdant);
	}

	// The roster order is the class-selection and replication contract. Resolve the
	// same kit for scanned assets and built-in fallbacks on every peer.
	using FSlot = TSubclassOf<UDuckGameplayAbility>;
	struct FKit
	{
		FName Id;
		UDuckItemData* Weapon;
		FSlot Primary, Secondary, Utility, Special;
	};
	const FKit Kits[] = {
		{ TEXT("Aegis"), ThunderSword, UGA_DuckMeleeCombo::StaticClass(), UGA_DuckAoEBlast::StaticClass(),
			UGA_DuckOverdrivePilebunker::StaticClass(), UGA_DuckLeapSlam::StaticClass() },
		{ TEXT("Strider"), StarCarbine, UGA_DuckProjectileAttack::StaticClass(), UGA_DuckChronoRail::StaticClass(),
			UGA_DuckSmokebombVanish::StaticClass(), UGA_DuckDeployTurret::StaticClass() },
		{ TEXT("PyreSeer"), SolarStaff, UGA_DuckFirebolt::StaticClass(), UGA_DuckSolarEruption::StaticClass(),
			UGA_DuckIonAscent::StaticClass(), UGA_DuckSupernovaRing::StaticClass() },
		{ TEXT("UmbraBlade"), Voidfang, UGA_DuckShadowFlurry::StaticClass(), UGA_DuckShadowFan::StaticClass(),
			UGA_DuckPhantomChainDash::StaticClass(), UGA_DuckEclipseBlink::StaticClass() },
		{ TEXT("VerdantWarden"), GroveHalberd, UGA_DuckThornLance::StaticClass(), UGA_DuckGaleCyclone::StaticClass(),
			UGA_DuckFeralSporeLeap::StaticClass(), UGA_DuckSanctuaryTotem::StaticClass() }
	};
	auto GetClassSortRank = [&](const UDuckCharacterClassData& C) -> int32
	{
		for (int32 Index = 0; Index < int32(UE_ARRAY_COUNT(Kits)); ++Index)
			if (C.ClassId == Kits[Index].Id) return Index;
		return int32(UE_ARRAY_COUNT(Kits));
	};
	auto ResolveSlot = [](FSlot& Slot, FSlot Expected)
	{
		// Keep authored subclasses with custom tuning, but replace stale or empty slots.
		if (!Slot || !Slot->IsChildOf(Expected.Get())) Slot = Expected;
	};
	for (UDuckCharacterClassData* Cls : Classes)
	{
		if (!Cls) continue;
		const int32 Index = GetClassSortRank(*Cls);
		if (Index == int32(UE_ARRAY_COUNT(Kits))) continue;
		const FKit& Kit = Kits[Index];
		ResolveSlot(Cls->PrimaryAbility, Kit.Primary);
		ResolveSlot(Cls->SecondaryAbility, Kit.Secondary);
		ResolveSlot(Cls->UtilityAbility, Kit.Utility);
		ResolveSlot(Cls->SpecialAbility, Kit.Special);
		if (!Cls->StartingWeapon) Cls->StartingWeapon = Kit.Weapon;
	}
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
		Charger->MoveSpeed = 450.f;
		Charger->AttackRange = 850.f;
		Charger->AttackCooldown = 3.1f;
		Charger->GoldReward = 28;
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
		Wraith->MoveSpeed = 460.f;
		Wraith->AttackRange = 1250.f;
		Wraith->AttackCooldown = 2.15f;
		Wraith->GoldReward = 20;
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
		Sentinel->MoveSpeed = 390.f;
		Sentinel->AttackRange = 3325.f;
		Sentinel->AttackCooldown = 2.45f;
		Sentinel->GoldReward = 30;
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
		Tengu->MoveSpeed = 610.f;
		Tengu->AttackRange = 760.f;
		Tengu->AttackCooldown = 3.0f;
		Tengu->GoldReward = 24;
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
		Moth->AttackCooldown = 3.4f;
		Moth->GoldReward = 21;
		Moth->RelicDropChance = .12f;
		Moth->PrimaryColor = FLinearColor(.085f, .072f, .24f);
		Moth->AccentColor = FLinearColor(.45f, .81f, 1.f);
		Enemies.Add(Moth);
	}

	if (!HasEnemyId(TEXT("RiftBorer")))
	{
		UDuckEnemyData* Borer = NewObject<UDuckEnemyData>(this, TEXT("Enemy_RiftBorer"));
		Borer->EnemyId = TEXT("RiftBorer");
		Borer->DisplayName = FText::FromString(TEXT("Rift Borer"));
		Borer->BehaviorType = EDuckEnemyBehavior::RiftBorer;
		Borer->MinThreatLevel = 1.35f;
		Borer->DirectorCreditCost = 21.f;
		Borer->SpawnWeight = .85f;
		Borer->BaseHealth = 125.f;
		Borer->BaseAttackPower = 17.f;
		Borer->MoveSpeed = 395.f;
		Borer->AttackRange = 1450.f;
		Borer->AttackCooldown = 6.4f;
		Borer->GoldReward = 24;
		Borer->RelicDropChance = 0.f;
		Borer->PrimaryColor = FLinearColor(.055f, .046f, .095f);
		Borer->AccentColor = FLinearColor(1.f, .29f, .024f);
		Enemies.Add(Borer);
	}

	if (!HasEnemyId(TEXT("MirrorbackBeetle")))
	{
		UDuckEnemyData* Beetle = NewObject<UDuckEnemyData>(this, TEXT("Enemy_MirrorbackBeetle"));
		Beetle->EnemyId = TEXT("MirrorbackBeetle");
		Beetle->DisplayName = FText::FromString(TEXT("Mirrorback Beetle"));
		Beetle->BehaviorType = EDuckEnemyBehavior::MirrorBeetle;
		Beetle->MinThreatLevel = 1.f;
		Beetle->DirectorCreditCost = 22.f;
		Beetle->SpawnWeight = .8f;
		Beetle->BaseHealth = 236.f;
		Beetle->BaseAttackPower = 28.f;
		Beetle->MoveSpeed = 390.f;
		Beetle->AttackRange = 1150.f;
		Beetle->AttackCooldown = 3.2f;
		Beetle->GoldReward = 24;
		Beetle->RelicDropChance = 0.f;
		Beetle->PrimaryColor = FLinearColor(.07f, .08f, .15f);
		Beetle->AccentColor = FLinearColor(.24f, .88f, 1.f);
		Beetle->Scale = 1.15f;
		Enemies.Add(Beetle);
	}

	if (!HasEnemyId(TEXT("BellKeeper")))
	{
		UDuckEnemyData* Bell = NewObject<UDuckEnemyData>(this, TEXT("Enemy_BellKeeper"));
		Bell->EnemyId = TEXT("BellKeeper");
		Bell->DisplayName = FText::FromString(TEXT("Bell Keeper"));
		Bell->BehaviorType = EDuckEnemyBehavior::BellKeeper;
		Bell->MinThreatLevel = 1.f;
		Bell->DirectorCreditCost = 26.f;
		Bell->SpawnWeight = .6f;
		Bell->BaseHealth = 205.f;
		Bell->BaseAttackPower = 34.f;
		Bell->MoveSpeed = 430.f;
		Bell->AttackRange = 470.f;
		Bell->AttackCooldown = 4.2f;
		Bell->GoldReward = 30;
		Bell->RelicDropChance = 0.f;
		Bell->PrimaryColor = FLinearColor(.42f, .30f, .16f);
		Bell->AccentColor = FLinearColor(1.f, .74f, .25f);
		Bell->Scale = 1.05f;
		Enemies.Add(Bell);
	}

	if (!HasEnemyId(TEXT("CinderPuffer")))
	{
		UDuckEnemyData* Puffer = NewObject<UDuckEnemyData>(this, TEXT("Enemy_CinderPuffer"));
		Puffer->EnemyId = TEXT("CinderPuffer");
		Puffer->DisplayName = FText::FromString(TEXT("Cinder Puffer"));
		Puffer->BehaviorType = EDuckEnemyBehavior::CinderPuffer;
		Puffer->MinThreatLevel = 1.f;
		Puffer->DirectorCreditCost = 12.f;
		Puffer->SpawnWeight = .85f;
		Puffer->BaseHealth = 86.f;
		Puffer->BaseAttackPower = 38.f;
		Puffer->MoveSpeed = 760.f;
		Puffer->AttackRange = 235.f;
		Puffer->AttackCooldown = .6f;
		Puffer->GoldReward = 13;
		Puffer->RelicDropChance = 0.f;
		Puffer->PrimaryColor = FLinearColor(.10f, .09f, .095f);
		Puffer->AccentColor = FLinearColor(1.f, .36f, .05f);
		Puffer->Scale = 1.1f;
		Enemies.Add(Puffer);
	}

	// Minibosses. They have a timer of their own and never join patrols or shrines.
	if (!HasEnemyId(TEXT("EmberscaleElder")))
	{
		UDuckEnemyData* Elder = NewObject<UDuckEnemyData>(this, TEXT("Enemy_EmberscaleElder"));
		Elder->EnemyId = TEXT("EmberscaleElder");
		Elder->DisplayName = FText::FromString(TEXT("Emberscale Elder"));
		Elder->BehaviorType = EDuckEnemyBehavior::EmberscaleElder;
		Elder->MinThreatLevel = 1.f;
		Elder->DirectorCreditCost = 200.f;
		Elder->SpawnWeight = 1.f;
		Elder->BaseHealth = 2300.f;
		Elder->BaseAttackPower = 28.8f;
		Elder->MoveSpeed = 455.f;
		Elder->AttackRange = 820.f;
		Elder->AttackCooldown = 1.5f;
		Elder->GoldReward = 110;
		Elder->RelicDropChance = .2f;
		Elder->PrimaryColor = FLinearColor(.62f, .14f, .07f);
		Elder->AccentColor = FLinearColor(1.f, .42f, .08f);
		Elder->Scale = 1.f;
		Enemies.Add(Elder);
	}

	if (!HasEnemyId(TEXT("GlacierTortoise")))
	{
		UDuckEnemyData* Tortoise = NewObject<UDuckEnemyData>(this, TEXT("Enemy_GlacierTortoise"));
		Tortoise->EnemyId = TEXT("GlacierTortoise");
		Tortoise->DisplayName = FText::FromString(TEXT("Glacier Tortoise"));
		Tortoise->BehaviorType = EDuckEnemyBehavior::GlacierTortoise;
		Tortoise->MinThreatLevel = 1.f;
		Tortoise->DirectorCreditCost = 200.f;
		Tortoise->SpawnWeight = 1.f;
		Tortoise->BaseHealth = 2400.f;
		Tortoise->BaseAttackPower = 30.4f;
		Tortoise->MoveSpeed = 390.f;
		Tortoise->AttackRange = 1150.f;
		Tortoise->AttackCooldown = 1.6f;
		Tortoise->GoldReward = 130;
		Tortoise->RelicDropChance = .2f;
		Tortoise->PrimaryColor = FLinearColor(.24f, .40f, .55f);
		Tortoise->AccentColor = FLinearColor(.32f, .82f, 1.f);
		Tortoise->Scale = 1.f;
		Enemies.Add(Tortoise);
	}

	if (!HasEnemyId(TEXT("MoonbladeMantis")))
	{
		UDuckEnemyData* Mantis = NewObject<UDuckEnemyData>(this, TEXT("Enemy_MoonbladeMantis"));
		Mantis->EnemyId = TEXT("MoonbladeMantis");
		Mantis->DisplayName = FText::FromString(TEXT("Moonblade Mantis"));
		Mantis->BehaviorType = EDuckEnemyBehavior::MoonbladeMantis;
		Mantis->MinThreatLevel = 1.f;
		Mantis->DirectorCreditCost = 200.f;
		Mantis->SpawnWeight = 1.f;
		Mantis->BaseHealth = 2600.f;
		Mantis->BaseAttackPower = 32.f;
		Mantis->MoveSpeed = 560.f;
		Mantis->AttackRange = 1100.f;
		Mantis->AttackCooldown = 1.2f;
		Mantis->GoldReward = 145;
		Mantis->RelicDropChance = .2f;
		Mantis->PrimaryColor = FLinearColor(.42f, .20f, .50f);
		Mantis->AccentColor = FLinearColor(.78f, .62f, 1.f);
		Mantis->Scale = 1.f;
		Enemies.Add(Mantis);
	}

	if (!HasEnemyId(TEXT("ThunderToad")))
	{
		UDuckEnemyData* Toad = NewObject<UDuckEnemyData>(this, TEXT("Enemy_ThunderToad"));
		Toad->EnemyId = TEXT("ThunderToad");
		Toad->DisplayName = FText::FromString(TEXT("Thunder Toad"));
		Toad->BehaviorType = EDuckEnemyBehavior::ThunderToad;
		Toad->MinThreatLevel = 1.f;
		Toad->DirectorCreditCost = 200.f;
		Toad->SpawnWeight = 1.f;
		Toad->BaseHealth = 2500.f;
		Toad->BaseAttackPower = 28.8f;
		Toad->MoveSpeed = 430.f;
		Toad->AttackRange = 1250.f;
		Toad->AttackCooldown = 1.4f;
		Toad->GoldReward = 120;
		Toad->RelicDropChance = .2f;
		Toad->PrimaryColor = FLinearColor(.08f, .34f, .30f);
		Toad->AccentColor = FLinearColor(1.f, .87f, .22f);
		Toad->Scale = 1.f;
		Enemies.Add(Toad);
	}

	// Resolve authored themes by ID, independently of asset discovery order.
	const auto Authored = MoveTemp(StageThemes);
	auto AddChapter = [&](FName Id, const TCHAR* Title, const TCHAR* Story, EDuckStageThemeMechanic Mechanic,
		FLinearColor Accent, FLinearColor Sun, FLinearColor Fog, float Interval, float Damage)
	{
		for (UDuckStageThemeData* Theme : Authored)
		{
			if (Theme && Theme->ThemeId == Id)
			{
				StageThemes.Add(Theme);
				return;
			}
		}
		auto* Theme = NewObject<UDuckStageThemeData>(this);
		Theme->ThemeId = Id;
		Theme->DisplayName = FText::FromString(Title);
		Theme->Description = FText::FromString(Story);
		Theme->Mechanic = Mechanic;
		Theme->AccentColor = Accent;
		Theme->SunTintColor = Sun;
		Theme->FogTintColor = Fog;
		Theme->EventIntervalSeconds = Interval;
		Theme->BaseHazardDamage = Damage;
		StageThemes.Add(Theme);
	};
	using EWeather = EDuckStageThemeMechanic;
	AddChapter(TEXT("GildedHighlands"), TEXT("Gilded Highlands"),
		TEXT("Malcor stole the Golden Egg of Dawn. Find the hidden rift and outfox his huntress, Sorrel of the nine tails."),
		EWeather::MeteorStorm, {1.f,.55f,.11f}, {1.f,.80f,.56f}, {.35f,.16f,.08f}, 7.5f, 36.f);
	AddChapter(TEXT("FrostboundMire"), TEXT("Frostbound Mire"),
		TEXT("The rivers froze when the Egg went dark. Find the hidden rift and break the Glacier Rook’s hold."),
		EWeather::FrostStorm, {.27f,.89f,1.f}, {.40f,.78f,1.f}, {.47f,.81f,.98f}, 8.f, 32.f);
	AddChapter(TEXT("MoonlitCliffs"), TEXT("Moonlit Cliffs"),
		TEXT("Search the cliffs under the blood moon for the hidden rift. The Veil of the Eclipse waits behind it."),
		EWeather::BloodMoon, {.78f,.55f,1.f}, {.52f,.42f,1.f}, {.24f,.17f,.46f}, 8.5f, 36.f);
	AddChapter(TEXT("AshenCaldera"), TEXT("Ashen Caldera"),
		TEXT("Find the hidden rift through the falling embers and silence the Caldera King’s hammer."),
		EWeather::MeteorStorm, {1.f,.31f,.08f}, {1.f,.36f,.14f}, {.53f,.12f,.05f}, 6.f, 44.f);
	AddChapter(TEXT("ObsidianSpire"), TEXT("Malcor’s Obsidian Spire"),
		TEXT("Find the hidden rift to the throne room. Defeat Malcor and free the Golden Egg of Dawn."),
		EWeather::ArcaneTempest, {.84f,.48f,1.f}, {.48f,.37f,.98f}, {.15f,.08f,.28f}, 6.8f, 40.f);
	check(StageThemes.Num() == DuckCampaign::Length);
}

UDuckCharacterClassData* UDuckContentRegistry::GetClassByIndex(int32 Index) const
{
	if (Classes.Num() == 0) return nullptr;
	return Classes[FMath::Clamp(Index, 0, Classes.Num() - 1)];
}

UDuckRelicData* UDuckContentRegistry::GetRandomRelic(bool bRareOrBetter) const
{
	const auto& Normal = DuckBalance::RelicRules().RarityChances;
	return RollRelic({bRareOrBetter ? 0 : Normal[0], Normal[1], Normal[2], Normal[3]});
}

UDuckRelicData* UDuckContentRegistry::RollRelic(const int32 (&Chances)[4]) const
{
	static_assert(static_cast<int32>(EDuckRarity::Legendary) == 3);
	TArray<UDuckRelicData*> Pools[4];
	for (UDuckRelicData* Relic : Relics)
	{
		if (Relic) Pools[static_cast<int32>(Relic->Rarity)].Add(Relic);
	}
	int32 Total = 0;
	for (int32 Tier = 0; Tier < 4; ++Tier) Total += Pools[Tier].IsEmpty() ? 0 : Chances[Tier];

	int32 Roll = FMath::RandHelper(Total);
	for (int32 Tier = 0; Tier < 4 && Total > 0; ++Tier)
	{
		if (Pools[Tier].IsEmpty()) continue;
		if (Roll < Chances[Tier]) return Pools[Tier][FMath::RandHelper(Pools[Tier].Num())];
		Roll -= Chances[Tier];
	}
	// Every wanted rarity is empty or switched off.
	return Relics.IsEmpty() ? nullptr : Relics[FMath::RandHelper(Relics.Num())].Get();
}

UDuckRelicData* UDuckContentRegistry::FindRelic(FName RelicId) const
{
	const auto Matches = [RelicId](const UDuckRelicData* Relic) { return Relic && Relic->RelicId == RelicId; };
	if (const auto* Found = Relics.FindByPredicate(Matches)) return *Found;
	const auto* Found = Sacrifices.FindByPredicate(Matches);
	return Found ? Found->Get() : nullptr;
}

TArray<UDuckRelicData*> UDuckContentRegistry::RollShopRelics(EDuckRarity Rarity, int32 Count) const
{
	TArray<UDuckRelicData*> Pool;
	for (UDuckRelicData* Relic : Relics)
	{
		if (Relic && Relic->Rarity == Rarity) Pool.Add(Relic);
	}
	while (Pool.Num() > FMath::Max(0, Count)) Pool.RemoveAtSwap(FMath::RandHelper(Pool.Num()));
	return Pool;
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
	return StageThemes[DuckCampaign::Stage(StageIndex) - 1];
}
