#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckStageThemeData.h"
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
	EventTimer = 3.0f;

	if (ActiveTheme)
	{
		ApplyAtmosphereVisuals(ActiveTheme);
	}
}

void UDuckStageThemeComponent::ApplyAtmosphereVisuals(const UDuckStageThemeData* Theme)
{
	if (!Theme || !GetWorld()) return;

	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>((*It)->GetLightComponent()))
		{
			DLC->SetLightColor(Theme->SunTintColor);
		}
	}

	for (TActorIterator<AExponentialHeightFog> It(GetWorld()); It; ++It)
	{
		if (UExponentialHeightFogComponent* FogComp = (*It)->GetComponent())
		{
			FogComp->SetFogInscatteringColor(Theme->FogTintColor);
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
		// Drop 2–4 telegraphed meteors near players (damages BOTH players AND enemies if you bait them!)
		const int32 Count = FMath::Clamp(2 + FMath::FloorToInt(ThreatLevel * 0.5f), 2, 5);
		for (int32 i = 0; i < Count; ++i)
		{
			ADuckPlayerCharacter* Anchor = LivingPlayers[i % LivingPlayers.Num()];
			const FVector Offset(FMath::FRandRange(-550.f, 550.f), FMath::FRandRange(-550.f, 550.f), 0.f);
			const FVector SpawnLoc = Anchor->GetActorLocation() + Offset - FVector(0.f, 0.f, 80.f);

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
