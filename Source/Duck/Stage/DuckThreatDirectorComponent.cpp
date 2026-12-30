#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckWorldBuilder.h"
#include "Core/DuckBalance.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckParty.h"
#include "Core/DuckProgression.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckPlaytestSettings.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyAIController.h"
#include "Enemies/DuckEnemyData.h"
#include "Enemies/DuckMiniboss.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "EngineUtils.h"

namespace DuckEncounters
{
	constexpr int32 ShrinePackSize = 4;
	constexpr int32 MaxActiveEnemies = 42;
	constexpr float EliteCostMultiplier = 1.85f;

	enum class ERole { Vanguard, Flank, Support };

	ERole GetRole(EDuckEnemyBehavior Behavior)
	{
		switch (Behavior)
		{
		case EDuckEnemyBehavior::Spitter:
		case EDuckEnemyBehavior::Weaver:
		case EDuckEnemyBehavior::LanternWraith:
		case EDuckEnemyBehavior::MoonMoth:
		case EDuckEnemyBehavior::BellKeeper:
			return ERole::Support;
		case EDuckEnemyBehavior::StormTengu:
		case EDuckEnemyBehavior::RiftBorer:
		case EDuckEnemyBehavior::EmberJackal:
		case EDuckEnemyBehavior::CinderPuffer:
			return ERole::Flank;
		default:
			return ERole::Vanguard;
		}
	}

	UDuckEnemyData* PickEnemy(const UDuckContentRegistry& Registry, int32 StageIndex, float Threat, int32 Players, float Credits, ERole Role, FName LastId)
	{
		// Weighted reservoir sampling keeps the data asset weights meaningful within each role.
		UDuckEnemyData* Pick = nullptr;
		float TotalWeight = 0.f;
		const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive();
		const bool bIgnoreUnlocks = Playtest && Playtest->bIgnoreUnlocks;
		const auto Roster = DuckBalance::StageEnemies(StageIndex);
		const float UnlockThreat = DuckScaling::ClimbedThreat(Threat, Players);
		for (UDuckEnemyData* Data : Registry.GetAllEnemies())
		{
			if (!Data || ADuckMiniboss::IsKind(Data->BehaviorType) || (Playtest && !Playtest->AllowsEnemy(Data->DisplayName))) continue;
			if (!bIgnoreUnlocks && (!Roster.Contains(Data->EnemyId) || Data->MinThreatLevel > UnlockThreat)) continue;
			if (Data->SpawnWeight <= 0.f ||
				Data->DirectorCreditCost <= 0.f || Data->DirectorCreditCost > Credits) continue;

			const float Weight = Data->SpawnWeight * (GetRole(Data->BehaviorType) == Role ? 5.f : 1.f)
				* (LastId == Data->EnemyId ? 0.2f : 1.f);
			TotalWeight += Weight;
			if (!Pick || FMath::FRand() * TotalWeight < Weight) Pick = Data;
		}
		return Pick;
	}

	TArray<ADuckPlayerCharacter*> LivingParty(UWorld* World)
	{
		TArray<ADuckPlayerCharacter*> Party;
		for (TActorIterator<ADuckPlayerCharacter> It(World); It; ++It)
		{
			if (!It->IsDead()) Party.Add(*It);
		}
		return Party;
	}

	bool IsInSight(const ADuckPlayerCharacter& Player, const FVector& Feet, float Height)
	{
		// A remote client's camera isn't rendered on the server. Reconstruct its shoulder
		// view from control rotation, with a generous horizontal margin for turns and lag.
		const FRotator View = Player.GetControlRotation();
		const FVector Eye = Player.IsLocallyControlled() ? Player.FollowCamera->GetComponentLocation()
			: Player.GetActorLocation() + View.RotateVector(Player.CameraBoom->SocketOffset
				- FVector::ForwardVector * Player.CameraBoom->TargetArmLength);
		const FVector Forward = FRotator(0.f, View.Yaw, 0.f).Vector();
		if (FVector::DotProduct(Forward, (Feet - Eye).GetSafeNormal2D()) < 0.25f) return false;

		const FCollisionQueryParams Params(SCENE_QUERY_STAT(DuckPatrolView), true);
		for (const float Fraction : {1.f, 0.45f, 0.08f})
		{
			const FVector Point = Feet + FVector::UpVector * Height * Fraction;
			if (!Player.GetWorld()->LineTraceTestByObjectType(Eye, Point, FCollisionObjectQueryParams(ECC_WorldStatic), Params))
			{
				return true;
			}
		}
		return false;
	}

