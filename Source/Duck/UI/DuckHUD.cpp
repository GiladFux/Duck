#include "UI/DuckHUD.h"
#include "UI/DuckHUDStyle.h"
#include "UI/DuckHUDMenuSpace.h"
#include "UI/DuckHUDMenuKit.h"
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
		DrawButtonBoard(X + L * S, Y + T * S, W * S, 42.f * S, bActive, bHot);
		Label(Text, L + W * 0.5f, T + 19.5f, W - 14.f, 14.f, ButtonInk(bActive), EDuckTextStyle::BodyReadable, EDuckTextAlign::Center);
		return bHot && bAdd;
	};
	DrawWindow(X, Y, S, 1240.f, 680.f, 78.f);
	Label(TEXT("Sandbox"), 28.f, 42.f, 172.f, 28.f, Feather(), EDuckTextStyle::HeroTitle);
	const TCHAR* TabNames[] = {TEXT("Relics"), TEXT("Gear"), TEXT("Levels")};
	for (int32 Tab = 0; Tab < UE_ARRAY_COUNT(TabNames); ++Tab)
	{
		if (Button(206.f + 90.f * Tab, 21.f, 84.f, TabNames[Tab], PC->SandboxTab == Tab))
		{
			PC->SandboxTab = Tab;
			PC->bSandboxSearching = false;
			SandboxSelection = 0;
		}
	}
	auto DrawFooter = [&](const FString& DefaultHint)
	{
		const FString Hint = PC->SandboxFeedback.IsEmpty() ? DefaultHint : PC->SandboxFeedback;
		Label(Hint, 24.f, 591.f, 1192.f, 14.f, PC->SandboxFeedback.IsEmpty() ? Reed() : BillLit());
		if (Button(24.f, 614.f, 126.f, TEXT("Main menu"))) PC->ServerReturnToMainMenu();
		if (Button(160.f, 614.f, 136.f, TEXT("Clear relics"))) PC->ClearSandboxRelics();
		if (Button(306.f, 614.f, 150.f, TEXT("Reset combat"))) PC->ResetSandboxCombat();
		if (Button(466.f, 614.f, 238.f, PC->bSandboxImmortal ? TEXT("Death protection on") : TEXT("Death protection off"), PC->bSandboxImmortal))
			PC->bSandboxImmortal = !PC->bSandboxImmortal;
		if (Button(714.f, 614.f, 136.f, TEXT("Spawn pack"))) PC->SpawnSandboxPack();
		if (Button(860.f, 614.f, 176.f, TEXT("Spawn miniboss"))) PC->SpawnSandboxMiniboss();
		if (Button(1046.f, 614.f, 170.f, TEXT("[B] Resume"), true)) PC->ToggleSandboxPanel();
	};
	if (PC->SandboxTab == 2)
	{
		const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
		int32 Chosen = 0;
		for (int32 Stage = 1; Stage <= DuckCampaign::Length; ++Stage)
		{
			const auto* Theme = Registry->GetThemeForStage(Stage);
			if (!Theme) continue;
			const float T = 90.f + 96.f * (Stage - 1);
			const bool bHere = GS && GS->StageIndex == Stage;
			const bool bHot = Hover(24.f, T, 1192.f, 88.f);
			if (bHot && bAdd) Chosen = Stage;
			if (bHot) DrawFocusRim(X + 24.f * S, Y + T * S, 1192.f * S, 88.f * S);
			DrawBoard(X + 24.f * S, Y + T * S, 1192.f * S, 88.f * S, BottleLit(), 4.f * S);
			Label(FString::FromInt(Stage), 66.f, T + 42.f, 50.f, 38.f, Feather(), EDuckTextStyle::HeroTitle, EDuckTextAlign::Center);
			Label(Theme->DisplayName.ToString(), 110.f, T + 28.f, 800.f, 21.f, Feather(), EDuckTextStyle::SectionHeader);
			Label(Theme->Description.ToString(), 110.f, T + 60.f, 880.f, 14.f, Reed());
			if (bHere || bHot) Label(bHere ? TEXT("You are here. New map") : TEXT("Go here"), 1190.f, T + 42.f, 200.f, 15.f,
				BillLit(), EDuckTextStyle::BodyReadable, EDuckTextAlign::Right);
		}
		DrawFooter(TEXT("Click a level to go there. You keep your relics and gear, and every visit makes a new map."));
		// Last: this replaces the world the panel was drawn over.
		if (Chosen && PC->bSandboxPanelOpen) PC->GoToSandboxStage(Chosen);
		return;
	}
	const bool bGear = PC->SandboxTab == 1;
	auto& Filter = PC->SandboxFilters[PC->SandboxTab];
	const float SearchW = bGear ? 418.f : 300.f;
	const bool bSearchHover = Hover(482.f, 21.f, SearchW, 42.f);
	if (bAdd || bRemove) PC->bSandboxSearching = bAdd && bSearchHover;
	if (PC->bSandboxSearching || bSearchHover) DrawFocusRim(X + 482.f * S, Y + 21.f * S, SearchW * S, 42.f * S);
	DrawBoard(X + 482.f * S, Y + 21.f * S, SearchW * S, 42.f * S, Hollow());
	const FString Search = Filter.Query.IsEmpty() && !PC->bSandboxSearching
		? FString(TEXT("[/] Search by name or effect")) : Filter.Query.Right(28) + (PC->bSandboxSearching ? TEXT("|") : TEXT(""));
	Label(Search, 495.f, 42.f, SearchW - 25.f, 15.f, Filter.Query.IsEmpty() && !PC->bSandboxSearching ? Faded() : Feather());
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
			DrawBoard(X + L * S, Y + T * S, 95.f * S, 29.f * S, bOn ? Bill() : bHot ? Plank() : BottleLit());
			Label(DuckSandbox::Label(Tag), L + 47.5f, T + 14, 86, 13, ButtonInk(bOn), EDuckTextStyle::BodyReadable, EDuckTextAlign::Center);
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
		Label(EmptyMsg, 460.f, 346.f, 790.f, 18.f, Feather(),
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
		if (bHover || SandboxSelection == I) DrawFocusRim(X + L * S, Y + T * S, W * S, H * S);
		if (bHover || SandboxSelection == I || Stacks || bEquipped) DrawBoard(X + L * S, Y + T * S, W * S, H * S, Stacks || bEquipped ? Plank() : BottleLit());
		const float IX = X + (L + 5.f) * S;
		const float IY = Y + (T + (H - Icon) * 0.5f) * S;
		if (Choice.Relic) DrawRelicIconOrEmblem(Choice.Relic, IX, IY, Icon * S);
		else DrawItemEmblem(Choice.Item, IX, IY, Icon * S);
		const float TextL = L + Icon + 12.f;
		Label(Choice.Name, TextL, T + H * 0.5f - 10.f, W - Icon - 18.f, bGear ? 17.f : 14.f, Feather());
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
			80.f, 13.f, bEquipped || Stacks ? Feather() : Reed(), EDuckTextStyle::BadgeCompact, EDuckTextAlign::Right);
	}

	DrawBoard(X + 914.f * S, Y + 92.f * S, 302.f * S, 474.f * S, Hollow(0.8f));
	if (Choices.IsValidIndex(SandboxSelection))
	{
		const auto& Selected = Choices[SandboxSelection];
		const auto Rarity = Selected.Relic ? Selected.Relic->Rarity : Selected.Item->Rarity;
		const auto Tint = GetRichRarityColor(Rarity);
		const FString Desc = (Selected.Relic ? Selected.Relic->Description : Selected.Item->Description).ToString();
		const FString SynergyChip = Selected.Relic ? DuckSandbox::TagLine(Selected.Tags) : FString();
		Label(DuckColors::GetRarityName(Rarity), 934.f, 118.f, 262.f, 14.f, Tint, EDuckTextStyle::BadgeCompact);
		Label(Selected.Name, 934.f, 145.f, 262.f, 21.f, Feather(), EDuckTextStyle::SectionHeader);
		float DescStartY = 188.f;
		float DescMaxH = 212.f;
		if (!SynergyChip.IsEmpty())
		{
			Label(SynergyChip, 934.f, 174.f, 262.f, 13.f, Reed());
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
		else if (!Details.IsEmpty()) Lines.Add(TEXT("Hold Alt for damage details"));
		const float LineH = FMath::Min(23.f, DescMaxH / FMath::Max(1, Lines.Num()));
		for (int32 I = 0; I < Lines.Num(); ++I)
			Label(Lines[I], 934.f, DescStartY + I * LineH, 262.f, FMath::Min(15.f, LineH * 0.72f),
				I < DetailsStart ? Feather(0.95f) : bDetails ? BillLit() : Reed());
	}
	else
	{
		Label(bGear ? TEXT("No gear selected") : TEXT("No relic selected"),
			934.f, 118.f, 262.f, 14.f, Reed(), EDuckTextStyle::BadgeCompact);
		const FString EmptyHint = bGear
			? TEXT("Clear the search box to inspect and equip weapons or active items.")
			: TEXT("Adjust checked synergy tags, switch Any / All, or clear the search to inspect relics.");
		const auto Lines = WrapStyledText(EmptyHint, 262.f * S, EDuckTextStyle::BodyReadable, 14.5f * S / CachedUiScale);
		for (int32 I = 0; I < Lines.Num(); ++I)
			Label(Lines[I], 934.f, 152.f + I * 21.f, 262.f, 14.5f, Reed(0.95f));
	}
	Rect(934.f, 411.f, 262.f, 2.f, Seam());
	{
		const FDuckSynergyProfile Profile = Relics->GetSynergyProfile();
		const bool bHasTriggers = Profile.HasAnyTrigger();
		const bool bHasModifiers = Profile.HasAnyModifier();

		const FString HeaderText = bHasModifiers || bHasTriggers
			? PrimarySynergyHint(Profile, PS, PC) : FString(TEXT("Try an attack modifier"));
		const FLinearColor HeaderColor = bHasModifiers ? Speculum() : Feather();
		Label(HeaderText, 934.f, 428.f, 262.f, 13.5f, HeaderColor, EDuckTextStyle::BadgeCompact);

		const FString TriggerText = bHasTriggers ? ExtraAttackHints(Profile) :
			bHasModifiers ? TEXT("Strike a foe to apply these effects.") : TEXT("Add Kingfisher Beak to pierce a foe.");

		TArray<FString> ModifierLabels = Profile.GetActiveModifierLabels();
		const FString ModifierText = ModifierLabels.IsEmpty()
			? TEXT("Modifiers apply to ranged shots and relic shots.")
			: FString::Join(ModifierLabels, TEXT(", "));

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

		const float CurY = DrawWrappedBlock(TriggerText, 446.f, 2, bHasTriggers ? Feather() : Reed(0.9f));
		DrawWrappedBlock(ModifierText, CurY + 3.f, 3, bHasModifiers ? Speculum() : Reed(0.9f));
		Label(FString::Printf(TEXT("%d relics held"), Relics->GetTotalRelicCount()),
			934.f, 550.f, 262.f, 14.f, Reed(), EDuckTextStyle::MenuText);
	}

	const FString MatchLabel = (Choices.Num() == 1) ? TEXT("1 match") : FString::Printf(TEXT("%d matches"), Choices.Num());
	const FString DefaultHint = bGear
		? FString::Printf(TEXT("%s. Click to equip. Weapons change your stats and what Echoing Armory shoots."), *MatchLabel)
		: FString::Printf(TEXT("%s. Left click adds one, right click takes one away. AP is Attack Power, [+] is for each extra copy."), *MatchLabel);
	DrawFooter(DefaultHint);
}

