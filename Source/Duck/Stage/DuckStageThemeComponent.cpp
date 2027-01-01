#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckStageThemeData.h"
#include "Stage/DuckArena.h"
#include "Stage/DuckWorldBuilder.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckGameState.h"
#include "Engine/DirectionalLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/SkyLight.h"
#include "Components/SkyLightComponent.h"
#include "Engine/PostProcessVolume.h"
#include "EngineUtils.h"

UDuckStageThemeComponent::UDuckStageThemeComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UDuckStageThemeComponent::SetActiveTheme(UDuckStageThemeData* NewTheme)
{
	ActiveTheme = NewTheme;
	const ADuckGameState* GS = GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
	const bool bBossArena = GS && (GS->StagePhase == EDuckStagePhase::BossFight || GS->StagePhase == EDuckStagePhase::StageCleared);
	ApplyAtmosphereVisuals(GetWorld(), ActiveTheme, bBossArena, GS ? GS->StageIndex : 1);
}

void UDuckStageThemeComponent::ApplyAtmosphereVisuals(UWorld* World, const UDuckStageThemeData* Theme, bool bBossArena, int32 StageIndex)
{
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;

	// Default Highlands daylight baseline (exact L_DuckArena authored defaults).
	FRotator SunRot(-19.f, -42.f, 0.f);
	float SunIntensity = 9.5f;
	FLinearColor SunColor = Theme
		? FMath::Lerp(FLinearColor(1.f, 0.81f, 0.59f), Theme->SunTintColor, 0.58f)
		: FLinearColor(FColor(255, 220, 165));

	FLinearColor Rayleigh(0.055f, 0.26f, 0.88f, 1.f);
	float MieScale = 0.0045f;
	FLinearColor SkyLum(0.55f, 0.74f, 0.96f, 1.f);

	float SkyLightIntensity = 1.65f;
	FLinearColor SkyLightColor(FColor(196, 218, 255));

	float FogDensity = 0.0042f;
	float FogFalloff = 0.14f;
	float FogStart = 1800.f;
	float FogMaxOpacity = 0.72f;
	FLinearColor FogColor = Theme
		? FMath::Lerp(FLinearColor(0.46f, 0.56f, 0.69f), Theme->FogTintColor, 0.42f)
		: FLinearColor(0.37f, 0.46f, 0.58f);
	FLinearColor FogDirColor(0.65f, 0.55f, 0.42f);

	float BloomIntensity = 0.52f;
	float VignetteIntensity = 0.28f;
	float ExposureBias = 0.12f;

	const int32 Chapter = StageIndex <= HavenSky ? StageIndex : DuckCampaign::Stage(StageIndex);
	bool bClassic = false;
	for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It)
	{
		It->RefreshDawnCage();
		bClassic |= It->IsClassicHighlands();
	}
	if (Chapter == 1 && !bBossArena && !bClassic)
	{
		// A higher sun and more sky reach down between the mountain walls
		SunRot = FRotator(-37.f, -42.f, 0.f);
		SkyLightIntensity = 2.7f;
		FogStart = 3200.f;
	}
	if (Chapter != 1)
	{
		if (!bBossArena)
		{
			switch (Chapter)
			{
			case HavenSky:
				// High sun behind the arriving party: vivid greens, a deep blue sky and hardly any haze
				SunRot = FRotator(-50.f, 28.f, 0.f);
				SunIntensity = 7.2f;
				SunColor = FLinearColor(1.0f, 0.95f, 0.84f);
				Rayleigh = FLinearColor(0.07f, 0.30f, 0.95f, 1.f);
				MieScale = 0.0025f;
				SkyLum = FLinearColor(0.60f, 0.80f, 1.0f, 1.f);
				SkyLightIntensity = 1.5f;
				SkyLightColor = FLinearColor(0.72f, 0.86f, 1.0f);
				FogDensity = 0.0030f;
				FogStart = 6000.f;
				FogMaxOpacity = 0.55f;
				FogColor = FLinearColor(0.42f, 0.66f, 0.90f);
				FogDirColor = FLinearColor(0.80f, 0.80f, 0.66f);
				BloomIntensity = 0.45f;
				VignetteIntensity = 0.16f;
				ExposureBias = 0.0f;
				break;

			case DawnSky:
				// A low peach sun straight behind the throne, with a clear pale sky above it
				SunRot = FRotator(-9.f, -172.f, 0.f);
				SunIntensity = 8.5f;
				SunColor = FLinearColor(1.0f, 0.70f, 0.42f);
				Rayleigh = FLinearColor(0.10f, 0.25f, 0.72f, 1.f);
				MieScale = 0.012f;
				SkyLum = FLinearColor(0.95f, 0.78f, 0.80f, 1.f);
				SkyLightIntensity = 2.1f;
				SkyLightColor = FLinearColor(1.0f, 0.80f, 0.68f);
				FogDensity = 0.0052f;
				FogFalloff = 0.10f;
				FogStart = 2600.f;
				FogMaxOpacity = 0.62f;
				FogColor = FLinearColor(0.62f, 0.44f, 0.46f);
				FogDirColor = FLinearColor(1.0f, 0.68f, 0.36f);
				BloomIntensity = 0.75f;
				VignetteIntensity = 0.20f;
				ExposureBias = 0.35f;
				break;

			case 2:
				// Frostbound Mire: crisp pale winter sun against deep glacier-blue sky shadows and alpine mist
				SunRot = FRotator(-36.f, -56.f, 0.f);
				SunIntensity = 9.2f;
				SunColor = FLinearColor(1.0f, 0.93f, 0.84f);
				Rayleigh = FLinearColor(0.08f, 0.28f, 0.72f, 1.f);
				MieScale = 0.012f;
				SkyLum = FLinearColor(0.46f, 0.68f, 0.92f, 1.f);
				SkyLightIntensity = 3.0f;
				SkyLightColor = FLinearColor(0.48f, 0.72f, 0.96f);
				FogDensity = 0.0078f;
				FogFalloff = 0.11f;
				FogStart = 1450.f;
				FogMaxOpacity = 0.76f;
				FogColor = FLinearColor(0.42f, 0.64f, 0.86f);
				FogDirColor = FLinearColor(0.96f, 0.90f, 0.78f);
				BloomIntensity = 0.62f;
				VignetteIntensity = 0.30f;
				ExposureBias = 0.05f;
				break;

			case 3:
				// Moonlit Cliffs: silver-blue moonlight grazing dark cliffs with luminous violet moon-mist
				SunRot = FRotator(-38.f, -126.f, 0.f);
				SunIntensity = 8.6f;
				SunColor = FLinearColor(0.76f, 0.84f, 1.0f);
				Rayleigh = FLinearColor(0.10f, 0.06f, 0.30f, 1.f);
				MieScale = 0.024f;
				SkyLum = FLinearColor(0.22f, 0.16f, 0.40f, 1.f);
				SkyLightIntensity = 4.2f;
				SkyLightColor = FLinearColor(0.36f, 0.26f, 0.62f);
				FogDensity = 0.0090f;
				FogFalloff = 0.09f;
				FogStart = 1200.f;
				FogMaxOpacity = 0.80f;
				FogColor = FLinearColor(0.16f, 0.12f, 0.32f);
				FogDirColor = FLinearColor(0.74f, 0.48f, 1.0f);
				BloomIntensity = 0.74f;
				VignetteIntensity = 0.34f;
				ExposureBias = 0.75f;
				break;

			case 4:
				// Ashen Caldera: searing ember-orange key light over warm ember-rose fill and crimson crater haze
				SunRot = FRotator(-33.f, -68.f, 0.f);
				SunIntensity = 8.4f;
				SunColor = FLinearColor(1.0f, 0.62f, 0.30f);
				Rayleigh = FLinearColor(0.28f, 0.08f, 0.04f, 1.f);
				MieScale = 0.030f;
				SkyLum = FLinearColor(0.30f, 0.12f, 0.07f, 1.f);
				SkyLightIntensity = 4.4f;
				SkyLightColor = FLinearColor(0.76f, 0.46f, 0.34f);
				FogDensity = 0.0098f;
				FogFalloff = 0.085f;
				FogStart = 1150.f;
				FogMaxOpacity = 0.82f;
				FogColor = FLinearColor(0.30f, 0.11f, 0.06f);
				FogDirColor = FLinearColor(1.0f, 0.46f, 0.14f);
				BloomIntensity = 0.80f;
				VignetteIntensity = 0.36f;
				ExposureBias = 0.8f;
				break;

			default:
				// Malcor's Obsidian Spire: storm-lit royal gold sunbreak against crisp moon-violet stone fill
				SunRot = FRotator(-32.f, -134.f, 0.f);
				SunIntensity = 7.6f;
				SunColor = FLinearColor(1.0f, 0.74f, 0.40f);
				Rayleigh = FLinearColor(0.12f, 0.07f, 0.28f, 1.f);
				MieScale = 0.028f;
				SkyLum = FLinearColor(0.22f, 0.16f, 0.36f, 1.f);
				SkyLightIntensity = 3.0f;
				SkyLightColor = FLinearColor(0.56f, 0.50f, 0.84f);
				FogDensity = 0.0094f;
				FogFalloff = 0.08f;
				FogStart = 1100.f;
				FogMaxOpacity = 0.84f;
				FogColor = FLinearColor(0.14f, 0.10f, 0.26f);
				FogDirColor = FLinearColor(1.0f, 0.58f, 0.20f);
				BloomIntensity = 0.82f;
				VignetteIntensity = 0.38f;
				ExposureBias = 0.58f;
				break;
			}
		}
	}
	if (bBossArena)
	{
		if (Chapter == 2)
		{
			// Glacier Rook Court: crisp arctic backlight with deep glacial-cobalt shadows
			SunRot = FRotator(-17.f, -146.f, 0.f);
			SunIntensity = 6.8f;
			SunColor = FLinearColor(0.88f, 0.96f, 1.0f);
			Rayleigh = FLinearColor(0.08f, 0.24f, 0.48f, 1.f);
			MieScale = 0.036f;
			SkyLum = FLinearColor(0.18f, 0.32f, 0.48f, 1.f);
			SkyLightIntensity = 0.88f;
			SkyLightColor = FLinearColor(0.28f, 0.56f, 0.84f);
			FogDensity = 0.0115f;
			FogFalloff = 0.060f;
			FogStart = 900.f;
			FogMaxOpacity = 0.82f;
			FogColor = FLinearColor(0.16f, 0.36f, 0.54f);
			FogDirColor = FLinearColor(0.74f, 0.94f, 1.0f);
			BloomIntensity = 0.82f;
			VignetteIntensity = 0.44f;
			ExposureBias = -0.08f;
		}
		else if (Chapter == 1)
		{
			// Low backlit golden storm sun behind the Eastern Apse monolith
			SunRot = FRotator(-11.f, -156.f, 0.f);
			SunIntensity = 4.6f;
			SunColor = FLinearColor(1.0f, 0.72f, 0.34f);
			Rayleigh = FLinearColor(0.28f, 0.16f, 0.06f, 1.f);
			MieScale = 0.042f;
			SkyLum = FLinearColor(0.18f, 0.13f, 0.085f, 1.f);
			SkyLightIntensity = 0.68f;
			SkyLightColor = FLinearColor(0.42f, 0.48f, 0.66f);
			FogDensity = 0.0125f;
			FogFalloff = 0.055f;
			FogStart = 750.f;
			FogMaxOpacity = 0.86f;
			FogColor = FLinearColor(0.24f, 0.17f, 0.10f);
			FogDirColor = FLinearColor(1.0f, 0.65f, 0.26f);
			BloomIntensity = 0.88f;
			VignetteIntensity = 0.48f;
			ExposureBias = -0.18f;
		}
		else if (Chapter == 3)
		{
			// Cosmic obsidian-violet eclipse twilight with crisp silver-lunar key
			SunRot = FRotator(-13.f, -152.f, 0.f);
			SunIntensity = 4.6f;
			SunColor = FLinearColor(0.82f, 0.74f, 1.0f);
			Rayleigh = FLinearColor(0.12f, 0.05f, 0.36f, 1.f);
			MieScale = 0.046f;
			SkyLum = FLinearColor(0.15f, 0.08f, 0.26f, 1.f);
			SkyLightIntensity = 0.72f;
			SkyLightColor = FLinearColor(0.48f, 0.36f, 0.80f);
			FogDensity = 0.0120f;
			FogFalloff = 0.055f;
			FogStart = 750.f;
			FogMaxOpacity = 0.86f;
			FogColor = FLinearColor(0.18f, 0.09f, 0.30f);
			FogDirColor = FLinearColor(0.76f, 0.42f, 1.0f);
			BloomIntensity = 0.92f;
			VignetteIntensity = 0.48f;
			ExposureBias = -0.08f;
		}
		else
		{
			// Volcanic ember & crimson-ash storm
			SunRot = FRotator(-11.f, -158.f, 0.f);
			SunIntensity = 5.6f;
			SunColor = FLinearColor(1.0f, 0.48f, 0.18f);
			Rayleigh = FLinearColor(0.34f, 0.07f, 0.03f, 1.f);
			MieScale = 0.050f;
			SkyLum = FLinearColor(0.24f, 0.08f, 0.05f, 1.f);
			SkyLightIntensity = 0.70f;
			SkyLightColor = FLinearColor(0.62f, 0.32f, 0.24f);
			FogDensity = 0.0125f;
			FogFalloff = 0.055f;
			FogStart = 750.f;
			FogMaxOpacity = 0.86f;
			FogColor = FLinearColor(0.32f, 0.10f, 0.05f);
			FogDirColor = FLinearColor(1.0f, 0.42f, 0.12f);
			BloomIntensity = 0.92f;
			VignetteIntensity = 0.48f;
			ExposureBias = -0.10f;
		}
	}

	if (bBossArena) for (TActorIterator<ADuckWorldBuilder> It(World); It; ++It)
	{
		// Arenas with a light of their own, which changes with the acts of the fight
		FDuckSky Sky;
		if (!It->GetArenaSky(Sky)) continue;
		SunRot = Sky.SunRot; SunIntensity = Sky.SunIntensity; SunColor = Sky.SunColor;
		Rayleigh = Sky.Rayleigh; MieScale = Sky.MieScale; SkyLum = Sky.SkyLum;
		SkyLightIntensity = Sky.SkyLightIntensity; SkyLightColor = Sky.SkyLightColor;
		FogDensity = Sky.FogDensity; FogFalloff = Sky.FogFalloff; FogStart = Sky.FogStart; FogMaxOpacity = Sky.FogMaxOpacity; FogColor = Sky.FogColor; FogDirColor = Sky.FogDirColor;
		BloomIntensity = Sky.Bloom; VignetteIntensity = Sky.Vignette; ExposureBias = Sky.Exposure;
	}

	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>((*It)->GetLightComponent()))
		{
			if (DLC->IsUsedAsAtmosphereSunLight())
			{
				(*It)->SetActorRotation(SunRot);
				DLC->SetUseTemperature(Chapter == 1 && !bBossArena);
				DLC->SetIntensity(SunIntensity);
				DLC->SetLightColor(SunColor);
			}
		}
	}

	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
	{
		if (USkyAtmosphereComponent* SkyComp = (*It)->GetComponent())
		{
			SkyComp->SetRayleighScattering(Rayleigh);
			SkyComp->SetMieScatteringScale(MieScale);
			SkyComp->SetSkyLuminanceFactor(SkyLum);
		}
	}

	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		if (USkyLightComponent* SkyLightComp = (*It)->GetLightComponent())
		{
			SkyLightComp->SetIntensity(SkyLightIntensity);
			SkyLightComp->SetLightColor(SkyLightColor);
		}
	}

	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		if (UExponentialHeightFogComponent* FogComp = (*It)->GetComponent())
		{
			FogComp->SetFogDensity(FogDensity);
			FogComp->SetFogHeightFalloff(FogFalloff);
			FogComp->SetStartDistance(FogStart);
			FogComp->SetFogMaxOpacity(FogMaxOpacity);
			FogComp->SetFogInscatteringColor(FogColor);
			FogComp->SetDirectionalInscatteringColor(FogDirColor);
		}
	}

	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if ((*It)->bUnbound)
		{
			(*It)->Settings.bOverride_BloomIntensity = true;
			(*It)->Settings.BloomIntensity = BloomIntensity;
			(*It)->Settings.bOverride_VignetteIntensity = true;
			(*It)->Settings.VignetteIntensity = VignetteIntensity;
			(*It)->Settings.bOverride_AutoExposureBias = true;
			(*It)->Settings.AutoExposureBias = ExposureBias;
		}
	}
}
