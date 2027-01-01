#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckRivalDuck.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckWorldBuilder.h"
#include "AbilitySystemGlobals.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "World/DuckLootPickup.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckProgression.h"
#include "Items/DuckRelicComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "NiagaraFunctionLibrary.h"
#include "Net/UnrealNetwork.h"
#include "Engine/OverlapResult.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"

namespace DuckEnemyPartMounts
{
	static const FVector SwarmerClawLOffset(34.f, -30.f, 102.9f);
	static const FVector SwarmerClawROffset(34.f, 30.f, 102.9f);
	static const FVector SpitterWingLOffset(-14.f, -16.f, 145.f);
	static const FVector SpitterWingROffset(-14.f, 16.f, 145.f);
	static const FVector ChargerHaloOffset(-58.f, 0.f, 188.f);
	static const FVector ChargerBoulderOffset(46.f, 0.f, 236.f);
	static const FVector WeaverRingOffset(-10.f, 0.f, 148.f);
	static const FVector WraithLanternLOffset(18.f, -52.f, 148.f);
	static const FVector WraithLanternROffset(18.f, 52.f, 148.f);
	static const FVector SentinelShieldLOffset(22.f, -72.f, 138.f);
	static const FVector SentinelShieldROffset(22.f, 72.f, 138.f);
	static const FVector TenguWingLOffset(-16.f, -26.f, 136.f);
	static const FVector TenguWingROffset(-16.f, 26.f, 136.f);
	static constexpr float EliteCrownBaseZ = 255.f;
}

namespace DuckEnemyTuning
{
	// Height of the feet above the ground. The duck is 142 tall and a standing melee swing reaches about 300.
	constexpr float SpitterSpeed = 4620.f;
	constexpr float SpitterVenomSpeed = 3920.f;
	constexpr float SpitterHover = 165.f;
	constexpr float TenguHover = 180.f;

	constexpr float BurrowDuration = 1.35f;
	constexpr float BurrowRadius = 255.f;
	// The ring that flies out as the borer surfaces. It stays low enough to jump over.
	constexpr int32 RubbleShots = 8;
	constexpr float RubbleSpeed = 1260.f;
	constexpr float RubbleReach = 1400.f;
	constexpr float AcidSpeed = 1610.f;
	constexpr float AcidRadius = 215.f;
	constexpr float AcidSeconds = 3.2f;
	constexpr float AcidWindup = .55f;	// SFX_AcidSpit bursts at this moment

	// Rolled up, it hops after the player. Every landing is marked as it takes off.
	constexpr int32 BallHops = 4;
	constexpr float BallWindup = .5f;
	constexpr float BallFlight = .62f;
	constexpr float BallArch = 210.f;
	constexpr float BallReach = 780.f;
	constexpr float BallRadius = 190.f;
	constexpr float BallRest = .13f;	// On the ground between two hops

	// The sentinel leaps at its target. The wave of its landing can be jumped over.
	constexpr float SentinelRadius = 640.f;
	constexpr float SentinelWindup = 0.55f;
	constexpr float SentinelFlight = 0.72f;		// The least. A long leap takes up to SentinelLongFlight.
	constexpr float SentinelLongFlight = 1.4f;
	constexpr float SentinelLeapSpeed = 2400.f;
	constexpr float SentinelReach = 4025.f;
	// Up close it claps its shields together instead.
	constexpr float ClapRange = 400.f;
	constexpr float ClapWindup = .5f;
	constexpr float ClapRadius = 235.f;
	constexpr float ClapAhead = 190.f;
	// Tried in this order: a low leap, then higher and higher over whatever is in the way.
	struct FArch { float Rise; float Flight; };
	constexpr FArch SentinelArches[] = {{0.f, SentinelFlight}, {450.f, 1.f}, {660.f, 1.1f}, {950.f, 1.24f}, {1400.f, 1.45f}};

	/** The fastest walk that aimed attacks look ahead for. */
	constexpr float MaxLeadSpeed = 750.f;

	constexpr float WeaverDelay = 0.97f;
	constexpr float WeaverStagger = 0.144f;
	constexpr float WeaverRadius = 276.f;
	constexpr int32 WeaverMarks = 4;	// The first is under the player
	constexpr float WeaverNear = 429.f, WeaverFar = 832.f;

	constexpr float JackalRadius = 195.f;
	constexpr float JackalWindup = 0.26f;
	constexpr float JackalFlight = 0.152f;
	constexpr float JackalArch = 42.f;
	constexpr int32 EmberShots = 7;
	constexpr float EmberArc = 34.f;	// Degrees to each side
	constexpr float EmberSpeed = 1250.f;
	constexpr float EmberReach = 760.f;

	constexpr int32 MothlingShots = 3;
	// One of each in every volley. A slow one lives longer, so all three reach equally far.
	constexpr float MothlingPace[MothlingShots] = {.6f, 1.f, 1.42f};
	constexpr float MothlingHoming = 2.6f;

	constexpr float ChargerSpeed = 2450.f;
	constexpr float ChargerRushTime = 0.48f;
	constexpr float BoulderWindup = 0.5f;
	constexpr float BoulderSpeed = 2300.f;	// Along the ground
	constexpr float BoulderArch = 130.f;	// Height of the arc above the straight line. A far throw goes higher.
	constexpr float BoulderReach = 3.f;		// Times the range of the bull rush
	constexpr float BoulderLongFlight = 1.3f;
	constexpr float BoulderRadius = 190.f;

	constexpr float TenguWindup = 0.46f;
	constexpr float TenguDiveSpeed = 1650.f;
	constexpr float TenguSlashWindup = 0.36f;
	constexpr float TenguSlashSpeed = 2050.f;
	constexpr float TenguContactRadius = 78.f;
	constexpr float ThunderWindup = .42f;
	constexpr int32 ThunderBolts = 7;
	constexpr float ThunderGap = 215.f;
	constexpr float ThunderRadius = 125.f;
	constexpr float ThunderDelay = .45f, ThunderStagger = .085f;
	constexpr float TenguSlashSpread = 28.f;	// The second dash misses its target by up to this many degrees

	constexpr float MirrorHalfAngle = 62.f;
	constexpr float MirrorLeak = .2f;			// Share of a hit that still gets through the mirror
	constexpr float OpenShellDamage = 1.3f;		// Taken while the shell is open
	constexpr float MirrorShotSpeed = 1900.f;
	constexpr float MirrorShotPower = .55f;
	constexpr float MirrorShotGap = .2f;		// Rapid fire does not come back shot for shot
	constexpr float ShardWindup = .8f;
	constexpr float ShardRecovery = 1.6f;
	constexpr int32 ShardCount = 5;
	constexpr float ShardSpread = 13.f;			// Degrees between two shards
	constexpr float ShardSpeed = 1650.f;
	constexpr float RayWindup = .8f;
	constexpr float RayReach = 1900.f;
	constexpr float RayWidth = 40.f;
	constexpr float RayRecovery = 1.2f;

	constexpr int32 MaxWards = 3;
	constexpr float WardRange = 900.f;
	constexpr float WardLeash = 1200.f;
	constexpr float WardedDamage = .4f;
	constexpr float WardStun = 1.6f;	// For its allies when the bell breaks
	constexpr float TollWindup = 1.15f;
	constexpr float TollRadius = 1040.f;

	constexpr float PufferFuse = .85f;
	constexpr float PufferRadius = 330.f;
	constexpr float PufferFuseSpeed = .6f;	// Share of its speed while the fuse burns. A player who runs at once gets away.

	/** Attacks each kind can choose from. */
	int32 AttackCount(EDuckEnemyBehavior Kind)
	{
		switch (Kind)
		{
		case EDuckEnemyBehavior::RiftBorer: return 3;
		case EDuckEnemyBehavior::EmberJackal:
		case EDuckEnemyBehavior::Charger:
		case EDuckEnemyBehavior::MirrorBeetle:
		case EDuckEnemyBehavior::TerracottaSentinel:
		case EDuckEnemyBehavior::StormTengu: return 2;
		default: return 1;
		}
	}

	int32 PickAttack(EDuckEnemyBehavior Kind, double Distance)
	{
		const float Roll = FMath::FRand();
		switch (Kind)
		{
		case EDuckEnemyBehavior::EmberJackal: return Roll < .4f ? 1 : 0;
		case EDuckEnemyBehavior::Charger: return Roll < .35f ? 1 : 0;
		case EDuckEnemyBehavior::MirrorBeetle: return Roll < .45f ? 1 : 0;
		case EDuckEnemyBehavior::StormTengu: return Roll < .4f ? 1 : 0;
		case EDuckEnemyBehavior::TerracottaSentinel: return Distance < ClapRange && Roll < .8f ? 1 : 0;
		case EDuckEnemyBehavior::RiftBorer: return Roll < .33f ? 1 : Roll < .68f ? 2 : 0;
		default: return 0;
		}
	}

	FName Sfx(const TCHAR* Name)
	{
		return FName(*FString::Printf(TEXT("/Game/Duck/Audio/%s.%s"), Name, Name));
	}

	const TCHAR* const StoneImpactSfx = TEXT("/Game/Duck/Audio/SFX_StoneSlam.SFX_StoneSlam");
	const TCHAR* const FireImpactSfx = TEXT("/Game/Duck/Audio/SFX_EmberCast.SFX_EmberCast");
	const TCHAR* const HexBlastSfx = TEXT("/Game/Duck/Audio/SFX_HexBlast.SFX_HexBlast");
	const FLinearColor AcidGreen(.56f, 1.f, .05f);
	const TCHAR* const MoonBlastSfx = TEXT("/Game/Duck/Audio/SFX_MoonBlast.SFX_MoonBlast");

	/** The middle of the duck's visible body. Its actor location is the middle of the taller movement capsule. */
	FVector DuckChest(const FVector& ActorLocation)
	{
		return ActorLocation - FVector(0.f, 0.f, 24.f);
	}

	/** How the target moves over the ground, for attacks that aim ahead of it. */
	FVector WalkVelocity(const AActor& Target)
	{
		return Target.GetVelocity().GetClampedToMaxSize2D(MaxLeadSpeed) * FVector(1, 1, 0);
	}
}

ADuckEnemyCharacter::ADuckEnemyCharacter()
{
	AIControllerClass = ADuckEnemyAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;

	AbilitySystemComponent = CreateDefaultSubobject<UDuckAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);

	AttributeSet = CreateDefaultSubobject<UDuckAttributeSet>(TEXT("AttributeSet"));

	EliteCrownMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EliteCrownMesh"));
	EliteCrownMesh->SetupAttachment(StylizedRigRoot);
	EliteCrownMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	EliteCrownMesh->SetRelativeLocation(FVector(0.f, 0.f, DuckEnemyPartMounts::EliteCrownBaseZ));
	EliteCrownMesh->SetRelativeScale3D(FVector(1.0f));
	EliteCrownMesh->SetVisibility(false);

	AmbientAuraComp = CreateDefaultSubobject<UNiagaraComponent>(TEXT("AmbientAuraComp"));
	AmbientAuraComp->SetupAttachment(StylizedRigRoot);
	AmbientAuraComp->SetRelativeLocation(FVector(0.f, 0.f, 92.f));
	AmbientAuraComp->bAutoActivate = false;

	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 540.f, 0.f);
	bUseControllerRotationYaw = false;
}

void ADuckEnemyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckEnemyCharacter, EnemyId);
	DOREPLIFETIME(ADuckEnemyCharacter, EliteAffix);
	DOREPLIFETIME(ADuckEnemyCharacter, EncounterStage);
	DOREPLIFETIME(ADuckEnemyCharacter, DisplayTitle);
	DOREPLIFETIME(ADuckEnemyCharacter, BurrowGoal);
	DOREPLIFETIME(ADuckEnemyCharacter, BurrowEndTime);
	DOREPLIFETIME(ADuckEnemyCharacter, bBall);
	DOREPLIFETIME(ADuckEnemyCharacter, Wards);
}

void ADuckEnemyCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (!bIsBoss)
	{
		// The controller steers facing separately from travel to support strafing.
		GetCharacterMovement()->bOrientRotationToMovement = false;
		// A pack entering together should breathe, blink and step out of phase.
		const float Phase = FMath::FRandRange(0.f, 2.f * PI);
		GaitAnimTime = IdleBreathPhase = WingBeatPhase = WalkBobPhase = Phase;
		LastFootstepHalfCycle = FMath::FloorToInt(WalkBobPhase / PI);
		SpawnSettleTime = 0.48f;
	}

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitAbilityActorInfo(this, this);
		BindMoveSpeedAttribute(AbilitySystemComponent);
	}

	if (HasAuthority() && AttributeSet)
	{
		AttributeSet->OnDamageTaken.AddUObject(this, &ADuckEnemyCharacter::HandleDamageTaken);
		AttributeSet->OnOutOfHealth.AddUObject(this, &ADuckEnemyCharacter::HandleEnemyDeath);
	}

	RefreshEnemyVisuals();
}

