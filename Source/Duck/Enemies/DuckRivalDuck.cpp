#include "Enemies/DuckRivalDuck.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckSkins.h"
#include "Enemies/DuckEnemyData.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Items/DuckItemData.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckLootChest.h"

namespace
{
	constexpr float ChestReach = 230.f;
	constexpr float NoticeRange = 650.f;	// Closer than this and it turns on you
	constexpr float ChaseRange = 1700.f;	// After being hurt
	const FLinearColor BanditRed(1.f, 0.3f, 0.12f);
}

ADuckRivalDuck::ADuckRivalDuck()
{
	AIControllerClass = ADuckRivalController::StaticClass();
	bAlwaysRelevant = true;	// Everyone gets a marker to it from anywhere
	Sack = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Sack"));
	Sack->SetupAttachment(StylizedRigRoot);
	Sack->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sack->SetRelativeLocation(FVector(-26.f, 0.f, 72.f));
}

void ADuckRivalDuck::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADuckRivalDuck, ClassId);
	DOREPLIFETIME(ADuckRivalDuck, SkinId);
	DOREPLIFETIME(ADuckRivalDuck, Haul);
}

void ADuckRivalDuck::Setup(FName InClassId, FName InSkinId, float ThreatLevel)
{
	ClassId = InClassId;
	SkinId = InSkinId;
	RefreshEnemyVisuals();
	if (EnemyData) InitializeEnemy(EnemyData, ThreatLevel);
	GetCharacterMovement()->SetWalkableFloorAngle(54.f);
	GetCharacterMovement()->MaxStepHeight = 70.f;
}

void ADuckRivalDuck::OnRep_Look()
{
	if (HasActorBegunPlay()) RefreshEnemyVisuals();
}

void ADuckRivalDuck::OnRep_Haul()
{
	Sack->SetRelativeScale3D(FVector(SackScale * (0.85f + 0.13f * FMath::Min<int32>(Haul, 4))));
}

void ADuckRivalDuck::RefreshEnemyVisuals()
{
	const auto* Registry = UDuckContentRegistry::Get(this);
	const FDuckSkinDef* Skin = DuckSkins::Resolve(ClassId, SkinId);
	if (!Registry || !Skin) return;
	const UDuckCharacterClassData* Class = nullptr;
	for (const UDuckCharacterClassData* Entry : Registry->GetAllClasses()) if (Entry && Entry->ClassId == ClassId) Class = Entry;
	if (!Class) return;

	if (!EnemyData)
	{
		// Not in the registry, so patrols never pick it. Each machine makes its own from the replicated look.
		const auto& Rules = DuckBalance::EventRules().Rival;
		EnemyData = NewObject<UDuckEnemyData>(this);
		EnemyData->EnemyId = TEXT("RivalDuck");
		EnemyData->DisplayName = FText::FromString(TEXT("Rival Duck"));
		EnemyData->BehaviorType = EDuckEnemyBehavior::Swarmer;	// Only for its wind-up time. ReleaseAttack is our own.
		EnemyData->BaseHealth = Rules.Health;
		EnemyData->BaseAttackPower = Rules.AttackPower;
		EnemyData->MoveSpeed = Rules.MoveSpeed;
		EnemyData->AttackRange = IsRanged() ? 1100.f : 330.f;
		EnemyData->AttackCooldown = IsRanged() ? 1.5f : 1.25f;
		EnemyData->GoldReward = Rules.Gold;
		EnemyData->RelicDropChance = 0.f;
		EnemyData->PrimaryColor = Skin->Primary;
		EnemyData->AccentColor = BanditRed;
	}
	DressAsHero(Class, Skin);
	HoldWeapon(Class->StartingWeapon, Class);
	PaintWeapon(Skin);

	static const TCHAR* SackPackage = TEXT("/Game/Duck/Meshes/SM_DuckRivalSack");
	if (FPackageName::DoesPackageExist(SackPackage))
	{
		Sack->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Duck/Meshes/SM_DuckRivalSack.SM_DuckRivalSack")));
	}
	else if (UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		Sack->SetStaticMesh(Ball);
		Sack->SetRelativeLocation(FVector(-52.f, 0.f, 66.f));
		SackScale = 0.62f;
		if (auto* Cloth = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Duck/Materials/M_DuckStylized.M_DuckStylized")))
		{
			auto* Leather = UMaterialInstanceDynamic::Create(Cloth, this);
			Leather->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.2f, 0.09f, 0.035f));
			Leather->SetVectorParameterValue(TEXT("BaseColor"), FLinearColor(0.2f, 0.09f, 0.035f));
			Sack->SetMaterial(0, Leather);
		}
	}
	OnRep_Haul();
}

