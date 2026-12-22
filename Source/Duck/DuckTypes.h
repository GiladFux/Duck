#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.generated.h"

UENUM(BlueprintType)
enum class EDuckRarity : uint8
{
	Common		UMETA(DisplayName = "Common"),
	Uncommon	UMETA(DisplayName = "Uncommon"),
	Rare		UMETA(DisplayName = "Rare"),
	Epic		UMETA(DisplayName = "Epic"),
	Legendary	UMETA(DisplayName = "Legendary")
};

UENUM(BlueprintType)
enum class EDuckProjectileStyle : uint8
{
	Bolt			UMETA(DisplayName = "Bolt"),
	CrescentWave	UMETA(DisplayName = "Crescent Wave"),
	PrismOrb		UMETA(DisplayName = "Prism Orb"),
	CrystalShard	UMETA(DisplayName = "Crystal Shard"),
	FallingStar		UMETA(DisplayName = "Falling Star"),
	VoidOrb			UMETA(DisplayName = "Void Orb"),
	ThornSpike		UMETA(DisplayName = "Thorn Spike")
};

enum class EDuckAttackOrigin : uint8
{
	Melee,
	Ranged,
	Dash,
	Aerial,
	Barrier,
	Kill,
	Orbital,
	Proc,
	Weapon
};

/** Weapon families that change what Echoing Armory fires. */
enum class EDuckWeaponKind : uint8
{
	Greatsword,
	Carbine,
	Staff,
	Scythe,
	Halberd
};

UENUM(BlueprintType)
enum class EDuckItemCategory : uint8
{
	Weapon		UMETA(DisplayName = "Weapon"),
	Defense		UMETA(DisplayName = "Defense"),
	Consumable	UMETA(DisplayName = "Consumable"),
	Material	UMETA(DisplayName = "Material")
};

UENUM(BlueprintType)
enum class EDuckRelicStackingMode : uint8
{
	Linear		UMETA(DisplayName = "Linear (Base + PerStack * (N-1))"),
	Hyperbolic	UMETA(DisplayName = "Hyperbolic (Diminishing Returns)"),
	Logarithmic	UMETA(DisplayName = "Logarithmic")
};

UENUM(BlueprintType)
enum class EDuckRelicProcType : uint8
{
	None				UMETA(DisplayName = "None (Passive Only)"),
	ChainLightning		UMETA(DisplayName = "Chain Lightning"),
	ExplosiveNova		UMETA(DisplayName = "Explosive Nova"),
	VampiricHeal		UMETA(DisplayName = "Vampiric Heal"),
	TempFrenzyBuff		UMETA(DisplayName = "Temporary Frenzy Buff"),
	HomingMissiles		UMETA(DisplayName = "Homing Arcane Shards"),
	FrostZone			UMETA(DisplayName = "Chilling Frost Zone"),
	GrantBarrier		UMETA(DisplayName = "Grant Barrier"),
	CustomAbility		UMETA(DisplayName = "Custom Gameplay Ability"),
	Undertow,
	DistantBounty,
	BorrowedTime,
	AirRebound,
	WindSweep,
	LastGleam,
	QuickStep,
	ReelIn,
	ThornReturn,
	ImpactLaunch,
	HoneyHeal,
	RearStrike,
	ShardBurst,
	CleanStreak
};

UENUM(BlueprintType)
enum class EDuckActiveItemEffect : uint8
{
	StandardBuff		UMETA(DisplayName = "Standard Heal / Barrier / Stat Buff"),
	StormcallerBolts	UMETA(DisplayName = "Stormcaller Bell (Sky Lightning Bolts)"),
	JadeAegisMirror		UMETA(DisplayName = "Jade Aegis Mirror (Invulnerability + Shockwave)"),
	GalewingSurge		UMETA(DisplayName = "Galewing Talisman (Dash Reset + Wind Leap)"),
	CinderFirestorm		UMETA(DisplayName = "Cinder Censer (Pulsing Solar Firestorm)")
};

UENUM(BlueprintType)
enum class EDuckEnemyBehavior : uint8
{
	Swarmer				UMETA(DisplayName = "Swarmer (Fast Melee / Leap)"),
	Spitter				UMETA(DisplayName = "Spitter (Ranged Kiter)"),
	Charger				UMETA(DisplayName = "Charger (Telegraphed Bull Rush)"),
	Weaver				UMETA(DisplayName = "Weaver (Support / Ground Eruption)"),
	LanternWraith		UMETA(DisplayName = "Lantern Wraith (3-Bolt Spread + Misty Blink)"),
	TerracottaSentinel	UMETA(DisplayName = "Terracotta Sentinel (Jade Earth-Slam + Ally Barrier)"),
	StormTengu			UMETA(DisplayName = "Storm Tengu (Flanking Predator + Lightning Dive)"),
	EmberJackal			UMETA(DisplayName = "Ember Jackal (Leaping Pursuer)"),
	MoonMoth			UMETA(DisplayName = "Moonsilk Moth (Crescent Bloom)"),
	RiftBorer			UMETA(DisplayName = "Rift Borer (Burrowing Ambusher)")
};

