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
#include "CanvasItem.h"
#include "Framework/Application/SlateApplication.h"
#include "Fonts/FontMeasure.h"
#include "EngineUtils.h"

namespace DuckHudHelpers
{
	// Convert intended sRGB display color (0..255) into true linear space so Canvas DrawRect
	// renders rich dark-mythic obsidian/ink instead of gamma-washed grey.
	static FLinearColor SRGB(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor Out = FLinearColor::FromSRGBColor(FColor(R, G, B, 255));
		Out.A = A;
		return Out;
	}

	static FLinearColor WithAlpha(const FLinearColor& C, float A)
	{
		return FLinearColor(C.R, C.G, C.B, A);
	}

	static FLinearColor ScaleRGB(const FLinearColor& C, float Mult, float A)
	{
		return FLinearColor(
			FMath::Clamp(C.R * Mult, 0.f, 4.f),
			FMath::Clamp(C.G * Mult, 0.f, 4.f),
			FMath::Clamp(C.B * Mult, 0.f, 4.f),
			A);
	}

	// --- Wukong-Inspired Dark-Mythic Ink / Parchment / Aged-Gold Palette ---
	static FLinearColor InkDeep(float A = 0.96f)         { return SRGB(9, 10, 14, A); }       // #090A0E
	static FLinearColor InkPanel(float A = 0.95f)        { return SRGB(17, 19, 26, A); }      // #11131A
	static FLinearColor InkRecessed(float A = 0.98f)     { return SRGB(6, 7, 11, A); }        // #06070B
	static FLinearColor ParchmentIvory(float A = 1.f)    { return SRGB(240, 231, 213, A); }   // #F0E7D5
	static FLinearColor MutedStone(float A = 1.f)        { return SRGB(154, 163, 181, A); }   // #9AA3B5 (>=4.8:1)
	static FLinearColor WeatheredSlate(float A = 1.f)    { return SRGB(111, 123, 147, A); }   // #6F7B93 (>=3.6:1)
	static FLinearColor AgedGold(float A = 1.f)          { return SRGB(216, 182, 115, A); }   // #D8B673
	static FLinearColor BurnishedGold(float A = 1.f)     { return SRGB(243, 213, 141, A); }   // #F3D58D
	static FLinearColor JadeVital(float A = 1.f)         { return SRGB(60, 168, 114, A); }    // #3CA872
	static FLinearColor CinnabarRed(float A = 1.f)       { return SRGB(201, 66, 59, A); }     // #C9423B
	static FLinearColor CelestialAzure(float A = 1.f)    { return SRGB(79, 170, 209, A); }    // #4FAAD1
	static FLinearColor ImperialCrimson(float A = 1.f)   { return SRGB(184, 53, 48, A); }     // #B83530
	static FLinearColor AmethystAccent(float A = 1.f)    { return SRGB(172, 112, 232, A); }
	static FLinearColor MoltenCritGold(float A = 1.f)    { return SRGB(255, 208, 90, A); }    // #FFD05A
	static FLinearColor IronRim(float A = 1.f)           { return SRGB(46, 52, 66, A); }

	static FLinearColor GetRichRarityColor(EDuckRarity Rarity, float A = 1.f)
	{
		switch (Rarity)
		{
		case EDuckRarity::Common:    return SRGB(188, 196, 210, A);
		case EDuckRarity::Uncommon:  return SRGB(72, 204, 132, A);
		case EDuckRarity::Rare:      return SRGB(79, 170, 238, A);
		case EDuckRarity::Epic:      return SRGB(184, 112, 244, A);
		case EDuckRarity::Legendary: return SRGB(246, 186, 68, A);
		default:                     return ParchmentIvory(A);
		}
	}

	static const TCHAR* GetRomanNumeral(int32 Index1Based)
	{
		static const TCHAR* Numerals[] = {
			TEXT("I"), TEXT("II"), TEXT("III"), TEXT("IV"),
			TEXT("V"), TEXT("VI"), TEXT("VII"), TEXT("VIII"),
			TEXT("IX"), TEXT("X"), TEXT("XI"), TEXT("XII")
		};
		if (Index1Based >= 1 && Index1Based <= 12)
		{
			return Numerals[Index1Based - 1];
		}
		return TEXT("◇");
	}

	static float EaseOutCubic(float T)
	{
		const float Clamped = FMath::Clamp(T, 0.f, 1.f);
		return 1.f - FMath::Pow(1.f - Clamped, 3.f);
	}

	static float EaseOutBack(float T)
	{
		const float Clamped = FMath::Clamp(T, 0.f, 1.f);
		const float C1 = 2.10f;
		const float C3 = C1 + 1.f;
		return 1.f + C3 * FMath::Pow(Clamped - 1.f, 3.f) + C1 * FMath::Pow(Clamped - 1.f, 2.f);
	}

	static void AccumulateStatBonus(FDuckStatBonus& Dest, const FDuckStatBonus& Add, int32 Stacks)
	{
		const float Mult = static_cast<float>(FMath::Max(1, Stacks));
		Dest.MaxHealth         += Add.MaxHealth * Mult;
		Dest.MaxShield         += Add.MaxShield * Mult;
		Dest.AttackPower       += Add.AttackPower * Mult;
		Dest.AttackSpeed       += Add.AttackSpeed * Mult;
		Dest.CritChance        += Add.CritChance * Mult;
		Dest.CritMultiplier    += Add.CritMultiplier * Mult;
		Dest.Armor             += Add.Armor * Mult;
		Dest.ArmorPenetration  += Add.ArmorPenetration * Mult;
		Dest.MoveSpeed         += Add.MoveSpeed * Mult;
		Dest.CooldownReduction += Add.CooldownReduction * Mult;
		Dest.LifeSteal         += Add.LifeSteal * Mult;
		Dest.GoldMultiplier    += Add.GoldMultiplier * Mult;
		Dest.BonusJumps        += Add.BonusJumps * Mult;
	}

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

	static FString GetProcFriendlyLabel(EDuckRelicProcType ProcType)
	{
		switch (ProcType)
		{
		case EDuckRelicProcType::ChainLightning: return TEXT("Chain Lightning");
		case EDuckRelicProcType::ExplosiveNova:  return TEXT("Ember Nova");
		case EDuckRelicProcType::VampiricHeal:   return TEXT("Crit Life Drain");
		case EDuckRelicProcType::TempFrenzyBuff: return TEXT("Battle Frenzy");
		case EDuckRelicProcType::HomingMissiles: return TEXT("Arcane Shards");
		case EDuckRelicProcType::FrostZone:      return TEXT("Frost Domain");
		case EDuckRelicProcType::GrantBarrier:   return TEXT("Aegis Barrier");
		default:                                 return TEXT("");
		}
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
			const FString ProcLabel = GetProcFriendlyLabel(Relic->Procs[0].ProcType);
			if (!ProcLabel.IsEmpty())
			{
				return ProcLabel.ToUpper();
			}
		}
		return TEXT("PASSIVE");
	}

	static FString BuildRelicSummaryLine(const UDuckRelicData* Relic, int32 StackCount)
	{
		if (!Relic) return TEXT("");
		TArray<FString> Parts = ExtractStatChips(Relic->PassiveStatBonus, 2);
		if (Relic->Procs.Num() > 0)
		{
			const FString ProcStr = GetProcFriendlyLabel(Relic->Procs[0].ProcType);
			if (!ProcStr.IsEmpty())
			{
				Parts.Add(ProcStr);
			}
		}
		if (StackCount > 1)
		{
			Parts.Insert(FString::Printf(TEXT("Stack x%d"), StackCount), 0);
		}
		if (Parts.Num() == 0 && !Relic->Description.IsEmpty())
		{
			return Relic->Description.ToString();
		}
		return FString::Join(Parts, TEXT("  ·  "));
	}

	static FString BuildItemSummaryLine(const UDuckItemData* Item, int32 Quantity)
	{
		if (!Item) return TEXT("");
		TArray<FString> Parts;
		if (Item->Category == EDuckItemCategory::Weapon || Item->Category == EDuckItemCategory::Armor)
		{
			Parts = ExtractStatChips(Item->EquipStatBonus, 3);
		}
		else if (Item->Category == EDuckItemCategory::Consumable)
		{
			if (Item->ConsumableHealAmount >= 1.f)
			{
				Parts.Add(FString::Printf(TEXT("+%.0f HP"), Item->ConsumableHealAmount));
			}
			if (Item->ConsumableShieldAmount >= 1.f)
			{
				Parts.Add(FString::Printf(TEXT("+%.0f Shield"), Item->ConsumableShieldAmount));
			}
			TArray<FString> BuffChips = ExtractStatChips(Item->ConsumableTempBuff, 2);
			Parts.Append(BuffChips);
			if (Quantity > 1)
			{
				Parts.Insert(FString::Printf(TEXT("x%d"), Quantity), 0);
			}
		}
		if (Parts.Num() == 0 && !Item->Description.IsEmpty())
		{
			return Item->Description.ToString();
		}
		return FString::Join(Parts, TEXT("  ·  "));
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

	static FString GetConciseAbilityName(const UDuckGameplayAbility* CDO)
	{
		if (!CDO) return TEXT("");
		const FString Raw = CDO->AbilityDisplayName.ToString();
		TArray<FString> Words;
		Raw.ParseIntoArrayWS(Words);
		if (Words.Num() <= 2)
		{
			return Raw;
		}
		return Words[0] + TEXT(" ") + Words[1];
	}

	static FString GetConciseConsumableLabel(const UDuckItemData* Item)
	{
		if (!Item) return TEXT("");
		const FString Name = Item->DisplayName.ToString();
		if (Name.Contains(TEXT("Elixir"))) return TEXT("Elixir");
		if (Name.Contains(TEXT("Tonic")))  return TEXT("Tonic");
		if (Name.Contains(TEXT("Potion"))) return TEXT("Potion");
		TArray<FString> Words;
		Name.ParseIntoArrayWS(Words);
		return Words.Num() > 0 ? Words[0] : Name;
	}

	static FString GetClassArchetypeOneLiner(const UDuckCharacterClassData* C)
	{
		if (!C) return TEXT("");
		const FString IdLower = C->ClassId.ToString().ToLower();
		const FString NameLower = C->DisplayName.ToString().ToLower();
		if (IdLower.Contains(TEXT("strider")) || NameLower.Contains(TEXT("strider")))
		{
			return TEXT("Agile ranged skirmisher · Arcane bolts, rail volley & turret");
		}
		if (IdLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("aegis")))
		{
			return TEXT("Heavy melee vanguard · Sweeping cleave, shockwave & leap slam");
		}
		return C->RoleTitle.ToString();
	}

	static FString GetAbilityShortTag(const UDuckGameplayAbility* CDO)
	{
		if (!CDO) return TEXT("Active Skill");
		const FString Name = CDO->AbilityDisplayName.ToString();
		if (Name.Contains(TEXT("Bolt")) || Name.Contains(TEXT("Arcane")))
			return TEXT("Rapid bolts · High crit");
		if (Name.Contains(TEXT("Rail")) || Name.Contains(TEXT("Chrono")))
			return TEXT("Piercing 3-bolt volley");
		if (Name.Contains(TEXT("Dash")) || Name.Contains(TEXT("Phase")))
			return TEXT("Invulnerable blink dodge");
		if (Name.Contains(TEXT("Sentinel")) || Name.Contains(TEXT("Turret")))
			return TEXT("Autonomous sentry turret");
		if (Name.Contains(TEXT("Cleave")) || Name.Contains(TEXT("Storm")))
			return TEXT("3-hit sweeping cleave");
		if (Name.Contains(TEXT("Shockwave")) || Name.Contains(TEXT("Aegis")))
			return TEXT("Stun wave + shield barrier");
		if (Name.Contains(TEXT("Leap")) || Name.Contains(TEXT("Slam")) || Name.Contains(TEXT("Skybreaker")))
			return TEXT("Aerial vault & AoE slam");

		return FString::Printf(TEXT("%.1fs cooldown"), CDO->BaseCooldown);
	}
}

using namespace DuckHudHelpers;

ADuckHUD::ADuckHUD()
{
}

void ADuckHUD::AddDamageFeedback(const FDuckDamageFeedback& Feedback)
{
	FDuckActiveDamageNumber Entry;
	Entry.Data = Feedback;
	Entry.TotalLifetime = Feedback.bIsCritical ? 1.05f : 0.80f;
	Entry.RemainingTime = Entry.TotalLifetime;
	Entry.Velocity = FVector(FMath::FRandRange(-34.f, 34.f), FMath::FRandRange(-34.f, 34.f), 115.f);
	ActiveDamageNumbers.Add(Entry);

	if (!Feedback.bIsHeal)
	{
		HitmarkerTimer = 0.16f;
		bHitmarkerCrit = Feedback.bIsCritical;
	}
}

void ADuckHUD::EnqueueRelicReveal(const UDuckRelicData* Relic, int32 NewStackCount)
{
	if (!Relic) return;

	FDuckLootRevealBanner Banner;
	Banner.bIsRelic = true;
	Banner.Rarity = Relic->Rarity;
	Banner.RarityColor = GetRichRarityColor(Relic->Rarity);
	Banner.StackOrQty = FMath::Max(1, NewStackCount);
	Banner.CategoryLabel = (Banner.StackOrQty > 1)
		? FString::Printf(TEXT("%s RELIC ACQUIRED  ·  x%d"), *DuckColors::GetRarityName(Relic->Rarity).ToUpper(), Banner.StackOrQty)
		: FString::Printf(TEXT("%s RELIC ACQUIRED"), *DuckColors::GetRarityName(Relic->Rarity).ToUpper());
	Banner.DisplayName = Relic->DisplayName.ToString();
	Banner.SummaryLine = BuildRelicSummaryLine(Relic, Banner.StackOrQty);
	Banner.IconTex = GetIconForRelic(Relic);
	Banner.FallbackGlyph = Relic->ShortGlyph;
	Banner.Elapsed = 0.f;
	Banner.Duration = 3.20f;

	LootRevealQueue.Add(MoveTemp(Banner));
}

void ADuckHUD::EnqueueItemReveal(const UDuckItemData* Item, int32 Quantity, bool bAutoEquipped)
{
	if (!Item) return;

	FDuckLootRevealBanner Banner;
	Banner.bIsRelic = false;
	Banner.Rarity = Item->Rarity;
	Banner.RarityColor = GetRichRarityColor(Item->Rarity);
	Banner.StackOrQty = FMath::Max(1, Quantity);

	if (bAutoEquipped)
	{
		Banner.CategoryLabel = (Item->Category == EDuckItemCategory::Weapon)
			? TEXT("WEAPON EQUIPPED")
			: TEXT("ARMOR EQUIPPED");
	}
	else if (Item->Category == EDuckItemCategory::Weapon)
	{
		Banner.CategoryLabel = FString::Printf(TEXT("%s WEAPON ACQUIRED"), *DuckColors::GetRarityName(Item->Rarity).ToUpper());
	}
	else if (Item->Category == EDuckItemCategory::Armor)
	{
		Banner.CategoryLabel = FString::Printf(TEXT("%s ARMOR ACQUIRED"), *DuckColors::GetRarityName(Item->Rarity).ToUpper());
	}
	else
	{
		Banner.CategoryLabel = TEXT("ITEM ACQUIRED");
	}

	Banner.DisplayName = Item->DisplayName.ToString();
	Banner.SummaryLine = BuildItemSummaryLine(Item, Banner.StackOrQty);
	Banner.IconTex = GetIconForItem(Item);
	Banner.FallbackGlyph = GetCategoryShortTag(Item->Category);
	Banner.Elapsed = 0.f;
	Banner.Duration = 3.20f;

	LootRevealQueue.Add(MoveTemp(Banner));
}

// ============================================================================
// VECTOR FREETYPE TYPOGRAPHY SYSTEM (ZERO BITMAP SCALING)
// ============================================================================

void ADuckHUD::EnsureFontsLoaded()
{
	if (bFontsInitialized)
	{
		return;
	}
	bFontsInitialized = true;

	UFont* FallbackRoboto = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));

	SerifFont = LoadObject<UFont>(nullptr, TEXT("/Game/Duck/UI/Fonts/F_DuckSerif.F_DuckSerif"));
	if (!SerifFont)
	{
		SerifFont = FallbackRoboto;
	}

	SansFont = LoadObject<UFont>(nullptr, TEXT("/Game/Duck/UI/Fonts/F_DuckSans.F_DuckSans"));
	if (!SansFont)
	{
		SansFont = FallbackRoboto;
	}
}

