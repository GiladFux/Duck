#include "Stage/DuckWorldBuilder.h"
#include "Stage/DuckLandscapeMesh.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace DuckDistrict
{
	inline FIntVector QuantizePos(const FVector& P)
	{
		return FIntVector(
			FMath::RoundToInt(P.X * 2.0),
			FMath::RoundToInt(P.Y * 2.0),
			FMath::RoundToInt(P.Z * 2.0));
	}

	// Separate surface batches keep terrain collision independent of non-solid planes.
	struct FBatch
	{
		TArray<FVector> Vertices, Normals;
		TArray<FVector2D> UV;
		TArray<int32> Faces;
		TArray<FProcMeshTangent> Tangents;
		TMap<FIntVector, int32> VertexLookup;

		int32 AddSharedVertex(const FVector& P)
		{
			const FIntVector Key = QuantizePos(P);
			if (const int32* Existing = VertexLookup.Find(Key))
			{
				return *Existing;
			}
			const int32 Index = Vertices.Num();
			Vertices.Add(P);
			Normals.Add(FVector::UpVector);
			UV.Add(FVector2D(P.X + P.Z * 0.5, P.Y + P.Z * 0.5) / 450.0);
			VertexLookup.Add(Key, Index);
			return Index;
		}

		// Area-weighted smooth triangle for walkable Ground/Lane meshes.
		void TriangleSmooth(const FVector& A, const FVector& B, const FVector& C, TMap<FIntVector, FVector>& NormalAccum)
		{
			const FVector AreaN = FVector::CrossProduct(B - A, C - A);
			if (AreaN.SizeSquared() < 1.e-6) return;
			const int32 IA = AddSharedVertex(A);
			const int32 IB = AddSharedVertex(B);
			const int32 IC = AddSharedVertex(C);
			if (IA == IB || IB == IC || IC == IA) return;
			NormalAccum.FindOrAdd(QuantizePos(A)) += AreaN;
			NormalAccum.FindOrAdd(QuantizePos(B)) += AreaN;
			NormalAccum.FindOrAdd(QuantizePos(C)) += AreaN;
			Faces.Append({IA, IC, IB});
		}

		// Crisp flat-shaded triangle for vertical Cliff skirts and Sea quads.
		void TriangleFlat(const FVector& A, const FVector& B, const FVector& C)
		{
			const FVector N = FVector::CrossProduct(B - A, C - A).GetSafeNormal();
			if (N.IsNearlyZero()) return;
			const int32 I = Vertices.Num();
			for (const FVector& P : {A, B, C})
			{
				Vertices.Add(P);
				Normals.Add(N);
				UV.Add(FVector2D(P.X + P.Z * 0.5, P.Y + P.Z * 0.5) / 450.0);
			}
			Faces.Append({I, I + 2, I + 1});
		}

		void QuadFlat(const FVector& A, const FVector& B, const FVector& C, const FVector& D)
		{
			TriangleFlat(A, B, C);
			TriangleFlat(C, D, A);
		}

		void ApplySmoothNormals(const TMap<FIntVector, FVector>& NormalAccum)
		{
			for (int32 I = 0; I < Vertices.Num(); ++I)
			{
				if (const FVector* Sum = NormalAccum.Find(QuantizePos(Vertices[I])))
				{
					Normals[I] = Sum->GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
				}
			}
		}

		void BuildTangents()
		{
			Tangents.Reset(Normals.Num());
			for (const FVector& N : Normals)
			{
				const FVector Ref = FMath::Abs(N.Y) < 0.9 ? FVector(0.0, 1.0, 0.0) : FVector(1.0, 0.0, 0.0);
				Tangents.Add(FProcMeshTangent(FVector::CrossProduct(Ref, N).GetSafeNormal(UE_SMALL_NUMBER, FVector(1.0, 0.0, 0.0)), false));
			}
		}
	};

	struct FPoint
	{
		FVector P;
		double Margin;
		double Road;
		double LaneDist; // Track(XY) - Road: >= 0 inside Lane, < 0 inside Ground
	};

	// Clip each triangle smoothly against Margin >= 0 (emitting crisp Cliff skirts),
	// then split resulting land triangles smoothly against LaneDist >= 0 so the
	// Lane/Ground shoreline forms a razor-smooth curved contour with welded normals.
	void CutDeck(
		FBatch& GroundBatch,
		FBatch& LaneBatch,
		FBatch& CliffBatch,
		const FPoint& A,
		const FPoint& B,
		const FPoint& C,
		TMap<FIntVector, FVector>& NormalAccum)
	{
		const FPoint* Loop[] = {&A, &B, &C, &A};
		FPoint LandPoly[4];
		FVector Ends[2];
		int32 LandCount = 0, Cuts = 0;
		for (int32 I = 0; I < 3; ++I)
		{
			const FPoint& From = *Loop[I];
			const FPoint& To = *Loop[I + 1];
			if (From.Margin >= 0.0) LandPoly[LandCount++] = From;
			if ((From.Margin >= 0.0) != (To.Margin >= 0.0))
			{
				const double T = From.Margin / (From.Margin - To.Margin);
				const FVector EdgeP = FMath::Lerp(From.P, To.P, T);
				LandPoly[LandCount++] = FPoint{
					EdgeP,
					0.0,
					FMath::Lerp(From.Road, To.Road, T),
					FMath::Lerp(From.LaneDist, To.LaneDist, T)
				};
				Ends[From.Margin >= 0.0 ? 0 : 1] = EdgeP;
				++Cuts;
			}
		}
		if (Cuts == 2)
		{
			const FVector Drop(0.0, 0.0, 5200.0);
			CliffBatch.QuadFlat(Ends[0], Ends[0] - Drop, Ends[1] - Drop, Ends[1]);
		}

		auto SplitByLane = [&](const FPoint& P0, const FPoint& P1, const FPoint& P2)
		{
			const FPoint* Tri[] = {&P0, &P1, &P2, &P0};
			FVector LanePoly[4], GroundPoly[4];
			int32 LaneCount = 0, GroundCount = 0;
			for (int32 K = 0; K < 3; ++K)
			{
				const FPoint& From = *Tri[K];
				const FPoint& To = *Tri[K + 1];
				const bool bFromLane = From.LaneDist >= 0.0;
				const bool bToLane = To.LaneDist >= 0.0;
				if (bFromLane) LanePoly[LaneCount++] = From.P;
				else GroundPoly[GroundCount++] = From.P;
				if (bFromLane != bToLane)
				{
					const double T = From.LaneDist / (From.LaneDist - To.LaneDist);
					const FVector EdgeP = FMath::Lerp(From.P, To.P, T);
					LanePoly[LaneCount++] = EdgeP;
					GroundPoly[GroundCount++] = EdgeP;
				}
			}
			for (int32 K = 2; K < LaneCount; ++K)
			{
				LaneBatch.TriangleSmooth(LanePoly[0], LanePoly[K - 1], LanePoly[K], NormalAccum);
			}
			for (int32 K = 2; K < GroundCount; ++K)
			{
				GroundBatch.TriangleSmooth(GroundPoly[0], GroundPoly[K - 1], GroundPoly[K], NormalAccum);
			}
		};

		for (int32 I = 2; I < LandCount; ++I)
		{
			SplitByLane(LandPoly[0], LandPoly[I - 1], LandPoly[I]);
		}
	}
}