	/** MaxWalk limits the way on foot to FocusPoint, so nobody enters behind a mountain or across a chasm from it. */
	bool CanEnter(const ADuckWorldBuilder& Land, const TArray<ADuckPlayerCharacter*>& Party, FVector Candidate,
		const UDuckEnemyData& Data, EDuckEliteAffix Affix, bool bShrine, const FVector& FocusPoint, double MaxWalk, FVector& OutLocation)
	{
		const bool bWings = Data.BehaviorType == EDuckEnemyBehavior::Spitter || Data.BehaviorType == EDuckEnemyBehavior::StormTengu;
		const float MinDistance = bShrine ? 520.f : FMath::Clamp(Data.AttackRange + 550.f, 1850.f, 2400.f);
		if (!Land.IsOnStage(FVector2D(Candidate))) return false;
		for (const ADuckPlayerCharacter* Player : Party)
		{
			if (FVector::Dist2D(Candidate, Player->GetActorLocation()) < MinDistance) return false;
		}

		FVector Normal;
		// On the level of the fight, or of their leader, in a hall as well as on the land above it
		Candidate.Z = Land.SampleNearZ(Candidate, -1000.f, Normal);
		if (Candidate.Z < ADuckWorldBuilder::MinLandZ || Normal.Z < (bWings ? 0.6f : 0.78f)) return false;
		if (auto* Paths = UDuckPathfinder::Get(Land.GetWorld()); Paths && Paths->Covers(FocusPoint))
		{
			if (bWings)
			{
				// Any land will do for them, but not a summit far above the fight.
				if (FMath::Abs(Candidate.Z - FocusPoint.Z) > 1800.) return false;
			}
			else
			{
				// All of the body, not only its middle
				for (const FVector& Side : {FVector(140., 0., 0.), FVector(-140., 0., 0.), FVector(0., 140., 0.), FVector(0., -140., 0.), FVector(0., 0., 0.)})
				{
					if (!Land.IsReachable(Candidate + Side)) return false;
				}
				if (const auto* Field = Paths->FindField(FocusPoint))
				{
					const double Walk = Paths->GetWalk(*Field, Candidate);
					if (Walk < 0. || Walk > MaxWalk) return false;
				}
			}
		}

		const float Scale = Data.Scale * (Affix == EDuckEliteAffix::None ? 1.f : 1.28f);
		if (!bShrine)
		{
			for (const ADuckPlayerCharacter* Player : Party)
			{
				if (IsInSight(*Player, Candidate, 260.f * Scale)) return false;
			}
		}
		const UCapsuleComponent* Capsule = GetDefault<ADuckEnemyCharacter>(ADuckMiniboss::ClassFor(&Data))->GetCapsuleComponent();
		const float Girth = FMath::Max(1.f, Capsule->GetUnscaledCapsuleRadius() / 60.f);
		if (!Land.IsClearOfFoliage(Candidate, 90.f * Girth * FMath::Max(Scale, 1.f))) return false;

		// InitializeEnemy scales the capsule *after* SpawnActor. Reserve clearance for
		// both sizes and lift the base just enough for the uphill side of the capsule.
		const float Radius = Capsule->GetUnscaledCapsuleRadius() * FMath::Max(Scale, 1.f);
		const float HalfHeight = Capsule->GetUnscaledCapsuleHalfHeight() * FMath::Max(Scale, 1.f);
		OutLocation = Candidate + FVector::UpVector * (HalfHeight + Radius * (1.f / Normal.Z - 1.f) + 5.f);
		return !Land.GetWorld()->OverlapBlockingTestByChannel(OutLocation, FQuat::Identity, ECC_Pawn,
			FCollisionShape::MakeCapsule(Radius, HalfHeight));
	}

