#include "Boss/DuckBossCharacter.h"
#include "Core/DuckCampaign.h"
#include "Boss/DuckCalderaKing.h"
#include "Boss/DuckCrowKing.h"
#include "Boss/DuckEclipseVeil.h"
#include "Boss/DuckFoxBoss.h"
#include "Boss/DuckGlacierRook.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "Core/DuckBalance.h"
#include "Core/DuckGameState.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckProgression.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Stage/DuckWorldBuilder.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Net/UnrealNetwork.h"
#include "EngineUtils.h"

namespace DuckBoss
{
	constexpr float FloorOffset = 140.f;

	EDuckBossForm FormForStage(int32 Stage)
	{
		static constexpr EDuckBossForm Campaign[] = {
			EDuckBossForm::NineTailedFox, EDuckBossForm::GlacierRook, EDuckBossForm::Eclipse,
			EDuckBossForm::Caldera, EDuckBossForm::Malcor
		};
		return Campaign[DuckCampaign::Stage(Stage) - 1];
	}

	EDuckHazardVisualStyle RefineBossHazardStyle(
		EDuckBossForm BossForm,
		EDuckHazardVisualStyle RequestedStyle,
		FGameplayTag Element,
		float ActiveDuration)
	{
		EDuckHazardVisualStyle Resolved = RequestedStyle;
		switch (BossForm)
		{
		case EDuckBossForm::GlacierRook:
			if (Resolved == EDuckHazardVisualStyle::GroundSpike ||
				Resolved == EDuckHazardVisualStyle::LingeringPool ||
				Resolved == EDuckHazardVisualStyle::Standard ||
				Resolved == EDuckHazardVisualStyle::SkyStrike)
			{
				Resolved = EDuckHazardVisualStyle::FrostCrystalField;
			}
			break;

		case EDuckBossForm::Eclipse:
			if (Resolved == EDuckHazardVisualStyle::GroundSpike ||
				Resolved == EDuckHazardVisualStyle::LingeringPool ||
				Resolved == EDuckHazardVisualStyle::SkyStrike ||
				Resolved == EDuckHazardVisualStyle::Standard)
			{
				Resolved = EDuckHazardVisualStyle::VoidStarSeal;
			}
			break;

		case EDuckBossForm::Caldera:
			if (Resolved == EDuckHazardVisualStyle::LingeringPool)
			{
				Resolved = EDuckHazardVisualStyle::BlazingMagmaPool;
			}
			else if (Resolved == EDuckHazardVisualStyle::Standard)
			{
				Resolved = ActiveDuration > 0.3f
					? EDuckHazardVisualStyle::BlazingMagmaPool
					: EDuckHazardVisualStyle::GroundSpike;
			}
			break;

		case EDuckBossForm::Malcor:
			if (Resolved == EDuckHazardVisualStyle::SkyStrike ||
				Resolved == EDuckHazardVisualStyle::LingeringPool ||
				Resolved == EDuckHazardVisualStyle::Standard)
			{
				Resolved = (Element == DuckTags::Damage_Arcane)
					? EDuckHazardVisualStyle::VoidStarSeal
					: EDuckHazardVisualStyle::SkyLightningStrike;
			}
			else if (Resolved == EDuckHazardVisualStyle::GroundSpike)
			{
				Resolved = EDuckHazardVisualStyle::VoidStarSeal;
			}
			break;

		default:
			break;
		}
		return Resolved;
	}
}

TSubclassOf<ADuckBossCharacter> ADuckBossCharacter::GetStageBossClass(int32 StageIndex)
{
	switch (DuckBoss::FormForStage(StageIndex))
	{
	case EDuckBossForm::NineTailedFox: return ADuckFoxBoss::StaticClass();
	case EDuckBossForm::GlacierRook: return ADuckGlacierRook::StaticClass();
	case EDuckBossForm::Caldera: return ADuckCalderaKing::StaticClass();
	case EDuckBossForm::Eclipse: return ADuckEclipseVeil::StaticClass();
	case EDuckBossForm::Malcor: return ADuckCrowKing::StaticClass();
	default: return StaticClass();
	}
}