void ADuckWorldBuilder::BuildDistricts(int32 Seed, FVector2D& Start, FVector2D& End, FRotator& Exit)
{
	using namespace DuckDistrict;
	// Stable movement base name derived from replicated Chapter + Seed.
	const FName BaseName(*FString::Printf(TEXT("Landscape_%d_%d"), Chapter, Seed));
	LandscapeMesh = NewObject<UDuckLandscapeMesh>(this, BaseName);
	LandscapeMesh->SetupAttachment(RootComponent);
	LandscapeMesh->SetCollisionObjectType(ECC_WorldStatic);
	LandscapeMesh->SetCollisionResponseToAllChannels(ECR_Block);
	LandscapeMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	LandscapeMesh->bUseAsyncCooking = false;
	LandscapeMesh->SetNetAddressable();
	LandscapeMesh->SetCastShadow(true);
	LandscapeMesh->RegisterComponent();

	// Each district is a reward clearing. Links are bidirectional; the first
	// and last links also define the facing at the entrance and boss gate.
	switch (Chapter)
	{
	case 2: // The river forks around two raised wooded banks and rejoins at the pass.
		Districts = {{-13900,0,60},{-8200,2400,80},{-3300,-2100,50},{2700,-2500,50},{8000,1600,90},
			{-7000,-7200,390},{1000,-9300,560},{-1800,8100,480},{6700,7900,330},{13700,0,310}};
		Spans = {{0,1},{1,2},{2,3},{3,4},{0,5},{5,2},{5,6},{6,3},{1,7},{7,8},{8,4},{8,9},{4,9}};
		break;
	case 3: // Two ascending switchbacks meet on the hanging central balcony.
		Districts = {{-12800,-6300,180},{-12200,1000,540},{-6900,8200,980},{-1300,2600,1380},
			{-5400,-6200,840},{2100,-8200,1650},{5300,-900,2000},{5200,8800,2170},{12200,5300,2720},{13200,-4500,3050}};
		Spans = {{0,1},{1,2},{2,3},{0,4},{4,3},{4,5},{5,6},{3,6},{3,7},{7,8},{6,8},{6,9},{8,9}};
		break;
	case 4: // Counter-rotating routes circle a completely open central crater.
		Districts = {{-13800,0,630},{-9500,-6400,370},{-3600,-10600,100},{3900,-10500,220},{9400,-6100,460},
			{-8700,6900,900},{-1900,9700,1130},{5200,10200,820},{9700,5400,430},{-6100,0,240},{5950,0,290},{13900,0,600}};
		Spans = {{0,1},{1,2},{2,3},{3,4},{4,11},{0,9},{9,1},{9,5},{0,5},{5,6},{6,7},{7,8},{4,10},{10,8},{10,11},{8,11}};
		break;
	default: // Fortress forecourt, prison wings and two parallel elevated galleries.
		Districts = {{-14200,0,100},{-7500,0,450},{-7500,-8300,950},{-7500,8300,950},{0,-8300,1470},
			{0,8300,1470},{0,0,1020},{7500,-8300,2080},{7500,8300,2080},{7500,0,1780},{14300,0,2540}};
		Spans = {{0,1},{1,2},{1,3},{2,4},{3,5},{4,6},{5,6},{1,6},{4,7},{5,8},{7,9},{8,9},{9,10}};
		break;
	}
	if (Seed & 1) for (auto& P : Districts) P.Y *= -1.0;
	for (const FIntPoint Link : Spans) Crossings.Add((Districts[Link.X] + Districts[Link.Y]) * 0.5);

	Start = FVector2D(Districts[0]);
	End = FVector2D(Districts.Last());
	SpawnFacingRotation = (Districts[1] - Districts[0]).GetSafeNormal2D().Rotation();
	Exit = (Districts[Spans.Last().X] - Districts.Last()).GetSafeNormal2D().Rotation();
	SpawnArchLocation = Districts[0] + SpawnFacingRotation.Vector() * 880.0;

	if (!RiftHalo->GetStaticMesh())
	{
		RiftHalo->SetStaticMesh(LoadOptionalMesh(TEXT("/Game/Duck/Meshes/SM_PortalRuneRing.SM_PortalRuneRing")));
	}
	RiftHalo->SetWorldLocationAndRotation(Districts.Last() + FVector(0, 0, 2200), FVector(Start - End, 0).Rotation());
	RiftHalo->SetWorldScale3D(FVector(4.6));

	const bool bIce = Chapter == 2, bCliffs = Chapter == 3, bLava = Chapter == 4, bKeep = Chapter == 5;
	const double Width = bIce ? 2740. : bCliffs ? 830. : bLava ? 1470. : 1160.;
	const double Radius = bIce ? 3410. : bCliffs ? 2410. : bLava ? 2730. : 2250.;

	auto Field = [&](FVector2D XY)
	{
		double Margin = -1.e8, Road = 1.e8, Elevation = 0.;
		for (const FVector& Hub : Districts)
		{
			const FVector2D Delta = (XY - FVector2D(Hub)).GetAbs();
			const double D = bKeep ? FMath::Max(Delta.X, Delta.Y) : Delta.Size();
			if (Radius - D > Margin) { Margin = Radius - D; Elevation = Hub.Z; }
		}
		double Nearest = 1.e8;
		for (const FIntPoint Link : Spans)
		{
			const FVector& A = Districts[Link.X];
			const FVector& B = Districts[Link.Y];
			const FVector2D Unit = FVector2D(B - A).GetSafeNormal();
			const double Length = FVector::Dist2D(A, B);
			const double Run = FMath::Clamp((XY - FVector2D(A)) | Unit, 0., Length);
			const double D = (XY - FVector2D(A) - Unit * Run).Size();
			const double LaneW = bIce && Link.Y <= 4 ? 3620. : Width;
			Margin = FMath::Max(Margin, LaneW - D);
			Road = FMath::Min(Road, D);
			if (D < Nearest)
			{
				Nearest = D;
				Elevation = FMath::Lerp(A.Z, B.Z, FMath::Clamp((Run - 1920.) / (Length - 3840.), 0., 1.));
			}
		}
		const double Noise = FMath::PerlinNoise2D(XY / 920.);
		const double Bank = FMath::Clamp((Road - 720.) / 1650., 0., 1.);
		if (!bKeep)
		{
			Margin += (bIce ? 730. : 340.) * Noise * Bank;
			Elevation += Bank * (bIce ? 215. : 85.) * (Noise + .58);
		}
		const double Track = bIce ? 1150. + 340. * FMath::Sin(XY.X / 1200.) : bKeep ? 550. : bLava ? 640. : 480.;
		return FPoint{FVector(XY, Elevation), Margin, Road, Track - Road};
	};

	enum { Ground, Lane, Cliff, Trim, Light, Distant, Detail, Count };
	FBatch Batches[Count];
	TMap<FIntVector, FVector> SmoothNormalAccum;
	SmoothNormalAccum.Reserve(192 * 192);

	constexpr int32 Grid = 192;
	constexpr double Pitch = 190.;
	TArray<FPoint> Samples;
	Samples.Reserve(Grid * Grid);
	for (int32 Y = 0; Y < Grid; ++Y)
	{
		for (int32 X = 0; X < Grid; ++X)
		{
			const FPoint& P = Samples.Add_GetRef(Field(FVector2D(X - Grid / 2, Y - Grid / 2) * Pitch));
			if (!X || !Y) continue;
			const int32 I = Samples.Num() - 1;
			const FPoint& A = Samples[I - Grid - 1];
			const FPoint& B = Samples[I - Grid];
			const FPoint& C = Samples[I - 1];
			CutDeck(Batches[Ground], Batches[Lane], Batches[Cliff], A, B, P, SmoothNormalAccum);
			CutDeck(Batches[Ground], Batches[Lane], Batches[Cliff], A, P, C, SmoothNormalAccum);
		}
	}

	// Blend smooth area-weighted vertex normals across Ground & Lane (including their shared boundary).
	// Cliff retains crisp per-face normals.
	Batches[Ground].ApplySmoothNormals(SmoothNormalAccum);
	Batches[Lane].ApplySmoothNormals(SmoothNormalAccum);

	// Sea plane: frozen ice lake (Ch 2), cloud-shrouded chasm (Ch 3/5), or glowing animated magma crater lake (Ch 4).
	const double Sea = bIce ? -210. : bLava ? -380. : -2350.;
	constexpr double SeaExtent = 42000.0;
	constexpr int32 SeaDivs = 4;
	const double SeaStep = (SeaExtent * 2.0) / SeaDivs;
	for (int32 SY = 0; SY < SeaDivs; ++SY)
	{
		for (int32 SX = 0; SX < SeaDivs; ++SX)
		{
			const double X0 = -SeaExtent + SX * SeaStep;
			const double Y0 = -SeaExtent + SY * SeaStep;
			Batches[bLava ? Light : Distant].QuadFlat(
				{X0, Y0, Sea}, {X0 + SeaStep, Y0, Sea}, {X0 + SeaStep, Y0 + SeaStep, Sea}, {X0, Y0 + SeaStep, Sea});
		}
	}

	// =========================================================================
	// SCULPTED SOLID BIOME ARCHITECTURE & HORIZON PROPS (ZERO PRIMITIVE TOWERS!)
	// =========================================================================
	FRandomStream Rng(Seed);
	const FVector Up = FVector::UpVector;
	const FVector SpawnFwd = SpawnFacingRotation.Vector().GetSafeNormal2D();
	const FVector SpawnRight = Up ^ SpawnFwd;
	const FVector ExitFwd = Exit.Vector().GetSafeNormal2D();
	const FVector ExitRight = Up ^ ExitFwd;

	constexpr const TCHAR* MeshAbbeyGate = TEXT("/Game/Duck/Meshes/SM_AbbeyGate.SM_AbbeyGate");
	constexpr const TCHAR* MeshGlacierArch = TEXT("/Game/Duck/Meshes/SM_GlacierArch.SM_GlacierArch");
	constexpr const TCHAR* MeshGlacierSpire = TEXT("/Game/Duck/Meshes/SM_GlacierSpire.SM_GlacierSpire");
	constexpr const TCHAR* MeshFrozenFloe = TEXT("/Game/Duck/Meshes/SM_FrozenFloe.SM_FrozenFloe");
	constexpr const TCHAR* MeshMoonArch = TEXT("/Game/Duck/Meshes/SM_MoonArch.SM_MoonArch");
	constexpr const TCHAR* MeshMoonObelisk = TEXT("/Game/Duck/Meshes/SM_MoonObelisk.SM_MoonObelisk");
	constexpr const TCHAR* MeshMoonBridgePier = TEXT("/Game/Duck/Meshes/SM_MoonBridgePier.SM_MoonBridgePier");
	constexpr const TCHAR* MeshCragPeak = TEXT("/Game/Duck/Meshes/SM_CragPeak.SM_CragPeak");
	constexpr const TCHAR* MeshBasaltCluster = TEXT("/Game/Duck/Meshes/SM_BasaltCluster.SM_BasaltCluster");
	constexpr const TCHAR* MeshCalderaGate = TEXT("/Game/Duck/Meshes/SM_CalderaGate.SM_CalderaGate");
	constexpr const TCHAR* MeshSpireButtress = TEXT("/Game/Duck/Meshes/SM_SpireButtress.SM_SpireButtress");
	constexpr const TCHAR* MeshSpireGate = TEXT("/Game/Duck/Meshes/SM_SpireGate.SM_SpireGate");
	constexpr const TCHAR* MeshRock = TEXT("/Game/Duck/Meshes/SM_IslandRock.SM_IslandRock");
	constexpr const TCHAR* MeshPillar = TEXT("/Game/Duck/Meshes/SM_RuinPillar.SM_RuinPillar");
	constexpr const TCHAR* MeshMonument = TEXT("/Game/Duck/Meshes/SM_EldenMonument.SM_EldenMonument");
	constexpr const TCHAR* MeshVotive = TEXT("/Game/Duck/Meshes/SM_Votive.SM_Votive");
	constexpr const TCHAR* MeshBrazierTower = TEXT("/Game/Duck/Meshes/SM_SanctumBrazierTower.SM_SanctumBrazierTower");
	constexpr const TCHAR* MeshChandelier = TEXT("/Game/Duck/Meshes/SM_SanctumChandelier.SM_SanctumChandelier");
	constexpr const TCHAR* MeshColossus = TEXT("/Game/Duck/Meshes/SM_SanctumColossusPillar.SM_SanctumColossusPillar");
	constexpr const TCHAR* MeshEclipseMonolith = TEXT("/Game/Duck/Meshes/SM_SanctumEclipseMonolith.SM_SanctumEclipseMonolith");
	constexpr const TCHAR* MeshGnarledRoot = TEXT("/Game/Duck/Meshes/SM_SanctumGnarledRoot.SM_SanctumGnarledRoot");

	auto MakeSolidISM = [&](const TCHAR* Tag, const TCHAR* Primary, const TCHAR* Fallback,
		const TCHAR* OverrideMat = nullptr, const TCHAR* OverrideMatSlot1 = nullptr) -> UInstancedStaticMeshComponent*
	{
		const FName Name(*FString::Printf(TEXT("ChISM_%d_%d_%s"), Chapter, Seed, Tag));
		return CreateChapterISM(Name, Primary, Fallback, true, true, true, OverrideMat, OverrideMatSlot1);
	};
	auto MakeVistaISM = [&](const TCHAR* Tag, const TCHAR* Primary, const TCHAR* Fallback,
		const TCHAR* OverrideMat = nullptr, const TCHAR* OverrideMatSlot1 = nullptr) -> UInstancedStaticMeshComponent*
	{
		if (GetNetMode() == NM_DedicatedServer) return nullptr;
		const FName Name(*FString::Printf(TEXT("ChVista_%d_%d_%s"), Chapter, Seed, Tag));
		return CreateChapterISM(Name, Primary, Fallback, false, true, false, OverrideMat, OverrideMatSlot1);
	};

	const TCHAR* ChapterArchPath = bIce ? MeshGlacierArch : bCliffs ? MeshMoonArch : bLava ? MeshCalderaGate : MeshSpireGate;
	UInstancedStaticMeshComponent* ArchISM = MakeSolidISM(TEXT("Arch"), ChapterArchPath, MeshAbbeyGate);
	float ArchYawOffset = 0.f;
	if (ArchISM && ArchISM->GetStaticMesh())
	{
		const FVector ArchSize = ArchISM->GetStaticMesh()->GetBoundingBox().GetSize();
		if (ArchSize.X > ArchSize.Y) ArchYawOffset = 90.f;
	}

	// --- 1. SPAWN ARCH + TWIN GATE LIGHTS + RIFT GATE (EVERY CHAPTER 2-5!) ---
	if (ArchISM)
	{
		const FPoint SpawnArchSite = Field(FVector2D(SpawnArchLocation));
		SpawnArchLocation = SpawnArchSite.P;
		ArchISM->AddInstance(FTransform(
			FRotator(0.f, SpawnFacingRotation.Yaw + ArchYawOffset, 0.f),
			SpawnArchSite.P - Up * 18.0,
			FVector(1.08f)), true);

		const FVector RiftGateXY = Districts.Last() + ExitFwd * 1120.0;
		const FPoint RiftGateSite = Field(FVector2D(RiftGateXY));
		ArchISM->AddInstance(FTransform(
			FRotator(0.f, Exit.Yaw + ArchYawOffset, 0.f),
			RiftGateSite.P - Up * 18.0,
			FVector(1.38f)), true);
	}

	// Gate lanterns/braziers & vibrant biome GateLights flanking the Spawn Arch jambs
	UInstancedStaticMeshComponent* BrazierTowerISM = (bLava || bKeep)
		? MakeSolidISM(TEXT("BrazierTower"), MeshBrazierTower, MeshVotive) : nullptr;
	UInstancedStaticMeshComponent* BridgePierISM = bCliffs
		? MakeSolidISM(TEXT("BridgePier"), MeshMoonBridgePier, MeshPillar) : nullptr;
	UInstancedStaticMeshComponent* GlacierSpireISM = bIce
		? MakeSolidISM(TEXT("GlacierSpire"), MeshGlacierSpire, MeshRock) : nullptr;
	UInstancedStaticMeshComponent* MoonObeliskISM = bCliffs
		? MakeSolidISM(TEXT("MoonObelisk"), MeshMoonObelisk, MeshMonument) : nullptr;
	UInstancedStaticMeshComponent* BasaltClusterISM = bLava
		? MakeSolidISM(TEXT("BasaltCluster"), MeshBasaltCluster, MeshRock) : nullptr;
	UInstancedStaticMeshComponent* SpireButtressISM = bKeep
		? MakeSolidISM(TEXT("SpireButtress"), MeshSpireButtress, MeshPillar) : nullptr;
	UInstancedStaticMeshComponent* RimCragISM = (bCliffs || bLava)
		? MakeSolidISM(TEXT("RimCrag"), MeshCragPeak, MeshRock,
			bCliffs ? TEXT("/Game/Duck/Materials/Campaign/MI_MoonCliff.MI_MoonCliff")
			        : TEXT("/Game/Duck/Materials/Campaign/MI_CalderaCliff.MI_CalderaCliff"),
			bCliffs ? TEXT("/Game/Duck/Materials/Campaign/MI_MoonGround.MI_MoonGround")
			        : TEXT("/Game/Duck/Materials/Campaign/MI_CalderaAsh.MI_CalderaAsh"))
		: nullptr;
	UInstancedStaticMeshComponent* ChandelierISM = bKeep
		? MakeVistaISM(TEXT("Chandelier"), MeshChandelier, nullptr) : nullptr;

	const FLinearColor GateLightColor = bIce ? FLinearColor(1.0f, 0.78f, 0.44f)
		: bCliffs ? FLinearColor(0.68f, 0.48f, 1.0f)
		: bLava ? FLinearColor(1.0f, 0.36f, 0.08f)
		: FLinearColor(1.0f, 0.64f, 0.16f);
	const float GateLightIntensity = bIce ? 6500.f : bCliffs ? 7400.f : bLava ? 8200.f : 8600.f;
	const float GateLightRadius = bIce ? 1150.f : 1280.f;

	for (int32 I = 0; I < GateLights.Num(); ++I)
	{
		const double Side = (I == 0) ? -1.0 : 1.0;
		const FVector LampXY = SpawnArchLocation + SpawnRight * (470.0 * Side) - SpawnFwd * 245.0;
		const FPoint LampSite = Field(FVector2D(LampXY));
		const FTransform LampTx(FRotator(0.f, SpawnFacingRotation.Yaw - 15.f * Side, 0.f), LampSite.P - Up * 10.0, FVector(1.02f));
		if (bCliffs && BridgePierISM) BridgePierISM->AddInstance(LampTx, true);
		else if ((bLava || bKeep) && BrazierTowerISM) BrazierTowerISM->AddInstance(FTransform(LampTx.GetRotation(), LampSite.P - Up * 10.0, FVector(0.88f)), true);
		else if (BraziersISM) BraziersISM->AddInstance(LampTx, true);

		if (UPointLightComponent* Lamp = GateLights[I])
		{
			Lamp->SetVisibility(true);
			Lamp->SetLightColor(GateLightColor);
			Lamp->SetIntensity(GateLightIntensity);
			Lamp->SetAttenuationRadius(GateLightRadius);
			Lamp->SetWorldLocation(LampSite.P + Up * 255.0);
		}
	}

	// Ceremonial Rift Approach Braziers (outside centerline)
	for (double Side : { -1.0, 1.0 })
	{
		for (int32 Row = 0; Row < 3; ++Row)
		{
			const FVector Pos = Districts.Last() + ExitFwd * (280.0 + Row * 310.0) + ExitRight * (Side * (390.0 + Row * 48.0));
			const FPoint Site = Field(FVector2D(Pos));
			if (Site.Margin < 50.0) continue;
			const FTransform Tx(FRotator(0.f, Exit.Yaw, 0.f), Site.P - Up * 8.0, FVector(1.15f - Row * 0.12f));
			if ((bLava || bKeep) && BrazierTowerISM && Row == 0) BrazierTowerISM->AddInstance(FTransform(Tx.GetRotation(), Site.P - Up * 8.0, FVector(0.85f)), true);
			else if (BraziersISM) BraziersISM->AddInstance(Tx, true);
		}
	}

	// --- 2. DISTANT HORIZON SCULPTED MOUNTAINS / CITADEL / CRATER (NO PYRAMID TOWERS!) ---
	if (GetNetMode() != NM_DedicatedServer)
	{
		const TCHAR* HorizonCragMat = bIce ? TEXT("/Game/Duck/Materials/Campaign/MI_MireCliff.MI_MireCliff")
			: bCliffs ? TEXT("/Game/Duck/Materials/Campaign/MI_MoonCliff.MI_MoonCliff")
			: bLava ? TEXT("/Game/Duck/Materials/Campaign/MI_CalderaCliff.MI_CalderaCliff")
			: TEXT("/Game/Duck/Materials/Campaign/MI_SpireWall.MI_SpireWall");
		const TCHAR* HorizonCragTopMat = bIce ? TEXT("/Game/Duck/Materials/Campaign/MI_MireSnow.MI_MireSnow")
			: bCliffs ? TEXT("/Game/Duck/Materials/Campaign/MI_MoonGround.MI_MoonGround")
			: bLava ? TEXT("/Game/Duck/Materials/Campaign/MI_CalderaAsh.MI_CalderaAsh")
			: TEXT("/Game/Duck/Materials/Campaign/MI_SpireFar.MI_SpireFar");
		const TCHAR* HorizonFarMat = bIce ? TEXT("/Game/Duck/Materials/Campaign/MI_MireFar.MI_MireFar")
			: bCliffs ? TEXT("/Game/Duck/Materials/Campaign/MI_MoonFar.MI_MoonFar")
			: bLava ? TEXT("/Game/Duck/Materials/Campaign/MI_CalderaFar.MI_CalderaFar")
			: TEXT("/Game/Duck/Materials/Campaign/MI_SpireFar.MI_SpireFar");

		UInstancedStaticMeshComponent* HorizonCragA = MakeVistaISM(TEXT("HorizonCragA"), MeshCragPeak, MeshRock, HorizonCragMat, HorizonCragTopMat);
		UInstancedStaticMeshComponent* HorizonCragB = MakeVistaISM(TEXT("HorizonCragB"), MeshCragPeak, MeshRock, HorizonFarMat, HorizonCragTopMat);

		if (bIce)
		{
			UInstancedStaticMeshComponent* HorizonSpire = MakeVistaISM(TEXT("HorizonGlacier"), MeshGlacierSpire, MeshRock);
			UInstancedStaticMeshComponent* DistantFloes = MakeVistaISM(TEXT("DistantFloes"), MeshFrozenFloe, MeshRock);
			for (int32 I = 0; I < 36; ++I)
			{
				const double Angle = I * 10.0 + Rng.FRandRange(-3.f, 3.f);
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(20500.f, 28200.f) + Up * (Sea - 520.0);
				const float XY = Rng.FRandRange(3.2f, 5.4f);
				const float Z = Rng.FRandRange(2.6f, 5.0f);
				if (auto* Target = (I % 2 == 0) ? HorizonCragA : HorizonCragB)
				{
					Target->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Foot, FVector(XY, XY * Rng.FRandRange(0.85f, 1.2f), Z)), true);
				}
			}
			for (int32 I = 0; I < 24 && HorizonSpire; ++I)
			{
				const double Angle = I * 15.0 + Rng.FRandRange(-4.f, 4.f);
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(18600.f, 25000.f) + Up * (Sea - 280.0);
				const float Sc = Rng.FRandRange(3.6f, 6.4f);
				HorizonSpire->AddInstance(FTransform(FRotator(Rng.FRandRange(-8.f, 12.f), Angle + 180.f, 0.f), Foot, FVector(Sc, Sc, Sc * Rng.FRandRange(1.0f, 1.35f))), true);
			}
			for (int32 I = 0; I < 16 && DistantFloes; ++I)
			{
				const double Angle = I * 22.5 + Rng.FRandRange(-6.f, 6.f);
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Pos = Unit * Rng.FRandRange(16800.f, 23200.f) + Up * (Sea - 25.0);
				const float Sc = Rng.FRandRange(2.2f, 4.6f);
				DistantFloes->AddInstance(FTransform(FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Pos, FVector(Sc, Sc * Rng.FRandRange(0.8f, 1.25f), Rng.FRandRange(0.8f, 1.6f))), true);
			}
		}
		else if (bCliffs)
		{
			UInstancedStaticMeshComponent* HorizonObelisk = MakeVistaISM(TEXT("HorizonObelisk"), MeshMoonObelisk, MeshMonument);
			UInstancedStaticMeshComponent* HorizonEclipse = MakeVistaISM(TEXT("HorizonEclipse"), MeshEclipseMonolith, nullptr);
			UInstancedStaticMeshComponent* UnderRoot = MakeVistaISM(TEXT("UnderRoot"), MeshGnarledRoot, nullptr);
			for (int32 I = 0; I < 38; ++I)
			{
				const double Angle = I * (360.0 / 38.0) + Rng.FRandRange(-3.f, 3.f);
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(20200.f, 28200.f) + Up * (Sea - 700.0);
				const float XY = Rng.FRandRange(3.6f, 5.8f);
				const float Z = Rng.FRandRange(3.6f, 6.4f);
				if (auto* Target = (I % 2 == 0) ? HorizonCragA : HorizonCragB)
				{
					Target->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Foot, FVector(XY, XY * Rng.FRandRange(0.85f, 1.2f), Z)), true);
				}
			}
			for (int32 I = 0; I < 18 && HorizonObelisk; ++I)
			{
				const double Angle = I * 20.0 + Rng.FRandRange(-4.f, 4.f);
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(18800.f, 25200.f) + Up * (Sea + 400.0);
				const float Sc = Rng.FRandRange(2.8f, 4.8f);
				HorizonObelisk->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Foot, FVector(Sc, Sc, Sc * 1.25f)), true);
			}
			for (int32 I = 0; I < 6 && HorizonEclipse; ++I)
			{
				const double Angle = I * 60.0 + 25.0;
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Pos = Unit * Rng.FRandRange(19200.f, 23200.f) + Up * Rng.FRandRange(1800.f, 3500.f);
				HorizonEclipse->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Pos, FVector(Rng.FRandRange(2.1f, 2.9f))), true);
			}
			// Sculpted jagged cliff foundations supporting every hanging plateau + chasm roots underneath.
			for (int32 D = 0; D < Districts.Num(); ++D)
			{
				const FVector& Hub = Districts[D];
				if (HorizonCragA)
				{
					HorizonCragA->AddInstance(FTransform(
						FRotator(0.f, D * 53.f, 0.f),
						Hub - Up * 6180.0,
						FVector(3.8f, 3.8f, 3.65f)), true);
				}
				if (UnderRoot)
				{
					for (int32 R = 0; R < 2; ++R)
					{
						const float Yaw = D * 77.f + R * 180.f;
						const FVector Offset = FVector(Radius * 0.72, 0.0, -520.0).RotateAngleAxis(Yaw, Up);
						UnderRoot->AddInstance(FTransform(FRotator(16.f, Yaw + 180.f, 0.f), Hub + Offset, FVector(1.35f)), true);
					}
				}
			}
		}
		else if (bLava)
		{
			UInstancedStaticMeshComponent* HorizonBasalt = MakeVistaISM(TEXT("HorizonBasalt"), MeshBasaltCluster, MeshRock);
			for (int32 I = 0; I < 38; ++I)
			{
				const double Angle = I * (360.0 / 38.0) + Rng.FRandRange(-3.f, 3.f);
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(20200.f, 28200.f) + Up * (Sea - 600.0);
				const float XY = Rng.FRandRange(4.0f, 6.2f);
				const float Z = Rng.FRandRange(3.4f, 5.8f);
				if (auto* Target = (I % 2 == 0) ? HorizonCragA : HorizonCragB)
				{
					Target->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Foot, FVector(XY, XY * Rng.FRandRange(0.85f, 1.2f), Z)), true);
				}
			}
			for (int32 I = 0; I < 22 && HorizonBasalt; ++I)
			{
				const double Angle = I * (360.0 / 22.0) + Rng.FRandRange(-4.f, 4.f);
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(18600.f, 25000.f) + Up * (Sea - 260.0);
				const float Sc = Rng.FRandRange(3.2f, 5.6f);
				HorizonBasalt->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Foot, FVector(Sc, Sc, Sc * Rng.FRandRange(1.05f, 1.4f))), true);
			}
			// Sculpted basalt vents & volcanic spire outcrops inside the open central lava crater!
			for (int32 I = 0; I < 14 && HorizonBasalt; ++I)
			{
				const FVector Pos = FVector(Rng.FRandRange(520.f, 3250.f), 0.0, Sea - 140.0).RotateAngleAxis(I * 137.508, Up);
				const float Sc = Rng.FRandRange(1.85f, 3.65f);
				HorizonBasalt->AddInstance(FTransform(FRotator(0.f, I * 47.f, 0.f), Pos, FVector(Sc, Sc, Sc * Rng.FRandRange(1.0f, 1.45f))), true);
			}
			for (int32 I = 0; I < 6 && HorizonCragA; ++I)
			{
				const FVector Pos = FVector(Rng.FRandRange(450.f, 2450.f), 0.0, Sea - 240.0).RotateAngleAxis(I * 60.0 + 18.0, Up);
				const float Sc = Rng.FRandRange(1.35f, 2.25f);
				HorizonCragA->AddInstance(FTransform(FRotator(0.f, I * 72.f, 0.f), Pos, FVector(Sc, Sc, Sc * Rng.FRandRange(1.1f, 1.55f))), true);
			}
		}
		else // Chapter 5: Malcor's Obsidian Spire
		{
			UInstancedStaticMeshComponent* HorizonSpire = MakeVistaISM(TEXT("HorizonSpire"), MeshSpireButtress, MeshColossus);
			UInstancedStaticMeshComponent* HorizonColossus = MakeVistaISM(TEXT("HorizonColossus"), MeshColossus, MeshPillar);
			for (int32 I = 0; I < 32 && HorizonSpire; ++I)
			{
				const double Angle = I * 11.25 + Rng.FRandRange(-2.f, 2.f);
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(19500.f, 26500.f) + Up * (Sea - 450.0);
				const float XY = Rng.FRandRange(3.2f, 5.2f);
				const float Z = Rng.FRandRange(3.8f, 6.4f);
				HorizonSpire->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Foot, FVector(XY, XY, Z)), true);
			}
			for (int32 I = 0; I < 20 && HorizonColossus; ++I)
			{
				const double Angle = I * 18.0 + 9.0;
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(21500.f, 27500.f) + Up * (Sea - 300.0);
				const float Sc = Rng.FRandRange(2.4f, 3.8f);
				HorizonColossus->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Foot, FVector(Sc, Sc, Sc * 1.45f)), true);
			}
			for (int32 I = 0; I < 20 && HorizonCragB; ++I)
			{
				const double Angle = I * 18.0 + 4.0;
				const FVector Unit = FVector(1, 0, 0).RotateAngleAxis(Angle, Up);
				const FVector Foot = Unit * Rng.FRandRange(23500.f, 29500.f) + Up * (Sea - 650.0);
				const float Sc = Rng.FRandRange(3.8f, 5.8f);
				HorizonCragB->AddInstance(FTransform(FRotator(0.f, Angle + 180.f, 0.f), Foot, FVector(Sc, Sc, Sc * 1.15f)), true);
			}
			// Under-court gothic buttresses anchoring every elevated fortress platform.
			if (HorizonColossus)
			{
				for (const FVector& Hub : Districts)
				{
					for (double SX : { -1.0, 1.0 })
					{
						for (double SY : { -1.0, 1.0 })
						{
							const FVector Corner = Hub + FVector(SX * (Radius - 240.0), SY * (Radius - 240.0), -3400.0);
							HorizonColossus->AddInstance(FTransform(FRotator::ZeroRotator, Corner, FVector(0.85f, 0.85f, 1.85f)), true);
						}
					}
				}
			}
		}
	}

	// Safety check keeping ALL crossing centerlines, district reward rings, spawn sightline, and rift lane clear!
	auto IsClearOfSightlines = [&](const FVector& P) -> bool
	{
		const FVector FromSpawn = P - Districts[0];
		const double SpawnAlong = FromSpawn | SpawnFwd;
		if (SpawnAlong > -250.0 && SpawnAlong < 1850.0 && FMath::Abs(FromSpawn | SpawnRight) < 720.0)
		{
			return false;
		}
		const FVector FromRift = P - Districts.Last();
		const double RiftAlong = FromRift | ExitFwd;
		if (RiftAlong > -250.0 && RiftAlong < 1700.0 && FMath::Abs(FromRift | ExitRight) < 720.0)
		{
			return false;
		}
		return true;
	};

	auto IsOutsideDistrictInteriors = [&](const FVector2D& XY, double Pad = 200.0) -> bool
	{
		for (const FVector& Hub : Districts)
		{
			const FVector2D Delta = (XY - FVector2D(Hub)).GetAbs();
			const double D = bKeep ? FMath::Max(Delta.X, Delta.Y) : Delta.Size();
			if (D < Radius - Pad) return false;
		}
		return true;
	};

	// --- 3. SOLID SCULPTED ROADSIDE FRAMING ALONG EVERY BRIDGE / SPAN ---
	int32 SpineLightCount = 0;
	for (int32 LinkIdx = 0; LinkIdx < Spans.Num(); ++LinkIdx)
	{
		const FIntPoint Link = Spans[LinkIdx];
		const FVector A = Districts[Link.X], B = Districts[Link.Y];
		const FVector Along = (B - A).GetSafeNormal2D();
		const FVector Right = Up ^ Along;
		const double Yaw = Along.Rotation().Yaw;
		const double Length = FVector::Dist2D(A, B);
		const double SpanWidth = (bIce && Link.Y <= 4) ? 3620.0 : Width;
		const double Edge = SpanWidth * (bIce ? 0.86 : bLava ? 0.88 : 0.90);
		const double StepDist = bIce ? 780.0 : bCliffs ? 900.0 : bLava ? 940.0 : 1060.0;

		// Dramatic mid-bridge archways on long elevated bridges (opening >= 6.5m along +X, completely clear of centerline!)
		bool bPlacedMidArch = false;
		if (!bIce && ArchISM && Length >= 7200.0)
		{
			const FPoint MidSite = Field(FVector2D(A + Along * (Length * 0.5)));
			if (MidSite.Margin >= 420.0 && IsOutsideDistrictInteriors(FVector2D(MidSite.P), 160.0))
			{
				ArchISM->AddInstance(FTransform(
					FRotator(0.f, Yaw + ArchYawOffset, 0.f),
					MidSite.P - Up * 34.0,
					FVector(bCliffs ? 1.04f : 1.10f)), true);
				bPlacedMidArch = true;
			}
		}

		// Overhead cathedral chandeliers & warm golden spine lights along Obsidian Spire galleries
		if (bKeep && GetNetMode() != NM_DedicatedServer)
		{
			const FPoint MidSite = Field(FVector2D(A + Along * (Length * 0.5)));
			if (ChandelierISM)
			{
				ChandelierISM->AddInstance(FTransform(
					FRotator(0.f, Yaw, 0.f),
					MidSite.P + Up * 1240.0,
					FVector(1.06f)), true);
			}
			if (SpineLightCount < 8 && (LinkIdx < 6 || LinkIdx >= Spans.Num() - 3))
			{
				AddChapterPointLight(
					*FString::Printf(TEXT("SpireSpineLight_%d_%d"), Seed, SpineLightCount++),
					MidSite.P + Up * 820.0,
					FLinearColor(1.0f, 0.58f, 0.16f),
					9200.f,
					2600.f);
			}
		}

		int32 StationIdx = 0;
		for (double S = 2050.0; S < Length - 1700.0; S += StepDist, ++StationIdx)
		{
			if (bPlacedMidArch && FMath::Abs(S - Length * 0.5) < 560.0) continue;
			for (double Side : { -1.0, 1.0 })
			{
				const FVector SampleXY = A + Along * S + Right * (Side * Edge);
				const FPoint Site = Field(FVector2D(SampleXY));
				if (Site.Margin < 48.0 || Site.Road < Edge * 0.80 || !IsOutsideDistrictInteriors(FVector2D(Site.P), 210.0) || !IsClearOfSightlines(Site.P))
				{
					continue;
				}

				if (bIce)
				{
					// Solid SM_SnowPine at -16 cm (NEVER -80 cm!) so high boughs clear player's head and trunks block cleanly!
					if (TreesISM)
					{
						const float TreeScale = Rng.FRandRange(0.95f, 1.45f);
						TreesISM->AddInstance(FTransform(
							FRotator(Rng.FRandRange(-2.f, 2.f), Rng.FRandRange(0.f, 360.f), Rng.FRandRange(-2.f, 2.f)),
							Site.P - Up * 16.0,
							FVector(TreeScale)), true);
					}
					// Staggered second woodland bank row for lush enclosed frozen-river feeling
					const FPoint OuterSite = Field(FVector2D(SampleXY + Right * (Side * 430.0) + Along * 280.0));
					if (TreesISM && OuterSite.Margin >= 110.0 && OuterSite.Road >= Edge * 0.88 && IsOutsideDistrictInteriors(FVector2D(OuterSite.P), 210.0))
					{
						const float OuterScale = Rng.FRandRange(1.00f, 1.45f);
						TreesISM->AddInstance(FTransform(
							FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f),
							OuterSite.P - Up * 16.0,
							FVector(OuterScale)), true);
					}
					// Solid glacier crystal clusters & warm trail lanterns along the frozen river verge
					if (GlacierSpireISM && (StationIdx % 2 == 0))
					{
						const FPoint SpireSite = Field(FVector2D(SampleXY + Along * 360.0));
						if (SpireSite.Margin >= 60.0 && SpireSite.Road >= Edge * 0.80 && IsOutsideDistrictInteriors(FVector2D(SpireSite.P), 210.0))
						{
							const float SpSc = Rng.FRandRange(0.75f, 1.28f);
							GlacierSpireISM->AddInstance(FTransform(
								FRotator(0.f, Yaw + Side * 90.f + Rng.FRandRange(-25.f, 25.f), 0.f),
								SpireSite.P - Up * 24.0,
								FVector(SpSc)), true);
						}
					}
					if (BraziersISM && (StationIdx % 2 == 1) && (Side > 0.0 || StationIdx == 1))
					{
						const FPoint LampSite = Field(FVector2D(A + Along * S + Right * (Side * (Edge * 0.82))));
						if (LampSite.Margin >= 60.0 && LampSite.Road >= Edge * 0.78 && IsOutsideDistrictInteriors(FVector2D(LampSite.P), 210.0))
						{
							BraziersISM->AddInstance(FTransform(
								FRotator(0.f, Yaw + Side * 90.f, 0.f),
								LampSite.P - Up * 8.0,
								FVector(0.92f)), true);
						}
					}
				}
				else if (bCliffs && BridgePierISM)
				{
					// Solid sculpted lantern stanchions flanking the hanging bridges
					const float PierSc = Rng.FRandRange(0.96f, 1.12f);
					BridgePierISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + (Side > 0.0 ? -90.f : 90.f), 0.f),
						Site.P - Up * 18.0,
						FVector(PierSc)), true);
				}
				else if (bLava && BasaltClusterISM)
				{
					// Solid glowing magma-veined basalt clusters flanking the volcanic bridges
					const float BasSc = Rng.FRandRange(0.84f, 1.36f);
					BasaltClusterISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + Side * 90.f + Rng.FRandRange(-20.f, 20.f), 0.f),
						Site.P - Up * 28.0,
						FVector(BasSc, BasSc, BasSc * Rng.FRandRange(0.95f, 1.28f))), true);
				}
				else if (bKeep && SpireButtressISM)
				{
					// Solid gothic cathedral buttress columns flanking the elevated fortress galleries
					const float ButSc = Rng.FRandRange(0.94f, 1.12f);
					SpireButtressISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + (Side > 0.0 ? -90.f : 90.f), 0.f),
						Site.P - Up * 22.0,
						FVector(ButSc)), true);
				}
			}
		}
	}

	// --- 4. SOLID SCULPTED DISTRICT PERIMETER FRAMING (STRICTLY ON OUTER LIP!) ---
	for (int32 D = 0; D < Districts.Num(); ++D)
	{
		const FVector Center = Districts[D];
		const int32 RimSteps = bKeep ? 16 : 18;
		for (int32 I = 0; I < RimSteps; ++I)
		{
			const double Yaw = I * (360.0 / RimSteps);
			FVector RimOffset;
			if (bKeep)
			{
				// Walk the square fortress court perimeter cleanly
				const double Rad = FMath::DegreesToRadians(Yaw);
				const double CX = FMath::Cos(Rad), CY = FMath::Sin(Rad);
				const double MaxC = FMath::Max(FMath::Abs(CX), FMath::Abs(CY));
				RimOffset = FVector(CX / MaxC, CY / MaxC, 0.0) * (Radius - 170.0);
			}
			else
			{
				RimOffset = FVector(Radius - 200.0, 0.0, 0.0).RotateAngleAxis(Yaw, Up);
			}

			const FPoint Site = Field(FVector2D(Center + RimOffset));
			if (Site.Margin < 58.0 || Site.Road < 1580.0 || !IsClearOfSightlines(Site.P)) continue;

			if (bIce)
			{
				if (I % 3 == 0 && GlacierSpireISM)
				{
					GlacierSpireISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 24.0, FVector(Rng.FRandRange(0.90f, 1.38f))), true);
				}
				else if (I % 3 == 1 && RocksISM)
				{
					RocksISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 26.0, FVector(Rng.FRandRange(0.95f, 1.48f))), true);
				}
				else if (TreesISM)
				{
					TreesISM->AddInstance(FTransform(
						FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), Site.P - Up * 16.0, FVector(Rng.FRandRange(0.98f, 1.45f))), true);
				}
			}
			else if (bCliffs)
			{
				if (I % 2 != 0) continue;
				if (I % 4 == 0 && MoonObeliskISM)
				{
					MoonObeliskISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 20.0, FVector(Rng.FRandRange(0.88f, 1.24f))), true);
				}
				else if (RimCragISM && Site.Road >= 1720.0)
				{
					RimCragISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 34.0, FVector(Rng.FRandRange(0.42f, 0.64f))), true);
				}
				else if (RocksISM)
				{
					RocksISM->AddInstance(FTransform(
						FRotator(0.f, Yaw, 0.f), Site.P - Up * 26.0, FVector(Rng.FRandRange(0.88f, 1.32f))), true);
				}
			}
			else if (bLava)
			{
				if (I % 2 != 0) continue;
				if (I % 6 == 0 && BrazierTowerISM)
				{
					BrazierTowerISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 10.0, FVector(Rng.FRandRange(0.92f, 1.10f))), true);
				}
				else if (I % 6 == 2 && RimCragISM && Site.Road >= 1750.0)
				{
					RimCragISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 36.0, FVector(Rng.FRandRange(0.44f, 0.66f))), true);
				}
				else if (BasaltClusterISM)
				{
					BasaltClusterISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 28.0, FVector(Rng.FRandRange(0.92f, 1.40f))), true);
				}
			}
			else // Chapter 5: Obsidian Spire
			{
				if (I % 2 != 0) continue;
				if (I % 4 == 0 && SpireButtressISM)
				{
					SpireButtressISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 22.0, FVector(Rng.FRandRange(0.96f, 1.16f))), true);
				}
				else if (I % 8 == 2 && BrazierTowerISM)
				{
					BrazierTowerISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 10.0, FVector(0.92f)), true);
				}
				else if (I % 8 == 6 && MonumentsISM)
				{
					MonumentsISM->AddInstance(FTransform(
						FRotator(0.f, Yaw + 180.f, 0.f), Site.P - Up * 20.0, FVector(1.12f)), true);
				}
			}
		}
	}

	// --- 5. BUILD LANDSCAPEMESH SECTIONS WITH TRIPLANAR CAMPAIGN PBR MATERIALS ---
	static constexpr const TCHAR* CampaignMaterials[4][Count] = {
		// Chapter 2: Frostbound Mire
		{
			TEXT("/Game/Duck/Materials/Campaign/MI_MireSnow.MI_MireSnow"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MireIce.MI_MireIce"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MireCliff.MI_MireCliff"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MireTrim.MI_MireTrim"),
			TEXT("/Game/Duck/Materials/Campaign/MI_FrostGlow.MI_FrostGlow"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MireIce.MI_MireIce"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MireFar.MI_MireFar"),
		},
		// Chapter 3: Moonlit Cliffs
		{
			TEXT("/Game/Duck/Materials/Campaign/MI_MoonGround.MI_MoonGround"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MoonBridge.MI_MoonBridge"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MoonCliff.MI_MoonCliff"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MoonTrim.MI_MoonTrim"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MoonGlow.MI_MoonGlow"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MoonFar.MI_MoonFar"),
			TEXT("/Game/Duck/Materials/Campaign/MI_MoonCliff.MI_MoonCliff"),
		},
		// Chapter 4: Ashen Caldera
		{
			TEXT("/Game/Duck/Materials/Campaign/MI_CalderaAsh.MI_CalderaAsh"),
			TEXT("/Game/Duck/Materials/Campaign/MI_CalderaRoad.MI_CalderaRoad"),
			TEXT("/Game/Duck/Materials/Campaign/MI_CalderaCliff.MI_CalderaCliff"),
			TEXT("/Game/Duck/Materials/Campaign/MI_CalderaTrim.MI_CalderaTrim"),
			TEXT("/Game/Duck/Materials/Campaign/MI_CalderaLava.MI_CalderaLava"),
			TEXT("/Game/Duck/Materials/Campaign/MI_CalderaFar.MI_CalderaFar"),
			TEXT("/Game/Duck/Materials/Campaign/MI_CalderaCliff.MI_CalderaCliff"),
		},
		// Chapter 5: Malcor's Obsidian Spire
		{
			TEXT("/Game/Duck/Materials/Campaign/MI_SpireFlagstone.MI_SpireFlagstone"),
			TEXT("/Game/Duck/Materials/Campaign/MI_SpireCarpet.MI_SpireCarpet"),
			TEXT("/Game/Duck/Materials/Campaign/MI_SpireWall.MI_SpireWall"),
			TEXT("/Game/Duck/Materials/Campaign/MI_SpireGoldTrim.MI_SpireGoldTrim"),
			TEXT("/Game/Duck/Materials/Campaign/MI_SpireGlow.MI_SpireGlow"),
			TEXT("/Game/Duck/Materials/Campaign/MI_SpireFar.MI_SpireFar"),
			TEXT("/Game/Duck/Materials/Campaign/MI_SpireWall.MI_SpireWall"),
		},
	};

	struct FPalette { FLinearColor Stone, Road, Wall, Metal, Glow, Far, Accent; };
	const FPalette Palettes[] = {
		{{.68f,.85f,.94f},{.19f,.53f,.73f},{.19f,.31f,.41f},{.57f,.84f,.96f},{.30f,.88f,1.f},{.21f,.36f,.49f},{.28f,.78f,.94f}},
		{{.19f,.14f,.34f},{.38f,.32f,.49f},{.07f,.046f,.14f},{.77f,.52f,.26f},{.62f,.25f,1.f},{.26f,.18f,.45f},{.14f,.10f,.24f}},
		{{.16f,.073f,.046f},{.29f,.155f,.093f},{.054f,.036f,.055f},{.54f,.18f,.05f},{1.f,.09f,.003f},{.23f,.067f,.04f},{.12f,.065f,.083f}},
		{{.10f,.083f,.16f},{.26f,.042f,.076f},{.043f,.034f,.084f},{.86f,.45f,.08f},{1.f,.42f,.09f},{.11f,.091f,.27f},{.16f,.13f,.23f}}
	};
	const int32 PaletteIdx = FMath::Clamp<int32>(Chapter - 2, 0, 3);
	const FPalette& Theme = Palettes[PaletteIdx];
	const FLinearColor Colors[] = {Theme.Stone, Theme.Road, Theme.Wall, Theme.Metal, Theme.Glow, Theme.Far, Theme.Accent};

	UMaterialInterface* StoneFallback = LoadOptionalMaterial(TEXT("/Game/Duck/Materials/M_DuckStylizedGround.M_DuckStylizedGround"));
	UMaterialInterface* EmissiveFallback = LoadOptionalMaterial(TEXT("/Game/Duck/Materials/M_DuckEmissive.M_DuckEmissive"));

	// Build non-colliding sections first, then Cliff, Lane, and Ground with collision (I <= Cliff)
	// so physics cooking runs with all solid terrain geometry cleanly included.
	for (int32 I = Count - 1; I >= 0; --I)
	{
		FBatch& Batch = Batches[I];
		if (Batch.Vertices.IsEmpty() || (I > Cliff && GetNetMode() == NM_DedicatedServer)) continue;
		Batch.BuildTangents();
		LandscapeMesh->CreateMeshSection(I, Batch.Vertices, Batch.Faces, Batch.Normals, Batch.UV, TArray<FColor>(), Batch.Tangents, I <= Cliff);

		if (GetNetMode() == NM_DedicatedServer) continue;
		if (UMaterialInterface* CampaignMat = LoadOptionalMaterial(CampaignMaterials[PaletteIdx][I]))
		{
			LandscapeMesh->SetMaterial(I, CampaignMat);
		}
		else if (UMaterialInterface* Fallback = (I == Light) ? EmissiveFallback : StoneFallback)
		{
			if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Fallback, LandscapeMesh))
			{
				M->SetVectorParameterValue(TEXT("Color"), Colors[I]);
				M->SetVectorParameterValue(TEXT("BaseColor"), Colors[I]);
				M->SetVectorParameterValue(TEXT("SecondaryColor"), Colors[I] * 0.65f);
				M->SetVectorParameterValue(TEXT("AccentColor"), Colors[I] * 1.25f);
				M->SetScalarParameterValue(TEXT("Roughness"), bIce && I == Lane ? 0.22f : 0.78f);
				if (I == Light) M->SetVectorParameterValue(TEXT("EmissiveColor"), Colors[I] * 1.65f);
				LandscapeMesh->SetMaterial(I, M);
			}
		}
	}
}

