#include "UI/DuckHUD.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Boss/DuckBossPortal.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "EngineUtils.h"

namespace DuckHudHelpers
{
	static TArray<FString> ExtractStatChips(const FDuckStatBonus& Bonus, int32 MaxChips = 3)
	{
		TArray<FString> Parts;
		if (FMath::Abs(Bonus.AttackPower) >= 0.5f)         Parts.Add(FString::Printf(TEXT("+%.0f ATK"), Bonus.AttackPower));
		if (FMath::Abs(Bonus.AttackSpeed) >= 0.01f)        Parts.Add(FString::Printf(TEXT("+%.0f%% SPD"), Bonus.AttackSpeed * 100.f));
		if (FMath::Abs(Bonus.CritChance) >= 0.005f)        Parts.Add(FString::Printf(TEXT("+%.0f%% CRIT"), Bonus.CritChance * 100.f));
		if (FMath::Abs(Bonus.CritMultiplier) >= 0.01f)     Parts.Add(FString::Printf(TEXT("+%.0f%% CDMG"), Bonus.CritMultiplier * 100.f));
		if (FMath::Abs(Bonus.MaxHealth) >= 0.5f)           Parts.Add(FString::Printf(TEXT("+%.0f HP"), Bonus.MaxHealth));
		if (FMath::Abs(Bonus.MaxShield) >= 0.5f)           Parts.Add(FString::Printf(TEXT("+%.0f SHD"), Bonus.MaxShield));
		if (FMath::Abs(Bonus.Armor) >= 0.5f)               Parts.Add(FString::Printf(TEXT("+%.0f ARM"), Bonus.Armor));
		if (FMath::Abs(Bonus.ArmorPenetration) >= 0.5f)    Parts.Add(FString::Printf(TEXT("+%.0f PEN"), Bonus.ArmorPenetration));
		if (FMath::Abs(Bonus.LifeSteal) >= 0.005f)         Parts.Add(FString::Printf(TEXT("+%.0f%% LIFE"), Bonus.LifeSteal * 100.f));
		if (FMath::Abs(Bonus.MoveSpeed) >= 0.5f)           Parts.Add(FString::Printf(TEXT("+%.0f MOVE"), Bonus.MoveSpeed));
		if (FMath::Abs(Bonus.CooldownReduction) >= 0.005f) Parts.Add(FString::Printf(TEXT("+%.0f%% CDR"), Bonus.CooldownReduction * 100.f));
		if (FMath::Abs(Bonus.BonusJumps) >= 0.5f)          Parts.Add(FString::Printf(TEXT("+%.0f JMP"), Bonus.BonusJumps));
		if (FMath::Abs(Bonus.GoldMultiplier) >= 0.01f)     Parts.Add(FString::Printf(TEXT("+%.0f%% GOLD"), Bonus.GoldMultiplier * 100.f));

		if (Parts.Num() > MaxChips)
		{
			Parts.SetNum(MaxChips);
		}
		return Parts;
	}

	static FString FormatSingleShortStat(const UDuckRelicData* Relic)
	{
		if (!Relic) return TEXT("");
		const TArray<FString> Chips = ExtractStatChips(Relic->PassiveStatBonus, 1);
		if (Chips.Num() > 0)
		{
			return Chips[0];
		}
		if (Relic->Procs.Num() > 0)
		{
			switch (Relic->Procs[0].ProcType)
			{
			case EDuckRelicProcType::ChainLightning: return TEXT("CHAIN ARC");
			case EDuckRelicProcType::ExplosiveNova:  return TEXT("FIRE NOVA");
			case EDuckRelicProcType::VampiricHeal:   return TEXT("CRIT HEAL");
			case EDuckRelicProcType::TempFrenzyBuff: return TEXT("FRENZY");
			case EDuckRelicProcType::HomingMissiles: return TEXT("MISSILES");
			case EDuckRelicProcType::FrostZone:      return TEXT("FROST");
			case EDuckRelicProcType::GrantBarrier:   return TEXT("BARRIER");
			default: break;
			}
		}
		return TEXT("PASSIVE");
	}

	static FString GetCategoryShortTag(EDuckItemCategory Cat)
	{
		switch (Cat)
		{
		case EDuckItemCategory::Weapon:     return TEXT("WPN");
		case EDuckItemCategory::Armor:      return TEXT("ARM");
		case EDuckItemCategory::Consumable: return TEXT("USE");
		case EDuckItemCategory::Material:
		default:                            return TEXT("MAT");
		}
	}

	static FString GetClassArchetypeOneLiner(const UDuckCharacterClassData* C)
	{
		if (!C) return TEXT("");
		const FString IdLower = C->ClassId.ToString().ToLower();
		const FString NameLower = C->DisplayName.ToString().ToLower();
		if (IdLower.Contains(TEXT("strider")) || NameLower.Contains(TEXT("strider")))
		{
			return TEXT("Agile ranged skirmisher · Rapid bolts, rail beam & turret");
		}
		if (IdLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("aegis")))
		{
			return TEXT("Heavy melee vanguard · 3-hit cleave, shockwave & leap slam");
		}
		return C->RoleTitle.ToString();
	}

	static FString GetAbilityShortTag(const UDuckGameplayAbility* CDO)
	{
		if (!CDO) return TEXT("Active Skill");
		const FString Name = CDO->AbilityDisplayName.ToString();
		if (Name.Contains(TEXT("Bolt")) || Name.Contains(TEXT("Arcane")))
			return TEXT("Rapid arcane shots · High crit");
		if (Name.Contains(TEXT("Rail")) || Name.Contains(TEXT("Chrono")))
			return TEXT("Piercing 3-bolt rail volley");
		if (Name.Contains(TEXT("Dash")) || Name.Contains(TEXT("Phase")))
			return TEXT("Invulnerable blink dodge");
		if (Name.Contains(TEXT("Sentinel")) || Name.Contains(TEXT("Turret")))
			return TEXT("Deploy autonomous sentry turret");
		if (Name.Contains(TEXT("Cleave")) || Name.Contains(TEXT("Storm")))
			return TEXT("3-hit sweeping blade combo");
		if (Name.Contains(TEXT("Shockwave")) || Name.Contains(TEXT("Aegis")))
			return TEXT("Stun shockwave + shield barrier");
		if (Name.Contains(TEXT("Leap")) || Name.Contains(TEXT("Slam")) || Name.Contains(TEXT("Skybreaker")))
			return TEXT("Aerial vault & fiery AoE slam");

		return FString::Printf(TEXT("%.1fs cooldown"), CDO->BaseCooldown);
	}
}

ADuckHUD::ADuckHUD()
{
}

void ADuckHUD::AddDamageFeedback(const FDuckDamageFeedback& Feedback)
{
	FDuckActiveDamageNumber Entry;
	Entry.Data = Feedback;
	Entry.RemainingTime = Feedback.bIsCritical ? 1.05f : 0.80f;
	Entry.Velocity = FVector(FMath::FRandRange(-35.f, 35.f), FMath::FRandRange(-35.f, 35.f), 110.f);
	ActiveDamageNumbers.Add(Entry);

	if (!Feedback.bIsHeal)
	{
		HitmarkerTimer = 0.16f;
		bHitmarkerCrit = Feedback.bIsCritical;
	}
}

UTexture2D* ADuckHUD::LoadCachedTexture(const FString& AssetPath)
{
	if (AssetPath.IsEmpty())
	{
		return nullptr;
	}

	if (const TObjectPtr<UTexture2D>* Found = CachedTextures.Find(AssetPath))
	{
		return Found->Get();
	}

	UTexture2D* Loaded = LoadObject<UTexture2D>(nullptr, *AssetPath);
	CachedTextures.Add(AssetPath, Loaded);
	return Loaded;
}

