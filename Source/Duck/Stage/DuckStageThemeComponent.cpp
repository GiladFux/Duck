#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckStageThemeData.h"
#include "Stage/DuckWorldBuilder.h"
#include "Core/DuckGameState.h"
#include "Character/DuckPlayerCharacter.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckVfxBurst.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "EngineUtils.h"

UDuckStageThemeComponent::UDuckStageThemeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

void UDuckStageThemeComponent::SetActiveTheme(UDuckStageThemeData* NewTheme)
{
	ActiveTheme = NewTheme;
	EventTimer = 0.0f;
	ApplyAtmosphereVisuals(GetWorld(), ActiveTheme);
}

void UDuckStageThemeComponent::ApplyAtmosphereVisuals(UWorld* World, const UDuckStageThemeData* Theme)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;

	// Returning to the live menu clears the previous stage's weather. In play,
	// keep a cool haze behind the warm foreground, including during Meteor Storm.
	const FLinearColor SunColor = Theme
		? FMath::Lerp(FLinearColor(1.f, 0.87f, 0.73f), Theme->SunTintColor, 0.72f)
		: FLinearColor(FColor(255, 220, 165));
	const FLinearColor FogColor = Theme
		? FMath::Lerp(FLinearColor(0.46f, 0.56f, 0.69f), Theme->FogTintColor, 0.42f)
		: FLinearColor(0.48f, 0.43f, 0.34f);

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>((*It)->GetLightComponent()))
		{
			if (DLC->IsUsedAsAtmosphereSunLight()) DLC->SetLightColor(SunColor);
		}
	}

	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		if (UExponentialHeightFogComponent* FogComp = (*It)->GetComponent())
		{
			FogComp->SetFogInscatteringColor(FogColor);
		}
	}
}

void UDuckStageThemeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (!GetOwner() || !GetOwner()->HasAuthority() || !ActiveTheme) return;

	ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	if (!GS || GS->StagePhase != EDuckStagePhase::Exploring)
	{
		return;
	}

	// Stage-1 14-second grace period so players can orient before environmental hazards trigger
	if (GS->StageIndex == 1 && GS->RunElapsedSeconds < 14.0f)
	{
		return;
	}

	// Events get more frequent as Threat rises!
	const float Interval = FMath::Max(2.8f, ActiveTheme->EventIntervalSeconds - (GS->ThreatLevel - 1.0f) * 0.45f);
	EventTimer += DeltaTime;
	if (EventTimer >= Interval)
	{
		EventTimer = 0.f;
		TriggerThemeEvent(GS->ThreatLevel);
	}
}