// The crossing graph is tiny. Route on the server's existing steering probe
// interval, and keep the enemy's normal combat steering on clear ground.
FVector ADuckWorldBuilder::FollowDistricts(FVector Origin, FVector Target, FVector Desired) const
{
	if (Spans.IsEmpty() || IsNearBossArena(Origin) || Desired.IsNearlyZero()) return FVector::ZeroVector;
	const FVector Ahead = Origin + Desired * 390.;
	const bool bEdge = SampleGroundZ(FVector2D(Ahead), -1000.f) < MinLandZ;
	if (!bEdge && FVector::Dist2D(Origin, Target) < 1500.) return FVector::ZeroVector;
	auto ClosestLink = [&](FVector Point)
	{
		double Best = DBL_MAX;
		FIntPoint Result = Spans[0];
		for (const auto& Link : Spans)
		{
			const FVector A = Districts[Link.X], B = Districts[Link.Y];
			const double Dist = FMath::PointDistToSegmentSquared(FVector(Point.X, Point.Y, 0),
				FVector(A.X, A.Y, 0), FVector(B.X, B.Y, 0));
			if (Dist < Best) { Best = Dist; Result = Link; }
		}
		return Result;
	};
	const FIntPoint From = ClosestLink(Origin), To = ClosestLink(Target);
	if (From == To)
	{
		if (!bEdge) return FVector::ZeroVector;
		return (FMath::ClosestPointOnSegment(Origin, Districts[From.X], Districts[From.Y]) - Origin).GetSafeNormal2D();
	}
	TArray<double, TInlineAllocator<16>> Cost;
	Cost.Init(DBL_MAX, Districts.Num());
	for (int32 I : {To.X, To.Y}) Cost[I] = FVector::Dist2D(Districts[I], Target);
	for (int32 Pass = 0; Pass < Districts.Num(); ++Pass)
	{
		bool bImproved = false;
		for (auto Link : Spans)
		{
			if (Cost[Link.X] > Cost[Link.Y]) Swap(Link.X, Link.Y);
			const double Via = Cost[Link.X] + FVector::Dist2D(Districts[Link.X], Districts[Link.Y]);
			if (Via < Cost[Link.Y]) { Cost[Link.Y] = Via; bImproved = true; }
		}
		if (!bImproved) break;
	}
	auto Total = [&](int32 I) { return Cost[I] + FVector::Dist2D(Origin, Districts[I]); };
	int32 Next = Total(From.X) < Total(From.Y) ? From.X : From.Y;
	if (FVector::Dist2D(Origin, Districts[Next]) < 800.)
	{
		if (Next == To.X || Next == To.Y) return (Target - Origin).GetSafeNormal2D();
		const int32 Hub = Next;
		double Best = DBL_MAX;
		for (auto Link : Spans)
		{
			if (Link.Y == Hub) Swap(Link.X, Link.Y);
			if (Link.X != Hub) continue;
			const double Route = Cost[Link.Y] + FVector::Dist2D(Districts[Link.Y], Districts[Hub]);
			if (Route < Best) { Best = Route; Next = Link.Y; }
		}
	}
	return (Districts[Next] - Origin).GetSafeNormal2D();
}
