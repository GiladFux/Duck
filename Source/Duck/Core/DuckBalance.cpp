#include "Core/DuckBalance.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckCharacterClassData.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckMiniboss.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace DuckBalance
{
namespace
{
TUniquePtr<FConfigFile> EnemyConfig;
TArray<TArray<FName>> StageRosters;
TArray<TArray<FName>> StageMinibossRosters;
FMinibossRules Minibosses;
FRelicRules Rules;
FRewardRules Rewards;
FEventRules Events;
#if WITH_EDITOR
// PIE worlds share loaded asset pointers, including those replicated by inventory.
// Change only the selected fields in memory, then undo them in reverse order.
TArray<TFunction<void()>> Undo;
#endif

TUniquePtr<FConfigFile> Read(const TCHAR* Name)
{
	auto File = MakeUnique<FConfigFile>();
	const FString Path = FPaths::ProjectConfigDir() / TEXT("Balance") / Name;
	FString Contents;
	if (FFileHelper::LoadFileToString(Contents, *Path))
	{
		File->ProcessInputFileContents(Contents, Path);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("DuckBalance: cannot read %s; using game defaults."), *Path);
	}
	return File;
}

void LoadStageRosters(const UDuckContentRegistry& Registry, const FConfigFile& File)
{
	const TArray<TArray<FName>> Defaults = {
		{TEXT("RiftSwarmer"), TEXT("PrismSpitter"), TEXT("EmberJackal"), TEXT("RiftBorer"), TEXT("CinderPuffer")},
		{TEXT("RiftSwarmer"), TEXT("EmberJackal"), TEXT("AshenWraith"), TEXT("MirrorbackBeetle")},
		{TEXT("ObsidianCharger"), TEXT("StormTengu"), TEXT("MoonMoth"), TEXT("BellKeeper")},
		{TEXT("StoneSentinel"), TEXT("AshenWraith"), TEXT("HexWeaver"), TEXT("CinderPuffer"), TEXT("BellKeeper")},
		{TEXT("StoneSentinel"), TEXT("StormTengu"), TEXT("ObsidianCharger"), TEXT("HexWeaver"), TEXT("PrismSpitter"), TEXT("MirrorbackBeetle"), TEXT("BellKeeper")}
	};
	TSet<FName> Known;
	const TArray<TArray<FName>> MinibossDefaults = {
		{TEXT("EmberscaleElder"), TEXT("ThunderToad")},
		{TEXT("GlacierTortoise"), TEXT("ThunderToad")},
		{TEXT("MoonbladeMantis"), TEXT("ThunderToad")},
		{TEXT("EmberscaleElder")},
		{TEXT("EmberscaleElder"), TEXT("GlacierTortoise"), TEXT("MoonbladeMantis")}
	};
	// A miniboss in an ordinary roster counts as an unknown name.
	TSet<FName> KnownMinibosses;
	for (const auto* Enemy : Registry.GetAllEnemies()) (ADuckMiniboss::IsKind(Enemy->BehaviorType) ? KnownMinibosses : Known).Add(Enemy->EnemyId);
	StageRosters.Reset();
	StageMinibossRosters.Reset();
	for (int32 Index = 0; Index < DuckCampaign::Length; ++Index)
	{
		const FString Section = FString::Printf(TEXT("Stage.%d"), Index + 1);
		FString Raw;
		File.GetString(*Section, TEXT("Enemies"), Raw);
		TArray<FString> Names;
		Raw.ParseIntoArray(Names, TEXT(","), false);
		TArray<FName> Roster;
		for (const FString& Name : Names)
		{
			const FName Id(*Name.TrimStartAndEnd());
			if (Known.Contains(Id)) Roster.AddUnique(Id);
		}
		if (Names.Num() < 3 || Roster.Num() != Names.Num())
		{
			UE_LOG(LogTemp, Warning, TEXT("DuckBalance: [%s] needs at least three distinct known enemy IDs. Using default roster."), *Section);
			Roster = Defaults[Index % Defaults.Num()];
		}
		StageRosters.Add(MoveTemp(Roster));

		// A missing key keeps the usual ones. An empty one means none on this stage.
		TArray<FName> Big = MinibossDefaults[Index % MinibossDefaults.Num()];
		if (File.GetString(*Section, TEXT("Minibosses"), Raw))
		{
			Big.Reset();
			Raw.ParseIntoArray(Names, TEXT(","), true);
			for (const FString& Name : Names)
			{
				const FName Id(*Name.TrimStartAndEnd());
				if (KnownMinibosses.Contains(Id)) Big.AddUnique(Id);
				else UE_LOG(LogTemp, Warning, TEXT("DuckBalance: [%s] lists %s, which is not a miniboss."), *Section, *Name);
			}
		}
		StageMinibossRosters.Add(MoveTemp(Big));
	}
}

struct FRow
{
	const FConfigFile& File;
	FString Section;
	UObject* Owner = nullptr;

	void Invalid(const FString& Key, const FString& Value) const
	{
		UE_LOG(LogTemp, Warning, TEXT("DuckBalance: ignored [%s] %s=%s; using default."), *Section, *Key, *Value);
	}

	template<typename T>
	void Set(T& Field, const T& Value) const
	{
#if WITH_EDITOR
		if (GIsEditor && Owner && Owner->IsAsset())
		{
			Undo.Add([Asset = TWeakObjectPtr<UObject>(Owner), Original = Field, &Field]()
			{
				if (Asset.IsValid()) Field = Original;
			});
		}
#endif
		Field = Value;
	}

	void Number(const FString& Key, float& Field, float Min = 0.f, float Max = MAX_flt) const
	{
		FString Raw;
		if (!File.GetString(*Section, *Key, Raw)) return;
		float Value;
		if (!Raw.IsNumeric() || !LexTryParseString(Value, *Raw) || !FMath::IsFinite(Value) || Value < Min || Value > Max)
			Invalid(Key, Raw);
		else if (Field != Value) Set(Field, Value);
	}

	void Integer(const TCHAR* Key, int32& Field, int32 Min = 0) const
	{
		FString Raw;
		if (!File.GetString(*Section, Key, Raw)) return;
		int64 Value;
		if (!Raw.IsNumeric() || Raw.Contains(TEXT(".")) || !LexTryParseString(Value, *Raw) || Value < Min || Value > MAX_int32)
			Invalid(Key, Raw);
		else if (Field != Value) Set(Field, static_cast<int32>(Value));
	}

	// Gameplay attributes store fractions, but the balance file uses whole percentages.
	void Percent(const TCHAR* Key, float& Fraction, float Max = 100.f) const
	{
		float Value = Fraction * 100.f;
		FRow{File, Section}.Number(Key, Value, 0.f, Max);
		if (Value != Fraction * 100.f) Set(Fraction, Value / 100.f);
	}

	void Text(const TCHAR* Key, FText& Field) const
	{
		FString Value;
		if (File.GetString(*Section, Key, Value) && !Value.TrimStartAndEnd().IsEmpty() && Field.ToString() != Value)
			Set(Field, FText::FromString(Value));
	}

	void Rarity(EDuckRarity& Field) const
	{
		FString Raw;
		if (!File.GetString(*Section, TEXT("Rarity"), Raw)) return;
		const int64 Value = StaticEnum<EDuckRarity>()->GetValueByNameString(Raw);
		if (Value < 0 || Value > static_cast<int64>(EDuckRarity::Legendary)) Invalid(TEXT("Rarity"), Raw);
		else if (Field != static_cast<EDuckRarity>(Value)) Set(Field, static_cast<EDuckRarity>(Value));
	}

	void Bonus(const FString& Prefix, FDuckStatBonus& Stats) const
	{
		for (TFieldIterator<FFloatProperty> It(FDuckStatBonus::StaticStruct()); It; ++It)
		{
			const FString Key = It->GetFName() == GET_MEMBER_NAME_CHECKED(FDuckStatBonus, MaxShield)
				? FString(TEXT("MaxBarrier")) : It->GetName();
			Number(Prefix + TEXT(".") + Key, *It->ContainerPtrToValuePtr<float>(&Stats), -MAX_flt);
		}
	}
};

void LoadRelicRules(const FConfigFile& File)
{
	Rules = FRelicRules{};
	auto ReadChances = [&File](const TCHAR* Section, int32 (&Chances)[4])
	{
		const FRow Row{File, Section};
		const TCHAR* Rarities[] = {TEXT("CommonChance"), TEXT("RareChance"), TEXT("EpicChance"), TEXT("LegendaryChance")};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Rarities); ++I) Row.Integer(Rarities[I], Chances[I]);
	};
	ReadChances(TEXT("RelicDrops"), Rules.RarityChances);
	ReadChances(TEXT("RelicDrops.LargeChest"), Rules.LargeChestChances);
	ReadChances(TEXT("RelicDrops.Boss"), Rules.BossChances);
	const FRow Armory{File, TEXT("Relic.EchoArmory")};
	auto& A = Rules.Armory;
	Armory.Integer(TEXT("AttacksRequired"), A.AttacksRequired, 1);
	Armory.Number(TEXT("SwordDamagePercent"), A.SwordDamagePercent, 0, 500);
	Armory.Number(TEXT("SwordRange"), A.SwordRange, 100, 2000);
	Armory.Number(TEXT("CarbineDamagePercent"), A.CarbineDamagePercent, 0, 1000);
	Armory.Integer(TEXT("CarbineBounces"), A.CarbineBounces);
	Armory.Number(TEXT("CarbineBounceBonusPercent"), A.CarbineBounceBonusPercent, 0, 100);
	Armory.Number(TEXT("StaffDamagePercent"), A.StaffDamagePercent, 0, 1000);
	Armory.Number(TEXT("StaffBlastRadius"), A.StaffBlastRadius, 0, 1000);
	Armory.Number(TEXT("ScytheDamagePercent"), A.ScytheDamagePercent, 0, 1000);
	Armory.Number(TEXT("ScytheBlastRadius"), A.ScytheBlastRadius, 0, 1000);
	Armory.Number(TEXT("ScythePullSpeed"), A.ScythePullSpeed, 0, 3000);
	Armory.Number(TEXT("HalberdDamagePercent"), A.HalberdDamagePercent, 0, 1000);
	Armory.Integer(TEXT("HalberdThorns"), A.HalberdThorns, 1);
	Armory.Number(TEXT("HalberdStunDuration"), A.HalberdStunDuration, 0, 5);
	Armory.Number(TEXT("SwordProcCoefficient"), A.SwordProc, 0, 1);
	Armory.Number(TEXT("CarbineProcCoefficient"), A.CarbineProc, 0, 1);
	Armory.Number(TEXT("StaffProcCoefficient"), A.StaffProc, 0, 1);
	Armory.Number(TEXT("ScytheProcCoefficient"), A.ScytheProc, 0, 1);
	Armory.Number(TEXT("HalberdProcCoefficient"), A.HalberdProc, 0, 1);
	const FRow Seal{File, TEXT("Relic.ExecutionerSeal")};
	Seal.Number(TEXT("BonusDamagePercent"), Rules.SealBonusPercent);
	Seal.Number(TEXT("BonusDamagePercentPerExtraStack"), Rules.SealBonusPerExtraStack);
	Seal.Number(TEXT("HealthThresholdPercent"), Rules.SealThresholdPercent, 0, 100);
	Seal.Number(TEXT("HealthThresholdPercentPerExtraStack"), Rules.SealThresholdPerExtraStack, 0, 100);
	FRow{File, TEXT("Relic.GlassCrown")}.Number(TEXT("HealthThresholdPercent"), Rules.CrownThresholdPercent, 0, 100);
	const FRow Boot{File, TEXT("Relic.MeteorBoot")};
	Boot.Number(TEXT("MinLandingSpeed"), Rules.BootMinLandingSpeed, 1);
	Boot.Number(TEXT("LaunchSpeed"), Rules.BootLaunchSpeed);
	Boot.Number(TEXT("MaxMomentum"), Rules.BootMaxMomentum, 1, 10);
	const FRow Bell{File, TEXT("Relic.AnchorBell")};
	Bell.Number(TEXT("BarrierAmount"), Rules.BellBarrier);
	Bell.Number(TEXT("BarrierPerExtraStack"), Rules.BellBarrierPerExtraStack);
	const FRow Key{File, TEXT("Relic.HoneyKey")};
	Key.Number(TEXT("BarrierAmount"), Rules.KeyBarrier);
	Key.Number(TEXT("BarrierPerExtraStack"), Rules.KeyBarrierPerExtraStack);
	Key.Number(TEXT("Gold"), Rules.KeyGold);
	Key.Number(TEXT("GoldPerExtraStack"), Rules.KeyGoldPerExtraStack);
	const FRow Comb{File, TEXT("Relic.RiptideComb")};
	Comb.Number(TEXT("DodgeChancePercent"), Rules.CombDodgeChancePercent, 0, 100);
	Comb.Number(TEXT("DodgeDuration"), Rules.CombDodgeDuration, 0, 10);
	Comb.Number(TEXT("DodgeDurationIncreasePercentPerExtraStack"), Rules.CombDodgeGrowthPercent, 0, 500);
	const FRow Ember{File, TEXT("Relic.EmberCore")};
	Ember.Number(TEXT("BurnDamagePercentPerSecond"), Rules.EmberBurnPercent, 0, 1000);
	Ember.Number(TEXT("BurnDamagePercentPerSecondPerExtraStack"), Rules.EmberBurnPerExtraStack, 0, 1000);
	FRow{File, TEXT("Relic.VoltCoil")}.Number(TEXT("OrbReach"), Rules.CoilReach, 100, 5000);
	FRow{File, TEXT("Relic.KingsKite")}.Number(TEXT("LaunchSpeed"), Rules.KiteLaunchSpeed);
	const FRow Lantern{File, TEXT("Relic.SunfireLantern")};
	Lantern.Number(TEXT("DamageTakenPercentPerHit"), Rules.LanternMarkPercent, 0, 100);
	Lantern.Number(TEXT("DamageTakenPercentPerHitPerExtraStack"), Rules.LanternMarkPerExtraStack, 0, 100);
	Lantern.Number(TEXT("MarkDuration"), Rules.LanternMarkDuration, 0, 60);
	const FRow Abacus{File, TEXT("Relic.LuckyAbacus")};
	Abacus.Integer(TEXT("KillsRequired"), Rules.AbacusKills, 1);
	Abacus.Integer(TEXT("MaxTallies"), Rules.AbacusMaxSteps);
	const FRow Quiver{File, TEXT("Relic.TempestQuiver")};
	Quiver.Integer(TEXT("BoltCount"), Rules.QuiverBolts, 1);
	Quiver.Integer(TEXT("BoltsPerExtraStack"), Rules.QuiverBoltsPerExtraStack);
	Quiver.Integer(TEXT("MaxBolts"), Rules.QuiverMaxBolts, 1);
}

