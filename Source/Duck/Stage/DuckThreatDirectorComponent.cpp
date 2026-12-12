#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "Core/DuckGameState.h"
#include "Core/DuckContentRegistry.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "Combat/DuckVfxBurst.h"
#include "EngineUtils.h"

UDuckThreatDirectorComponent::UDuckThreatDirectorComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UDuckThreatDirectorComponent::ResetForNewStage(int32 StageIndex)
{
	ClearAllNonBossEnemies();
	DirectorCredits = 28.f + StageIndex * 14.f;
	SpawnWaveTimer = 2.5f;
	// 14s Stage 1 grace so players can inspect [Tab]/[C] and claim the starter relic before waves begin
	StageGraceTimer = (StageIndex == 1) ? 14.0f : 4.5f;
	bIsPaused = false;
}

int32 UDuckThreatDirectorComponent::CountActiveEnemies() const
{
	int32 Count = 0;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (*It && !(*It)->IsDead() && !(*It)->IsBoss())
		{
			Count++;
		}
	}
	return Count;
}

void UDuckThreatDirectorComponent::ClearAllNonBossEnemies()
{
	TArray<ADuckEnemyCharacter*> ToDestroy;
	for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
	{
		if (*It && !(*It)->IsBoss())
		{
			ToDestroy.Add(*It);
		}
	}
	for (ADuckEnemyCharacter* E : ToDestroy)
	{
		E->Destroy();
	}
}

void UDuckThreatDirectorComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!GetOwner() || !GetOwner()->HasAuthority() || bIsPaused) return;

	ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS || GS->StagePhase != EDuckStagePhase::Exploring)
	{
		return;
	}

	// Stage-start spawn grace delay so enemies don't ambush on frame 1
	if (StageGraceTimer > 0.f)
	{
		StageGraceTimer = FMath::Max(0.f, StageGraceTimer - DeltaTime);
		return;
	}

	// Stage-1 Safe Spawn Grace: for the first 25s, delay spawning while all living players remain within 650 uu of StageSpawnCenter
	if (GS->StageIndex == 1 && GS->RunElapsedSeconds < 25.0f)
	{
		FVector SpawnCenter = FVector(0.f, 0.f, 140.f);
		for (TActorIterator<ADuckWorldBuilder> WBIt(GetWorld()); WBIt; ++WBIt)
		{
			if (*WBIt)
			{
				SpawnCenter = (*WBIt)->StageSpawnCenter;
				break;
			}
		}

		bool bAnyPlayerLeftSpawn = false;
		for (TActorIterator<ADuckPlayerCharacter> PlIt(GetWorld()); PlIt; ++PlIt)
		{
			if (*PlIt && !(*PlIt)->IsDead() && FVector::Dist2D((*PlIt)->GetActorLocation(), SpawnCenter) > 650.f)
			{
				bAnyPlayerLeftSpawn = true;
				break;
			}
		}
		if (!bAnyPlayerLeftSpawn)
		{
			return;
		}
	}

	const float Threat = GS->ThreatLevel;
	const float CreditsPerSecond = 4.5f + Threat * 2.2f;
	DirectorCredits = FMath::Min(DirectorCredits + CreditsPerSecond * DeltaTime, 280.f);

	SpawnWaveTimer -= DeltaTime;
	if (SpawnWaveTimer <= 0.f)
	{
		SpawnWaveTimer = FMath::Max(3.5f, 8.0f - Threat * 0.45f);
		if (CountActiveEnemies() < MaxActiveEnemies)
		{
			SpendCreditsOnWave(Threat);
		}
	}
}

EDuckEliteAffix UDuckThreatDirectorComponent::RollEliteAffix(float ThreatLevel, bool bForceElite) const
{
	const float EliteChance = bForceElite ? 1.0f : FMath::Clamp((ThreatLevel - 1.35f) * 0.14f, 0.f, 0.48f);
	if (FMath::FRand() > EliteChance)
	{
		return EDuckEliteAffix::None;
	}

	const int32 Roll = FMath::RandRange(0, 3);
	switch (Roll)
	{
	case 0:  return EDuckEliteAffix::Blazing;
	case 1:  return EDuckEliteAffix::Voltaic;
	case 2:  return EDuckEliteAffix::Glacial;
	default: return EDuckEliteAffix::Vampiric;
	}
}

