#include "Enemies/DuckMinibossKinds.h"
#include "Enemies/DuckEnemyData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"

namespace
{
	using EAct = EDuckMinibossAct;
	const FLinearColor ElderFire(1.f, .36f, .06f);
	const FLinearColor TortoiseIce(.32f, .82f, 1.f);
	const FLinearColor MantisMoon(.74f, .58f, 1.f);
	const FLinearColor ToadStorm(1.f, .87f, .22f);
	const FLinearColor ToadTongue(1.f, .28f, .42f);

	// --- Emberscale Elder
	constexpr float BreathAimSeconds = .9f;
	constexpr float BreathSeconds = 1.35f;
	constexpr float BreathArc = 48.f;		// Degrees to each side
	constexpr int32 BreathEmbers = 21;
	constexpr float BreathSpeed = 1500.f;
	constexpr float TailAimSeconds = .62f;
	constexpr float TailSwingSeconds = .5f;
	constexpr float ShedAt = .5f;			// Share of its health
	constexpr float ShedScale = .78f;
	constexpr float ShedSpeed = 1.3f;
	constexpr float GoneSeconds = 1.25f;
	constexpr float EmergeSeconds = .6f;

	// --- Glacier Tortoise
	constexpr float SpikeAimSeconds = .75f;
	constexpr int32 SpikeCount = 8;
	constexpr float SpikeGap = 185.f;
	constexpr float SpikeRadius = 105.f;
	constexpr float WithdrawSeconds = .85f;
	constexpr float SpinAimSeconds = .6f;
	constexpr float SpinSpeed = 1450.f;
	constexpr float SpinTurn = 18.f;		// Degrees a second it can still follow a player
	constexpr int32 SpinCount = 3;

	// --- Moonblade Mantis
	constexpr float BladeAimSeconds = .7f;
	constexpr float BladeAngle = 58.f;		// Between the throw and the target. Wider means tighter loops.
	constexpr float BladeSpeed = 1350.f;
	constexpr float MantisDashAim = .55f;
	constexpr float MantisDashSpeed = 2300.f;
	constexpr float ParryRaiseSeconds = .4f;
	constexpr float ParrySeconds = 2.f;
	constexpr float CounterSeconds = .42f;
	constexpr float CounterReach = 950.f;	// Further away it answers with a blade

	// --- Thunder Toad
	constexpr float TongueAimSeconds = .62f;
	constexpr float TongueSeconds = .6f;
	constexpr float TongueShoot = .16f;
	constexpr float LeapAimSeconds = .55f;
	constexpr float StormChargeSeconds = 1.2f;
	constexpr float StormStrikeDelay = .9f;

	const FCollisionObjectQueryParams KindScenery(ECC_WorldStatic);
	FActorSpawnParameters AlwaysSpawn()
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return Params;
	}
	FVector ChestOf(const FVector& ActorLocation) { return ActorLocation - FVector(0.f, 0.f, 24.f); }
	float Ease(float Alpha) { return FMath::SmoothStep(0.f, 1.f, Alpha); }
	/** Where the loop of a thrown blade is after Alpha of its way around. Side is -1 or 1. */
	FVector BladeLoop(const FVector& From, const FVector& Way, float Across, float Side, float Alpha)
	{
		const float Radius = Across / (2.f * FMath::Sin(FMath::DegreesToRadians(BladeAngle)));
		const FVector Start = Way.RotateAngleAxis(Side * BladeAngle, FVector::UpVector);
		const FVector Center = From + Start.RotateAngleAxis(-Side * 90.f, FVector::UpVector) * Radius;
		return Center + (From - Center).RotateAngleAxis(-Side * 360.f * Alpha, FVector::UpVector);
	}
}

// ================================================================ Emberscale Elder

ADuckEmberscaleHusk::ADuckEmberscaleHusk()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	Skin = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Skin"));
	Skin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRootComponent(Skin);
	InitialLifeSpan = Fuse;
}

void ADuckEmberscaleHusk::BeginPlay()
{
	Super::BeginPlay();
	RestScale = GetActorScale3D().X;
	for (const TCHAR* Name : {TEXT("/Game/Duck/Meshes/SM_DuckEmberscaleHusk"), TEXT("/Game/Duck/Meshes/SM_EnemyBorer")})
	{
		if (Skin->GetStaticMesh() || !FPackageName::DoesPackageExist(Name)) continue;
		Skin->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Name));
	}
}

void ADuckEmberscaleHusk::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (const auto* Elder = Cast<ADuckEnemyCharacter>(GetOwner()); HasAuthority() && (!Elder || Elder->IsDead()))
	{
		Destroy();	// Its blast went with the elder
		return;
	}
	if (GetNetMode() == NM_DedicatedServer) return;
	// It breathes in faster and faster.
	const float Age = GetGameTimeSinceCreation();
	const float Alpha = FMath::Clamp(Age / Fuse, 0.f, 1.f);
	const float Swell = 1.f + .42f * Alpha * Alpha + .05f * Alpha * FMath::Sin(Age * (14.f + 34.f * Alpha));
	Skin->SetWorldScale3D(FVector(RestScale * Swell, RestScale * FMath::Lerp(1.f, Swell, 1.5f), RestScale * Swell));
	for (int32 I = 0; I < Skin->GetNumMaterials(); ++I)
	{
		auto* Glow = Cast<UMaterialInstanceDynamic>(Skin->GetMaterial(I));
		if (!Glow) Glow = Skin->CreateAndSetMaterialInstanceDynamic(I);
		if (!Glow) continue;
		Glow->SetScalarParameterValue(TEXT("HitFlash"), .75f * Alpha * (.5f + .5f * FMath::Sin(Age * (10.f + 30.f * Alpha))));
		Glow->SetVectorParameterValue(TEXT("HitFlashColor"), ElderFire * 2.f);
	}
}

ADuckEmberscaleElder::ADuckEmberscaleElder()
{
	GetCapsuleComponent()->InitCapsuleSize(84.f, 105.f);
	Stride = 230.f;
}

void ADuckEmberscaleElder::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckEmberscaleElder, bShed);
}

float ADuckEmberscaleElder::GetBodyScale() const
{
	return Super::GetBodyScale() * (bShed ? ShedScale : 1.f);
}

float ADuckEmberscaleElder::GetEffectiveAttackCooldown() const
{
	return Super::GetEffectiveAttackCooldown() * (bShed ? .7f : 1.f);
}

void ADuckEmberscaleElder::MountBody(FString& AuraPath)
{
	AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Magma.NS_EnemyAura_Magma");
	LocomotionGait = EDuckLocomotionGait::BehemothStomp;
	CrownBaseZ = 270.f;
	MountRig(TEXT("SM_EnemyBorer"), 1.7f, {FVector(90, 0, 116), FVector(-90, 0, 82), FVector(62, 0, 90), FVector(-66, 0, 84)});
}

FVector ADuckEmberscaleElder::ChooseMove(float Distance, const FVector& ToTarget, float Side) const
{
	const FVector Across = FVector::CrossProduct(FVector::UpVector, ToTarget) * Side;
	// After a breath it comes close enough for its tail.
	if (Distance > (LastAttack == 0 ? 270.f : 480.f)) return (ToTarget + Across * .25f).GetSafeNormal();
	// The small one circles, the big one waits for its next breath.
	return Across * (bShed ? .9f : .35f);
}

int32 ADuckEmberscaleElder::ChooseAttack(float Distance) const
{
	return Distance < TailRadius * .92f && (LastAttack != 1 || FMath::RandBool()) ? 1 : 0;
}

void ADuckEmberscaleElder::BeginAttack(int32 Attack, const FVector& Aim)
{
	const int32 Side = FMath::RandBool() ? 1 : -1;
	if (Attack == 1)
	{
		SetAct(EAct::TailAim, TailAimSeconds, Feet(), Side);
		Sound(TEXT("Cry"), TEXT("SFX_ChargerSnort"), .7f, .9f);
		return;
	}
	Embers = 0;
	SetAct(EAct::BreathAim, BreathAimSeconds, Aim, Side);
	Sound(TEXT("Cry"), TEXT("SFX_ChargerSnort"), .9f, .75f);
}