	int32 CountEnemies(UWorld* World)
	{
		int32 Count = 0;
		for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
		{
			if (!It->IsDead() && !It->IsBoss()) ++Count;
		}
		return Count;
	}
}

UDuckThreatDirectorComponent::UDuckThreatDirectorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UDuckThreatDirectorComponent::SetDirectorPaused(bool bPaused)
{
	bIsPaused = bPaused;
	if (bPaused) PackTarget.Reset();
}

void UDuckThreatDirectorComponent::ResetForNewStage(int32 StageIndex)
{
	ClearAllNonBossEnemies();
	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	DirectorCredits = 80.f * (State ? FMath::Max(1.f, State->ThreatLevel) : 1.f);
	// Stage one reuses the layout built behind the menu, before the lobby filled up.
	if (TActorIterator<ADuckWorldBuilder> Land(GetWorld()); Land) Land->RefreshRewardsForParty();
	NextEntryTimer = 0.f;
	// Preserve 7s opening road grace on Stage 1, then hit fast on every subsequent floor.
	StageGraceTimer = StageIndex == 1 ? 7.0f : 2.0f;
	NextPlayerIndex = 0;
	const auto& Big = DuckBalance::MinibossRules();
	MinibossIn = Big.FirstSeconds + FMath::FRandRange(0.f, Big.FirstExtraSeconds);
	LastEnemyId = NAME_None;
	bIsPaused = false;
}

void UDuckThreatDirectorComponent::ClearAllNonBossEnemies()
{
	PackTarget.Reset();
	RoamingEnemies.Reset();
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	TArray<ADuckEnemyCharacter*> ToDestroy;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (!It->IsBoss()) ToDestroy.Add(*It);
	}
	for (ADuckEnemyCharacter* Enemy : ToDestroy) Enemy->Destroy();
}

void UDuckThreatDirectorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!GetOwner() || !GetOwner()->HasAuthority() || bIsPaused) return;
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS || GS->StagePhase != EDuckStagePhase::Exploring) return;

	if (const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive())
	{
		DeltaTime *= Playtest->SpawnRate;
		if (DeltaTime <= 0.f) return;
	}

	TickMinibosses(DeltaTime, GS->ThreatLevel);
	if (StageGraceTimer > 0.f)
	{
		StageGraceTimer -= DeltaTime;
		return;
	}

	// Income grows with threat and party size as in Risk of Rain 2
	const float SafeThreat = FMath::Max(1.f, GS->ThreatLevel);
	const float PartyIncome = DuckParty::DirectorIncomeMult(DuckParty::Size(GetWorld()));
	const float CreditsPerSecond = 9.0f * (1.f + 0.4f * SafeThreat) / 1.4f * PartyIncome;
	const float CreditCap = FMath::Min(1200.f, 180.f * FMath::Pow(SafeThreat, 0.95f)) * PartyIncome;
	DirectorCredits = FMath::Min(DirectorCredits + CreditsPerSecond * DeltaTime, CreditCap);
	NextEntryTimer -= DeltaTime;
	if (NextEntryTimer > 0.f) return;
	NextEntryTimer = 0.75f; // Short retry for blocked ground or a party still in the sanctuary.
	AdvanceEncounter(GS->ThreatLevel);
}