void ADuckEnemyCharacter::InitializeEnemy(UDuckEnemyData* InData, float ThreatLevel, EDuckEliteAffix InAffix, uint8 InEncounterStage)
{
	EncounterStage = InEncounterStage;
	EnemyData = InData;
	EnemyId = InData ? InData->GetPrimaryAssetId().PrimaryAssetName : NAME_None;
	EliteAffix = InAffix;

	if (!HasAuthority() || !InData || !AttributeSet)
	{
		RefreshEnemyVisuals();
		return;
	}

	// Enemy level comes from the run ThreatLevel (stage + elapsed time)
	SpawnThreatLevel = FMath::Max(1.f, ThreatLevel);
	const bool bIsElite = (InAffix != EDuckEliteAffix::None);
	const int32 PartySize = DuckParty::Size(GetWorld());
	const float HealthMult = DuckScaling::ComputeEnemyHealthMult(SpawnThreatLevel, bIsElite, PartySize) * DuckParty::EnemyHealthMult(PartySize);
	const float DmgMult = DuckScaling::ComputeEnemyDamageMult(SpawnThreatLevel, bIsElite, PartySize) * DuckParty::EnemyDamageMult(PartySize);
	const float SpeedMult = DuckScaling::ComputeEnemyMoveSpeedMult(SpawnThreatLevel, InAffix == EDuckEliteAffix::Voltaic);
	ThreatAttackCooldownScale = DuckScaling::ComputeEnemyAttackCooldownScale(SpawnThreatLevel);

	AttributeSet->InitMaxHealth(FMath::RoundToFloat(InData->BaseHealth * HealthMult));
	AttributeSet->InitHealth(AttributeSet->GetMaxHealth());
	AttributeSet->InitAttackPower(InData->BaseAttackPower * DmgMult);
	AttributeSet->InitMoveSpeed(FMath::RoundToFloat(InData->MoveSpeed * SpeedMult));
	ApplyEffectiveMoveSpeed(AttributeSet->GetMoveSpeed());
	if (InData->BehaviorType == EDuckEnemyBehavior::Charger)
	{
		GetCharacterMovement()->SetWalkableFloorAngle(54.f);
		GetCharacterMovement()->MaxStepHeight = 70.f;
	}

	FString Prefix;
	switch (InAffix)
	{
	case EDuckEliteAffix::Blazing:  Prefix = TEXT("Blazing ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Blazing); break;
	case EDuckEliteAffix::Voltaic:  Prefix = TEXT("Voltaic ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Voltaic); break;
	case EDuckEliteAffix::Glacial:  Prefix = TEXT("Glacial ");  AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Glacial); break;
	case EDuckEliteAffix::Vampiric: Prefix = TEXT("Vampiric "); AbilitySystemComponent->AddLooseGameplayTag(DuckTags::Elite_Vampiric); break;
	default: break;
	}
	FString VariantTitle = InData->DisplayName.ToString();
	if (EncounterStage == 2)
	{
		switch (InData->BehaviorType)
		{
		case EDuckEnemyBehavior::Swarmer: VariantTitle = TEXT("Rimeclaw"); break;
		case EDuckEnemyBehavior::EmberJackal: VariantTitle = TEXT("Icefang Hound"); break;
		case EDuckEnemyBehavior::LanternWraith: VariantTitle = TEXT("Frozen Wraith"); break;
		case EDuckEnemyBehavior::MirrorBeetle: VariantTitle = TEXT("Icemirror Beetle"); break;
		default: break;
		}
	}
	else if (EncounterStage == 5 && !IsMiniboss())
	{
		VariantTitle = FString(TEXT("Royal ")) + VariantTitle;
	}
	DisplayTitle = Prefix + VariantTitle;

	RefreshEnemyVisuals();
}

float ADuckEnemyCharacter::GetEffectiveAttackCooldown() const
{
	const float BaseCooldown = EnemyData ? EnemyData->AttackCooldown : 1.5f;
	return FMath::Max(0.35f, BaseCooldown * ThreatAttackCooldownScale);
}

void ADuckEnemyCharacter::OnRep_EnemyConfig()
{
	if (EnemyId.IsNone()) return;
	if (const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(this))
	{
		for (UDuckEnemyData* Entry : Registry->GetAllEnemies())
		{
			if (Entry && Entry->GetPrimaryAssetId().PrimaryAssetName == EnemyId)
			{
				EnemyData = Entry;
				RefreshEnemyVisuals();
				return;
			}
		}
	}
}

void ADuckEnemyCharacter::RefreshEnemyVisuals()
{
	if (!EnemyData) return;

	const bool bIsElite = (EliteAffix != EDuckEliteAffix::None);
	const float FinalScale = EnemyData->Scale * (bIsElite ? 1.28f : 1.0f) * GetBodyScale();
	SetActorScale3D(FVector(FinalScale));

	const bool bFrozen = EncounterStage == 2;
	const bool bRoyal = EncounterStage == 5;
	const FLinearColor Accent = bIsElite ? DuckColors::GetEliteColor(EliteAffix) :
		bFrozen ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) :
		bRoyal ? FLinearColor(1.f, .58f, .09f) : EnemyData->AccentColor;
	SetStylizedColors(bFrozen ? FLinearColor(.16f, .57f, .87f) :
		bRoyal ? FLinearColor(.065f, .03f, .12f) : EnemyData->PrimaryColor, Accent);

	FString EnemyMeshPath;
	FString AuraPath;
	ClearArticulatedParts();
	CrownBaseZ = DuckEnemyPartMounts::EliteCrownBaseZ;

	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::RiftBorer:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyBorer.SM_EnemyBorer");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Cinder.NS_EnemyAura_Cinder");
		LocomotionGait = EDuckLocomotionGait::PredatorStalk;
		CrownBaseZ = 184.f;
		break;
	case EDuckEnemyBehavior::Swarmer:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemySwarmer.SM_EnemySwarmer");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Cinder.NS_EnemyAura_Cinder");
		LocomotionGait = EDuckLocomotionGait::PredatorStalk;
		break;
	case EDuckEnemyBehavior::Spitter:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemySpitter.SM_EnemySpitter");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Jade.NS_EnemyAura_Jade");
		LocomotionGait = EDuckLocomotionGait::SeraphHover;
		break;
	case EDuckEnemyBehavior::Charger:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyCharger.SM_EnemyCharger");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Magma.NS_EnemyAura_Magma");
		LocomotionGait = EDuckLocomotionGait::BehemothStomp;
		break;
	case EDuckEnemyBehavior::Weaver:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyWeaver.SM_EnemyWeaver");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void");
		LocomotionGait = EDuckLocomotionGait::OracleLevitate;
		break;
	case EDuckEnemyBehavior::LanternWraith:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyWraith.SM_EnemyWraith");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Cinder.NS_EnemyAura_Cinder");
		LocomotionGait = EDuckLocomotionGait::WraithFloat;
		break;
	case EDuckEnemyBehavior::TerracottaSentinel:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemySentinel.SM_EnemySentinel");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Jade.NS_EnemyAura_Jade");
		LocomotionGait = EDuckLocomotionGait::SentinelMarch;
		break;
	case EDuckEnemyBehavior::StormTengu:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyTengu.SM_EnemyTengu");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Voltaic.NS_EnemyAura_Voltaic");
		LocomotionGait = EDuckLocomotionGait::TenguSkim;
		break;
	case EDuckEnemyBehavior::EmberJackal:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyJackal.SM_EnemyJackal");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Cinder.NS_EnemyAura_Cinder");
		LocomotionGait = EDuckLocomotionGait::JackalBound;
		CrownBaseZ = 158.f;
		break;
	case EDuckEnemyBehavior::MoonMoth:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyMoth.SM_EnemyMoth");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void");
		LocomotionGait = EDuckLocomotionGait::MothFlutter;
		CrownBaseZ = 162.f;
		break;
	case EDuckEnemyBehavior::MirrorBeetle:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyBeetle.SM_EnemyBeetle");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Voltaic.NS_EnemyAura_Voltaic");
		LocomotionGait = EDuckLocomotionGait::BeetleCrawl;
		CrownBaseZ = 172.f;
		break;
	case EDuckEnemyBehavior::BellKeeper:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyBell.SM_EnemyBell");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Cinder.NS_EnemyAura_Cinder");
		LocomotionGait = EDuckLocomotionGait::BellSway;
		CrownBaseZ = 232.f;
		break;
	case EDuckEnemyBehavior::CinderPuffer:
		EnemyMeshPath = TEXT("/Game/Duck/Meshes/SM_EnemyPuffer.SM_EnemyPuffer");
		AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Magma.NS_EnemyAura_Magma");
		LocomotionGait = EDuckLocomotionGait::BallRoll;
		break;
	default:
		MountBody(AuraPath);
		break;
	}
	if (!EnemyMeshPath.IsEmpty())
	{
		TryApplyCustomMesh(EnemyMeshPath, 1.0f);
	}

	// Mount creature-specific articulated limbs/wings/halos/gyro-rings/lanterns/shields
	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::RiftBorer:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Borer_ClawL.SM_Borer_ClawL"), FVector(30,-46,72), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Borer_ClawR.SM_Borer_ClawR"), FVector(30,46,72), FRotator::ZeroRotator, 1.f);
		break;
	case EDuckEnemyBehavior::Swarmer:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Swarmer_ClawL.SM_Swarmer_ClawL"), DuckEnemyPartMounts::SwarmerClawLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Swarmer_ClawR.SM_Swarmer_ClawR"), DuckEnemyPartMounts::SwarmerClawROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::Spitter:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Spitter_WingL.SM_Spitter_WingL"), DuckEnemyPartMounts::SpitterWingLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Spitter_WingR.SM_Spitter_WingR"), DuckEnemyPartMounts::SpitterWingROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::Charger:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Charger_Halo.SM_Charger_Halo"), DuckEnemyPartMounts::ChargerHaloOffset, FRotator::ZeroRotator, 1.0f);
		// The boulder it lifts before a throw. Hidden the rest of the time.
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Shot_Obsidian.SM_Shot_Obsidian"), DuckEnemyPartMounts::ChargerBoulderOffset, FRotator::ZeroRotator, 1.15f);
		break;
	case EDuckEnemyBehavior::Weaver:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Weaver_RingOuter.SM_Weaver_RingOuter"), DuckEnemyPartMounts::WeaverRingOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Weaver_RingInner.SM_Weaver_RingInner"), DuckEnemyPartMounts::WeaverRingOffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::LanternWraith:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Wraith_LanternL.SM_Wraith_LanternL"), DuckEnemyPartMounts::WraithLanternLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Wraith_LanternR.SM_Wraith_LanternR"), DuckEnemyPartMounts::WraithLanternROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::TerracottaSentinel:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Sentinel_ShieldL.SM_Sentinel_ShieldL"), DuckEnemyPartMounts::SentinelShieldLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Sentinel_ShieldR.SM_Sentinel_ShieldR"), DuckEnemyPartMounts::SentinelShieldROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::StormTengu:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Tengu_WingL.SM_Tengu_WingL"), DuckEnemyPartMounts::TenguWingLOffset, FRotator::ZeroRotator, 1.0f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Tengu_WingR.SM_Tengu_WingR"), DuckEnemyPartMounts::TenguWingROffset, FRotator::ZeroRotator, 1.0f);
		break;
	case EDuckEnemyBehavior::EmberJackal:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Jackal_LegFront.SM_Jackal_LegFront"), FVector(43,-20,62), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Jackal_LegFront.SM_Jackal_LegFront"), FVector(43, 20,62), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_Jackal_LegRear.SM_Jackal_LegRear"), FVector(-43,-20,62), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartR2, TEXT("/Game/Duck/Meshes/SM_Jackal_LegRear.SM_Jackal_LegRear"), FVector(-43, 20,62), FRotator::ZeroRotator, 1.f);
		break;
	case EDuckEnemyBehavior::MoonMoth:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Moth_WingL.SM_Moth_WingL"), FVector(0,-14,78), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Moth_WingR.SM_Moth_WingR"), FVector(0, 14,78), FRotator::ZeroRotator, 1.f);
		break;
	case EDuckEnemyBehavior::MirrorBeetle:
		SetArticulatedPartMesh(AnimPartL1, TEXT("/Game/Duck/Meshes/SM_Beetle_WingL.SM_Beetle_WingL"), FVector(24,-18,82), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartR1, TEXT("/Game/Duck/Meshes/SM_Beetle_WingR.SM_Beetle_WingR"), FVector(24, 18,82), FRotator::ZeroRotator, 1.f);
		SetArticulatedPartMesh(AnimPartL2, TEXT("/Game/Duck/Meshes/SM_Beetle_Mirror.SM_Beetle_Mirror"), FVector(70,0,40), FRotator::ZeroRotator, 1.f);
		break;
	default:
		break;
	}

	// Preserve the authored stone, silk and metal. Only glowing inlays participate in charge pulses.
	LuminousSlots.Reset();
	for (UMaterialInstanceDynamic* Slot : CustomMeshMIDs)
	{
		float Intensity = 0.f;
		if (Slot && Slot->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("EmissiveIntensity")), Intensity) && Intensity > .01f)
		{
			if (bIsElite || bFrozen || bRoyal) Slot->SetVectorParameterValue(TEXT("EmissiveColor"), Accent);
			FLinearColor Glow = Accent;
			Slot->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("EmissiveColor")), Glow);
			LuminousSlots.Add(FLuminousSlot{Slot, Intensity, Glow});
		}
	}

	// Reserve the dense smoke veil for elites. Ordinary enemies keep clean silhouettes in packs.
	if (!bIsElite && AmbientAuraComp) AmbientAuraComp->Deactivate();
	if (bIsElite && AmbientAuraComp && !AuraPath.IsEmpty())
	{
		UNiagaraSystem* AuraSystem = LoadObject<UNiagaraSystem>(nullptr, *AuraPath);
		if (!AuraSystem && EnemyData->BehaviorType == EDuckEnemyBehavior::StormTengu)
		{
			AuraSystem = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void"));
		}
		if (AuraSystem)
		{
			if (AmbientAuraComp->GetAsset() != AuraSystem)
			{
				AmbientAuraComp->SetAsset(AuraSystem);
			}
			AmbientAuraComp->Activate(true);
		}
	}

	if (EliteCrownMesh)
	{
		EliteCrownMesh->SetVisibility(bIsElite);
		if (bIsElite)
		{
			if (UStaticMesh* CrownMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_EliteHaloCrown.SM_EliteHaloCrown")))
			{
				EliteCrownMesh->SetStaticMesh(CrownMesh);
				EliteCrownMesh->SetRelativeScale3D(FVector(1.0f));
			}
			else if (UStaticMesh* ConeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone")))
			{
				EliteCrownMesh->SetStaticMesh(ConeMesh);
				EliteCrownMesh->SetRelativeScale3D(FVector(0.45f, 0.45f, 0.22f));
			}
			EliteCrownMesh->SetRelativeLocation(FVector(0.f, 0.f, CrownBaseZ));

			UMaterialInterface* BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
			if (!BaseMat) BaseMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
			if (BaseMat)
			{
				if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(BaseMat, this))
				{
					MID->SetVectorParameterValue(TEXT("Color"), Accent * 3.f);
					MID->SetVectorParameterValue(TEXT("EmissiveColor"), Accent * 1.85f);
					const int32 NumCrownMats = FMath::Max(1, EliteCrownMesh->GetNumMaterials());
					for (int32 SlotIdx = 0; SlotIdx < NumCrownMats; ++SlotIdx)
					{
						EliteCrownMesh->SetMaterial(SlotIdx, MID);
					}
				}
			}
		}
	}
}

void ADuckEnemyCharacter::UpdateOrnaments(float DeltaTime)
{
	LightUpdateIn -= DeltaTime;
	if (LightUpdateIn > 0.f || LuminousSlots.IsEmpty()) return;

	const bool bCharging = ActiveAnimAction == EDuckAnimAction::EnemyTelegraph || ActiveAnimAction == EDuckAnimAction::EnemyThrowWindup;
	LightUpdateIn = bCharging ? .033f : .10f;
	const float Charge = bCharging ? FMath::SmoothStep(0.f, AnimDuration * .82f, AnimElapsed) : 0.f;
	const float Pulse = .83f + .14f * FMath::Sin(GaitAnimTime * 2.3f) + 1.55f * Charge;
	// The borer glows green from within while it brings up acid.
	const bool bBorer = EnemyData->BehaviorType == EDuckEnemyBehavior::RiftBorer;
	const float Acid = !bBorer ? 0.f : ActiveAnimAction == EDuckAnimAction::EnemyThrowWindup ? FMath::Clamp(AnimElapsed / .2f, 0.f, 1.f) : ActiveAnimAction == EDuckAnimAction::EnemyThrowRelease ? .6f : 0.f;
	for (const FLuminousSlot& Slot : LuminousSlots)
	{
		if (UMaterialInstanceDynamic* Mat = Slot.Material.Get())
		{
			if (bBorer) Mat->SetVectorParameterValue(TEXT("EmissiveColor"), FMath::Lerp(Slot.Glow, DuckEnemyTuning::AcidGreen, Acid));
			Mat->SetScalarParameterValue(TEXT("EmissiveIntensity"), Slot.Intensity * Pulse);
		}
	}
}

void ADuckEnemyCharacter::GetAdditionalRigAnimOffset(float DeltaTime, FVector& OutLocOffset, FRotator& OutRotOffset) const
{
	if (EnemyData && EnemyData->BehaviorType == EDuckEnemyBehavior::RiftBorer)
	{
		OutRotOffset.Pitch += 7.f;
		const float Phase = FMath::Clamp(AnimElapsed / FMath::Max(.01f, AnimDuration), 0.f, 1.f);
		if (ActiveAnimAction == EDuckAnimAction::EnemyTelegraph)
		{
			const float Dig = FMath::SmoothStep(.42f, 1.f, Phase);
			OutLocOffset.Z -= 155.f * Dig;
			OutRotOffset.Pitch -= 48.f * Dig;
		}
		else if (ActiveAnimAction == EDuckAnimAction::EnemyRecover)
		{
			const float Rise = FMath::Clamp(Phase * 3.f, 0.f, 1.f);
			OutLocOffset.Z += 82.f * FMath::Sin(PI * Rise) - 75.f * FMath::Square(1.f - Rise);
			OutRotOffset.Pitch += 42.f * (1.f - Rise);
		}
	}
	// A short settle on arrival and a small turn while watching the player.
	const float Entry = FMath::Clamp(SpawnSettleTime / .48f, 0.f, 1.f);
	const bool bHover = LocomotionGait == EDuckLocomotionGait::MothFlutter ||
		LocomotionGait == EDuckLocomotionGait::WraithFloat || LocomotionGait == EDuckLocomotionGait::SeraphHover ||
		LocomotionGait == EDuckLocomotionGait::OracleLevitate || LocomotionGait == EDuckLocomotionGait::TenguSkim;
	OutLocOffset.Z += Entry * (bHover ? 34.f : -8.f);
	OutRotOffset.Pitch -= 10.f * Entry;
	if (ActiveAnimAction == EDuckAnimAction::None)
	{
		const float Rest = 1.f - SmoothedMoveAlpha;
		OutRotOffset.Yaw += Rest * (4.f * FMath::Sin(GaitAnimTime * 1.4f) + 2.f * FMath::Sin(GaitAnimTime * 3.3f));
		OutRotOffset.Pitch += Rest * FMath::Sin(IdleBreathPhase + .65f) * 2.f;
	}
}

bool ADuckEnemyCharacter::IsAttackCommitted() const
{
	return IsBurrowed() || bBall || WindupTime > 0.f || RecoveryTime > 0.f || VolleySize > 0 || bPouncing || bChargingNow || bRushing || bSentinelSlamming || bTenguDiving;
}

void ADuckEnemyCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	// Client + Server visual animation: floating rotating Elite Halo Crown & death aura fade
	if (IsDead())
	{
		if (AmbientAuraComp && AmbientAuraComp->IsActive())
		{
			AmbientAuraComp->Deactivate();
		}
		if (WardChimes.Num() > 0) DrawWards(DeltaTime);
		return;
	}

	if (BurrowEndTime > 0.)
	{
		TickBurrow(DeltaTime);
		return;
	}

	if (EliteCrownMesh && EliteCrownMesh->IsVisible())
	{
		CrownAnimTime += DeltaTime;
		FRotator CrownRot = EliteCrownMesh->GetRelativeRotation();
		CrownRot.Yaw = FMath::Fmod(CrownRot.Yaw + DeltaTime * 55.f, 360.f);
		EliteCrownMesh->SetRelativeRotation(CrownRot);
		EliteCrownMesh->SetRelativeLocation(FVector(
			0.f,
			0.f,
			CrownBaseZ + FMath::Sin(CrownAnimTime * 2.8f) * 8.f));
	}

	if (!bIsBoss && EnemyData && GetNetMode() != NM_DedicatedServer)
	{
		SpawnSettleTime = FMath::Max(0.f, SpawnSettleTime - DeltaTime);
		UpdateOrnaments(DeltaTime);
		if (EnemyData->BehaviorType == EDuckEnemyBehavior::BellKeeper) DrawWards(DeltaTime);
	}

	if (bBall) SpinBall(DeltaTime);

	if (!HasAuthority()) return;

	// Fell off the island: just remove it, so it stops counting as alive and drops nothing. Bosses and minibosses return instead.
	if (!bIsBoss && GetActorLocation().Z < ADuckWorldBuilder::FallRescueZ)
	{
		if (!ReturnFromFall()) Destroy();
		return;
	}

	RecoveryTime = FMath::Max(0.f, RecoveryTime - DeltaTime);
	// A stun during the wind-up cancels the attack. The warning circle removes itself the same way.
	if (!bIsBoss && AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		ClawTarget.Reset();
		WindupTime = 0.f;
		WindupTarget.Reset();
		VolleySize = 0;
		if (bBall) Uncurl();
		bChargingNow = bSentinelSlamming = bTenguDiving = bTenguSlash = bTenguFollowUp = false;
	}
	if (ClawTarget.IsValid()) TickClaw(DeltaTime);
	if (!bIsBoss && EnemyData && EnemyData->BehaviorType == EDuckEnemyBehavior::BellKeeper) TickWards(DeltaTime);
	if (WindupTime > 0.f)
	{
		WindupTime = FMath::Max(0.f, WindupTime - DeltaTime);
		if (EnemyData->BehaviorType == EDuckEnemyBehavior::CinderPuffer && WindupTarget.IsValid())
		{
			// The fuse does not stop it. It keeps rolling at the player, a little slower.
			const FVector Way = (WindupTarget->GetActorLocation() - GetActorLocation()) * FVector(1., 1., 0.);
			if (Way.Size() > 60.)
			{
				AddMovementInput(Way.GetSafeNormal(), DuckEnemyTuning::PufferFuseSpeed);
				SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0.f, Way.Rotation().Yaw, 0.f), DeltaTime, 8.f));
			}
		}
		if (WindupTime == 0.f)
		{
			ADuckPlayerCharacter* Target = Cast<ADuckPlayerCharacter>(WindupTarget.Get());
			if (Target && !Target->IsDead() && !AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
			{
				ReleaseAttack(Target, StrikePoint);
			}
			else if (bBall) Uncurl();
			WindupTarget.Reset();
		}
	}

	if (VolleySize > 0) TickVolley(DeltaTime);
	if (bBall && HopsLeft > 0 && !bPouncing)
	{
		HopWait -= DeltaTime;
		if (HopWait <= 0.f) Hop();
	}
	if (bRushing) TickRush(DeltaTime);
	if (IsFlyer()) TickHover(DeltaTime);

	// Obsidian Behemoth smoldering cinder wake after charge launch
	if (ChargeWakeTimer > 0.f)
	{
		ChargeWakeTimer = FMath::Max(0.f, ChargeWakeTimer - DeltaTime);
		ChargeWakeTickAccum += DeltaTime;
		if (ChargeWakeTickAccum >= 0.14f)
		{
			ChargeWakeTickAccum = 0.f;
			const FVector WakeLoc = GetActorLocation() - FVector(0.f, 0.f, 82.f);
			MulticastSpawnNiagara(WakeLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), 0.95f);
			MulticastSpawnNiagara(WakeLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), 1.25f);
		}
	}

	if (WraithBlinkCooldown > 0.f)
	{
		WraithBlinkCooldown = FMath::Max(0.f, WraithBlinkCooldown - DeltaTime);
	}

	// Stone Sentinel: crouches, then leaps onto the marked place. Landed() sends out the wave.
	if (bSentinelSlamming)
	{
		SentinelSlamTimer -= DeltaTime;
		if (SentinelSlamTimer <= 0.f)
		{
			bSentinelSlamming = false;
			float Gravity = 1.f;
			const FVector Launch = GetSentinelLaunch(SentinelSlamCenter, SentinelFlight, SentinelArch, Gravity);
			GetCharacterMovement()->GravityScale = Gravity;
			SentinelAirTime = SentinelArch > 0.f ? SentinelFlight : 0.f;
			BeginLeap(Launch);
			MulticastSpawnNiagara(GetCharacterMovement()->GetActorFeetLocation(), GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), 2.6f);
			Cry(TEXT("SFX_SentinelLeap"), GetActorLocation(), .9f);
		}
	}
	// A trunk grazed on the way up must not end a high leap short, so it keeps heading for the mark.
	else if (SentinelAirTime > 0.f)
	{
		SentinelAirTime -= DeltaTime;
		if (bPouncing && SentinelAirTime > .08f && GetCharacterMovement()->IsFalling())
		{
			const FVector Way = SentinelSlamCenter - GetActorLocation();
			const FVector2D Pace = (FVector2D(Way) / SentinelAirTime).ClampAxes(-3000., 3000.);
			GetCharacterMovement()->Velocity.X = Pace.X;
			GetCharacterMovement()->Velocity.Y = Pace.Y;
		}
	}

	// Storm Tengu: folds its wings, dives through the marked spot, then climbs back to its hover height
	if (bTenguDiving)
	{
		TenguTelegraphTimer -= DeltaTime;
		if (TenguTelegraphTimer <= 0.f)
		{
			bTenguDiving = false;
			const bool bSlash = bTenguSlash;
			bTenguSlash = false;
			bTenguFollowUp = !bSlash;
			const FVector Path = StrikePoint + (bSlash ? FVector::ZeroVector : FVector(0.f, 0.f, 18.f)) - GetActorLocation();
			// Carry a little past the mark so stepping straight back does not outrun the dive.
			const float Speed = bSlash ? DuckEnemyTuning::TenguSlashSpeed : DuckEnemyTuning::TenguDiveSpeed;
			BeginRush(Path.GetSafeNormal() * Speed, FMath::Min((Path.Size() + (bSlash ? 300.f : 110.f)) / Speed, .75f));
			StrikePulse(FLinearColor(0.25f, 0.88f, 1.0f, 1.f), TEXT("SFX_TenguDive"), .9f, bSlash ? 1.16f : 1.f);
		}
	}

	// Charger telegraph & bull-rush resolution
	if (bChargingNow)
	{
		ChargerTelegraphTimer -= DeltaTime;
		if (ChargerTelegraphTimer <= 0.f)
		{
			bChargingNow = false;
			ChargeWakeTimer = DuckEnemyTuning::ChargerRushTime;
			ChargeWakeTickAccum = 0.f;
			BeginRush(PendingChargeDir * DuckEnemyTuning::ChargerSpeed, DuckEnemyTuning::ChargerRushTime);
			Cry(TEXT("SFX_ChargerRush"), GetActorLocation(), 1.f);
			MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.f, 0.35f, 0.1f, 1.f), 30.f, 220.f, 0.3f, EDuckVfxShape::ShockwaveRing);
			MulticastSpawnNiagara(GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact")), 0.85f);
		}
	}

	// Elite Affix passive world behaviors (mechanical difficulty!)
	if (EliteAffix != EDuckEliteAffix::None)
	{
		AffixTickTimer += DeltaTime;
		if (AffixTickTimer >= 2.8f)
		{
			AffixTickTimer = 0.f;
			if (EliteAffix == EDuckEliteAffix::Blazing)
			{
				// Drop burning trail zone behind Blazing Elite
				FActorSpawnParameters Params;
				Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				if (ADuckHazardZone* FireZone = GetWorld()->SpawnActor<ADuckHazardZone>(GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
				{
					FireZone->VisualStyle = EDuckHazardVisualStyle::BlazingMagmaPool;
					FireZone->ConfigureHazard(this, 160.f, 0.4f, 3.0f, 14.f, true, false, DuckColors::GetEliteColor(EDuckEliteAffix::Blazing), DuckTags::Damage_Fire);
				}
			}
			else if (EliteAffix == EDuckEliteAffix::Voltaic)
			{
				// Emit radial shock ring
				MulticastSpawnVfx(GetActorLocation(), DuckColors::GetEliteColor(EDuckEliteAffix::Voltaic), 25.f, 320.f, 0.35f, EDuckVfxShape::ShockwaveRing);
				for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
				{
					if (*It && !(*It)->IsDead() && FVector::Dist(GetActorLocation(), (*It)->GetActorLocation()) < 320.f)
					{
						AbilitySystemComponent->ApplyDamageToTarget(*It, 12.f, 0.35f, DuckTags::Damage_Lightning, 0.f, this, nullptr);
					}
				}
			}
			else if (EliteAffix == EDuckEliteAffix::Vampiric)
			{
				// Empower nearby allies with barrier
				MulticastSpawnVfx(GetActorLocation(), DuckColors::GetEliteColor(EDuckEliteAffix::Vampiric), 25.f, 380.f, 0.4f, EDuckVfxShape::ShockwaveRing);
				for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
				{
					if (*It && !(*It)->IsDead() && FVector::Dist(GetActorLocation(), (*It)->GetActorLocation()) < 450.f)
					{
						(*It)->GetDuckASC()->GrantTemporaryShield(25.f);
					}
				}
			}
		}
	}
}

void ADuckEnemyCharacter::PerformPrimaryEnemyAction(AActor* Target, int32 Attack)
{
	if (!HasAuthority() || !Target || !EnemyData || IsDead() || IsAttackCommitted()) return;

	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		return;
	}

	// Commit the attack direction before the release frame. Sidestepping the
	// initial pose dodges the strike even if the caster is still tracking a player.
	StrikePoint = Target->GetActorLocation();
	const double Distance = FVector::Dist2D(StrikePoint, GetActorLocation());
	AttackKind = Attack < 0 ? DuckEnemyTuning::PickAttack(EnemyData->BehaviorType, Distance) : FMath::Min(Attack, DuckEnemyTuning::AttackCount(EnemyData->BehaviorType) - 1);
	// Too far for the bull rush, but not for a throw.
	if (Attack < 0 && EnemyData->BehaviorType == EDuckEnemyBehavior::Charger && Distance > EnemyData->AttackRange) AttackKind = 1;
	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::MirrorBeetle:
		if (AttackKind == 1)
		{
			// The mirror gathers light. The line shows where the ray will go, which is where the player is walking to.
			WindupTime = DuckEnemyTuning::RayWindup;
			StrikePoint += DuckEnemyTuning::WalkVelocity(*Target) * WindupTime;
			SetActorRotation((StrikePoint - GetActorLocation()).GetSafeNormal2D().Rotation());
			const FVector Mirror = GetMirrorFace();
			MulticastSpawnBeam(Mirror, GetRayEnd(Mirror), FLinearColor(1.2f, 4.5f, 6.f), 15.f, WindupTime);
			MulticastSpawnVfx(Mirror, FLinearColor(.62f, .95f, 1.f), 120.f, 12.f, WindupTime, EDuckVfxShape::ShockwaveRing);
			Cry(TEXT("SFX_MirrorCharge"), GetActorLocation(), .9f);
			break;
		}
		WindupTime = DuckEnemyTuning::ShardWindup;
		Cry(TEXT("SFX_ShellOpen"), GetActorLocation(), .8f);
		break;
	case EDuckEnemyBehavior::BellKeeper:
		WindupTime = DuckEnemyTuning::TollWindup;
		MulticastSpawnThemedWarning(GetCharacterMovement()->GetActorFeetLocation(), FLinearColor(1.f, .70f, .20f), DuckEnemyTuning::TollRadius, WindupTime, EDuckVfxGroundTheme::Solar);
		Cry(TEXT("SFX_BellSwing"), GetActorLocation(), .8f);
		break;
	case EDuckEnemyBehavior::CinderPuffer:
		WindupTime = DuckEnemyTuning::PufferFuse;
		MulticastSpawnThemedWarning(GetCharacterMovement()->GetActorFeetLocation(), FLinearColor(1.f, .30f, .05f), DuckEnemyTuning::PufferRadius, WindupTime, EDuckVfxGroundTheme::Seismic, true);
		Cry(TEXT("SFX_PufferFuse"), GetActorLocation(), .9f);
		break;
	case EDuckEnemyBehavior::RiftBorer:
	{
		// It spits as well when a gap or a cliff keeps it from digging.
		FVector Exit;
		if (AttackKind == 0 && !CanBurrowTo(StrikePoint, Exit)) AttackKind = 1;
		WindupTime = AttackKind == 1 ? DuckEnemyTuning::AcidWindup : AttackKind == 2 ? DuckEnemyTuning::BallWindup : .40f;
		if (AttackKind == 1) Cry(TEXT("SFX_AcidSpit"), GetActorLocation(), 1.f);
		if (AttackKind == 2)
		{
			bBall = true;
			HopsLeft = 0;
			OnRep_Ball();
			ForceNetUpdate();
			Cry(TEXT("SFX_BorerCurl"), GetActorLocation(), .95f);
			MulticastSpawnNiagara(GetCharacterMovement()->GetActorFeetLocation(), GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), 1.8f);
		}
		break;
	}
	case EDuckEnemyBehavior::MoonMoth: WindupTime = .55f; break;
	case EDuckEnemyBehavior::Charger:
	{
		// The charge times itself. Only the throw needs a wind-up here.
		if (AttackKind == 0) break;
		WindupTime = DuckEnemyTuning::BoulderWindup;
		// Aim where the player is walking to. Turning around in time dodges it.
		const float Gap = FVector::Dist2D(StrikePoint, GetActorLocation());
		BoulderFlight = FMath::Clamp(Gap / DuckEnemyTuning::BoulderSpeed, .28f, DuckEnemyTuning::BoulderLongFlight);
		Cry(TEXT("SFX_BoulderHeave"), GetActorLocation(), .85f);
		const FVector Ahead = StrikePoint + DuckEnemyTuning::WalkVelocity(*Target) * (WindupTime + BoulderFlight);
		FHitResult Ground;
		for (const FVector& Spot : {Ahead, StrikePoint})
		{
			if (!GetWorld()->LineTraceSingleByObjectType(Ground, Spot + FVector(0.f, 0.f, 220.f), Spot - FVector(0.f, 0.f, 600.f), FCollisionObjectQueryParams(ECC_WorldStatic)) ||
				Ground.bStartPenetrating || Ground.ImpactPoint.Z < ADuckWorldBuilder::MinLandZ) continue;
			StrikePoint = Ground.ImpactPoint;
			break;
		}
		MulticastSpawnThemedWarning(StrikePoint, FLinearColor(1.f, .32f, .08f), DuckEnemyTuning::BoulderRadius, WindupTime + BoulderFlight, EDuckVfxGroundTheme::Seismic);
		break;
	}
	case EDuckEnemyBehavior::Swarmer: WindupTime = .36f; break;
	case EDuckEnemyBehavior::TerracottaSentinel:
	{
		// The leap times itself.
		if (AttackKind == 0) break;
		WindupTime = DuckEnemyTuning::ClapWindup;
		const FVector Way = (StrikePoint - GetActorLocation()).GetSafeNormal2D();
		MulticastSpawnThemedWarning(GetCharacterMovement()->GetActorFeetLocation() + Way * DuckEnemyTuning::ClapAhead, FLinearColor(.18f, .96f, .58f),
			DuckEnemyTuning::ClapRadius, WindupTime, EDuckVfxGroundTheme::Seismic);
		Cry(TEXT("SFX_BoulderHeave"), GetActorLocation(), .6f, 1.25f);
		break;
	}
	case EDuckEnemyBehavior::StormTengu:
		// So does the dive.
		if (AttackKind == 0) break;
		WindupTime = DuckEnemyTuning::ThunderWindup;
		Cry(TEXT("SFX_TenguScreech"), GetActorLocation(), .95f);
		break;
	case EDuckEnemyBehavior::Spitter:
	{
		WindupTime = .45f;
		// Solve for travel time after the windup. Never home after showing the line.
		const FVector Velocity = DuckEnemyTuning::WalkVelocity(*Target);
		const FVector Start = GetActorLocation() + FVector(0, 0, 55);
		const FVector Offset = DuckEnemyTuning::DuckChest(StrikePoint) + Velocity * WindupTime - Start;
		const double A = FMath::Square(DuckEnemyTuning::SpitterSpeed) - Velocity.SizeSquared();
		const double B = FVector::DotProduct(Offset, Velocity);
		const double Travel = (B + FMath::Sqrt(B * B + A * Offset.SizeSquared())) / A;
		StrikePoint += Velocity * (WindupTime + Travel);
		MulticastSpawnBeam(Start, DuckEnemyTuning::DuckChest(StrikePoint), EnemyData->AccentColor, 6.f, WindupTime);
		break;
	}
	case EDuckEnemyBehavior::LanternWraith: WindupTime = .56f; break;
	case EDuckEnemyBehavior::EmberJackal:
	{
		const FLinearColor Heat = EncounterStage == 2 ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) : EnemyData->AccentColor;
		if (AttackKind == 1)
		{
			// Two lines show how wide the embers will fly.
			WindupTime = .36f;
			const FVector Mouth = GetActorLocation() + FVector(0.f, 0.f, 8.f);
			const FVector Aim = (DuckEnemyTuning::DuckChest(StrikePoint) - Mouth).GetSafeNormal() * DuckEnemyTuning::EmberReach;
			for (const float Side : {-1.f, 1.f})
			{
				MulticastSpawnBeam(Mouth, Mouth + Aim.RotateAngleAxis(Side * DuckEnemyTuning::EmberArc, FVector::UpVector), Heat, 20.f, WindupTime);
			}
			break;
		}
		WindupTime = DuckEnemyTuning::JackalWindup;
		// Quiet and flat. The dust, flash and sound all belong to the landing.
		MulticastSpawnThemedWarning(StrikePoint, Heat, DuckEnemyTuning::JackalRadius, WindupTime + DuckEnemyTuning::JackalFlight + .06f,
			EncounterStage == 2 ? EDuckVfxGroundTheme::Frost : EDuckVfxGroundTheme::Seismic);
		break;
	}
	default: break;
	}
	if (WindupTime > 0.f)
	{
		WindupTarget = Target;
		if (EnemyData->BehaviorType != EDuckEnemyBehavior::CinderPuffer) GetCharacterMovement()->StopMovementImmediately();
		if (EnemyData->BehaviorType != EDuckEnemyBehavior::BellKeeper) SetActorRotation((StrikePoint - GetActorLocation()).GetSafeNormal2D().Rotation());
		if (bBall) return;
		const bool bThrow = AttackKind == 1 && EnemyData->BehaviorType != EDuckEnemyBehavior::EmberJackal && EnemyData->BehaviorType != EDuckEnemyBehavior::TerracottaSentinel;
		MulticastPlayAnimAction(bThrow ? EDuckAnimAction::EnemyThrowWindup : EDuckAnimAction::EnemyTelegraph, WindupTime, EnemyData->AccentColor);
		return;
	}
	ReleaseAttack(Target, StrikePoint);
}

bool ADuckEnemyCharacter::IsFlyer() const
{
	return !bIsBoss && EnemyData && (EnemyData->BehaviorType == EDuckEnemyBehavior::Spitter || EnemyData->BehaviorType == EDuckEnemyBehavior::StormTengu);
}

bool ADuckEnemyCharacter::IsAirborne() const
{
	const auto* Move = GetCharacterMovement();
	return IsFlyer() || Move->IsFalling() || Move->IsFlying();
}

void ADuckEnemyCharacter::ApplyEffectiveMoveSpeed(float BaseMoveSpeed)
{
	// A slow landing mid-rush takes effect once the rush ends.
	if (bRushing) return;
	Super::ApplyEffectiveMoveSpeed(BaseMoveSpeed);
	GetCharacterMovement()->MaxFlySpeed = BaseMoveSpeed;
}

void ADuckEnemyCharacter::TickHover(float DeltaTime)
{
	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->MovementMode != MOVE_Flying)
	{
		// Knockback switches to falling. Let it carry the creature for a moment before the wings catch it.
		KnockbackTime += DeltaTime;
		if (Move->MovementMode == MOVE_Falling && KnockbackTime < .38f) return;
		Move->SetMovementMode(MOVE_Flying);
		Move->BrakingDecelerationFlying = 1900.f;
	}
	KnockbackTime = 0.f;
	if (bRushing) return;
	// Hang at the height of the target before the second dash.
	if (bTenguSlash)
	{
		Move->Velocity = FVector::ZeroVector;
		return;
	}

	const FVector Here = GetActorLocation();
	HoverProbeIn -= DeltaTime;
	if (HoverProbeIn <= 0.f)
	{
		HoverProbeIn = .07f;
		const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
		FHitResult Below, Ahead;
		const bool bBelow = GetWorld()->LineTraceSingleByObjectType(Below, Here, Here - FVector(0.f, 0.f, 1600.f), Scenery);
		// Start climbing before a slope arrives.
		FVector Next = Here + GetVelocity().GetClampedToMaxSize2D(600.f) * FVector(.35f, .35f, 0.f);
		// Below a cliff with a player on top: look over its edge, unless there is a roof above.
		float Highest = 0.f;
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			if (!It->IsDead() && FVector::Dist2D(It->GetActorLocation(), Here) < 3500.) Highest = FMath::Max(Highest, float(It->GetActorLocation().Z - Here.Z));
		}
		float Look = 0.f;
		if (Highest > 150.f)
		{
			if (FVector::DistSquared2D(Next, Here) < FMath::Square(150.)) Next = Here + GetLastMovementInputVector().GetSafeNormal2D() * 150.f;
			Look = FMath::Min(Highest + 200.f, 900.f);
			FHitResult Roof;
			if (GetWorld()->LineTraceSingleByObjectType(Roof, Here, Here + FVector(0.f, 0.f, Look + 100.f), Scenery)) Look = 0.f;
		}
		const bool bAhead = GetWorld()->LineTraceSingleByObjectType(Ahead, Next + FVector(0.f, 0.f, Look), Next - FVector(0.f, 0.f, 1600.f), Scenery);
		// The island's underside slopes far down past its rim. Never follow that.
		const bool bLandBelow = bBelow && Below.ImpactPoint.Z >= ADuckWorldBuilder::MinLandZ;
		bOverVoid = !bLandBelow;
		if (bLandBelow) HoverGroundZ = bAhead ? FMath::Max(Below.ImpactPoint.Z, Ahead.ImpactPoint.Z) : Below.ImpactPoint.Z;
		bHasHoverGround |= bLandBelow;
	}
	if (!bHasHoverGround) return;

	const float Feet = EnemyData->BehaviorType == EDuckEnemyBehavior::Spitter ? DuckEnemyTuning::SpitterHover : DuckEnemyTuning::TenguHover;
	const float Goal = HoverGroundZ + Feet + GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Move->Velocity.Z = FMath::FInterpTo(Move->Velocity.Z, FMath::Clamp((Goal - Here.Z) * 4.5f, -420., 560.), DeltaTime, 11.f);
}