void ADuckEmberscaleElder::TickAct(float DeltaTime)
{
	if (bShedDue)
	{
		Shed();
		return;
	}
	// The sound begins with the breath it draws.
	if (Act.Kind == EAct::BreathAim && Reaches(.36f, DeltaTime)) Sound(TEXT("Attack"), TEXT("SFX_EmberBreath"), 1.f, .8f);
	if (Act.Kind == EAct::TailSwing && Embers == 0 && ActAge() >= .12f)
	{
		Embers = 1;	// Once a swing. The tail is low enough to jump over.
		Blast(Act.Place, TailRadius * GetActorScale3D().X, 1.25f, DuckTags::Damage_Physical, 760.f, 300.f, true);
	}
	if (Act.Kind != EAct::Breath) return;

	const FVector Ahead = GetActorForwardVector().GetSafeNormal2D();
	const float Size = GetActorScale3D().X;
	const int32 Due = FMath::Min(BreathEmbers, FMath::FloorToInt(BreathEmbers * (Act.Duration - ActLeft) / BreathSeconds) + 1);
	for (; Embers < Due; ++Embers)
	{
		const float Swing = Act.Side * FMath::Lerp(BreathArc, -BreathArc, float(Embers) / (BreathEmbers - 1));
		const FVector Way = Ahead.RotateAngleAxis(Swing, FVector::UpVector);
		// The head turns around its neck.
		const FVector From = Feet() + (Ahead * 90.f + Way * 130.f + FVector(0.f, 0.f, 116.f)) * Size;
		const double Gap = FMath::Max(260., FVector::Dist2D(From, Act.Place));
		const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(ChestOf(Act.Place).Z - From.Z, Gap));
		if (auto* Ember = GetWorld()->SpawnActor<ADuckProjectile>(From, FRotator(FMath::Clamp(Pitch, -28.f, 28.f), Way.Rotation().Yaw, 0.f), AlwaysSpawn()))
		{
			Ember->ConfigureProjectile(this, 0.f, .55f, BreathSpeed, ElderFire, false, DuckTags::Damage_Fire, 0.f);
			Ember->ConfigureBossTrajectory(EDuckProjectileStyle::Ember, 2.1f, 0.f, 0.f, 0.f, 20.f);
			Ember->SetLifeSpan(BreathReach * Size / BreathSpeed);
		}
		if (Embers % 4 != 2) continue;
		// The ground catches fire where the breath passes, now near and now far.
		FVector Ground;
		if (!FindGround(Feet() + Way * ((Embers % 8 == 2 ? 430.f : 660.f) * Size), Ground)) continue;
		if (auto* Fire = GetWorld()->SpawnActor<ADuckHazardZone>(Ground + FVector(0, 0, 3), FRotator::ZeroRotator, AlwaysSpawn()))
		{
			Fire->VisualStyle = EDuckHazardVisualStyle::BlazingMagmaPool;
			Fire->bAttackPowerDamage = true;
			Fire->TickInterval = .5f;
			Fire->TickDamageRatio = 1.f;
			Fire->ConfigureHazard(this, 125.f, .45f, 2.8f, .22f, true, false, ElderFire, DuckTags::Damage_Fire);
		}
	}
}

void ADuckEmberscaleElder::ActEnded(EAct Ended)
{
	switch (Ended)
	{
	case EAct::BreathAim:
		SetAct(EAct::Breath, BreathSeconds, Act.Place, Act.Side);
		break;
	case EAct::TailAim:
		Embers = 0;
		SetAct(EAct::TailSwing, TailSwingSeconds, Act.Place, Act.Side);
		Sound(TEXT("Tail"), TEXT("SFX_ClawSwipe"), 1.f, .6f);
		break;
	case EAct::Gone:
		Reappear();
		break;
	default:
		break;
	}
}

bool ADuckEmberscaleElder::CanInterrupt() const
{
	return Act.Kind != EAct::Gone && Act.Kind != EAct::Emerge;
}

void ADuckEmberscaleElder::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	Super::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);
	if (!HasAuthority() || IsDead() || bShed) return;
	const float Floor = FMath::Max(1.f, AttributeSet->GetMaxHealth() * ShedAt);
	if (AttributeSet->GetHealth() > Floor) return;
	// Its health stays here until it has shed, whatever else hits it in the same frame. The skin leaves on the next one.
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Floor);
	bShedDue = Act.Kind != EAct::Gone;	// Already out of its skin then
}

void ADuckEmberscaleElder::Shed()
{
	bShedDue = false;
	const FVector Place = Feet();
	if (auto* Husk = GetWorld()->SpawnActor<ADuckEmberscaleHusk>(ADuckEmberscaleHusk::StaticClass(), FTransform(GetActorRotation(), Place, GetActorScale3D()), AlwaysSpawn())) Husk->SetOwner(this);
	if (auto* Burst = GetWorld()->SpawnActor<ADuckHazardZone>(Place + FVector(0, 0, 3), FRotator::ZeroRotator, AlwaysSpawn()))
	{
		Burst->VisualStyle = EDuckHazardVisualStyle::GroundSpike;
		Burst->bAttackPowerDamage = true;
		Burst->ConfigureHazard(this, HuskRadius, ADuckEmberscaleHusk::Fuse, 0.f, 1.6f, true, false, ElderFire, DuckTags::Damage_Fire);
		Burst->ConfigureBossStyle(EDuckHazardVisualStyle::GroundSpike, true, 620.f);
		Burst->BlastSound = TEXT("/Game/Duck/Audio/SFX_PufferBoom.SFX_PufferBoom");
		Burst->BlastPitch = .75f;
	}
	MulticastSpawnNiagara(Place + FVector(0, 0, 60), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FireNovaBurst.NS_FireNovaBurst")), .9f);
	Sound(TEXT("Special"), TEXT("SFX_BorerDig"), 1.f, .9f);
	SetAct(EAct::Gone, GoneSeconds, Place);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
}

bool ADuckEmberscaleElder::FindExit(FVector& OutFeet) const
{
	TActorIterator<ADuckWorldBuilder> Land(GetWorld());
	const FVector Focus = Prey.IsValid() ? Prey->GetActorLocation() : FVector(Act.Place);
	const float HalfHeight = GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
	for (int32 Attempt = 0; Attempt < 48; ++Attempt)
	{
		FVector Spot = Focus + FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f).Vector() * FMath::FRandRange(620.f, 1050.f);
		if (FVector::Dist2D(Spot, Act.Place) < HuskRadius + 100.f || !FindGround(Spot, Spot)) continue;
		if (FMath::Abs(Spot.Z - Focus.Z) > 420.) continue;
		if (Land && (!Land->IsReachable(FVector2D(Spot)) || !Land->IsClearOfFoliage(Spot, Radius + 25.f))) continue;
		if (GetWorld()->OverlapBlockingTestByChannel(Spot + FVector(0, 0, HalfHeight + 30.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, HalfHeight - 10.f))) continue;
		OutFeet = Spot;
		return true;
	}
	return false;
}

void ADuckEmberscaleElder::Reappear()
{
	FVector Exit;
	// With no room anywhere it digs itself out where it was.
	if (!FindExit(Exit)) Exit = Act.Place;
	bShed = true;
	RefreshEnemyVisuals();
	AbilitySystemComponent->SetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute(), AbilitySystemComponent->GetNumericAttributeBase(UDuckAttributeSet::GetMoveSpeedAttribute()) * ShedSpeed);
	const FVector Face = Prey.IsValid() ? Prey->GetActorLocation() - Exit : GetActorForwardVector();
	SetActorLocationAndRotation(Exit + FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 4.f), FRotator(0.f, Face.Rotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	SetAct(EAct::Emerge, EmergeSeconds, Exit);
	GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	Sound(TEXT("Cry"), TEXT("SFX_BorerErupt"), 1.f, 1.25f);
}

void ADuckEmberscaleElder::OnRep_Act()
{
	ShowGone();
	Super::OnRep_Act();
}

void ADuckEmberscaleElder::ShowGone()
{
	// Hiding the whole actor could drop its relevancy.
	const bool bGone = Act.Kind == EAct::Gone;
	if (StylizedRigRoot->bHiddenInGame != bGone) StylizedRigRoot->SetHiddenInGame(bGone, true);
	if (!IsDead() && Act.Kind != EAct::Dead) SetActorEnableCollision(!bGone);
}