UTexture2D* ADuckHUD::GetIconForItem(const UDuckItemData* Item)
{
	if (!Item) return nullptr;

	const FString IdLower = Item->ItemId.ToString().ToLower();
	const FString NameLower = Item->DisplayName.ToString().ToLower();

	if (IdLower.Contains(TEXT("starforged")) || IdLower.Contains(TEXT("carbine")) || NameLower.Contains(TEXT("carbine")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_StarforgedCarbine.T_Icon_StarforgedCarbine"));
	}
	if (IdLower.Contains(TEXT("thunderclad")) || IdLower.Contains(TEXT("blade")) || NameLower.Contains(TEXT("thunderclad")) || NameLower.Contains(TEXT("greatsword")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_ThundercladBlade.T_Icon_ThundercladBlade"));
	}
	if (IdLower.Contains(TEXT("voidfang")) || NameLower.Contains(TEXT("voidfang")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_VoidfangEdge.T_Icon_VoidfangEdge"));
	}
	if (IdLower.Contains(TEXT("aegis")) || IdLower.Contains(TEXT("plate")) || NameLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("riftplate")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_AegisPlate.T_Icon_AegisPlate"));
	}
	if (IdLower.Contains(TEXT("elixir")) || IdLower.Contains(TEXT("mending")) || NameLower.Contains(TEXT("elixir")) || NameLower.Contains(TEXT("mending")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_ElixirMending.T_Icon_ElixirMending"));
	}
	if (IdLower.Contains(TEXT("berserk")) || IdLower.Contains(TEXT("tonic")) || NameLower.Contains(TEXT("berserk")) || NameLower.Contains(TEXT("tonic")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_BerserkTonic.T_Icon_BerserkTonic"));
	}

	// Category fallbacks
	if (Item->Category == EDuckItemCategory::Armor)
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_AegisPlate.T_Icon_AegisPlate"));
	}
	if (Item->Category == EDuckItemCategory::Consumable)
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_ElixirMending.T_Icon_ElixirMending"));
	}
	return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_StarforgedCarbine.T_Icon_StarforgedCarbine"));
}

UTexture2D* ADuckHUD::GetIconForRelic(const UDuckRelicData* Relic)
{
	if (!Relic) return nullptr;

	const FString IdLower = Relic->RelicId.ToString().ToLower();
	const FString NameLower = Relic->DisplayName.ToString().ToLower();

	if (IdLower.Contains(TEXT("chainfeather")) || IdLower.Contains(TEXT("volt")) || NameLower.Contains(TEXT("volt")) || NameLower.Contains(TEXT("chain")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_ChainFeather.T_Icon_ChainFeather"));
	}
	if (IdLower.Contains(TEXT("novaegg")) || IdLower.Contains(TEXT("ember")) || NameLower.Contains(TEXT("ember")) || NameLower.Contains(TEXT("nova")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_NovaEgg.T_Icon_NovaEgg"));
	}
	if (IdLower.Contains(TEXT("frostquill")) || IdLower.Contains(TEXT("glacial")) || IdLower.Contains(TEXT("frost")) || NameLower.Contains(TEXT("glacial")) || NameLower.Contains(TEXT("frost")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_FrostQuill.T_Icon_FrostQuill"));
	}
	if (IdLower.Contains(TEXT("vampiricfang")) || IdLower.Contains(TEXT("crimson")) || IdLower.Contains(TEXT("fang")) || NameLower.Contains(TEXT("fang")) || NameLower.Contains(TEXT("vampir")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_VampiricFang.T_Icon_VampiricFang"));
	}
	if (IdLower.Contains(TEXT("aether")) || IdLower.Contains(TEXT("prism")) || NameLower.Contains(TEXT("aether")) || NameLower.Contains(TEXT("prism")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_AetherPrism.T_Icon_AetherPrism"));
	}
	if (IdLower.Contains(TEXT("bastion")) || IdLower.Contains(TEXT("sigil")) || NameLower.Contains(TEXT("bastion")) || NameLower.Contains(TEXT("sigil")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_BastionSigil.T_Icon_BastionSigil"));
	}
	if (IdLower.Contains(TEXT("golden")) || IdLower.Contains(TEXT("idol")) || NameLower.Contains(TEXT("golden")) || NameLower.Contains(TEXT("gilded")) || NameLower.Contains(TEXT("idol")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_GoldenIdol.T_Icon_GoldenIdol"));
	}
	if (IdLower.Contains(TEXT("phantom")) || IdLower.Contains(TEXT("feather")) || NameLower.Contains(TEXT("phantom")) || NameLower.Contains(TEXT("feather")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_PhantomFeather.T_Icon_PhantomFeather"));
	}

	// Fallback by primary proc type
	for (const FDuckRelicProcDefinition& Proc : Relic->Procs)
	{
		switch (Proc.ProcType)
		{
		case EDuckRelicProcType::ChainLightning:
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_ChainFeather.T_Icon_ChainFeather"));
		case EDuckRelicProcType::ExplosiveNova:
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_NovaEgg.T_Icon_NovaEgg"));
		case EDuckRelicProcType::FrostZone:
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_FrostQuill.T_Icon_FrostQuill"));
		case EDuckRelicProcType::VampiricHeal:
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_VampiricFang.T_Icon_VampiricFang"));
		case EDuckRelicProcType::HomingMissiles:
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_AetherPrism.T_Icon_AetherPrism"));
		case EDuckRelicProcType::GrantBarrier:
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_BastionSigil.T_Icon_BastionSigil"));
		case EDuckRelicProcType::TempFrenzyBuff:
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_PhantomFeather.T_Icon_PhantomFeather"));
		default:
			break;
		}
	}

	return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_GoldenIdol.T_Icon_GoldenIdol"));
}

UTexture2D* ADuckHUD::GetIconForAbility(const UDuckGameplayAbility* AbilityCDO)
{
	if (!AbilityCDO) return nullptr;

	const FString NameLower = AbilityCDO->AbilityDisplayName.ToString().ToLower();
	if (NameLower.Contains(TEXT("chrono")) || NameLower.Contains(TEXT("rail")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_Skill_ChronoRail.T_Icon_Skill_ChronoRail"));
	}
	if (NameLower.Contains(TEXT("bolt")) || NameLower.Contains(TEXT("arcane")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_Skill_ArcaneBolt.T_Icon_Skill_ArcaneBolt"));
	}
	if (NameLower.Contains(TEXT("cleave")) || NameLower.Contains(TEXT("storm")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_Skill_StormCleave.T_Icon_Skill_StormCleave"));
	}
	if (NameLower.Contains(TEXT("shockwave")) || NameLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("blast")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_Skill_Shockwave.T_Icon_Skill_Shockwave"));
	}
	if (NameLower.Contains(TEXT("dash")) || NameLower.Contains(TEXT("phase")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_Skill_PhaseDash.T_Icon_Skill_PhaseDash"));
	}
	if (NameLower.Contains(TEXT("sentinel")) || NameLower.Contains(TEXT("turret")) || NameLower.Contains(TEXT("rift")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_Skill_RiftSentinel.T_Icon_Skill_RiftSentinel"));
	}
	if (NameLower.Contains(TEXT("skybreaker")) || NameLower.Contains(TEXT("leap")) || NameLower.Contains(TEXT("slam")))
	{
		return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_Skill_Skybreaker.T_Icon_Skill_Skybreaker"));
	}

	return nullptr;
}

void ADuckHUD::DrawRelicIconOrEmblem(const UDuckRelicData* Relic, float X, float Y, float Size)
{
	if (!Relic) return;

	const FLinearColor RarityCol = DuckColors::GetRarityColor(Relic->Rarity);
	const FLinearColor Accent = Relic->AccentColor;

	// Recessed dark socket + subtle rarity glow aura
	DrawRect(FLinearColor(0.04f, 0.06f, 0.11f, 0.96f), X, Y, Size, Size);
	DrawRect(FLinearColor(RarityCol.R, RarityCol.G, RarityCol.B, 0.16f), X + 2.f, Y + 2.f, Size - 4.f, Size - 4.f);

	if (UTexture2D* IconTex = GetIconForRelic(Relic))
	{
		const float Pad = 3.f;
		DrawTexture(IconTex, X + Pad, Y + Pad, Size - Pad * 2.f, Size - Pad * 2.f, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
	}
	else
	{
		const float CX = X + Size * 0.5f;
		const float CY = Y + Size * 0.5f;
		DrawLine(CX, Y + 5.f, X + Size - 5.f, CY, Accent, 1.8f);
		DrawLine(X + Size - 5.f, CY, CX, Y + Size - 5.f, Accent, 1.8f);
		DrawLine(CX, Y + Size - 5.f, X + 5.f, CY, Accent, 1.8f);
		DrawLine(X + 5.f, CY, CX, Y + 5.f, Accent, 1.8f);
		DrawCenteredText(Relic->ShortGlyph, FLinearColor::White, CX, CY - 8.f, GEngine->GetSmallFont(), Size >= 44.f ? 1.0f : 0.88f);
	}

	// Crisp rarity border + subtle top glass gloss
	const float T = 2.0f;
	DrawRect(RarityCol, X, Y, Size, T);
	DrawRect(RarityCol, X, Y + Size - T, Size, T);
	DrawRect(RarityCol, X, Y, T, Size);
	DrawRect(RarityCol, X + Size - T, Y, T, Size);
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.14f), X + 2.f, Y + 2.f, Size - 4.f, 2.5f);
}

void ADuckHUD::DrawItemEmblem(const UDuckItemData* Item, float X, float Y, float Size)
{
	const FLinearColor RarityCol = Item ? DuckColors::GetRarityColor(Item->Rarity) : FLinearColor(0.24f, 0.30f, 0.40f, 0.65f);
	DrawRect(FLinearColor(0.04f, 0.06f, 0.11f, 0.96f), X, Y, Size, Size);
	if (Item)
	{
		DrawRect(FLinearColor(RarityCol.R, RarityCol.G, RarityCol.B, 0.16f), X + 2.f, Y + 2.f, Size - 4.f, Size - 4.f);
	}

	if (Item)
	{
		if (UTexture2D* IconTex = GetIconForItem(Item))
		{
			const float Pad = 3.f;
			DrawTexture(IconTex, X + Pad, Y + Pad, Size - Pad * 2.f, Size - Pad * 2.f, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
		}
		else
		{
			const float CX = X + Size * 0.5f;
			const float CY = Y + Size * 0.5f;
			DrawCenteredText(DuckHudHelpers::GetCategoryShortTag(Item->Category), FLinearColor::White, CX, CY - 7.f, GEngine->GetSmallFont(), 0.88f);
		}
	}

	const float T = Item ? 2.0f : 1.4f;
	DrawRect(RarityCol, X, Y, Size, T);
	DrawRect(RarityCol, X, Y + Size - T, Size, T);
	DrawRect(RarityCol, X, Y, T, Size);
	DrawRect(RarityCol, X + Size - T, Y, T, Size);
	if (Item)
	{
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.14f), X + 2.f, Y + 2.f, Size - 4.f, 2.5f);
	}
}

void ADuckHUD::DrawAbilityIconTile(const UDuckGameplayAbility* AbilityCDO, float X, float Y, float Size, FLinearColor AccentColor, float CooldownFrac)
{
	const bool bOnCD = (CooldownFrac > 0.001f);
	const FLinearColor BorderCol = bOnCD ? FLinearColor(0.36f, 0.42f, 0.52f, 0.92f) : AccentColor;

	// Drop shadow + dark glass frame
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.48f), X + 3.f, Y + 4.f, Size, Size);
	DrawRect(FLinearColor(0.04f, 0.06f, 0.11f, 0.96f), X, Y, Size, Size);
	DrawRect(FLinearColor(AccentColor.R, AccentColor.G, AccentColor.B, bOnCD ? 0.07f : 0.18f), X + 2.f, Y + 2.f, Size - 4.f, Size - 4.f);

	if (UTexture2D* IconTex = GetIconForAbility(AbilityCDO))
	{
		const float Pad = 3.f;
		const FLinearColor Tint = bOnCD ? FLinearColor(0.42f, 0.46f, 0.54f, 1.f) : FLinearColor::White;
		DrawTexture(IconTex, X + Pad, Y + Pad, Size - Pad * 2.f, Size - Pad * 2.f, 0.f, 0.f, 1.f, 1.f, Tint, BLEND_Translucent);
	}
	else if (AbilityCDO)
	{
		const float CX = X + Size * 0.5f;
		const float CY = Y + Size * 0.5f;
		DrawCenteredText(AbilityCDO->AbilityDisplayName.ToString().Left(3).ToUpper(), AccentColor, CX, CY - 8.f, GEngine->GetSmallFont(), 1.0f);
	}

	// Dark cooldown curtain sweeping down as cooldown finishes
	if (bOnCD)
	{
		const float Frac = FMath::Clamp(CooldownFrac, 0.f, 1.f);
		const float FillH = (Size - 4.f) * Frac;
		DrawRect(FLinearColor(0.01f, 0.02f, 0.05f, 0.68f), X + 2.f, Y + Size - 2.f - FillH, Size - 4.f, FillH);
		DrawRect(FLinearColor(1.f, 0.84f, 0.28f, 0.92f), X + 2.f, Y + Size - 2.f - FillH, Size - 4.f, 2.f);
	}

	// Crisp glowing border + corner ticks when ready
	const float T = bOnCD ? 1.6f : 2.2f;
	DrawRect(BorderCol, X, Y, Size, T);
	DrawRect(BorderCol, X, Y + Size - T, Size, T);
	DrawRect(BorderCol, X, Y, T, Size);
	DrawRect(BorderCol, X + Size - T, Y, T, Size);
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.14f), X + 2.f, Y + 2.f, Size - 4.f, 2.5f);

	if (!bOnCD && Size >= 60.f)
	{
		const float Tick = 8.f;
		DrawRect(FLinearColor::White, X, Y, Tick, 2.f);
		DrawRect(FLinearColor::White, X, Y, 2.f, Tick);
		DrawRect(FLinearColor::White, X + Size - Tick, Y + Size - 2.f, Tick, 2.f);
		DrawRect(FLinearColor::White, X + Size - 2.f, Y + Size - Tick, 2.f, Tick);
	}
}

void ADuckHUD::DrawShadowedText(const FString& Text, FLinearColor Color, float X, float Y, UFont* Font, float Scale, float ShadowOffset)
{
	if (Text.IsEmpty()) return;
	const FLinearColor ShadowCol(0.f, 0.f, 0.f, 0.86f * Color.A);
	DrawText(Text, ShadowCol, X + ShadowOffset, Y + ShadowOffset, Font, Scale);
	DrawText(Text, Color, X, Y, Font, Scale);
}

void ADuckHUD::DrawCenteredText(const FString& Text, FLinearColor Color, float CenterX, float Y, UFont* Font, float Scale)
{
	if (Text.IsEmpty()) return;
	float TextW = 0.f, TextH = 0.f;
	GetTextSize(Text, TextW, TextH, Font, Scale);
	DrawShadowedText(Text, Color, CenterX - TextW * 0.5f, Y, Font, Scale);
}

void ADuckHUD::DrawRightAlignedText(const FString& Text, FLinearColor Color, float RightX, float Y, UFont* Font, float Scale)
{
	if (Text.IsEmpty()) return;
	float TextW = 0.f, TextH = 0.f;
	GetTextSize(Text, TextW, TextH, Font, Scale);
	DrawShadowedText(Text, Color, RightX - TextW, Y, Font, Scale);
}

void ADuckHUD::DrawPanel(float X, float Y, float W, float H, FLinearColor FillColor, FLinearColor BorderColor)
{
	DrawStylizedCard(X, Y, W, H, FillColor, BorderColor, 2.5f, false);
}

void ADuckHUD::DrawStylizedCard(float X, float Y, float W, float H, FLinearColor FillColor, FLinearColor AccentColor, float HeaderBarH, bool bCornerTicks)
{
	DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.44f), X + 4.f, Y + 5.f, W, H);
	DrawRect(FillColor, X, Y, W, H);
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.035f), X + 1.f, Y + HeaderBarH, W - 2.f, FMath::Min(H * 0.28f, 34.f));

	const FLinearColor FrameCol(AccentColor.R, AccentColor.G, AccentColor.B, AccentColor.A * 0.60f);
	const float T = 1.5f;
	DrawRect(FrameCol, X, Y, W, T);
	DrawRect(FrameCol, X, Y + H - T, W, T);
	DrawRect(FrameCol, X, Y, T, H);
	DrawRect(FrameCol, X + W - T, Y, T, H);

	if (HeaderBarH > 0.f)
	{
		DrawRect(AccentColor, X, Y, W, HeaderBarH);
	}

	if (bCornerTicks)
	{
		const float TickLen = FMath::Min(10.f, W * 0.14f);
		const float TickThick = 2.f;
		DrawRect(AccentColor, X, Y, TickLen, TickThick);
		DrawRect(AccentColor, X, Y, TickThick, TickLen);
		DrawRect(AccentColor, X + W - TickLen, Y, TickLen, TickThick);
		DrawRect(AccentColor, X + W - TickThick, Y, TickThick, TickLen);
		DrawRect(AccentColor, X, Y + H - TickThick, TickLen, TickThick);
		DrawRect(AccentColor, X, Y + H - TickLen, TickThick, TickLen);
		DrawRect(AccentColor, X + W - TickLen, Y + H - TickThick, TickLen, TickThick);
		DrawRect(AccentColor, X + W - TickThick, Y + H - TickLen, TickThick, TickLen);
	}
}

void ADuckHUD::DrawPillBadge(float X, float Y, float W, float H, const FString& Label, FLinearColor BgColor, FLinearColor BorderColor, FLinearColor TextColor, float TextScale)
{
	DrawRect(BgColor, X, Y, W, H);
	const float T = 1.2f;
	DrawRect(BorderColor, X, Y, W, T);
	DrawRect(BorderColor, X, Y + H - T, W, T);
	DrawRect(BorderColor, X, Y, T, H);
	DrawRect(BorderColor, X + W - T, Y, T, H);

	UFont* Font = GEngine->GetSmallFont();
	float TextW = 0.f, TextH = 0.f;
	GetTextSize(Label, TextW, TextH, Font, TextScale);
	DrawShadowedText(Label, TextColor, X + (W - TextW) * 0.5f, Y + (H - TextH) * 0.5f - 0.5f, Font, TextScale, 1.0f);
}

void ADuckHUD::DrawProgressBar(
	float X,
	float Y,
	float W,
	float H,
	float Pct,
	FLinearColor FillColor,
	FLinearColor BgColor,
	const FString& Label,
	const FString& RightLabel,
	int32 Segments)
{
	Pct = FMath::Clamp(Pct, 0.f, 1.f);

	DrawRect(BgColor, X, Y, W, H);
	const FLinearColor TrackBorder(0.28f, 0.36f, 0.48f, 0.80f);
	DrawRect(TrackBorder, X, Y, W, 1.2f);
	DrawRect(TrackBorder, X, Y + H - 1.2f, W, 1.2f);
	DrawRect(TrackBorder, X, Y, 1.2f, H);
	DrawRect(TrackBorder, X + W - 1.2f, Y, 1.2f, H);

	const float InnerW = W - 4.f;
	const float InnerH = H - 4.f;
	if (Pct > 0.001f && InnerW > 0.f && InnerH > 0.f)
	{
		const float FillW = InnerW * Pct;
		DrawRect(FillColor, X + 2.f, Y + 2.f, FillW, InnerH);
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.22f), X + 2.f, Y + 2.f, FillW, FMath::Max(2.f, InnerH * 0.32f));
		if (FillW > 4.f)
		{
			DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.55f), X + 2.f + FillW - 2.f, Y + 2.f, 2.f, InnerH);
		}
	}

	if (Segments > 1)
	{
		for (int32 s = 1; s < Segments; ++s)
		{
			const float SX = X + 2.f + (InnerW * s) / Segments;
			DrawRect(FLinearColor(0.02f, 0.03f, 0.06f, 0.52f), SX, Y + 2.f, 1.5f, InnerH);
		}
	}

	UFont* Font = GEngine->GetSmallFont();
	const float TextScale = (H >= 18.f) ? 0.90f : 0.80f;
	// Subtle dark contrast scrim behind text so white labels stay razor-sharp even on bright mint/cyan/gold fills
	if (!Label.IsEmpty())
	{
		float TW = 0.f, TH = 0.f;
		GetTextSize(Label, TW, TH, Font, TextScale);
		const float TX = X + 7.f;
		const float TY = Y + (H - TH) * 0.5f - 0.5f;
		DrawRect(FLinearColor(0.02f, 0.03f, 0.06f, 0.52f), TX - 3.f, Y + 2.f, TW + 6.f, InnerH);
		DrawShadowedText(Label, FLinearColor::White, TX, TY, Font, TextScale, 1.3f);
	}
	if (!RightLabel.IsEmpty())
	{
		float TW = 0.f, TH = 0.f;
		GetTextSize(RightLabel, TW, TH, Font, TextScale);
		const float TX = X + W - TW - 7.f;
		const float TY = Y + (H - TH) * 0.5f - 0.5f;
		DrawRect(FLinearColor(0.02f, 0.03f, 0.06f, 0.56f), TX - 4.f, Y + 2.f, TW + 8.f, InnerH);
		DrawShadowedText(RightLabel, FLinearColor::White, TX, TY, Font, TextScale, 1.3f);
	}
}

void ADuckHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;

	const float DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	if (HitmarkerTimer > 0.f) HitmarkerTimer = FMath::Max(0.f, HitmarkerTimer - DeltaTime);

	DrawWorldSpaceHealthBars();
	DrawFloatingDamageNumbers(DeltaTime);
	DrawCrosshair();
	DrawTopRightStageInfo();
	DrawBottomLeftVitals();
	DrawBottomCenterAbilities();
	DrawBottomRightRelics();
	DrawBossBarAndBanner();
	DrawInteractPrompt();
	DrawOverlays();
}

void ADuckHUD::DrawCrosshair()
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const bool bHit = (HitmarkerTimer > 0.f);
	const FLinearColor Col = bHit
		? (bHitmarkerCrit ? FLinearColor(1.f, 0.86f, 0.14f, 1.f) : FLinearColor(1.f, 0.34f, 0.25f, 1.f))
		: FLinearColor(0.96f, 0.98f, 1.f, 0.88f);

	const FLinearColor Bg(0.f, 0.f, 0.f, 0.45f);
	DrawRect(Bg, CX - 12.f, CY - 2.f, 8.f, 4.f);
	DrawRect(Bg, CX + 4.f, CY - 2.f, 8.f, 4.f);
	DrawRect(Bg, CX - 2.f, CY - 12.f, 4.f, 8.f);
	DrawRect(Bg, CX - 2.f, CY + 4.f, 4.f, 8.f);

	DrawRect(Col, CX - 11.f, CY - 1.f, 6.f, 2.f);
	DrawRect(Col, CX + 5.f, CY - 1.f, 6.f, 2.f);
	DrawRect(Col, CX - 1.f, CY - 11.f, 2.f, 6.f);
	DrawRect(Col, CX - 1.f, CY + 5.f, 2.f, 6.f);
	DrawRect(Col, CX - 1.5f, CY - 1.5f, 3.f, 3.f);

	if (bHit)
	{
		const float O = bHitmarkerCrit ? 11.f : 8.f;
		const float I = 5.f;
		DrawLine(CX - O, CY - O, CX - I, CY - I, Col, 2.f);
		DrawLine(CX + I, CY - I, CX + O, CY - O, Col, 2.f);
		DrawLine(CX - O, CY + O, CX - I, CY + I, Col, 2.f);
		DrawLine(CX + I, CY + I, CX + O, CY + O, Col, 2.f);
	}
}