void UDuckThreatDirectorComponent::AdvanceEncounter(float ThreatLevel)
{
	using namespace DuckEncounters;
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(GetWorld());
	TActorIterator<ADuckWorldBuilder> Land(GetWorld());
	if (!Registry || !Land) return;

	const TArray<ADuckPlayerCharacter*> Party = LivingParty(GetWorld());
	if (Party.IsEmpty()) return;
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive();
	const bool bFixedLimit = Playtest && Playtest->bOverrideMaxEnemies;
	const bool bProtectStart = !Playtest && GS->StageIndex == 1 && GS->RunElapsedSeconds < 9.f;

	// A distant patrol left behind by a sprinting party shouldn't fill the cap
	// forever. Shrine guardians belong to the shrine and are never retired here.
	// So does one that has to walk all the way around a mountain.
	auto* Paths = UDuckPathfinder::Get(GetWorld());
	RoamingEnemies.RemoveAllSwap([&Party, Paths](const TWeakObjectPtr<ADuckEnemyCharacter>& Weak)
	{
		ADuckEnemyCharacter* Enemy = Weak.Get();
		if (!Enemy || Enemy->IsDead()) return true;
		const auto* Brain = Cast<ADuckEnemyAIController>(Enemy->GetController());
		// One that strolls about makes room sooner, so there is always somebody around the players.
		const double Range = Brain && !Brain->IsAlert() ? 6500. : 9000.;
		for (const ADuckPlayerCharacter* Player : Party)
		{
			const double Gap = FVector::Dist2D(Player->GetActorLocation(), Enemy->GetActorLocation());
			bool bNear = Gap < Range;
			if (bNear && Gap > 4000. && !Enemy->IsFlyer())
			{
				const auto* Field = Paths ? Paths->FindField(Player->GetActorLocation()) : nullptr;
				bNear = !Field || Paths->GetWalk(*Field, Enemy->GetActorLocation()) >= 0.;
			}
			if (bNear || IsInSight(*Player, Enemy->GetActorLocation(), 180.f)) return false;
		}
		Enemy->Destroy();
		return true;
	});

	// Scale active enemy budget & pack size aggressively right from Stage 1
	const int32 ThreatBonusCap = FMath::FloorToInt(FMath::Log2(FMath::Max(1.f, ThreatLevel)) * 6.5f + ThreatLevel * 1.6f);
	// Budgets follow the connected party, so a downed teammate doesn't thin the fight. Targets come from the living.
	const int32 PartySize = DuckParty::Size(GetWorld());
	const int32 Limit = bFixedLimit ? Playtest->MaxEnemies : FMath::Min(
		MaxActiveEnemies + DuckParty::ExtraActiveEnemies(PartySize) - DuckParty::ShrineGuards(ShrinePackSize, PartySize),
		11 + ThreatBonusCap + DuckParty::ExtraRoamingEnemies(PartySize));
	const int32 Slots = Limit - CountEnemies(GetWorld());
	if (Slots <= 0)
	{
		PackTarget.Reset();
		NextEntryTimer = FMath::FRandRange(2.f, 4.f);
		return;
	}

	ADuckPlayerCharacter* Target = PackTarget.Get();
	if (Target && (Target->IsDead() || FVector::Dist2D(PackOrigin, Target->GetActorLocation()) > 4700.f))
	{
		// A retreating scout should be able to outrun their patrol.
		PackTarget.Reset();
		NextEntryTimer = 3.f;
		return;
	}
	if (!Target)
	{
		// Skip anyone already pinned by close attackers, then send the pack to the least
		// pressed scout. A cluster can hold more enemies than a player off on their own.
		// Ties rotate.
		int32 Best = INDEX_NONE;
		float LowestPressure = 0.f;
		for (int32 Attempt = 0; Attempt < Party.Num(); ++Attempt)
		{
			const int32 Index = (NextPlayerIndex + Attempt) % Party.Num();
			const ADuckPlayerCharacter* Scout = Party[Index];
			if (bProtectStart && FVector::Dist2D(Scout->GetActorLocation(), Land->StageSpawnCenter) < 650.f) continue;
			int32 Nearby = 0;
			for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
			{
				if (!It->IsDead() && FVector::Dist2D(It->GetActorLocation(), Scout->GetActorLocation()) < 1800.f) ++Nearby;
			}
			int32 Pinned = FMath::Min(11, 5 + FMath::FloorToInt(ThreatLevel * 1.5f));
			for (const ADuckPlayerCharacter* Mate : Party)
			{
				if (Mate != Scout && FVector::Dist2D(Mate->GetActorLocation(), Scout->GetActorLocation()) < 1800.f)
				{
					Pinned += DuckParty::Get().RoamingEnemiesPerPlayer;
				}
			}
			if (!bFixedLimit && Nearby >= Pinned) continue;
			const float Pressure = float(Nearby) / Pinned;
			if (Best != INDEX_NONE && Pressure >= LowestPressure) continue;
			Best = Index;
			LowestPressure = Pressure;
		}
		if (Best != INDEX_NONE)
		{
			PackTarget = Party[Best];
			NextPlayerIndex = Best + 1;
		}
		Target = PackTarget.Get();
		if (!Target) return;
		MembersSpawned = 0;
		const int32 MinPack = ThreatLevel < 1.8f ? 3 : 4;
		const int32 MaxPack = ThreatLevel < 1.6f ? 5 : (ThreatLevel < 3.5f ? 6 : (ThreatLevel < 7.5f ? 7 : 8));
		PackSize = FMath::Min(Slots, FMath::RandRange(MinPack, MaxPack));
	}

	const ERole Role = MembersSpawned == 0 ? ERole::Vanguard :
		(MembersSpawned % 2 == 1 ? ERole::Support : ERole::Flank);
	UDuckEnemyData* Pick = PickEnemy(*Registry, GS->StageIndex, ThreatLevel, PartySize, DirectorCredits, Role, LastEnemyId);
	if (!Pick)
	{
		PackTarget.Reset();
		NextEntryTimer = 2.f;
		return;
	}

	// Patrol leaders can roll Elite immediately from minute 0; higher threat adds 2nd and 3rd Elites per pack
	EDuckEliteAffix Affix = EDuckEliteAffix::None;
	const bool bFixedElites = Playtest && Playtest->bOverrideEliteChance;
	const bool bCanRollElite = (MembersSpawned == 0)
		|| (ThreatLevel >= 2.2f && MembersSpawned == 2)
		|| (ThreatLevel >= 6.0f && MembersSpawned == 4);
	if (bFixedElites)
	{
		Affix = RollEliteAffix(ThreatLevel, false);
	}
	else if (bCanRollElite && DirectorCredits >= Pick->DirectorCreditCost * EliteCostMultiplier)
	{
		Affix = RollEliteAffix(ThreatLevel, DuckCampaign::IsFinale(GS->StageIndex) && MembersSpawned == 0);
	}

	const FVector Focus = Target->GetActorLocation();
	const FVector Travel = Target->GetVelocity().Size2D() > 120.f ? Target->GetVelocity() : Target->GetControlRotation().Vector();
	const float Heading = Travel.Rotation().Yaw;
	const float Side = FMath::RandBool() ? 1.f : -1.f;
	const FVector Outward = (PackOrigin - Focus).GetSafeNormal2D();
	const FVector Across(-Outward.Y, Outward.X, 0.f);
	// Valleys leave fewer places out of sight, so look a little longer.
	const int32 Attempts = Paths && Paths->Covers(Focus) ? 32 : 20;
	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		FVector Candidate;
		if (MembersSpawned == 0)
		{
			// Prefer ruins and ridgelines along the route. In an open field, enter
			// from the sides instead of materializing in front of the party.
			const float Arc = Attempt < 9 ? 58.f : (Attempt < 16 ? 120.f : 180.f);
			const float Yaw = Heading + FMath::FRandRange(-Arc, Arc);
			Candidate = Focus + FRotator(0.f, Yaw, 0.f).Vector() * FMath::FRandRange(2450.f, 3850.f);
		}
		else
		{
			const bool bSupport = GetRole(Pick->BehaviorType) == ERole::Support;
			const float Depth = bSupport ? FMath::FRandRange(160.f, 510.f) : FMath::FRandRange(-240.f, 260.f);
			const float Width = FMath::FRandRange(180.f, bSupport ? 420.f : 780.f);
			Candidate = PackOrigin + Outward * Depth + Across * Width * (Attempt % 2 == 0 ? Side : -Side);
			// On a ledge or a road along a wall there may be no room to the sides, only before and behind the leader
			if ((*Land)->GetRegion() && (*Land)->GetRegion()->Rock && Attempt > 7)
			{
				const float Yaw = FMath::FRandRange(-180.f, 180.f);
				Candidate = PackOrigin + FRotator(0.f, Yaw, 0.f).Vector() * FMath::FRandRange(200.f, 700.f);
			}
		}

		FVector Entry;
		if (!CanEnter(**Land, Party, Candidate, *Pick, Affix, false, Focus, 6800., Entry)) continue;
		ADuckEnemyCharacter* Enemy = SpawnSingleEnemy(Pick, Entry, Focus, ThreatLevel, Affix);
		if (!Enemy) continue;
		RoamingEnemies.Add(Enemy);
		LastEnemyId = Pick->EnemyId;
		DirectorCredits -= Pick->DirectorCreditCost * (Affix == EDuckEliteAffix::None || bFixedElites ? 1.f : EliteCostMultiplier);
		if (MembersSpawned == 0)
		{
			PackOrigin = Entry;
			PackLeader = Enemy;
		}
		if (auto* Brain = Cast<ADuckEnemyAIController>(Enemy->GetController())) Brain->StartRoaming(PackLeader.Get());
		++MembersSpawned;
		if (MembersSpawned < PackSize && Slots > 1)
		{
			NextEntryTimer = FMath::FRandRange(0.42f, 1.05f);
			return;
		}
		break;
	}

	// Turning to face an entrance can cut a patrol short. Never force a visible spawn.
	PackTarget.Reset();
	if (MembersSpawned > 0)
	{
		const float Pace = FMath::Clamp(1.04f - FMath::Log2(FMath::Max(1.f, ThreatLevel)) * 0.16f - (PartySize - 1) * 0.06f, 0.35f, 1.f);
		NextEntryTimer = FMath::FRandRange(3.0f, 5.2f) * Pace;
	}
}

