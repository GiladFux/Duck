#include "Stage/DuckWorldBuilder.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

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

	constexpr const TCHAR* ColossusPillar = TEXT("/Game/Duck/Meshes/SM_SanctumColossusPillar.SM_SanctumColossusPillar");
	constexpr const TCHAR* Chandelier = TEXT("/Game/Duck/Meshes/SM_SanctumChandelier.SM_SanctumChandelier");
	constexpr const TCHAR* BrazierTower = TEXT("/Game/Duck/Meshes/SM_SanctumBrazierTower.SM_SanctumBrazierTower");
	constexpr const TCHAR* GnarledRoot = TEXT("/Game/Duck/Meshes/SM_SanctumGnarledRoot.SM_SanctumGnarledRoot");
	constexpr const TCHAR* EclipseMonolith = TEXT("/Game/Duck/Meshes/SM_SanctumEclipseMonolith.SM_SanctumEclipseMonolith");
	constexpr const TCHAR* Monument = TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument");
	constexpr const TCHAR* PillarFallback = TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar");

	int32 PieceIndex = 0;
	auto Place = [&](const TCHAR* Mesh, FVector Offset, FVector Scale, float Yaw, float Roll = 0.f, float Pitch = 0.f)
	{
		// The braziers stand on the floor. Everything else hangs above it or stands beyond the wall.
		const bool bSolid = FStringView(Mesh) == BrazierTower;
		if (UStaticMeshComponent* Piece = AddStylizedProp(
			*FString::Printf(TEXT("SanctumVista_%d"), PieceIndex++), FloorCenter + Offset, Scale,
			FRotator(Pitch, Yaw, Roll), Mesh, PillarFallback, FLinearColor(.12f, .11f, .16f), bSolid))
		{
			if (bSolid)
			{
				Piece->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
				Piece->ComponentTags.Add(TEXT("Solid"));
			}
			Piece->SetCastShadow(false);
			constexpr uint8 Abbey = 1, Mire = 2, Cliffs = 4, Caldera = 8, Spire = 16;
			uint8 Chapters = Abbey;
			const FStringView MeshPath(Mesh);
			if (MeshPath == EclipseMonolith) Chapters |= Cliffs;
			if (MeshPath == Chandelier || MeshPath == ColossusPillar || MeshPath == Monument) Chapters |= Spire;
			if (MeshPath == GnarledRoot) Chapters |= Mire;
			if (MeshPath == BrazierTower) Chapters |= (Caldera | Spire);
			SanctumVista.Emplace(TWeakObjectPtr<UStaticMeshComponent>(Piece), Chapters);
		}
	};

	int32 LightIndex = 0;
	auto AddSanctumLight = [&](FVector Offset, FLinearColor Color, float Intensity, float Radius)
	{
		if (UPointLightComponent* Light = NewObject<UPointLightComponent>(
			this, *FString::Printf(TEXT("SanctumLight_%d"), LightIndex++)))
		{
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetLightColor(Color);
			Light->SetIntensity(Intensity);
			Light->SetAttenuationRadius(Radius);
			Light->SetCastShadows(false);
			Light->bUseInverseSquaredFalloff = false;
			Light->LightFalloffExponent = 2.6f;
			Light->SetNetAddressable();
			Light->RegisterComponent();
			Light->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
			Light->SetWorldLocation(FloorCenter + Offset);
			SanctumLights.Emplace(TWeakObjectPtr<UPointLightComponent>(Light), Color);
		}
	};

	// =========================================================================
	// 1. COLOSSAL SHATTERED OBSIDIAN COLONNADE (Farum Azula / Mohgwyn Amphitheater)
	// 16 towering ruined pillars ringing the outer rim (28-42 m tall), framing
	// an open grand Eastern Apse behind the Boss and open Western Entrance.
	// =========================================================================
	constexpr int32 ColonnadeCount = 16;
	for (int32 I = 0; I < ColonnadeCount; ++I)
	{
		const float Deg = I * (360.f / ColonnadeCount);
		// Leave the dead-center East Apse (0 deg) and West Entrance (180 deg) open
		if (I == 0 || I == ColonnadeCount / 2)
		{
			continue;
		}
		const float Rad = FMath::DegreesToRadians(Deg);
		const bool bNearApse = (Deg < 55.f || Deg > 305.f);
		const float Radius = bNearApse ? 6850.f : 7250.f;
		const float HeightScale = bNearApse ? 2.15f : (1.55f + 0.45f * FMath::Abs(FMath::Sin(I * 1.7f)));
		const float WidthScale = bNearApse ? 1.55f : 1.32f;
		const float TiltRoll = (I % 3 == 0) ? ((I % 2 == 0) ? 4.5f : -5.5f) : 0.f;
		const float BaseZ = -580.f - (I % 4 == 2 ? 220.f : 0.f);

		Place(ColossusPillar,
			FVector(FMath::Cos(Rad) * Radius, FMath::Sin(Rad) * Radius, BaseZ),
			FVector(WidthScale, WidthScale, HeightScale),
			Deg + 180.f + (I * 37.f),
			TiltRoll);
	}

	// Twin colossal gateway towers tightly framing the Eastern Apse & Boss silhouette
	for (float Side : {-1.f, 1.f})
	{
		Place(ColossusPillar, FVector(7300.f, Side * 1580.f, -560.f), FVector(1.75f, 1.75f, 2.38f), 180.f + Side * 28.f);
		Place(Monument, FVector(6550.f, Side * 2420.f, -480.f), FVector(2.55f, 2.55f, 2.95f), 180.f + Side * 22.f);
	}

	// =========================================================================
	// 2. FLOATING CELESTIAL ECLIPSE MONOLITH (Suspended behind Eastern Apse)
	// Frames the Boss directly down the East-West arrival sightline!
	// =========================================================================
	Place(EclipseMonolith, FVector(8350.f, 0.f, 1180.f), FVector(2.35f, 2.35f, 2.45f), 180.f);
	AddSanctumLight(FVector(7800.f, 0.f, 2450.f), FLinearColor(1.0f, 0.68f, 0.28f), 26.f, 7200.f);
	AddSanctumLight(FVector(6600.f, 0.f, 1100.f), FLinearColor(0.32f, 0.72f, 1.0f), 10.f, 4200.f);

	// =========================================================================
	// 3. COLOSSAL HANGING GILDED CHANDELIERS (Overhead Cathedral Verticality)
	// Suspended high around the Sanctum rim & flanking the Eastern Boss Throne
	// so warm gold firelight blooms overhead and reflects on the wet obsidian floor!
	// =========================================================================
	struct FChandelierSpec { FVector Offset; float Scale; float Yaw; bool bWithLight; };
	const FChandelierSpec Chandeliers[] = {
		// Hero pair framing the Eastern Boss Throne
		{ FVector(4350.f, -1950.f, 1480.f), 1.48f,  15.f, true  },
		{ FVector(4350.f,  1950.f, 1480.f), 1.48f, -15.f, true  },
		// Mid-arena elevated flanks above the broken cloisters
		{ FVector(1100.f, -3850.f, 1780.f), 1.35f,  42.f, true  },
		{ FVector(1100.f,  3850.f, 1780.f), 1.35f, -42.f, true  },
		{ FVector(-2250.f, -3450.f, 1680.f), 1.25f, 70.f, false },
		{ FVector(-2250.f,  3450.f, 1680.f), 1.25f, -70.f, false },
		// Distant dramatic overhead sentinel pair beyond the Eastern Apse
		{ FVector(6500.f, -3350.f, 2050.f), 1.65f,  25.f, false },
		{ FVector(6500.f,  3350.f, 2050.f), 1.65f, -25.f, false },
	};
	for (const FChandelierSpec& C : Chandeliers)
	{
		Place(Chandelier, C.Offset, FVector(C.Scale), C.Yaw);
		if (C.bWithLight)
		{
			AddSanctumLight(C.Offset + FVector(0.f, 0.f, 380.f), FLinearColor(1.0f, 0.62f, 0.22f), 11.f, 3200.f);
		}
	}

	// =========================================================================
	// 4. GRAND PROCESSIONAL FIRE BRAZIERS (Mohgwyn Colonnade Arrival)
	// Flanking the player's entrance aisle & Eastern Apse, casting warm firelight
	// onto the rain-slick wet obsidian flagstones without blocking combat lanes.
	// =========================================================================
	const float ProcessionalXs[] = { -3550.f, -2450.f, 4450.f };
	for (float X : ProcessionalXs)
	{
		const float YDist = (X > 0.f) ? 1050.f : 860.f;
		const float Scale = (X > 0.f) ? 1.18f : 0.96f;
		for (float Side : {-1.f, 1.f})
		{
			const FVector Loc(X, Side * YDist, -8.f);
			Place(BrazierTower, Loc, FVector(Scale), Side * 90.f);
			AddSanctumLight(Loc + FVector(0.f, 0.f, 440.f * Scale), FLinearColor(1.0f, 0.48f, 0.14f), 9.5f, 2200.f);
		}
	}

	// =========================================================================
	// 5. PETRIFIED ANCIENT GNARLED ROOTS (Deeproot Horizon Vibe)
	// Replaces the sunny Highlands maple trees with dramatic fossilized roots
	// clawing out of the abyssal chasm around the Sanctum perimeter.
	// =========================================================================
	for (float Side : {-1.f, 1.f})
	{
		const FVector OuterBank(3250.f, Side * 7450.f, -520.f);
		Place(GnarledRoot, OuterBank + FVector(-400.f, -Side * 500.f, 260.f), FVector(2.35f, 2.35f, 2.55f), Side * -112.f, Side * 8.f);

		const FVector EastRoot(7200.f, Side * 4750.f, -480.f);
		Place(GnarledRoot, EastRoot + FVector(-300.f, -Side * 450.f, 220.f), FVector(2.6f, 2.6f, 2.8f), Side * -142.f, Side * -6.f);

		const FVector WestRoot(-4650.f, Side * 6450.f, -520.f);
		Place(GnarledRoot, WestRoot + FVector(300.f, -Side * 400.f, 240.f), FVector(2.1f, 2.1f, 2.3f), Side * -48.f);
	}

	// =========================================================================
	// 6. AMBIENT SANCTUM DRIFTING EMBERS / GOLDEN MOTES
	// =========================================================================
	if (UNiagaraSystem* MotesSys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Duck/VFX/NS_WorldGoldenMotes.NS_WorldGoldenMotes")))
	{
		const FVector MoteSpots[] = {
			FVector(0.f, 0.f, 450.f),
			FVector(3600.f, 0.f, 650.f),
			FVector(-1800.f, -1400.f, 420.f),
			FVector(-1800.f,  1400.f, 420.f),
		};
		for (int32 M = 0; M < UE_ARRAY_COUNT(MoteSpots); ++M)
		{
			if (UNiagaraComponent* NC = NewObject<UNiagaraComponent>(
				this, *FString::Printf(TEXT("SanctumMotes_%d"), M)))
			{
				NC->SetAsset(MotesSys);
				NC->SetAutoActivate(true);
				NC->SetNetAddressable();
				NC->RegisterComponent();
				NC->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
				NC->SetWorldLocation(FloorCenter + MoteSpots[M]);
				NC->SetWorldScale3D(FVector(2.2f));
				NC->Activate(true);
			}
		}
	}
}