void ADuckEnemyCharacter::BeginRush(const FVector& Velocity, float Duration)
{
	bRushing = true;
	RushVelocity = Velocity;
	RushTime = Duration;
	RushStallTime = 0.f;
	bRushStarted = false;
	RushLastLocation = GetActorLocation();
	RushHits.Reset();
	// Bowl through the pack and the player instead of stopping against them.
	// Overlap, not Ignore: melee and area attacks find their targets by overlapping this channel.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = Move->MaxFlySpeed = Velocity.Size() * 1.02f;
	Move->MaxAcceleration = 60000.f;
	Move->Velocity = Velocity;
}

void ADuckEnemyCharacter::TickRush(float DeltaTime)
{
	if (!AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned)) HitPlayersInRush();

	const FVector Here = GetActorLocation();
	const float Covered = FVector::Dist(Here, RushLastLocation);
	RushLastLocation = Here;
	if (bRushStarted) RushTime -= DeltaTime;
	const bool bStalled = !bRushStarted ? false : RushHits.IsEmpty() ? Covered < RushVelocity.Size() * DeltaTime * .3f : Covered < RushVelocity.Size() * DeltaTime * .1f;
	// Movement has not run yet on the first tick, and a frame hitch must not count as running into a wall.
	RushStallTime = bStalled ? RushStallTime + FMath::Min(DeltaTime, .04f) : 0.f;
	bRushStarted = true;
	const bool bBlocked = RushStallTime > .1f;
	// Pull out of a dive that has gone over the rim and below the island.
	const bool bBelowIsland = IsFlyer() && Here.Z < ADuckWorldBuilder::MinLandZ;
	if (RushTime <= 0.f || bBlocked || bBelowIsland || AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		EndRush(bBlocked);
		return;
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	if (Move->IsFalling())
	{
		Move->Velocity.X = RushVelocity.X;
		Move->Velocity.Y = RushVelocity.Y;
	}
	else
	{
		Move->Velocity = RushVelocity;
	}
	AddMovementInput(RushVelocity.GetSafeNormal(), 1.f, true);
}

void ADuckEnemyCharacter::HitPlayersInRush()
{
	const bool bDive = EnemyData->BehaviorType == EDuckEnemyBehavior::StormTengu;
	const float Size = GetActorScale3D().X;
	const FVector Here = GetActorLocation();
	const FVector Forward = RushVelocity.GetSafeNormal2D();
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		if (Player->IsDead() || RushHits.Contains(Player)) continue;
		if (bDive)
		{
			if (!Player->IsBodyTouchedBy(RushLastLocation, Here, DuckEnemyTuning::TenguContactRadius * Size)) continue;
		}
		else
		{
			// The bull's visible chest and horns, from its back legs to just past its nose.
			const FVector Offset = Player->GetActorLocation() - Here;
			const float Ahead = FVector::DotProduct(Offset, Forward);
			const float Side = FMath::Abs(FVector::DotProduct(Offset, FVector::CrossProduct(FVector::UpVector, Forward)));
			if (Ahead < -60.f * Size || Ahead > 118.f * Size + 34.f || Side > 78.f * Size + 34.f || FMath::Abs(Offset.Z) > 92.f * Size + 80.f) continue;
		}
		if (GetWorld()->LineTraceTestByObjectType(Here, Player->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;

		RushHits.Add(Player);
		if (bDive)
		{
			const FLinearColor VoltaicCol(0.25f, 0.88f, 1.0f, 1.f);
			MulticastSpawnSlashArc(Player->GetActorLocation(), Forward.Rotation(), VoltaicCol, 170.f, 0.26f, FMath::RandBool());
			AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.3f, DuckTags::Damage_Lightning, 0.f, this, nullptr);
			Player->LaunchCharacter(Forward * 520.f + FVector(0.f, 0.f, 220.f), false, false);
		}
		else
		{
			MulticastSpawnNiagara(Player->GetActorLocation(), Forward.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_ShockwaveBurst.NS_ShockwaveBurst")), 1.15f);
			AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.55f, DuckTags::Damage_Physical, 0.f, this, nullptr);
			Player->LaunchCharacter(Forward * 800.f + FVector(0.f, 0.f, 320.f), false, false);
		}
	}
}

void ADuckEnemyCharacter::EndRush(bool bBlocked)
{
	bRushing = false;
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxAcceleration = GetDefault<ADuckEnemyCharacter>()->GetCharacterMovement()->MaxAcceleration;
	ApplyEffectiveMoveSpeed(AttributeSet->GetMoveSpeed());
	if (EnemyData->BehaviorType == EDuckEnemyBehavior::StormTengu)
	{
		if (bTenguFollowUp && AimTenguSlash()) return;
		// Glide on while TickHover lifts it back up.
		Move->Velocity = bBlocked ? FVector::ZeroVector : RushVelocity.GetSafeNormal2D() * 780.f;
		RecoveryTime = .62f;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, .3f, EnemyData->AccentColor);
		return;
	}
	// Brake hard: no harmless slide after the dangerous part is over.
	Move->Velocity = Move->Velocity * .2f;
	RecoveryTime = bBlocked ? 1.1f : .62f;
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, .4f, EnemyData->AccentColor);
	MulticastSpawnNiagara(Move->GetActorFeetLocation() + RushVelocity.GetSafeNormal2D() * 90.f, GetActorRotation(),
		FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), bBlocked ? 3.f : 2.f);
}

namespace DuckEnemyTuning
{
	double ServerNow(UWorld* World)
	{
		const AGameStateBase* State = World->GetGameState();
		return State ? State->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	}

	bool ProbeSoil(UWorld* World, const FVector& Point, FHitResult& Hit)
	{
		return World->LineTraceSingleByObjectType(Hit, Point + FVector::UpVector * 100.f,
			Point - FVector::UpVector * 380.f, FCollisionObjectQueryParams(ECC_WorldStatic)) && !Hit.bStartPenetrating;
	}
}

bool ADuckEnemyCharacter::CanBurrowTo(const FVector& TargetLocation, FVector& OutGoal) const
{
	const UCharacterMovementComponent* Movement = GetCharacterMovement();
	FHitResult Soil;
	if (!Movement->IsMovingOnGround() || !DuckEnemyTuning::ProbeSoil(GetWorld(), TargetLocation, Soil) ||
		!Movement->IsWalkable(Soil)) return false;

	const FVector Entry = Movement->GetActorFeetLocation();
	OutGoal = Soil.ImpactPoint;
	// Reject gaps and cliffs. The wake needs a continuous strip of land.
	const int32 Steps = FMath::CeilToInt(FVector::Dist2D(Entry, OutGoal) / 115.);
	for (int32 I = 1; I < Steps; ++I)
	{
		const FVector Sample = FMath::Lerp(Entry, OutGoal, float(I) / Steps);
		if (!DuckEnemyTuning::ProbeSoil(GetWorld(), Sample, Soil) ||
			FMath::Abs(Soil.ImpactPoint.Z - Sample.Z) > 120.) return false;
	}
	return true;
}

bool ADuckEnemyCharacter::BeginBurrow(const FVector& TargetLocation)
{
	FVector Goal;
	if (!CanBurrowTo(TargetLocation, Goal)) return false;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const FVector Entry = Movement->GetActorFeetLocation();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	AbilitySystemComponent->AddLooseGameplayTag(DuckTags::State_Invulnerable);
	BurrowGoal = Goal;
	BurrowEndTime = DuckEnemyTuning::ServerNow(GetWorld()) + DuckEnemyTuning::BurrowDuration;
	OnRep_Burrow();
	ForceNetUpdate();
	Cry(TEXT("SFX_BorerDig"), Entry, .85f);
	MulticastSpawnNiagara(Entry, GetActorRotation(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"), 2.1f);
	return true;
}

void ADuckEnemyCharacter::OnRep_Burrow()
{
	// Hiding a collisionless actor can drop its network relevancy. Hide just its rig.
	StylizedRigRoot->SetHiddenInGame(IsBurrowed(), true);
	if (!IsDead()) SetActorEnableCollision(!IsBurrowed());
	if (BurrowWarning.IsValid()) BurrowWarning->Destroy();
	if (BurrowRocks) BurrowRocks->ClearInstances();
	BurrowSoil.Reset();
	if (!IsBurrowed() || GetNetMode() == NM_DedicatedServer) return;

	// Sample the path once. Chunks lift in sequence and fall back into the trench.
	if (!BurrowRocks)
	{
		BurrowRocks = NewObject<UInstancedStaticMeshComponent>(this);
		BurrowRocks->SetupAttachment(GetRootComponent());
		BurrowRocks->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BurrowRocks->SetCanEverAffectNavigation(false);
		BurrowRocks->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock")));
		BurrowRocks->RegisterComponent();
	}
	const FVector Entry = GetCharacterMovement()->GetActorFeetLocation();
	const int32 Count = FMath::Clamp(FMath::CeilToInt(FVector::Dist2D(Entry, BurrowGoal) / 42.), 6, 36);
	for (int32 I = 0; I < Count; ++I)
	{
		FHitResult Soil;
		const FVector Point = FMath::Lerp(Entry, BurrowGoal, float(I) / Count);
		if (!DuckEnemyTuning::ProbeSoil(GetWorld(), Point, Soil)) continue;
		BurrowSoil.Add(Soil.ImpactPoint);
		BurrowRocks->AddInstance(FTransform(Soil.ImpactPoint - FVector::UpVector * 80.f), true);
	}

	TrailDelay = 0.f;
	const float Remaining = FMath::Clamp(float(BurrowEndTime - DuckEnemyTuning::ServerNow(GetWorld())), .05f, DuckEnemyTuning::BurrowDuration);
	BurrowWarning = ADuckVfxBurst::SpawnBurst(GetWorld(), BurrowGoal, FLinearColor(1.f,.26f,.035f),
		DuckEnemyTuning::BurrowRadius, DuckEnemyTuning::BurrowRadius, Remaining, EDuckVfxShape::GroundWarning, EDuckVfxGroundTheme::Seismic);
	if (BurrowWarning.IsValid()) BurrowWarning->SetOwner(this);
}

void ADuckEnemyCharacter::TickBurrow(float DeltaTime)
{
	const float Remaining = float(BurrowEndTime - DuckEnemyTuning::ServerNow(GetWorld()));
	if (HasAuthority())
	{
		const bool bInterrupted = AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned);
		if (bInterrupted || Remaining <= 0.f)
		{
			FinishBurrow(!bInterrupted);
			return;
		}
	}

	// Local ground pulses follow the replicated destination without per-frame RPCs.
	if (BurrowRocks && BurrowRocks->GetStaticMesh())
	{
		const FBoxSphereBounds Bounds = BurrowRocks->GetStaticMesh()->GetBounds();
		const FVector Side = FVector::CrossProduct(FVector::UpVector, GetActorForwardVector());
		const float Progress = 1.f - Remaining / DuckEnemyTuning::BurrowDuration;
		for (int32 I = 0; I < BurrowSoil.Num(); ++I)
		{
			const float Age = FMath::Clamp((Progress - .76f * I / BurrowSoil.Num()) / .24f, 0.f, 1.f);
			const float Arc = 4.f * Age * (1.f - Age);
			const float Sign = I % 2 ? -1.f : 1.f;
			const FVector Center = BurrowSoil[I] + Side * Sign * (8.f + Age * 58.f)
				+ FVector::UpVector * (Arc * (64.f + 9.f * (I % 4)) - 32.f);
			const float Scale = (16.f + 4.f * (I % 3)) / FMath::Max(1., Bounds.BoxExtent.GetMax());
			FTransform Chunk(FRotator(Age * 160.f, I * 73.f, Sign * Age * 90.f), Center, FVector(Scale));
			Chunk.AddToTranslation(-Chunk.TransformVector(Bounds.Origin));
			BurrowRocks->UpdateInstanceTransform(I, Chunk, true, I == BurrowSoil.Num() - 1, true);
		}
	}
	TrailDelay -= DeltaTime;
	if (GetNetMode() == NM_DedicatedServer || TrailDelay > 0.f || Remaining <= 0.f) return;
	TrailDelay = .095f;
	const float Alpha = FMath::Clamp(1.f - Remaining / DuckEnemyTuning::BurrowDuration, 0.f, 1.f);
	const FVector Entry = GetCharacterMovement()->GetActorFeetLocation();
	const FVector Wake = FMath::Lerp(Entry, BurrowGoal, FMath::SmoothStep(0.f, .94f, Alpha));
	FHitResult Soil;
	if (!DuckEnemyTuning::ProbeSoil(GetWorld(), Wake, Soil)) return;
	ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"),
		Soil.ImpactPoint, GetActorRotation(), FVector(1.45f + Alpha));
	ADuckVfxBurst::SpawnBurst(GetWorld(), Soil.ImpactPoint, FLinearColor(1.f,.48f,.08f),
		14.f, 45.f + 42.f * Alpha, .24f, EDuckVfxShape::ShockwaveRing);
}

bool ADuckEnemyCharacter::FindBurrowExit(FVector& OutCenter) const
{
	// A player may still be standing on the mark. Surface beside them instead.
	const UCapsuleComponent* Capsule = GetCapsuleComponent();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FCollisionShape Body = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), HalfHeight);
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(BorerExit), false, this);
	for (int32 I = 0; I <= 8; ++I)
	{
		const FVector Offset = I == 0 ? FVector::ZeroVector :
			-GetActorForwardVector().RotateAngleAxis((I - 1) * 45.f, FVector::UpVector) * 132.f;
		FHitResult Soil;
		if (!DuckEnemyTuning::ProbeSoil(GetWorld(), BurrowGoal + Offset, Soil) ||
			!GetCharacterMovement()->IsWalkable(Soil) || FMath::Abs(Soil.ImpactPoint.Z - BurrowGoal.Z) > 80.) continue;
		const FVector Center = Soil.ImpactPoint + FVector::UpVector * (HalfHeight + 20.f);
		if (!GetWorld()->OverlapBlockingTestByChannel(Center, FQuat::Identity, ECC_Pawn, Body, Params) &&
			!GetWorld()->LineTraceTestByObjectType(BurrowGoal + FVector::UpVector * 58.f, Center, FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			OutCenter = Center;
			return true;
		}
	}
	return false;
}

void ADuckEnemyCharacter::FinishBurrow(bool bErupt)
{
	BurrowEndTime = 0.;
	AbilitySystemComponent->RemoveLooseGameplayTag(DuckTags::State_Invulnerable);
	FVector Exit;
	if (bErupt && FindBurrowExit(Exit))
	{
		SetActorLocation(Exit, false, nullptr, ETeleportType::TeleportPhysics);
	}
	OnRep_Burrow();
	ForceNetUpdate();
	if (IsDead()) return;
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	RecoveryTime = 1.1f;
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, EnemyData->AccentColor);
	if (!bErupt) return;

	// Even when the exit is crowded, the damage always matches the original warning.
	const FVector Contact = BurrowGoal + FVector::UpVector * 6.f;
	MulticastSpawnVfx(Contact, EnemyData->AccentColor, 32.f, DuckEnemyTuning::BurrowRadius, .38f, EDuckVfxShape::ImpactWave);
	// Soil and stones, no fire
	MulticastSpawnColoredNiagara(Contact + FVector(0.f, 0.f, 30.f), GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst")), 1.5f, FLinearColor(.50f, .33f, .18f));
	MulticastSpawnNiagara(Contact, GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), 3.4f);
	Cry(TEXT("SFX_BorerErupt"), Contact, 1.f);
	TSet<AActor*> Struck;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		const FVector Offset = Player->GetCharacterMovement()->GetActorFeetLocation() - BurrowGoal;
		if (Player->IsDead() || Offset.Size2D() > DuckEnemyTuning::BurrowRadius || FMath::Abs(Offset.Z) > 85.) continue;
		if (GetWorld()->LineTraceTestByObjectType(Contact + FVector::UpVector * 52.f,
			Player->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		Struck.Add(Player);
		AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.25f, DuckTags::Damage_Physical, 0.f, this, nullptr);
	}
	ThrowRubbleRing(Struck);
}

void ADuckEnemyCharacter::ThrowRubbleRing(const TSet<AActor*>& Spared)
{
	// One stone always heads for the nearest player. Whoever the eruption hit is spared the ring.
	const FVector Here = GetActorLocation();
	FVector Forward = GetActorForwardVector().GetSafeNormal2D();
	double Nearest = MAX_dbl;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		const FVector Offset = It->GetActorLocation() - Here;
		if (It->IsDead() || Offset.SizeSquared2D() >= Nearest || Offset.SizeSquared2D() < 1.) continue;
		Nearest = Offset.SizeSquared2D();
		Forward = Offset.GetSafeNormal2D();
	}
	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 I = 0; I < DuckEnemyTuning::RubbleShots; ++I)
	{
		const FVector Out = Forward.RotateAngleAxis(I * 360.f / DuckEnemyTuning::RubbleShots, FVector::UpVector);
		auto* Stone = GetWorld()->SpawnActor<ADuckProjectile>(Feet + Out * 62.f + FVector(0.f, 0.f, 58.f), Out.Rotation(), Params);
		if (!Stone) continue;
		Stone->ConfigureProjectile(this, 0.f, .8f, DuckEnemyTuning::RubbleSpeed, FLinearColor(1.f, .42f, .08f), false, DuckTags::Damage_Physical, 0.f);
		Stone->ConfigureBossTrajectory(EDuckProjectileStyle::Rubble, 1.35f, 0.f, 0.f, 0.f, 15.f);
		Stone->bHugGround = true;
		Stone->SetLifeSpan(DuckEnemyTuning::RubbleReach / DuckEnemyTuning::RubbleSpeed);
		for (AActor* Player : Spared) Stone->AddIgnoredAlreadyHitActor(Player);
	}
}