int32 UDuckThreatDirectorComponent::CountMinibosses() const
{
	int32 Count = 0;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It) Count += It->IsMiniboss() && !It->IsDead();
	return Count;
}

int32 UDuckThreatDirectorComponent::GetMinibossLimit() const
{
	const auto& Rules = DuckBalance::MinibossRules();
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const bool bLater = (GS && GS->StageIndex > DuckCampaign::Length) || DuckParty::Size(GetWorld()) >= Rules.BigPartyPlayers;
	return bLater ? Rules.MaxAliveLater : Rules.MaxAlive;
}

void UDuckThreatDirectorComponent::TickMinibosses(float DeltaTime, float ThreatLevel)
{
	const auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	// The sandbox has a button for them.
	if (Mode && Mode->IsSandbox()) return;
	// The wait only runs while there is room for another, so beating one always earns a break.
	if (CountMinibosses() >= GetMinibossLimit()) return;
	MinibossIn -= DeltaTime * DuckScaling::DifficultyRules(GS->Difficulty).MinibossRate;
	if (MinibossIn > 0.f) return;
	const auto& Rules = DuckBalance::MinibossRules();
	MinibossIn = SpawnMiniboss(ThreatLevel) ? FMath::FRandRange(Rules.MinSeconds, FMath::Max(Rules.MinSeconds, Rules.MaxSeconds)) : 1.f;
}