bool ADuckRivalDuck::WasHurt(float Seconds) const
{
	return GetWorld()->GetTimeSeconds() - LastHurt < Seconds;
}

void ADuckRivalDuck::HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation)
{
	Super::HandleDamageTaken(InstigatorActor, Damage, bWasCrit, HitLocation);
	const double Now = GetWorld()->GetTimeSeconds();
	LastHurt = Now;
	if (IsDead() || IsAttackCommitted() || !InstigatorActor || Now - LastDodge < 3. || !GetCharacterMovement()->IsMovingOnGround() ||
		AbilitySystemComponent->HasMatchingGameplayTag(DuckTags::State_Stunned) ||
		FMath::FRand() * 100.f >= DuckBalance::EventRules().Rival.DodgeChancePercent) return;

	const FVector Away = (GetActorLocation() - InstigatorActor->GetActorLocation()).GetSafeNormal2D();
	FVector Side = FVector::CrossProduct(FVector::UpVector, Away) * (FMath::RandBool() ? 1.f : -1.f);
	const auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	const auto* Land = Mode ? Mode->GetWorldBuilder() : nullptr;
	const FVector Feet = GetCharacterMovement()->GetActorFeetLocation();
	auto IsSafe = [&](const FVector& Way)
	{
		const FVector2D XY(Feet + Way * 450.f);
		if (!Land) return true;
		// Its feet follow the slope.
		FVector Normal;
		const FVector Spot(XY, Land->SampleNearZ(FVector(XY, Feet.Z), Feet.Z, Normal));
		return FMath::Abs(Spot.Z - Feet.Z) < 350. && Land->IsReachable(Spot) && Land->IsSafeStandingSpot(Spot);
	};
	if (!IsSafe(Side)) Side = -Side;
	if (!IsSafe(Side)) return;
	LastDodge = Now;
	LaunchCharacter(Side * 1250.f + FVector(0.f, 0.f, 150.f), true, true);
	AbilitySystemComponent->ApplyTimedTagEffect(DuckTags::State_Invulnerable, 0.3f);
	MulticastPlayAnimAction(EDuckAnimAction::DashRoll, 0.36f, BanditRed);
	MulticastSpawnNiagara(GetActorLocation(), Side.Rotation(), FName(TEXT("/Game/Duck/VFX/NS_DashBurst.NS_DashBurst")), 1.f);
	MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_DashWhoosh.SFX_DashWhoosh"), GetActorLocation(), 0.8f, 1.1f);
}