void ADuckEmberscaleElder::ShowAct(float Left)
{
	const float Size = GetActorScale3D().X;
	switch (Act.Kind)
	{
	case EAct::BreathAim:
	{
		// Two lines show how wide the fire will sweep. The bright one is where it starts.
		const FVector From = Mouth(90.f, 60.f);
		const FVector Way = (FVector(Act.Place) - GetActorLocation()).GetSafeNormal2D();
		for (const float Side : {-1.f, 1.f})
		{
			FVector End = From + Way.RotateAngleAxis(Side * BreathArc, FVector::UpVector) * ((BreathReach + 60.f) * Size);
			FVector Ground;
			if (FindGround(End, Ground)) End.Z = Ground.Z + 40.f;
			WarnLine(From, End, Side == Act.Side ? 34.f : 18.f, Left, ElderFire);
		}
		break;
	}
	case EAct::TailAim:
		WarnCircle(Act.Place, TailRadius * Size, Left + .12f, ElderFire, EDuckVfxGroundTheme::Seismic);
		break;
	case EAct::TailSwing:
		for (const float Turn : {0.f, 180.f})
			ADuckVfxBurst::SpawnSlashArc(GetWorld(), FVector(Act.Place) + FVector(0, 0, 45), GetActorRotation() + FRotator(0.f, Turn, 0.f), ElderFire, TailRadius * Size, .34f, Act.Side < 0);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust"), Act.Place, FRotator::ZeroRotator, FVector(4.f));
		break;
	case EAct::Emerge:
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), Act.Place, FRotator::ZeroRotator, FVector(1.1f));
		break;
	default:
		break;
	}
}

void ADuckEmberscaleElder::ComposePose(FDuckMinibossPose& Pose, float DeltaTime)
{
	const float Move = SmoothedMoveAlpha, A = ActAlpha(), Side = Act.Side;
	const float Step = FMath::Sin(StepPhase);
	// The spine swings against the legs, as lizards walk.
	Pose.Rot.Yaw = 8.f * Step * Move;
	Pose.Loc.Z = 4.f * FMath::Abs(FMath::Cos(StepPhase)) * Move + 1.5f * FMath::Sin(LifeClock * 2.1f);
	Pose.Part[2].Yaw = 25.f * Step * Move;
	Pose.Part[3].Yaw = -25.f * Step * Move;
	Pose.Part[0] = FRotator(2.f * FMath::Sin(LifeClock * 1.7f), -10.f * Step * Move + 9.f * (1.f - Move) * FMath::Sin(LifeClock * .8f), 0.f);
	Pose.Part[1].Yaw = 20.f * FMath::Sin(StepPhase - 1.2f) * Move + 13.f * FMath::Sin(LifeClock * 1.3f);
	switch (Act.Kind)
	{
	case EAct::BreathAim:
		// Draws its head back to the side the fire starts from.
		Pose.Rot = FRotator(7.f * Ease(A), 0.f, 0.f);
		Pose.Loc.X = -24.f * Ease(A);
		Pose.Part[0] = FRotator(26.f * Ease(A) + 2.f * A * FMath::Sin(LifeClock * 40.f), Side * BreathArc * Ease(A), 0.f);
		Pose.Part[1] = FRotator(-14.f * A, -Side * 20.f * A, 0.f);
		break;
	case EAct::Breath:
		Pose.Rot = FRotator(-3.f, Side * FMath::Lerp(8.f, -8.f, A), 0.f);
		Pose.Loc.X = 10.f;
		Pose.Part[0] = FRotator(-5.f + 1.5f * FMath::Sin(LifeClock * 47.f), Side * FMath::Lerp(BreathArc, -BreathArc, A), 0.f);
		break;
	case EAct::TailAim:
		Pose.Loc.Z = -14.f * Ease(A);
		Pose.Rot = FRotator(0.f, -Side * 24.f * Ease(A), 0.f);
		Pose.Part[1] = FRotator(-16.f * A, Side * 58.f * Ease(A), 0.f);
		Pose.Part[0].Yaw = -Side * 26.f * A;
		break;
	case EAct::TailSwing:
		Pose.Spin = Side * 360.f * Ease(FMath::Min(1.f, A * 1.15f));
		Pose.Loc.Z = -10.f;
		Pose.Part[1] = FRotator(4.f, -Side * 34.f * (1.f - A), 0.f);
		break;
	case EAct::Emerge:
		Pose.Loc.Z = -170.f * FMath::Square(1.f - FMath::Min(1.f, A * 1.5f));
		Pose.Rot.Pitch = 34.f * FMath::Square(1.f - A);
		Pose.Part[0].Pitch = 24.f * (1.f - A);
		break;
	default:
		break;
	}
}

// ================================================================ Glacier Tortoise

ADuckGlacierTortoise::ADuckGlacierTortoise()
{
	GetCapsuleComponent()->InitCapsuleSize(92.f, 112.f);
	Stride = 170.f;
	RushReach = 62.f;
}

void ADuckGlacierTortoise::MountBody(FString& AuraPath)
{
	AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Voltaic.NS_EnemyAura_Voltaic");
	LocomotionGait = EDuckLocomotionGait::BehemothStomp;
	CrownBaseZ = 300.f;
	MountRig(TEXT("SM_EnemyBeetle"), 1.9f, {FVector(84, 0, 78), FVector(-100, 0, 70), FVector(74, 0, 64), FVector(-74, 0, 64)});
	MountExtra(Shell, TEXT("SM_DuckGlacierShell"));
}

bool ADuckGlacierTortoise::IsWithdrawn() const
{
	return Act.Kind == EAct::SpinAim || Act.Kind == EAct::Spin || (Act.Kind == EAct::Withdraw && ActAlpha() > .5f);
}

float ADuckGlacierTortoise::GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const
{
	return Super::GetDamageTakenScale(Attacker, Causer) * (Act.Kind == EAct::Flipped ? BellyDamage : IsWithdrawn() ? ShellDamage : 1.f);
}

int32 ADuckGlacierTortoise::ChooseAttack(float Distance) const
{
	return FMath::FRand() < (LastAttack == 1 ? .25f : LastAttack == 0 ? .7f : .45f) ? 1 : 0;
}

void ADuckGlacierTortoise::BeginAttack(int32 Attack, const FVector& Aim)
{
	Sound(TEXT("Cry"), TEXT("SFX_BoulderHeave"), .9f, .8f);
	if (Attack == 1)
	{
		SpinsLeft = SpinCount;
		Sound(TEXT("Special"), TEXT("SFX_WardChime"), 1.f, .7f);
		SetAct(EAct::Withdraw, WithdrawSeconds, Aim);
		return;
	}
	SetAct(EAct::SpikeAim, SpikeAimSeconds, Aim);
}

void ADuckGlacierTortoise::AimSpin(float Seconds)
{
	if (!Prey.IsValid() || Prey->IsDead())
	{
		SetAct(EAct::Unfold, .8f);
		return;
	}
	const FVector Aim = Prey->GetActorLocation();
	SetActorRotation(FRotator(0.f, (Aim - GetActorLocation()).Rotation().Yaw, 0.f));
	SetAct(EAct::SpinAim, Seconds, Aim);
}

void ADuckGlacierTortoise::RaiseSpikes()
{
	Sound(TEXT("Attack"), TEXT("SFX_FrostBreath"), 1.f, .9f);
	const FVector Way = (FVector(Act.Place) - GetActorLocation()).GetSafeNormal2D();
	FVector Last = Feet();
	for (int32 I = 0; I < SpikeCount; ++I)
	{
		FVector Ground = Last;
		const FVector Next = Feet() + Way * (235.f + SpikeGap * I);
		// The line climbs and falls with the land and ends at a cliff or a wall.
		if (!FindGround(FVector(Next.X, Next.Y, Last.Z), Ground) || FMath::Abs(Ground.Z - Last.Z) > 170. ||
			GetWorld()->LineTraceTestByObjectType(Last + FVector(0, 0, 110), Ground + FVector(0, 0, 110), KindScenery)) break;
		Last = Ground;
		if (auto* Spike = GetWorld()->SpawnActor<ADuckHazardZone>(Ground + FVector(0, 0, 3), FRotator(0.f, Way.Rotation().Yaw, 0.f), AlwaysSpawn()))
		{
			Spike->VisualStyle = EDuckHazardVisualStyle::FrostCrystalField;
			Spike->bAttackPowerDamage = true;
			Spike->ChillDuration = 1.6f;
			Spike->ChillSpeedMultiplier = .7f;
			Spike->ConfigureHazard(this, SpikeRadius, .16f + .12f * I, 0.f, .8f, true, false, TortoiseIce, DuckTags::Damage_Frost, true);
			Spike->BlastSound = TEXT("/Game/Duck/Audio/SFX_FrostShatter.SFX_FrostShatter");
			Spike->BlastVolume = .55f;
			Spike->BlastPitch = .85f + .05f * I;
		}
	}
}