FString ADuckBossCharacter::GetStageBossTitle(int32 StageIndex)
{
	const TCHAR* DefaultTitle;
	switch (DuckBoss::FormForStage(StageIndex))
	{
	case EDuckBossForm::GlacierRook: DefaultTitle = TEXT("The Glacier Rook"); break;
	case EDuckBossForm::Malcor: DefaultTitle = TEXT("Malcor, the Crow King"); break;
	case EDuckBossForm::Eclipse: DefaultTitle = TEXT("Veil of the Eclipse"); break;
	case EDuckBossForm::Caldera: DefaultTitle = TEXT("The Caldera King"); break;
	default: DefaultTitle = TEXT("Sorrel, the Nine-Tailed Fox"); break;
	}
	return DuckBalance::BossText(StageIndex, TEXT("DisplayName"), DefaultTitle);
}

FString ADuckBossCharacter::GetStageBossHint(int32 StageIndex)
{
	const TCHAR* DefaultHint;
	switch (DuckBoss::FormForStage(StageIndex))
	{
	case EDuckBossForm::GlacierRook: DefaultHint = TEXT("Lure its charge into a wall of ice to crack its armour"); break;
	case EDuckBossForm::Malcor: DefaultHint = TEXT("His feathers are his roads. Break the one that glows"); break;
	case EDuckBossForm::Eclipse: DefaultHint = TEXT("Gold spares whoever stands in the light, violet whoever stands in the dark"); break;
	case EDuckBossForm::Caldera: DefaultHint = TEXT("Strike when his furnace opens, and hide from it behind his own boulders"); break;
	default: DefaultHint = TEXT("Leave the marked lanes, and find the fox that casts a shadow"); break;
	}
	return DuckBalance::BossText(StageIndex, TEXT("Description"), DefaultHint);
}

FGameplayTag ADuckBossCharacter::GetBossElementTag() const
{
	switch (Form)
	{
	case EDuckBossForm::GlacierRook: return DuckTags::Damage_Frost;
	case EDuckBossForm::Caldera: return DuckTags::Damage_Fire;
	case EDuckBossForm::Malcor: return DuckTags::Damage_Lightning;
	default: return DuckTags::Damage_Arcane;
	}
}

FLinearColor ADuckBossCharacter::GetSpellColor() const
{
	switch (Form)
	{
	case EDuckBossForm::GlacierRook: return FLinearColor(.42f, .95f, 1.f);
	case EDuckBossForm::Malcor: return FLinearColor(.98f, .58f, .06f);
	case EDuckBossForm::Eclipse: return FLinearColor(.67f, .13f, 1.f);
	case EDuckBossForm::Caldera: return FLinearColor(1.f, .17f, .025f);
	default: return FLinearColor(.09f, .82f, 1.f);
	}
}

ADuckBossCharacter::ADuckBossCharacter()
{
	bIsBoss = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
}

void ADuckBossCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckBossCharacter, Form);
	DOREPLIFETIME(ADuckBossCharacter, BossPhase);
}

void ADuckBossCharacter::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && AbilitySystemComponent)
	{
		AbilitySystemComponent->GetGameplayAttributeValueChangeDelegate(UDuckAttributeSet::GetHealthAttribute()).AddLambda(
			[WeakThis = TWeakObjectPtr<ADuckBossCharacter>(this)](const FOnAttributeChangeData& Data)
			{
				if (WeakThis.IsValid())
				{
					WeakThis->PreHitHealth = Data.NewValue < Data.OldValue ? Data.OldValue : Data.NewValue;
				}
			});
	}

	if (!HasAuthority()) OnRep_Form();
}

void ADuckBossCharacter::ApplyEffectiveMoveSpeed(float BaseMoveSpeed)
{
	const float Full = AbilitySystemComponent ? AbilitySystemComponent->GetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute()) : BaseMoveSpeed;
	Super::ApplyEffectiveMoveSpeed(FMath::Max(BaseMoveSpeed, Full * 0.85f));
}

void ADuckBossCharacter::OnRep_Form()
{
	ClearArticulatedParts();
	SetStylizedColors(FLinearColor(.14f, .08f, .19f), GetSpellColor());
}