void UDuckStageThemeComponent::TriggerThemeEvent(float ThreatLevel)
{
	if (!ActiveTheme || !GetWorld()) return;

	TArray<ADuckPlayerCharacter*> LivingPlayers;
	for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
	{
		if (*It && !(*It)->IsDead()) LivingPlayers.Add(*It);
	}
	if (LivingPlayers.Num() == 0) return;

	const float ScaledDmg = ActiveTheme->BaseHazardDamage * (1.0f + (ThreatLevel - 1.0f) * 0.16f);

	switch (ActiveTheme->Mechanic)
	{
	case EDuckStageThemeMechanic::MeteorStorm:
	{
		// Stage-1 Safe Spawn Grace: for the first 25s, skip targeting players standing within 650 uu of StageSpawnCenter
		TArray<ADuckPlayerCharacter*> MeteorTargets;
		const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
		const bool bStage1SpawnGrace = (GS && GS->StageIndex == 1 && GS->RunElapsedSeconds < 25.0f);
		FVector SpawnCenter = FVector(0.f, 0.f, 140.f);
		if (bStage1SpawnGrace)
		{
			for (TActorIterator<ADuckWorldBuilder> WBIt(GetWorld()); WBIt; ++WBIt)
			{
				if (*WBIt)
				{
					SpawnCenter = (*WBIt)->StageSpawnCenter;
					break;
				}
			}
			for (ADuckPlayerCharacter* Player : LivingPlayers)
			{
				if (Player && FVector::Dist2D(Player->GetActorLocation(), SpawnCenter) > 650.f)
				{
					MeteorTargets.Add(Player);
				}
			}
			if (MeteorTargets.Num() == 0)
			{
				break;
			}
		}
		else
		{
			MeteorTargets = LivingPlayers;
		}

		// Drop 2 telegraphed meteors at Threat 1.0, scaling up with Threat, with minimum spread so they don't stack on one pixel
		const int32 Count = FMath::Clamp(2 + FMath::FloorToInt(FMath::Max(0.f, ThreatLevel - 1.0f) * 0.65f), 2, 5);
		TArray<FVector> SpawnedMeteorLocs;
		constexpr float MinMeteorSpread = 380.f;

		for (int32 i = 0; i < Count; ++i)
		{
			ADuckPlayerCharacter* Anchor = MeteorTargets[i % MeteorTargets.Num()];
			FVector SpawnLoc = Anchor->GetActorLocation() - FVector(0.f, 0.f, 80.f);

			for (int32 Attempt = 0; Attempt < 10; ++Attempt)
			{
				const float Angle = FMath::FRandRange(0.f, 2.f * PI);
				const float Dist = FMath::FRandRange(180.f, 620.f);
				const FVector Candidate = Anchor->GetActorLocation()
					+ FVector(FMath::Cos(Angle) * Dist, FMath::Sin(Angle) * Dist, -80.f);

				if (bStage1SpawnGrace && FVector::Dist2D(Candidate, SpawnCenter) < 650.f)
				{
					continue;
				}

				bool bTooClose = false;
				for (const FVector& Existing : SpawnedMeteorLocs)
				{
					if (FVector::Dist2D(Candidate, Existing) < MinMeteorSpread)
					{
						bTooClose = true;
						break;
					}
				}
				SpawnLoc = Candidate;
				if (!bTooClose)
				{
					break;
				}
			}

			SpawnedMeteorLocs.Add(SpawnLoc);

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ADuckHazardZone* Meteor = GetWorld()->SpawnActor<ADuckHazardZone>(SpawnLoc, FRotator::ZeroRotator, Params))
			{
				Meteor->ConfigureHazard(
					nullptr,
					270.f,
					1.65f,
					0.f,
					ScaledDmg,
					true,
					true,
					ActiveTheme->AccentColor,
					DuckTags::Damage_Fire);
			}
		}
		break;
	}

	case EDuckStageThemeMechanic::BloodMoon:
	{
		// Crimson Pulse: enemies gain brief Blood Frenzy speed, players gain brief +20% Crit & Lifesteal!
		FDuckStatBonus PlayerBloodGift;
		PlayerBloodGift.CritChance = 0.20f;
		PlayerBloodGift.LifeSteal = 0.12f;

		for (ADuckPlayerCharacter* Player : LivingPlayers)
		{
			if (UDuckAbilitySystemComponent* ASC = Player->GetDuckASC())
			{
				ASC->ApplyStatBonusesEffect(PlayerBloodGift, 1.0f, 5.5f);
			}
			Player->MulticastSpawnVfx(Player->GetActorLocation(), ActiveTheme->AccentColor, 20.f, 200.f, 0.45f, EDuckVfxShape::ShockwaveRing);
		}

		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (*It && !(*It)->IsDead() && (*It)->GetDuckASC())
			{
				(*It)->GetDuckASC()->ApplyTimedTagEffect(FGameplayTag(), 4.5f, 1.28f);
			}
		}
		break;
	}

	case EDuckStageThemeMechanic::ArcaneTempest:
	{
		// High-voltage lightning strikes around players; brief surge grants cooldown speed!
		const int32 Strikes = FMath::Clamp(2 + FMath::FloorToInt(ThreatLevel * 0.4f), 2, 4);
		for (int32 i = 0; i < Strikes; ++i)
		{
			ADuckPlayerCharacter* Anchor = LivingPlayers[i % LivingPlayers.Num()];
			const FVector Offset(FMath::FRandRange(-480.f, 480.f), FMath::FRandRange(-480.f, 480.f), 0.f);
			const FVector SpawnLoc = Anchor->GetActorLocation() + Offset - FVector(0.f, 0.f, 80.f);

			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ADuckHazardZone* Bolt = GetWorld()->SpawnActor<ADuckHazardZone>(SpawnLoc, FRotator::ZeroRotator, Params))
			{
				Bolt->ConfigureHazard(
					nullptr,
					220.f,
					1.15f,
					0.f,
					ScaledDmg * 1.15f,
					true,
					true,
					ActiveTheme->AccentColor,
					DuckTags::Damage_Lightning);
			}
		}

		// Tempest supercharge: players get brief move & attack speed boost
		FDuckStatBonus TempestSurge;
		TempestSurge.AttackSpeed = 0.25f;
		TempestSurge.CooldownReduction = 0.15f;
		for (ADuckPlayerCharacter* Player : LivingPlayers)
		{
			if (UDuckAbilitySystemComponent* ASC = Player->GetDuckASC())
			{
				ASC->ApplyStatBonusesEffect(TempestSurge, 1.0f, 4.0f);
			}
		}
		break;
	}
	}
}