void ADuckGlacierTortoise::TickAct(float DeltaTime)
{
	if (Act.Kind != EAct::Spin || !bRushing || !Prey.IsValid() || Prey->IsDead()) return;
	// It drifts after the player a little, less than a sidestep takes.
	const FVector Way = RushVelocity.GetSafeNormal2D(), Wanted = (Prey->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
	if (FVector::DotProduct(Way, Wanted) < .5f) return;
	const float Turn = FMath::ClampAngle(FMath::FindDeltaAngleDegrees(Way.Rotation().Yaw, Wanted.Rotation().Yaw), -SpinTurn * DeltaTime, SpinTurn * DeltaTime);
	RushVelocity = RushVelocity.RotateAngleAxis(Turn, FVector::UpVector);
}

void ADuckGlacierTortoise::ActEnded(EAct Ended)
{
	switch (Ended)
	{
	case EAct::SpikeAim:
		RaiseSpikes();
		SetAct(EAct::SpikeSlam, .75f, Act.Place);
		break;
	case EAct::Withdraw:
		AimSpin(SpinAimSeconds);
		break;
	case EAct::SpinAim:
	{
		const FVector Way = (FVector(Act.Place) - GetActorLocation()).GetSafeNormal2D();
		--SpinsLeft;
		SetAct(EAct::Spin, 3.f, Act.Place);
		// Past the player, so that whoever stands in front of a wall gets it to hit that wall.
		BeginRush(Way * SpinSpeed, FMath::Clamp((FVector::Dist2D(Act.Place, GetActorLocation()) + 520.f) / SpinSpeed, .55f, 1.25f));
		Sound(TEXT("Spin"), TEXT("SFX_ChargerRush"), 1.f, .85f);
		break;
	}
	case EAct::Spin:
		if (bRushing) EndRush(false);
		break;
	case EAct::Flipped:
		SetAct(EAct::Unfold, .55f);
		break;
	default:
		break;
	}
}

void ADuckGlacierTortoise::EndRush(bool bBlocked)
{
	Super::EndRush(bBlocked);
	if (bBlocked)
	{
		SetAct(EAct::Flipped, FlipSeconds, Feet());
		Sound(TEXT("Flip"), TEXT("SFX_StoneSlam"), 1.f, 1.f);
	}
	else if (SpinsLeft > 0 && !AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned)) AimSpin(SpinAimSeconds);
	else SetAct(EAct::Unfold, 1.f);
}

void ADuckGlacierTortoise::RushHit(ADuckPlayerCharacter* Player, const FVector& Way)
{
	MulticastSpawnNiagara(Player->GetActorLocation(), Way.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_FrostShatterBurst.NS_FrostShatterBurst")), .8f);
	Hurt(Player, 1.3f, DuckTags::Damage_Physical, Way * 620.f + FVector(0, 0, 330));
}

void ADuckGlacierTortoise::ShowAct(float Left)
{
	const FVector Way = (FVector(Act.Place) - GetActorLocation()).GetSafeNormal2D();
	switch (Act.Kind)
	{
	case EAct::SpikeAim:
	{
		// A line of small circles where the ice will come up.
		FVector Last = Feet();
		for (int32 I = 0; I < SpikeCount; ++I)
		{
			const FVector Next = Feet() + Way * (235.f + SpikeGap * I);
			FVector Ground;
			if (!FindGround(FVector(Next.X, Next.Y, Last.Z), Ground) || FMath::Abs(Ground.Z - Last.Z) > 170.) break;
			Last = Ground;
			WarnCircle(Ground + FVector(0, 0, 4), SpikeRadius * .8f, Left + .1f, TortoiseIce, EDuckVfxGroundTheme::Frost);
		}
		break;
	}
	case EAct::SpikeSlam:
		ADuckVfxBurst::SpawnBurst(GetWorld(), Mouth(90.f, 6.f), TortoiseIce, 30.f, 190.f, .3f, EDuckVfxShape::ImpactWave);
		break;
	case EAct::SpinAim:
	{
		// As far as it can roll. Stand in front of something solid.
		const FVector From = Feet() + FVector(0, 0, 45);
		FVector End = From + Way * (FVector::Dist2D(Act.Place, GetActorLocation()) + 520.f), Ground;
		if (FindGround(End, Ground)) End.Z = Ground.Z + 45.f;
		WarnLine(From, End, 40.f, Left, TortoiseIce);
		break;
	}
	case EAct::Flipped:
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), Act.Place, FRotator::ZeroRotator, FVector(1.2f));
		ADuckVfxBurst::SpawnBurst(GetWorld(), Act.Place, TortoiseIce, 40.f, 300.f, .4f, EDuckVfxShape::ImpactWave);
		break;
	default:
		break;
	}
}

void ADuckGlacierTortoise::ComposePose(FDuckMinibossPose& Pose, float DeltaTime)
{
	const float Move = SmoothedMoveAlpha, A = ActAlpha();
	const float Step = FMath::Sin(StepPhase);
	Pose.Rot.Roll = 3.5f * Step * Move;
	Pose.Loc.Z = 5.f * FMath::Abs(Step) * Move + 1.5f * FMath::Sin(LifeClock * 1.4f);
	Pose.Part[2].Yaw = 19.f * Step * Move;
	Pose.Part[3].Yaw = -19.f * Step * Move;
	Pose.Part[0] = FRotator(3.f * FMath::Sin(LifeClock * 1.1f), 11.f * (1.f - Move) * FMath::Sin(LifeClock * .6f), 0.f);
	Pose.Part[1].Yaw = 18.f * FMath::Sin(LifeClock * 2.3f);
	switch (Act.Kind)
	{
	case EAct::SpikeAim:
		// Rears up on its hind legs.
		Pose.Rot = FRotator(19.f * Ease(A), 0.f, 0.f);
		Pose.Loc = FVector(-26.f, 0.f, 22.f) * Ease(A);
		Pose.Part[2].Pitch = 34.f * Ease(A);
		Pose.Part[3].Pitch = -17.f * Ease(A);
		Pose.Part[0].Pitch = 16.f * Ease(A);
		break;
	case EAct::SpikeSlam:
		Pose.Rot.Pitch = -9.f * FMath::Exp(-5.f * A);
		Pose.Loc.Z = -13.f * FMath::Exp(-5.f * A);
		Pose.Part[0].Pitch = -14.f * (1.f - A);
		break;
	case EAct::Withdraw:
	case EAct::Unfold:
	{
		const float Out = Act.Kind == EAct::Withdraw ? 1.f - Ease(FMath::Min(1.f, A * 1.8f)) : Ease(FMath::Clamp(A * 1.6f - .25f, 0.f, 1.f));
		Pose.bShell = Out < .06f;
		Pose.Loc.Z = Pose.bShell ? 0.f : -50.f * (1.f - Out);
		for (float& Limb : Pose.PartScale) Limb = Out;
		if (Act.Kind == EAct::Withdraw) SpinYaw = 0.f;
		break;
	}
	case EAct::SpinAim:
		Pose.bShell = true;
		SpinYaw += DeltaTime * FMath::Lerp(260.f, 1100.f, A);
		Pose.Loc = FVector(FMath::Sin(LifeClock * 45.f) * 3.f * A, 0.f, 0.f);
		break;
	case EAct::Spin:
		Pose.bShell = true;
		SpinYaw += DeltaTime * 1500.f;
		Pose.Rot.Roll = 5.f;
		break;
	case EAct::Flipped:
	{
		// On its back with its legs in the air, rocking. It gets ready to roll over near the end.
		const float Over = Ease(FMath::Min(1.f, ActAge() / .4f)) * (1.f - Ease(FMath::Clamp((A - .93f) / .07f, 0.f, 1.f)));
		Pose.Rot = FRotator(3.f * FMath::Sin(LifeClock * 3.1f) * Over, 0.f, 180.f * Over + 9.f * FMath::Sin(LifeClock * 4.3f) * Over);
		Pose.Loc.Z = 200.f * Over + 80.f * FMath::Sin(PI * Over);
		const float Kick = FMath::Sin(LifeClock * 11.f);
		Pose.Part[2] = FRotator(20.f * Kick, 15.f * Kick, 0.f);
		Pose.Part[3] = FRotator(-20.f * Kick, 15.f * Kick, 0.f);
		Pose.Part[0] = FRotator(22.f, 16.f * FMath::Sin(LifeClock * 7.f), 0.f);
		break;
	}
	default:
		break;
	}
	if (Pose.bShell) Pose.Spin = FMath::Fmod(SpinYaw, 360.f);
}

