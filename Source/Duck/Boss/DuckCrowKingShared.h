#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"

/** Measures that all parts of the crow king's fight share */
namespace DuckCrow
{
	inline constexpr float CutReach = 470.f, CutAngle = 78.f;
	inline constexpr float ChopLength = 660.f, ChopWidth = 130.f;
	inline constexpr float DartSpeed = 3800.f, DartWidth = 62.f;
	inline constexpr float GatherTime = .35f;		// Until he is a heap of crows
	inline constexpr float TravelTime = .5f;		// From there until he steps out. The feather is lit for both.
	inline constexpr float RoadReach = 950.f;		// A feather this close to a hero is a way to them
	inline constexpr float SwoopWindup = .75f, SwoopTime = .7f, SwoopWidth = 130.f;
	inline constexpr float FlyHeight = 560.f;
	inline constexpr float RowDelay = 1.1f, RowSpeed = 1500.f, RowAhead = 1500.f, RowLength = 3100.f;
	inline constexpr float TossTime = .4f, CrownTime = .55f;
	inline const FLinearColor Gold(1.f, .68f, .16f);
	inline const FLinearColor Violet(.62f, .16f, 1.f);

	inline UStaticMesh* LoadPart(const TCHAR* Name) { return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/SM_Crow_%s.SM_Crow_%s"), Name, Name)); }
}
