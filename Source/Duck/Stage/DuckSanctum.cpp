#include "Stage/DuckWorldBuilder.h"
#include "Components/StaticMeshComponent.h"

void ADuckWorldBuilder::BuildSanctumPerimeter()
{
	const FVector FloorCenter = BossArenaCenter - FVector(0.f, 0.f, 140.f);

	// Keep the original overlapping tangent walls independent of the surviving masonry.
	constexpr int32 RimCount = 32;
	constexpr float BlockerR = BossFloorRadius + 60.f;
	const FVector WallScale(1.2f, 2.f * BlockerR * FMath::Tan(PI / RimCount) / 100.f + 0.8f, 22.f);
	for (int32 I = 0; I < RimCount; ++I)
	{
		const float Angle = (2.f * PI / RimCount) * I;
		const FVector Offset(FMath::Cos(Angle) * BlockerR, FMath::Sin(Angle) * BlockerR, 1000.f);
		AddInvisibleBlocker(*FString::Printf(TEXT("BossWallCollision_%d"), I),
			FloorCenter + Offset, WallScale, FRotator(0.f, FMath::RadiansToDegrees(Angle), 0.f));
	}

	constexpr const TCHAR* Arch = TEXT("/Game/Duck/Meshes/SM_AbbeyGate.SM_AbbeyGate");
	constexpr const TCHAR* Tower = TEXT("/Game/Duck/Meshes/SM_Belfry.SM_Belfry");
	constexpr const TCHAR* Monument = TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument");
	constexpr const TCHAR* Pillar = TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar");

	// All four meshes pivot at their feet. Sink the foundations below the sea
	// (Z -520) and keep the skyline out of combat traces and arena shadows.
	int32 PieceIndex = 0;
	auto Place = [&](const TCHAR* Mesh, FVector Offset, FVector Scale, float Yaw, float Roll = 0.f)
	{
		if (UStaticMeshComponent* Piece = AddStylizedProp(
			*FString::Printf(TEXT("SanctumVista_%d"), PieceIndex++), FloorCenter + Offset, Scale,
			FRotator(0.f, Yaw, Roll), Mesh, Pillar, FLinearColor(.18f, .17f, .21f), false))
		{
			Piece->SetCastShadow(false);
		}
	};

	// East apse. The 11.26 m arch spans local Y. Its open central bay frames
	// the boss and the exit on Y=0, with the keystone 23 m above the floor.
	Place(Arch, FVector(8450, 0, -600), FVector(3.65, 4.2, 4.34), 180.f);
	for (float Side : {-1.f, 1.f})
	{
		// Turn the tower doors and the smaller pointed bays toward the nave.
		// The outer piers follow the curve back toward the two cloisters.
		Place(Tower, FVector(8300, Side * 2750, -630), FVector(2.35, 2.35, 3.3), 180.f + Side * 18.f);
		Place(Arch, FVector(7640, Side * 4140, -600), FVector(2.2, 2.22, 2.65), 180.f + Side * 25.f);
		Place(Monument, FVector(7400, Side * 2460, -570), FVector(2.7, 2.7, 3.15), 180.f + Side * 18.f);
	}

	// Cliff gardens beyond the flooded returns. These are scenery only,
	// with no collision near the floor, cover or player cameras.
	constexpr const TCHAR* Maple = TEXT("/Game/Duck/Meshes/SM_AmberMaple.SM_AmberMaple");
	constexpr const TCHAR* Crag = TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock");
	for (float Side : {-1.f, 1.f})
	{
		const FVector Bank(Side * 3760., Side * 7230., -670.);
		Place(Crag, Bank, FVector(9., 9., 5.5), Side * 25.f);
		Place(Crag, Bank + FVector(840., 0., 0.), FVector(7., 6., 4.5), Side * 67.f);
		Place(Maple, Bank + FVector(40., 0., 730.), FVector(2.85), 80.f * Side);
		Place(Maple, Bank + FVector(800., 40., 625.), FVector(1.65), -28.f * Side);
	}

	// One return still stands. Across the nave its counterpart has slipped
	// into the sea, leaving only the crown and a leaning shaft above the rim.
	Place(Arch, FVector(6490, -5900, -840), FVector(2.1, 2.22, 2.45), 133.f);
	Place(Arch, FVector(6490, 5900, -1430), FVector(2.1, 2.22, 2.45), 227.f, -12.f);
	Place(Pillar, FVector(5480, 6820, -650), FVector(3.8, 3.8, 4.4), 227.f, -9.f);

	// Long gaps expose the water and sky. The west end has lost its vault
	// entirely, leaving the way back toward the highlands open between jambs.
	Place(Arch, FVector(-2390, -8150, -720), FVector(1.95, 2.1, 2.1), 90.f);
	Place(Pillar, FVector(-4280, -8150, -650), FVector(3.8, 3.8, 4.25), 90.f, 8.f);
	Place(Pillar, FVector(-1470, 7950, -600), FVector(3.8, 3.8, 5.4), -90.f);
	Place(Pillar, FVector(-3260, 7950, -840), FVector(3.8, 3.8, 5.4), -90.f, 13.f);
	Place(Arch, FVector(-7870, -3180, -1090), FVector(2.1, 2.22, 2.45), 22.f, 6.f);
	Place(Pillar, FVector(-8260, 2280, -620), FVector(4.6, 4.6, 5.4), -16.f);
}
