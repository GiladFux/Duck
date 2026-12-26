#include "Core/DuckAchievements.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"

namespace DuckAchievements
{
	static TArray<FDuckAchievementDef> Build()
	{
		using F = EDuckFeat;
		// Id, name, description, feat, param, target, per run, champion, skin
		TArray<FDuckAchievementDef> List =
		{
			{ "Aegis_Rook", TEXT("Cold Iron"), TEXT("Defeat the Glacier Rook {0} times in total as Ironbeak."), F::DefeatCommander, 2, 3, 0, "Aegis", "Aegis_Frostforged" },
			{ "Aegis_Chests", TEXT("Salvage Rights"), TEXT("Open {0} chests in total as Ironbeak."), F::Chests, 0, 500, 0, "Aegis", "Aegis_DeepDiver" },
			{ "Aegis_Crown", TEXT("Unmoved"), TEXT("Defeat Malcor on Hard {0} times in total as Ironbeak."), F::HardCommander, 5, 5, 0, "Aegis", "Aegis_CalderaTitan" },
			{ "Strider_Crits", TEXT("Dead Eye"), TEXT("Land {1} critical hits in one run, in {0} different runs as Ricochet."), F::Crits, 0, 3, 600, "Strider", "Strider_HighNoon" },
			{ "Strider_Gold", TEXT("Finders Keepers"), TEXT("Earn {0} gold in total as Ricochet."), F::GoldEarned, 0, 400000, 0, "Strider", "Strider_Corsair" },
			{ "Strider_Crown", TEXT("Longest Shot"), TEXT("Defeat {0} commanders on Hard in total as Ricochet."), F::HardCommander, 0, 25, 0, "Strider", "Strider_StarMarshal" },
			{ "PyreSeer_Veil", TEXT("Second Light"), TEXT("Defeat the Veil of the Eclipse {0} times in total as Solaris."), F::DefeatCommander, 3, 3, 0, "PyreSeer", "PyreSeer_MoonOracle" },
			{ "PyreSeer_Multi", TEXT("High Tide"), TEXT("Slay {1} enemies within 4 seconds, in {0} different runs as Solaris."), F::MultiKill, 0, 6, 10, "PyreSeer", "PyreSeer_Tidecaller" },
			{ "PyreSeer_Crown", TEXT("Long Live the Dark"), TEXT("Defeat Malcor at stage ten or later {0} times in total as Solaris."), F::LoopCommander, 5, 3, 0, "PyreSeer", "PyreSeer_EclipseSovereign" },
			{ "UmbraBlade_Elites", TEXT("Bigger Demons"), TEXT("Defeat {0} minibosses in total as Vex."), F::Minibosses, 0, 30, 0, "UmbraBlade", "UmbraBlade_CrimsonOni" },
			{ "UmbraBlade_Flawless", TEXT("No Footprints"), TEXT("Defeat {0} commanders in total as Vex, losing no health, only barrier."), F::FlawlessCommander, 0, 10, 0, "UmbraBlade", "UmbraBlade_SnowFox" },
			{ "UmbraBlade_Crown", TEXT("The Toll"), TEXT("Defeat Malcor, the Crow King, {0} times in total as Vex."), F::DefeatCommander, 5, 10, 0, "UmbraBlade", "UmbraBlade_GildedReaper" },
			{ "VerdantWarden_Relics", TEXT("Bumper Crop"), TEXT("Collect {1} different relics in one run, in {0} different runs as Bramble."), F::RelicKinds, 0, 3, 20, "VerdantWarden", "VerdantWarden_HarvestKing" },
			{ "VerdantWarden_Kills", TEXT("The Swarm"), TEXT("Slay {0} enemies in total as Bramble."), F::Kills, 0, 3000, 0, "VerdantWarden", "VerdantWarden_HiveKeeper" },
			{ "VerdantWarden_Crown", TEXT("Deep Roots"), TEXT("Defeat {0} commanders in total as Bramble."), F::DefeatCommander, 0, 50, 0, "VerdantWarden", "VerdantWarden_ElderBlossom" },
			{ "FirstCommander", TEXT("First Feather"), TEXT("Defeat Sorrel, the Nine-Tailed Fox, {0} times in total."), F::DefeatCommander, 1, 10 },
			{ "Haven", TEXT("Still Waters"), TEXT("Visit Duck Haven {0} times in total."), F::VisitHaven, 0, 25 },
			{ "Party", TEXT("Birds of a Feather"), TEXT("Defeat {0} commanders in total in a party of two or more."), F::PartyCommander, 0, 20 },
			{ "Loop", TEXT("Again, From the Top"), TEXT("Reach stage {0} in one run."), F::ReachStage, 0, 11 },
			{ "Curious", TEXT("Magpie"), TEXT("Open {0} chests in total with any champion."), F::Chests, 0, 1000 },
			{ "Curator", TEXT("Curator"), TEXT("Collect {1} different relics in one run, in {0} different runs."), F::RelicKinds, 0, 10, 25 },
		};
		FConfigFile Tuning;
		Tuning.Read(FPaths::ProjectConfigDir() / TEXT("Balance/Achievements.ini"));
		for (FDuckAchievementDef& Def : List)
		{
			int32 Amount = 0;
			if (Tuning.GetInt(TEXT("Targets"), *Def.Id.ToString(), Amount) && Amount > 0) Def.Target = Amount;
			if (Def.PerRun > 0 && Tuning.GetInt(TEXT("PerRun"), *Def.Id.ToString(), Amount) && Amount > 0) Def.PerRun = Amount;
			// Descriptions carry the numbers, so they are always true.
			Def.Description = FString::Format(*Def.Description, { FText::AsNumber(Def.Target).ToString(), FText::AsNumber(Def.PerRun).ToString() });
		}
		return List;
	}

	const TArray<FDuckAchievementDef>& GetAll()
	{
		static const TArray<FDuckAchievementDef> List = Build();
		return List;
	}

	const FDuckAchievementDef* Find(FName Id)
	{
		return GetAll().FindByPredicate([Id](const FDuckAchievementDef& Def) { return Def.Id == Id; });
	}

	bool IsTotal(EDuckFeat Feat) { return Feat < EDuckFeat::ReachStage; }

	FString GetScope(const FDuckAchievementDef& Def)
	{
		return Def.PerRun > 0 ? TEXT("Counts different runs") : IsTotal(Def.Feat) ? TEXT("Counts across all runs") : TEXT("Best in one run");
	}

	int32 GetNormalRunMax(EDuckFeat Feat, int32 Param)
	{
		switch (Feat)
		{
		case EDuckFeat::DefeatCommander:
		case EDuckFeat::FlawlessCommander:
		case EDuckFeat::HardCommander:
		case EDuckFeat::PartyCommander: return Param ? 1 : 5;
		case EDuckFeat::LoopCommander: return 0;
		case EDuckFeat::RunsFinished: return 1;
		case EDuckFeat::VisitHaven: return 5;
		case EDuckFeat::ReachStage: return 6;	// Walking on after Malcor
		case EDuckFeat::Kills: return 1350;
		case EDuckFeat::Elites: return 440;
		case EDuckFeat::Minibosses: return 25;
		case EDuckFeat::Chests: return 130;
		case EDuckFeat::GoldEarned: return 260000;
		default: return MAX_int32;	// No known limit, so only a number of runs will do
		}
	}
}