ADuckEnemyCharacter* UDuckThreatDirectorComponent::SpawnMiniboss(float ThreatLevel, const UDuckEnemyData* Kind)
{
	using namespace DuckEncounters;
	auto* GS = GetWorld()->GetGameState<ADuckGameState>();
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(GetWorld());
	TActorIterator<ADuckWorldBuilder> Land(GetWorld());
	const TArray<ADuckPlayerCharacter*> Party = LivingParty(GetWorld());
	if (!GetOwner()->HasAuthority() || !GS || !Registry || !Land || Party.IsEmpty()) return nullptr;
	if (!Kind)
	{
		const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive();
		const auto Roster = DuckBalance::StageMinibosses(GS->StageIndex);
		float Total = 0.f;
		for (const UDuckEnemyData* Data : Registry->GetAllEnemies())
		{
			if (!Data || !ADuckMiniboss::IsKind(Data->BehaviorType) || Data->SpawnWeight <= 0.f) continue;
			if (Playtest ? !Playtest->AllowsEnemy(Data->DisplayName) || (!Playtest->bIgnoreUnlocks && !Roster.Contains(Data->EnemyId)) : !Roster.Contains(Data->EnemyId)) continue;
			const float Weight = Data->SpawnWeight * (Data->EnemyId == LastMinibossId ? .3f : 1.f);
			Total += Weight;
			if (FMath::FRand() * Total < Weight) Kind = Data;
		}
		if (!Kind) return nullptr;
	}

	const auto& Rules = DuckBalance::MinibossRules();
	const float Climbed = DuckScaling::ClimbedThreat(ThreatLevel, DuckParty::Size(GetWorld()));
	const bool bElite = Climbed >= Rules.EliteFromThreat && FMath::FRand() * 100.f < Rules.EliteChancePercent;
	const EDuckEliteAffix Affix = bElite ? RollEliteAffix(ThreatLevel, true) : EDuckEliteAffix::None;
	const ADuckPlayerCharacter* Target = Party[FMath::RandHelper(Party.Num())];
	const FVector Focus = Target->GetActorLocation();
	const float Heading = Target->GetControlRotation().Yaw;
	for (int32 Attempt = 0; Attempt < 40; ++Attempt)
	{
		const float Arc = Attempt < 14 ? 100.f : 180.f;
		const FVector Candidate = Focus + FRotator(0.f, Heading + FMath::FRandRange(-Arc, Arc), 0.f).Vector() * FMath::FRandRange(2200.f, 3700.f);
		FVector Entry;
		if (!CanEnter(**Land, Party, Candidate, *Kind, Affix, false, Focus, 6800., Entry)) continue;
		auto* Enemy = Cast<ADuckMiniboss>(SpawnSingleEnemy(Kind, Entry, Focus, ThreatLevel, Affix));
		if (!Enemy) continue;
		RoamingEnemies.Add(Enemy);
		LastMinibossId = Kind->EnemyId;
		GS->SetStageBanner(Enemy->DisplayTitle, Enemy->GetHint(), 5.f);
		Enemy->Announce();
		return Enemy;
	}
	return nullptr;
}

