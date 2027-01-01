#include "GAS/DuckDamageDetails.h"
#include "Character/DuckCharacterClassData.h"
#include "Combat/DuckHazardZone.h"
#include "Core/DuckBalance.h"
#include "Core/DuckPlayerState.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "GAS/DuckProc.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"

namespace
{
	struct FView
	{
		const ADuckPlayerState* PS = nullptr;
		const UDuckAttributeSet* Stats = nullptr;
		const UDuckRelicComponent* Relics = nullptr;
		FDuckSynergyProfile Profile;

		explicit FView(const ADuckPlayerState* InPS, const UDuckRelicData* Preview = nullptr)
			: PS(InPS)
			, Stats(InPS ? InPS->GetDuckAttributeSet() : nullptr)
			, Relics(InPS ? InPS->GetRelicComponent() : nullptr)
		{
			if (Relics) Profile = Relics->GetSynergyProfile(Preview);
		}

		bool IsValid() const { return Stats && Relics; }

		FString Hits(TConstArrayView<float> Scales, int32 Count = 1, bool bCrit = false, bool bFromRelic = false) const
		{
			TArray<FString> Numbers;
			for (const float Scale : Scales) Numbers.Add(FString::Printf(TEXT("%.0f"), DuckDetails::HitDamage(PS, Scale, 0.f, bCrit, bFromRelic)));
			const FString Text = FString::Join(Numbers, TEXT(", "));
			return Count > 1 ? FString::Printf(TEXT("%d × %s"), Count, *Text) : Text;
		}

		FString RelicHits(TConstArrayView<float> Scales, int32 Count = 1) const { return Hits(Scales, Count, false, true); }

		/** A relic volley of Count shots. */
		FString Volley(float Damage, int32 Count) const
		{
			return RelicHits({UDuckRelicComponent::GetVolleyShotDamage(Damage, Count, Profile.RelicDamageScale)}, Count);
		}
	};

	FString EveryNthClick(int32 N)
	{
		if (N <= 1) return TEXT("Every left click");
		return FString::Printf(TEXT("Every %d%s left click"), N, N == 2 ? TEXT("nd") : N == 3 ? TEXT("rd") : TEXT("th"));
	}

	void AddCritLine(const FView& View, TArray<FString>& Out, float ProcCoefficient = 1.f)
	{
		// Same rule as UDuckAbilitySystemComponent::ApplyDamageToTarget.
		if (ProcCoefficient == 0.f)
		{
			Out.Add(TEXT("Cannot crit"));
			return;
		}
		const float Chance = FMath::Clamp(View.Stats->GetCritChance(), 0.f, 1.f);
		if (Chance > 0.f)
		{
			Out.Add(FString::Printf(TEXT("Crits: %.0f%% chance, ×%s damage"), Chance * 100.f,
				*FString::SanitizeFloat(FMath::RoundToFloat(FMath::Max(1.2f, View.Stats->GetCritMultiplier()) * 100.f) / 100.f, 0)));
		}
	}

	void AddSealLine(int32 Stacks, TArray<FString>& Out)
	{
		if (Stacks <= 0) return;
		const auto& Rules = DuckBalance::RelicRules();
		Out.Add(FString::Printf(TEXT("Hurt foes take up to %.0f%% more, all of it at %.0f%% HP"),
			Rules.SealMaxBonus(Stacks) * 100.f, Rules.SealThreshold(Stacks) * 100.f));
	}

	void AddWaveLine(const FView& View, TArray<FString>& Out)
	{
		const auto& P = View.Profile;
		if (P.bHasWaveTrigger) Out.Add(EveryNthClick(P.WaveHitsRequired) + TEXT(" also fires: ") + View.Volley(P.WaveDamageScale, P.WaveCount));
	}

	/** Attack Power share of each left click in the combo, counting all shots of one click. */
	TArray<float> ClickScales(const UDuckGameplayAbility* Primary)
	{
		const TArray<FDuckDamagePart> Parts = Primary ? Primary->GetDamageParts(1.f) : TArray<FDuckDamagePart>();
		if (Parts.IsEmpty()) return {};
		TArray<float> Result = Parts[0].Scales;
		for (float& Scale : Result) Scale *= Parts[0].Count;
		return Result;
	}