void ADuckBossCharacter::InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter)
{
	if (!HasAuthority() || !AttributeSet) return;

	ArenaCenter = InArenaCenter;
	Form = DuckBoss::FormForStage(StageIndex);
	OnRep_Form();

	const double FloorZ = ArenaCenter.Z - DuckBoss::FloorOffset;
	SetActorLocation(FVector(GetActorLocation().X, GetActorLocation().Y,
		FloorZ + GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f), false, nullptr, ETeleportType::TeleportPhysics);
	MulticastSpawnVfx(GetCharacterMovement()->GetActorFeetLocation(), GetSpellColor(), 80.f, 650.f, .72f, EDuckVfxShape::ShockwaveRing);
	float DefaultHP = 7000.f;
	float DefaultAP = 38.4f;
	float DefaultSpeed = 700.f;
	switch (Form)
	{
	case EDuckBossForm::GlacierRook: DefaultHP = 12600.f; DefaultAP = 41.6f; DefaultSpeed = 635.f; break;
	case EDuckBossForm::Eclipse:     DefaultHP = 7200.f; DefaultAP = 40.f; DefaultSpeed = 890.f; break;
	case EDuckBossForm::Caldera:     DefaultHP = 11800.f; DefaultAP = 43.2f; DefaultSpeed = 615.f; break;
	case EDuckBossForm::Malcor:      DefaultHP = 15000.f; DefaultAP = 44.f; DefaultSpeed = 950.f; break;
	default: break;
	}

	const float SafeThreat = FMath::Max(1.f, ThreatLevel);
	const int32 PartySize = DuckParty::Size(GetWorld());
	const float HealthScale = DuckScaling::ComputeBossHealthMult(SafeThreat, PartySize) * DuckParty::BossHealthMult(PartySize);
	RecoveryScale = FMath::Clamp(DuckBalance::BossValue(StageIndex, TEXT("RecoveryScale"), 1.f), .5f, 2.f);
	const float BaseHP = DuckBalance::BossValue(StageIndex, TEXT("BaseHealth"), DefaultHP);
	const float MaxHP = FMath::RoundToFloat(BaseHP * HealthScale);
	AttributeSet->InitMaxHealth(MaxHP);
	AttributeSet->InitHealth(MaxHP);
	PreHitHealth = MaxHP;
	NextBossFlinch = 0.;
	const float BaseAttack = DuckBalance::BossValue(StageIndex, TEXT("BaseAttackPower"), DefaultAP);
	AttributeSet->InitAttackPower(BaseAttack * DuckScaling::ComputeBossDamageMult(SafeThreat, PartySize) * DuckParty::BossDamageMult(PartySize));
	const float Speed = FMath::RoundToFloat(DuckBalance::BossValue(StageIndex, TEXT("MoveSpeed"), DefaultSpeed) * DuckScaling::ComputeBossMoveSpeedMult(SafeThreat));
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute(), Speed);
	GetCharacterMovement()->MaxWalkSpeed = Speed;
	if (Form == EDuckBossForm::Caldera)
	{
		GetCharacterMovement()->GravityScale = 4.8f;
		GetCharacterMovement()->AirControl = 0.f;
	}

	DisplayTitle = GetStageBossTitle(StageIndex);
	BossPhase = 1;

	SyncBossStateToGameState();
}

void ADuckBossCharacter::MulticastPlayBossSfx_Implementation(FName SfxAssetPath, float Volume, float Pitch)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer || SfxAssetPath.IsNone())
	{
		return;
	}
	if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *SfxAssetPath.ToString()))
	{
		UGameplayStatics::PlaySoundAtLocation(World, Sound, GetActorLocation(), Volume, Pitch);
	}
}

void ADuckBossCharacter::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	Super::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);

	if (!HasAuthority() || !AttributeSet || !AbilitySystemComponent || IsDead()) return;

	const float HP = GetHealthPercent();
	const float Phase3Threshold = (Form == EDuckBossForm::Malcor) ? 0.35f : 0.30f;
	const int32 TargetPhase = HP <= Phase3Threshold ? 3 : (HP <= 0.65f ? 2 : 1);
	if (TargetPhase > BossPhase)
	{
		const int32 NextPhase = BossPhase + 1;
		const float Threshold = (NextPhase == 2) ? 0.65f : Phase3Threshold;
		const float ClampedHP = FMath::Max(1.f, AttributeSet->GetMaxHealth() * Threshold);
		if (PreHitHealth > ClampedHP)
		{
			BossPhase = NextPhase;
			if (AttributeSet->GetHealth() < ClampedHP)
			{
				AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), ClampedHP);
			}
			AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 0.55f, 1.f);
		}
		else
		{
			BossPhase = TargetPhase;
		}
		MulticastSpawnVfx(GetCharacterMovement()->GetActorFeetLocation(), GetSpellColor(), 90.f, 780.f, .52f, EDuckVfxShape::ShockwaveRing);
		MulticastPlayBossSfx(TEXT("/Game/Duck/Audio/SFX_PylonShatter.SFX_PylonShatter"), .85f, .82f);
		SyncBossStateToGameState();
	}
}

