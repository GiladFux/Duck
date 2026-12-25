#include "Core/DuckSkins.h"

FString FDuckSkinDef::GetMeshPath() const
{
	const FString Name = (IsDefault() ? TEXT("SM_DuckHero_") : TEXT("SM_DuckSkin_")) + SkinId.ToString();
	return FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), *Name, *Name);
}

FString FDuckSkinDef::GetPortraitPath() const
{
	const FString Name = (IsDefault() ? TEXT("T_UI_Portrait_") : TEXT("T_UI_Skin_")) + SkinId.ToString();
	return FString::Printf(TEXT("/Game/Duck/Textures/UI/%s.%s"), *Name, *Name);
}

namespace DuckSkins
{
	static FLinearColor Hex(const TCHAR* Code) { return FLinearColor::FromSRGBColor(FColor::FromHex(Code)); }

	const TArray<FDuckSkinDef>& GetAll()
	{
		using R = EDuckRarity;
		static const TArray<FDuckSkinDef> Skins =
		{
			{ "Aegis", "Aegis", TEXT("Ironbeak"), TEXT("Factory paint, field-tested dents."), R::Common, NAME_None, Hex(TEXT("D8921C")), Hex(TEXT("06D4FF")) },
			{ "Aegis_Frostforged", "Aegis", TEXT("Frostforged"), TEXT("Quenched in the Mire, and never quite thawed."), R::Rare, "Aegis_Rook", Hex(TEXT("7FC4E8")), Hex(TEXT("BFF4FF")) },
			{ "Aegis_DeepDiver", "Aegis", TEXT("Deep Diver"), TEXT("Brass, bolts and one very long breath."), R::Epic, "Aegis_Chests", Hex(TEXT("B9782F")), Hex(TEXT("4FF0C0")) },
			{ "Aegis_CalderaTitan", "Aegis", TEXT("Caldera Titan"), TEXT("The mountain lost the argument. He kept its heart."), R::Legendary, "Aegis_Crown", Hex(TEXT("2B2024")), Hex(TEXT("FF5A14")) },

			{ "Strider", "Strider", TEXT("Ricochet"), TEXT("Wanted in five realms, seen in none."), R::Common, NAME_None, Hex(TEXT("2A5163")), Hex(TEXT("FFB070")) },
			{ "Strider_HighNoon", "Strider", TEXT("High Noon"), TEXT("The badge is real. The confession was not."), R::Rare, "Strider_Crits", Hex(TEXT("A33B2C")), Hex(TEXT("FFD36A")) },
			{ "Strider_Corsair", "Strider", TEXT("Black Corsair"), TEXT("Every sea is an ocean of bread, if you steal boldly."), R::Epic, "Strider_Gold", Hex(TEXT("1F2C4A")), Hex(TEXT("F0C24A")) },
			{ "Strider_StarMarshal", "Strider", TEXT("Star Marshal"), TEXT("Jurisdiction: everything above the clouds."), R::Legendary, "Strider_Crown", Hex(TEXT("E6E9F2")), Hex(TEXT("5AD1FF")) },

			{ "PyreSeer", "PyreSeer", TEXT("Solaris"), TEXT("He stared at the sun. The sun looked away."), R::Common, NAME_None, Hex(TEXT("6B1F3F")), Hex(TEXT("FFC04A")) },
			{ "PyreSeer_MoonOracle", "PyreSeer", TEXT("Moon Oracle"), TEXT("The same prophecy, told quietly."), R::Rare, "PyreSeer_Veil", Hex(TEXT("3A4C8C")), Hex(TEXT("DCE8FF")) },
			{ "PyreSeer_Tidecaller", "PyreSeer", TEXT("Tidecaller"), TEXT("The pond remembers who feeds it."), R::Epic, "PyreSeer_Multi", Hex(TEXT("157A80")), Hex(TEXT("FF8F7A")) },
			{ "PyreSeer_EclipseSovereign", "PyreSeer", TEXT("Eclipse Sovereign"), TEXT("Crowned in the minute the sky went out."), R::Legendary, "PyreSeer_Crown", Hex(TEXT("17131F")), Hex(TEXT("FF4D3A")) },

			{ "UmbraBlade", "UmbraBlade", TEXT("Vex"), TEXT("The shadow arrived first. It usually does."), R::Common, NAME_None, Hex(TEXT("3A2A5C")), Hex(TEXT("C98BFF")) },
			{ "UmbraBlade_CrimsonOni", "UmbraBlade", TEXT("Crimson Oni"), TEXT("Festival mask. Not a festival."), R::Rare, "UmbraBlade_Elites", Hex(TEXT("9E1F28")), Hex(TEXT("FF6A4A")) },
			{ "UmbraBlade_SnowFox", "UmbraBlade", TEXT("Snow Fox"), TEXT("Nine tails, no footprints."), R::Epic, "UmbraBlade_Flawless", Hex(TEXT("E9EEF6")), Hex(TEXT("6FD0FF")) },
			{ "UmbraBlade_GildedReaper", "UmbraBlade", TEXT("Gilded Reaper"), TEXT("Even kings pay the ferryman. He takes gold."), R::Legendary, "UmbraBlade_Crown", Hex(TEXT("D9A63A")), Hex(TEXT("5CFFC8")) },

			{ "VerdantWarden", "VerdantWarden", TEXT("Bramble"), TEXT("Do not eat the hat."), R::Common, NAME_None, Hex(TEXT("2F6B3C")), Hex(TEXT("7CFF9A")) },
			{ "VerdantWarden_HarvestKing", "VerdantWarden", TEXT("Harvest King"), TEXT("Plump, patient and full of candles."), R::Rare, "VerdantWarden_Relics", Hex(TEXT("D06A1E")), Hex(TEXT("FFC24A")) },
			{ "VerdantWarden_HiveKeeper", "VerdantWarden", TEXT("Hive Keeper"), TEXT("Forty thousand friends, one short temper."), R::Epic, "VerdantWarden_Kills", Hex(TEXT("E0A21F")), Hex(TEXT("FFD75A")) },
			{ "VerdantWarden_ElderBlossom", "VerdantWarden", TEXT("Elder Blossom"), TEXT("He planted himself once. It took."), R::Legendary, "VerdantWarden_Crown", Hex(TEXT("F29AB8")), Hex(TEXT("FFD9E8")) },
		};
		return Skins;
	}

	const FDuckSkinDef* Find(FName SkinId)
	{
		return GetAll().FindByPredicate([SkinId](const FDuckSkinDef& Skin) { return Skin.SkinId == SkinId; });
	}

	TArray<const FDuckSkinDef*> GetForClass(FName ClassId)
	{
		TArray<const FDuckSkinDef*> Result;
		for (const FDuckSkinDef& Skin : GetAll()) if (Skin.ClassId == ClassId) Result.Add(&Skin);
		return Result;
	}

	const FDuckSkinDef* Resolve(FName ClassId, FName SkinId)
	{
		const FDuckSkinDef* Skin = Find(SkinId);
		return Skin && Skin->ClassId == ClassId ? Skin : Find(ClassId);
	}
}