EDuckEliteAffix UDuckThreatDirectorComponent::RollEliteAffix(float ThreatLevel, bool bForceElite) const
{
	const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive();
	const float NaturalEliteChance = FMath::Clamp(0.20f + (1.f - FMath::Exp(-0.35f * FMath::Max(0.f, ThreatLevel - 1.f))) * 0.68f, 0.20f, 0.88f);
	const float EliteChance = Playtest && Playtest->bOverrideEliteChance ? Playtest->EliteChance * 0.01f : NaturalEliteChance;
	if (!bForceElite && FMath::FRand() >= EliteChance) return EDuckEliteAffix::None;
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (GS && DuckCampaign::Stage(GS->StageIndex) == 2) return EDuckEliteAffix::Glacial;
	switch (FMath::RandRange(0, 3))
	{
	case 0: return EDuckEliteAffix::Blazing;
	case 1: return EDuckEliteAffix::Voltaic;
	case 2: return EDuckEliteAffix::Glacial;
	default: return EDuckEliteAffix::Vampiric;
	}
}

TArray<TWeakObjectPtr<ADuckEnemyCharacter>> UDuckThreatDirectorComponent::SpawnAmbushPack(
	const FVector& AroundLocation, float ThreatLevel, bool bForceElites)
{
	using namespace DuckEncounters;
	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> Result;
	if (!GetOwner() || !GetOwner()->HasAuthority() || bIsPaused) return Result;
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS) return Result;
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(GetWorld());
	TActorIterator<ADuckWorldBuilder> Land(GetWorld());
	if (!Registry || !Land) return Result;

	// Summoning is explicit at a blood shrine. Keep the entire challenge synchronous
	// so the shrine can track every guardian and only reward a completed fight.
	const TArray<ADuckPlayerCharacter*> Party = LivingParty(GetWorld());
	const UDuckPlaytestSettings* Playtest = UDuckPlaytestSettings::GetActive();
	const bool bFixedLimit = Playtest && Playtest->bOverrideMaxEnemies;
	const int32 PartySize = DuckParty::Size(GetWorld());
	const int32 Guards = DuckParty::ShrineGuards(ShrinePackSize, PartySize);
	if (Party.IsEmpty() || (!bFixedLimit &&
		CountEnemies(GetWorld()) + Guards > MaxActiveEnemies + DuckParty::ExtraActiveEnemies(PartySize))) return Result;
	const float BaseYaw = FMath::FRandRange(0.f, 360.f);
	FName Previous;
	for (int32 i = 0; i < Guards; ++i)
	{
		UDuckEnemyData* Pick = PickEnemy(*Registry, GS->StageIndex, ThreatLevel + 0.6f, PartySize, MAX_flt,
			i % 2 == 0 ? ERole::Vanguard : ERole::Support, Previous);
		if (!Pick) break;
		const EDuckEliteAffix Affix = RollEliteAffix(ThreatLevel + 1.5f, bForceElites && i < 2);
		for (int32 Attempt = 0; Attempt < 14; ++Attempt)
		{
			const float Arc = Attempt < 6 ? 35.f : 180.f;
			const float Yaw = BaseYaw + i * 360.f / Guards + FMath::FRandRange(-Arc, Arc);
			const FVector Candidate = AroundLocation + FRotator(0.f, Yaw, 0.f).Vector() * FMath::FRandRange(750.f, 1250.f);
			FVector Entry;
			if (!CanEnter(**Land, Party, Candidate, *Pick, Affix, true, AroundLocation, 2200., Entry)) continue;
			if (ADuckEnemyCharacter* Enemy = SpawnSingleEnemy(Pick, Entry, AroundLocation, ThreatLevel + 0.6f, Affix))
			{
				const FLinearColor Color = Affix == EDuckEliteAffix::None ? Pick->AccentColor : DuckColors::GetEliteColor(Affix);
				Enemy->MulticastSpawnVfx(Entry, Color, 20.f, 160.f, 0.4f, EDuckVfxShape::PillarBeam);
				Result.Add(Enemy);
				Previous = Pick->EnemyId;
				break;
			}
		}
	}
	if (!Result.IsEmpty())
	{
		PackTarget.Reset();
		NextEntryTimer = 8.f;
	}
	return Result;
}

ADuckEnemyCharacter* UDuckThreatDirectorComponent::SpawnSingleEnemy(
	const UDuckEnemyData* Data, const FVector& Location, const FVector& FaceTowards, float ThreatLevel, EDuckEliteAffix Affix)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
	const FRotator Facing = (FaceTowards - Location).GetSafeNormal2D().Rotation();
	ADuckEnemyCharacter* Enemy = ADuckMiniboss::Spawn(GetWorld(), Data, Location, Facing, Params);
	if (Enemy)
	{
		const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
		Enemy->InitializeEnemy(const_cast<UDuckEnemyData*>(Data), ThreatLevel, Affix, GS ? static_cast<uint8>(DuckCampaign::Stage(GS->StageIndex)) : 1);
	}
	return Enemy;
}