void LoadRewardRules(const FConfigFile& Stages, const FConfigFile& Haven)
{
	Rewards = FRewardRules{};
	const FRow Row{Stages, TEXT("Rewards")};
	Row.Number(TEXT("EquipmentChestFraction"), Rewards.EquipmentChestFraction, 0.f, 1.f);
	Row.Number(TEXT("TwinChestFraction"), Rewards.TwinChestFraction, 0.f, 1.f);
	Row.Number(TEXT("CursedChestFraction"), Rewards.CursedChestFraction, 0.f, 1.f);
	Row.Number(TEXT("GambleChestFraction"), Rewards.GambleChestFraction, 0.f, 1.f);
	Row.Number(TEXT("TwinCostPercent"), Rewards.TwinCostPercent, 0.f, 1000.f);
	Row.Number(TEXT("GambleCostPercent"), Rewards.GambleCostPercent, 0.f, 1000.f);
	Row.Number(TEXT("GambleEmptyPercent"), Rewards.GambleEmptyPercent, 0.f, 100.f);
	Row.Number(TEXT("GambleDoublePercent"), Rewards.GambleDoublePercent, 0.f, 100.f);
	Row.Number(TEXT("CursedHealthPercent"), Rewards.CursedHealthPercent, 0.f, 99.f);
	Row.Number(TEXT("SacrificeChancePercent"), Rewards.SacrificeChancePercent, 0.f, 100.f);
	Row.Integer(TEXT("MinChests"), Rewards.MinChests);
	Row.Integer(TEXT("MaxChests"), Rewards.MaxChests);
	Row.Integer(TEXT("Vaults"), Rewards.Vaults);
	Row.Integer(TEXT("MinShrines"), Rewards.MinShrines);
	Row.Integer(TEXT("MaxShrines"), Rewards.MaxShrines);
	Row.Integer(TEXT("ShopsPerStage"), Rewards.ShopsPerStage);
	const TCHAR* Costs[] = {TEXT("ShopCostCommon"), TEXT("ShopCostRare"), TEXT("ShopCostEpic"), TEXT("ShopCostLegendary")};
	static_assert(UE_ARRAY_COUNT(Costs) == UE_ARRAY_COUNT(FRewardRules::ShopCosts));
	for (int32 I = 0; I < UE_ARRAY_COUNT(Costs); ++I) Row.Integer(Costs[I], Rewards.ShopCosts[I]);

	FRow{Haven, TEXT("DuckPower")}.Number(TEXT("StatPercent"), Rewards.StatPercent, 0.f, 100.f);
	const FRow Shop{Haven, TEXT("Shop")};
	const TCHAR* Rarities[] = {TEXT("Common"), TEXT("Rare"), TEXT("Epic"), TEXT("Legendary")};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Rarities); ++I)
	{
		Shop.Integer(*FString::Printf(TEXT("%sCost"), Rarities[I]), Rewards.HavenShopCosts[I]);
		Shop.Integer(*FString::Printf(TEXT("%sItems"), Rarities[I]), Rewards.HavenShopItems[I]);
	}
	const FRow Altar{Haven, TEXT("Altar")};
	Altar.Integer(TEXT("EveryStages"), Rewards.AltarEveryStages, 1);
	Altar.Integer(TEXT("ItemsGiven"), Rewards.AltarItemsGiven, 1);
	Altar.Integer(TEXT("ItemsChosen"), Rewards.AltarItemsChosen, 1);
	const FRow Race{Haven, TEXT("Race")};
	Race.Integer(TEXT("EveryStages"), Rewards.RaceEveryStages, 1);
	Race.Number(TEXT("MaxSeconds"), Rewards.RaceMaxSeconds, 30.f, 3600.f);
	for (int32 I = 0; I < Rewards.Race.Num(); ++I)
	{
		auto& Tier = Rewards.Race[I];
		const FString Prefix = FString::Printf(TEXT("Tier%d."), I + 1);
		Race.Number(Prefix + TEXT("Seconds"), Tier.Seconds, 0.f, 600.f);
		Race.Integer(*(Prefix + TEXT("DuckPower")), Tier.DuckPower);
		Race.Integer(*(Prefix + TEXT("Items")), Tier.Relics);
	}
	Rewards.Race.StableSort([](const auto& A, const auto& B) { return A.Seconds > B.Seconds; });
}