// ================================================================ Moonblade Mantis

ADuckMoonbladeMantis::ADuckMoonbladeMantis()
{
	GetCapsuleComponent()->InitCapsuleSize(66.f, 148.f);
	Stride = 260.f;
	RushReach = 72.f;
	Guard = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Guard"));
	Guard->SetupAttachment(GetCapsuleComponent());
	Guard->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Guard->SetCastShadow(false);
	Guard->SetVisibility(false);
}

void ADuckMoonbladeMantis::MountBody(FString& AuraPath)
{
	AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Void.NS_EnemyAura_Void");
	LocomotionGait = EDuckLocomotionGait::SentinelMarch;
	CrownBaseZ = 375.f;
	MountRig(TEXT("SM_EnemySwarmer"), 1.7f, {FVector(32, -24, 226), FVector(32, 24, 226), FVector(6, 0, 130), FVector(-34, 0, 130)});
	Guard->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	if (auto* Glass = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckEnergyShield.M_DuckEnergyShield")))
	{
		GuardGlow = UMaterialInstanceDynamic::Create(Glass, this);
		GuardGlow->SetVectorParameterValue(TEXT("ShieldColor"), FLinearColor(.45f, .75f, 1.f));
		Guard->SetMaterial(0, GuardGlow);
	}
}

float ADuckMoonbladeMantis::GetDamageTakenScale(const AActor* Attacker, const AActor* Causer) const
{
	return Super::GetDamageTakenScale(Attacker, Causer) * (IsParrying() ? ParryDamage : Act.Kind == EAct::ParryEnd ? OpenDamage : 1.f);
}

FVector ADuckMoonbladeMantis::ChooseMove(float Distance, const FVector& ToTarget, float Side) const
{
	// Stalks sideways at the edge of its dash.
	const FVector Across = FVector::CrossProduct(FVector::UpVector, ToTarget) * Side;
	return (ToTarget * (Distance > 760.f ? 1.f : Distance < 420.f ? -.45f : .05f) + Across * .75f).GetSafeNormal();
}

int32 ADuckMoonbladeMantis::ChooseAttack(float Distance) const
{
	const float Weights[] = {Distance < 420.f ? .6f : 1.4f, 1.f, Distance < 700.f ? 1.2f : .6f};
	float Total = 0.f;
	int32 Pick = 0;
	for (int32 I = 0; I < 3; ++I)
	{
		const float Weight = Weights[I] * (I == LastAttack ? .25f : 1.f);
		Total += Weight;
		if (FMath::FRand() * Total < Weight) Pick = I;
	}
	return Pick;
}

void ADuckMoonbladeMantis::BeginAttack(int32 Attack, const FVector& Aim)
{
	bCountering = false;
	switch (Attack)
	{
	case 0:
		SetAct(EAct::BladeAim, BladeAimSeconds, Aim);
		Sound(TEXT("Cry"), TEXT("SFX_ScytheThrow"), .7f, .7f);
		break;
	case 1:
		SetAct(EAct::DashAim, MantisDashAim, DashEnd(Aim));
		Sound(TEXT("Cry"), TEXT("SFX_ShadowCast"), .8f, 1.1f);
		break;
	default:
		SetAct(EAct::ParryRaise, ParryRaiseSeconds, Aim);
		Sound(TEXT("Special"), TEXT("SFX_WardChime"), 1.f, .9f);
		break;
	}
}

FVector ADuckMoonbladeMantis::DashEnd(const FVector& Aim) const
{
	const FVector Way = (Aim - GetActorLocation()) * FVector(1, 1, 0);
	FVector End = GetActorLocation() + Way.GetSafeNormal() * FMath::Clamp(Way.Size() + 240., 420., 1400.), Ground;
	End.Z = Aim.Z;
	if (FindGround(End, Ground)) End.Z = Ground.Z + 60.;
	return End;
}

void ADuckMoonbladeMantis::DashTo(const FVector& End, float Speed)
{
	const FVector Way = (End - GetActorLocation()) * FVector(1, 1, 0);
	SetAct(EAct::Dash, 1.2f, End);
	BeginRush(Way.GetSafeNormal() * Speed, FMath::Clamp(Way.Size() / Speed, .16, .65));
	Sound(TEXT("Attack"), TEXT("SFX_PhantomStep"), 1.f, bCountering ? 1.2f : 1.f);
}

void ADuckMoonbladeMantis::ThrowBlades(const FVector& Aim)
{
	Sound(TEXT("Attack"), TEXT("SFX_ScytheThrow"), 1.f, 1.1f);
	const FVector From = Feet() + FVector(0, 0, 58);
	const FVector Way = (Aim - From).GetSafeNormal2D();
	const float Across = FMath::Clamp(FVector::Dist2D(Aim, From), 420., 1100.);
	const float Radius = Across / (2.f * FMath::Sin(FMath::DegreesToRadians(BladeAngle)));
	for (const float Side : {-1.f, 1.f})
	{
		if (auto* Blade = GetWorld()->SpawnActor<ADuckProjectile>(From, Way.RotateAngleAxis(Side * BladeAngle, FVector::UpVector).Rotation(), AlwaysSpawn()))
		{
			// A full circle through the target and back into its hands.
			Blade->ConfigureProjectile(this, 0.f, .85f, BladeSpeed, MantisMoon, false, DuckTags::Damage_Arcane, 0.f);
			Blade->ConfigureBossTrajectory(EDuckProjectileStyle::Scythe, 1.25f, -Side * FMath::RadiansToDegrees(BladeSpeed / Radius), 0.f, 0.f, 30.f);
			Blade->bSpinHorizontal = true;
			Blade->bHugGround = true;
			Blade->SetLifeSpan(2.f * PI * Radius / BladeSpeed * .97f);
		}
	}
}

void ADuckMoonbladeMantis::ThrowStraightBlade(const FVector& Aim)
{
	const FVector From = Mouth(130.f, 90.f);
	if (auto* Blade = GetWorld()->SpawnActor<ADuckProjectile>(From, (ChestOf(Aim) - From).Rotation(), AlwaysSpawn()))
	{
		Blade->ConfigureProjectile(this, 0.f, 1.f, 2300.f, MantisMoon, false, DuckTags::Damage_Arcane, 0.f);
		Blade->ConfigureBossTrajectory(EDuckProjectileStyle::CrescentWave, 1.3f, 0.f, 0.f, 0.f, 30.f);
		Blade->SetLifeSpan(1.5f);
	}
}

void ADuckMoonbladeMantis::ActEnded(EAct Ended)
{
	switch (Ended)
	{
	case EAct::BladeAim:
		ThrowBlades(Act.Place);
		SetAct(EAct::BladeThrow, .6f, Act.Place);
		break;
	case EAct::DashAim:
		DashTo(Act.Place, MantisDashSpeed);
		break;
	case EAct::Dash:
		if (bRushing) EndRush(false);
		break;
	case EAct::ParryRaise:
		SetAct(EAct::Parry, ParrySeconds, Act.Place);
		break;
	case EAct::Parry:
		// Nobody fell for it. Now it is open.
		SetAct(EAct::ParryEnd, 1.25f);
		break;
	case EAct::Counter:
		if (FVector::Dist2D(Act.Place, GetActorLocation()) <= CounterReach + 240.f) DashTo(Act.Place, 2700.f);
		else
		{
			ThrowStraightBlade(FVector(Act.Place) + FVector(0, 0, 40));
			Sound(TEXT("Attack"), TEXT("SFX_EnergyWaveSlash"), 1.f, 1.1f);
			SetAct(EAct::BladeThrow, .6f, Act.Place);
		}
		break;
	default:
		break;
	}
}

void ADuckMoonbladeMantis::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	Super::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);
	auto* Attacker = Cast<ADuckPlayerCharacter>(InstigatorActor);
	if (!HasAuthority() || IsDead() || !IsParrying() || !Attacker || Attacker->IsDead()) return;
	// Only blows and shots count. Burning ground and relics that work on their own do not set it off.
	const auto* Hand = Attacker->GetDuckASC();
	if (!Hand || !Hand->GetCurrentHit().GetSource().IsNone() || Hand->GetCurrentHit().Coefficient <= 0.f) return;

	Prey = Attacker;
	bCountering = true;
	const FVector Aim = Attacker->GetActorLocation();
	SetActorRotation(FRotator(0.f, (Aim - GetActorLocation()).Rotation().Yaw, 0.f));
	const bool bNear = FVector::Dist2D(Aim, GetActorLocation()) <= CounterReach;
	// Locked now, so a step aside still avoids it.
	SetAct(EAct::Counter, CounterSeconds, bNear ? DashEnd(Aim) : Aim - FVector(0, 0, 40));
	MulticastSpawnNiagara(HitLocation, GetActorRotation(), FName(TEXT("/Game/Duck/VFX/NS_SlashSparks.NS_SlashSparks")), 1.8f);
	MulticastWorldSfx(FName(TEXT("/Game/Duck/Audio/SFX_MirrorReflect.SFX_MirrorReflect")), GetActorLocation(), 1.f, .8f);
}