void ADuckEnemyCharacter::SpitAcid()
{
	// The pool marks its place while the glob is in the air. The glob itself is only for show.
	RecoveryTime = .7f;
	const FVector Mouth = GetActorLocation() + GetActorForwardVector() * 58.f + FVector(0.f, 0.f, 46.f);
	FHitResult Ground;
	if (!GetWorld()->LineTraceSingleByObjectType(Ground, StrikePoint + FVector(0.f, 0.f, 60.f), StrikePoint - FVector(0.f, 0.f, 700.f),
		FCollisionObjectQueryParams(ECC_WorldStatic)) || Ground.ImpactPoint.Z < ADuckWorldBuilder::MinLandZ) return;
	const FVector Path = Ground.ImpactPoint - Mouth;
	const float Flight = FMath::Clamp(Path.Size2D() / DuckEnemyTuning::AcidSpeed, .54f, .86f);
	const FTransform Place(Ground.ImpactPoint);
	if (auto* Pool = GetWorld()->SpawnActorDeferred<ADuckHazardZone>(ADuckHazardZone::StaticClass(), Place, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn))
	{
		Pool->VisualStyle = EDuckHazardVisualStyle::AcidPool;
		Pool->ConfigureHazard(this, DuckEnemyTuning::AcidRadius, Flight, DuckEnemyTuning::AcidSeconds, AttributeSet->GetAttackPower(), true, false, DuckEnemyTuning::AcidGreen, DuckTags::Damage_Arcane);
		Pool->TickDamageRatio = .3f;
		Pool->BlastSound = TEXT("/Game/Duck/Audio/SFX_AcidSplash.SFX_AcidSplash");
		Pool->BlastVolume = .9f;
		Pool->FinishSpawning(Place);
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (auto* Glob = GetWorld()->SpawnActor<ADuckProjectile>(Mouth, Path.Rotation(), Params))
	{
		Glob->ConfigureProjectile(this, 0.f, 0.f, 1000.f, DuckEnemyTuning::AcidGreen, false, DuckTags::Damage_Arcane, 0.f);
		Glob->ConfigureBossTrajectory(EDuckProjectileStyle::Acid, 1.45f);
		Glob->ConfigureLob(Ground.ImpactPoint, Flight);
	}
	MulticastSpawnColoredNiagara(Mouth, GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), 1.5f, DuckEnemyTuning::AcidGreen);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyThrowRelease, RecoveryTime, EnemyData->AccentColor);
	StrikePulse(DuckEnemyTuning::AcidGreen, nullptr);
}

void ADuckEnemyCharacter::OnRep_Ball()
{
	StylizedRigRoot->SetHiddenInGame(bBall || IsBurrowed(), true);
	if (GetNetMode() == NM_DedicatedServer) return;
	if (!BallBody)
	{
		if (!bBall) return;
		BallBody = NewObject<UStaticMeshComponent>(this);
		BallBody->SetupAttachment(GetRootComponent());
		BallBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BallBody->SetCanEverAffectNavigation(false);
		BallBody->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_Borer_Ball.SM_Borer_Ball")));
		BallBody->RegisterComponent();
		// So a hit flashes on the ball as well
		for (int32 Slot = 0; Slot < BallBody->GetNumMaterials(); ++Slot)
		{
			if (auto* Paint = BallBody->CreateDynamicMaterialInstance(Slot)) CustomMeshMIDs.AddUnique(Paint);
		}
	}
	BallBody->SetVisibility(bBall);
	BallAge = 0.f;
	if (bBall) SpinBall(0.f);
}

void ADuckEnemyCharacter::SpinBall(float DeltaTime)
{
	if (!BallBody) return;
	BallAge += DeltaTime;
	// Faster and faster on the spot, then at a steady pace through the air
	BallTurn = FMath::Fmod(BallTurn + DeltaTime * FMath::Min(1080.f, 260.f + 1900.f * BallAge), 360.f);
	constexpr float Middle = 50.f;
	const float Size = FMath::Lerp(.55f, 1.f, FMath::Min(1.f, BallAge / .14f));
	const FQuat Turn = FRotator(-BallTurn, 0.f, 0.f).Quaternion();
	const FVector Core(0.f, 0.f, Middle - GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight());
	BallBody->SetRelativeTransform(FTransform(Turn, Core - Turn.RotateVector(FVector(0.f, 0.f, Middle * Size)), FVector(Size)));
}

void ADuckEnemyCharacter::Hop()
{
	auto* Target = Cast<ADuckPlayerCharacter>(HopTarget.Get());
	if (!Target || Target->IsDead())
	{
		Target = nullptr;
		double Nearest = FMath::Square(2000.);
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			const double Gap = FVector::DistSquared2D(It->GetActorLocation(), GetActorLocation());
			if (It->IsDead() || Gap >= Nearest) continue;
			Nearest = Gap;
			Target = *It;
		}
		HopTarget = Target;
	}
	if (!Target)
	{
		Uncurl();
		return;
	}

	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
	FVector Way = (Target->GetActorLocation() + DuckEnemyTuning::WalkVelocity(*Target) * (DuckEnemyTuning::BallFlight * .8f) - Feet) * FVector(1., 1., 0.);
	Way = Way.GetClampedToMaxSize(DuckEnemyTuning::BallReach);
	// The early hops bounce off to one side. The last one goes straight for the player.
	const float Swing = HopsLeft > 1 ? FMath::FRandRange(16.f, 40.f) * (FMath::RandBool() ? 1.f : -1.f) : 0.f;
	const FVector Aside = (Way.Size() < 260. ? GetActorForwardVector().GetSafeNormal2D() * 260. : Way).RotateAngleAxis(Swing, FVector::UpVector);
	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
	FVector Spot = Feet;
	const FVector Over(0., 0., DuckEnemyTuning::BallArch);
	for (const FVector& Try : {HopsLeft > 1 ? Aside : Way, Way, Way * .5})
	{
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByObjectType(Floor, Feet + Try + FVector(0., 0., 320.), Feet + Try - FVector(0., 0., 520.), Scenery) || Floor.bStartPenetrating ||
			Floor.ImpactPoint.Z < ADuckWorldBuilder::MinLandZ || !GetCharacterMovement()->IsWalkable(Floor) ||
			GetWorld()->LineTraceTestByObjectType(Feet + Over, Floor.ImpactPoint + Over, Scenery)) continue;
		Spot = Floor.ImpactPoint;
		break;
	}
	StrikePoint = Spot;
	if (FVector::Dist2D(Spot, Feet) > 10.) SetActorRotation((Spot - Feet).GetSafeNormal2D().Rotation());
	MulticastSpawnThemedWarning(Spot, FLinearColor(1.f, .55f, .16f), DuckEnemyTuning::BallRadius, DuckEnemyTuning::BallFlight, EDuckVfxGroundTheme::Seismic);
	MulticastSpawnNiagara(Feet, GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), 1.6f);
	float Gravity = 1.f;
	const FVector Launch = GetSentinelLaunch(Spot, DuckEnemyTuning::BallFlight, DuckEnemyTuning::BallArch, Gravity);
	GetCharacterMovement()->GravityScale = Gravity;
	SentinelSlamCenter = Spot;
	SentinelAirTime = DuckEnemyTuning::BallFlight;
	BeginLeap(Launch);
}

void ADuckEnemyCharacter::BallLanding()
{
	RecoveryTime = 0.f;
	const FVector Contact = GetCharacterMovement()->GetActorFeetLocation() + FVector(0.f, 0.f, 6.f);
	MulticastSpawnVfx(Contact, FLinearColor(1.f, .62f, .28f), 36.f, DuckEnemyTuning::BallRadius, .32f, EDuckVfxShape::ImpactWave);
	MulticastSpawnColoredNiagara(Contact + FVector(0.f, 0.f, 20.f), GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst")), .8f, FLinearColor(.50f, .33f, .18f));
	Cry(TEXT("SFX_BorerBounce"), Contact, 1.f);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		const FVector Offset = Player->GetCharacterMovement()->GetActorFeetLocation() - Contact;
		if (Player->IsDead() || Offset.Size2D() > DuckEnemyTuning::BallRadius || FMath::Abs(Offset.Z) > 90. ||
			GetWorld()->LineTraceTestByObjectType(GetActorLocation(), Player->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, .85f, DuckTags::Damage_Physical, 0.f, this, nullptr);
		Player->LaunchCharacter(Offset.GetSafeNormal2D() * 420.f + FVector(0.f, 0.f, 230.f), false, false);
	}
	HopWait = DuckEnemyTuning::BallRest;
	if (--HopsLeft > 0) return;
	Uncurl();
	RecoveryTime = .9f;
	MulticastPlayAnimAction(EDuckAnimAction::EnemyThrowRelease, .5f, EnemyData->AccentColor);
}

void ADuckEnemyCharacter::Uncurl()
{
	bBall = false;
	HopsLeft = 0;
	HopTarget.Reset();
	OnRep_Ball();
	ForceNetUpdate();
}

FVector ADuckEnemyCharacter::GetMirrorFace() const
{
	return GetCharacterMovement()->GetActorFeetLocation() + (GetActorForwardVector() * 104.f + FVector(0.f, 0.f, 68.f)) * GetActorScale3D().X;
}

FVector ADuckEnemyCharacter::GetRayEnd(const FVector& Mirror) const
{
	const FVector End = Mirror + (DuckEnemyTuning::DuckChest(StrikePoint) - Mirror).GetSafeNormal() * DuckEnemyTuning::RayReach;
	FHitResult Wall;
	return GetWorld()->LineTraceSingleByObjectType(Wall, Mirror, End, FCollisionObjectQueryParams(ECC_WorldStatic)) ? Wall.ImpactPoint : End;
}

void ADuckEnemyCharacter::FireMirrorRay()
{
	// One straight flash of light. The shell opens afterwards, like after the splinters.
	RecoveryTime = DuckEnemyTuning::RayRecovery;
	const bool bIce = EncounterStage == 2;
	const FLinearColor Light = bIce ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) : FLinearColor(.45f, .92f, 1.f);
	const FVector Mirror = GetMirrorFace(), End = GetRayEnd(Mirror);
	MulticastSpawnBeam(Mirror, End, Light * 5.f, 78.f, .34f);
	MulticastSpawnBeam(Mirror, End, FLinearColor(9.f, 9.f, 8.f), 34.f, .42f);
	MulticastSpawnColoredNiagara(End, (Mirror - End).Rotation(), FName(TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst")), .9f, Light);
	MulticastSpawnColoredNiagara(Mirror, GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.5f, Light);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, Light);
	StrikePulse(Light, TEXT("SFX_MirrorRay"), 1.f);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() || !It->IsBodyTouchedBy(Mirror, End, DuckEnemyTuning::RayWidth)) continue;
		AbilitySystemComponent->ApplyDamageToTarget(*It, 0.f, 1.35f, bIce ? DuckTags::Damage_Frost : DuckTags::Damage_Arcane, 0.f, this, nullptr);
	}
}

void ADuckEnemyCharacter::ClapShields()
{
	RecoveryTime = .6f;
	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation(), Ahead = GetActorForwardVector().GetSafeNormal2D();
	const FVector Center = Feet + Ahead * DuckEnemyTuning::ClapAhead;
	const FLinearColor Jade(.18f, .96f, .58f);
	// Both shields come around and meet in front of it.
	for (const float Side : {-1.f, 1.f})
	{
		MulticastSpawnSlashArc(GetActorLocation() + Ahead * 110.f, Ahead.Rotation(), Jade, 250.f, .26f, Side < 0.f);
	}
	MulticastSpawnVfx(Center, Jade, 30.f, DuckEnemyTuning::ClapRadius, .3f, EDuckVfxShape::ImpactWave);
	MulticastSpawnColoredNiagara(Center + FVector(0.f, 0.f, 90.f), Ahead.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst")), 1.1f, Jade);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, Jade);
	StrikePulse(Jade, TEXT("SFX_ShieldClap"), 1.f);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		const FVector Offset = Player->GetCharacterMovement()->GetActorFeetLocation() - Center;
		if (Player->IsDead() || Offset.Size2D() > DuckEnemyTuning::ClapRadius || FMath::Abs(Offset.Z) > 190. ||
			GetWorld()->LineTraceTestByObjectType(GetActorLocation(), Player->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.2f, DuckTags::Damage_Physical, 0.f, this, nullptr);
		Player->LaunchCharacter(Ahead * 780.f + FVector(0.f, 0.f, 260.f), false, false);
	}
}

void ADuckEnemyCharacter::CallThunder()
{
	// A row of lightning that runs along the ground, through the player and on. Step out of the line.
	RecoveryTime = .6f;
	const FVector Here = GetActorLocation();
	const FVector Way = (StrikePoint - Here) * FVector(1., 1., 0.), Ahead = Way.GetSafeNormal();
	const FLinearColor Voltaic(.25f, .88f, 1.f);
	// One of them is right where the player stood.
	const int32 Before = FMath::Clamp(FMath::FloorToInt32(Way.Size() / DuckEnemyTuning::ThunderGap), 0, DuckEnemyTuning::ThunderBolts - 3);
	const double First = Way.Size() - Before * DuckEnemyTuning::ThunderGap;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (int32 I = 0; I < DuckEnemyTuning::ThunderBolts; ++I)
	{
		FVector Spot = Here + Ahead * (First + I * DuckEnemyTuning::ThunderGap);
		Spot.Z = FMath::Max(Here.Z, StrikePoint.Z);
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByObjectType(Floor, Spot, Spot - FVector(0., 0., 1100.), FCollisionObjectQueryParams(ECC_WorldStatic)) ||
			Floor.bStartPenetrating || Floor.ImpactNormal.Z < .6f || Floor.ImpactPoint.Z < ADuckWorldBuilder::MinLandZ) continue;
		if (auto* Bolt = GetWorld()->SpawnActor<ADuckHazardZone>(Floor.ImpactPoint, FRotator::ZeroRotator, Params))
		{
			Bolt->VisualStyle = EDuckHazardVisualStyle::SkyLightningStrike;
			Bolt->ConfigureHazard(this, DuckEnemyTuning::ThunderRadius, DuckEnemyTuning::ThunderDelay + I * DuckEnemyTuning::ThunderStagger, 0.f,
				AttributeSet->GetAttackPower() * 1.1f, true, false, Voltaic, DuckTags::Damage_Lightning);
			Bolt->BlastSound = TEXT("/Game/Duck/Audio/SFX_ThunderStrike.SFX_ThunderStrike");
			Bolt->BlastVolume = .6f;
			Bolt->BlastPitch = 1.f + .04f * (I % 3);
		}
	}
	MulticastPlayAnimAction(EDuckAnimAction::EnemyThrowRelease, RecoveryTime, Voltaic);
	StrikePulse(Voltaic, nullptr);
}

FVector ADuckEnemyCharacter::GetLeapVelocity(const FVector& Landing, float Flight, float MinRise, float MaxRise) const
{
	const FVector Delta = Landing - GetCharacterMovement()->GetActorFeetLocation();
	FVector Velocity = Delta.GetSafeNormal2D() * FMath::Min(Delta.Size2D() / Flight, 3000.);
	Velocity.Z = FMath::Clamp(Delta.Z / Flight - .5 * GetCharacterMovement()->GetGravityZ() * Flight, double(MinRise), double(MaxRise));
	return Velocity;
}

void ADuckEnemyCharacter::BeginLeap(const FVector& Velocity)
{
	bPouncing = true;
	LaunchCharacter(Velocity, true, true);
}

FVector ADuckEnemyCharacter::GetSentinelLaunch(const FVector& Landing, float Flight, float Arch, float& OutGravityScale) const
{
	OutGravityScale = 1.f;
	if (Arch <= 0.f) return GetLeapVelocity(Landing, Flight, 250.f, 1300.f);
	const FVector Delta = Landing - GetCharacterMovement()->GetActorFeetLocation();
	const double Up = Arch + FMath::Max(0., Delta.Z), Down = Up - Delta.Z;
	// The gravity with which going up and coming down take exactly this long
	const double Gravity = FMath::Square((FMath::Sqrt(2. * Up) + FMath::Sqrt(2. * Down)) / Flight);
	OutGravityScale = Gravity / FMath::Max(1., -GetWorld()->GetGravityZ());
	return FVector(Delta.X / Flight, Delta.Y / Flight, FMath::Sqrt(2. * Gravity * Up));
}

bool ADuckEnemyCharacter::AimSentinelLeap(const AActor& Target)
{
	const FVector Here = GetActorLocation();
	const FVector Walk = DuckEnemyTuning::WalkVelocity(Target);
	const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
	// What a body bumps into. The default would count every branch and leaf of a tree.
	const FCollisionQueryParams Solid(SCENE_QUERY_STAT(DuckLeap), false, this);
	// Everything solid on the way counts, also a portal or a chest, but no players and creatures.
	FCollisionResponseParams Blockers;
	Blockers.CollisionResponse.SetResponse(ECC_Pawn, ECR_Ignore);
	const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius(), HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const FCollisionShape Core = FCollisionShape::MakeSphere(Radius * .8f);
	const FCollisionShape Body = FCollisionShape::MakeCapsule(Radius * 1.06f, HalfHeight);
	// Close to the ground without its legs, or every bump would count.
	const FCollisionShape Chest = FCollisionShape::MakeCapsule(Radius * .98f, FMath::Max(Radius * .98f, HalfHeight * .65f));
	const FVector ChestUp(0., 0., HalfHeight * .25);
	const float NaturalGravity = -GetWorld()->GetGravityZ();
	const auto* Duck = Cast<ACharacter>(&Target);
	const double TargetFeet = Duck ? Duck->GetCharacterMovement()->GetActorFeetLocation().Z : Target.GetActorLocation().Z;

	auto TryLanding = [&](const FVector& Goal, float Flight, float Arch)
	{
		FHitResult Floor;
		if (!GetWorld()->LineTraceSingleByObjectType(Floor, Goal + FVector(0, 0, 260), Goal - FVector(0, 0, 520), Scenery, Solid) ||
			Floor.bStartPenetrating || !GetCharacterMovement()->IsWalkable(Floor) || Floor.ImpactPoint.Z < ADuckWorldBuilder::MinLandZ) return false;
		// Not between a trunk and a rock where it does not fit
		if (GetWorld()->OverlapAnyTestByObjectType(Floor.ImpactPoint + FVector(0, 0, HalfHeight + 25.), FQuat::Identity, Scenery, Core, Solid)) return false;

		// Follow the arc. A tree or a wall in the way would end the leap early.
		float GravityScale = 1.f;
		const FVector Velocity = GetSentinelLaunch(Floor.ImpactPoint, Flight, Arch, GravityScale);
		const FVector Gravity(0., 0., -NaturalGravity * GravityScale);
		constexpr int32 Steps = 14;
		FVector From = Here;
		for (int32 I = 1; I < Steps; ++I)
		{
			const float Time = Flight * I / Steps;
			const FVector To = Here + Velocity * Time + Gravity * (.5f * Time * Time);
			const bool bInAir = I > 2 && I < Steps - 2;
			const FVector Up = bInAir ? FVector::ZeroVector : ChestUp;
			if (GetWorld()->SweepTestByChannel(From + Up, To + Up, FQuat::Identity, ECC_Pawn, bInAir ? Body : Chest, Solid, Blockers)) return false;
			From = To;
		}
		SentinelFlight = Flight;
		SentinelArch = Arch;
		SentinelSlamCenter = Floor.ImpactPoint;
		return true;
	};

	// Where the player will be, or as far that way as there is a clear landing.
	for (const float Lead : {1.f, .5f, 0.f})
	{
		for (const DuckEnemyTuning::FArch& Arch : DuckEnemyTuning::SentinelArches)
		{
			float Flight = Arch.Flight;
			FVector Aim, Way;
			// A further landing takes longer to reach, which moves the landing again.
			for (int32 Pass = 0; Pass < 3; ++Pass)
			{
				Aim = (Target.GetActorLocation() + Walk * (Lead * (DuckEnemyTuning::SentinelWindup + Flight)) - Here) * FVector(1, 1, 0);
				// Lands just short of the player.
				Way = Aim.GetSafeNormal() * FMath::Clamp(Aim.Size() - 95., 0., double(DuckEnemyTuning::SentinelReach));
				Flight = FMath::Clamp(Way.Size() / DuckEnemyTuning::SentinelLeapSpeed, Arch.Flight, FMath::Max(Arch.Flight, DuckEnemyTuning::SentinelLongFlight));
			}
			const double Far = FMath::Min(1., Way.Size() / FMath::Max(1., FVector::Dist2D(Here, Target.GetActorLocation())));
			const double GoalZ = FMath::Lerp(Here.Z, Target.GetActorLocation().Z, Far);
			// Beside or past the player when something stands right in front of them
			for (const float Side : {0.f, 55.f, -55.f, 110.f, -110.f})
			{
				const FVector Off = (Way - Aim).RotateAngleAxis(Side, FVector::UpVector) * (Side == 0.f ? 1. : 1.9);
				const FVector Spot = Way.Size() < DuckEnemyTuning::SentinelReach - 1. ? Aim + Off : Way;
				if (TryLanding(FVector(Here.X + Spot.X, Here.Y + Spot.Y, GoalZ), Flight, Arch.Rise) &&
					(Side == 0.f || FMath::Abs(SentinelSlamCenter.Z - TargetFeet) < 250.)) return true;
			}
		}
	}
	// No way there. Up close the wave still reaches the player from here.
	SentinelFlight = DuckEnemyTuning::SentinelFlight;
	SentinelArch = 0.f;
	SentinelSlamCenter = GetCharacterMovement()->GetActorFeetLocation();
	return FVector::Dist2D(Here, Target.GetActorLocation()) < DuckEnemyTuning::SentinelRadius;
}