ADuckPlayerCharacter* ADuckBossCharacter::FindNearestLivingPlayer() const
{
	if (!GetWorld()) return nullptr;
	ADuckPlayerCharacter* Target = nullptr;
	double BestDistance = UE_DOUBLE_BIG_NUMBER;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead()) continue;
		const double Distance = FVector::DistSquared(GetActorLocation(), It->GetActorLocation());
		if (Distance < BestDistance)
		{
			BestDistance = Distance;
			Target = *It;
		}
	}
	return Target;
}

ADuckPlayerCharacter* ADuckBossCharacter::GetFocusTarget() const
{
	ADuckPlayerCharacter* Focus = FocusTarget.Get();
	return Focus && !Focus->IsDead() ? Focus : FindNearestLivingPlayer();
}

void ADuckBossCharacter::AdvanceFocus()
{
	// Whoever stands closest would otherwise draw every cast. Take turns, and hold
	// one target for a whole move so its tell stays readable.
	TArray<ADuckPlayerCharacter*, TInlineAllocator<4>> Living;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsDead()) Living.Add(*It);
	}
	if (Living.Num() < 2)
	{
		FocusTarget.Reset();
		return;
	}
	const int32 Current = Living.IndexOfByKey(FocusTarget.Get());
	FocusTarget = Current == INDEX_NONE ? FindNearestLivingPlayer() : Living[(Current + 1) % Living.Num()];
}

FVector ADuckBossCharacter::PredictTargetLocation(const ADuckPlayerCharacter* Target, float ProjectileSpeed, float LeadFraction) const
{
	if (!Target) return GetActorLocation();
	const FVector TargetLoc = Target->GetActorLocation();
	const double Dist2D = FVector::Dist2D(GetActorLocation(), TargetLoc);
	const float FlightTime = FMath::Clamp(static_cast<float>(Dist2D) / FMath::Max(450.f, ProjectileSpeed), 0.f, 1.15f);
	FVector Vel2D = Target->GetVelocity();
	Vel2D.Z = 0.f;
	FVector Predicted = TargetLoc + Vel2D * (FlightTime * FMath::Clamp(LeadFraction, 0.f, 1.f));
	const FVector FromCenter = Predicted - ArenaCenter;
	const double MaxR = ADuckWorldBuilder::BossFloorRadius - 240.0;
	if (FromCenter.Size2D() > MaxR)
	{
		const FVector Clamped2D = FromCenter.GetSafeNormal2D() * MaxR;
		Predicted.X = ArenaCenter.X + Clamped2D.X;
		Predicted.Y = ArenaCenter.Y + Clamped2D.Y;
	}
	Predicted.Z = TargetLoc.Z;
	return Predicted;
}