FSlateFontInfo ADuckHUD::MakeFontInfo(EDuckTextStyle Style, float SizeOverride, float OutlineAlphaScale)
{
	EnsureFontsLoaded();

	UFont* ChosenFont = SansFont;
	FName Typeface = FName(TEXT("Regular"));
	float BasePt = 15.f;
	int32 OutlinePx = 1;

	switch (Style)
	{
	case EDuckTextStyle::BannerDisplay:
		ChosenFont = SerifFont;
		Typeface = FName(TEXT("Bold"));
		BasePt = 34.f;
		OutlinePx = 2;
		break;
	case EDuckTextStyle::HeroTitle:
		ChosenFont = SerifFont;
		Typeface = FName(TEXT("Bold"));
		BasePt = 28.f;
		OutlinePx = 2;
		break;
	case EDuckTextStyle::SectionHeader:
		ChosenFont = SerifFont;
		Typeface = FName(TEXT("Bold"));
		BasePt = 20.f;
		OutlinePx = 1;
		break;
	case EDuckTextStyle::HudNumeric:
		ChosenFont = SansFont;
		Typeface = FName(TEXT("Bold"));
		BasePt = 18.f;
		OutlinePx = 2;
		break;
	case EDuckTextStyle::BodyReadable:
		ChosenFont = SansFont;
		Typeface = FName(TEXT("Regular"));
		BasePt = 15.f;
		OutlinePx = 1;
		break;
	case EDuckTextStyle::BadgeCompact:
		ChosenFont = SansFont;
		Typeface = FName(TEXT("Bold"));
		BasePt = 13.f;
		OutlinePx = 1;
		break;
	case EDuckTextStyle::DamageNormal:
		ChosenFont = SansFont;
		Typeface = FName(TEXT("Bold"));
		BasePt = 22.f;
		OutlinePx = 2;
		break;
	case EDuckTextStyle::DamageCrit:
		ChosenFont = SerifFont;
		Typeface = FName(TEXT("Bold"));
		BasePt = 32.f;
		OutlinePx = 3;
		break;
	}

	const float RequestedPt = (SizeOverride > 0.f) ? SizeOverride : BasePt;
	// Hard minimum floor: 13pt so text is always razor-sharp and readable!
	const float ScaledPt = static_cast<float>(FMath::Max(13, FMath::RoundToInt(RequestedPt * CachedUiScale)));

	FFontOutlineSettings Outline(OutlinePx, SRGB(5, 6, 9, 0.94f * FMath::Clamp(OutlineAlphaScale, 0.f, 1.f)));
	Outline.bApplyOutlineToDropShadows = false;

	return FSlateFontInfo(ChosenFont, ScaledPt, Typeface, Outline);
}

FVector2D ADuckHUD::MeasureStyledText(const FString& Text, EDuckTextStyle Style, float SizeOverride)
{
	if (Text.IsEmpty())
	{
		return FVector2D::ZeroVector;
	}

	const FSlateFontInfo FontInfo = MakeFontInfo(Style, SizeOverride);
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer())
	{
		const TSharedRef<FSlateFontMeasure> FontMeasure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
		return FVector2D(FontMeasure->Measure(Text, FontInfo, 1.0f));
	}

	// Ultra-safe headless fallback estimate
	const float EstH = FontInfo.Size * 1.33f;
	return FVector2D(Text.Len() * FontInfo.Size * 0.62f, EstH);
}

void ADuckHUD::DrawStyledText(
	const FString& Text,
	FLinearColor Color,
	float X,
	float Y,
	EDuckTextStyle Style,
	EDuckTextAlign Align,
	float SizeOverride,
	float ScaleMultiplier)
{
	if (!Canvas || Text.IsEmpty() || Color.A <= 0.005f)
	{
		return;
	}

	const FSlateFontInfo FontInfo = MakeFontInfo(Style, SizeOverride, Color.A);
	const FVector2D Measured = MeasureStyledText(Text, Style, SizeOverride) * ScaleMultiplier;

	float DrawX = X;
	if (Align == EDuckTextAlign::Center)
	{
		DrawX = X - Measured.X * 0.5f;
	}
	else if (Align == EDuckTextAlign::Right)
	{
		DrawX = X - Measured.X;
	}

	FCanvasTextItem TextItem(FVector2D(FMath::RoundToFloat(DrawX), FMath::RoundToFloat(Y)), FText::FromString(Text), FontInfo, Color);
	TextItem.Scale = FVector2D(ScaleMultiplier, ScaleMultiplier);
	TextItem.EnableShadow(SRGB(3, 4, 7, 0.86f * Color.A), FVector2D(1.5f, 1.8f));
	Canvas->DrawItem(TextItem);
}

void ADuckHUD::DrawFittedText(
	const FString& Text,
	FLinearColor Color,
	float X,
	float Y,
	float MaxWidth,
	EDuckTextStyle Style,
	EDuckTextAlign Align,
	float StartSizeOverride,
	float MinPointSize)
{
	if (!Canvas || Text.IsEmpty() || MaxWidth <= 8.f)
	{
		return;
	}

	// Determine base starting point size for the style
	float BasePt = StartSizeOverride;
	if (BasePt <= 0.f)
	{
		switch (Style)
		{
		case EDuckTextStyle::BannerDisplay: BasePt = 34.f; break;
		case EDuckTextStyle::HeroTitle:     BasePt = 28.f; break;
		case EDuckTextStyle::SectionHeader: BasePt = 20.f; break;
		case EDuckTextStyle::HudNumeric:    BasePt = 18.f; break;
		case EDuckTextStyle::BodyReadable:  BasePt = 15.f; break;
		case EDuckTextStyle::BadgeCompact:  BasePt = 13.f; break;
		case EDuckTextStyle::DamageNormal:  BasePt = 22.f; break;
		case EDuckTextStyle::DamageCrit:    BasePt = 32.f; break;
		}
	}

	const float HardMinPt = FMath::Max(13.f, MinPointSize);
	float ChosenPt = FMath::Max(HardMinPt, BasePt);

	// Step down integer point sizes instead of blurry canvas scaling
	FVector2D Measured = MeasureStyledText(Text, Style, ChosenPt);
	while (Measured.X > MaxWidth && ChosenPt > HardMinPt)
	{
		ChosenPt = FMath::Max(HardMinPt, ChosenPt - 1.f);
		Measured = MeasureStyledText(Text, Style, ChosenPt);
	}

	FString RenderText = Text;
	if (Measured.X > MaxWidth && RenderText.Len() > 4)
	{
		// Clean ellipsis truncation at HardMinPt if still wider than MaxWidth
		while (RenderText.Len() > 3)
		{
			RenderText.LeftChopInline(1);
			const FString Candidate = RenderText + TEXT("…");
			if (MeasureStyledText(Candidate, Style, ChosenPt).X <= MaxWidth)
			{
				RenderText = Candidate;
				break;
			}
		}
	}

	DrawStyledText(RenderText, Color, X, Y, Style, Align, ChosenPt, 1.0f);
}

void ADuckHUD::DrawInkRule(float X, float Y, float W, FLinearColor GoldColor, bool bCenterDiamond, float Progress)
{
	const float ClampedProg = FMath::Clamp(Progress, 0.f, 1.f);
	if (W <= 8.f || ClampedProg <= 0.01f || GoldColor.A <= 0.005f)
	{
		return;
	}

	const float CX = X + W * 0.5f;
	const float ActiveW = W * ClampedProg;
	const float StartX = CX - ActiveW * 0.5f;

	// Tapered calligraphic gold rule via smooth symmetrical alpha segments
	constexpr int32 Segs = 12;
	const float SegW = ActiveW / static_cast<float>(Segs);
	for (int32 i = 0; i < Segs; ++i)
	{
		const float U = (static_cast<float>(i) + 0.5f) / static_cast<float>(Segs); // 0..1
		const float CenterWeight = 1.f - FMath::Abs(U * 2.f - 1.f);                // 0 at ends, 1 at center
		const float AlphaCurve = FMath::Pow(CenterWeight, 0.65f);
		const float SX = StartX + i * SegW;

		// Soft recessed ink shadow beneath hairline
		DrawRect(SRGB(3, 4, 7, 0.72f * AlphaCurve * GoldColor.A), SX, Y + 1.f, SegW + 0.5f, 1.5f);
		// Tapered calligraphic gold stroke
		DrawRect(WithAlpha(GoldColor, GoldColor.A * (0.14f + 0.86f * AlphaCurve)), SX, Y, SegW + 0.5f, 1.2f);
	}

	if (bCenterDiamond)
	{
		const float CY = Y + 0.6f;
		const float R = 3.5f;
		DrawRect(InkDeep(0.95f * GoldColor.A), CX - R - 2.f, CY - R, (R + 2.f) * 2.f, R * 2.f);
		DrawLine(CX, CY - R, CX + R, CY, GoldColor, 1.4f);
		DrawLine(CX + R, CY, CX, CY + R, GoldColor, 1.4f);
		DrawLine(CX, CY + R, CX - R, CY, GoldColor, 1.4f);
		DrawLine(CX - R, CY, CX, CY - R, GoldColor, 1.4f);
		DrawRect(BurnishedGold(GoldColor.A), CX - 1.f, CY - 1.f, 2.f, 2.f);
	}
}

// ============================================================================
// ASSET & ICON CACHE
// ============================================================================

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

