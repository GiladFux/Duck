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
#include "Core/DuckCommsComponent.h"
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
	// Quick hits fan out to both sides, so each number can be read.
	static constexpr float Fan[] = {0.f, 1.f, -1.f, .5f, -.5f};
	Entry.Shift = Fan[DamageCount++ % UE_ARRAY_COUNT(Fan)];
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
	// One slow frame is no absence.
	if (!Found || (Now - Found->Seen > .25 && GFrameCounter > Found->Frame + 2))
	{
		Found = &Motions.Add(Key);
		*Found = {Start, Now, Now, GFrameCounter};
	}
	OutDelta = float(Now - Found->Seen);
	Found->Seen = Now;
	Found->Frame = GFrameCounter;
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

	if (bWaiting)
	{
		const float Inset = FMath::Max(3.5f, RimT + 1.5f);
		DrawCooldownSweep(X + Inset, Y + Inset, Size - Inset * 2.f, CooldownFrac);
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

// ============================================================================
// BATTLE HUD: SHARED PIECES
// ============================================================================

void ADuckHUD::TickBattleHud()
{
	const double Now = FPlatformTime::Seconds();
	const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	if (BarTrails.Num() > 256) for (auto It = BarTrails.CreateIterator(); It; ++It) if (Now - It->Value.Seen > 2.) It.RemoveCurrent();
	if (!GS) return;

	// Keys and ability names help at the start of a stage, and whenever Alt asks for details.
	const int32 Stage = GS->StageIndex * 2 + (GS->StagePhase == EDuckStagePhase::Haven ? 1 : 0);
	const bool bBreak = Now - BattleSeenAt > 20.;
	BattleSeenAt = Now;
	if (Stage != HintStage || bBreak)
	{
		HintStage = Stage;
		HintSince = Now;
	}
	const auto* PC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const bool bHints = Now - HintSince < 12. || WantsDetails() || (PC && PC->bShowInventoryOverlay);
	HintShow = Ease(FCrc::StrCrc32(TEXT("BattleHints")), bHints ? 1.f : 0.f, .35f);

	// The bar fills as the boss appears, and drains and fades once it is gone.
	if (GS->bBossActive)
	{
		if (!bBossSeen || BossNameShown != GS->BossTitle)
		{
			BossSince = Now;
			BossNameShown = GS->BossTitle;
			BossMarks.Reset();
		}
		bBossSeen = true;
		BossHintShown = GS->BossGimmickPrompt;
		BossShareShown = FMath::Clamp(GS->BossHealthPercent, 0.f, 1.f);
		BossShow = EaseOutCubic(float(Now - BossSince) / .4f);
		if (BossMarks.IsEmpty())
		{
			for (TActorIterator<ADuckBossCharacter> It(GetWorld()); It; ++It) if (!It->IsDead()) BossMarks = It->GetPhaseMarks();
		}
	}
	else if (bBossSeen)
	{
		bBossSeen = false;
		BossGoneAt = Now;
		BossHintShown.Reset();
		if (GS->StagePhase != EDuckStagePhase::TeamWipe) BossShareShown = 0.f;
	}
	if (!GS->bBossActive) BossShow = 1.f - FMath::Clamp(float(Now - BossGoneAt - .5) / .4f, 0.f, 1.f);
}

float ADuckHUD::TrailOf(uint32 Key, float Share)
{
	const double Now = FPlatformTime::Seconds();
	FBarTrail* Found = BarTrails.Find(Key);
	if (!Found || Now - Found->Seen > 1.) Found = &BarTrails.Add(Key, {Share, Share, Now, Now});
	FBarTrail& Trail = *Found;
	// What was lost stays visible for a moment, then runs down to what is left.
	if (Share < Trail.Last - .0005f && Trail.Value - Trail.Last < .004f) Trail.HitAt = Now;
	Trail.Last = Share;
	const float Delta = FMath::Min(float(Now - Trail.Seen), .1f);
	Trail.Seen = Now;
	if (Share >= Trail.Value) Trail.Value = Share;
	else if (Now - Trail.HitAt > .3) Trail.Value = FMath::Max(Share, FMath::Lerp(Share, Trail.Value, FMath::Exp(-6.f * Delta)) - .02f * Delta);
	return Trail.Value;
}

void ADuckHUD::DrawBattleBar(uint32 Key, float X, float Y, float W, float H, float Share, FLinearColor Color, float Alpha,
	float Barrier, float Alarm, TConstArrayView<float> Marks)
{
	if (!Canvas || W <= 4.f || H <= 2.f || Alpha <= .01f) return;
	Share = FMath::Clamp(Share, 0.f, 1.f);
	Barrier = FMath::Clamp(Barrier, 0.f, 1.f - Share);
	const float Trail = TrailOf(Key, Share + Barrier);
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float C = FMath::Clamp(H * .32f, 1.5f, 9.f * Scale);
	const float Inset = H < 11.f ? 1.f : 2.f * Scale;

	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	const FCanvasUVTri Proto = Item.TriangleList[0];
	Item.TriangleList.Reset();
	TArray<FCanvasUVTri>& List = Item.TriangleList;

	const DuckHudGeom::FOctagon Track = DuckHudGeom::MakeOctagon(X, Y, W, H, C, C);
	const FLinearColor Rim = FMath::Lerp(OutlineInk(.9f * Alpha), Danger(Alpha), Alarm);
	DuckHudGeom::PushOctagonRingUniform(List, Proto, Track, DuckHudGeom::OffsetOctagon(X, Y, W, H, C, C, (1.5f + 2.5f * Alarm) * Scale), Rim, WithAlpha(Rim, 0.f));
	DuckHudGeom::PushOctagonFill(List, Proto, Track, OutlineInk(.92f * Alpha), Hollow(.92f * Alpha));

	const float IX = X + Inset, IY = Y + Inset, IW = W - 2.f * Inset, IH = H - 2.f * Inset;
	const float FC = FMath::Max(0.f, C - Inset * .6f);
	auto Right = [&](float At) { return At > .995f ? FC : 0.f; };
	if (Trail > Share + Barrier + .001f)
	{
		DuckHudGeom::DrawBeveledFillRect(List, Proto, IX, IY, IW * Trail, IH, FMath::Lerp(NeckRing(Alpha), Bill(Alpha), .35f), FC, Right(Trail));
	}
	if (Share > 0.f) DuckHudGeom::DrawBeveledFillRect(List, Proto, IX, IY, FMath::Max(2.f, IW * Share), IH, WithAlpha(Color, Alpha), FC, Right(Share));
	if (Barrier > 0.f)
	{
		DuckHudGeom::DrawBeveledFillRect(List, Proto, IX + IW * Share, IY, IW * Barrier, IH, Speculum(Alpha), Share > 0.f ? 0.f : FC, Right(Share + Barrier));
	}
	for (const float Mark : Marks)
	{
		const float MX = IX + IW * Mark;
		DuckHudGeom::PushQuad(List, Proto, FVector2D(MX - Scale, IY), OutlineInk(.9f * Alpha), FVector2D(MX + Scale, IY), OutlineInk(.9f * Alpha),
			FVector2D(MX + Scale, IY + IH), OutlineInk(.9f * Alpha), FVector2D(MX - Scale, IY + IH), OutlineInk(.9f * Alpha));
	}
	Canvas->DrawItem(Item);
}

void ADuckHUD::DrawShade(float X, float Y, float W, float H, float TL, float TR, float BR, float BL, FLinearColor Ink)
{
	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	const FCanvasUVTri Proto = Item.TriangleList[0];
	Item.TriangleList.Reset();
	// A single quad would show its diagonal.
	constexpr int32 N = 8;
	auto At = [&](int32 I, int32 J)
	{
		const float U = float(I) / N, V = float(J) / N;
		const float A = FMath::Lerp(FMath::Lerp(TL, TR, U), FMath::Lerp(BL, BR, U), V);
		return WithAlpha(Ink, FMath::Pow(A, .8f));
	};
	for (int32 I = 0; I < N; ++I) for (int32 J = 0; J < N; ++J)
	{
		const float L = X + W * I / N, R = X + W * (I + 1) / N, T = Y + H * J / N, B = Y + H * (J + 1) / N;
		DuckHudGeom::PushQuad(Item.TriangleList, Proto, FVector2D(L, T), At(I, J), FVector2D(R, T), At(I + 1, J), FVector2D(R, B), At(I + 1, J + 1), FVector2D(L, B), At(I, J + 1));
	}
	Canvas->DrawItem(Item);
}

void ADuckHUD::DrawSoftBand(float CX, float Y, float W, float H, float Alpha)
{
	if (Alpha <= .01f) return;
	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	const FCanvasUVTri Proto = Item.TriangleList[0];
	Item.TriangleList.Reset();
	constexpr int32 NX = 14, NY = 6;
	auto Bump = [](float T) { const float E = FMath::Clamp(1.f - FMath::Abs(2.f * T - 1.f), 0.f, 1.f) * 1.7f; const float C = FMath::Min(1.f, E); return C * C * (3.f - 2.f * C); };
	auto At = [&](int32 I, int32 J) { return PondShade(Alpha * Bump(float(I) / NX) * Bump(float(J) / NY)); };
	for (int32 I = 0; I < NX; ++I) for (int32 J = 0; J < NY; ++J)
	{
		const float L = CX + W * (float(I) / NX - .5f), R = CX + W * (float(I + 1) / NX - .5f), T = Y + H * J / NY, B = Y + H * (J + 1) / NY;
		DuckHudGeom::PushQuad(Item.TriangleList, Proto, FVector2D(L, T), At(I, J), FVector2D(R, T), At(I + 1, J), FVector2D(R, B), At(I + 1, J + 1), FVector2D(L, B), At(I, J + 1));
	}
	Canvas->DrawItem(Item);
}

void ADuckHUD::DrawGem(float CX, float CY, float R, FLinearColor Paint)
{
	auto Diamond = [&](float Size, const FLinearColor& Top, const FLinearColor& Low)
	{
		FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
		Item.BlendMode = SE_BLEND_Translucent;
		const FCanvasUVTri Proto = Item.TriangleList[0];
		Item.TriangleList.Reset();
		const FVector2D L(CX - Size, CY), R2(CX + Size, CY);
		DuckHudGeom::PushTri(Item.TriangleList, Proto, L, Top, FVector2D(CX, CY - Size), Top, R2, Top);
		DuckHudGeom::PushTri(Item.TriangleList, Proto, L, Low, R2, Low, FVector2D(CX, CY + Size), Low);
		Canvas->DrawItem(Item);
	};
	const float Edge = FMath::Max(1.5f, R * .28f);
	Diamond(R + Edge, OutlineInk(.9f * Paint.A), OutlineInk(.9f * Paint.A));
	Diamond(R, FMath::Lerp(Paint, WithAlpha(FLinearColor::White, Paint.A), .2f), ScaleRGB(Paint, .66f, Paint.A));
}

float ADuckHUD::KeycapWidth(const FString& Key, float S)
{
	return FMath::Max(27.f * S, float(MeasureStyledText(Key, EDuckTextStyle::BadgeCompact, 14.f * S / CachedUiScale).X) + 14.f * S);
}

float ADuckHUD::DrawKeycap(const FString& Key, float CX, float CY, float S, float Alpha, bool bDim)
{
	const float W = KeycapWidth(Key, S), H = 23.f * S;
	DrawPillBadge(CX - W * .5f, CY - H * .5f, W, H, Key, bDim ? Hollow(.95f * Alpha) : BottleLit(.97f * Alpha), bDim ? Reed(Alpha) : Feather(Alpha), 14.f * S / CachedUiScale);
	return W;
}

void ADuckHUD::DrawMarkerPill(const FString& Label, FLinearColor Tint, float CX, float CY, float W, float H, float Pt, bool bAlarm)
{
	const float C = DuckHudGeom::ComputeChamfer(Canvas, W, H, .3f, 8.f);
	DuckHudGeom::DrawChamferedBoard(Canvas, CX - W * .5f, CY - H * .5f, W, H, bAlarm ? Chestnut(.94f) : Bottle(.84f), 0.f, C, C, false, true, WithAlpha(Tint, .6f), false, 1.5f);
	DrawCombatLabel(Label, Tint, CX, CY, W - 8.f, Pt, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
}

void ADuckHUD::DrawCooldownSweep(float X, float Y, float Size, float Share)
{
	if (!Canvas || Share <= .001f) return;
	const float Half = Size * .5f;
	const FVector2D Mid(X + Half, Y + Half);
	auto Edge = [&](float Turn)
	{
		const FVector2D Dir(FMath::Sin(Turn * UE_TWO_PI), -FMath::Cos(Turn * UE_TWO_PI));
		return Mid + Dir * (Half / FMath::Max(FMath::Abs(Dir.X), FMath::Abs(Dir.Y)));
	};
	FCanvasTriangleItem Item(FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector, GWhiteTexture);
	Item.BlendMode = SE_BLEND_Translucent;
	const FCanvasUVTri Proto = Item.TriangleList[0];
	Item.TriangleList.Reset();
	// Clears clockwise from the top. Every eighth of a turn is a corner or the middle of a side.
	constexpr int32 Steps = 48;
	const float From = 1.f - FMath::Min(Share, 1.f);
	for (int32 I = FMath::FloorToInt(From * Steps); I < Steps; ++I)
	{
		DuckHudGeom::PushTri(Item.TriangleList, Proto, Mid, PondShade(.66f), Edge(FMath::Max(From, float(I) / Steps)), PondShade(.66f), Edge(float(I + 1) / Steps), PondShade(.66f));
	}
	Canvas->DrawItem(Item);
	const FVector2D Hand = Edge(From);
	DrawLine(Mid.X, Mid.Y, Hand.X, Hand.Y, BillLit(.9f), FMath::Max(1.5f, Size * .025f));
}

FBox2D ADuckHUD::DockTile(int32 Slot) const
{
	// 0 to 3 are the abilities, centred on the screen. -1 is the item, a little smaller and set apart.
	const float S = GetCombatHudScale();
	const float Tile = 90.f * S, Gap = 12.f * S;
	const float Left = Canvas->ClipX * .5f - Tile * 2.f - Gap * 1.5f;
	const float Bottom = Canvas->ClipY - 20.f * S;
	const float Side = Slot < 0 ? 74.f * S : Tile;
	const float X = Slot < 0 ? Left - 24.f * S - Side : Left + Slot * (Tile + Gap);
	return FBox2D(FVector2D(X, Bottom - Side), FVector2D(X + Side, Bottom));
}

float ADuckHUD::GetAbilityDockTopY() const
{
	// The row of names over the tiles counts, also while it is hidden.
	return Canvas ? float(DockTile(0).Min.Y) - 24.f * GetCombatHudScale() : 600.f;
}

float ADuckHUD::GetAbilityDockLeftX() const
{
	return DockTile(-1).Min.X;
}

float ADuckHUD::GetCombatHudScale() const
{
	return FMath::Clamp(FMath::Min(Canvas->ClipX / 1200.f, Canvas->ClipY / 864.f), 0.82f, 1.8f);
}

float ADuckHUD::GetVitalsRightX() const
{
	return FMath::Min(446.f * GetCombatHudScale(), GetAbilityDockLeftX() - 18.f * GetCombatHudScale());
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
	const FVector2D Min(Canvas->ClipX - 340.f * S, 12.f * S);
	return FBox2D(Min, Min + FVector2D(322.f * S, (106.f + 34.f * HintShow) * S));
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
	if (PC && DrawBossFilm(PC)) return;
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

	TickBattleHud();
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
	const float K = FMath::Max(1.f, Canvas->ClipY / 900.f);
	const float CX = FMath::RoundToFloat(Canvas->ClipX * 0.5f);
	const float CY = FMath::RoundToFloat(Canvas->ClipY * 0.5f);
	const bool bHit = (HitmarkerTimer > 0.f);
	const FLinearColor Col = bHit
		? (bHitmarkerCrit ? BillLit(1.f) : Danger(1.f))
		: Feather(0.92f);

	// Four ticks around a dot. They open a little on a hit.
	const float In = (5.f + (bHit ? 3.f : 0.f)) * K, Len = 6.f * K, Thick = 2.f * K;
	for (const bool bEdge : {true, false})
	{
		const float E = bEdge ? K : 0.f;
		const FLinearColor Ink = bEdge ? OutlineInk(0.62f) : Col;
		DrawRect(Ink, CX - In - Len - E, CY - Thick * .5f - E, Len + 2.f * E, Thick + 2.f * E);
		DrawRect(Ink, CX + In - E, CY - Thick * .5f - E, Len + 2.f * E, Thick + 2.f * E);
		DrawRect(Ink, CX - Thick * .5f - E, CY - In - Len - E, Thick + 2.f * E, Len + 2.f * E);
		DrawRect(Ink, CX - Thick * .5f - E, CY + In - E, Thick + 2.f * E, Len + 2.f * E);
		DrawRect(Ink, CX - 1.5f * K - E, CY - 1.5f * K - E, 3.f * K + 2.f * E, 3.f * K + 2.f * E);
	}

	if (bHit)
	{
		const float O = (bHitmarkerCrit ? 15.f : 12.f) * K;
		const float I = 7.f * K;
		for (const float SX : {-1.f, 1.f}) for (const float SY : {-1.f, 1.f})
		{
			DrawLine(CX + O * SX, CY + O * SY, CX + I * SX, CY + I * SY, OutlineInk(.6f), 4.f * K);
			DrawLine(CX + O * SX, CY + O * SY, CX + I * SX, CY + I * SY, Col, 2.f * K);
		}
	}
}

// ============================================================================
// STAGE, CLOCK AND THREAT
// ============================================================================

void ADuckHUD::DrawTopRightStageInfo()
{
	ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return;

	// One group of lettering on a soft shade: the clock, where you are, how hard it is.
	const float S = GetCombatHudScale();
	const FBox2D Card = GetStageCardRect();
	const float Right = Card.Max.X;
	const float W = Card.GetSize().X;
	DrawShade(Canvas->ClipX - 560.f * S, 0.f, 560.f * S, 210.f * S, 0.f, .92f, 0.f, 0.f);

	const int32 Elapsed = FMath::Max(0, FMath::FloorToInt(GS->RunElapsedSeconds));
	DrawCombatLabel(FString::Printf(TEXT("%02d:%02d"), Elapsed / 60, Elapsed % 60), Feather(),
		Right, 31.f * S, W * .5f, 30.f * S, EDuckTextAlign::Right, EDuckTextStyle::HeroTitle);

	const bool bVictory = GS->StagePhase == EDuckStagePhase::StageCleared && DuckCampaign::IsFinale(GS->StageIndex) && !IsPartyGuest();
	DrawCombatLabel(bVictory ? FString(TEXT("[Home] Take the egg home")) : FString::Printf(TEXT("Stage %d  %s"), GS->StageIndex, *GS->ActiveThemeName),
		bVictory ? BillLit() : Feather(), Right, 64.f * S, W, 18.f * S, EDuckTextAlign::Right);

	const float ThreatFrac = FMath::Clamp(FMath::Log2(GS->GetShownThreat()) / 5.2f, 0.06f, 1.f);
	const FLinearColor ThreatCol = FMath::Lerp(BillLit(), Danger(), ThreatFrac);
	const FString Threat = FString::Printf(TEXT("%s %.1fx"), *GS->GetThreatTierLabel(), GS->GetShownThreat());
	const float ThreatW = MeasureStyledText(Threat, EDuckTextStyle::MenuText, 15.f * S / CachedUiScale).X;
	DrawCombatLabel(Threat, ThreatCol, Right, 90.f * S, W * .6f, 15.f * S, EDuckTextAlign::Right);
	DrawCombatLabel(DuckScaling::DifficultyName(GS->Difficulty), DifficultyInk(GS->Difficulty), Right - ThreatW - 14.f * S, 90.f * S, W * .36f, 15.f * S, EDuckTextAlign::Right);
	DrawBattleBar(FCrc::StrCrc32(TEXT("Threat")), Right - 176.f * S, 106.f * S, 176.f * S, 7.f * S, ThreatFrac, ThreatCol);

	if (HintShow <= .02f) return;
	const ADuckPlayerController* DuckPC = Cast<ADuckPlayerController>(GetOwningPlayerController());
	const bool bSandbox = DuckPC && DuckPC->IsSandbox();
	const TPair<FString, FString> Hints[] = {
		{bSandbox ? FString(TEXT("B")) : DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::ClassMenu) : TEXT("C"), bSandbox ? TEXT("Sandbox") : TEXT("Class")},
		{DuckPC ? DuckPC->GetBoundKeyLabel(EDuckBindableAction::Inventory) : TEXT("TAB"), TEXT("Relics")}};
	float X = Right;
	for (const auto& [Key, Label] : Hints)
	{
		const float LabelW = MeasureStyledText(Label, EDuckTextStyle::MenuText, 14.f * S / CachedUiScale).X;
		DrawCombatLabel(Label, Feather(.9f * HintShow), X, 138.f * S, LabelW + 2.f, 14.f * S, EDuckTextAlign::Right);
		const float KeyW = KeycapWidth(Key, S);
		DrawKeycap(Key, X - LabelW - 7.f * S - KeyW * .5f, 138.f * S, S, HintShow);
		X -= LabelW + KeyW + 25.f * S;
	}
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
	const float Base = Canvas->ClipY - 16.f * S;
	const float Left = 102.f * S;
	const float Right = GetVitalsRightX();
	const float W = Right - Left;
	if (W <= 20.f) return;

	const float MaxHP = FMath::Max(1.f, AS->GetMaxHealth());
	const float HP = FMath::Clamp(AS->GetHealth(), 0.f, MaxHP);
	const float Shield = FMath::Max(0.f, AS->GetShield());
	const float Low = Ease(FCrc::StrCrc32(TEXT("LowHealth")), HP > 0.f && HP < MaxHP * 0.3f ? 1.f : 0.f, .2f);
	const float Beat = Low * (0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 6.5f));
	if (Low > .01f)
	{
		// The sides of the screen glow while one more hit could be the last.
		const float Glow = .30f * Low + .14f * Beat, Wide = 130.f * S;
		DrawShade(0.f, 0.f, Wide, Canvas->ClipY, Glow, 0.f, 0.f, Glow, Crimson());
		DrawShade(Canvas->ClipX - Wide, 0.f, Wide, Canvas->ClipY, 0.f, Glow, Glow, 0.f, Crimson());
	}
	DrawShade(0.f, Canvas->ClipY - 200.f * S, 620.f * S, 200.f * S, 0.f, 0.f, .12f, .95f);

	// Health: the number, then the bar. A barrier counts on top and lengthens the full bar.
	const float NumberY = Base - 93.f * S;
	const FString Health = FString::Printf(TEXT("%.0f"), HP);
	const float BigPt = 36.f * S;
	const float HealthW = MeasureStyledText(Health, EDuckTextStyle::HudNumeric, BigPt / CachedUiScale).X;
	DrawCombatLabel(Health, FMath::Lerp(Feather(), SRGB(255, 132, 108), Low * .6f + .4f * Beat), Left, NumberY, W * .5f, BigPt, EDuckTextAlign::Left, EDuckTextStyle::HudNumeric);
	DrawCombatLabel(FString::Printf(TEXT("/ %.0f"), MaxHP), Feather(.86f), Left + FMath::Min(HealthW, W * .5f) + 8.f * S, NumberY + 6.f * S, W * .3f, 18.f * S);
	if (Shield > 0.f)
	{
		DrawCombatLabel(FString::Printf(TEXT("+%.0f"), Shield), Speculum(), Right, NumberY + 3.f * S, W * .25f, 24.f * S, EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
	}
	const float Full = MaxHP + Shield;
	static constexpr float Quarters[] = {.25f, .5f, .75f};
	float Ticks[3];
	for (int32 I = 0; I < 3; ++I) Ticks[I] = Quarters[I] * MaxHP / Full;
	DrawBattleBar(FCrc::StrCrc32(TEXT("OwnHealth")), Left, Base - 72.f * S, W, 30.f * S, HP / Full, FMath::Lerp(Leaf(), Danger(), Low), 1.f, Shield / Full, Beat, Ticks);

	// Experience runs under it into the level's badge.
	const float Progress = FMath::Clamp(float(PS->GetRunXP()) / FMath::Max(1, PS->GetXPToNextLevel()), 0.f, 1.f);
	DrawBattleBar(FCrc::StrCrc32(TEXT("OwnXP")), Left - 6.f * S, Base - 36.f * S, W + 6.f * S, 7.f * S, Ease(FCrc::StrCrc32(TEXT("XPFill")), Progress, .3f), BillLit());

	const int32 Level = PS->GetRunLevel();
	const double Now = FPlatformTime::Seconds();
	if (Level != LevelSeen)
	{
		if (Level == LevelSeen + 1) LevelAt = Now;
		LevelSeen = Level;
	}
	const float Rise = 1.f - FMath::Clamp(float(Now - LevelAt) / .8f, 0.f, 1.f);
	const float Side = (70.f + 8.f * Rise * Rise) * S;
	const float BX = 54.f * S, BY = Base - 52.f * S;
	DuckHudGeom::DrawChamferedBoard(Canvas, BX - Side * .5f, BY - Side * .5f, Side, Side, FMath::Lerp(BottleLit(), Bill(), Rise), 3.f * S,
		Side * .29f, Side * .29f, true, true, FMath::Lerp(BrassRule(), BillLit(), Rise), false, 2.5f * S);
	DrawCombatLabel(TEXT("Level"), Reed(), BX, BY - 18.f * S, Side * .8f, 13.f * S, EDuckTextAlign::Center);
	DrawCombatLabel(FString::FromInt(Level), Feather(), BX, BY + 7.f * S, Side * .8f, 30.f * S, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);

	const float RowY = Base - 12.f * S;
	float X = Left;
	if (Inv)
	{
		DrawGem(X + 8.f * S, RowY, 7.f * S, BillLit());
		const FString Gold = FString::Printf(TEXT("%d gold"), FMath::RoundToInt(Ease(FCrc::StrCrc32(TEXT("GoldCount")), Inv->Gold, .25f)));
		DrawCombatLabel(Gold, BillLit(), X + 23.f * S, RowY, W * .5f, 21.f * S, EDuckTextAlign::Left, EDuckTextStyle::SectionHeader);
		X += 23.f * S + MeasureStyledText(Gold, EDuckTextStyle::SectionHeader, 21.f * S / CachedUiScale).X + 20.f * S;
	}
	if (const int32 Power = PS->GetHaven()->DuckPower; Power > 0)
	{
		DrawCombatLabel(FString::Printf(TEXT("%d Duck Power"), Power), Speculum(), X, RowY + S, W * .34f, 15.f * S);
	}
	DrawCombatLabel(WantsDetails() ? FString::Printf(TEXT("%d / %d XP"), PS->GetRunXP(), PS->GetXPToNextLevel()) : FString::Printf(TEXT("%d kills"), PS->GetKills()),
		Feather(.86f), Right, RowY + S, W * .3f, 14.f * S, EDuckTextAlign::Right);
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

	const float S = GetCombatHudScale();
	const double Now = FPlatformTime::Seconds();
	const ADuckPlayerCharacter* PlayerChar = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;

	// 1 right after a slot became ready again, 0 soon after. Slot 4 is the item.
	auto ReadyFlash = [&](int32 Slot, bool bWaiting)
	{
		if (DockWaiting[Slot] && !bWaiting) DockReadyAt[Slot] = Now;
		DockWaiting[Slot] = bWaiting;
		return 1.f - FMath::Clamp(float(Now - DockReadyAt[Slot]) / .45f, 0.f, 1.f);
	};
	auto Flash = [&](const FBox2D& Box, float Amount)
	{
		if (Amount <= .01f) return;
		const float Out = 12.f * S * (1.f - Amount);
		const float Side = Box.GetSize().X + 2.f * Out;
		const float C = DuckHudGeom::ComputeChamfer(Canvas, Side, Side, .12f, 8.f);
		DrawBoard(Box.Min.X, Box.Min.Y, Box.GetSize().X, Box.GetSize().Y, NeckRing(.55f * Amount));
		DuckHudGeom::DrawChamferedBoard(Canvas, Box.Min.X - Out, Box.Min.Y - Out, Side, Side, FLinearColor(0.f, 0.f, 0.f, .006f), 0.f, C, C, false, true, BillLit(Amount), false, 3.f * S);
	};
	auto Seconds = [&](const FBox2D& Box, float Rem)
	{
		const FString Left = Rem >= 3.f ? FString::FromInt(FMath::CeilToInt(Rem)) : FString::Printf(TEXT("%.1f"), FMath::Max(.1f, Rem));
		DrawCombatLabel(Left, Feather(), Box.GetCenter().X, Box.GetCenter().Y - 4.f * S, Box.GetSize().X, 34.f * S, EDuckTextAlign::Center, EDuckTextStyle::HudNumeric);
	};
	auto Name = [&](const FString& Label, const FBox2D& Box, FLinearColor Ink)
	{
		DrawCombatLabel(Label, WithAlpha(Ink, HintShow), Box.GetCenter().X, Box.Min.Y - 12.f * S, Box.GetSize().X + 10.f * S, 15.f * S, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	};
	DrawSoftBand(Canvas->ClipX * .5f - 40.f * S, GetAbilityDockTopY() - 30.f * S, 760.f * S, 250.f * S, .5f);

	// --- The item on [Q] ---
	{
		const UDuckItemData* Item = Inv ? Inv->ActiveItem.Get() : nullptr;
		const float Rem = Item ? Inv->GetActiveItemCooldownRemaining() : 0.f;
		const bool bWaiting = Item && Rem > 0.f;
		const FBox2D Box = DockTile(-1);
		const float X = Box.Min.X, Y = Box.Min.Y, Side = Box.GetSize().X;
		const float Ready = ReadyFlash(4, bWaiting);
		if (Item)
		{
			DrawSlot(X, Y, Side, GetRichRarityColor(Item->Rarity), true, GetIconForItem(Item));
			if (bWaiting)
			{
				DrawCooldownSweep(X + 4.f * S, Y + 4.f * S, Side - 8.f * S, Rem / FMath::Max(1.f, Item->ActiveCooldown));
				Seconds(Box, Rem);
			}
			Flash(Box, Ready);
			Name(GetConciseConsumableLabel(Item), Box, Feather());
		}
		else
		{
			// An empty socket with an inlay where the item will sit
			const float C = DuckHudGeom::ComputeChamfer(Canvas, Side, Side, .12f, 7.5f);
			DuckHudGeom::DrawChamferedBoard(Canvas, X, Y, Side, Side, Hollow(.8f), 0.f, C, C, false, true, BrassRule(.5f), false, 1.5f * S);
			DrawGem(Box.GetCenter().X, Box.GetCenter().Y - 5.f * S, 14.f * S, BrassRule(.34f));
			DrawGem(Box.GetCenter().X, Box.GetCenter().Y - 5.f * S, 8.f * S, Hollow(.9f));
			Name(TEXT("No item"), Box, Feather(.86f));
		}
		const float KeyW = DrawKeycap(ActiveKey, Box.GetCenter().X, Box.Max.Y, S, 1.f, !Item || bWaiting);

		if (Item)
		{
			FDuckHudHoverTarget& Target = AddHoverTarget(
				X, Y, Side,
				Item->DisplayName.ToString(),
				FString::Printf(TEXT("[%s] Equipment, %.0f s cooldown"), *ActiveKey, Item->ActiveCooldown),
				BuildItemSummaryLine(Item),
				GetRichRarityColor(Item->Rarity));
			Target.Item = Item;
			Target.KeyBadgeW = KeyW;
		}
	}

	if (PlayerChar && PlayerChar->IsSprinting() && !PlayerChar->IsDead())
	{
		DrawCombatLabel(TEXT("Sprint"), Speculum(), Canvas->ClipX * .5f, DockTile(0).Min.Y - (14.f + 20.f * HintShow) * S, 120.f * S, 16.f * S, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
	}

	// --- The four abilities ---
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		const FBox2D Box = DockTile(i);
		const float X = Box.Min.X, TileY = Box.Min.Y, TileSize = Box.GetSize().X;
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
		}
		else
		{
			bOnCD = ASC->GetCooldownRemainingForTag(Slots[i].CdTag, Rem, Total) && Total >= 1.f;
		}
		const float CdFrac = (bOnCD && Total > 0.f) ? FMath::Clamp(Rem / Total, 0.f, 1.f) : 0.f;

		DrawAbilityIconTile(CDO, X, TileY, TileSize, Accent, CdFrac);
		if (bOnCD) Seconds(Box, Rem);
		Flash(Box, ReadyFlash(i, bOnCD));

		const float LowBarY = TileY + TileSize - 23.f * S;	// Clear of the keycap on the lower edge
		if (bIsDashSlot && MaxDashCharges > 1)
		{
			// One pip for each charge. The next one fills as it comes back.
			const float PipW = FMath::Min(20.f * S, (TileSize - 16.f * S) / MaxDashCharges - 4.f * S);
			const float PipX = Box.GetCenter().X - (MaxDashCharges * (PipW + 4.f * S) - 4.f * S) * .5f;
			for (int32 Pip = 0; Pip < MaxDashCharges; ++Pip)
			{
				const float Part = Pip < DashCharges ? 1.f : Pip == DashCharges && DashRechDur > 0.f ? FMath::Clamp(1.f - DashRechRem / DashRechDur, 0.f, 1.f) : 0.f;
				DrawProgressBar(PipX + Pip * (PipW + 4.f * S), TileY + 7.f * S, PipW, 11.f * S, Part, Pip < DashCharges ? BillLit() : Reed(), OutlineInk(.95f), TEXT(""), 0);
			}
		}

		const float TagW = 42.f * S, TagH = 24.f * S;
		const float TagX = X + TileSize - TagW + 5.f * S, TagY = TileY - 5.f * S;
		// Ricochet: quick rounds waiting for the next left click
		const int32 RollShots = Slots[i].CdTag == DuckTags::Cooldown_Primary && PlayerChar ? PlayerChar->GetRollShots() : 0;
		if (RollShots > 0)
		{
			DrawPillBadge(TagX, TagY, TagW, TagH, FString::Printf(TEXT("x%d"), RollShots), Bill(), Bark(), 16.f * S / CachedUiScale);
			// How long they are still there
			DrawProgressBar(X + 7.f * S, LowBarY, TileSize - 14.f * S, 7.f * S, PlayerChar->GetRollShotsLeft(), BillLit(), Hollow(0.95f), TEXT(""), 0);
		}

		// Ironbeak: how hard the punch would be right now
		if (Slots[i].CdTag == DuckTags::Cooldown_Special && PlayerChar && PlayerChar->IsShownChargingPunch())
		{
			const float Power = PlayerChar->GetShownPunchScore();
			DrawProgressBar(X + 7.f * S, LowBarY - 3.f * S, TileSize - 14.f * S, 11.f * S, Power, Power >= 1.f ? BillLit() : Bill(), Hollow(0.95f), TEXT(""), 0);
		}

		// The same rounds make Deadeye crit.
		if (Slots[i].CdTag == DuckTags::Cooldown_Special && PlayerChar && PlayerChar->GetRollShots() > 0)
		{
			DrawPillBadge(TagX, TagY, TagW, TagH, TEXT("Crit"), Bill(), Bark(), 14.f * S / CachedUiScale);
		}

		const float KeyW = DrawKeycap(Slots[i].Key, Box.GetCenter().X, Box.Max.Y, S, 1.f, bOnCD);
		if (!CDO) continue;
		Name(GetAbilityDockLabel(CDO), Box, bOnCD ? Reed() : Feather());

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

	const float S = GetCombatHudScale();
	const float BoxSize = 54.f * S;
	const float Gap = 7.f * S;
	const float Margin = 18.f * S;
	const float FreeW = Canvas->ClipX - float(DockTile(3).Max.X) - Margin - 26.f * S;
	constexpr int32 Limit = 8;
	const bool bHasOverflow = TotalEntries > Limit || TotalEntries * (BoxSize + Gap) - Gap > FreeW;
	const float OverflowW = bHasOverflow ? 46.f * S : 0.f;
	const int32 MaxVisible = FMath::Clamp(FMath::FloorToInt((FreeW + (bHasOverflow ? -OverflowW : Gap)) / (BoxSize + Gap)), 0, Limit);
	const int32 Shown = FMath::Min(TotalEntries, MaxVisible);
	const float StripW = Shown * BoxSize + (Shown - 1) * Gap + (bHasOverflow ? (Gap + OverflowW) : 0.f);
	const float StartX = Canvas->ClipX - StripW - Margin;
	const float Y = Canvas->ClipY - BoxSize - 20.f * S;
	DrawShade(StartX - 60.f * S, Y - 50.f * S, Canvas->ClipX - StartX + 60.f * S, Canvas->ClipY - Y + 50.f * S, 0.f, 0.f, .6f, 0.f);

	for (int32 i = 0; i < Shown; ++i)
	{
		const FDuckRelicEntry& Entry = RelicComp->Relics.Entries[i];
		if (!Entry.Relic) continue;

		const float BX = StartX + i * (BoxSize + Gap);
		DrawRelicIconOrEmblem(Entry.Relic, BX, Y, BoxSize);
		if (Entry.StackCount > 1)
		{
			DrawCombatLabel(FString::Printf(TEXT("x%d"), Entry.StackCount), Feather(), BX + BoxSize - 2.f * S, Y + BoxSize - 7.f * S, BoxSize, 16.f * S, EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
		}
	}

	if (bHasOverflow)
	{
		DrawCombatLabel(FString::Printf(TEXT("+%d"), TotalEntries - Shown), Feather(), Canvas->ClipX - Margin, Y + BoxSize * .5f, OverflowW, 20.f * S, EDuckTextAlign::Right, EDuckTextStyle::HudNumeric);
	}
}

// ============================================================================
// BOSS BAR AND STAGE BANNER
// ============================================================================

void ADuckHUD::DrawBossBarAndBanner()
{
	TopBlockRect = FBox2D(ForceInit);
	ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return;

	const float S = GetCombatHudScale();
	const float CenterX = Canvas->ClipX * 0.5f;
	const float AvailableW = 2.f * (float(GetStageCardRect().Min.X) - CenterX - 12.f);
	if (AvailableW < 160.f) return;
	auto Claim = [&](float Top, float Bottom, float W) { TopBlockRect += FBox2D(FVector2D(CenterX - W * .5f, Top), FVector2D(CenterX + W * .5f, Bottom)); };

	if (BossShow > .01f)
	{
		const float A = BossShow;
		const double Now = FPlatformTime::Seconds();
		const float W = FMath::Min(800.f * S, AvailableW - 24.f * S) * (.7f + .3f * (bBossSeen ? A : 1.f));
		const float X = CenterX - W * 0.5f;
		const float BarY = 58.f * S;
		const float BarH = 14.f * S;

		// "PHASE 2  —  SWEEP  ·  JUMP OR DASH OUT": the phase, the attack and how to answer it
		FString Phase, Tell, Move, Advice;
		if (!BossHintShown.Split(TEXT("—"), &Phase, &Tell)) (BossHintShown.StartsWith(TEXT("PHASE")) ? Phase : Tell) = BossHintShown;
		if (!Tell.Split(TEXT("·"), &Move, &Advice)) Advice = Tell;
		Move = SentenceCase(Move);
		Advice = SentenceCase(Advice);

		DrawSoftBand(CenterX, -24.f * S, W * 1.25f, 116.f * S, .62f * A);
		const FString PhaseText = SentenceCase(Phase);
		const float SideW = 96.f * S;
		DrawCombatLabel(BossNameShown, Feather(A), CenterX, 33.f * S, W - 2.f * SideW, 31.f * S, EDuckTextAlign::Center, EDuckTextStyle::HeroTitle);
		DrawCombatLabel(PhaseText, Feather(.9f * A), X + 8.f * S, 41.f * S, SideW, 16.f * S);
		DrawCombatLabel(FString::Printf(TEXT("%.0f%%"), BossShareShown * 100.f), Feather(A), X + W - 8.f * S, 41.f * S, SideW, 17.f * S, EDuckTextAlign::Right, EDuckTextStyle::SectionHeader);

		const float Fill = bBossSeen ? FMath::Min(BossShareShown, EaseOutCubic(float(Now - BossSince - .15) / .9f)) : BossShareShown;
		DrawBattleBar(FCrc::StrCrc32(TEXT("BossHealth")), X, BarY, W, BarH, Fill, Crimson(), A);
		for (const float Mark : BossMarks)
		{
			// A bright gem is a phase still to come.
			DrawGem(X + W * Mark, BarY + BarH * .5f, 7.5f * S, BossShareShown > Mark + .001f ? BillLit(A) : Seam(A));
		}
		for (const float End : {X, X + W}) DrawGem(End, BarY + BarH * .5f, 10.f * S, BrassRule(A));
		Claim(0.f, 82.f * S, W);

		if (!Advice.IsEmpty() || !Move.IsEmpty())
		{
			// The advice always sits in the same place, large. Green means: now it is your turn.
			const bool bOpening = Advice.StartsWith(TEXT("Strike"));
			const float In = Arrive(HashCombineFast(GetTypeHash(Advice), GetTypeHash(Move)), .16f);
			const float Pt = 29.f * S;
			const float MaxW = AvailableW - 30.f * S;
			const float AdviceW = FMath::Min(MaxW, float(MeasureStyledText(Advice, EDuckTextStyle::HudNumeric, Pt / CachedUiScale).X));
			const float Drop = -8.f * S * (1.f - In);
			DrawSoftBand(CenterX, 70.f * S, AdviceW * 1.35f + 180.f * S, 92.f * S, .74f * A * In);
			DrawCombatLabel(Move, BillLit(A * In), CenterX, 92.f * S + Drop, MaxW, 16.f * S, EDuckTextAlign::Center, EDuckTextStyle::BadgeCompact);
			DrawCombatLabel(Advice, bOpening ? FMath::Lerp(Leaf(A * In), Feather(A * In), .15f) : Feather(A * In), CenterX, (Move.IsEmpty() ? 106.f : 119.f) * S + Drop,
				MaxW, Pt, EDuckTextAlign::Center, EDuckTextStyle::HudNumeric);
		}
		if (bBossSeen) Claim(0.f, 142.f * S, W);
	}

	// Only the host can restart, so a fallen party's banner stays up and reads by role.
	const bool bPartyWipe = PartyView.bInParty && GS->StagePhase == EDuckStagePhase::TeamWipe;
	const FString Subtitle = bPartyWipe ? GetPartyWipePrompt() : GS->BannerSubtitle;
	const float Remaining = bPartyWipe ? 1.f : GS->BannerExpireServerTime - GS->GetServerWorldTimeSeconds();
	// A beaten boss leaves before the next message comes.
	if (Remaining <= 0.f || GS->BannerTitle.IsEmpty() || (!bBossSeen && BossShow > .01f)) return;

	// Its name is on the bar already.
	const FString Title = bBossSeen && GS->BannerTitle == BossNameShown ? FString() : GS->BannerTitle;
	const float In = Arrive(GetTypeHash(GS->BannerTitle), .24f);
	const float Alpha = FMath::Clamp(Remaining / 0.65f, 0.f, 1.f) * In;
	const float TextW = FMath::Min(760.f * S, AvailableW - 20.f * S);
	const float CaptionPt = 18.f * S;
	const TArray<FString> Lines = WrapStyledText(Subtitle, TextW, EDuckTextStyle::MenuText, CaptionPt / CachedUiScale);
	const float Top = (bBossSeen ? 154.f : 16.f) * S;
	// Smaller than the advice while a boss is fighting
	const float Big = bBossSeen ? .68f : 1.f;
	const float TitleH = Title.IsEmpty() ? 0.f : 56.f * Big * S;
	const float H = TitleH + (Lines.Num() * 25.f + 8.f) * S;
	const float Y = Top - 14.f * S * (1.f - In);
	DrawSoftBand(CenterX, Y - 30.f * S, TextW * 1.3f, H + 62.f * S, .74f * Alpha);
	if (!Title.IsEmpty())
	{
		const float Pt = 38.f * Big * S;
		const float TitleW = FMath::Min(TextW, float(MeasureStyledText(Title, EDuckTextStyle::BannerDisplay, Pt / CachedUiScale).X));
		DrawCombatLabel(Title, Feather(Alpha), CenterX, Y + 23.f * Big * S, TextW, Pt, EDuckTextAlign::Center, EDuckTextStyle::BannerDisplay);
		const float RuleW = (TitleW + 40.f * S) * In;
		DrawNeckRing(CenterX - RuleW * .5f, Y + 49.f * Big * S, RuleW, 3.f * S, Alpha);
		DrawGem(CenterX, Y + 49.f * Big * S + 1.5f * S, 6.f * S, BillLit(Alpha));
	}
	for (int32 Row = 0; Row < Lines.Num(); ++Row)
	{
		DrawCombatLabel(Lines[Row], Feather(Alpha), CenterX, Y + TitleH + (16.f + Row * 25.f) * S, TextW, CaptionPt, EDuckTextAlign::Center);
	}
	Claim(Top, Top + H, TextW);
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
	const float S = GetCombatHudScale();
	const float MarginTop = (bInBossFight ? 166.f : 84.f) * S;
	const float MarginBot = 176.f * S;
	const bool bOnScreen = (ForwardDot > 0.05f && Proj.Z > 0.f &&
		Proj.X >= MarginX && Proj.X <= (Canvas->ClipX - MarginX) &&
		Proj.Y >= MarginTop && Proj.Y <= (Canvas->ClipY - MarginBot));

	const float Pt = FMath::Max(13.f, 16.f * S);
	const float PillW = float(MeasureStyledText(Label, EDuckTextStyle::BadgeCompact, Pt / CachedUiScale).X) + 26.f * S;
	const float PillH = Pt * 1.75f;

	if (bOnScreen)
	{
		if (DistUU > 600.f)
		{
			float TagY = Proj.Y - PillH - 12.f;
			TagY = PlaceMarker(Proj.X, TagY + PillH * 0.5f, PillW, PillH, Canvas->ClipY - MarginBot, true) - PillH * 0.5f;
			DrawPointer(FVector2D(Proj.X, Proj.Y), FVector2D(0.f, 1.f), 10.f * S, Accent);
			DrawMarkerPill(Label, Accent, Proj.X, TagY + PillH * 0.5f, PillW, PillH, Pt);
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

	DrawMarkerPill(Label, Accent, AnchorX, AnchorY, PillW, PillH, Pt);
	DrawPointer(FVector2D(AnchorX + Dir2D.X * (PillW * 0.5f + 12.f * S), AnchorY + Dir2D.Y * (PillH * 0.5f + 12.f * S)), Dir2D, 10.f * S, Accent);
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
		const float RowH = FMath::RoundToFloat(44.f * PillScale);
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
		const float KeyW = KeycapWidth(KeyLabel, KeyH / 23.f);

		const float TextPt = 18.f * PillScale;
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

		DrawBoard(PillX, PillY, PillW, PillH, Bottle(0.9f));

		// Dynamic rebound Interact keycap badge + prompt label
		const float KeyX = PillX + LeftPad;
		const float KeyY = PillY + (RowH - KeyH) * 0.5f;
		DrawKeycap(KeyLabel, KeyX + KeyW * 0.5f, KeyY + KeyH * 0.5f, KeyH / 23.f);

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
	LootCardRect = FBox2D(ForceInit);
	if (LootRevealQueue.Num() == 0)
	{
		return;
	}

	FDuckLootRevealBanner& Banner = LootRevealQueue[0];
	const float QueueAccel = (LootRevealQueue.Num() > 1) ? 1.45f : 1.0f;
	Banner.Elapsed += DeltaTime * QueueAccel;

	// Finished: make room for the next one
	if (Banner.Elapsed >= Banner.Duration)
	{
		LootRevealQueue.RemoveAt(0);
		return;
	}

	const float T = Banner.Elapsed;
	const float In = FMath::Clamp(T / .3f, 0.f, 1.f);
	const float Out = FMath::Clamp((T - 2.6f) / FMath::Max(.1f, Banner.Duration - 2.6f), 0.f, 1.f);
	const float Alpha = FMath::Clamp(In / .55f, 0.f, 1.f) * (1.f - Out * Out * Out);

	// A place of its own over the health bar, so it never covers the boss, a message or the way ahead.
	const float S = GetCombatHudScale();
	constexpr float W = 430.f;
	constexpr float TextX = 98.f;
	const float TextW = (W - TextX - 16.f) * S;
	const float BodyPt = FMath::Max(13.f, 15.f * S);
	const auto Summary = WrapStyledText(Banner.SummaryLine, TextW, EDuckTextStyle::BodyReadable, BodyPt / CachedUiScale);
	const float LineH = BodyPt * 1.36f;
	const float H = FMath::Max(96.f * S, 68.f * S + LineH * Summary.Num() + 12.f * S);
	float X = 18.f * S, Y = Canvas->ClipY - 152.f * S - H;
	if (const auto* PC = Cast<ADuckPlayerController>(GetOwningPlayerController()); PC && PC->HavenPanel.IsSet())
	{
		// Under the altar's tiles
		X = (Canvas->ClipX - W * S) * .5f;
		Y = Canvas->ClipY * .715f;
	}
	LootCardRect = FBox2D(FVector2D(X, Y), FVector2D(X + W * S, Y + H));
	X -= 22.f * S * (1.f - EaseOutCubic(In) + Out * Out);

	const FLinearColor Tint = WithAlpha(Banner.RarityColor, Alpha);
	const float C = DuckHudGeom::ComputeChamfer(Canvas, W * S, H, .16f, 10.f);
	DuckHudGeom::DrawChamferedBoard(Canvas, X, Y, W * S, H, Bottle(.93f * Alpha), 0.f, C, C, true, true, WithAlpha(Tint, .55f * Alpha), false, 1.5f * S);
	const float Icon = 70.f * S * FMath::Lerp(.35f, 1.f, EaseOutBack(In));
	DrawSlot(X + 50.f * S - Icon * .5f, Y + H * .5f - Icon * .5f, Icon, Banner.RarityColor, true, Banner.IconTex.Get(), Banner.FallbackGlyph, Alpha);

	const float TX = X + TextX * S;
	DrawCombatLabel(Banner.CategoryLabel, Tint, TX, Y + 17.f * S, TextW, 15.f * S, EDuckTextAlign::Left, EDuckTextStyle::BadgeCompact);
	DrawCombatLabel(Banner.DisplayName, Feather(Alpha), TX, Y + 42.f * S, TextW, 25.f * S, EDuckTextAlign::Left, EDuckTextStyle::HeroTitle);
	for (int32 Line = 0; Line < Summary.Num(); ++Line)
	{
		DrawCombatLabel(Summary[Line], Feather(.9f * Alpha), TX, Y + 64.f * S + LineH * (Line + .5f), TextW + 4.f, BodyPt, EDuckTextAlign::Left, EDuckTextStyle::BodyReadable);
	}
	if (LootRevealQueue.Num() > 1)
	{
		DrawCombatLabel(FString::Printf(TEXT("%d more"), LootRevealQueue.Num() - 1), Reed(Alpha), X + (W - 14.f) * S, Y + 17.f * S, 90.f * S, 14.f * S, EDuckTextAlign::Right);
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

	// A ping carries the name of what it marks.
	TArray<const AActor*, TInlineAllocator<4>> Pinged;
	if (const auto* Run = GetWorld()->GetGameState<ADuckGameState>())
	{
		for (const APlayerState* Player : Run->PlayerArray)
		{
			const auto* Sender = Cast<ADuckPlayerState>(Player);
			const auto* Comms = Sender ? Sender->GetComms() : nullptr;
			const FDuckPing* Ping = Comms && Comms->GetPingAge() < UDuckCommsComponent::PingSeconds ? Comms->GetPing() : nullptr;
			if (Ping && Ping->Target) Pinged.Add(Ping->Target);
		}
	}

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
			DrawBattleBar(GetTypeHash(Enemy), Left, Proj.Y, Wide, High, Enemy->GetHealthPercent(), Tint);
			DrawStyledText(Enemy->DisplayTitle, bElite ? Tint : Feather(), Proj.X, Proj.Y - MeasureStyledText(Enemy->DisplayTitle, EDuckTextStyle::SectionHeader, 18.f).Y - 2.f, EDuckTextStyle::SectionHeader, EDuckTextAlign::Center, 18.f);
			continue;
		}
		const float K = FMath::Max(1.f, Canvas->ClipY / 900.f);
		const float W = (bElite ? 112.f : 74.f) * K;
		const float X = Proj.X - W * 0.5f;
		const float Y = Proj.Y;
		const FLinearColor BarCol = bRival ? SRGB(255, 142, 74) : bElite
			? DuckColors::GetEliteColor(Enemy->EliteAffix)
			: Danger(1.f);

		DrawBattleBar(GetTypeHash(Enemy), X, Y, W, (bElite ? 10.f : 8.f) * K, Enemy->GetHealthPercent(), BarCol);
		// The rival's name is on its event marker.
		if (bElite && !bRival && !Pinged.Contains(Enemy))
		{
			DrawStyledText(Enemy->DisplayTitle, BarCol, Proj.X, Y - MeasureStyledText(Enemy->DisplayTitle, EDuckTextStyle::BadgeCompact, 16.f).Y - 1.f, EDuckTextStyle::BadgeCompact, EDuckTextAlign::Center, 16.f);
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

		FVector Proj = Project(Num.Data.WorldLocation);
		Proj.X += Num.Shift * 44.f * FMath::Max(1.f, Canvas->ClipY / 900.f);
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
				FMath::Lerp(1.22f, 1.f, EaseOutCubic(Elapsed / 0.12f)));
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