void ADuckHUD::DrawTopRightStageInfo()
{
	ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;

	// Safe 260px width anchored 24px from right edge so it NEVER clips on any viewport resolution
	const float W = 260.f;
	const float H = 86.f;
	const float X = Canvas->ClipX - W - 24.f;
	const float Y = 18.f;

	DrawStylizedCard(X, Y, W, H, FLinearColor(0.04f, 0.06f, 0.11f, 0.86f), GS->ActiveThemeColor, 3.f, true);

	const int32 Mins = FMath::FloorToInt(GS->RunElapsedSeconds / 60.f);
	const int32 Secs = FMath::FloorToInt(FMath::Fmod(GS->RunElapsedSeconds, 60.f));

	// Line 1: STAGE 1 · 00:42 + compact hotkey hint
	DrawShadowedText(
		FString::Printf(TEXT("STAGE %d  ·  %02d:%02d"), GS->StageIndex, Mins, Secs),
		FLinearColor::White,
		X + 12.f, Y + 9.f,
		GEngine->GetSmallFont(), 1.0f);

	DrawRightAlignedText(
		TEXT("[Tab] [C]"),
		FLinearColor(0.62f, 0.74f, 0.88f, 0.88f),
		X + W - 12.f, Y + 10.f,
		GEngine->GetSmallFont(), 0.78f);

	// Line 2: Theme color pill
	DrawPillBadge(
		X + 12.f, Y + 32.f, W - 24.f, 20.f,
		GS->ActiveThemeName.ToUpper(),
		FLinearColor(GS->ActiveThemeColor.R * 0.22f, GS->ActiveThemeColor.G * 0.22f, GS->ActiveThemeColor.B * 0.22f, 0.92f),
		GS->ActiveThemeColor,
		FLinearColor::White, 0.82f);

	// Line 3: Compact Threat meter bar
	const float ThreatFrac = FMath::Clamp((GS->ThreatLevel - 1.0f) / 6.0f, 0.08f, 1.f);
	DrawProgressBar(
		X + 12.f, Y + 58.f, W - 24.f, 18.f,
		ThreatFrac,
		FLinearColor(0.96f, 0.48f, 0.16f, 1.f),
		FLinearColor(0.10f, 0.07f, 0.07f, 0.92f),
		FString::Printf(TEXT("THREAT %.1f"), GS->ThreatLevel),
		GS->GetThreatTierLabel(),
		5);
}

