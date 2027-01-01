#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"
#include "UI/DuckHUDMenuSpace.h"
#include "Core/DuckCampaign.h"
#include "UI/DuckIconPaths.h"
#include "Haven/DuckHaven.h"
#include "Haven/DuckHavenComponent.h"
#include "World/DuckShop.h"
#include "Misc/PackageName.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameState.h"
#include "Stage/DuckStageThemeData.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckProfileSubsystem.h"
#include "Core/DuckSkins.h"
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
#include "World/DuckLootChest.h"
#include "World/DuckEventSites.h"
#include "Enemies/DuckRivalDuck.h"
#include "Enemies/DuckEnemyCharacter.h"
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
		if (Bonus.PrimaryBlast >= 0.005f)                  Parts.Add(FString::Printf(TEXT("+%.0f%% BLAST SIZE"), Bonus.PrimaryBlast * 100.f));
		if (Bonus.HealingBonus >= 0.005f)                  Parts.Add(FString::Printf(TEXT("+%.0f%% HEALING"), Bonus.HealingBonus * 100.f));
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
		return FString::Join(ExtractStatChips(Relic->PassiveStatBonus, 2), TEXT(", "));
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
		return FString::Join(Hints, TEXT(", "));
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
		return FString::Join(Parts, TEXT(", "));
	}

	static FString BuildWeaponSummaryLine(const UDuckItemData* Weapon, int32 UpgradeLevel)
	{
		if (!Weapon) return TEXT("");
		const TArray<FString> Chips = ExtractStatChips(Weapon->GetStatsAtLevel(UpgradeLevel), 3);
		if (Chips.Num() > 0)
		{
			return FString::Join(Chips, TEXT(", "));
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
			return TEXT("Rocket punches, swinging hook, jet dash & comet punch");
		}
		if (IdLower.Contains(TEXT("strider")) || IdLower.Contains(TEXT("ricochet")) || NameLower.Contains(TEXT("strider")) || NameLower.Contains(TEXT("ricochet")))
		{
			return TEXT("Heavy revolver, bouncing glaive, reload roll & deadeye");
		}
		if (IdLower.Contains(TEXT("pyre")) || IdLower.Contains(TEXT("solaris")) || NameLower.Contains(TEXT("pyre")) || NameLower.Contains(TEXT("solaris")))
		{
			return TEXT("Burning stars, black hole well, sun-bolt bounce, hover & starfall");
		}
		if (IdLower.Contains(TEXT("umbra")) || IdLower.Contains(TEXT("vex")) || NameLower.Contains(TEXT("umbra")) || NameLower.Contains(TEXT("vex")))
		{
			return TEXT("One more jump in the air, reave, hunting scythe, teleport & omnislash");
		}
		if (IdLower.Contains(TEXT("verdant")) || IdLower.Contains(TEXT("bramble")) || NameLower.Contains(TEXT("verdant")) || NameLower.Contains(TEXT("bramble")))
		{
			return TEXT("Leeching spores, healing flask, feral leap & team heal");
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
			{UGA_DuckAoEBlast::StaticClass(),            {1,  TEXT("Hold to swing, let go to fly")}},
			{UGA_DuckOverdrivePilebunker::StaticClass(), {2,  TEXT("Jump while holding to dive")}},
			{UGA_DuckLeapSlam::StaticClass(),            {3,  TEXT("Hold, gain speed, let go to fly")}},
			// Row 1 — RICOCHET (Strider)
			{UGA_DuckProjectileAttack::StaticClass(),    {5,  TEXT("Heavy shots, six quick ones after a roll")}},
			{UGA_DuckChronoRail::StaticClass(),          {6,  TEXT("Every bounce hits harder")}},
			{UGA_DuckSmokebombVanish::StaticClass(),     {7,  TEXT("Roll and load six quick rounds for 1 s")}},
			{UGA_DuckDeployTurret::StaticClass(),        {8,  TEXT("Stronger on hurt foes, ready again on a kill")}},
			// Row 2 — SOLARIS (PyreSeer)
			{UGA_DuckFirebolt::StaticClass(),            {10, TEXT("Three stars meet at the crosshair")}},
			{UGA_DuckSolarEruption::StaticClass(),       {11, TEXT("Pulling gravity black hole")}},
			{UGA_DuckIonAscent::StaticClass(),           {12, TEXT("Blast below, bounce up, hold Space to hover")}},
			{UGA_DuckSupernovaRing::StaticClass(),       {13, TEXT("Solar beam, then a rain of stars")}},
			// Row 3 — VEX (UmbraBlade)
			{UGA_DuckShadowFlurry::StaticClass(),        {15, TEXT("Backstep and spin finisher")}},
			{UGA_DuckShadowFan::StaticClass(),           {16, TEXT("Hunts foes on its own")}},
			{UGA_DuckPhantomChainDash::StaticClass(),    {17, TEXT("Teleport to the crosshair, resets on hit")}},
			{UGA_DuckEclipseBlink::StaticClass(),        {18, TEXT("Untouchable flurry of crits")}},
			// Row 4 — BRAMBLE (VerdantWarden)
			{UGA_DuckThornLance::StaticClass(),          {20, TEXT("Seeking spores split across foes")}},
			{UGA_DuckGaleCyclone::StaticClass(),         {21, TEXT("Thrown flask, heals allies and burns foes")}},
			{UGA_DuckFeralSporeLeap::StaticClass(),      {22, TEXT("Predatory acid-slam monster leap")}},
			{UGA_DuckSanctuaryTotem::StaticClass(),      {23, TEXT("Team heal & a plague that jumps")}},
			// Base fallback if UGA_DuckDash is ever queried directly
			{UGA_DuckDash::StaticClass(),                {2,  TEXT("Evade attacks, two charges")}}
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
		? FString::Printf(TEXT("%s relic, now %d"), *DuckColors::GetRarityName(Relic->Rarity), Banner.StackOrQty)
		: FString::Printf(TEXT("%s relic"), *DuckColors::GetRarityName(Relic->Rarity));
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
	Banner.CategoryLabel = FString::Printf(TEXT("Equipment, [%s] to use"), *ActiveKey);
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

	SansFont = LoadObject<UFont>(nullptr, TEXT("/Game/Duck/UI/Fonts/F_DuckSans.F_DuckSans"));
	if (!SansFont) SansFont = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));

	CarvedFace = LoadObject<UObject>(nullptr, TEXT("/Game/Duck/UI/Fonts/Faces/FF_DuckCarved_Bold.FF_DuckCarved_Bold"));
	TextFace = LoadObject<UObject>(nullptr, TEXT("/Game/Duck/UI/Fonts/Faces/FF_DuckSans_Semibold.FF_DuckSans_Semibold"));
	if (CarvedFace && TextFace)
	{
		Lettering = NewObject<UFont>(this);
		Lettering->FontCacheType = EFontCacheType::Runtime;
		TArray<FTypefaceEntry>& Faces = Lettering->GetMutableInternalCompositeFont().DefaultTypeface.Fonts;
		for (const auto& [Name, Face] : { MakeTuple(FName("Carved"), CarvedFace.Get()), MakeTuple(FName("Text"), TextFace.Get()) })
		{
			FTypefaceEntry& Entry = Faces.AddDefaulted_GetRef();
			Entry.Name = Name;
			Entry.Font = FFontData(Face);
		}
	}
}