void LoadMinibossRules(const FConfigFile& File)
{
	Minibosses = FMinibossRules{};
	const FRow Row{File, TEXT("Minibosses")};
	Row.Number(TEXT("FirstSeconds"), Minibosses.FirstSeconds, 0.f, 3600.f);
	Row.Number(TEXT("FirstExtraSeconds"), Minibosses.FirstExtraSeconds, 0.f, 3600.f);
	Row.Number(TEXT("MinSeconds"), Minibosses.MinSeconds, 1.f, 3600.f);
	Row.Number(TEXT("MaxSeconds"), Minibosses.MaxSeconds, 1.f, 3600.f);
	Row.Integer(TEXT("MaxAlive"), Minibosses.MaxAlive);
	Row.Integer(TEXT("MaxAliveLater"), Minibosses.MaxAliveLater);
	Row.Integer(TEXT("BigPartyPlayers"), Minibosses.BigPartyPlayers, 1);
	Row.Number(TEXT("EliteFromThreat"), Minibosses.EliteFromThreat);
	Row.Number(TEXT("EliteChancePercent"), Minibosses.EliteChancePercent, 0.f, 100.f);
}

void LoadEventRules(const FConfigFile& File)
{
	Events = FEventRules{};
	const FRow Row{File, TEXT("Events")};
	Row.Number(TEXT("ChancePercent"), Events.ChancePercent, 0.f, 100.f);
	Row.Integer(TEXT("SecondEventFromStage"), Events.SecondEventFromStage, 1);
	Row.Number(TEXT("SecondEventChancePercent"), Events.SecondEventChancePercent, 0.f, 100.f);

	const FRow Trove{File, TEXT("CursedTrove")};
	Trove.Integer(TEXT("Relics"), Events.Trove.Relics, 1);
	Trove.Integer(TEXT("Gold"), Events.Trove.Gold);
	Trove.Number(TEXT("CurseSeconds"), Events.Trove.CurseSeconds, 1.f, 600.f);
	Trove.Number(TEXT("FrailtyHealthPercent"), Events.Trove.FrailtyHealthPercent, 0.f, 90.f);
	Trove.Number(TEXT("FrenzySpeedPercent"), Events.Trove.FrenzySpeedPercent, 0.f, 200.f);
	Trove.Number(TEXT("FrenzyAttackPercent"), Events.Trove.FrenzyAttackPercent, 0.f, 500.f);
	Trove.Number(TEXT("HuntedPackSeconds"), Events.Trove.HuntedPackSeconds, 5.f, 600.f);

	const FRow Rival{File, TEXT("RivalDuck")};
	Rival.Number(TEXT("ArriveSeconds"), Events.Rival.ArriveSeconds, 0.f, 3600.f);
	Rival.Integer(TEXT("ChestsToSteal"), Events.Rival.ChestsToSteal, 1);
	Rival.Number(TEXT("LootSeconds"), Events.Rival.LootSeconds, 0.5f, 60.f);
	Rival.Number(TEXT("EscapeSeconds"), Events.Rival.EscapeSeconds, 1.f, 120.f);
	Rival.Number(TEXT("MaxStaySeconds"), Events.Rival.MaxStaySeconds, 10.f, 3600.f);
	Rival.Number(TEXT("Health"), Events.Rival.Health, 1.f);
	Rival.Number(TEXT("AttackPower"), Events.Rival.AttackPower);
	Rival.Number(TEXT("MoveSpeed"), Events.Rival.MoveSpeed, 180.f, 2000.f);
	Rival.Number(TEXT("DodgeChancePercent"), Events.Rival.DodgeChancePercent, 0.f, 100.f);
	Rival.Integer(TEXT("Relics"), Events.Rival.Relics, 1);
	Rival.Integer(TEXT("Gold"), Events.Rival.Gold);

	const FRow Trial{File, TEXT("Trial")};
	Trial.Number(TEXT("SlaySeconds"), Events.Trial.SlaySeconds, 5.f, 600.f);
	Trial.Integer(TEXT("SlayKills"), Events.Trial.SlayKills, 1);
	Trial.Integer(TEXT("SlayKillsPerPlayer"), Events.Trial.SlayKillsPerPlayer);
	Trial.Number(TEXT("RingRadius"), Events.Trial.RingRadius, 800.f, 3000.f);
	Trial.Integer(TEXT("FeatherCount"), Events.Trial.FeatherCount, 1);
	Trial.Number(TEXT("FeatherStartSeconds"), Events.Trial.FeatherStartSeconds, 0.f, 120.f);
	Trial.Number(TEXT("FeatherPace"), Events.Trial.FeatherPace, 50.f, 2000.f);
	Trial.Integer(TEXT("Relics"), Events.Trial.Relics, 1);
	Trial.Integer(TEXT("Gold"), Events.Trial.Gold);
}