void UDuckThreatDirectorComponent::SpendCreditsOnWave(float ThreatLevel)
{
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!Reg) return;

	TArray<ADuckPlayerCharacter*> LivingPlayers;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (*It && !(*It)->IsDead()) LivingPlayers.Add(*It);
	}
	if (LivingPlayers.Num() == 0) return;

	TArray<UDuckEnemyData*> Eligible;
	for (UDuckEnemyData* Data : Reg->GetAllEnemies())
	{
		if (Data && ThreatLevel >= Data->MinThreatLevel)
		{
			Eligible.Add(Data);
		}
	}
	if (Eligible.Num() == 0) return;

	ADuckWorldBuilder* WorldBuilder = nullptr;
	if (TActorIterator<ADuckWorldBuilder> WBIt(GetWorld()); WBIt)
	{
		WorldBuilder = *WBIt;
	}
	const float MaxStageSpawnRadius = WorldBuilder ? WorldBuilder->GetPlayableStageRadius() : 17200.f;

	auto PickWeightedEnemy = [&]() -> UDuckEnemyData*
	{
		float TotalWeight = 0.f;
		for (UDuckEnemyData* Data : Eligible)
		{
			TotalWeight += FMath::Max(0.05f, Data->SpawnWeight);
		}
		float Roll = FMath::FRandRange(0.f, TotalWeight);
		for (UDuckEnemyData* Data : Eligible)
		{
			Roll -= FMath::Max(0.05f, Data->SpawnWeight);
			if (Roll <= 0.f)
			{
				return Data;
			}
		}
		return Eligible.Last();
	};

	ADuckPlayerCharacter* Anchor = LivingPlayers[FMath::RandRange(0, LivingPlayers.Num() - 1)];
	int32 SpawnedThisWave = 0;

	while (DirectorCredits >= 10.f && SpawnedThisWave < 5 && CountActiveEnemies() < MaxActiveEnemies)
	{
		UDuckEnemyData* Pick = PickWeightedEnemy();
		const EDuckEliteAffix Affix = RollEliteAffix(ThreatLevel, false);
		const float Cost = Pick->DirectorCreditCost * (Affix != EDuckEliteAffix::None ? 2.1f : 1.0f);

		if (DirectorCredits < Cost)
		{
			// Fallback to cheapest enemy
			Pick = Eligible[0];
			if (DirectorCredits < Pick->DirectorCreditCost) break;
		}

		constexpr float MinPlayerSpawnDist = 1100.f;
		FVector SpawnLoc = FVector::ZeroVector;
		bool bFoundValidLoc = false;

		for (int32 Attempt = 0; Attempt < 24; ++Attempt)
		{
			const float Angle = FMath::FRandRange(0.f, 2.f * PI);
			const float Dist = FMath::FRandRange(MinPlayerSpawnDist + 80.f, 2400.f);
			FVector Candidate = Anchor->GetActorLocation() + FVector(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, 120.f);

			// Keep spawns inside playable stage radius
			const float RadialDist = FVector2D(Candidate.X, Candidate.Y).Size();
			if (RadialDist > MaxStageSpawnRadius)
			{
				const float ScaleBack = MaxStageSpawnRadius / RadialDist;
				Candidate.X *= ScaleBack;
				Candidate.Y *= ScaleBack;
			}

			bool bSafeFromAllPlayers = true;
			for (const ADuckPlayerCharacter* Player : LivingPlayers)
			{
				if (Player && FVector::Dist2D(Candidate, Player->GetActorLocation()) < MinPlayerSpawnDist)
				{
					bSafeFromAllPlayers = false;
					break;
				}
			}
			if (!bSafeFromAllPlayers)
			{
				continue;
			}

			// Validate walkable terrain ignoring scattered trees/rocks/pillars so enemies never spawn in canopies!
			float GroundZ = -1000.f;
			FVector GroundNormal = FVector::UpVector;
			if (WorldBuilder)
			{
				GroundZ = WorldBuilder->SampleGroundZWithNormal(FVector2D(Candidate.X, Candidate.Y), -1000.f, GroundNormal);
				if (GroundZ < -180.f || GroundNormal.Z < 0.72f)
				{
					continue;
				}
				if (!WorldBuilder->IsClearOfFoliage(FVector(Candidate.X, Candidate.Y, GroundZ), 95.f))
				{
					continue;
				}
			}
			else
			{
				FHitResult GroundHit;
				FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(DuckDirectorSpawnCheck), true);
				const FVector TraceStart(Candidate.X, Candidate.Y, 4500.f);
				const FVector TraceEnd(Candidate.X, Candidate.Y, -1500.f);
				if (!GetWorld()->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, TraceParams))
				{
					continue;
				}
				if (GroundHit.ImpactPoint.Z < -180.f || GroundHit.ImpactNormal.Z < 0.72f)
				{
					continue;
				}
				GroundZ = GroundHit.ImpactPoint.Z;
			}

			SpawnLoc = FVector(Candidate.X, Candidate.Y, GroundZ + 95.f);
			bFoundValidLoc = true;
			break;
		}

		if (!bFoundValidLoc)
		{
			break;
		}

		if (SpawnSingleEnemy(Pick, SpawnLoc, ThreatLevel, Affix))
		{
			DirectorCredits -= Cost;
			SpawnedThisWave++;
		}
		else
		{
			break;
		}
	}
}