void ADuckMoonbladeMantis::EndRush(bool bBlocked)
{
	Super::EndRush(bBlocked);
	bCountering = false;
	SetAct(EAct::DashEnd, bBlocked ? 1.1f : .7f);
}

void ADuckMoonbladeMantis::RushHit(ADuckPlayerCharacter* Player, const FVector& Way)
{
	MulticastSpawnSlashArc(Player->GetActorLocation(), Way.Rotation(), MantisMoon, 210.f, .28f, FMath::RandBool());
	Hurt(Player, bCountering ? 1.5f : 1.25f, DuckTags::Damage_Physical, Way * 420.f + FVector(0, 0, 220));
}

void ADuckMoonbladeMantis::ShowAct(float Left)
{
	switch (Act.Kind)
	{
	case EAct::BladeAim:
	{
		// The whole way of both blades, out and back.
		const FVector From = Feet() + FVector(0, 0, 58);
		const FVector Way = (FVector(Act.Place) - From).GetSafeNormal2D();
		const float Across = FMath::Clamp(FVector::Dist2D(Act.Place, From), 420., 1100.);
		constexpr int32 Pieces = 14;
		for (const float Side : {-1.f, 1.f})
		{
			FVector Last = From;
			for (int32 I = 1; I <= Pieces; ++I)
			{
				FVector Next = BladeLoop(From, Way, Across, Side, float(I) / Pieces), Ground;
				if (FindGround(FVector(Next.X, Next.Y, Last.Z), Ground)) Next.Z = Ground.Z + 40.f;
				// Something solid stands in its way, and stops the blade as well.
				if (FMath::Abs(Next.Z - Last.Z) > 130. && I > 1) break;
				WarnLine(Last, Next, 13.f, Left + .15f, MantisMoon);
				Last = Next;
			}
		}
		break;
	}
	case EAct::DashAim:
		WarnLine(Feet() + FVector(0, 0, 60), Act.Place, 30.f, Left, MantisMoon);
		break;
	case EAct::Counter:
		WarnLine(Feet() + FVector(0, 0, 60), Act.Place, 46.f, Left, FLinearColor(1.f, .3f, .55f));
		ADuckVfxBurst::SpawnBurst(GetWorld(), GetActorLocation(), FLinearColor(.5f, .8f, 1.f), 60.f, 260.f, .3f, EDuckVfxShape::SphereBurst);
		break;
	case EAct::Dead:
		Guard->SetVisibility(false);
		break;
	case EAct::Dash:
		for (const bool bReverse : {false, true})
			ADuckVfxBurst::SpawnSlashArc(GetWorld(), Mouth(120.f, 90.f), GetActorRotation(), MantisMoon, 230.f, .3f, bReverse);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst"), GetActorLocation(), GetActorRotation(), FVector(1.5f));
		break;
	default:
		break;
	}
}

void ADuckMoonbladeMantis::ComposePose(FDuckMinibossPose& Pose, float DeltaTime)
{
	const float Move = SmoothedMoveAlpha, A = ActAlpha();
	const float Step = FMath::Sin(StepPhase);
	Pose.Loc.Z = 6.f * FMath::Abs(FMath::Cos(StepPhase)) * Move + 3.f * FMath::Sin(LifeClock * 1.6f);
	// Sways like a leaf in the wind while it waits.
	Pose.Rot.Roll = 3.f * (1.f - Move) * FMath::Sin(LifeClock * 1.1f);
	Pose.Part[2].Yaw = 21.f * Step * Move;
	Pose.Part[3].Yaw = -21.f * Step * Move;
	Pose.Part[0].Pitch = 4.f * FMath::Sin(LifeClock * 1.6f);
	Pose.Part[1].Pitch = 4.f * FMath::Sin(LifeClock * 1.6f + .6f);
	float Glow = 0.f;
	switch (Act.Kind)
	{
	case EAct::BladeAim:
		Pose.Rot.Pitch = 9.f * Ease(A);
		Pose.Part[0] = FRotator(62.f, -38.f, 0.f) * Ease(A);
		Pose.Part[1] = FRotator(62.f, 38.f, 0.f) * Ease(A);
		break;
	case EAct::BladeThrow:
	{
		const float Settle = 1.f - Ease(A);
		Pose.Rot.Pitch = -10.f * Settle;
		Pose.Part[0] = FRotator(-42.f, 30.f, 0.f) * Settle;
		Pose.Part[1] = FRotator(-42.f, -30.f, 0.f) * Settle;
		break;
	}
	case EAct::DashAim:
		Pose.Rot.Pitch = -13.f * Ease(A);
		Pose.Loc = FVector(-34.f, 0.f, -20.f) * Ease(A);
		Pose.Part[0] = FRotator(38.f, -58.f, 0.f) * Ease(A);
		Pose.Part[1] = FRotator(38.f, 58.f, 0.f) * Ease(A);
		break;
	case EAct::Counter:
		Pose.Rot.Pitch = 11.f;
		Pose.Part[0] = FRotator(72.f, -64.f, 0.f);
		Pose.Part[1] = FRotator(72.f, 64.f, 0.f);
		Glow = 1.f - A;
		break;
	case EAct::Dash:
		Pose.Rot.Pitch = -18.f;
		Pose.Loc.Z = -24.f;
		Pose.Part[0] = FRotator(-24.f, 34.f, 0.f);
		Pose.Part[1] = FRotator(-24.f, -34.f, 0.f);
		Pose.Part[2].Pitch = Pose.Part[3].Pitch = -26.f;
		break;
	case EAct::DashEnd:
		Pose.Rot.Pitch = -8.f * (1.f - A);
		Pose.Part[0] = Pose.Part[1] = FRotator(-20.f * (1.f - A), 0.f, 0.f);
		break;
	case EAct::ParryRaise:
	case EAct::Parry:
	{
		// Blades crossed before its face.
		const float Up = Act.Kind == EAct::Parry ? 1.f : Ease(A);
		Pose.Rot.Pitch = 5.f * Up;
		Pose.Loc.Z = -10.f * Up;
		Pose.Part[0] = FRotator(40.f, 32.f, 0.f) * Up;
		Pose.Part[1] = FRotator(40.f, -32.f, 0.f) * Up;
		Glow = Act.Kind == EAct::Parry ? 1.f + .22f * FMath::Sin(LifeClock * 9.f) : .35f * A;
		break;
	}
	case EAct::ParryEnd:
	{
		// Tired: head and blades hang.
		const float Tired = FMath::Sin(PI * FMath::Min(1.f, .15f + A * .85f));
		Pose.Rot.Pitch = -14.f * Tired;
		Pose.Loc.Z = -20.f * Tired;
		Pose.Part[0] = Pose.Part[1] = FRotator(-30.f * Tired, 0.f, 0.f);
		break;
	}
	default:
		break;
	}
	Guard->SetVisibility(Glow > .02f);
	if (Glow > .02f && GuardGlow)
	{
		Guard->SetRelativeScale3D(FVector(2.7f, 2.7f, 3.3f) * (.92f + .08f * Glow));
		GuardGlow->SetScalarParameterValue(TEXT("OpacityScale"), .85f * Glow);
		GuardGlow->SetScalarParameterValue(TEXT("PulseSpeed"), 3.f);
	}
}

// ================================================================ Thunder Toad

ADuckThunderToad::ADuckThunderToad()
{
	GetCapsuleComponent()->InitCapsuleSize(90.f, 100.f);
	Stride = 300.f;
	TongueMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TongueMesh"));
	TongueTip = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TongueTip"));
	for (UStaticMeshComponent* Piece : {TongueMesh.Get(), TongueTip.Get()})
	{
		Piece->SetupAttachment(GetCapsuleComponent());
		Piece->SetUsingAbsoluteLocation(true);
		Piece->SetUsingAbsoluteRotation(true);
		Piece->SetUsingAbsoluteScale(true);
		Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Piece->SetVisibility(false);
	}
}

