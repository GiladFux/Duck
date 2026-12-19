#include "UI/DuckHUD.h"
#include "UI/DuckIconPaths.h"
#include "Misc/PackageName.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckAbilities.h"
#include "UObject/ConstructorHelpers.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Boss/DuckBossPylon.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckBossCharacter.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "CanvasItem.h"
#include "GlobalRenderResources.h"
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

	static TArray<FString> ExtractStatChips(const FDuckStatBonus& Bonus, int32 MaxChips = 3)
	{
		TArray<FString> Parts;
		if (FMath::Abs(Bonus.AttackPower) >= 0.5f)         Parts.Add(FString::Printf(TEXT("+%.0f ATK"), Bonus.AttackPower));
		if (FMath::Abs(Bonus.AttackSpeed) >= 0.01f)        Parts.Add(FString::Printf(TEXT("+%.0f%% SPD"), Bonus.AttackSpeed * 100.f));
		if (FMath::Abs(Bonus.DamageBonus) >= 0.005f)       Parts.Add(FString::Printf(TEXT("+%s%% DMG"), *FText::AsNumber(Bonus.DamageBonus * 100.f).ToString()));
		if (FMath::Abs(Bonus.CritChance) >= 0.005f)        Parts.Add(FString::Printf(TEXT("+%.0f%% CRIT"), Bonus.CritChance * 100.f));
		if (FMath::Abs(Bonus.CritMultiplier) >= 0.01f)     Parts.Add(FString::Printf(TEXT("+%.0f%% CDMG"), Bonus.CritMultiplier * 100.f));
		if (FMath::Abs(Bonus.MaxHealth) >= 0.5f)           Parts.Add(FString::Printf(TEXT("+%.0f HP"), Bonus.MaxHealth));
		if (FMath::Abs(Bonus.MaxShield) >= 0.5f)           Parts.Add(FString::Printf(TEXT("+%.0f Barrier"), Bonus.MaxShield));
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

	static FString BuildRelicSummaryLine(const UDuckRelicData* Relic)
	{
		if (!Relic) return TEXT("");
		if (!Relic->Description.IsEmpty()) return Relic->Description.ToString();
		return FString::Join(ExtractStatChips(Relic->PassiveStatBonus, 2), TEXT("  ·  "));
	}

	static FString BuildItemSummaryLine(const UDuckItemData* Item)
	{
		if (!Item) return TEXT("");
		TArray<FString> Parts;
		if (Item->Category == EDuckItemCategory::Weapon || Item->Category == EDuckItemCategory::Defense)
		{
			Parts = ExtractStatChips(Item->EquipStatBonus, 3);
		}
		else if (Item->Category == EDuckItemCategory::Consumable)
		{
			if (!Item->Description.IsEmpty()) return Item->Description.ToString();
			if (Item->ConsumableHealAmount >= 1.f)
			{
				Parts.Add(FString::Printf(TEXT("+%.0f HP"), Item->ConsumableHealAmount));
			}
			if (Item->ConsumableShieldAmount >= 1.f)
			{
				Parts.Add(FString::Printf(TEXT("+%.0f Barrier"), Item->ConsumableShieldAmount));
			}
			TArray<FString> BuffChips = ExtractStatChips(Item->ConsumableTempBuff, 2);
			Parts.Append(BuffChips);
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
		case EDuckItemCategory::Defense:    return TEXT("DEF");
		case EDuckItemCategory::Consumable: return TEXT("USE");
		case EDuckItemCategory::Material:
		default:                            return TEXT("MAT");
		}
	}

	static FString GetAbilityDockLabel(const UDuckGameplayAbility* CDO)
	{
		return (CDO->AbilityHudLabel.IsEmpty() ? CDO->AbilityDisplayName : CDO->AbilityHudLabel).ToString();
	}

	static FString GetConciseConsumableLabel(const UDuckItemData* Item)
	{
		if (!Item) return TEXT("");
		const FString IdLower = Item->ItemId.ToString().ToLower();
		const FString Name = Item->DisplayName.ToString();
		if (IdLower.Contains(TEXT("stormcaller")) || Name.Contains(TEXT("Bell"))) return TEXT("Bell");
		if (IdLower.Contains(TEXT("jademirror")) || Name.Contains(TEXT("Mirror"))) return TEXT("Mirror");
		if (IdLower.Contains(TEXT("galewing")) || Name.Contains(TEXT("Galewing"))) return TEXT("Gale");
		if (IdLower.Contains(TEXT("cindercenser")) || Name.Contains(TEXT("Censer"))) return TEXT("Censer");
		if (Name.Contains(TEXT("Elixir"))) return TEXT("Elixir");
		if (Name.Contains(TEXT("Tonic")))  return TEXT("Tonic");
		if (Name.Contains(TEXT("Potion"))) return TEXT("Potion");
		TArray<FString> Words;
		Name.ParseIntoArrayWS(Words);
		return Words.Num() > 0 ? Words[0] : Name;
	}

	static FString FormatCombatNumber(float Amount)
	{
		const float AbsAmt = FMath::Max(0.f, Amount);
		if (AbsAmt >= 10000.f)
		{
			return FString::Printf(TEXT("%.1fk"), AbsAmt / 1000.f);
		}
		const int32 Rounded = FMath::RoundToInt(AbsAmt);
		if (Rounded >= 1000)
		{
			return FString::Printf(TEXT("%d,%03d"), Rounded / 1000, Rounded % 1000);
		}
		return FString::Printf(TEXT("%d"), Rounded);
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
		if (IdLower.Contains(TEXT("pyre")) || NameLower.Contains(TEXT("pyre")))
		{
			return TEXT("Ember spellblade · Explosive firebolts, solar pillar & supernova");
		}
		if (IdLower.Contains(TEXT("umbra")) || NameLower.Contains(TEXT("umbra")))
		{
			return TEXT("Shadow assassin · +1 Air Jump, rapid flurry, daggers & eclipse blink");
		}
		if (IdLower.Contains(TEXT("verdant")) || NameLower.Contains(TEXT("verdant")))
		{
			return TEXT("Grove mystic · Homing thorns, healing cyclone & sanctuary spire");
		}
		return C->RoleTitle.ToString();
	}

	struct FAbilityPresentation
	{
		int32 Cell;
		const TCHAR* Summary;
	};

	static const FAbilityPresentation* AbilityPresentation(const UDuckGameplayAbility* CDO)
	{
		if (!CDO) return nullptr;

		// Row-major order in T_AbilityEmblems. Resolve the most specific class
		// first so a derived projectile never inherits the wrong spell artwork.
		static const TMap<const UClass*, FAbilityPresentation> Entries = {
			{UGA_DuckMeleeCombo::StaticClass(), {0, TEXT("Three sweeping strikes")}},
			{UGA_DuckAoEBlast::StaticClass(), {1, TEXT("Stun foes and gain a barrier")}},
			{UGA_DuckDash::StaticClass(), {2, TEXT("Evade attacks · Two charges")}},
			{UGA_DuckLeapSlam::StaticClass(), {3, TEXT("Leap and shatter the ground")}},
			{UGA_DuckProjectileAttack::StaticClass(), {4, TEXT("Rapid arcane bolts")}},
			{UGA_DuckChronoRail::StaticClass(), {5, TEXT("Piercing lightning volley")}},
			{UGA_DuckDeployTurret::StaticClass(), {6, TEXT("Summon a crystal sentry")}},
			{UGA_DuckFirebolt::StaticClass(), {7, TEXT("Explodes on impact")}},
			{UGA_DuckSolarEruption::StaticClass(), {8, TEXT("Raise a pillar of fire")}},
			{UGA_DuckSupernovaRing::StaticClass(), {9, TEXT("Firestorm, barrier and haste")}},
			{UGA_DuckShadowFlurry::StaticClass(), {10, TEXT("Three strikes · High crit chance")}},
			{UGA_DuckShadowFan::StaticClass(), {11, TEXT("A fan of piercing daggers")}},
			{UGA_DuckEclipseBlink::StaticClass(), {12, TEXT("Blink and strike from shadow")}},
			{UGA_DuckThornLance::StaticClass(), {13, TEXT("Thorns that seek their mark")}},
			{UGA_DuckGaleCyclone::StaticClass(), {14, TEXT("Repel foes and restore health")}},
			{UGA_DuckSanctuaryTotem::StaticClass(), {15, TEXT("Heal allies and strike foes")}}
		};
		for (const UClass* Class = CDO->GetClass(); Class; Class = Class->GetSuperClass())
		{
			if (const auto* Entry = Entries.Find(Class)) return Entry;
		}
		return nullptr;
	}

	static FString GetAbilityShortTag(const UDuckGameplayAbility* CDO)
	{
		const auto* Entry = AbilityPresentation(CDO);
		return Entry ? Entry->Summary : TEXT("Active Skill");
	}
}

using namespace DuckHudHelpers;

ADuckHUD::ADuckHUD()
{
	static ConstructorHelpers::FObjectFinder<UTexture2D> Atlas(TEXT("/Game/Duck/Textures/Icons/T_AbilityEmblems.T_AbilityEmblems"));
	AbilityEmblems = Atlas.Object;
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
	Banner.SummaryLine = BuildRelicSummaryLine(Relic);
	Banner.IconTex = GetIconForRelic(Relic);
	Banner.FallbackGlyph = Relic->ShortGlyph;
	Banner.Elapsed = 0.f;
	Banner.Duration = 3.20f;

	LootRevealQueue.Add(MoveTemp(Banner));
}

