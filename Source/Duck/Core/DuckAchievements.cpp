#include "Core/DuckAchievements.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"

namespace DuckAchievements
{
	static TArray<FDuckAchievementDef> Build()
	{
		using F = EDuckFeat;
		TArray<FDuckAchievementDef> List =
		{
			{ "Aegis_Rook", TEXT("Cold Iron"), TEXT("Defeat the Glacier Rook as Ironbeak."), F::DefeatCommander, 2, 1, "Aegis", "Aegis_Frostforged" },
			{ "Aegis_Chests", TEXT("Salvage Rights"), TEXT("Open 18 chests in one run as Ironbeak."), F::RunChests, 0, 18, "Aegis", "Aegis_DeepDiver" },
			{ "Aegis_Crown", TEXT("Unmoved"), TEXT("Defeat Malcor, the Crow King, as Ironbeak."), F::DefeatCommander, 5, 1, "Aegis", "Aegis_CalderaTitan" },
			{ "Strider_Crits", TEXT("Dead Eye"), TEXT("Land 250 critical hits in one run as Ricochet."), F::RunCrits, 0, 250, "Strider", "Strider_HighNoon" },
			{ "Strider_Gold", TEXT("Finders Keepers"), TEXT("Carry 1,500 gold at once as Ricochet."), F::GoldHeld, 0, 1500, "Strider", "Strider_Corsair" },
			{ "Strider_Crown", TEXT("Longest Shot"), TEXT("Defeat Malcor, the Crow King, as Ricochet."), F::DefeatCommander, 5, 1, "Strider", "Strider_StarMarshal" },
			{ "PyreSeer_Veil", TEXT("Second Light"), TEXT("Defeat the Veil of the Eclipse as Solaris."), F::DefeatCommander, 3, 1, "PyreSeer", "PyreSeer_MoonOracle" },
			{ "PyreSeer_Multi", TEXT("High Tide"), TEXT("Slay 10 enemies within 4 seconds as Solaris."), F::MultiKill, 0, 10, "PyreSeer", "PyreSeer_Tidecaller" },
			{ "PyreSeer_Crown", TEXT("Long Live the Dark"), TEXT("Defeat Malcor, the Crow King, as Solaris."), F::DefeatCommander, 5, 1, "PyreSeer", "PyreSeer_EclipseSovereign" },
			{ "UmbraBlade_Elites", TEXT("Bigger Demons"), TEXT("Slay 15 elite enemies in one run as Vex."), F::RunElites, 0, 15, "UmbraBlade", "UmbraBlade_CrimsonOni" },
			{ "UmbraBlade_Flawless", TEXT("No Footprints"), TEXT("Defeat any commander without losing health as Vex. Barrier may break."), F::FlawlessCommander, 0, 1, "UmbraBlade", "UmbraBlade_SnowFox" },
			{ "UmbraBlade_Crown", TEXT("The Toll"), TEXT("Defeat Malcor, the Crow King, as Vex."), F::DefeatCommander, 5, 1, "UmbraBlade", "UmbraBlade_GildedReaper" },
			{ "VerdantWarden_Relics", TEXT("Bumper Crop"), TEXT("Carry 12 different relics at once as Bramble."), F::RunRelicKinds, 0, 12, "VerdantWarden", "VerdantWarden_HarvestKing" },
			{ "VerdantWarden_Kills", TEXT("The Swarm"), TEXT("Slay 300 enemies in one run as Bramble."), F::RunKills, 0, 300, "VerdantWarden", "VerdantWarden_HiveKeeper" },
			{ "VerdantWarden_Crown", TEXT("Deep Roots"), TEXT("Defeat Malcor, the Crow King, as Bramble."), F::DefeatCommander, 5, 1, "VerdantWarden", "VerdantWarden_ElderBlossom" },
			{ "FirstCommander", TEXT("First Feather"), TEXT("Defeat Sorrel, the Nine-Tailed Fox."), F::DefeatCommander, 1, 1 },
			{ "Haven", TEXT("Still Waters"), TEXT("Reach Duck Haven."), F::VisitHaven, 0, 1 },
			{ "Party", TEXT("Birds of a Feather"), TEXT("Defeat a commander in a party of two or more."), F::PartyCommander, 0, 1 },
			{ "Loop", TEXT("Again, From the Top"), TEXT("Reach stage six in one run."), F::ReachStage, 0, 6 },
			{ "Curious", TEXT("Magpie"), TEXT("Discover 15 different relics."), F::RelicsDiscovered, 0, 15 },
			{ "Curator", TEXT("Curator"), TEXT("Discover 30 different relics."), F::RelicsDiscovered, 0, 30 },
		};
		FConfigFile Tuning;
		Tuning.Read(FPaths::ProjectConfigDir() / TEXT("Balance/Achievements.ini"));
		for (FDuckAchievementDef& Def : List)
		{
			const int32 Default = Def.Target;
			int32 Target = 0;
			if (!Tuning.GetInt(TEXT("Targets"), *Def.Id.ToString(), Target) || Target <= 0 || Target == Default) continue;
			Def.Target = Target;
			// Descriptions carry the number, so keep the text true.
			Def.Description.ReplaceInline(*FText::AsNumber(Default).ToString(), *FText::AsNumber(Target).ToString());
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
}
