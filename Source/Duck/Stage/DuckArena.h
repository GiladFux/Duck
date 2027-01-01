#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMeshComponent;

/** Light, sky and haze of a place */
struct FDuckSky
{
	FRotator SunRot = FRotator(-45.f, 35.f, 0.f);
	float SunIntensity = 5.f;
	FLinearColor SunColor = FLinearColor::White;
	FLinearColor Rayleigh = FLinearColor(.06f, .2f, .6f);
	float MieScale = .01f;
	FLinearColor SkyLum = FLinearColor(.4f, .5f, .7f);
	float SkyLightIntensity = 1.5f;
	FLinearColor SkyLightColor = FLinearColor(.7f, .8f, 1.f);
	float FogDensity = .006f;
	float FogFalloff = .06f;
	float FogStart = 3000.f;
	float FogMaxOpacity = .8f;
	FLinearColor FogColor = FLinearColor(.3f, .35f, .5f);
	FLinearColor FogDirColor = FLinearColor(.8f, .6f, .4f);
	float Bloom = .6f;
	float Vignette = .25f;
	float Exposure = 0.f;

	static FDuckSky Mix(const FDuckSky& A, const FDuckSky& B, float Alpha);
};

/** One piece of an arena that is somewhere else, hidden or solid in some of the acts */
struct FDuckArenaPart
{
	static constexpr int32 Acts = 4;
	TWeakObjectPtr<UStaticMeshComponent> Mesh;
	struct FPose
	{
		FTransform At;
		bool bShown = true, bSolid = false;
		bool bFalls = false;				// Speeds up like a falling stone instead of starting and ending softly
		float Start = 0.f, Seconds = 2.f;	// Of the way into this act
	};
	FPose Pose[Acts];

	/** From this act on it stands like this */
	void From(int32 Act, const FTransform& At, float Start, float Seconds, bool bShown = true, bool bSolid = false, bool bFalls = false)
	{
		for (int32 I = Act; I < Acts; ++I) Pose[I] = {At, bShown, bSolid, bFalls, Start, Seconds};
	}
};

/** What belongs to the arena of the current stage */
struct FDuckArena
{
	/** Every change of an act is over after this many seconds */
	static constexpr float Longest = 3.2f;

	struct FLamp { TWeakObjectPtr<UPointLightComponent> Light; float Power[FDuckArenaPart::Acts]; };
	struct FPaint { TWeakObjectPtr<UMaterialInstanceDynamic> Paint; FName Name; float Value[FDuckArenaPart::Acts]; };
	/** Sounds, shakes and dust, each at a moment of an act */
	struct FCue { int32 Act; float At; TFunction<void()> Work; bool bDone = false; };

	TArray<FDuckArenaPart> Parts;
	TArray<FLamp> Lamps;
	TArray<FPaint> Paints;
	TArray<FCue> Cues;
	TArray<FDuckSky> Skies;
	TWeakObjectPtr<UStaticMeshComponent> Storm;
	TWeakObjectPtr<UStaticMeshComponent> Lava;
	int32 Serial = 0;
	int32 FromAct = 0, ShownAct = 0;
	float Since = 1000.f;
};