void ADuckThunderToad::MountBody(FString& AuraPath)
{
	AuraPath = TEXT("/Game/Duck/VFX/NS_EnemyAura_Voltaic.NS_EnemyAura_Voltaic");
	LocomotionGait = EDuckLocomotionGait::BehemothStomp;
	CrownBaseZ = 315.f;
	MountRig(TEXT("SM_EnemyPuffer"), 2.1f, {FVector(-64, -72, 66), FVector(-64, 72, 66), FVector(58, 0, 72), FVector(16, 0, 92)});
	MountExtra(TongueMesh, TEXT("SM_DuckToadTongue"));
	MountExtra(TongueTip, TEXT("SM_DuckToadTongueTip"));
	bTongueAlongX = TongueMesh->GetStaticMesh() != nullptr;
	if (bTongueAlongX) return;
	TongueMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	TongueTip->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	if (auto* Flesh = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized")))
	{
		auto* Pink = UMaterialInstanceDynamic::Create(Flesh, this);
		Pink->SetVectorParameterValue(TEXT("Color"), ToadTongue);
		Pink->SetVectorParameterValue(TEXT("BaseColor"), ToadTongue);
		TongueMesh->SetMaterial(0, Pink);
		TongueTip->SetMaterial(0, Pink);
	}
}

float ADuckThunderToad::GetEffectiveAttackCooldown() const
{
	return bPulledSomeone ? .3f : Super::GetEffectiveAttackCooldown();
}

int32 ADuckThunderToad::ChooseAttack(float Distance) const
{
	if (bPulledSomeone) return 2;
	const float Weights[] = {Distance > 300.f && Distance < TongueReach * .92f ? 1.2f : 0.f, 1.f, Distance < StormRadius * .95f ? 1.5f : 0.f};
	float Total = 0.f;
	int32 Pick = 1;
	for (int32 I = 0; I < 3; ++I)
	{
		const float Weight = Weights[I] * (I == LastAttack ? .25f : 1.f);
		if (Weight <= 0.f) continue;
		Total += Weight;
		if (FMath::FRand() * Total < Weight) Pick = I;
	}
	return Pick;
}

void ADuckThunderToad::BeginAttack(int32 Attack, const FVector& Aim)
{
	bPulledSomeone = false;
	Sound(TEXT("Cry"), TEXT("SFX_BorerDig"), 1.f, Attack == 2 ? .7f : 1.1f);
	if (Attack == 0)
	{
		// Straight at where the player stands now. A wall in between shortens it.
		const FVector From = TongueRoot();
		FVector End = From + (ChestOf(Aim) - From).GetSafeNormal() * TongueReach;
		FHitResult Wall;
		if (GetWorld()->LineTraceSingleByObjectType(Wall, From, End, KindScenery)) End = Wall.ImpactPoint;
		SetAct(EAct::TongueAim, TongueAimSeconds, End);
		return;
	}
	if (Attack == 2)
	{
		SetAct(EAct::StormCharge, StormChargeSeconds, Feet());
		return;
	}
	// Half a step ahead of a walking player. Turning around or a dash leaves the circle.
	LeapFlight = FMath::Clamp(FVector::Dist2D(Aim, GetActorLocation()) / 1500.f, .6f, 1.05f);
	const FVector Walk = Prey->GetVelocity().GetClampedToMaxSize2D(700.f) * FVector(1, 1, 0);
	FVector Landing = Feet();
	for (const float Lead : {.55f, 0.f})
	{
		if (FindGround(Aim + Walk * (Lead * (LeapAimSeconds + LeapFlight)), Landing)) break;
	}
	SetAct(EAct::LeapAim, LeapAimSeconds, Landing);
}

float ADuckThunderToad::TongueOut() const
{
	if (Act.Kind != EAct::Tongue) return 0.f;
	const float Age = ActAge();
	return Age < TongueShoot ? Age / TongueShoot : 1.f - FMath::Clamp((Age - .24f) / (TongueSeconds - .3f), 0.f, 1.f);
}

void ADuckThunderToad::TickAct(float DeltaTime)
{
	if (Act.Kind == EAct::Leap && AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned)) bLeapBroken = true;
	// The thunder in the sound comes with the blast.
	if (Act.Kind == EAct::StormCharge && Reaches(.95f, DeltaTime)) Sound(TEXT("Special"), TEXT("SFX_LightningArc"), .8f, 1.4f);
	if (Act.Kind == EAct::Tongue && ActAge() <= TongueShoot + .05f && RushHits.IsEmpty())
	{
		const FVector From = TongueRoot();
		const FVector Tip = FMath::Lerp(From, FVector(Act.Place), FMath::Clamp(ActAge() / TongueShoot, 0.f, 1.f));
		ADuckPlayerCharacter* Caught = nullptr;
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsDead() || !It->IsBodyTouchedBy(From, Tip, 22.f)) continue;
			// The first one on its way
			if (!Caught || FVector::DistSquared(From, It->GetActorLocation()) < FVector::DistSquared(From, Caught->GetActorLocation())) Caught = *It;
		}
		if (Caught)
		{
			RushHits.Add(Caught);
			if (Hurt(Caught, .6f, DuckTags::Damage_Physical))
			{
				// Lands in front of its mouth, not inside it.
				const FVector Way = (GetActorLocation() - Caught->GetActorLocation()) * FVector(1, 1, 0);
				constexpr float Flight = .5f;
				const float Lift = -.5f * Caught->GetCharacterMovement()->GetGravityZ() * Flight;
				Caught->LaunchCharacter(Way.GetSafeNormal() * FMath::Max(0., Way.Size() - 250.) / Flight + FVector(0, 0, Lift), true, true);
				bPulledSomeone = true;
			}
		}
	}
	if (Act.Kind == EAct::Bellyflop)
	{
		// The ring rolls outward. The drawn wave has the same speed.
		auto Edge = [](float Age) { return FMath::Lerp(120.f, RingReach, 1.f - FMath::Square(1.f - FMath::Clamp(Age / RingSeconds, 0.f, 1.f))); };
		const float Age = ActAge(), Outer = Edge(Age) + 25.f, Inner = Edge(Age - DeltaTime) - 45.f;
		if (Age > RingSeconds) return;
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
		{
			ADuckPlayerCharacter* Player = *It;
			const FVector Way = Player->GetCharacterMovement()->GetActorFeetLocation() - FVector(Act.Place);
			if (Player->IsDead() || RingHits.Contains(Player) || Way.Size2D() > Outer || Way.Size2D() < Inner) continue;
			if (Player->GetCharacterMovement()->IsFalling() || FMath::Abs(Way.Z) > 70. + Way.Size2D() * .5) continue;
			if (GetWorld()->LineTraceTestByObjectType(FVector(Act.Place) + FVector(0, 0, 90), Player->GetActorLocation(), KindScenery)) continue;
			RingHits.Add(Player);
			Hurt(Player, .9f, DuckTags::Damage_Lightning, Way.GetSafeNormal2D() * 260.f + FVector(0, 0, 260));
		}
	}
}

void ADuckThunderToad::ActEnded(EAct Ended)
{
	switch (Ended)
	{
	case EAct::TongueAim:
		RushHits.Reset();
		SetAct(EAct::Tongue, TongueSeconds, Act.Place);
		Sound(TEXT("Attack"), TEXT("SFX_SporeSpit"), 1.f, .8f);
		break;
	case EAct::LeapAim:
	{
		const FVector Landing = Act.Place;
		bLeapBroken = false;
		SetAct(EAct::Leap, LeapFlight + 1.6f, Landing);
		Leap(GetLeapVelocity(Landing, LeapFlight, 320.f, 1500.f));
		Sound(TEXT("Leap"), TEXT("SFX_SentinelLeap"), 1.f, .8f);
		break;
	}
	case EAct::Leap:
		bPouncing = false;	// Stuck somewhere on its way
		break;
	case EAct::StormCharge:
		Discharge();
		SetAct(EAct::StormBurst, .8f, Act.Place);
		break;
	default:
		break;
	}
}

