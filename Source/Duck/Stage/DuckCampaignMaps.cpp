#include "Stage/DuckWorldBuilder.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckHighlandPaths.h"
#include "ProceduralMeshComponent.h"
#include "Core/DuckCampaign.h"
#include "Core/DuckEnding.h"
#include "Core/DuckGameState.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "UObject/Package.h"

void ADuckWorldBuilder::GenerateCampaignLayout(int32 StageIndex, int32 NewSeed, bool bInWild)
{
	bWild = bInWild;
	AssembleLayout(StageIndex, NewSeed, DuckCampaign::Stage(StageIndex));
}

void ADuckWorldBuilder::SetChapterGeometry()
{
	auto DestroyAndVacate = [this](UActorComponent* Comp)
	{
		if (!Comp) return;
		Comp->DestroyComponent();
		if (Comp->GetOuter() == this)
		{
			Comp->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
	};

	for (auto& Component : ChapterScenery)
	{
		DestroyAndVacate(Component.Get());
	}
	ChapterScenery.Reset();

	for (auto& Light : ChapterLights)
	{
		DestroyAndVacate(Light.Get());
	}
	ChapterLights.Reset();

	CageBars.Reset();
	CageRest.Reset();
	DawnEgg.Reset();
	Districts.Reset();
	Spans.Reset();
	Crossings.Reset();
	if (LandscapeMesh)
	{
		DestroyAndVacate(LandscapeMesh.Get());
		LandscapeMesh = nullptr;
	}
	if (CaveMesh)
	{
		DestroyAndVacate(CaveMesh.Get());
		CaveMesh = nullptr;
	}
	if (DeckMesh)
	{
		DestroyAndVacate(DeckMesh.Get());
		DeckMesh = nullptr;
	}
	Region.Reset();

	ApplyChapterBiomeMeshes();

	const bool bClassic = IsClassicHighlands();
	const bool bHighlands = Chapter <= 1;
	if (StageFloor.IsValid())
	{
		StageFloor->SetVisibility(bClassic);
		StageFloor->SetCollisionEnabled(bClassic ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}
	if (HighlandsHorizon.IsValid())
	{
		HighlandsHorizon->SetVisibility(Chapter <= 2);
		HighlandsHorizon->SetWorldScale3D(bClassic ? FVector::OneVector : FVector(1.5, 1.5, 1.35));
	}
	if (Ocean.IsValid())
	{
		Ocean->SetVisibility(bHighlands);
		// The mountains look down on the swell from far above, where strong crests turn into a pattern
		if (auto* Swell = Cast<UMaterialInstanceDynamic>(Ocean->GetMaterial(0)))
			Swell->SetVectorParameterValue(TEXT("ShallowColor"), Chapter == 1 ? FLinearColor(.036f, .25f, .40f) : FLinearColor(.08f, .58f, .68f));
	}
	GreatTreeMesh->SetVisibility(bHighlands);
	GreatTreeMesh->SetCollisionEnabled(bHighlands ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	GreatTreeLight->SetVisibility(bHighlands);
	GreatTreeMotes->SetVisibility(bHighlands);

	for (UPointLightComponent* Lamp : GateLights)
	{
		if (!Lamp) continue;
		Lamp->SetVisibility(bHighlands);
		if (bHighlands)
		{
			Lamp->SetLightColor(FLinearColor(1.f, 0.38f, 0.095f));
			Lamp->SetIntensity(3900.f);
			Lamp->SetAttenuationRadius(440.f);
		}
	}

	for (auto& Vista : SanctumVista)
	{
		if (!Vista.Key.IsValid()) continue;
		const bool bHere = (Vista.Value & (1 << (FMath::Max<int32>(Chapter, 1) - 1))) != 0;
		Vista.Key->SetVisibility(bHere);
		if (Vista.Key->ComponentHasTag(TEXT("Solid"))) Vista.Key->SetCollisionEnabled(bHere ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	}

	if (GetNetMode() != NM_DedicatedServer)
	{
		for (int32 I = 0; I < SanctumLights.Num(); ++I)
		{
			UPointLightComponent* Light = SanctumLights[I].Key.Get();
			if (!Light) continue;
			FLinearColor Color = SanctumLights[I].Value;
			switch (Chapter)
			{
			case 2:
				Color = (I < 2) ? FLinearColor(0.56f, 0.90f, 1.0f) : FLinearColor(0.84f, 0.92f, 1.0f);
				break;
			case 3:
				Color = (I < 2) ? FLinearColor(0.68f, 0.50f, 1.0f) : FLinearColor(0.74f, 0.80f, 1.0f);
				break;
			case 4:
				Color = (I == 1) ? FLinearColor(1.0f, 0.52f, 0.14f) : FLinearColor(1.0f, 0.34f, 0.07f);
				break;
			case 5:
				Color = (I == 1) ? FLinearColor(0.56f, 0.32f, 1.0f) : FLinearColor(1.0f, 0.64f, 0.18f);
				break;
			default:
				break;
			}
			Light->SetLightColor(Color);
		}
	}
}

void ADuckWorldBuilder::DressChapter(int32 Start, int32 Rift)
{
	using namespace DuckStageLandmarks;
	// A server without a screen only needs what stands in the way
	const bool bVisual = GetNetMode() != NM_DedicatedServer;

	const FLinearColor Light[] = {
		{1.f, 0.55f, 0.06f}, {0.26f, 0.86f, 1.f}, {0.62f, 0.42f, 1.f}, {1.f, 0.24f, 0.04f}, {0.96f, 0.48f, 0.10f}};
	const FLinearColor Glow = Light[FMath::Clamp<int32>(Chapter - 1, 0, 4)];
	GreatTreeLight->SetLightColor(Glow);

	// Boss Arena Floor: preserve Stage 1's engraved MI_Pavement; assign triplanar campaign PBR floors on Stages 2-5.
	if (UStaticMeshComponent* Floor = bVisual ? ArenaFloor.Get() : nullptr)
	{
		Floor->EmptyOverrideMaterials();
		if (Chapter >= 2 && Chapter <= 5)
		{
			static constexpr const TCHAR* ArenaFloorMats[] = {
				TEXT("/Game/Duck/Materials/Campaign/MI_ArenaFloor_Mire.MI_ArenaFloor_Mire"),
				TEXT("/Game/Duck/Materials/Campaign/MI_ArenaFloor_Cliffs.MI_ArenaFloor_Cliffs"),
				TEXT("/Game/Duck/Materials/Campaign/MI_ArenaFloor_Caldera.MI_ArenaFloor_Caldera"),
				TEXT("/Game/Duck/Materials/Campaign/MI_ArenaFloor_Spire.MI_ArenaFloor_Spire")
			};
			if (UMaterialInterface* FloorMat = LoadOptionalMaterial(ArenaFloorMats[Chapter - 2]))
			{
				for (int32 Slot = 0; Slot < Floor->GetNumMaterials(); ++Slot)
				{
					Floor->SetMaterial(Slot, FloorMat);
				}
			}
			else if (Chapter == 2)
			{
				if (UMaterialInterface* Matte = LoadOptionalMaterial(TEXT("/Game/Duck/Materials/M_DuckStylizedGround.M_DuckStylizedGround")))
				{
					for (int32 Slot = 0; Slot < Floor->GetNumMaterials(); ++Slot)
					{
						if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Matte, this))
						{
							const FLinearColor IceShade(0.36f, 0.62f, 0.78f);
							MID->SetVectorParameterValue(TEXT("Color"), IceShade);
							MID->SetVectorParameterValue(TEXT("BaseColor"), IceShade);
							MID->SetVectorParameterValue(TEXT("SecondaryColor"), FLinearColor(0.68f, 0.86f, 0.96f));
							MID->SetVectorParameterValue(TEXT("AccentColor"), Glow);
							MID->SetScalarParameterValue(TEXT("Roughness"), 0.34f);
							Floor->SetMaterial(Slot, MID);
						}
					}
				}
			}
		}
	}

	constexpr const TCHAR* Halo = TEXT("/Game/Duck/Meshes/SM_PortalRuneRing.SM_PortalRuneRing");
	constexpr const TCHAR* Pier = TEXT("/Game/Duck/Meshes/SM_SanctumPier.SM_SanctumPier");
	constexpr const TCHAR* Pillar = TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar");
	constexpr const TCHAR* Colossus = TEXT("/Game/Duck/Meshes/SM_SanctumColossusPillar.SM_SanctumColossusPillar");
	constexpr const TCHAR* Monument = TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument");
	constexpr const TCHAR* Rock = TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock");
	constexpr const TCHAR* CragPeak = TEXT("/Game/Duck/Meshes/SM_CragPeak.SM_CragPeak");
	constexpr const TCHAR* GlacierSpire = TEXT("/Game/Duck/Meshes/SM_GlacierSpire.SM_GlacierSpire");
	constexpr const TCHAR* MoonObelisk = TEXT("/Game/Duck/Meshes/SM_MoonObelisk.SM_MoonObelisk");
	constexpr const TCHAR* BasaltCluster = TEXT("/Game/Duck/Meshes/SM_BasaltCluster.SM_BasaltCluster");
	constexpr const TCHAR* SpireButtress = TEXT("/Game/Duck/Meshes/SM_SpireButtress.SM_SpireButtress");
	constexpr const TCHAR* CrowThrone = TEXT("/Game/Duck/Meshes/SM_CrowThrone.SM_CrowThrone");
	constexpr const TCHAR* Orb = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	// Props within reach of the players are solid
	int32 Serial = 0;
	bool bSolid = false;
	auto PlaceVistaProp = [&](
		const TCHAR* PrimaryMesh,
		const TCHAR* FallbackMesh,
		const FVector& At,
		const FVector& Scale,
		const FRotator& Rot = FRotator::ZeroRotator,
		const TCHAR* OverrideMatPath = nullptr,
		const TCHAR* OverrideMatSlot1Path = nullptr) -> UStaticMeshComponent*
	{
		if (!bSolid && !bVisual) return nullptr;
		UStaticMesh* Mesh = LoadOptionalMesh(PrimaryMesh);
		if (!Mesh && FallbackMesh) Mesh = LoadOptionalMesh(FallbackMesh);
		if (!Mesh) return nullptr;

		// The same name on every machine, because players can stand on it
		UStaticMeshComponent* Part = NewObject<UStaticMeshComponent>(this,
			bSolid ? FName(*FString::Printf(TEXT("Landmark_%d_%d_%d"), Chapter, StageLayoutSeed, Serial++)) : NAME_None);
		if (!Part) return nullptr;
		Part->SetStaticMesh(Mesh);
		if (bSolid)
		{
			Part->SetCollisionObjectType(ECC_WorldStatic);
			Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Part->SetCollisionResponseToAllChannels(ECR_Block);
			Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
			Part->SetNetAddressable();
		}
		else Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCastShadow(false);
		Part->RegisterComponent();
		Part->AttachToComponent(RootComponent, FAttachmentTransformRules::KeepWorldTransform);
		Part->SetWorldLocationAndRotation(At, Rot);
		Part->SetWorldScale3D(Scale);
		if (OverrideMatPath || OverrideMatSlot1Path)
		{
			UMaterialInterface* Mat0 = LoadOptionalMaterial(OverrideMatPath);
			UMaterialInterface* Mat1 = LoadOptionalMaterial(OverrideMatSlot1Path);
			for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
			{
				if (Slot == 1 && Mat1) Part->SetMaterial(Slot, Mat1);
				else if (Mat0) Part->SetMaterial(Slot, Mat0);
			}
		}
		ChapterScenery.Add(Part);
		return Part;
	};

	auto PlaceEmissiveHalo = [&](const FVector& At, const FVector& Scale, const FRotator& Rot, FLinearColor Color) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* Part = PlaceVistaProp(Halo, nullptr, At, Scale, Rot);
		if (!Part) return nullptr;
		if (UMaterialInterface* Emissive = LoadOptionalMaterial(TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive")))
		{
			if (UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Emissive, this))
			{
				MID->SetVectorParameterValue(TEXT("Color"), Color * 2.2f);
				MID->SetVectorParameterValue(TEXT("BaseColor"), Color);
				MID->SetVectorParameterValue(TEXT("EmissiveColor"), Color * 3.4f);
				MID->SetScalarParameterValue(TEXT("PulseSpeed"), 1.6f);
				Part->SetMaterial(0, MID);
			}
		}
		return Part;
	};

	const FVector Court = BossArenaCenter - FVector(0.f, 0.f, 140.f);

	if (Chapter <= 1)
	{
		// Shattered, empty Dawn Egg shrine behind the Abbey Gate (sculpted stone + halo, zero BasicShapes).
		const FVector2D Entry = IsClassicHighlands() ? Clearings[Start] : FVector2D(Districts[0]);
		// Behind the party, turned aside until no road runs through it
		FVector2D Away = -FVector2D(SpawnFacingRotation.Vector());
		if (Region)
		{
			// Nor off the edge of a land of rock
			auto Unfit = [&]()
			{
				const FVector2D XY = Entry + Away * 1110.0;
				return Region->Sample(Region->Road, XY) < 520.f || (Region->Rock && (Region->Sample(Region->Margin, XY) < 350.f || FMath::Abs(Region->Sample(Region->Height, XY) - Districts[0].Z) > 260.));
			};
			for (int32 I = 1; I <= 32 && Unfit(); ++I)
			{
				Away = -FVector2D(SpawnFacingRotation.Vector()).GetRotated((I % 2 ? 11.25 : -11.25) * ((I + 1) / 2));
			}
		}
		const FVector2D ShrineXY = Entry + Away * 1110.0;
		const FVector Shrine(ShrineXY, SampleGroundZ(IsClassicHighlands() ? Entry : ShrineXY));
		bSolid = true;
		PlaceVistaProp(Pier, Pillar, Shrine - FVector(0, 0, 12), FVector(1.15f, 1.15f, 0.92f), SpawnFacingRotation);
		for (int32 I = 0; I < 6; ++I)
		{
			const FVector Radial = FVector(250.0, 0.0, 0.0).RotateAngleAxis(I * 60.0, FVector::UpVector);
			PlaceVistaProp(Pillar, Pier, Shrine + Radial - FVector(0, 0, 10),
				FVector(0.55f, 0.55f, (I % 2 == 0) ? 1.15f : 0.68f), FRotator(0.f, I * 60.f, 0.f));
		}
		bSolid = false;
		PlaceEmissiveHalo(Shrine + FVector(0, 0, 510), FVector(1.45f), SpawnFacingRotation + FRotator(0.f, 0.f, 33.f), Glow);

		// Subtle golden arcane halos around the outer Sanctum skyline.
		for (int32 I = 0; I < 8; ++I)
		{
			const double Angle = I * 45.0 + 22.5;
			const FVector Base = Court + FVector(6200.0, 0.0, 1750.0 + 380.0 * FMath::Sin(Angle * 0.14)).RotateAngleAxis(Angle, FVector::UpVector);
			PlaceEmissiveHalo(Base, FVector(2.65f), FRotator(0.f, static_cast<float>(Angle), 0.f), Glow);
		}
		return;
	}

	// Sculpted Boss Arena Skylines beyond the arena lip for Chapters 2-5 (zero BasicShapes!).
	if (Chapter == 2)
	{
		constexpr const TCHAR* MireSnow = TEXT("/Game/Duck/Materials/Campaign/MI_MireSnow.MI_MireSnow");
		constexpr const TCHAR* MireCliff = TEXT("/Game/Duck/Materials/Campaign/MI_MireCliff.MI_MireCliff");
		for (int32 I = 0; I < 16; ++I)
		{
			const double Angle = I * 22.5;
			const FVector Base = Court + FVector(6200.0, 0.0, -240.0).RotateAngleAxis(Angle, FVector::UpVector);
			const float Scale = 2.4f + 0.95f * FMath::Abs(FMath::Sin(I * 1.35f));
			PlaceVistaProp(GlacierSpire, Rock, Base, FVector(Scale, Scale, Scale * 1.25f),
				FRotator(12.f, static_cast<float>(Angle), 0.f));
		}
		for (int32 I = 0; I < 10; ++I)
		{
			const double Angle = I * 36.0 + 14.0;
			const FVector Far = Court + FVector(9400.0, 0.0, -760.0).RotateAngleAxis(Angle, FVector::UpVector);
			const float Scale = 2.4f + 1.1f * FMath::Abs(FMath::Cos(I * 1.1f));
			PlaceVistaProp(CragPeak, Rock, Far, FVector(Scale * 1.15f, Scale, Scale * 1.10f),
				FRotator(0.f, static_cast<float>(Angle + 180.0), 0.f), MireCliff, MireSnow);
		}
		return;
	}

	if (Chapter == 3)
	{
		constexpr const TCHAR* MoonCliff = TEXT("/Game/Duck/Materials/Campaign/MI_MoonCliff.MI_MoonCliff");
		constexpr const TCHAR* MoonGround = TEXT("/Game/Duck/Materials/Campaign/MI_MoonGround.MI_MoonGround");
		for (int32 I = 0; I < 16; ++I)
		{
			const double Angle = I * 22.5;
			const FVector Base = Court + FVector(6300.0, 0.0, 0.0).RotateAngleAxis(Angle, FVector::UpVector);
			if (I % 4 == 0)
			{
				PlaceEmissiveHalo(Base + FVector(0.0, 0.0, 2050.0), FVector(4.8f),
					FRotator(0.f, static_cast<float>(Angle), 0.f), Glow);
			}
			else
			{
				const float Scale = 2.0f + 0.9f * FMath::Abs(FMath::Sin(I * 1.2f));
				PlaceVistaProp(MoonObelisk, Monument, Base - FVector(0.0, 0.0, 220.0),
					FVector(Scale, Scale, Scale * 1.2f), FRotator(0.f, static_cast<float>(Angle + 180.0), 0.f));
			}
		}
		for (int32 I = 0; I < 10; ++I)
		{
			const double Angle = I * 36.0 + 18.0;
			const FVector Far = Court + FVector(9600.0, 0.0, -900.0).RotateAngleAxis(Angle, FVector::UpVector);
			const float Scale = 2.6f + 1.2f * FMath::Abs(FMath::Sin(I * 1.7f));
			PlaceVistaProp(CragPeak, Rock, Far, FVector(Scale, Scale * 1.1f, Scale * 1.25f),
				FRotator(0.f, static_cast<float>(Angle + 180.0), 0.f), MoonCliff, MoonGround);
		}
		return;
	}

	if (Chapter == 4)
	{
		constexpr const TCHAR* CalderaCliff = TEXT("/Game/Duck/Materials/Campaign/MI_CalderaCliff.MI_CalderaCliff");
		constexpr const TCHAR* CalderaAsh = TEXT("/Game/Duck/Materials/Campaign/MI_CalderaAsh.MI_CalderaAsh");
		for (int32 I = 0; I < 16; ++I)
		{
			const double Angle = I * 22.5;
			const FVector Base = Court + FVector(6200.0, 0.0, -240.0).RotateAngleAxis(Angle, FVector::UpVector);
			const float Scale = 2.4f + 1.25f * FMath::Abs(FMath::Sin(I * 1.5f));
			PlaceVistaProp(BasaltCluster, Rock, Base, FVector(Scale, Scale, Scale * 1.22f),
				FRotator(0.f, static_cast<float>(Angle + 180.0), 0.f));
		}
		for (int32 I = 0; I < 10; ++I)
		{
			const double Angle = I * 36.0 + 12.0;
			const FVector Far = Court + FVector(9400.0, 0.0, -780.0).RotateAngleAxis(Angle, FVector::UpVector);
			const float Scale = 2.8f + 1.2f * FMath::Abs(FMath::Cos(I * 1.3f));
			PlaceVistaProp(CragPeak, Rock, Far, FVector(Scale * 1.15f, Scale, Scale * 1.15f),
				FRotator(0.f, static_cast<float>(Angle + 180.0), 0.f), CalderaCliff, CalderaAsh);
		}
		return;
	}

	// Chapter 5: Malcor's Obsidian Spire skyline + monumental SM_CrowThrone + Golden Egg of Dawn in ornate gilded cage!
	constexpr const TCHAR* SpireGold = TEXT("/Game/Duck/Materials/Campaign/MI_SpireGoldTrim.MI_SpireGoldTrim");
	constexpr const TCHAR* SpireWall = TEXT("/Game/Duck/Materials/Campaign/MI_SpireWall.MI_SpireWall");
	for (int32 I = 0; I < 16; ++I)
	{
		if (I == 0 || I == 1 || I == 15 || I == 8) continue;
		const double Angle = I * 22.5;
		const FVector Base = Court + FVector(6450.0, 0.0, -260.0).RotateAngleAxis(Angle, FVector::UpVector);
		const float Scale = 2.2f + 0.9f * FMath::Abs(FMath::Sin(I * 1.4f));
		PlaceVistaProp(SpireButtress, Colossus, Base, FVector(Scale, Scale, Scale * 1.25f),
			FRotator(0.f, static_cast<float>(Angle + 180.0), 0.f));
	}
	for (int32 I = 0; I < 8; ++I)
	{
		const double Angle = I * 45.0 + 22.5;
		const FVector Far = Court + FVector(9800.0, 0.0, -900.0).RotateAngleAxis(Angle, FVector::UpVector);
		PlaceVistaProp(CragPeak, Rock, Far, FVector(3.1f, 2.8f, 3.6f),
			FRotator(0.f, static_cast<float>(Angle + 180.0), 0.f), SpireWall);
	}

	// Monumental SM_CrowThrone (6.5 x 11 x 13.5 m) scaled to 2.05x so its open central gilded arch
	// (Y in [-430, +430], Z in [370, 1763]) & Sovereign Halo (Z=1271) frame DawnEgg + CageBars dead-center!
	bSolid = true;
	if (LoadOptionalMesh(CrowThrone))
	{
		PlaceVistaProp(CrowThrone, nullptr, Court + FVector(4980.0, 0.0, -20.0), FVector(2.05f), FRotator(0.f, 180.f, 0.f));
	}
	else
	{
		PlaceVistaProp(Monument, Colossus, Court + FVector(5650.0, 0.0, -20.0), FVector(3.2f, 3.2f, 3.8f), FRotator(0.f, 180.f, 0.f));
	}
	for (double Side : { -1.0, 1.0 })
	{
		PlaceVistaProp(SpireButtress, Colossus, Court + FVector(5450.0, Side * 1950.0, -30.0),
			FVector(1.85f, 1.85f, 2.05f), FRotator(0.f, static_cast<float>(180.0 + Side * 18.0), 0.f));
	}

	bSolid = false;

	// Golden Egg of Dawn suspended inside an ornate gilded cage framed by the Crow Throne's arch.
	const FVector Center = BossArenaCenter + FVector(4710.0, 0.0, 1000.0);
	DawnEgg = PlaceVistaProp(TEXT("/Game/Duck/Meshes/SM_DawnEgg.SM_DawnEgg"), Orb, Center, FVector(1.f), FRotator(0.f, 180.f, 0.f));

	// Ornate gilded cage rings (SM_PortalRuneRing laid horizontal) + 10 sleek fluted gothic bars (zero Cylinders!).
	for (double Z : { -465.0, 465.0 })
	{
		if (UStaticMeshComponent* Ring = PlaceVistaProp(Halo, nullptr, Center + FVector(0.0, 0.0, Z),
			FVector(2.05f), FRotator(90.f, 0.f, 0.f), SpireGold))
		{
			CageBars.Add(Ring);
		}
	}
	for (int32 I = 0; I < 10; ++I)
	{
		const FVector Bar = FVector(398.0, 0.0, -465.0).RotateAngleAxis(I * 36.0 + 18.0, FVector::UpVector);
		if (UStaticMeshComponent* Rod = PlaceVistaProp(Colossus, Pillar, Center + Bar,
			FVector(0.055f, 0.055f, 0.52f), FRotator(0.f, static_cast<float>(I * 36.0 + 18.0), 0.f), SpireGold))
		{
			CageBars.Add(Rod);
		}
	}
	RefreshDawnCage();
}

void ADuckWorldBuilder::RefreshDawnCage()
{
	if (!DawnEgg.IsValid()) return;
	const ADuckGameState* GS = GetWorld()->GetGameState<ADuckGameState>();
	// The ending breaks the cage on screen. Until then it stays shut.
	const bool bFree = GS && DuckCampaign::IsFinale(GS->StageIndex) && GS->StagePhase == EDuckStagePhase::StageCleared &&
		(GS->EndingServerTime <= 0.f || GS->GetServerWorldTimeSeconds() > GS->EndingServerTime + ADuckEnding::DawnShot);
	PoseDawnCage(bFree, bFree);
}

void ADuckWorldBuilder::PoseDawnCage(float Break, float Freed)
{
	if (!DawnEgg.IsValid()) return;
	const FVector Cage = BossArenaCenter + GetCagePlace();
	for (int32 I = 0; I < CageBars.Num(); ++I)
	{
		UStaticMeshComponent* Bar = CageBars[I].Get();
		if (!Bar) continue;
		if (!CageRest.IsValidIndex(I)) CageRest.Add(Bar->GetComponentTransform());
		Bar->SetVisibility(Break < 1.f);
		// The two rings fly up and down, the ten rods outward. Everything tumbles and drops.
		const FVector Rest = CageRest[I].GetLocation();
		const FVector Way = I < 2 ? FVector(0., 0., Rest.Z > Cage.Z ? 1. : -1.) : (Rest - Cage).GetSafeNormal2D();
		const float Out = 1.f - FMath::Square(1.f - Break);
		Bar->SetWorldLocationAndRotation(Rest + Way * 1050. * Out - FVector(0., 0., 900. * Break * Break),
			FQuat(FVector::CrossProduct(FVector::UpVector, Way + FVector(0.01, 0.02, 0.)).GetSafeNormal(), 2.6f * Break) * CageRest[I].GetRotation());
	}
	const FVector Free = BossArenaCenter + GetFreePlace();
	DawnEgg->SetWorldLocation(FMath::Lerp(Cage, Free, Freed) + FVector(0., 0., 210. * FMath::Sin(Freed * UE_PI)));
}