void ADuckEnemyCharacter::SentinelQuake()
{
	RecoveryTime = .55f;
	const FVector Center = GetCharacterMovement()->GetActorFeetLocation();
	// Stone and dust instead of the jade of the warning circle.
	const FLinearColor StoneCol(1.f, .80f, .48f, 1.f);
	MulticastSpawnVfx(Center, StoneCol, 60.f, DuckEnemyTuning::SentinelRadius, .4f, EDuckVfxShape::ImpactWave);
	MulticastSpawnColoredNiagara(Center + FVector(0.f, 0.f, 20.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst")), 2.2f, FLinearColor(.72f, .64f, .50f));
	MulticastSpawnNiagara(Center, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), 4.f);
	MulticastWorldSfx(DuckEnemyTuning::StoneImpactSfx, Center, 1.f, 1.f);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, EnemyData->AccentColor);
	StrikePulse(StoneCol, nullptr);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		// The wave hugs the ground, so anyone in the air clears it.
		if (Player->IsDead() || Player->GetCharacterMovement()->IsFalling()) continue;
		const FVector Offset = Player->GetCharacterMovement()->GetActorFeetLocation() - Center;
		if (Offset.Size2D() > DuckEnemyTuning::SentinelRadius || FMath::Abs(Offset.Z) > 70.f + Offset.Size2D() * .6f) continue;
		AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.4f, DuckTags::Damage_Physical, 0.f, this, nullptr);
		Player->LaunchCharacter(Offset.GetSafeNormal2D() * 720.f + FVector(0.f, 0.f, 290.f), false, false);
	}
}

bool ADuckEnemyCharacter::AimTenguSlash()
{
	bTenguFollowUp = false;
	if (AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned) || GetActorLocation().Z < ADuckWorldBuilder::MinLandZ) return false;
	const FVector Here = GetActorLocation();
	const ADuckPlayerCharacter* Target = nullptr;
	double Nearest = FMath::Square(1300.);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		const double Gap = FVector::DistSquared(It->GetActorLocation(), Here);
		if (It->IsDead() || Gap >= Nearest || GetWorld()->LineTraceTestByObjectType(Here, It->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
		Nearest = Gap;
		Target = *It;
	}
	if (!Target) return false;

	bTenguDiving = bTenguSlash = true;
	TenguTelegraphTimer = DuckEnemyTuning::TenguSlashWindup;
	// Not straight at the player, but a little to the left or right.
	const FVector Aim = DuckEnemyTuning::DuckChest(Target->GetActorLocation()) - Here;
	StrikePoint = Here + Aim.RotateAngleAxis(FMath::FRandRange(-DuckEnemyTuning::TenguSlashSpread, DuckEnemyTuning::TenguSlashSpread), FVector::UpVector);
	GetCharacterMovement()->StopMovementImmediately();
	SetActorRotation((StrikePoint - Here).GetSafeNormal2D().Rotation());
	const FLinearColor VoltaicCol(0.25f, 0.88f, 1.0f, 1.f);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, DuckEnemyTuning::TenguSlashWindup, VoltaicCol);
	// The line reaches as far as the dash does.
	MulticastSpawnBeam(Here, StrikePoint + (StrikePoint - Here).GetSafeNormal() * 300.f, VoltaicCol, 34.f, DuckEnemyTuning::TenguSlashWindup);
	return true;
}

void ADuckEnemyCharacter::ThrowBoulder()
{
	RecoveryTime = .8f;
	const float Size = GetActorScale3D().X;
	const FLinearColor Molten(1.f, .32f, .08f);
	const FVector Hands = GetCharacterMovement()->GetActorFeetLocation() + (GetActorForwardVector() * 58.f + FVector(0.f, 0.f, 215.f)) * Size;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (auto* Boulder = GetWorld()->SpawnActor<ADuckProjectile>(Hands, (StrikePoint - Hands).Rotation(), Params))
	{
		Boulder->ConfigureProjectile(this, 0.f, 1.35f, DuckEnemyTuning::BoulderSpeed, Molten, false, DuckTags::Damage_Physical, 0.f, 0, DuckEnemyTuning::BoulderRadius);
		Boulder->ConfigureBossTrajectory(EDuckProjectileStyle::Obsidian, 1.6f, 0.f, 0.f, 0.f, 42.f);
		Boulder->ConfigureLob(StrikePoint, BoulderFlight, FMath::Max(double(DuckEnemyTuning::BoulderArch), .13 * FVector::Dist2D(Hands, StrikePoint)));
	}
	MulticastSpawnNiagara(Hands, GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), 1.4f);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyThrowRelease, .5f, EnemyData->AccentColor);
	StrikePulse(Molten, TEXT("SFX_BoulderThrow"), 1.f);
}

void ADuckEnemyCharacter::TickVolley(float DeltaTime)
{
	// The jackal breathes out all its embers at once.
	const float Gap = EnemyData->BehaviorType == EDuckEnemyBehavior::MoonMoth ? .2f : 0.f;
	VolleyIn -= DeltaTime;
	// A slow frame may owe more than one shot.
	while (VolleyIn <= 0.f && VolleyShot < VolleySize)
	{
		FireVolleyShot();
		++VolleyShot;
		VolleyIn += Gap;
	}
	if (VolleyShot < VolleySize) return;
	VolleySize = 0;
	RecoveryTime = .5f;
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, EnemyData->AccentColor);
}

void ADuckEnemyCharacter::FireVolleyShot()
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// From -1 to 1 across the volley.
	const float Step = VolleySide * (2.f * VolleyShot / FMath::Max(1, VolleySize - 1) - 1.f);
	if (EnemyData->BehaviorType == EDuckEnemyBehavior::MoonMoth)
	{
		// Mothlings fan out, then flutter after the player until they tire or meet a wall.
		const FVector Wing = GetActorLocation() + GetActorForwardVector() * 40.f + GetActorRightVector() * (Step * 62.f) + FVector(0.f, 0.f, 26.f);
		const FRotator Out(6.f, GetActorRotation().Yaw + Step * 58.f, 0.f);
		if (auto* Mothling = GetWorld()->SpawnActor<ADuckProjectile>(Wing, Out, Params))
		{
			const float Pace = DuckEnemyTuning::MothlingPace[(VolleyShot + VolleyShift) % DuckEnemyTuning::MothlingShots];
			Mothling->ConfigureProjectile(this, 0.f, .8f, 420.f * Pace, EnemyData->AccentColor, false, DuckTags::Damage_Arcane, 0.f);
			Mothling->ConfigureBossTrajectory(EDuckProjectileStyle::Mothling, 1.f, 0.f, 150.f * Pace, 0.f, 24.f, false, VolleyTarget.Get(), DuckEnemyTuning::MothlingHoming, 3.7f / Pace, 740.f * Pace);
			Mothling->HomingHeight = -24.f;
			Mothling->SetLifeSpan(4.6f / Pace);
		}
		MulticastSpawnColoredNiagara(Wing, Out, FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), .7f, EnemyData->AccentColor);
		Cry(TEXT("SFX_MothlingCall"), Wing, .7f, .92f + VolleyShot * .12f);
		return;
	}

	// Ember Jackal: a fan of sparks, all in one breath.
	const bool bIce = EncounterStage == 2;
	const FLinearColor Heat = bIce ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) : FLinearColor(1.f, .42f, .06f);
	const FVector Mouth = GetActorLocation() + GetActorForwardVector() * 66.f + FVector(0.f, 0.f, 8.f);
	const FRotator Aim = (DuckEnemyTuning::DuckChest(StrikePoint) - Mouth).Rotation() + FRotator(0.f, Step * DuckEnemyTuning::EmberArc, 0.f);
	if (auto* Ember = GetWorld()->SpawnActor<ADuckProjectile>(Mouth, Aim, Params))
	{
		Ember->ConfigureProjectile(this, 0.f, .55f, DuckEnemyTuning::EmberSpeed, Heat, false, bIce ? DuckTags::Damage_Frost : DuckTags::Damage_Fire, 0.f);
		Ember->ConfigureBossTrajectory(EDuckProjectileStyle::Ember, 1.f, 0.f, 0.f, 0.f, 20.f, bIce);
		Ember->SetLifeSpan(DuckEnemyTuning::EmberReach / DuckEnemyTuning::EmberSpeed);
	}
	if (VolleyShot > 0) return;
	MulticastSpawnColoredNiagara(Mouth, GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.6f, Heat);
	Cry(bIce ? TEXT("SFX_FrostBreath") : TEXT("SFX_EmberBreath"), Mouth, 1.f);
}

void ADuckEnemyCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (!HasAuthority() || !bPouncing) return;
	bPouncing = false;
	SentinelAirTime = 0.f;
	GetCharacterMovement()->GravityScale = 1.f;
	RecoveryTime = .54f;
	if (IsDead() || !EnemyData || AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned)) return;

	if (EnemyData->BehaviorType == EDuckEnemyBehavior::TerracottaSentinel)
	{
		SentinelQuake();
		return;
	}
	if (bBall)
	{
		BallLanding();
		return;
	}

	// Resolve at actual contact, so colliding with a ruin interrupts a pounce.
	const FVector Contact = Hit.ImpactPoint + FVector::UpVector * 8.f;
	const bool bIcefang = EncounterStage == 2;
	MulticastSpawnVfx(Contact, bIcefang ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) : FLinearColor(1.f, .62f, .18f), 40.f, DuckEnemyTuning::JackalRadius, .38f, EDuckVfxShape::ImpactWave);
	MulticastSpawnNiagara(Contact, GetActorRotation(), bIcefang ?
		TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst") : TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst"), .6f);
	Cry(TEXT("SFX_PounceLand"), Contact, .85f, bIcefang ? 1.12f : 1.f);
	MulticastSpawnNiagara(Contact, GetActorRotation(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"), 1.4f);
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, EnemyData->AccentColor);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Victim = *It;
		if (Victim->IsDead() || FVector::Dist2D(Contact, Victim->GetActorLocation()) > DuckEnemyTuning::JackalRadius ||
			FMath::Abs(Victim->GetCharacterMovement()->GetActorFeetLocation().Z - Contact.Z) > 90.f) continue;
		if (!GetWorld()->LineTraceTestByObjectType(GetActorLocation(), Victim->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic)))
		{
			AbilitySystemComponent->ApplyDamageToTarget(Victim, 0.f, 1.18f, bIcefang ? DuckTags::Damage_Frost : DuckTags::Damage_Fire, 0.f, this, nullptr);
			if (bIcefang && Victim->GetDuckASC())
			{
				Victim->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Chilled, 1.25f, .75f);
			}
		}
	}
}

void ADuckEnemyCharacter::TickClaw(float DeltaTime)
{
	ADuckPlayerCharacter* Target = ClawTarget.Get();
	ClawTime -= DeltaTime;
	if (!Target || Target->IsDead() || ClawTime < 0.f)
	{
		ClawTarget.Reset();
		return;
	}

	const FVector Chest = DuckEnemyTuning::DuckChest(GetActorLocation());
	if (Target->IsBodyTouchedBy(Chest, Chest + ClawDirection * 115.f, 78.f) &&
		!GetWorld()->LineTraceTestByObjectType(Chest, Target->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		ClawTarget.Reset(); // One hit across the entire lunge.
		AbilitySystemComponent->ApplyDamageToTarget(Target, 0.f, 1.0f, DuckTags::Damage_Physical, 0.f, this, nullptr);
		if (EncounterStage == 2 || EliteAffix == EDuckEliteAffix::Glacial)
		{
			if (UDuckAbilitySystemComponent* TargetASC = Cast<UDuckAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Target)))
			{
				const bool bElite = EliteAffix == EDuckEliteAffix::Glacial;
				TargetASC->ApplyTimedTagEffect(DuckTags::State_Chilled, bElite ? 2.2f : .9f, bElite ? .6f : .8f);
			}
		}
	}
}