void ADuckHUD::DrawBottomLeftVitals()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS) return;

	const UDuckAttributeSet* AS = PS->GetDuckAttributeSet();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	if (!AS) return;

	const float W = 316.f;
	const float H = 148.f;
	const float X = 20.f;
	const float Y = Canvas->ClipY - H - 18.f;

	const FLinearColor ClassAccent = Cls ? Cls->AccentColor : FLinearColor(0.25f, 0.85f, 1.f, 1.f);
	DrawStylizedCard(X, Y, W, H, FLinearColor(0.04f, 0.06f, 0.11f, 0.88f), ClassAccent, 3.5f, true);

	// Top row: Class title + Kills pill
	DrawShadowedText(
		Cls ? Cls->DisplayName.ToString() : TEXT("GUARDIAN"),
		ClassAccent,
		X + 12.f, Y + 9.f,
		GEngine->GetMediumFont(), 0.96f);

	DrawPillBadge(
		X + W - 86.f, Y + 9.f, 74.f, 20.f,
		FString::Printf(TEXT("KILLS %d"), PS->GetKills()),
		FLinearColor(0.14f, 0.08f, 0.10f, 0.92f),
		FLinearColor(0.92f, 0.35f, 0.38f, 0.78f),
		FLinearColor(1.f, 0.86f, 0.88f, 1.f), 0.80f);

	// Compact crisp HP / Shield / Stamina bars
	const float HpPct = AS->GetMaxHealth() > 0.f ? (AS->GetHealth() / AS->GetMaxHealth()) : 0.f;
	const FLinearColor HpCol = (HpPct < 0.30f)
		? FLinearColor(0.96f, 0.22f, 0.22f, 1.f)
		: FLinearColor(0.18f, 0.86f, 0.42f, 1.f);
	DrawProgressBar(
		X + 12.f, Y + 36.f, W - 24.f, 21.f,
		HpPct, HpCol,
		FLinearColor(0.10f, 0.05f, 0.06f, 0.94f),
		TEXT("HP"),
		FString::Printf(TEXT("%.0f / %.0f"), AS->GetHealth(), AS->GetMaxHealth()),
		5);

	const float ShCap = FMath::Max(1.f, AS->GetMaxShield());
	const float ShPct = FMath::Clamp(AS->GetShield() / ShCap, 0.f, 1.f);
	DrawProgressBar(
		X + 12.f, Y + 61.f, W - 24.f, 16.f,
		ShPct,
		FLinearColor(0.22f, 0.76f, 1.0f, 1.f),
		FLinearColor(0.05f, 0.09f, 0.16f, 0.94f),
		TEXT("SHD"),
		FString::Printf(TEXT("%.0f / %.0f"), AS->GetShield(), AS->GetMaxShield()),
		4);

	const float StamPct = AS->GetMaxStamina() > 0.f ? (AS->GetStamina() / AS->GetMaxStamina()) : 0.f;
	DrawProgressBar(
		X + 12.f, Y + 81.f, W - 24.f, 9.f,
		StamPct,
		FLinearColor(1.0f, 0.78f, 0.20f, 1.f),
		FLinearColor(0.12f, 0.10f, 0.04f, 0.92f),
		TEXT(""));

	// Bottom row: 36x36 painted Weapon Icon + full untruncated Weapon Name (+N pill) + Gold/Shard pills
	if (Inv)
	{
		const float RowY = Y + 98.f;
		const UDuckItemData* Wpn = Inv->EquippedWeapon.Get();
		DrawItemEmblem(Wpn, X + 12.f, RowY, 36.f);

		const float InfoX = X + 56.f;
		const float InfoMaxW = W - 68.f;
		const bool bHasUpg = (Wpn && Inv->WeaponUpgradeLevel > 0);
		const float UpgPillW = bHasUpg ? 34.f : 0.f;

		const FString WeaponName = Wpn ? Wpn->DisplayName.ToString() : TEXT("Unarmed");
		float TW = 0.f, TH = 0.f;
		float NameScale = 0.86f;
		const float AvailNameW = InfoMaxW - UpgPillW - (bHasUpg ? 6.f : 0.f);
		GetTextSize(WeaponName, TW, TH, GEngine->GetSmallFont(), NameScale);
		if (TW > AvailNameW && TW > 1.f)
		{
			NameScale = FMath::Clamp((AvailNameW / TW) * NameScale, 0.68f, 0.86f);
		}
		const FLinearColor WpnCol = Wpn ? DuckColors::GetRarityColor(Wpn->Rarity) : FLinearColor(0.75f, 0.80f, 0.88f, 1.f);
		DrawShadowedText(WeaponName, WpnCol, InfoX, RowY - 1.f, GEngine->GetSmallFont(), NameScale);

		if (bHasUpg)
		{
			DrawPillBadge(
				X + W - 12.f - UpgPillW, RowY - 1.f, UpgPillW, 15.f,
				FString::Printf(TEXT("+%d"), Inv->WeaponUpgradeLevel),
				FLinearColor(0.18f, 0.13f, 0.04f, 0.95f),
				FLinearColor(1.0f, 0.82f, 0.24f, 0.90f),
				FLinearColor(1.0f, 0.92f, 0.45f, 1.f), 0.76f);
		}

		// Compact Gold + Cyan Shard pills underneath weapon name
		DrawPillBadge(
			InfoX, RowY + 18.f, 82.f, 18.f,
			FString::Printf(TEXT("G  %d"), Inv->Gold),
			FLinearColor(0.16f, 0.13f, 0.04f, 0.95f),
			FLinearColor(1.0f, 0.82f, 0.24f, 0.85f),
			FLinearColor(1.0f, 0.92f, 0.45f, 1.f), 0.80f);

		DrawPillBadge(
			InfoX + 88.f, RowY + 18.f, 78.f, 18.f,
			FString::Printf(TEXT("RS  %d"), Inv->RiftShards),
			FLinearColor(0.06f, 0.14f, 0.22f, 0.95f),
			FLinearColor(0.28f, 0.88f, 1.0f, 0.85f),
			FLinearColor(0.70f, 0.96f, 1.0f, 1.f), 0.80f);
	}
}

void ADuckHUD::DrawBottomCenterAbilities()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS) return;

	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	const UDuckAbilitySystemComponent* ASC = PS->GetDuckASC();
	if (!Cls || !ASC) return;

	struct FSlotInfo
	{
		TSubclassOf<UDuckGameplayAbility> Cls;
		FString Key;
		FGameplayTag CdTag;
	};

	const TArray<FSlotInfo> Slots = {
		{ Cls->PrimaryAbility,   TEXT("LMB"),   DuckTags::Cooldown_Primary },
		{ Cls->SecondaryAbility, TEXT("RMB"),   DuckTags::Cooldown_Secondary },
		{ Cls->UtilityAbility,   TEXT("SHIFT"), DuckTags::Cooldown_Utility },
		{ Cls->SpecialAbility,   TEXT("R"),     DuckTags::Cooldown_Special }
	};

	// 4 sleek 76x76 square-framed graphical Skill Icon tiles + compact name pill underneath
	const float TileSize = 76.f;
	const float Gap = 14.f;
	const float TotalW = Slots.Num() * TileSize + (Slots.Num() - 1) * Gap;
	const float StartX = (Canvas->ClipX - TotalW) * 0.5f;
	const float TileY = Canvas->ClipY - TileSize - 38.f;

	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const float X = StartX + i * (TileSize + Gap);
		const UDuckGameplayAbility* CDO = Slots[i].Cls ? Slots[i].Cls->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		const FLinearColor Accent = CDO ? CDO->AbilityAccentColor : FLinearColor(0.35f, 0.85f, 1.f, 1.f);

		float Rem = 0.f, Total = 0.f;
		const bool bOnCD = ASC->GetCooldownRemainingForTag(Slots[i].CdTag, Rem, Total);
		const float CdFrac = (bOnCD && Total > 0.f) ? FMath::Clamp(Rem / Total, 0.f, 1.f) : 0.f;

		// Full painted skill icon tile with rarity/accent border and cooldown sweep
		DrawAbilityIconTile(CDO, X, TileY, TileSize, Accent, CdFrac);

		// Tiny crisp keycap badge tucked in top-left corner
		const float KeyW = FMath::Max(26.f, Slots[i].Key.Len() * 6.5f + 10.f);
		DrawPillBadge(
			X + 4.f, TileY + 4.f, KeyW, 15.f,
			Slots[i].Key,
			FLinearColor(0.03f, 0.05f, 0.10f, 0.94f),
			bOnCD ? FLinearColor(0.45f, 0.50f, 0.60f, 0.9f) : Accent,
			bOnCD ? FLinearColor(0.80f, 0.84f, 0.90f, 1.f) : FLinearColor::White,
			0.70f);

		// Big crisp centered seconds digit when on cooldown
		if (bOnCD)
		{
			const FString CdStr = (Rem >= 1.f) ? FString::Printf(TEXT("%.1f"), Rem) : FString::Printf(TEXT(".%d"), FMath::Clamp(FMath::RoundToInt(Rem * 10.f), 1, 9));
			DrawCenteredText(CdStr, FLinearColor(1.f, 0.92f, 0.36f, 1.f), X + TileSize * 0.5f, TileY + TileSize * 0.5f - 10.f, GEngine->GetMediumFont(), 1.18f);
		}

		// Subtle compact name pill underneath the 76x76 tile
		if (CDO)
		{
			const FString Name = CDO->AbilityDisplayName.ToString();
			const float PillW = TileSize + 8.f;
			const float PillX = X - 4.f;
			const float PillY = TileY + TileSize + 4.f;

			DrawRect(FLinearColor(0.03f, 0.05f, 0.09f, 0.84f), PillX, PillY, PillW, 18.f);
			DrawRect(FLinearColor(Accent.R, Accent.G, Accent.B, bOnCD ? 0.35f : 0.72f), PillX, PillY, PillW, 1.5f);

			float TW = 0.f, TH = 0.f;
			float Scale = 0.78f;
			GetTextSize(Name, TW, TH, GEngine->GetSmallFont(), Scale);
			if (TW > PillW - 6.f && TW > 1.f)
			{
				Scale = FMath::Clamp(((PillW - 6.f) / TW) * Scale, 0.60f, 0.78f);
			}
			DrawCenteredText(Name, bOnCD ? FLinearColor(0.68f, 0.74f, 0.82f, 0.92f) : FLinearColor::White, X + TileSize * 0.5f, PillY + 3.f, GEngine->GetSmallFont(), Scale);
		}
	}
}

void ADuckHUD::DrawBottomRightRelics()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	const UDuckRelicComponent* RelicComp = PS ? PS->GetRelicComponent() : nullptr;
	if (!RelicComp) return;

	// Clean zero-clutter HUD: ONLY render the relic strip when at least 1 relic has been collected
	const int32 TotalEntries = RelicComp->Relics.Entries.Num();
	if (TotalEntries <= 0)
	{
		return;
	}

	const float BoxSize = 46.f;
	const float Gap = 8.f;
	const int32 MaxVisible = (Canvas->ClipX >= 1440.f) ? 6 : 5;
	const int32 Shown = FMath::Min(TotalEntries, MaxVisible);
	const bool bHasOverflow = (TotalEntries > MaxVisible);
	const float OverflowW = bHasOverflow ? 34.f : 0.f;
	const float StripW = Shown * BoxSize + (Shown - 1) * Gap + (bHasOverflow ? (Gap + OverflowW) : 0.f);
	const float StartX = Canvas->ClipX - StripW - 24.f;
	const float Y = Canvas->ClipY - BoxSize - 22.f;

	// Minimalist translucent tray framing only collected icons
	DrawRect(FLinearColor(0.03f, 0.05f, 0.09f, 0.66f), StartX - 8.f, Y - 8.f, StripW + 16.f, BoxSize + 16.f);
	DrawRect(FLinearColor(0.36f, 0.72f, 1.f, 0.55f), StartX - 8.f, Y - 8.f, StripW + 16.f, 2.f);

	for (int32 i = 0; i < Shown; ++i)
	{
		const FDuckRelicEntry& Entry = RelicComp->Relics.Entries[i];
		if (!Entry.Relic) continue;

		const float BX = StartX + i * (BoxSize + Gap);
		const FLinearColor RarityCol = DuckColors::GetRarityColor(Entry.Relic->Rarity);

		DrawRelicIconOrEmblem(Entry.Relic, BX, Y, BoxSize);

		// Bold xN corner badge
		const FString StackStr = FString::Printf(TEXT("x%d"), Entry.StackCount);
		const float BadgeW = FMath::Max(21.f, StackStr.Len() * 6.8f + 7.f);
		DrawPillBadge(
			BX + BoxSize - BadgeW - 2.f, Y + BoxSize - 15.f, BadgeW, 13.f,
			StackStr,
			FLinearColor(0.02f, 0.04f, 0.08f, 0.94f),
			RarityCol,
			FLinearColor::White, 0.74f);
	}

	if (bHasOverflow)
	{
		const float OX = StartX + Shown * (BoxSize + Gap);
		DrawPillBadge(
			OX, Y + (BoxSize - 22.f) * 0.5f, OverflowW, 22.f,
			FString::Printf(TEXT("+%d"), TotalEntries - MaxVisible),
			FLinearColor(0.08f, 0.11f, 0.18f, 0.92f),
			FLinearColor(0.50f, 0.78f, 1.f, 0.85f),
			FLinearColor::White, 0.82f);
	}
}

