#include "Stage/DuckWorldBuilder.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

void ADuckWorldBuilder::BuildCampaignCourt()
{
	const bool bAbbey = Chapter <= 1;
	for (const TWeakObjectPtr<UStaticMeshComponent>& Ref : OriginalCourt)
	{
		if (UStaticMeshComponent* Prop = Ref.Get())
		{
			Prop->SetVisibility(bAbbey);
			Prop->SetCollisionEnabled(bAbbey ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
		}
	}
	if (bAbbey) return;

	// Local coordinates use the floor as zero. Keep the east-west combat spine
	// (Y in [-900, 900]), player arrival (-1950, 0), boss spawn, 3 pylons
	// (R=2250 at 30/150/270 deg), Forge (3750, -820), and NextStagePortal (3600, 0) clear.
	const FVector Floor = BossArenaCenter - FVector(0.f, 0.f, 140.f);

	// Sculpted fallbacks ensure zero Engine BasicShapes ever appear as boss cover.
	constexpr const TCHAR* FallbackPier = TEXT("/Game/Duck/Meshes/SM_SanctumPier.SM_SanctumPier");
	constexpr const TCHAR* FallbackRock = TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock");
	constexpr const TCHAR* FallbackPillar = TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar");
	constexpr const TCHAR* FallbackGate = TEXT("/Game/Duck/Meshes/SM_AbbeyGate.SM_AbbeyGate");
	constexpr const TCHAR* FallbackColossus = TEXT("/Game/Duck/Meshes/SM_SanctumColossusPillar.SM_SanctumColossusPillar");
	constexpr const TCHAR* FallbackMonument = TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument");
	constexpr const TCHAR* SanctumBrazier = TEXT("/Game/Duck/Meshes/SM_SanctumBrazierTower.SM_SanctumBrazierTower");

	int32 Serial = 0;
	auto PlaceSolid = [&](
		const TCHAR* PrimaryMesh,
		const TCHAR* FallbackMesh,
		const FVector& Offset,
		const FVector& Scale,
		double Yaw,
		FLinearColor FallbackTint,
		bool bIgnoreCamera,
		const TCHAR* OverrideMatPath = nullptr) -> UStaticMeshComponent*
	{
		// Stable names let clients resolve moving characters' movement bases cleanly.
		const FName Name(*FString::Printf(TEXT("Court_%d_%d_%d"), Chapter, StageLayoutSeed, Serial++));
		UStaticMesh* Mesh = LoadOptionalMesh(PrimaryMesh);
		if (!Mesh && FallbackMesh)
		{
			Mesh = LoadOptionalMesh(FallbackMesh);
		}
		if (!Mesh)
		{
			return nullptr;
		}

		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this, Name);
		if (!Part) return nullptr;

		Part->SetStaticMesh(Mesh);
		Part->SetCollisionObjectType(ECC_WorldStatic);
		Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Part->SetCollisionResponseToAllChannels(ECR_Block);
		if (bIgnoreCamera)
		{
			Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
		}
		Part->SetNetAddressable();
		Part->RegisterComponent();
		Part->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
		Part->SetWorldLocationAndRotation(Floor + Offset, FRotator(0.0, Yaw, 0.0));
		Part->SetWorldScale3D(Scale);

		if (OverrideMatPath && GetNetMode() != NM_DedicatedServer)
		{
			if (UMaterialInterface* Mat = LoadOptionalMaterial(OverrideMatPath))
			{
				for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
				{
					Part->SetMaterial(Slot, Mat);
				}
			}
		}

		ChapterScenery.Add(Part);
		(void)FallbackTint;
		return Part;
	};

	auto Polar = [](double Radius, double Degrees, double Z)
	{
		return FVector(Radius, 0.0, Z).RotateAngleAxis(Degrees, FVector::UpVector);
	};

	switch (Chapter)
	{
	case 2:
	{
		// Glacier Rook Court: stepped climbable SM_FrozenFloe (4.4x4.4x1.2m) ice platforms,
		// jagged SM_GlacierSpire cover & crystal rim walls, and SM_GlacierArch framing east exit.
		constexpr const TCHAR* FrozenFloe = TEXT("/Game/Duck/Meshes/SM_FrozenFloe.SM_FrozenFloe");
		constexpr const TCHAR* GlacierSpire = TEXT("/Game/Duck/Meshes/SM_GlacierSpire.SM_GlacierSpire");
		constexpr const TCHAR* GlacierArch = TEXT("/Game/Duck/Meshes/SM_GlacierArch.SM_GlacierArch");
		const bool bHasFloe = LoadOptionalMesh(FrozenFloe) != nullptr;
		const float FloeZDiv = bHasFloe ? 120.f : 101.f;
		const FLinearColor IceTint(0.38f, 0.74f, 0.90f);

		struct FFloePair { double Angle; double HighR; double StepAngle; double StepR; };
		const FFloePair Pairs[] = {
			{  42.0, 3150.0,  55.0, 2880.0 },
			{  90.0, 3150.0,  77.0, 2940.0 },
			{ 138.0, 3150.0, 125.0, 2880.0 },
			{ 222.0, 3150.0, 235.0, 2880.0 },
			{ 270.0, 3360.0, 257.0, 3180.0 },
			{ 318.0, 3150.0, 305.0, 2880.0 },
		};
		for (const FFloePair& Pair : Pairs)
		{
			// High ice floe (~174 cm top, ~9.2 m wide)
			PlaceSolid(FrozenFloe, FallbackPier, Polar(Pair.HighR, Pair.Angle, -12.0),
				FVector(2.10f, 2.10f, 186.f / FloeZDiv), Pair.Angle, IceTint, false,
				bHasFloe ? nullptr : TEXT("/Game/Duck/Materials/Campaign/MI_MireIce.MI_MireIce"));
			// Jumpable lower step floe (~86 cm top, ~6.0 m wide)
			PlaceSolid(FrozenFloe, FallbackPier, Polar(Pair.StepR, Pair.StepAngle, -12.0),
				FVector(1.36f, 1.36f, 98.f / FloeZDiv), Pair.StepAngle, IceTint, false,
				bHasFloe ? nullptr : TEXT("/Game/Duck/Materials/Campaign/MI_MireSnow.MI_MireSnow"));
		}

		// Perimeter glacier crystal walls + 4 interior cover spires (off-axis, well clear of pylons & spine)
		for (double Angle : { 36.0, 90.0, 144.0, 216.0, 270.0, 324.0 })
		{
			PlaceSolid(GlacierSpire, FallbackRock, Polar(4520.0, Angle, -24.0),
				FVector(1.55f, 1.55f, 1.65f), Angle + 180.0, IceTint, true);
			for (double Side : { -1.0, 1.0 })
			{
				PlaceSolid(GlacierSpire, FallbackRock, Polar(4640.0, Angle + Side * 5.2, -24.0),
					FVector(1.05f, 1.05f, 1.12f), Angle + 180.0 + Side * 24.0, IceTint, true);
			}
		}
		for (double Angle : { 54.0, 126.0, 234.0, 306.0 })
		{
			PlaceSolid(GlacierSpire, FallbackRock, Polar(1780.0, Angle, -18.0),
				FVector(0.92f, 0.92f, 1.05f), Angle + 22.0, IceTint, true);
		}

		// Eastern exit archway behind NextStagePortal (+3600, 0)
		PlaceSolid(GlacierArch, FallbackGate, FVector(4520.0, 0.0, -12.0),
			FVector(1.26f), 180.0, IceTint, true);
		break;
	}

	case 3:
	{
		// Veil of the Eclipse Court: two stepped moonlit crescents (SM_SanctumPier),
		// SM_MoonObelisk lunar cover monoliths, and SM_MoonArch portals framing flanks & exit.
		constexpr const TCHAR* MoonObelisk = TEXT("/Game/Duck/Meshes/SM_MoonObelisk.SM_MoonObelisk");
		constexpr const TCHAR* MoonArch = TEXT("/Game/Duck/Meshes/SM_MoonArch.SM_MoonArch");
		constexpr const TCHAR* MoonBridgeMat = TEXT("/Game/Duck/Materials/Campaign/MI_MoonBridge.MI_MoonBridge");
		const FLinearColor MoonTint(0.22f, 0.18f, 0.38f);

		for (double Axis : { 90.0, 270.0 })
		{
			for (int32 I = -5; I <= 5; ++I)
			{
				if (I == 0) continue;
				const double Yaw = Axis + I * 10.5;
				const double Top = 88.0 * FMath::Min(4, 6 - FMath::Abs(I));
				PlaceSolid(FallbackPier, FallbackPier, Polar(3140.0, Yaw, -12.0),
					FVector(1.48f, 1.16f, static_cast<float>((Top + 12.0) / 101.0)),
					Yaw, MoonTint, false, MoonBridgeMat);
			}
			// Flank archway framing the broken crescent gap
			PlaceSolid(MoonArch, FallbackGate, Polar(4380.0, Axis, -12.0),
				FVector(1.16f), Axis + 180.0, MoonTint, true);
		}

		// 4 interior lunar obelisks (off-axis, well clear of pylons & spine) + 6 outer obelisk sentinels
		for (double Angle : { 60.0, 120.0, 240.0, 300.0 })
		{
			PlaceSolid(MoonObelisk, FallbackMonument, Polar(1680.0, Angle, -14.0),
				FVector(0.95f, 0.95f, 1.05f), Angle + 180.0, MoonTint, true);
		}
		for (double Angle : { 38.0, 142.0, 218.0, 322.0 })
		{
			PlaceSolid(MoonObelisk, FallbackMonument, Polar(4520.0, Angle, -18.0),
				FVector(1.38f, 1.38f, 1.48f), Angle + 180.0, MoonTint, true);
		}

		// Eastern exit arch framing NextStagePortal
		PlaceSolid(MoonArch, FallbackGate, FVector(4520.0, 0.0, -12.0),
			FVector(1.26f), 180.0, MoonTint, true);
		break;
	}

	case 4:
	{
		// Caldera King Court: stepped climbable SM_VolcanicVent (5.2x5.2x1.2m) platforms
		// to evade ground quakes, SM_BasaltCluster magma-veined perimeter pillars, SM_CalderaGate exit.
		constexpr const TCHAR* VolcanicVent = TEXT("/Game/Duck/Meshes/SM_VolcanicVent.SM_VolcanicVent");
		constexpr const TCHAR* BasaltCluster = TEXT("/Game/Duck/Meshes/SM_BasaltCluster.SM_BasaltCluster");
		constexpr const TCHAR* CalderaGate = TEXT("/Game/Duck/Meshes/SM_CalderaGate.SM_CalderaGate");
		const bool bHasVent = LoadOptionalMesh(VolcanicVent) != nullptr;
		const float VentZDiv = bHasVent ? 120.f : 101.f;
		const float VentXY = bHasVent ? 1.24f : 1.56f;
		const FLinearColor BasaltTint(0.14f, 0.07f, 0.05f);

		// 4 diagonal stepped volcanic vent spokes (clear of spine & all 3 pylons)
		for (double Angle : { 48.0, 132.0, 228.0, 312.0 })
		{
			for (int32 Tier = 0; Tier < 3; ++Tier)
			{
				const double Radius = 2160.0 + 720.0 * Tier;
				const double Height = 90.0 * (Tier + 1);
				PlaceSolid(VolcanicVent, FallbackPier, Polar(Radius, Angle, -14.0),
					FVector(VentXY, VentXY, static_cast<float>((Height + 14.0) / VentZDiv)),
					Angle + Tier * 30.0, BasaltTint, false,
					bHasVent ? nullptr : TEXT("/Game/Duck/Materials/Campaign/MI_CalderaCliff.MI_CalderaCliff"));
			}
		}
		// North & South stepped vents placed outside Pylon 2 (R=2250 at 270 deg)
		for (double Angle : { 90.0, 270.0 })
		{
			for (int32 Tier = 0; Tier < 3; ++Tier)
			{
				const double Radius = 2960.0 + 700.0 * Tier;
				const double Height = 90.0 * (Tier + 1);
				PlaceSolid(VolcanicVent, FallbackPier, Polar(Radius, Angle, -14.0),
					FVector(VentXY, VentXY, static_cast<float>((Height + 14.0) / VentZDiv)),
					Angle + Tier * 30.0, BasaltTint, false,
					bHasVent ? nullptr : TEXT("/Game/Duck/Materials/Campaign/MI_CalderaCliff.MI_CalderaCliff"));
			}
		}

		// Sculpted hexagonal magma-veined basalt perimeter clusters + ember braziers
		for (double Angle : { 36.0, 70.0, 110.0, 144.0, 216.0, 250.0, 290.0, 324.0 })
		{
			PlaceSolid(BasaltCluster, FallbackRock, Polar(4500.0, Angle, -26.0),
				FVector(1.45f, 1.45f, 1.65f), Angle + 180.0, BasaltTint, true);
		}
		for (double Angle : { 54.0, 126.0, 234.0, 306.0 })
		{
			PlaceSolid(SanctumBrazier, FallbackPillar, Polar(4180.0, Angle, -10.0),
				FVector(1.05f), Angle + 180.0, BasaltTint, true);
		}

		// Eastern Caldera exit gate framing NextStagePortal
		PlaceSolid(CalderaGate, FallbackGate, FVector(4520.0, 0.0, -12.0),
			FVector(1.26f), 180.0, BasaltTint, true);
		break;
	}

	case 5:
	{
		// Malcor's Obsidian Spire Court: raised SM_SanctumPier obsidian nave galleries,
		// SM_SpireButtress gothic buttresses, and SM_SpireGate side/west portals keeping
		// the east-west nave sightline straight to Malcor -> Golden Egg -> SM_CrowThrone open.
		constexpr const TCHAR* SpireButtress = TEXT("/Game/Duck/Meshes/SM_SpireButtress.SM_SpireButtress");
		constexpr const TCHAR* SpireGate = TEXT("/Game/Duck/Meshes/SM_SpireGate.SM_SpireGate");
		constexpr const TCHAR* SpireFlagstoneMat = TEXT("/Game/Duck/Materials/Campaign/MI_SpireFlagstone.MI_SpireFlagstone");
		const FLinearColor SpireTint(0.08f, 0.06f, 0.14f);

		for (double Side : { -1.0, 1.0 })
		{
			// 3 stepped obsidian nave gallery tiers (88 cm rises, clear of Pylon 2 at Y=-2250)
			for (int32 Tier = 0; Tier < 3; ++Tier)
			{
				const double Height = 88.0 * (Tier + 1);
				const double Y = Side * (2840.0 + Tier * 560.0);
				const int32 HalfSpan = 3 - (Tier == 2 ? 1 : 0);
				for (int32 I = -HalfSpan; I <= HalfSpan; ++I)
				{
					PlaceSolid(FallbackPier, FallbackPier, FVector(I * 680.0, Y, -12.0),
						FVector(1.66f, 1.38f, static_cast<float>((Height + 12.0) / 101.0)),
						0.0, SpireTint, false, SpireFlagstoneMat);
				}
			}

			// Interior gothic buttresses flanking the nave (clear of spine & pylons)
			for (double X : { -2650.0, -1120.0, 1120.0, 2650.0 })
			{
				const float ZScale = FMath::Abs(X) < 1500.0 ? 0.92f : 1.12f;
				PlaceSolid(SpireButtress, FallbackColossus, FVector(X, Side * 1820.0, -16.0),
					FVector(0.95f, 0.95f, ZScale), Side > 0.0 ? -90.0 : 90.0, SpireTint, true);
			}

			// Outer towering buttress piers & cathedral flank gate
			for (double X : { -2550.0, 2550.0 })
			{
				PlaceSolid(SpireButtress, FallbackColossus, FVector(X, Side * 4420.0, -24.0),
					FVector(1.32f, 1.32f, 1.38f), Side > 0.0 ? -90.0 : 90.0, SpireTint, true);
			}
			PlaceSolid(SpireGate, FallbackGate, FVector(0.0, Side * 4480.0, -12.0),
				FVector(1.22f), Side > 0.0 ? -90.0 : 90.0, SpireTint, true);
		}

		// Grand Western Arrival Gate behind the party spawn (-1950, 0)
		PlaceSolid(SpireGate, FallbackGate, FVector(-4560.0, 0.0, -12.0),
			FVector(1.26f), 0.0, SpireTint, true);
		break;
	}

	default:
		break;
	}
}