void ADuckHUD::DrawInventoryDashboard(ADuckPlayerState* PS)
{
	const UDuckAttributeSet* AS = PS ? PS->GetDuckAttributeSet() : nullptr;
	if (!AS || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	const ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();

	// One row per player, your own first
	TArray<const ADuckPlayerState*> Players = {PS};
	for (const TWeakObjectPtr<ADuckPlayerState>& Member : PartyView.Members)
	{
		if (Member.IsValid()) Players.AddUnique(Member.Get());
	}

	constexpr float DesignW = 880.f;
	constexpr float Pad = 12.f;
	constexpr float HeaderH = 34.f;
	constexpr float StatsH = 56.f;
	constexpr float RowGap = 6.f;
	constexpr float RowPad = 7.f;
	constexpr float RelicX = 300.f;
	constexpr float RelicW = DesignW - Pad - RowPad - RelicX;
	constexpr float IconGap = 4.f;
	const float S = FMath::Min3(Canvas->ClipX / 1080.f, Canvas->ClipY / 760.f, 1.5f);
	const float Top = 18.f * S;
	const float RoomH = (GetAbilityDockTopY() - 30.f - Top) / S;

	const FDuckSynergyProfile Profile = PS->GetRelicComponent() ? PS->GetRelicComponent()->GetSynergyProfile() : FDuckSynergyProfile{};
	const TArray<FString> Modifiers = Profile.GetActiveModifierLabels();
	const float FooterH = Modifiers.IsEmpty() ? 0.f : 20.f;

	// Icons shrink together only when many relics no longer fit above the ability bar.
	float Icon = 38.f;
	int32 Columns = 1;
	TArray<float> RowHeights;
	float PanelH = 0.f;
	for (; ; Icon -= 2.f)
	{
		Columns = FMath::Max(1, FMath::FloorToInt((RelicW + IconGap) / (Icon + IconGap)));
		RowHeights.Reset();
		PanelH = HeaderH + StatsH + FooterH + Pad;
		for (const ADuckPlayerState* Player : Players)
		{
			const UDuckRelicComponent* Held = Player->GetRelicComponent();
			const int32 Lines = FMath::Max(1, FMath::DivideAndRoundUp(Held ? Held->Relics.Entries.Num() : 0, Columns));
			RowHeights.Add(RowPad * 2.f + FMath::Max(38.f, Lines * (Icon + IconGap) - IconGap));
			PanelH += RowHeights.Last() + RowGap;
		}
		if (PanelH <= RoomH || Icon <= 20.f) break;
	}

	const float X = (Canvas->ClipX - DesignW * S) * 0.5f;
	const float Y = Top;
	float MouseX = -1.f, MouseY = -1.f;
	if (PC) PC->GetMousePosition(MouseX, MouseY);

	const FMenuSpace U(*this, X, Y, S);
	auto Text = [&](const FString& Words, float TX, float CY, float Size, float MaxW, FLinearColor Color, EDuckTextAlign Align,
		EDuckTextStyle Style = EDuckTextStyle::BadgeCompact)
	{
		const float Pt = Size * S / CachedUiScale;
		const FVector2D Extent = MeasureStyledText(Words, Style, Pt);
		if (Extent.X <= 0.f || Extent.Y <= 0.f || MaxW <= 0.f) return;
		const float Fit = FMath::Min(1.f, MaxW * S / float(Extent.X));
		DrawStyledText(Words, Color, X + TX * S, Y + CY * S - Extent.Y * Fit * 0.5f, Style, Align, Pt, Fit);
	};
	auto Badge = [&](const FString& Words, float Right, float Bottom, FLinearColor Color)
	{
		const float W = Words.Len() * 6.6f + 6.f;
		U.Board(PondShade(0.92f), Right - W, Bottom - 14.f, W, 14.f);
		Text(Words, Right - W * 0.5f, Bottom - 7.f, 11.f, W - 2.f, Color, EDuckTextAlign::Center);
	};
	auto Hover = [&](float RX, float RY, float Size, const FString& Title, const FString& Subtitle, const FString& Words, FLinearColor Color) -> FDuckHudHoverTarget&
	{
		FDuckHudHoverTarget& Target = AddHoverTarget(X + RX * S, Y + RY * S, Size * S, Title, Subtitle, Words, Color);
		Target.bInInventoryPanel = true;
		if (Target.Rect.IsInside(FVector2D(MouseX, MouseY))) U.Frame(NeckRing(), RX - 2.f, RY - 2.f, Size + 4.f, Size + 4.f, 2.5f);
		return Target;
	};

	DrawMallardBoard(X, Y, DesignW * S, PanelH * S, (HeaderH - 4.f) * S, BottleLit(), Bottle(0.95f));

	// --- Run line ---
	{
		FString Run;
		if (GS)
		{
			const int32 Elapsed = FMath::Max(0, FMath::FloorToInt(GS->RunElapsedSeconds));
			Run = FString::Printf(TEXT("Stage %d, %s  %02d:%02d"), GS->StageIndex, *GS->ActiveThemeName, Elapsed / 60, Elapsed % 60);
			const float Threat = GS->GetShownThreat();
			Text(FString::Printf(TEXT("%s  %.1fx"), *GS->GetThreatTierLabel(), Threat), DesignW - Pad - 4.f, HeaderH * 0.5f - 1.f, 14.f, 300.f, Feather(), EDuckTextAlign::Right,
				EDuckTextStyle::SectionHeader);
		}
		// Next to a chest that can copy a relic, Tab says which one.
		auto* Char = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
		FText Prompt;
		int32 Cost = 0;
		const auto* Chest = Char ? Cast<ADuckLootChest>(Char->FindFocusedInteractable(Prompt, Cost)) : nullptr;
		const auto* Offer = Chest ? Chest->GetStackOffer(Char) : nullptr;
		if (Offer)
		{
			Run = FString::Printf(TEXT("[%s] Copy %s for %d gold"), *PC->GetBoundKeyLabel(EDuckBindableAction::Interact), *Offer->DisplayName.ToString(), Cost);
		}
		Text(Run, Pad + 4.f, HeaderH * 0.5f - 1.f, 15.f, DesignW - 330.f, Offer ? BillLit() : Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
	}

	// --- Players ---
	float RowY = HeaderH;
	for (int32 Row = 0; Row < Players.Num(); ++Row)
	{
		const ADuckPlayerState* Player = Players[Row];
		const float RowH = RowHeights[Row];
		const UDuckCharacterClassData* Class = Player->GetSelectedClass();
		const UDuckInventoryComponent* Inv = Player->GetInventoryComponent();
		const UDuckRelicComponent* Held = Player->GetRelicComponent();
		const bool bSelf = Player == PS;
		const bool bParty = Players.Num() > 1;
		const bool bDown = Player->IsDowned();
		const FLinearColor Tint = bParty ? GetPlayerColor(Player) : Class ? Class->PrimaryColor : Bill();
		const float IconY = RowY + RowPad;

		if (bParty) U.Board(bSelf ? BottleLit(0.85f) : Hollow(0.68f), Pad, RowY, DesignW - Pad * 2.f, RowH);

		if (UTexture2D* Portrait = GetPortraitForPlayer(Player))
		{
			U.Portrait(Portrait, Pad + 9.f, IconY, 38.f, bDown ? Danger() : Tint, bDown ? SRGB(150, 110, 108) : FLinearColor::White);
		}
		const float NameX = Pad + 56.f;
		constexpr float NameW = 136.f;
		const FString Champion = Class ? Class->DisplayName.ToString() : FString(TEXT("Duck"));
		Text(bParty ? CleanPlayerName(Player->GetPlayerName()) : Champion, NameX, IconY + 11.f, 15.f, NameW,
			bDown ? Danger() : Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		Text(FString::Printf(TEXT("Level %d, %d gold, %d kills"), Player->GetRunLevel(), Inv ? Inv->Gold : 0, Player->GetKills()),
			NameX, IconY + 29.f, 11.5f, NameW, Reed(), EDuckTextAlign::Left);

		// Weapon and equipment
		constexpr float GearSize = 36.f;
		const float WeaponX = 212.f;
		const float ActiveX = WeaponX + GearSize + 5.f;
		if (const UDuckItemData* Weapon = Inv ? Inv->EquippedWeapon.Get() : nullptr)
		{
			const int32 Level = Inv->WeaponUpgradeLevel;
			DrawItemEmblem(Weapon, X + WeaponX * S, Y + (IconY + 1.f) * S, GearSize * S);
			const FString Upgrades = Level > 0 ? FString::Printf(TEXT("+%d"), Level) : FString();
			if (Level > 0) Badge(Upgrades, WeaponX + GearSize, IconY + 1.f + GearSize, BillLit());
			FString Words = Weapon->Description.ToString();
			const FString Now = BuildWeaponSummaryLine(Weapon, Level);
			if (!Now.IsEmpty() && Words != Now) Words = Words.IsEmpty() ? Now : FString::Printf(TEXT("%s (%s)"), *Words, *Now);
			Hover(WeaponX, IconY + 1.f, GearSize, Level > 0 ? FString::Printf(TEXT("%s  %s"), *Weapon->DisplayName.ToString(), *Upgrades) : Weapon->DisplayName.ToString(),
				TEXT("Weapon"), Words, GetRichRarityColor(Weapon->Rarity));
		}
		if (const UDuckItemData* Active = Inv ? Inv->ActiveItem.Get() : nullptr)
		{
			DrawItemEmblem(Active, X + ActiveX * S, Y + (IconY + 1.f) * S, GearSize * S);
			FDuckHudHoverTarget& Target = Hover(ActiveX, IconY + 1.f, GearSize, Active->DisplayName.ToString(),
				FString::Printf(TEXT("%s equipment, %.0f s cooldown"), *DuckColors::GetRarityName(Active->Rarity), Active->ActiveCooldown),
				BuildItemSummaryLine(Active), GetRichRarityColor(Active->Rarity));
			Target.Item = Active;
			Target.Holder = Player;
		}
		else
		{
			DrawItemEmblem(nullptr, X + ActiveX * S, Y + (IconY + 1.f) * S, GearSize * S);
		}

		// Relics
		int32 Slot = 0;
		if (Held)
		{
			for (const FDuckRelicEntry& Entry : Held->Relics.Entries)
			{
				if (!Entry.Relic) continue;
				const float RX = RelicX + (Slot % Columns) * (Icon + IconGap);
				const float RY = IconY + (Slot / Columns) * (Icon + IconGap);
				++Slot;
				DrawRelicIconOrEmblem(Entry.Relic, X + RX * S, Y + RY * S, Icon * S);
				if (Entry.StackCount > 1) Badge(FString::Printf(TEXT("x%d"), Entry.StackCount), RX + Icon, RY + Icon, BillLit());
				FString Subtitle = FString::Printf(TEXT("%s relic"), *DuckColors::GetRarityName(Entry.Relic->Rarity));
				if (Entry.StackCount > 1) Subtitle += FString::Printf(TEXT(", %d copies"), Entry.StackCount);
				FDuckHudHoverTarget& Target = Hover(RX, RY, Icon, Entry.Relic->DisplayName.ToString(), Subtitle, Entry.Relic->Description.ToString(), GetRichRarityColor(Entry.Relic->Rarity));
				Target.Relic = Entry.Relic;
				Target.Holder = Player;
			}
		}
		if (Slot == 0) Text(TEXT("No relics yet"), RelicX, IconY + 19.f, 13.f, RelicW, Faded(), EDuckTextAlign::Left);
		RowY += RowH + RowGap;
	}

	// --- Your stats: two lines of six ---
	{
		// Show the contribution separately. Attack Power itself stays unchanged for damage thresholds.
		FNumberFormattingOptions PowerFormat;
		PowerFormat.SetUseGrouping(false).SetMaximumFractionalDigits(1);
		const float Power = AS->GetAttackPower();
		FString PowerText = FText::AsNumber(Power, &PowerFormat).ToString();
		if (AS->GetDamageBonus() > 0.f) PowerText += TEXT(" +") + FText::AsNumber(Power * AS->GetDamageBonus(), &PowerFormat).ToString();
		FNumberFormattingOptions RegenFormat;
		RegenFormat.SetMaximumFractionalDigits(1);

		const TPair<const TCHAR*, FString> Stats[] = {
			{TEXT("Health"), FString::Printf(TEXT("%.0f"), AS->GetMaxHealth())},
			{TEXT("Attack"), PowerText},
			{TEXT("Attack speed"), FString::Printf(TEXT("%.2fx"), AS->GetAttackSpeed())},
			{TEXT("Crit"), FString::Printf(TEXT("%.0f%%"), AS->GetCritChance() * 100.f)},
			{TEXT("Cooldowns"), FString::Printf(TEXT("-%.0f%%"), AS->GetCooldownReduction() * 100.f)},
			{TEXT("Speed"), FString::Printf(TEXT("%.0f"), AS->GetMoveSpeed())},
			{TEXT("Regen"), FText::AsNumber(PS->GetHealthRegenPerSecond(), &RegenFormat).ToString() + TEXT("/s")},
			{TEXT("Damage"), FString::Printf(TEXT("+%.0f%%"), AS->GetDamageBonus() * 100.f)},
			{TEXT("Lifesteal"), FString::Printf(TEXT("%.0f%%"), AS->GetLifeSteal() * 100.f)},
			{TEXT("Crit damage"), FString::Printf(TEXT("%.2fx"), AS->GetCritMultiplier())},
			{TEXT("Gold"), FString::Printf(TEXT("%.0f%%"), AS->GetGoldMultiplier() * 100.f)},
			{TEXT("Air jumps"), FString::Printf(TEXT("+%.0f"), AS->GetBonusJumps())}
		};
		constexpr int32 PerLine = 6;
		constexpr float CellGap = 10.f;
		constexpr float CellSpace = DesignW - Pad * 2.f - CellGap * (PerLine - 1);
		constexpr float Shares[PerLine] = { 0.125f, 0.15f, 0.205f, 0.2f, 0.18f, 0.14f };
		float SX = Pad;
		for (int32 I = 0; I < UE_ARRAY_COUNT(Stats); ++I)
		{
			if (I % PerLine == 0) SX = Pad;
			const float CellW = CellSpace * Shares[I % PerLine];
			const float CY = RowY + 14.f + (I / PerLine) * 23.f;
			const float ValueW = CellW * 0.40f;
			Text(Stats[I].Key, SX, CY, 12.5f, FMath::Max(24.f, CellW - ValueW - 8.f), Reed(), EDuckTextAlign::Left);
			Text(Stats[I].Value, SX + CellW, CY, 13.f, ValueW, Feather(), EDuckTextAlign::Right);
			SX += CellW + CellGap;
		}
	}
	if (FooterH > 0.f)
	{
		Text(TEXT("Your shots: ") + FString::Join(Modifiers, TEXT(", ")), Pad, PanelH - Pad - 6.f, 12.f, DesignW - Pad * 2.f, Speculum(), EDuckTextAlign::Left);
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
	float MX = 0.f, MY = 0.f;
	if (!PC || !PC->GetMousePosition(MX, MY)) return;

	const FVector2D Mouse(MX, MY);
	const FDuckHudHoverTarget* Target = HoverTargets.FindByPredicate([&Mouse](const FDuckHudHoverTarget& T) { return T.Rect.IsInside(Mouse); });
	if (!Target) return;

	const float Pad = 12.f;
	const float MaxTextW = 340.f;
	const float LineH = 20.f;

	auto Lines = WrapStyledText(Target->Description, MaxTextW, EDuckTextStyle::BodyReadable, 14.f);
	const int32 DetailsStart = Lines.Num();
	const TArray<FString> Details = GetDetailLines(Target->Ability, Target->Relic, Target->Item, Target->Holder);
	const bool bDetails = !Details.IsEmpty() && WantsDetails();
	if (bDetails)
	{
		for (const FString& Line : Details) Lines.Append(WrapStyledText(Line, MaxTextW, EDuckTextStyle::BodyReadable, 14.f));
	}
	else if (!Details.IsEmpty()) Lines.Add(TEXT("Hold Alt for damage details"));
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
	else if (Target->bInInventoryPanel)
	{
		// Right under the icon, or above it when the ability bar is in the way
		X = FMath::Clamp(static_cast<float>(Min.X), 8.f, MaxX);
		Y = static_cast<float>(Max.Y) + 8.f;
		if (Y + H > DockTop - 14.f) Y = FMath::Max(8.f, static_cast<float>(Min.Y) - H - 8.f);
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
	const float Rim = 3.f;
	if (Target->KeyBadgeW > 0.f)
	{
		const float EdgeW = (S - Target->KeyBadgeW) * 0.5f;
		DrawRect(NeckRing(), Min.X - Rim, Min.Y - Rim, EdgeW, Rim);
		DrawRect(NeckRing(), Max.X + Rim - EdgeW, Min.Y - Rim, EdgeW, Rim);
	}
	else
	{
		DrawRect(NeckRing(), Min.X - Rim, Min.Y - Rim, S + 2.f * Rim, Rim);
	}
	DrawRect(NeckRing(), Min.X - Rim, Max.Y, S + 2.f * Rim, Rim);
	DrawRect(NeckRing(), Min.X - Rim, Min.Y, Rim, S);
	DrawRect(NeckRing(), Max.X, Min.Y, Rim, S);

	DrawMallardBoard(X, Y, W, H, Pad + 42.f, SlotPaint(Target->Color), Bottle(0.98f));
	DrawFittedText(Target->Title, Feather(1.f), X + Pad, Y + Pad - 6.f, MaxTextW, EDuckTextStyle::SectionHeader, EDuckTextAlign::Left, 17.f);
	DrawFittedText(Target->Subtitle, Feather(0.86f), X + Pad, Y + Pad + 18.f, MaxTextW, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Left, 13.f);
	for (int32 i = 0; i < Lines.Num(); ++i)
	{
		DrawStyledText(Lines[i], i < DetailsStart ? Feather() : bDetails ? BillLit() : Reed(), X + Pad, Y + Pad + 48.f + i * LineH, EDuckTextStyle::BodyReadable, EDuckTextAlign::Left, 14.f);
	}
}

// ============================================================================
// [C] CLASS WINDOW: ONE COLUMN PER DUCK
// ============================================================================

void ADuckHUD::DrawClassSelectionModal(ADuckPlayerState* PS)
{
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!PS || !Reg) return;
	const auto& AllClasses = Reg->GetAllClasses();
	const int32 NumCards = FMath::Min(AllClasses.Num(), 5);
	if (NumCards <= 0) return;

	constexpr float PanelW = 1200.f;
	constexpr float PanelH = 620.f;
	constexpr float Margin = 24.f;
	constexpr float Top = 88.f;
	const float S = FMath::Min3(Canvas->ClipX / 1250.f, Canvas->ClipY / 680.f, 2.2f);
	const FMenuSpace U(*this, (Canvas->ClipX - PanelW * S) * 0.5f, (Canvas->ClipY - PanelH * S) * 0.5f, S);
	ADuckPlayerController* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	DrawWindow(U.X, U.Y, S, PanelW, PanelH, 72.f);
	U.Text(TEXT("Change class"), Margin + 8.f, 38.f, 32.f, 500.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	U.Text(TEXT("Close"), PanelW - Margin - 8.f, 38.f, 16.f, 80.f, Reed(), EDuckTextAlign::Right);
	const FString CloseKey = PC ? PC->GetBoundKeyLabel(EDuckBindableAction::ClassMenu) : TEXT("C");
	const float CloseW = FMath::Max(26.f, U.Width(CloseKey, 15.f, EDuckTextStyle::BadgeCompact) + 14.f);
	DrawKeyCap(U, CloseKey, PanelW - Margin - 18.f - U.Width(TEXT("Close"), 16.f) - CloseW, 38.f, 26.f);

	const UDuckCharacterClassData* CurrentCls = PS->GetSelectedClass();
	const float Pitch = (PanelW - Margin * 2.f + 12.f) / NumCards;
	const float CardW = Pitch - 12.f;
	const float CardH = PanelH - Top - 24.f;
	for (int32 I = 0; I < NumCards; ++I)
	{
		const UDuckCharacterClassData* C = AllClasses[I];
		if (!C) continue;
		const bool bCurrent = CurrentCls == C;
		const float In = Arrive(DuckMenuKit::Key(TEXT("ClassCard"), I), 0.2f, I * 0.02f);
		const FMenuSpace P(*this, U.X, U.Y + 16.f * (1.f - In) * S, S);
		const float CX = Margin + I * Pitch;
		const float X = CX + 14.f;
		const float InnerW = CardW - 28.f;
		// Narrow columns: two lines that shrink a little rather than lose their end
		auto TwoLines = [&](const FString& Text, float TX, float CY, float MaxW)
		{
			for (float Room = MaxW; ; Room *= 1.08f)
			{
				const TArray<FString> Lines = WrapStyledText(Text, Room * S, EDuckTextStyle::MenuText, 13.f * S / CachedUiScale);
				if (Lines.Num() > 2 && Room < MaxW * 2.f) continue;
				for (int32 Line = 0; Line < Lines.Num(); ++Line) P.Text(Lines[Line], TX, CY + Line * 16.f, 13.f, MaxW, Reed());
				return;
			}
		};
		if (bCurrent) P.Focus(CX, Top, CardW, CardH);
		P.Board(bCurrent ? BottleLit() : Hollow(0.8f), CX, Top, CardW, CardH);

		P.Portrait(GetEquippedPortrait(C), X + 2.f, Top + 16.f, 66.f, C->PrimaryColor);
		P.Text(C->DisplayName.ToString(), X + 82.f, Top + 30.f, 21.f, InnerW - 82.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		TwoLines(C->RoleTitle.ToString(), X + 82.f, Top + 54.f, InnerW - 82.f);

		const TPair<const TCHAR*, FString> Stats[] = {
			{ TEXT("Health"), FString::Printf(TEXT("%.0f"), C->BaseMaxHealth) }, { TEXT("Barrier"), FString::Printf(TEXT("%.0f"), C->BaseMaxShield) },
			{ TEXT("Attack"), FString::Printf(TEXT("%.0f"), C->BaseAttackPower) }, { TEXT("Speed"), FString::Printf(TEXT("%.0f"), C->BaseMoveSpeed) },
			{ TEXT("Crit"), FString::Printf(TEXT("%.0f%%"), C->BaseCritChance * 100.f) }
		};
		for (int32 Stat = 0; Stat < int32(UE_ARRAY_COUNT(Stats)); ++Stat)
		{
			const float SX = X + (Stat % 2) * InnerW * 0.54f;
			const float SY = Top + 106.f + Stat / 2 * 20.f;
			P.Text(Stats[Stat].Key, SX, SY, 13.f, InnerW * 0.46f - 36.f, Reed());
			P.Text(Stats[Stat].Value, SX + InnerW * 0.46f, SY, 14.f, 32.f, Feather(), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		}
		P.Fill(BrassRule(0.4f), X, Top + 164.f, InnerW, 1.f / S);

		const TPair<TSubclassOf<UDuckGameplayAbility>, EDuckBindableAction> Kit[] = {
			{ C->PrimaryAbility, EDuckBindableAction::Primary }, { C->SecondaryAbility, EDuckBindableAction::Secondary },
			{ C->UtilityAbility, EDuckBindableAction::Dash }, { C->SpecialAbility, EDuckBindableAction::Special }
		};
		for (int32 K = 0; K < int32(UE_ARRAY_COUNT(Kit)); ++K)
		{
			const UDuckGameplayAbility* Ability = Kit[K].Key ? Kit[K].Key->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
			if (!Ability) continue;
			const float Y = Top + 176.f + K * 68.f;
			DrawAbilityIconTile(Ability, P.X + X * S, P.Y + Y * S, 42.f * S, Ability->AbilityAccentColor, 0.f);
			P.Text(Ability->AbilityDisplayName.ToString(), X + 52.f, Y + 9.f, 15.5f, InnerW - 52.f, Feather());
			TwoLines(GetAbilityShortTag(Ability), X + 52.f, Y + 28.f, InnerW - 52.f);
		}

		const float ButtonY = Top + CardH - 52.f;
		P.Board(bCurrent ? Bill() : Plank(), X, ButtonY, InnerW, 38.f, 4.f);
		if (bCurrent) P.Text(TEXT("Playing"), CX + CardW * 0.5f, ButtonY + 17.f, 17.f, InnerW - 16.f, Bark(), EDuckTextAlign::Center);
		else
		{
			DrawKeyCap(P, FString::FromInt(I + 1), CX + CardW * 0.5f - 46.f, ButtonY + 17.f);
			P.Text(TEXT("Choose"), CX + CardW * 0.5f - 14.f, ButtonY + 17.f, 17.f, 80.f, Feather());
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
// TITLE SCREEN: LOGO AND LIST IN FRONT OF THE LIVE WORLD
// ============================================================================

void ADuckHUD::DrawMainMenu(ADuckPlayerController* PC)
{
	if (!PC || !Canvas || Canvas->ClipX <= 0.f || Canvas->ClipY <= 0.f) return;

	// Base sizes are in 900p units. Keep the title and the hit targets together on short PIE viewports.
	const float Scale = FMath::Min3(Canvas->ClipX / 1240.f, Canvas->ClipY / 700.f, FMath::Max(0.75f, Canvas->ClipY / 900.f));
	const FMenuSpace U(*this, 0.f, 0.f, Scale, PC);
	const float High = Canvas->ClipY / Scale;
	const float Left = FMath::Max(64.f, Canvas->ClipX / Scale * 0.065f);

	// A soft dusk from the left carries the title and the list. The archway stays bright.
	DuckHudGeom::PushHorizontalGradient(Canvas, 0.f, 0.f, Canvas->ClipX * 0.52f, Canvas->ClipY, PondShade(0.78f), PondShade(0.f));

	// The painted wordmark, or carved lettering while its picture is missing
	const float LogoW = FMath::Min(475.f, High * 0.55f);
	const float LogoY = High * 0.075f;
	float LogoH = LogoW * 0.417f;
	const FString LogoPackage = TEXT("/Game/Duck/Textures/UI/T_UI_Logo");
	UTexture2D* Logo = FPackageName::DoesPackageExist(LogoPackage) ? LoadCachedTexture(LogoPackage + TEXT(".T_UI_Logo")) : nullptr;
	if (Logo)
	{
		LogoH = LogoW * Logo->GetSizeY() / FMath::Max(1, Logo->GetSizeX());
		// The picture has a small empty margin, so the letters start on the list's edge.
		DrawTexture(Logo, (Left - LogoW * 0.03f) * Scale, LogoY * Scale, LogoW * Scale, LogoH * Scale, 0.f, 0.f, 1.f, 1.f, FLinearColor::White, BLEND_Translucent);
	}
	else U.Text(TEXT("Duck"), Left, LogoY + LogoH * 0.5f, 120.f, LogoW, Feather(), EDuckTextAlign::Left, EDuckTextStyle::BannerDisplay);
	const float TagY = LogoY + LogoH + 16.f;
	U.Text(TEXT("Shattered Realms"), Left, TagY, 25.f, LogoW, NeckRing(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);

	static const FString Labels[] = { TEXT("Play"), TEXT("Co-op"), TEXT("Collection"), TEXT("Options"), TEXT("Quit") };
	constexpr int32 LabelCount = UE_ARRAY_COUNT(Labels);
	constexpr float PlateX = 22.f;
	constexpr float PlateW = 392.f;
	const float FirstY = FMath::Max(High * 0.41f, TagY + 40.f);
	const float Pitch = FMath::Min(68.f, (High - FirstY - 140.f) / LabelCount);
	const float RowH = Pitch - 4.f;

	// Resolve focus once before painting so only one row lights up on a transition.
	if (U.bMouse)
	{
		const FVector2D Mouse(U.MX, U.MY);
		const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
		const bool bMoved = Mouse != LastMainMenuMouse;
		LastMainMenuMouse = Mouse;
		const int32 Index = FMath::FloorToInt((U.MY - FirstY) / Pitch);
		if ((bMoved || bClick) && Index >= 0 && Index < LabelCount && U.Over(Left - PlateX, FirstY + Index * Pitch, PlateW, Pitch))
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

	// One brass plate glides between the entries.
	const float Plate = Ease(DuckMenuKit::Key(TEXT("TitlePlate")), PC->HoveredMainMenuIndex, 0.16f);
	U.Board(Bill(), Left - PlateX, FirstY + Plate * Pitch + 2.f, PlateW, RowH, 5.f);

	const auto* Profile = UDuckProfileSubsystem::Get(this);
	for (int32 Index = 0; Index < LabelCount; ++Index)
	{
		const float On = 1.f - FMath::Clamp(FMath::Abs(Plate - Index), 0.f, 1.f);
		// Only a slide: the first seconds of loading stutter, and the list must be readable throughout.
		const float In = Arrive(DuckMenuKit::Key(TEXT("TitleRow"), Index), 0.22f, Index * 0.02f);
		const FLinearColor Ink = FMath::Lerp(Feather(), Bark(), On);
		const float X = Left + 10.f * On - 18.f * (1.f - In);
		const float CY = FirstY + Index * Pitch + 2.f + RowH * 0.46f;
		const float Size = FMath::Min(36.f, RowH * 0.58f);
		U.Text(Labels[Index], X, CY, Size, PlateW - 60.f, Ink, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		const float After = X + U.Width(Labels[Index], Size, EDuckTextStyle::SectionHeader) + 20.f;
		if (Index == 1) U.Text(TEXT("2 to 4 players"), After, CY + 2.f, 18.f, 150.f, FMath::Lerp(Reed(), Bark(), On));
		if (Index == 2 && Profile && Profile->HasUnseen())
		{
			U.Board(On > 0.5f ? Bottle(0.96f) : Bill(), After, CY - 13.f, 58.f, 28.f);
			U.Text(TEXT("New"), After + 29.f, CY + 1.f, 16.f, 50.f, On > 0.5f ? BillLit() : Bark(), EDuckTextAlign::Center);
		}
	}

	DrawTitleNotice(Left - PlateX, FirstY + LabelCount * Pitch + 16.f, 500.f, Scale);

	const float HintY = High - 32.f;
	float X = Left;
	X += DrawKeyCap(U, TEXT("^"), X, HintY) + 4.f;
	X += DrawKeyCap(U, TEXT("v"), X, HintY) + 9.f;
	U.Text(TEXT("Choose"), X, HintY, 15.f, 90.f, Reed());
	X += U.Width(TEXT("Choose"), 15.f) + 26.f;
	X += DrawKeyCap(U, TEXT("Enter"), X, HintY) + 9.f;
	U.Text(TEXT("Select"), X, HintY, 15.f, 90.f, Reed());
}

// ============================================================================
// CHAMPION SELECT: THE LIVE DUCK, A SHELF WITH SKINS AND CHAMPIONS, AND A BOARD ABOUT THE CHOSEN ONE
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

	// Three zones in 720p units: the live duck with its name, the shelf with skins and champions beneath it,
	// and on the right the board about the duck with the button that starts.
	const float S = Canvas->ClipY / 720.f;
	const float W = Canvas->ClipX / S;
	const FMenuSpace U(*this, 0.f, 0.f, S, PC);
	const float PanelX = W * 0.60f;
	const float PanelW = W - PanelX - 18.f;
	const float Left = PanelX + 27.f;
	const float Right = PanelX + PanelW - 27.f;
	const float InnerW = Right - Left;
	const bool bClick = PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);

	if (PartyView.bChoosingChampion) DrawChampionBackdrop(Hero, S, PanelX);

	// The board is there at once; what it says about another duck slides in.
	const float In = Arrive(DuckMenuKit::Key(TEXT("Dossier"), Selected), 0.22f);
	const float Slide = 20.f * (1.f - In);
	auto Fade = [In](const FLinearColor& C) { return WithAlpha(C, C.A * In); };

	// --- The duck's name over the live world ---
	DuckHudGeom::PushHorizontalGradient(Canvas, 0.f, 0.f, PanelX * 0.62f * S, Canvas->ClipY, PondShade(0.60f), PondShade(0.f));
	U.Text(TEXT("Choose your duck"), 26.f, 17.f, 14.f, 300.f, Reed());
	U.Text(Hero->DisplayName.ToString(), 24.f - Slide, 58.f, 42.f, PanelX - 60.f, Fade(Feather()), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);

	// --- Board about the duck. Its head is painted in the duck's own colour. ---
	constexpr float HeadH = 54.f;
	DrawMallardBoard(PanelX * S, 14.f * S, PanelW * S, 692.f * S, HeadH * S, SlotPaint(Hero->PrimaryColor), Bottle(0.98f));
	const FMenuSpace P(*this, Slide * S, 0.f, S);
	P.Text(Hero->RoleTitle.ToString(), Left, 40.f, 22.f, InnerW, Fade(Feather()), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);

	const TSubclassOf<UDuckGameplayAbility> Kit[] = {
		Hero->PrimaryAbility, Hero->SecondaryAbility, Hero->UtilityAbility, Hero->SpecialAbility
	};
	const UDuckGameplayAbility* Hovered = nullptr;
	const bool bDetails = PC->WantsDetails();
	for (int32 I = 0; I < int32(UE_ARRAY_COUNT(Kit)); ++I)
	{
		const UDuckGameplayAbility* Ability = Kit[I] ? Kit[I]->GetDefaultObject<UDuckGameplayAbility>() : nullptr;
		if (!Ability) continue;
		constexpr float RowPitch = 61.f;
		const float CY = 249.f + RowPitch * I;
		constexpr float IconSize = 50.f;
		const bool bHover = U.Over(Left - 10.f, CY - RowPitch * 0.5f, InnerW + 20.f, RowPitch);
		const float Glow = Ease(DuckMenuKit::Key(TEXT("KitRow"), I), bHover ? 1.f : 0.f);
		if (bHover) Hovered = Ability;
		if (Glow > 0.01f) U.Board(BottleLit(Glow), Left - 10.f, CY - 30.f, InnerW + 20.f, 60.f);
		DrawAbilityIconTile(Ability, P.X + Left * S, (CY - IconSize * 0.5f) * S, IconSize * S, Ability->AbilityAccentColor, 0.f);
		const EDuckBindableAction KitActions[] = {
			EDuckBindableAction::Primary, EDuckBindableAction::Secondary, EDuckBindableAction::Dash, EDuckBindableAction::Special
		};
		static_assert(UE_ARRAY_COUNT(KitActions) == UE_ARRAY_COUNT(Kit));
		const FString BoundKey = PC->GetBoundKeyLabel(KitActions[I]);
		const float KeyW = FMath::Max(22.f, U.Width(BoundKey, 13.5f, EDuckTextStyle::BadgeCompact) + 14.f);
		DrawKeyCap(U, BoundKey, Right - KeyW, CY - 13.f);
		const float TextX = Left + IconSize + 15.f;
		P.Text(Ability->AbilityDisplayName.ToString(), TextX, CY - 12.f, 19.f, Right - KeyW - 10.f - TextX, Fade(Feather()), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		const bool bCooldown = Ability->BaseCooldown >= 1.f && !bDetails;
		P.Text(bDetails ? Ability->GetProcText() : GetAbilityShortTag(Ability), TextX, CY + 14.f, 14.5f, Right - TextX - (bCooldown ? 52.f : 0.f), Fade(bDetails ? BillLit() : Reed()));
		if (bCooldown) P.Text(FString::Printf(TEXT("%.1f s"), Ability->BaseCooldown), Right, CY + 14.f, 14.5f, 48.f, Fade(Reed()), EDuckTextAlign::Right);
	}

	// Above the abilities stand the duck's story and figures, or all about the ability under the mouse.
	if (Hovered)
	{
		const FString Detail = Hovered->GetFormattedDescription().ToString();
		const float Pt = FMath::Max(15.f, 13.f / S);
		const int32 Lines = WrapStyledText(Detail, InnerW * S, EDuckTextStyle::MenuText, Pt * S / CachedUiScale).Num();
		U.Paragraph(Detail, Left, 88.f, Pt, FMath::Min(22.f, 118.f / FMath::Max(1, Lines - 1)), InnerW, 7, Feather());
	}
	else
	{
		const FString Story = Hero->Description.ToString();
		const bool bLong = WrapStyledText(Story, InnerW * S, EDuckTextStyle::MenuText, FMath::Max(14.f, 13.f / S) * S / CachedUiScale).Num() > 3;
		P.Paragraph(Story, Left, bLong ? 80.f : 86.f, 14.f, bLong ? 16.f : 19.f, InnerW, 4, Fade(Feather()));
		// The last column is the widest, for "Attack speed".
		const float ColX[] = { 0.f, InnerW * 0.30f, InnerW * 0.60f, InnerW };
		auto Stat = [&](int32 Col, float Y, const TCHAR* Key, const FString& Value)
		{
			const float X = Left + ColX[Col];
			const float ColW = ColX[Col + 1] - ColX[Col];
			const float End = ColW - (Col == 2 ? 0.f : FMath::Min(20.f, ColW * 0.12f));
			const float ValueW = FMath::Min(U.Width(Value, 15.5f, EDuckTextStyle::BadgeCompact) + 1.f, ColW * 0.45f);
			P.Text(Key, X, Y, 14.f, End - ValueW - 6.f, Fade(Reed()));
			P.Text(Value, X + End, Y, 15.5f, ValueW, Fade(Feather()), EDuckTextAlign::Right, EDuckTextStyle::BadgeCompact);
		};
		Stat(0, 153.f, TEXT("Health"), FString::Printf(TEXT("%.0f"), Hero->BaseMaxHealth));
		Stat(1, 153.f, TEXT("Barrier"), FString::Printf(TEXT("%.0f"), Hero->BaseMaxShield));
		Stat(2, 153.f, TEXT("Attack speed"), FString::Printf(TEXT("%.2fx"), Hero->BaseAttackSpeed));
		Stat(0, 174.f, TEXT("Attack"), FString::Printf(TEXT("%.0f"), Hero->BaseAttackPower));
		Stat(1, 174.f, TEXT("Crit"), FString::Printf(TEXT("%.0f%%"), Hero->BaseCritChance * 100.f));
		Stat(2, 174.f, TEXT("Speed"), FString::Printf(TEXT("%.0f"), Hero->BaseMoveSpeed));
		U.Text(bDetails ? TEXT("Proc coefficients") : TEXT("Hold Alt for proc coefficients"), Right, 198.f, 13.f, InnerW * 0.55f, Faded(), EDuckTextAlign::Right);
		if (Hero->BaseBonusJumps >= 1.f) P.Text(FString::Printf(TEXT("%.0f extra jump in the air"), Hero->BaseBonusJumps), Left, 198.f, 14.f, InnerW * 0.43f, Fade(BillLit()));
	}

	// --- Difficulty and the way into the game ---
	U.Fill(BrassRule(0.45f), Left, DuckMenuKit::DifficultyY - 6.f, InnerW, 1.f / S);
	DrawDifficultyPicker(PC, S, PanelX);
	if (PartyView.bInParty)
	{
		if (DrawPartyLobby(PC, S, PanelX, Left, Right)) return;
	}
	else
	{
		auto Action = [&](float X, float Width, const TCHAR* Label, float Size, bool bPrimary)
		{
			const bool bHover = U.Over(X, DuckMenuKit::ActionY, Width, DuckMenuKit::ActionH);
			DrawButtonBoard(X * S, DuckMenuKit::ActionY * S, Width * S, DuckMenuKit::ActionH * S, bPrimary, bHover);
			U.Text(Label, X + Width * 0.5f, DuckMenuKit::ActionY + DuckMenuKit::ActionH * 0.46f, Size, Width - 14.f, ButtonInk(bPrimary), EDuckTextAlign::Center,
				bPrimary ? EDuckTextStyle::SectionHeader : EDuckTextStyle::MenuText);
			return bClick && bHover;
		};
		const float BackW = InnerW * 0.26f;
		if (Action(Left, BackW, TEXT("Back"), 18.f, false))
		{
			PC->OpenMainMenu();
			return;
		}
		if (Action(Left + BackW + 12.f, InnerW - BackW - 12.f, TEXT("Embark"), 30.f, true))
		{
			PC->EmbarkSelectedClass();
			return;
		}
		// Two ways to test, for those who know them
		if (DrawQuietLink(U, TEXT("B"), TEXT("Sandbox"), Left, DuckMenuKit::LinkY, bClick))
		{
			PC->EmbarkSandbox();
			return;
		}
		if (DrawQuietLink(U, TEXT("R"), TEXT("Old maps (test)"), Left + FMath::Max(BackW + 12.f, U.Width(TEXT("Sandbox"), 14.f) + 48.f), DuckMenuKit::LinkY, bClick))
		{
			PC->EmbarkOldMaps();
			return;
		}
	}

	// --- The shelf beneath the duck ---
	const float ShelfW = DuckMenuKit::ShelfWidth(PanelX);
	U.Board(Bottle(0.95f), DuckMenuKit::ShelfX, DuckMenuKit::ShelfY, ShelfW, DuckMenuKit::ShelfBottom - DuckMenuKit::ShelfY, 5.f);
	DrawSkinShelf(PC, Hero, S, PanelX);
	const float RuleY = DuckMenuKit::ShelfY + DuckMenuKit::SkinsH;
	U.Fill(BrassRule(0.45f), DuckMenuKit::ShelfX + 16.f, RuleY, ShelfW - 32.f, 1.f / S);

	const float Pitch = (ShelfW - 16.f) / Count;
	const float Side = FMath::Min(96.f, Pitch - 12.f);
	const float CardY = RuleY + 13.f + (96.f - Side) * 0.5f;
	for (int32 I = 0; I < Count; ++I)
	{
		const UDuckCharacterClassData* Candidate = Classes[I];
		if (!Candidate) continue;
		const float CX = DuckMenuKit::ShelfX + 8.f + (I + 0.5f) * Pitch;
		const bool bSelected = I == Selected;
		const bool bHover = U.Over(CX - Pitch * 0.5f, RuleY + 2.f, Pitch, DuckMenuKit::ShelfBottom - RuleY - 4.f);
		const float On = Ease(DuckMenuKit::Key(TEXT("Champion"), I), bSelected ? 1.f : bHover ? 0.4f : 0.f);
		U.Portrait(GetEquippedPortrait(Candidate), CX - Side * 0.5f, CardY - 4.f * On, Side, bSelected ? Bill() : bHover ? NeckRing() : Hollow(),
			FMath::Lerp(SRGB(178, 174, 172), FLinearColor::White, FMath::Min(1.f, On * 2.f)), 2.f + 2.f * On);
		const FString Name = Candidate->DisplayName.ToString();
		const float NameW = FMath::Min(U.Width(Name, 15.f), Pitch - 40.f);
		const float NameX = CX - (NameW + 32.f) * 0.5f;
		const float NameY = CardY + Side + 17.f;
		DrawKeyCap(U, FString::FromInt(I + 1), NameX, NameY, 20.f, bSelected);
		U.Text(Name, NameX + 32.f, NameY, 15.f, NameW, bSelected ? BillLit() : Feather());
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

	// Two columns of settings in a 1050 x 640 design space
	constexpr float PanelW = 1050.f;
	constexpr float PanelH = 640.f;
	constexpr float Margin = 46.f;
	constexpr float ColW = 455.f;
	constexpr float ColX[] = { Margin, PanelW - Margin - ColW };
	constexpr float ActionY = 588.f;
	const float S = FMath::Min3(Canvas->ClipX / 1110.f, Canvas->ClipY / 690.f, 2.2f);
	const FMenuSpace U(*this, (Canvas->ClipX - PanelW * S) * 0.5f, (Canvas->ClipY - PanelH * S) * 0.5f, S, PC);

	// The key that opened this screen, or that was just bound, must not press anything in it.
	const bool bFresh = OptionsFrame + 1 != GFrameCounter;
	if (bFresh && OptionsFrame != 0)
	{
		OptionsFocus = 2;
		bOptionsKeys = false;
	}
	OptionsFrame = PC->bAwaitingRebind ? 0 : GFrameCounter;
	const bool bListen = !bFresh && !PC->bAwaitingRebind;
	const bool bClick = bListen && PC->WasInputKeyJustPressed(EKeys::LeftMouseButton);
	if (!PC->IsInputKeyDown(EKeys::LeftMouseButton)) OptionsDrag = INDEX_NONE;

	auto Pressed = [&](std::initializer_list<FKey> Keys)
	{
		for (const FKey& Key : Keys) if (bListen && PC->WasInputKeyJustPressed(Key)) return true;
		return false;
	};
	int32 Step = Pressed({ EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down, EKeys::Gamepad_LeftStick_Down }) ? 1
		: Pressed({ EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_LeftStick_Up }) ? -1 : 0;
	int32 Turn = Pressed({ EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_LeftStick_Right }) ? 1
		: Pressed({ EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left, EKeys::Gamepad_LeftStick_Left }) ? -1 : 0;
	bool bEnter = Pressed({ EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom });
	if (bClick || FVector2D(U.MX, U.MY) != OptionsMouse) bOptionsKeys = false;
	OptionsMouse = FVector2D(U.MX, U.MY);
	if (Step || Turn || bEnter)
	{
		// The first press only shows where the focus is.
		if (!bOptionsKeys) Step = Turn = 0, bEnter = false;
		bOptionsKeys = true;
	}
	if (Step && OptionsCount > 0) OptionsFocus = (OptionsFocus + Step + OptionsCount) % OptionsCount;
	OptionsFocus = FMath::Clamp(OptionsFocus, 0, FMath::Max(0, OptionsCount - 1));
	if (Pressed({ EKeys::Tab })) PC->ActiveOptionsTab = PC->ActiveOptionsTab == 1 ? 0 : 1;

	// Everything to press takes the next number. Keys and mouse light it the same way.
	int32 Item = 0;
	int32 NextFocus = OptionsFocus;
	auto Hot = [&](float RX, float RY, float RW, float RH)
	{
		const int32 Index = Item++;
		if (PC->bAwaitingRebind) return false;
		if (bOptionsKeys) return Index == OptionsFocus;
		const bool bOver = U.Over(RX, RY, RW, RH);
		if (bOver) OptionsFocus = NextFocus = Index;
		return bOver;
	};
	auto Hit = [&](bool bHot) { return bHot && (bOptionsKeys ? bEnter : bClick); };

	DrawWindow(U.X, U.Y, S, PanelW, PanelH, 78.f);
	const bool bIsSoloPaused = PC->IsSoloPaused();
	const bool bInGameplay = PC->OptionsReturnScreen == EDuckMenuScreen::None;
	U.Text(TEXT("Options"), Margin, 41.f, 34.f, 400.f, Feather(), EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	if (bIsSoloPaused || bInGameplay)
	{
		U.Text(bIsSoloPaused ? TEXT("The game is paused") : TEXT("The game goes on while you are here"), PanelW - Margin, 42.f, 16.f, 360.f, Reed(), EDuckTextAlign::Right);
	}

	// --- Tabs: one track, and the brass plate slides to the open one ---
	{
		constexpr float TabY = 94.f;
		constexpr float TabH = 40.f;
		constexpr float TabW = (PanelW - 2.f * Margin) * 0.5f;
		static const TCHAR* Tabs[] = { TEXT("Game and sound"), TEXT("Controls") };
		const int32 Open = PC->ActiveOptionsTab == 1 ? 1 : 0;
		const float Plate = Ease(DuckMenuKit::Key(TEXT("OptionsTab")), Open, 0.16f);
		U.Board(Hollow(), Margin, TabY, 2.f * TabW, TabH);
		U.Board(Bill(), Margin + 3.f + Plate * TabW, TabY + 3.f, TabW - 6.f, TabH - 6.f, 3.f);
		for (int32 I = 0; I < 2; ++I)
		{
			const bool bHot = Hot(Margin + I * TabW, TabY, TabW, TabH);
			if (bHot) U.Focus(Margin + 3.f + I * TabW, TabY + 3.f, TabW - 6.f, TabH - 6.f);
			U.Text(Tabs[I], Margin + (I + 0.5f) * TabW, TabY + TabH * 0.47f, 18.f, TabW - 90.f, FMath::Lerp(Feather(), Bark(), 1.f - FMath::Abs(Plate - I)), EDuckTextAlign::Center);
			if (Hit(bHot)) PC->ActiveOptionsTab = I;
			if (bHot && bOptionsKeys && Turn) NextFocus = Turn > 0 ? 1 : 0;
		}
	}

	const float In = Arrive(DuckMenuKit::Key(TEXT("OptionsPage"), PC->ActiveOptionsTab), 0.18f);
	const FMenuSpace P(*this, U.X + 14.f * (1.f - In) * S, U.Y, S);
	constexpr float CaptionY = 162.f;

	if (PC->ActiveOptionsTab != 1)
	{
		constexpr float FirstRowY = 198.f;
		constexpr float RowStep = 50.f;
		constexpr float SecondY = 192.f;	// From the first block's caption and rows to the second's
		constexpr float TrackL = 212.f;
		constexpr float TrackR = 354.f;

		auto RowBack = [&](const TCHAR* Label, float X, float CY)
		{
			const int32 Index = Item;
			const bool bHot = Hot(X - 12.f, CY - 22.f, ColW + 24.f, 44.f) || OptionsDrag == Index;
			const float Glow = Ease(DuckMenuKit::Key(TEXT("OptionsRow"), Index), bHot ? 1.f : 0.f);
			if (Glow > 0.01f) U.Board(BottleLit(Glow), X - 12.f, CY - 22.f, ColW + 24.f, 44.f);
			if (bHot && bOptionsKeys) U.Focus(X - 12.f, CY - 22.f, ColW + 24.f, 44.f);
			P.Text(Label, X, CY, 16.5f, 178.f, Feather());
			return bHot;
		};
		// A click or drag on the rail snaps to the same increments as the arrows.
		auto Slider = [&](const TCHAR* Label, int32 Col, float CY, float& Value, float Low, float High, float Increment, const FString& Readout)
		{
			const int32 Index = Item;
			const float X = ColX[Col];
			const bool bHot = RowBack(Label, X, CY);
			const float MX = U.MX - X;
			const bool bKeys = bHot && bOptionsKeys;
			for (float Side : { -1.f, 1.f })
			{
				const bool bCan = Side < 0.f ? Value > Low : Value < High;
				const float AX = Side < 0.f ? TrackL - 20.f : TrackR + 20.f;
				P.Arrow(!bCan ? Seam() : bHot && (bKeys || FMath::Abs(MX - AX) <= 13.f) ? NeckRing() : Bill(), X + AX, CY, Side, 13.f);
			}
			const float Pos = FMath::Clamp((Value - Low) / (High - Low), 0.f, 1.f);
			const float Shown = Ease(DuckMenuKit::Key(TEXT("OptionsKnob"), Index), Pos, 0.08f);
			DrawProgressBar(P.X + (X + TrackL) * S, P.Y + (CY - 4.f) * S, (TrackR - TrackL) * S, 8.f * S, Shown, Bill(), Hollow(), TEXT(""), 0);
			const float Knob = X + FMath::Lerp(TrackL, TrackR, Shown);
			P.Disc(OutlineInk(0.9f), Knob, CY, 11.f, 11.f);
			P.Disc(bHot ? BillLit() : NeckRing(), Knob, CY, 9.f, 9.f);
			P.Text(Readout, X + ColW, CY, 16.f, 74.f, Feather(), EDuckTextAlign::Right);

			const float Previous = Value;
			if (bKeys && Turn) Value += Increment * Turn;
			else if (bHot && bClick && MX >= TrackL - 33.f && MX < TrackL - 9.f) Value -= Increment;
			else if (bHot && bClick && MX > TrackR + 9.f && MX <= TrackR + 33.f) Value += Increment;
			else
			{
				if (bHot && bClick && MX >= TrackL - 9.f && MX <= TrackR + 9.f) OptionsDrag = Index;
				if (OptionsDrag != Index) return false;
				Value = Low + Increment * FMath::RoundToInt(FMath::Clamp((MX - TrackL) / (TrackR - TrackL), 0.f, 1.f) * (High - Low) / Increment);
			}
			// A value already outside the rail only moves back onto it.
			if (Previous < Low && Value <= Previous) Value = Previous;
			else Value = FMath::Clamp(Value, Low, High);
			return !FMath::IsNearlyEqual(Previous, Value);
		};
		auto Toggle = [&](const TCHAR* Label, int32 Col, float CY, bool& bOn)
		{
			const int32 Index = Item;
			const float X = ColX[Col];
			const bool bHot = RowBack(Label, X, CY);
			const bool bChanged = Hit(bHot) || (bHot && bOptionsKeys && Turn && bOn != (Turn > 0));
			if (bChanged) bOn = !bOn;
			const float On = Ease(DuckMenuKit::Key(TEXT("OptionsSwitch"), Index), bOn ? 1.f : 0.f, 0.12f);
			constexpr float W = 54.f;
			P.Board(FMath::Lerp(Hollow(), Bill(), On), X + TrackL, CY - 13.f, W, 26.f);
			P.Disc(OutlineInk(0.5f), X + TrackL + FMath::Lerp(14.f, W - 14.f, On), CY, 10.5f, 10.5f);
			P.Disc(FMath::Lerp(Reed(), Feather(), On), X + TrackL + FMath::Lerp(14.f, W - 14.f, On), CY, 9.f, 9.f);
			P.Text(bOn ? TEXT("On") : TEXT("Off"), X + TrackL + W + 14.f, CY, 16.5f, 60.f, bOn ? Feather() : Reed());
			return bChanged;
		};
		auto Caption = [&](const TCHAR* Label, int32 Col, float Y)
		{
			P.Text(Label, ColX[Col], Y, 19.f, ColW, BillLit(), EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
			U.Fill(BrassRule(0.35f), ColX[Col], Y + 15.f, ColW, 1.f / S);
		};
		auto RowY = [&](int32 Block, int32 Row) { return FirstRowY + Block * SecondY + Row * RowStep; };

		Caption(TEXT("View"), 0, CaptionY);
		bool bSave = Slider(TEXT("Mouse sensitivity"), 0, RowY(0, 0), PC->OptionMouseSensitivity, 0.20f, 1.60f, 0.05f, FString::Printf(TEXT("%.2f"), PC->OptionMouseSensitivity));
		bSave |= Toggle(TEXT("Invert look"), 0, RowY(0, 1), PC->OptionInvertLook);
		bSave |= Slider(TEXT("Field of view"), 0, RowY(0, 2), PC->OptionFieldOfView, 75.f, 110.f, 5.f, FString::Printf(TEXT("%.0f°"), PC->OptionFieldOfView));
		Caption(TEXT("Effects"), 0, CaptionY + SecondY);
		bSave |= Toggle(TEXT("Motion blur"), 0, RowY(1, 0), PC->OptionMotionBlur);
		bSave |= Toggle(TEXT("Camera shake"), 0, RowY(1, 1), PC->OptionCameraShake);
		bSave |= Toggle(TEXT("Damage numbers"), 0, RowY(1, 2), PC->OptionShowDamageNumbers);

		Caption(TEXT("Sound"), 1, CaptionY);
		bool bAudioChanged = Slider(TEXT("Volume"), 1, RowY(0, 0), PC->OptionMasterVolume, 0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionMasterVolume * 100.f));
		bAudioChanged |= Slider(TEXT("Music"), 1, RowY(0, 1), PC->OptionMusicVolume, 0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionMusicVolume * 100.f));
		bAudioChanged |= Slider(TEXT("Sound effects"), 1, RowY(0, 2), PC->OptionSfxVolume, 0.f, 1.f, 0.10f, FString::Printf(TEXT("%.0f%%"), PC->OptionSfxVolume * 100.f));
		if (bAudioChanged) PC->ApplyAudioOptions();
		if (bSave || bAudioChanged) PC->SaveOptions();

		Caption(TEXT("Picture"), 1, CaptionY + SecondY);
		static const TCHAR* QualityNames[] = { TEXT("Custom"), TEXT("Low"), TEXT("Medium"), TEXT("High"), TEXT("Epic"), TEXT("Cinematic") };
		const int32 QualityLevel = FMath::Clamp(ADuckPlayerController::GetGraphicsQuality(), -1, 4);
		float Quality = QualityLevel;
		if (Slider(TEXT("Graphics quality"), 1, RowY(1, 0), Quality, 0.f, 3.f, 1.f, QualityNames[QualityLevel + 1]))
		{
			ADuckPlayerController::SetGraphicsQuality(FMath::RoundToInt(Quality));
		}
		// The step past 100% hands the choice to the engine.
		constexpr float AutoResolution = 110.f;
		float Resolution = ADuckPlayerController::GetRenderResolution();
		if (Resolution <= 0.f) Resolution = AutoResolution;
		if (Slider(TEXT("Render resolution"), 1, RowY(1, 1), Resolution, 50.f, AutoResolution, 10.f,
			Resolution > 100.f ? FString(TEXT("Auto")) : FString::Printf(TEXT("%.0f%%"), Resolution)))
		{
			ADuckPlayerController::SetRenderResolution(Resolution > 100.f ? 0.f : Resolution);
		}
	}
	else
	{
		constexpr int32 ActionCount = static_cast<int32>(EDuckBindableAction::MAX);
		const int32 RowsPerCol = FMath::DivideAndRoundUp(ActionCount, 2);
		constexpr float FirstRowY = 196.f;
		constexpr float RowStep = 40.f;
		constexpr float KeyX = 176.f;
		constexpr float KeyW = 116.f;
		constexpr float PadX = 308.f;
		for (float X : ColX)
		{
			P.Text(TEXT("Keyboard"), X + KeyX + KeyW * 0.5f, CaptionY, 15.f, KeyW, BillLit(), EDuckTextAlign::Center);
			P.Text(TEXT("Gamepad"), X + (PadX + ColW) * 0.5f, CaptionY, 15.f, 120.f, BillLit(), EDuckTextAlign::Center);
			U.Fill(BrassRule(0.35f), X, CaptionY + 13.f, ColW, 1.f / S);
		}
		const int32 FirstKey = Item;
		for (int32 Idx = 0; Idx < ActionCount; ++Idx)
		{
			const EDuckBindableAction Action = static_cast<EDuckBindableAction>(Idx);
			const float X = ColX[Idx / RowsPerCol];
			const float CY = FirstRowY + Idx % RowsPerCol * RowStep;
			const bool bListening = PC->bAwaitingRebind && PC->PendingRebindAction == Action;
			const bool bHot = Hot(X - 8.f, CY - RowStep * 0.5f, ColW + 16.f, RowStep);
			if (bHot || bListening) U.Board(BottleLit(), X - 8.f, CY - 19.f, ColW + 16.f, 38.f);
			FString Name = ADuckPlayerController::GetBindableActionDisplayName(Action);
			Name = Name.Left(1) + Name.Mid(1).ToLower();
			P.Text(Name, X, CY, 16.f, KeyX - 10.f, Feather());

			// A wide cap to click and change
			if (bListening)
			{
				const bool bBlink = FMath::Sin(GetWorld()->GetRealTimeSeconds() * 7.5f) > 0.f;
				U.Button(TEXT("Press a key"), X + KeyX, CY - 15.f, KeyW, 30.f, 14.f, true, bBlink);
			}
			else
			{
				if (bHot) U.Focus(X + KeyX, CY - 15.f, KeyW, 30.f);
				P.Board(bHot ? Bill() : SRGB(74, 69, 86), X + KeyX, CY - 15.f, KeyW, 30.f, 4.f);
				P.Text(PC->GetBoundKeyLabel(Action), X + KeyX + KeyW * 0.5f, CY - 2.f, 15.f, KeyW - 14.f, ButtonInk(bHot), EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			}
			P.Text(ADuckPlayerController::GetGamepadBindLabel(Action), X + (PadX + ColW) * 0.5f, CY, 15.f, ColW - PadX, Reed(), EDuckTextAlign::Center);
			if (Hit(bHot)) PC->BeginRebind(Action);
			else if (bHot && bOptionsKeys && Turn)
			{
				if (const int32 Across = Idx + Turn * RowsPerCol; Across >= 0 && Across < ActionCount) NextFocus = FirstKey + Across;
			}
		}
		U.Text(PC->bAwaitingRebind ? TEXT("Press any key or mouse button, or Esc to cancel") : TEXT("Choose a key to change it. The gamepad layout is fixed."),
			PanelW * 0.5f, 528.f, 15.f, 660.f, PC->bAwaitingRebind ? BillLit() : Reed(), EDuckTextAlign::Center);
	}

	// --- Ways out ---
	struct FMenuAction { const TCHAR* Label; TFunction<void()> Run; bool bPrimary = false; };
	TArray<FMenuAction, TInlineAllocator<4>> Actions;
	const bool bArmed = PartyView.bInParty && IsLeaveArmed(PC);
	if (bArmed)
	{
		U.Text(TEXT("End the game for everyone?"), Margin, ActionY, 19.f, 330.f, Feather());
		Actions.Add({ TEXT("End game"), [this, PC]() { RequestLeaveParty(PC); } });
		Actions.Add({ TEXT("Cancel"), [this]() { DisarmLeave(); } });
	}
	else
	{
		if (PC->ActiveOptionsTab == 1) Actions.Add({ TEXT("Reset keys"), [PC]() { PC->ResetKeybindsToDefault(); } });
		if (bInGameplay)
		{
			if (!PartyView.bInParty) Actions.Add({ TEXT("Main menu"), [PC]() { PC->ServerReturnToMainMenu(); } });
			else
			{
				Actions.Add({ TEXT("Leave party"), [this, PC]() { RequestLeaveParty(PC); } });
				if (PartyView.bHost) Actions.Add({ TEXT("To lobby"), [PC]() { PC->ServerReturnToMainMenu(); } });
			}
			Actions.Add({ TEXT("Resume"), [PC]() { PC->CloseMenusToGameplay(); }, true });
		}
		else
		{
			if (PartyView.bInParty) Actions.Add({ TEXT("Leave party"), [this, PC]() { RequestLeaveParty(PC); } });
			Actions.Add({ TEXT("Back"), [PC]()
			{
				// The title never appears while connected, so return to the screen that opened Options.
				if (PC->OptionsReturnScreen == EDuckMenuScreen::CharacterSelect) PC->OpenCharacterSelect();
				else if (PC->OptionsReturnScreen == EDuckMenuScreen::Multiplayer) PC->OpenMultiplayer();
				else PC->OpenMainMenu();
			}, true });
		}
	}
	// From the right edge, the way on always in the same place
	constexpr float ButtonW = 206.f;
	constexpr float ButtonPitch = ButtonW + 14.f;
	const int32 FirstAction = Item;
	TFunction<void()> Run;
	for (int32 I = 0; I < Actions.Num(); ++I)
	{
		const float X = PanelW - Margin - ButtonW - (Actions.Num() - 1 - I) * ButtonPitch;
		const bool bHot = Hot(X, ActionY - 24.f, ButtonW, 48.f);
		U.Button(Actions[I].Label, X, ActionY - 24.f, ButtonW, 48.f, 18.f, Actions[I].bPrimary, bHot);
		if (Hit(bHot)) Run = Actions[I].Run;
		if (bHot && bOptionsKeys && Turn) NextFocus = FirstAction + FMath::Clamp(I + Turn, 0, Actions.Num() - 1);
	}
	OptionsCount = Item;
	OptionsFocus = NextFocus;
	if (Run)
	{
		Run();
		// After the question, the keys rest on the harmless answer.
		if (!bArmed && IsLeaveArmed(PC)) OptionsFocus = FirstAction + 1;
	}
}