void ADuckHUD::EnqueueItemReveal(const UDuckItemData* Item)
{
	if (!Item) return;

	FDuckLootRevealBanner Banner;
	Banner.bIsRelic = false;
	Banner.Rarity = Item->Rarity;
	Banner.RarityColor = GetRichRarityColor(Item->Rarity);
	Banner.CategoryLabel = TEXT("EQUIPMENT  ·  [Q] TO USE");
	Banner.DisplayName = Item->DisplayName.ToString();
	Banner.SummaryLine = BuildItemSummaryLine(Item);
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
	case EDuckTextStyle::MenuSerif:
		ChosenFont = SerifFont;
		BasePt = 18.f;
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
		if (IdLower.Contains(TEXT("pyre")) || NameLower.Contains(TEXT("pyre")))
		{
			if (UTexture2D* Tex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_PyreSeer.T_UI_Portrait_PyreSeer"))) return Tex;
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Aegis.T_UI_Portrait_Aegis"));
		}
		if (IdLower.Contains(TEXT("umbra")) || NameLower.Contains(TEXT("umbra")))
		{
			if (UTexture2D* Tex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_UmbraBlade.T_UI_Portrait_UmbraBlade"))) return Tex;
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Strider.T_UI_Portrait_Strider"));
		}
		if (IdLower.Contains(TEXT("verdant")) || NameLower.Contains(TEXT("verdant")))
		{
			if (UTexture2D* Tex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_VerdantWarden.T_UI_Portrait_VerdantWarden"))) return Tex;
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Strider.T_UI_Portrait_Strider"));
		}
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
	const TCHAR* Path = DuckIconPaths::ForItem(Item);
	return Path ? LoadCachedTexture(Path) : nullptr;
}

UTexture2D* ADuckHUD::GetIconForRelic(const UDuckRelicData* Relic)
{
	const TCHAR* Path = DuckIconPaths::ForRelic(Relic);
	return Path ? LoadCachedTexture(Path) : nullptr;
}

const TCHAR* DuckIconPaths::ForItem(const UDuckItemData* Item)
{
	if (!Item) return nullptr;

	const FString IdLower = Item->ItemId.ToString().ToLower();
	const FString NameLower = Item->DisplayName.ToString().ToLower();

	if (IdLower.Contains(TEXT("stormcaller")) || NameLower.Contains(TEXT("stormcaller")) || NameLower.Contains(TEXT("bell")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_StormcallerBell.T_Icon_StormcallerBell");
	}
	if (IdLower.Contains(TEXT("jademirror")) || IdLower.Contains(TEXT("mirror")) || NameLower.Contains(TEXT("mirror")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_JadeMirror.T_Icon_JadeMirror");
	}
	if (IdLower.Contains(TEXT("galewing")) || IdLower.Contains(TEXT("talisman")) || NameLower.Contains(TEXT("galewing")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_GalewingTalisman.T_Icon_GalewingTalisman");
	}
	if (IdLower.Contains(TEXT("cindercenser")) || IdLower.Contains(TEXT("censer")) || NameLower.Contains(TEXT("censer")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_CinderCenser.T_Icon_CinderCenser");
	}
	if (IdLower.Contains(TEXT("starforged")) || IdLower.Contains(TEXT("carbine")) || NameLower.Contains(TEXT("carbine")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_StarforgedCarbine.T_Icon_StarforgedCarbine");
	}
	if (IdLower.Contains(TEXT("thunderclad")) || IdLower.Contains(TEXT("blade")) || NameLower.Contains(TEXT("thunderclad")) || NameLower.Contains(TEXT("greatsword")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_ThundercladBlade.T_Icon_ThundercladBlade");
	}
	if (IdLower.Contains(TEXT("voidfang")) || NameLower.Contains(TEXT("voidfang")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_VoidfangEdge.T_Icon_VoidfangEdge");
	}
	if (IdLower.Contains(TEXT("solarstaff")) || NameLower.Contains(TEXT("solaris")) || NameLower.Contains(TEXT("emberstaff")))
	{
		static const bool bHasIcon = FPackageName::DoesPackageExist(TEXT("/Game/Duck/Textures/Icons/T_Icon_SolarStaff"));
		if (bHasIcon) return TEXT("/Game/Duck/Textures/Icons/T_Icon_SolarStaff.T_Icon_SolarStaff");
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_SunfireLantern.T_Icon_SunfireLantern");
	}
	if (IdLower.Contains(TEXT("grovehalberd")) || NameLower.Contains(TEXT("grove")) || NameLower.Contains(TEXT("halberd")))
	{
		static const bool bHasIcon = FPackageName::DoesPackageExist(TEXT("/Game/Duck/Textures/Icons/T_Icon_GroveHalberd"));
		if (bHasIcon) return TEXT("/Game/Duck/Textures/Icons/T_Icon_GroveHalberd.T_Icon_GroveHalberd");
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_ThundercladBlade.T_Icon_ThundercladBlade");
	}
	if (IdLower.Contains(TEXT("aegis")) || IdLower.Contains(TEXT("plate")) || NameLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("riftplate")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_AegisPlate.T_Icon_AegisPlate");
	}
	if (IdLower.Contains(TEXT("elixir")) || IdLower.Contains(TEXT("mending")) || NameLower.Contains(TEXT("elixir")) || NameLower.Contains(TEXT("mending")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_ElixirMending.T_Icon_ElixirMending");
	}
	if (IdLower.Contains(TEXT("berserk")) || IdLower.Contains(TEXT("tonic")) || NameLower.Contains(TEXT("berserk")) || NameLower.Contains(TEXT("tonic")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_BerserkTonic.T_Icon_BerserkTonic");
	}

	if (Item->Category == EDuckItemCategory::Defense)
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_AegisPlate.T_Icon_AegisPlate");
	}
	if (Item->Category == EDuckItemCategory::Consumable)
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_ElixirMending.T_Icon_ElixirMending");
	}
	return TEXT("/Game/Duck/Textures/Icons/T_Icon_StarforgedCarbine.T_Icon_StarforgedCarbine");
}

const TCHAR* DuckIconPaths::ForRelic(const UDuckRelicData* Relic)
{
	if (!Relic) return nullptr;
	if (Relic->RelicId == TEXT("IronKnuckle"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_IronKnuckle.T_Icon_IronKnuckle");
	if (Relic->RelicId == TEXT("SwiftSpool"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_SwiftSpool.T_Icon_SwiftSpool");
	if (Relic->RelicId == TEXT("HawksEye"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_HawksEye.T_Icon_HawksEye");
	if (Relic->RelicId == TEXT("RiptideComb"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_RiptideComb.T_Icon_RiptideComb");
	if (Relic->RelicId == TEXT("TollkeepersCoin"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_TollkeepersCoin.T_Icon_TollkeepersCoin");
	if (Relic->RelicId == TEXT("HourglassPearl"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_HourglassPearl.T_Icon_HourglassPearl");
	if (Relic->RelicId == TEXT("KingsKite"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_KingsKite.T_Icon_KingsKite");
	if (Relic->RelicId == TEXT("GaleFan"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_GaleFan.T_Icon_GaleFan");
	if (Relic->RelicId == TEXT("GlassCrown"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_GlassCrown.T_Icon_GlassCrown");
	if (Relic->RelicId == TEXT("SpringDrum"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_SpringDrum.T_Icon_SpringDrum");
	if (Relic->RelicId == TEXT("AnchorBell"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_AnchorBell.T_Icon_AnchorBell");
	if (Relic->RelicId == TEXT("BriarMirror"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_BriarMirror.T_Icon_BriarMirror");
	if (Relic->RelicId == TEXT("MeteorBoot"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_MeteorBoot.T_Icon_MeteorBoot");
	if (Relic->RelicId == TEXT("HoneyKey"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_HoneyKey.T_Icon_HoneyKey");
	if (Relic->RelicId == TEXT("FoxMask"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_FoxMask.T_Icon_FoxMask");
	if (Relic->RelicId == TEXT("ShardUrchin"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_ShardUrchin.T_Icon_ShardUrchin");
	if (Relic->RelicId == TEXT("LuckyAbacus"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_LuckyAbacus.T_Icon_LuckyAbacus");

	const FString IdLower = Relic->RelicId.ToString().ToLower();
	const FString NameLower = Relic->DisplayName.ToString().ToLower();

	if (IdLower.Contains(TEXT("windrunner")) || NameLower.Contains(TEXT("windrunner")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_WindrunnerBell.T_Icon_WindrunnerBell");
	}
	if (IdLower.Contains(TEXT("executioner")) || NameLower.Contains(TEXT("executioner")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_ExecutionerSeal.T_Icon_ExecutionerSeal");
	}
	if (IdLower.Contains(TEXT("sunfire")) || IdLower.Contains(TEXT("lantern")) || NameLower.Contains(TEXT("sunfire")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_SunfireLantern.T_Icon_SunfireLantern");
	}
	if (IdLower.Contains(TEXT("lotus")) || NameLower.Contains(TEXT("lotus")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_LotusWard.T_Icon_LotusWard");
	}
	if (IdLower.Contains(TEXT("tempest")) || IdLower.Contains(TEXT("quiver")) || NameLower.Contains(TEXT("tempest")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_TempestQuiver.T_Icon_TempestQuiver");
	}
	if (IdLower.Contains(TEXT("chalice")) || IdLower.Contains(TEXT("soulchalice")) || NameLower.Contains(TEXT("chalice")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_SoulChalice.T_Icon_SoulChalice");
	}
	if (IdLower.Contains(TEXT("chainfeather")) || IdLower.Contains(TEXT("volt")) || NameLower.Contains(TEXT("volt")) || NameLower.Contains(TEXT("chain")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_ChainFeather.T_Icon_ChainFeather");
	}
	if (IdLower.Contains(TEXT("novaegg")) || IdLower.Contains(TEXT("ember")) || NameLower.Contains(TEXT("ember")) || NameLower.Contains(TEXT("nova")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_NovaEgg.T_Icon_NovaEgg");
	}
	if (IdLower.Contains(TEXT("frostquill")) || IdLower.Contains(TEXT("glacial")) || IdLower.Contains(TEXT("frost")) || NameLower.Contains(TEXT("glacial")) || NameLower.Contains(TEXT("frost")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_FrostQuill.T_Icon_FrostQuill");
	}
	if (IdLower.Contains(TEXT("vampiricfang")) || IdLower.Contains(TEXT("crimson")) || IdLower.Contains(TEXT("fang")) || NameLower.Contains(TEXT("fang")) || NameLower.Contains(TEXT("vampir")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_VampiricFang.T_Icon_VampiricFang");
	}
	if (IdLower.Contains(TEXT("aether")) || IdLower.Contains(TEXT("prism")) || NameLower.Contains(TEXT("aether")) || NameLower.Contains(TEXT("prism")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_AetherPrism.T_Icon_AetherPrism");
	}
	if (IdLower.Contains(TEXT("bastion")) || IdLower.Contains(TEXT("sigil")) || NameLower.Contains(TEXT("bastion")) || NameLower.Contains(TEXT("sigil")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_BastionSigil.T_Icon_BastionSigil");
	}
	if (IdLower.Contains(TEXT("golden")) || IdLower.Contains(TEXT("idol")) || NameLower.Contains(TEXT("golden")) || NameLower.Contains(TEXT("gilded")) || NameLower.Contains(TEXT("idol")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_GoldenIdol.T_Icon_GoldenIdol");
	}
	if (IdLower.Contains(TEXT("phantom")) || IdLower.Contains(TEXT("feather")) || NameLower.Contains(TEXT("phantom")) || NameLower.Contains(TEXT("feather")))
	{
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_PhantomFeather.T_Icon_PhantomFeather");
	}

	for (const FDuckRelicProcDefinition& Proc : Relic->Procs)
	{
		switch (Proc.ProcType)
		{
		case EDuckRelicProcType::ChainLightning: return TEXT("/Game/Duck/Textures/Icons/T_Icon_ChainFeather.T_Icon_ChainFeather");
		case EDuckRelicProcType::ExplosiveNova:  return TEXT("/Game/Duck/Textures/Icons/T_Icon_NovaEgg.T_Icon_NovaEgg");
		case EDuckRelicProcType::FrostZone:      return TEXT("/Game/Duck/Textures/Icons/T_Icon_FrostQuill.T_Icon_FrostQuill");
		case EDuckRelicProcType::VampiricHeal:   return TEXT("/Game/Duck/Textures/Icons/T_Icon_VampiricFang.T_Icon_VampiricFang");
		case EDuckRelicProcType::HomingMissiles: return TEXT("/Game/Duck/Textures/Icons/T_Icon_AetherPrism.T_Icon_AetherPrism");
		case EDuckRelicProcType::GrantBarrier:   return TEXT("/Game/Duck/Textures/Icons/T_Icon_BastionSigil.T_Icon_BastionSigil");
		case EDuckRelicProcType::TempFrenzyBuff: return TEXT("/Game/Duck/Textures/Icons/T_Icon_PhantomFeather.T_Icon_PhantomFeather");
		default: break;
		}
	}

	return TEXT("/Game/Duck/Textures/Icons/T_Icon_GoldenIdol.T_Icon_GoldenIdol");
}

bool ADuckHUD::DrawAbilityEmblem(const UDuckGameplayAbility* AbilityCDO, float X, float Y, float Size, FLinearColor Tint)
{
	const auto* Entry = AbilityPresentation(AbilityCDO);
	if (!Entry || !AbilityEmblems || Size <= 0.f) return false;

	constexpr float Inset = 0.003f; // Keep filtering inside each cell.
	constexpr float Span = 0.25f - 2.f * Inset;
	DrawTexture(AbilityEmblems, X, Y, Size, Size, (Entry->Cell % 4) * 0.25f + Inset,
		(Entry->Cell / 4) * 0.25f + Inset, Span, Span, Tint);
	return true;
}

// ============================================================================
// DARK-MYTHIC CANVAS PRIMITIVES
// ============================================================================

// One continuous quad avoids the double-blended seams of overlapping translucent strips.
static void DrawGradientQuad(UCanvas* Canvas, float X, float Y, float W, float H,
	FLinearColor TopLeft, FLinearColor TopRight, FLinearColor BottomLeft, FLinearColor BottomRight)
{
	if (!Canvas || W <= 0.f || H <= 0.f) return;

	FCanvasTriangleItem Quad(FVector2D(X, Y), FVector2D(X + W, Y), FVector2D(X, Y + H), GWhiteTexture);
	Quad.BlendMode = SE_BLEND_Translucent;
	FCanvasUVTri& First = Quad.TriangleList[0];
	First.V0_Color = TopLeft;
	First.V1_Color = TopRight;
	First.V2_Color = BottomLeft;

	FCanvasUVTri Second = First;
	Second.V0_Pos = FVector2D(X + W, Y + H);
	Second.V0_Color = BottomRight;
	Swap(Second.V1_Pos, Second.V2_Pos);
	Swap(Second.V1_Color, Second.V2_Color);
	Quad.TriangleList.Add(Second);
	Canvas->DrawItem(Quad);
}

void ADuckHUD::DrawGradientRect(float X, float Y, float W, float H, FLinearColor TopCol, FLinearColor BottomCol)
{
	DrawGradientQuad(Canvas, X, Y, W, H, TopCol, TopCol, BottomCol, BottomCol);
}

void ADuckHUD::DrawHorizontalFadeRect(float X, float Y, float W, float H, FLinearColor LeftCol, FLinearColor RightCol)
{
	DrawGradientQuad(Canvas, X, Y, W, H, LeftCol, RightCol, LeftCol, RightCol);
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
	DrawGradientRect(X, Y, W, H, InkPanel(0.97f), InkDeep(0.98f));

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
		WithAlpha(TrimCol, 0.08f * BS), WithAlpha(TrimCol, 0.f));
	DrawGradientRect(
		X + 2.f, Y + H - FMath::Min(H * 0.16f, 36.f) - 2.f, W - 4.f, FMath::Min(H * 0.16f, 36.f),
		SRGB(0, 0, 0, 0.f), SRGB(0, 0, 0, 0.34f));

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
		DrawGradientRect(X, Y, Size, Size, InkPanel(0.98f * Alpha), InkRecessed(0.98f * Alpha));
		DrawRect(SRGB(2, 3, 5, 0.95f * Alpha), X + 2.f, Y + 2.f, Size - 4.f, 2.f);
		DrawRect(SRGB(70, 80, 98, 0.42f * Alpha), X + 2.f, Y + Size - 3.f, Size - 4.f, 1.2f);
	}

	// 3. Layered rarity backlight aura when occupied
	if (bOccupied)
	{
		DrawRect(WithAlpha(RarityCol, 0.14f * Alpha), X + 3.f, Y + 3.f, Size - 6.f, Size - 6.f);
		DrawGradientRect(
			X + 3.f, Y + Size * 0.35f, Size - 6.f, Size * 0.65f - 3.f,
			WithAlpha(RarityCol, 0.f), WithAlpha(RarityCol, 0.24f * Alpha));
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
		DrawGradientRect(X, Y, Size, Size, InkPanel(0.98f), InkRecessed(0.98f));
	}

	DrawGradientRect(
		X + 2.f, Y + Size * 0.35f, Size - 4.f, Size * 0.65f - 2.f,
		WithAlpha(AccentColor, 0.f),
		WithAlpha(AccentColor, bOnCD ? 0.05f : 0.22f));

	// Leave room for the hotkey at the top and the dash charge badge below.
	const float Pad = Size * 0.12f;
	const FLinearColor Tint = bOnCD ? SRGB(98, 106, 122) : FLinearColor::White;
	if (AbilityCDO && !DrawAbilityEmblem(AbilityCDO, X + Pad, Y + Pad, Size - Pad * 2.f, Tint))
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
	DrawGradientRect(X, Y, W, H, ScaleRGB(BgColor, 1.28f, BgColor.A), ScaleRGB(BgColor, 0.76f, BgColor.A));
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
	DrawGradientRect(X, Y, W, H, ScaleRGB(BgColor, 0.75f, FMath::Max(BgColor.A, 0.94f)), ScaleRGB(BgColor, 1.20f, FMath::Max(BgColor.A, 0.94f)));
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
		DrawGradientRect(X + Inset, Y + Inset, FillW, InnerH, TopFill, BotFill);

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

float ADuckHUD::GetAbilityDockLeftX() const
{
	// Four 72px ability tiles are centred on screen; the 60px [Q] slot sits 24px to their left
	const float AbilitiesW = 4.f * 72.f + 3.f * 14.f;
	return (Canvas->ClipX - AbilitiesW) * 0.5f - 24.f - 60.f;
}

float ADuckHUD::GetCombatHudScale() const
{
	return FMath::Clamp(FMath::Min(Canvas->ClipX / 1200.f, Canvas->ClipY / 864.f), 0.82f, 1.8f);
}

float ADuckHUD::GetVitalsRightX() const
{
	return FMath::Min(376.f * GetCombatHudScale(), GetAbilityDockLeftX() - 10.f);
}

void ADuckHUD::DrawCombatLabel(const FString& Text, FLinearColor Tint, float X, float CenterY,
	float MaxWidth, float PointSize, EDuckTextAlign Align, EDuckTextStyle Style)
{
	// Geometry and type share a scale. Fit the measured glyphs even at the font size floor.
	const float Size = PointSize / CachedUiScale;
	const FVector2D Extent = MeasureStyledText(Text, Style, Size);
	if (Extent.X <= 0.0 || Extent.Y <= 0.0 || MaxWidth <= 0.f) return;
	const float Fit = FMath::Min3(1.f, MaxWidth / float(Extent.X), PointSize * 1.7f / float(Extent.Y));
	DrawStyledText(Text, Tint, X, CenterY - Extent.Y * Fit * 0.5f, Style, Align, Size, Fit);
}

FBox2D ADuckHUD::GetStageCardRect() const
{
	const float S = GetCombatHudScale();
	const FVector2D Min(Canvas->ClipX - 328.f * S, 16.f * S);
	return FBox2D(Min, Min + FVector2D(312.f * S, 140.f * S));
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

	// Full-Screen Elden Ring Menus suppress ALL gameplay HUD cleanly!
	if (PC && PC->ActiveMenuScreen != EDuckMenuScreen::None)
	{
		HoverTargets.Reset();
		if (PC->ActiveMenuScreen == EDuckMenuScreen::MainMenu)
		{
			DrawMainMenu(PC);
		}
		else if (PC->ActiveMenuScreen == EDuckMenuScreen::CharacterSelect)
		{
			DrawCharacterSelectScreen(PC);
		}
		else if (PC->ActiveMenuScreen == EDuckMenuScreen::Options)
		{
			DrawOptionsMenu(PC);
		}
		return;
	}

	if (PC && PC->bShowClassSelectOverlay)
	{
		const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
		const ADuckPlayerCharacter* Char = Cast<ADuckPlayerCharacter>(PC->GetPawn());
		if ((GS && GS->StagePhase == EDuckStagePhase::TeamWipe) || !Char || Char->IsDead() || (PS && PS->IsDowned()))
		{
			PC->bShowClassSelectOverlay = false;
		}
	}

	HoverTargets.Reset();

	if (PC && PC->bShowClassSelectOverlay)
	{
		// CRITICAL: Zero HUD elements bleed through behind [C]!
		DrawOverlays();
		return;
	}

	DrawWorldSpaceHealthBars();
	DrawFloatingDamageNumbers(DeltaTime);

	// Holding [Tab] keeps the normal HUD up (health, ability dock) and adds the compact stats panel
	if (PC && PC->bShowInventoryOverlay)
	{
		DrawRect(SRGB(5, 6, 10, 0.40f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		DrawTopRightStageInfo();
		DrawBottomLeftVitals();
		DrawBottomCenterAbilities();
		DrawBossBarAndBanner();
		DrawOverlays();
		DrawHoverTooltip();
		return;
	}

	DrawCrosshair();
	DrawTopRightStageInfo();
	DrawBottomLeftVitals();
	DrawBottomCenterAbilities();
	DrawBottomRightRelics();
	DrawBossBarAndBanner();
	DrawPylonWaypoints();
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
// STAGE, CLOCK AND THREAT
// ============================================================================

void ADuckHUD::DrawTopRightStageInfo()
{
	ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return;

	const FBox2D Card = GetStageCardRect();
	const float S = GetCombatHudScale();
	const float X = Card.Min.X + 24.f * S;
	const float Y = Card.Min.Y;
	const float W = Card.GetSize().X - 24.f * S;
	const float H = Card.GetSize().Y;
	const float Left = X + 24.f * S;
	const float Right = X + W - 16.f * S;
	const float LineW = Right - Left;

	DrawHorizontalFadeRect(X, Y, W, H, InkDeep(0.55f), InkDeep(0.92f));
	DrawHorizontalFadeRect(X - 24.f * S, Y, 24.f * S, H, InkDeep(0.f), InkDeep(0.55f));
	DrawGradientRect(X + W - 2.f * S, Y, 2.f * S, H, BurnishedGold(), AgedGold(0.15f));
	DrawHorizontalFadeRect(X, Y, W, S, AgedGold(0.f), BurnishedGold());

	const int32 Elapsed = FMath::Max(0, FMath::FloorToInt(GS->RunElapsedSeconds));
	DrawCombatLabel(FString::Printf(TEXT("STAGE  %d"), GS->StageIndex), BurnishedGold(),
		Left, Y + 19.f * S, LineW * 0.56f, 16.f * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	DrawCombatLabel(FString::Printf(TEXT("%02d:%02d"), Elapsed / 60, Elapsed % 60), ParchmentIvory(),
		Right, Y + 19.f * S, LineW * 0.4f, 17.f * S, EDuckTextAlign::Right);
	DrawCombatLabel(GS->ActiveThemeName.ToUpper(), ParchmentIvory(), (Left + Right) * 0.5f,
		Y + 48.f * S, LineW, 17.f * S, EDuckTextAlign::Center);
	DrawInkRule(Left, Y + 66.f * S, LineW, AgedGold(0.85f));

	const float ThreatFrac = FMath::Clamp((GS->ThreatLevel - 1.f) / 6.f, 0.08f, 1.f);
	const FLinearColor ThreatCol = FMath::Lerp(SRGB(236, 166, 66, 1.f), CinnabarRed(), ThreatFrac);
	DrawCombatLabel(GS->GetThreatTierLabel().ToUpper(), FMath::Lerp(ThreatCol, ParchmentIvory(), 0.27f),
		Left, Y + 83.f * S, LineW * 0.65f, 14.f * S);
	DrawCombatLabel(FString::Printf(TEXT("%.1fx"), GS->ThreatLevel), ParchmentIvory(),
		Right, Y + 83.f * S, LineW * 0.3f, 14.f * S, EDuckTextAlign::Right);
	const float ThreatY = Y + 98.f * S;
	DrawRect(InkRecessed(), Left - S, ThreatY - S, LineW + 2.f * S, 8.f * S);
	DrawRect(AgedGold(0.2f), Left, ThreatY, LineW, 6.f * S);
	DrawHorizontalFadeRect(Left, ThreatY, LineW * ThreatFrac, 6.f * S, AgedGold(), ThreatCol);
	DrawCombatLabel(TEXT("[Tab]  Relics     ·     [C]  Class"), ParchmentIvory(0.86f),
		(Left + Right) * 0.5f, Y + 122.f * S, LineW, 13.f * S, EDuckTextAlign::Center);
}

// ============================================================================
// HEALTH AND TEMPORARY BARRIER SHARE A TRACK
// ============================================================================

void ADuckHUD::DrawBottomLeftVitals()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS) return;

	const UDuckAttributeSet* AS = PS->GetDuckAttributeSet();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
	if (!AS) return;

	const float S = GetCombatHudScale();
	const float X = 16.f * S;
	const float W = GetVitalsRightX() - X;
	const float H = 112.f * S;
	const float Y = Canvas->ClipY - H - 14.f * S;
	const float Left = X + 14.f * S;
	const float Right = X + W - 14.f * S;
	const float TrackW = Right - Left;
	if (TrackW <= 0.f) return;

	DrawHorizontalFadeRect(X, Y, W, H, InkDeep(0.92f), InkDeep(0.56f));
	DrawGradientRect(X, Y, 2.f * S, H, BurnishedGold(), AgedGold(0.15f));
	DrawHorizontalFadeRect(X, Y, W, S, BurnishedGold(), AgedGold(0.f));

	const float MaxHP = FMath::Max(1.f, AS->GetMaxHealth());
	const float HP = FMath::Clamp(AS->GetHealth(), 0.f, MaxHP);
	const float Shield = FMath::Max(0.f, AS->GetShield());
	const bool bLow = HP < MaxHP * 0.3f;
	const FLinearColor HealthColor = bLow ? CinnabarRed() : JadeVital();
	const FLinearColor ShieldColor = SRGB(137, 211, 249, 1.f);
	const float HeaderY = Y + 18.f * S;
	DrawCombatLabel(FString::Printf(TEXT("HP  %.0f / %.0f"), HP, MaxHP),
		bLow ? SRGB(255, 152, 128, 1.f) : SRGB(170, 237, 193, 1.f),
		Left, HeaderY, TrackW * 0.54f, 16.f * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	DrawCombatLabel(FString::Printf(TEXT("Barrier  %.0f"), Shield), Shield > 0.f ? ShieldColor : MutedStone(),
		Right, HeaderY, TrackW * 0.43f, 16.f * S, EDuckTextAlign::Right);

	// Temporary wards can exceed MaxShield. Count only the granted amount as bonus capacity.
	const float UnitsToPixels = TrackW / (MaxHP + Shield);
	const float HealthW = HP * UnitsToPixels;
	const float ShieldW = Shield * UnitsToPixels;
	const float BarY = Y + 35.f * S;
	const float BarH = 15.f * S;
	DrawRect(AgedGold(0.84f), Left - 2.f * S, BarY - 2.f * S, TrackW + 4.f * S, BarH + 4.f * S);
	DrawRect(InkRecessed(), Left - S, BarY - S, TrackW + 2.f * S, BarH + 2.f * S);
	DrawRect(IronRim(0.7f), Left, BarY, TrackW, BarH);
	if (HealthW > 0.f)
	{
		DrawGradientRect(Left, BarY, HealthW, BarH, ScaleRGB(HealthColor, 1.6f, 1.f), ScaleRGB(HealthColor, 0.48f, 1.f));
	}
	if (ShieldW > 0.f)
	{
		DrawGradientRect(Left + HealthW, BarY, ShieldW, BarH, ShieldColor, SRGB(29, 94, 178, 1.f));
		if (HealthW > S) DrawRect(ParchmentIvory(), Left + HealthW - S, BarY, S, BarH);
	}
	DrawRect(ParchmentIvory(0.44f), Left, BarY, HealthW + ShieldW, S);
	for (float Edge : {Left, Right})
	{
		DrawRect(BurnishedGold(), Edge - S, BarY - 4.f * S, 2.f * S, BarH + 8.f * S);
	}

	const int32 XP = PS->GetRunXP();
	const int32 RequiredXP = PS->GetXPToNextLevel();
	const float Progress = FMath::Clamp(float(XP) / FMath::Max(1, RequiredXP), 0.f, 1.f);
	const float XPY = Y + 69.f * S;
	DrawCombatLabel(FString::Printf(TEXT("Lv. %d"), PS->GetRunLevel()), BurnishedGold(),
		Left, XPY, TrackW * 0.19f, 14.f * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	DrawCombatLabel(FString::Printf(TEXT("%d / %d XP"), XP, RequiredXP), ParchmentIvory(),
		Right, XPY, TrackW * 0.38f, 13.f * S, EDuckTextAlign::Right);
	const float XPLeft = Left + TrackW * 0.22f;
	const float XPWidth = TrackW * 0.37f;
	DrawRect(AgedGold(0.55f), XPLeft - S, XPY - 4.f * S, XPWidth + 2.f * S, 8.f * S);
	DrawRect(InkRecessed(), XPLeft, XPY - 3.f * S, XPWidth, 6.f * S);
	if (Progress > 0.f)
	{
		DrawGradientRect(XPLeft, XPY - 3.f * S, XPWidth * Progress, 6.f * S, BurnishedGold(), AgedGold());
	}

	const float InfoY = Y + 94.f * S;
	const float StatW = TrackW * 0.31f;
	DrawCombatLabel(FString::Printf(TEXT("Slain  %d"), PS->GetKills()), ParchmentIvory(),
		Right, InfoY, StatW, 14.f * S, EDuckTextAlign::Right);
	if (Inv)
	{
		DrawCombatLabel(FString::Printf(TEXT("Gold  %d"), Inv->Gold), BurnishedGold(),
			Left, InfoY, StatW, 14.f * S);
		DrawCombatLabel(FString::Printf(TEXT("Shards  %d"), Inv->RiftShards), ShieldColor,
			(Left + Right) * 0.5f, InfoY, StatW, 14.f * S, EDuckTextAlign::Center);
	}
}

// ============================================================================
// BOTTOM-CENTER ABILITY DOCK + FLANKING [Q] ACTIVE ITEM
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
	const float ItemSz = 60.f;
	const float DivGap = 24.f;
	const float ItemX = GetAbilityDockLeftX();
	const float ItemY = TileY + (TileSize - ItemSz);

	DrawTaperedInkRibbon(ItemX - 28.f, TileY - 4.f, (StartX + TotalAbW - ItemX) + 56.f, TileSize + 28.f, InkDeep(0.62f), 16);

	// --- Single Active Item Slot [Q] ---
	{
		const UDuckItemData* Item = Inv ? Inv->ActiveItem.Get() : nullptr;
		const float Rem = Item ? Inv->GetActiveItemCooldownRemaining() : 0.f;
		const bool bReady = Item && Rem <= 0.f;

		DrawForgedSlot(ItemX, ItemY, ItemSz, Item ? GetRichRarityColor(Item->Rarity) : WeatheredSlate(0.62f), Item != nullptr, GetIconForItem(Item), TEXT(""));

		if (Item && !bReady)
		{
			const float Frac = FMath::Clamp(Rem / FMath::Max(1.f, Item->ActiveCooldown), 0.f, 1.f);
			DrawRect(SRGB(4, 6, 11, 0.45f), ItemX + 2.f, ItemY + 2.f, ItemSz - 4.f, ItemSz - 4.f);
			DrawRect(SRGB(4, 6, 11, 0.60f), ItemX + 2.f, ItemY + ItemSz - 2.f - (ItemSz - 4.f) * Frac, ItemSz - 4.f, (ItemSz - 4.f) * Frac);

			const FString CdStr = FString::Printf(TEXT("%d"), FMath::CeilToInt(Rem));
			const FVector2D CdM = MeasureStyledText(CdStr, EDuckTextStyle::HudNumeric, 22.f);
			DrawStyledText(CdStr, BurnishedGold(1.f), ItemX + ItemSz * 0.5f, ItemY + (ItemSz - CdM.Y) * 0.5f, EDuckTextStyle::HudNumeric, EDuckTextAlign::Center, 22.f);
		}

		const float KeyW = 28.f;
		const float KeyH = 19.f;
		DrawPillBadge(
			ItemX + (ItemSz - KeyW) * 0.5f, ItemY - KeyH * 0.7f, KeyW, KeyH,
			TEXT("Q"),
			InkDeep(0.96f),
			bReady ? AgedGold(0.92f) : WeatheredSlate(0.65f),
			bReady ? BurnishedGold(1.f) : MutedStone(0.88f),
			13.f);

		DrawFittedText(
			Item ? GetConciseConsumableLabel(Item) : TEXT("Empty"),
			Item ? MutedStone(0.96f) : WeatheredSlate(0.75f),
			ItemX + ItemSz * 0.5f, TileY + TileSize + 5.f,
			ItemSz + 8.f,
			EDuckTextStyle::BadgeCompact,
			EDuckTextAlign::Center,
			13.f);

		if (Item)
		{
			FDuckHudHoverTarget& Target = AddHoverTarget(
				ItemX, ItemY, ItemSz,
				Item->DisplayName.ToString(),
				FString::Printf(TEXT("[Q]  ·  Equipment  ·  %.0fs cooldown"), Item->ActiveCooldown),
				BuildItemSummaryLine(Item),
				GetRichRarityColor(Item->Rarity));
			Target.KeyBadgeW = KeyW;
		}
	}

	// Thin vertical gold divider line separating the active item from abilities
	const float SepX = StartX - DivGap * 0.5f;
	DrawGradientRect(SepX, TileY + 6.f, 1.5f, TileSize - 10.f, AgedGold(0.18f), AgedGold(0.72f));

	// --- Core 4 Ability Tiles ---
	const ADuckPlayerCharacter* PlayerChar = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;

	// Subtle SPRINT indicator pill above the dock when sprinting
	if (PlayerChar && PlayerChar->IsSprinting() && !PlayerChar->IsDead())
	{
		const float SprintW = 78.f;
		const float SprintH = 20.f;
		DrawPillBadge(
			Canvas->ClipX * 0.5f - SprintW * 0.5f,
			TileY - SprintH - 14.f,
			SprintW,
			SprintH,
			TEXT("SPRINT"),
			InkDeep(0.90f),
			CelestialAzure(0.88f),
			CelestialAzure(1.f),
			13.f);
	}

	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const float X = StartX + i * (TileSize + Gap);
		const UDuckGameplayAbility* CDO = Slots[i].Cls ? Slots[i].Cls->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		const FLinearColor Accent = CDO ? CDO->AbilityAccentColor : AgedGold(1.f);

		const bool bIsDashSlot = (Slots[i].CdTag == DuckTags::Cooldown_Utility && PlayerChar != nullptr);
		const int32 DashCharges = bIsDashSlot ? PlayerChar->GetDashCharges() : 0;
		const int32 MaxDashCharges = bIsDashSlot ? PlayerChar->GetMaxDashCharges() : 0;
		const float DashRechRem = bIsDashSlot ? PlayerChar->GetDashRechargeRemaining() : 0.f;
		const float DashRechDur = bIsDashSlot ? PlayerChar->GetDashRechargeDuration() : 2.0f;

		float Rem = 0.f, Total = 0.f;
		// Sub-second cooldowns (primary fire) would only flicker; Dash slot uses its 2-charge pool
		bool bOnCD = false;
		float CdFrac = 0.f;
		if (bIsDashSlot)
		{
			bOnCD = (DashCharges <= 0 && DashRechRem > 0.01f);
			Rem = DashRechRem;
			Total = DashRechDur;
			CdFrac = (bOnCD && Total > 0.f) ? FMath::Clamp(Rem / Total, 0.f, 1.f) : 0.f;
		}
		else
		{
			bOnCD = ASC->GetCooldownRemainingForTag(Slots[i].CdTag, Rem, Total) && Total >= 1.f;
			CdFrac = (bOnCD && Total > 0.f) ? FMath::Clamp(Rem / Total, 0.f, 1.f) : 0.f;
		}

		DrawAbilityIconTile(CDO, X, TileY, TileSize, Accent, CdFrac);

		// Subtle recharge progress bar along bottom edge when partially recharging (e.g. 1/2 Dash charges)
		if (bIsDashSlot && DashCharges > 0 && DashCharges < MaxDashCharges && DashRechDur > 0.f)
		{
			const float FillFrac = FMath::Clamp(1.f - (DashRechRem / DashRechDur), 0.f, 1.f);
			DrawRect(InkRecessed(0.92f), X + 3.f, TileY + TileSize - 6.f, TileSize - 6.f, 3.f);
			DrawRect(Accent, X + 3.f, TileY + TileSize - 6.f, (TileSize - 6.f) * FillFrac, 3.f);
		}

		// Dash charge count badge in bottom-right corner of the [SHIFT] tile
		if (bIsDashSlot)
		{
			const float BadgeSz = 22.f;
			const FString ChargeStr = FString::Printf(TEXT("%d"), DashCharges);
			DrawPillBadge(
				X + TileSize - BadgeSz - 2.f,
				TileY + TileSize - BadgeSz - 2.f,
				BadgeSz,
				BadgeSz,
				ChargeStr,
				InkDeep(0.95f),
				DashCharges > 0 ? Accent : WeatheredSlate(0.75f),
				DashCharges > 0 ? ParchmentIvory(1.f) : MutedStone(0.85f),
				13.f);
		}

		// Keybind pill centered straddling the TOP border outside the icon art
		const FVector2D KeyM = MeasureStyledText(Slots[i].Key, EDuckTextStyle::BadgeCompact, 13.f);
		const float KeyW = FMath::Max(28.f, KeyM.X + 14.f);
		const float KeyH = 19.f;

		if (CDO)
		{
			FString Sub = FString::Printf(TEXT("[%s]"), *Slots[i].Key);
			if (CDO->BaseCooldown >= 1.f) Sub += FString::Printf(TEXT("  ·  %.1fs cooldown"), CDO->GetEffectiveCooldown(ASC));
			FDuckHudHoverTarget& Target = AddHoverTarget(X, TileY, TileSize, CDO->AbilityDisplayName.ToString(), Sub, CDO->GetFormattedDescription().ToString(), Accent);
			Target.KeyBadgeW = KeyW;
		}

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

		// One-word ability label below (13pt)
		if (CDO)
		{
			DrawFittedText(
				GetAbilityDockLabel(CDO),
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
	const float DockRight = Canvas->ClipX - GetAbilityDockLeftX() - 60.f - 24.f; // Mirror without the Q slot and its gap.
	const float FreeW = Canvas->ClipX - DockRight - 24.f - 12.f;
	const int32 Limit = Canvas->ClipX >= 1440.f ? 6 : 5;
	const bool bHasOverflow = TotalEntries > Limit || TotalEntries * (BoxSize + Gap) - Gap > FreeW;
	const float OverflowW = bHasOverflow ? 38.f : 0.f;
	const int32 MaxVisible = FMath::Clamp(FMath::FloorToInt((FreeW + (bHasOverflow ? -OverflowW : Gap)) / (BoxSize + Gap)), 0, Limit);
	const int32 Shown = FMath::Min(TotalEntries, MaxVisible);
	const float StripW = Shown * BoxSize + (Shown - 1) * Gap + (bHasOverflow ? (Gap + OverflowW) : 0.f);
	const float StartX = Canvas->ClipX - StripW - 24.f;
	const float Y = Canvas->ClipY - BoxSize - 22.f;

	DrawHorizontalFadeRect(StartX - 24.f, Y - 8.f, StripW + 34.f, BoxSize + 16.f, InkDeep(0.05f), InkDeep(0.82f));
	DrawRect(AgedGold(0.75f), StartX + StripW + 8.f, Y - 4.f, 2.f, BoxSize + 8.f);

	for (int32 i = 0; i < Shown; ++i)
	{
		const FDuckRelicEntry& Entry = RelicComp->Relics.Entries[i];
		if (!Entry.Relic) continue;

		const float BX = StartX + i * (BoxSize + Gap);
		const FLinearColor RarityCol = GetRichRarityColor(Entry.Relic->Rarity);

		DrawRelicIconOrEmblem(Entry.Relic, BX, Y, BoxSize);

		if (Entry.StackCount > 1)
		{
			const FString StackStr = FString::Printf(TEXT("x%d"), Entry.StackCount);
			const float StackH = MeasureStyledText(StackStr, EDuckTextStyle::BadgeCompact, 13.f).Y;
			DrawStyledText(StackStr, ParchmentIvory(1.f), BX + BoxSize - 5.f, Y + BoxSize - StackH - 2.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
		}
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

	const float S = GetCombatHudScale();
	const float CenterX = Canvas->ClipX * 0.5f;
	const float AvailableW = 2.f * (float(GetStageCardRect().Min.X) - CenterX - 8.f);
	if (AvailableW < 160.f) return;

	if (GS->bBossActive)
	{
		const float W = FMath::Min3(580.f, Canvas->ClipX * 0.44f, AvailableW - 108.f);
		const float X = CenterX - W * 0.5f;
		const float Y = 16.f;
		const FLinearColor BarCol = GS->bBossBarrierActive ? CelestialAzure() : ImperialCrimson();

		const float BackdropH = GS->BossGimmickPrompt.IsEmpty() ? 72.f : 86.f;
		DrawTaperedInkRibbon(X - 54.f, Y - 2.f, W + 108.f, BackdropH, InkDeep(0.74f), 16);
		DrawCombatLabel(GS->BossTitle.ToUpper(), ParchmentIvory(), X, Y + 19.f, W - 76.f,
			21.f, EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		DrawCombatLabel(FString::Printf(TEXT("%.0f%%"), FMath::Clamp(GS->BossHealthPercent, 0.f, 1.f) * 100.f),
			GS->bBossBarrierActive ? CelestialAzure() : AgedGold(), X + W, Y + 19.f,
			68.f, 16.f, EDuckTextAlign::Right);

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
			DrawCombatLabel(GS->BossGimmickPrompt, GS->bBossBarrierActive ? CelestialAzure() : BurnishedGold(),
				CenterX, BarY + BarH + 15.f, W + 60.f, 14.f, EDuckTextAlign::Center);
		}
	}

	const float Remaining = GS->BannerExpireServerTime - GS->GetServerWorldTimeSeconds();
	if (Remaining > 0.f && !GS->BannerTitle.IsEmpty())
	{
		const float Alpha = FMath::Clamp(Remaining / 0.65f, 0.f, 1.f);
		const float W = FMath::Min(740.f * S, AvailableW);
		const float X = CenterX - W * 0.5f;
		const float Y = GS->bBossActive ? 110.f : 22.f * S;
		const float Edge = 38.f * S;
		const float TextW = W - 2.f * Edge;
		const float CaptionSize = 15.f * S;
		const TArray<FString> Lines = WrapStyledText(GS->BannerSubtitle, TextW, EDuckTextStyle::MenuSerif, CaptionSize / CachedUiScale);
		const float H = (53.f + 26.f * Lines.Num()) * S;

		const FLinearColor Wash = InkDeep(0.78f * Alpha);
		DrawHorizontalFadeRect(X, Y, Edge, H, InkDeep(0.f), Wash);
		DrawRect(Wash, X + Edge, Y, TextW, H);
		DrawHorizontalFadeRect(X + W - Edge, Y, Edge, H, Wash, InkDeep(0.f));
		DrawInkRule(X, Y, W, AgedGold(0.92f * Alpha), false);
		DrawInkRule(X, Y + H, W, AgedGold(0.76f * Alpha), false);
		DrawCombatLabel(GS->BannerTitle.ToUpper(), BurnishedGold(Alpha), CenterX, Y + 26.f * S,
			TextW, 24.f * S, EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		for (int32 Row = 0; Row < Lines.Num(); ++Row)
		{
			DrawCombatLabel(Lines[Row], ParchmentIvory(Alpha), CenterX, Y + (59.f + Row * 26.f) * S,
				TextW, CaptionSize, EDuckTextAlign::Center);
		}
	}
}

// ============================================================================
// ACTIVE RESONANCE PYLON ON-SCREEN & OFF-SCREEN WAYPOINT MARKERS
// ============================================================================

void ADuckHUD::DrawPylonWaypoints()
{
	APlayerController* PC = GetOwningPlayerController();
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (!PC || !PlayerPawn || !GetWorld()) return;

	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS || !GS->bBossActive || !GS->bBossBarrierActive) return;

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector CamFwd = CamRot.Vector();
	const FVector CamRight = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y);
	const FVector CamUp = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Z);
	const FVector PlayerLoc = PlayerPawn->GetActorLocation();

	const float MarginX = 96.f;
	const float MarginTop = 98.f;
	const float MarginBot = 160.f;
	const FLinearColor CyanAccent = CelestialAzure(1.f);
	const float Pulse = 0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.5f);

	for (TActorIterator<ADuckBossPylon> It(GetWorld()); It; ++It)
	{
		ADuckBossPylon* Pylon = *It;
		if (!Pylon || !Pylon->IsPylonActive()) continue;

		const FVector PylonPos = Pylon->GetActorLocation() + FVector(0.f, 0.f, 340.f);
		const int32 DistMeters = FMath::Max(1, FMath::RoundToInt(FVector::Dist(PlayerLoc, Pylon->GetActorLocation()) / 100.f));
		const FVector ToPylon = (PylonPos - CamLoc).GetSafeNormal();
		const float ForwardDot = FVector::DotProduct(ToPylon, CamFwd);
		const FVector Proj = Project(PylonPos);

		const bool bOnScreen = (ForwardDot > 0.05f && Proj.Z > 0.f &&
			Proj.X >= MarginX && Proj.X <= (Canvas->ClipX - MarginX) &&
			Proj.Y >= MarginTop && Proj.Y <= (Canvas->ClipY - MarginBot));

		if (bOnScreen)
		{
			// Crisp pulsing cyan diamond reticle above the active crystal
			const float PX = Proj.X;
			const float PY = Proj.Y - 40.f;
			const float R = 7.f + Pulse * 2.5f;
			DrawLine(PX, PY - R, PX + R, PY, CyanAccent, 2.0f);
			DrawLine(PX + R, PY, PX, PY + R, CyanAccent, 2.0f);
			DrawLine(PX, PY + R, PX - R, PY, CyanAccent, 2.0f);
			DrawLine(PX - R, PY, PX, PY - R, CyanAccent, 2.0f);
			DrawRect(ParchmentIvory(0.95f), PX - 2.f, PY - 2.f, 4.f, 4.f);
			continue;
		}

		// Off-screen or behind camera: clamp directional cyan diamond waypoint to screen edge!
		FVector2D Dir2D(FVector::DotProduct(ToPylon, CamRight), -FVector::DotProduct(ToPylon, CamUp));
		if (ForwardDot <= 0.05f)
		{
			if (FMath::Abs(Dir2D.X) < 0.15f)
			{
				Dir2D.X = (Dir2D.X >= 0.f) ? 0.5f : -0.5f;
			}
			Dir2D.Y = FMath::Min(Dir2D.Y, 0.35f);
		}
		if (Dir2D.IsNearlyZero())
		{
			Dir2D = FVector2D(0.f, -1.f);
		}
		Dir2D.Normalize();

		const float CenterX = Canvas->ClipX * 0.5f;
		const float CenterY = Canvas->ClipY * 0.48f;
		const float HalfW = (Canvas->ClipX * 0.5f) - MarginX;
		const float HalfTopH = CenterY - MarginTop;
		const float HalfBotH = (Canvas->ClipY - MarginBot) - CenterY;

		float ScaleT = 1e6f;
		if (FMath::Abs(Dir2D.X) > KINDA_SMALL_NUMBER) ScaleT = FMath::Min(ScaleT, HalfW / FMath::Abs(Dir2D.X));
		if (Dir2D.Y < -KINDA_SMALL_NUMBER) ScaleT = FMath::Min(ScaleT, HalfTopH / (-Dir2D.Y));
		else if (Dir2D.Y > KINDA_SMALL_NUMBER) ScaleT = FMath::Min(ScaleT, HalfBotH / Dir2D.Y);

		const float AX = FMath::Clamp(CenterX + Dir2D.X * ScaleT, MarginX, Canvas->ClipX - MarginX);
		const float AY = FMath::Clamp(CenterY + Dir2D.Y * ScaleT, MarginTop, Canvas->ClipY - MarginBot);

		const FString Label = FString::Printf(TEXT("PYLON · %dm"), DistMeters);
		const FVector2D LabelM = MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, 13.f);
		const float PillW = LabelM.X + 30.f;
		const float PillH = 24.f;
		const float SafeEdgeX = FMath::Max(MarginX, PillW * 0.5f + 24.f);
		const float ClampedAX = FMath::Clamp(AX, SafeEdgeX, Canvas->ClipX - SafeEdgeX);

		const FLinearColor PillBg(0.05f, 0.07f, 0.11f, 0.78f);
		const float PillLeft = ClampedAX - PillW * 0.5f;
		const float PillTop = AY - PillH * 0.5f;
		DrawRect(PillBg, PillLeft, PillTop, PillW, PillH);
		DrawRect(WithAlpha(CyanAccent, 0.85f), PillLeft, PillTop, PillW, 1.5f);
		DrawRect(WithAlpha(CyanAccent, 0.45f), PillLeft, PillTop + PillH - 1.2f, PillW, 1.2f);
		DrawRect(WithAlpha(CyanAccent, 0.55f), PillLeft, PillTop, 1.2f, PillH);
		DrawRect(WithAlpha(CyanAccent, 0.55f), PillLeft + PillW - 1.2f, PillTop, 1.2f, PillH);

		// Directional chevron arrow pointing toward the off-screen crystal
		const FVector2D Tip(ClampedAX + Dir2D.X * (PillW * 0.5f + 10.f), AY + Dir2D.Y * (PillH * 0.5f + 10.f));
		const FVector2D Perp(-Dir2D.Y, Dir2D.X);
		const FVector2D WingA = Tip - Dir2D * 8.f + Perp * 5.f;
		const FVector2D WingB = Tip - Dir2D * 8.f - Perp * 5.f;
		DrawLine(WingA.X, WingA.Y, Tip.X, Tip.Y, CyanAccent, 2.2f);
		DrawLine(WingB.X, WingB.Y, Tip.X, Tip.Y, CyanAccent, 2.2f);

		DrawStyledText(Label, CyanAccent, ClampedAX, AY - LabelM.Y * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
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

	// Use the same compass area when the boss blinks behind the player.
	// Hide the marker as soon as the boss re-enters the camera view.
	AActor* Target = nullptr;
	bool bExit = false;
	if (bInBossFight)
	{
		if (!GS->bBossActive || GS->bBossBarrierActive) return;
		for (TActorIterator<ADuckBossCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->IsDead()) { Target = *It; break; }
		}
	}
	else
	{
		for (TActorIterator<ADuckBossPortal> It(GetWorld()); It; ++It)
		{
			if (!It->bPortalActive) continue;
			Target = *It;
			bExit = It->PortalMode == EDuckPortalMode::AdvanceNextStage;
			break;
		}
	}
	if (!Target) return;
	const FVector TargetPoint = Target->GetActorLocation() + FVector::UpVector * (bInBossFight ? 0.f : 340.f);
	const float DistUU = FVector::Dist(PlayerPawn->GetActorLocation(), Target->GetActorLocation());
	const int32 DistMeters = FMath::Max(1, FMath::RoundToInt(DistUU / 100.f));
	const TCHAR* Marker = bInBossFight ? TEXT("BOSS") : bExit ? TEXT("NEXT RIFT") : TEXT("BOSS RIFT");
	const FString Label = FString::Printf(TEXT("%s · %dm"), Marker, DistMeters);
	const FLinearColor Accent = bExit ? JadeVital(.96f) : BurnishedGold(.96f);

	FVector CamLoc;
	FRotator CamRot;
	PC->GetPlayerViewPoint(CamLoc, CamRot);
	const FVector ToTarget = (TargetPoint - CamLoc).GetSafeNormal();
	const FVector CamFwd = CamRot.Vector();
	const FVector CamRight = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Y);
	const FVector CamUp = FRotationMatrix(CamRot).GetScaledAxis(EAxis::Z);

	const float ForwardDot = FVector::DotProduct(ToTarget, CamFwd);
	const FVector Proj = Project(TargetPoint);
	if (bInBossFight && ForwardDot > 0.f && Proj.Z > 0.f && Proj.X >= 0.f && Proj.X <= Canvas->ClipX)
	{
		return;
	}

	const float MarginX = 112.f;
	const float MarginTop = bInBossFight ? 150.f : 64.f;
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
	FVector2D Dir2D(FVector::DotProduct(ToTarget, CamRight), -FVector::DotProduct(ToTarget, CamUp));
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

	// Keep edge-clamped pill + arrow chevron at least 14px clear of left/right viewport borders
	const float SafeClampX = FMath::Max(MarginX, PillW * 0.5f + 22.f);
	const float AnchorX = FMath::Clamp(CenterX + Dir2D.X * ScaleT, SafeClampX, Canvas->ClipX - SafeClampX);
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
		// At larger HUD scales this prompt shares a row with the vital readout.
		const float MaxRibbonW = Canvas->ClipX - 2.f * GetVitalsRightX() - 12.f;
		const float RibbonW = FMath::Clamp(ContentW + 64.f, 240.f, FMath::Min(Canvas->ClipX * 0.62f, MaxRibbonW));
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

		DrawCombatLabel(CleanLabel, ParchmentIvory(), StartX + KeySz + Gap, RibbonY + RibbonH * 0.5f,
			RibbonW - KeySz - Gap - 44.f, 16.f * CachedUiScale, EDuckTextAlign::Left, EDuckTextStyle::BodyReadable);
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

	const float FullW = FMath::Clamp(Canvas->ClipX * 0.47f, 420.f, 640.f);
	const float TextMaxW = FullW - 148.f;
	const auto Summary = WrapStyledText(Banner.SummaryLine, TextMaxW, EDuckTextStyle::BodyReadable, 14.f);
	const float LineHeight = MeasureStyledText(TEXT("Ag"), EDuckTextStyle::BodyReadable, 14.f).Y + 2.f;
	const float FullH = FMath::Max(92.f, 74.f + LineHeight * Summary.Num());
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

	// 5. Typography: Category (13pt), Item/Relic Name (24pt Serif Bold), Wrapped Summary (14pt)
	const float TextX = BandX + 120.f + TextSlideX;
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

	for (int32 Line = 0; Line < Summary.Num(); ++Line)
	{
		DrawFittedText(
			Summary[Line],
			MutedStone(0.96f * MasterAlpha),
			TextX, BandY + 65.f + LineHeight * Line,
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
	FVector Eye;
	FRotator View;
	PC->GetPlayerViewPoint(Eye, View);
	const FCollisionQueryParams Sight(SCENE_QUERY_STAT(DuckHealthBarSight), true);

	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		ADuckEnemyCharacter* Enemy = *It;
		if (!Enemy || Enemy->IsDead() || Enemy->IsBoss()) continue;

		const FVector WorldPos = Enemy->GetActorLocation() + FVector(0.f, 0.f, 145.f * Enemy->GetActorScale3D().Z);
		const FVector Proj = Project(WorldPos);
		if (Proj.Z <= 0.f || Proj.X < 0.f || Proj.X > Canvas->ClipX || Proj.Y < 0.f || Proj.Y > Canvas->ClipY) continue;
		// A patrol moving behind a ruin should not announce itself through the wall.
		if (GetWorld()->LineTraceTestByObjectType(Eye, Enemy->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Sight)) continue;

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

		// Dark semi-transparent backing pill behind RESONANCE PYLON label + framed HP bar
		const float PillW = 156.f;
		const float PillH = 42.f;
		const float PillX = Proj.X - PillW * 0.5f;
		const float PillY = Proj.Y - 26.f;
		const FLinearColor PillBg(0.05f, 0.07f, 0.11f, 0.78f);
		DrawRect(PillBg, PillX, PillY, PillW, PillH);
		DrawRect(CelestialAzure(0.85f), PillX, PillY, PillW, 1.5f);
		DrawRect(CelestialAzure(0.45f), PillX, PillY + PillH - 1.2f, PillW, 1.2f);
		DrawRect(CelestialAzure(0.55f), PillX, PillY, 1.2f, PillH);
		DrawRect(CelestialAzure(0.55f), PillX + PillW - 1.2f, PillY, 1.2f, PillH);

		DrawStyledText(TEXT("RESONANCE PYLON"), CelestialAzure(1.f), Proj.X, Proj.Y - 22.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
		DrawProgressBar(Proj.X - 62.f, Proj.Y - 1.f, 124.f, 11.f, Pylon->GetHealthPercent(), CelestialAzure(1.f), InkRecessed(0.96f), TEXT(""), 0);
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
	if (const ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController()))
	{
		if (!PC->OptionShowDamageNumbers)
		{
			ActiveDamageNumbers.Reset();
			return;
		}
	}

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

		const FString NumStr = FormatCombatNumber(Num.Data.Amount);
		const FString Txt = Num.Data.bIsHeal
			? (TEXT("+") + NumStr)
			: (Num.Data.bIsCritical ? (NumStr + TEXT("!")) : NumStr);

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
// HOLD [TAB]: COMPACT RELICS + STATS PANEL (NUMBERS ONLY, DETAILS ON HOVER)
// ============================================================================

void ADuckHUD::DrawInventoryDashboard(ADuckPlayerState* PS)
{
	const UDuckAttributeSet* AS = PS ? PS->GetDuckAttributeSet() : nullptr;
	const UDuckRelicComponent* Rel = PS ? PS->GetRelicComponent() : nullptr;
	if (!AS) return;

	// Show the contribution separately. Attack Power itself stays unchanged for damage thresholds.
	FNumberFormattingOptions PowerFormat;
	PowerFormat.SetUseGrouping(false).SetMaximumFractionalDigits(4);
	const float Power = AS->GetAttackPower();
	FString PowerText = FText::AsNumber(Power, &PowerFormat).ToString();
	if (AS->GetDamageBonus() > 0.f)
	{
		PowerText += TEXT(" +") + FText::AsNumber(Power * AS->GetDamageBonus(), &PowerFormat).ToString();
	}

	// Health and barrier are deliberately absent: the vitals HUD stays visible below
	const TArray<TPair<FString, FString>> Rows = {
		{ TEXT("Attack Power"),       PowerText },
		{ TEXT("Damage Bonus"),       FText::AsNumber(AS->GetDamageBonus() * 100.f).ToString() + TEXT("%") },
		{ TEXT("Attack Speed"),       FString::Printf(TEXT("%.2fx"), AS->GetAttackSpeed()) },
		{ TEXT("Crit Chance"),        FString::Printf(TEXT("%.0f%%"), AS->GetCritChance() * 100.f) },
		{ TEXT("Crit Damage"),        FString::Printf(TEXT("%.2fx"), AS->GetCritMultiplier()) },
		{ TEXT("Life Steal"),         FString::Printf(TEXT("%.0f%%"), AS->GetLifeSteal() * 100.f) },
		{ TEXT("Health Regen"),       FText::AsNumber(PS->GetHealthRegenPerSecond()).ToString() + TEXT(" HP/s") },
		{ TEXT("Move Speed"),         FString::Printf(TEXT("%.0f"), AS->GetMoveSpeed()) },
		{ TEXT("Cooldown Reduction"), FString::Printf(TEXT("%.0f%%"), AS->GetCooldownReduction() * 100.f) },
		{ TEXT("Bonus Jumps"),        FString::Printf(TEXT("%.0f"), AS->GetBonusJumps()) }
	};

	const float Pad = 18.f;
	const float HeaderH = 34.f;
	const float RowH = 22.f;
	const float StatsW = 264.f;
	const float ColGap = 36.f;
	const float BodyH = Rows.Num() * RowH;

	// Relic icons shrink only when a long run would overflow the grid
	const float Gap = 8.f;
	const float GridW = 272.f;
	const int32 NumRelics = Rel ? Rel->Relics.Entries.Num() : 0;
	float IconSz = 48.f;
	int32 Cols = 5;
	while (IconSz > 22.f && FMath::DivideAndRoundUp(NumRelics, Cols) * (IconSz + Gap) - Gap > BodyH)
	{
		IconSz -= 2.f;
		Cols = FMath::FloorToInt((GridW + Gap) / (IconSz + Gap));
	}

	const float PanelW = Pad * 2.f + GridW + ColGap + StatsW;
	const float PanelH = Pad * 2.f + HeaderH + BodyH;
	float X = (Canvas->ClipX - PanelW) * 0.5f;
	const float Y = FMath::Max(12.f, (GetAbilityDockTopY() - PanelH) * 0.5f);
	const FBox2D Card = GetStageCardRect();
	if (Y < Card.Max.Y + 8.f)
	{
		// Small screens: slide left, clear of the stage card
		X = FMath::Max(8.f, FMath::Min(X, static_cast<float>(Card.Min.X) - 8.f - PanelW));
	}
	const float BodyY = Y + Pad + HeaderH;
	const float StatsX = X + Pad + GridW + ColGap;

	DrawRect(InkDeep(0.90f), X, Y, PanelW, PanelH);
	DrawRect(AgedGold(0.70f), X, Y, PanelW, 1.5f);
	DrawRect(AgedGold(0.28f), X, Y + PanelH - 1.f, PanelW, 1.f);
	DrawRect(AgedGold(0.22f), StatsX - ColGap * 0.5f, Y + Pad, 1.f, PanelH - Pad * 2.f);

	// --- Relics: logos only, description on hover ---
	DrawStyledText(TEXT("RELICS"), AgedGold(1.f), X + Pad, Y + Pad - 4.f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 17.f);
	if (NumRelics == 0)
	{
		DrawStyledText(TEXT("None yet"), WeatheredSlate(1.f), X + Pad, BodyY, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 14.f);
	}
	for (int32 i = 0; i < NumRelics; ++i)
	{
		const FDuckRelicEntry& Entry = Rel->Relics.Entries[i];
		if (!Entry.Relic) continue;

		const float IX = X + Pad + (i % Cols) * (IconSz + Gap);
		const float IY = BodyY + (i / Cols) * (IconSz + Gap);
		DrawRelicIconOrEmblem(Entry.Relic, IX, IY, IconSz);

		FString Sub = FString::Printf(TEXT("%s relic"), *DuckColors::GetRarityName(Entry.Relic->Rarity));
		if (Entry.StackCount > 1)
		{
			const FString StackStr = FString::Printf(TEXT("x%d"), Entry.StackCount);
			const float StackH = MeasureStyledText(StackStr, EDuckTextStyle::BadgeCompact, 13.f).Y;
			DrawStyledText(StackStr, ParchmentIvory(1.f), IX + IconSz - 5.f, IY + IconSz - StackH - 2.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
			Sub += FString::Printf(TEXT("  ·  x%d stacks"), Entry.StackCount);
		}
		FDuckHudHoverTarget& Target = AddHoverTarget(IX, IY, IconSz, Entry.Relic->DisplayName.ToString(), Sub, BuildRelicSummaryLine(Entry.Relic), GetRichRarityColor(Entry.Relic->Rarity));
		Target.Panel = FBox2D(FVector2D(X, Y), FVector2D(X + PanelW, Y + PanelH));
		Target.StatsX = StatsX;
	}

	// --- Stats: plain numbers ---
	DrawStyledText(TEXT("STATS"), AgedGold(1.f), StatsX, Y + Pad - 4.f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 17.f);
	DrawStyledText(FString::Printf(TEXT("Lv. %d"), PS->GetRunLevel()), BurnishedGold(), StatsX + StatsW, Y + Pad - 4.f,
		EDuckTextStyle::SectionHeader, EDuckTextAlign::Right, 17.f);
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const float RY = BodyY + (i + 0.5f) * RowH;
		const float KeyW = FMath::Min(StatsW * 0.7f, float(MeasureStyledText(Rows[i].Key, EDuckTextStyle::BadgeCompact, 13.f / CachedUiScale).X));
		DrawCombatLabel(Rows[i].Key, MutedStone(1.f), StatsX, RY, KeyW, 13.f, EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
		DrawCombatLabel(Rows[i].Value, ParchmentIvory(1.f), StatsX + StatsW, RY, StatsW - KeyW - 10.f, 13.f, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
	}
}

FDuckHudHoverTarget& ADuckHUD::AddHoverTarget(float X, float Y, float Size, const FString& Title, const FString& Subtitle, const FString& Description, FLinearColor Color)
{
	FDuckHudHoverTarget& Target = HoverTargets.AddDefaulted_GetRef();
	Target.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + Size, Y + Size));
	Target.Title = Title;
	Target.Subtitle = Subtitle;
	Target.Description = Description;
	Target.Color = Color;
	return Target;
}

void ADuckHUD::DrawHoverTooltip()
{
	const APlayerController* PC = GetOwningPlayerController();
	float MX = 0.f, MY = 0.f;
	if (!PC || !PC->GetMousePosition(MX, MY)) return;

	const FVector2D Mouse(MX, MY);
	const FDuckHudHoverTarget* Target = HoverTargets.FindByPredicate([&Mouse](const FDuckHudHoverTarget& T) { return T.Rect.IsInside(Mouse); });
	if (!Target) return;

	const float Pad = 12.f;
	const float MaxTextW = 340.f;
	const float LineH = 20.f;

	const auto Lines = WrapStyledText(Target->Description, MaxTextW, EDuckTextStyle::BodyReadable, 14.f);
	const float W = MaxTextW + Pad * 2.f;
	const float H = Pad * 2.f + 48.f + Lines.Num() * LineH;

	const FVector2D Min = Target->Rect.Min;
	const FVector2D Max = Target->Rect.Max;
	const float DockTop = GetAbilityDockTopY();
	const float MaxX = FMath::Max(8.f, Canvas->ClipX - W - 8.f);
	const float LowX = FMath::Min(GetAbilityDockLeftX(), MaxX); // Low tooltips stay off the vitals
	float X, Y;
	if (Target->KeyBadgeW > 0.f)
	{
		// One height for every dock slot, clear of the key badges that straddle the top border
		X = FMath::Clamp(static_cast<float>((Min.X + Max.X) * 0.5) - W * 0.5f, LowX, MaxX);
		Y = FMath::Max(8.f, DockTop - H - 20.f);
	}
	else if (Target->Panel.Max.Y + 8.f + H <= DockTop - 14.f)
	{
		// Relic, with room under the panel
		X = FMath::Clamp(static_cast<float>(Target->Panel.Min.X), LowX, MaxX);
		Y = static_cast<float>(Target->Panel.Max.Y) + 8.f;
	}
	else
	{
		// Relic, no room: over the stats column, and under the stage card if it would reach that far right
		X = FMath::Min(Target->StatsX, MaxX);
		const FBox2D Card = GetStageCardRect();
		const float TopY = (X + W > Card.Min.X) ? static_cast<float>(FMath::Max(Target->Panel.Min.Y, Card.Max.Y + 8.f)) : static_cast<float>(Target->Panel.Min.Y);
		Y = FMath::Max(8.f, FMath::Min(TopY, Canvas->ClipY - H - 8.f));
	}

	// Highlight the hovered icon, leaving the key badge uncovered
	const float S = static_cast<float>(Max.X - Min.X);
	if (Target->KeyBadgeW > 0.f)
	{
		const float EdgeW = (S - Target->KeyBadgeW) * 0.5f;
		DrawRect(BurnishedGold(1.f), Min.X - 2.f, Min.Y - 2.f, EdgeW, 2.f);
		DrawRect(BurnishedGold(1.f), Max.X + 2.f - EdgeW, Min.Y - 2.f, EdgeW, 2.f);
	}
	else
	{
		DrawRect(BurnishedGold(1.f), Min.X - 2.f, Min.Y - 2.f, S + 4.f, 2.f);
	}
	DrawRect(BurnishedGold(1.f), Min.X - 2.f, Max.Y, S + 4.f, 2.f);
	DrawRect(BurnishedGold(1.f), Min.X - 2.f, Min.Y, 2.f, S);
	DrawRect(BurnishedGold(1.f), Max.X, Min.Y, 2.f, S);

	DrawRect(InkDeep(0.97f), X, Y, W, H);
	DrawRect(Target->Color, X, Y, W, 2.f);
	DrawRect(IronRim(0.90f), X, Y + H - 1.f, W, 1.f);
	DrawRect(IronRim(0.90f), X, Y, 1.f, H);
	DrawRect(IronRim(0.90f), X + W - 1.f, Y, 1.f, H);

	DrawFittedText(Target->Title, ParchmentIvory(1.f), X + Pad, Y + Pad - 4.f, MaxTextW, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 17.f);
	DrawFittedText(Target->Subtitle, AgedGold(0.95f), X + Pad, Y + Pad + 22.f, MaxTextW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		DrawStyledText(Lines[i], MutedStone(1.f), X + Pad, Y + Pad + 48.f + i * LineH, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 14.f);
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
	DrawGradientRect(0.f, 0.f, ClipX, ClipY * 0.16f, SRGB(0, 0, 0, 0.52f), SRGB(0, 0, 0, 0.f));
	DrawGradientRect(0.f, ClipY * 0.82f, ClipX, ClipY * 0.18f, SRGB(0, 0, 0, 0.f), SRGB(0, 0, 0, 0.58f));

	const float ModalW = FMath::Min(ClipX - 24.f, FMath::Clamp(ClipX * 0.82f, 920.f, 1140.f));
	const float ModalH = FMath::Min(ClipY - 22.f, FMath::Clamp(ClipY * 0.84f, 590.f, 690.f));
	const float X = (ClipX - ModalW) * 0.5f;
	const float Y = (ClipY - ModalH) * 0.5f;

	DrawOrnatePanel(X, Y, ModalW, ModalH, AgedGold(0.95f), true, true, 1.0f);

	// Header Bar
	const float HeaderH = 62.f;
	DrawGradientRect(X + 5.f, Y + 5.f, ModalW - 10.f, HeaderH, InkPanel(0.96f), InkDeep(0.98f));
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
	const int32 NumCards = FMath::Min(AllClasses.Num(), 5);
	if (NumCards <= 0) return;

	const float Pad = 14.f;
	const float CardGap = 12.f;
	const float CardW = (ModalW - Pad * 2.f - CardGap * (NumCards - 1)) / static_cast<float>(NumCards);
	const float CardY = Y + HeaderH + 16.f;
	const float CardH = (Y + ModalH - 16.f) - CardY;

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
		DrawHorizontalFadeRect(CX + 4.f, CardY + 4.f, CardW - 8.f, 76.f, WithAlpha(C->PrimaryColor, bIsSelected ? 0.18f : 0.08f), WithAlpha(C->PrimaryColor, 0.f));

		// Compact portrait centered near top of card (fits 5 columns cleanly!)
		const float PortSz = FMath::Clamp(CardW * 0.34f, 48.f, 64.f);
		const float PortX = CX + 12.f;
		const float PortY = CardY + 12.f;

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
		const float InfoX = PortX + PortSz + 10.f;
		const float InfoMaxW = FMath::Max(40.f, (CX + CardW - 10.f) - InfoX);
		DrawFittedText(C->DisplayName.ToString().ToUpper(), ParchmentIvory(1.f), InfoX, CardY + 14.f, InfoMaxW, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 18.f);
		DrawFittedText(C->RoleTitle.ToString().ToUpper(), bIsSelected ? BurnishedGold(1.f) : AgedGold(0.86f), InfoX, CardY + 42.f, InfoMaxW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);

		// Compact Stat Readout (2 lines)
		const float StatY = CardY + PortSz + 22.f;
		const FString StatLine1 = FString::Printf(TEXT("HP %.0f · Barrier %.0f"), C->BaseMaxHealth, C->BaseMaxShield);
		const FString StatLine2 = FString::Printf(TEXT("ATK %.0f · CRT %.0f%% · SPD %.0f"), C->BaseAttackPower, C->BaseCritChance * 100.f, C->BaseMoveSpeed);
		DrawFittedText(StatLine1, JadeVital(0.96f), CX + 12.f, StatY, CardW - 24.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
		DrawFittedText(StatLine2, BurnishedGold(0.94f), CX + 12.f, StatY + 20.f, CardW - 24.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);

		// Ability Kit (4 compact rows)
		float AbY = StatY + 48.f;
		DrawInkRule(CX + 12.f, AbY, CardW - 24.f, AgedGold(0.45f), false);
		AbY += 10.f;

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
		const float BtnY = CardY + CardH - BtnH - 12.f;
		const float KitAvailH = FMath::Max(160.f, (BtnY - 10.f) - AbY);
		const float KitRowH = FMath::Clamp(KitAvailH / 4.f, 40.f, 58.f);

		for (int32 k = 0; k < Kit.Num(); ++k)
		{
			const float KY = AbY + k * KitRowH;
			const float RowBoxH = KitRowH - 5.f;
			const UDuckGameplayAbility* CDO = Kit[k].Cls ? Kit[k].Cls->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
			const FLinearColor AbCol = CDO ? CDO->AbilityAccentColor : C->AccentColor;

			DrawGradientRect(CX + 10.f, KY, CardW - 20.f, RowBoxH, InkPanel(0.92f), InkDeep(0.96f));
			DrawRect(AbCol, CX + 10.f, KY, 2.5f, RowBoxH);

			const float IconSz = FMath::Min(34.f, RowBoxH - 4.f);
			const float IconY = KY + (RowBoxH - IconSz) * 0.5f;
			DrawAbilityIconTile(CDO, CX + 16.f, IconY, IconSz, AbCol, 0.f);

			const float TextX = CX + 16.f + IconSz + 8.f;
			const float TextW = FMath::Max(32.f, (CX + CardW - 14.f) - TextX);
			if (CDO)
			{
				DrawFittedText(FString::Printf(TEXT("[%s] %s"), Kit[k].Key, *CDO->AbilityDisplayName.ToString()), ParchmentIvory(1.f), TextX, KY + 3.f, TextW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
				DrawFittedText(GetAbilityShortTag(CDO), MutedStone(0.95f), TextX, KY + 20.f, TextW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
			}
		}

		// Bottom Action Button
		if (bIsSelected)
		{
			DrawPillBadge(
				CX + 12.f, BtnY, CardW - 24.f, BtnH,
				TEXT("ACTIVE"),
				JadeVital(0.96f),
				BurnishedGold(0.98f),
				InkDeep(1.f),
				14.f);
		}
		else
		{
			DrawPillBadge(
				CX + 12.f, BtnY, CardW - 24.f, BtnH,
				FString::Printf(TEXT("[%d] SELECT"), i + 1),
				InkPanel(0.92f),
				AgedGold(0.55f),
				ParchmentIvory(0.92f),
				13.f);
		}
	}
}

// ============================================================================
// WORD WRAP HELPER FOR MENU PANELS
// ============================================================================

TArray<FString> ADuckHUD::WrapStyledText(const FString& Text, float MaxWidth, EDuckTextStyle Style, float PointSize)
{
	TArray<FString> Words, Lines;
	Text.ParseIntoArrayWS(Words);
	for (const FString& Word : Words)
	{
		const FString Candidate = (Lines.Num() > 0) ? (Lines.Last() + TEXT(" ") + Word) : Word;
		if (Lines.Num() > 0 && MeasureStyledText(Candidate, Style, PointSize).X <= MaxWidth)
		{
			Lines.Last() = Candidate;
		}
		else
		{
			Lines.Add(Word);
		}
	}
	return Lines;
}

// ============================================================================
// ELDEN RING MAIN MENU (LIVE SUNLIT WORLD + LEFT OBSIDIAN VIGNETTE)
// ============================================================================

void ADuckHUD::DrawMainMenu(ADuckPlayerController* PC)
{
	if (!PC || !Canvas) return;

	const float ClipX = Canvas->ClipX;
	const float ClipY = Canvas->ClipY;
	const float TimeSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	// Keep the text column legible even when the generated vista puts sunlit grass behind it.
	const float Shoulder = FMath::RoundToFloat(ClipX * 0.21f);
	const FLinearColor Shade = SRGB(6, 7, 11, 0.73f);
	DrawHorizontalFadeRect(0.f, 0.f, Shoulder, ClipY, WithAlpha(Shade, 0.89f), Shade);
	DrawHorizontalFadeRect(Shoulder, 0.f, ClipX * 0.48f - Shoulder, ClipY, Shade, WithAlpha(Shade, 0.f));
	// Subtle top & bottom cinematic letterbox feather
	DrawGradientRect(0.f, 0.f, ClipX, ClipY * 0.14f, SRGB(4, 5, 8, 0.42f), SRGB(4, 5, 8, 0.0f));
	DrawGradientRect(0.f, ClipY * 0.84f, ClipX, ClipY * 0.16f, SRGB(4, 5, 8, 0.0f), SRGB(4, 5, 8, 0.52f));

	// Base sizes are in 900p units. Keep the title and the hit targets together
	// on short PIE viewports, and compensate for MakeFontInfo's HUD scale.
	if (ClipX <= 0.f || ClipY <= 0.f) return;
	const float Scale = FMath::Min3(ClipX / 1240.f, ClipY / 700.f, FMath::Max(0.75f, ClipY / 900.f));
	const float FontScale = Scale / CachedUiScale;
	const float HalfWidth = 194.f * Scale;
	const float CenterX = FMath::Max(ClipX * 0.18f, HalfWidth + 42.f * Scale);
	const float Stroke = FMath::Max(1.f, Scale);
	const float Glint = 0.5f + 0.5f * FMath::Sin(TimeSec * 1.6f);

	// Taper the gilding to transparency at each end, leaving the landscape visible.
	auto DrawWash = [&](float Y, float H, FLinearColor Tint)
	{
		const FLinearColor Edge = WithAlpha(Tint, 0.f);
		DrawHorizontalFadeRect(CenterX - HalfWidth, Y, HalfWidth, H, Edge, Tint);
		DrawHorizontalFadeRect(CenterX, Y, HalfWidth, H, Tint, Edge);
	};

	auto DrawLozenge = [&](float X, float Y, float RX, float RY)
	{
		const FLinearColor Gold = BurnishedGold(0.82f + Glint * 0.18f);
		DrawLine(X - RX, Y, X, Y - RY, Gold, Stroke);
		DrawLine(X, Y - RY, X + RX, Y, Gold, Stroke);
		DrawLine(X + RX, Y, X, Y + RY, Gold, Stroke);
		DrawLine(X, Y + RY, X - RX, Y, Gold, Stroke);
		DrawLine(X, Y - RY * 0.46f, X, Y + RY * 0.46f, ParchmentIvory(), Stroke * 1.6f);
	};

	const float RuleY = ClipY * 0.31f;
	const float TitleSize = 66.f * FontScale;
	const FString Title = TEXT("D U C K");
	const float TitleH = MeasureStyledText(Title, EDuckTextStyle::BannerDisplay, TitleSize).Y;
	DrawStyledText(Title, BurnishedGold(), CenterX, RuleY - TitleH - 7.f * Scale,
		EDuckTextStyle::BannerDisplay, EDuckTextAlign::Center, TitleSize);

	const float Wing = HalfWidth - 12.f * Scale;
	DrawHorizontalFadeRect(CenterX - HalfWidth, RuleY, Wing, Stroke, AgedGold(0.f), BurnishedGold());
	DrawHorizontalFadeRect(CenterX + HalfWidth - Wing, RuleY, Wing, Stroke, BurnishedGold(), AgedGold(0.f));
	DrawLozenge(CenterX, RuleY, 8.f * Scale, 11.f * Scale);
	DrawStyledText(TEXT("S H A T T E R E D   R E A L M S"), ParchmentIvory(0.96f),
		CenterX, RuleY + 17.f * Scale, EDuckTextStyle::MenuSerif, EDuckTextAlign::Center, 17.f * FontScale);

	static const FString Labels[] = { TEXT("PLAY"), TEXT("OPTIONS"), TEXT("QUIT") };
	constexpr int32 LabelCount = UE_ARRAY_COUNT(Labels);
	const float FirstY = ClipY * 0.48f;
	const float RowH = 56.f * Scale;
	const float Pitch = 68.f * Scale;
	const float LabelSize = 24.f * FontScale;

	// Resolve focus once before painting so only one row lights up on a transition.
	float MX, MY;
	if (PC->GetMousePosition(MX, MY))
	{
		const FVector2D Mouse(MX, MY);
		const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
		const bool bMoved = Mouse != LastMainMenuMouse;
		LastMainMenuMouse = Mouse;
		const int32 Index = FMath::FloorToInt((MY - FirstY) / Pitch);
		if ((bMoved || bClick) && FMath::Abs(MX - CenterX) <= HalfWidth &&
			Index >= 0 && Index < LabelCount && MY <= FirstY + Index * Pitch + RowH)
		{
			PC->HoveredMainMenuIndex = Index;
			if (bClick)
			{
				switch (Index)
				{
				case 0: PC->OpenCharacterSelect(); break;
				case 1: PC->OpenOptionsFromMenu(EDuckMenuScreen::MainMenu); break;
				case 2: PC->QuitToDesktop(); break;
				}
				return;
			}
		}
	}

	for (int32 Index = 0; Index < LabelCount; ++Index)
	{
		const float Y = FirstY + Index * Pitch;
		const float MidY = Y + RowH * 0.5f;
		const FVector2D Size = MeasureStyledText(Labels[Index], EDuckTextStyle::MenuSerif, LabelSize);
		const bool bSelected = PC->HoveredMainMenuIndex == Index;
		if (bSelected)
		{
			DrawWash(Y, RowH, AgedGold(0.12f + Glint * 0.04f));
			DrawWash(Y, Stroke, BurnishedGold(0.85f));
			DrawWash(Y + RowH - Stroke, Stroke, AgedGold(0.72f));
			const float Offset = Size.X * 0.5f + 25.f * Scale;
			DrawLozenge(CenterX - Offset, MidY, 5.f * Scale, 7.f * Scale);
			DrawLozenge(CenterX + Offset, MidY, 5.f * Scale, 7.f * Scale);
		}

		DrawStyledText(Labels[Index], bSelected ? BurnishedGold() : ParchmentIvory(0.9f),
			CenterX, MidY - Size.Y * 0.5f, EDuckTextStyle::MenuSerif, EDuckTextAlign::Center, LabelSize);
	}

	DrawStyledText(TEXT("Click or Enter to select"), ParchmentIvory(0.78f), CenterX, ClipY - 54.f * Scale,
		EDuckTextStyle::MenuSerif, EDuckTextAlign::Center, 14.f * FontScale);
}

// ============================================================================
// SINGLE-PLAYER CHARACTER SELECTION (LIVE 3D HERO SHOWCASE + 5 PORTRAIT CARDS + DOSSIER)
// ============================================================================

void ADuckHUD::DrawCharacterSelectScreen(ADuckPlayerController* PC)
{
	if (!PC || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;
	UDuckContentRegistry* Registry = UDuckContentRegistry::Get(GetWorld());
	if (!Registry) return;

	const auto& Classes = Registry->GetAllClasses();
	const int32 Count = FMath::Min(Classes.Num(), 5);
	if (!Count) return;
	const int32 Selected = FMath::Clamp(PC->SelectedMenuClassIndex, 0, Count - 1);
	const UDuckCharacterClassData* Hero = Classes[Selected];
	if (!Hero) return;

	// Lay out in 720p units so the portrait strip, lettering and hit areas scale together.
	// Keep the space between the title and portraits open for the live entrance.
	const float S = Canvas->ClipY / 720.f;
	const float W = Canvas->ClipX / S;
	const float CenterX = W * 0.31f;
	const float PanelX = W * 0.60f;
	const float PanelW = W - PanelX - 18.f;
	const float Mid = PanelX + PanelW * 0.5f;
	const float Left = PanelX + 27.f;
	const float Right = PanelX + PanelW - 27.f;
	const float InnerW = Right - Left;
	const float Hairline = FMath::Max(1.f, S);
	const FLinearColor Gold = BurnishedGold();
	const FLinearColor Ivory = ParchmentIvory();
	const FLinearColor Parchment = SRGB(210, 195, 168);
	const FLinearColor Edge = SRGB(142, 114, 73);
	float MX = 0.f, MY = 0.f;
	const bool bHasMouse = PC->GetMousePosition(MX, MY);
	MX /= S;
	MY /= S;
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	auto Hover = [&](float X, float Y, float Width, float Height)
	{
		return bHasMouse && MX >= X && MX < X + Width && MY >= Y && MY < Y + Height;
	};
	auto Lettering = [&](const FString& Text, float X, float CY, float MaxW, float Size, FLinearColor Color,
		EDuckTextAlign Align = EDuckTextAlign::Center, EDuckTextStyle Style = EDuckTextStyle::MenuSerif)
	{
		const float Pt = Size * S / CachedUiScale;
		const FVector2D Extent = MeasureStyledText(Text, Style, Pt);
		if (Extent.X <= 0.0 || Extent.Y <= 0.0 || MaxW <= 0.f) return;
		const float Fit = FMath::Min3(1.f, MaxW * S / float(Extent.X), Size * 1.85f * S / float(Extent.Y));
		DrawStyledText(Text, Color, X * S, CY * S - Extent.Y * Fit * 0.5f, Style, Align, Pt, Fit);
	};
	auto Diamond = [&](float X, float Y, float RX, float RY, FLinearColor Tint)
	{
		for (float Side : { -1.f, 1.f })
		{
			DrawLine(X * S, (Y - RY) * S, (X + Side * RX) * S, Y * S, Tint, Hairline);
			DrawLine(X * S, (Y + RY) * S, (X + Side * RX) * S, Y * S, Tint, Hairline);
		}
	};
	auto Frame = [&](float X, float Y, float Width, float Height, FLinearColor Tint)
	{
		DrawRect(Tint, X * S, Y * S, Width * S, Hairline);
		DrawRect(Tint, X * S, (Y + Height) * S - Hairline, Width * S, Hairline);
		DrawRect(Tint, X * S, Y * S, Hairline, Height * S);
		DrawRect(Tint, (X + Width) * S - Hairline, Y * S, Hairline, Height * S);
	};
	auto Divider = [&](float X, float Y, float Width)
	{
		DrawHorizontalFadeRect(X * S, Y * S, Width * S * 0.5f, Hairline, AgedGold(0.f), AgedGold(0.8f));
		DrawHorizontalFadeRect((X + Width * 0.5f) * S, Y * S, Width * S * 0.5f, Hairline, AgedGold(0.8f), AgedGold(0.f));
		Diamond(X + Width * 0.5f, Y, 12.f, 4.f, AgedGold());
		Diamond(X + Width * 0.5f, Y, 4.f, 6.f, Gold);
	};

	DrawGradientRect(0.f, 0.f, Canvas->ClipX, 120.f * S, InkDeep(0.91f), InkDeep(0.f));
	DrawGradientRect(0.f, 502.f * S, Canvas->ClipX, 218.f * S, InkDeep(0.f), InkDeep(0.96f));
	DrawHorizontalFadeRect(0.f, 0.f, W * 0.16f * S, Canvas->ClipY, InkDeep(0.48f), InkDeep(0.f));
	Lettering(TEXT("CHOOSE YOUR CHAMPION"), CenterX, 35.f, PanelX - 75.f, 23.f, Gold);
	Divider(CenterX - PanelX * 0.31f, 65.f, PanelX * 0.62f);

	// A gilt inset and class-tinted wash connect the dossier to the selected portrait.
	DrawHorizontalFadeRect((PanelX - 75.f) * S, 0.f, 75.f * S, Canvas->ClipY, InkDeep(0.f), InkDeep(0.55f));
	DrawGradientRect(PanelX * S, 14.f * S, PanelW * S, 692.f * S, SRGB(31, 29, 25, 0.98f), InkDeep(0.99f));
	if (UTexture2D* Grain = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_ObsidianPanelBg.T_UI_ObsidianPanelBg")))
	{
		DrawTexture(Grain, PanelX * S, 14.f * S, PanelW * S, 692.f * S, 0.f, 0.f, 1.f, 1.f, SRGB(245, 224, 191, 0.40f));
	}
	DrawGradientRect(PanelX * S, 14.f * S, PanelW * S, 148.f * S, WithAlpha(Hero->PrimaryColor, 0.13f), WithAlpha(Hero->PrimaryColor, 0.f));
	Frame(PanelX + 8.f, 22.f, PanelW - 16.f, 676.f, AgedGold(0.48f));
	for (float Side : { -1.f, 1.f })
	{
		const float X = Mid + Side * (PanelW * 0.5f - 8.f);
		for (float Y : { 22.f, 698.f })
		{
			Diamond(X, Y, 6.f, 6.f, Gold);
			Diamond(X - 10.f * Side, Y, 4.f, 3.f, Edge);
		}
	}

	Lettering(Hero->DisplayName.ToString().ToUpper(), Mid, 51.f, InnerW, 26.f, Gold,
		EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	FString RoleText = Hero->RoleTitle.ToString();
	if (Hero->BaseBonusJumps >= 1.f)
	{
		RoleText += FString::Printf(TEXT("  ·  +%.0f Air Jump"), Hero->BaseBonusJumps);
	}
	Lettering(RoleText, Mid, 82.f, InnerW, 16.f, Ivory);

	// Reserve the same three lines for lore and for a hovered ability's full effect.
	const TSubclassOf<UDuckGameplayAbility> Kit[] = {
		Hero->PrimaryAbility, Hero->SecondaryAbility, Hero->UtilityAbility, Hero->SpecialAbility
	};
	FString Detail = Hero->Description.ToString();
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Kit)); ++I)
	{
		const UDuckGameplayAbility* Ability = Kit[I] ? Kit[I]->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		if (!Ability) continue;
		const float CY = 322.f + 87.f * I;
		const float IconSize = 74.f;
		const float IconY = CY - IconSize * 0.5f;
		const bool bHover = Hover(Left - 6.f, CY - 43.f, InnerW + 12.f, 86.f);
		if (bHover)
		{
			Detail = Ability->GetFormattedDescription().ToString();
			DrawHorizontalFadeRect((Left - 6.f) * S, (CY - 42.f) * S, (InnerW + 12.f) * S, 84.f * S, AgedGold(0.19f), AgedGold(0.02f));
		}
		DrawRect(InkRecessed(), Left * S, IconY * S, IconSize * S, IconSize * S);
		DrawAbilityEmblem(Ability, Left * S, IconY * S, IconSize * S);
		Frame(Left - 1.f, IconY - 1.f, IconSize + 2.f, IconSize + 2.f, bHover ? Gold : Edge);
		const float TextX = Left + IconSize + 15.f;
		const float TextW = Right - TextX - 66.f;
		Lettering(Ability->AbilityDisplayName.ToString(), TextX, CY - 14.f, TextW, 18.f, bHover ? Gold : Ivory,
			EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		Lettering(GetAbilityShortTag(Ability), TextX, CY + 14.f, TextW, 14.f, Parchment, EDuckTextAlign::Left);
		Lettering(Ability->ShortKeyLabel, Right, CY - 14.f, 60.f, 14.f, Gold, EDuckTextAlign::Right);
		if (Ability->BaseCooldown >= 1.f)
		{
			Lettering(FString::Printf(TEXT("%.1fs"), Ability->BaseCooldown), Right, CY + 14.f, 60.f, 14.f, Parchment, EDuckTextAlign::Right);
		}
		if (I > 0)
		{
			DrawRect(AgedGold(0.18f), TextX * S, (CY - 43.5f) * S, (Right - TextX) * S, Hairline);
		}
	}

	const float DetailPt = FMath::Max(13.f, FMath::RoundToFloat(13.5f * S));
	const float DetailWidth = InnerW * DetailPt / 13.5f;
	const float PointSize = DetailPt / CachedUiScale;
	TArray<FString> Lines = WrapStyledText(Detail, DetailWidth, EDuckTextStyle::MenuSerif, PointSize);
	// Balance centered copy when a wide viewport leaves a word alone above the rule.
	if (Lines.Num() > 1 && MeasureStyledText(Lines.Last(), EDuckTextStyle::MenuSerif, PointSize).X < DetailWidth * 0.4f)
	{
		auto Balanced = WrapStyledText(Detail, DetailWidth * 0.84f, EDuckTextStyle::MenuSerif, PointSize);
		if (Balanced.Num() == Lines.Num()) Lines = MoveTemp(Balanced);
	}
	const float LineH = FMath::Min(20.f, 62.f / FMath::Max(1, Lines.Num()));
	for (int32 I = 0; I < Lines.Num(); ++I)
	{
		Lettering(Lines[I], Mid, 132.f + (I - 0.5f * (Lines.Num() - 1)) * LineH, InnerW,
			FMath::Min(13.5f, LineH * 0.65f), Parchment);
	}

	Divider(Left, 173.f, InnerW);
	const float ColW = InnerW / 3.f;
	auto Stat = [&](int32 Col, float Y, const TCHAR* Key, const FString& Value)
	{
		const float X = Left + Col * ColW;
		Lettering(Key, X + 11.f, Y, ColW * 0.52f, 14.f, Ivory, EDuckTextAlign::Left);
		Lettering(Value, X + ColW - 11.f, Y, ColW * 0.30f, 15.f, Gold, EDuckTextAlign::Right);
	};
	Stat(0, 196.f, TEXT("Health"), FString::Printf(TEXT("%.0f"), Hero->BaseMaxHealth));
	Stat(1, 196.f, TEXT("Barrier"), FString::Printf(TEXT("%.0f"), Hero->BaseMaxShield));
	Stat(2, 196.f, TEXT("Atk Speed"), FString::Printf(TEXT("%.2fx"), Hero->BaseAttackSpeed));
	Stat(0, 222.f, TEXT("Attack"), FString::Printf(TEXT("%.0f"), Hero->BaseAttackPower));
	Stat(1, 222.f, TEXT("Crit"), FString::Printf(TEXT("%.0f%%"), Hero->BaseCritChance * 100.f));
	Stat(2, 222.f, TEXT("Speed"), FString::Printf(TEXT("%.0f"), Hero->BaseMoveSpeed));
	for (int32 I = 1; I < 3; ++I)
	{
		DrawRect(AgedGold(0.25f), (Left + I * ColW) * S, 185.f * S, Hairline, 48.f * S);
	}

	Lettering(TEXT("A B I L I T I E S"), Mid, 258.f, InnerW * 0.55f, 14.f, Gold);
	DrawHorizontalFadeRect(Left * S, 258.f * S, (InnerW * 0.5f - 82.f) * S, Hairline, AgedGold(0.f), AgedGold(0.8f));
	DrawHorizontalFadeRect((Mid + 82.f) * S, 258.f * S, (InnerW * 0.5f - 82.f) * S, Hairline, AgedGold(0.8f), AgedGold(0.f));

	Divider(Left, 632.f, InnerW);
	auto Action = [&](float X, float Width, const TCHAR* Label, bool bPrimary)
	{
		const bool bHover = Hover(X, 640.f, Width, 50.f);
		const float CX = X + Width * 0.5f;
		if (bHover || bPrimary)
		{
			DrawGradientRect(X * S, 642.f * S, Width * S, 46.f * S, AgedGold(0.02f), AgedGold(bHover ? 0.23f : 0.10f));
		}
		for (float Side : { -1.f, 1.f })
		{
			Diamond(CX + Side * Width * 0.41f, 665.f, 5.f, 4.f, bHover || bPrimary ? Gold : Edge);
		}
		Lettering(Label, CX, 665.f, Width * 0.70f, bPrimary ? 20.f : 17.f, bHover || bPrimary ? Gold : Ivory);
		return bClick && bHover;
	};
	if (Action(Left, InnerW * 0.36f, TEXT("BACK"), false))
	{
		PC->OpenMainMenu();
		return;
	}
	if (Action(Left + InnerW * 0.40f, InnerW * 0.60f, TEXT("E M B A R K"), true))
	{
		PC->EmbarkSelectedClass();
		return;
	}

	// Square portraits preserve the painted aspect ratio. Keep a small gutter for the lifted selection.
	const float Pitch = FMath::Min(141.f, (PanelX - 55.f) / Count);
	const float SideLen = FMath::Min(111.f, Pitch - 10.f);
	const float CardY = 561.f;
	for (int32 I = 0; I < Count; ++I)
	{
		const UDuckCharacterClassData* Candidate = Classes[I];
		if (!Candidate) continue;
		const float CX = CenterX + (I - (Count - 1) * 0.5f) * Pitch;
		const float X = CX - SideLen * 0.5f;
		const bool bSelected = I == Selected;
		const bool bHover = Hover(CX - Pitch * 0.5f, CardY - 9.f, Pitch, SideLen + 39.f);
		const float Y = CardY - (bSelected ? 9.f : bHover ? 4.f : 0.f);
		const FLinearColor FrameTint = bSelected ? Gold : bHover ? AgedGold() : Edge;
		DrawRect(InkDeep(0.94f), X * S, Y * S, SideLen * S, SideLen * S);
		if (UTexture2D* Portrait = GetPortraitForClass(Candidate))
		{
			const FLinearColor Tint = bSelected || bHover ? FLinearColor::White : SRGB(182, 175, 162);
			DrawTexture(Portrait, X * S, Y * S, SideLen * S, SideLen * S, 0.f, 0.f, 1.f, 1.f, Tint);
		}
		Frame(X, Y, SideLen, SideLen, FrameTint);
		if (bSelected)
		{
			Frame(X - 4.f, Y - 4.f, SideLen + 8.f, SideLen + 8.f, AgedGold(0.85f));
			Diamond(CX, Y - 4.f, 11.f, 5.f, Gold);
		}
		Lettering(FString::FromInt(I + 1), X + 13.f, Y + 14.f, 18.f, 14.f, Gold);
		Lettering(Candidate->DisplayName.ToString().ToUpper(), CX, Y + SideLen + 17.f, Pitch - 18.f, 13.5f,
			bSelected || bHover ? Gold : Ivory);
		if (bClick && bHover)
		{
			PC->PreviewMenuClass(I);
			return;
		}
	}
}

// ============================================================================
// OPTIONS MENU (ACCESSIBLE FROM MAIN MENU AND GAMEPLAY)
// ============================================================================

void ADuckHUD::DrawOptionsMenu(ADuckPlayerController* PC)
{
	if (!PC || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	// Keep the engraving, type and hit areas together in a 760 x 591 design space.
	constexpr float PanelH = 591.f;
	constexpr float MidY = PanelH * 0.5f;
	constexpr float ActionY = 536.f;
	const float S = FMath::Min3(Canvas->ClipX / 860.f, Canvas->ClipY / 751.f, 2.25f);
	const float X = (Canvas->ClipX - 760.f * S) * 0.5f;
	const float Y = (Canvas->ClipY - PanelH * S) * 0.5f;
	const float Hairline = FMath::Max(1.f, S);
	float MX = 0.f, MY = 0.f;
	const bool bHasMouse = PC->GetMousePosition(MX, MY);
	MX = (MX - X) / S;
	MY = (MY - Y) / S;
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);

	auto Line = [&](float X1, float Y1, float X2, float Y2, FLinearColor Color, float Weight = 1.f)
	{
		// Canvas lines render opaque. Mix with the inlay so inactive controls recede.
		const FLinearColor Ink = FMath::Lerp(InkDeep(), WithAlpha(Color, 1.f), Color.A);
		DrawLine(X + X1 * S, Y + Y1 * S, X + X2 * S, Y + Y2 * S, Ink, Weight * Hairline);
	};
	auto Diamond = [&](float CX, float CY, float RX, float RY, FLinearColor Color)
	{
		for (float Side : { -1.f, 1.f })
		{
			Line(CX, CY - RY, CX + Side * RX, CY, Color, 1.5f);
			Line(CX, CY + RY, CX + Side * RX, CY, Color, 1.5f);
		}
	};
	auto Inscription = [&](const FString& Text, float TX, float CY, float Size, float MaxW, FLinearColor Color, EDuckTextAlign Align,
		EDuckTextStyle Style = EDuckTextStyle::MenuSerif)
	{
		const float Pt = Size * S / CachedUiScale;
		const FVector2D Extent = MeasureStyledText(Text, Style, Pt);
		if (Extent.X <= 0 || Extent.Y <= 0) return;
		// Only shrink past the font's 13pt floor in exceptionally small editor viewports.
		const float Fit = FMath::Min3(1.f, MaxW * S / float(Extent.X), 1.9f * Size * S / float(Extent.Y));
		DrawStyledText(Text, Color, X + TX * S, Y + CY * S - Extent.Y * Fit * 0.5f, Style, Align, Pt, Fit);
	};

	DrawRect(InkDeep(0.52f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawRect(InkRecessed(0.42f), X - 4.f * S, Y - 2.f * S, 768.f * S, (PanelH + 10.f) * S);
	DrawGradientRect(X, Y, 760.f * S, PanelH * S, SRGB(31, 29, 25, 0.96f), InkDeep(0.98f));
	if (UTexture2D* Grain = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_ObsidianPanelBg.T_UI_ObsidianPanelBg")))
	{
		DrawTexture(Grain, X, Y, 760.f * S, PanelH * S, 0.f, 0.f, 1.f, 1.f, SRGB(245, 224, 191, 0.4f));
	}

	// Inlaid corner diamonds and a central pair of interlocking lozenges on each divider.
	for (float Side : { -1.f, 1.f })
	{
		const float EdgeX = 380.f - Side * 369.f;
		const float EdgeY = MidY - Side * (MidY - 11.f);
		Line(EdgeX, 35.f, EdgeX, PanelH - 35.f, AgedGold(0.44f));
		Line(35.f, EdgeY, 725.f, EdgeY, AgedGold(0.6f));
		for (float Vertical : { -1.f, 1.f })
		{
			const float CornerY = MidY - Vertical * (MidY - 11.f);
			Line(EdgeX, CornerY + Vertical * 24.f, EdgeX + Side * 24.f, CornerY, AgedGold(0.9f));
			Diamond(EdgeX + Side * 12.f, CornerY + Vertical * 12.f, 6.f, 6.f, BurnishedGold());
		}
	}
	Inscription(TEXT("O P T I O N S"), 380.f, 59.f, 31.f, 560.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
	for (float CY : { 100.f, 493.f })
	{
		DrawInkRule(X + 36.f * S, Y + CY * S, 688.f * S, AgedGold(0.82f), false);
		Diamond(380.f, CY, 17.f, 6.f, AgedGold());
		Diamond(380.f, CY, 5.f, 8.f, BurnishedGold());
	}

	constexpr float LeftArrow = 425.f;
	constexpr float RightArrow = 680.f;
	constexpr float TrackL = LeftArrow + 31.f;
	constexpr float TrackR = RightArrow - 31.f;
	auto DrawRow = [&](const TCHAR* Label, float CY, bool bToggle, bool bCanDecrease, bool bCanIncrease)
	{
		const bool bHover = bHasMouse && FMath::Abs(MY - CY) < 23.f && MX >= (bToggle ? 44.f : LeftArrow - 22.f) && MX <= RightArrow + 22.f;
		if (bHover)
		{
			DrawHorizontalFadeRect(X + 32.f * S, Y + (CY - 22.f) * S, 696.f * S, 44.f * S, AgedGold(0.03f), AgedGold(0.16f));
			Diamond(46.f, CY, 4.f, 7.f, BurnishedGold());
		}
		Inscription(Label, 64.f, CY, 19.f, 237.f, bHover ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left);
		for (float Side : { -1.f, 1.f })
		{
			const float AX = Side < 0.f ? LeftArrow : RightArrow;
			const bool bEnabled = Side < 0.f ? bCanDecrease : bCanIncrease;
			const bool bLit = bEnabled && bHover && (bToggle || FMath::Abs(MX - AX) <= 22.f);
			const FLinearColor Tint = bLit ? ParchmentIvory() : AgedGold(bEnabled ? 0.94f : 0.28f);
			Line(AX - Side * 4.f, CY - 8.f, AX + Side * 4.f, CY, Tint, bLit ? 2.6f : 1.8f);
			Line(AX - Side * 4.f, CY + 8.f, AX + Side * 4.f, CY, Tint, bLit ? 2.6f : 1.8f);
		}
		return bHover;
	};

	// Clicking the rail snaps to the same increments as the individual arrow presses.
	auto Slider = [&](const TCHAR* Label, float CY, float& Value, float Low, float High, float Step, const FString& Readout)
	{
		const bool bHover = DrawRow(Label, CY, false, Value > Low, Value < High);
		Inscription(Readout, 388.f, CY, 18.f, 80.f, BurnishedGold(), EDuckTextAlign::Right);
		const float Pos = (Value - Low) / (High - Low);
		const float Pip = FMath::Lerp(TrackL, TrackR, FMath::Clamp(Pos, 0.f, 1.f));
		if (Pip - 6.f > TrackL) Line(TrackL, CY, Pip - 6.f, CY, BurnishedGold(), 2.f);
		if (Pip + 6.f < TrackR) Line(Pip + 6.f, CY, TrackR, CY, AgedGold(0.38f), 1.5f);
		Diamond(Pip, CY, 7.f, 9.f, bHover ? ParchmentIvory() : BurnishedGold());
		Line(Pip, CY - 3.f, Pip, CY + 3.f, BurnishedGold(), 2.f);
		if (!bClick || !bHover) return false;

		const float Previous = Value;
		if (MX <= LeftArrow + 22.f)
		{
			if (Value <= Low) return false;
			Value -= Step;
		}
		else if (MX >= RightArrow - 22.f)
		{
			if (Value >= High) return false;
			Value += Step;
		}
		else
		{
			const float Fraction = (MX - TrackL) / (TrackR - TrackL);
			Value = Low + Step * FMath::RoundToInt(Fraction * (High - Low) / Step);
		}
		Value = FMath::Clamp(Value, Low, High);
		return !FMath::IsNearlyEqual(Previous, Value);
	};
	auto Toggle = [&](const TCHAR* Label, float CY, bool& bEnabled)
	{
		const bool bHover = DrawRow(Label, CY, true, true, true);
		const bool bChanged = bHover && bClick;
		if (bChanged) bEnabled = !bEnabled;
		Inscription(bEnabled ? TEXT("On") : TEXT("Off"), (LeftArrow + RightArrow) * 0.5f, CY, 19.f, 130.f,
			bEnabled ? BurnishedGold() : ParchmentIvory(0.8f), EDuckTextAlign::Center);
		return bChanged;
	};

	for (int32 Index = 0; Index < 7; ++Index)
	{
		const float CY = 156.f + Index * 46.f;
		DrawRect(AgedGold(0.14f), X + 55.f * S, Y + CY * S, 650.f * S, Hairline);
	}
	bool bSave = false;
	bSave |= Slider(TEXT("Mouse Sensitivity"), 133.f, PC->OptionMouseSensitivity, 0.20f, 1.60f, 0.05f, FString::Printf(TEXT("%.2f"), PC->OptionMouseSensitivity));
	bSave |= Toggle(TEXT("Invert Look"), 179.f, PC->OptionInvertLook);
	bSave |= Slider(TEXT("Field of View"), 225.f, PC->OptionFieldOfView, 75.f, 110.f, 5.f, FString::Printf(TEXT("%.0f°"), PC->OptionFieldOfView));
	bSave |= Toggle(TEXT("Motion Blur"), 271.f, PC->OptionMotionBlur);
	bSave |= Toggle(TEXT("Camera Shake"), 317.f, PC->OptionCameraShake);
	bSave |= Toggle(TEXT("Damage Numbers"), 363.f, PC->OptionShowDamageNumbers);
	if (Slider(TEXT("Master Volume"), 409.f, PC->OptionMasterVolume, 0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionMasterVolume * 100.f)))
	{
		PC->ApplyMasterVolumeOption();
		bSave = true;
	}
	if (bSave) PC->SaveOptions();

	static const TCHAR* QualityNames[] = { TEXT("Custom"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic") };
	const int32 QualityLevel = FMath::Clamp(ADuckPlayerController::GetGraphicsQuality(), -1, 4);
	float Quality = QualityLevel;
	if (Slider(TEXT("Graphics Quality"), 455.f, Quality, 0.f, 3.f, 1.f, QualityNames[QualityLevel + 1]))
	{
		ADuckPlayerController::SetGraphicsQuality(FMath::RoundToInt(Quality));
	}

	auto Action = [&](const TCHAR* Label, float CX)
	{
		const bool bHover = bHasMouse && FMath::Abs(MX - CX) < 127.f && FMath::Abs(MY - ActionY) < 28.f;
		if (bHover)
		{
			DrawGradientRect(X + (CX - 127.f) * S, Y + (ActionY - 24.f) * S, 254.f * S, 48.f * S, AgedGold(0.01f), AgedGold(0.13f));
		}
		for (float Side : { -1.f, 1.f })
		{
			Diamond(CX + Side * 111.f, ActionY, 9.f, 4.f, AgedGold(bHover ? 1.f : 0.55f));
		}
		Inscription(Label, CX, ActionY, 19.f, 186.f, bHover ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Center);
		return bHover && bClick;
	};
	if (PC->OptionsReturnScreen == EDuckMenuScreen::None)
	{
		if (Action(TEXT("RESUME"), 225.f)) PC->CloseMenusToGameplay();
		if (Action(TEXT("MAIN MENU"), 535.f)) PC->ServerReturnToMainMenu();
	}
	else if (Action(TEXT("BACK"), 380.f))
	{
		PC->OpenMainMenu();
	}
}