void ADuckEnemyCharacter::ReleaseAttack(AActor* Target, FVector AimPoint)
{
	const FVector MyLoc = GetActorLocation();
	const FVector TargetLoc = AimPoint;
	const FVector DirToTarget = (TargetLoc - MyLoc).GetSafeNormal();

	switch (EnemyData->BehaviorType)
	{
	case EDuckEnemyBehavior::MirrorBeetle:
	{
		if (AttackKind == 1)
		{
			FireMirrorRay();
			break;
		}
		// A fan of splinters from its open shell. It stays open for a while afterwards.
		const float Size = GetActorScale3D().X;
		const FVector Muzzle = GetCharacterMovement()->GetActorFeetLocation() + (GetActorForwardVector() * 84.f + FVector(0.f, 0.f, 84.f)) * Size;
		const FRotator Aim = (DuckEnemyTuning::DuckChest(TargetLoc) - Muzzle).Rotation();
		const FLinearColor Glass = EncounterStage == 2 ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) : EnemyData->AccentColor;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (int32 I = 0; I < DuckEnemyTuning::ShardCount; ++I)
		{
			const FRotator Way = Aim + FRotator(0.f, (I - (DuckEnemyTuning::ShardCount - 1) * .5f) * DuckEnemyTuning::ShardSpread, 0.f);
			if (auto* Shard = GetWorld()->SpawnActor<ADuckProjectile>(Muzzle, Way, Params))
			{
				Shard->ConfigureProjectile(this, 0.f, .85f, DuckEnemyTuning::ShardSpeed, Glass, false, EncounterStage == 2 ? DuckTags::Damage_Frost : DuckTags::Damage_Arcane, 0.f);
				Shard->ConfigureBossTrajectory(EDuckProjectileStyle::CrystalShard, 1.f, 0.f, 0.f, 0.f, 16.f, EncounterStage == 2);
				Shard->SetLifeSpan(EnemyData->AttackRange * 1.5f / DuckEnemyTuning::ShardSpeed);
			}
		}
		RecoveryTime = DuckEnemyTuning::ShardRecovery;
		MulticastSpawnNiagara(Muzzle, Aim, FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.4f);
		MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, Glass);
		StrikePulse(Glass, TEXT("SFX_ShardFan"), .95f);
		break;
	}
	case EDuckEnemyBehavior::BellKeeper:
		Toll();
		break;
	case EDuckEnemyBehavior::CinderPuffer:
		// It takes itself out, so nobody is paid for it.
		bOwnFuse = true;
		HandleEnemyDeath(this, this, 0.f);
		break;
	case EDuckEnemyBehavior::RiftBorer:
		if (AttackKind == 2)
		{
			HopsLeft = DuckEnemyTuning::BallHops;
			HopWait = 0.f;
			HopTarget = Target;
		}
		else if (AttackKind == 1 || !BeginBurrow(Target->GetActorLocation())) SpitAcid();
		break;
	case EDuckEnemyBehavior::EmberJackal:
		if (AttackKind == 1)
		{
			VolleySize = DuckEnemyTuning::EmberShots;
			VolleyShot = 0;
			VolleyIn = 0.f;
			VolleySide = FMath::RandBool() ? 1.f : -1.f;
			break;
		}
		{
			// Flat and very fast, so it also falls faster.
			float Gravity = 1.f;
			const FVector Launch = GetSentinelLaunch(StrikePoint - FVector(0.f, 0.f, Target->GetSimpleCollisionHalfHeight()), DuckEnemyTuning::JackalFlight, DuckEnemyTuning::JackalArch, Gravity);
			GetCharacterMovement()->GravityScale = Gravity;
			BeginLeap(Launch);
		}
		MulticastSpawnNiagara(GetCharacterMovement()->GetActorFeetLocation(), GetActorRotation(), TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst"), .68f);
		Cry(TEXT("SFX_JackalBark"), GetActorLocation(), .75f);
		break;
	case EDuckEnemyBehavior::MoonMoth:
		VolleySize = DuckEnemyTuning::MothlingShots;
		VolleyShot = 0;
		VolleyIn = 0.f;
		VolleySide = FMath::RandBool() ? 1.f : -1.f;
		VolleyShift = FMath::RandHelper(DuckEnemyTuning::MothlingShots);
		VolleyTarget = Target;
		break;
	case EDuckEnemyBehavior::Swarmer:
	{
		// Rift Stalker: predatory lunge with blazing crimson-amber SlashArc + cinder sparks!
		const FVector FlatDir = FVector(DirToTarget.X, DirToTarget.Y, 0.f).GetSafeNormal();
		const FLinearColor StalkerSlashColor = EncounterStage == 2 ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) : FLinearColor(1.f, .34f, .12f);
		RecoveryTime = .27f;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, EnemyData->AccentColor);
		LaunchCharacter(FlatDir * 1727.f + FVector(0.f, 0.f, 180.f), true, true);
		MulticastSpawnSlashArc(MyLoc + FlatDir * 95.f + FVector(0.f, 0.f, 45.f), FlatDir.Rotation(), StalkerSlashColor, 175.f, 0.22f, FMath::RandBool());
		MulticastSpawnNiagara(MyLoc + FlatDir * 85.f + FVector(0.f, 0.f, 45.f), FlatDir.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), 0.90f);
		StrikePulse(EnemyData->AccentColor, TEXT("SFX_ClawSwipe"), .8f);
		ClawDirection = FlatDir;
		ClawTarget = Cast<ADuckPlayerCharacter>(Target);
		ClawTime = RecoveryTime;
		TickClaw(0.f);
		break;
	}

	case EDuckEnemyBehavior::Spitter:
	{
		// Jade Seraph: luminous jade-emerald twin-burst (main fast bolt + slight offset arcane venom orb when Elite) + emerald muzzle sparks!
		const FVector Muzzle = MyLoc + DirToTarget * 75.f + FVector(0.f, 0.f, 55.f);
		const FRotator AimRot = (DuckEnemyTuning::DuckChest(TargetLoc) - Muzzle).Rotation();
		const FLinearColor JadeColor(0.22f, 1.0f, 0.56f, 1.f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckProjectile* Proj = GetWorld()->SpawnActor<ADuckProjectile>(Muzzle, AimRot, Params))
		{
			Proj->ConfigureProjectile(
				this,
				0.f,
				1.0f,
				DuckEnemyTuning::SpitterSpeed,
				JadeColor,
				false,
				DuckTags::Damage_Arcane,
				0.f);
			Proj->ConfigureBossTrajectory(EDuckProjectileStyle::PrismDart, 1.f);
		}
		if (EliteAffix != EDuckEliteAffix::None)
		{
			const FRotator OffsetRot = AimRot + FRotator(0.f, 8.f, 0.f);
			const FVector SideMuzzle = Muzzle + GetActorRightVector() * 28.f;
			if (ADuckProjectile* VenomOrb = GetWorld()->SpawnActor<ADuckProjectile>(SideMuzzle, OffsetRot, Params))
			{
				VenomOrb->ConfigureProjectile(
					this,
					0.f,
					0.75f,
					DuckEnemyTuning::SpitterVenomSpeed,
					FLinearColor(0.45f, 1.0f, 0.28f, 1.f),
					false,
					DuckTags::Damage_Arcane,
					0.f);
				VenomOrb->ConfigureBossTrajectory(EDuckProjectileStyle::PrismDart, .75f);
			}
		}
		MulticastSpawnNiagara(Muzzle, DirToTarget.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 0.90f);
		RecoveryTime = .26f;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, JadeColor);
		StrikePulse(JadeColor, TEXT("SFX_PrismShot"), .85f);
		break;
	}

	case EDuckEnemyBehavior::Charger:
	{
		if (AttackKind == 1)
		{
			ThrowBoulder();
		}
		else if (!bChargingNow)
		{
			bChargingNow = true;
			ChargerTelegraphTimer = 0.72f;
			Cry(TEXT("SFX_ChargerSnort"), MyLoc, .9f);
			PendingChargeDir = FVector(DirToTarget.X, DirToTarget.Y, 0.f).GetSafeNormal();
			MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, 0.70f, FLinearColor(1.f, 0.25f, 0.12f, 1.f));
			// Visible telegraph beam showing exact charge lane, following the slope ahead.
			const float Half = GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			FVector LaneEnd = MyLoc + PendingChargeDir * (DuckEnemyTuning::ChargerSpeed * DuckEnemyTuning::ChargerRushTime);
			FHitResult Ground;
			if (GetWorld()->LineTraceSingleByObjectType(Ground, LaneEnd + FVector(0.f, 0.f, 400.f), LaneEnd - FVector(0.f, 0.f, 700.f), FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				LaneEnd.Z = FMath::Clamp(Ground.ImpactPoint.Z + Half, MyLoc.Z - 450.f, MyLoc.Z + 450.f);
			}
			MulticastSpawnBeam(MyLoc - FVector(0.f, 0.f, 40.f), LaneEnd - FVector(0.f, 0.f, 40.f), FLinearColor(1.f, 0.15f, 0.1f, 1.f), 26.f, 0.7f);
		}
		break;
	}

	case EDuckEnemyBehavior::Weaver:
	{
		// Void Oracle: eerie vertical violet-gold ritual sky-pillar beam + delayed arcane ground eruption!
		MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, 0.55f, FLinearColor(0.75f, 0.22f, 1.0f, 1.f));
		const FVector CenserLoc = MyLoc + FVector(0.f, 0.f, 115.f);
		MulticastSpawnBeam(CenserLoc, CenserLoc + FVector(0.f, 0.f, 1600.f), FLinearColor(0.82f, 0.45f, 1.0f, 1.f), 34.f, 0.65f);
		MulticastSpawnBeam(CenserLoc, CenserLoc + FVector(0.f, 0.f, 1450.f), FLinearColor(1.0f, 0.82f, 0.35f, 1.f), 12.f, 0.55f);
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto Mark = [&](FVector Center, float Delay, float Power)
		{
			if (ADuckHazardZone* Eruption = GetWorld()->SpawnActor<ADuckHazardZone>(Center - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
			{
				Eruption->VisualStyle = EDuckHazardVisualStyle::VoidStarSeal;
				Eruption->ConfigureHazard(
					this,
					DuckEnemyTuning::WeaverRadius,
					Delay,
					0.f,
					AttributeSet->GetAttackPower() * Power,
					true,
					false,
					FLinearColor(0.75f, 0.22f, 1.0f, 1.f),
					DuckTags::Damage_Arcane);
				Eruption->BlastSound = DuckEnemyTuning::HexBlastSfx;
				Eruption->BlastVolume = .9f;
			}
		};
		// One under the player and three at random places around them.
		Mark(TargetLoc, DuckEnemyTuning::WeaverDelay, 1.45f);
		TArray<FVector2D, TInlineAllocator<DuckEnemyTuning::WeaverMarks>> Marks{FVector2D(TargetLoc)};
		const FCollisionObjectQueryParams Scenery(ECC_WorldStatic);
		for (int32 Try = 0; Try < 60 && Marks.Num() < DuckEnemyTuning::WeaverMarks; ++Try)
		{
			const FVector Spot = TargetLoc + FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * FMath::FRandRange(DuckEnemyTuning::WeaverNear, DuckEnemyTuning::WeaverFar);
			if (Marks.ContainsByPredicate([&](const FVector2D& Taken) { return FVector2D::Distance(Taken, FVector2D(Spot)) < 390.; })) continue;
			FHitResult Floor;
			if (!GetWorld()->LineTraceSingleByObjectType(Floor, Spot + FVector(0, 0, 220), Spot - FVector(0, 0, 420), Scenery) ||
				Floor.bStartPenetrating || Floor.ImpactNormal.Z < .65f || Floor.ImpactPoint.Z < ADuckWorldBuilder::MinLandZ) continue;
			Mark(Floor.ImpactPoint + FVector(0, 0, 80), DuckEnemyTuning::WeaverDelay + Marks.Num() * DuckEnemyTuning::WeaverStagger, 1.45f);
			Marks.Add(FVector2D(Spot));
		}
		StrikePulse(FLinearColor(0.75f, 0.22f, 1.0f, 1.f), TEXT("SFX_HexRitual"), .85f);
		break;
	}

	case EDuckEnemyBehavior::LanternWraith:
	{
		// Ashen Wraith: 3-bolt spread fan (-14, 0, +14 deg) of molten-gold projectiles!
		const FLinearColor BoltColor = EncounterStage == 2 ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) : FLinearColor(1.f, .72f, .16f);
		const FVector Muzzle = MyLoc + DirToTarget * 72.f + FVector(0.f, 0.f, 70.f);
		const FRotator BaseRot = (DuckEnemyTuning::DuckChest(TargetLoc) - Muzzle).Rotation();
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		constexpr float FanAngles[3] = { -14.f, 0.f, 14.f };
		for (int32 i = 0; i < 3; ++i)
		{
			const FRotator ShotRot = BaseRot + FRotator(0.f, FanAngles[i], 0.f);
			if (ADuckProjectile* Bolt = GetWorld()->SpawnActor<ADuckProjectile>(Muzzle, ShotRot, Params))
			{
				Bolt->ConfigureProjectile(
					this,
					0.f,
					0.85f,
					1650.f,
					BoltColor,
					false,
					EncounterStage == 2 ? DuckTags::Damage_Frost : DuckTags::Damage_Fire,
					0.f);
				Bolt->ConfigureBossTrajectory(EDuckProjectileStyle::Wisp, 1.f);
			}
		}
		RecoveryTime = .34f;
		MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, BoltColor);
		MulticastSpawnNiagara(Muzzle, BaseRot, FName(TEXT("/Game/Duck/VFX/NS_HitImpact.NS_HitImpact")), 0.95f);
		StrikePulse(BoltColor, TEXT("SFX_LanternCast"), .85f);
		break;
	}

	case EDuckEnemyBehavior::TerracottaSentinel:
	{
		if (AttackKind == 1)
		{
			ClapShields();
		}
		else if (!bSentinelSlamming && AimSentinelLeap(*Target))
		{
			bSentinelSlamming = true;
			SentinelSlamTimer = DuckEnemyTuning::SentinelWindup;
			GetCharacterMovement()->StopMovementImmediately();
			const FVector Way = SentinelSlamCenter - MyLoc;
			SetActorRotation((Way.SizeSquared2D() > 100. ? Way : DirToTarget).GetSafeNormal2D().Rotation());
			SentinelAttackCounter++;

			const FLinearColor JadeCol(0.18f, 0.96f, 0.58f, 1.f);
			MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, DuckEnemyTuning::SentinelWindup, JadeCol);
			MulticastSpawnThemedWarning(SentinelSlamCenter, JadeCol, DuckEnemyTuning::SentinelRadius,
				DuckEnemyTuning::SentinelWindup + SentinelFlight, EDuckVfxGroundTheme::Seismic);

			// Every 2nd attack pulses a +35 Jade Shield Bolster to nearby allies within 650 uu!
			// Only the beams show it: a second jade ring here would be mistaken for the reach of the slam.
			if (SentinelAttackCounter % 2 == 0)
			{
				for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
				{
					ADuckEnemyCharacter* Ally = *It;
					if (!Ally || Ally->IsDead() || Ally->IsBoss()) continue;
					if (FVector::Dist(MyLoc, Ally->GetActorLocation()) <= 650.f)
					{
						if (UDuckAbilitySystemComponent* AllyASC = Ally->GetDuckASC())
						{
							AllyASC->GrantTemporaryShield(35.f);
						}
						if (Ally != this)
						{
							MulticastSpawnBeam(MyLoc + FVector(0.f, 0.f, 120.f), Ally->GetActorLocation() + FVector(0.f, 0.f, 80.f), JadeCol, 12.f, 0.35f);
						}
					}
				}
			}
		}
		break;
	}

	case EDuckEnemyBehavior::StormTengu:
	{
		if (AttackKind == 1)
		{
			CallThunder();
		}
		else if (!bTenguDiving)
		{
			bTenguDiving = true;
			bTenguSlash = bTenguFollowUp = false;
			TenguTelegraphTimer = DuckEnemyTuning::TenguWindup;
			GetCharacterMovement()->StopMovementImmediately();
			SetActorRotation(DirToTarget.GetSafeNormal2D().Rotation());
			const FLinearColor VoltaicCol(0.25f, 0.88f, 1.0f, 1.f);
			MulticastPlayAnimAction(EDuckAnimAction::EnemyTelegraph, DuckEnemyTuning::TenguWindup, VoltaicCol);
			MulticastSpawnBeam(MyLoc, StrikePoint, VoltaicCol, 18.f, DuckEnemyTuning::TenguWindup);
			MulticastSpawnThemedWarning(
				StrikePoint,
				VoltaicCol,
				120.f,
				DuckEnemyTuning::TenguWindup + FVector::Dist(MyLoc, StrikePoint) / DuckEnemyTuning::TenguDiveSpeed,
				EDuckVfxGroundTheme::Lightning);
		}
		break;
	}
	}
}

bool ADuckEnemyCharacter::TryWraithMistyBlink(AActor* ThreatTarget)
{
	if (!HasAuthority() || !ThreatTarget || IsDead() || WraithBlinkCooldown > 0.f)
	{
		return false;
	}
	if (AbilitySystemComponent && AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		return false;
	}

	WraithBlinkCooldown = 4.5f;
	const FVector OldLoc = GetActorLocation();
	const FVector AwayDir = (OldLoc - ThreatTarget->GetActorLocation()).GetSafeNormal2D();
	const FVector RightDir = FVector::CrossProduct(FVector::UpVector, AwayDir).GetSafeNormal2D();
	const float SideSign = FMath::RandBool() ? 1.f : -1.f;
	const FVector BlinkDir = (AwayDir * 0.65f + RightDir * (0.76f * SideSign)).GetSafeNormal2D();
	const FVector OtherDir = (AwayDir * 0.65f - RightDir * (0.76f * SideSign)).GetSafeNormal2D();
	FVector DestLoc = OldLoc + BlinkDir * 650.f;

	// Snap destination onto valid terrain so wraith never blinks below the island or into a tree trunk
	ADuckWorldBuilder* WorldBuilder = nullptr;
	if (TActorIterator<ADuckWorldBuilder> It(GetWorld()); It)
	{
		WorldBuilder = *It;
	}
	if (WorldBuilder)
	{
		// Stay on ground that belongs to the walkable stage, never up on a mountain or past a chasm.
		bool bFound = false;
		for (const FVector& Try : {BlinkDir * 650.f, OtherDir * 650.f, BlinkDir * 420.f, OtherDir * 420.f, RightDir * 500.f, RightDir * -500.f})
		{
			const FVector2D XY(OldLoc + Try);
			const float TerrainZ = WorldBuilder->SampleFloorZ(OldLoc + Try, OldLoc.Z - 95.f);
			if (TerrainZ < ADuckWorldBuilder::MinLandZ || FMath::Abs(TerrainZ + 98.f - OldLoc.Z) > 700.f || !(WorldBuilder->IsNearBossArena(OldLoc) || WorldBuilder->IsReachable(FVector(XY, TerrainZ)) || TerrainZ > WorldBuilder->SampleGroundZ(XY) + 1.f)) continue;
			DestLoc = FVector(XY, TerrainZ + 98.f);
			bFound = true;
			break;
		}
		if (!bFound) return false;
	}

	MulticastSpawnNiagara(OldLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.1f);
	if (!TeleportTo(DestLoc, GetActorRotation())) return false;
	GetCharacterMovement()->StopMovementImmediately();
	RecoveryTime = .35f;
	if (ADuckHazardZone* Cinder = GetWorld()->SpawnActor<ADuckHazardZone>(
		OldLoc - FVector::UpVector * GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), FRotator::ZeroRotator))
	{
		const bool bIce = EncounterStage == 2;
		Cinder->VisualStyle = bIce ? EDuckHazardVisualStyle::FrostCrystalField : EDuckHazardVisualStyle::BlazingMagmaPool;
		Cinder->ConfigureHazard(this, 255.f, .85f, bIce ? 1.25f : 0.f, AttributeSet->GetAttackPower(), true, false,
			bIce ? DuckColors::GetEliteColor(EDuckEliteAffix::Glacial) : FLinearColor(1.f, .32f, .04f),
			bIce ? DuckTags::Damage_Frost : DuckTags::Damage_Fire, bIce);
		Cinder->BlastSound = DuckEnemyTuning::FireImpactSfx;
	}
	MulticastSpawnNiagara(DestLoc, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.1f);
	MulticastSpawnVfx(DestLoc, FLinearColor(1.0f, 0.72f, 0.16f, 1.f), 20.f, 140.f, 0.28f, EDuckVfxShape::ShockwaveRing);
	return true;
}

float ADuckEnemyCharacter::GetHealthPercent() const
{
	if (AttributeSet && AttributeSet->GetMaxHealth() > 0.f)
	{
		return FMath::Clamp(AttributeSet->GetHealth() / AttributeSet->GetMaxHealth(), 0.f, 1.f);
	}
	return 0.f;
}

void ADuckEnemyCharacter::AddDamageMark(float Fraction, float Duration)
{
	if (!HasAuthority() || IsDead() || Fraction <= 0.f || Duration <= 0.f) return;
	const double Now = GetWorld()->GetTimeSeconds();
	DamageMarks.RemoveAll([Now](const FDamageMark& Mark) { return Mark.Expires <= Now; });
	DamageMarks.Add({Now + Duration, Fraction});
}

float ADuckEnemyCharacter::GetBonusDamageTaken() const
{
	const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
	float Total = 0.f;
	for (const FDamageMark& Mark : DamageMarks)
	{
		if (Mark.Expires > Now) Total += Mark.Fraction;
	}
	return Total;
}

float ADuckEnemyCharacter::GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const
{
	float Scale = 1.f + GetBonusDamageTaken();
	if (IsWarded()) Scale *= DuckEnemyTuning::WardedDamage;
	if (!bIsBoss && EnemyData && EnemyData->BehaviorType == EDuckEnemyBehavior::MirrorBeetle)
	{
		const AActor* Origin = Causer ? Causer : Attacker;
		if (Origin && Origin != this && IsBehindMirror(Origin->GetActorLocation())) Scale *= DuckEnemyTuning::MirrorLeak;
		else if (IsAttackCommitted()) Scale *= DuckEnemyTuning::OpenShellDamage;
	}
	return Scale;
}

bool ADuckEnemyCharacter::LeapsOverCover() const
{
	return EnemyData && EnemyData->BehaviorType == EDuckEnemyBehavior::TerracottaSentinel;
}

float ADuckEnemyCharacter::GetAttackReach() const
{
	if (!EnemyData) return 0.f;
	return EnemyData->AttackRange * (EnemyData->BehaviorType == EDuckEnemyBehavior::Charger ? DuckEnemyTuning::BoulderReach : 1.f);
}

void ADuckEnemyCharacter::Cry(const TCHAR* Sound, const FVector& Location, float Volume, float Pitch)
{
	MulticastWorldSfx(DuckEnemyTuning::Sfx(Sound), Location, Volume, Pitch * FMath::FRandRange(.95f, 1.05f));
}

void ADuckEnemyCharacter::StrikePulse(const FLinearColor& Color, const TCHAR* Sound, float Volume, float Pitch)
{
	PlayAttackPulseWithSound(Color, nullptr, 0.f, 0.f);
	if (Sound) Cry(Sound, GetActorLocation(), Volume, Pitch);
}