void ADuckRivalDuck::ReleaseAttack(AActor* Target, FVector AimPoint)
{
	const FVector From = GetActorLocation();
	const FVector Flat = (AimPoint - From).GetSafeNormal2D();
	RecoveryTime = 0.35f;
	PlayAttackPulse(BanditRed);
	if (!IsRanged())
	{
		MulticastPlayAnimAction(FMath::RandBool() ? EDuckAnimAction::MeleeSwing1 : EDuckAnimAction::MeleeSwing2, RecoveryTime, BanditRed);
		MulticastSpawnSlashArc(From + Flat * 90.f + FVector(0.f, 0.f, 20.f), Flat.Rotation(), BanditRed, 190.f, 0.24f, FMath::RandBool());
		MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_AttackSwing.SFX_AttackSwing"), From, 0.9f, 0.9f);
		LaunchCharacter(Flat * 1250.f + FVector(0.f, 0.f, 120.f), true, true);
		ClawDirection = Flat;
		ClawTarget = Cast<ADuckPlayerCharacter>(Target);
		ClawTime = RecoveryTime;
		TickClaw(0.f);
		return;
	}
	MulticastPlayAnimAction(EDuckAnimAction::RangedShot, RecoveryTime, BanditRed);
	const FVector Muzzle = From + Flat * 75.f;
	const FRotator Aim = (AimPoint - FVector(0.f, 0.f, 24.f) - Muzzle).Rotation();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	for (const float Yaw : {-9.f, 0.f, 9.f})
	{
		if (auto* Shot = GetWorld()->SpawnActor<ADuckProjectile>(Muzzle, Aim + FRotator(0.f, Yaw, 0.f), Params))
		{
			Shot->ConfigureProjectile(this, 0.f, 0.6f, 1900.f, BanditRed, false, DuckTags::Damage_Physical, 0.f);
		}
	}
	MulticastMuzzleFlash(Muzzle, Aim, BanditRed, 1.f);
}

void ADuckRivalDuck::Blink(const FVector& Location)
{
	if (!HasAuthority()) return;
	auto Smoke = [this](const FVector& At)
	{
		MulticastSpawnVfx(At, FLinearColor(0.35f, 0.3f, 0.42f), 40.f, 230.f, 0.5f, EDuckVfxShape::SphereBurst);
		MulticastSpawnNiagara(At - FVector(0.f, 0.f, 70.f), FRotator::ZeroRotator, FName(TEXT("/Game/Duck/VFX/NS_FootstepDust.NS_FootstepDust")), 3.f);
	};
	Smoke(GetActorLocation());
	GetCharacterMovement()->StopMovementImmediately();
	SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
	Smoke(Location);
	MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ShadowCast.SFX_ShadowCast"), Location, 0.8f, 1.f);
}

// ---------------------------------------------------------------------------

void ADuckRivalController::Tick(float DeltaTime)
{
	AAIController::Tick(DeltaTime);	// Not the pack behaviour of an ordinary enemy
	auto* Duck = Cast<ADuckRivalDuck>(GetPawn());
	if (!Duck || Duck->IsDead() || !Duck->EnemyData) return;

	const auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	const auto* Land = Mode ? Mode->GetWorldBuilder() : nullptr;
	const auto* Move = Duck->GetCharacterMovement();
	const FVector Here = Duck->GetActorLocation();
	SafeCheckIn -= DeltaTime;
	if (SafeCheckIn <= 0.f && Move->IsMovingOnGround() && Land && Land->IsReachable(Move->GetActorFeetLocation()) && Land->IsSafeStandingSpot(Move->GetActorFeetLocation()))
	{
		SafeCheckIn = 0.5f;
		LastSafe = Here;
	}
	if (LastSafe && Here.Z < LastSafe->Z - 600. && Here.Z < ADuckWorldBuilder::MinLandZ)
	{
		// Knocked off the island. A bandit always has a way back.
		Duck->Blink(*LastSafe + FVector(0.f, 0.f, 20.f));
		return;
	}

	AttackTimer += DeltaTime;
	StrafeFlipTimer += DeltaTime;
	if (StrafeFlipTimer >= 1.6f)
	{
		StrafeFlipTimer = 0.f;
		StrafeDir = FMath::RandBool() ? 1.f : -1.f;
	}
	if (Duck->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Stunned) || Duck->IsAttackCommitted()) return;

	AActor* Foe = FindNearestLivingPlayer(Here);
	const double Gap = Foe ? FVector::Dist(Here, Foe->GetActorLocation()) : MAX_dbl;
	const bool bSeen = Foe && !GetWorld()->LineTraceTestByObjectType(Here, Foe->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic));
	FightTime -= DeltaTime;
	if (Foe && ((bSeen && Gap < NoticeRange) || (Duck->WasHurt(1.f) && Gap < ChaseRange))) FightTime = 3.f;

	if (Rift)
	{
		// Run first. Once at the rift it holds its ground until it can leave.
		if (FVector::Dist2D(Here, *Rift) > 420.) Travel(Duck, *Rift, DeltaTime);
		else if (Foe && Gap < 900.) Fight(Duck, Foe, DeltaTime);
		else Walk(Duck, FVector::ZeroVector, Foe ? Foe->GetActorLocation() - Here : *Rift - Here, DeltaTime);
		return;
	}
	if (FightTime > 0.f && Foe)
	{
		LootTime = 0.f;
		ResetProgress();
		Fight(Duck, Foe, DeltaTime);
		return;
	}
	if (!bWantsOut) Loot(Duck, DeltaTime);
}