UTexture2D* ADuckHUD::GetPortraitForClass(const UDuckCharacterClassData* Cls)
{
	if (Cls)
	{
		const FString IdLower = Cls->ClassId.ToString().ToLower();
		const FString NameLower = Cls->DisplayName.ToString().ToLower();
		if (IdLower.Contains(TEXT("strider")) || NameLower.Contains(TEXT("strider")) || NameLower.Contains(TEXT("ranger")))
		{
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Strider.T_UI_Portrait_Strider"));
		}
		if (IdLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("vanguard")))
		{
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Aegis.T_UI_Portrait_Aegis"));
		}
	}
	return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Aegis.T_UI_Portrait_Aegis"));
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

	for (const FDuckRelicProcDefinition& Proc : Relic->Procs)
	{
		switch (Proc.ProcType)
		{
		case EDuckRelicProcType::ChainLightning: return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_ChainFeather.T_Icon_ChainFeather"));
		case EDuckRelicProcType::ExplosiveNova:  return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_NovaEgg.T_Icon_NovaEgg"));
		case EDuckRelicProcType::FrostZone:      return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_FrostQuill.T_Icon_FrostQuill"));
		case EDuckRelicProcType::VampiricHeal:   return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_VampiricFang.T_Icon_VampiricFang"));
		case EDuckRelicProcType::HomingMissiles: return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_AetherPrism.T_Icon_AetherPrism"));
		case EDuckRelicProcType::GrantBarrier:   return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_BastionSigil.T_Icon_BastionSigil"));
		case EDuckRelicProcType::TempFrenzyBuff: return LoadCachedTexture(TEXT("/Game/Duck/Textures/Icons/T_Icon_PhantomFeather.T_Icon_PhantomFeather"));
		default: break;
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

// ============================================================================
// DARK-MYTHIC CANVAS PRIMITIVES
// ============================================================================

void ADuckHUD::DrawGradientRect(float X, float Y, float W, float H, FLinearColor TopCol, FLinearColor BottomCol, int32 Steps)
{
	if (W <= 0.f || H <= 0.f) return;
	const int32 ClampedSteps = FMath::Clamp(Steps, 1, 32);
	if (ClampedSteps == 1)
	{
		DrawRect(TopCol, X, Y, W, H);
		return;
	}

	for (int32 i = 0; i < ClampedSteps; ++i)
	{
		const float Alpha = static_cast<float>(i) / static_cast<float>(ClampedSteps - 1);
		const FLinearColor Col = FMath::Lerp(TopCol, BottomCol, Alpha);
		const float Y0 = Y + (H * static_cast<float>(i)) / static_cast<float>(ClampedSteps);
		const float Y1 = Y + (H * static_cast<float>(i + 1)) / static_cast<float>(ClampedSteps);
		const float BandH = (Y1 - Y0) + ((i < ClampedSteps - 1) ? 0.5f : 0.f);
		DrawRect(Col, X, Y0, W, BandH);
	}
}

void ADuckHUD::DrawHorizontalFadeRect(float X, float Y, float W, float H, FLinearColor LeftCol, FLinearColor RightCol, int32 Steps)
{
	if (W <= 0.f || H <= 0.f) return;
	const int32 ClampedSteps = FMath::Clamp(Steps, 1, 32);
	if (ClampedSteps == 1)
	{
		DrawRect(LeftCol, X, Y, W, H);
		return;
	}

	for (int32 i = 0; i < ClampedSteps; ++i)
	{
		const float T = static_cast<float>(i) / static_cast<float>(ClampedSteps - 1);
		const FLinearColor Col = FMath::Lerp(LeftCol, RightCol, T);
		if (Col.A <= 0.002f) continue;
		const float X0 = X + (W * static_cast<float>(i)) / static_cast<float>(ClampedSteps);
		const float X1 = X + (W * static_cast<float>(i + 1)) / static_cast<float>(ClampedSteps);
		const float BandW = (X1 - X0) + ((i < ClampedSteps - 1) ? 0.5f : 0.f);
		DrawRect(Col, X0, Y, BandW, H);
	}
}

void ADuckHUD::DrawTaperedInkRibbon(float X, float Y, float W, float H, FLinearColor CenterCol, int32 Steps)
{
	if (W <= 4.f || H <= 2.f || CenterCol.A <= 0.004f) return;
	const int32 ClampedSteps = FMath::Clamp(Steps * 2, 24, 64);

	for (int32 i = 0; i < ClampedSteps; ++i)
	{
		const float U = (static_cast<float>(i) + 0.5f) / static_cast<float>(ClampedSteps); // 0..1
		const float DistFromEdge = 1.f - FMath::Abs(U * 2.f - 1.f);                        // 0 at ends, 1 at center
		// Flat rich middle (~56%), calligraphic feathered fade at tips
		const float EdgeFade = FMath::Clamp(DistFromEdge / 0.34f, 0.f, 1.f);
		const float SmoothAlpha = EdgeFade * EdgeFade * (3.f - 2.f * EdgeFade);
		if (SmoothAlpha <= 0.004f) continue;

		const float X0 = FMath::RoundToFloat(X + (W * static_cast<float>(i)) / static_cast<float>(ClampedSteps));
		const float X1 = FMath::RoundToFloat(X + (W * static_cast<float>(i + 1)) / static_cast<float>(ClampedSteps));
		const float BandW = X1 - X0;
		if (BandW <= 0.f) continue;
		DrawRect(WithAlpha(CenterCol, CenterCol.A * SmoothAlpha), X0, Y, BandW, H);
	}
}

void ADuckHUD::DrawOrnatePanel(float X, float Y, float W, float H, FLinearColor AccentCol, bool bDrawVignetteTexture, bool bGoldTrim, float BorderStrength)
{
	if (W <= 4.f || H <= 4.f) return;

	const float BS = FMath::Clamp(BorderStrength, 0.25f, 1.25f);
	const FLinearColor TrimCol = bGoldTrim ? AgedGold(0.88f * BS) : WithAlpha(AccentCol, 0.72f * BS);

	// 1. Atmospheric drop shadow
	DrawRect(SRGB(0, 0, 0, 0.34f), X - 2.f, Y + 4.f, W + 10.f, H + 12.f);
	DrawRect(SRGB(0, 0, 0, 0.64f), X + 3.f, Y + 6.f, W, H);

	// 2. Deep dark-mythic ink vertical gradient
	DrawGradientRect(X, Y, W, H, InkPanel(0.97f), InkDeep(0.98f), 12);

	// 3. Brushed obsidian grain texture at 46% visibility
	if (bDrawVignetteTexture)
	{
		if (UTexture2D* BgTex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_ObsidianPanelBg.T_UI_ObsidianPanelBg")))
		{
			DrawTexture(
				BgTex,
				X + 2.f, Y + 2.f, W - 4.f, H - 4.f,
				0.f, 0.f, 1.f, 1.f,
				SRGB(210, 218, 232, 0.46f),
				BLEND_Translucent);
		}
	}

	// 4. Subtle top gold sheen + bottom grounding shadow
	DrawGradientRect(
		X + 2.f, Y + 2.f, W - 4.f, FMath::Min(H * 0.20f, 44.f),
		WithAlpha(TrimCol, 0.08f * BS), WithAlpha(TrimCol, 0.f), 5);
	DrawGradientRect(
		X + 2.f, Y + H - FMath::Min(H * 0.16f, 36.f) - 2.f, W - 4.f, FMath::Min(H * 0.16f, 36.f),
		SRGB(0, 0, 0, 0.f), SRGB(0, 0, 0, 0.34f), 5);

	// 5. Recessed inner bezel groove
	const float In = 4.f;
	if (W > In * 2.f + 4.f && H > In * 2.f + 4.f)
	{
		const FLinearColor GrooveCol = SRGB(4, 5, 9, 0.88f);
		DrawRect(GrooveCol, X + In, Y + In, W - In * 2.f, 1.f);
		DrawRect(GrooveCol, X + In, Y + H - In - 1.f, W - In * 2.f, 1.f);
		DrawRect(GrooveCol, X + In, Y + In, 1.f, H - In * 2.f);
		DrawRect(GrooveCol, X + W - In - 1.f, Y + In, 1.f, H - In * 2.f);
	}

	// 6. Double-lined forged border (scales cleanly with BorderStrength for active vs dim cards)
	const FLinearColor OuterTopLeft = bGoldTrim ? AgedGold(0.92f * BS) : SRGB(56, 64, 80, 0.92f * BS);
	const FLinearColor OuterBotRight = bGoldTrim ? ScaleRGB(AgedGold(1.f), 0.52f, 0.90f * BS) : SRGB(28, 32, 42, 0.92f * BS);
	const float OuterT = (BS >= 0.85f) ? 2.0f : 1.5f;
	DrawRect(OuterTopLeft, X, Y, W, OuterT);
	DrawRect(OuterTopLeft, X, Y, OuterT, H);
	DrawRect(OuterBotRight, X, Y + H - OuterT, W, OuterT);
	DrawRect(OuterBotRight, X + W - OuterT, Y, OuterT, H);

	const FLinearColor InnerTrim = WithAlpha(TrimCol, 0.50f * BS);
	DrawRect(InnerTrim, X + 2.f, Y + 2.f, W - 4.f, 1.f);
	DrawRect(InnerTrim, X + 2.f, Y + H - 3.f, W - 4.f, 1.f);
	DrawRect(InnerTrim, X + 2.f, Y + 2.f, 1.f, H - 4.f);
	DrawRect(InnerTrim, X + W - 3.f, Y + 2.f, 1.f, H - 4.f);

	// Top accent filament
	DrawRect(WithAlpha(AccentCol, 0.88f * BS), X + 2.f, Y + 1.f, W - 4.f, 2.f);

	// 7. Corner filigree L-brackets
	const float Tick = FMath::Min(14.f, FMath::Min(W, H) * 0.13f);
	const float Th = 2.f;
	const FLinearColor CornerCol = bGoldTrim ? BurnishedGold(0.95f * BS) : WithAlpha(AccentCol, 0.85f * BS);

	DrawRect(CornerCol, X, Y, Tick, Th);
	DrawRect(CornerCol, X, Y, Th, Tick);
	DrawRect(CornerCol, X + W - Tick, Y, Tick, Th);
	DrawRect(CornerCol, X + W - Th, Y, Th, Tick);
	DrawRect(CornerCol, X, Y + H - Th, Tick, Th);
	DrawRect(CornerCol, X, Y + H - Tick, Th, Tick);
	DrawRect(CornerCol, X + W - Tick, Y + H - Th, Tick, Th);
	DrawRect(CornerCol, X + W - Th, Y + H - Tick, Th, Tick);
}

void ADuckHUD::DrawForgedSlot(float X, float Y, float Size, FLinearColor RarityCol, bool bOccupied, UTexture2D* IconTex, const FString& FallbackTag, float Alpha)
{
	if (Size <= 8.f || Alpha <= 0.005f) return;

	// 1. Subtle recessed drop shadow
	DrawRect(SRGB(0, 0, 0, 0.56f * Alpha), X + 2.f, Y + 3.f, Size, Size);

	// 2. Forged dark-iron recessed socket well
	if (UTexture2D* SocketTex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_SlotSocket.T_UI_SlotSocket")))
	{
		DrawRect(InkRecessed(0.98f * Alpha), X, Y, Size, Size);
		const FLinearColor SocketTint = bOccupied
			? SRGB(238, 240, 246, 0.96f * Alpha)
			: SRGB(148, 156, 174, 0.84f * Alpha);
		DrawTexture(SocketTex, X, Y, Size, Size, 0.f, 0.f, 1.f, 1.f, SocketTint, BLEND_Translucent);
	}
	else
	{
		DrawGradientRect(X, Y, Size, Size, InkPanel(0.98f * Alpha), InkRecessed(0.98f * Alpha), 5);
		DrawRect(SRGB(2, 3, 5, 0.95f * Alpha), X + 2.f, Y + 2.f, Size - 4.f, 2.f);
		DrawRect(SRGB(70, 80, 98, 0.42f * Alpha), X + 2.f, Y + Size - 3.f, Size - 4.f, 1.2f);
	}

	// 3. Layered rarity backlight aura when occupied
	if (bOccupied)
	{
		DrawRect(WithAlpha(RarityCol, 0.14f * Alpha), X + 3.f, Y + 3.f, Size - 6.f, Size - 6.f);
		DrawGradientRect(
			X + 3.f, Y + Size * 0.35f, Size - 6.f, Size * 0.65f - 3.f,
			WithAlpha(RarityCol, 0.f), WithAlpha(RarityCol, 0.24f * Alpha), 5);
	}

	// 4. Icon or engraved diamond rune
	const float CX = X + Size * 0.5f;
	const float CY = Y + Size * 0.5f;

	if (bOccupied && IconTex)
	{
		const float Pad = FMath::Clamp(Size * 0.08f, 3.f, 6.f);
		DrawTexture(
			IconTex,
			X + Pad, Y + Pad, Size - Pad * 2.f, Size - Pad * 2.f,
			0.f, 0.f, 1.f, 1.f,
			FLinearColor(1.f, 1.f, 1.f, Alpha),
			BLEND_Translucent);
	}
	else if (bOccupied)
	{
		const float R = Size * 0.28f;
		const FLinearColor RCol = WithAlpha(RarityCol, Alpha);
		DrawLine(CX, CY - R, CX + R, CY, RCol, 1.6f);
		DrawLine(CX + R, CY, CX, CY + R, RCol, 1.6f);
		DrawLine(CX, CY + R, CX - R, CY, RCol, 1.6f);
		DrawLine(CX - R, CY, CX, CY - R, RCol, 1.6f);
		if (!FallbackTag.IsEmpty())
		{
			const FVector2D M = MeasureStyledText(FallbackTag, EDuckTextStyle::BadgeCompact, 13.f);
			DrawStyledText(FallbackTag, ParchmentIvory(0.95f * Alpha), CX, CY - M.Y * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
		}
	}
	else
	{
		const float R = Size * 0.16f;
		const FLinearColor RuneCol = WeatheredSlate(0.40f * Alpha);
		DrawLine(CX, CY - R, CX + R, CY, RuneCol, 1.2f);
		DrawLine(CX + R, CY, CX, CY + R, RuneCol, 1.2f);
		DrawLine(CX, CY + R, CX - R, CY, RuneCol, 1.2f);
		DrawLine(CX - R, CY, CX, CY - R, RuneCol, 1.2f);
		DrawRect(MutedStone(0.28f * Alpha), CX - 1.f, CY - 1.f, 2.f, 2.f);
	}

	// 5. Inner highlight lip & beveled outer frame
	DrawRect(SRGB(255, 248, 232, (bOccupied ? 0.20f : 0.07f) * Alpha), X + 3.f, Y + 3.f, Size - 6.f, 1.2f);

	const FLinearColor FrameTopCol = bOccupied ? WithAlpha(RarityCol, Alpha) : SRGB(64, 74, 92, 0.78f * Alpha);
	const FLinearColor FrameBotCol = bOccupied ? ScaleRGB(RarityCol, 0.58f, 0.96f * Alpha) : SRGB(34, 40, 52, 0.90f * Alpha);
	const float T = bOccupied ? 2.0f : 1.4f;
	DrawRect(FrameTopCol, X, Y, Size, T);
	DrawRect(FrameTopCol, X, Y, T, Size);
	DrawRect(FrameBotCol, X, Y + Size - T, Size, T);
	DrawRect(FrameBotCol, X + Size - T, Y, T, Size);
}

void ADuckHUD::DrawRelicIconOrEmblem(const UDuckRelicData* Relic, float X, float Y, float Size)
{
	if (!Relic) return;
	const FLinearColor RarityCol = GetRichRarityColor(Relic->Rarity);
	DrawForgedSlot(X, Y, Size, RarityCol, true, GetIconForRelic(Relic), Relic->ShortGlyph);
}

void ADuckHUD::DrawItemEmblem(const UDuckItemData* Item, float X, float Y, float Size)
{
	const FLinearColor RarityCol = Item ? GetRichRarityColor(Item->Rarity) : SRGB(64, 74, 92, 0.80f);
	const FString Tag = Item ? GetCategoryShortTag(Item->Category) : TEXT("");
	DrawForgedSlot(X, Y, Size, RarityCol, Item != nullptr, GetIconForItem(Item), Tag);
}

void ADuckHUD::DrawAbilityIconTile(const UDuckGameplayAbility* AbilityCDO, float X, float Y, float Size, FLinearColor AccentColor, float CooldownFrac)
{
	const bool bOnCD = (CooldownFrac > 0.001f);
	const FLinearColor BorderCol = bOnCD ? WeatheredSlate(0.75f) : AccentColor;

	DrawRect(SRGB(0, 0, 0, 0.58f), X + 3.f, Y + 4.f, Size, Size);
	if (UTexture2D* SocketTex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_SlotSocket.T_UI_SlotSocket")))
	{
		DrawRect(InkRecessed(0.98f), X, Y, Size, Size);
		DrawTexture(SocketTex, X, Y, Size, Size, 0.f, 0.f, 1.f, 1.f, SRGB(210, 218, 232, 0.94f), BLEND_Translucent);
	}
	else
	{
		DrawGradientRect(X, Y, Size, Size, InkPanel(0.98f), InkRecessed(0.98f), 6);
	}

	DrawGradientRect(
		X + 2.f, Y + Size * 0.35f, Size - 4.f, Size * 0.65f - 2.f,
		WithAlpha(AccentColor, 0.f),
		WithAlpha(AccentColor, bOnCD ? 0.05f : 0.22f), 5);

	if (UTexture2D* IconTex = GetIconForAbility(AbilityCDO))
	{
		const float Pad = 4.f;
		const FLinearColor Tint = bOnCD ? SRGB(98, 106, 122, 1.f) : FLinearColor::White;
		DrawTexture(IconTex, X + Pad, Y + Pad, Size - Pad * 2.f, Size - Pad * 2.f, 0.f, 0.f, 1.f, 1.f, Tint, BLEND_Translucent);
	}
	else if (AbilityCDO)
	{
		const FString Short = AbilityCDO->AbilityDisplayName.ToString().Left(3).ToUpper();
		const FVector2D M = MeasureStyledText(Short, EDuckTextStyle::BadgeCompact, 14.f);
		DrawStyledText(Short, AccentColor, X + Size * 0.5f, Y + (Size - M.Y) * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 14.f);
	}

	if (bOnCD)
	{
		const float Frac = FMath::Clamp(CooldownFrac, 0.f, 1.f);
		const float FillH = (Size - 4.f) * Frac;
		DrawRect(SRGB(4, 6, 11, 0.78f), X + 2.f, Y + Size - 2.f - FillH, Size - 4.f, FillH);
		DrawRect(BurnishedGold(0.95f), X + 2.f, Y + Size - 2.f - FillH, Size - 4.f, 2.f);
	}

	const float T = bOnCD ? 1.5f : 2.0f;
	DrawRect(BorderCol, X, Y, Size, T);
	DrawRect(BorderCol, X, Y, T, Size);
	DrawRect(ScaleRGB(BorderCol, 0.60f, 0.94f), X, Y + Size - T, Size, T);
	DrawRect(ScaleRGB(BorderCol, 0.60f, 0.94f), X + Size - T, Y, T, Size);
	DrawRect(SRGB(255, 248, 232, bOnCD ? 0.08f : 0.22f), X + 3.f, Y + 3.f, Size - 6.f, 1.2f);
}

void ADuckHUD::DrawPillBadge(float X, float Y, float W, float H, const FString& Label, FLinearColor BgColor, FLinearColor BorderColor, FLinearColor TextColor, float PointSize)
{
	if (W <= 2.f || H <= 2.f) return;

	DrawRect(SRGB(0, 0, 0, 0.45f * BgColor.A), X + 1.5f, Y + 2.f, W, H);
	DrawGradientRect(X, Y, W, H, ScaleRGB(BgColor, 1.28f, BgColor.A), ScaleRGB(BgColor, 0.76f, BgColor.A), 4);
	DrawRect(SRGB(255, 250, 238, 0.10f * BgColor.A), X + 1.5f, Y + 1.5f, W - 3.f, 1.f);

	const float T = 1.2f;
	DrawRect(BorderColor, X, Y, W, T);
	DrawRect(BorderColor, X, Y, T, H);
	DrawRect(ScaleRGB(BorderColor, 0.62f, BorderColor.A), X, Y + H - T, W, T);
	DrawRect(ScaleRGB(BorderColor, 0.62f, BorderColor.A), X + W - T, Y, T, H);

	const float ClampedPt = FMath::Max(13.f, PointSize);
	const FVector2D M = MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, ClampedPt);
	DrawFittedText(
		Label,
		TextColor,
		X + W * 0.5f,
		Y + (H - M.Y) * 0.5f,
		W - 8.f,
		EDuckTextStyle::BadgeCompact,
		EDuckTextAlign::Center,
		ClampedPt,
		13.f);
}

void ADuckHUD::DrawProgressBar(
	float X,
	float Y,
	float W,
	float H,
	float Pct,
	FLinearColor FillColor,
	FLinearColor BgColor,
	const FString& RightLabel,
	int32 Segments)
{
	if (W <= 4.f || H <= 2.f) return;
	Pct = FMath::Clamp(Pct, 0.f, 1.f);

	const bool bSlimBar = (H <= 10.5f);
	const float Inset = bSlimBar ? 1.f : 1.5f;

	// Recessed dark obsidian trough
	DrawGradientRect(X, Y, W, H, ScaleRGB(BgColor, 0.75f, FMath::Max(BgColor.A, 0.94f)), ScaleRGB(BgColor, 1.20f, FMath::Max(BgColor.A, 0.94f)), bSlimBar ? 2 : 4);
	DrawRect(SRGB(0, 0, 0, 0.60f), X + Inset, Y + Inset, W - Inset * 2.f, bSlimBar ? 1.f : 1.8f);

	// Recessed bevel rim: deep top/left, crisp 1px bottom catchlight
	DrawRect(SRGB(18, 22, 30, 0.95f), X, Y, W, 1.f);
	DrawRect(SRGB(18, 22, 30, 0.95f), X, Y, 1.f, H);
	DrawRect(SRGB(140, 154, 178, 0.34f), X, Y + H - 1.f, W, 1.f);
	DrawRect(SRGB(100, 112, 134, 0.30f), X + W - 1.f, Y, 1.f, H);

	const float InnerW = W - Inset * 2.f;
	const float InnerH = H - Inset * 2.f;
	if (Pct > 0.001f && InnerW > 0.f && InnerH > 0.f)
	{
		const float FillW = FMath::Max(2.f, InnerW * Pct);
		const FLinearColor TopFill = FMath::Lerp(FillColor, ParchmentIvory(1.f), 0.16f);
		const FLinearColor BotFill = ScaleRGB(FillColor, 0.52f, FillColor.A);
		DrawGradientRect(X + Inset, Y + Inset, FillW, InnerH, TopFill, BotFill, bSlimBar ? 3 : 5);

		// Subtle specular sheen
		const float SpecH = FMath::Max(1.2f, InnerH * 0.32f);
		DrawRect(SRGB(255, 255, 255, 0.15f), X + Inset, Y + Inset, FillW, SpecH);

		// Bright leading-edge pip
		if (FillW > 4.f)
		{
			DrawRect(ParchmentIvory(0.75f), X + Inset + FillW - 1.8f, Y + Inset, 1.8f, InnerH);
		}
	}

	if (Segments > 1 && !bSlimBar)
	{
		for (int32 s = 1; s < Segments; ++s)
		{
			const float SX = X + Inset + (InnerW * s) / Segments;
			DrawRect(SRGB(4, 5, 9, 0.72f), SX, Y + Inset, 1.5f, InnerH);
		}
	}

	if (!RightLabel.IsEmpty() && H >= 12.f)
	{
		const FVector2D M = MeasureStyledText(RightLabel, EDuckTextStyle::BadgeCompact, 13.f);
		const float TX = X + W - 10.f;
		const float TY = Y + (H - M.Y) * 0.5f;
		DrawStyledText(RightLabel, ParchmentIvory(1.f), TX, TY, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
	}
}

float ADuckHUD::GetAbilityDockTopY() const
{
	if (!Canvas) return 600.f;
	const float TileSize = 72.f;
	const float LabelAreaH = 22.f;
	const float BottomMargin = 18.f;
	return Canvas->ClipY - BottomMargin - LabelAreaH - TileSize;
}

// ============================================================================
// MAIN HUD LOOP (STRICT MODAL CLEANLINESS!)
// ============================================================================

void ADuckHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;

	EnsureFontsLoaded();
	CachedUiScale = FMath::Clamp(Canvas->ClipY / 1080.f, 0.78f, 1.35f);

	const float DeltaTime = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.016f;
	if (HitmarkerTimer > 0.f) HitmarkerTimer = FMath::Max(0.f, HitmarkerTimer - DeltaTime);

	// Sanitize class-select state before checking modal cleanliness
	ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (PC && PC->bShowClassSelectOverlay)
	{
		const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
		const ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		if ((GS && GS->StagePhase == EDuckStagePhase::TeamWipe) || !Char || Char->IsDead() || (PS && PS->IsDowned()))
		{
			PC->bShowClassSelectOverlay = false;
		}
	}

	const bool bModalOpen = (PC && (PC->bShowInventoryOverlay || PC->bShowClassSelectOverlay));
	if (bModalOpen)
	{
		// CRITICAL: Zero HUD elements bleed through behind [Tab] or [C]!
		DrawOverlays();
		return;
	}

	DrawWorldSpaceHealthBars();
	DrawFloatingDamageNumbers(DeltaTime);
	DrawCrosshair();
	DrawTopRightStageInfo();
	DrawBottomLeftVitals();
	DrawBottomCenterAbilities();
	DrawBottomRightRelics();
	DrawBossBarAndBanner();
	DrawPortalCompassIndicator();
	DrawInteractPrompt();
	DrawLootRevealBanner(DeltaTime);
}

// ============================================================================
// CROSSHAIR
// ============================================================================

void ADuckHUD::DrawCrosshair()
{
	const float CX = Canvas->ClipX * 0.5f;
	const float CY = Canvas->ClipY * 0.5f;
	const bool bHit = (HitmarkerTimer > 0.f);
	const FLinearColor Col = bHit
		? (bHitmarkerCrit ? BurnishedGold(1.f) : CinnabarRed(1.f))
		: ParchmentIvory(0.90f);

	const FLinearColor Bg = SRGB(0, 0, 0, 0.56f);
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

// ============================================================================
// TOP-RIGHT STAGE CARD (COMPACT INK-FADE + AMBER->CRIMSON THREAT)
// ============================================================================

void ADuckHUD::DrawTopRightStageInfo()
{
	ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return;

	const float W = 278.f;
	const float H = 92.f;
	const float X = Canvas->ClipX - W - 22.f;
	const float Y = 18.f;

	// Ink-fade card: transparent left fading smoothly into deep ink on the right
	DrawHorizontalFadeRect(X, Y, W, H, InkDeep(0.08f), InkDeep(0.88f), 14);
	// Right vertical gold/theme accent spine
	DrawRect(AgedGold(0.85f), X + W - 2.5f, Y + 4.f, 2.5f, H - 8.f);
	DrawInkRule(X + 18.f, Y, W - 20.f, AgedGold(0.55f), false);

	const int32 Mins = FMath::FloorToInt(GS->RunElapsedSeconds / 60.f);
	const int32 Secs = FMath::FloorToInt(FMath::Fmod(GS->RunElapsedSeconds, 60.f));

	// Row 1: STAGE 1 (18pt Serif) + timer (16pt Sans Bold)
	DrawStyledText(
		FString::Printf(TEXT("STAGE %d"), GS->StageIndex),
		ParchmentIvory(1.f),
		X + 20.f, Y + 8.f,
		EDuckTextStyle::SectionHeader,
		EDuckTextAlign::Left,
		18.f);

	DrawStyledText(
		FString::Printf(TEXT("%02d:%02d"), Mins, Secs),
		BurnishedGold(1.f),
		X + W - 14.f, Y + 10.f,
		EDuckTextStyle::HudNumeric,
		EDuckTextAlign::Right,
		16.f);

	// Row 2: Theme label with colored pip
	const float ThemeY = Y + 36.f;
	const float PipSize = 7.f;
	DrawRect(GS->ActiveThemeColor, X + 20.f, ThemeY + 5.f, PipSize, PipSize);
	DrawRect(ParchmentIvory(0.65f), X + 21.5f, ThemeY + 6.5f, 2.f, 2.f);
	DrawFittedText(
		GS->ActiveThemeName.ToUpper(),
		MutedStone(1.f),
		X + 34.f, ThemeY,
		W - 50.f,
		EDuckTextStyle::BadgeCompact,
		EDuckTextAlign::Left,
		13.f);

	// Row 3: Threat label & multiplier + recessed amber->crimson bar
	const float ThreatFrac = FMath::Clamp((GS->ThreatLevel - 1.0f) / 6.0f, 0.08f, 1.f);
	const FLinearColor ThreatCol = FMath::Lerp(SRGB(226, 152, 48, 1.f), ImperialCrimson(1.f), ThreatFrac);
	const float ThreatTextY = Y + 56.f;

	DrawStyledText(
		GS->GetThreatTierLabel().ToUpper(),
		ThreatCol,
		X + 20.f, ThreatTextY,
		EDuckTextStyle::BadgeCompact,
		EDuckTextAlign::Left,
		13.f);

	DrawStyledText(
		FString::Printf(TEXT("%.1fx"), GS->ThreatLevel),
		ParchmentIvory(0.95f),
		X + W - 14.f, ThreatTextY,
		EDuckTextStyle::BadgeCompact,
		EDuckTextAlign::Right,
		13.f);

	DrawProgressBar(
		X + 20.f, Y + 76.f, W - 34.f, 8.f,
		ThreatFrac,
		ThreatCol,
		InkRecessed(0.96f),
		TEXT(""),
		0);

	// Subtle keybind hint cleanly underneath the card
	DrawStyledText(
		TEXT("[Tab] Loadout  ·  [C] Class"),
		MutedStone(0.88f),
		X + W - 10.f, Y + H + 6.f,
		EDuckTextStyle::BadgeCompact,
		EDuckTextAlign::Right,
		13.f);
}

// ============================================================================
// BOTTOM-LEFT VITALS (MINIMALIST HORIZONTAL INK-FADE STRIP)
// ============================================================================

void ADuckHUD::DrawBottomLeftVitals()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS) return;

	const UDuckAttributeSet* AS = PS->GetDuckAttributeSet();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	if (!AS) return;

	const float W = 376.f;
	const float H = 148.f;
	const float X = 22.f;
	const float Y = Canvas->ClipY - H - 18.f;

	const FLinearColor ClassAccent = Cls ? Cls->AccentColor : AgedGold(1.f);

	// Minimalist horizontal ink-fade strip (rich left -> transparent right, no bulky box!)
	DrawHorizontalFadeRect(X, Y, W, H, InkDeep(0.86f), InkDeep(0.0f), 16);
	// 2px left gold/class accent spine
	DrawRect(FMath::Lerp(ClassAccent, AgedGold(1.f), 0.45f), X, Y + 4.f, 2.5f, H - 8.f);

	const float ContentX = X + 14.f;
	const float TrackRightX = X + W - 26.f;

	// Header row: Hero Name (20pt Serif Bold) + neutral gold/slate SLAIN badge
	const FString HeroName = Cls ? Cls->DisplayName.ToString().ToUpper() : TEXT("GUARDIAN");
	DrawFittedText(
		HeroName,
		ParchmentIvory(1.f),
		ContentX, Y + 6.f,
		W - 142.f,
		EDuckTextStyle::SectionHeader,
		EDuckTextAlign::Left,
		20.f);

	const FString SlainStr = FString::Printf(TEXT("SLAIN %d"), PS->GetKills());
	const FVector2D SlainM = MeasureStyledText(SlainStr, EDuckTextStyle::BadgeCompact, 13.f);
	const float SlainW = FMath::Max(82.f, SlainM.X + 18.f);
	DrawPillBadge(
		TrackRightX - SlainW, Y + 8.f, SlainW, 22.f,
		SlainStr,
		InkPanel(0.88f),
		AgedGold(0.55f),
		MutedStone(1.f),
		13.f);

	// Dedicated 44px left gutter for HP / SHD labels OUTSIDE tracks!
	const float GutterW = 44.f;
	const float BarX = ContentX + GutterW;
	const float BarW = TrackRightX - BarX;

	// 18px HP Track
	const float HpY = Y + 40.f;
	const float HpPct = AS->GetMaxHealth() > 0.f ? (AS->GetHealth() / AS->GetMaxHealth()) : 0.f;
	const FLinearColor HpCol = (HpPct < 0.30f) ? CinnabarRed(1.f) : JadeVital(1.f);
	const FVector2D HpLblM = MeasureStyledText(TEXT("HP"), EDuckTextStyle::BadgeCompact, 13.f);
	DrawStyledText(TEXT("HP"), MutedStone(1.f), ContentX, HpY + (18.f - HpLblM.Y) * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
	DrawProgressBar(
		BarX, HpY, BarW, 18.f,
		HpPct, HpCol, InkRecessed(0.96f),
		FString::Printf(TEXT("%.0f / %.0f"), AS->GetHealth(), AS->GetMaxHealth()),
		5);

	// 12px SHD Track
	const float ShdY = Y + 64.f;
	const float ShCap = FMath::Max(1.f, AS->GetMaxShield());
	const float ShPct = FMath::Clamp(AS->GetShield() / ShCap, 0.f, 1.f);
	const FVector2D ShdLblM = MeasureStyledText(TEXT("SHD"), EDuckTextStyle::BadgeCompact, 13.f);
	DrawStyledText(TEXT("SHD"), CelestialAzure(0.92f), ContentX, ShdY + (12.f - ShdLblM.Y) * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
	DrawProgressBar(
		BarX, ShdY, BarW, 12.f,
		ShPct, CelestialAzure(1.f), InkRecessed(0.96f),
		FString::Printf(TEXT("%.0f"), AS->GetShield()),
		4);

	// 6px Stamina Track
	const float StamY = Y + 82.f;
	const float StamPct = AS->GetMaxStamina() > 0.f ? (AS->GetStamina() / AS->GetMaxStamina()) : 0.f;
	DrawProgressBar(BarX, StamY, BarW, 6.f, StamPct, AgedGold(0.95f), InkRecessed(0.96f), TEXT(""), 0);

	// Footer: 32x32 weapon icon + name (NO +N upgrade badge!) + GOLD / SHARDS
	if (Inv)
	{
		const float FootY = Y + 100.f;
		const UDuckItemData* Wpn = Inv->EquippedWeapon.Get();
		DrawItemEmblem(Wpn, ContentX, FootY, 32.f);

		const float InfoX = ContentX + 42.f;
		const float InfoMaxW = TrackRightX - InfoX;
		const FString WeaponName = Wpn ? Wpn->DisplayName.ToString() : TEXT("Unarmed");
		const FLinearColor WpnCol = Wpn ? GetRichRarityColor(Wpn->Rarity) : MutedStone(1.f);
		DrawFittedText(WeaponName, WpnCol, InfoX, FootY - 2.f, InfoMaxW, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 15.f);

		const FString GoldStr = FString::Printf(TEXT("GOLD %d"), Inv->Gold);
		const FString ShardStr = FString::Printf(TEXT("SHARDS %d"), Inv->RiftShards);
		const FVector2D GoldM = MeasureStyledText(GoldStr, EDuckTextStyle::BadgeCompact, 13.f);

		DrawStyledText(GoldStr, BurnishedGold(1.f), InfoX, FootY + 18.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
		DrawStyledText(ShardStr, CelestialAzure(1.f), InfoX + GoldM.X + 18.f, FootY + 18.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
	}
}

// ============================================================================
// BOTTOM-CENTER ABILITY DOCK + FLANKING [1]/[2] CONSUMABLES
// ============================================================================

void ADuckHUD::DrawBottomCenterAbilities()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS) return;

	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	const UDuckAbilitySystemComponent* ASC = PS->GetDuckASC();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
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

	const float TileSize = 72.f;
	const float Gap = 14.f;
	const float TotalAbW = Slots.Num() * TileSize + (Slots.Num() - 1) * Gap;
	const float StartX = (Canvas->ClipX - TotalAbW) * 0.5f;
	const float TileY = GetAbilityDockTopY();

	// Subtle ink backing ribbon behind dock
	const float ConsSz = 54.f;
	const float ConsGap = 10.f;
	const float DivGap = 18.f;
	const float ConsGroupW = ConsSz * 2.f + ConsGap;
	const float ConsStartX = StartX - DivGap - ConsGroupW;
	const float ConsY = TileY + (TileSize - ConsSz);

	DrawTaperedInkRibbon(ConsStartX - 28.f, TileY - 4.f, (StartX + TotalAbW - ConsStartX) + 56.f, TileSize + 28.f, InkDeep(0.62f), 16);

	// --- Left Flanking [1] & [2] Consumable Quick-Slots ---
	for (int32 c = 0; c < 2; ++c)
	{
		const float CX = ConsStartX + c * (ConsSz + ConsGap);
		const bool bHasItem = Inv && Inv->BagItems.Items.IsValidIndex(c) && Inv->BagItems.Items[c].Item != nullptr;
		const UDuckItemData* SlotItem = bHasItem ? Inv->BagItems.Items[c].Item.Get() : nullptr;
		const int32 Qty = bHasItem ? Inv->BagItems.Items[c].Quantity : 0;
		const FLinearColor BorderCol = bHasItem ? GetRichRarityColor(SlotItem->Rarity) : WeatheredSlate(0.62f);

		DrawForgedSlot(CX, ConsY, ConsSz, BorderCol, bHasItem, GetIconForItem(SlotItem), TEXT(""));

		// Keybind pill straddling TOP border outside icon art
		const FString KeyLabel = FString::Printf(TEXT("%d"), c + 1);
		const float KeyW = 24.f;
		const float KeyH = 18.f;
		DrawPillBadge(
			CX + (ConsSz - KeyW) * 0.5f, ConsY - KeyH * 0.5f, KeyW, KeyH,
			KeyLabel,
			InkDeep(0.96f),
			bHasItem ? AgedGold(0.92f) : WeatheredSlate(0.65f),
			bHasItem ? BurnishedGold(1.f) : MutedStone(0.88f),
			13.f);

		if (bHasItem && Qty > 0)
		{
			const FString QtyStr = FString::Printf(TEXT("x%d"), Qty);
			DrawStyledText(QtyStr, ParchmentIvory(1.f), CX + ConsSz - 4.f, ConsY + ConsSz - 18.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
		}

		// Concise label below slot (13pt)
		const FString SubLabel = bHasItem ? GetConciseConsumableLabel(SlotItem) : TEXT("Empty");
		DrawFittedText(
			SubLabel,
			bHasItem ? MutedStone(0.96f) : WeatheredSlate(0.75f),
			CX + ConsSz * 0.5f, TileY + TileSize + 5.f,
			ConsSz + 8.f,
			EDuckTextStyle::BadgeCompact,
			EDuckTextAlign::Center,
			13.f);
	}

	// Thin vertical gold divider line separating consumables from abilities
	const float SepX = StartX - DivGap * 0.5f;
	DrawGradientRect(SepX, TileY + 6.f, 1.5f, TileSize - 10.f, AgedGold(0.18f), AgedGold(0.72f), 4);

	// --- Core 4 Ability Tiles ---
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const float X = StartX + i * (TileSize + Gap);
		const UDuckGameplayAbility* CDO = Slots[i].Cls ? Slots[i].Cls->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		const FLinearColor Accent = CDO ? CDO->AbilityAccentColor : AgedGold(1.f);

		float Rem = 0.f, Total = 0.f;
		const bool bOnCD = ASC->GetCooldownRemainingForTag(Slots[i].CdTag, Rem, Total);
		const float CdFrac = (bOnCD && Total > 0.f) ? FMath::Clamp(Rem / Total, 0.f, 1.f) : 0.f;

		DrawAbilityIconTile(CDO, X, TileY, TileSize, Accent, CdFrac);

		// Keybind pill centered straddling the TOP border outside the icon art
		const FVector2D KeyM = MeasureStyledText(Slots[i].Key, EDuckTextStyle::BadgeCompact, 13.f);
		const float KeyW = FMath::Max(28.f, KeyM.X + 14.f);
		const float KeyH = 19.f;
		DrawPillBadge(
			X + (TileSize - KeyW) * 0.5f, TileY - KeyH * 0.5f, KeyW, KeyH,
			Slots[i].Key,
			InkDeep(0.96f),
			bOnCD ? WeatheredSlate(0.75f) : AgedGold(0.92f),
			bOnCD ? MutedStone(0.85f) : BurnishedGold(1.f),
			13.f);

		// Big 24pt cooldown numeral centered in tile
		if (bOnCD)
		{
			const FString CdStr = (Rem >= 1.f)
				? FString::Printf(TEXT("%.1f"), Rem)
				: FString::Printf(TEXT(".%d"), FMath::Clamp(FMath::RoundToInt(Rem * 10.f), 1, 9));
			const FVector2D CdM = MeasureStyledText(CdStr, EDuckTextStyle::HudNumeric, 24.f);
			DrawStyledText(
				CdStr,
				BurnishedGold(1.f),
				X + TileSize * 0.5f,
				TileY + (TileSize - CdM.Y) * 0.5f,
				EDuckTextStyle::HudNumeric,
				EDuckTextAlign::Center,
				24.f);
		}

		// Concise 1-2 word ability name below (13pt)
		if (CDO)
		{
			const FString ConciseName = GetConciseAbilityName(CDO);
			DrawFittedText(
				ConciseName,
				bOnCD ? WeatheredSlate(0.90f) : ParchmentIvory(0.96f),
				X + TileSize * 0.5f,
				TileY + TileSize + 5.f,
				TileSize + 10.f,
				EDuckTextStyle::BadgeCompact,
				EDuckTextAlign::Center,
				13.f);
		}
	}
}

// ============================================================================
// BOTTOM-RIGHT RELIC STRIP (CLEAN MINIMALIST INK STRIP)
// ============================================================================

void ADuckHUD::DrawBottomRightRelics()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	const UDuckRelicComponent* RelicComp = PS ? PS->GetRelicComponent() : nullptr;
	if (!RelicComp) return;

	const int32 TotalEntries = RelicComp->Relics.Entries.Num();
	if (TotalEntries <= 0) return;

	const float BoxSize = 48.f;
	const float Gap = 8.f;
	const int32 MaxVisible = (Canvas->ClipX >= 1440.f) ? 6 : 5;
	const int32 Shown = FMath::Min(TotalEntries, MaxVisible);
	const bool bHasOverflow = (TotalEntries > MaxVisible);
	const float OverflowW = bHasOverflow ? 38.f : 0.f;
	const float StripW = Shown * BoxSize + (Shown - 1) * Gap + (bHasOverflow ? (Gap + OverflowW) : 0.f);
	const float StartX = Canvas->ClipX - StripW - 24.f;
	const float Y = Canvas->ClipY - BoxSize - 22.f;

	DrawHorizontalFadeRect(StartX - 24.f, Y - 8.f, StripW + 34.f, BoxSize + 16.f, InkDeep(0.05f), InkDeep(0.82f), 12);
	DrawRect(AgedGold(0.75f), StartX + StripW + 8.f, Y - 4.f, 2.f, BoxSize + 8.f);

	for (int32 i = 0; i < Shown; ++i)
	{
		const FDuckRelicEntry& Entry = RelicComp->Relics.Entries[i];
		if (!Entry.Relic) continue;

		const float BX = StartX + i * (BoxSize + Gap);
		const FLinearColor RarityCol = GetRichRarityColor(Entry.Relic->Rarity);

		DrawRelicIconOrEmblem(Entry.Relic, BX, Y, BoxSize);

		const FString StackStr = FString::Printf(TEXT("x%d"), Entry.StackCount);
		DrawStyledText(StackStr, ParchmentIvory(1.f), BX + BoxSize - 3.f, Y + BoxSize - 17.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
		DrawRect(RarityCol, BX + 2.f, Y + BoxSize - 2.f, BoxSize - 4.f, 2.f);
	}

	if (bHasOverflow)
	{
		const float OX = StartX + Shown * (BoxSize + Gap);
		DrawPillBadge(
			OX, Y + (BoxSize - 24.f) * 0.5f, OverflowW, 24.f,
			FString::Printf(TEXT("+%d"), TotalEntries - MaxVisible),
			InkPanel(0.94f),
			AgedGold(0.82f),
			BurnishedGold(1.f),
			13.f);
	}
}

// ============================================================================
// WUKONG-STYLE FLOATING BOSS BAR & TAPERED INK STAGE BANNERS
// ============================================================================

void ADuckHUD::DrawBossBarAndBanner()
{
	ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return;

	if (GS->bBossActive)
	{
		const float W = FMath::Min(580.f, Canvas->ClipX * 0.44f);
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = 16.f;
		const FLinearColor BarCol = GS->bBossBarrierActive ? CelestialAzure(1.f) : ImperialCrimson(1.f);

		// Subtle ink wash behind floating boss title (NO bulky box!)
		DrawTaperedInkRibbon(X - 48.f, Y, W + 96.f, 74.f, InkDeep(0.55f), 16);

		// Floating 26pt Serif Bold boss name
		DrawFittedText(
			GS->BossTitle.ToUpper(),
			ParchmentIvory(1.f),
			X, Y + 4.f,
			W - 76.f,
			EDuckTextStyle::HeroTitle,
			EDuckTextAlign::Left,
			26.f);

		DrawStyledText(
			FString::Printf(TEXT("%.0f%%"), FMath::Clamp(GS->BossHealthPercent, 0.f, 1.f) * 100.f),
			GS->bBossBarrierActive ? CelestialAzure(1.f) : AgedGold(1.f),
			X + W, Y + 12.f,
			EDuckTextStyle::HudNumeric,
			EDuckTextAlign::Right,
			16.f);

		// Sculpted 14px crimson/azure bar with gold end-caps
		const float BarY = Y + 40.f;
		const float BarH = 14.f;
		DrawProgressBar(X, BarY, W, BarH, GS->BossHealthPercent, BarCol, InkRecessed(0.96f), TEXT(""), 10);

		// Sculpted AgedGold end-cap finials
		const float CapH = BarH + 6.f;
		const float CapY = BarY - 3.f;
		DrawRect(AgedGold(0.96f), X - 4.f, CapY, 3.5f, CapH);
		DrawRect(BurnishedGold(1.f), X - 6.f, BarY + BarH * 0.5f - 2.f, 2.f, 4.f);
		DrawRect(AgedGold(0.96f), X + W + 0.5f, CapY, 3.5f, CapH);
		DrawRect(BurnishedGold(1.f), X + W + 4.f, BarY + BarH * 0.5f - 2.f, 2.f, 4.f);

		if (!GS->BossGimmickPrompt.IsEmpty())
		{
			DrawFittedText(
				GS->BossGimmickPrompt,
				GS->bBossBarrierActive ? CelestialAzure(1.f) : BurnishedGold(0.96f),
				X + W * 0.5f, BarY + BarH + 6.f,
				W + 60.f,
				EDuckTextStyle::BodyReadable,
				EDuckTextAlign::Center,
				14.f);
		}
	}

	if (GS->GetServerWorldTimeSeconds() < GS->BannerExpireServerTime && !GS->BannerTitle.IsEmpty())
	{
		const float Remaining = GS->BannerExpireServerTime - GS->GetServerWorldTimeSeconds();
		const float FadeAlpha = FMath::Clamp(Remaining / 0.65f, 0.f, 1.f);

		const float W = FMath::Min(640.f, Canvas->ClipX * 0.52f);
		const float H = 76.f;
		const float X = (Canvas->ClipX - W) * 0.5f;
		const float Y = GS->bBossActive ? 104.f : 22.f;

		// Tapered dark-ink horizontal brush band + top/bottom calligraphic gold ink rules
		DrawTaperedInkRibbon(X, Y, W, H, InkDeep(0.84f * FadeAlpha), 18);
		DrawInkRule(X + 24.f, Y, W - 48.f, AgedGold(0.92f * FadeAlpha), true, 1.0f);
		DrawInkRule(X + 24.f, Y + H, W - 48.f, AgedGold(0.76f * FadeAlpha), false, 1.0f);

		DrawFittedText(
			GS->BannerTitle.ToUpper(),
			BurnishedGold(FadeAlpha),
			X + W * 0.5f, Y + 8.f,
			W - 64.f,
			EDuckTextStyle::BannerDisplay,
			EDuckTextAlign::Center,
			32.f);

		if (!GS->BannerSubtitle.IsEmpty())
		{
			DrawFittedText(
				GS->BannerSubtitle,
				ParchmentIvory(0.92f * FadeAlpha),
				X + W * 0.5f, Y + 49.f,
				W - 80.f,
				EDuckTextStyle::BodyReadable,
				EDuckTextAlign::Center,
				15.f);
		}
	}
}

// ============================================================================
// RANDOMIZED DISTANT TELEPORTER COMPASS INDICATOR
// ============================================================================

void ADuckHUD::DrawPortalCompassIndicator()
{
	APlayerController* PC = GetOwningPlayerController();
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (!PC || !PlayerPawn || !GetWorld()) return;

	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	const bool bInBossFight = (GS && GS->StagePhase == EDuckStagePhase::BossFight);

	// Locate active Boss Portal (skip EnterBossArena portal once inside Boss Arena)
	ADuckBossPortal* TargetPortal = nullptr;
	for (TActorIterator<ADuckBossPortal> It(GetWorld()); It; ++It)
	{
		ADuckBossPortal* Portal = *It;
		if (!Portal || !Portal->bPortalActive) continue;
		if (bInBossFight && Portal->PortalMode == EDuckPortalMode::EnterBossArena) continue;
		TargetPortal = Portal;
		break;
	}
	if (!TargetPortal) return;

	const FVector PlayerLoc = PlayerPawn->GetActorLocation();
	const FVector PortalWorldPos = TargetPortal->GetActorLocation() + FVector(0.f, 0.f, 340.f);
	const float DistUU = FVector::Dist(PlayerLoc, TargetPortal->GetActorLocation());
	const int32 DistMeters = FMath::Max(1, FMath::RoundToInt(DistUU / 100.f));

	const bool bIsBossRift = (TargetPortal->PortalMode == EDuckPortalMode::EnterBossArena);
	const FString Label = bIsBossRift
		? FString::Printf(TEXT("BOSS RIFT · %dm"), DistMeters)
		: FString::Printf(TEXT("NEXT RIFT · %dm"), DistMeters);
	const FLinearColor Accent = bIsBossRift ? AgedGold(0.96f) : JadeVital(0.96f);

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector ToPortal = (PortalWorldPos - CamLoc).GetSafeNormal();
	const FVector CamFwd = CamRot.Vector();
	const FVector CamRight = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y);
	const FVector CamUp = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Z);

	const float ForwardDot = FVector::DotProduct(ToPortal, CamFwd);
	const FVector Proj = Project(PortalWorldPos);

	const float MarginX = 112.f;
	const float MarginTop = 64.f;
	const float MarginBot = 168.f;
	const bool bOnScreen = (ForwardDot > 0.05f && Proj.Z > 0.f &&
		Proj.X >= MarginX && Proj.X <= (Canvas->ClipX - MarginX) &&
		Proj.Y >= MarginTop && Proj.Y <= (Canvas->ClipY - MarginBot));

	const FVector2D LabelM = MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, 13.f);
	const float PillW = LabelM.X + 34.f;
	const float PillH = 24.f;

	if (bOnScreen)
	{
		// Clean subtle diamond beacon + distance tag over the portal when > 6m away
		if (DistUU > 600.f)
		{
			const float PX = Proj.X;
			const float PY = Proj.Y;

			// Diamond sigil
			const float R = 5.f;
			DrawLine(PX, PY - R, PX + R, PY, Accent, 1.6f);
			DrawLine(PX + R, PY, PX, PY + R, Accent, 1.6f);
			DrawLine(PX, PY + R, PX - R, PY, Accent, 1.6f);
			DrawLine(PX - R, PY, PX, PY - R, Accent, 1.6f);
			DrawRect(BurnishedGold(0.95f), PX - 1.5f, PY - 1.5f, 3.f, 3.f);

			const float TagY = PY - PillH - 8.f;
			DrawTaperedInkRibbon(PX - PillW * 0.5f, TagY, PillW, PillH, InkDeep(0.72f), 10);
			DrawStyledText(Label, Accent, PX, TagY + (PillH - LabelM.Y) * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
		}
		return;
	}

	// Off-screen or behind camera: clamp cleanly to top or left/right screen edge
	FVector2D Dir2D(FVector::DotProduct(ToPortal, CamRight), -FVector::DotProduct(ToPortal, CamUp));
	if (ForwardDot <= 0.05f)
	{
		// Keep behind-camera indicators pinned cleanly toward left/right/top edge
		if (FMath::Abs(Dir2D.X) < 0.15f)
		{
			Dir2D.X = (Dir2D.X >= 0.f) ? 0.5f : -0.5f;
		}
		Dir2D.Y = FMath::Min(Dir2D.Y, 0.25f);
	}
	if (Dir2D.IsNearlyZero())
	{
		Dir2D = FVector2D(0.f, -1.f);
	}
	Dir2D.Normalize();

	const float CenterX = Canvas->ClipX * 0.5f;
	const float CenterY = Canvas->ClipY * 0.46f;
	const float HalfW = (Canvas->ClipX * 0.5f) - MarginX;
	const float HalfTopH = CenterY - MarginTop;
	const float HalfBotH = (Canvas->ClipY - MarginBot) - CenterY;

	float ScaleT = 1e6f;
	if (FMath::Abs(Dir2D.X) > KINDA_SMALL_NUMBER)
	{
		ScaleT = FMath::Min(ScaleT, HalfW / FMath::Abs(Dir2D.X));
	}
	if (Dir2D.Y < -KINDA_SMALL_NUMBER)
	{
		ScaleT = FMath::Min(ScaleT, HalfTopH / (-Dir2D.Y));
	}
	else if (Dir2D.Y > KINDA_SMALL_NUMBER)
	{
		ScaleT = FMath::Min(ScaleT, HalfBotH / Dir2D.Y);
	}

	const float AnchorX = FMath::Clamp(CenterX + Dir2D.X * ScaleT, MarginX, Canvas->ClipX - MarginX);
	const float AnchorY = FMath::Clamp(CenterY + Dir2D.Y * ScaleT, MarginTop, Canvas->ClipY - MarginBot);

	// Tapered dark-ink compass pill + directional arrow chevron
	DrawTaperedInkRibbon(AnchorX - PillW * 0.5f, AnchorY - PillH * 0.5f, PillW, PillH, InkDeep(0.80f), 10);
	DrawInkRule(AnchorX - PillW * 0.45f, AnchorY - PillH * 0.5f, PillW * 0.90f, WithAlpha(Accent, 0.65f), false);

	const FVector2D Tip(AnchorX + Dir2D.X * (PillW * 0.5f + 8.f), AnchorY + Dir2D.Y * (PillH * 0.5f + 8.f));
	const FVector2D Perp(-Dir2D.Y, Dir2D.X);
	const FVector2D WingA = Tip - Dir2D * 7.f + Perp * 4.5f;
	const FVector2D WingB = Tip - Dir2D * 7.f - Perp * 4.5f;
	DrawLine(WingA.X, WingA.Y, Tip.X, Tip.Y, Accent, 1.8f);
	DrawLine(WingB.X, WingB.Y, Tip.X, Tip.Y, Accent, 1.8f);

	DrawStyledText(Label, Accent, AnchorX, AnchorY - LabelM.Y * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
}

// ============================================================================
// RELOCATED [E] INTERACT PROMPT (ABOVE ABILITY DOCK, CHARACTER UNOBSTRUCTED!)
// ============================================================================

void ADuckHUD::DrawInteractPrompt()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerCharacter* Char = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	if (!Char || Char->IsDead()) return;

	FText Prompt;
	int32 Cost = 0;
	if (Char->FindFocusedInteractable(Prompt, Cost) && !Prompt.IsEmpty())
	{
		FString CleanLabel = Prompt.ToString().TrimStartAndEnd();
		if (CleanLabel.StartsWith(TEXT("[E] ")))
		{
			CleanLabel.RightChopInline(4);
		}
		else if (CleanLabel.StartsWith(TEXT("[E]")))
		{
			CleanLabel.RightChopInline(3);
			CleanLabel.TrimStartInline();
		}

		const FVector2D TextM = MeasureStyledText(CleanLabel, EDuckTextStyle::BodyReadable, 16.f);
		const float KeySz = 26.f;
		const float Gap = 12.f;
		const float ContentW = KeySz + Gap + TextM.X;
		const float RibbonW = FMath::Clamp(ContentW + 64.f, 240.f, Canvas->ClipX * 0.62f);
		const float RibbonH = 40.f;
		const float RibbonX = (Canvas->ClipX - RibbonW) * 0.5f;
		const float RibbonY = GetAbilityDockTopY() - 56.f;

		DrawTaperedInkRibbon(RibbonX, RibbonY, RibbonW, RibbonH, InkDeep(0.86f), 16);
		DrawInkRule(RibbonX + 18.f, RibbonY, RibbonW - 36.f, AgedGold(0.78f), false);
		DrawInkRule(RibbonX + 18.f, RibbonY + RibbonH, RibbonW - 36.f, AgedGold(0.45f), false);

		const float StartX = (Canvas->ClipX - FMath::Min(ContentW, RibbonW - 44.f)) * 0.5f;
		DrawPillBadge(
			StartX, RibbonY + (RibbonH - KeySz) * 0.5f, KeySz, KeySz,
			TEXT("E"),
			InkPanel(0.98f),
			AgedGold(0.95f),
			BurnishedGold(1.f),
			13.f);

		DrawFittedText(
			CleanLabel,
			ParchmentIvory(1.f),
			StartX + KeySz + Gap,
			RibbonY + (RibbonH - TextM.Y) * 0.5f,
			RibbonW - KeySz - Gap - 44.f,
			EDuckTextStyle::BodyReadable,
			EDuckTextAlign::Left,
			16.f);
	}
}

// ============================================================================
// 4-PHASE ANIMATED ITEM & RELIC ACQUISITION BANNER
// ============================================================================

void ADuckHUD::DrawLootRevealBanner(float DeltaTime)
{
	if (LootRevealQueue.Num() == 0)
	{
		return;
	}

	FDuckLootRevealBanner& Banner = LootRevealQueue[0];
	const float QueueAccel = (LootRevealQueue.Num() > 1) ? 1.45f : 1.0f;
	Banner.Elapsed += DeltaTime * QueueAccel;

	// Phase 4: Finished -> remove & advance queue
	if (Banner.Elapsed >= Banner.Duration)
	{
		LootRevealQueue.RemoveAt(0);
		return;
	}

	const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	const bool bBossActive = (GS && GS->bBossActive);
	const float BaseY = bBossActive ? 118.f : 96.f;

	const float T = Banner.Elapsed;
	constexpr float Phase1End = 0.32f;
	constexpr float Phase2End = 2.50f;
	const float Phase3Len = FMath::Max(0.1f, Banner.Duration - Phase2End);

	// Default Phase 2 (Hold) values
	float RibbonUnfurl = 1.0f;
	float RuleProgress = 1.0f;
	float IconScale = 1.0f;
	float TextSlideX = 0.f;
	float MasterAlpha = 1.0f;
	float DriftY = 0.f;
	float FlashRingFrac = -1.f;

	if (T < Phase1End)
	{
		// Phase 1 (0.00-0.32s): Unfurl ink ribbon, sweep gold filaments, icon scale-pop 0.35->1.12->1.00, slide text
		const float P1 = FMath::Clamp(T / Phase1End, 0.f, 1.f);
		const float Eased = EaseOutCubic(P1);
		RibbonUnfurl = Eased;
		RuleProgress = Eased;
		IconScale = FMath::Lerp(0.35f, 1.00f, EaseOutBack(P1));
		TextSlideX = 14.f * (1.f - Eased);
		MasterAlpha = FMath::Clamp(P1 / 0.55f, 0.f, 1.f);
		FlashRingFrac = P1;
	}
	else if (T > Phase2End)
	{
		// Phase 3 (2.50-3.20s): Smooth upward drift -16px, cubic fade-out 1->0, gold rules retract
		const float P3 = FMath::Clamp((T - Phase2End) / Phase3Len, 0.f, 1.f);
		DriftY = -16.f * (P3 * P3 * (3.f - 2.f * P3));
		MasterAlpha = 1.f - FMath::Pow(P3, 3.f);
		RuleProgress = 1.f - 0.45f * P3 * P3;
	}

	const float FullW = 480.f;
	const float FullH = 92.f;
	const float CurW = FullW * RibbonUnfurl;
	const float CenterX = Canvas->ClipX * 0.5f;
	const float BandX = CenterX - FullW * 0.5f;
	const float CurBandX = CenterX - CurW * 0.5f;
	const float BandY = BaseY + DriftY;

	// 1. Tapered ink band unfurling from center (NO boxy corners!)
	DrawTaperedInkRibbon(CurBandX, BandY, CurW, FullH, InkDeep(0.88f * MasterAlpha), 18);

	// Soft rarity inner radial wash behind icon area
	const float Pulse = 0.5f + 0.5f * FMath::Sin(T * 5.2f);
	DrawTaperedInkRibbon(
		CurBandX + CurW * 0.06f, BandY + 6.f, CurW * 0.88f, FullH - 12.f,
		WithAlpha(Banner.RarityColor, (0.07f + 0.04f * Pulse) * MasterAlpha), 12);

	// 2. Phase 2 soft gold sheen sweep (0.45s - 1.05s)
	if (T >= 0.45f && T <= 1.05f)
	{
		const float SheenT = (T - 0.45f) / 0.60f;
		const float SheenAlpha = FMath::Sin(SheenT * PI) * 0.22f * MasterAlpha;
		const float SheenW = 74.f;
		const float SheenX = BandX + FMath::Lerp(28.f, FullW - 28.f - SheenW, SheenT);
		DrawTaperedInkRibbon(SheenX, BandY + 2.f, SheenW, FullH - 4.f, BurnishedGold(SheenAlpha), 10);
	}

	// 3. Top & bottom sweeping calligraphic gold filaments with leading spark pips during unfurl
	DrawInkRule(BandX + 16.f, BandY, FullW - 32.f, AgedGold(0.95f * MasterAlpha), true, RuleProgress);
	DrawInkRule(BandX + 16.f, BandY + FullH, FullW - 32.f, WithAlpha(Banner.RarityColor, 0.82f * MasterAlpha), false, RuleProgress);

	if (T < Phase1End)
	{
		const float TipHalf = (FullW - 32.f) * 0.5f * RuleProgress;
		const float SparkAlpha = (1.f - T / Phase1End) * 0.95f;
		DrawRect(BurnishedGold(SparkAlpha), CenterX - TipHalf - 2.f, BandY - 1.5f, 4.f, 4.f);
		DrawRect(BurnishedGold(SparkAlpha), CenterX + TipHalf - 2.f, BandY - 1.5f, 4.f, 4.f);
		DrawRect(WithAlpha(Banner.RarityColor, SparkAlpha), CenterX - TipHalf - 2.f, BandY + FullH - 1.5f, 4.f, 4.f);
		DrawRect(WithAlpha(Banner.RarityColor, SparkAlpha), CenterX + TipHalf - 2.f, BandY + FullH - 1.5f, 4.f, 4.f);
	}

	// 4. 68x68 Icon with scale-pop 0.35 -> 1.12 -> 1.00 + rarity flash ring + 5 rising ember sparks
	const float BaseIconSz = 68.f;
	const float IconCenterX = BandX + 70.f;
	const float IconCenterY = BandY + FullH * 0.5f;
	const float DrawnIconSz = FMath::Max(16.f, BaseIconSz * IconScale);

	// Expanding rarity flash ring during Phase 1
	if (FlashRingFrac >= 0.f && FlashRingFrac <= 1.f)
	{
		const float RingAlpha = (1.f - FlashRingFrac) * 0.85f * MasterAlpha;
		const float RingHalf = FMath::Lerp(30.f, 52.f, EaseOutCubic(FlashRingFrac));
		const FLinearColor RingCol = WithAlpha(FMath::Lerp(Banner.RarityColor, BurnishedGold(1.f), 0.35f), RingAlpha);
		DrawRect(RingCol, IconCenterX - RingHalf, IconCenterY - RingHalf, RingHalf * 2.f, 2.f);
		DrawRect(RingCol, IconCenterX - RingHalf, IconCenterY + RingHalf - 2.f, RingHalf * 2.f, 2.f);
		DrawRect(RingCol, IconCenterX - RingHalf, IconCenterY - RingHalf, 2.f, RingHalf * 2.f);
		DrawRect(RingCol, IconCenterX + RingHalf - 2.f, IconCenterY - RingHalf, 2.f, RingHalf * 2.f);
	}

	DrawForgedSlot(
		IconCenterX - DrawnIconSz * 0.5f,
		IconCenterY - DrawnIconSz * 0.5f,
		DrawnIconSz,
		FMath::Lerp(Banner.RarityColor, BurnishedGold(1.f), 0.18f * Pulse),
		true,
		Banner.IconTex.Get(),
		Banner.FallbackGlyph,
		MasterAlpha);

	// 5 procedural rising ember sparks around icon frame during active hold
	if (T >= 0.18f && MasterAlpha > 0.08f)
	{
		for (int32 s = 0; s < 5; ++s)
		{
			const float PhaseOffset = static_cast<float>(s) * 0.21f;
			const float Cycle = FMath::Fmod(T * 0.72f + PhaseOffset, 1.0f);
			const float SparkX = IconCenterX + (static_cast<float>(s - 2) * 14.f) + FMath::Sin(T * 4.2f + s * 1.7f) * 5.f;
			const float SparkY = (IconCenterY + 26.f) - Cycle * 66.f;
			const float SparkAlpha = FMath::Sin(Cycle * PI) * 0.90f * MasterAlpha;
			const FLinearColor SparkCol = (s % 2 == 0) ? BurnishedGold(SparkAlpha) : WithAlpha(Banner.RarityColor, SparkAlpha);
			DrawRect(SparkCol, SparkX - 1.5f, SparkY - 1.5f, 3.f, 3.f);
		}
	}

	// 5. Typography: Category (13pt), Item/Relic Name (24pt Serif Bold), 1-line Summary (14pt)
	const float TextX = BandX + 120.f + TextSlideX;
	const float TextMaxW = FullW - 148.f;

	DrawFittedText(
		Banner.CategoryLabel,
		WithAlpha(Banner.RarityColor, MasterAlpha),
		TextX, BandY + 11.f,
		TextMaxW,
		EDuckTextStyle::BadgeCompact,
		EDuckTextAlign::Left,
		13.f);

	DrawFittedText(
		Banner.DisplayName,
		ParchmentIvory(MasterAlpha),
		TextX, BandY + 30.f,
		TextMaxW,
		EDuckTextStyle::HeroTitle,
		EDuckTextAlign::Left,
		24.f);

	if (!Banner.SummaryLine.IsEmpty())
	{
		DrawFittedText(
			Banner.SummaryLine,
			MutedStone(0.96f * MasterAlpha),
			TextX, BandY + 65.f,
			TextMaxW,
			EDuckTextStyle::BodyReadable,
			EDuckTextAlign::Left,
			14.f);
	}
}

// ============================================================================
// WORLD-SPACE HEALTH BARS & PROXIMITY MARKERS
// ============================================================================

void ADuckHUD::DrawWorldSpaceHealthBars()
{
	APlayerController* PC = GetOwningPlayerController();
	if (!PC || !GetWorld()) return;

	const APawn* PlayerPawn = PC->GetPawn();
	const FVector PlayerLoc = PlayerPawn ? PlayerPawn->GetActorLocation() : FVector::ZeroVector;

	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		ADuckEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDead() || Enemy->IsBoss()) continue;

		const FVector WorldPos = Enemy->GetActorLocation() + FVector(0.f, 0.f, 145.f * Enemy->GetActorScale3D().Z);
		const FVector Proj = Project(WorldPos);
		if (Proj.Z <= 0.f) continue;

		const bool bElite = (Enemy->EliteAffix != EDuckEliteAffix::None);
		const float W = bElite ? 104.f : 72.f;
		const float X = Proj.X - W * 0.5f;
		const float Y = Proj.Y;
		const FLinearColor BarCol = bElite
			? DuckColors::GetEliteColor(Enemy->EliteAffix)
			: CinnabarRed(1.f);

		DrawProgressBar(X, Y, W, 7.f, Enemy->GetHealthPercent(), BarCol, InkRecessed(0.92f), TEXT(""), 0);
		if (bElite)
		{
			DrawStyledText(Enemy->DisplayTitle, BarCol, Proj.X, Y - 20.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
		}
	}

	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		ADuckBossPylon* Pylon = *It;
		if (!Pylon || !Pylon->IsPylonActive()) continue;

		const FVector Proj = Project(Pylon->GetActorLocation() + FVector(0.f, 0.f, 380.f));
		if (Proj.Z <= 0.f) continue;

		DrawStyledText(TEXT("RESONANCE PYLON"), CelestialAzure(1.f), Proj.X, Proj.Y - 22.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
		DrawProgressBar(Proj.X - 58.f, Proj.Y, 116.f, 10.f, Pylon->GetHealthPercent(), CelestialAzure(1.f), InkRecessed(0.94f), TEXT(""), 0);
	}

	// Only draw subtle 3D portal tag when close (<= 1400uu); distant guidance is handled by DrawPortalCompassIndicator
	for (TActorIterator<ADuckBossPortal> It(GetWorld()); It; ++It)
	{
		ADuckBossPortal* Portal = *It;
		if (!Portal || !Portal->bPortalActive) continue;

		if (PlayerPawn && FVector::Dist(PlayerLoc, Portal->GetActorLocation()) > 1400.f)
		{
			continue;
		}

		const FVector Proj = Project(Portal->GetActorLocation() + FVector(0.f, 0.f, 390.f));
		if (Proj.Z <= 0.f) continue;

		const FString Tag = (Portal->PortalMode == EDuckPortalMode::EnterBossArena) ? TEXT("BOSS RIFT") : TEXT("NEXT STAGE RIFT");
		const FLinearColor Col = (Portal->PortalMode == EDuckPortalMode::EnterBossArena) ? AgedGold(1.f) : JadeVital(1.f);
		DrawStyledText(Tag, Col, Proj.X, Proj.Y, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 14.f);
	}
}

// ============================================================================
// FLOATING DAMAGE NUMBERS (22pt NORMAL / 32pt MOLTEN GOLD CRIT POP)
// ============================================================================

void ADuckHUD::DrawFloatingDamageNumbers(float DeltaTime)
{
	for (int32 i = ActiveDamageNumbers.Num() - 1; i >= 0; --i)
	{
		FDuckActiveDamageNumber& Num = ActiveDamageNumbers[i];
		Num.RemainingTime -= DeltaTime;
		Num.Data.WorldLocation += Num.Velocity * DeltaTime;
		Num.Velocity.Z -= 145.f * DeltaTime;

		if (Num.RemainingTime <= 0.f)
		{
			ActiveDamageNumbers.RemoveAtSwap(i);
			continue;
		}

		const FVector Proj = Project(Num.Data.WorldLocation);
		if (Proj.Z <= 0.f) continue;

		const float Elapsed = FMath::Max(0.f, Num.TotalLifetime - Num.RemainingTime);
		const float FadeAlpha = FMath::Clamp(Num.RemainingTime / 0.24f, 0.f, 1.f);

		const FString Txt = Num.Data.bIsHeal
			? FString::Printf(TEXT("+%.0f"), Num.Data.Amount)
			: (Num.Data.bIsCritical ? FString::Printf(TEXT("%.0f!"), Num.Data.Amount) : FString::Printf(TEXT("%.0f"), Num.Data.Amount));

		if (Num.Data.bIsCritical)
		{
			// 32pt Serif Bold, molten gold #FFD05A, scale-pop 1.38x -> 1.0x over first 0.14s
			const float PopT = FMath::Clamp(Elapsed / 0.14f, 0.f, 1.f);
			const float ScalePop = FMath::Lerp(1.38f, 1.00f, EaseOutCubic(PopT));
			DrawStyledText(
				Txt,
				MoltenCritGold(FadeAlpha),
				Proj.X, Proj.Y,
				EDuckTextStyle::DamageCrit,
				EDuckTextAlign::Center,
				32.f,
				ScalePop);
		}
		else
		{
			const FLinearColor Col = Num.Data.bIsHeal
				? JadeVital(FadeAlpha)
				: ParchmentIvory(FadeAlpha);
			DrawStyledText(
				Txt,
				Col,
				Proj.X, Proj.Y,
				EDuckTextStyle::DamageNormal,
				EDuckTextAlign::Center,
				22.f,
				1.0f);
		}
	}
}

// ============================================================================
// OVERLAYS DISPATCH
// ============================================================================

void ADuckHUD::DrawOverlays()
{
	ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PC || !PS) return;

	if (PC->bShowClassSelectOverlay)
	{
		DrawClassSelectionModal(PS);
	}
	else if (PC->bShowInventoryOverlay)
	{
		DrawInventoryDashboard(PS);
	}
}

// ============================================================================
// [TAB] GUARDIAN LOADOUT (DARK-MYTHIC, SMOOTH HEADER FADE, 14% RELIC GLOW)
// ============================================================================

void ADuckHUD::DrawInventoryDashboard(ADuckPlayerState* PS)
{
	if (!PS) return;

	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	const UDuckAttributeSet* AS = PS->GetDuckAttributeSet();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
	const UDuckRelicComponent* Rel = PS->GetRelicComponent();

	const float ClipX = Canvas->ClipX;
	const float ClipY = Canvas->ClipY;

	// Deepened scrim 0.88
	DrawRect(SRGB(5, 6, 10, 0.88f), 0.f, 0.f, ClipX, ClipY);
	DrawGradientRect(0.f, 0.f, ClipX, ClipY * 0.16f, SRGB(0, 0, 0, 0.50f), SRGB(0, 0, 0, 0.f), 6);
	DrawGradientRect(0.f, ClipY * 0.82f, ClipX, ClipY * 0.18f, SRGB(0, 0, 0, 0.f), SRGB(0, 0, 0, 0.58f), 6);

	const float PanelW = FMath::Min(ClipX - 24.f, FMath::Clamp(ClipX * 0.88f, 1040.f, 1320.f));
	const float PanelH = FMath::Min(ClipY - 22.f, FMath::Clamp(ClipY * 0.88f, 640.f, 760.f));
	const float X = (ClipX - PanelW) * 0.5f;
	const float Y = (ClipY - PanelH) * 0.5f;

	const FLinearColor ClassAccent = Cls ? Cls->AccentColor : CelestialAzure(1.f);
	DrawOrnatePanel(X, Y, PanelW, PanelH, AgedGold(0.95f), true, true, 1.0f);

	// ==================== HERO HEADER BAR (SMOOTH HORIZONTAL ALPHA-FADE!) ====================
	const float HeaderH = 82.f;
	const float HeaderX = X + 5.f;
	const float HeaderY = Y + 5.f;
	const float HeaderW = PanelW - 10.f;

	DrawGradientRect(HeaderX, HeaderY, HeaderW, HeaderH, InkPanel(0.96f), InkDeep(0.98f), 6);
	// Smooth horizontal alpha-fade gold & class wash (zero hard vertical cut!)
	DrawHorizontalFadeRect(HeaderX, HeaderY, HeaderW * 0.56f, HeaderH, WithAlpha(AgedGold(1.f), 0.11f), WithAlpha(AgedGold(1.f), 0.f), 16);
	DrawHorizontalFadeRect(HeaderX, HeaderY, HeaderW * 0.36f, HeaderH, WithAlpha(ClassAccent, 0.12f), WithAlpha(ClassAccent, 0.f), 12);
	DrawRect(ClassAccent, HeaderX, HeaderY + 8.f, 3.f, HeaderH - 16.f);

	// 64x64 Hero Portrait
	const float PortSz = 64.f;
	const float PortX = HeaderX + 16.f;
	const float PortY = HeaderY + (HeaderH - PortSz) * 0.5f;
	DrawRect(SRGB(0, 0, 0, 0.65f), PortX + 2.f, PortY + 3.f, PortSz, PortSz);
	DrawRect(InkRecessed(0.98f), PortX, PortY, PortSz, PortSz);
	if (UTexture2D* PortraitTex = GetPortraitForClass(Cls))
	{
		DrawTexture(PortraitTex, PortX + 3.f, PortY + 3.f, PortSz - 6.f, PortSz - 6.f, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
	}
	DrawRect(AgedGold(0.95f), PortX, PortY, PortSz, 2.f);
	DrawRect(AgedGold(0.95f), PortX, PortY, 2.f, PortSz);
	DrawRect(ScaleRGB(AgedGold(1.f), 0.55f, 0.95f), PortX, PortY + PortSz - 2.f, PortSz, 2.f);
	DrawRect(ScaleRGB(AgedGold(1.f), 0.55f, 0.95f), PortX + PortSz - 2.f, PortY, 2.f, PortSz);

	// 30pt Serif Hero Name + concise role subtitle
	const float TitleX = PortX + PortSz + 18.f;
	const FString HeroName = Cls ? Cls->DisplayName.ToString().ToUpper() : TEXT("GUARDIAN");
	const FString HeroSub = Cls ? Cls->RoleTitle.ToString().ToUpper() : TEXT("GUARDIAN LOADOUT");
	DrawFittedText(HeroName, ParchmentIvory(1.f), TitleX, HeaderY + 10.f, HeaderW * 0.42f, EDuckTextStyle::HeroTitle, EDuckTextAlign::Left, 30.f);
	DrawStyledText(HeroSub, AgedGold(0.94f), TitleX, HeaderY + 52.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);

	// Right-side Currencies & [TAB] CLOSE
	float RightCursor = HeaderX + HeaderW - 14.f;
	const float PlaqueH = 34.f;
	const float PlaqueY = HeaderY + (HeaderH - PlaqueH) * 0.5f;

	const float CloseW = 118.f;
	RightCursor -= CloseW;
	DrawPillBadge(
		RightCursor, PlaqueY, CloseW, PlaqueH,
		TEXT("[TAB] CLOSE"),
		SRGB(38, 15, 19, 0.96f),
		CinnabarRed(0.88f),
		ParchmentIvory(1.f),
		13.f);

	if (Inv)
	{
		RightCursor -= 10.f;
		const float ShardW = 138.f;
		RightCursor -= ShardW;
		DrawPillBadge(
			RightCursor, PlaqueY, ShardW, PlaqueH,
			FString::Printf(TEXT("SHARDS  %d"), Inv->RiftShards),
			SRGB(11, 22, 34, 0.96f),
			CelestialAzure(0.82f),
			CelestialAzure(1.f),
			14.f);

		RightCursor -= 10.f;
		const float GoldW = 130.f;
		RightCursor -= GoldW;
		DrawPillBadge(
			RightCursor, PlaqueY, GoldW, PlaqueH,
			FString::Printf(TEXT("GOLD  %d"), Inv->Gold),
			SRGB(30, 23, 12, 0.96f),
			AgedGold(0.90f),
			BurnishedGold(1.f),
			14.f);
	}

	DrawInkRule(X + 16.f, HeaderY + HeaderH + 4.f, PanelW - 32.f, AgedGold(0.90f), true);

	// ==================== THREE-COLUMN DASHBOARD ====================
	const float Pad = 16.f;
	const float ColGap = 14.f;
	const float BodyY = HeaderY + HeaderH + 14.f;
	const float BodyH = (Y + PanelH - 16.f) - BodyY;
	const float InnerW = PanelW - Pad * 2.f - ColGap * 2.f;

	const float Col1W = InnerW * 0.34f;
	const float Col2W = InnerW * 0.31f;
	const float Col3W = InnerW - Col1W - Col2W;
	const float Col1X = X + Pad;
	const float Col2X = Col1X + Col1W + ColGap;
	const float Col3X = Col2X + Col2W + ColGap;

	// ========================================================================
	// COLUMN 1: GEAR & BAG
	// ========================================================================
	DrawOrnatePanel(Col1X, BodyY, Col1W, BodyH, AgedGold(0.85f), true, true, 0.90f);
	DrawStyledText(TEXT("GEAR & BAG"), AgedGold(1.f), Col1X + 14.f, BodyY + 10.f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 18.f);
	DrawInkRule(Col1X + 12.f, BodyY + 38.f, Col1W - 24.f, AgedGold(0.60f), false);

	float LeftY = BodyY + 46.f;
	const float CardInnerW = Col1W - 24.f;
	const float HeroCardH = (BodyH >= 575.f) ? 94.f : 86.f;
	const float HeroSlotSz = 68.f;

	auto DrawGearHeroCard = [&](const FString& SlotTag, const UDuckItemData* Item, const FDuckStatBonus& EffStats)
	{
		const float CardX = Col1X + 12.f;
		const bool bEquipped = (Item != nullptr);
		const FLinearColor RarityCol = bEquipped ? GetRichRarityColor(Item->Rarity) : WeatheredSlate(0.65f);

		DrawGradientRect(CardX, LeftY, CardInnerW, HeroCardH, InkPanel(0.95f), InkDeep(0.98f), 5);
		DrawRect(IronRim(0.82f), CardX, LeftY, CardInnerW, 1.f);
		DrawRect(IronRim(0.82f), CardX, LeftY + HeroCardH - 1.f, CardInnerW, 1.f);
		DrawRect(bEquipped ? RarityCol : WeatheredSlate(0.55f), CardX, LeftY, 3.f, HeroCardH);

		const float SlotY = LeftY + (HeroCardH - HeroSlotSz) * 0.5f;
		DrawForgedSlot(CardX + 10.f, SlotY, HeroSlotSz, RarityCol, bEquipped, GetIconForItem(Item), bEquipped ? GetCategoryShortTag(Item->Category) : TEXT(""));

		const float InfoX = CardX + 10.f + HeroSlotSz + 12.f;
		const float InfoRightX = CardX + CardInnerW - 10.f;
		const float AvailW = InfoRightX - InfoX;

		if (bEquipped)
		{
			const FString MetaTag = FString::Printf(TEXT("%s · %s"), *DuckColors::GetRarityName(Item->Rarity).ToUpper(), *SlotTag);
			DrawFittedText(MetaTag, FMath::Lerp(RarityCol, ParchmentIvory(1.f), 0.20f), InfoX, LeftY + 8.f, AvailW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);

			// Item Name (NO +N anvil upgrade badges!)
			DrawFittedText(Item->DisplayName.ToString(), ParchmentIvory(1.f), InfoX, LeftY + 28.f, AvailW, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 16.f);

			const TArray<FString> Chips = ExtractStatChips(EffStats, 2);
			const FString StatLine = FString::Join(Chips, TEXT("  ·  "));
			if (!StatLine.IsEmpty())
			{
				DrawFittedText(StatLine, MutedStone(1.f), InfoX, LeftY + HeroCardH - 25.f, AvailW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
			}
		}
		else
		{
			// Clean EMPTY state (NO "LOOT CHESTS & FORGE" pill!)
			DrawStyledText(SlotTag, MutedStone(0.92f), InfoX, LeftY + 14.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
			DrawStyledText(TEXT("EMPTY"), WeatheredSlate(1.f), InfoX, LeftY + 38.f, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 15.f);
		}

		LeftY += HeroCardH + 10.f;
	};

	const UDuckItemData* Wpn = Inv ? Inv->EquippedWeapon.Get() : nullptr;
	DrawGearHeroCard(TEXT("WEAPON"), Wpn, Wpn ? Wpn->EquipStatBonus : FDuckStatBonus());

	const UDuckItemData* Arm = Inv ? Inv->EquippedArmor.Get() : nullptr;
	DrawGearHeroCard(TEXT("ARMOR"), Arm, Arm ? Arm->EquipStatBonus : FDuckStatBonus());

	// Bag 2x3 Grid (1..6)
	LeftY += 4.f;
	DrawStyledText(TEXT("PACK"), MutedStone(1.f), Col1X + 14.f, LeftY, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
	DrawStyledText(TEXT("[1] [2] USE"), AgedGold(0.95f), Col1X + Col1W - 14.f, LeftY, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
	DrawInkRule(Col1X + 12.f, LeftY + 20.f, Col1W - 24.f, WeatheredSlate(0.45f), false);
	LeftY += 28.f;

	const float AvailBagH = (BodyY + BodyH - 14.f) - LeftY;
	const float TileSz = FMath::Clamp((AvailBagH - 56.f) * 0.5f, 56.f, 72.f);
	const int32 BagCols = 3;
	const int32 BagRows = 2;
	const float BagGapX = FMath::Clamp((CardInnerW - BagCols * TileSz) / FMath::Max(1, BagCols - 1), 10.f, 26.f);
	const float GridTotalW = BagCols * TileSz + (BagCols - 1) * BagGapX;
	const float BagStartX = Col1X + (Col1W - GridTotalW) * 0.5f;
	const float RowBlockH = TileSz + 20.f;
	const float BagGapY = FMath::Clamp(AvailBagH - RowBlockH * BagRows, 10.f, 24.f);
	const float BagGridH = RowBlockH * BagRows + BagGapY * (BagRows - 1);
	const float BagStartY = LeftY + FMath::Max(0.f, (AvailBagH - BagGridH) * 0.45f);

	for (int32 SlotIdx = 0; SlotIdx < BagCols * BagRows; ++SlotIdx)
	{
		const int32 Row = SlotIdx / BagCols;
		const int32 Col = SlotIdx % BagCols;
		const float SX = BagStartX + Col * (TileSz + BagGapX);
		const float SY = BagStartY + Row * (RowBlockH + BagGapY);

		const bool bHasItem = Inv && Inv->BagItems.Items.IsValidIndex(SlotIdx) && Inv->BagItems.Items[SlotIdx].Item != nullptr;
		const UDuckItemData* SlotItem = bHasItem ? Inv->BagItems.Items[SlotIdx].Item.Get() : nullptr;
		const int32 Qty = bHasItem ? Inv->BagItems.Items[SlotIdx].Quantity : 0;
		const FLinearColor SlotBorder = bHasItem ? GetRichRarityColor(SlotItem->Rarity) : WeatheredSlate(0.65f);

		DrawForgedSlot(SX, SY, TileSz, SlotBorder, bHasItem, GetIconForItem(SlotItem), TEXT(""));

		// Clean 1..6 hotkey numeral top-left
		const bool bHotkey = (SlotIdx < 2);
		DrawStyledText(
			FString::Printf(TEXT("%d"), SlotIdx + 1),
			bHotkey ? BurnishedGold(1.f) : WeatheredSlate(0.95f),
			SX + 5.f, SY + 2.f,
			EDuckTextStyle::BadgeCompact,
			EDuckTextAlign::Left,
			13.f);

		if (bHasItem)
		{
			DrawStyledText(
				FString::Printf(TEXT("x%d"), Qty),
				ParchmentIvory(1.f),
				SX + TileSz - 4.f, SY + TileSz - 18.f,
				EDuckTextStyle::BadgeCompact,
				EDuckTextAlign::Right,
				13.f);

			DrawFittedText(
				GetConciseConsumableLabel(SlotItem),
				MutedStone(1.f),
				SX + TileSz * 0.5f, SY + TileSz + 3.f,
				TileSz + 10.f,
				EDuckTextStyle::BadgeCompact,
				EDuckTextAlign::Center,
				13.f);
		}
	}

	// ========================================================================
	// COLUMN 2: ATTRIBUTES (7px RECESSED BARS + 1px CATCHLIGHT + LIFTED LABELS)
	// ========================================================================
	DrawOrnatePanel(Col2X, BodyY, Col2W, BodyH, MutedStone(0.75f), true, true, 0.90f);
	DrawStyledText(TEXT("ATTRIBUTES"), AgedGold(1.f), Col2X + 14.f, BodyY + 10.f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 18.f);
	DrawInkRule(Col2X + 12.f, BodyY + 38.f, Col2W - 24.f, MutedStone(0.55f), false);

	if (AS)
	{
		struct FAttrRow
		{
			FString Label;
			FString ValueText;
			float NormPct;
			FLinearColor BarColor;
		};

		const TArray<FAttrRow> Rows = {
			{ TEXT("Health"),        FString::Printf(TEXT("%.0f / %.0f"), AS->GetHealth(), AS->GetMaxHealth()),
			  AS->GetMaxHealth() > 0.f ? AS->GetHealth() / AS->GetMaxHealth() : 0.f, JadeVital(1.f) },
			{ TEXT("Shield"),        FString::Printf(TEXT("%.0f / %.0f"), AS->GetShield(), AS->GetMaxShield()),
			  AS->GetMaxShield() > 0.f ? AS->GetShield() / AS->GetMaxShield() : 0.f, CelestialAzure(1.f) },
			{ TEXT("Attack Power"),  FString::Printf(TEXT("%.0f"), AS->GetAttackPower()),
			  FMath::Clamp(AS->GetAttackPower() / 120.f, 0.06f, 1.f), SRGB(232, 138, 56, 1.f) },
			{ TEXT("Attack Speed"),  FString::Printf(TEXT("%.2fx"), AS->GetAttackSpeed()),
			  FMath::Clamp(AS->GetAttackSpeed() / 2.5f, 0.06f, 1.f), CelestialAzure(1.f) },
			{ TEXT("Crit Chance"),   FString::Printf(TEXT("%.0f%%"), AS->GetCritChance() * 100.f),
			  FMath::Clamp(AS->GetCritChance(), 0.f, 1.f), BurnishedGold(1.f) },
			{ TEXT("Crit Damage"),   FString::Printf(TEXT("%.2fx"), AS->GetCritMultiplier()),
			  FMath::Clamp((AS->GetCritMultiplier() - 1.f) / 2.5f, 0.06f, 1.f), SRGB(232, 114, 54, 1.f) },
			{ TEXT("Armor Pen"),     FString::Printf(TEXT("%.0f"), AS->GetArmorPenetration()),
			  FMath::Clamp(AS->GetArmorPenetration() / 60.f, 0.f, 1.f), CinnabarRed(1.f) },
			{ TEXT("Armor"),         FString::Printf(TEXT("%.0f"), AS->GetArmor()),
			  FMath::Clamp(AS->GetArmor() / 100.f, 0.04f, 1.f), MutedStone(1.f) },
			{ TEXT("Life Steal"),    FString::Printf(TEXT("%.0f%%"), AS->GetLifeSteal() * 100.f),
			  FMath::Clamp(AS->GetLifeSteal() / 0.45f, 0.f, 1.f), CinnabarRed(0.95f) },
			{ TEXT("Move Speed"),    FString::Printf(TEXT("%.0f"), AS->GetMoveSpeed()),
			  FMath::Clamp((AS->GetMoveSpeed() - 300.f) / 700.f, 0.08f, 1.f), JadeVital(0.95f) },
			{ TEXT("Cooldown Red."), FString::Printf(TEXT("%.0f%%"), AS->GetCooldownReduction() * 100.f),
			  FMath::Clamp(AS->GetCooldownReduction() / 0.65f, 0.f, 1.f), AmethystAccent(1.f) },
			{ TEXT("Bonus Jumps"),   FString::Printf(TEXT("+%.0f"), AS->GetBonusJumps()),
			  FMath::Clamp(AS->GetBonusJumps() / 4.f, 0.f, 1.f), CelestialAzure(0.95f) }
		};

		const float SummaryH = 66.f;
		const float SummaryY = BodyY + BodyH - SummaryH - 12.f;
		const float AttrStartY = BodyY + 46.f;
		const float AttrAvailH = (SummaryY - 10.f) - AttrStartY;
		const float RowH = FMath::Clamp(AttrAvailH / static_cast<float>(Rows.Num()), 30.f, 40.f);
		const float RowX = Col2X + 14.f;
		const float RowW = Col2W - 28.f;

		for (int32 r = 0; r < Rows.Num(); ++r)
		{
			const float RY = AttrStartY + r * RowH;
			if (r % 2 == 0)
			{
				DrawRect(SRGB(20, 24, 34, 0.36f), RowX - 3.f, RY, RowW + 6.f, RowH - 2.f);
			}

			DrawStyledText(Rows[r].Label, MutedStone(1.f), RowX + 2.f, RY + 1.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
			DrawStyledText(Rows[r].ValueText, ParchmentIvory(1.f), RowX + RowW - 2.f, RY + 1.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);

			// 7px recessed stat bar with 1px bottom catchlight
			const float BarY = RY + FMath::Min(21.f, RowH - 9.f);
			DrawProgressBar(RowX + 1.f, BarY, RowW - 2.f, 7.f, Rows[r].NormPct, Rows[r].BarColor, InkRecessed(0.98f), TEXT(""), 0);
		}

		// Build Summary Plaque
		const float EstDPS = AS->GetAttackPower() * AS->GetAttackSpeed()
			* (1.f + FMath::Clamp(AS->GetCritChance(), 0.f, 1.f) * FMath::Max(0.f, AS->GetCritMultiplier() - 1.f));
		const float EffectiveHP = (AS->GetMaxHealth() + AS->GetMaxShield())
			* (1.f + FMath::Max(0.f, AS->GetArmor()) / 100.f);

		const float PlaqueX = Col2X + 12.f;
		const float PlaqueW = Col2W - 24.f;
		DrawGradientRect(PlaqueX, SummaryY, PlaqueW, SummaryH, SRGB(24, 20, 15, 0.96f), InkDeep(0.98f), 5);
		DrawRect(AgedGold(0.75f), PlaqueX, SummaryY, PlaqueW, 1.2f);
		DrawRect(IronRim(0.80f), PlaqueX, SummaryY + SummaryH - 1.f, PlaqueW, 1.f);

		const float MidX = PlaqueX + PlaqueW * 0.5f;
		DrawRect(AgedGold(0.35f), MidX, SummaryY + 10.f, 1.f, SummaryH - 20.f);

		DrawStyledText(FString::Printf(TEXT("%.1f"), EstDPS), BurnishedGold(1.f), PlaqueX + PlaqueW * 0.25f, SummaryY + 10.f, EDuckTextStyle::HudNumeric, EDuckTextAlign::Center, 20.f);
		DrawStyledText(TEXT("EST. DPS"), MutedStone(1.f), PlaqueX + PlaqueW * 0.25f, SummaryY + 41.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);

		DrawStyledText(FString::Printf(TEXT("%.0f"), EffectiveHP), JadeVital(1.f), PlaqueX + PlaqueW * 0.75f, SummaryY + 10.f, EDuckTextStyle::HudNumeric, EDuckTextAlign::Center, 20.f);
		DrawStyledText(TEXT("EFF. HP"), MutedStone(1.f), PlaqueX + PlaqueW * 0.75f, SummaryY + 41.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
	}

	// ========================================================================
	// COLUMN 3: RELIC VAULT (I-XII ROMAN NUMERALS + 14% RARITY BACKLIGHT GLOW)
	// ========================================================================
	DrawOrnatePanel(Col3X, BodyY, Col3W, BodyH, AmethystAccent(0.84f), true, true, 0.90f);
	DrawStyledText(TEXT("RELIC VAULT"), AgedGold(1.f), Col3X + 14.f, BodyY + 10.f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 18.f);

	const int32 UniqueRelics = Rel ? Rel->Relics.Entries.Num() : 0;
	const int32 TotalStacks = Rel ? Rel->GetTotalRelicCount() : 0;
	const FString VaultCount = FString::Printf(TEXT("%d / 12"), FMath::Min(UniqueRelics, 12));
	DrawStyledText(VaultCount, AmethystAccent(1.f), Col3X + Col3W - 14.f, BodyY + 13.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 14.f);
	DrawInkRule(Col3X + 12.f, BodyY + 38.f, Col3W - 24.f, AmethystAccent(0.55f), false);

	const float FooterH = 38.f;
	const float FooterY = BodyY + BodyH - FooterH - 12.f;
	const float GridTopY = BodyY + 46.f;
	const float GridAvailH = (FooterY - 10.f) - GridTopY;
	const float RelInnerW = Col3W - 24.f;

	const int32 GridCols = 3;
	const int32 GridRows = 4;
	const int32 TotalSockets = GridCols * GridRows;
	const float CellGapX = 8.f;
	const float CellGapY = 8.f;
	const float CellW = (RelInnerW - (GridCols - 1) * CellGapX) / static_cast<float>(GridCols);
	const float CellH = (GridAvailH - (GridRows - 1) * CellGapY) / static_cast<float>(GridRows);
	const float IconSz = FMath::Clamp(CellH - 40.f, 48.f, 64.f);

	FDuckStatBonus TotalRelicPassive;
	int32 ActiveProcCount = 0;
	if (Rel)
	{
		for (const FDuckRelicEntry& E : Rel->Relics.Entries)
		{
			if (!E.Relic) continue;
			AccumulateStatBonus(TotalRelicPassive, E.Relic->PassiveStatBonus, E.StackCount);
			ActiveProcCount += E.Relic->Procs.Num();
		}
	}

	for (int32 i = 0; i < TotalSockets; ++i)
	{
		const int32 Row = i / GridCols;
		const int32 Col = i % GridCols;
		const float CellX = Col3X + 12.f + Col * (CellW + CellGapX);
		const float CellY = GridTopY + Row * (CellH + CellGapY);

		const bool bHasRelic = Rel && Rel->Relics.Entries.IsValidIndex(i) && Rel->Relics.Entries[i].Relic != nullptr;
		const UDuckRelicData* RelicData = bHasRelic ? Rel->Relics.Entries[i].Relic.Get() : nullptr;
		const int32 Stacks = bHasRelic ? Rel->Relics.Entries[i].StackCount : 0;
		const FLinearColor RarityCol = bHasRelic ? GetRichRarityColor(RelicData->Rarity) : WeatheredSlate(0.65f);

		// Vault cell backing + 14% rarity backlight glow behind populated cells!
		DrawGradientRect(
			CellX, CellY, CellW, CellH,
			bHasRelic ? InkPanel(0.94f) : InkDeep(0.76f),
			InkRecessed(0.94f),
			4);
		if (bHasRelic)
		{
			DrawRect(WithAlpha(RarityCol, 0.14f), CellX + 1.f, CellY + 1.f, CellW - 2.f, CellH - 2.f);
		}
		DrawRect(bHasRelic ? WithAlpha(RarityCol, 0.78f) : IronRim(0.65f), CellX, CellY, CellW, bHasRelic ? 1.8f : 1.f);
		DrawRect(IronRim(0.72f), CellX, CellY + CellH - 1.f, CellW, 1.f);

		const float IconX = CellX + (CellW - IconSz) * 0.5f;
		const float IconY = CellY + (bHasRelic ? 6.f : FMath::Max(6.f, (CellH - IconSz - 22.f) * 0.5f));
		DrawForgedSlot(
			IconX, IconY, IconSz,
			RarityCol,
			bHasRelic,
			bHasRelic ? GetIconForRelic(RelicData) : nullptr,
			bHasRelic ? RelicData->ShortGlyph : TEXT(""));

		if (bHasRelic)
		{
			DrawStyledText(
				FString::Printf(TEXT("x%d"), Stacks),
				ParchmentIvory(1.f),
				IconX + IconSz - 3.f, IconY + IconSz - 17.f,
				EDuckTextStyle::BadgeCompact,
				EDuckTextAlign::Right,
				13.f);

			DrawFittedText(
				RelicData->DisplayName.ToString(),
				RarityCol,
				CellX + CellW * 0.5f, IconY + IconSz + 3.f,
				CellW - 6.f,
				EDuckTextStyle::BadgeCompact,
				EDuckTextAlign::Center,
				13.f);

			if (CellH >= IconSz + 40.f)
			{
				DrawFittedText(
					FormatSingleShortStat(RelicData),
					MutedStone(1.f),
					CellX + CellW * 0.5f, IconY + IconSz + 20.f,
					CellW - 6.f,
					EDuckTextStyle::BadgeCompact,
					EDuckTextAlign::Center,
					13.f);
			}
		}
		else
		{
			// Roman numerals I-XII ONLY (dropped "SOCKET " prefix!)
			DrawStyledText(
				GetRomanNumeral(i + 1),
				WeatheredSlate(0.85f),
				CellX + CellW * 0.5f,
				IconY + IconSz + 4.f,
				EDuckTextStyle::BadgeCompact,
				EDuckTextAlign::Center,
				13.f);
		}
	}

	// Relic Vault Footer
	const float FooterX = Col3X + 12.f;
	const float FooterW = Col3W - 24.f;
	DrawRect(InkRecessed(0.92f), FooterX, FooterY, FooterW, FooterH);
	DrawRect(AmethystAccent(0.45f), FooterX, FooterY, FooterW, 1.2f);
	DrawRect(IronRim(0.75f), FooterX, FooterY + FooterH - 1.f, FooterW, 1.f);

	if (UniqueRelics == 0)
	{
		DrawFittedText(
			TEXT("Loot Chests · Elites · Shrines"),
			MutedStone(0.95f),
			FooterX + FooterW * 0.5f, FooterY + 10.f,
			FooterW - 16.f,
			EDuckTextStyle::BadgeCompact,
			EDuckTextAlign::Center,
			13.f);
	}
	else
	{
		TArray<FString> SynergyParts = ExtractStatChips(TotalRelicPassive, 2);
		if (ActiveProcCount > 0)
		{
			SynergyParts.Add(FString::Printf(TEXT("%d PROC%s"), ActiveProcCount, ActiveProcCount == 1 ? TEXT("") : TEXT("S")));
		}
		const FString SynLine = (SynergyParts.Num() > 0)
			? FString::Join(SynergyParts, TEXT("  ·  "))
			: FString::Printf(TEXT("%d RELICS  ·  %d STACKS"), UniqueRelics, TotalStacks);

		DrawFittedText(
			SynLine,
			BurnishedGold(0.96f),
			FooterX + FooterW * 0.5f, FooterY + 10.f,
			FooterW - 16.f,
			EDuckTextStyle::BadgeCompact,
			EDuckTextAlign::Center,
			13.f);
	}
}

// ============================================================================
// [C] CLASS PICKER (STRICT 3-COLUMN STAT ROWS, 68x68 PORTRAIT + RADIAL GLOW)
// ============================================================================

void ADuckHUD::DrawClassSelectionModal(ADuckPlayerState* PS)
{
	if (!PS) return;

	const float ClipX = Canvas->ClipX;
	const float ClipY = Canvas->ClipY;

	// Deepened scrim 0.88
	DrawRect(SRGB(5, 6, 10, 0.88f), 0.f, 0.f, ClipX, ClipY);
	DrawGradientRect(0.f, 0.f, ClipX, ClipY * 0.16f, SRGB(0, 0, 0, 0.52f), SRGB(0, 0, 0, 0.f), 6);
	DrawGradientRect(0.f, ClipY * 0.82f, ClipX, ClipY * 0.18f, SRGB(0, 0, 0, 0.f), SRGB(0, 0, 0, 0.58f), 6);

	const float ModalW = FMath::Min(ClipX - 24.f, FMath::Clamp(ClipX * 0.82f, 920.f, 1140.f));
	const float ModalH = FMath::Min(ClipY - 22.f, FMath::Clamp(ClipY * 0.84f, 590.f, 690.f));
	const float X = (ClipX - ModalW) * 0.5f;
	const float Y = (ClipY - ModalH) * 0.5f;

	DrawOrnatePanel(X, Y, ModalW, ModalH, AgedGold(0.95f), true, true, 1.0f);

	// Header Bar
	const float HeaderH = 62.f;
	DrawGradientRect(X + 5.f, Y + 5.f, ModalW - 10.f, HeaderH, InkPanel(0.96f), InkDeep(0.98f), 6);
	DrawStyledText(TEXT("CHOOSE GUARDIAN"), ParchmentIvory(1.f), X + 24.f, Y + 16.f, EDuckTextStyle::HeroTitle, EDuckTextAlign::Left, 26.f);

	DrawPillBadge(
		X + ModalW - 124.f, Y + 19.f, 104.f, 32.f,
		TEXT("[C] CLOSE"),
		SRGB(38, 15, 19, 0.96f),
		CinnabarRed(0.88f),
		ParchmentIvory(1.f),
		13.f);

	DrawInkRule(X + 16.f, Y + HeaderH + 6.f, ModalW - 32.f, AgedGold(0.88f), true);

	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!Reg) return;

	const auto& AllClasses = Reg->GetAllClasses();
	const int32 NumCards = FMath::Min(AllClasses.Num(), 2);
	if (NumCards <= 0) return;

	const float Pad = 18.f;
	const float CardGap = 18.f;
	const float CardW = (ModalW - Pad * 2.f - CardGap * (NumCards - 1)) / static_cast<float>(NumCards);
	const float CardY = Y + HeaderH + 18.f;
	const float CardH = (Y + ModalH - 18.f) - CardY;

	const UDuckCharacterClassData* CurrentCls = PS->GetSelectedClass();

	for (int32 i = 0; i < NumCards; ++i)
	{
		UDuckCharacterClassData* C = AllClasses[i];
		if (!C) continue;

		const float CX = X + Pad + i * (CardW + CardGap);
		const bool bIsSelected = (CurrentCls == C);

		// Bright gold border on selected card vs 45% dim border on unselected
		const FLinearColor FrameAccent = bIsSelected ? BurnishedGold(1.f) : WithAlpha(C->AccentColor, 0.45f);
		DrawOrnatePanel(CX, CardY, CardW, CardH, FrameAccent, true, bIsSelected, bIsSelected ? 1.0f : 0.45f);

		// Smooth horizontal alpha-fade class tint behind portrait header
		DrawHorizontalFadeRect(CX + 4.f, CardY + 4.f, CardW - 8.f, 88.f, WithAlpha(C->PrimaryColor, bIsSelected ? 0.16f : 0.08f), WithAlpha(C->PrimaryColor, 0.f), 14);

		// 68x68 Portrait with class radial glow
		const float PortSz = 68.f;
		const float PortX = CX + 16.f;
		const float PortY = CardY + 14.f;
		const float PortCX = PortX + PortSz * 0.5f;
		const float PortCY = PortY + PortSz * 0.5f;

		// Layered class radial glow
		for (int32 g = 3; g >= 1; --g)
		{
			const float Expand = static_cast<float>(g) * 4.5f;
			const float GlowA = (bIsSelected ? 0.14f : 0.07f) / static_cast<float>(g);
			DrawRect(WithAlpha(C->AccentColor, GlowA), PortCX - PortSz * 0.5f - Expand, PortCY - PortSz * 0.5f - Expand, PortSz + Expand * 2.f, PortSz + Expand * 2.f);
		}

		DrawRect(InkRecessed(0.98f), PortX, PortY, PortSz, PortSz);
		if (UTexture2D* PortTex = GetPortraitForClass(C))
		{
			DrawTexture(PortTex, PortX + 2.f, PortY + 2.f, PortSz - 4.f, PortSz - 4.f, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
		}
		const FLinearColor PortRim = bIsSelected ? BurnishedGold(0.98f) : WithAlpha(C->AccentColor, 0.55f);
		DrawRect(PortRim, PortX, PortY, PortSz, 2.f);
		DrawRect(PortRim, PortX, PortY + PortSz - 2.f, PortSz, 2.f);
		DrawRect(PortRim, PortX, PortY, 2.f, PortSz);
		DrawRect(PortRim, PortX + PortSz - 2.f, PortY, 2.f, PortSz);

		// Class Name + Role Title
		const float InfoX = PortX + PortSz + 14.f;
		const float InfoMaxW = (CX + CardW - 16.f) - InfoX;
		DrawFittedText(C->DisplayName.ToString().ToUpper(), ParchmentIvory(1.f), InfoX, CardY + 16.f, InfoMaxW, EDuckTextStyle::HeroTitle, EDuckTextAlign::Left, 24.f);
		DrawFittedText(C->RoleTitle.ToString().ToUpper(), bIsSelected ? BurnishedGold(1.f) : AgedGold(0.86f), InfoX, CardY + 52.f, InfoMaxW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);

		// Archetype 1-liner
		DrawFittedText(GetClassArchetypeOneLiner(C), MutedStone(1.f), CX + 16.f, CardY + 94.f, CardW - 32.f, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 14.f);

		// ==================== STRICT 3-COLUMN NON-OVERLAPPING STAT ROWS ====================
		// [84px Label] | [Flex 10px Bar Track, ZERO inner text] | [114px Right-Aligned Value]
		const float StatStartY = CardY + 124.f;
		const float RowX = CX + 16.f;
		const float RowTotalW = CardW - 32.f;
		const float LabelColW = 84.f;
		const float ValueColW = 114.f;
		const float ColPad = 10.f;
		const float TrackX = RowX + LabelColW + ColPad;
		const float TrackW = FMath::Max(40.f, RowTotalW - LabelColW - ValueColW - ColPad * 2.f);
		const float ValueRightX = RowX + RowTotalW;

		const float VitalityPct = FMath::Clamp((C->BaseMaxHealth + C->BaseMaxShield + C->BaseArmor * 2.f) / 360.f, 0.15f, 1.f);
		const float DamagePct   = FMath::Clamp((C->BaseAttackPower * C->BaseAttackSpeed * (1.f + C->BaseCritChance)) / 42.f, 0.15f, 1.f);
		const float MobilityPct = FMath::Clamp((C->BaseMoveSpeed - 420.f) / 320.f, 0.20f, 1.f);

		struct FPickerStatRow
		{
			const TCHAR* Label;
			float Pct;
			FLinearColor BarCol;
			FString ValueStr;
		};
		const TArray<FPickerStatRow> StatRows = {
			{ TEXT("VITALITY"), VitalityPct, JadeVital(1.f),         FString::Printf(TEXT("%.0f HP · %.0f SHD"), C->BaseMaxHealth, C->BaseMaxShield) },
			{ TEXT("DAMAGE"),   DamagePct,   SRGB(232, 134, 52, 1.f), FString::Printf(TEXT("%.0f ATK · %.0f%%"), C->BaseAttackPower, C->BaseCritChance * 100.f) },
			{ TEXT("MOBILITY"), MobilityPct, CelestialAzure(1.f),    FString::Printf(TEXT("%.0f SPD"), C->BaseMoveSpeed) }
		};

		for (int32 s = 0; s < StatRows.Num(); ++s)
		{
			const float RY = StatStartY + s * 25.f;
			// Col 1: 84px Label
			DrawStyledText(StatRows[s].Label, MutedStone(1.f), RowX, RY, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
			// Col 2: Flex 10px Bar Track, ZERO inner text
			DrawProgressBar(TrackX, RY + 4.f, TrackW, 10.f, StatRows[s].Pct, StatRows[s].BarCol, InkRecessed(0.96f), TEXT(""), 0);
			// Col 3: 114px Right-Aligned Value
			DrawFittedText(StatRows[s].ValueStr, ParchmentIvory(1.f), ValueRightX, RY, ValueColW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
		}

		// ==================== CLEAN 40x40 ABILITY KIT ROWS ====================
		float AbY = StatStartY + 84.f;
		DrawStyledText(TEXT("ABILITY KIT"), AgedGold(0.96f), CX + 16.f, AbY, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
		DrawInkRule(CX + 16.f, AbY + 20.f, CardW - 32.f, AgedGold(0.45f), false);
		AbY += 28.f;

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

		const float BtnH = 34.f;
		const float BtnY = CardY + CardH - BtnH - 14.f;
		const float KitAvailH = FMath::Max(184.f, (BtnY - 12.f) - AbY);
		const float KitRowH = FMath::Clamp(KitAvailH / 4.f, 46.f, 58.f);

		for (int32 k = 0; k < Kit.Num(); ++k)
		{
			const float KY = AbY + k * KitRowH;
			const float RowBoxH = KitRowH - 6.f;
			const UDuckGameplayAbility* CDO = Kit[k].Cls ? Kit[k].Cls->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
			const FLinearColor AbCol = CDO ? CDO->AbilityAccentColor : C->AccentColor;

			DrawGradientRect(CX + 16.f, KY, CardW - 32.f, RowBoxH, InkPanel(0.92f), InkDeep(0.96f), 4);
			DrawRect(AbCol, CX + 16.f, KY, 2.5f, RowBoxH);
			DrawRect(IronRim(0.65f), CX + 16.f, KY + RowBoxH - 1.f, CardW - 32.f, 1.f);

			// Clean 40x40 ability icon tile
			const float IconSz = FMath::Min(40.f, RowBoxH - 4.f);
			const float IconY = KY + (RowBoxH - IconSz) * 0.5f;
			DrawAbilityIconTile(CDO, CX + 24.f, IconY, IconSz, AbCol, 0.f);

			const float TextX = CX + 24.f + IconSz + 12.f;
			const float TextRightX = CX + CardW - 24.f;

			if (CDO)
			{
				const FString KeyAndName = FString::Printf(TEXT("[%s]  %s"), Kit[k].Key, *CDO->AbilityDisplayName.ToString());
				DrawFittedText(KeyAndName, ParchmentIvory(1.f), TextX, KY + 4.f, (TextRightX - TextX) - 52.f, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 14.f);
				DrawStyledText(FString::Printf(TEXT("%.1fs"), CDO->BaseCooldown), WeatheredSlate(1.f), TextRightX, KY + 5.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
				DrawFittedText(GetAbilityShortTag(CDO), MutedStone(1.f), TextX, KY + 24.f, TextRightX - TextX, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
			}
		}

		// Bottom Action Button: Solid ACTIVE button on selected vs subtle prompt on unselected
		if (bIsSelected)
		{
			DrawPillBadge(
				CX + 16.f, BtnY, CardW - 32.f, BtnH,
				TEXT("ACTIVE"),
				JadeVital(0.96f),
				BurnishedGold(0.98f),
				InkDeep(1.f),
				15.f);
		}
		else
		{
			DrawPillBadge(
				CX + 16.f, BtnY, CardW - 32.f, BtnH,
				FString::Printf(TEXT("PRESS [%d] TO SELECT"), i + 1),
				InkPanel(0.92f),
				AgedGold(0.55f),
				ParchmentIvory(0.92f),
				14.f);
		}
	}
}
