#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "DuckTypes.generated.h"

UENUM(BlueprintType)
enum class EDuckRarity : uint8
{
	Common		UMETA(DisplayName = "Common"),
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
	ThornSpike		UMETA(DisplayName = "Thorn Spike"),
	Mothling		UMETA(DisplayName = "Mothling"),
	Scythe			UMETA(DisplayName = "Scythe"),
	Flask			UMETA(DisplayName = "Flask"),
	Obsidian		UMETA(DisplayName = "Obsidian Shard"),
	Rubble			UMETA(DisplayName = "Rubble"),
	Magma			UMETA(DisplayName = "Magma Glob"),
	PrismDart		UMETA(DisplayName = "Prism Dart"),
	Wisp			UMETA(DisplayName = "Lantern Wisp"),
	Ember			UMETA(DisplayName = "Ember")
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
	VampiricHeal		UMETA(DisplayName = "Heal"),
	TempFrenzyBuff		UMETA(DisplayName = "Temporary Frenzy Buff"),
	HomingMissiles		UMETA(DisplayName = "Homing Arcane Shards"),
	FrostZone			UMETA(DisplayName = "Chilling Frost Zone"),
	GrantBarrier		UMETA(DisplayName = "Grant Barrier"),
	CustomAbility		UMETA(DisplayName = "Custom Gameplay Ability"),
	Undertow,
	AirRebound,
	WindSweep,
	LastGleam,
	ReelIn,
	ImpactLaunch,
	HoneyHeal,
	RearStrike,
	KillTally,
	OpeningStrike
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

/** Chosen before a run by the solo player or the host. Values are in [Difficulty.*] of Progression.ini. */
UENUM(BlueprintType)
enum class EDuckDifficulty : uint8
{
	Easy,
	Normal,
	Hard
};

UENUM(BlueprintType)
enum class EDuckEnemyBehavior : uint8
{
	Swarmer				UMETA(DisplayName = "Swarmer (Fast Melee / Leap)"),
	Spitter				UMETA(DisplayName = "Spitter (Ranged Kiter)"),
	Charger				UMETA(DisplayName = "Charger (Bull Rush + Long Boulder Throw)"),
	Weaver				UMETA(DisplayName = "Weaver (Three Ground Eruptions)"),
	LanternWraith		UMETA(DisplayName = "Lantern Wraith (3-Bolt Spread + Misty Blink)"),
	TerracottaSentinel	UMETA(DisplayName = "Terracotta Sentinel (Leaping Slam + Ally Barrier)"),
	StormTengu			UMETA(DisplayName = "Storm Tengu (Lightning Dive + Second Dash)"),
	EmberJackal			UMETA(DisplayName = "Ember Jackal (Pounce + Ember Breath)"),
	MoonMoth			UMETA(DisplayName = "Moonsilk Moth (Homing Mothlings)"),
	RiftBorer			UMETA(DisplayName = "Rift Borer (Burrow + Stone Ring + Magma)"),
	MirrorBeetle		UMETA(DisplayName = "Mirrorback Beetle (Reflecting Shield + Shard Fan)"),
	BellKeeper			UMETA(DisplayName = "Bell Keeper (Protects Allies + Toll)"),
	CinderPuffer		UMETA(DisplayName = "Cinder Puffer (Rolling Bomb)"),
	// Minibosses. ADuckMiniboss::IsKind counts on them being together and last.
	EmberscaleElder		UMETA(DisplayName = "Emberscale Elder (Fire Breath + Tail + Shed Skin)"),
	GlacierTortoise		UMETA(DisplayName = "Glacier Tortoise (Ice Spikes + Shell Spin)"),
	MoonbladeMantis		UMETA(DisplayName = "Moonblade Mantis (Returning Blades + Dash + Parry)"),
	ThunderToad			UMETA(DisplayName = "Thunder Toad (Tongue + Belly Leap + Storm)")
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
	GameOver		UMETA(DisplayName = "Game Over"),
	Haven			UMETA(DisplayName = "Duck Haven")
};

UENUM(BlueprintType)
enum class EDuckMenuScreen : uint8
{
	None			UMETA(DisplayName = "In Gameplay"),
	MainMenu		UMETA(DisplayName = "Main Menu"),
	CharacterSelect	UMETA(DisplayName = "Character Selection"),
	Options			UMETA(DisplayName = "Options"),
	Multiplayer		UMETA(DisplayName = "Host or Join"),
	Collection		UMETA(DisplayName = "Collection"),
	RunSummary		UMETA(DisplayName = "Run Summary")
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

	/** Wider blasts of the main attack, as a share. Only counts on a weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float PrimaryBlast = 0.f;

	/** Stronger healing received and given, as a share. Only counts on a weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Stats")
	float HealingBonus = 0.f;

	void Add(const FDuckStatBonus& Other, float Scale = 1.f)
	{
		for (float FDuckStatBonus::* Stat : {&FDuckStatBonus::MaxHealth, &FDuckStatBonus::MaxShield, &FDuckStatBonus::AttackPower,
			&FDuckStatBonus::AttackSpeed, &FDuckStatBonus::CritChance, &FDuckStatBonus::CritMultiplier, &FDuckStatBonus::MoveSpeed,
			&FDuckStatBonus::CooldownReduction, &FDuckStatBonus::LifeSteal, &FDuckStatBonus::GoldMultiplier, &FDuckStatBonus::BonusJumps,
			&FDuckStatBonus::DamageBonus, &FDuckStatBonus::PrimaryBlast, &FDuckStatBonus::HealingBonus})
		{
			this->*Stat += Other.*Stat * Scale;
		}
	}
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