void ADuckThunderToad::Landed(const FHitResult& Hit)
{
	ADuckCharacterBase::Landed(Hit);
	if (!HasAuthority() || !bPouncing) return;
	bPouncing = false;
	if (IsDead()) return;
	GetCharacterMovement()->StopMovementImmediately();
	if (bLeapBroken || AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned))
	{
		SetAct(EAct::None);
		return;
	}
	const FVector Center = Feet();
	RingHits.Reset();
	Blast(Center, FlopRadius, 1.35f, DuckTags::Damage_Physical, 480.f, 320.f, false, &RingHits);
	SetAct(EAct::Bellyflop, RingSeconds + .15f, Center);
	Sound(TEXT("Land"), TEXT("SFX_StoneSlam"), 1.f, .85f);
}

void ADuckThunderToad::Discharge()
{
	Sound(TEXT("Thunder"), TEXT("SFX_LightningArc"), 1.f, .7f);
	const FVector Center = Act.Place;	// Where the warning is
	TSet<TWeakObjectPtr<AActor>> Struck;
	Blast(Center, StormRadius, 1.45f, DuckTags::Damage_Lightning, 620.f, 330.f, false, &Struck);
	// Whoever kept away gets a bolt at their feet, with time to walk off.
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		FVector Ground;
		if (It->IsDead() || Struck.Contains(*It) || FVector::Dist2D(It->GetActorLocation(), Center) > 1700. || !FindGround(It->GetActorLocation(), Ground)) continue;
		if (auto* Bolt = GetWorld()->SpawnActor<ADuckHazardZone>(Ground + FVector(0, 0, 3), FRotator::ZeroRotator, AlwaysSpawn()))
		{
			Bolt->VisualStyle = EDuckHazardVisualStyle::SkyLightningStrike;
			Bolt->bAttackPowerDamage = true;
			Bolt->ConfigureHazard(this, 165.f, StormStrikeDelay, 0.f, .9f, true, false, ToadStorm, DuckTags::Damage_Lightning);
		}
	}
}

void ADuckThunderToad::ShowAct(float Left)
{
	switch (Act.Kind)
	{
	case EAct::TongueAim:
		WarnLine(TongueRoot(), Act.Place, 26.f, Left, ToadTongue);
		break;
	case EAct::LeapAim:
		WarnCircle(FVector(Act.Place) + FVector(0, 0, 4), FlopRadius, Left + LeapFlight + .05f, ToadStorm, EDuckVfxGroundTheme::Seismic);
		break;
	case EAct::Dead:
		DrawTongue();	// Away with it
		break;
	case EAct::Bellyflop:
		ADuckVfxBurst::SpawnBurst(GetWorld(), Act.Place, ToadStorm, 120.f, RingReach, RingSeconds, EDuckVfxShape::ImpactWave);
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_MeteorImpact.NS_MeteorImpact"), Act.Place, FRotator::ZeroRotator, FVector(1.4f));
		break;
	case EAct::StormCharge:
		SparkIn = 0.f;
		WarnCircle(FVector(Act.Place) + FVector(0, 0, 4), StormRadius, Left, ToadStorm, EDuckVfxGroundTheme::Lightning);
		break;
	case EAct::StormBurst:
		ADuckVfxBurst::SpawnNiagaraEffect(GetWorld(), TEXT("/Game/Duck/VFX/NS_LightningStrikeBurst.NS_LightningStrikeBurst"), Act.Place, FRotator::ZeroRotator, FVector(2.f));
		ADuckVfxBurst::SpawnBurst(GetWorld(), Act.Place, ToadStorm, 80.f, StormRadius, .4f, EDuckVfxShape::ImpactWave);
		for (int32 I = 0; I < 9; ++I)
		{
			const FVector Way = FRotator(0.f, I * 40.f + 13.f, 0.f).Vector();
			ADuckVfxBurst::SpawnLightningArc(GetWorld(), Mouth(0.f, 110.f), FVector(Act.Place) + Way * StormRadius + FVector(0, 0, 20), ToadStorm, 11.f, .32f, 5);
		}
		break;
	default:
		break;
	}
}

void ADuckThunderToad::DrawTongue()
{
	const float Out = TongueOut();
	TongueMesh->SetVisibility(Out > .02f);
	TongueTip->SetVisibility(Out > .02f);
	if (Out <= .02f) return;
	const FVector From = TongueRoot(), Way = FVector(Act.Place) - From;
	const FVector Tip = From + Way * Out;
	const float Length = Way.Size() * Out;
	if (bTongueAlongX)
	{
		TongueMesh->SetWorldLocationAndRotation(From, Way.Rotation());
		TongueMesh->SetWorldScale3D(FVector(Length / 100.f, 1.7f, 1.7f));
		TongueTip->SetWorldLocationAndRotation(Tip, Way.Rotation());
		TongueTip->SetWorldScale3D(FVector(2.f));
		return;
	}
	TongueMesh->SetWorldLocationAndRotation(From + Way * (Out * .5f), FRotationMatrix::MakeFromZ(Way).Rotator());
	TongueMesh->SetWorldScale3D(FVector(.24f, .24f, Length / 100.f));
	TongueTip->SetWorldLocation(Tip);
	TongueTip->SetWorldScale3D(FVector(.48f));
}

void ADuckThunderToad::ComposePose(FDuckMinibossPose& Pose, float DeltaTime)
{
	const float Move = SmoothedMoveAlpha, A = ActAlpha();
	// Short hops
	const float Hop = FMath::Max(0.f, FMath::Sin(StepPhase)) * Move;
	Pose.Loc.Z = 34.f * Hop + 2.f * FMath::Sin(LifeClock * 1.9f);
	Pose.Rot.Pitch = 8.f * FMath::Cos(StepPhase) * Move;
	Pose.Part[0].Pitch = Pose.Part[1].Pitch = -34.f * Hop;
	Pose.Part[2].Pitch = 24.f * Hop;
	Pose.PartScale[3] = 1.f + .06f * FMath::Sin(LifeClock * 3.3f);
	switch (Act.Kind)
	{
	case EAct::TongueAim:
		Pose.Rot.Pitch = 10.f * Ease(A);
		Pose.Loc.X = -26.f * Ease(A);
		Pose.Part[3].Pitch = -25.f * Ease(A);
		break;
	case EAct::Tongue:
		Pose.Rot.Pitch = -4.f;
		Pose.Loc.X = 18.f * TongueOut();
		Pose.Part[3].Pitch = -27.f;
		break;
	case EAct::LeapAim:
		Pose.Loc.Z = -26.f * Ease(A) + 2.f * A * FMath::Sin(LifeClock * 50.f);
		Pose.Rot.Pitch = 12.f * Ease(A);
		break;
	case EAct::Leap:
	{
		const float Rise = FMath::Clamp(GetVelocity().Z / 700., -1., 1.);
		Pose.Rot.Pitch = 22.f * Rise;
		Pose.Part[0].Pitch = Pose.Part[1].Pitch = -58.f;
		Pose.Part[2].Pitch = 40.f;
		break;
	}
	case EAct::Bellyflop:
	{
		const float Flat = FMath::Exp(-3.2f * A);
		Pose.Loc.Z = -24.f * Flat;
		Pose.Part[0] = FRotator(0.f, -34.f, 0.f) * Flat;
		Pose.Part[1] = FRotator(0.f, 34.f, 0.f) * Flat;
		Pose.PartScale[3] = 1.f + .3f * Flat;
		break;
	}
	case EAct::StormCharge:
	{
		// Swells up while sparks jump over its skin.
		Pose.Size = 1.f + .16f * Ease(A) + .012f * FMath::Sin(LifeClock * (20.f + 40.f * A));
		Pose.PartScale[3] = 1.f + .55f * Ease(A);
		Pose.Rot.Pitch = 9.f * Ease(A);
		SparkIn -= DeltaTime;
		if (SparkIn <= 0.f)
		{
			SparkIn = FMath::Lerp(.2f, .06f, A);
			const FVector Skin = FMath::VRand() * FVector(1, 1, .6f) * 130.f, Core = Mouth(0.f, 120.f);
			ADuckVfxBurst::SpawnLightningArc(GetWorld(), Core + Skin, Core + (Skin + FMath::VRand() * 60.f).GetSafeNormal() * FMath::FRandRange(180.f, 300.f), ToadStorm, 6.f, .16f, 4);
		}
		break;
	}
	case EAct::StormBurst:
		Pose.Size = 1.f - .06f * (1.f - A);
		Pose.Part[3].Pitch = -18.f * (1.f - A);
		break;
	default:
		break;
	}
	DrawTongue();
}