void LoadRelicEffect(const FRow& Row, FDuckRelicProcDefinition& P)
{
	using E = EDuckRelicProcType;
	auto Amount = [&](const TCHAR* Base, const TCHAR* Extra)
	{
		Row.Number(Base, P.BaseMagnitude);
		Row.Number(Extra, P.MagnitudePerExtraStack);
	};
	auto Percent = [&](const TCHAR* Base, const TCHAR* Extra)
	{
		Row.Percent(Base, P.BaseMagnitude, MAX_flt);
		Row.Percent(Extra, P.MagnitudePerExtraStack, MAX_flt);
	};
	Row.Number(TEXT("Cooldown"), P.InternalCooldown);
	Row.Percent(TEXT("CooldownCutPercentPerExtraStack"), P.CooldownCutPerExtraStack);
	if (P.ProcType != E::WindSweep) Row.Number(TEXT("Radius"), P.Radius);
	if (P.ProcType == E::FrostZone || P.ProcType == E::HomingMissiles || P.ProcType == E::ExplosiveNova)
	{
		Row.Percent(TEXT("ChancePercent"), P.BaseProcChance);
		Row.Percent(TEXT("ChancePercentPerExtraStack"), P.ChancePerExtraStack);
	}
	switch (P.ProcType)
	{
	case E::VampiricHeal:
		Amount(TEXT("HealAmount"), TEXT("HealPerExtraStack"));
		break;
	case E::GrantBarrier:
		Amount(TEXT("BarrierAmount"), TEXT("BarrierPerExtraStack"));
		break;
	case E::FrostZone:
		Percent(TEXT("DamagePercentPerSecond"), TEXT("DamagePercentPerSecondPerExtraStack"));
		Row.Number(TEXT("Duration"), P.Duration);
		break;
	case E::ChainLightning:
	case E::ImpactLaunch:
		Percent(TEXT("DamagePercent"), TEXT("DamagePercentPerExtraStack"));
		break;
	case E::ExplosiveNova:
		Row.Number(TEXT("RadiusPerExtraStack"), P.RadiusPerExtraStack);
		Row.Number(TEXT("Duration"), P.Duration, 0.f, 60.f);
		[[fallthrough]];
	case E::HomingMissiles:
	case E::AirRebound:
	case E::RearStrike:
	case E::OpeningStrike:
		Percent(TEXT("DamagePercent"), TEXT("DamagePercentPerExtraStack"));
		break;
	case E::HoneyHeal:
		Percent(TEXT("MissingHealthHealPercent"), TEXT("MissingHealthHealPercentPerExtraStack"));
		break;
	case E::Undertow:
		Amount(TEXT("StunDuration"), TEXT("StunDurationPerExtraStack"));
		break;
	case E::LastGleam:
		Amount(TEXT("InvulnerabilityDuration"), TEXT("InvulnerabilityDurationPerExtraStack"));
		break;
	case E::WindSweep:
		Amount(TEXT("Radius"), TEXT("RadiusPerExtraStack"));
		break;
	case E::KillTally:
		Amount(TEXT("AttackPower"), TEXT("AttackPowerPerExtraStack"));
		break;
	case E::ReelIn:
		Amount(TEXT("PullSpeed"), TEXT("PullSpeedPerExtraStack"));
		break;
	default: break;
	}
}