UENUM(BlueprintType)
enum class EDuckEliteAffix : uint8
{
	None		UMETA(DisplayName = "None"),
	Blazing		UMETA(DisplayName = "Blazing (Fire Trails & Burn)"),
	Voltaic		UMETA(DisplayName = "Voltaic (Shock Rings & Arcs)"),
	Glacial		UMETA(DisplayName = "Glacial (Chill & Frost Nova on Death)"),
	Vampiric	UMETA(DisplayName = "Vampiric (Life Drain & Ally Empower)")
};

UENUM(BlueprintType)
enum class EDuckStageThemeMechanic : uint8
{
	MeteorStorm		UMETA(DisplayName = "Meteor Storm"),
	BloodMoon		UMETA(DisplayName = "Blood Moon"),
	ArcaneTempest	UMETA(DisplayName = "Arcane Tempest"),
	FrostStorm      UMETA(DisplayName = "Frost Storm")
};

UENUM(BlueprintType)
enum class EDuckStagePhase : uint8
{
	MainMenu		UMETA(DisplayName = "Main Menu"),
	Exploring		UMETA(DisplayName = "Stage Exploration"),
	PortalCountdown	UMETA(DisplayName = "Boss Portal Countdown"),
	BossFight		UMETA(DisplayName = "Boss Arena"),
	StageCleared	UMETA(DisplayName = "Stage Cleared"),
	TeamWipe		UMETA(DisplayName = "Run Ended (Team Wipe)"),
	GameOver		UMETA(DisplayName = "Game Over")
};

UENUM(BlueprintType)
enum class EDuckMenuScreen : uint8
{
	None			UMETA(DisplayName = "In Gameplay"),
	MainMenu		UMETA(DisplayName = "Main Menu"),
	CharacterSelect	UMETA(DisplayName = "Character Selection"),
	Options			UMETA(DisplayName = "Options")
};

USTRUCT(BlueprintType)
struct FDuckStatBonus
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float MaxHealth = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats", meta = (DisplayName = "Max Barrier"))
	float MaxShield = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float AttackPower = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float AttackSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float CritChance = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float CritMultiplier = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float MoveSpeed = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float CooldownReduction = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float LifeSteal = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float GoldMultiplier = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float BonusJumps = 0.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float DamageBonus = 0.f;
};

USTRUCT(BlueprintType)
struct FDuckDamageFeedback
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly)
	FVector WorldLocation = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly)
	float Amount = 0.f;

	UPROPERTY(BlueprintReadOnly)
	bool bIsCritical = false;

	UPROPERTY(BlueprintReadOnly)
	bool bIsHeal = false;

	UPROPERTY(BlueprintReadOnly)
	bool bIsInvulnerable = false;

	UPROPERTY(BlueprintReadOnly)
	FLinearColor Color = FLinearColor::White;
};

namespace DuckColors
{
	inline FLinearColor GetRarityColor(EDuckRarity Rarity)
	{
		switch (Rarity)
		{
		case EDuckRarity::Common:    return FLinearColor(0.78f, 0.84f, 0.90f, 1.f);
		case EDuckRarity::Uncommon:  return FLinearColor(0.22f, 0.88f, 0.45f, 1.f);
		case EDuckRarity::Rare:      return FLinearColor(0.20f, 0.62f, 1.00f, 1.f);
		case EDuckRarity::Epic:      return FLinearColor(0.78f, 0.28f, 1.00f, 1.f);
		case EDuckRarity::Legendary: return FLinearColor(1.00f, 0.68f, 0.12f, 1.f);
		default:                     return FLinearColor::White;
		}
	}

	inline FString GetRarityName(EDuckRarity Rarity)
	{
		switch (Rarity)
		{
		case EDuckRarity::Common:    return TEXT("Common");
		case EDuckRarity::Uncommon:  return TEXT("Uncommon");
		case EDuckRarity::Rare:      return TEXT("Rare");
		case EDuckRarity::Epic:      return TEXT("Epic");
		case EDuckRarity::Legendary: return TEXT("Legendary");
		default:                     return TEXT("Unknown");
		}
	}

	inline FLinearColor GetEliteColor(EDuckEliteAffix Affix)
	{
		switch (Affix)
		{
		case EDuckEliteAffix::Blazing:  return FLinearColor(1.00f, 0.32f, 0.08f, 1.f);
		case EDuckEliteAffix::Voltaic:  return FLinearColor(0.20f, 0.82f, 1.00f, 1.f);
		case EDuckEliteAffix::Glacial:  return FLinearColor(0.55f, 0.92f, 1.00f, 1.f);
		case EDuckEliteAffix::Vampiric: return FLinearColor(0.92f, 0.12f, 0.35f, 1.f);
		default:                        return FLinearColor::White;
		}
	}
}