void ADuckHUD::DrawBossBarAndBanner()
{
	ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return;

	if (GS->bBossActive)
	{
		const float W = 540.f;
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = 18.f;

		const FLinearColor BarCol = GS->bBossBarrierActive
			? FLinearColor(0.22f, 0.92f, 1.0f, 1.f)
			: FLinearColor(0.94f, 0.18f, 0.36f, 1.f);

		DrawStylizedCard(X - 14.f, Y - 4.f, W + 28.f, 74.f, FLinearColor(0.05f, 0.03f, 0.10f, 0.90f), BarCol, 3.5f, true);
		DrawShadowedText(GS->BossTitle, FLinearColor::White, X, Y + 5.f, GEngine->GetMediumFont(), 1.0f);
		DrawRightAlignedText(
			FString::Printf(TEXT("%.0f%%"), FMath::Clamp(GS->BossHealthPercent, 0.f, 1.f) * 100.f),
			BarCol, X + W, Y + 7.f, GEngine->GetSmallFont(), 0.94f);

		DrawProgressBar(X, Y + 28.f, W, 18.f, GS->BossHealthPercent, BarCol, FLinearColor(0.14f, 0.06f, 0.12f, 0.95f), TEXT(""), TEXT(""), 10);
		DrawShadowedText(
			GS->BossGimmickPrompt,
			GS->bBossBarrierActive ? FLinearColor(0.35f, 1.0f, 1.0f, 1.f) : FLinearColor(1.0f, 0.85f, 0.3f, 1.f),
			X, Y + 50.f, GEngine->GetSmallFont(), 0.92f);
	}

	if (GS->GetServerWorldTimeSeconds() < GS->BannerExpireServerTime && !GS->BannerTitle.IsEmpty())
	{
		const float W = 540.f;
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = GS->bBossActive ? 104.f : 26.f;
		DrawStylizedCard(X, Y, W, 58.f, FLinearColor(0.04f, 0.05f, 0.10f, 0.88f), GS->ActiveThemeColor, 3.f, true);
		DrawCenteredText(GS->BannerTitle, GS->ActiveThemeColor, X + W * 0.5f, Y + 8.f, GEngine->GetMediumFont(), 1.06f);
		DrawCenteredText(GS->BannerSubtitle, FLinearColor(0.92f, 0.95f, 0.99f, 1.f), X + W * 0.5f, Y + 34.f, GEngine->GetSmallFont(), 0.92f);
	}
}

void ADuckHUD::DrawInteractPrompt()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerCharacter* Char = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	if (!Char || Char->IsDead()) return;

	FText Prompt;
	int32 Cost = 0;
	if (Char->FindFocusedInteractable(Prompt, Cost) && !Prompt.IsEmpty())
	{
		const FString TextStr = Prompt.ToString();
		float TW = 0.f, TH = 0.f;
		GetTextSize(TextStr, TW, TH, GEngine->GetSmallFont(), 1.0f);
		const float W = FMath::Clamp(TW + 44.f, 240.f, 660.f);
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = Canvas->ClipY * 0.64f;
		DrawStylizedCard(X, Y, W, 36.f, FLinearColor(0.04f, 0.07f, 0.12f, 0.92f), FLinearColor(1.0f, 0.84f, 0.24f, 1.f), 2.5f, true);
		DrawCenteredText(TextStr, FLinearColor(1.0f, 0.94f, 0.72f, 1.f), X + W * 0.5f, Y + 10.f, GEngine->GetSmallFont(), 1.0f);
	}
}

void ADuckHUD::DrawWorldSpaceHealthBars()
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC) return;

	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		ADuckEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDead() || Enemy->IsBoss()) continue;

		const FVector WorldPos = Enemy->GetActorLocation() + FVector(0.f, 0.f, 145.f * Enemy->GetActorScale3D().Z);
		const FVector Proj = Project(WorldPos);
		if (Proj.Z <= 0.f) continue;

		const float W = (Enemy->EliteAffix != EDuckEliteAffix::None) ? 104.f : 74.f;
		const float X = Proj.X - W * 0.5f;
		const float Y = Proj.Y;
		const FLinearColor BarCol = (Enemy->EliteAffix != EDuckEliteAffix::None)
			? DuckColors::GetEliteColor(Enemy->EliteAffix)
			: FLinearColor(0.95f, 0.24f, 0.24f, 1.f);

		DrawProgressBar(X, Y, W, 9.f, Enemy->GetHealthPercent(), BarCol, FLinearColor(0.08f, 0.04f, 0.06f, 0.85f), TEXT(""));
		if (Enemy->EliteAffix != EDuckEliteAffix::None)
		{
			DrawCenteredText(Enemy->DisplayTitle, BarCol, Proj.X, Y - 16.f, GEngine->GetSmallFont(), 0.88f);
		}
	}

	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		ADuckBossPylon* Pylon = *It;
		if (!Pylon || !Pylon->IsPylonActive()) continue;

		const FVector Proj = Project(Pylon->GetActorLocation() + FVector(0.f, 0.f, 380.f));
		if (Proj.Z <= 0.f) continue;

		DrawCenteredText(TEXT("RESONANCE PYLON"), FLinearColor(0.25f, 1.f, 1.f, 1.f), Proj.X, Proj.Y - 18.f, GEngine->GetSmallFont(), 0.96f);
		DrawProgressBar(Proj.X - 58.f, Proj.Y, 116.f, 11.f, Pylon->GetHealthPercent(), FLinearColor(0.22f, 0.95f, 1.f, 1.f), FLinearColor(0.05f, 0.12f, 0.18f, 0.9f), TEXT(""));
	}

	for (TActorIterator<ADuckBossPortal> It(GetWorld()); It; ++It)
	{
		ADuckBossPortal* Portal = *It;
		if (!Portal || !Portal->bPortalActive) continue;

		const FVector Proj = Project(Portal->GetActorLocation() + FVector(0.f, 0.f, 390.f));
		if (Proj.Z <= 0.f) continue;

		const FString Tag = (Portal->PortalMode == EDuckPortalMode::EnterBossArena) ? TEXT("BOSS PORTAL") : TEXT("NEXT STAGE RIFT");
		const FLinearColor Col = (Portal->PortalMode == EDuckPortalMode::EnterBossArena)
			? FLinearColor(0.85f, 0.35f, 1.f, 1.f)
			: FLinearColor(0.22f, 1.f, 0.65f, 1.f);
		DrawCenteredText(Tag, Col, Proj.X, Proj.Y, GEngine->GetSmallFont(), 0.98f);
	}
}

void ADuckHUD::DrawFloatingDamageNumbers(float DeltaTime)
{
	for (int32 i = ActiveDamageNumbers.Num() - 1; i >= 0; --i)
	{
		FDuckActiveDamageNumber& Num = ActiveDamageNumbers[i];
		Num.RemainingTime -= DeltaTime;
		Num.Data.WorldLocation += Num.Velocity * DeltaTime;
		Num.Velocity.Z -= 140.f * DeltaTime;

		if (Num.RemainingTime <= 0.f)
		{
			ActiveDamageNumbers.RemoveAtSwap(i);
			continue;
		}

		const FVector Proj = Project(Num.Data.WorldLocation);
		if (Proj.Z <= 0.f) continue;

		const FString Txt = Num.Data.bIsHeal
			? FString::Printf(TEXT("+%.0f"), Num.Data.Amount)
			: (Num.Data.bIsCritical ? FString::Printf(TEXT("%.0f!"), Num.Data.Amount) : FString::Printf(TEXT("%.0f"), Num.Data.Amount));

		DrawShadowedText(Txt, Num.Data.Color, Proj.X, Proj.Y,
			Num.Data.bIsCritical ? GEngine->GetMediumFont() : GEngine->GetSmallFont(),
			Num.Data.bIsCritical ? 1.22f : 0.98f, 1.5f);
	}
}

void ADuckHUD::DrawOverlays()
{
	ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PC || !PS) return;

	// Never show class swap modal during defeat/team-wipe or while dead
	const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	const ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(PC->GetPawn());
	if (PC->bShowClassSelectOverlay && ((GS && GS->StagePhase == EDuckStagePhase::TeamWipe) || !Char || Char->IsDead() || PS->IsDowned()))
	{
		PC->bShowClassSelectOverlay = false;
	}

	if (PC->bShowClassSelectOverlay)
	{
		DrawClassSelectionModal(PS);
	}
	else if (PC->bShowInventoryOverlay)
	{
		DrawInventoryDashboard(PS);
	}
}