	float ArmoryProc(EDuckWeaponKind Kind)
	{
		const auto& A = DuckBalance::RelicRules().Armory;
		switch (Kind)
		{
		case EDuckWeaponKind::Carbine: return A.CarbineProc;
		case EDuckWeaponKind::Staff: return A.StaffProc;
		case EDuckWeaponKind::Scythe: return A.ScytheProc;
		case EDuckWeaponKind::Halberd: return A.HalberdProc;
		default: return A.SwordProc;
		}
	}

	void AddArmoryLine(const FView& View, const UDuckGameplayAbility* Primary, bool bNameRelic, TArray<FString>& Out)
	{
		const float Power = View.Profile.WeaponShotScale;
		if (Power <= 0.f) return;
		const auto& A = DuckBalance::RelicRules().Armory;
		const EDuckWeaponKind Kind = View.Relics->GetWeaponKind();
		const TCHAR* Verb = bNameRelic ? TEXT(" + Echoing Armory: ") : TEXT(" also fires: ");
		if (Kind == EDuckWeaponKind::Greatsword)
		{
			TArray<float> Scales = ClickScales(Primary);
			if (Scales.IsEmpty()) return;
			for (float& Scale : Scales) Scale *= A.SwordDamagePercent * 0.01f * Power * View.Profile.RelicDamageScale;
			Out.Add(EveryNthClick(1) + Verb + View.RelicHits(Scales));
			return;
		}
		const float Percent = Kind == EDuckWeaponKind::Carbine ? A.CarbineDamagePercent : Kind == EDuckWeaponKind::Staff ? A.StaffDamagePercent
			: Kind == EDuckWeaponKind::Scythe ? A.ScytheDamagePercent : A.HalberdDamagePercent;
		Out.Add(EveryNthClick(A.AttacksRequired) + Verb
			+ View.Volley(Percent * 0.01f * Power, Kind == EDuckWeaponKind::Halberd ? A.HalberdThorns : 1));
	}
}

float DuckDetails::HitDamage(const ADuckPlayerState* PS, float Scale, float FlatDamage, bool bCrit, bool bFromRelic)
{
	const UDuckAttributeSet* Stats = PS ? PS->GetDuckAttributeSet() : nullptr;
	if (!Stats) return 0.f;
	// Mirrors UDuckDamageExecCalculation. The Highlands test compares both.
	const float Damage = (FlatDamage + Stats->GetAttackPower() * Scale) * (bFromRelic ? 1.f : 1.f + Stats->GetDamageBonus())
		* (bCrit ? FMath::Max(1.2f, Stats->GetCritMultiplier()) : 1.f);
	return FMath::Max(1.f, FMath::RoundToFloat(Damage));
}