const TCHAR* BossSection(int32 Stage)
{
	const TCHAR* Sections[] = {TEXT("Boss.Sorrel"), TEXT("Boss.GlacierRook"), TEXT("Boss.Eclipse"), TEXT("Boss.Caldera"), TEXT("Boss.Malcor")};
	static_assert(UE_ARRAY_COUNT(Sections) == DuckCampaign::Length);
	return Sections[DuckCampaign::Stage(Stage) - 1];
}
}

TConstArrayView<FName> StageEnemies(int32 StageIndex)
{
	if (StageRosters.IsEmpty()) return {};
	return StageRosters[(FMath::Max(1, StageIndex) - 1) % StageRosters.Num()];
}

TConstArrayView<FName> StageMinibosses(int32 StageIndex)
{
	if (StageMinibossRosters.IsEmpty()) return {};
	return StageMinibossRosters[(FMath::Max(1, StageIndex) - 1) % StageMinibossRosters.Num()];
}

const FMinibossRules& MinibossRules()
{
	return Minibosses;
}

const FRelicRules& RelicRules()
{
	return Rules;
}

const FRewardRules& RewardRules()
{
	return Rewards;
}

const FEventRules& EventRules()
{
	return Events;
}

void Apply(const UDuckContentRegistry& Registry)
{
	const auto Stages = Read(TEXT("Stages.ini"));
	LoadStageRosters(Registry, *Stages);
	LoadMinibossRules(*Stages);
	LoadRewardRules(*Stages, *Read(TEXT("Haven.ini")));
	LoadEventRules(*Read(TEXT("Events.ini")));
	const auto Characters = Read(TEXT("Characters.ini"));
	const auto Equipment = Read(TEXT("Relics.ini"));
	LoadRelicRules(*Equipment);
	EnemyConfig = Read(TEXT("Enemies.ini"));
	for (auto* C : Registry.GetAllClasses())
	{
		FRow Row{*Characters, TEXT("Character.") + C->ClassId.ToString(), C};
		Row.Text(TEXT("DisplayName"), C->DisplayName);
		Row.Text(TEXT("RoleTitle"), C->RoleTitle);
		Row.Text(TEXT("Description"), C->Description);
		Row.Number(TEXT("BaseMaxHealth"), C->BaseMaxHealth, 1);
		Row.Number(TEXT("BaseMaxBarrier"), C->BaseMaxShield);
		Row.Number(TEXT("BaseAttackPower"), C->BaseAttackPower);
		Row.Number(TEXT("BaseAttackSpeed"), C->BaseAttackSpeed, .01f);
		Row.Number(TEXT("BaseCritChance"), C->BaseCritChance, 0, 1);
		Row.Number(TEXT("BaseMoveSpeed"), C->BaseMoveSpeed, 1);
		Row.Number(TEXT("BaseBonusJumps"), C->BaseBonusJumps);
		Row.Number(TEXT("CharacterScale"), C->CharacterScale, .01f);
	}
	for (auto* E : Registry.GetAllEnemies())
	{
		FRow Row{*EnemyConfig, TEXT("Enemy.") + E->EnemyId.ToString(), E};
		Row.Text(TEXT("DisplayName"), E->DisplayName);
		Row.Text(TEXT("Description"), E->Description);
		Row.Number(TEXT("MinThreatLevel"), E->MinThreatLevel);
		Row.Number(TEXT("DirectorCreditCost"), E->DirectorCreditCost, .01f);
		Row.Number(TEXT("SpawnWeight"), E->SpawnWeight);
		Row.Number(TEXT("BaseHealth"), E->BaseHealth, 1);
		Row.Number(TEXT("BaseAttackPower"), E->BaseAttackPower);
		Row.Number(TEXT("MoveSpeed"), E->MoveSpeed);
		Row.Number(TEXT("AttackRange"), E->AttackRange);
		Row.Number(TEXT("AttackCooldown"), E->AttackCooldown, .01f);
		Row.Integer(TEXT("GoldReward"), E->GoldReward);
		Row.Number(TEXT("RelicDropChance"), E->RelicDropChance, 0, 1);
		Row.Number(TEXT("Scale"), E->Scale, .01f);
	}
	for (auto* I : Registry.GetAllItems())
	{
		FRow Row{*Equipment, TEXT("Equipment.") + I->ItemId.ToString(), I};
		Row.Text(TEXT("DisplayName"), I->DisplayName);
		Row.Text(TEXT("Description"), I->Description);
		Row.Rarity(I->Rarity);
		Row.Integer(TEXT("GoldValue"), I->GoldValue);
		Row.Integer(TEXT("MaxStack"), I->MaxStack, 1);
		Row.Bonus(TEXT("Equip"), I->EquipStatBonus);
		Row.Bonus(TEXT("Upgrade"), I->PerUpgradeLevelBonus);
		Row.Bonus(TEXT("Buff"), I->ConsumableTempBuff);
		Row.Number(TEXT("ActiveCooldown"), I->ActiveCooldown);
		Row.Number(TEXT("ActiveEffectRadius"), I->ActiveEffectRadius);
		Row.Number(TEXT("ActiveEffectMagnitude"), I->ActiveEffectMagnitude);
		Row.Number(TEXT("ActiveProcCoefficient"), I->ActiveProcCoefficient, 0.f, 1.f);
		Row.Number(TEXT("ConsumableHealAmount"), I->ConsumableHealAmount);
		Row.Number(TEXT("ConsumableBarrierAmount"), I->ConsumableShieldAmount);
		Row.Number(TEXT("ConsumableBuffDuration"), I->ConsumableBuffDuration, .01f);
	}
	for (auto* R : Registry.GetAllRelics())
	{
		FRow Row{*Equipment, TEXT("Relic.") + R->RelicId.ToString(), R};
		Row.Text(TEXT("DisplayName"), R->DisplayName);
		Row.Text(TEXT("Description"), R->Description);
		Row.Rarity(R->Rarity);
		if (Equipment->FindSection(Row.Section))
		{
			// Reset Synergy to clean defaults before INI load so removed keys never leave stale values; keep PIE undo on the whole struct.
			FDuckSynergyContrib Syn{};
			const FRow SynRow{*Equipment, Row.Section};
			SynRow.Integer(TEXT("Synergy.WaveHitsRequired"), Syn.WaveHitsRequired);
			SynRow.Integer(TEXT("Synergy.WaveCount"), Syn.WaveCount);
			SynRow.Number(TEXT("Synergy.WaveCountPerExtraStack"), Syn.WaveCountPerExtraStack);
			SynRow.Percent(TEXT("Synergy.WaveDamagePercent"), Syn.WaveDamage, 500.f);
			SynRow.Percent(TEXT("Synergy.DamagePercentPerExtraStack"), Syn.DamagePerExtraStack, 500.f);
			SynRow.Integer(TEXT("Synergy.DashCount"), Syn.DashCount);
			SynRow.Number(TEXT("Synergy.DashCountPerExtraStack"), Syn.DashCountPerExtraStack);
			SynRow.Percent(TEXT("Synergy.DashDamagePercent"), Syn.DashDamage, 500.f);
			SynRow.Integer(TEXT("Synergy.OrbitalCount"), Syn.OrbitalCount);
			SynRow.Number(TEXT("Synergy.OrbitalCountPerExtraStack"), Syn.OrbitalCountPerExtraStack);
			SynRow.Integer(TEXT("Synergy.OrbitalLaunchOnCrit"), Syn.OrbitalLaunchOnCrit);
			SynRow.Percent(TEXT("Synergy.OrbitalDamagePercent"), Syn.OrbitalDamage, 500.f);
			SynRow.Integer(TEXT("Synergy.TriggerVolleyCount"), Syn.TriggerVolleyCount);
			SynRow.Number(TEXT("Synergy.TriggerVolleyPerExtraStack"), Syn.TriggerVolleyPerExtraStack);
			SynRow.Percent(TEXT("Synergy.TriggerDamagePercent"), Syn.TriggerDamage, 500.f);
			SynRow.Number(TEXT("Synergy.Pierce"), Syn.Pierce);
			SynRow.Number(TEXT("Synergy.PiercePerExtraStack"), Syn.PiercePerExtraStack);
			SynRow.Number(TEXT("Synergy.Bounces"), Syn.Bounces);
			SynRow.Number(TEXT("Synergy.BouncesPerExtraStack"), Syn.BouncesPerExtraStack);
			SynRow.Number(TEXT("Synergy.Splits"), Syn.Splits);
			SynRow.Number(TEXT("Synergy.SplitsPerExtraStack"), Syn.SplitsPerExtraStack);
			SynRow.Percent(TEXT("Synergy.SplitDamagePercent"), Syn.SplitDamage, 500.f);
			SynRow.Percent(TEXT("Synergy.SplitDamagePercentPerExtraStack"), Syn.SplitDamagePerExtraStack, 500.f);
			SynRow.Number(TEXT("Synergy.Homing"), Syn.Homing);
			SynRow.Number(TEXT("Synergy.HomingPerExtraStack"), Syn.HomingPerExtraStack);
			SynRow.Percent(TEXT("Synergy.SizePercent"), Syn.SizeBonus, 500.f);
			SynRow.Percent(TEXT("Synergy.SizePercentPerExtraStack"), Syn.SizeBonusPerExtraStack, 500.f);
			SynRow.Percent(TEXT("Synergy.SpeedPercent"), Syn.SpeedBonus, 500.f);
			SynRow.Percent(TEXT("Synergy.SpeedPercentPerExtraStack"), Syn.SpeedBonusPerExtraStack, 500.f);
			SynRow.Number(TEXT("Synergy.BlastRadius"), Syn.BlastRadius);
			SynRow.Number(TEXT("Synergy.BlastRadiusPerExtraStack"), Syn.BlastRadiusPerExtraStack);
			SynRow.Number(TEXT("Synergy.SlowDuration"), Syn.SlowDuration, 0.f, 10.f);
			SynRow.Percent(TEXT("Synergy.SlowPercent"), Syn.Slow);
			SynRow.Percent(TEXT("Synergy.SlowPercentPerExtraStack"), Syn.SlowPerExtraStack);
			SynRow.Percent(TEXT("Synergy.WeaponShotPercent"), Syn.WeaponShot, 500.f);
			SynRow.Percent(TEXT("Synergy.WeaponShotPercentPerExtraStack"), Syn.WeaponShotPerExtraStack, 500.f);
			SynRow.Percent(TEXT("RelicDamagePercent"), Syn.RelicDamage, 500.f);
			SynRow.Percent(TEXT("RelicDamagePercentPerExtraStack"), Syn.RelicDamagePerExtraStack, 500.f);
			SynRow.Percent(TEXT("BigFoeDamagePercent"), Syn.BigFoeDamage, 500.f);
			SynRow.Percent(TEXT("BigFoeDamagePercentPerExtraStack"), Syn.BigFoeDamagePerExtraStack, 500.f);
			SynRow.Percent(TEXT("JumpHeightPercent"), Syn.JumpHeight);
			SynRow.Percent(TEXT("JumpHeightPercentPerExtraStack"), Syn.JumpHeightPerExtraStack);
			SynRow.Percent(TEXT("EffectDurationPercent"), Syn.EffectDuration, 500.f);
			SynRow.Percent(TEXT("EffectDurationPercentPerExtraStack"), Syn.EffectDurationPerExtraStack, 500.f);
			SynRow.Percent(TEXT("AreaPercent"), Syn.Area, 500.f);
			SynRow.Percent(TEXT("AreaPercentPerExtraStack"), Syn.AreaPerExtraStack, 500.f);
			SynRow.Percent(TEXT("HealthRegenPercent"), Syn.Regen, 1000.f);
			SynRow.Percent(TEXT("HealthRegenPercentPerExtraStack"), Syn.RegenPerExtraStack, 1000.f);
			SynRow.Percent(TEXT("HealingReceivedPercent"), Syn.Healing, 1000.f);
			SynRow.Percent(TEXT("HealingReceivedPercentPerExtraStack"), Syn.HealingPerExtraStack, 1000.f);
			SynRow.Percent(TEXT("AbilityCooldownCutPercent"), Syn.AbilityCooldownCut);
			SynRow.Percent(TEXT("MoveSpeedPercentOfBase"), Syn.BaseMoveSpeed);
			SynRow.Percent(TEXT("CritDamagePercentOfBase"), Syn.BaseCritDamage, 500.f);
			SynRow.Number(TEXT("ProcCoefficient"), Syn.ProcCoefficient, 0.f, 1.f);
			Row.Set(R->Synergy, Syn);
			// Reset PassiveStatBonus to clean defaults before INI load so removed keys never leave stale asset stats; keep PIE undo on the whole struct.
			FDuckStatBonus Stats{};
			const FRow StatRow{*Equipment, Row.Section};
			StatRow.Percent(TEXT("CooldownReductionPercent"), Stats.CooldownReduction);
			StatRow.Number(TEXT("MaxHealth"), Stats.MaxHealth);
			StatRow.Percent(TEXT("CritChancePercent"), Stats.CritChance);
			StatRow.Percent(TEXT("OutgoingDamagePercent"), Stats.DamageBonus, MAX_flt);
			StatRow.Percent(TEXT("AttackSpeedPercent"), Stats.AttackSpeed, MAX_flt);
			StatRow.Percent(TEXT("BonusGoldPercent"), Stats.GoldMultiplier, MAX_flt);
			StatRow.Number(TEXT("AirJumps"), Stats.BonusJumps);
			StatRow.Number(TEXT("MoveSpeed"), Stats.MoveSpeed);
			Row.Set(R->PassiveStatBonus, Stats);
		}
		// Each current relic has at most one trigger. Keep PIE undo on the whole array.
		if (!R->Procs.IsEmpty())
		{
			auto Procs = R->Procs;
			LoadRelicEffect(FRow{*Equipment, Row.Section}, Procs[0]);
			Row.Set(R->Procs, Procs);
		}
	}
	for (auto* R : Registry.GetSacrifices())
	{
		const FRow Row{*Equipment, TEXT("Relic.") + R->RelicId.ToString(), R};
		Row.Text(TEXT("DisplayName"), R->DisplayName);
		Row.Text(TEXT("Description"), R->Description);
	}
	UE_LOG(LogTemp, Display, TEXT("DuckBalance: loaded Config/Balance for %d characters, %d enemies, %d equipment entries, %d relics."),
		Registry.GetAllClasses().Num(), Registry.GetAllEnemies().Num(), Registry.GetAllItems().Num(), Registry.GetAllRelics().Num());
}

float BossValue(int32 StageIndex, const TCHAR* Key, float Default)
{
	if (EnemyConfig)
	{
		FRow Row{*EnemyConfig, BossSection(StageIndex)};
		Row.Number(Key, Default, FCString::Strcmp(Key, TEXT("BaseHealth")) == 0 ? 1.f : 0.f);
	}
	return Default;
}

FString BossText(int32 StageIndex, const TCHAR* Key, const FString& Default)
{
	FString Value;
	return EnemyConfig && EnemyConfig->GetString(BossSection(StageIndex), Key, Value) && !Value.IsEmpty() ? Value : Default;
}

#if WITH_EDITOR
void RestoreEditorValues()
{
	for (int32 i = Undo.Num() - 1; i >= 0; --i) Undo[i]();
	Undo.Reset();
	EnemyConfig.Reset();
	Rules = FRelicRules{};
	Rewards = FRewardRules{};
	Events = FEventRules{};
	Minibosses = FMinibossRules{};
	StageRosters.Reset();
	StageMinibossRosters.Reset();
}
#endif
}