bool ADuckEnemyCharacter::IsBehindMirror(const FVector& Origin) const
{
	if (bIsBoss || !EnemyData || EnemyData->BehaviorType != EDuckEnemyBehavior::MirrorBeetle || IsDead() ||
		// It stays up while it gathers light for the ray.
		(IsAttackCommitted() && (AttackKind != 1 || WindupTime <= 0.f)) ||
		AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned)) return false;
	const FVector Way = (Origin - GetActorLocation()) * FVector(1.f, 1.f, 0.f);
	// Whatever burns right under it gets around the mirror.
	return Way.SizeSquared() > FMath::Square(70.) &&
		FVector::DotProduct(Way.GetSafeNormal(), GetActorForwardVector().GetSafeNormal2D()) > FMath::Cos(FMath::DegreesToRadians(DuckEnemyTuning::MirrorHalfAngle));
}

bool ADuckEnemyCharacter::ReflectShot(AActor* Shooter, const FVector& Origin, const ADuckProjectile* Shot)
{
	const auto* Player = Cast<ADuckPlayerCharacter>(Shooter);
	if (!HasAuthority() || !Player || !IsBehindMirror(Origin)) return false;

	const FVector Mirror = GetMirrorFace();
	const double Now = GetWorld()->GetTimeSeconds();
	// Rapid fire breaks on the mirror between two reflections.
	if (Now < NextReflection) return true;
	NextReflection = Now + DuckEnemyTuning::MirrorShotGap;

	const FLinearColor Hostile(1.f, .30f, .46f);
	MulticastSpawnVfx(Mirror, EnemyData->AccentColor, 14.f, 130.f, .22f, EDuckVfxShape::ShockwaveRing);
	MulticastSpawnNiagara(Mirror, GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.1f);
	Cry(TEXT("SFX_MirrorReflect"), Mirror, .85f);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (auto* Back = GetWorld()->SpawnActor<ADuckProjectile>(Mirror, (DuckEnemyTuning::DuckChest(Player->GetActorLocation()) - Mirror).Rotation(), Params))
	{
		Back->ConfigureProjectile(this, 0.f, DuckEnemyTuning::MirrorShotPower, DuckEnemyTuning::MirrorShotSpeed, Hostile, false, DuckTags::Damage_Arcane, 0.f);
		Back->ConfigureBossTrajectory(Shot ? Shot->VisualStyle : EDuckProjectileStyle::CrystalShard, Shot ? Shot->VisualScale : 1.f, 0.f, 0.f, 0.f, 16.f);
		Back->SetLifeSpan(2.f);
	}
	return true;
}

bool ADuckEnemyCharacter::IsWarded() const
{
	const ADuckEnemyCharacter* Bell = WardedBy.Get();
	return Bell && !Bell->IsDead() && Bell->Wards.Contains(this);
}

void ADuckEnemyCharacter::TickWards(float DeltaTime)
{
	WardCheckIn -= DeltaTime;
	const bool bStunned = AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned);
	if (WardCheckIn > 0.f && !bStunned) return;
	WardCheckIn = .35f;
	// A stunned bell cannot hold its chains.
	if (bStunned)
	{
		Wards.Reset();
		return;
	}

	const FVector Here = GetActorLocation();
	Wards.RemoveAll([&](const TObjectPtr<ADuckEnemyCharacter>& Ally)
	{
		return !IsValid(Ally) || Ally->IsDead() || FVector::Dist(Here, Ally->GetActorLocation()) > DuckEnemyTuning::WardLeash;
	});
	while (Wards.Num() < DuckEnemyTuning::MaxWards)
	{
		ADuckEnemyCharacter* Pick = nullptr;
		double Nearest = FMath::Square(DuckEnemyTuning::WardRange);
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			ADuckEnemyCharacter* Ally = *It;
			const double Gap = FVector::DistSquared(Here, Ally->GetActorLocation());
			// Bells do not protect each other, so there is always a weak link.
			if (Ally == this || Gap >= Nearest || Ally->IsDead() || Ally->IsBoss() || Ally->IsWarded() ||
				!Ally->EnemyData || Ally->EnemyData->BehaviorType == EDuckEnemyBehavior::BellKeeper) continue;
			Nearest = Gap;
			Pick = Ally;
		}
		if (!Pick) break;
		Wards.Add(Pick);
		Pick->WardedBy = this;
		Cry(TEXT("SFX_WardChime"), Pick->GetActorLocation(), .5f, 1.f + .12f * Wards.Num());
	}
}

void ADuckEnemyCharacter::ReleaseWards()
{
	Cry(TEXT("SFX_BellBreak"), GetActorLocation(), 1.f);
	for (ADuckEnemyCharacter* Ally : Wards)
	{
		if (!IsValid(Ally) || Ally->IsDead()) continue;
		Ally->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned, DuckEnemyTuning::WardStun, .1f);
		MulticastSpawnVfx(Ally->GetActorLocation(), FLinearColor(1.f, .74f, .25f), 20.f, 150.f, .35f, EDuckVfxShape::ShockwaveRing);
	}
	Wards.Reset();
}

void ADuckEnemyCharacter::DrawWards(float DeltaTime)
{
	const float Size = GetActorScale3D().X;
	const FVector Feet = GetActorLocation() - FVector(0.f, 0.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const bool bSpawn = WardChimes.IsEmpty();
	if (bSpawn)
	{
		UStaticMesh* Chime = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_Bell_Chime.SM_Bell_Chime"));
		UStaticMesh* Rod = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UMaterialInterface* Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));
		auto* Gold = Glow ? UMaterialInstanceDynamic::Create(Glow, this) : nullptr;
		if (Gold) Gold->SetVectorParameterValue(TEXT("EmissiveColor"), FLinearColor(1.f, .52f, .10f) * 2.2f);
		auto AddPart = [this](UStaticMesh* Shape)
		{
			auto* Part = NewObject<UStaticMeshComponent>(this);
			Part->SetupAttachment(GetRootComponent());
			Part->SetUsingAbsoluteLocation(true);
			Part->SetUsingAbsoluteRotation(true);
			Part->SetUsingAbsoluteScale(true);
			Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Part->SetGenerateOverlapEvents(false);
			Part->SetCanEverAffectNavigation(false);
			Part->SetCastShadow(false);
			Part->SetStaticMesh(Shape);
			Part->RegisterComponent();
			return Part;
		};
		for (int32 I = 0; I < DuckEnemyTuning::MaxWards; ++I)
		{
			WardChimes.Add(AddPart(Chime));
			WardChains.Add(AddPart(Rod));
			WardChains.Last()->SetMaterial(0, Gold);
		}
	}

	const FVector Top = Feet + FVector(0.f, 0.f, 176.f * Size);
	for (int32 I = 0; I < WardChimes.Num(); ++I)
	{
		const ADuckEnemyCharacter* Ally = !IsDead() && Wards.IsValidIndex(I) ? Wards[I].Get() : nullptr;
		const bool bHolds = IsValid(Ally) && !Ally->IsDead();
		WardChimes[I]->SetVisibility(!IsDead());
		WardChains[I]->SetVisibility(bHolds);
		if (IsDead()) continue;
		// A bell rings above every ally it protects. The others circle the keeper.
		const float Turn = GaitAnimTime * 1.3f + I * 2.f * PI / WardChimes.Num();
		FVector Goal = Feet + (FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.f) * 88.f + FVector(0.f, 0.f, 118.f + 9.f * FMath::Sin(Turn * 2.f))) * Size;
		if (bHolds) Goal = Ally->GetActorLocation() + FVector(0.f, 0.f, Ally->CrownBaseZ * .5f * Ally->GetActorScale3D().Z + 34.f + 6.f * FMath::Sin(Turn * 3.f));
		const FVector Place = bSpawn ? Goal : FMath::VInterpTo(WardChimes[I]->GetComponentLocation(), Goal, DeltaTime, bHolds ? 13.f : 7.f);
		WardChimes[I]->SetWorldLocationAndRotation(Place, FRotator(12.f * FMath::Sin(Turn * 5.f), 0.f, 12.f * FMath::Cos(Turn * 4.f)));
		WardChimes[I]->SetWorldScale3D(FVector(bHolds ? 1.15f : .8f));
		if (!bHolds) continue;
		const FVector Link = Place + FVector(0.f, 0.f, 20.f) - Top;
		const float Throb = 4.6f + 1.2f * FMath::Sin(GaitAnimTime * 8.f + I);
		WardChains[I]->SetWorldLocationAndRotation(Top + Link * .5f, FRotationMatrix::MakeFromZ(Link).Rotator());
		WardChains[I]->SetWorldScale3D(FVector(Throb / 100.f, Throb / 100.f, Link.Size() / 100.f));
	}
}

void ADuckEnemyCharacter::Toll()
{
	RecoveryTime = .7f;
	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
	const FLinearColor Gold(1.f, .74f, .25f);
	MulticastSpawnVfx(Feet, Gold, 60.f, DuckEnemyTuning::TollRadius, .42f, EDuckVfxShape::ImpactWave);
	// Waves of sound, one inside the other
	for (int32 I = 0; I < 3; ++I)
	{
		MulticastSpawnVfx(GetActorLocation() + FVector(0.f, 0.f, 30.f * I), Gold, 40.f, DuckEnemyTuning::TollRadius * (1.f - .25f * I), .42f + .14f * I, EDuckVfxShape::ShockwaveRing);
	}
	MulticastPlayAnimAction(EDuckAnimAction::EnemyRecover, RecoveryTime, EnemyData->AccentColor);
	StrikePulse(Gold, TEXT("SFX_BellToll"), 1.f);
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		ADuckPlayerCharacter* Player = *It;
		const FVector Offset = Player->GetCharacterMovement()->GetActorFeetLocation() - Feet;
		if (Player->IsDead() || Offset.Size2D() > DuckEnemyTuning::TollRadius || FMath::Abs(Offset.Z) > 300.) continue;
		AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.35f, DuckTags::Damage_Arcane, 0.f, this, nullptr);
		Player->LaunchCharacter(Offset.GetSafeNormal2D() * 760.f + FVector(0.f, 0.f, 300.f), false, false);
	}
}

void ADuckEnemyCharacter::Detonate(AActor* Killer)
{
	const FVector Center = GetActorLocation() - FVector(0.f, 0.f, 40.f);
	const FLinearColor Fire(1.f, .36f, .05f);
	MulticastSpawnVfx(Center - FVector(0.f, 0.f, 30.f), Fire, 40.f, DuckEnemyTuning::PufferRadius, .42f, EDuckVfxShape::ImpactWave);
	MulticastSpawnNiagara(Center, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst")), 1.2f);
	MulticastSpawnNiagara(Center, FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact")), 1.f);
	Cry(TEXT("SFX_PufferBoom"), Center, 1.f);

	// Whoever kills it is safe. Its own fuse burns everyone.
	if (bOwnFuse)
	{
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			ADuckPlayerCharacter* Player = *It;
			const FVector Offset = Player->GetActorLocation() - Center;
			if (Player->IsDead() || Offset.Size() > DuckEnemyTuning::PufferRadius + 20. ||
				GetWorld()->LineTraceTestByObjectType(GetActorLocation(), Player->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
			AbilitySystemComponent->ApplyDamageToTarget(Player, 0.f, 1.7f, DuckTags::Damage_Fire, 0.f, this, nullptr);
			Player->LaunchCharacter(Offset.GetSafeNormal2D() * 560.f + FVector(0.f, 0.f, 330.f), false, false);
		}
	}

	// Collect first, because a blast can set off the next puffer. A player who set it off gets the credit.
	const auto* Hero = Cast<ADuckPlayerCharacter>(Killer);
	UDuckAbilitySystemComponent* Source = Hero && Hero->GetDuckASC() ? Hero->GetDuckASC() : AbilitySystemComponent.Get();
	TArray<ADuckEnemyCharacter*> Pack;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (*It != this && !It->IsDead() && !It->IsBurrowed() && FVector::Dist(It->GetActorLocation(), Center) < DuckEnemyTuning::PufferRadius + 60.) Pack.Add(*It);
	}
	for (ADuckEnemyCharacter* Foe : Pack)
	{
		if (!IsValid(Foe) || Foe->IsDead()) continue;
		const float Share = Foe->IsBoss() ? .03f : Foe->IsMiniboss() ? .05f : Foe->EliteAffix != EDuckEliteAffix::None ? .18f : .45f;
		Source->ApplyDamageToTarget(Foe, Foe->GetDuckAttributeSet()->GetMaxHealth() * Share, 0.f, DuckTags::Damage_Fire, 0.f, this, nullptr);
	}
}

void ADuckEnemyCharacter::ApplyRelicSlow(float Duration, float SlowFraction)
{
	if (!HasAuthority() || IsDead() || !AbilitySystemComponent || Duration <= 0.f ||
		AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Invulnerable))
	{
		return;
	}
	// Refresh cleanly instead of piling up effects, and never cut a longer slow short.
	const FGameplayTagContainer Chilled(DuckTags::State_Chilled);
	for (float Remaining : AbilitySystemComponent->GetActiveEffectsTimeRemaining(FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(Chilled)))
	{
		Duration = FMath::Max(Duration, Remaining);
	}
	AbilitySystemComponent->RemoveActiveEffectsWithGrantedTags(Chilled);
	AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Chilled, Duration,
		bIsBoss ? 1.0f : 1.f - FMath::Clamp(SlowFraction, 0.f, 0.9f));
}

void ADuckEnemyCharacter::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	MulticastDamageNumber(HitLocation, Damage, bWasCrit, false);
	if (auto* Brain = Cast<ADuckPlayerCharacter>(InstigatorActor) ? Cast<ADuckEnemyAIController>(GetController()) : nullptr) Brain->Alert(true);
	if (!bIsBoss && !IsDead() && !IsAttackCommitted())
	{
		MulticastPlayAnimAction(EDuckAnimAction::HitStagger, 0.22f, FLinearColor(1.0f, 0.78f, 0.32f, 1.f));
	}
}

void ADuckEnemyCharacter::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;

	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->AddLooseGameplayTag(DuckTags::State_Dead);
	}

	if (BurrowEndTime > 0.) FinishBurrow(false);
	if (bBall) Uncurl();
	if (Wards.Num() > 0) ReleaseWards();
	if (!bIsBoss && EnemyData && EnemyData->BehaviorType == EDuckEnemyBehavior::CinderPuffer)
	{
		if (bOwnFuse) Detonate(nullptr);
		else
		{
			// A blink later, so a chain of them goes off one after another.
			FTimerHandle Fuse;
			GetWorldTimerManager().SetTimer(Fuse, FTimerDelegate::CreateWeakLambda(this,
				[this, Killer = TWeakObjectPtr<AActor>(KillerActor)]() { Detonate(Killer.IsValid() ? Killer.Get() : this); }), .12f, false);
		}
	}

	// Whatever it was still casting dies with it. Hidden/climax zones have already gone off and only wait to be removed.
	for (TActorIterator<ADuckHazardZone> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this && !It->IsHidden() && !It->IsInPostDetonationClimax()) It->Destroy();
	}

	// Sandbox kills still fire combat events, but do not level up a test build.
	const auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	const bool bSandbox = Mode && Mode->IsSandbox();
	// Credit kill to player state
	if (ADuckPlayerCharacter* PlayerKiller = Cast<ADuckPlayerCharacter>(KillerActor))
	{
		if (ADuckPlayerState* PS = PlayerKiller->GetPlayerState<ADuckPlayerState>())
		{
			PS->AddKill(EliteAffix != EDuckEliteAffix::None);
			if (IsMiniboss()) for (TActorIterator<ADuckPlayerState> It(GetWorld()); It; ++It) It->CountFeat(EDuckFeat::Minibosses);
			if (!bSandbox) PS->ShareKillXP(bIsBoss, EliteAffix != EDuckEliteAffix::None || IsMiniboss());
		}
	}

	// Glacial Elite explodes into a Frost Nova on death!
	if (EliteAffix == EDuckEliteAffix::Glacial)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ADuckHazardZone* FrostBomb = GetWorld()->SpawnActor<ADuckHazardZone>(GetActorLocation() - FVector(0.f, 0.f, 80.f), FRotator::ZeroRotator, Params))
		{
			FrostBomb->VisualStyle = EDuckHazardVisualStyle::FrostCrystalField;
			FrostBomb->ConfigureHazard(this, 340.f, 0.85f, 2.5f, 28.f, true, false, DuckColors::GetEliteColor(EDuckEliteAffix::Glacial), DuckTags::Damage_Frost, true);
		}
	}

	// Spawn auto-collected Gold + chance for Relics
	if (EnemyData && !bIsBoss && !bSandbox && !bOwnFuse)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector DropLoc = GetActorLocation() + FVector(0.f, 0.f, 40.f);
		const bool bIsElite = (EliteAffix != EDuckEliteAffix::None);

		if (ADuckLootPickup* GoldDrop = GetWorld()->SpawnActor<ADuckLootPickup>(DropLoc, FRotator::ZeroRotator, Params))
		{
			const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
			const float DropThreat = GS ? FMath::Max(SpawnThreatLevel, GS->ThreatLevel) : SpawnThreatLevel;
			// The rival's gold is the prize of an event.
			const float Share = GS && !IsA<ADuckRivalDuck>() ? DuckScaling::EnemyGoldShare(GS->GetShownThreat()) : 1.f;
			GoldDrop->InitAsGold(FMath::Max(1, FMath::RoundToInt(DuckScaling::ComputeGoldReward(EnemyData->GoldReward, DropThreat, bIsElite) * Share)));
		}

		if (FMath::FRand() < (EnemyData->RelicDropChance * (bIsElite ? 3.5f : 1.0f)))
		{
			if (UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld()))
			{
				if (UDuckRelicData* Relic = Reg->GetRandomRelic(bIsElite))
				{
					if (ADuckLootPickup* RelicDrop = GetWorld()->SpawnActor<ADuckLootPickup>(DropLoc + FVector(-25.f, 25.f, 25.f), FRotator::ZeroRotator, Params))
					{
						RelicDrop->InitAsRelic(Relic);
					}
				}
			}
		}
	}

	if (GetCharacterMovement())
	{
		GetCharacterMovement()->DisableMovement();
	}
	SetActorEnableCollision(false);
	MulticastPlayAnimAction(EDuckAnimAction::DeathFall, 0.55f, EnemyData ? EnemyData->AccentColor : FLinearColor::Red);
	MulticastSpawnVfx(GetActorLocation(), EnemyData ? EnemyData->AccentColor : FLinearColor::Red, 25.f, 180.f, 0.35f, EDuckVfxShape::SphereBurst);
	SetLifeSpan(0.58f);
}