void ADuckRivalController::Walk(ADuckRivalDuck* Duck, const FVector& Direction, const FVector& Face, float DeltaTime)
{
	if (!Direction.IsNearlyZero()) Duck->AddMovementInput(Direction);
	const float Yaw = Face.GetSafeNormal2D().IsNearlyZero() ? Duck->GetActorRotation().Yaw : Face.Rotation().Yaw;
	Duck->SetActorRotation(FMath::RInterpTo(Duck->GetActorRotation(), FRotator(0.f, Yaw, 0.f), DeltaTime, 9.f));
}

void ADuckRivalController::Travel(ADuckRivalDuck* Duck, const FVector& To, float DeltaTime)
{
	const FVector Here = Duck->GetActorLocation();
	const double Left = FVector::Dist2D(Here, To);
	if (Left < Nearest - 60.)
	{
		Nearest = Left;
		StuckTime = 0.f;
	}
	StuckTime += DeltaTime;
	if (StuckTime > 3.5f)
	{
		// Scenery is in the way. Appear on the near side of the goal.
		ResetProgress();
		const auto* Land = GetWorld()->GetAuthGameMode<ADuckGameMode>()->GetWorldBuilder();
		const FVector2D Near = FVector2D(Here - To).GetSafeNormal();
		for (int32 I = 0; Land && I < 24; ++I)
		{
			const FVector2D XY = FVector2D(To) + Near.GetRotated((I % 2 ? -1. : 1.) * (I % 12) * 15.) * (I < 12 ? 300. : 420.);
			FVector Normal;
			const FVector Ground(XY, Land->SampleNearZ(FVector(XY, To.Z), -500.f, Normal));
			if (Normal.Z < 0.75f || !Land->IsReachable(Ground) || FMath::Abs(Ground.Z - To.Z) > 400. || !Land->IsSafeStandingSpot(Ground) || !Land->IsClearOfFoliage(Ground, 90.f)) continue;
			Duck->Blink(Ground + FVector(0.f, 0.f, Duck->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 6.f));
			return;
		}
		if (Goal.IsValid()) Skipped.Add(Goal);
		Goal.Reset();
		return;
	}
	const FVector Way = GetSteeredDirection(DeltaTime, To, (To - Here).GetSafeNormal2D());
	Walk(Duck, Way, Way, DeltaTime);
}