void ADuckHUD::DrawInventoryDashboard(ADuckPlayerState* PS)
{
	if (!PS) return;

	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	const UDuckAttributeSet* AS = PS->GetDuckAttributeSet();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
	const UDuckRelicComponent* Rel = PS->GetRelicComponent();

	// Full-screen dark-glass backdrop
	DrawRect(FLinearColor(0.01f, 0.02f, 0.05f, 0.76f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);

	// Sleek centered dashboard (~82% viewport width, max 1120px)
	const float PanelW = FMath::Clamp(Canvas->ClipX * 0.82f, 920.f, 1120.f);
	const float PanelH = FMath::Clamp(Canvas->ClipY * 0.82f, 540.f, 640.f);
	const float X = (Canvas->ClipX - PanelW) * 0.5f;
	const float Y = (Canvas->ClipY - PanelH) * 0.5f;

	const FLinearColor ClassAccent = Cls ? Cls->AccentColor : FLinearColor(0.32f, 0.88f, 1.f, 1.f);
	DrawStylizedCard(X, Y, PanelW, PanelH, FLinearColor(0.03f, 0.05f, 0.09f, 0.96f), ClassAccent, 4.f, true);

	// ==================== HEADER BAR ====================
	const float HeaderH = 50.f;
	DrawRect(FLinearColor(0.06f, 0.09f, 0.16f, 0.95f), X + 2.f, Y + 4.f, PanelW - 4.f, HeaderH);
	DrawRect(FLinearColor(ClassAccent.R, ClassAccent.G, ClassAccent.B, 0.35f), X + 2.f, Y + 4.f + HeaderH, PanelW - 4.f, 1.5f);

	const FString ClassTitle = Cls
		? FString::Printf(TEXT("%s  ·  %s"), *Cls->DisplayName.ToString(), *Cls->RoleTitle.ToString().ToUpper())
		: TEXT("GUARDIAN LOADOUT");
	DrawShadowedText(ClassTitle, ClassAccent, X + 18.f, Y + 17.f, GEngine->GetMediumFont(), 1.06f);

	// Right-side header pills: Gold, Shards, [TAB] CLOSE
	float RightCursor = X + PanelW - 16.f;
	const float CloseW = 102.f;
	RightCursor -= CloseW;
	DrawPillBadge(
		RightCursor, Y + 16.f, CloseW, 25.f,
		TEXT("[TAB] CLOSE"),
		FLinearColor(0.14f, 0.08f, 0.12f, 0.95f),
		FLinearColor(0.95f, 0.42f, 0.48f, 0.85f),
		FLinearColor(1.f, 0.88f, 0.90f, 1.f), 0.82f);

	if (Inv)
	{
		RightCursor -= 10.f;
		const float ShardW = 96.f;
		RightCursor -= ShardW;
		DrawPillBadge(
			RightCursor, Y + 16.f, ShardW, 25.f,
			FString::Printf(TEXT("RS  %d"), Inv->RiftShards),
			FLinearColor(0.06f, 0.14f, 0.22f, 0.95f),
			FLinearColor(0.28f, 0.88f, 1.0f, 0.90f),
			FLinearColor(0.75f, 0.97f, 1.0f, 1.f), 0.84f);

		RightCursor -= 10.f;
		const float GoldW = 96.f;
		RightCursor -= GoldW;
		DrawPillBadge(
			RightCursor, Y + 16.f, GoldW, 25.f,
			FString::Printf(TEXT("GOLD  %d"), Inv->Gold),
			FLinearColor(0.16f, 0.13f, 0.04f, 0.95f),
			FLinearColor(1.0f, 0.82f, 0.24f, 0.90f),
			FLinearColor(1.0f, 0.92f, 0.48f, 1.f), 0.84f);
	}

	// ==================== 3-PANEL DASHBOARD ====================
	const float Pad = 16.f;
	const float ColGap = 14.f;
	const float BodyY = Y + HeaderH + 16.f;
	const float BodyH = PanelH - HeaderH - 30.f;
	const float InnerW = PanelW - Pad * 2.f - ColGap * 2.f;

	const float Col1W = InnerW * 0.34f; // GEAR & BAG
	const float Col2W = InnerW * 0.28f; // STATS (2-col visual bars)
	const float Col3W = InnerW - Col1W - Col2W; // RELIC COLLECTION (icon grid)

	const float Col1X = X + Pad;
	const float Col2X = Col1X + Col1W + ColGap;
	const float Col3X = Col2X + Col2W + ColGap;

	// -------------------- LEFT PANEL: GEAR & BAG (Big 68x68 Icons, Zero Clutter) --------------------
	DrawStylizedCard(Col1X, BodyY, Col1W, BodyH, FLinearColor(0.05f, 0.07f, 0.12f, 0.92f), FLinearColor(1.0f, 0.80f, 0.26f, 0.88f), 2.5f, false);
	DrawShadowedText(TEXT("GEAR & BAG"), FLinearColor(1.0f, 0.86f, 0.36f, 1.f), Col1X + 12.f, BodyY + 10.f, GEngine->GetSmallFont(), 0.94f);

	float LeftY = BodyY + 34.f;
	const float CardInnerW = Col1W - 24.f;

	auto DrawGearHeroSlot = [&](const FString& SlotTag, const UDuckItemData* Item, int32 UpgradeLvl, const FDuckStatBonus& EffStats)
	{
		const float SlotCardH = 88.f;
		const FLinearColor RarityCol = Item ? DuckColors::GetRarityColor(Item->Rarity) : FLinearColor(0.28f, 0.34f, 0.44f, 0.70f);
		DrawStylizedCard(Col1X + 12.f, LeftY, CardInnerW, SlotCardH, FLinearColor(0.07f, 0.09f, 0.16f, 0.95f), RarityCol, 2.5f, Item != nullptr);

		// Big 68x68 painted Item Logo inside rarity-glowing frame
		DrawItemEmblem(Item, Col1X + 22.f, LeftY + 10.f, 68.f);

		const float InfoX = Col1X + 100.f;
		const float InfoRightX = Col1X + 12.f + CardInnerW - 10.f;
		const float AvailW = InfoRightX - InfoX;

		DrawShadowedText(SlotTag, FLinearColor(0.56f, 0.66f, 0.80f, 0.88f), InfoX, LeftY + 9.f, GEngine->GetSmallFont(), 0.74f);

		if (Item)
		{
			// +N upgrade badge top-right
			if (UpgradeLvl > 0)
			{
				DrawPillBadge(
					InfoRightX - 36.f, LeftY + 7.f, 36.f, 17.f,
					FString::Printf(TEXT("+%d"), UpgradeLvl),
					FLinearColor(0.18f, 0.13f, 0.04f, 0.95f),
					FLinearColor(1.0f, 0.82f, 0.25f, 0.92f),
					FLinearColor(1.0f, 0.92f, 0.48f, 1.f), 0.78f);
			}

			// Item Name (auto-scaled to fit cleanly, zero truncation)
			const FString Name = Item->DisplayName.ToString();
			float TW = 0.f, TH = 0.f;
			float Scale = 0.94f;
			GetTextSize(Name, TW, TH, GEngine->GetSmallFont(), Scale);
			if (TW > AvailW && TW > 1.f)
			{
				Scale = FMath::Clamp((AvailW / TW) * Scale, 0.72f, 0.94f);
			}
			DrawShadowedText(Name, RarityCol, InfoX, LeftY + 25.f, GEngine->GetSmallFont(), Scale);

			// Compact stat chips (NO paragraph flavor text!)
			const TArray<FString> Chips = DuckHudHelpers::ExtractStatChips(EffStats, 3);
			float ChipX = InfoX;
			const float ChipY = LeftY + 52.f;
			for (const FString& Chip : Chips)
			{
				float CW = 0.f, CH = 0.f;
				GetTextSize(Chip, CW, CH, GEngine->GetSmallFont(), 0.74f);
				const float PillW = CW + 12.f;
				if (ChipX + PillW > InfoRightX + 2.f) break;
				DrawPillBadge(
					ChipX, ChipY, PillW, 19.f,
					Chip,
					FLinearColor(0.08f, 0.13f, 0.22f, 0.94f),
					FLinearColor(RarityCol.R, RarityCol.G, RarityCol.B, 0.65f),
					FLinearColor(0.90f, 0.96f, 1.f, 1.f), 0.74f);
				ChipX += PillW + 5.f;
			}
		}
		else
		{
			DrawShadowedText(TEXT("—"), FLinearColor(0.45f, 0.52f, 0.64f, 0.80f), InfoX, LeftY + 34.f, GEngine->GetMediumFont(), 0.95f);
		}

		LeftY += SlotCardH + 10.f;
	};

	// Weapon Hero Slot
	const UDuckItemData* Wpn = Inv ? Inv->EquippedWeapon.Get() : nullptr;
	const int32 UpgLvl = Inv ? Inv->WeaponUpgradeLevel : 0;
	FDuckStatBonus EffWpnStats;
	if (Wpn)
	{
		EffWpnStats = Wpn->EquipStatBonus;
		EffWpnStats.AttackPower      += Wpn->PerUpgradeLevelBonus.AttackPower * UpgLvl;
		EffWpnStats.AttackSpeed      += Wpn->PerUpgradeLevelBonus.AttackSpeed * UpgLvl;
		EffWpnStats.CritChance       += Wpn->PerUpgradeLevelBonus.CritChance * UpgLvl;
		EffWpnStats.CritMultiplier   += Wpn->PerUpgradeLevelBonus.CritMultiplier * UpgLvl;
		EffWpnStats.ArmorPenetration += Wpn->PerUpgradeLevelBonus.ArmorPenetration * UpgLvl;
		EffWpnStats.LifeSteal        += Wpn->PerUpgradeLevelBonus.LifeSteal * UpgLvl;
	}
	DrawGearHeroSlot(TEXT("WEAPON"), Wpn, UpgLvl, EffWpnStats);

	// Armor Hero Slot
	const UDuckItemData* Arm = Inv ? Inv->EquippedArmor.Get() : nullptr;
	DrawGearHeroSlot(TEXT("ARMOR"), Arm, 0, Arm ? Arm->EquipStatBonus : FDuckStatBonus());

	// Backpack Grid (2 rows x 3 cols = 6 clean 68x68 painted icon tiles!)
	LeftY += 4.f;
	DrawShadowedText(TEXT("BACKPACK"), FLinearColor(0.86f, 0.90f, 0.98f, 0.95f), Col1X + 12.f, LeftY, GEngine->GetSmallFont(), 0.86f);
	DrawRightAlignedText(TEXT("[1] [2] USE"), FLinearColor(1.0f, 0.86f, 0.36f, 0.90f), Col1X + Col1W - 12.f, LeftY, GEngine->GetSmallFont(), 0.78f);
	LeftY += 22.f;

	const float TileSz = 68.f;
	const int32 BagCols = 3;
	const int32 BagRows = 2;
	const float BagGapX = FMath::Clamp((CardInnerW - BagCols * TileSz) / FMath::Max(1, BagCols - 1), 10.f, 26.f);
	const float GridTotalW = BagCols * TileSz + (BagCols - 1) * BagGapX;
	const float BagStartX = Col1X + (Col1W - GridTotalW) * 0.5f;
	const float BagGapY = 26.f; // Space for crisp 1-line short label underneath occupied tiles

	for (int32 SlotIdx = 0; SlotIdx < BagCols * BagRows; ++SlotIdx)
	{
		const int32 Row = SlotIdx / BagCols;
		const int32 Col = SlotIdx % BagCols;
		const float SX = BagStartX + Col * (TileSz + BagGapX);
		const float SY = LeftY + Row * (TileSz + BagGapY);

		const bool bHasItem = Inv && Inv->BagItems.Items.IsValidIndex(SlotIdx) && Inv->BagItems.Items[SlotIdx].Item != nullptr;
		const UDuckItemData* SlotItem = bHasItem ? Inv->BagItems.Items[SlotIdx].Item.Get() : nullptr;
		const int32 Qty = bHasItem ? Inv->BagItems.Items[SlotIdx].Quantity : 0;
		const FLinearColor SlotBorder = bHasItem ? DuckColors::GetRarityColor(SlotItem->Rarity) : FLinearColor(0.20f, 0.25f, 0.34f, 0.55f);

		// Clean 68x68 painted icon tile (empty slots are minimalist dark recessed frames — no "Empty Slot" text spam!)
		DrawItemEmblem(SlotItem, SX, SY, TileSz);

		// Keycap [1]..[6] tucked neatly in top-left
		const bool bHotkeySlot = (SlotIdx < 2);
		DrawPillBadge(
			SX + 3.f, SY + 3.f, 20.f, 15.f,
			FString::Printf(TEXT("%d"), SlotIdx + 1),
			bHotkeySlot ? FLinearColor(0.18f, 0.14f, 0.04f, 0.94f) : FLinearColor(0.05f, 0.07f, 0.12f, 0.88f),
			bHotkeySlot ? FLinearColor(1.f, 0.84f, 0.28f, 0.88f) : FLinearColor(0.30f, 0.36f, 0.46f, 0.65f),
			bHotkeySlot ? FLinearColor(1.f, 0.94f, 0.52f, 1.f) : FLinearColor(0.58f, 0.64f, 0.74f, 0.85f),
			0.72f);

		if (bHasItem)
		{
			// Bold xN count in bottom-right
			const FString QtyStr = FString::Printf(TEXT("x%d"), Qty);
			const float QW = FMath::Max(22.f, QtyStr.Len() * 6.8f + 8.f);
			DrawPillBadge(
				SX + TileSz - QW - 3.f, SY + TileSz - 17.f, QW, 14.f,
				QtyStr,
				FLinearColor(0.03f, 0.04f, 0.08f, 0.94f),
				SlotBorder, FLinearColor::White, 0.74f);

			// Short 1-line label centered below tile
			const FString ShortName = SlotItem->DisplayName.ToString();
			float TW = 0.f, TH = 0.f;
			float Scale = 0.72f;
			const float MaxLblW = TileSz + BagGapX - 4.f;
			GetTextSize(ShortName, TW, TH, GEngine->GetSmallFont(), Scale);
			if (TW > MaxLblW && TW > 1.f)
			{
				Scale = FMath::Clamp((MaxLblW / TW) * Scale, 0.56f, 0.72f);
			}
			DrawCenteredText(ShortName, FLinearColor(0.84f, 0.90f, 0.98f, 0.92f), SX + TileSz * 0.5f, SY + TileSz + 4.f, GEngine->GetSmallFont(), Scale);
		}
	}

	// -------------------- CENTER PANEL: STATS (Compact 2-Column Visual Stat Meter Grid) --------------------
	DrawStylizedCard(Col2X, BodyY, Col2W, BodyH, FLinearColor(0.05f, 0.07f, 0.12f, 0.92f), FLinearColor(0.28f, 0.84f, 1.0f, 0.88f), 2.5f, false);
	DrawShadowedText(TEXT("STATS"), FLinearColor(0.38f, 0.92f, 1.0f, 1.f), Col2X + 12.f, BodyY + 10.f, GEngine->GetSmallFont(), 0.94f);

	if (AS)
	{
		struct FStatCell
		{
			FString Label;
			FString ValueText;
			float NormPct;
			FLinearColor BarColor;
		};

		const TArray<FStatCell> StatCells = {
			{ TEXT("HP"),   FString::Printf(TEXT("%.0f/%.0f"), AS->GetHealth(), AS->GetMaxHealth()),
			  AS->GetMaxHealth() > 0.f ? AS->GetHealth() / AS->GetMaxHealth() : 0.f, FLinearColor(0.18f, 0.86f, 0.42f, 1.f) },
			{ TEXT("SHD"),  FString::Printf(TEXT("%.0f/%.0f"), AS->GetShield(), AS->GetMaxShield()),
			  AS->GetMaxShield() > 0.f ? AS->GetShield() / AS->GetMaxShield() : 0.f, FLinearColor(0.22f, 0.76f, 1.0f, 1.f) },
			{ TEXT("ATK"),  FString::Printf(TEXT("%.0f"), AS->GetAttackPower()),
			  FMath::Clamp(AS->GetAttackPower() / 120.f, 0.06f, 1.f), FLinearColor(1.0f, 0.58f, 0.18f, 1.f) },
			{ TEXT("SPD"),  FString::Printf(TEXT("%.2fx"), AS->GetAttackSpeed()),
			  FMath::Clamp(AS->GetAttackSpeed() / 2.5f, 0.06f, 1.f), FLinearColor(0.32f, 0.88f, 1.0f, 1.f) },
			{ TEXT("CRIT"), FString::Printf(TEXT("%.0f%%"), AS->GetCritChance() * 100.f),
			  FMath::Clamp(AS->GetCritChance(), 0.f, 1.f), FLinearColor(1.0f, 0.84f, 0.18f, 1.f) },
			{ TEXT("CDMG"), FString::Printf(TEXT("%.2fx"), AS->GetCritMultiplier()),
			  FMath::Clamp((AS->GetCritMultiplier() - 1.f) / 2.5f, 0.06f, 1.f), FLinearColor(1.0f, 0.48f, 0.16f, 1.f) },
			{ TEXT("ARM"),  FString::Printf(TEXT("%.0f"), AS->GetArmor()),
			  FMath::Clamp(AS->GetArmor() / 100.f, 0.04f, 1.f), FLinearColor(0.55f, 0.72f, 0.92f, 1.f) },
			{ TEXT("PEN"),  FString::Printf(TEXT("%.0f"), AS->GetArmorPenetration()),
			  FMath::Clamp(AS->GetArmorPenetration() / 60.f, 0.f, 1.f), FLinearColor(0.95f, 0.34f, 0.38f, 1.f) },
			{ TEXT("MOVE"), FString::Printf(TEXT("%.0f"), AS->GetMoveSpeed()),
			  FMath::Clamp((AS->GetMoveSpeed() - 300.f) / 700.f, 0.08f, 1.f), FLinearColor(0.32f, 0.96f, 0.72f, 1.f) },
			{ TEXT("LIFE"), FString::Printf(TEXT("%.0f%%"), AS->GetLifeSteal() * 100.f),
			  FMath::Clamp(AS->GetLifeSteal() / 0.45f, 0.f, 1.f), FLinearColor(0.96f, 0.22f, 0.42f, 1.f) },
			{ TEXT("CDR"),  FString::Printf(TEXT("%.0f%%"), AS->GetCooldownReduction() * 100.f),
			  FMath::Clamp(AS->GetCooldownReduction() / 0.65f, 0.f, 1.f), FLinearColor(0.76f, 0.38f, 1.0f, 1.f) },
			{ TEXT("JMP"),  FString::Printf(TEXT("+%.0f"), AS->GetBonusJumps()),
			  FMath::Clamp(AS->GetBonusJumps() / 4.f, 0.f, 1.f), FLinearColor(0.28f, 0.92f, 0.88f, 1.f) }
		};

		const float StartY = BodyY + 38.f;
		const float AvailH = BodyH - 52.f;
		const float CellGapX = 10.f;
		const float CellW = (Col2W - 24.f - CellGapX) * 0.5f;
		const int32 StatRows = 6;
		const float RowStep = AvailH / StatRows;

		for (int32 i = 0; i < StatCells.Num(); ++i)
		{
			const int32 Row = i / 2;
			const int32 Col = i % 2;
			const float CX = Col2X + 12.f + Col * (CellW + CellGapX);
			const float CY = StartY + Row * RowStep;
			const FStatCell& Cell = StatCells[i];

			DrawRect(FLinearColor(0.07f, 0.09f, 0.15f, 0.88f), CX, CY, CellW, RowStep - 10.f);
			DrawRect(FLinearColor(Cell.BarColor.R, Cell.BarColor.G, Cell.BarColor.B, 0.55f), CX, CY, 2.5f, RowStep - 10.f);

			DrawShadowedText(Cell.Label, FLinearColor(0.76f, 0.84f, 0.94f, 0.95f), CX + 8.f, CY + 6.f, GEngine->GetSmallFont(), 0.82f);
			DrawRightAlignedText(Cell.ValueText, FLinearColor::White, CX + CellW - 7.f, CY + 6.f, GEngine->GetSmallFont(), 0.84f);

			const float BarY = CY + FMath::Max(26.f, (RowStep - 10.f) - 18.f);
			DrawProgressBar(CX + 7.f, BarY, CellW - 14.f, 10.f, Cell.NormPct, Cell.BarColor, FLinearColor(0.04f, 0.06f, 0.10f, 0.95f), TEXT(""));
		}
	}

	// -------------------- RIGHT PANEL: RELIC COLLECTION (Pure Visual 72x72 Icon Grid!) --------------------
	DrawStylizedCard(Col3X, BodyY, Col3W, BodyH, FLinearColor(0.05f, 0.07f, 0.12f, 0.92f), FLinearColor(0.76f, 0.38f, 1.0f, 0.88f), 2.5f, false);
	DrawShadowedText(TEXT("RELIC COLLECTION"), FLinearColor(0.86f, 0.64f, 1.0f, 1.f), Col3X + 12.f, BodyY + 10.f, GEngine->GetSmallFont(), 0.94f);

	const int32 TotalStacks = Rel ? Rel->GetTotalRelicCount() : 0;
	DrawPillBadge(
		Col3X + Col3W - 80.f, BodyY + 8.f, 68.f, 19.f,
		FString::Printf(TEXT("%d TOTAL"), TotalStacks),
		FLinearColor(0.13f, 0.08f, 0.22f, 0.94f),
		FLinearColor(0.76f, 0.38f, 1.0f, 0.82f),
		FLinearColor(0.92f, 0.80f, 1.0f, 1.f), 0.76f);

	const float RelGridY = BodyY + 38.f;
	const float RelAvailH = BodyH - 50.f;
	const float RelInnerW = Col3W - 24.f;

	if (!Rel || Rel->Relics.Entries.Num() == 0)
	{
		DrawCenteredText(TEXT("No Relics Collected"), FLinearColor(0.62f, 0.70f, 0.82f, 0.85f), Col3X + Col3W * 0.5f, RelGridY + 48.f, GEngine->GetSmallFont(), 0.94f);
	}
	else
	{
		const int32 NumEntries = Rel->Relics.Entries.Num();
		const int32 GridCols = (RelInnerW >= 360.f) ? 3 : 2;
		const float CellGapX = 10.f;
		const float CellGapY = 12.f;
		const float CellW = (RelInnerW - (GridCols - 1) * CellGapX) / GridCols;
		const float IconSz = 72.f;
		const float CellH = IconSz + 36.f; // 72px painted icon + 1-line name + 1-line short stat tag
		const int32 MaxRows = FMath::Max(1, FMath::FloorToInt((RelAvailH + CellGapY) / (CellH + CellGapY)));
		const int32 MaxShown = GridCols * MaxRows;
		const int32 ShowCount = FMath::Min(NumEntries, MaxShown);

		for (int32 i = 0; i < ShowCount; ++i)
		{
			const FDuckRelicEntry& E = Rel->Relics.Entries[i];
			if (!E.Relic) continue;

			const int32 Row = i / GridCols;
			const int32 Col = i % GridCols;
			const float CellX = Col3X + 12.f + Col * (CellW + CellGapX);
			const float CellY = RelGridY + Row * (CellH + CellGapY);
			const FLinearColor RarityCol = DuckColors::GetRarityColor(E.Relic->Rarity);

			// Subtle tile card backing
			DrawRect(FLinearColor(0.07f, 0.09f, 0.16f, 0.82f), CellX, CellY, CellW, CellH);
			DrawRect(FLinearColor(RarityCol.R, RarityCol.G, RarityCol.B, 0.55f), CellX, CellY, CellW, 2.f);

			// Centered 72x72 painted Relic Logo
			const float IconX = CellX + (CellW - IconSz) * 0.5f;
			const float IconY = CellY + 4.f;
			DrawRelicIconOrEmblem(E.Relic, IconX, IconY, IconSz);

			// Bold xN stack pill in bottom-right of the icon
			const FString StackStr = FString::Printf(TEXT("x%d"), E.StackCount);
			const float StackW = FMath::Max(24.f, StackStr.Len() * 7.f + 8.f);
			DrawPillBadge(
				IconX + IconSz - StackW - 3.f, IconY + IconSz - 18.f, StackW, 15.f,
				StackStr,
				FLinearColor(0.03f, 0.04f, 0.08f, 0.95f),
				RarityCol, FLinearColor::White, 0.78f);

			// Crisp 1-line short name underneath
			const FString RelName = E.Relic->DisplayName.ToString();
			float TW = 0.f, TH = 0.f;
			float NameScale = 0.78f;
			GetTextSize(RelName, TW, TH, GEngine->GetSmallFont(), NameScale);
			if (TW > CellW - 6.f && TW > 1.f)
			{
				NameScale = FMath::Clamp(((CellW - 6.f) / TW) * NameScale, 0.60f, 0.78f);
			}
			DrawCenteredText(RelName, RarityCol, CellX + CellW * 0.5f, IconY + IconSz + 3.f, GEngine->GetSmallFont(), NameScale);

			// Crisp 1-line short stat tag (+12% CRIT, +10% SPD, etc.)
			const FString StatTag = DuckHudHelpers::FormatSingleShortStat(E.Relic);
			DrawCenteredText(StatTag, FLinearColor(0.80f, 0.90f, 0.98f, 0.92f), CellX + CellW * 0.5f, IconY + IconSz + 17.f, GEngine->GetSmallFont(), 0.72f);
		}

		if (NumEntries > ShowCount)
		{
			DrawCenteredText(
				FString::Printf(TEXT("+%d more relics"), NumEntries - ShowCount),
				FLinearColor(0.75f, 0.82f, 0.94f, 0.90f),
				Col3X + Col3W * 0.5f, BodyY + BodyH - 18.f, GEngine->GetSmallFont(), 0.80f);
		}
	}
}

void ADuckHUD::DrawClassSelectionModal(ADuckPlayerState* PS)
{
	if (!PS) return;

	DrawRect(FLinearColor(0.01f, 0.02f, 0.05f, 0.76f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);

	const float ModalW = FMath::Clamp(Canvas->ClipX * 0.78f, 840.f, 1020.f);
	const float ModalH = FMath::Clamp(Canvas->ClipY * 0.78f, 510.f, 590.f);
	const float X = (Canvas->ClipX - ModalW) * 0.5f;
	const float Y = (Canvas->ClipY - ModalH) * 0.5f;

	DrawStylizedCard(X, Y, ModalW, ModalH, FLinearColor(0.03f, 0.05f, 0.09f, 0.96f), FLinearColor(0.32f, 0.86f, 1.0f, 1.f), 4.f, true);

	// Header
	const float HeaderH = 52.f;
	DrawRect(FLinearColor(0.06f, 0.09f, 0.16f, 0.94f), X + 2.f, Y + 4.f, ModalW - 4.f, HeaderH);
	DrawShadowedText(TEXT("SELECT GUARDIAN CLASS"), FLinearColor(0.42f, 0.94f, 1.0f, 1.f), X + 20.f, Y + 17.f, GEngine->GetMediumFont(), 1.10f);

	DrawPillBadge(
		X + ModalW - 114.f, Y + 16.f, 96.f, 25.f,
		TEXT("[C] CLOSE"),
		FLinearColor(0.14f, 0.08f, 0.12f, 0.95f),
		FLinearColor(0.95f, 0.42f, 0.48f, 0.85f),
		FLinearColor(1.f, 0.88f, 0.90f, 1.f), 0.84f);

	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!Reg) return;

	const auto& AllClasses = Reg->GetAllClasses();
	const int32 NumCards = FMath::Min(AllClasses.Num(), 2);
	if (NumCards <= 0) return;

	const float Pad = 20.f;
	const float CardGap = 18.f;
	const float CardW = (ModalW - Pad * 2.f - CardGap * (NumCards - 1)) / NumCards;
	const float CardY = Y + HeaderH + 18.f;
	const float CardH = ModalH - HeaderH - 34.f;

	const UDuckCharacterClassData* CurrentCls = PS->GetSelectedClass();

	for (int32 i = 0; i < NumCards; ++i)
	{
		UDuckCharacterClassData* C = AllClasses[i];
		if (!C) continue;

		const float CX = X + Pad + i * (CardW + CardGap);
		const bool bIsSelected = (CurrentCls == C);
		const FLinearColor BannerCol = bIsSelected ? C->AccentColor : C->PrimaryColor;

		DrawStylizedCard(CX, CardY, CardW, CardH, FLinearColor(0.05f, 0.07f, 0.13f, 0.95f), BannerCol, 5.f, true);

		// Hero header strip
		DrawRect(FLinearColor(C->PrimaryColor.R, C->PrimaryColor.G, C->PrimaryColor.B, 0.18f), CX + 2.f, CardY + 5.f, CardW - 4.f, 60.f);

		DrawPillBadge(
			CX + 14.f, CardY + 18.f, 34.f, 28.f,
			FString::Printf(TEXT("[%d]"), i + 1),
			FLinearColor(0.08f, 0.11f, 0.18f, 0.95f),
			BannerCol, BannerCol, 1.0f);

		DrawShadowedText(C->DisplayName.ToString(), C->AccentColor, CX + 58.f, CardY + 13.f, GEngine->GetMediumFont(), 1.15f);
		DrawShadowedText(C->RoleTitle.ToString().ToUpper(), FLinearColor(0.84f, 0.90f, 0.98f, 0.95f), CX + 58.f, CardY + 40.f, GEngine->GetSmallFont(), 0.86f);

		if (bIsSelected)
		{
			DrawPillBadge(
				CX + CardW - 92.f, CardY + 18.f, 78.f, 22.f,
				TEXT("SELECTED"),
				FLinearColor(0.08f, 0.22f, 0.14f, 0.95f),
				FLinearColor(0.28f, 1.f, 0.56f, 0.95f),
				FLinearColor(0.75f, 1.f, 0.86f, 1.f), 0.78f);
		}

		// Concise 1-line archetype tag (zero mid-word wrapping!)
		const FString OneLiner = DuckHudHelpers::GetClassArchetypeOneLiner(C);
		float DescW = 0.f, DescH = 0.f;
		float DescScale = 0.84f;
		GetTextSize(OneLiner, DescW, DescH, GEngine->GetSmallFont(), DescScale);
		if (DescW > CardW - 28.f && DescW > 1.f)
		{
			DescScale = FMath::Clamp(((CardW - 28.f) / DescW) * DescScale, 0.68f, 0.84f);
		}
		DrawShadowedText(OneLiner, FLinearColor(0.84f, 0.90f, 0.98f, 0.95f), CX + 14.f, CardY + 74.f, GEngine->GetSmallFont(), DescScale);

		// Stat Bars (DrawProgressBar now includes dark contrast scrim behind labels & numbers!)
		const float StatY = CardY + 100.f;
		const float BarW = CardW - 28.f;

		const float VitalityPct = FMath::Clamp((C->BaseMaxHealth + C->BaseMaxShield + C->BaseArmor * 2.f) / 360.f, 0.15f, 1.f);
		const float OffensePct  = FMath::Clamp((C->BaseAttackPower * C->BaseAttackSpeed * (1.f + C->BaseCritChance)) / 42.f, 0.15f, 1.f);
		const float MobilityPct = FMath::Clamp((C->BaseMoveSpeed - 420.f) / 320.f, 0.20f, 1.f);

		DrawProgressBar(CX + 14.f, StatY,        BarW, 19.f, VitalityPct, FLinearColor(0.18f, 0.82f, 0.42f, 1.f), FLinearColor(0.08f, 0.11f, 0.16f, 0.92f),
			TEXT("VITALITY"), FString::Printf(TEXT("%.0f HP / %.0f SHD"), C->BaseMaxHealth, C->BaseMaxShield), 5);
		DrawProgressBar(CX + 14.f, StatY + 25.f, BarW, 19.f, OffensePct,  FLinearColor(0.96f, 0.54f, 0.16f, 1.f), FLinearColor(0.08f, 0.11f, 0.16f, 0.92f),
			TEXT("DAMAGE"),   FString::Printf(TEXT("%.0f ATK  ·  %.0f%% CRIT"), C->BaseAttackPower, C->BaseCritChance * 100.f), 5);
		DrawProgressBar(CX + 14.f, StatY + 50.f, BarW, 19.f, MobilityPct, FLinearColor(0.22f, 0.82f, 0.98f, 1.f), FLinearColor(0.08f, 0.11f, 0.16f, 0.92f),
			TEXT("MOBILITY"), FString::Printf(TEXT("%.0f SPD"), C->BaseMoveSpeed), 5);

		// 4 Ability Rows with 36x36 painted T_Icon_Skill_* logos!
		float AbY = StatY + 80.f;
		DrawShadowedText(TEXT("ABILITY KIT"), C->AccentColor, CX + 14.f, AbY, GEngine->GetSmallFont(), 0.86f);
		AbY += 20.f;

		struct FClassAbSlot
		{
			TSubclassOf<UDuckGameplayAbility> Cls;
			const TCHAR* Key;
		};
		const TArray<FClassAbSlot> Kit = {
			{ C->PrimaryAbility,   TEXT("LMB") },
			{ C->SecondaryAbility, TEXT("RMB") },
			{ C->UtilityAbility,   TEXT("SHIFT") },
			{ C->SpecialAbility,   TEXT("R") }
		};

		const float KitAvailH = FMath::Max(164.f, (CardY + CardH - 46.f) - AbY);
		const float KitRowH = FMath::Clamp(KitAvailH / 4.f, 42.f, 52.f);

		for (int32 k = 0; k < Kit.Num(); ++k)
		{
			const float KY = AbY + k * KitRowH;
			const float RowBoxH = KitRowH - 5.f;
			const UDuckGameplayAbility* CDO = Kit[k].Cls ? Kit[k].Cls->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
			const FLinearColor AbCol = CDO ? CDO->AbilityAccentColor : C->AccentColor;

			DrawRect(FLinearColor(0.08f, 0.10f, 0.18f, 0.88f), CX + 14.f, KY, CardW - 28.f, RowBoxH);
			DrawRect(AbCol, CX + 14.f, KY, 3.f, RowBoxH);

			// 36x36 painted Skill Icon logo
			const float IconSz = FMath::Min(36.f, RowBoxH - 4.f);
			const float IconY = KY + (RowBoxH - IconSz) * 0.5f;
			DrawAbilityIconTile(CDO, CX + 22.f, IconY, IconSz, AbCol, 0.f);

			// Keycap badge + ability name + short crisp label
			const float TextX = CX + 22.f + IconSz + 10.f;
			DrawPillBadge(
				TextX, KY + 5.f, 40.f, 16.f,
				Kit[k].Key,
				FLinearColor(0.05f, 0.08f, 0.14f, 0.95f),
				AbCol, AbCol, 0.70f);

			if (CDO)
			{
				DrawShadowedText(CDO->AbilityDisplayName.ToString(), FLinearColor::White, TextX + 46.f, KY + 4.f, GEngine->GetSmallFont(), 0.88f);
				DrawRightAlignedText(FString::Printf(TEXT("%.1fs"), CDO->BaseCooldown), FLinearColor(0.72f, 0.82f, 0.94f, 0.92f), CX + CardW - 22.f, KY + 5.f, GEngine->GetSmallFont(), 0.78f);
				DrawShadowedText(DuckHudHelpers::GetAbilityShortTag(CDO), FLinearColor(0.70f, 0.78f, 0.90f, 0.90f), TextX, KY + 23.f, GEngine->GetSmallFont(), 0.76f);
			}
		}

		// Bottom selection call-to-action bar
		const float BtnY = CardY + CardH - 36.f;
		DrawPillBadge(
			CX + 14.f, BtnY, CardW - 28.f, 26.f,
			bIsSelected
				? FString::Printf(TEXT("ACTIVE GUARDIAN  (%s)"), *C->DisplayName.ToString())
				: FString::Printf(TEXT("PRESS [%d] TO SELECT %s"), i + 1, *C->DisplayName.ToString()),
			bIsSelected ? FLinearColor(0.08f, 0.22f, 0.14f, 0.95f) : FLinearColor(C->PrimaryColor.R * 0.28f, C->PrimaryColor.G * 0.28f, C->PrimaryColor.B * 0.28f, 0.95f),
			BannerCol,
			FLinearColor::White, 0.86f);
	}
}