FSlateFontInfo ADuckHUD::MakeFontInfo(EDuckTextStyle Style, float SizeOverride, float OutlineAlphaScale)
{
	EnsureFontsLoaded();

	float BasePt = 15.f;
	int32 OutlinePx = 1;
	bool bCarved = true;
	bool bBold = true;

	switch (Style)
	{
	case EDuckTextStyle::BannerDisplay: BasePt = 34.f; break;
	case EDuckTextStyle::HeroTitle:     BasePt = 28.f; break;
	case EDuckTextStyle::SectionHeader: BasePt = 20.f; break;
	case EDuckTextStyle::HudNumeric:    BasePt = 18.f; OutlinePx = 2; break;
	case EDuckTextStyle::DamageNormal:  BasePt = 22.f; OutlinePx = 2; break;
	case EDuckTextStyle::DamageCrit:    BasePt = 32.f; OutlinePx = 3; break;
	case EDuckTextStyle::MenuText:      BasePt = 18.f; bCarved = bBold = false; break;
	case EDuckTextStyle::BodyReadable:  BasePt = 15.f; bCarved = bBold = false; break;
	case EDuckTextStyle::BadgeCompact:  BasePt = 13.f; bCarved = false; break;
	}
	UFont* ChosenFont = Lettering && (bCarved || !bBold) ? Lettering : SansFont;
	const FName Typeface = ChosenFont == SansFont ? FName("Bold") : bCarved ? FName("Carved") : FName("Text");

	const float RequestedPt = (SizeOverride > 0.f) ? SizeOverride : BasePt;
	// Hard minimum floor: 13pt so text is always razor-sharp and readable!
	const float ScaledPt = static_cast<float>(FMath::Max(13, FMath::RoundToInt(RequestedPt * CachedUiScale)));

	// A thin dark charcoal edge keeps light lettering readable over bright 3D scenes. Dark ink on amber or ivory needs none.
	FFontOutlineSettings Outline(OutlineAlphaScale > 0.f ? OutlinePx : 0, OutlineInk(0.88f * FMath::Min(OutlineAlphaScale, 1.f)));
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

	const bool bDark = Luminance(Color) < 0.08f;
	const FSlateFontInfo FontInfo = MakeFontInfo(Style, SizeOverride, bDark ? 0.f : Color.A);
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
	if (!bDark)
	{
		TextItem.EnableShadow(FLinearColor(0.02f, 0.015f, 0.03f, 0.55f * Color.A), FVector2D(1.5f, 2.f));
	}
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

void ADuckHUD::DrawNeckRing(float X, float Y, float W, float H, float Alpha)
{
	if (!Canvas || W <= 2.f || H <= 0.5f || Alpha <= 0.004f) return;
	const float RuleH = FMath::Max(2.f, FMath::RoundToFloat(H * 0.65f));
	// Sleek burnished brass rule with a subtle sunlit center glint and a dark carved crease beneath it.
	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	FCanvasUVTri Tri = Item.TriangleList[0];
	Item.TriangleList.Reset();
	auto AddQuad = [&](float QX, float QY, float QW, float QH, const FLinearColor& LeftC, const FLinearColor& RightC)
	{
		const FVector2D TL(QX, QY), TR(QX + QW, QY), BR(QX + QW, QY + QH), BL(QX, QY + QH);
		Tri.V0_Pos = TL; Tri.V0_Color = LeftC;
		Tri.V1_Pos = TR; Tri.V1_Color = RightC;
		Tri.V2_Pos = BR; Tri.V2_Color = RightC;
		Item.TriangleList.Add(Tri);
		Tri.V0_Pos = TL; Tri.V0_Color = LeftC;
		Tri.V1_Pos = BR; Tri.V1_Color = RightC;
		Tri.V2_Pos = BL; Tri.V2_Color = LeftC;
		Item.TriangleList.Add(Tri);
	};
	const FLinearColor EdgeBrass = BrassRule(0.76f * Alpha);
	const FLinearColor MidBrass = FMath::Lerp(BrassRule(0.95f * Alpha), BillLit(0.95f * Alpha), 0.35f);
	const float HalfW = W * 0.5f;
	AddQuad(X, Y, HalfW, RuleH, EdgeBrass, MidBrass);
	AddQuad(X + HalfW, Y, W - HalfW, RuleH, MidBrass, EdgeBrass);
	AddQuad(X, Y + RuleH, W, 1.f, OutlineInk(0.60f * Alpha), OutlineInk(0.60f * Alpha));
	Canvas->DrawItem(Item);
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
// CARVED SLATE & BURNISHED BRASS GEOMETRY PRIMITIVES
// ============================================================================

namespace DuckHudGeom
{
	constexpr float ChamferOffsetFactor = 0.58578644f; // 2 - sqrt(2), exact 45-degree miter offset

	static float ComputeChamfer(const UCanvas* Canvas, float W, float H, float Ratio = 0.16f, float MaxBase = 10.f)
	{
		if (W < 10.f || H < 10.f) return 0.f;
		const float Scale = Canvas ? FMath::Max(1.f, Canvas->ClipY / 900.f) : 1.f;
		return FMath::Clamp(FMath::Min(W, H) * Ratio, 2.5f, MaxBase * Scale);
	}

	struct FOctagon
	{
		FVector2D V[8];
		float Y0 = 0.f;
		float H = 1.f;
		float CT = 0.f;
		float CB = 0.f;
	};

	static FOctagon MakeOctagon(float X, float Y, float W, float H, float TopC, float BotC)
	{
		FOctagon O;
		O.Y0 = Y;
		O.H = FMath::Max(0.001f, H);
		const float HalfW = W * 0.5f;
		float CT = FMath::Clamp(TopC, 0.f, FMath::Min(HalfW, H));
		float CB = FMath::Clamp(BotC, 0.f, FMath::Min(HalfW, H));
		if (CT + CB > H)
		{
			const float K = H / (CT + CB);
			CT *= K;
			CB *= K;
		}
		O.CT = CT;
		O.CB = CB;
		O.V[0] = FVector2D(X + CT,     Y);
		O.V[1] = FVector2D(X + W - CT, Y);
		O.V[2] = FVector2D(X + W,      Y + CT);
		O.V[3] = FVector2D(X + W,      Y + H - CB);
		O.V[4] = FVector2D(X + W - CB, Y + H);
		O.V[5] = FVector2D(X + CB,     Y + H);
		O.V[6] = FVector2D(X,          Y + H - CB);
		O.V[7] = FVector2D(X,          Y + CT);
		return O;
	}

	static FOctagon OffsetOctagon(float X, float Y, float W, float H, float TopC, float BotC, float Delta)
	{
		const float OutW = FMath::Max(0.01f, W + 2.f * Delta);
		const float OutH = FMath::Max(0.01f, H + 2.f * Delta);
		const float OutCT = (TopC > 0.f) ? FMath::Max(0.f, TopC + ChamferOffsetFactor * Delta) : 0.f;
		const float OutCB = (BotC > 0.f) ? FMath::Max(0.f, BotC + ChamferOffsetFactor * Delta) : 0.f;
		return MakeOctagon(X - Delta, Y - Delta, OutW, OutH, OutCT, OutCB);
	}

	static void PushTri(TArray<FCanvasUVTri>& List, const FCanvasUVTri& Proto,
		const FVector2D& P0, const FLinearColor& C0,
		const FVector2D& P1, const FLinearColor& C1,
		const FVector2D& P2, const FLinearColor& C2)
	{
		FCanvasUVTri Tri = Proto;
		Tri.V0_Pos = P0; Tri.V0_Color = C0;
		Tri.V1_Pos = P1; Tri.V1_Color = C1;
		Tri.V2_Pos = P2; Tri.V2_Color = C2;
		List.Add(Tri);
	}

	static void PushQuad(TArray<FCanvasUVTri>& List, const FCanvasUVTri& Proto,
		const FVector2D& P0, const FLinearColor& C0,
		const FVector2D& P1, const FLinearColor& C1,
		const FVector2D& P2, const FLinearColor& C2,
		const FVector2D& P3, const FLinearColor& C3)
	{
		PushTri(List, Proto, P0, C0, P1, C1, P2, C2);
		PushTri(List, Proto, P0, C0, P2, C2, P3, C3);
	}

	static void PushOctagonFill(TArray<FCanvasUVTri>& List, const FCanvasUVTri& Proto,
		const FOctagon& O, const FLinearColor& TopCol, const FLinearColor& BotCol)
	{
		auto ColAt = [&](const FVector2D& P)
		{
			const float T = FMath::Clamp(static_cast<float>(P.Y - O.Y0) / O.H, 0.f, 1.f);
			return FMath::Lerp(TopCol, BotCol, T);
		};
		if (O.CT > 0.01f)
		{
			PushQuad(List, Proto,
				O.V[7], ColAt(O.V[7]),
				O.V[0], ColAt(O.V[0]),
				O.V[1], ColAt(O.V[1]),
				O.V[2], ColAt(O.V[2]));
		}
		if (O.H - O.CT - O.CB > 0.01f)
		{
			PushQuad(List, Proto,
				O.V[7], ColAt(O.V[7]),
				O.V[2], ColAt(O.V[2]),
				O.V[3], ColAt(O.V[3]),
				O.V[6], ColAt(O.V[6]));
		}
		if (O.CB > 0.01f)
		{
			PushQuad(List, Proto,
				O.V[6], ColAt(O.V[6]),
				O.V[3], ColAt(O.V[3]),
				O.V[4], ColAt(O.V[4]),
				O.V[5], ColAt(O.V[5]));
		}
	}

	static void PushOctagonRingUniform(TArray<FCanvasUVTri>& List, const FCanvasUVTri& Proto,
		const FOctagon& Inner, const FOctagon& Outer, const FLinearColor& InnerCol, const FLinearColor& OuterCol)
	{
		for (int32 I = 0; I < 8; ++I)
		{
			const int32 N = (I + 1) & 7;
			if ((Outer.V[N] - Outer.V[I]).SizeSquared() < 0.0004 && (Inner.V[N] - Inner.V[I]).SizeSquared() < 0.0004) continue;
			PushQuad(List, Proto,
				Outer.V[I], OuterCol,
				Outer.V[N], OuterCol,
				Inner.V[N], InnerCol,
				Inner.V[I], InnerCol);
		}
	}

	static void PushOctagonBevelRim(TArray<FCanvasUVTri>& List, const FCanvasUVTri& Proto,
		const FOctagon& Inner, const FOctagon& Outer, const FLinearColor EdgeCols[8], bool bSkipBottom = false)
	{
		for (int32 I = 0; I < 8; ++I)
		{
			if (bSkipBottom && (I == 3 || I == 4 || I == 5)) continue;
			const int32 N = (I + 1) & 7;
			if ((Outer.V[N] - Outer.V[I]).SizeSquared() < 0.0004 && (Inner.V[N] - Inner.V[I]).SizeSquared() < 0.0004) continue;
			const FLinearColor& C = EdgeCols[I];
			PushQuad(List, Proto,
				Outer.V[I], C,
				Outer.V[N], C,
				Inner.V[N], C,
				Inner.V[I], C);
		}
	}

	static void PushHorizontalGradient(UCanvas* Canvas, float X, float Y, float W, float H,
		const FLinearColor& LeftCol, const FLinearColor& RightCol)
	{
		if (!Canvas || W <= 0.f || H <= 0.f) return;
		FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		const FCanvasUVTri Proto = Item.TriangleList[0];
		Item.TriangleList.Reset();
		PushQuad(Item.TriangleList, Proto,
			FVector2D(X, Y), LeftCol,
			FVector2D(X + W, Y), RightCol,
			FVector2D(X + W, Y + H), RightCol,
			FVector2D(X, Y + H), LeftCol);
		Canvas->DrawItem(Item);
	}

	static void DrawBeveledFillRect(TArray<FCanvasUVTri>& List, const FCanvasUVTri& Proto,
		float X, float Y, float W, float H, const FLinearColor& FillColor, float LeftChamfer, float RightChamfer)
	{
		if (W <= 0.5f || H <= 0.5f || FillColor.A <= 0.004f) return;
		const FLinearColor Highlight = FMath::Lerp(FillColor, WithAlpha(FLinearColor::White, FillColor.A), 0.26f);
		const FLinearColor Shade = ScaleRGB(FillColor, 0.72f, FillColor.A);
		const float TopBandH = FMath::Clamp(H * 0.32f, 1.f, H);
		const float MaxC = FMath::Min(W * 0.45f, H * 0.45f);
		const float CL = FMath::Clamp(LeftChamfer, 0.f, MaxC);
		const float CR = FMath::Clamp(RightChamfer, 0.f, MaxC);

		auto ColAt = [&](float PY)
		{
			const float T = FMath::Clamp((PY - Y) / FMath::Max(0.001f, H), 0.f, 1.f);
			return FMath::Lerp(FillColor, Shade, T);
		};

		// 3 vertical strips (left chamfer, center body, right chamfer) with exact vertical shading
		const FVector2D V0(X + CL,     Y);
		const FVector2D V1(X + W - CR, Y);
		const FVector2D V2(X + W,      Y + CR);
		const FVector2D V3(X + W,      Y + H - CR);
		const FVector2D V4(X + W - CR, Y + H);
		const FVector2D V5(X + CL,     Y + H);
		const FVector2D V6(X,          Y + H - CL);
		const FVector2D V7(X,          Y + CL);

		if (CL > 0.01f)
		{
			PushQuad(List, Proto, V7, ColAt(Y + CL), V0, ColAt(Y), V5, ColAt(Y + H), V6, ColAt(Y + H - CL));
		}
		if (W - CL - CR > 0.01f)
		{
			PushQuad(List, Proto, V0, ColAt(Y), V1, ColAt(Y), V4, ColAt(Y + H), V5, ColAt(Y + H));
		}
		if (CR > 0.01f)
		{
			PushQuad(List, Proto, V1, ColAt(Y), V2, ColAt(Y + CR), V3, ColAt(Y + H - CR), V4, ColAt(Y + H));
		}

		// Specular top highlight strip nested strictly inside the left/right chamfers
		const float SpecW = W - CL - CR;
		if (SpecW > 1.f && TopBandH > 0.5f)
		{
			const float BotInsetL = FMath::Max(0.f, CL - TopBandH);
			const float BotInsetR = FMath::Max(0.f, CR - TopBandH);
			PushQuad(List, Proto,
				FVector2D(X + CL, Y), Highlight,
				FVector2D(X + W - CR, Y), Highlight,
				FVector2D(X + W - BotInsetR, Y + TopBandH), FillColor,
				FVector2D(X + BotInsetL, Y + TopBandH), FillColor);
		}
	}

	static void DrawChamferedBoard(
		UCanvas* Canvas,
		float X, float Y, float W, float H,
		FLinearColor Paint,
		float Depth,
		float TopChamfer,
		float BotChamfer,
		bool bDrawShadow,
		bool bHasCustomRim = false,
		FLinearColor CustomRim = FLinearColor::Transparent,
		bool bSkipBottomRim = false,
		float CustomRimThickness = 0.f)
	{
		if (!Canvas || W <= 1.f || H <= 1.f || Paint.A <= 0.004f) return;

		const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
		const float EffDepth = (Depth > 0.f && H > Depth + 3.f) ? Depth : 0.f;
		const float FaceH = H - EffDepth;

		FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		const FCanvasUVTri Proto = Item.TriangleList[0];
		Item.TriangleList.Reset();

		// 1. Soft grounded drop shadow behind the board silhouette
		if (bDrawShadow && Paint.A >= 0.45f && W >= 18.f && FaceH >= 14.f)
		{
			const float ShadowOffY = (EffDepth > 0.f ? EffDepth + 3.5f * Scale : 4.5f * Scale);
			const float Spread = 6.f * Scale;
			const FLinearColor ShadowCol = SRGB(8, 7, 12, 0.42f * Paint.A);
			const FOctagon ShadInner = MakeOctagon(X, Y + ShadowOffY, W, FaceH, TopChamfer, BotChamfer);
			const FOctagon ShadOuter = OffsetOctagon(X, Y + ShadowOffY, W, FaceH, TopChamfer, BotChamfer, Spread);
			PushOctagonFill(Item.TriangleList, Proto, ShadInner, ShadowCol, ShadowCol);
			PushOctagonRingUniform(Item.TriangleList, Proto, ShadInner, ShadOuter, ShadowCol, WithAlpha(ShadowCol, 0.f));
		}

		// 2. Chunky 3D bottom thickness lip when raised
		if (EffDepth > 0.f)
		{
			const FLinearColor LipTop = ScaleRGB(Paint, 0.46f, Paint.A);
			const FLinearColor LipBot = ScaleRGB(Paint, 0.34f, Paint.A);
			const FOctagon LipFace = MakeOctagon(X, Y + EffDepth, W, FaceH, TopChamfer, BotChamfer);
			const FOctagon LipAA = OffsetOctagon(X, Y + EffDepth, W, FaceH, TopChamfer, BotChamfer, 1.f);
			PushOctagonFill(Item.TriangleList, Proto, LipFace, LipTop, LipBot);
			PushOctagonRingUniform(Item.TriangleList, Proto, LipFace, LipAA, LipBot, WithAlpha(LipBot, 0.f));
		}

		// 3. Main carved octagon face with natural top-lit (or recessed) vertical shading
		const bool bRecessed = !bHasCustomRim && Luminance(Paint) < 0.008f;
		FLinearColor TopTint, BotTint;
		if (bRecessed)
		{
			TopTint = ScaleRGB(Paint, 0.84f, Paint.A);
			BotTint = FMath::Lerp(Paint, WithAlpha(Seam(), Paint.A), 0.14f);
		}
		else if (bHasCustomRim)
		{
			// Socket / tile face: subtle top ambient glow tinted toward Paint, deepening toward recessed slate at bottom
			TopTint = FMath::Lerp(ScaleRGB(Paint, 1.18f, Paint.A), WithAlpha(CustomRim, Paint.A), 0.10f);
			BotTint = FMath::Lerp(ScaleRGB(Paint, 0.80f, Paint.A), Hollow(Paint.A), 0.40f);
		}
		else if (Luminance(Paint) > 0.45f)
		{
			TopTint = FMath::Lerp(Paint, WithAlpha(FLinearColor::White, Paint.A), 0.10f);
			BotTint = ScaleRGB(Paint, 0.88f, Paint.A);
		}
		else
		{
			TopTint = FMath::Lerp(ScaleRGB(Paint, 1.14f, Paint.A), WithAlpha(FLinearColor::White, Paint.A), 0.03f);
			BotTint = ScaleRGB(Paint, 0.86f, Paint.A);
		}

		const FOctagon Face = MakeOctagon(X, Y, W, FaceH, TopChamfer, BotChamfer);
		PushOctagonFill(Item.TriangleList, Proto, Face, TopTint, BotTint);

		// 4. Crisp beveled inner rim along the 8 chamfered edges
		const float RimT = CustomRimThickness > 0.f ? CustomRimThickness : FMath::Clamp(1.7f * Scale, 1.5f, 2.2f);
		if (W > RimT * 2.f + 3.f && FaceH > RimT * 2.f + 3.f)
		{
			const FOctagon InnerRim = OffsetOctagon(X, Y, W, FaceH, TopChamfer, BotChamfer, -RimT);
			FLinearColor EdgeCols[8];
			if (bHasCustomRim)
			{
				const FLinearColor Bright = FMath::Lerp(CustomRim, WithAlpha(FLinearColor::White, CustomRim.A), 0.24f);
				const FLinearColor Mid = CustomRim;
				const FLinearColor Low = ScaleRGB(CustomRim, 0.72f, CustomRim.A);
				EdgeCols[0] = Bright;
				EdgeCols[1] = FMath::Lerp(Bright, Mid, 0.4f);
				EdgeCols[7] = FMath::Lerp(Bright, Mid, 0.4f);
				EdgeCols[2] = Mid;
				EdgeCols[6] = Mid;
				EdgeCols[3] = Low;
				EdgeCols[5] = Low;
				EdgeCols[4] = ScaleRGB(CustomRim, 0.60f, CustomRim.A);
			}
			else if (bRecessed)
			{
				const FLinearColor InsetTop = OutlineInk(0.82f * Paint.A);
				const FLinearColor InsetSide = Seam(0.42f * Paint.A);
				const FLinearColor InsetBot = Seam(0.72f * Paint.A);
				EdgeCols[0] = InsetTop;
				EdgeCols[1] = InsetTop;
				EdgeCols[7] = InsetTop;
				EdgeCols[2] = InsetSide;
				EdgeCols[6] = InsetSide;
				EdgeCols[3] = InsetBot;
				EdgeCols[5] = InsetBot;
				EdgeCols[4] = InsetBot;
			}
			else
			{
				const FLinearColor CatchTop = FMath::Lerp(ScaleRGB(Paint, 1.48f, Paint.A), WithAlpha(NeckRing(), Paint.A), 0.16f);
				const FLinearColor CatchDiag = FMath::Lerp(ScaleRGB(Paint, 1.32f, Paint.A), WithAlpha(NeckRing(), Paint.A), 0.10f);
				const FLinearColor SideBevel = FMath::Lerp(ScaleRGB(Paint, 1.15f, Paint.A), WithAlpha(Seam(), Paint.A), 0.18f);
				const FLinearColor BotDiag = ScaleRGB(Paint, 0.68f, Paint.A);
				const FLinearColor BotBevel = ScaleRGB(Paint, 0.56f, Paint.A);
				EdgeCols[0] = CatchTop;
				EdgeCols[1] = CatchDiag;
				EdgeCols[7] = CatchDiag;
				EdgeCols[2] = SideBevel;
				EdgeCols[6] = SideBevel;
				EdgeCols[3] = BotDiag;
				EdgeCols[5] = BotDiag;
				EdgeCols[4] = BotBevel;
			}
			PushOctagonBevelRim(Item.TriangleList, Proto, InnerRim, Face, EdgeCols, bSkipBottomRim);
		}

		// 5. Crisp 1px outer anti-aliasing skirt on all 8 edges
		const FOctagon OuterAA = OffsetOctagon(X, Y, W, FaceH, TopChamfer, BotChamfer, 1.f);
		const FLinearColor AACol = bHasCustomRim ? WithAlpha(CustomRim, CustomRim.A * 0.7f) : Paint;
		PushOctagonRingUniform(Item.TriangleList, Proto, Face, OuterAA, AACol, WithAlpha(AACol, 0.f));

		if (!Item.TriangleList.IsEmpty())
		{
			Canvas->DrawItem(Item);
		}
	}
}

void ADuckHUD::DrawBoard(float X, float Y, float W, float H, FLinearColor Paint, float Depth)
{
	if (!Canvas || W <= 1.f || H <= 1.f || Paint.A <= 0.004f) return;
	const float Chamfer = DuckHudGeom::ComputeChamfer(Canvas, W, H, 0.16f, 10.f);
	const bool bShadow = Luminance(Paint) >= 0.008f || Depth > 0.f;
	DuckHudGeom::DrawChamferedBoard(Canvas, X, Y, W, H, Paint, Depth, Chamfer, Chamfer, bShadow);
}

ADuckHUD::FUiMotion& ADuckHUD::TouchMotion(uint32 Key, float Start, float& OutDelta)
{
	const double Now = FPlatformTime::Seconds();
	if (Motions.Num() > 512) for (auto It = Motions.CreateIterator(); It; ++It) if (Now - It->Value.Seen > 2.) It.RemoveCurrent();
	FUiMotion* Found = Motions.Find(Key);
	if (!Found || Now - Found->Seen > .25)
	{
		Found = &Motions.Add(Key);
		*Found = {Start, Now, Now};
	}
	OutDelta = float(Now - Found->Seen);
	Found->Seen = Now;
	return *Found;
}

float ADuckHUD::Ease(uint32 Key, float Target, float Seconds)
{
	float Delta = 0.f;
	FUiMotion& Motion = TouchMotion(Key, Target, Delta);
	Motion.Value = FMath::Lerp(Target, Motion.Value, FMath::Exp(-3.f * Delta / FMath::Max(Seconds, .001f)));
	if (FMath::Abs(Motion.Value - Target) < .002f) Motion.Value = Target;
	return Motion.Value;
}

float ADuckHUD::Arrive(uint32 Key, float Seconds, float Delay)
{
	float Delta = 0.f;
	const FUiMotion& Motion = TouchMotion(HashCombineFast(Key, 0xA771Fu), 0.f, Delta);
	return EaseOutCubic((float(Motion.Seen - Motion.Since) - Delay) / FMath::Max(Seconds, .001f));
}

void ADuckHUD::DrawButtonBoard(float X, float Y, float W, float H, bool bLit, bool bFocus, bool bEnabled)
{
	const uint32 Key = HashCombineFast(HashCombineFast(GetTypeHash(FMath::RoundToInt(X)), GetTypeHash(FMath::RoundToInt(Y))), GetTypeHash(FMath::RoundToInt(W)));
	const float Focus = Ease(Key, bFocus && bEnabled ? 1.f : 0.f);
	if (bFocus && bEnabled) DrawFocusRim(X, Y, W, H);
	const float Scale = Canvas ? FMath::Max(1.f, Canvas->ClipY / 900.f) : 1.f;
	const float Depth = bEnabled ? FMath::Clamp(H * 0.10f, 3.f, 5.f * Scale) : 0.f;
	const FLinearColor Paint = !bEnabled
		? Hollow(0.85f)
		: bLit
			? FMath::Lerp(Bill(), BillLit(), 0.24f * Focus)
			: ScaleRGB(Plank(), 1.f + 0.45f * Focus, 1.f);
	DrawBoard(X, Y, W, H, Paint, Depth);
}

void ADuckHUD::DrawFocusRim(float X, float Y, float W, float H)
{
	if (!Canvas || W <= 2.f || H <= 2.f) return;
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float Chamfer = DuckHudGeom::ComputeChamfer(Canvas, W, H, 0.16f, 10.f);
	const float RingW = FMath::Max(2.5f, 2.5f * Scale);
	const float GlowW = 4.5f * Scale;

	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	const FCanvasUVTri Proto = Item.TriangleList[0];
	Item.TriangleList.Reset();

	// Crisp hollow chamfered highlight ring + warm outer glow halo
	const DuckHudGeom::FOctagon Inner = DuckHudGeom::OffsetOctagon(X, Y, W, H, Chamfer, Chamfer, -0.5f);
	const DuckHudGeom::FOctagon Outer = DuckHudGeom::OffsetOctagon(X, Y, W, H, Chamfer, Chamfer, RingW);
	const DuckHudGeom::FOctagon Glow = DuckHudGeom::OffsetOctagon(X, Y, W, H, Chamfer, Chamfer, RingW + GlowW);

	const FLinearColor RingCol = FMath::Lerp(NeckRing(), BillLit(), 0.32f);
	DuckHudGeom::PushOctagonRingUniform(Item.TriangleList, Proto, Inner, Outer, RingCol, RingCol);
	DuckHudGeom::PushOctagonRingUniform(Item.TriangleList, Proto, Outer, Glow, BillLit(0.38f), BillLit(0.f));
	Canvas->DrawItem(Item);
}

FLinearColor ADuckHUD::ButtonInk(bool bLit, bool bEnabled)
{
	return !bEnabled ? Faded() : bLit ? Bark() : Feather();
}

void ADuckHUD::DrawMallardBoard(float X, float Y, float W, float H, float HeadH, FLinearColor Head, FLinearColor Body, float Alpha)
{
	if (!Canvas || W <= 2.f || H <= 2.f || Alpha <= 0.004f) return;
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float Chamfer = DuckHudGeom::ComputeChamfer(Canvas, W, H, 0.16f, 10.f);
	const float Ring = FMath::Max(3.f, FMath::RoundToFloat(3.f * Scale));
	const float Depth = Alpha < 1.f ? 0.f : FMath::Max(4.f, 5.f * Scale);

	// Full chamfered outer body plaque with grounded depth & shadow
	DuckHudGeom::DrawChamferedBoard(Canvas, X, Y, W, H, WithAlpha(Body, Body.A * Alpha), Depth, Chamfer, Chamfer, true);
	if (HeadH <= Ring + 2.f) return;

	// Cleanly aligned top-chamfered header cap flush with the outer top corners, flat along Y + HeadH
	DuckHudGeom::DrawChamferedBoard(
		Canvas, X, Y, W, FMath::Min(HeadH - Ring * 0.4f, H - Depth),
		WithAlpha(Head, Head.A * Alpha), 0.f, Chamfer, 0.f, false, false, FLinearColor::Transparent, /*bSkipBottomRim=*/true);
	DrawNeckRing(X + 1.5f, Y + HeadH - Ring, W - 3.f, Ring, Alpha);
}

void ADuckHUD::DrawPointer(const FVector2D& Tip, const FVector2D& Direction, float Size, FLinearColor Paint)
{
	const FVector2D Side(-Direction.Y, Direction.X);
	const FVector2D Back = Tip - Direction * Size;
	FCanvasTriangleItem Item(Tip, Back + Side * Size * 0.72f, Back - Side * Size * 0.72f, GWhiteTexture);
	Item.SetColor(Paint);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

void ADuckHUD::DrawSlot(float X, float Y, float Size, FLinearColor RarityCol, bool bOccupied, UTexture2D* IconTex, const FString& FallbackTag, float Alpha)
{
	if (!Canvas || Size <= 8.f || Alpha <= 0.005f) return;

	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float Chamfer = DuckHudGeom::ComputeChamfer(Canvas, Size, Size, 0.12f, 7.5f);
	const float Depth = bOccupied ? FMath::Max(2.f, Size * 0.055f) : 0.f;
	const float RimT = FMath::Clamp(2.f * Scale, 1.8f, 2.4f);

	if (bOccupied)
	{
		DuckHudGeom::DrawChamferedBoard(
			Canvas, X, Y, Size, Size,
			SlotPaint(RarityCol, Alpha), Depth, Chamfer, Chamfer, true,
			/*bHasCustomRim=*/true, WithAlpha(RarityCol, 0.92f * Alpha), false, RimT);
	}
	else
	{
		DuckHudGeom::DrawChamferedBoard(
			Canvas, X, Y, Size, Size,
			Hollow(0.84f * Alpha), 0.f, Chamfer, Chamfer, false,
			/*bHasCustomRim=*/true, Seam(0.55f * Alpha), false, FMath::Clamp(1.5f * Scale, 1.2f, 1.8f));
		return;
	}

	if (IconTex)
	{
		const float Pad = FMath::Max(Chamfer * 0.52f + 1.5f, FMath::Clamp(Size * 0.08f, 3.f, 6.f));
		const float DrawSz = FMath::Max(4.f, Size - Depth * 0.5f - Pad * 2.f);
		DrawTexture(IconTex, X + (Size - DrawSz) * 0.5f, Y + (Size - Depth - DrawSz) * 0.5f, DrawSz, DrawSz,
			0.f, 0.f, 1.f, 1.f, FLinearColor(1.f, 1.f, 1.f, Alpha), BLEND_Translucent);
	}
	else if (!FallbackTag.IsEmpty())
	{
		const FVector2D M = MeasureStyledText(FallbackTag, EDuckTextStyle::SectionHeader, 14.f);
		DrawStyledText(FallbackTag, Feather(Alpha), X + Size * 0.5f, Y + (Size - Depth - M.Y) * 0.5f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Center, 14.f);
	}
}

void ADuckHUD::DrawRelicIconOrEmblem(const UDuckRelicData* Relic, float X, float Y, float Size)
{
	if (!Relic) return;
	const FLinearColor RarityCol = GetRichRarityColor(Relic->Rarity);
	DrawSlot(X, Y, Size, RarityCol, true, GetIconForRelic(Relic), Relic->ShortGlyph);
}

void ADuckHUD::DrawItemEmblem(const UDuckItemData* Item, float X, float Y, float Size)
{
	const FLinearColor RarityCol = Item ? GetRichRarityColor(Item->Rarity) : Faded();
	const FString Tag = Item ? GetCategoryShortTag(Item->Category) : TEXT("");
	DrawSlot(X, Y, Size, RarityCol, Item != nullptr, GetIconForItem(Item), Tag);
}

void ADuckHUD::DrawAbilityIconTile(const UDuckGameplayAbility* AbilityCDO, float X, float Y, float Size, FLinearColor AccentColor, float CooldownFrac)
{
	if (!Canvas || Size <= 8.f) return;
	const bool bWaiting = CooldownFrac > 0.001f;
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float Chamfer = DuckHudGeom::ComputeChamfer(Canvas, Size, Size, 0.12f, 8.f);
	const float Depth = bWaiting ? 0.f : FMath::Max(3.f, Size * 0.055f);
	const float RimT = FMath::Clamp(2.f * Scale, 1.8f, 2.4f);

	if (bWaiting)
	{
		DuckHudGeom::DrawChamferedBoard(
			Canvas, X, Y, Size, Size,
			Hollow(0.94f), 0.f, Chamfer, Chamfer, true,
			/*bHasCustomRim=*/true, Seam(0.68f), false, RimT);
	}
	else
	{
		DuckHudGeom::DrawChamferedBoard(
			Canvas, X, Y, Size, Size,
			SlotPaint(AccentColor, 0.96f), Depth, Chamfer, Chamfer, true,
			/*bHasCustomRim=*/true, WithAlpha(AccentColor, 0.90f), false, RimT);
	}

	// Leave room for the hotkey at the top and the dash charge badge below.
	const float Pad = Size * 0.12f;
	const FLinearColor Tint = bWaiting ? SRGB(118, 114, 124) : FLinearColor::White;
	const float FaceCenterY = Y + (Size - Depth) * 0.5f;
	const float IconSz = Size - Pad * 2.f;
	if (AbilityCDO && !DrawAbilityEmblem(AbilityCDO, X + (Size - IconSz) * 0.5f, FaceCenterY - IconSz * 0.5f, IconSz, Tint))
	{
		const FString Short = AbilityCDO->AbilityDisplayName.ToString().Left(3);
		const FVector2D M = MeasureStyledText(Short, EDuckTextStyle::SectionHeader, 14.f);
		DrawStyledText(Short, Feather(), X + Size * 0.5f, FaceCenterY - M.Y * 0.5f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Center, 14.f);
	}

	// Smooth dark cooldown drain overlay with a warm ivory-amber 2px waterline.
	if (bWaiting)
	{
		const float Inset = FMath::Max(3.5f, RimT + 1.5f);
		const float InnerW = Size - Inset * 2.f;
		const float InnerH = Size - Inset * 2.f;
		const float FillH = InnerH * FMath::Clamp(CooldownFrac, 0.f, 1.f);
		const float WaterY = Y + Size - Inset - FillH;
		DrawRect(PondShade(0.74f), X + Inset, WaterY, InnerW, FillH);
		DrawRect(FMath::Lerp(NeckRing(), BillLit(), 0.45f), X + Inset, WaterY, InnerW, 2.f);
	}
}

void ADuckHUD::DrawPillBadge(float X, float Y, float W, float H, const FString& Label, FLinearColor Paint, FLinearColor TextColor, float PointSize)
{
	if (!Canvas || W <= 2.f || H <= 2.f) return;
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float Chamfer = DuckHudGeom::ComputeChamfer(Canvas, W, H, 0.20f, 5.f);
	const float RimT = FMath::Clamp(1.5f * Scale, 1.3f, 1.8f);
	const bool bDarkBadge = Luminance(Paint) < 0.08f;
	if (bDarkBadge)
	{
		const FLinearColor TrimCol = Luminance(Paint) < 0.008f
			? Seam(0.75f * Paint.A)
			: FMath::Lerp(Seam(Paint.A), BrassRule(Paint.A), 0.42f);
		DuckHudGeom::DrawChamferedBoard(
			Canvas, X, Y, W, H, Paint, 0.f, Chamfer, Chamfer, true,
			/*bHasCustomRim=*/true, TrimCol, false, RimT);
	}
	else
	{
		DuckHudGeom::DrawChamferedBoard(
			Canvas, X, Y, W, H, Paint, 0.f, Chamfer, Chamfer, true,
			false, FLinearColor::Transparent, false, RimT);
	}
	const float Pt = FMath::Max(13.f, PointSize);
	const FVector2D M = MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, Pt);
	DrawFittedText(Label, TextColor, X + W * 0.5f, Y + (H - M.Y) * 0.5f, W - 8.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, Pt, 13.f);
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
	if (!Canvas || W <= 4.f || H <= 2.f) return;
	Pct = FMath::Clamp(Pct, 0.f, 1.f);

	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float BarChamfer = (H >= 8.f) ? FMath::Clamp(H * 0.22f, 1.5f, 3.8f * Scale) : 0.f;
	const float Inset = H <= 9.5f ? 1.f : 2.f;

	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	const FCanvasUVTri Proto = Item.TriangleList[0];
	Item.TriangleList.Reset();

	// Recessed chamfered track with warm stone outer rim & dark inner top groove shadow
	const DuckHudGeom::FOctagon Track = DuckHudGeom::MakeOctagon(X, Y, W, H, BarChamfer, BarChamfer);
	if (H >= 8.f)
	{
		const DuckHudGeom::FOctagon RimOut = DuckHudGeom::OffsetOctagon(X, Y, W, H, BarChamfer, BarChamfer, 1.f);
		DuckHudGeom::PushOctagonRingUniform(Item.TriangleList, Proto, Track, RimOut, Seam(0.65f * BgColor.A), Seam(0.f));
	}
	DuckHudGeom::PushOctagonFill(Item.TriangleList, Proto, Track, ScaleRGB(BgColor, 0.78f, BgColor.A), BgColor);
	if (H >= 7.f)
	{
		const float GrooveW = FMath::Max(1.f, W - BarChamfer * 2.f);
		DuckHudGeom::PushQuad(Item.TriangleList, Proto,
			FVector2D(X + BarChamfer, Y), OutlineInk(0.62f * BgColor.A),
			FVector2D(X + BarChamfer + GrooveW, Y), OutlineInk(0.62f * BgColor.A),
			FVector2D(X + BarChamfer + GrooveW, Y + 1.5f), OutlineInk(0.f),
			FVector2D(X + BarChamfer, Y + 1.5f), OutlineInk(0.f));
	}

	// Beveled fill
	const float InnerX = X + Inset;
	const float InnerY = Y + Inset;
	const float InnerW = W - Inset * 2.f;
	const float InnerH = H - Inset * 2.f;
	if (Pct > 0.001f && InnerW > 0.f && InnerH > 0.f)
	{
		const float FillW = FMath::Max(2.f, InnerW * Pct);
		const float FillC = (BarChamfer > 0.f) ? FMath::Min(BarChamfer * 0.5f, InnerH * 0.25f) : 0.f;
		DuckHudGeom::DrawBeveledFillRect(Item.TriangleList, Proto, InnerX, InnerY, FillW, InnerH, FillColor, FillC, Pct > 0.985f ? FillC : 0.f);
	}

	// Crisp dark recessed segment dividers
	for (int32 I = 1; I < Segments; ++I)
	{
		const float DivX = InnerX + InnerW * I / Segments - 1.f;
		DuckHudGeom::PushQuad(Item.TriangleList, Proto,
			FVector2D(DivX, InnerY), OutlineInk(0.78f),
			FVector2D(DivX + 2.f, InnerY), OutlineInk(0.78f),
			FVector2D(DivX + 2.f, InnerY + InnerH), OutlineInk(0.78f),
			FVector2D(DivX, InnerY + InnerH), OutlineInk(0.78f));
	}

	Canvas->DrawItem(Item);

	if (!RightLabel.IsEmpty() && H >= 12.f)
	{
		const FVector2D M = MeasureStyledText(RightLabel, EDuckTextStyle::BadgeCompact, 13.f);
		const float TX = X + W - 10.f;
		const float TY = Y + (H - M.Y) * 0.5f;
		DrawStyledText(RightLabel, Feather(1.f), TX, TY, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
	}
}

void ADuckHUD::DrawVitalsBar(
	float X, float Y, float W, float H,
	float HP, float MaxHP, float Shield,
	FLinearColor HealthColor, bool bLowPulse, bool bShowTicks)
{
	if (!Canvas || W <= 4.f || H <= 2.f) return;
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float Time = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;
	const float Pulse = bLowPulse ? (0.5f + 0.5f * FMath::Sin(Time * 6.5f)) : 0.f;
	const float BarChamfer = (H >= 8.f) ? FMath::Clamp(H * 0.22f, 1.5f, 4.f * Scale) : 0.f;
	const float Inset = H <= 10.5f ? 1.5f : 2.f;

	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	const FCanvasUVTri Proto = Item.TriangleList[0];
	Item.TriangleList.Reset();

	// Recessed chamfered vitals track with danger glow on low HP
	const DuckHudGeom::FOctagon Track = DuckHudGeom::MakeOctagon(X, Y, W, H, BarChamfer, BarChamfer);
	const DuckHudGeom::FOctagon RimOut = DuckHudGeom::OffsetOctagon(X, Y, W, H, BarChamfer, BarChamfer, bLowPulse ? 2.5f : 1.2f);
	const FLinearColor RimCol = bLowPulse ? Danger(0.55f + 0.40f * Pulse) : Seam(0.75f);
	DuckHudGeom::PushOctagonRingUniform(Item.TriangleList, Proto, Track, RimOut, RimCol, WithAlpha(RimCol, 0.f));
	DuckHudGeom::PushOctagonFill(Item.TriangleList, Proto, Track, OutlineInk(0.95f), Hollow(1.f));

	const float InnerX = X + Inset;
	const float InnerY = Y + Inset;
	const float InnerW = W - Inset * 2.f;
	const float InnerH = H - Inset * 2.f;
	const float SafeMax = FMath::Max(1.f, MaxHP);
	const float SafeHP = FMath::Clamp(HP, 0.f, SafeMax);
	const float SafeShield = FMath::Max(0.f, Shield);
	const float TotalUnits = SafeMax + SafeShield;
	const float UnitsToPx = InnerW / TotalUnits;
	const float HealthW = SafeHP * UnitsToPx;
	const float ShieldW = SafeShield * UnitsToPx;
	const float FillC = (BarChamfer > 0.f) ? FMath::Min(BarChamfer * 0.5f, InnerH * 0.25f) : 0.f;

	// Beveled health fill
	if (HealthW > 0.5f)
	{
		const FLinearColor ActiveHP = bLowPulse ? FMath::Lerp(HealthColor, Crimson(), 0.40f * Pulse) : HealthColor;
		DuckHudGeom::DrawBeveledFillRect(Item.TriangleList, Proto, InnerX, InnerY, HealthW, InnerH, ActiveHP,
			FillC, (ShieldW <= 0.5f && SafeHP >= SafeMax * 0.99f) ? FillC : 0.f);
	}

	// Beveled barrier extension + bright junction line
	if (ShieldW > 0.5f)
	{
		const float ShieldX = InnerX + HealthW;
		DuckHudGeom::DrawBeveledFillRect(Item.TriangleList, Proto, ShieldX, InnerY, ShieldW, InnerH, Speculum(),
			HealthW <= 0.5f ? FillC : 0.f, (SafeHP >= SafeMax * 0.99f) ? FillC : 0.f);
		if (HealthW > 1.f)
		{
			const FLinearColor SeamGlow = FMath::Lerp(Speculum(), FLinearColor::White, 0.55f);
			DuckHudGeom::PushQuad(Item.TriangleList, Proto,
				FVector2D(ShieldX - 0.75f, InnerY), SeamGlow,
				FVector2D(ShieldX + 0.75f, InnerY), SeamGlow,
				FVector2D(ShieldX + 0.75f, InnerY + InnerH), SeamGlow,
				FVector2D(ShieldX - 0.75f, InnerY + InnerH), SeamGlow);
		}
	}

	// Subtle 25% quarter tick notches along the health capacity
	if (bShowTicks && InnerH >= 10.f)
	{
		const float TickH = InnerH * 0.45f;
		const float TickTop = InnerY + InnerH - TickH;
		for (int32 Q = 1; Q <= 3; ++Q)
		{
			const float TickX = InnerX + SafeMax * (0.25f * Q) * UnitsToPx - 0.75f;
			if (TickX <= InnerX + 3.f || TickX >= InnerX + InnerW - 3.f) continue;
			DuckHudGeom::PushQuad(Item.TriangleList, Proto,
				FVector2D(TickX, TickTop), OutlineInk(0.42f),
				FVector2D(TickX + 1.5f, TickTop), OutlineInk(0.42f),
				FVector2D(TickX + 1.5f, InnerY + InnerH), OutlineInk(0.68f),
				FVector2D(TickX, InnerY + InnerH), OutlineInk(0.68f));
		}
	}

	Canvas->DrawItem(Item);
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
	const FVector2D Min(Canvas->ClipX - 346.f * S, 16.f * S);
	return FBox2D(Min, Min + FVector2D(330.f * S, 140.f * S));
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
	ON_SCOPE_EXIT { DrawRealmTravel(PC, DeltaTime); DrawAchievementToast(PC); };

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
	if (PC && DrawArrival(PC)) return;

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

	// Holding [Tab] keeps vitals & ability dock up below the Inventory Dashboard
	if (PC && PC->bShowInventoryOverlay)
	{
		DrawRect(PondShade(0.58f), 0.f, 0.f, Canvas->ClipX, Canvas->ClipY);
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
	DrawObjectiveCompass();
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
		? (bHitmarkerCrit ? BillLit(1.f) : Danger(1.f))
		: Feather(0.90f);

	const FLinearColor Bg = OutlineInk(0.62f);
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
	const float X = Card.Min.X + 16.f * S;
	const float Y = Card.Min.Y;
	const float W = Card.GetSize().X - 16.f * S;
	const float Left = X + 18.f * S;
	const float Right = X + W - 18.f * S;
	const float LineW = Right - Left;
	DrawMallardBoard(X, Y, W, Card.GetSize().Y, 46.f * S, BottleLit(), Bottle(0.93f));

	// Where you are and for how long
	const int32 Elapsed = FMath::Max(0, FMath::FloorToInt(GS->RunElapsedSeconds));
	const bool bVictory = GS->StagePhase == EDuckStagePhase::StageCleared && DuckCampaign::IsFinale(GS->StageIndex) && !IsPartyGuest();
	DrawCombatLabel(bVictory ? FString(TEXT("[Home] Take the egg home")) : GS->ActiveThemeName, Feather(),
		Left, Y + 22.f * S, LineW * 0.76f, 18.f * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	DrawCombatLabel(FString::Printf(TEXT("%02d:%02d"), Elapsed / 60, Elapsed % 60), Feather(),
		Right, Y + 22.f * S, LineW * 0.22f, 18.f * S, EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);

	const float ThreatFrac = FMath::Clamp(FMath::Log2(GS->GetShownThreat()) / 5.2f, 0.06f, 1.f);
	const FLinearColor ThreatCol = FMath::Lerp(BillLit(), Danger(), ThreatFrac);
	const float RowY = Y + 65.f * S;
	DrawCombatLabel(FString::Printf(TEXT("Stage %d"), GS->StageIndex), Reed(), Left, RowY, LineW * 0.26f, 14.f * S);
	DrawCombatLabel(DuckScaling::DifficultyName(GS->Difficulty), DifficultyInk(GS->Difficulty), Left + LineW * 0.28f, RowY, LineW * 0.24f, 14.f * S);
	DrawCombatLabel(FString::Printf(TEXT("%s  %.1fx"), *GS->GetThreatTierLabel(), GS->GetShownThreat()), Feather(),
		Right, RowY, LineW * 0.46f, 14.f * S, EDuckTextAlign::Right);
	DrawProgressBar(Left, Y + 81.f * S, LineW, 11.f * S, ThreatFrac, ThreatCol, Hollow(), TEXT(""), 0);
	DrawRect(Seam(0.55f), Left, Y + 101.f * S, LineW, 1.f);

	const ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const FString InvKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Inventory) : TEXT("TAB");
	const FString ClassKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::ClassMenu) : TEXT("C");
	const bool bSandbox = DuckPC && DuckPC->IsSandbox();
	DrawCombatLabel(FString::Printf(TEXT("[%s] Relics"), *InvKey), Reed(), Left, Y + 117.f * S, LineW * 0.5f, 13.f * S);
	DrawCombatLabel(bSandbox ? FString(TEXT("[B] Sandbox")) : FString::Printf(TEXT("[%s] Class"), *ClassKey), Reed(),
		Right, Y + 117.f * S, LineW * 0.5f, 13.f * S, EDuckTextAlign::Right);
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

	DrawBoard(X, Y, W, H, Bottle(0.93f), 5.f * S);

	const float MaxHP = FMath::Max(1.f, AS->GetMaxHealth());
	const float HP = FMath::Clamp(AS->GetHealth(), 0.f, MaxHP);
	const float Shield = FMath::Max(0.f, AS->GetShield());
	const bool bLow = HP < MaxHP * 0.3f;
	const FLinearColor HealthColor = bLow ? Danger() : Leaf();
	// Subtle inlaid top status accent along the chamfered stone plaque
	const float TopChamfer = DuckHudGeom::ComputeChamfer(Canvas, W, H, 0.16f, 10.f);
	DrawRect(bLow ? Danger(0.92f) : Leaf(0.75f), X + TopChamfer + 2.f, Y + 1.5f, FMath::Max(8.f, W - (TopChamfer + 2.f) * 2.f), 2.5f * S);

	const float HeaderY = Y + 20.f * S;
	DrawCombatLabel(FString::Printf(TEXT("%.0f / %.0f"), HP, MaxHP), bLow ? SRGB(255, 160, 136) : Feather(),
		Left, HeaderY, TrackW * 0.54f, 20.f * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	if (Shield > 0.f)
	{
		DrawCombatLabel(FString::Printf(TEXT("+%.0f barrier"), Shield), Speculum(), Right, HeaderY, TrackW * 0.43f, 15.f * S, EDuckTextAlign::Right);
	}

	// Temporary wards can exceed MaxShield. Count only the granted amount as bonus capacity.
	const float BarY = Y + 37.f * S;
	const float BarH = 19.f * S;
	DrawVitalsBar(Left, BarY, TrackW, BarH, HP, MaxHP, Shield, HealthColor, bLow && HP > 0.f, /*bShowTicks=*/true);

	const int32 XP = PS->GetRunXP();
	const int32 RequiredXP = PS->GetXPToNextLevel();
	const float Progress = FMath::Clamp(float(XP) / FMath::Max(1, RequiredXP), 0.f, 1.f);
	const float XPY = Y + 71.f * S;
	DrawCombatLabel(FString::Printf(TEXT("Level %d"), PS->GetRunLevel()), Feather(), Left, XPY, TrackW * 0.24f, 14.f * S);
	DrawCombatLabel(FString::Printf(TEXT("%d / %d XP"), XP, RequiredXP), Reed(),
		Right, XPY, TrackW * 0.38f, 13.f * S, EDuckTextAlign::Right);
	const float XPLeft = Left + TrackW * 0.27f;
	const float XPWidth = TrackW * 0.36f;
	DrawProgressBar(XPLeft, XPY - 4.5f * S, XPWidth, 9.f * S, Progress, BillLit(), Hollow(), TEXT(""), 0);

	const float InfoY = Y + 94.f * S;
	const float StatW = TrackW * 0.32f;
	DrawCombatLabel(FString::Printf(TEXT("%d kills"), PS->GetKills()), Reed(),
		Right, InfoY, StatW, 14.f * S, EDuckTextAlign::Right);
	if (Inv)
	{
		DrawCombatLabel(FString::Printf(TEXT("%d gold"), Inv->Gold), BillLit(),
			Left, InfoY, StatW, 15.f * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	}
	if (const int32 Power = PS->GetHaven()->DuckPower; Power > 0)
	{
		DrawCombatLabel(FString::Printf(TEXT("%d Duck Power"), Power), Speculum(),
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
		{ Cls->SpecialAbility,   SpecialKey,   DuckTags::Cooldown_Special }
	};

	const float TileSize = 72.f;
	const float Gap = 14.f;
	const float TotalAbW = Slots.Num() * TileSize + (Slots.Num() - 1) * Gap;
	const float StartX = (Canvas->ClipX - TotalAbW) * 0.5f;
	const float TileY = GetAbilityDockTopY();

	const float ItemSz = 60.f;
	const float ItemX = GetAbilityDockLeftX();
	const float ItemY = TileY + (TileSize - ItemSz);

	// --- Single Active Item Slot [Q] ---
	{
		const UDuckItemData* Item = Inv ? Inv->ActiveItem.Get() : nullptr;
		const float Rem = Item ? Inv->GetActiveItemCooldownRemaining() : 0.f;
		const bool bReady = Item && Rem <= 0.f;

		DrawSlot(ItemX, ItemY, ItemSz, Item ? GetRichRarityColor(Item->Rarity) : Faded(), Item != nullptr, GetIconForItem(Item));

		if (Item && !bReady)
		{
			const float Frac = FMath::Clamp(Rem / FMath::Max(1.f, Item->ActiveCooldown), 0.f, 1.f);
			const float FillH = (ItemSz - 8.f) * Frac;
			const float WaterY = ItemY + ItemSz - 4.f - FillH;
			DrawRect(PondShade(0.45f), ItemX + 4.f, ItemY + 4.f, ItemSz - 8.f, ItemSz - 8.f);
			DrawRect(PondShade(0.68f), ItemX + 4.f, WaterY, ItemSz - 8.f, FillH);
			DrawRect(FMath::Lerp(NeckRing(), BillLit(), 0.45f), ItemX + 4.f, WaterY, ItemSz - 8.f, 2.f);

			const FString CdStr = FString::Printf(TEXT("%d"), FMath::CeilToInt(Rem));
			const FVector2D CdM = MeasureStyledText(CdStr, EDuckTextStyle::HudNumeric, 22.f);
			DrawStyledText(CdStr, Feather(), ItemX + ItemSz * 0.5f, ItemY + (ItemSz - CdM.Y) * 0.5f, EDuckTextStyle::HudNumeric, EDuckTextAlign::Center, 22.f);
		}

		const FVector2D ActiveKeyM = MeasureStyledText(ActiveKey, EDuckTextStyle::BadgeCompact, 13.f);
		const float KeyW = FMath::Max(28.f, ActiveKeyM.X + 14.f);
		const float KeyH = 19.f;
		DrawPillBadge(
			ItemX + (ItemSz - KeyW) * 0.5f, ItemY - KeyH * 0.7f, KeyW, KeyH,
			ActiveKey, bReady ? BottleLit(0.96f) : Hollow(0.92f), bReady ? Feather() : Faded());

		if (Item)
		{
			DrawFittedText(GetConciseConsumableLabel(Item), Feather(), ItemX + ItemSz * 0.5f, TileY + TileSize + 5.f,
				ItemSz + 8.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
		}

		if (Item)
		{
			FDuckHudHoverTarget& Target = AddHoverTarget(
				ItemX, ItemY, ItemSz,
				Item->DisplayName.ToString(),
				FString::Printf(TEXT("[%s] Equipment, %.0f s cooldown"), *ActiveKey, Item->ActiveCooldown),
				BuildItemSummaryLine(Item),
				GetRichRarityColor(Item->Rarity));
			Target.Item = Item;
			Target.KeyBadgeW = KeyW;
		}
	}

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
			TEXT("Sprint"), Bottle(0.9f), Speculum());
	}

	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const float X = StartX + i * (TileSize + Gap);
		const UDuckGameplayAbility* CDO = Slots[i].Cls ? Slots[i].Cls->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		const FLinearColor Accent = CDO ? CDO->AbilityAccentColor : Bill(1.f);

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
			DrawProgressBar(X + 5.f, TileY + TileSize - 13.f, TileSize - 10.f, 5.f, FillFrac, BillLit(), Hollow(0.95f), TEXT(""), 0);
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
				ChargeStr, BottleLit(0.96f), DashCharges > 0 ? BillLit() : Faded());
		}

		// Ricochet: quick rounds waiting for the next left click
		const int32 RollShots = Slots[i].CdTag == DuckTags::Cooldown_Primary && PlayerChar ? PlayerChar->GetRollShots() : 0;
		if (RollShots > 0)
		{
			DrawPillBadge(X + TileSize - 34.f, TileY + TileSize - 24.f, 32.f, 22.f, FString::Printf(TEXT("x%d"), RollShots),
				Bill(), Bark());
			// How long they are still there
			DrawProgressBar(X + 5.f, TileY + TileSize - 32.f, TileSize - 10.f, 5.f, PlayerChar->GetRollShotsLeft(), BillLit(), Hollow(0.95f), TEXT(""), 0);
		}

		// Ironbeak: how hard the punch would be right now
		if (Slots[i].CdTag == DuckTags::Cooldown_Special && PlayerChar && PlayerChar->IsShownChargingPunch())
		{
			const float Power = PlayerChar->GetShownPunchScore();
			DrawProgressBar(X + 5.f, TileY + TileSize - 14.f, TileSize - 10.f, 8.f, Power, Power >= 1.f ? BillLit() : Bill(), Hollow(0.95f), TEXT(""), 0);
		}

		// The same rounds make Deadeye crit.
		if (Slots[i].CdTag == DuckTags::Cooldown_Special && PlayerChar && PlayerChar->GetRollShots() > 0)
		{
			DrawPillBadge(X + TileSize - 42.f, TileY + TileSize - 24.f, 40.f, 22.f, TEXT("Crit"), Bill(), Bark());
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
				Sub += FString::Printf(TEXT(" %.1f s cooldown"), CDO->GetEffectiveCooldown(ASC));
			}
			else if (bIsDashSlot && MaxDashCharges > 1)
			{
				Sub += FString::Printf(TEXT(" %d charges, %.1f s each"), MaxDashCharges, DashRechDur);
			}
			FDuckHudHoverTarget& Target = AddHoverTarget(X, TileY, TileSize, CDO->AbilityDisplayName.ToString(), Sub, CDO->GetFormattedDescription(UDuckRelicComponent::GetDurationScale(PlayerChar)).ToString(), Accent);
			Target.Ability = CDO;
			Target.KeyBadgeW = KeyW;
		}

		DrawPillBadge(
			X + (TileSize - KeyW) * 0.5f, TileY - KeyH * 0.5f, KeyW, KeyH,
			Slots[i].Key, bOnCD ? Hollow(0.92f) : BottleLit(0.96f), bOnCD ? Faded() : Feather());

		// Big 24pt cooldown numeral centered in tile
		if (bOnCD)
		{
			const FString CdStr = (Rem >= 1.f)
				? FString::Printf(TEXT("%.1f"), Rem)
				: FString::Printf(TEXT(".%d"), FMath::Clamp(FMath::RoundToInt(Rem * 10.f), 1, 9));
			const FVector2D CdM = MeasureStyledText(CdStr, EDuckTextStyle::HudNumeric, 24.f);
			DrawStyledText(
				CdStr,
				Feather(),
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
				bOnCD ? Faded() : Feather(),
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
// BOTTOM-RIGHT RELICS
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

	for (int32 i = 0; i < Shown; ++i)
	{
		const FDuckRelicEntry& Entry = RelicComp->Relics.Entries[i];
		if (!Entry.Relic) continue;

		const float BX = StartX + i * (BoxSize + Gap);
		DrawRelicIconOrEmblem(Entry.Relic, BX, Y, BoxSize);

		if (Entry.StackCount > 1)
		{
			const FString StackStr = FString::Printf(TEXT("x%d"), Entry.StackCount);
			const float StackH = MeasureStyledText(StackStr, EDuckTextStyle::BadgeCompact, 13.f).Y;
			DrawStyledText(StackStr, Feather(1.f), BX + BoxSize - 5.f, Y + BoxSize - StackH - 2.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right, 13.f);
		}
	}

	if (bHasOverflow)
	{
		const float OX = StartX + Shown * (BoxSize + Gap);
		DrawPillBadge(
			OX, Y + (BoxSize - 24.f) * 0.5f, OverflowW, 24.f,
			FString::Printf(TEXT("+%d"), TotalEntries - MaxVisible),
			Bottle(0.94f), Feather());
	}
}

// ============================================================================
// BOSS BAR AND STAGE BANNER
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
		const bool bTell = !GS->BossGimmickPrompt.IsEmpty();
		DrawMallardBoard(X - 20.f, Y - 4.f, W + 40.f, bTell ? 94.f : 68.f, 36.f, Chestnut(0.96f), Bottle(0.95f));
		DrawCombatLabel(GS->BossTitle, Feather(), X, Y + 13.f, W - 76.f, 22.f, EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		DrawCombatLabel(FString::Printf(TEXT("%.0f%%"), FMath::Clamp(GS->BossHealthPercent, 0.f, 1.f) * 100.f),
			BillLit(), X + W, Y + 13.f, 68.f, 18.f, EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
		const float BarY = Y + 40.f;
		const float BarH = 17.f;
		DrawProgressBar(X, BarY, W, BarH, GS->BossHealthPercent, Crimson(), Hollow(0.96f), TEXT(""), 10);
		if (bTell)
		{
			// "PHASE 2  —  SWEEP  ·  JUMP OR DASH OUT": the phase at the left, then the active attack pill and how to answer it
			FString Phase, Tell, Move, Advice;
			if (!GS->BossGimmickPrompt.Split(TEXT("—"), &Phase, &Tell)) (GS->BossGimmickPrompt.StartsWith(TEXT("PHASE")) ? Phase : Tell) = GS->BossGimmickPrompt;
			if (!Tell.Split(TEXT("·"), &Move, &Advice)) Advice = Tell;
			Move = SentenceCase(Move);
			Advice = SentenceCase(Advice);
			const float LineY = BarY + BarH + 17.f;
			const float PhaseW = Phase.IsEmpty() ? 0.f : 74.f;
			if (PhaseW > 0.f) DrawCombatLabel(SentenceCase(Phase), Reed(), X, LineY, PhaseW, 14.f);
			const float Pt = 15.f / CachedUiScale;
			const float MoveTextW = Move.IsEmpty() ? 0.f : float(MeasureStyledText(Move, EDuckTextStyle::BadgeCompact, 13.f / CachedUiScale).X);
			const float MoveBadgeW = Move.IsEmpty() ? 0.f : MoveTextW + 18.f;
			const float Gap = MoveBadgeW > 0.f && !Advice.IsEmpty() ? 10.f : 0.f;
			const float AdviceW = Advice.IsEmpty() ? 0.f : float(MeasureStyledText(Advice, EDuckTextStyle::MenuText, Pt).X);
			const float TotalTellW = MoveBadgeW + Gap + AdviceW;
			const float Fit = FMath::Min(1.f, (W - PhaseW) / FMath::Max(1.f, TotalTellW));
			const float TellX = FMath::Max(X + PhaseW, CenterX - TotalTellW * Fit * 0.5f);
			if (MoveBadgeW > 0.f)
			{
				const float PillW = MoveBadgeW * Fit;
				DrawBoard(TellX, LineY - 11.f, PillW, 22.f, Bill());
				DrawCombatLabel(Move, Bark(), TellX + PillW * 0.5f, LineY, FMath::Max(8.f, PillW - 10.f), 13.f, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			}
			if (!Advice.IsEmpty())
			{
				DrawCombatLabel(Advice, Feather(), TellX + (MoveBadgeW + Gap) * Fit, LineY, AdviceW * Fit + 1.f, 15.f);
			}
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
		const TArray<FString> Lines = WrapStyledText(Subtitle, TextW, EDuckTextStyle::MenuText, CaptionSize / CachedUiScale);
		const float H = (Lines.IsEmpty() ? 48.f : 62.f + 24.f * Lines.Num()) * S;
		DrawMallardBoard(X, Y, W, H, 48.f * S, BottleLit(), Bottle(0.92f), Alpha);
		DrawCombatLabel(GS->BannerTitle, Feather(Alpha), CenterX, Y + 23.f * S,
			TextW, 24.f * S, EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		for (int32 Row = 0; Row < Lines.Num(); ++Row)
		{
			DrawCombatLabel(Lines[Row], Feather(Alpha), CenterX, Y + (66.f + Row * 24.f) * S,
				TextW, CaptionSize, EDuckTextAlign::Center);
		}
	}
}

// ============================================================================
// COMPASS TO THE BOSS, THE WAY OUT AND THE NEXT RACE GATE (never to a rift that has to be found)
// ============================================================================

AActor* ADuckHUD::FindCompassTarget(const UWorld* World)
{
	const ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return nullptr;
	if (GS->StagePhase == EDuckStagePhase::BossFight)
	{
		if (!GS->bBossActive || GS->bBossMasked) return nullptr;
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It)
		{
			if (!It->IsDead()) return const_cast<AActor*>(It->GetCompassPoint());
		}
		return nullptr;
	}
	for (TActorIterator<ADuckBossPortal> It(World); It; ++It)
	{
		if (It->bPortalActive && !It->IsHiddenRift()) return *It;
	}
	return nullptr;
}

void ADuckHUD::DrawObjectiveCompass()
{
	APlayerController* PC = GetOwningPlayerController();
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;
	if (!PC || !PlayerPawn || !GetWorld()) return;

	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	const bool bInBossFight = (GS && GS->StagePhase == EDuckStagePhase::BossFight);

	// Use the same compass area when the boss blinks behind the player.
	// Hide the marker as soon as the boss re-enters the camera view.
	const AActor* Target = FindCompassTarget(GetWorld());
	const auto* PS = PC->GetPlayerState<ADuckPlayerState>();
	const auto* Visit = PS && GS && GS->StagePhase == EDuckStagePhase::Haven ? PS->GetHaven() : nullptr;
	const bool bRacing = Visit && Visit->IsRacing();
	if (!Target && !bRacing) return;
	const FVector TargetBase = bRacing ? ADuckHaven::GetGate(Visit->NextGate).GetLocation() : Target->GetActorLocation();
	const FVector TargetPoint = TargetBase + FVector::UpVector * (bInBossFight ? 0.f : 340.f);
	const float DistUU = FVector::Dist(PlayerPawn->GetActorLocation(), TargetBase);
	const int32 DistMeters = FMath::Max(1, FMath::RoundToInt(DistUU / 100.f));
	const TCHAR* Marker = bInBossFight ? TEXT("Boss") :
		bRacing ? (Visit->NextGate == 0 ? TEXT("Start") : Visit->NextGate == ADuckHaven::NumSections ? TEXT("Finish") : TEXT("Next gate")) :
		Visit ? TEXT("Next stage") : TEXT("Duck Haven");
	const FString Label = FString::Printf(TEXT("%s  %d m"), Marker, DistMeters);
	const FLinearColor Accent = !bInBossFight && !bRacing ? Leaf(.96f) : BillLit(.96f);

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
	const auto* Rift = bRacing ? nullptr : Cast<ADuckBossPortal>(Target);
	const bool bTagged = Rift && DistUU <= 1400.f && Rift->IsInSight(CamLoc, PlayerPawn);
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
		if (DistUU > 600.f)
		{
			float TagY = Proj.Y - PillH - 12.f;
			TagY = PlaceMarker(Proj.X, TagY + PillH * 0.5f, PillW, PillH, Canvas->ClipY - MarginBot, true) - PillH * 0.5f;
			DrawBoard(Proj.X - PillW * 0.5f, TagY, PillW, PillH, Bottle(0.9f));
			DrawPointer(FVector2D(Proj.X, Proj.Y), FVector2D(0.f, 1.f), 9.f, Accent);
			DrawStyledText(Label, Accent, Proj.X, TagY + (PillH - LabelM.Y) * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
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

	DrawBoard(AnchorX - PillW * 0.5f, AnchorY - PillH * 0.5f, PillW, PillH, Bottle(0.9f));
	DrawPointer(FVector2D(AnchorX + Dir2D.X * (PillW * 0.5f + 12.f), AnchorY + Dir2D.Y * (PillH * 0.5f + 12.f)), Dir2D, 10.f, Accent);
	DrawStyledText(Label, Accent, AnchorX, AnchorY - LabelM.Y * 0.5f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
}

// ============================================================================
// INTERACT PROMPT (right of the hero and the crosshair)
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
			CleanLabel = FString::Printf(TEXT("Random relic · %d gold"), Cost);
			Extra.Emplace(FString::Printf(TEXT("[%s + %s] Copy %s for %d gold"), *InvKey, *KeyLabel, *Offer->DisplayName.ToString(), Cost), BillLit());
		}

		const float S = GetCombatHudScale();
		const float PillScale = FMath::Clamp(S, 0.90f, 1.25f);
		const float RowH = FMath::RoundToFloat(40.f * PillScale);
		const float ExtraPt = 14.f * PillScale / CachedUiScale;
		if (const auto* Site = Cast<ADuckEventSite>(Focus); Site && !Site->bWaiting)
		{
			Extra.Emplace(Site->Detail, Site->Type == EDuckStageEvent::CursedTrove ? SRGB(214, 150, 255) : BillLit());
		}
		if (const auto* Shop = Cast<ADuckShopOffer>(Focus); Shop && Shop->Relic)
		{
			const int32 Held = Char->GetPlayerState<ADuckPlayerState>()->GetRelicComponent()->GetRelicStacks(Shop->Relic);
			Extra.Emplace(DuckColors::GetRarityName(Shop->Relic->Rarity) + (Held ? FString::Printf(TEXT(", you have %d"), Held) : FString()),
				GetRichRarityColor(Shop->Relic->Rarity));
			if (!Shop->bDuckPower) Extra.Emplace(TEXT("This merchant sells only one item"), Reed(0.95f));
			for (const FString& Line : WrapStyledText(Shop->Relic->Description.ToString(), 340.f * PillScale, EDuckTextStyle::BodyReadable, ExtraPt))
			{
				Extra.Emplace(Line, Feather(0.9f));
			}
			if (const TArray<FString> Details = GetDetailLines(nullptr, Shop->Relic, nullptr); !Details.IsEmpty())
			{
				if (WantsDetails()) for (const FString& Line : Details) Extra.Emplace(Line, BillLit());
				else Extra.Emplace(TEXT("Hold Alt for damage details"), Reed(0.9f));
			}
		}
		const float PillH = Extra.IsEmpty() ? RowH : RowH + (7.f + 20.f * Extra.Num()) * PillScale;
		const float KeyH = FMath::RoundToFloat(26.f * PillScale);
		const FVector2D KeyM = MeasureStyledText(KeyLabel, EDuckTextStyle::BadgeCompact, 13.f);
		const float KeyW = FMath::Max(KeyH, KeyM.X + 14.f);

		const float TextPt = 16.f * PillScale;
		const float TextSizeArg = TextPt / CachedUiScale;
		// "Rift Forge · Upgrade weapon · 130 Gold": what it is, what it does, and the price in orange
		TArray<FString> Parts;
		CleanLabel.ReplaceInline(TEXT(" Gold"), TEXT(" gold"), ESearchCase::CaseSensitive);
		CleanLabel.ParseIntoArray(Parts, TEXT("·"));
		TArray<float> PartW;
		const float PartGap = 14.f * PillScale;
		float TextW = 0.f;
		for (FString& Part : Parts)
		{
			Part.TrimStartAndEndInline();
			PartW.Add(MeasureStyledText(Part, EDuckTextStyle::BodyReadable, TextSizeArg).X);
			TextW += PartW.Last() + (PartW.Num() > 1 ? PartGap : 0.f);
		}

		const float LeftPad = 14.f * PillScale;
		const float Gap = 11.f * PillScale;
		const float RightPad = 20.f * PillScale;

		// Place cleanly right of center & hero silhouette, well below Stage Card and above Ability Dock
		const float PreferredX = Canvas->ClipX * 0.5f + 116.f * S;
		const float MaxAvailW = FMath::Max(160.f, Canvas->ClipX - PreferredX - 20.f * S);
		float ExtraW = 0.f;
		for (const auto& Line : Extra) ExtraW = FMath::Max(ExtraW, float(MeasureStyledText(Line.Key, EDuckTextStyle::BodyReadable, ExtraPt).X));
		const float DesiredW = LeftPad + FMath::Max(KeyW + Gap + TextW, ExtraW) + RightPad;
		const float PillW = FMath::Clamp(DesiredW, 180.f * PillScale, FMath::Min(420.f * PillScale, MaxAvailW));
		const float PillX = FMath::Clamp(PreferredX, Canvas->ClipX * 0.5f + 64.f * S, Canvas->ClipX - PillW - 18.f * S);
		const FBox2D StageCard = GetStageCardRect();
		const float PillY = FMath::Clamp(Canvas->ClipY * 0.56f, StageCard.Max.Y + 18.f, GetAbilityDockTopY() - PillH - 36.f);

		DrawBoard(PillX, PillY, PillW, PillH, Bottle(0.94f), 4.f * PillScale);

		// Dynamic rebound Interact keycap badge + prompt label
		const float KeyX = PillX + LeftPad;
		const float KeyY = PillY + (RowH - KeyH) * 0.5f;
		DrawPillBadge(
			KeyX, KeyY, KeyW, KeyH,
			KeyLabel, Bill(), Bark());

		const float LabelX = KeyX + KeyW + Gap;
		const float LabelMaxW = FMath::Max(40.f, (PillX + PillW - RightPad) - LabelX);
		const float Fit = FMath::Min(1.f, LabelMaxW / FMath::Max(1.f, TextW));
		float PartX = LabelX;
		for (int32 I = 0; I < Parts.Num(); ++I)
		{
			const bool bPrice = I > 0 && (Parts[I].EndsWith(TEXT("gold")) || Parts[I].StartsWith(TEXT("Free")));
			DrawCombatLabel(Parts[I], I == 0 ? Feather() : bPrice ? BillLit() : Reed(), PartX, PillY + RowH * 0.5f,
				PartW[I] * Fit + 1.f, TextPt, EDuckTextAlign::Left, EDuckTextStyle::BodyReadable);
			PartX += (PartW[I] + PartGap) * Fit;
		}
		for (int32 I = 0; I < Extra.Num(); ++I)
		{
			DrawCombatLabel(Extra[I].Key, Extra[I].Value, KeyX, PillY + RowH + (9.f + 20.f * I) * PillScale,
				PillW - LeftPad - RightPad, 14.f * PillScale, EDuckTextAlign::Left, EDuckTextStyle::BodyReadable);
		}
	}
}

// ============================================================================
// A NEW RELIC OR ITEM: the board drops in, the icon pops, and it lifts away again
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
	const bool bStageBanner = GS && !GS->BannerTitle.IsEmpty() && ((PartyView.bInParty && GS->StagePhase == EDuckStagePhase::TeamWipe) || GS->BannerExpireServerTime > GS->GetServerWorldTimeSeconds());
	const float HudScale = GetCombatHudScale();
	float BaseY = bBossActive ? 118.f : 96.f;
	if (bStageBanner) BaseY = FMath::Max(BaseY, (bBossActive ? 226.f : 154.f) * HudScale);
	if (const auto* PC = Cast<ADuckPlayerController>(GetOwningPlayerController()))
	{
		// Leave the altar's tiles and the race clock readable.
		const auto* PS = PC->GetPlayerState<ADuckPlayerState>();
		if (PC->HavenPanel.IsSet()) BaseY = Canvas->ClipY * 0.715f;
		else if (PS && PS->GetHaven()->IsRacing()) BaseY = FMath::Max(BaseY, Canvas->ClipY * 0.21f);
	}

	const float T = Banner.Elapsed;
	constexpr float Phase1End = 0.32f;
	constexpr float Phase2End = 2.50f;
	const float Phase3Len = FMath::Max(0.1f, Banner.Duration - Phase2End);

	float IconScale = 1.0f;
	float MasterAlpha = 1.0f;
	float DriftY = 0.f;

	if (T < Phase1End)
	{
		const float P1 = FMath::Clamp(T / Phase1End, 0.f, 1.f);
		DriftY = -14.f * (1.f - EaseOutCubic(P1));
		IconScale = FMath::Lerp(0.35f, 1.00f, EaseOutBack(P1));
		MasterAlpha = FMath::Clamp(P1 / 0.55f, 0.f, 1.f);
	}
	else if (T > Phase2End)
	{
		const float P3 = FMath::Clamp((T - Phase2End) / Phase3Len, 0.f, 1.f);
		DriftY = -16.f * (P3 * P3 * (3.f - 2.f * P3));
		MasterAlpha = 1.f - FMath::Pow(P3, 3.f);
	}

	const float FullW = FMath::Clamp(Canvas->ClipX * 0.47f, 420.f, 640.f);
	const float TextMaxW = FullW - 148.f;
	const auto Summary = WrapStyledText(Banner.SummaryLine, TextMaxW, EDuckTextStyle::BodyReadable, 14.f);
	const float LineHeight = MeasureStyledText(TEXT("Ag"), EDuckTextStyle::BodyReadable, 14.f).Y + 2.f;
	const float FullH = FMath::Max(92.f, 74.f + LineHeight * Summary.Num());
	const float BandX = (Canvas->ClipX - FullW) * 0.5f;
	const float BandY = BaseY + DriftY;

	DrawBoard(BandX, BandY, FullW, FullH, Bottle(0.95f * MasterAlpha), 4.f);
	const float BannerC = DuckHudGeom::ComputeChamfer(Canvas, FullW, FullH, 0.16f, 10.f);
	DrawRect(WithAlpha(Banner.RarityColor, 0.92f * MasterAlpha), BandX + 2.f, BandY + BannerC, 4.f, FMath::Max(8.f, FullH - 4.f - BannerC * 2.f));
	const float BaseIconSz = 68.f;
	const float IconCenterX = BandX + 70.f;
	const float IconCenterY = BandY + FullH * 0.5f;
	const float DrawnIconSz = FMath::Max(16.f, BaseIconSz * IconScale);

	DrawSlot(
		IconCenterX - DrawnIconSz * 0.5f,
		IconCenterY - DrawnIconSz * 0.5f,
		DrawnIconSz,
		Banner.RarityColor,
		true,
		Banner.IconTex.Get(),
		Banner.FallbackGlyph,
		MasterAlpha);

	const float TextX = BandX + 120.f;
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
		Feather(MasterAlpha),
		TextX, BandY + 30.f,
		TextMaxW,
		EDuckTextStyle::HeroTitle,
		EDuckTextAlign::Left,
		24.f);

	for (int32 Line = 0; Line < Summary.Num(); ++Line)
	{
		DrawFittedText(
			Summary[Line],
			Reed(0.96f * MasterAlpha),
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

		const bool bMiniboss = Enemy->IsMiniboss();
		const FVector WorldPos = Enemy->GetActorLocation() + FVector(0.f, 0.f, bMiniboss ? Enemy->GetSimpleCollisionHalfHeight() * 2.f : 145.f * Enemy->GetActorScale3D().Z);
		const FVector Proj = Project(WorldPos);
		if (Proj.Z <= 0.f || Proj.X < 0.f || Proj.X > Canvas->ClipX || Proj.Y < 0.f || Proj.Y > Canvas->ClipY) continue;
		// A patrol moving behind a ruin should not announce itself through the wall.
		if (GetWorld()->LineTraceTestByObjectType(Eye, Enemy->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic), Sight)) continue;

		const bool bRival = Enemy->IsA<ADuckRivalDuck>();
		const bool bElite = bRival || Enemy->EliteAffix != EDuckEliteAffix::None;
		if (bMiniboss)
		{
			// Seen from afar as well, in a frame of its own
			const float S = GetCombatHudScale();
			const float Wide = 210.f * S, High = 12.f * S, Left = Proj.X - Wide * .5f;
			const FLinearColor Tint = bElite ? DuckColors::GetEliteColor(Enemy->EliteAffix) : SRGB(255, 132, 48);
			DrawProgressBar(Left, Proj.Y, Wide, High, Enemy->GetHealthPercent(), Tint, Hollow(0.96f), TEXT(""), 5);
			DrawStyledText(Enemy->DisplayTitle, bElite ? Tint : Feather(), Proj.X, Proj.Y - MeasureStyledText(Enemy->DisplayTitle, EDuckTextStyle::SectionHeader, 18.f).Y - 2.f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Center, 18.f);
			continue;
		}
		const float W = bElite ? 104.f : 72.f;
		const float X = Proj.X - W * 0.5f;
		const float Y = Proj.Y;
		const FLinearColor BarCol = bRival ? SRGB(255, 142, 74) : bElite
			? DuckColors::GetEliteColor(Enemy->EliteAffix)
			: Danger(1.f);

		DrawProgressBar(X, Y, W, 7.f, Enemy->GetHealthPercent(), BarCol, Hollow(0.92f), TEXT(""), 0);
		// The rival's name is on its event marker.
		if (bElite && !bRival)
		{
			DrawStyledText(Enemy->DisplayTitle, BarCol, Proj.X, Y - MeasureStyledText(Enemy->DisplayTitle, EDuckTextStyle::BadgeCompact, 13.f).Y - 1.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 13.f);
		}
	}


	// A rift shows its name only to a player who stands near it and sees it.
	for (TActorIterator<ADuckBossPortal> It(GetWorld()); It; ++It)
	{
		const ADuckBossPortal* Portal = *It;
		if (!Portal->bPortalActive || !PlayerPawn || FVector::Dist(PlayerLoc, Portal->GetActorLocation()) > 1400.f) continue;

		// Above the ring. Right in front of it the prompt says what it is.
		const FVector Proj = Project(Portal->GetRiftTop() + FVector(0.f, 0.f, 40.f));
		if (Proj.Z <= 0.f || Proj.X < 0.f || Proj.X > Canvas->ClipX || Proj.Y < Canvas->ClipY * 0.13f) continue;
		FVector ViewSpot;
		FRotator ViewTurn;
		GetOwningPlayerController()->GetPlayerViewPoint(ViewSpot, ViewTurn);
		if (!Portal->IsInSight(ViewSpot, PlayerPawn)) continue;

		const auto* Stage = GetWorld()->GetGameState<ADuckGameState>();
		const bool bFinale = Stage && DuckCampaign::IsFinale(Stage->StageIndex);
		const FString Tag = Portal->PortalMode == EDuckPortalMode::EnterBossArena ? TEXT("Boss rift")
			: Portal->PortalMode == EDuckPortalMode::LoopWithoutBoss ? TEXT("Loop rift, skips Malcor")
			: bFinale && !IsPartyGuest() ? TEXT("Loop rift, or [Home] to take the egg home") : bFinale ? TEXT("Loop rift") : TEXT("Next stage");
		const FLinearColor Col = (Portal->PortalMode == EDuckPortalMode::EnterBossArena) ? Bill(1.f) : Leaf(1.f);
		DrawStyledText(Tag, Col, Proj.X, Proj.Y, EDuckTextStyle::SectionHeader, EDuckTextAlign::Center, 16.f);
	}
}

// ============================================================================
// FLOATING DAMAGE NUMBERS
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
			const float PopT = FMath::Clamp(Elapsed / 0.14f, 0.f, 1.f);
			const float ScalePop = FMath::Lerp(1.38f, 1.00f, EaseOutCubic(PopT));
			DrawStyledText(
				Txt,
				CritYellow(FadeAlpha),
				Proj.X, Proj.Y,
				EDuckTextStyle::DamageCrit,
				EDuckTextAlign::Center,
				32.f,
				ScalePop);
		}
		else
		{
			const FLinearColor Col = Num.Data.bIsHeal
				? Leaf(FadeAlpha)
				: Feather(FadeAlpha);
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
// HOLD [TAB]: EVERYONE'S GEAR AND RELICS, AND YOUR STATS
// ============================================================================

void ADuckHUD::DrawSandboxPanel(ADuckPlayerController* PC, ADuckPlayerState* PS)
{
	auto* Registry = UDuckContentRegistry::Get(GetWorld());
	const auto* Relics = PS ? PS->GetRelicComponent() : nullptr;
	const auto* Inv = PS ? PS->GetInventoryComponent() : nullptr;
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!Registry || !Relics || !Inv || !GS || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	// Draw and hit-test in the same centered 720p space on wide and narrow displays.
	constexpr float PanelW = 1240.f, PanelH = 688.f, Left = 24.f, Right = PanelW - 24.f;
	const float S = FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 720.f);
	const FMenuSpace U(*this, (Canvas->ClipX - PanelW * S) * 0.5f, (Canvas->ClipY - PanelH * S) * 0.5f, S, PC);
	const bool bAdd = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const bool bRemove = PC->WasInputKeyJustPressed(EKeys::RightMouseButton);
	FString Hint;
	auto Button = [&](float L, float T, float W, float H, const FString& Text, bool bActive = false, const FString& Help = FString())
	{
		const bool bHot = U.Over(L, T, W, H);
		U.Button(Text, L, T, W, H, 15.f, bActive, bHot);
		if (bHot && !Help.IsEmpty()) Hint = Help;
		return bHot && bAdd;
	};
	DrawWindow(U.X, U.Y, S, PanelW, PanelH, 70.f);
	U.Text(TEXT("Sandbox"), Left + 4.f, 36.f, 31.f, 190.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	const TCHAR* TabNames[] = {TEXT("Relics"), TEXT("Gear"), TEXT("Levels")};
	for (int32 Tab = 0; Tab < UE_ARRAY_COUNT(TabNames); ++Tab)
	{
		if (Button(236.f + 106.f * Tab, 16.f, 100.f, 42.f, TabNames[Tab], PC->SandboxTab == Tab))
		{
			PC->SandboxTab = Tab;
			PC->bSandboxSearching = false;
			SandboxSelection = 0;
			SandboxScroll = 0;
		}
	}
	// What happens in the world, what happens to you, and the way out
	auto DrawFooter = [&](const FString& DefaultHint)
	{
		constexpr float T = 626.f, H = 46.f;
		U.Fill(BrassRule(0.45f), Left, 585.f, Right - Left, 1.5f);
		const FString Boss = ADuckBossCharacter::GetStageBossTitle(GS->StageIndex);
		if (Button(24.f, T, 120.f, H, TEXT("Fight boss"), true, FString::Printf(TEXT("Fight %s, the boss of this level, as often as you like. You keep your build."), *Boss))) PC->FightSandboxBoss();
		if (Button(152.f, T, 166.f, H, TEXT("Spawn miniboss"), false, TEXT("A miniboss comes near you. Each time it is another one."))) PC->SpawnSandboxMiniboss();
		if (Button(326.f, T, 130.f, H, TEXT("Spawn pack"), false, TEXT("A pack of enemies comes near you."))) PC->SpawnSandboxPack();
		if (Button(478.f, T, 206.f, H, FString(), false, TEXT("While it is on, nothing takes your last point of health.")))
			PC->bSandboxImmortal = !PC->bSandboxImmortal;
		U.Text(PC->bSandboxImmortal ? TEXT("Death protection on") : TEXT("Death protection off"), 514.f, T + H * 0.46f, 15.f, 164.f, Feather());
		U.Disc(Hollow(), 498.f, T + H * 0.46f, 8.f, 8.f, 24);
		U.Disc(PC->bSandboxImmortal ? Leaf() : Faded(0.5f), 498.f, T + H * 0.46f, 5.5f, 5.5f, 24);
		if (Button(692.f, T, 138.f, H, TEXT("Reset combat"), false, TEXT("Removes enemies and the boss and heals you. You keep your build."))) PC->ResetSandboxCombat();
		if (Button(838.f, T, 120.f, H, TEXT("Clear relics"), false, TEXT("Takes all relics away. Gear stays."))) PC->ClearSandboxRelics();
		if (Button(980.f, T, 112.f, H, TEXT("Main menu"))) PC->ServerReturnToMainMenu();
		if (Button(1100.f, T, 116.f, H, TEXT("[B] Resume"), true)) PC->ToggleSandboxPanel();
		const bool bNews = Hint.IsEmpty() && !PC->SandboxFeedback.IsEmpty();
		U.Text(!Hint.IsEmpty() ? Hint : bNews ? PC->SandboxFeedback : DefaultHint, Left + 4.f, 606.f, 15.f, Right - Left - 8.f, bNews ? BillLit() : !Hint.IsEmpty() ? Feather() : Reed());
	};

	if (PC->SandboxTab == 2)
	{
		int32 Chosen = 0;
		for (int32 Stage = 1; Stage <= DuckCampaign::Length; ++Stage)
		{
			const auto* Theme = Registry->GetThemeForStage(Stage);
			if (!Theme) continue;
			const uint32 Key = HashCombineFast(0x5A2Du, Stage);
			const float In = Enter(Key, 0.22f, (Stage - 1) * 0.02f);
			if (In <= 0.f) continue;
			constexpr float H = 90.f;
			const float T = 86.f + 98.f * (Stage - 1);
			const float L = Left + (1.f - In) * 18.f;
			constexpr float W = Right - Left;
			const bool bHere = GS->StageIndex == Stage;
			const bool bHot = U.Over(Left, T, W, H);
			const float Lit = Ease(HashCombineFast(Key, 7u), bHot ? 1.f : 0.f);
			if (bHot && bAdd) Chosen = Stage;
			if (bHot) U.Focus(L, T, W, H);
			U.Board(FMath::Lerp(bHere ? Plank() : BottleLit(), Plank(), Lit), L, T, W, H, 4.f);
			if (bHere) U.Fill(Bill(), L + 4.f, T + 12.f, 5.f, H - 26.f);
			U.Text(FString::FromInt(Stage), L + 50.f, T + 43.f, 48.f, 60.f, bHere ? BillLit() : Feather(), EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
			U.Text(Theme->DisplayName.ToString(), L + 100.f, T + 28.f, 25.f, 480.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(Theme->Description.ToString(), L + 100.f, T + 60.f, 15.f, 880.f, Reed());
			U.Text(ADuckBossCharacter::GetStageBossTitle(Stage), L + W - 24.f, T + 28.f, 17.f, 340.f, Feather(), EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
			U.Text(bHot ? (bHere ? TEXT("Click for a new map") : TEXT("Click to go there")) : bHere ? TEXT("You are here") : TEXT("Boss"), L + W - 24.f, T + 60.f, 15.f, 340.f,
				bHere || bHot ? BillLit() : Reed(), EDuckTextAlign::Right);
		}
		DrawFooter(TEXT("Click a level to go there. You keep your relics and gear, and every visit makes a new map."));
		// Last: this replaces the world the panel was drawn over.
		if (Chosen && PC->bSandboxPanelOpen) PC->GoToSandboxStage(Chosen);
		return;
	}

	// --- Search, and one row of filters ---
	const bool bGear = PC->SandboxTab == 1;
	auto& Filter = PC->SandboxFilters[PC->SandboxTab];
	constexpr float SearchX = 562.f, SearchW = Right - SearchX;
	const bool bSearchHover = U.Over(SearchX, 16.f, SearchW, 42.f);
	if (bAdd || bRemove) PC->bSandboxSearching = bAdd && bSearchHover;
	if (PC->bSandboxSearching || bSearchHover) U.Focus(SearchX, 16.f, SearchW, 42.f);
	U.Board(Hollow(), SearchX, 16.f, SearchW, 42.f);
	const bool bPrompt = Filter.Query.IsEmpty() && !PC->bSandboxSearching;
	U.Text(bPrompt ? FString(TEXT("[/] Search by name or effect")) : Filter.Query.Right(48) + (PC->bSandboxSearching ? TEXT("|") : TEXT("")),
		SearchX + 16.f, 37.f, 17.f, SearchW - 32.f, bPrompt ? Reed() : Feather());

	constexpr float RowT = 82.f, RowH = 32.f;
	auto Chip = [&](float L, float W, const FString& Text, bool bOn)
	{
		const bool bHot = U.Over(L, RowT, W, RowH);
		const float Lit = Ease(HashCombineFast(0xC41Fu, FMath::RoundToInt(L)), bHot ? 1.f : 0.f);
		U.Board(bOn ? FMath::Lerp(Bill(), BillLit(), Lit) : FMath::Lerp(BottleLit(), ScaleRGB(Plank(), 1.3f, 1.f), Lit), L, RowT, W, RowH);
		U.Text(Text, L + W * 0.5f, RowT + RowH * 0.5f, 14.f, W - 2.f, ButtonInk(bOn), EDuckTextAlign::Center);
		return bHot && bAdd;
	};
	if (!bGear)
	{
		float L = Left;
		for (int32 I = 0; I < static_cast<int32>(DuckSandbox::ETag::Count); ++I)
		{
			const auto Tag = static_cast<DuckSandbox::ETag>(I);
			const uint32 Bit = DuckSandbox::Bit(Tag);
			if (Chip(L, 75.f, DuckSandbox::Label(Tag), (Filter.Tags & Bit) != 0)) Filter.Tags ^= Bit;
			L += 79.f;
		}
		// Only says something once two filters are on.
		if (FMath::CountBits(Filter.Tags) > 1 && Chip(L + 6.f, 92.f, Filter.bMatchAll ? TEXT("Match all") : TEXT("Match any"), false)) Filter.bMatchAll = !Filter.bMatchAll;
	}
	if ((Filter.Tags || !Filter.Query.IsEmpty()) && Chip(bGear ? Left : 916.f, 58.f, TEXT("Clear"), false))
	{
		Filter.Query.Reset();
		Filter.Tags = 0;
		Filter.bMatchAll = false;
	}
	const struct { const TCHAR* Title; DuckSandbox::ESort Order; float W; } Sorts[] = {
		{TEXT("Synergy"), DuckSandbox::ESort::Synergy, 80.f}, {TEXT("Rarity"), DuckSandbox::ESort::Rarity, 68.f}, {TEXT("A-Z"), DuckSandbox::ESort::Name, 54.f}};
	float SortX = Right;
	for (const auto& Sort : Sorts)
	{
		if (bGear && Sort.Order == DuckSandbox::ESort::Synergy) continue;
		SortX -= Sort.W;
		if (Chip(SortX, Sort.W, Sort.Title, Filter.Sort == Sort.Order)) Filter.Sort = Sort.Order;
		SortX -= 4.f;
	}
	U.Text(TEXT("Sort"), SortX - 6.f, RowT + RowH * 0.5f, 14.f, 50.f, Reed(), EDuckTextAlign::Right);

	// --- The grid. The wheel and the arrow keys scroll it. ---
	const TArray<DuckSandbox::FChoice> Choices = DuckSandbox::BuildChoices(*Registry, Relics, PC->SandboxTab, Filter, Inv);
	constexpr float GridT = 128.f, GridH = 446.f, GridW = 776.f;
	const int32 Columns = bGear ? 2 : 4;
	const int32 Shown = bGear ? 6 : 5;
	const float Pitch = GridW / Columns;
	const float Step = (GridH + 8.f) / Shown;
	const int32 Rows = FMath::DivideAndRoundUp(Choices.Num(), Columns);
	if (!PC->bSandboxSearching)
	{
		const bool bOver = U.Over(Left, GridT, GridW + 18.f, GridH);
		if (PC->WasInputKeyJustPressed(EKeys::Down) || (bOver && PC->WasInputKeyJustPressed(EKeys::MouseScrollDown))) ++SandboxScroll;
		if (PC->WasInputKeyJustPressed(EKeys::Up) || (bOver && PC->WasInputKeyJustPressed(EKeys::MouseScrollUp))) --SandboxScroll;
		if (PC->WasInputKeyJustPressed(EKeys::PageDown)) SandboxScroll += Shown;
		if (PC->WasInputKeyJustPressed(EKeys::PageUp)) SandboxScroll -= Shown;
	}
	SandboxScroll = FMath::Clamp(SandboxScroll, 0, FMath::Max(0, Rows - Shown));
	SandboxSelection = FMath::Clamp(SandboxSelection, 0, FMath::Max(0, Choices.Num() - 1));
	if (Choices.IsEmpty())
	{
		U.Text(TEXT("Nothing matches"), Left + GridW * 0.5f, GridT + 170.f, 28.f, GridW - 40.f, Feather(), EDuckTextAlign::Center, EDuckTextStyle::SectionHeader);
		U.Text(TEXT("Use fewer filters or clear the search."), Left + GridW * 0.5f, GridT + 206.f, 17.f, GridW - 40.f, Reed(), EDuckTextAlign::Center);
	}
	for (int32 I = SandboxScroll * Columns; I < FMath::Min(Choices.Num(), (SandboxScroll + Shown) * Columns); ++I)
	{
		const auto& Choice = Choices[I];
		const int32 Row = I / Columns - SandboxScroll;
		const float L = Left + (I % Columns) * Pitch;
		const float T = GridT + Row * Step;
		const float W = Pitch - 8.f;
		const float H = Step - 8.f;
		const bool bHover = U.Over(L, T, W, H);
		if (bHover)
		{
			SandboxSelection = I;
			if (Choice.Relic && (bAdd || bRemove)) PC->AdjustSandboxRelic(Choice.Relic, bAdd ? 1 : -1);
			if (Choice.Item && bAdd) PC->EquipSandboxItem(Choice.Item);
		}
		const uint32 Key = HashCombineFast(GetTypeHash(Choice.Name), 0x6B1Du + PC->SandboxTab);
		const float In = Enter(Key, 0.2f, Row * 0.018f);
		const float Lit = Ease(Key, bHover ? 1.f : 0.f);
		if (In <= 0.f) continue;
		const float DL = L + (1.f - In) * 14.f;
		const int32 Stacks = Choice.Relic ? Relics->GetRelicStacks(Choice.Relic) : 0;
		const bool bOwned = Stacks > 0 || (Choice.Item && (Inv->EquippedWeapon == Choice.Item || Inv->ActiveItem == Choice.Item));
		const FLinearColor Tint = GetRichRarityColor(Choice.Rarity);
		if (SandboxSelection == I) U.Focus(DL, T, W, H);
		U.Board(FMath::Lerp(bOwned ? Plank() : BottleLit(0.55f), ScaleRGB(Plank(), 1.25f, 1.f), Lit), DL, T, W, H);
		if (bOwned) U.Fill(Bill(), DL + 3.f, T + 10.f, 4.f, H - 20.f);
		const float Icon = Choice.Relic ? 54.f : H - 20.f;
		const float IconY = T + (H - Icon) * 0.5f - 1.f;
		if (Choice.Relic) DrawRelicIconOrEmblem(Choice.Relic, U.X + (DL + 11.f) * S, U.Y + IconY * S, Icon * S);
		else DrawItemEmblem(Choice.Item, U.X + (DL + 11.f) * S, U.Y + IconY * S, Icon * S);
		const float TextL = DL + Icon + 19.f;
		const float TextW = DL + W - 3.f - TextL;
		if (Choice.Item)
		{
			U.Text(Choice.Name, TextL, T + H * 0.34f, 20.f, TextW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(Choice.Item->Category == EDuckItemCategory::Weapon ? TEXT("Weapon") : TEXT("Active item"), TextL, T + H * 0.72f, 14.f, TextW - 84.f, Tint);
			if (bOwned) U.Text(TEXT("Equipped"), DL + W - 12.f, T + H * 0.72f, 14.f, 80.f, BillLit(), EDuckTextAlign::Right);
			continue;
		}
		// Long names take two lines instead of shrinking.
		const bool bTwo = WrapStyledText(Choice.Name, TextW * S, EDuckTextStyle::MenuText, 15.f * S / CachedUiScale).Num() > 1;
		U.Paragraph(Choice.Name, TextL, T + (bTwo ? 17.f : 27.f), 15.f, 18.f, TextW, 2, Feather());
		FString Info = Filter.Sort == DuckSandbox::ESort::Synergy ? DuckSandbox::TagLine(Choice.Tags) : FString();
		if (Info.IsEmpty()) Info = DuckColors::GetRarityName(Choice.Rarity);
		U.Text(Info, TextL, T + (bTwo ? 58.f : 52.f), 13.f, TextW - (Stacks ? 36.f : 0.f), Tint);
		if (Stacks)
		{
			U.Board(Bill(), DL + W - 42.f, T + H - 29.f, 34.f, 22.f);
			U.Text(FString::Printf(TEXT("x%d"), Stacks), DL + W - 25.f, T + H - 18.f, 15.f, 32.f, Bark(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
		}
	}
	if (Rows > Shown)
	{
		constexpr float TrackX = Left + GridW + 2.f;
		const float Part = float(Shown) / Rows;
		const float At = Ease(0x5C11u, float(SandboxScroll) / Rows);
		U.Fill(Hollow(), TrackX, GridT, 6.f, GridH);
		U.Fill(BrassRule(), TrackX, GridT + GridH * At, 6.f, GridH * Part);
	}

	// --- What it does ---
	constexpr float DX = 826.f, DW = Right - DX, DIn = DX + 20.f, DInW = DW - 40.f;
	U.Board(Hollow(0.8f), DX, GridT, DW, GridH);
	constexpr float SynergyY = GridT + 322.f;
	if (Choices.IsValidIndex(SandboxSelection))
	{
		const auto& Selected = Choices[SandboxSelection];
		constexpr float Art = 104.f;
		const float In = Enter(HashCombineFast(GetTypeHash(Selected.Name), 0xDE7Au), 0.16f);
		const float AX = DIn + (1.f - In) * 12.f;
		if (Selected.Relic) DrawRelicIconOrEmblem(Selected.Relic, U.X + AX * S, U.Y + (GridT + 20.f) * S, Art * S);
		else DrawItemEmblem(Selected.Item, U.X + AX * S, U.Y + (GridT + 20.f) * S, Art * S);
		constexpr float TX = DIn + Art + 18.f, TW = DInW - Art - 18.f;
		const int32 NameLines = FMath::Min(2, WrapStyledText(Selected.Name, TW * 0.86f * S, EDuckTextStyle::MenuText, 26.f * S / CachedUiScale).Num());
		if (NameLines > 1)
		{
			FString First, Second;
			Selected.Name.Split(TEXT(" "), &First, &Second, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
			U.Text(First, TX, GridT + 36.f, 26.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Text(Second, TX, GridT + 64.f, 26.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		}
		else U.Text(Selected.Name, TX, GridT + 48.f, 28.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		const FString Kind = Selected.Relic ? TEXT(" relic") : Selected.Item->Category == EDuckItemCategory::Weapon ? TEXT(" weapon") : TEXT(" active item");
		U.Text(DuckColors::GetRarityName(Selected.Rarity) + Kind, TX, GridT + 91.f, 16.f, TW, GetRichRarityColor(Selected.Rarity));
		const FString Tags = Selected.Relic ? DuckSandbox::TagLine(Selected.Tags) : FString();
		if (!Tags.IsEmpty()) U.Text(Tags, TX, GridT + 113.f, 14.f, TW, Reed());
		DrawExplanation(U, (Selected.Relic ? Selected.Relic->Description : Selected.Item->Description).ToString(), Selected.Relic, Selected.Item, nullptr,
			DIn, GridT + 142.f, DInW, SynergyY - GridT - 152.f, 19.f);
	}
	{
		const FDuckSynergyProfile Profile = Relics->GetSynergyProfile();
		const bool bTriggers = Profile.HasAnyTrigger();
		const TArray<FString> Modifiers = Profile.GetActiveModifierLabels();
		U.Fill(BrassRule(0.5f), DIn, SynergyY, DInW, 1.5f);
		U.Text(TEXT("Your build"), DIn, SynergyY + 21.f, 18.f, DInW * 0.6f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		const int32 Held = Relics->GetTotalRelicCount();
		U.Text(FString::Printf(TEXT("%d %s"), Held, Held == 1 ? TEXT("relic") : TEXT("relics")), DIn + DInW, SynergyY + 21.f, 15.f, DInW * 0.4f, Reed(), EDuckTextAlign::Right);
		FString Words = Modifiers.IsEmpty() ? FString() : TEXT("Shots: ") + FString::Join(Modifiers, TEXT(", ")) + TEXT(". ");
		if (bTriggers) Words += ExtraAttackHints(Profile);
		else if (Modifiers.IsEmpty()) Words = TEXT("No shot effects yet. Kingfisher Beak is a good start: it makes shots pierce.");
		DrawExplanation(U, Words, nullptr, nullptr, nullptr, DIn, SynergyY + 40.f, DInW, GridT + GridH - SynergyY - 48.f, 15.f);
	}

	DrawFooter(bGear
		? TEXT("Click to equip. Weapons change your stats and what Echoing Armory shoots.")
		: TEXT("Left click adds one, right click takes one away. AP is Attack Power, [+] is for each extra copy."));
}

void ADuckHUD::DrawInventoryDashboard(ADuckPlayerState* PS)
{
	const UDuckAttributeSet* AS = PS ? PS->GetDuckAttributeSet() : nullptr;
	if (!AS || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	const ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();

	// Your own row first. Pointing at somebody shows their relics, until the page closes or you point at another.
	TArray<const ADuckPlayerState*> Players = {PS};
	for (const TWeakObjectPtr<ADuckPlayerState>& Member : PartyView.Members)
	{
		if (Member.IsValid()) Players.AddUnique(Member.Get());
	}
	const bool bParty = Players.Num() > 1;
	const double Now = FPlatformTime::Seconds();
	if (Now - InventorySeen > 0.25)
	{
		InventoryHolder = PS;
		InventoryPick = NAME_None;
	}
	InventorySeen = Now;
	if (!Players.Contains(InventoryHolder.Get())) InventoryHolder = PS;

	// The page ends above the ability bar and your health, which stay in use.
	constexpr float W = 1216.f;
	const float S = FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 720.f);
	const float In = Enter(0x7AB1u, 0.18f);
	const float Floor = FMath::Min(GetAbilityDockTopY() - 30.f, Canvas->ClipY - 132.f * GetCombatHudScale());
	const float H = FMath::Clamp(Floor / S - 20.f, 420.f, 620.f);
	const FMenuSpace U(*this, (Canvas->ClipX - W * S) * 0.5f, (12.f - 14.f * (1.f - In)) * S, S, PC);
	constexpr float HeadH = 48.f;
	DrawMallardBoard(U.X, U.Y, W * S, H * S, HeadH * S, BottleLit(0.97f), Bottle(0.96f));

	// --- Where the run is ---
	{
		FString Run;
		if (GS)
		{
			const int32 Elapsed = FMath::Max(0, FMath::FloorToInt(GS->RunElapsedSeconds));
			Run = FString::Printf(TEXT("Stage %d, %s"), GS->StageIndex, *SentenceCase(GS->ActiveThemeName));
			U.Text(FString::Printf(TEXT("%s %.1fx    %02d:%02d"), *GS->GetThreatTierLabel(), GS->GetShownThreat(), Elapsed / 60, Elapsed % 60),
				W - 26.f, HeadH * 0.5f - 1.f, 18.f, 420.f, Feather(), EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
		}
		// Next to a chest that can copy a relic, Tab says which one.
		auto* Char = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
		FText Prompt;
		int32 Cost = 0;
		const auto* Chest = Char ? Cast<ADuckLootChest>(Char->FindFocusedInteractable(Prompt, Cost)) : nullptr;
		const auto* Offer = Chest ? Chest->GetStackOffer(Char) : nullptr;
		if (Offer) Run = FString::Printf(TEXT("[%s] Copy %s for %d gold"), *PC->GetBoundKeyLabel(EDuckBindableAction::Interact), *Offer->DisplayName.ToString(), Cost);
		U.Text(Run, 26.f, HeadH * 0.5f - 1.f, 20.f, 720.f, Offer ? BillLit() : Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	}

	// --- Left: the party, and the duck whose things these are ---
	constexpr float LX = 26.f, LW = 234.f;
	float LY = HeadH + 20.f;
	if (bParty)
	{
		const float RowH = FMath::Min(52.f, (H - LY - 226.f) / Players.Num());
		for (int32 I = 0; I < Players.Num(); ++I)
		{
			const ADuckPlayerState* Player = Players[I];
			const float Y = LY + I * RowH;
			if (U.Over(LX - 8.f, Y, LW + 16.f, RowH) && InventoryHolder != Player)
			{
				InventoryHolder = Player;
				InventoryPick = NAME_None;
			}
			const bool bShown = InventoryHolder == Player;
			const bool bDown = Player->IsDowned();
			const float Lit = Ease(HashCombineFast(0x9A17u, Player->GetUniqueID()), bShown ? 1.f : 0.f);
			if (Lit > 0.01f)
			{
				U.Board(Plank(Lit), LX - 8.f, Y, LW + 16.f, RowH - 4.f);
				U.Fill(Bill(Lit), LX - 5.f, Y + 8.f, 4.f, RowH - 20.f);
			}
			const float Face = RowH - 14.f;
			U.Portrait(GetPortraitForPlayer(Player), LX + 8.f, Y + 5.f, Face, bDown ? Danger() : GetPlayerColor(Player), bDown ? SRGB(150, 110, 108) : FLinearColor::White, 1.5f);
			const float TX = LX + Face + 20.f;
			const int32 Held = Player->GetRelicComponent() ? Player->GetRelicComponent()->GetTotalRelicCount() : 0;
			U.Name(CleanPlayerName(Player->GetPlayerName()), TX, Y + RowH * 0.28f, 17.f, LX + LW - TX, bDown ? Danger() : Feather(), EDuckTextStyle::SectionHeader);
			U.Text(FString::Printf(TEXT("Level %d, %d %s"), Player->GetRunLevel(), Held, Held == 1 ? TEXT("relic") : TEXT("relics")), TX, Y + RowH * 0.65f, 13.5f, LX + LW - TX, Reed());
		}
		LY += Players.Num() * RowH + 16.f;
	}
	const ADuckPlayerState* Holder = InventoryHolder.Get();
	const UDuckCharacterClassData* Class = Holder->GetSelectedClass();
	const UDuckInventoryComponent* Inv = Holder->GetInventoryComponent();
	const UDuckRelicComponent* Held = Holder->GetRelicComponent();
	const FString Champion = Class ? Class->DisplayName.ToString() : FString(TEXT("Duck"));
	const FString Purse = FString::Printf(TEXT("%d gold"), Inv ? Inv->Gold : 0);
	const FString Kills = FString::Printf(TEXT("%d %s"), Holder->GetKills(), Holder->GetKills() == 1 ? TEXT("kill") : TEXT("kills"));
	if (!bParty)
	{
		const float Face = FMath::Clamp(H - 348.f, 120.f, LW);
		U.Portrait(GetPortraitForPlayer(Holder), LX + 3.f, LY + 3.f, Face, Class ? Class->PrimaryColor : Bill());
		LY += Face + 26.f;
		U.Text(Champion, LX, LY, 28.f, LW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
		LY += 28.f;
		U.Text(FString::Printf(TEXT("Level %d"), Holder->GetRunLevel()), LX, LY, 16.f, 90.f, Feather());
		U.Text(Kills, LX + LW, LY, 16.f, 130.f, Reed(), EDuckTextAlign::Right);
		LY += 24.f;
		U.Text(Purse, LX, LY, 20.f, LW, BillLit(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	}
	else
	{
		U.Text(Champion, LX, LY + 6.f, 22.f, LW * 0.6f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(Kills, LX + LW, LY + 6.f, 15.f, LW * 0.38f, Reed(), EDuckTextAlign::Right);
		LY += 32.f;
		U.Text(Purse, LX, LY, 17.f, LW, BillLit(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	}

	// Weapon and active item at the foot of the column
	const UDuckItemData* ShownItem = nullptr;
	const UDuckItemData* Gear[] = {Inv ? Inv->EquippedWeapon.Get() : nullptr, Inv ? Inv->ActiveItem.Get() : nullptr};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Gear); ++I)
	{
		constexpr float Size = 58.f;
		const float Y = H - 148.f + I * 68.f;
		const UDuckItemData* Item = Gear[I];
		if (Item && U.Over(LX - 4.f, Y - 4.f, LW + 8.f, Size + 8.f)) InventoryPick = Item->ItemId;
		if (Item && InventoryPick == Item->ItemId)
		{
			ShownItem = Item;
			U.Focus(LX, Y, Size, Size);
		}
		DrawItemEmblem(Item, U.X + LX * S, U.Y + Y * S, Size * S);
		constexpr float TX = LX + Size + 14.f, TW = LW - Size - 14.f;
		FString Name = Item ? Item->DisplayName.ToString() : I ? FString(TEXT("No active item")) : FString(TEXT("No weapon"));
		const FString Sub = !Item ? FString(TEXT("Empty")) : I ? FString::Printf(TEXT("Active, %.0f s"), Item->ActiveCooldown)
			: Inv->WeaponUpgradeLevel > 0 ? FString::Printf(TEXT("Weapon, forged +%d"), Inv->WeaponUpgradeLevel) : FString(TEXT("Weapon"));
		const bool bTwo = WrapStyledText(Name, TW * S, EDuckTextStyle::MenuText, 16.f * S / CachedUiScale).Num() > 1;
		U.Paragraph(Name, TX, Y + (bTwo ? 10.f : 18.f), 16.f, 19.f, TW, 2, Item ? Feather() : Faded());
		U.Text(Sub, TX, Y + (bTwo ? 49.f : 41.f), 14.f, TW, Item ? GetRichRarityColor(Item->Rarity) : Faded());
	}

	// --- Middle: every relic, the rarest first ---
	constexpr float MX = 290.f, MW = 508.f;
	TArray<const FDuckRelicEntry*> Groups[4];
	int32 Kinds = 0;
	if (Held)
	{
		for (const FDuckRelicEntry& Entry : Held->Relics.Entries)
		{
			if (!Entry.Relic || Entry.StackCount <= 0) continue;
			Groups[3 - FMath::Clamp(int32(Entry.Relic->Rarity), 0, 3)].Add(&Entry);
			++Kinds;
		}
	}
	const FDuckSynergyProfile Profile = Held ? Held->GetSynergyProfile() : FDuckSynergyProfile{};
	const TArray<FString> Modifiers = Profile.GetActiveModifierLabels();
	const float GridT = HeadH + 56.f;
	const FString Shots = Modifiers.IsEmpty() ? FString() : (Holder == PS ? TEXT("Your shots: ") : TEXT("Their shots: ")) + FString::Join(Modifiers, TEXT(", "));
	const int32 ShotLines = Modifiers.IsEmpty() ? 0 : WrapStyledText(Shots, MW * S, EDuckTextStyle::MenuText, 15.f * S / CachedUiScale).Num();
	const float GridH = H - GridT - 16.f - ShotLines * 21.f;
	constexpr float Gap = 9.f, GroupHead = 26.f, GroupGap = 7.f, Aside = 20.f;
	float Icon = 84.f;
	int32 Columns = 1, Last = 0;
	FVector2f Places[4];
	float Widths[4] = {};
	for (; ; Icon -= 2.f)
	{
		Columns = FMath::Max(1, FMath::FloorToInt((MW + Gap) / (Icon + Gap)));
		// Small groups share a line.
		float Need = 0.f, Used = MW;
		for (int32 G = 0; G < UE_ARRAY_COUNT(Groups); ++G)
		{
			const int32 Num = Groups[G].Num();
			if (!Num) continue;
			const float GroupW = FMath::Max(Num * (Icon + Gap) - Gap, 156.f);
			if (Used + Aside + GroupW > MW)
			{
				Used = 0.f;
				Places[G] = FVector2f(0.f, Need);
				Need += GroupHead + FMath::DivideAndRoundUp(Num, Columns) * (Icon + Gap) + GroupGap;
			}
			else
			{
				Used += Aside;
				Places[G] = FVector2f(Used, Places[Last].Y);
			}
			Widths[G] = FMath::Min(GroupW, MW);
			Used = Num > Columns ? MW : Used + GroupW;
			Last = G;
		}
		if (Need <= GridH || Icon <= 26.f) break;
	}
	U.Text(Holder == PS ? FString(TEXT("Your relics")) : CleanPlayerName(Holder->GetPlayerName()) + TEXT("'s relics"), MX, HeadH + 27.f, 27.f, MW - 130.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	if (Kinds > 0) U.Text(FString::Printf(TEXT("%d in total"), Held->GetTotalRelicCount()), MX + MW, HeadH + 29.f, 15.f, 120.f, Reed(), EDuckTextAlign::Right);
	const FDuckRelicEntry* ShownRelic = nullptr;
	const FDuckRelicEntry* FirstRelic = nullptr;
	for (int32 G = 0; G < UE_ARRAY_COUNT(Groups); ++G)
	{
		const auto& Group = Groups[G];
		if (Group.IsEmpty()) continue;
		const float GX = MX + Places[G].X;
		float Y = GridT + Places[G].Y;
		const auto Rarity = static_cast<EDuckRarity>(3 - G);
		const FLinearColor Tint = GetRichRarityColor(Rarity);
		const float Slide = (1.f - Enter(HashCombineFast(0x6E0Cu + G, Holder->GetUniqueID()), 0.2f, G * 0.02f)) * 16.f;
		int32 Copies = 0;
		for (const auto* Entry : Group) Copies += Entry->StackCount;
		const FString Title = FString::Printf(TEXT("%s  %d"), *DuckColors::GetRarityName(Rarity), Copies);
		U.Text(Title, GX + Slide, Y + 10.f, 16.f, 200.f, Tint, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		const float RuleX = GX + U.Width(Title, 16.f, EDuckTextStyle::SectionHeader) + 12.f;
		U.Fill(WithAlpha(Tint, 0.3f), RuleX, Y + 10.f, GX + Widths[G] - RuleX, 1.5f);
		Y += GroupHead;
		for (int32 I = 0; I < Group.Num(); ++I)
		{
			const FDuckRelicEntry& Entry = *Group[I];
			const float RX = GX + (I % Columns) * (Icon + Gap);
			const float RY = Y + (I / Columns) * (Icon + Gap);
			if (!FirstRelic) FirstRelic = &Entry;
			const bool bOver = U.Over(RX - Gap * 0.5f, RY - Gap * 0.5f, Icon + Gap, Icon + Gap);
			if (bOver) InventoryPick = Entry.Relic->RelicId;
			if (InventoryPick == Entry.Relic->RelicId)
			{
				ShownRelic = &Entry;
				U.Focus(RX + Slide, RY, Icon, Icon);
			}
			DrawRelicIconOrEmblem(Entry.Relic, U.X + (RX + Slide) * S, U.Y + RY * S, Icon * S);
			if (Entry.StackCount > 1)
			{
				const FString Count = FString::Printf(TEXT("x%d"), Entry.StackCount);
				const float Pt = Icon < 48.f ? 13.f : 15.f;
				const float CW = U.Width(Count, Pt, EDuckTextStyle::BadgeCompact) + (Icon < 48.f ? 4.f : 10.f);
				U.Board(PondShade(0.94f), RX + Slide + Icon - CW + 4.f, RY + Icon - Pt + 1.f, CW, Pt + 4.f);
				U.Text(Count, RX + Slide + Icon - CW * 0.5f + 4.f, RY + Icon - Pt * 0.5f + 3.f, Pt, CW - 4.f, BillLit(), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			}
		}
	}
	if (Kinds == 0)
	{
		U.Text(TEXT("No relics yet"), MX, GridT + 34.f, 24.f, MW, Reed(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(TEXT("Chests and bosses give them."), MX, GridT + 64.f, 16.f, MW, Reed());
	}
	if (ShotLines) U.Paragraph(Shots, MX, H - 24.f - (ShotLines - 1) * 21.f, 15.f, 21.f, MW, ShotLines, Speculum());

	// --- Right: the one you point at, or else the rarest ---
	constexpr float RX = 824.f, RW = W - 26.f - RX, RIn = RX + 20.f, RInW = RW - 40.f;
	const float DetailT = HeadH + 18.f;
	const float StatsT = H - 196.f;
	const float DetailH = StatsT - DetailT - 14.f;
	U.Board(Hollow(0.82f), RX, DetailT, RW, DetailH);
	if (!ShownRelic && !ShownItem) ShownRelic = FirstRelic;
	if (ShownRelic || ShownItem)
	{
		const UDuckRelicData* Relic = ShownRelic ? ShownRelic->Relic.Get() : nullptr;
		const EDuckRarity Rarity = Relic ? Relic->Rarity : ShownItem->Rarity;
		constexpr float Art = 92.f;
		if (Relic) DrawRelicIconOrEmblem(Relic, U.X + RIn * S, U.Y + (DetailT + 18.f) * S, Art * S);
		else DrawItemEmblem(ShownItem, U.X + RIn * S, U.Y + (DetailT + 18.f) * S, Art * S);
		constexpr float TX = RIn + Art + 16.f, TW = RInW - Art - 16.f;
		const FString Name = (Relic ? Relic->DisplayName : ShownItem->DisplayName).ToString();
		FString First = Name, Second;
		if (U.Width(Name, 25.f, EDuckTextStyle::SectionHeader) > TW) Name.Split(TEXT(" "), &First, &Second, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		U.Text(First, TX, DetailT + (Second.IsEmpty() ? 48.f : 34.f), 25.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(Second, TX, DetailT + 61.f, 25.f, TW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		FString Kind = DuckColors::GetRarityName(Rarity);
		if (Relic) Kind += ShownRelic->StackCount > 1 ? FString::Printf(TEXT(", you hold %d"), ShownRelic->StackCount) : FString(TEXT(" relic"));
		else Kind += ShownItem->Category == EDuckItemCategory::Weapon ? TEXT(" weapon") : TEXT(" active item");
		if (Holder != PS) Kind.ReplaceInline(TEXT("you hold"), TEXT("holds"));
		U.Text(Kind, TX, DetailT + 92.f, 15.f, TW, GetRichRarityColor(Rarity));
		FString Words = Relic ? Relic->Description.ToString() : ShownItem->Description.ToString();
		if (ShownItem && ShownItem->Category == EDuckItemCategory::Weapon)
		{
			const FString Level = BuildWeaponSummaryLine(ShownItem, Inv->WeaponUpgradeLevel);
			if (!Level.IsEmpty() && Words != Level) Words = Words.IsEmpty() ? Level : FString::Printf(TEXT("%s (%s)"), *Words, *Level);
		}
		DrawExplanation(U, Words, Relic, ShownItem, Holder, RIn, DetailT + Art + 32.f, RInW, DetailH - Art - 42.f, 18.f);
	}
	else U.Paragraph(TEXT("Point at a relic to read what it does."), RIn, DetailT + 34.f, 18.f, 24.f, RInW, 3, Reed());

	// --- Your stats: what decides a fight is large, the rest beneath it ---
	{
		// Show the contribution separately. Attack Power itself stays unchanged for damage thresholds.
		FNumberFormattingOptions OneDigit;
		OneDigit.SetUseGrouping(false).SetMaximumFractionalDigits(1);
		const float Power = AS->GetAttackPower();
		const FString Extra = AS->GetDamageBonus() > 0.f ? TEXT("+") + FText::AsNumber(Power * AS->GetDamageBonus(), &OneDigit).ToString() : FString();
		struct FStat { const TCHAR* Name; FString Value; };
		const FStat Fight[] = {
			{TEXT("Attack speed"), FString::Printf(TEXT("%.2fx"), AS->GetAttackSpeed())},
			{TEXT("Crit chance"), FString::Printf(TEXT("%.0f%%"), AS->GetCritChance() * 100.f)},
			{TEXT("Crit damage"), FString::Printf(TEXT("%.2fx"), AS->GetCritMultiplier())},
			{TEXT("Damage"), FString::Printf(TEXT("+%.0f%%"), AS->GetDamageBonus() * 100.f)},
			{TEXT("Cooldowns"), FString::Printf(TEXT("-%.0f%%"), AS->GetCooldownReduction() * 100.f)}};
		const FStat Body[] = {
			{TEXT("Regen"), FText::AsNumber(PS->GetHealthRegenPerSecond(), &OneDigit).ToString() + TEXT("/s")},
			{TEXT("Lifesteal"), FString::Printf(TEXT("%.0f%%"), AS->GetLifeSteal() * 100.f)},
			{TEXT("Speed"), FString::Printf(TEXT("%.0f"), AS->GetMoveSpeed())},
			{TEXT("Air jumps"), FString::Printf(TEXT("+%.0f"), AS->GetBonusJumps())},
			{TEXT("Gold found"), FString::Printf(TEXT("%.0f%%"), AS->GetGoldMultiplier() * 100.f)}};
		constexpr float ColW = (RW - 22.f) * 0.5f;
		auto Column = [&](float CX, const TCHAR* Name, const FString& Value, const FString& Plus, FLinearColor Ink, const FStat* Lines)
		{
			U.Text(Value, CX, StatsT + 22.f, 34.f, ColW * 0.55f, Ink, EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
			if (!Plus.IsEmpty()) U.Text(Plus, CX + U.Width(Value, 34.f, EDuckTextStyle::HeroTitle) + 6.f, StatsT + 16.f, 15.f, 46.f, BillLit());
			U.Text(Name, CX + ColW, StatsT + 27.f, 16.f, ColW * 0.45f, Feather(), EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);
			U.Fill(BrassRule(0.5f), CX, StatsT + 47.f, ColW, 1.5f);
			for (int32 I = 0; I < 5; ++I)
			{
				const float CY = StatsT + 64.f + I * 25.f;
				U.Text(Lines[I].Name, CX, CY, 14.5f, ColW * 0.66f, Reed());
				U.Text(Lines[I].Value, CX + ColW, CY, 15.f, ColW * 0.34f, Feather(), EDuckTextAlign::Right);
			}
		};
		Column(RX, TEXT("Attack"), FText::AsNumber(Power, &OneDigit).ToString(), Extra, Feather(), Fight);
		Column(RX + ColW + 22.f, TEXT("Health"), FString::Printf(TEXT("%.0f"), AS->GetMaxHealth()), FString(), Leaf(), Body);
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

TArray<FString> ADuckHUD::GetDetailLines(const UDuckGameplayAbility* Ability, const UDuckRelicData* Relic, const UDuckItemData* Item, const ADuckPlayerState* Holder) const
{
	const auto* PC = GetOwningPlayerController();
	const auto* PS = Holder ? Holder : PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	return Ability ? DuckDetails::ForAbility(Ability, PS) : Relic ? DuckDetails::ForRelic(Relic, PS) : DuckDetails::ForItem(Item, PS);
}

void ADuckHUD::DrawHoverTooltip()
{
	const APlayerController* PC = GetOwningPlayerController();
	float MouseX = 0.f, MouseY = 0.f;
	if (!PC || !PC->GetMousePosition(MouseX, MouseY)) return;

	const FVector2D Mouse(MouseX, MouseY);
	const FDuckHudHoverTarget* Target = HoverTargets.FindByPredicate([&Mouse](const FDuckHudHoverTarget& T) { return T.Rect.IsInside(Mouse); });
	if (!Target) return;

	const float S = FMath::Max(1.f, FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 720.f));
	constexpr float Pad = 18.f, TextW = 364.f, W = TextW + Pad * 2.f, HeadH = 62.f, LineH = 23.f, Size = 17.f;
	TArray<FString> Lines = WrapStyledText(Target->Description, TextW * S, EDuckTextStyle::MenuText, Size * S / CachedUiScale);
	const int32 DetailsStart = Lines.Num();
	const TArray<FString> Details = GetDetailLines(Target->Ability, Target->Relic, Target->Item, Target->Holder);
	const bool bDetails = !Details.IsEmpty() && WantsDetails();
	if (bDetails)
	{
		for (const FString& Line : Details) Lines.Append(WrapStyledText(Line, TextW * S, EDuckTextStyle::MenuText, Size * S / CachedUiScale));
	}
	else if (!Details.IsEmpty()) Lines.Add(TEXT("Hold Alt for damage details"));
	const float H = HeadH + Pad + Lines.Num() * LineH + 8.f;

	const FVector2D Min = Target->Rect.Min;
	const FVector2D Max = Target->Rect.Max;
	const float DockTop = GetAbilityDockTopY();
	const float MaxX = FMath::Max(8.f, Canvas->ClipX - W * S - 8.f);
	const float LowX = FMath::Min(GetAbilityDockLeftX(), MaxX); // Low tooltips stay off the vitals
	float X, Y;
	if (Target->KeyBadgeW > 0.f)
	{
		// One height for every dock slot, clear of the key badges that straddle the top border
		X = FMath::Clamp(static_cast<float>((Min.X + Max.X) * 0.5) - W * S * 0.5f, LowX, MaxX);
		Y = DockTop - H * S - 20.f;
	}
	else
	{
		// Under what it explains, or above it when there is no room
		X = FMath::Clamp(static_cast<float>(Min.X), LowX, MaxX);
		Y = static_cast<float>(Max.Y) + 8.f;
		if (Y + H * S > DockTop - 14.f) Y = static_cast<float>(Min.Y) - H * S - 8.f;
	}
	const float In = Enter(HashCombineFast(GetTypeHash(Target->Title), 0x7001u), 0.14f);
	const FMenuSpace U(*this, X, FMath::Max(8.f, Y) + (1.f - In) * 12.f * S, S);

	// Highlight the hovered icon, leaving the key badge uncovered
	const float Side = static_cast<float>(Max.X - Min.X), Tall = static_cast<float>(Max.Y - Min.Y);
	const float Rim = 3.f;
	const float EdgeW = (Side - Target->KeyBadgeW) * 0.5f;
	DrawRect(NeckRing(), Min.X - Rim, Min.Y - Rim, EdgeW + Rim, Rim);
	DrawRect(NeckRing(), Max.X - EdgeW, Min.Y - Rim, EdgeW + Rim, Rim);
	DrawRect(NeckRing(), Min.X - Rim, Max.Y, Side + 2.f * Rim, Rim);
	DrawRect(NeckRing(), Min.X - Rim, Min.Y, Rim, Tall);
	DrawRect(NeckRing(), Max.X, Min.Y, Rim, Tall);

	DrawMallardBoard(U.X, U.Y, W * S, H * S, HeadH * S, SlotPaint(Target->Color), Bottle(0.985f));
	U.Text(Target->Title, Pad, 22.f, 23.f, TextW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	U.Text(Target->Subtitle, Pad, 46.f, 14.f, TextW, Feather(0.88f));
	for (int32 I = 0; I < Lines.Num(); ++I)
		U.Text(Lines[I], Pad, HeadH + Pad + 2.f + I * LineH, Size, TextW, I < DetailsStart ? Feather() : bDetails ? BillLit() : Reed());
}

// ============================================================================
// [C] CLASS WINDOW: ONE COLUMN PER DUCK
// ============================================================================

void ADuckHUD::DrawClassSelectionModal(ADuckPlayerState* PS)
{
	if (!PS) return;

	const float ClipX = Canvas->ClipX;
	const float ClipY = Canvas->ClipY;

	const float ModalW = FMath::Min(ClipX - 24.f, FMath::Clamp(ClipX * 0.82f, 920.f, 1140.f));
	const float ModalH = FMath::Min(ClipY - 22.f, FMath::Clamp(ClipY * 0.84f, 590.f, 690.f));
	const float X = (ClipX - ModalW) * 0.5f;
	const float Y = (ClipY - ModalH) * 0.5f;

	const float HeaderH = 66.f;
	DrawWindow(X, Y, 1.f, ModalW, ModalH, HeaderH);
	DrawStyledText(TEXT("Change class"), Feather(1.f), X + 24.f, Y + 14.f, EDuckTextStyle::HeroTitle, EDuckTextAlign::Left, 26.f);

	const ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const FString CloseKey = DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::ClassMenu) : TEXT("C");
	DrawPillBadge(
		X + ModalW - 124.f, Y + 16.f, 104.f, 32.f,
		FString::Printf(TEXT("[%s] Close"), *CloseKey), Plank(), Feather());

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

		if (bIsSelected) DrawFocusRim(CX, CardY, CardW, CardH);
		DrawBoard(CX, CardY, CardW, CardH, bIsSelected ? BottleLit() : Hollow(0.8f));

		// Compact portrait centered near top of card (fits 5 columns cleanly!)
		const float PortSz = FMath::Clamp(CardW * 0.34f, 48.f, 64.f);
		const float PortX = CX + 12.f;
		const float PortY = CardY + 12.f;

		FMenuSpace(*this, 0.f, 0.f, 1.f).Portrait(GetEquippedPortrait(C), PortX, PortY, PortSz, C->PrimaryColor);

		// Class Name + Role Title
		const float InfoX = PortX + PortSz + 10.f;
		const float InfoMaxW = FMath::Max(40.f, (CX + CardW - 10.f) - InfoX);
		DrawFittedText(C->DisplayName.ToString(), Feather(1.f), InfoX, CardY + 14.f, InfoMaxW, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 18.f);
		DrawFittedText(C->RoleTitle.ToString(), Reed(), InfoX, CardY + 42.f, InfoMaxW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);

		// Compact Stat Readout (2 lines)
		const float StatY = CardY + PortSz + 22.f;
		const FString StatLine1 = FString::Printf(TEXT("%.0f health, %.0f barrier"), C->BaseMaxHealth, C->BaseMaxShield);
		const FString StatLine2 = FString::Printf(TEXT("%.0f attack, %.0f%% crit, %.0f speed"), C->BaseAttackPower, C->BaseCritChance * 100.f, C->BaseMoveSpeed);
		DrawFittedText(StatLine1, Feather(), CX + 12.f, StatY, CardW - 24.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
		DrawFittedText(StatLine2, Feather(), CX + 12.f, StatY + 20.f, CardW - 24.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);

		// Ability kit
		float AbY = StatY + 48.f;
		AbY += 6.f;

		struct FClassAbSlot
		{
			TSubclassOf<UDuckGameplayAbility> Cls;
			FString Key;
		};
		const TArray<FClassAbSlot> Kit = {
			{ C->PrimaryAbility,   DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Primary)   : TEXT("LMB") },
			{ C->SecondaryAbility, DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Secondary) : TEXT("RMB") },
			{ C->UtilityAbility,   DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Dash)      : TEXT("SHIFT") },
			{ C->SpecialAbility,   DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Special)   : TEXT("R") }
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

			const float IconSz = FMath::Min(34.f, RowBoxH - 4.f);
			const float IconY = KY + (RowBoxH - IconSz) * 0.5f;
			DrawAbilityIconTile(CDO, CX + 16.f, IconY, IconSz, AbCol, 0.f);

			const float TextX = CX + 16.f + IconSz + 8.f;
			const float TextW = FMath::Max(32.f, (CX + CardW - 14.f) - TextX);
			if (CDO)
			{
				DrawFittedText(FString::Printf(TEXT("[%s] %s"), *Kit[k].Key, *CDO->AbilityDisplayName.ToString()), Feather(1.f), TextX, KY + 3.f, TextW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
				if (RowBoxH >= 35.f) DrawFittedText(GetAbilityShortTag(CDO), Reed(0.95f), TextX, KY + 20.f, TextW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
			}
		}

		// Bottom Action Button
		DrawPillBadge(CX + 12.f, BtnY, CardW - 24.f, BtnH, bIsSelected ? FString(TEXT("Playing")) : FString::Printf(TEXT("[%d] Choose"), i + 1),
			bIsSelected ? Bill() : Plank(), ButtonInk(bIsSelected), 14.f);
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
// TITLE SCREEN: A SIGNPOST IN FRONT OF THE LIVE WORLD
// ============================================================================

void ADuckHUD::DrawMainMenu(ADuckPlayerController* PC)
{
	if (!PC || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	// Base sizes are in 900p units. Keep the title and the hit targets together on short PIE viewports.
	const float Scale = FMath::Min3(Canvas->ClipX / 1240.f, Canvas->ClipY / 700.f, FMath::Max(0.75f, Canvas->ClipY / 900.f));
	const FMenuSpace U(*this, 0.f, 0.f, Scale, PC);
	const float High = Canvas->ClipY / Scale;
	const float Left = FMath::Max(56.f, Canvas->ClipX / Scale * 0.06f);

	// Subtle atmospheric left-edge vignette scrim anchoring the title & menu while keeping the sunlit archway bright.
	DuckHudGeom::PushHorizontalGradient(Canvas, 0.f, 0.f, Canvas->ClipX * 0.46f, Canvas->ClipY, PondShade(0.62f), PondShade(0.f));

	// The painted wordmark, or carved lettering while its picture is missing
	constexpr float LogoW = 440.f;
	const float LogoY = High * 0.075f;
	float LogoH = 180.f;
	const FString LogoPackage = TEXT("/Game/Duck/Textures/UI/T_UI_Logo");
	if (FPackageName::DoesPackageExist(LogoPackage))
	{
		if (UTexture2D* Logo = LoadCachedTexture(LogoPackage + TEXT(".T_UI_Logo")))
		{
			LogoH = LogoW * Logo->GetSizeY() / FMath::Max(1, Logo->GetSizeX());
			DrawTexture(Logo, Left * Scale, LogoY * Scale, LogoW * Scale, LogoH * Scale, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
		}
	}
	else U.Text(TEXT("Duck"), Left, LogoY + LogoH * 0.5f, 120.f, LogoW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::BannerDisplay);
	U.Text(TEXT("Shattered Realms"), Left + 12.f, LogoY + LogoH + 18.f, 21.f, LogoW, NeckRing(), EDuckTextAlign::Left, EDuckTextStyle::MenuText);

	static const FString Labels[] = { TEXT("Play"), TEXT("Co-op"), TEXT("Collection"), TEXT("Options"), TEXT("Quit") };
	constexpr int32 LabelCount = UE_ARRAY_COUNT(Labels);
	constexpr float ButtonW = 308.f;
	constexpr float SelectedW = 322.f;
	constexpr float RowH = 58.f;
	constexpr float Pitch = 68.f;
	const float FirstY = FMath::Max(High * 0.48f, LogoY + LogoH + 84.f);

	// Resolve focus once before painting so only one row lights up on a transition.
	if (U.bMouse)
	{
		const FVector2D Mouse(U.MX, U.MY);
		const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
		const bool bMoved = Mouse != LastMainMenuMouse;
		LastMainMenuMouse = Mouse;
		const int32 Index = FMath::FloorToInt((U.MY - FirstY) / Pitch);
		const float HitW = (Index == PC->HoveredMainMenuIndex) ? (SelectedW + 14.f) : ButtonW;
		if ((bMoved || bClick) && Index >= 0 && Index < LabelCount && U.Over(Left, FirstY + Index * Pitch, HitW, RowH))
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
	for (int32 Index = 0; Index < LabelCount; ++Index)
	{
		const float Y = FirstY + Index * Pitch;
		const bool bSelected = PC->HoveredMainMenuIndex == Index;
		const float X = bSelected ? Left + 14.f : Left;
		const float W = bSelected ? SelectedW : ButtonW;
		if (bSelected) U.Focus(X, Y, W, RowH);
		U.Board(bSelected ? Bill() : BottleLit(0.94f), X, Y, W, RowH, 5.f);
		if (!bSelected)
		{
			// Crisp warm burnished-amber left accent bar inset neatly inside the chamfered slate button
			const float BtnChamfer = DuckHudGeom::ComputeChamfer(Canvas, W * Scale, RowH * Scale, 0.16f, 10.f) / Scale;
			U.Fill(Bill(0.92f), X + 3.f, Y + BtnChamfer, 4.f, FMath::Max(12.f, RowH - 5.f - BtnChamfer * 2.f));
		}
		U.Text(Labels[Index], X + 24.f, Y + RowH * 0.46f, 27.f, W - 40.f, ButtonInk(bSelected), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		if (Index == 2 && Profile && Profile->HasUnseen())
		{
			U.Board(bSelected ? Bottle(0.96f) : Bill(), X + W - 78.f, Y + RowH * 0.46f - 14.f, 58.f, 28.f);
			U.Text(TEXT("New"), X + W - 49.f, Y + RowH * 0.46f, 16.f, 50.f, bSelected ? BillLit() : Bark(), EDuckTextAlign::Center);
		}
	}

	DrawTitleNotice(Left, FirstY - 62.f, FirstY - 8.f, 460.f, Scale);
}

// ============================================================================
// CHAMPION SELECT: THE LIVE DUCK, FIVE PORTRAITS AND A BOARD ABOUT THE CHOSEN ONE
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
	const FMenuSpace U(*this, 0.f, 0.f, S, PC);
	const float CenterX = W * 0.31f;
	const float PanelX = W * 0.60f;
	const float PanelW = W - PanelX - 18.f;
	const float Left = PanelX + 27.f;
	const float Right = PanelX + PanelW - 27.f;
	const float InnerW = Right - Left;
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);

	if (PartyView.bChoosingChampion) DrawChampionBackdrop(Hero, S, PanelX);
	U.Board(Bottle(0.92f), 18.f, 16.f, 300.f, 46.f, 4.f);
	U.Text(TEXT("Choose your duck"), 34.f, 37.f, 23.f, 270.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);

	// --- Board about the duck. Its head is painted in the duck's own colour. ---
	constexpr float HeadH = 94.f;
	DrawMallardBoard(PanelX * S, 14.f * S, PanelW * S, 692.f * S, HeadH * S, SlotPaint(Hero->PrimaryColor), Bottle(0.98f));
	U.Text(Hero->DisplayName.ToString(), Left, 47.f, 32.f, InnerW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	FString RoleText = Hero->RoleTitle.ToString();
	const auto* Profile = UDuckProfileSubsystem::Get(this);
	if (const FDuckSkinDef* Worn = Profile ? DuckSkins::Find(Profile->GetEquippedSkin(Hero->ClassId)) : nullptr; Worn && !Worn->IsDefault())
	{
		RoleText += FString::Printf(TEXT(" wearing %s"), *Worn->DisplayName);
	}
	U.Text(RoleText, Left, 82.f, 16.f, InnerW, Feather());

	// The same lines hold the duck's story, or a hovered ability's full effect.
	const TSubclassOf<UDuckGameplayAbility> Kit[] = {
		Hero->PrimaryAbility, Hero->SecondaryAbility, Hero->UtilityAbility, Hero->SpecialAbility
	};
	FString Detail = Hero->Description.ToString();
	const bool bDetails = PC->WantsDetails();
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Kit)); ++I)
	{
		const UDuckGameplayAbility* Ability = Kit[I] ? Kit[I]->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		if (!Ability) continue;
		const float CY = 330.f + 80.f * I;
		constexpr float IconSize = 60.f;
		const bool bHover = U.Over(Left - 8.f, CY - 38.f, InnerW + 16.f, 76.f);
		if (bHover)
		{
			Detail = Ability->GetFormattedDescription().ToString();
			U.Board(BottleLit(), Left - 8.f, CY - 38.f, InnerW + 16.f, 76.f);
		}
		DrawAbilityIconTile(Ability, Left * S, (CY - IconSize * 0.5f) * S, IconSize * S, Ability->AbilityAccentColor, 0.f);
		const float TextX = Left + IconSize + 15.f;
		const float TextW = Right - TextX - 66.f;
		U.Text(Ability->AbilityDisplayName.ToString(), TextX, CY - 13.f, 19.f, TextW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		U.Text(bDetails ? Ability->GetProcText() : GetAbilityShortTag(Ability), TextX, CY + 14.f, 14.f, bDetails ? Right - TextX : TextW, bDetails ? BillLit() : Reed());
		const EDuckBindableAction KitActions[] = {
			EDuckBindableAction::Primary, EDuckBindableAction::Secondary, EDuckBindableAction::Dash, EDuckBindableAction::Special
		};
		static_assert(UE_ARRAY_COUNT(KitActions) == UE_ARRAY_COUNT(Kit));
		const FString BoundKey = PC->GetBoundKeyLabel(KitActions[I]);
		const float KeyW = FMath::Clamp(U.Width(BoundKey, 14.f) + 14.f, 28.f, 62.f);
		U.Board(Plank(), Right - KeyW, CY - 25.f, KeyW, 24.f, 2.f);
		U.Text(BoundKey, Right - KeyW * 0.5f, CY - 14.f, 14.f, KeyW - 8.f, Feather(), EDuckTextAlign::Center);
		if (Ability->BaseCooldown >= 1.f && !bDetails)
		{
			U.Text(FString::Printf(TEXT("%.1f s"), Ability->BaseCooldown), Right, CY + 14.f, 14.f, 60.f, Reed(), EDuckTextAlign::Right);
		}
	}

	const float DetailPt = FMath::Max(14.f, 13.f / S);
	const int32 Lines = WrapStyledText(Detail, InnerW * S, EDuckTextStyle::MenuText, DetailPt * S / CachedUiScale).Num();
	const float LineH = FMath::Min(22.f, 80.f / FMath::Max(1, Lines));
	U.Paragraph(Detail, Left, 126.f, FMath::Min(DetailPt, LineH * 0.72f), LineH, InnerW, 6, Feather());

	U.Board(Hollow(0.8f), Left - 8.f, 196.f, InnerW + 16.f, 62.f);
	// The last column is the widest, for "Attack speed".
	const float ColX[] = { 0.f, InnerW * 0.29f, InnerW * 0.59f, InnerW };
	auto Stat = [&](int32 Col, float Y, const TCHAR* Key, const FString& Value)
	{
		const float X = Left + ColX[Col];
		const float ColW = ColX[Col + 1] - ColX[Col];
		U.Text(Key, X + 4.f, Y, 14.f, ColW * 0.62f, Reed());
		U.Text(Value, X + ColW - (Col == 2 ? 4.f : 16.f), Y, 15.f, ColW * 0.34f, Feather(), EDuckTextAlign::Right);
	};
	Stat(0, 214.f, TEXT("Health"), FString::Printf(TEXT("%.0f"), Hero->BaseMaxHealth));
	Stat(1, 214.f, TEXT("Barrier"), FString::Printf(TEXT("%.0f"), Hero->BaseMaxShield));
	Stat(2, 214.f, TEXT("Attack speed"), FString::Printf(TEXT("%.2fx"), Hero->BaseAttackSpeed));
	Stat(0, 239.f, TEXT("Attack"), FString::Printf(TEXT("%.0f"), Hero->BaseAttackPower));
	Stat(1, 239.f, TEXT("Crit"), FString::Printf(TEXT("%.0f%%"), Hero->BaseCritChance * 100.f));
	Stat(2, 239.f, TEXT("Speed"), FString::Printf(TEXT("%.0f"), Hero->BaseMoveSpeed));

	U.Text(bDetails ? TEXT("Proc coefficients") : TEXT("Hold Alt for proc coefficients"), Right, 274.f, 13.f, InnerW * 0.6f, Reed(), EDuckTextAlign::Right);
	if (Hero->BaseBonusJumps >= 1.f)
	{
		U.Text(FString::Printf(TEXT("%.0f extra jump in the air"), Hero->BaseBonusJumps), Left, 274.f, 14.f, InnerW * 0.45f, BillLit());
	}

	if (PartyView.bInParty)
	{
		if (DrawPartyLobby(PC, S, PanelX, Left, Right)) return;
	}
	else
	{
		auto Action = [&](float X, float Y, float Width, float Height, const TCHAR* Label, float Size, bool bPrimary)
		{
			const bool bHover = U.Over(X, Y, Width, Height);
			U.Button(Label, X, Y, Width, Height, Size, bPrimary, bHover);
			return bClick && bHover;
		};
		if (Action(Left - 8.f, 632.f, InnerW * 0.20f, 58.f, TEXT("Back"), 17.f, false))
		{
			PC->OpenMainMenu();
			return;
		}
		// Two ways to test share the place of one button
		const float SmallX = Left + InnerW * 0.20f;
		const float SmallW = InnerW * 0.36f;
		if (Action(SmallX, 632.f, SmallW, 27.f, TEXT("[B] Sandbox"), 14.f, false))
		{
			PC->EmbarkSandbox();
			return;
		}
		if (Action(SmallX, 663.f, SmallW, 27.f, TEXT("[R] Old maps (test)"), 14.f, false))
		{
			PC->EmbarkOldMaps();
			return;
		}
		const float EmbarkX = SmallX + SmallW + 8.f;
		if (Action(EmbarkX, 632.f, Right + 8.f - EmbarkX, 58.f, TEXT("Embark"), 24.f, true))
		{
			PC->EmbarkSelectedClass();
			return;
		}
	}

	DrawSkinPicker(PC, Hero, S, PanelX);
	DrawDifficultyPicker(PC, S, PanelX);

	// Square portraits preserve the painted aspect ratio. Keep a small gutter for the lifted selection.
	const float Pitch = FMath::Min(141.f, (PanelX - 55.f) / Count);
	const float SideLen = FMath::Min(111.f, Pitch - 10.f);
	constexpr float CardY = 563.f;
	const float ShelfW = Pitch * Count + 10.f;
	U.Board(Bottle(0.92f), CenterX - ShelfW * 0.5f, CardY - 14.f, ShelfW, 706.f - CardY + 14.f, 5.f);
	for (int32 I = 0; I < Count; ++I)
	{
		const UDuckCharacterClassData* Candidate = Classes[I];
		if (!Candidate) continue;
		const float CX = CenterX + (I - (Count - 1) * 0.5f) * Pitch;
		const float X = CX - SideLen * 0.5f;
		const bool bSelected = I == Selected;
		const bool bHover = U.Over(CX - Pitch * 0.5f, CardY - 9.f, Pitch, SideLen + 39.f);
		const float Y = CardY - (bSelected ? 8.f : bHover ? 3.f : 0.f);
		U.Portrait(GetEquippedPortrait(Candidate), X, Y, SideLen, bSelected ? Bill() : bHover ? NeckRing() : Hollow(),
			bSelected || bHover ? FLinearColor::White : SRGB(202, 198, 194), bSelected ? 4.f : 2.5f);
		U.Text(FString::Printf(TEXT("%d  %s"), I + 1, *Candidate->DisplayName.ToString()), CX, CardY + SideLen + 14.f, 14.f, Pitch - 12.f,
			bSelected ? BillLit() : Feather(), EDuckTextAlign::Center);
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
	constexpr float ActionY = 614.f;
	const float S = FMath::Min3(Canvas->ClipX / 900.f, Canvas->ClipY / 740.f, 2.0f);
	const float X = (Canvas->ClipX - PanelW * S) * 0.5f;
	const float Y = (Canvas->ClipY - PanelH * S) * 0.5f;
	const FMenuSpace U(*this, X, Y, S, PC);
	const float MX = U.MX, MY = U.MY;
	const bool bHasMouse = U.bMouse;
	// While awaiting a keybind capture, suppress HUD button clicks so binding LMB never activates menu buttons.
	const bool bClick = !PC->bAwaitingRebind && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	const float RealTime = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.f;

	auto Inscription = [&](const FString& Text, float TX, float CY, float Size, float MaxW, FLinearColor Color, EDuckTextAlign Align,
		EDuckTextStyle Style = EDuckTextStyle::MenuText)
	{
		U.Text(Text, TX, CY, Size, MaxW, Color, Align, Style);
	};

	DrawWindow(X, Y, S, PanelW, PanelH, 82.f);
	const bool bIsSoloPaused = PC->IsSoloPaused();
	const bool bInGameplay = (PC->OptionsReturnScreen == EDuckMenuScreen::None);
	Inscription(TEXT("Options"), 42.f, 44.f, 32.f, 400.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	if (bIsSoloPaused || bInGameplay)
	{
		Inscription(bIsSoloPaused ? TEXT("The game is paused") : TEXT("The game goes on while you are here"), PanelW - 42.f, 45.f, 16.f, 360.f, Feather(), EDuckTextAlign::Right);
	}

	// --- Tabs ---
	const int32 ActiveTab = (PC->ActiveOptionsTab == 1) ? 1 : 0;
	{
		constexpr float TabY = 100.f;
		constexpr float TabH = 40.f;
		constexpr float TabW = 362.f;
		auto DrawTab = [&](int32 TabIdx, float TX, const TCHAR* Label)
		{
			const bool bHover = !PC->bAwaitingRebind && U.Over(TX, TabY, TabW, TabH);
			U.Button(Label, TX, TabY, TabW, TabH, 17.f, ActiveTab == TabIdx, bHover);
			if (bHover && bClick) PC->ActiveOptionsTab = TabIdx;
		};
		DrawTab(0, 42.f, TEXT("Game and sound"));
		DrawTab(1, PanelW - 42.f - TabW, TEXT("Controls"));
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
			const bool bHover = bHasMouse && FMath::Abs(MY - CY) < 18.f && MX >= (bToggle ? 44.f : LeftArrow - 22.f) && MX <= RightArrow + 22.f;
			if (bHover) U.Board(BottleLit(0.85f), 42.f, CY - 17.f, PanelW - 84.f, 34.f);
			Inscription(Label, 58.f, CY, 17.5f, 280.f, Feather(), EDuckTextAlign::Left);
			for (float Side : { -1.f, 1.f })
			{
				const float AX = Side < 0.f ? LeftArrow : RightArrow;
				const bool bEnabled = Side < 0.f ? bCanDecrease : bCanIncrease;
				const bool bLit = bEnabled && bHover && (bToggle || FMath::Abs(MX - AX) <= 22.f);
				U.Arrow(!bEnabled ? Hollow() : bLit ? NeckRing() : Bill(), AX, CY, Side, bLit ? 15.f : 13.f);
			}
			return bHover;
		};

		// Clicking the rail snaps to the same increments as the individual arrow presses.
		auto Slider = [&](const TCHAR* Label, float CY, float& Value, float Low, float High, float Step, const FString& Readout)
		{
			const bool bHover = DrawRow(Label, CY, false, Value > Low, Value < High);
			Inscription(Readout, 438.f, CY, 16.5f, 96.f, Feather(), EDuckTextAlign::Right);
			const float Pos = FMath::Clamp((Value - Low) / (High - Low), 0.f, 1.f);
			const float Pip = FMath::Lerp(TrackL, TrackR, Pos);
			DrawProgressBar(U.X + TrackL * S, U.Y + (CY - 5.f) * S, (TrackR - TrackL) * S, 10.f * S, Pos, Bill(), Hollow(), TEXT(""), 0);
			U.Board(bHover ? BillLit() : NeckRing(), Pip - 6.f, CY - 11.f, 12.f, 22.f, 2.f);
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
				bEnabled ? BillLit() : Reed(), EDuckTextAlign::Center);
			return bChanged;
		};

		constexpr float FirstRowY = 180.f;
		constexpr float RowStep = 36.5f;
		bool bSave = false;
		bSave |= Slider(TEXT("Mouse sensitivity"), FirstRowY + 0.f * RowStep, PC->OptionMouseSensitivity, 0.20f, 1.60f, 0.05f, FString::Printf(TEXT("%.2f"), PC->OptionMouseSensitivity));
		bSave |= Toggle(TEXT("Invert look"),       FirstRowY + 1.f * RowStep, PC->OptionInvertLook);
		bSave |= Slider(TEXT("Field of view"),     FirstRowY + 2.f * RowStep, PC->OptionFieldOfView, 75.f, 110.f, 5.f, FString::Printf(TEXT("%.0f°"), PC->OptionFieldOfView));
		bSave |= Toggle(TEXT("Motion blur"),       FirstRowY + 3.f * RowStep, PC->OptionMotionBlur);
		bSave |= Toggle(TEXT("Camera shake"),      FirstRowY + 4.f * RowStep, PC->OptionCameraShake);
		bSave |= Toggle(TEXT("Damage numbers"),    FirstRowY + 5.f * RowStep, PC->OptionShowDamageNumbers);

		bool bAudioChanged = false;
		bAudioChanged |= Slider(TEXT("Volume"), FirstRowY + 6.f * RowStep, PC->OptionMasterVolume, 0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionMasterVolume * 100.f));
		bAudioChanged |= Slider(TEXT("Music"),  FirstRowY + 7.f * RowStep, PC->OptionMusicVolume,  0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionMusicVolume * 100.f));
		bAudioChanged |= Slider(TEXT("Sound effects"),    FirstRowY + 8.f * RowStep, PC->OptionSfxVolume,    0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionSfxVolume * 100.f));
		if (bAudioChanged)
		{
			PC->ApplyAudioOptions();
			bSave = true;
		}

		if (bSave) PC->SaveOptions();

		static const TCHAR* QualityNames[] = { TEXT("Custom"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic") };
		const int32 QualityLevel = FMath::Clamp(ADuckPlayerController::GetGraphicsQuality(), -1, 4);
		float Quality = QualityLevel;
		if (Slider(TEXT("Graphics quality"), FirstRowY + 9.f * RowStep, Quality, 0.f, 3.f, 1.f, QualityNames[QualityLevel + 1]))
		{
			ADuckPlayerController::SetGraphicsQuality(FMath::RoundToInt(Quality));
		}

		// The step past 100% hands the choice to the engine.
		constexpr float AutoResolution = 110.f;
		float Resolution = ADuckPlayerController::GetRenderResolution();
		if (Resolution <= 0.f) Resolution = AutoResolution;
		if (Slider(TEXT("Render resolution"), FirstRowY + 10.f * RowStep, Resolution, 50.f, AutoResolution, 10.f,
			Resolution > 100.f ? FString(TEXT("Auto")) : FString::Printf(TEXT("%.0f%%"), Resolution)))
		{
			ADuckPlayerController::SetRenderResolution(Resolution > 100.f ? 0.f : Resolution);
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

		for (int32 Col = 0; Col < 2; ++Col)
		{
			const float CX = (Col == 0) ? Col0X : Col1X;
			Inscription(TEXT("Keyboard"), CX + 206.f, HeaderY, 13.f, 130.f, Reed(), EDuckTextAlign::Center);
			Inscription(TEXT("Gamepad"), CX + 309.f, HeaderY, 13.f, 74.f, Reed(), EDuckTextAlign::Center);
		}

		const float Pulse = 0.5f + 0.5f * FMath::Sin(RealTime * 7.5f);

		for (int32 Idx = 0; Idx < ActionCount; ++Idx)
		{
			const EDuckBindableAction Action = static_cast<EDuckBindableAction>(Idx);
			const int32 Col = Idx / RowsPerCol;
			const int32 Row = Idx % RowsPerCol;
			const float CX = (Col == 0) ? Col0X : Col1X;
			const float CY = FirstRowY + Row * RowStep;

			const float BtnX = CX + 150.f;
			const float BtnW = 112.f;
			const float BtnH = 28.f;
			const float BtnY = CY - BtnH * 0.5f;

			const bool bListening = PC->bAwaitingRebind && (PC->PendingRebindAction == Action);
			const bool bBtnHover = bHasMouse && !PC->bAwaitingRebind && MX >= BtnX && MX <= BtnX + BtnW && MY >= BtnY && MY <= BtnY + BtnH;
			const bool bRowHover = bHasMouse && !PC->bAwaitingRebind && MX >= CX && MX <= CX + ColW && FMath::Abs(MY - CY) < RowStep * 0.5f;

			if (bRowHover || bListening) U.Board(BottleLit(0.85f), CX, CY - 18.f, ColW, 36.f);

			// Action Display Name
			const FString ActionName = ADuckPlayerController::GetBindableActionDisplayName(Action);
			Inscription(ActionName, CX + 8.f, CY, 15.f, 136.f,
				Feather(),
				EDuckTextAlign::Left, EDuckTextStyle::MenuText);

			// The key itself, to click and change
			if (bListening)
			{
				U.Button(TEXT("Press a key"), BtnX, BtnY, BtnW, BtnH, 14.f, true, Pulse > 0.5f);
			}
			else
			{
				if (bBtnHover) U.Focus(BtnX, BtnY, BtnW, BtnH);
				U.Board(bBtnHover ? Bill() : Plank(), BtnX, BtnY, BtnW, BtnH, 2.5f);
				Inscription(PC->GetBoundKeyLabel(Action), BtnX + BtnW * 0.5f, CY - 1.f, 14.f, BtnW - 12.f, ButtonInk(bBtnHover), EDuckTextAlign::Center);

				if (bBtnHover && bClick)
				{
					PC->BeginRebind(Action);
				}
			}

			const FString PadLabel = ADuckPlayerController::GetGamepadBindLabel(Action);
			const float PadX = CX + 272.f;
			const float PadW = 74.f;
			U.Board(Hollow(), PadX, CY - 13.f, PadW, 26.f);
			Inscription(PadLabel, PadX + PadW * 0.5f, CY, 13.f, PadW - 8.f, Reed(), EDuckTextAlign::Center);
		}

		// Rebind Hint Strip at the bottom of the Controls tab
		const float HintY = 555.f;
		Inscription(PC->bAwaitingRebind ? TEXT("Press any key or mouse button, or Esc to cancel") : TEXT("Click a key to change it. The gamepad layout is fixed."),
			MidX, HintY, 15.f, 660.f, PC->bAwaitingRebind ? BillLit() : Reed(), EDuckTextAlign::Center);
	}

	// =========================================================================
	// BOTTOM ACTION BAR (RESET DEFAULTS on Controls tab + RESUME / MAIN MENU / BACK)
	// =========================================================================
	auto Action = [&](const TCHAR* Label, float CX, float HalfW, float Size = 18.f, bool bPrimary = false)
	{
		const float ButtonW = HalfW * 2.f - 12.f;
		const bool bHover = !PC->bAwaitingRebind && U.Over(CX - ButtonW * 0.5f, ActionY - 23.f, ButtonW, 46.f);
		U.Button(Label, CX - ButtonW * 0.5f, ActionY - 23.f, ButtonW, 46.f, Size, bPrimary, bHover);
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
			Inscription(TEXT("End the game for everyone?"), 58.f, ActionY, 17.f, 320.f, Feather(), EDuckTextAlign::Left);
			if (Action(TEXT("End game"), 502.f, 104.f)) RequestLeaveParty(PC);
			else if (Action(TEXT("Cancel"), 690.f, 84.f)) DisarmLeave();
			return;
		}
		struct FPartyAction { const TCHAR* Label; TFunction<void()> Run; bool bPrimary = false; };
		TArray<FPartyAction, TInlineAllocator<4>> Actions;
		if (ActiveTab == 1) Actions.Add({ TEXT("Reset keys"), [PC]() { PC->ResetKeybindsToDefault(); } });
		if (bInGameplay)
		{
			Actions.Add({ TEXT("Resume"), [PC]() { PC->CloseMenusToGameplay(); }, true });
			if (PartyView.bHost) Actions.Add({ TEXT("To lobby"), [PC]() { PC->ServerReturnToMainMenu(); } });
		}
		else
		{
			Actions.Add({ TEXT("Back"), GoBack });
		}
		Actions.Add({ TEXT("Leave party"), [this, PC]() { RequestLeaveParty(PC); } });
		const float Cell = (PanelW - 76.f) / Actions.Num();
		for (int32 I = 0; I < Actions.Num(); ++I)
		{
			if (Action(Actions[I].Label, 38.f + Cell * (I + 0.5f), FMath::Min(127.f, Cell * 0.5f - 4.f), Actions.Num() > 3 ? 14.f : 18.f, Actions[I].bPrimary))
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
			if (Action(TEXT("Reset keys"), 176.f, 128.f)) PC->ResetKeybindsToDefault();
			if (Action(TEXT("Resume"),     422.f, 102.f, 18.f, true)) PC->CloseMenusToGameplay();
			if (Action(TEXT("Main menu"),      652.f, 108.f)) PC->ServerReturnToMainMenu();
		}
		else
		{
			if (Action(TEXT("Reset keys"), 256.f, 126.f)) PC->ResetKeybindsToDefault();
			if (Action(TEXT("Back"),           564.f, 126.f)) GoBack();
		}
	}
	else
	{
		if (PC->OptionsReturnScreen == EDuckMenuScreen::None)
		{
			if (Action(TEXT("Resume"),    256.f, 127.f, 18.f, true)) PC->CloseMenusToGameplay();
			if (Action(TEXT("Main menu"), 564.f, 127.f)) PC->ServerReturnToMainMenu();
		}
		else if (Action(TEXT("Back"), MidX, 127.f))
		{
			GoBack();
		}
	}
}