TArray<FString> DuckDetails::ForAbility(const UDuckGameplayAbility* Ability, const ADuckPlayerState* PS)
{
	TArray<FString> Out;
	const FView View(PS);
	if (!Ability || !View.IsValid()) return Out;

	const auto& P = View.Profile;
	const TArray<FDuckDamagePart> Parts = Ability->GetDamageParts(P.DurationScale);
	bool bCanCrit = false;
	for (const FDuckDamagePart& Part : Parts)
	{
		const bool bAlwaysCrit = Part.BonusCrit >= 1.f;
		bCanCrit |= !bAlwaysCrit && Part.BonusCrit >= 0.f;
		FString Line = Part.Label + TEXT(": ") + View.Hits(Part.Scales, Part.Count, bAlwaysCrit) + Part.Suffix;
		if (bAlwaysCrit) Line += TEXT(" (always crits)");
		else if (Part.BonusCrit < 0.f) Line += TEXT(" (cannot crit)");
		else if (Part.BonusCrit > 0.f) Line += FString::Printf(TEXT(" (+%.0f%% crit chance)"), Part.BonusCrit * 100.f);
		Out.Add(MoveTemp(Line));
	}
	for (const FDuckDamagePart& Part : Parts)
	{
		if (!Part.SplitVolley || P.SplitCount <= 0 || P.SplitDamage <= 0.f) continue;
		TArray<float> Echo = Part.Scales;
		for (float& Scale : Echo) Scale *= P.SplitDamage * P.RelicDamageScale;
		const int32 Count = Part.SplitVolley == FDuckDamagePart::MeleeHit ? 1 : UDuckRelicComponent::GetSplitsPerShot(P.SplitCount, Part.SplitVolley);
		Out.Add(FString::Printf(TEXT("%s + Briar Mirror: %s%s"), *Part.Label, *View.RelicHits(Echo, Count), Part.Count > 1 ? TEXT(" each") : TEXT("")));
	}
	if (Ability->AbilityInputTag == DuckTags::Ability_Primary)
	{
		const float Interval = Ability->GetEffectiveCooldown(PS->GetDuckASC());
		Out.Add(FString::Printf(TEXT("Attack speed: %.1f per second, one every %.2fs"), 1.f / Interval, Interval));
		AddWaveLine(View, Out);
		AddArmoryLine(View, Ability, true, Out);
	}
	if (!Parts.IsEmpty())
	{
		AddSealLine(View.Relics->GetRelicStacksById(TEXT("ExecutionerSeal")), Out);
		if (bCanCrit) AddCritLine(View, Out, FMath::Max(Ability->ProcCoefficient, Ability->SecondaryProcCoefficient));
	}
	const FString Proc = Ability->GetProcText();
	if (!Proc.IsEmpty()) Out.Add(DuckProcLine(Proc));
	return Out;
}