void ADuckRivalController::Fight(ADuckRivalDuck* Duck, AActor* Foe, float DeltaTime)
{
	const FVector Here = Duck->GetActorLocation();
	const FVector To = Foe->GetActorLocation() - Here;
	const FVector Ahead = To.GetSafeNormal2D();
	const FVector Across = FVector::CrossProduct(FVector::UpVector, Ahead) * StrafeDir;
	const double Gap = To.Size2D();
	const float Range = Duck->EnemyData->AttackRange;
	const bool bReady = AttackTimer >= Duck->GetEffectiveAttackCooldown();
	if (bReady && Gap <= Range && FMath::Abs(To.Z) < 260. && Duck->GetCharacterMovement()->IsMovingOnGround() &&
		!GetWorld()->LineTraceTestByObjectType(Here, Foe->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic)))
	{
		AttackTimer = 0.f;
		Duck->PerformPrimaryEnemyAction(Foe);
		return;
	}
	FVector Want;
	if (Duck->IsRanged()) Want = Gap > Range * 0.8f ? Ahead : Gap < 480. ? Across * 0.6f - Ahead : Across;
	else Want = bReady ? Ahead : Gap < 380. ? Across * 0.8f - Ahead * 0.6f : Across + Ahead * (Gap > 600. ? 1.f : 0.f);
	Walk(Duck, GetSteeredDirection(DeltaTime, Foe->GetActorLocation(), Want.GetSafeNormal()), Ahead, DeltaTime);
}

void ADuckRivalController::PickChest(const FVector& From)
{
	double Best = MAX_dbl;
	auto* Paths = UDuckPathfinder::Get(GetWorld());
	const auto* Field = Paths ? Paths->FindField(From) : nullptr;
	for (TActorIterator<ADuckLootChest> It(GetWorld()); It; ++It)
	{
		// Large chests are too well locked.
		if (It->bIsOpened || It->bGuaranteedRareOrBetter || Skipped.Contains(*It)) continue;
		// The next one along the valley beats one behind the mountain.
		double Dist = FVector::Dist(From, It->GetActorLocation());
		if (Field)
		{
			const double Walk = Paths->GetWalk(*Field, It->GetActorLocation());
			Dist = Walk >= 0. ? Walk : UDuckPathfinder::FieldRange + Dist;
		}
		if (Dist < Best)
		{
			Best = Dist;
			Goal = *It;
		}
	}
	ResetProgress();
}

void ADuckRivalController::Loot(ADuckRivalDuck* Duck, float DeltaTime)
{
	const FVector Here = Duck->GetActorLocation();
	if (!Goal.IsValid() || Goal->bIsOpened)
	{
		Goal.Reset();
		LootTime = 0.f;
		PickChest(Here);
		if (!Goal.IsValid())
		{
			bWantsOut = true;
			return;
		}
	}
	const FVector Chest = Goal->GetActorLocation();
	if (FVector::Dist2D(Here, Chest) > ChestReach)
	{
		LootTime = 0.f;
		Travel(Duck, Chest, DeltaTime);
		return;
	}

	Walk(Duck, FVector::ZeroVector, Chest - Here, DeltaTime);
	const float Before = LootTime;
	LootTime += DeltaTime;
	if (FMath::FloorToInt(Before / 0.7f) != FMath::FloorToInt(LootTime / 0.7f) || Before == 0.f)
	{
		Duck->MulticastPlayAnimAction(EDuckAnimAction::AbilityCast, 0.6f, BanditRed);
		Duck->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_HitImpact.SFX_HitImpact"), Chest, 0.5f, 1.3f);
	}
	if (LootTime < DuckBalance::EventRules().Rival.LootSeconds) return;

	FStolen& Take = Stolen.AddDefaulted_GetRef();
	Take.bEquipment = Goal->bEquipmentChest;
	Take.Relics = Goal->bEquipmentChest ? 0 : Goal->Kind == EDuckChestKind::Twin ? 2 : 1;
	Goal->Rob();
	Duck->SetHaul(Stolen.Num());
	Duck->MulticastPlayAnimAction(EDuckAnimAction::ItemReceive, 0.7f, BanditRed);
	Duck->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack"), Here, 1.f, 0.8f);
	Goal.Reset();
	LootTime = 0.f;
	bWantsOut = Stolen.Num() >= DuckBalance::EventRules().Rival.ChestsToSteal;
}