TArray<TWeakObjectPtr<ADuckEnemyCharacter>> UDuckThreatDirectorComponent::SpawnAmbushPack(const FVector& AroundLocation, float ThreatLevel, bool bForceElites)
{
	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> Result;
	UDuckContentRegistry* Reg = UDuckContentRegistry::Get(GetWorld());
	if (!Reg) return Result;

	const TArray<UDuckEnemyData*>& All = Reg->GetAllEnemies();
	if (All.Num() == 0) return Result;

	const int32 PackSize = 4;
	for (int32 i = 0; i < PackSize; ++i)
	{
		UDuckEnemyData* Pick = All[i % All.Num()];
		const float Angle = (2.f * PI / PackSize) * i;
		const FVector Loc = AroundLocation + FVector(FMath::Cos(Angle) * 460.f, FMath::Sin(Angle) * 460.f, 120.f);
		const EDuckEliteAffix Affix = RollEliteAffix(ThreatLevel + 1.5f, bForceElites && (i < 2));

		if (ADuckEnemyCharacter* Enemy = SpawnSingleEnemy(Pick, Loc, ThreatLevel + 0.6f, Affix))
		{
			Result.Add(Enemy);
		}
	}
	return Result;
}

ADuckEnemyCharacter* UDuckThreatDirectorComponent::SpawnSingleEnemy(
	UDuckEnemyData* Data,
	const FVector& SpawnLoc,
	float ThreatLevel,
	EDuckEliteAffix Affix)
{
	if (!Data || !GetWorld()) return nullptr;

	// Raycast onto undulating open-world terrain (ignoring trees/rocks/pillars!) so enemies spawn cleanly on hills/valleys
	FVector GroundedSpawnLoc = SpawnLoc;
	{
		ADuckWorldBuilder* WorldBuilder = nullptr;
		if (TActorIterator<ADuckWorldBuilder> WBIt(GetWorld()); WBIt)
		{
			WorldBuilder = *WBIt;
		}
		if (WorldBuilder)
		{
			FVector Normal = FVector::UpVector;
			const float TerrainZ = WorldBuilder->SampleGroundZWithNormal(FVector2D(SpawnLoc.X, SpawnLoc.Y), SpawnLoc.Z - 95.f, Normal);
			GroundedSpawnLoc.Z = TerrainZ + 95.f;
		}
		else
		{
			FHitResult GroundHit;
			FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(DuckEnemySpawnGround), true);
			const FVector TraceStart(SpawnLoc.X, SpawnLoc.Y, SpawnLoc.Z + 1200.f);
			const FVector TraceEnd(SpawnLoc.X, SpawnLoc.Y, SpawnLoc.Z - 800.f);
			if (GetWorld()->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, TraceParams))
			{
				GroundedSpawnLoc.Z = GroundHit.ImpactPoint.Z + 95.f;
			}
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;

	if (ADuckEnemyCharacter* Enemy = GetWorld()->SpawnActor<ADuckEnemyCharacter>(GroundedSpawnLoc, FRotator::ZeroRotator, Params))
	{
		Enemy->InitializeEnemy(Data, ThreatLevel, Affix);
		Enemy->MulticastSpawnVfx(GroundedSpawnLoc, Affix != EDuckEliteAffix::None ? DuckColors::GetEliteColor(Affix) : Data->AccentColor, 20.f, 160.f, 0.4f, EDuckVfxShape::PillarBeam);
		return Enemy;
	}
	return nullptr;
}