TArray<FString> DuckDetails::ForRelic(const UDuckRelicData* Relic, const ADuckPlayerState* PS)
{
	TArray<FString> Out;
	const FView View(PS, Relic);
	if (!Relic || !View.IsValid()) return Out;

	const int32 Held = View.Relics->GetRelicStacks(Relic);
	const int32 Stacks = FMath::Max(1, Held);
	const auto& P = View.Profile;
	const auto& Syn = Relic->Synergy;
	const auto& Rules = DuckBalance::RelicRules();
	const UDuckCharacterClassData* Class = PS->GetSelectedClass();
	const UDuckGameplayAbility* Primary = Class && Class->PrimaryAbility ? Class->PrimaryAbility->GetDefaultObject<UDuckGameplayAbility>() : nullptr;

	if (Syn.WaveCount > 0) AddWaveLine(View, Out);
	if (Relic->RelicId == TEXT("ExecutionerSeal")) AddSealLine(Stacks, Out);
	if (Syn.DashCount > 0 && P.bHasDashTrigger) Out.Add(TEXT("Each dash: ") + View.Volley(P.DashDamageScale, P.DashCount));
	if (Syn.OrbitalCount > 0 && P.bHasOrbitalTrigger)
	{
		Out.Add(TEXT("Prisms: ") + View.Volley(P.OrbitalDamageScale, P.OrbitalCount));
		if (Syn.OrbitalLaunchOnCrit > 0 && P.CritOrbitalCount < P.OrbitalCount)
		{
			Out.Add(TEXT("Prisms on a crit: ") + View.Volley(P.CritOrbitalDamageScale, P.CritOrbitalCount));
		}
	}
	if (Syn.Splits > 0.f)
	{
		Out.Add(FString::Printf(TEXT("Each split deals %.0f%% of the hit"), P.SplitDamage * P.RelicDamageScale * 100.f));
	}
	if (Syn.WeaponShot > 0.f) AddArmoryLine(View, Primary, false, Out);

	for (const FDuckRelicProcDefinition& Proc : Relic->Procs)
	{
		const float Power = Proc.BaseMagnitude + Proc.MagnitudePerExtraStack * (Stacks - 1);
		const float Damage = Power * P.RelicDamageScale;
		switch (Proc.ProcType)
		{
		case EDuckRelicProcType::RearStrike:
		case EDuckRelicProcType::AirRebound:
			Out.Add(TEXT("Crescents: ") + View.Volley(Power, UDuckRelicComponent::GetTriggerVolleyCount(Syn, Proc.ProcType, Stacks)));
			break;
		case EDuckRelicProcType::HomingMissiles:
			Out.Add(TEXT("Bolts: ") + View.Volley(Power, UDuckRelicComponent::GetTriggerVolleyCount(Syn, Proc.ProcType, Stacks)));
			break;
		case EDuckRelicProcType::ChainLightning:
			Out.Add(TEXT("Shock: ") + View.RelicHits({Damage}));
			break;
		case EDuckRelicProcType::ImpactLaunch:
			Out.Add(FString::Printf(TEXT("Landing: %s to %s"), *View.RelicHits({Damage}), *View.RelicHits({Damage * Rules.BootMaxMomentum})));
			break;
		case EDuckRelicProcType::ExplosiveNova:
			if (Relic->RelicId == TEXT("SunfireLantern")) break;
			Out.Add(TEXT("Implosion: ") + View.RelicHits({Damage}));
			Out.Add(FString::Printf(TEXT("Burn: about %s per second"),
				*View.RelicHits({(Rules.EmberBurnPercent + Rules.EmberBurnPerExtraStack * (Stacks - 1)) * 0.01f * P.RelicDamageScale})));
			break;
		case EDuckRelicProcType::FrostZone:
		{
			const float Interval = GetDefault<ADuckHazardZone>()->TickInterval;
			Out.Add(FString::Printf(TEXT("Frost field: %.0f per second"), HitDamage(PS, Damage * Interval, 0.f, false, true) / Interval));
			break;
		}
		case EDuckRelicProcType::OpeningStrike:
			Out.Add(TEXT("Extra attack: ") + View.RelicHits({Damage}));
			break;
		default:
			break;
		}
	}

	if (Out.IsEmpty()) return Out;
	const float Coefficient = Syn.WeaponShot > 0.f ? ArmoryProc(View.Relics->GetWeaponKind()) : Syn.ProcCoefficient;
	AddCritLine(View, Out, Coefficient);
	if (Coefficient >= 0.f) Out.Add(DuckProcLine(DuckProcNumber(Coefficient)));
	if (Held <= 0) Out.Insert(TEXT("With 1 copy:"), 0);
	return Out;
}

TArray<FString> DuckDetails::ForItem(const UDuckItemData* Item, const ADuckPlayerState* PS)
{
	TArray<FString> Out;
	const FView View(PS);
	if (!Item || !View.IsValid()) return Out;

	const float Power = Item->ActiveEffectMagnitude;
	switch (Item->ActiveEffect)
	{
	case EDuckActiveItemEffect::StormcallerBolts:
		Out.Add(TEXT("One target: ") + View.Hits({Power}));
		Out.Add(TEXT("Five targets: ") + View.Hits({Power / 5.f}) + TEXT(" each"));
		break;
	case EDuckActiveItemEffect::JadeAegisMirror:
		Out.Add(FString::Printf(TEXT("Shockwave: %s to %s"), *View.Hits({Power}), *View.Hits({Power + 5.f})));
		break;
	case EDuckActiveItemEffect::GalewingSurge:
		Out.Add(TEXT("Damage: ") + View.Hits({Power}));
		break;
	case EDuckActiveItemEffect::CinderFirestorm:
		Out.Add(TEXT("Pulses: ") + View.Hits({Power}, 5) + TEXT(", then ") + View.Hits({Power * 3.f}));
		break;
	default:
		return Out;
	}
	AddSealLine(View.Relics->GetRelicStacksById(TEXT("ExecutionerSeal")), Out);
	AddCritLine(View, Out, FMath::Max(0.f, Item->ActiveProcCoefficient));
	if (Item->ActiveProcCoefficient >= 0.f) Out.Add(DuckProcLine(DuckProcNumber(Item->ActiveProcCoefficient)));
	return Out;
}
