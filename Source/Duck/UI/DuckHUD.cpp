#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"
#include "Core/DuckCampaign.h"
#include "UI/DuckIconPaths.h"
#include "Haven/DuckHaven.h"
#include "Haven/DuckHavenComponent.h"
#include "World/DuckShop.h"
#include "Misc/PackageName.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Character/DuckCharacterClassData.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckAbilities.h"
#include "GAS/DuckSignatures.h"
#include "UObject/ConstructorHelpers.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "World/DuckLootChest.h"
#include "World/DuckEventSites.h"
#include "Enemies/DuckRivalDuck.h"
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
#include "Misc/ScopeExit.h"

namespace DuckHudHelpers
{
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

	static FString PrimarySynergyHint(const FDuckSynergyProfile& Profile, const ADuckPlayerState* PS, const ADuckPlayerController* PC)
	{
		const FString Key = PC ? PC->GetBoundKeyLabel(EDuckBindableAction::Primary) : TEXT("LMB");
		const auto* Relics = PS ? PS->GetRelicComponent() : nullptr;
		if (Relics && Profile.WeaponShotScale > 0.f)
		{
			const TCHAR* Shot = TEXT("");
			switch (Relics->GetWeaponKind())
			{
			case EDuckWeaponKind::Greatsword: return FString::Printf(TEXT("[%s] Sword: crescent every swing"), *Key);
			case EDuckWeaponKind::Carbine: Shot = TEXT("Carbine: bouncing round"); break;
			case EDuckWeaponKind::Staff: Shot = TEXT("Staff: falling star"); break;
			case EDuckWeaponKind::Scythe: Shot = TEXT("Scythe: void orb"); break;
			case EDuckWeaponKind::Halberd: Shot = TEXT("Halberd: stunning thorns"); break;
			}
			return FString::Printf(TEXT("[%s x%d] %s"), *Key, DuckBalance::RelicRules().Armory.AttacksRequired, Shot);
		}
		if (!Profile.HasAnyModifier()) return Profile.bHasWaveTrigger ? TEXT("Use your primary attack") : TEXT("Extra attacks");
		const auto* Hero = PS ? PS->GetSelectedClass() : nullptr;
		const bool bRanged = Hero && Hero->PrimaryAbility && Hero->PrimaryAbility->IsChildOf(UGA_DuckProjectileAttack::StaticClass());
		return bRanged ? FString::Printf(TEXT("[%s] Every shot carries modifiers"), *Key) : FString(TEXT("Modifiers apply to relic shots"));
	}