bool ADuckBossCharacter::ProjectToBossFloor(const FVector& Point, FVector& OutFloorPoint) const
{
	if (!GetWorld()) return false;
	if (FVector::Dist2D(Point, ArenaCenter) > ADuckWorldBuilder::BossFloorRadius - 80.f) return false;
	FHitResult Floor;
	if (!GetWorld()->LineTraceSingleByObjectType(Floor, Point + FVector::UpVector * 420.f,
		Point - FVector::UpVector * 1800.f, FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		return false;
	}
	if (Floor.ImpactNormal.Z < 0.70f || Floor.ImpactPoint.Z < ArenaCenter.Z - 320.f) return false;
	OutFloorPoint = Floor.ImpactPoint;
	return true;
}

ADuckHazardZone* ADuckBossCharacter::SpawnBossHazard(
	const FVector& FloorPoint,
	float Radius,
	float Delay,
	float ActiveDuration,
	float DamageScale,
	EDuckHazardVisualStyle Style,
	FGameplayTag Element,
	bool bChill,
	bool bKnockback,
	float KnockbackStrength,
	FName SfxPath,
	float SfxPitch)
{
	if (!GetWorld() || !AttributeSet) return nullptr;
	const FTransform Pose(FRotator::ZeroRotator, FloorPoint);
	ADuckHazardZone* Seal = GetWorld()->SpawnActorDeferred<ADuckHazardZone>(
		ADuckHazardZone::StaticClass(), Pose, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Seal) return nullptr;

	Seal->ConfigureHazard(
		this,
		Radius,
		Delay,
		ActiveDuration,
		AttributeSet->GetAttackPower() * DamageScale,
		true,
		false,
		GetSpellColor(),
		Element,
		bChill);
	const EDuckHazardVisualStyle RefinedStyle = DuckBoss::RefineBossHazardStyle(Form, Style, Element, ActiveDuration);
	Seal->ConfigureBossStyle(RefinedStyle, bKnockback, KnockbackStrength);
	Seal->BlastSound = SfxPath;
	Seal->BlastVolume = 0.85f;
	Seal->BlastPitch = SfxPitch;
	Seal->FinishSpawning(Pose);
	return Seal;
}

ADuckProjectile* ADuckBossCharacter::SpawnBossProjectile(
	const FVector& Origin,
	const FRotator& Rot,
	float Speed,
	float DamageScale,
	FGameplayTag Element,
	EDuckProjectileStyle Style,
	float VisualScale,
	float CurveRate,
	float Accel,
	float CurveFade,
	float HitRadius,
	bool bChill,
	AActor* Homing,
	float HomingRate,
	float HomingMaxDur)
{
	if (!GetWorld()) return nullptr;
	const FTransform Pose(Rot, Origin);
	ADuckProjectile* Bolt = GetWorld()->SpawnActorDeferred<ADuckProjectile>(
		ADuckProjectile::StaticClass(), Pose, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (!Bolt) return nullptr;

	Bolt->MovementComp->bInitialVelocityInLocalSpace = false;
	Bolt->ConfigureProjectile(this, 0.f, DamageScale, Speed, GetSpellColor(), false, Element, 0.f);
	Bolt->ConfigureBossTrajectory(
		Style,
		VisualScale,
		CurveRate,
		Accel,
		CurveFade,
		HitRadius,
		bChill,
		Homing,
		HomingRate,
		HomingMaxDur,
		FMath::Max(Speed * 1.4f, 3200.f));
	Bolt->SetLifeSpan(4.2f);
	Bolt->FinishSpawning(Pose);
	return Bolt;
}

void ADuckBossCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (IsDead() || !HasAuthority()) return;

	if (GetActorLocation().Z < ADuckWorldBuilder::FallRescueZ)
	{
		GetCharacterMovement()->StopMovementImmediately();
		SetActorLocation(ArenaCenter + FVector::UpVector * 170.f, false, nullptr, ETeleportType::TeleportPhysics);
		ResetMove(0.8f);
	}
	TickFight(DeltaTime);
	SyncBossStateToGameState();
}

void ADuckBossCharacter::ResetMove(float Delay)
{
}

void ADuckBossCharacter::TickFight(float DeltaTime)
{
}

FString ADuckBossCharacter::GetTell() const
{
	return FString();
}

void ADuckBossCharacter::SyncBossStateToGameState()
{
	if (ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>())
	{
		FString Hint = FString::Printf(TEXT("PHASE %d"), BossPhase);
		if (const FString Tell = GetTell(); !Tell.IsEmpty()) Hint += TEXT("  —  ") + Tell;
		GS->UpdateBossHudState(true, DisplayTitle, Hint, GetHealthPercent(), IsMasked());
	}
}

void ADuckBossCharacter::HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage)
{
	if (!HasAuthority()) return;

	// Delayed casts must never detonate under the party while they collect loot.
	for (TActorIterator<ADuckHazardZone> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}
	for (TActorIterator<ADuckProjectile> It(GetWorld()); It; ++It)
	{
		if (It->GetOwner() == this) It->Destroy();
	}

	if (ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>())
	{
		GS->UpdateBossHudState(false, TEXT(""), TEXT(""), 0.f, false);
	}

	MulticastSpawnVfx(GetActorLocation(), FLinearColor(1.0f, 0.85f, 0.2f, 1.f), 80.f, 950.f, 0.85f, EDuckVfxShape::ShockwaveRing);

	if (ADuckGameMode* GM = GetWorld()->GetAuthGameMode<ADuckGameMode>())
	{
		GM->OnBossDefeated(GetActorLocation());
	}

	Super::HandleEnemyDeath(KillerActor, Causer, KillingDamage);
}