	static FString ExtraAttackHints(const FDuckSynergyProfile& Profile)
	{
		TArray<FString> Hints;
		if (Profile.bHasWaveTrigger)
		{
			Hints.Add(FString::Printf(TEXT("Full-range volley ×%d every %d left clicks"), Profile.WaveCount, Profile.WaveHitsRequired));
		}
		if (Profile.bHasDashTrigger) Hints.Add(TEXT("Dash"));
		if (Profile.bHasOrbitalTrigger) Hints.Add(Profile.CritOrbitalCount > 0 ? TEXT("Crit or use secondary / special") : TEXT("Use secondary / special"));
		if (Profile.bHasBackstabTrigger) Hints.Add(TEXT("Backstab"));
		if (Profile.bHasAerialTrigger) Hints.Add(TEXT("Hit while falling"));
		if (Profile.bHasCritTrigger) Hints.Add(TEXT("Land crits"));
		return FString::Join(Hints, TEXT(" · "));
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

	static FString BuildWeaponSummaryLine(const UDuckItemData* Weapon, int32 UpgradeLevel)
	{
		if (!Weapon) return TEXT("");
		FDuckStatBonus Total = Weapon->EquipStatBonus;
		if (UpgradeLevel > 0)
		{
			const float Lvl = static_cast<float>(UpgradeLevel);
			Total.MaxHealth         += Weapon->PerUpgradeLevelBonus.MaxHealth * Lvl;
			Total.MaxShield         += Weapon->PerUpgradeLevelBonus.MaxShield * Lvl;
			Total.AttackPower       += Weapon->PerUpgradeLevelBonus.AttackPower * Lvl;
			Total.AttackSpeed       += Weapon->PerUpgradeLevelBonus.AttackSpeed * Lvl;
			Total.CritChance        += Weapon->PerUpgradeLevelBonus.CritChance * Lvl;
			Total.CritMultiplier    += Weapon->PerUpgradeLevelBonus.CritMultiplier * Lvl;
			Total.MoveSpeed         += Weapon->PerUpgradeLevelBonus.MoveSpeed * Lvl;
			Total.CooldownReduction += Weapon->PerUpgradeLevelBonus.CooldownReduction * Lvl;
			Total.LifeSteal         += Weapon->PerUpgradeLevelBonus.LifeSteal * Lvl;
			Total.GoldMultiplier    += Weapon->PerUpgradeLevelBonus.GoldMultiplier * Lvl;
			Total.BonusJumps        += Weapon->PerUpgradeLevelBonus.BonusJumps * Lvl;
		}
		const TArray<FString> Chips = ExtractStatChips(Total, 3);
		if (Chips.Num() > 0)
		{
			return FString::Join(Chips, TEXT("  ·  "));
		}
		return Weapon->Description.ToString();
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
		if (IdLower.Contains(TEXT("aegis")) || IdLower.Contains(TEXT("ironbeak")) || NameLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("ironbeak")))
		{
			return TEXT("Juggernaut grappler · Rocket punches, plasma grapple, jet pilebunker & tesla pylon");
		}
		if (IdLower.Contains(TEXT("strider")) || IdLower.Contains(TEXT("ricochet")) || NameLower.Contains(TEXT("strider")) || NameLower.Contains(TEXT("ricochet")))
		{
			return TEXT("Cyborg desperado · Scatterburst, bouncing glaive, stealth smoke & kill-reset deadeye");
		}
		if (IdLower.Contains(TEXT("pyre")) || IdLower.Contains(TEXT("solaris")) || NameLower.Contains(TEXT("pyre")) || NameLower.Contains(TEXT("solaris")))
		{
			return TEXT("Astral gravity mage · Fire/frost salvo, black hole well, ion ascent & starfall");
		}
		if (IdLower.Contains(TEXT("umbra")) || IdLower.Contains(TEXT("vex")) || NameLower.Contains(TEXT("umbra")) || NameLower.Contains(TEXT("vex")))
		{
			return TEXT("Phantom scythe-reaper · +1 Air Jump, reave, boomerang scythe, chain-dash & omnislash");
		}
		if (IdLower.Contains(TEXT("verdant")) || IdLower.Contains(TEXT("bramble")) || NameLower.Contains(TEXT("verdant")) || NameLower.Contains(TEXT("bramble")))
		{
			return TEXT("Bio-alchemist beast · Acid leech volley, caustic heal mortar, feral leap & epidemic");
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

		// Row-major order in T_AbilityEmblems (5 columns x 5 rows, 1280x1280).
		// Resolve the most specific class first so derived projectile & SHIFT dash abilities
		// always resolve before UGA_DuckProjectileAttack / UGA_DuckDash fallbacks.
		static const TMap<const UClass*, FAbilityPresentation> Entries = {
			// Row 0 — IRONBEAK (Aegis)
			{UGA_DuckMeleeCombo::StaticClass(),          {0,  TEXT("Second punch pulls into uppercut")}},
			{UGA_DuckAoEBlast::StaticClass(),            {1,  TEXT("Plasma grapple slingshot")}},
			{UGA_DuckOverdrivePilebunker::StaticClass(), {2,  TEXT("Velocity-scaled armored jet ram")}},
			{UGA_DuckLeapSlam::StaticClass(),            {3,  TEXT("Midair grappleable tesla pylon")}},
			{UGA_DuckBulwark::StaticClass(),            {4, TEXT("Release a barrier shockwave")}},
			// Row 1 — RICOCHET (Strider)
			{UGA_DuckProjectileAttack::StaticClass(),    {5,  TEXT("Pause 0.9s for a piercing slug")}},
			{UGA_DuckChronoRail::StaticClass(),          {6,  TEXT("6-bounce scaling energy chakram")}},
			{UGA_DuckSmokebombVanish::StaticClass(),     {7,  TEXT("Stun smoke, stealth & auto-crit")}},
			{UGA_DuckDeployTurret::StaticClass(),        {8,  TEXT("Execution beam · Resets on kill")}},
			{UGA_DuckCrossfire::StaticClass(),          {9, TEXT("Fire crossing volleys")}},
			// Row 2 — SOLARIS (PyreSeer)
			{UGA_DuckFirebolt::StaticClass(),            {10, TEXT("Fourth salvo fires a frost comet")}},
			{UGA_DuckSolarEruption::StaticClass(),       {11, TEXT("Pulling gravity black hole")}},
			{UGA_DuckIonAscent::StaticClass(),           {12, TEXT("Blazing rocket-launch hover")}},
			{UGA_DuckSupernovaRing::StaticClass(),       {13, TEXT("Orbital meteor & solar beam")}},
			{UGA_DuckBinaryStars::StaticClass(),        {14, TEXT("Orbiting fire and ice")}},
			// Row 3 — VEX (UmbraBlade)
			{UGA_DuckShadowFlurry::StaticClass(),        {15, TEXT("Backstep and spin finisher")}},
			{UGA_DuckShadowFan::StaticClass(),           {16, TEXT("Hovering boomerang saw-scythe")}},
			{UGA_DuckPhantomChainDash::StaticClass(),    {17, TEXT("Blink-slash · Resets on hit")}},
			{UGA_DuckEclipseBlink::StaticClass(),        {18, TEXT("7-strike invulnerable omnislash")}},
			{UGA_DuckDeathMark::StaticClass(),          {19, TEXT("Mark for delayed execution")}},
			// Row 4 — BRAMBLE (VerdantWarden)
			{UGA_DuckThornLance::StaticClass(),          {20, TEXT("Seeking spores split across foes")}},
			{UGA_DuckGaleCyclone::StaticClass(),         {21, TEXT("Dual acid-burn & ally-heal pool")}},
			{UGA_DuckFeralSporeLeap::StaticClass(),      {22, TEXT("Predatory acid-slam monster leap")}},
			{UGA_DuckSanctuaryTotem::StaticClass(),      {23, TEXT("12-target contagion & team heal")}},
			{UGA_DuckBriarPatch::StaticClass(),         {24, TEXT("Root foes in thorn traps")}},
			// Base fallback if UGA_DuckDash is ever queried directly
			{UGA_DuckDash::StaticClass(),                {2,  TEXT("Evade attacks · Two charges")}}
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

	const ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const FString ActiveKey = PC ? PC->GetBoundKeyLabel(EDuckBindableAction::ActiveItem) : TEXT("Q");

	FDuckLootRevealBanner Banner;
	Banner.bIsRelic = false;
	Banner.Rarity = Item->Rarity;
	Banner.RarityColor = GetRichRarityColor(Item->Rarity);
	Banner.CategoryLabel = FString::Printf(TEXT("EQUIPMENT  ·  [%s] TO USE"), *ActiveKey);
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

#if WITH_DEV_AUTOMATION_TESTS
	if (DrawnTextForTest.IsSet()) DrawnTextForTest->Add(Text);
#endif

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
		if (IdLower.Contains(TEXT("pyre")) || IdLower.Contains(TEXT("solaris")) || NameLower.Contains(TEXT("pyre")) || NameLower.Contains(TEXT("solaris")))
		{
			if (UTexture2D* Tex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_PyreSeer.T_UI_Portrait_PyreSeer"))) return Tex;
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Aegis.T_UI_Portrait_Aegis"));
		}
		if (IdLower.Contains(TEXT("umbra")) || IdLower.Contains(TEXT("vex")) || NameLower.Contains(TEXT("umbra")) || NameLower.Contains(TEXT("vex")))
		{
			if (UTexture2D* Tex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_UmbraBlade.T_UI_Portrait_UmbraBlade"))) return Tex;
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Strider.T_UI_Portrait_Strider"));
		}
		if (IdLower.Contains(TEXT("verdant")) || IdLower.Contains(TEXT("bramble")) || NameLower.Contains(TEXT("verdant")) || NameLower.Contains(TEXT("bramble")))
		{
			if (UTexture2D* Tex = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_VerdantWarden.T_UI_Portrait_VerdantWarden"))) return Tex;
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Strider.T_UI_Portrait_Strider"));
		}
		if (IdLower.Contains(TEXT("strider")) || IdLower.Contains(TEXT("ricochet")) || NameLower.Contains(TEXT("strider")) || NameLower.Contains(TEXT("ricochet")) || NameLower.Contains(TEXT("ranger")))
		{
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Strider.T_UI_Portrait_Strider"));
		}
		if (IdLower.Contains(TEXT("aegis")) || IdLower.Contains(TEXT("ironbeak")) || NameLower.Contains(TEXT("aegis")) || NameLower.Contains(TEXT("ironbeak")) || NameLower.Contains(TEXT("vanguard")))
		{
			return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Aegis.T_UI_Portrait_Aegis"));
		}
	}
	return LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_Portrait_Aegis.T_UI_Portrait_Aegis"));
}

UTexture2D* ADuckHUD::GetIconForItem(const UDuckItemData* Item)
{
	const TCHAR* Path = DuckIconPaths::ForItem(Item);
	if (!Path) return nullptr;
	UTexture2D* Icon = LoadCachedTexture(Path);
	return Icon ? Icon : LoadCachedTexture(DuckIconPaths::Missing);
}

UTexture2D* ADuckHUD::GetIconForRelic(const UDuckRelicData* Relic)
{
	const TCHAR* Path = DuckIconPaths::ForRelic(Relic);
	if (!Path) return nullptr;
	UTexture2D* Icon = LoadCachedTexture(Path);
	return Icon ? Icon : LoadCachedTexture(DuckIconPaths::Missing);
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

	return Missing;
}

const TCHAR* DuckIconPaths::ForRelic(const UDuckRelicData* Relic)
{
	if (!Relic) return nullptr;
	if (Relic->RelicId == TEXT("EchoArmory"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_EchoArmory.T_Icon_EchoArmory");
	for (const auto& [Id, Path] : {
		MakeTuple(TEXT("DownyNest"), TEXT("/Game/Duck/Textures/Icons/T_Icon_DownyNest.T_Icon_DownyNest")),
		MakeTuple(TEXT("PuddleBoots"), TEXT("/Game/Duck/Textures/Icons/T_Icon_PuddleBoots.T_Icon_PuddleBoots")),
		MakeTuple(TEXT("BerryTart"), TEXT("/Game/Duck/Textures/Icons/T_Icon_BerryTart.T_Icon_BerryTart")),
		MakeTuple(TEXT("EarlyWhistle"), TEXT("/Game/Duck/Textures/Icons/T_Icon_EarlyWhistle.T_Icon_EarlyWhistle")),
		MakeTuple(TEXT("GoldenYolk"), TEXT("/Game/Duck/Textures/Icons/T_Icon_GoldenYolk.T_Icon_GoldenYolk")),
		MakeTuple(TEXT("BrassSpyglass"), TEXT("/Game/Duck/Textures/Icons/T_Icon_BrassSpyglass.T_Icon_BrassSpyglass"))})
	{
		if (Relic->RelicId == Id) return Path;
	}
	if (Relic->RelicId == TEXT("EvergreenBonsai"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_EvergreenBonsai.T_Icon_EvergreenBonsai");
	if (Relic->RelicId == TEXT("CommonSacrifice"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_CommonSacrifice.T_Icon_CommonSacrifice");
	if (Relic->RelicId == TEXT("RareSacrifice"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_RareSacrifice.T_Icon_RareSacrifice");
	if (Relic->RelicId == TEXT("EpicSacrifice"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_EpicSacrifice.T_Icon_EpicSacrifice");
	if (Relic->RelicId == TEXT("LegendarySacrifice"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_LegendarySacrifice.T_Icon_LegendarySacrifice");
	if (Relic->RelicId == TEXT("IronKnuckle"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_IronKnuckle.T_Icon_IronKnuckle");
	if (Relic->RelicId == TEXT("SwiftSpool"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_SwiftSpool.T_Icon_SwiftSpool");
	if (Relic->RelicId == TEXT("HawksEye"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_HawksEye.T_Icon_HawksEye");
	if (Relic->RelicId == TEXT("RiptideComb"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_RiptideComb.T_Icon_RiptideComb");
	if (Relic->RelicId == TEXT("CometFletching"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_CometFletching.T_Icon_CometFletching");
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
	if (Relic->RelicId == TEXT("KingfisherBeak"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_KingfisherBeak.T_Icon_KingfisherBeak");
	if (Relic->RelicId == TEXT("MaestroLyre"))
		return TEXT("/Game/Duck/Textures/Icons/T_Icon_MaestroLyre.T_Icon_MaestroLyre");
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

	return Missing;
}

bool ADuckHUD::DrawAbilityEmblem(const UDuckGameplayAbility* AbilityCDO, float X, float Y, float Size, FLinearColor Tint)
{
	const auto* Entry = AbilityPresentation(AbilityCDO);
	if (!Entry || !AbilityEmblems || Size <= 0.f) return false;

	constexpr float Inset = 0.003f;
	constexpr int32 Columns = 5;
	constexpr float Step = 1.f / Columns;
	constexpr float Span = Step - 2.f * Inset;
	const float U = (Entry->Cell % Columns) * Step + Inset;
	const float V = (Entry->Cell / Columns) * Step + Inset;
	DrawTexture(AbilityEmblems, X, Y, Size, Size, U, V, Span, Span, Tint);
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
	// Five 72px ability tiles are centred on screen; the 60px [Q] slot sits 24px to their left
	const float AbilitiesW = 5.f * 72.f + 4.f * 14.f;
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

	RefreshPartyView(PC);
	// Above whichever screen is open
	ON_SCOPE_EXIT { DrawAchievementToast(PC); };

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
		else if (PC->ActiveMenuScreen == EDuckMenuScreen::Multiplayer)
		{
			DrawMultiplayerScreen(PC);
		}
		else if (PC->ActiveMenuScreen == EDuckMenuScreen::Collection)
		{
			DrawCollectionScreen(PC);
		}
		else if (PC->ActiveMenuScreen == EDuckMenuScreen::RunSummary)
		{
			DrawRunSummary(PC);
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

	if (PC && PC->bSandboxPanelOpen && PC->IsSandbox())
	{
		DrawSandboxPanel(PC, PS);
		return;
	}

	if (PC && DrawEnding(PC, PS)) return;

	if (PC && PC->HavenPanel.IsSet())
	{
		DrawHavenPanel(PC, PS);
		DrawLootRevealBanner(DeltaTime);
		return;
	}

	if (PC && PC->bShowClassSelectOverlay)
	{
		// CRITICAL: Zero HUD elements bleed through behind [C]!
		DrawOverlays();
		return;
	}

	DrawWorldSpaceHealthBars();
	DrawFloatingDamageNumbers(DeltaTime);

	// Holding [Tab] keeps vitals & ability dock up below the ornate Inventory Dashboard
	if (PC && PC->bShowInventoryOverlay)
	{
		DrawRect(SRGB(5, 6, 10, 0.52f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
		DrawBottomLeftVitals();
		DrawBottomCenterAbilities();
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
	DrawHavenStatus(PS);
	DrawTeammateMarkers();
	DrawPartyFrames();
	DrawStageEvent();
	DrawComms(PC);
	if (!PC || !PC->IsEmoteWheelOpen()) DrawInteractPrompt();
	DrawLootRevealBanner(DeltaTime);
	DrawRiftCountdown();
	DrawSpectateBar();
	DrawEmoteWheel(PC);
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
	const bool bVictory = GS->StagePhase == EDuckStagePhase::StageCleared && DuckCampaign::IsFinale(GS->StageIndex) && !IsPartyGuest();
	DrawCombatLabel(bVictory ? FString(TEXT("[Home] RETURN WITH EGG")) : GS->ActiveThemeName.ToUpper(), ParchmentIvory(), (Left + Right) * 0.5f,
		Y + 48.f * S, LineW, 17.f * S, EDuckTextAlign::Center);
	DrawInkRule(Left, Y + 66.f * S, LineW, AgedGold(0.85f));

	const float ThreatFrac = FMath::Clamp(FMath::Log2(FMath::Max(1.f, GS->ThreatLevel)) / 5.2f, 0.06f, 1.f);
	const FLinearColor ThreatCol = FMath::Lerp(SRGB(236, 166, 66, 1.f), CinnabarRed(), ThreatFrac);
	DrawCombatLabel(GS->GetThreatTierLabel().ToUpper(), FMath::Lerp(ThreatCol, ParchmentIvory(), 0.27f),
		Left, Y + 83.f * S, LineW * 0.65f, 14.f * S);
	DrawCombatLabel(FString::Printf(TEXT("%.1fx"), GS->ThreatLevel), ParchmentIvory(),
		Right, Y + 83.f * S, LineW * 0.3f, 14.f * S, EDuckTextAlign::Right);
	const float ThreatY = Y + 98.f * S;
	DrawRect(InkRecessed(), Left - S, ThreatY - S, LineW + 2.f * S, 8.f * S);
	DrawRect(AgedGold(0.2f), Left, ThreatY, LineW, 6.f * S);
	DrawHorizontalFadeRect(Left, ThreatY, LineW * ThreatFrac, 6.f * S, AgedGold(), ThreatCol);
	const ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const FString InvKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Inventory) : TEXT("TAB");
	const FString ClassKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::ClassMenu) : TEXT("C");
	const FString Actions = DuckPC && DuckPC->IsSandbox()
		? FString::Printf(TEXT("[B]  Sandbox     ·     [%s]  Relics"), *InvKey)
		: FString::Printf(TEXT("[%s]  Relics     ·     [%s]  Class"), *InvKey, *ClassKey);
	DrawCombatLabel(Actions, ParchmentIvory(0.86f),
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
	const float StatW = TrackW * 0.32f;
	DrawCombatLabel(FString::Printf(TEXT("Slain  %d"), PS->GetKills()), ParchmentIvory(),
		Right, InfoY, StatW, 14.f * S, EDuckTextAlign::Right);
	if (Inv)
	{
		DrawCombatLabel(FString::Printf(TEXT("Gold  %d"), Inv->Gold), BurnishedGold(),
			Left, InfoY, StatW, 14.f * S);
	}
	if (const int32 Power = PS->GetHaven()->DuckPower; Power > 0)
	{
		DrawCombatLabel(FString::Printf(TEXT("Duck Power  %d"), Power), CelestialAzure(),
			(Left + Right) * 0.5f, InfoY, TrackW * 0.34f, 14.f * S, EDuckTextAlign::Center);
	}
}

// ============================================================================
// BOTTOM-CENTER ABILITY DOCK + FLANKING [Q] ACTIVE ITEM
// ============================================================================

void ADuckHUD::DrawBottomCenterAbilities()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(PC);
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!PS) return;

	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	const UDuckAbilitySystemComponent* ASC = PS->GetDuckASC();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
	if (!Cls || !ASC) return;

	const FString PrimaryKey   = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Primary)    : TEXT("LMB");
	const FString SecondaryKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Secondary)  : TEXT("RMB");
	const FString UtilityKey   = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Dash)       : TEXT("SHIFT");
	const FString SpecialKey   = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Special)    : TEXT("R");
	const FString SignatureKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Signature)  : TEXT("F");
	const FString ActiveKey    = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::ActiveItem) : TEXT("Q");

	struct FSlotInfo
	{
		TSubclassOf<UDuckGameplayAbility> Cls;
		FString Key;
		FGameplayTag CdTag;
	};

	const TArray<FSlotInfo> Slots = {
		{ Cls->PrimaryAbility,   PrimaryKey,   DuckTags::Cooldown_Primary },
		{ Cls->SecondaryAbility, SecondaryKey, DuckTags::Cooldown_Secondary },
		{ Cls->UtilityAbility,   UtilityKey,   DuckTags::Cooldown_Utility },
		{ Cls->SpecialAbility,   SpecialKey,   DuckTags::Cooldown_Special },
		{ Cls->SignatureAbility, SignatureKey, DuckTags::Cooldown_Signature }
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

		const FVector2D ActiveKeyM = MeasureStyledText(ActiveKey, EDuckTextStyle::BadgeCompact, 13.f);
		const float KeyW = FMath::Max(28.f, ActiveKeyM.X + 14.f);
		const float KeyH = 19.f;
		DrawPillBadge(
			ItemX + (ItemSz - KeyW) * 0.5f, ItemY - KeyH * 0.7f, KeyW, KeyH,
			ActiveKey,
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
				FString::Printf(TEXT("[%s]  ·  Equipment  ·  %.0fs cooldown"), *ActiveKey, Item->ActiveCooldown),
				BuildItemSummaryLine(Item),
				GetRichRarityColor(Item->Rarity));
			Target.Item = Item;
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
		// Sub-second cooldowns (primary fire / anti-spam lockouts) would only flicker; Utility slot tracks both its 2-charge pool and any >=1s ASC cooldown
		bool bOnCD = false;
		float CdFrac = 0.f;
		if (bIsDashSlot)
		{
			const bool bChargeEmpty = (DashCharges <= 0 && DashRechRem > 0.01f);
			float AscRem = 0.f, AscTotal = 0.f;
			const bool bAscCD = ASC->GetCooldownRemainingForTag(Slots[i].CdTag, AscRem, AscTotal) && AscTotal >= 1.f;
			if (bChargeEmpty && (!bAscCD || DashRechRem >= AscRem))
			{
				bOnCD = true;
				Rem = DashRechRem;
				Total = DashRechDur;
			}
			else if (bAscCD)
			{
				bOnCD = true;
				Rem = AscRem;
				Total = AscTotal;
			}
			CdFrac = (bOnCD && Total > 0.f) ? FMath::Clamp(Rem / Total, 0.f, 1.f) : 0.f;
		}
		else
		{
			bOnCD = ASC->GetCooldownRemainingForTag(Slots[i].CdTag, Rem, Total) && Total >= 1.f;
			CdFrac = (bOnCD && Total > 0.f) ? FMath::Clamp(Rem / Total, 0.f, 1.f) : 0.f;
		}

		DrawAbilityIconTile(CDO, X, TileY, TileSize, Accent, CdFrac);

		// Subtle recharge progress bar along bottom edge when partially recharging (e.g. 1/2 Utility charges)
		if (bIsDashSlot && DashCharges > 0 && DashCharges < MaxDashCharges && DashRechDur > 0.f)
		{
			const float FillFrac = FMath::Clamp(1.f - (DashRechRem / DashRechDur), 0.f, 1.f);
			DrawRect(InkRecessed(0.92f), X + 3.f, TileY + TileSize - 6.f, TileSize - 6.f, 3.f);
			DrawRect(Accent, X + 3.f, TileY + TileSize - 6.f, (TileSize - 6.f) * FillFrac, 3.f);
		}

		// Utility charge count badge in bottom-right corner of the [SHIFT] tile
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
			if (CDO->BaseCooldown >= 1.f)
			{
				Sub += FString::Printf(TEXT("  ·  %.1fs cooldown"), CDO->GetEffectiveCooldown(ASC));
			}
			else if (bIsDashSlot && MaxDashCharges > 1)
			{
				Sub += FString::Printf(TEXT("  ·  %d charges (%.1fs)"), MaxDashCharges, DashRechDur);
			}
			FDuckHudHoverTarget& Target = AddHoverTarget(X, TileY, TileSize, CDO->AbilityDisplayName.ToString(), Sub, CDO->GetFormattedDescription().ToString(), Accent);
			Target.Ability = CDO;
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

	// Only the host can restart, so a fallen party's banner stays up and reads by role.
	const bool bPartyWipe = PartyView.bInParty && GS->StagePhase == EDuckStagePhase::TeamWipe;
	const FString Subtitle = bPartyWipe ? GetPartyWipePrompt() : GS->BannerSubtitle;
	const float Remaining = bPartyWipe ? 1.f : GS->BannerExpireServerTime - GS->GetServerWorldTimeSeconds();
	if (Remaining > 0.f && !GS->BannerTitle.IsEmpty())
	{
		const float Alpha = FMath::Clamp(Remaining / 0.65f, 0.f, 1.f);
		const float W = FMath::Min(740.f * S, AvailableW);
		const float X = CenterX - W * 0.5f;
		const float Y = GS->bBossActive ? 110.f : 22.f * S;
		const float Edge = 38.f * S;
		const float TextW = W - 2.f * Edge;
		const float CaptionSize = 15.f * S;
		const TArray<FString> Lines = WrapStyledText(Subtitle, TextW, EDuckTextStyle::MenuSerif, CaptionSize / CachedUiScale);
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
		float AY = FMath::Clamp(CenterY + Dir2D.Y * ScaleT, MarginTop, Canvas->ClipY - MarginBot);

		const FString Label = FString::Printf(TEXT("PYLON · %dm"), DistMeters);
		const FVector2D LabelM = MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, 13.f);
		const float PillW = LabelM.X + 30.f;
		const float PillH = 24.f;
		const float SafeEdgeX = FMath::Max(MarginX, PillW * 0.5f + 24.f);
		const float ClampedAX = FMath::Clamp(AX, SafeEdgeX, Canvas->ClipX - SafeEdgeX);
		AY = PlaceMarker(ClampedAX, AY, PillW + 24.f, PillH + 12.f, Canvas->ClipY - MarginBot);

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
	const auto* PS = PC->GetPlayerState<ADuckPlayerState>();
	const auto* Visit = PS && GS && GS->StagePhase == EDuckStagePhase::Haven ? PS->GetHaven() : nullptr;
	const bool bRacing = Visit && Visit->IsRacing();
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
			// The last stage has two rifts. The boss is the main goal.
			if (Target && It->PortalMode != EDuckPortalMode::EnterBossArena) continue;
			Target = *It;
			bExit = It->PortalMode != EDuckPortalMode::EnterBossArena;
		}
	}
	if (!Target && !bRacing) return;
	const FVector TargetBase = bRacing ? ADuckHaven::GetGate(Visit->NextGate).GetLocation() : Target->GetActorLocation();
	const FVector TargetPoint = TargetBase + FVector::UpVector * (bInBossFight ? 0.f : 340.f);
	const float DistUU = FVector::Dist(PlayerPawn->GetActorLocation(), TargetBase);
	const int32 DistMeters = FMath::Max(1, FMath::RoundToInt(DistUU / 100.f));
	const TCHAR* Marker = bInBossFight ? TEXT("BOSS") :
		bRacing ? (Visit->NextGate == 0 ? TEXT("START") : Visit->NextGate == ADuckHaven::NumSections ? TEXT("FINISH") : TEXT("NEXT GATE")) :
		Visit ? TEXT("NEXT STAGE") : bExit ? TEXT("DUCK HAVEN") : TEXT("BOSS RIFT");
	const FString Label = FString::Printf(TEXT("%s · %dm"), Marker, DistMeters);
	const FLinearColor Accent = bExit && !bRacing ? JadeVital(.96f) : BurnishedGold(.96f);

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

	// A rift that is close has its own name tag.
	const bool bTagged = !bInBossFight && !bRacing && DistUU <= 1400.f;
	if (bTagged && ForwardDot > 0.05f && Proj.X >= 0.f && Proj.X <= Canvas->ClipX && Proj.Y >= 0.f && Proj.Y <= Canvas->ClipY) return;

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
		// Clean subtle diamond beacon + distance tag when > 6m away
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

			float TagY = PY - PillH - 8.f;
			TagY = PlaceMarker(PX, TagY + PillH * 0.5f, PillW, PillH, Canvas->ClipY - MarginBot, true) - PillH * 0.5f;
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
	float AnchorY = FMath::Clamp(CenterY + Dir2D.Y * ScaleT, MarginTop, Canvas->ClipY - MarginBot);
	AnchorY = PlaceMarker(AnchorX, AnchorY, PillW + 24.f, PillH + 12.f, Canvas->ClipY - MarginBot);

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
// INTERACT PROMPT (RIGHT OF CENTER, CLEAR OF HERO SILHOUETTE & CROSSHAIR)
// ============================================================================

void ADuckHUD::DrawInteractPrompt()
{
	APlayerController* PC = GetOwningPlayerController();
	ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(PC);
	ADuckPlayerCharacter* Char = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	if (!Char || Char->IsDead()) return;

	FText Prompt;
	int32 Cost = 0;
	AActor* Focus = Char->FindFocusedInteractable(Prompt, Cost);
	if (Focus && !Prompt.IsEmpty())
	{
		const FString KeyLabel = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Interact) : TEXT("E");

		FString CleanLabel = Prompt.ToString().TrimStartAndEnd();
		if (CleanLabel.StartsWith(TEXT("[E] "), ESearchCase::IgnoreCase))
		{
			CleanLabel.RightChopInline(4);
		}
		else if (CleanLabel.StartsWith(TEXT("[E]"), ESearchCase::IgnoreCase))
		{
			CleanLabel.RightChopInline(3);
			CleanLabel.TrimStartInline();
		}
		else
		{
			const FString BoundPrefix = FString::Printf(TEXT("[%s]"), *KeyLabel);
			if (CleanLabel.StartsWith(BoundPrefix, ESearchCase::IgnoreCase))
			{
				CleanLabel.RightChopInline(BoundPrefix.Len());
				CleanLabel.TrimStartInline();
			}
		}

		// Lines under the prompt: the copy choice of a chest or what a shop item does
		TArray<TPair<FString, FLinearColor>> Extra;
		const auto* Chest = Cast<ADuckLootChest>(Focus);
		if (const auto* Offer = Chest ? Chest->GetStackOffer(Char) : nullptr)
		{
			const FString InvKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Inventory) : TEXT("TAB");
			CleanLabel = FString::Printf(TEXT("Random relic · %d Gold"), Cost);
			Extra.Emplace(FString::Printf(TEXT("[%s + %s]  Copy %s · %d Gold"), *InvKey, *KeyLabel, *Offer->DisplayName.ToString(), Cost), BurnishedGold());
		}

		const float S = GetCombatHudScale();
		const float PillScale = FMath::Clamp(S, 0.90f, 1.25f);
		const float RowH = FMath::RoundToFloat(40.f * PillScale);
		const float ExtraPt = 14.f * PillScale / CachedUiScale;
		if (const auto* Site = Cast<ADuckEventSite>(Focus); Site && !Site->bWaiting)
		{
			Extra.Emplace(Site->Detail, Site->Type == EDuckStageEvent::CursedTrove ? SRGB(214, 150, 255) : BurnishedGold());
		}
		if (const auto* Shop = Cast<ADuckShopOffer>(Focus); Shop && Shop->Relic)
		{
			const int32 Held = Char->GetPlayerState<ADuckPlayerState>()->GetRelicComponent()->GetRelicStacks(Shop->Relic);
			Extra.Emplace(DuckColors::GetRarityName(Shop->Relic->Rarity) + (Held ? FString::Printf(TEXT("  ·  You have %d"), Held) : FString()),
				GetRichRarityColor(Shop->Relic->Rarity));
			if (!Shop->bDuckPower) Extra.Emplace(TEXT("This merchant sells only one item"), MutedStone(0.95f));
			for (const FString& Line : WrapStyledText(Shop->Relic->Description.ToString(), 340.f * PillScale, EDuckTextStyle::BodyReadable, ExtraPt))
			{
				Extra.Emplace(Line, ParchmentIvory(0.9f));
			}
			if (const TArray<FString> Details = GetDetailLines(nullptr, Shop->Relic, nullptr); !Details.IsEmpty())
			{
				if (WantsDetails()) for (const FString& Line : Details) Extra.Emplace(Line, BurnishedGold());
				else Extra.Emplace(TEXT("Hold ALT for damage details"), MutedStone(0.9f));
			}
		}
		const float PillH = Extra.IsEmpty() ? RowH : RowH + (7.f + 20.f * Extra.Num()) * PillScale;
		const float KeyH = FMath::RoundToFloat(26.f * PillScale);
		const FVector2D KeyM = MeasureStyledText(KeyLabel, EDuckTextStyle::BadgeCompact, 13.f);
		const float KeyW = FMath::Max(KeyH, KeyM.X + 14.f);

		const float TextPt = 16.f * PillScale;
		const float TextSizeArg = TextPt / CachedUiScale;
		const FVector2D TextM = MeasureStyledText(CleanLabel, EDuckTextStyle::BodyReadable, TextSizeArg);

		const float LeftPad = 14.f * PillScale;
		const float Gap = 11.f * PillScale;
		const float RightPad = 20.f * PillScale;

		// Place cleanly right of center & hero silhouette, well below Stage Card and above Ability Dock
		const float PreferredX = Canvas->ClipX * 0.5f + 116.f * S;
		const float MaxAvailW = FMath::Max(160.f, Canvas->ClipX - PreferredX - 20.f * S);
		float ExtraW = 0.f;
		for (const auto& Line : Extra) ExtraW = FMath::Max(ExtraW, float(MeasureStyledText(Line.Key, EDuckTextStyle::BodyReadable, ExtraPt).X));
		const float DesiredW = LeftPad + FMath::Max(KeyW + Gap + float(TextM.X), ExtraW) + RightPad;
		const float PillW = FMath::Clamp(DesiredW, 180.f * PillScale, FMath::Min(420.f * PillScale, MaxAvailW));
		const float PillX = FMath::Clamp(PreferredX, Canvas->ClipX * 0.5f + 64.f * S, Canvas->ClipX - PillW - 18.f * S);
		const FBox2D StageCard = GetStageCardRect();
		const float PillY = FMath::Clamp(Canvas->ClipY * 0.56f, StageCard.Max.Y + 18.f, GetAbilityDockTopY() - PillH - 36.f);

		// Soft grounding shadow + sleek gold-trimmed obsidian pill fading softly to the right
		DrawRect(SRGB(0, 0, 0, 0.44f), PillX + 2.f, PillY + 3.f, PillW, PillH);
		DrawHorizontalFadeRect(PillX, PillY, PillW, PillH, InkDeep(0.92f), InkDeep(0.68f));
		DrawGradientRect(PillX, PillY, 2.5f * PillScale, PillH, BurnishedGold(), AgedGold(0.32f));
		DrawHorizontalFadeRect(PillX, PillY, PillW, FMath::Max(1.f, PillScale), BurnishedGold(0.88f), AgedGold(0.10f));
		DrawHorizontalFadeRect(PillX, PillY + PillH - FMath::Max(1.f, PillScale), PillW, FMath::Max(1.f, PillScale), AgedGold(0.55f), AgedGold(0.06f));

		// Small inlaid gold diamond on the left spine
		const float SpineY = PillY + PillH * 0.5f;
		const float DiaR = 3.5f * PillScale;
		DrawLine(PillX, SpineY - DiaR, PillX + DiaR, SpineY, BurnishedGold(), 1.5f);
		DrawLine(PillX + DiaR, SpineY, PillX, SpineY + DiaR, BurnishedGold(), 1.5f);
		DrawLine(PillX, SpineY + DiaR, PillX - DiaR, SpineY, BurnishedGold(), 1.5f);
		DrawLine(PillX - DiaR, SpineY, PillX, SpineY - DiaR, BurnishedGold(), 1.5f);

		// Dynamic rebound Interact keycap badge + prompt label
		const float KeyX = PillX + LeftPad;
		const float KeyY = PillY + (RowH - KeyH) * 0.5f;
		DrawPillBadge(
			KeyX, KeyY, KeyW, KeyH,
			KeyLabel,
			InkPanel(0.98f),
			BurnishedGold(0.95f),
			BurnishedGold(1.f),
			13.f);

		const float LabelX = KeyX + KeyW + Gap;
		const float LabelMaxW = FMath::Max(40.f, (PillX + PillW - RightPad) - LabelX);
		DrawCombatLabel(
			CleanLabel,
			ParchmentIvory(),
			LabelX,
			PillY + RowH * 0.5f,
			LabelMaxW,
			TextPt,
			EDuckTextAlign::Left,
			EDuckTextStyle::BodyReadable);
		for (int32 I = 0; I < Extra.Num(); ++I)
		{
			DrawCombatLabel(Extra[I].Key, Extra[I].Value, KeyX, PillY + RowH + (9.f + 20.f * I) * PillScale,
				PillW - LeftPad - RightPad, 14.f * PillScale, EDuckTextAlign::Left, EDuckTextStyle::BodyReadable);
		}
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
	float BaseY = bBossActive ? 118.f : 96.f;
	if (const auto* PC = Cast<ADuckPlayerController>(GetOwningPlayerController()))
	{
		// Leave the altar's tiles and the race clock readable.
		const auto* PS = PC->GetPlayerState<ADuckPlayerState>();
		if (PC->HavenPanel.IsSet()) BaseY = Canvas->ClipY * 0.715f;
		else if (PS && PS->GetHaven()->IsRacing()) BaseY = Canvas->ClipY * 0.21f;
	}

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
		if (!Enemy || Enemy->IsDead() || Enemy->IsBurrowed() || Enemy->IsBoss()) continue;

		const FVector WorldPos = Enemy->GetActorLocation() + FVector(0.f, 0.f, 145.f * Enemy->GetActorScale3D().Z);
		const FVector Proj = Project(WorldPos);
		if (Proj.Z <= 0.f || Proj.X < 0.f || Proj.X > Canvas->ClipX || Proj.Y < 0.f || Proj.Y > Canvas->ClipY) continue;
		// A patrol moving behind a ruin should not announce itself through the wall.
		if (GetWorld()->LineTraceTestByObjectType(Eye, Enemy->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Sight)) continue;

		const bool bRival = Enemy->IsA<ADuckRivalDuck>();
		const bool bElite = bRival || Enemy->EliteAffix != EDuckEliteAffix::None;
		const float W = bElite ? 104.f : 72.f;
		const float X = Proj.X - W * 0.5f;
		const float Y = Proj.Y;
		const FLinearColor BarCol = bRival ? SRGB(255, 142, 74) : bElite
			? DuckColors::GetEliteColor(Enemy->EliteAffix)
			: CinnabarRed(1.f);

		DrawProgressBar(X, Y, W, 7.f, Enemy->GetHealthPercent(), BarCol, InkRecessed(0.92f), TEXT(""), 0);
		// The rival's name is on its event marker.
		if (bElite && !bRival)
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

		const auto* Stage = GetWorld()->GetGameState<ADuckGameState>();
		const bool bFinale = Stage && DuckCampaign::IsFinale(Stage->StageIndex);
		const FString Tag = Portal->PortalMode == EDuckPortalMode::EnterBossArena ? TEXT("BOSS RIFT")
			: Portal->PortalMode == EDuckPortalMode::LoopWithoutBoss ? TEXT("LOOP RIFT   ·   SKIP MALCOR")
			: bFinale && !IsPartyGuest() ? TEXT("LOOP RIFT   ·   [Home] RETURN WITH THE EGG") : bFinale ? TEXT("LOOP RIFT") : TEXT("NEXT STAGE RIFT");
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
// HOLD [TAB]: ORNATE INVENTORY, LOADOUT, STATS & RELIC VAULT DASHBOARD
// ============================================================================

void ADuckHUD::DrawSandboxPanel(ADuckPlayerController* PC, ADuckPlayerState* PS)
{
	auto* Registry = UDuckContentRegistry::Get(GetWorld());
	const auto* Relics = PS ? PS->GetRelicComponent() : nullptr;
	const auto* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	if (!Registry || !Relics || !Inv || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	// Draw and hit-test in the same centered 720p space on wide and narrow displays.
	const float S = FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 720.f);
	const float X = (Canvas->ClipX - 1240.f * S) * 0.5f;
	const float Y = (Canvas->ClipY - 680.f * S) * 0.5f;
	float MX = 0.f, MY = 0.f;
	const bool bMouse = PC->GetMousePosition(MX, MY);
	MX = (MX - X) / S;
	MY = (MY - Y) / S;
	const bool bAdd = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const bool bRemove = PC->WasInputKeyJustPressed(EKeys::RightMouseButton);
	auto Hover = [&](float L, float T, float W, float H)
	{
		return bMouse && MX >= L && MX < L + W && MY >= T && MY < T + H;
	};
	auto Rect = [&](float L, float T, float W, float H, FLinearColor Ink)
	{
		DrawRect(Ink, X + L * S, Y + T * S, W * S, H * S);
	};
	auto Label = [&](const FString& Text, float L, float CY, float W, float Size, FLinearColor Tint,
		EDuckTextStyle Style = EDuckTextStyle::BodyReadable, EDuckTextAlign Align = EDuckTextAlign::Left)
	{
		DrawCombatLabel(Text, Tint, X + L * S, Y + CY * S, W * S, Size * S, Align, Style);
	};
	auto Button = [&](float L, float T, float W, const FString& Text, bool bActive = false)
	{
		const bool bHot = Hover(L, T, W, 42.f);
		Rect(L, T, W, 42.f, bHot ? BurnishedGold(0.26f) : bActive ? AgedGold(0.17f) : IronRim(0.68f));
		Rect(L, T + 40.f, W, 2.f, bHot || bActive ? BurnishedGold() : WeatheredSlate(0.45f));
		Label(Text, L + W * 0.5f, T + 20.f, W - 18.f, 14.f, bHot || bActive ? BurnishedGold() : ParchmentIvory(),
			EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center);
		return bHot && bAdd;
	};
	DrawRect(InkDeep(0.68f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
	DrawOrnatePanel(X, Y, 1240.f * S, 680.f * S, AgedGold());
	Label(TEXT("Sandbox"), 28.f, 42.f, 182.f, 28.f, BurnishedGold(), EDuckTextStyle::HeroTitle);
	for (int32 Tab = 0; Tab < 2; ++Tab)
	{
		if (Button(220.f + 128.f * Tab, 21.f, 120.f, Tab ? TEXT("GEAR") : TEXT("RELICS"), PC->SandboxTab == Tab))
		{
			PC->SandboxTab = Tab;
			SandboxSelection = 0;
		}
	}
	const bool bGear = PC->SandboxTab == 1;
	auto& Filter = PC->SandboxFilters[PC->SandboxTab];
	const float SearchW = bGear ? 418.f : 300.f;
	const bool bSearchHover = Hover(482.f, 21.f, SearchW, 42.f);
	if (bAdd || bRemove) PC->bSandboxSearching = bAdd && bSearchHover;
	Rect(482.f, 21.f, SearchW, 42.f, InkRecessed(0.95f));
	Rect(482.f, 61.f, SearchW, 2.f, PC->bSandboxSearching || bSearchHover ? BurnishedGold() : WeatheredSlate());
	const FString Search = Filter.Query.IsEmpty() && !PC->bSandboxSearching
		? FString(TEXT("[/] Search name or effect")) : Filter.Query.Right(28) + (PC->bSandboxSearching ? TEXT("|") : TEXT(""));
	Label(Search, 493.f, 42.f, SearchW - 23.f, 15.f, ParchmentIvory());
	auto SortButton = [&](float L, float W, const TCHAR* Title, DuckSandbox::ESort Order)
	{
		if (Button(L, 21.f, W, Title, Filter.Sort == Order)) Filter.Sort = Order;
	};
	SortButton(bGear ? 910.f : 792.f, 78.f, TEXT("A-Z"), DuckSandbox::ESort::Name);
	SortButton(bGear ? 994.f : 876.f, 100.f, TEXT("Rarity"), DuckSandbox::ESort::Rarity);
	if (!bGear) SortButton(982.f, 112.f, TEXT("Synergy"), DuckSandbox::ESort::Synergy);
	if (Button(1100.f, 21.f, 116.f, TEXT("Clear filters")))
	{
		Filter.Query.Reset();
		Filter.Tags = 0;
		Filter.bMatchAll = false;
	}
	DrawInkRule(X + 24.f * S, Y + 75.f * S, 1192.f * S, AgedGold(0.7f));

	if (!bGear)
	{
		for (int32 I = 0; I < static_cast<int32>(DuckSandbox::ETag::Count); ++I)
		{
			const auto Tag = static_cast<DuckSandbox::ETag>(I);
			const uint32 Bit = DuckSandbox::Bit(Tag);
			const float L = 24 + 98 * (I % 8), T = 85 + 32 * (I / 8);
			const bool bHot = Hover(L, T, 95, 29);
			if (bHot && bAdd) Filter.Tags ^= Bit;
			const bool bOn = (Filter.Tags & Bit) != 0;
			const auto Tint = bOn || bHot ? BurnishedGold() : MutedStone();
			Rect(L, T, 95, 29, bOn || bHot ? AgedGold(0.18f) : IronRim(0.4f));
			Rect(L + 6, T + 8, 13, 13, Tint);
			Rect(L + 8, T + 10, 9, 9, InkDeep());
			if (bOn) Rect(L + 10, T + 12, 5, 5, BurnishedGold());
			Label(DuckSandbox::Label(Tag), L + 24, T + 14, 68, 13, bOn ? Tint : ParchmentIvory());
		}
		if (Button(811, 94, 86, Filter.bMatchAll ? TEXT("All") : TEXT("Any"), true))
			Filter.bMatchAll = !Filter.bMatchAll;
	}

	const TArray<DuckSandbox::FChoice> Choices = DuckSandbox::BuildChoices(*Registry, Relics, PC->SandboxTab, Filter, Inv);
	if (Choices.IsEmpty())
	{
		const FString EmptyMsg = bGear
			? TEXT("No gear matches your search. Clear search to view all weapons & active items.")
			: TEXT("No matches. Try fewer filters or clear the search.");
		Label(EmptyMsg, 460.f, 346.f, 790.f, 18.f, ParchmentIvory(),
			EDuckTextStyle::BodyReadable, EDuckTextAlign::Center);
	}
	const int32 Columns = bGear ? 2 : 4;
	const int32 Rows = FMath::Max(bGear ? 6 : 8, FMath::DivideAndRoundUp(Choices.Num(), Columns));
	const float Pitch = 880.f / Columns;
	const float Step = (bGear ? 480.f : 416.f) / Rows;
	const float Icon = FMath::Min(56.f, Step - 16.f);
	SandboxSelection = FMath::Clamp(SandboxSelection, 0, FMath::Max(0, Choices.Num() - 1));
	for (int32 I = 0; I < Choices.Num(); ++I)
	{
		const auto& Choice = Choices[I];
		const float L = 24.f + (I % Columns) * Pitch;
		const float T = (bGear ? 92.f : 155.f) + (I / Columns) * Step;
		const float W = Pitch - 7.f;
		const float H = Step - 6.f;
		const bool bHover = Hover(L, T, W, H);
		if (bHover)
		{
			SandboxSelection = I;
			if (Choice.Relic && (bAdd || bRemove)) PC->AdjustSandboxRelic(Choice.Relic, bAdd ? 1 : -1);
			if (Choice.Item && bAdd) PC->EquipSandboxItem(Choice.Item);
		}
		const int32 Stacks = Choice.Relic ? Relics->GetRelicStacks(Choice.Relic) : 0;
		const bool bEquipped = Choice.Item && (Inv->EquippedWeapon == Choice.Item || Inv->ActiveItem == Choice.Item);
		const FLinearColor Tint = GetRichRarityColor(Choice.Relic ? Choice.Relic->Rarity : Choice.Item->Rarity);
		Rect(L, T, W, H, bHover ? AgedGold(0.22f) : Stacks || bEquipped ? WithAlpha(Tint, 0.14f) : IronRim(0.36f));
		if (bHover || SandboxSelection == I) Rect(L, T, W, 2.f, BurnishedGold());
		const float IX = X + (L + 5.f) * S;
		const float IY = Y + (T + (H - Icon) * 0.5f) * S;
		if (Choice.Relic) DrawRelicIconOrEmblem(Choice.Relic, IX, IY, Icon * S);
		else DrawItemEmblem(Choice.Item, IX, IY, Icon * S);
		const float TextL = L + Icon + 12.f;
		Label(Choice.Name, TextL, T + H * 0.5f - 10.f, W - Icon - 18.f, bGear ? 17.f : 14.f, ParchmentIvory());
		FString Info;
		if (Choice.Relic)
		{
			if (Filter.Sort == DuckSandbox::ESort::Synergy)
			{
				Info = DuckSandbox::TagLine(Choice.Tags);
			}
			if (Info.IsEmpty())
			{
				Info = DuckColors::GetRarityName(Choice.Rarity);
			}
		}
		else
		{
			Info = Choice.Item->Category == EDuckItemCategory::Weapon ? TEXT("Weapon") : TEXT("Active equipment");
		}
		Label(Info, TextL, T + H * 0.5f + 12.f, W - Icon - (bGear ? 104.f : 52.f), 12.f, Tint, EDuckTextStyle::BadgeCompact);
		Label(Choice.Relic ? FString::Printf(TEXT("×%d"), Stacks) : bEquipped ? FString(TEXT("Equipped")) : FString(TEXT("Equip")), L + W - 10.f, T + H * 0.5f + 12.f,
			80.f, 13.f, bEquipped || bHover ? BurnishedGold() : MutedStone(), EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right);
	}

	Rect(914.f, 92.f, 302.f, 474.f, InkRecessed(0.74f));
	if (Choices.IsValidIndex(SandboxSelection))
	{
		const auto& Selected = Choices[SandboxSelection];
		const auto Rarity = Selected.Relic ? Selected.Relic->Rarity : Selected.Item->Rarity;
		const auto Tint = GetRichRarityColor(Rarity);
		const FString Desc = (Selected.Relic ? Selected.Relic->Description : Selected.Item->Description).ToString();
		const FString SynergyChip = Selected.Relic ? DuckSandbox::TagLine(Selected.Tags) : FString();
		Label(DuckColors::GetRarityName(Rarity).ToUpper(), 934.f, 118.f, 262.f, 14.f, Tint, EDuckTextStyle::BadgeCompact);
		Label(Selected.Name, 934.f, 145.f, 262.f, 21.f, ParchmentIvory(), EDuckTextStyle::SectionHeader);
		float DescStartY = 188.f;
		float DescMaxH = 212.f;
		if (!SynergyChip.IsEmpty())
		{
			Rect(934.f, 169.f, 262.f, 22.f, AgedGold(0.14f));
			Rect(934.f, 169.f, 3.f, 22.f, BurnishedGold(0.85f));
			Label(SynergyChip, 943.f, 180.f, 248.f, 13.f, BurnishedGold(), EDuckTextStyle::BadgeCompact);
			DescStartY = 207.f;
			DescMaxH = 192.f;
		}
		auto Lines = WrapStyledText(Desc, 262.f * S, EDuckTextStyle::BodyReadable, 15.f * S / CachedUiScale);
		const int32 DetailsStart = Lines.Num();
		const TArray<FString> Details = GetDetailLines(nullptr, Selected.Relic, Selected.Item);
		const bool bDetails = !Details.IsEmpty() && WantsDetails();
		if (bDetails)
		{
			for (const FString& Line : Details) Lines.Append(WrapStyledText(Line, 262.f * S, EDuckTextStyle::BodyReadable, 15.f * S / CachedUiScale));
		}
		else if (!Details.IsEmpty()) Lines.Add(TEXT("Hold ALT for damage details"));
		const float LineH = FMath::Min(23.f, DescMaxH / FMath::Max(1, Lines.Num()));
		for (int32 I = 0; I < Lines.Num(); ++I)
			Label(Lines[I], 934.f, DescStartY + I * LineH, 262.f, FMath::Min(15.f, LineH * 0.72f),
				I < DetailsStart ? ParchmentIvory(0.95f) : bDetails ? BurnishedGold() : MutedStone());
	}
	else
	{
		Label(bGear ? TEXT("NO GEAR SELECTED") : TEXT("NO RELIC SELECTED"),
			934.f, 118.f, 262.f, 14.f, MutedStone(), EDuckTextStyle::BadgeCompact);
		const FString EmptyHint = bGear
			? TEXT("Clear the search box to inspect and equip weapons or active items.")
			: TEXT("Adjust checked synergy tags, switch Any / All, or clear the search to inspect relics.");
		const auto Lines = WrapStyledText(EmptyHint, 262.f * S, EDuckTextStyle::BodyReadable, 14.5f * S / CachedUiScale);
		for (int32 I = 0; I < Lines.Num(); ++I)
			Label(Lines[I], 934.f, 152.f + I * 21.f, 262.f, 14.5f, MutedStone(0.95f));
	}
	DrawInkRule(X + 934.f * S, Y + 412.f * S, 262.f * S, AgedGold(0.68f));
	{
		const FDuckSynergyProfile Profile = Relics->GetSynergyProfile();
		const bool bHasTriggers = Profile.HasAnyTrigger();
		const bool bHasModifiers = Profile.HasAnyModifier();

		const FString HeaderText = bHasModifiers || bHasTriggers
			? PrimarySynergyHint(Profile, PS, PC) : FString(TEXT("Try an attack modifier"));
		const FLinearColor HeaderColor = bHasModifiers ? CelestialAzure() : BurnishedGold();
		Label(HeaderText, 934.f, 428.f, 262.f, 13.5f, HeaderColor, EDuckTextStyle::BadgeCompact);

		const FString TriggerText = bHasTriggers ? ExtraAttackHints(Profile) :
			bHasModifiers ? TEXT("Strike a foe to apply these effects.") : TEXT("Add Kingfisher Beak to pierce a foe.");

		TArray<FString> ModifierLabels = Profile.GetActiveModifierLabels();
		const FString ModifierText = ModifierLabels.IsEmpty()
			? TEXT("Modifiers apply to ranged shots and relic shots.")
			: FString::Join(ModifierLabels, TEXT(" · "));

		auto DrawWrappedBlock = [&](const FString& Text, float StartY, int32 MaxLines, FLinearColor Color) -> float
		{
			const float BodyPt = 12.f * S / CachedUiScale;
			TArray<FString> Wrapped = WrapStyledText(Text, 262.f * S, EDuckTextStyle::BodyReadable, BodyPt);
			const int32 Count = FMath::Min(Wrapped.Num(), MaxLines);
			if (Wrapped.Num() > MaxLines && Count > 0)
			{
				FString& Last = Wrapped[Count - 1];
				if (Last.Len() > 3)
				{
					Last = Last.Left(Last.Len() - 3).TrimEnd() + TEXT("...");
				}
			}
			for (int32 I = 0; I < Count; ++I)
			{
				Label(Wrapped[I], 934.f, StartY + I * 14.f, 262.f, 12.f, Color, EDuckTextStyle::BodyReadable);
			}
			return StartY + FMath::Max(1, Count) * 14.f;
		};

		const float CurY = DrawWrappedBlock(TriggerText, 446.f, 2, bHasTriggers ? ParchmentIvory() : MutedStone(0.9f));
		DrawWrappedBlock(ModifierText, CurY + 3.f, 3, bHasModifiers ? CelestialAzure() : MutedStone(0.9f));
		Label(FString::Printf(TEXT("%d relics held"), Relics->GetTotalRelicCount()),
			934.f, 550.f, 262.f, 14.f, AgedGold(), EDuckTextStyle::MenuSerif);
	}

	const FString MatchLabel = (Choices.Num() == 1) ? TEXT("1 match") : FString::Printf(TEXT("%d matches"), Choices.Num());
	const FString DefaultHint = bGear
		? FString::Printf(TEXT("%s   ·   Click to equip (weapons change stats and Echoing Armory shots)   ·   Paused"), *MatchLabel)
		: FString::Printf(TEXT("%s   ·   LMB +1  ·  RMB -1   ·   Any/All filters   ·   AP = Attack Power   ·   [+] per extra copy   ·   Paused"), *MatchLabel);
	const FString Hint = PC->SandboxFeedback.IsEmpty() ? DefaultHint : PC->SandboxFeedback;
	Label(Hint, 24.f, 591.f, 1192.f, 14.f, PC->SandboxFeedback.IsEmpty() ? MutedStone() : BurnishedGold());
	if (Button(24.f, 614.f, 156.f, TEXT("Main menu"))) PC->ServerReturnToMainMenu();
	if (Button(190.f, 614.f, 162.f, TEXT("Clear relics"))) PC->ClearSandboxRelics();
	if (Button(362.f, 614.f, 170.f, TEXT("Reset combat"))) PC->ResetSandboxCombat();
	if (Button(542.f, 614.f, 254.f, PC->bSandboxImmortal ? TEXT("Death protection ON") : TEXT("Death protection OFF"), PC->bSandboxImmortal))
		PC->bSandboxImmortal = !PC->bSandboxImmortal;
	if (Button(806.f, 614.f, 196.f, TEXT("Spawn pack"))) PC->SpawnSandboxPack();
	if (Button(1012.f, 614.f, 204.f, TEXT("[B]  Resume"), true)) PC->ToggleSandboxPanel();
}

void ADuckHUD::DrawInventoryDashboard(ADuckPlayerState* PS)
{
	if (!PS || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	const ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	const UDuckCharacterClassData* Cls = PS->GetSelectedClass();
	const UDuckAttributeSet* AS = PS->GetDuckAttributeSet();
	const UDuckInventoryComponent* Inv = PS->GetInventoryComponent();
	const UDuckRelicComponent* Rel = PS->GetRelicComponent();
	if (!AS) return;

	// 1040 x 600 ornate design space fitted proportionally above the bottom ability dock
	constexpr float DesignW = 1040.f;
	constexpr float DesignH = 600.f;
	constexpr float MidX = DesignW * 0.5f;
	constexpr float MidY = DesignH * 0.5f;
	const float TopSafe = 18.f;
	const float BottomSafe = GetAbilityDockTopY() - 22.f;
	const float AvailH = FMath::Max(260.f, BottomSafe - TopSafe);
	const float S = FMath::Min3(
		Canvas->ClipX / 1160.f,
		FMath::Min(Canvas->ClipY / 740.f, AvailH / DesignH),
		1.45f);

	const float PanelW = DesignW * S;
	const float PanelH = DesignH * S;
	const float X = (Canvas->ClipX - PanelW) * 0.5f;
	const float Y = TopSafe + (AvailH - PanelH) * 0.5f;
	const float Hairline = FMath::Max(1.f, S);

	float RawMX = 0.f, RawMY = 0.f;
	const bool bHasMouse = PC && PC->GetMousePosition(RawMX, RawMY);
	const float MX = bHasMouse ? (RawMX - X) / S : -9999.f;
	const float MY = bHasMouse ? (RawMY - Y) / S : -9999.f;

	auto Line = [&](float X1, float Y1, float X2, float Y2, FLinearColor Color, float Weight = 1.f)
	{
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
	auto FrameRect = [&](float RX, float RY, float RW, float RH, FLinearColor Color, float Thick = 1.f)
	{
		const float T = FMath::Max(1.f, Thick * Hairline);
		DrawRect(Color, X + RX * S, Y + RY * S, RW * S, T);
		DrawRect(Color, X + RX * S, Y + (RY + RH) * S - T, RW * S, T);
		DrawRect(Color, X + RX * S, Y + RY * S, T, RH * S);
		DrawRect(Color, X + (RX + RW) * S - T, Y + RY * S, T, RH * S);
	};
	auto Inscription = [&](const FString& Text, float TX, float CY, float Size, float MaxW, FLinearColor Color, EDuckTextAlign Align,
		EDuckTextStyle Style = EDuckTextStyle::MenuSerif)
	{
		const float Pt = Size * S / CachedUiScale;
		const FVector2D Extent = MeasureStyledText(Text, Style, Pt);
		if (Extent.X <= 0.f || Extent.Y <= 0.f || MaxW <= 0.f) return;
		const float Fit = FMath::Min3(1.f, MaxW * S / float(Extent.X), 1.9f * Size * S / float(Extent.Y));
		DrawStyledText(Text, Color, X + TX * S, Y + CY * S - Extent.Y * Fit * 0.5f, Style, Align, Pt, Fit);
	};

	// --- Obsidian & Burnished-Gold Outer Frame ---
	DrawRect(InkRecessed(0.50f), X - 5.f * S, Y - 2.f * S, (DesignW + 10.f) * S, (DesignH + 12.f) * S);
	DrawGradientRect(X, Y, PanelW, PanelH, SRGB(31, 29, 25, 0.96f), InkDeep(0.98f));
	if (UTexture2D* Grain = LoadCachedTexture(TEXT("/Game/Duck/Textures/UI/T_UI_ObsidianPanelBg.T_UI_ObsidianPanelBg")))
	{
		DrawTexture(Grain, X, Y, PanelW, PanelH, 0.f, 0.f, 1.f, 1.f, SRGB(245, 224, 191, 0.40f));
	}
	const FLinearColor ClassAccent = Cls ? Cls->PrimaryColor : AgedGold();
	DrawGradientRect(X, Y, PanelW, 92.f * S, WithAlpha(ClassAccent, 0.11f), WithAlpha(ClassAccent, 0.f));
	FrameRect(0.f, 0.f, DesignW, DesignH, AgedGold(0.32f), 1.f);

	// Double hairline gold frame with inlaid corner diamonds
	for (float Side : { -1.f, 1.f })
	{
		const float EdgeX = MidX - Side * (MidX - 11.f);
		const float EdgeY = MidY - Side * (MidY - 11.f);
		Line(EdgeX, 35.f, EdgeX, DesignH - 35.f, AgedGold(0.46f));
		Line(35.f, EdgeY, DesignW - 35.f, EdgeY, AgedGold(0.62f));
		for (float Vertical : { -1.f, 1.f })
		{
			const float CornerY = MidY - Vertical * (MidY - 11.f);
			Line(EdgeX, CornerY + Vertical * 24.f, EdgeX + Side * 24.f, CornerY, AgedGold(0.90f));
			Diamond(EdgeX + Side * 12.f, CornerY + Vertical * 12.f, 6.f, 6.f, BurnishedGold());
		}
	}

	// Top & bottom engraved gold dividers with interlocking central lozenges
	for (float CY : { 88.f, 482.f })
	{
		DrawInkRule(X + 34.f * S, Y + CY * S, (DesignW - 68.f) * S, AgedGold(0.84f), false);
		Diamond(MidX, CY, 17.f, 6.f, AgedGold());
		Diamond(MidX, CY, 5.f, 8.f, BurnishedGold());
	}

	// =========================================================================
	// HEADER BAND (Champion Identity on Left, Run Summary Pills on Right)
	// =========================================================================
	{
		float TitleLeftX = 36.f;
		if (UTexture2D* Portrait = Cls ? GetPortraitForPlayer(PS) : nullptr)
		{
			const float PortSz = 48.f;
			const float PortX = 36.f;
			const float PortY = 25.f;
			DrawRect(InkRecessed(0.96f), X + PortX * S, Y + PortY * S, PortSz * S, PortSz * S);
			DrawTexture(Portrait, X + (PortX + 1.5f) * S, Y + (PortY + 1.5f) * S, (PortSz - 3.f) * S, (PortSz - 3.f) * S, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
			FrameRect(PortX, PortY, PortSz, PortSz, BurnishedGold(0.92f), 1.4f);
			TitleLeftX = 96.f;
		}

		const FString ChampName = Cls ? Cls->DisplayName.ToString().ToUpper() : TEXT("GUARDIAN");
		const FString ChampRole = Cls ? Cls->RoleTitle.ToString().ToUpper() : TEXT("HIGHLANDS RUNNER");
		const FString HeaderTitle = FString::Printf(TEXT("%s  ·  %s"), *ChampName, *ChampRole);
		Inscription(HeaderTitle, TitleLeftX, 41.f, 21.f, 404.f, BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);

		FString SubLine;
		if (GS)
		{
			const int32 Elapsed = FMath::Max(0, FMath::FloorToInt(GS->RunElapsedSeconds));
			SubLine = FString::Printf(TEXT("%s  ·  %02d:%02d  ·  %s"),
				*GS->ActiveThemeName.ToUpper(),
				Elapsed / 60,
				Elapsed % 60,
				*GS->GetThreatTierLabel().ToUpper());
		}
		else
		{
			const FString InvKey = PC ? PC->GetBoundKeyLabel(EDuckBindableAction::Inventory) : TEXT("TAB");
			SubLine = FString::Printf(TEXT("HOLD [%s] TO INSPECT LOADOUT & RELICS"), *InvKey);
		}
		auto* Char = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
		FText Prompt;
		int32 Cost = 0;
		const auto* Chest = Char ? Cast<ADuckLootChest>(Char->FindFocusedInteractable(Prompt, Cost)) : nullptr;
		const auto* Offer = Chest ? Chest->GetStackOffer(Char) : nullptr;
		if (Offer)
		{
			SubLine = FString::Printf(TEXT("[%s] COPY %s · %d GOLD"), *PC->GetBoundKeyLabel(EDuckBindableAction::Interact),
				*Offer->DisplayName.ToString().ToUpper(), Cost);
		}
		Inscription(SubLine, TitleLeftX, 65.f, 13.5f, 404.f, Offer ? BurnishedGold() : MutedStone(0.95f), EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);

		// Right-aligned summary pills: STAGE | THREAT | GOLD | SHARDS | SLAIN
		const int32 StageIdx = GS ? GS->StageIndex : 1;
		const float ThreatVal = GS ? GS->ThreatLevel : 1.0f;
		const float ThreatFrac = FMath::Clamp((ThreatVal - 1.f) / 6.f, 0.08f, 1.f);
		const FLinearColor ThreatTint = FMath::Lerp(SRGB(236, 166, 66, 1.f), CinnabarRed(), ThreatFrac);
		const int32 GoldAmt = Inv ? Inv->Gold : 0;
		const int32 KillsAmt = PS->GetKills();

		struct FSummaryPill
		{
			FString Label;
			FLinearColor Accent;
			float W;
		};
		const TArray<FSummaryPill> Pills = {
			{ FString::Printf(TEXT("STAGE %d"), StageIdx),      BurnishedGold(),          92.f },
			{ FString::Printf(TEXT("THREAT %.1fx"), ThreatVal), ThreatTint,               112.f },
			{ FString::Printf(TEXT("GOLD %d"), GoldAmt),        BurnishedGold(),          98.f },
			{ FString::Printf(TEXT("SLAIN %d"), KillsAmt),      ParchmentIvory(),         90.f }
		};

		const float PillGap = 6.f;
		float TotalPillsW = (Pills.Num() - 1) * PillGap;
		for (const FSummaryPill& P : Pills) TotalPillsW += P.W;

		float CurPillX = (DesignW - 36.f) - TotalPillsW;
		const float PillY = 34.f;
		const float PillH = 34.f;
		for (const FSummaryPill& P : Pills)
		{
			DrawGradientRect(X + CurPillX * S, Y + PillY * S, P.W * S, PillH * S, InkPanel(0.92f), InkRecessed(0.96f));
			DrawRect(WithAlpha(P.Accent, 0.85f), X + CurPillX * S, Y + PillY * S, P.W * S, FMath::Max(1.5f, 1.5f * S));
			FrameRect(CurPillX, PillY, P.W, PillH, AgedGold(0.42f), 1.f);
			Inscription(P.Label, CurPillX + P.W * 0.5f, PillY + PillH * 0.5f + 0.5f, 13.f, P.W - 10.f, P.Accent, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			CurPillX += P.W + PillGap;
		}
	}

	// Vertical hairline divider between Left Column (Loadout & Stats) and Right Column (Relic Vault)
	DrawRect(AgedGold(0.24f), X + 352.f * S, Y + 102.f * S, Hairline, 368.f * S);

	// =========================================================================
	// LEFT COLUMN (~30% WIDTH): LOADOUT & COMBAT STATS
	// =========================================================================
	{
		constexpr float ColX = 36.f;
		constexpr float ColW = 300.f;

		Inscription(TEXT("LOADOUT"), ColX, 108.f, 14.5f, ColW, AgedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);

		// --- Equipped Weapon Card ---
		{
			const float CardY = 122.f;
			const float CardH = 66.f;
			const UDuckItemData* Weapon = Inv ? Inv->EquippedWeapon.Get() : nullptr;
			const int32 UpgradeLvl = Inv ? Inv->WeaponUpgradeLevel : 0;
			const FLinearColor WpnRarity = Weapon ? GetRichRarityColor(Weapon->Rarity) : WeatheredSlate(0.75f);
			const bool bWpnHover = bHasMouse && MX >= ColX && MX <= ColX + ColW && MY >= CardY && MY <= CardY + CardH;

			DrawGradientRect(X + ColX * S, Y + CardY * S, ColW * S, CardH * S,
				bWpnHover ? SRGB(38, 34, 28, 0.94f) : InkPanel(0.86f), InkRecessed(0.94f));
			DrawRect(WpnRarity, X + ColX * S, Y + CardY * S, 3.f * S, CardH * S);
			FrameRect(ColX, CardY, ColW, CardH, bWpnHover ? BurnishedGold() : AgedGold(0.38f), bWpnHover ? 1.5f : 1.f);

			const float IconSz = 50.f;
			DrawItemEmblem(Weapon, X + (ColX + 8.f) * S, Y + (CardY + 8.f) * S, IconSz * S);

			const float InfoX = ColX + 66.f;
			const float InfoW = ColW - 76.f;
			FString WpnTitle = Weapon ? Weapon->DisplayName.ToString() : TEXT("No Weapon Equipped");
			if (Weapon && UpgradeLvl > 0)
			{
				WpnTitle += FString::Printf(TEXT("  +%d"), UpgradeLvl);
			}
			const FString WpnStatLine = Weapon ? BuildWeaponSummaryLine(Weapon, UpgradeLvl) : TEXT("Class armament");

			Inscription(WpnTitle, InfoX, CardY + 22.f, 15.f, InfoW,
				Weapon ? (bWpnHover ? BurnishedGold() : ParchmentIvory()) : WeatheredSlate(),
				EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			Inscription(WpnStatLine, InfoX, CardY + 46.f, 13.f, InfoW,
				Weapon ? AgedGold(0.92f) : WeatheredSlate(0.80f),
				EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);

			if (Weapon)
			{
				FString WpnSub = FString::Printf(TEXT("%s Weapon"), *DuckColors::GetRarityName(Weapon->Rarity));
				if (UpgradeLvl > 0)
				{
					WpnSub += FString::Printf(TEXT("  ·  Forge +%d"), UpgradeLvl);
				}
				FString WpnDesc = Weapon->Description.ToString();
				if (!WpnStatLine.IsEmpty() && WpnDesc != WpnStatLine)
				{
					WpnDesc = WpnDesc.IsEmpty() ? WpnStatLine : (WpnDesc + TEXT("  (") + WpnStatLine + TEXT(")"));
				}
				FDuckHudHoverTarget& T = AddHoverTargetRect(
					X + ColX * S, Y + CardY * S, ColW * S, CardH * S,
					WpnTitle, WpnSub, WpnDesc, WpnRarity);
				T.bInInventoryPanel = true;
			}
		}

		// --- Active Equipment Card ---
		{
			const float CardY = 196.f;
			const float CardH = 66.f;
			const UDuckItemData* Active = Inv ? Inv->ActiveItem.Get() : nullptr;
			const FLinearColor ActRarity = Active ? GetRichRarityColor(Active->Rarity) : WeatheredSlate(0.70f);
			const bool bActHover = bHasMouse && MX >= ColX && MX <= ColX + ColW && MY >= CardY && MY <= CardY + CardH;
			const FString ActiveKey = PC ? PC->GetBoundKeyLabel(EDuckBindableAction::ActiveItem) : TEXT("Q");

			DrawGradientRect(X + ColX * S, Y + CardY * S, ColW * S, CardH * S,
				bActHover ? SRGB(38, 34, 28, 0.94f) : InkPanel(0.86f), InkRecessed(0.94f));
			DrawRect(ActRarity, X + ColX * S, Y + CardY * S, 3.f * S, CardH * S);
			FrameRect(ColX, CardY, ColW, CardH, bActHover ? BurnishedGold() : AgedGold(0.38f), bActHover ? 1.5f : 1.f);

			const float IconSz = 50.f;
			DrawItemEmblem(Active, X + (ColX + 8.f) * S, Y + (CardY + 8.f) * S, IconSz * S);

			// Keycap badge in top-right of Active Equipment card
			const float KeyPillW = FMath::Max(28.f, ActiveKey.Len() * 8.f + 14.f);
			const float KeyPillH = 20.f;
			const float KeyPillX = ColX + ColW - KeyPillW - 8.f;
			const float KeyPillY = CardY + 8.f;
			DrawRect(InkDeep(0.95f), X + KeyPillX * S, Y + KeyPillY * S, KeyPillW * S, KeyPillH * S);
			FrameRect(KeyPillX, KeyPillY, KeyPillW, KeyPillH, Active ? AgedGold(0.90f) : WeatheredSlate(0.60f), 1.f);
			Inscription(ActiveKey, KeyPillX + KeyPillW * 0.5f, KeyPillY + KeyPillH * 0.5f, 12.5f, KeyPillW - 4.f,
				Active ? BurnishedGold() : MutedStone(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);

			const float InfoX = ColX + 66.f;
			const float TitleW = FMath::Max(80.f, (KeyPillX - 8.f) - InfoX);
			const float SubW = ColW - 76.f;
			const FString ActTitle = Active ? Active->DisplayName.ToString() : TEXT("Empty Equipment");
			FString ActLine;
			if (Active)
			{
				const float Rem = Inv ? Inv->GetActiveItemCooldownRemaining() : 0.f;
				const FString CdPart = (Rem > 0.1f)
					? FString::Printf(TEXT("%.0fs rem"), Rem)
					: FString::Printf(TEXT("%.0fs CD"), Active->ActiveCooldown);
				const FString RarityName = DuckColors::GetRarityName(Active->Rarity);
				ActLine = FString::Printf(TEXT("%s  ·  %s  ·  Hover to inspect"), *CdPart, *RarityName);
			}
			else
			{
				ActLine = TEXT("Find equipment in chests & shrines");
			}

			Inscription(ActTitle, InfoX, CardY + 22.f, 15.f, TitleW,
				Active ? (bActHover ? BurnishedGold() : ParchmentIvory()) : WeatheredSlate(),
				EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			Inscription(ActLine, InfoX, CardY + 46.f, 13.f, SubW,
				Active ? MutedStone(0.96f) : WeatheredSlate(0.78f),
				EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);

			if (Active)
			{
				const FString ActSub = FString::Printf(TEXT("[%s]  ·  %s Equipment  ·  %.0fs cooldown"),
					*ActiveKey, *DuckColors::GetRarityName(Active->Rarity), Active->ActiveCooldown);
				FDuckHudHoverTarget& T = AddHoverTargetRect(
					X + ColX * S, Y + CardY * S, ColW * S, CardH * S,
					Active->DisplayName.ToString(), ActSub, BuildItemSummaryLine(Active), ActRarity);
				T.Item = Active;
				T.bInInventoryPanel = true;
			}
		}

		// --- Combat Stats Ledger (2-column, 12 stats) ---
		DrawRect(AgedGold(0.22f), X + ColX * S, Y + 272.f * S, ColW * S, Hairline);
		Inscription(TEXT("COMBAT STATS"), ColX, 288.f, 14.5f, ColW - 76.f, AgedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		Inscription(FString::Printf(TEXT("Lv. %d"), PS->GetRunLevel()), ColX + ColW, 288.f, 14.5f, 70.f, BurnishedGold(), EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);

		// Show the contribution separately. Attack Power itself stays unchanged for damage thresholds.
		FNumberFormattingOptions PowerFormat;
		PowerFormat.SetUseGrouping(false).SetMaximumFractionalDigits(4);
		const float Power = AS->GetAttackPower();
		FString PowerText = FText::AsNumber(Power, &PowerFormat).ToString();
		if (AS->GetDamageBonus() > 0.f)
		{
			PowerText += TEXT(" +") + FText::AsNumber(Power * AS->GetDamageBonus(), &PowerFormat).ToString();
		}

		struct FStatEntry
		{
			FString Label;
			FString Value;
			FLinearColor ValColor;
		};
		const TArray<FStatEntry> Stats = {
			{ TEXT("HP / Bar"),     FString::Printf(TEXT("%.0f / %.0f"), AS->GetMaxHealth(), AS->GetMaxShield()), SRGB(170, 237, 193, 1.f) },
			{ TEXT("Health Regen"), FText::AsNumber(PS->GetHealthRegenPerSecond()).ToString() + TEXT(" HP/s"),    JadeVital() },
			{ TEXT("Attack Power"), PowerText,                                                                    ParchmentIvory() },
			{ TEXT("Damage Bonus"), FText::AsNumber(AS->GetDamageBonus() * 100.f).ToString() + TEXT("%"),         BurnishedGold() },
			{ TEXT("Attack Speed"), FString::Printf(TEXT("%.2fx"), AS->GetAttackSpeed()),                         ParchmentIvory() },
			{ TEXT("Crit Chance"),  FString::Printf(TEXT("%.0f%%"), AS->GetCritChance() * 100.f),                 BurnishedGold() },
			{ TEXT("Crit Damage"),  FString::Printf(TEXT("%.2fx"), AS->GetCritMultiplier()),                      BurnishedGold() },
			{ TEXT("Life Steal"),   FString::Printf(TEXT("%.0f%%"), AS->GetLifeSteal() * 100.f),                  JadeVital() },
			{ TEXT("Move Speed"),   FString::Printf(TEXT("%.0f"), AS->GetMoveSpeed()),                            ParchmentIvory() },
			{ TEXT("Cooldown Red"), FString::Printf(TEXT("%.0f%%"), AS->GetCooldownReduction() * 100.f),          SRGB(137, 211, 249, 1.f) },
			{ TEXT("Bonus Jumps"),  FString::Printf(TEXT("+%.0f"), AS->GetBonusJumps()),                          ParchmentIvory() },
			{ TEXT("Gold Mult"),    FString::Printf(TEXT("%.0f%%"), AS->GetGoldMultiplier() * 100.f),             BurnishedGold() }
		};

		constexpr float StatStartY = 306.f;
		constexpr float StatRowH = 28.f;
		constexpr float SubGap = 16.f;
		constexpr float SubColW = (ColW - SubGap) * 0.5f;
		const int32 RowsPerCol = 6;

		DrawRect(AgedGold(0.16f), X + (ColX + SubColW + SubGap * 0.5f) * S, Y + (StatStartY - 4.f) * S, Hairline, (RowsPerCol * StatRowH) * S);

		for (int32 i = 0; i < Stats.Num(); ++i)
		{
			const int32 SubCol = i / RowsPerCol;
			const int32 Row = i % RowsPerCol;
			const float SX = ColX + SubCol * (SubColW + SubGap);
			const float CY = StatStartY + Row * StatRowH + StatRowH * 0.5f;
			if (Row > 0)
			{
				DrawRect(AgedGold(0.12f), X + SX * S, Y + (StatStartY + Row * StatRowH) * S, SubColW * S, Hairline);
			}
			Inscription(Stats[i].Label, SX, CY, 12.5f, SubColW * 0.55f, MutedStone(0.95f), EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
			Inscription(Stats[i].Value, SX + SubColW, CY, 13.f, SubColW * 0.43f, Stats[i].ValColor, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		}
	}

	// =========================================================================
	// RIGHT COLUMN (~66% WIDTH): RELIC VAULT
	// =========================================================================
	{
		constexpr float VaultX = 368.f;
		constexpr float VaultW = 638.f;
		const int32 NumRelics = Rel ? Rel->Relics.Entries.Num() : 0;

		int32 TotalStacks = 0;
		EDuckRarity HighestRarity = EDuckRarity::Common;
		if (Rel)
		{
			for (const FDuckRelicEntry& E : Rel->Relics.Entries)
			{
				if (!E.Relic) continue;
				TotalStacks += FMath::Max(1, E.StackCount);
				if (static_cast<uint8>(E.Relic->Rarity) > static_cast<uint8>(HighestRarity))
				{
					HighestRarity = E.Relic->Rarity;
				}
			}
		}

		const FLinearColor VaultAccent = (NumRelics > 0) ? GetRichRarityColor(HighestRarity) : AgedGold();
		Inscription(TEXT("RELIC VAULT"), VaultX, 108.f, 15.f, 240.f, BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		const FString RelicCountLabel = (NumRelics > 0)
			? FString::Printf(TEXT("RELICS  (%d unique  ·  %d stacks)"), NumRelics, TotalStacks)
			: TEXT("RELICS  (0 total)");
		Inscription(RelicCountLabel, VaultX + VaultW, 108.f, 13.5f, 340.f, VaultAccent, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);

		constexpr float GridY = 128.f;
		constexpr float GridH = 340.f;

		if (NumRelics == 0)
		{
			const float EmptyH = 120.f;
			const float EmptyY = GridY + (GridH - EmptyH) * 0.5f;
			DrawGradientRect(X + VaultX * S, Y + EmptyY * S, VaultW * S, EmptyH * S, InkPanel(0.45f), InkRecessed(0.65f));
			FrameRect(VaultX, EmptyY, VaultW, EmptyH, AgedGold(0.22f), 1.f);
			Diamond(VaultX + VaultW * 0.5f, EmptyY + 34.f, 10.f, 10.f, AgedGold(0.65f));
			Inscription(TEXT("NO RELICS CLAIMED YET"), VaultX + VaultW * 0.5f, EmptyY + 66.f, 16.f, VaultW - 40.f, AgedGold(0.88f), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
			Inscription(TEXT("Open gilded chests, conquer shrines, and vanquish elites to assemble synergies."),
				VaultX + VaultW * 0.5f, EmptyY + 92.f, 13.5f, VaultW - 48.f, MutedStone(0.88f), EDuckTextAlign::Center, EDuckTextStyle::BodyReadable);
		}
		else
		{
			// Full 64x64 ornate tiles for up to 32 unique relics; shrink smoothly only on huge endless runs
			float TileSz = 64.f;
			float TileGap = 14.f;
			int32 Cols = FMath::Max(1, FMath::FloorToInt((VaultW + TileGap) / (TileSz + TileGap)));
			while (TileSz > 36.f && FMath::DivideAndRoundUp(NumRelics, Cols) * (TileSz + TileGap) - TileGap > GridH)
			{
				TileSz -= 4.f;
				TileGap = FMath::Max(8.f, TileGap - 1.f);
				Cols = FMath::Max(1, FMath::FloorToInt((VaultW + TileGap) / (TileSz + TileGap)));
			}

			const float RowW = Cols * TileSz + (Cols - 1) * TileGap;
			const float GridStartX = VaultX + (VaultW - RowW) * 0.5f;

			for (int32 i = 0; i < NumRelics; ++i)
			{
				const FDuckRelicEntry& Entry = Rel->Relics.Entries[i];
				if (!Entry.Relic) continue;

				const float IX = GridStartX + (i % Cols) * (TileSz + TileGap);
				const float IY = GridY + (i / Cols) * (TileSz + TileGap);
				const bool bHovered = bHasMouse && MX >= IX && MX <= IX + TileSz && MY >= IY && MY <= IY + TileSz;
				const FLinearColor RarityCol = GetRichRarityColor(Entry.Relic->Rarity);

				// Subtle warm hover glow behind tile
				if (bHovered)
				{
					DrawRect(WithAlpha(BurnishedGold(), 0.20f), X + (IX - 4.f) * S, Y + (IY - 4.f) * S, (TileSz + 8.f) * S, (TileSz + 8.f) * S);
				}

				DrawRelicIconOrEmblem(Entry.Relic, X + IX * S, Y + IY * S, TileSz * S);

				if (bHovered)
				{
					FrameRect(IX - 2.f, IY - 2.f, TileSz + 4.f, TileSz + 4.f, BurnishedGold(), 2.f);
				}

				// Crisp gold-bordered stack count badge (xN) in bottom-right corner
				FString Sub = FString::Printf(TEXT("%s Relic"), *DuckColors::GetRarityName(Entry.Relic->Rarity));
				if (Entry.StackCount > 1)
				{
					const FString StackStr = FString::Printf(TEXT("x%d"), Entry.StackCount);
					const float BadgeH = FMath::Clamp(TileSz * 0.31f, 16.f, 20.f);
					const float BadgeW = FMath::Max(BadgeH + 4.f, StackStr.Len() * 8.f + 10.f);
					const float BX = IX + TileSz - BadgeW - 2.f;
					const float BY = IY + TileSz - BadgeH - 2.f;
					DrawRect(InkDeep(0.96f), X + BX * S, Y + BY * S, BadgeW * S, BadgeH * S);
					FrameRect(BX, BY, BadgeW, BadgeH, bHovered ? BurnishedGold() : AgedGold(0.92f), 1.1f);
					Inscription(StackStr, BX + BadgeW * 0.5f, BY + BadgeH * 0.5f, 12.5f, BadgeW - 4.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
					Sub += FString::Printf(TEXT("  ·  x%d stacks"), Entry.StackCount);
				}

				FDuckHudHoverTarget& Target = AddHoverTargetRect(
					X + IX * S, Y + IY * S, TileSz * S, TileSz * S,
					Entry.Relic->DisplayName.ToString(),
					Sub,
					Entry.Relic->Description.ToString(),
					RarityCol);
				Target.Relic = Entry.Relic;
				Target.Panel = FBox2D(FVector2D(X, Y), FVector2D(X + PanelW, Y + PanelH));
				Target.bInInventoryPanel = true;
			}
		}
	}

	// =========================================================================
	// BOTTOM ENGRAVED DETAIL INSPECTION BANNER (RELICS, EQUIPMENT & ABILITIES)
	// =========================================================================
	{
		constexpr float InspX = 34.f;
		constexpr float InspBottom = 578.f;
		constexpr float InspW = DesignW - 68.f;
		float InspH = 84.f;

		const FDuckHudHoverTarget* InspTarget = nullptr;
		if (bHasMouse)
		{
			const FVector2D ScreenMouse(RawMX, RawMY);
			InspTarget = HoverTargets.FindByPredicate([&ScreenMouse](const FDuckHudHoverTarget& T) { return T.Rect.IsInside(ScreenMouse); });
		}

		const float DescSizeDesign = 14.f;
		const float DescPt = FMath::Max(13.f, DescSizeDesign * S) / CachedUiScale;
		TArray<FString> Lines;
		int32 DetailsStart = 0;
		bool bDetails = false;
		bool bDetailsHint = false;
		if (InspTarget)
		{
			Lines = WrapStyledText(InspTarget->Description, (InspW - 32.f) * S, EDuckTextStyle::BodyReadable, DescPt);
			if (Lines.Num() > 3) Lines.SetNum(3);
			DetailsStart = Lines.Num();
			// Dock icons have their own tooltip for this.
			const TArray<FString> Details = InspTarget->bInInventoryPanel ? GetDetailLines(InspTarget->Ability, InspTarget->Relic, InspTarget->Item) : TArray<FString>();
			bDetails = !Details.IsEmpty() && WantsDetails();
			bDetailsHint = !Details.IsEmpty() && !bDetails;
			if (bDetails)
			{
				Lines.Append(WrapStyledText(FString::Join(Details, TEXT("   ·   ")), (InspW - 32.f) * S, EDuckTextStyle::BodyReadable, DescPt));
				// Grow upwards over the relics.
				InspH = FMath::Max(InspH, 58.f + Lines.Num() * 17.f);
			}
		}
		const float InspY = InspBottom - InspH;

		const FLinearColor Accent = InspTarget ? InspTarget->Color : AgedGold(0.42f);
		if (bDetails) DrawRect(InkDeep(0.97f), X + InspX * S, Y + InspY * S, InspW * S, InspH * S);
		DrawGradientRect(X + InspX * S, Y + InspY * S, InspW * S, InspH * S, InkPanel(0.76f), InkRecessed(0.92f));
		DrawRect(Accent, X + InspX * S, Y + InspY * S, 3.f * S, InspH * S);
		FrameRect(InspX, InspY, InspW, InspH, InspTarget ? WithAlpha(Accent, 0.72f) : AgedGold(0.26f), 1.f);

		if (InspTarget)
		{
			const float TextL = InspX + 16.f;
			const float TextR = InspX + InspW - 16.f;
			const float TextW = TextR - TextL;

			Inscription(InspTarget->Title, TextL, InspY + 18.f, 18.f, TextW * 0.56f, ParchmentIvory(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			Inscription(bDetailsHint ? InspTarget->Subtitle + TEXT("  ·  Hold ALT for damage details") : InspTarget->Subtitle, TextR, InspY + 18.f, 13.5f, TextW * 0.42f, Accent, EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
			DrawRect(WithAlpha(Accent, 0.28f), X + TextL * S, Y + (InspY + 32.f) * S, TextW * S, Hairline);

			const float LineStepDesign = bDetails ? 17.f : (Lines.Num() <= 2) ? 19.f : 15.f;
			for (int32 i = 0; i < Lines.Num(); ++i)
			{
				Inscription(Lines[i], TextL, InspY + 46.f + i * LineStepDesign, DescSizeDesign, TextW, i < DetailsStart ? ParchmentIvory(0.92f) : BurnishedGold(), EDuckTextAlign::Left, EDuckTextStyle::BodyReadable);
			}
		}
		else
		{
			const float CenterY = InspY + InspH * 0.5f;
			const FDuckSynergyProfile Profile = Rel ? Rel->GetSynergyProfile() : FDuckSynergyProfile{};
			const bool bHasTriggers = Profile.HasAnyTrigger();
			const bool bHasModifiers = Profile.HasAnyModifier();
			if (bHasTriggers || bHasModifiers)
			{
				const float TextL = InspX + 16.f;
				const float TextR = InspX + InspW - 16.f;
				const float TextW = TextR - TextL;

				TArray<FString> ModifierLabels = Profile.GetActiveModifierLabels();

				const FString TopLeft = PrimarySynergyHint(Profile, PS, PC);
				const FLinearColor HeaderCol = (bHasTriggers && bHasModifiers) ? CelestialAzure() : BurnishedGold();

				Inscription(TopLeft, TextL, InspY + 20.f, 15.f, TextW, HeaderCol, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
				DrawRect(WithAlpha(HeaderCol, 0.24f), X + TextL * S, Y + (InspY + 32.f) * S, TextW * S, Hairline);

				const FString MidLine = ModifierLabels.IsEmpty()
					? FString(TEXT("Modifiers apply to ranged shots and relic shots."))
					: FString::Join(ModifierLabels, TEXT(" · "));
				Inscription(MidLine, TextL, InspY + 44.f, 13.f, TextW, ParchmentIvory(0.92f), EDuckTextAlign::Left, EDuckTextStyle::BodyReadable);

				const FString Actions = bHasTriggers ? ExtraAttackHints(Profile) : FString(TEXT("Strike a foe to apply these effects."));
				Inscription(Actions, TextL, InspY + 66.f, 13.f, TextW, ParchmentIvory(0.92f), EDuckTextAlign::Left, EDuckTextStyle::BodyReadable);
			}
			else
			{
				Diamond(MidX - 284.f, CenterY, 5.f, 4.f, AgedGold(0.55f));
				Diamond(MidX + 284.f, CenterY, 5.f, 4.f, AgedGold(0.55f));
				Inscription(TEXT("Hover any relic, equipment, or ability to inspect details"),
					MidX, CenterY, 15.f, InspW - 60.f, MutedStone(0.88f), EDuckTextAlign::Center, EDuckTextStyle::MenuSerif);
			}
		}
	}
}

FDuckHudHoverTarget& ADuckHUD::AddHoverTarget(float X, float Y, float Size, const FString& Title, const FString& Subtitle, const FString& Description, FLinearColor Color)
{
	return AddHoverTargetRect(X, Y, Size, Size, Title, Subtitle, Description, Color);
}

FDuckHudHoverTarget& ADuckHUD::AddHoverTargetRect(float X, float Y, float W, float H, const FString& Title, const FString& Subtitle, const FString& Description, FLinearColor Color)
{
	FDuckHudHoverTarget& Target = HoverTargets.AddDefaulted_GetRef();
	Target.Rect = FBox2D(FVector2D(X, Y), FVector2D(X + W, Y + H));
	Target.Title = Title;
	Target.Subtitle = Subtitle;
	Target.Description = Description;
	Target.Color = Color;
	return Target;
}

bool ADuckHUD::WantsDetails() const
{
	const auto* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	return PC && PC->WantsDetails();
}

TArray<FString> ADuckHUD::GetDetailLines(const UDuckGameplayAbility* Ability, const UDuckRelicData* Relic, const UDuckItemData* Item) const
{
	const auto* PC = GetOwningPlayerController();
	const auto* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	return Ability ? DuckDetails::ForAbility(Ability, PS) : Relic ? DuckDetails::ForRelic(Relic, PS) : DuckDetails::ForItem(Item, PS);
}

void ADuckHUD::DrawHoverTooltip()
{
	const APlayerController* PC = GetOwningPlayerController();
	float MX = 0.f, MY = 0.f;
	if (!PC || !PC->GetMousePosition(MX, MY)) return;

	const FVector2D Mouse(MX, MY);
	const FDuckHudHoverTarget* Target = HoverTargets.FindByPredicate([&Mouse](const FDuckHudHoverTarget& T) { return T.Rect.IsInside(Mouse); });
	if (!Target || Target->bInInventoryPanel) return;

	const float Pad = 12.f;
	const float MaxTextW = 340.f;
	const float LineH = 20.f;

	auto Lines = WrapStyledText(Target->Description, MaxTextW, EDuckTextStyle::BodyReadable, 14.f);
	const int32 DetailsStart = Lines.Num();
	const TArray<FString> Details = GetDetailLines(Target->Ability, Target->Relic, Target->Item);
	const bool bDetails = !Details.IsEmpty() && WantsDetails();
	if (bDetails)
	{
		for (const FString& Line : Details) Lines.Append(WrapStyledText(Line, MaxTextW, EDuckTextStyle::BodyReadable, 14.f));
	}
	else if (!Details.IsEmpty()) Lines.Add(TEXT("Hold ALT for damage details"));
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
		DrawStyledText(Lines[i], i < DetailsStart ? MutedStone(1.f) : bDetails ? BurnishedGold() : AgedGold(0.8f), X + Pad, Y + Pad + 48.f + i * LineH, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 14.f);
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

	const ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const FString CloseKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::ClassMenu) : TEXT("C");
	DrawPillBadge(
		X + ModalW - 124.f, Y + 19.f, 104.f, 32.f,
		FString::Printf(TEXT("[%s] CLOSE"), *CloseKey),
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
		if (UTexture2D* PortTex = GetEquippedPortrait(C))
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

		// Ability kit
		float AbY = StatY + 48.f;
		DrawInkRule(CX + 12.f, AbY, CardW - 24.f, AgedGold(0.45f), false);
		AbY += 10.f;

		struct FClassAbSlot
		{
			TSubclassOf<UDuckGameplayAbility> Cls;
			FString Key;
		};
		const TArray<FClassAbSlot> Kit = {
			{ C->PrimaryAbility,   DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Primary)   : TEXT("LMB") },
			{ C->SecondaryAbility, DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Secondary) : TEXT("RMB") },
			{ C->UtilityAbility,   DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Dash)      : TEXT("SHIFT") },
			{ C->SpecialAbility,   DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Special)   : TEXT("R") },
			{ C->SignatureAbility, DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Signature) : TEXT("F") }
		};

		const float BtnH = 34.f;
		const float BtnY = CardY + CardH - BtnH - 12.f;
		const float KitAvailH = FMath::Max(160.f, (BtnY - 10.f) - AbY);
		const float KitRowH = FMath::Clamp(KitAvailH / Kit.Num(), 32.f, 58.f);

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
				DrawFittedText(FString::Printf(TEXT("[%s] %s"), *Kit[k].Key, *CDO->AbilityDisplayName.ToString()), ParchmentIvory(1.f), TextX, KY + 3.f, TextW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
				if (RowBoxH >= 35.f) DrawFittedText(GetAbilityShortTag(CDO), MutedStone(0.95f), TextX, KY + 20.f, TextW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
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

	static const FString Labels[] = { TEXT("PLAY"), TEXT("CO-OP"), TEXT("COLLECTION"), TEXT("OPTIONS"), TEXT("QUIT") };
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
				case 1: PC->OpenMultiplayer(); break;
				case 2: PC->OpenCollection(); break;
				case 3: PC->OpenOptionsFromMenu(EDuckMenuScreen::MainMenu); break;
				case 4: PC->QuitToDesktop(); break;
				}
				return;
			}
		}
	}

	const auto* Profile = UDuckProfileSubsystem::Get(this);
	const bool bUnseen = Profile && Profile->HasUnseen();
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
		if (Index == 2 && bUnseen)
		{
			// Clear of the focus lozenge
			const float BadgeW = 46.f * FMath::Max(Scale, 0.9f);
			const float BadgeH = 22.f * FMath::Max(Scale, 0.9f);
			const float BadgeX = CenterX + Size.X * 0.5f + 40.f * Scale;
			DrawRect(SRGB(166, 62, 34, 0.96f), BadgeX, MidY - BadgeH * 0.5f, BadgeW, BadgeH);
			DrawCombatLabel(TEXT("NEW"), ParchmentIvory(), BadgeX + BadgeW * 0.5f, MidY, BadgeW - 6.f, 13.f * FMath::Max(Scale, 1.f),
				EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		}
	}

	DrawTitleNotice(CenterX, RuleY + 44.f * Scale, FirstY - 6.f * Scale, HalfWidth * 2.f, Scale);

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

	if (PartyView.bChoosingChampion) DrawChampionBackdrop(Hero, S, PanelX);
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
	const auto* Profile = UDuckProfileSubsystem::Get(this);
	if (const FDuckSkinDef* Worn = Profile ? DuckSkins::Find(Profile->GetEquippedSkin(Hero->ClassId)) : nullptr; Worn && !Worn->IsDefault())
	{
		RoleText = Worn->DisplayName + TEXT("  ·  ") + RoleText;
	}
	if (Hero->BaseBonusJumps >= 1.f)
	{
		RoleText += FString::Printf(TEXT("  ·  +%.0f Air Jump"), Hero->BaseBonusJumps);
	}
	Lettering(RoleText, Mid, 82.f, InnerW, 16.f, Ivory);

	// Reserve the same three lines for lore and for a hovered ability's full effect.
	const TSubclassOf<UDuckGameplayAbility> Kit[] = {
		Hero->PrimaryAbility, Hero->SecondaryAbility, Hero->UtilityAbility, Hero->SpecialAbility, Hero->SignatureAbility
	};
	FString Detail = Hero->Description.ToString();
	const bool bDetails = PC->WantsDetails();
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Kit)); ++I)
	{
		const UDuckGameplayAbility* Ability = Kit[I] ? Kit[I]->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		if (!Ability) continue;
		const float CY = 312.f + 70.f * I;
		const float IconSize = 60.f;
		const float IconY = CY - IconSize * 0.5f;
		const bool bHover = Hover(Left - 6.f, CY - 35.f, InnerW + 12.f, 70.f);
		if (bHover)
		{
			Detail = Ability->GetFormattedDescription().ToString();
			DrawHorizontalFadeRect((Left - 6.f) * S, (CY - 34.f) * S, (InnerW + 12.f) * S, 68.f * S, AgedGold(0.19f), AgedGold(0.02f));
		}
		DrawRect(InkRecessed(), Left * S, IconY * S, IconSize * S, IconSize * S);
		DrawAbilityEmblem(Ability, Left * S, IconY * S, IconSize * S);
		Frame(Left - 1.f, IconY - 1.f, IconSize + 2.f, IconSize + 2.f, bHover ? Gold : Edge);
		const float TextX = Left + IconSize + 15.f;
		const float TextW = Right - TextX - 66.f;
		Lettering(Ability->AbilityDisplayName.ToString(), TextX, CY - 14.f, TextW, 18.f, bHover ? Gold : Ivory,
			EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		Lettering(bDetails ? Ability->GetProcText() : GetAbilityShortTag(Ability), TextX, CY + 14.f, bDetails ? Right - TextX : TextW, 14.f,
			bDetails ? Gold : Parchment, EDuckTextAlign::Left);
		const EDuckBindableAction KitActions[] = {
			EDuckBindableAction::Primary, EDuckBindableAction::Secondary, EDuckBindableAction::Dash, EDuckBindableAction::Special, EDuckBindableAction::Signature
		};
		static_assert(UE_ARRAY_COUNT(KitActions) == UE_ARRAY_COUNT(Kit));
		const FString BoundKey = PC->GetBoundKeyLabel(KitActions[I]);
		Lettering(BoundKey, Right, CY - 14.f, 60.f, 14.f, Gold, EDuckTextAlign::Right);
		if (Ability->BaseCooldown >= 1.f && !bDetails)
		{
			Lettering(FString::Printf(TEXT("%.1fs"), Ability->BaseCooldown), Right, CY + 14.f, 60.f, 14.f, Parchment, EDuckTextAlign::Right);
		}
		if (I > 0)
		{
			DrawRect(AgedGold(0.18f), TextX * S, (CY - 35.f) * S, (Right - TextX) * S, Hairline);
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

	Lettering(bDetails ? TEXT("PROC COEFFICIENTS") : TEXT("ABILITIES  ·  HOLD ALT"), Mid, 258.f, 156.f, 14.f, Gold);
	DrawHorizontalFadeRect(Left * S, 258.f * S, (InnerW * 0.5f - 82.f) * S, Hairline, AgedGold(0.f), AgedGold(0.8f));
	DrawHorizontalFadeRect((Mid + 82.f) * S, 258.f * S, (InnerW * 0.5f - 82.f) * S, Hairline, AgedGold(0.8f), AgedGold(0.f));

	Divider(Left, 632.f, InnerW);
	if (PartyView.bInParty)
	{
		if (DrawPartyLobby(PC, S, PanelX, Left, Right)) return;
	}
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
	if (!PartyView.bInParty)
	{
		if (Action(Left, InnerW * 0.21f, TEXT("BACK"), false))
		{
			PC->OpenMainMenu();
			return;
		}
		if (Action(Left + InnerW * 0.22f, InnerW * 0.39f, TEXT("[B] SANDBOX"), false))
		{
			PC->EmbarkSandbox();
			return;
		}
		const float EmbarkW = InnerW * 0.38f;
		if (Action(Right - EmbarkW, EmbarkW, TEXT("EMBARK"), true))
		{
			PC->EmbarkSelectedClass();
			return;
		}
	}

	DrawSkinPicker(PC, Hero, S, PanelX);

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
		if (UTexture2D* Portrait = GetEquippedPortrait(Candidate))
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

	// Keep the engraving, tabs, sliders, keybind grid and hit areas together in an 820 x 660 design space.
	constexpr float PanelW = 820.f;
	constexpr float PanelH = 660.f;
	constexpr float MidX = PanelW * 0.5f;
	constexpr float MidY = PanelH * 0.5f;
	constexpr float ActionY = 620.f;
	const float S = FMath::Min3(Canvas->ClipX / 900.f, Canvas->ClipY / 740.f, 2.0f);
	const float X = (Canvas->ClipX - PanelW * S) * 0.5f;
	const float Y = (Canvas->ClipY - PanelH * S) * 0.5f;
	const float Hairline = FMath::Max(1.f, S);
	float MX = 0.f, MY = 0.f;
	const bool bHasMouse = PC->GetMousePosition(MX, MY);
	MX = (MX - X) / S;
	MY = (MY - Y) / S;
	// While awaiting a keybind capture, suppress HUD button clicks so binding LMB never activates menu buttons.
	const bool bClick = !PC->bAwaitingRebind && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const float RealTime = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;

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
	auto FrameRect = [&](float RX, float RY, float RW, float RH, FLinearColor Color, float Thick = 1.f)
	{
		const float T = FMath::Max(1.f, Thick * Hairline);
		DrawRect(Color, X + RX * S, Y + RY * S, RW * S, T);
		DrawRect(Color, X + RX * S, Y + (RY + RH) * S - T, RW * S, T);
		DrawRect(Color, X + RX * S, Y + RY * S, T, RH * S);
		DrawRect(Color, X + (RX + RW) * S - T, Y + RY * S, T, RH * S);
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

	DrawEngravedPanel(X, Y, S, PanelW, PanelH);

	// Header Title + Solo Pause / Live Co-op Status Crest
	const bool bIsSoloPaused = PC->IsSoloPaused();
	const bool bInGameplay = (PC->OptionsReturnScreen == EDuckMenuScreen::None);
	const bool bShowStatusCrest = bIsSoloPaused || bInGameplay;
	Inscription(TEXT("O P T I O N S"), MidX, bShowStatusCrest ? 44.f : 56.f, 29.f, 560.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);

	if (bShowStatusCrest)
	{
		const FString CrestLabel = bIsSoloPaused ? TEXT("P A U S E D") : TEXT("L I V E   C O - O P");
		const FLinearColor CrestCol = bIsSoloPaused ? BurnishedGold() : SRGB(148, 214, 248, 1.f);
		const float CrestW = bIsSoloPaused ? 156.f : 188.f;
		const float CrestH = 22.f;
		const float CrestX = MidX - CrestW * 0.5f;
		const float CrestY = 63.f;
		DrawGradientRect(X + CrestX * S, Y + CrestY * S, CrestW * S, CrestH * S, WithAlpha(CrestCol, 0.16f), WithAlpha(CrestCol, 0.04f));
		FrameRect(CrestX, CrestY, CrestW, CrestH, WithAlpha(CrestCol, 0.78f), 1.f);
		Diamond(CrestX - 10.f, CrestY + CrestH * 0.5f, 4.f, 4.f, CrestCol);
		Diamond(CrestX + CrestW + 10.f, CrestY + CrestH * 0.5f, 4.f, 4.f, CrestCol);
		Inscription(CrestLabel, MidX, CrestY + CrestH * 0.5f, 13.f, CrestW - 14.f, CrestCol, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	}

	for (float CY : { 96.f, 582.f })
	{
		DrawInkRule(X + 36.f * S, Y + CY * S, (PanelW - 72.f) * S, AgedGold(0.82f), false);
		Diamond(MidX, CY, 17.f, 6.f, AgedGold());
		Diamond(MidX, CY, 5.f, 8.f, BurnishedGold());
	}

	// --- Engraved Tab Navigation Bar (GENERAL & AUDIO  |  CONTROLS & KEYBINDS) ---
	const int32 ActiveTab = (PC->ActiveOptionsTab == 1) ? 1 : 0;
	{
		constexpr float TabY = 108.f;
		constexpr float TabH = 36.f;
		constexpr float TabGap = 18.f;
		constexpr float TabW = 345.f;
		constexpr float Tab0X = MidX - TabGap * 0.5f - TabW;
		constexpr float Tab1X = MidX + TabGap * 0.5f;

		auto DrawTab = [&](int32 TabIdx, float TX, const TCHAR* Label)
		{
			const bool bSelected = (ActiveTab == TabIdx);
			const bool bHover = bHasMouse && !PC->bAwaitingRebind && MX >= TX && MX <= TX + TabW && MY >= TabY && MY <= TabY + TabH;
			if (bSelected)
			{
				DrawGradientRect(X + TX * S, Y + TabY * S, TabW * S, TabH * S, AgedGold(0.05f), AgedGold(0.22f));
				FrameRect(TX, TabY, TabW, TabH, BurnishedGold(0.92f), 1.2f);
				DrawRect(BurnishedGold(), X + TX * S, Y + (TabY + TabH - 2.f) * S, TabW * S, 2.f * Hairline);
			}
			else
			{
				DrawGradientRect(X + TX * S, Y + TabY * S, TabW * S, TabH * S,
					bHover ? AgedGold(0.11f) : InkRecessed(0.72f), InkRecessed(0.86f));
				FrameRect(TX, TabY, TabW, TabH, bHover ? AgedGold(0.75f) : AgedGold(0.30f), 1.f);
			}
			const float CX = TX + TabW * 0.5f;
			const float CY = TabY + TabH * 0.5f;
			if (bSelected || bHover)
			{
				Diamond(TX + 18.f, CY, 4.f, 4.f, bSelected ? BurnishedGold() : AgedGold(0.75f));
				Diamond(TX + TabW - 18.f, CY, 4.f, 4.f, bSelected ? BurnishedGold() : AgedGold(0.75f));
			}
			Inscription(Label, CX, CY, 15.f, TabW - 50.f,
				bSelected ? BurnishedGold() : (bHover ? ParchmentIvory() : MutedStone(0.92f)),
				EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);

			if (bHover && bClick && !bSelected)
			{
				PC->ActiveOptionsTab = TabIdx;
				if (PC->bAwaitingRebind)
				{
					PC->CancelRebind();
				}
			}
		};

		DrawTab(0, Tab0X, TEXT("GENERAL & AUDIO"));
		DrawTab(1, Tab1X, TEXT("CONTROLS & KEYBINDS"));
		DrawRect(AgedGold(0.24f), X + 44.f * S, Y + 152.f * S, (PanelW - 88.f) * S, Hairline);
	}

	// =========================================================================
	// TAB 0: GENERAL & AUDIO
	// =========================================================================
	if (PC->ActiveOptionsTab != 1)
	{
		constexpr float LeftArrow = 468.f;
		constexpr float RightArrow = 736.f;
		constexpr float TrackL = LeftArrow + 31.f;
		constexpr float TrackR = RightArrow - 31.f;

		auto DrawRow = [&](const TCHAR* Label, float CY, bool bToggle, bool bCanDecrease, bool bCanIncrease)
		{
			const bool bHover = bHasMouse && FMath::Abs(MY - CY) < 19.5f && MX >= (bToggle ? 44.f : LeftArrow - 22.f) && MX <= RightArrow + 22.f;
			if (bHover)
			{
				DrawHorizontalFadeRect(X + 36.f * S, Y + (CY - 19.f) * S, (PanelW - 72.f) * S, 38.f * S, AgedGold(0.03f), AgedGold(0.16f));
				Diamond(50.f, CY, 4.f, 6.f, BurnishedGold());
			}
			Inscription(Label, 66.f, CY, 17.5f, 260.f, bHover ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Left);
			for (float Side : { -1.f, 1.f })
			{
				const float AX = Side < 0.f ? LeftArrow : RightArrow;
				const bool bEnabled = Side < 0.f ? bCanDecrease : bCanIncrease;
				const bool bLit = bEnabled && bHover && (bToggle || FMath::Abs(MX - AX) <= 22.f);
				const FLinearColor Tint = bLit ? ParchmentIvory() : AgedGold(bEnabled ? 0.94f : 0.28f);
				Line(AX - Side * 4.f, CY - 7.f, AX + Side * 4.f, CY, Tint, bLit ? 2.6f : 1.8f);
				Line(AX - Side * 4.f, CY + 7.f, AX + Side * 4.f, CY, Tint, bLit ? 2.6f : 1.8f);
			}
			return bHover;
		};

		// Clicking the rail snaps to the same increments as the individual arrow presses.
		auto Slider = [&](const TCHAR* Label, float CY, float& Value, float Low, float High, float Step, const FString& Readout)
		{
			const bool bHover = DrawRow(Label, CY, false, Value > Low, Value < High);
			Inscription(Readout, 430.f, CY, 16.5f, 88.f, BurnishedGold(), EDuckTextAlign::Right);
			const float Pos = (Value - Low) / (High - Low);
			const float Pip = FMath::Lerp(TrackL, TrackR, FMath::Clamp(Pos, 0.f, 1.f));
			if (Pip - 6.f > TrackL) Line(TrackL, CY, Pip - 6.f, CY, BurnishedGold(), 2.f);
			if (Pip + 6.f < TrackR) Line(Pip + 6.f, CY, TrackR, CY, AgedGold(0.38f), 1.5f);
			Diamond(Pip, CY, 6.f, 8.f, bHover ? ParchmentIvory() : BurnishedGold());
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
			Inscription(bEnabled ? TEXT("On") : TEXT("Off"), (LeftArrow + RightArrow) * 0.5f, CY, 17.5f, 130.f,
				bEnabled ? BurnishedGold() : ParchmentIvory(0.80f), EDuckTextAlign::Center);
			return bChanged;
		};

		constexpr float FirstRowY = 182.f;
		constexpr float RowStep = 40.f;
		for (int32 Index = 0; Index < 9; ++Index)
		{
			const float RuleY = FirstRowY + 20.f + Index * RowStep;
			DrawRect(AgedGold(0.13f), X + 56.f * S, Y + RuleY * S, (PanelW - 112.f) * S, Hairline);
		}

		bool bSave = false;
		bSave |= Slider(TEXT("Mouse Sensitivity"), FirstRowY + 0.f * RowStep, PC->OptionMouseSensitivity, 0.20f, 1.60f, 0.05f, FString::Printf(TEXT("%.2f"), PC->OptionMouseSensitivity));
		bSave |= Toggle(TEXT("Invert Look"),       FirstRowY + 1.f * RowStep, PC->OptionInvertLook);
		bSave |= Slider(TEXT("Field of View"),     FirstRowY + 2.f * RowStep, PC->OptionFieldOfView, 75.f, 110.f, 5.f, FString::Printf(TEXT("%.0f°"), PC->OptionFieldOfView));
		bSave |= Toggle(TEXT("Motion Blur"),       FirstRowY + 3.f * RowStep, PC->OptionMotionBlur);
		bSave |= Toggle(TEXT("Camera Shake"),      FirstRowY + 4.f * RowStep, PC->OptionCameraShake);
		bSave |= Toggle(TEXT("Damage Numbers"),    FirstRowY + 5.f * RowStep, PC->OptionShowDamageNumbers);

		bool bAudioChanged = false;
		bAudioChanged |= Slider(TEXT("Master Volume"), FirstRowY + 6.f * RowStep, PC->OptionMasterVolume, 0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionMasterVolume * 100.f));
		bAudioChanged |= Slider(TEXT("Music Volume"),  FirstRowY + 7.f * RowStep, PC->OptionMusicVolume,  0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionMusicVolume * 100.f));
		bAudioChanged |= Slider(TEXT("SFX Volume"),    FirstRowY + 8.f * RowStep, PC->OptionSfxVolume,    0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionSfxVolume * 100.f));
		if (bAudioChanged)
		{
			PC->ApplyAudioOptions();
			bSave = true;
		}

		if (bSave) PC->SaveOptions();

		static const TCHAR* QualityNames[] = { TEXT("Custom"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic") };
		const int32 QualityLevel = FMath::Clamp(ADuckPlayerController::GetGraphicsQuality(), -1, 4);
		float Quality = QualityLevel;
		if (Slider(TEXT("Graphics Quality"), FirstRowY + 9.f * RowStep, Quality, 0.f, 3.f, 1.f, QualityNames[QualityLevel + 1]))
		{
			ADuckPlayerController::SetGraphicsQuality(FMath::RoundToInt(Quality));
		}
	}
	// =========================================================================
	// TAB 1: CONTROLS & KEYBINDS (2-COLUMN GRID + GAMEPAD LAYOUT)
	// =========================================================================
	else
	{
		constexpr int32 ActionCount = static_cast<int32>(EDuckBindableAction::MAX);
		const int32 RowsPerCol = FMath::DivideAndRoundUp(ActionCount, 2);

		constexpr float Col0X = 42.f;
		constexpr float Col1X = 424.f;
		constexpr float ColW = 354.f;
		constexpr float HeaderY = 172.f;
		constexpr float FirstRowY = 208.f;
		constexpr float RowStep = 38.f;

		// Center vertical divider between Left (Movement/Utility) and Right (Combat/Menus) columns
		DrawRect(AgedGold(0.24f), X + MidX * S, Y + 164.f * S, Hairline, 366.f * S);

		for (int32 Col = 0; Col < 2; ++Col)
		{
			const float CX = (Col == 0) ? Col0X : Col1X;
			Inscription(TEXT("ACTION"),      CX + 8.f,   HeaderY, 12.5f, 130.f, AgedGold(0.88f), EDuckTextAlign::Left,   EDuckTextStyle::BadgeCompact);
			Inscription(TEXT("KEY / MOUSE"), CX + 196.f, HeaderY, 12.5f, 108.f, AgedGold(0.88f), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			Inscription(TEXT("GAMEPAD"),     CX + 308.f, HeaderY, 12.5f, 84.f,  AgedGold(0.88f), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			DrawRect(AgedGold(0.26f), X + (CX + 4.f) * S, Y + 186.f * S, (ColW - 8.f) * S, Hairline);
		}

		const float Pulse = 0.5f + 0.5f * FMath::Sin(RealTime * 7.5f);

		for (int32 Idx = 0; Idx < ActionCount; ++Idx)
		{
			const EDuckBindableAction Action = static_cast<EDuckBindableAction>(Idx);
			const int32 Col = Idx / RowsPerCol;
			const int32 Row = Idx % RowsPerCol;
			const float CX = (Col == 0) ? Col0X : Col1X;
			const float CY = FirstRowY + Row * RowStep;

			if (Row > 0)
			{
				DrawRect(AgedGold(0.11f), X + (CX + 4.f) * S, Y + (CY - RowStep * 0.5f) * S, (ColW - 8.f) * S, Hairline);
			}

			const float BtnX = CX + 150.f;
			const float BtnW = 112.f;
			const float BtnH = 28.f;
			const float BtnY = CY - BtnH * 0.5f;

			const bool bListening = PC->bAwaitingRebind && (PC->PendingRebindAction == Action);
			const bool bBtnHover = bHasMouse && !PC->bAwaitingRebind && MX >= BtnX && MX <= BtnX + BtnW && MY >= BtnY && MY <= BtnY + BtnH;
			const bool bRowHover = bHasMouse && !PC->bAwaitingRebind && MX >= CX && MX <= CX + ColW && FMath::Abs(MY - CY) < RowStep * 0.5f;

			if (bRowHover || bListening)
			{
				DrawHorizontalFadeRect(X + CX * S, Y + (CY - 18.f) * S, ColW * S, 36.f * S,
					AgedGold(bListening ? 0.16f : 0.04f), AgedGold(bListening ? 0.22f : 0.10f));
			}

			// Action Display Name
			const FString ActionName = ADuckPlayerController::GetBindableActionDisplayName(Action);
			Inscription(ActionName, CX + 8.f, CY, 15.f, 136.f,
				(bListening || bBtnHover) ? BurnishedGold() : ParchmentIvory(),
				EDuckTextAlign::Left, EDuckTextStyle::MenuSerif);

			// Interactive Keyboard/Mouse Keycap Button
			if (bListening)
			{
				DrawGradientRect(X + BtnX * S, Y + BtnY * S, BtnW * S, BtnH * S,
					AgedGold(0.16f + 0.14f * Pulse), AgedGold(0.08f + 0.10f * Pulse));
				FrameRect(BtnX, BtnY, BtnW, BtnH, BurnishedGold(0.80f + 0.20f * Pulse), 1.6f);
				Inscription(TEXT("PRESS KEY..."), BtnX + BtnW * 0.5f, CY, 13.f, BtnW - 10.f,
					ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			}
			else
			{
				DrawGradientRect(X + BtnX * S, Y + BtnY * S, BtnW * S, BtnH * S,
					bBtnHover ? SRGB(44, 38, 28, 0.96f) : InkPanel(0.92f), InkRecessed(0.96f));
				FrameRect(BtnX, BtnY, BtnW, BtnH, bBtnHover ? BurnishedGold() : AgedGold(0.58f), bBtnHover ? 1.5f : 1.f);
				const FString BoundLabel = PC->GetBoundKeyLabel(Action);
				Inscription(BoundLabel, BtnX + BtnW * 0.5f, CY, 13.5f, BtnW - 12.f,
					bBtnHover ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);

				if (bBtnHover && bClick)
				{
					PC->BeginRebind(Action);
				}
			}

			// Gamepad Binding Label pill on the right
			const FString PadLabel = ADuckPlayerController::GetGamepadBindLabel(Action);
			const float PadX = CX + 272.f;
			const float PadW = 74.f;
			const float PadH = 24.f;
			const float PadY = CY - PadH * 0.5f;
			DrawRect(InkRecessed(0.70f), X + PadX * S, Y + PadY * S, PadW * S, PadH * S);
			FrameRect(PadX, PadY, PadW, PadH, WeatheredSlate(0.45f), 1.f);
			Inscription(PadLabel, PadX + PadW * 0.5f, CY, 13.f, PadW - 8.f,
				MutedStone(0.95f), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		}

		// Rebind Hint Strip at the bottom of the Controls tab
		const float HintY = 555.f;
		if (PC->bAwaitingRebind)
		{
			constexpr float BannerW = 590.f;
			constexpr float BannerH = 34.f;
			const float BannerX = MidX - BannerW * 0.5f;
			const float BannerY = HintY - BannerH * 0.5f;
			DrawGradientRect(X + BannerX * S, Y + BannerY * S, BannerW * S, BannerH * S,
				AgedGold(0.14f + 0.08f * Pulse), AgedGold(0.05f + 0.05f * Pulse));
			FrameRect(BannerX, BannerY, BannerW, BannerH, BurnishedGold(0.85f), 1.2f);
			Inscription(TEXT("Press any key or mouse button to bind  ·  Esc to cancel"),
				MidX, HintY, 14.5f, BannerW - 24.f, BurnishedGold(), EDuckTextAlign::Center, EDuckTextStyle::MenuSerif);
		}
		else
		{
			Inscription(TEXT("Click any keycap to rebind  ·  Gamepad layout shown on the right"),
				MidX, HintY, 13.5f, 640.f, MutedStone(0.85f), EDuckTextAlign::Center, EDuckTextStyle::MenuSerif);
		}
	}

	// =========================================================================
	// BOTTOM ACTION BAR (RESET DEFAULTS on Controls tab + RESUME / MAIN MENU / BACK)
	// =========================================================================
	auto Action = [&](const TCHAR* Label, float CX, float HalfW, float Size = 18.f)
	{
		const bool bHover = bHasMouse && !PC->bAwaitingRebind && FMath::Abs(MX - CX) < HalfW && FMath::Abs(MY - ActionY) < 26.f;
		if (bHover)
		{
			DrawGradientRect(X + (CX - HalfW) * S, Y + (ActionY - 22.f) * S, (HalfW * 2.f) * S, 44.f * S, AgedGold(0.01f), AgedGold(0.15f));
		}
		const float DiaOffset = FMath::Max(20.f, HalfW - 14.f);
		for (float Side : { -1.f, 1.f })
		{
			Diamond(CX + Side * DiaOffset, ActionY, 8.f, 4.f, AgedGold(bHover ? 1.f : 0.55f));
		}
		Inscription(Label, CX, ActionY, Size, HalfW * 1.42f, bHover ? BurnishedGold() : ParchmentIvory(), EDuckTextAlign::Center);
		return bHover && bClick;
	};

	const auto GoBack = [PC]()
	{
		// The title never appears while connected, so return to the screen that opened Options.
		if (PC->OptionsReturnScreen == EDuckMenuScreen::CharacterSelect) PC->OpenCharacterSelect();
		else if (PC->OptionsReturnScreen == EDuckMenuScreen::Multiplayer) PC->OpenMultiplayer();
		else PC->OpenMainMenu();
	};

	if (PartyView.bInParty)
	{
		if (IsLeaveArmed(PC))
		{
			Inscription(TEXT("End the game for everyone?"), 60.f, ActionY, 17.f, 320.f, BurnishedGold(), EDuckTextAlign::Left);
			if (Action(TEXT("END GAME"), 502.f, 104.f)) RequestLeaveParty(PC);
			else if (Action(TEXT("CANCEL"), 690.f, 84.f)) DisarmLeave();
			return;
		}
		struct FPartyAction { const TCHAR* Label; TFunction<void()> Run; };
		TArray<FPartyAction, TInlineAllocator<4>> Actions;
		if (ActiveTab == 1) Actions.Add({ TEXT("RESET DEFAULTS"), [PC]() { PC->ResetKeybindsToDefault(); } });
		if (bInGameplay)
		{
			Actions.Add({ TEXT("RESUME"), [PC]() { PC->CloseMenusToGameplay(); } });
			if (PartyView.bHost) Actions.Add({ TEXT("TO LOBBY"), [PC]() { PC->ServerReturnToMainMenu(); } });
		}
		else
		{
			Actions.Add({ TEXT("BACK"), GoBack });
		}
		Actions.Add({ TEXT("LEAVE PARTY"), [this, PC]() { RequestLeaveParty(PC); } });
		const float Cell = (PanelW - 76.f) / Actions.Num();
		for (int32 I = 0; I < Actions.Num(); ++I)
		{
			if (Action(Actions[I].Label, 38.f + Cell * (I + 0.5f), FMath::Min(127.f, Cell * 0.5f - 4.f), Actions.Num() > 3 ? 14.f : 18.f))
			{
				Actions[I].Run();
				return;
			}
		}
	}
	else if (PC->ActiveOptionsTab == 1)
	{
		if (PC->OptionsReturnScreen == EDuckMenuScreen::None)
		{
			if (Action(TEXT("RESET DEFAULTS"), 176.f, 128.f)) PC->ResetKeybindsToDefault();
			if (Action(TEXT("RESUME"),         422.f, 102.f)) PC->CloseMenusToGameplay();
			if (Action(TEXT("MAIN MENU"),      652.f, 108.f)) PC->ServerReturnToMainMenu();
		}
		else
		{
			if (Action(TEXT("RESET DEFAULTS"), 256.f, 126.f)) PC->ResetKeybindsToDefault();
			if (Action(TEXT("BACK"),           564.f, 126.f)) GoBack();
		}
	}
	else
	{
		if (PC->OptionsReturnScreen == EDuckMenuScreen::None)
		{
			if (Action(TEXT("RESUME"),    256.f, 127.f)) PC->CloseMenusToGameplay();
			if (Action(TEXT("MAIN MENU"), 564.f, 127.f)) PC->ServerReturnToMainMenu();
		}
		else if (Action(TEXT("BACK"), MidX, 127.f))
		{
			GoBack();
		}
	}
}
