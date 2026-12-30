#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckGameplayTags.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodySetup.h"
#include "RHI.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "Stage/DuckRegion.h"
#include "Stage/DuckStageThemeComponent.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "StaticMeshResources.h"
#include "UnrealClient.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckLootChest.h"
#include "World/DuckRiskShrine.h"
#include "World/DuckShop.h"

namespace DuckTerrainQA
{
	int32 SeedFor(int32 Variant, int32 Skip);
}

/** Reads scenery off the map and measures it. Knows nothing of how it was put there. */
namespace DuckPlacesQA
{
	constexpr int32 Kinds = int32(FDuckRegion::EPlace::Num);
	static const TCHAR* KindNames[] = {TEXT("Open"), TEXT("Wood"), TEXT("Stone"), TEXT("Ruin"), TEXT("Hollow")};
	using FHull = TArray<FVector2D>;	// convex, counter-clockwise

	FHull MakeHull(TArray<FVector2D> P)
	{
		if (P.Num() < 3) return P;
		P.Sort([](const FVector2D& A, const FVector2D& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		FHull H;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const int32 First = H.Num();
			for (int32 N = 0; N < P.Num(); ++N)
			{
				const FVector2D& Q = P[Pass ? P.Num() - 1 - N : N];
				while (H.Num() >= First + 2 && ((H.Last() - H.Last(1)) ^ (Q - H.Last())) <= .01) H.Pop();
				H.Add(Q);
			}
			H.Pop();
		}
		return H;
	}

	double Area(const FHull& H)
	{
		double Sum = 0.;
		for (int32 I = 0; I < H.Num(); ++I) Sum += H[I] ^ H[(I + 1) % H.Num()];
		return .5 * Sum;
	}

	/** Zero inside */
	double Distance(const FHull& H, const FVector2D& P)
	{
		bool bInside = H.Num() > 2;
		double Best = MAX_dbl;
		for (int32 I = 0; I < H.Num(); ++I)
		{
			const FVector2D& A = H[I], & B = H[(I + 1) % H.Num()];
			bInside &= ((B - A) ^ (P - A)) >= 0.;
			Best = FMath::Min(Best, FVector2D::DistSquared(P, FMath::ClosestPointOnSegment2D(P, A, B)));
		}
		return bInside ? 0. : FMath::Sqrt(Best);
	}

	/** What two of them share */
	double Overlap(const FHull& A, const FHull& B)
	{
		FHull Out = A;
		for (int32 I = 0; I < B.Num() && Out.Num(); ++I)
		{
			const FVector2D& From = B[I], Way = B[(I + 1) % B.Num()] - From;
			FHull In = MoveTemp(Out);
			Out.Reset();
			for (int32 J = 0; J < In.Num(); ++J)
			{
				const FVector2D& P = In[J], & Q = In[(J + 1) % In.Num()];
				const double DP = Way ^ (P - From), DQ = Way ^ (Q - From);
				if (DP >= 0.) Out.Add(P);
				if ((DP >= 0.) != (DQ >= 0.)) Out.Add(FMath::Lerp(P, Q, DP / (DP - DQ)));
			}
		}
		return Out.Num() > 2 ? Area(Out) : 0.;
	}

	double Gap(const FHull& A, const FHull& B)
	{
		if (Overlap(A, B) > 0.) return 0.;
		double Best = MAX_dbl;
		for (const FVector2D& P : A) Best = FMath::Min(Best, Distance(B, P));
		for (const FVector2D& P : B) Best = FMath::Min(Best, Distance(A, P));
		return Best;
	}

	/** What a body bumps into, piece by piece, and what the eye sees standing on the ground */
	struct FShape
	{
		struct FPart { TArray<FVector> Points; TArray<FIntPoint> Edges; };
		TArray<FPart> Parts;
		TArray<FVector> Foot;	// lowest part of the visible mesh
		TArray<FVector> Skin;	// and all of it
		FBox Box = FBox(ForceInit);
	};

	const FShape& ShapeOf(const UStaticMesh* Mesh)
	{
		static TMap<FName, FShape> Known;
		if (const FShape* Old = Known.Find(Mesh->GetFName())) return *Old;
		FShape Out;
		const FStaticMeshLODResources& Lod = Mesh->GetRenderData()->LODResources[0];
		const auto& Vertices = Lod.VertexBuffers.PositionVertexBuffer;
		for (uint32 V = 0; V < Vertices.GetNumVertices(); ++V) Out.Box += FVector(Vertices.VertexPosition(V));
		TSet<FIntVector> Seen;
		for (uint32 V = 0; V < Vertices.GetNumVertices(); ++V)
		{
			const FVector P(Vertices.VertexPosition(V));
			bool bOld;
			Seen.Add(FIntVector(P / 25.), &bOld);
			if (!bOld) Out.Skin.Add(P);
			if (!bOld && P.Z < Out.Box.Min.Z + .04 * Out.Box.GetSize().Z) Out.Foot.Add(P);
		}
		auto AllPairs = [](FShape::FPart& Part)
		{
			for (int32 A = 0; A < Part.Points.Num(); ++A) for (int32 B = A + 1; B < Part.Points.Num(); ++B) Part.Edges.Emplace(A, B);
		};
		const UBodySetup* Body = Mesh->GetBodySetup();
		if (Body && Body->GetCollisionTraceFlag() != CTF_UseComplexAsSimple)
		{
			for (const FKConvexElem& Elem : Body->AggGeom.ConvexElems)
			{
				FShape::FPart& Part = Out.Parts.AddDefaulted_GetRef();
				for (const FVector& P : Elem.VertexData) Part.Points.Add(Elem.GetTransform().TransformPosition(P));
				AllPairs(Part);
			}
			for (const FKBoxElem& Elem : Body->AggGeom.BoxElems)
			{
				FShape::FPart& Part = Out.Parts.AddDefaulted_GetRef();
				for (int32 C = 0; C < 8; ++C) Part.Points.Add(Elem.GetTransform().TransformPosition(FVector(C & 1 ? Elem.X : -Elem.X, C & 2 ? Elem.Y : -Elem.Y, C & 4 ? Elem.Z : -Elem.Z) * .5));
				AllPairs(Part);
			}
			auto Round = [&](const FTransform& At, double Radius, double Half)
			{
				FShape::FPart& Part = Out.Parts.AddDefaulted_GetRef();
				for (int32 C = 0; C < 12; ++C) for (const double Z : {-Half - Radius * .3, Half + Radius * .3}) Part.Points.Add(At.TransformPosition(FVector(FVector2D(Radius, 0.).GetRotated(C * 30.), Z)));
				AllPairs(Part);
			};
			for (const FKSphylElem& Elem : Body->AggGeom.SphylElems) Round(Elem.GetTransform(), Elem.Radius, .5 * Elem.Length);
			for (const FKSphereElem& Elem : Body->AggGeom.SphereElems) Round(Elem.GetTransform(), Elem.Radius, .5 * Elem.Radius);
		}
		if (Out.Parts.IsEmpty())
		{
			// Bumped into triangle by triangle: pieces are what hangs together
			const FIndexArrayView Index = Lod.IndexBuffer.GetArrayView();
			TMap<FIntVector, int32> Weld;
			TArray<FVector> Points;
			TArray<int32> Root, At;
			for (uint32 V = 0; V < Vertices.GetNumVertices(); ++V)
			{
				const FVector P(Vertices.VertexPosition(V));
				const FIntVector Key(FMath::RoundToInt32(P.X), FMath::RoundToInt32(P.Y), FMath::RoundToInt32(P.Z));
				if (const int32* Old = Weld.Find(Key)) { At.Add(*Old); continue; }
				At.Add(Weld.Add(Key, Points.Add(P)));
				Root.Add(Root.Num());
			}
			auto Find = [&](int32 I) { while (Root[I] != I) I = Root[I] = Root[Root[I]]; return I; };
			for (int32 I = 0; I + 2 < Index.Num(); I += 3) for (int32 C = 0; C < 2; ++C) Root[Find(At[Index[I + C]])] = Find(At[Index[I + C + 1]]);
			TMap<int32, int32> PartOf;
			TArray<int32> Place;
			for (int32 I = 0; I < Points.Num(); ++I)
			{
				const int32 R = Find(I);
				int32* Part = PartOf.Find(R);
				if (!Part) Part = &PartOf.Add(R, Out.Parts.AddDefaulted());
				Place.Add(Out.Parts[*Part].Points.Add(Points[I]));
			}
			for (int32 I = 0; I + 2 < Index.Num(); I += 3) for (int32 C = 0; C < 3; ++C)
			{
				const int32 A = At[Index[I + C]], B = At[Index[I + (C + 1) % 3]];
				if (A < B) Out.Parts[PartOf[Find(A)]].Edges.Emplace(Place[A], Place[B]);
			}
		}
		return Known.Add(Mesh->GetFName(), MoveTemp(Out));
	}

	/** One solid thing */
	struct FThing
	{
		FVector At;
		int32 Mesh = 0, Place = INDEX_NONE;
		double Inside = 0.;
		double Scale = 1.;
		double Ground = 0.;		// or the floor of an island
		double Top = 0.;
		double Hover = 0.;		// a quarter of its foot hangs at least this far over the ground, or all of it if it lies
		double Shown = 1.;		// share of its height above the ground
		bool bDeck = false;		// stands on a floor above the ground
		bool bBase = false;		// a gate, a lamp or a landmark that goes with the road: not of a place
		bool bField = false;	// on open ground, where the places decide
		bool bAlone = false;	// one of the big things of the open country (DuckSceneryOpen.cpp): not of a place either
		TArray<FHull> Hulls;	// what a body meets between shin and shoulder
		FBox2D Bounds = FBox2D(ForceInit);
	};

	struct FMap
	{
		TArray<FThing> Things;
		TArray<FString> Meshes;
		int32 Solid = 0, Loose = 0, Grass = 0, Components = 0;
		uint32 Hash = 0;
	};

	/** Open ground that belongs to a place alone: no road, clearing, hill or wall */
	bool IsField(const FDuckRegion& Land, const FVector2D& XY)
	{
		if (Land.Sample(Land.Margin, XY) < 0. || Land.Sample(Land.Road, XY) < 800. || Land.HillPart(XY) != FDuckRegion::EHillPart::None || !Land.IsReachable(XY)) return false;
		for (const FVector& Hub : Land.Hubs) if (FVector2D::DistSquared(XY, FVector2D(Hub)) < FMath::Square(1500.)) return false;
		return true;
	}

	FMap Read(const ADuckWorldBuilder* Layout)
	{
		const FDuckRegion& Land = *Layout->GetRegion();
		FMap Out;
		TArray<uint32> Hashes;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Parts(Layout);
		for (const UInstancedStaticMeshComponent* Part : Parts)
		{
			const UStaticMesh* Mesh = Part->GetStaticMesh();
			const int32 Num = Part->GetInstanceCount();
			if (!Mesh || !Num || !Part->IsVisible() || !Mesh->GetRenderData()) continue;
			const FString Tag = Part->GetName(), Name = Mesh->GetName();
			if (Name == TEXT("SM_ChainLink")) continue;	// holds up a bridge
			const bool bSolid = Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision && Part->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block;
			const bool bGrass = Part == Layout->GrassISM || Part == Layout->WildflowersISM;
			++Out.Components;
			(bGrass ? Out.Grass : bSolid ? Out.Solid : Out.Loose) += Num;
			uint32 Hash = FCrc::StrCrc32(*Name);
			const int32 Kind = Out.Meshes.AddUnique(Name);
			const bool bBase = Tag.EndsWith(TEXT("_Lamp")) || Tag.EndsWith(TEXT("_Arch")) || Tag.EndsWith(TEXT("_Ring")) || Name.EndsWith(TEXT("Gate")) || Name.EndsWith(TEXT("Arch")) || Part == Layout->MonumentsISM || Part == Layout->WatchtowersISM;
			for (int32 N = 0; N < Num; ++N)
			{
				FTransform At;
				Part->GetInstanceTransform(N, At, true);
				const FMatrix44f Raw(At.ToMatrixWithScale());
				Hash = FCrc::MemCrc32(&Raw, sizeof(Raw), Hash);
				const FVector P = At.GetLocation();
				const FVector2D XY(P);
				// Not the arena, nor the teeth of a cave
				if (!bSolid || Layout->IsNearBossArena(P) || At.GetRotation().GetUpVector().Z < 0.) continue;
				float Z;
				FVector Normal;
				// Of several floors the one it stands on, in a hall as well
				if (!Land.SampleNear(P, Z, Normal)) continue;
				const FShape& Shape = ShapeOf(Mesh);
				FThing Thing;
				Thing.At = P;
				Thing.Mesh = Kind;
				Thing.bBase = bBase;
				Thing.Scale = At.GetScale3D().Z;
				Thing.Ground = Z;
				double Floor;
				if (P.Z > Z + 250. && Land.FindDeck(XY, P.Z, 150., Floor)) { Thing.Ground = Floor; Thing.bDeck = true; }
				const FBox Box = Shape.Box.TransformBy(At);
				Thing.Top = Box.Max.Z;
				Thing.Shown = (Box.Max.Z - Thing.Ground) / FMath::Max(1., Box.GetSize().Z);
				TArray<double> Gaps;
				const bool bLies = At.GetRotation().GetUpVector().Z < .8;
				for (const FVector& Point : bLies ? Shape.Skin : Shape.Foot)
				{
					const FVector Q = At.TransformPosition(Point);
					float Below = Thing.Ground;
					if (!Thing.bDeck && !Land.SampleNear(FVector(FVector2D(Q), Thing.Ground), Below, Normal)) continue;
					// A foot is not flat: its own hollows are no gap
					Gaps.Add(Q.Z - Below - (bLies ? 0. : (Point.Z - Shape.Box.Min.Z) * Thing.Scale));
				}
				Gaps.Sort();
				Thing.Hover = Gaps.Num() ? Gaps[bLies ? 0 : Gaps.Num() * 3 / 4] : 0.;
				for (const FShape::FPart& Piece : Shape.Parts)
				{
					TArray<FVector> World;
					for (const FVector& Point : Piece.Points) World.Add(At.TransformPosition(Point));
					TArray<FVector2D> Cut;
					for (const double Up : {45., 100., 165.})
					{
						const double Level = Thing.Ground + Up;
						for (const FIntPoint& Edge : Piece.Edges)
						{
							const FVector& A = World[Edge.X], & B = World[Edge.Y];
							if ((A.Z > Level) != (B.Z > Level)) Cut.Emplace(FMath::Lerp(A, B, (Level - A.Z) / (B.Z - A.Z)));
						}
					}
					FHull Hull = MakeHull(MoveTemp(Cut));
					if (Hull.Num() < 3) continue;
					for (const FVector2D& Q : Hull) Thing.Bounds += Q;
					Thing.Hulls.Add(MoveTemp(Hull));
				}
				Thing.Place = Land.PlaceAt(XY, &Thing.Inside);
				Thing.bAlone = Tag.Contains(TEXT("_Open"));
				Thing.bField = !bBase && !Thing.bDeck && !Thing.bAlone && IsField(Land, XY) && !(Land.Rock && Land.IsRoofed(FVector(XY, Thing.Ground)));
				Out.Things.Add(MoveTemp(Thing));
			}
			Hashes.Add(Hash);
		}
		// Whatever order the components came in
		Hashes.Sort();
		Out.Hash = FCrc::MemCrc32(Hashes.GetData(), Hashes.Num() * sizeof(uint32));
		return Out;
	}

	/** Mean distance to the next one, and how unevenly they fill squares of ten metres (1 = like rain) */
	void Spread(const TArray<FVector2D>& Points, const TMap<FIntPoint, int32>& Squares, double& OutNearest, double& OutUneven)
	{
		TMap<FIntPoint, TArray<FVector2D>> Cells;
		auto Key = [](const FVector2D& P) { return FIntPoint(FMath::FloorToInt32(P.X / 1000.), FMath::FloorToInt32(P.Y / 1000.)); };
		for (const FVector2D& P : Points) Cells.FindOrAdd(Key(P)).Add(P);
		OutNearest = 0.;
		for (const FVector2D& P : Points)
		{
			double Best = FMath::Square(3000.);
			for (int32 Y = -2; Y <= 2; ++Y) for (int32 X = -2; X <= 2; ++X)
			{
				const auto* List = Cells.Find(Key(P) + FIntPoint(X, Y));
				if (List) for (const FVector2D& Q : *List) if (&P != &Q && P != Q) Best = FMath::Min(Best, FVector2D::DistSquared(P, Q));
			}
			OutNearest += FMath::Sqrt(Best) / FMath::Max(1, Points.Num());
		}
		// How far the number in a square is from what its free ground would hold if all were spread evenly. Cliffs cut most squares of an
		// invented map, so they count from a third on: whole ones alone are too few to tell a crowd from chance.
		double Sum = 0., Ground = 0., Off = 0.;
		int32 Num = 0;
		auto In = [&](const FIntPoint& Cell) { const auto* List = Cells.Find(Cell); return List ? double(List->Num()) : 0.; };
		for (const auto& [Cell, Free] : Squares)
		{
			if (Free < 8) continue;
			Sum += In(Cell);
			Ground += Free;
			++Num;
		}
		for (const auto& [Cell, Free] : Squares)
		{
			if (Free < 8 || Sum <= 0.) continue;
			const double Even = Sum * Free / Ground;
			Off += FMath::Square(In(Cell) - Even) / Even;
		}
		OutUneven = Sum > 0. ? Off / Num : 1.;
	}
}

namespace DuckPlacesQA
{
	/** Everything said about one map in one line of numbers. Read it with grep "PLACES". */
	struct FFigures
	{
		double Nearest = 0., Uneven = 0.;		// against a scatter by dice of as many things on the same ground
		double Density[Kinds] = {};				// things on 1000 square metres
		double Quiet[Kinds] = {};				// share of the ground with nothing within five metres
		double Ground[Kinds] = {};				// 1000 square metres
		TMap<FString, double> Mix[Kinds];		// share of each mesh
		double Apart = 0.;						// how much the mixes of two kinds differ on average: 0 the same, 1 nothing in common
		double Taller = 0.;						// height of growth deep in a wood against that at its edge
	};

	FFigures Measure(const FDuckRegion& Land, const FMap& Map)
	{
		FFigures Out;
		TArray<FVector2D> Free, Points;
		TArray<int32> FreeKind;
		TMap<FIntPoint, int32> Squares;
		for (int32 I = 0; I < FDuckRegion::Grid * FDuckRegion::Grid; ++I)
		{
			const FVector2D XY = FDuckRegion::PointXY(I % FDuckRegion::Grid, I / FDuckRegion::Grid);
			const int32 Place = IsField(Land, XY) ? Land.PlaceAt(XY) : INDEX_NONE;
			if (Place == INDEX_NONE) continue;
			Free.Add(XY);
			FreeKind.Add(int32(Land.Places[Place].Kind));
			Out.Ground[FreeKind.Last()] += .04;
			++Squares.FindOrAdd(FIntPoint(FMath::FloorToInt32(XY.X / 1000.), FMath::FloorToInt32(XY.Y / 1000.)));
		}
		TMap<FIntPoint, TArray<FVector2D>> Cells;
		int32 Count[Kinds] = {};
		double High[2] = {}, Grown[2] = {};
		for (const FThing& Thing : Map.Things)
		{
			// What is below a roof does not fill the ground above it
			if (Thing.bDeck || Thing.bAlone || (Land.Rock && Land.IsRoofed(FVector(FVector2D(Thing.At), Thing.Ground)))) continue;
			const FVector2D XY(Thing.At);
			Cells.FindOrAdd(FIntPoint(FMath::FloorToInt32(XY.X / 500.), FMath::FloorToInt32(XY.Y / 500.))).Add(XY);
			if (!Thing.bField || Thing.Place == INDEX_NONE) continue;
			Points.Add(XY);
			const int32 Kind = int32(Land.Places[Thing.Place].Kind);
			++Count[Kind];
			Out.Mix[Kind].FindOrAdd(Map.Meshes[Thing.Mesh]) += 1.;
			if (Kind == int32(FDuckRegion::EPlace::Wood))
			{
				const FString& Name = Map.Meshes[Thing.Mesh];
				if (Name.Contains(TEXT("Pine")) || Name.Contains(TEXT("Maple")) || Name.Contains(TEXT("Tree")))
				{
					const bool bDeep = Thing.Inside > 1100.;
					High[bDeep] += Thing.Scale;
					Grown[bDeep] += 1.;
				}
			}
		}
		if (Grown[0] > 7. && Grown[1] > 7.) Out.Taller = High[1] / Grown[1] / (High[0] / Grown[0]);
		int32 Quiet[Kinds] = {};
		for (int32 I = 0; I < Free.Num(); ++I)
		{
			bool bQuiet = true;
			const FIntPoint Cell(FMath::FloorToInt32(Free[I].X / 500.), FMath::FloorToInt32(Free[I].Y / 500.));
			for (int32 N = 0; N < 9 && bQuiet; ++N)
			{
				const auto* List = Cells.Find(Cell + FIntPoint(N % 3 - 1, N / 3 - 1));
				if (List) for (const FVector2D& P : *List) bQuiet &= FVector2D::DistSquared(P, Free[I]) > FMath::Square(500.);
			}
			Quiet[FreeKind[I]] += bQuiet;
		}
		for (int32 K = 0; K < Kinds; ++K)
		{
			if (Out.Ground[K] < .1) continue;
			Out.Density[K] = Count[K] / Out.Ground[K];
			Out.Quiet[K] = Quiet[K] * .04 / Out.Ground[K];
			for (auto& [Name, Share] : Out.Mix[K]) Share /= Count[K];
		}
		int32 Pairs = 0;
		for (int32 A = 0; A < Kinds; ++A) for (int32 B = A + 1; B < Kinds; ++B)
		{
			if (Count[A] < 12 || Count[B] < 12) continue;
			double Same = 0.;
			for (const auto& [Name, Share] : Out.Mix[A]) Same += FMath::Min(Share, Out.Mix[B].FindRef(Name));
			Out.Apart += 1. - Same;
			++Pairs;
		}
		if (Pairs) Out.Apart /= Pairs;
		if (Points.Num() > 1 && Free.Num())
		{
			FRandomStream Dice(4711);
			double Near = 0., Uneven = 0., NearSum = 0., UnevenSum = 0.;
			for (int32 Round = 0; Round < 5; ++Round)
			{
				TArray<FVector2D> Rain;
				for (int32 I = 0; I < Points.Num(); ++I)
				{
					const FVector2D& Spot = Free[Dice.RandRange(0, Free.Num() - 1)];
					const double X = Dice.FRandRange(-100.f, 100.f);
					const double Y = Dice.FRandRange(-100.f, 100.f);
					Rain.Add(Spot + FVector2D(X, Y));
				}
				Spread(Rain, Squares, Near, Uneven);
				NearSum += Near / 5.;
				UnevenSum += Uneven / 5.;
			}
			Spread(Points, Squares, Near, Uneven);
			Out.Nearest = Near / NearSum;
			Out.Uneven = Uneven / UnevenSum;
		}
		return Out;
	}

	struct FFaults
	{
		TMap<FString, int32> Count;
		TArray<FString> Examples;
		void Add(const TCHAR* What, const FString& Name, const FVector& At, double Value)
		{
			int32& N = Count.FindOrAdd(What);
			if (++N <= 4) Examples.Add(FString::Printf(TEXT("%s: %s at %.0f %.0f %.0f (%.0f)"), What, *Name, At.X, At.Y, At.Z, Value));
		}
		int32 Of(const TCHAR* What) const { return Count.FindRef(What); }
	};

	FFaults FindFaults(const ADuckWorldBuilder* Layout, const FMap& Map)
	{
		const FDuckRegion& Land = *Layout->GetRegion();
		FFaults Out;
		TArray<FVector> Goods;
		for (TActorIterator<AActor> It(Layout->GetWorld()); It; ++It)
		{
			if ((It->IsA<ADuckLootChest>() || It->IsA<ADuckShop>() || It->IsA<ADuckCraftingStation>() || It->IsA<ADuckRiskShrine>()) && !It->IsHidden() && !Layout->IsNearBossArena(It->GetActorLocation())) Goods.Add(It->GetActorLocation());
		}
		for (const FThing& Thing : Map.Things)
		{
			const FString& Name = Map.Meshes[Thing.Mesh];
			const FVector2D XY(Thing.At);
			const bool bSeen = Thing.bDeck || Land.IsReachable(FVector(XY, Thing.Ground));
			if (Thing.Hover > 45.) Out.Add(bSeen ? TEXT("floats") : TEXT("hangs out of a wall"), Name, Thing.At, Thing.Hover);
			if (bSeen && Thing.Shown < .3) Out.Add(TEXT("buried"), Name, Thing.At, 100. * Thing.Shown);
			auto Reach = [&](const FVector2D& P)
			{
				double Best = MAX_dbl;
				for (const FHull& Hull : Thing.Hulls) Best = FMath::Min(Best, Distance(Hull, P));
				return Best;
			};
			if (!Thing.Hulls.Num()) continue;
			const double Size = Thing.Bounds.GetExtent().Size();
			const FVector2D Middle = Thing.Bounds.GetCenter();
			auto IsClose = [&](const FVector2D& P, double Room) { return FVector2D::Distance(P, Middle) < Size + Room && Reach(P) < Room; };
			if (!Thing.bDeck)
			{
				double Road = MAX_dbl;
				bool bClimb = false;
				for (const FHull& Hull : Thing.Hulls) for (int32 I = 0; I < Hull.Num(); ++I)
				{
					const FVector2D& A = Hull[I], & B = Hull[(I + 1) % Hull.Num()];
					const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / 150.));
					for (int32 S = 0; S < Steps; ++S)
					{
						const FVector2D P = FMath::Lerp(A, B, double(S) / Steps);
						Road = FMath::Min(Road, Land.RoadAt(FVector(P, Thing.Ground)));
						const FDuckRegion::EHillPart Part = Land.HillPart(P);
						bClimb |= Part == FDuckRegion::EHillPart::Road || Part == FDuckRegion::EHillPart::Ledge;
					}
				}
				// A gate spans the road it belongs to, and a lamp may light a ledge
				if (Road < (Land.Chapter == 3 ? 330. : 420.) && !Thing.bBase) Out.Add(TEXT("on a road"), Name, Thing.At, Road);
				if (bClimb && !Thing.bBase) Out.Add(TEXT("on a way up"), Name, Thing.At, 0.);
			}
			for (const FDuckJumpPad& Pad : Land.Pads)
			{
				for (const FVector& End : {Pad.From, Pad.To}) if (FMath::Abs(End.Z - Thing.Ground) < 300. && IsClose(FVector2D(End), 200.)) Out.Add(TEXT("on a pad or its landing"), Name, Thing.At, 0.);
				const double Seconds = Pad.GetSeconds();
				for (int32 I = 2; I < 39; ++I)
				{
					const FVector At = Pad.Along(Seconds * I / 40.);
					if (At.Z > Thing.Ground && At.Z < Thing.Top && IsClose(FVector2D(At), 45.)) { Out.Add(TEXT("in a flight"), Name, Thing.At, At.Z - Thing.Ground); break; }
				}
			}
			for (const FDuckRegion::FPerch& Perch : Land.Perches) if (FMath::Abs(Perch.At.Z - Thing.Ground) < 300. && IsClose(FVector2D(Perch.At), 150.)) Out.Add(TEXT("on a perch"), Name, Thing.At, 0.);
			for (const FDuckRegion::FDeck& Deck : Land.Decks)
			{
				if (!Deck.IsRound())
				{
					for (const FVector& End : {Deck.A, Deck.B}) if (FMath::Abs(End.Z - Thing.Ground) < 300. && IsClose(FVector2D(End), 200.)) Out.Add(TEXT("in front of a bridge"), Name, Thing.At, 0.);
				}
				double Floor;
				if (!Thing.bDeck && Deck.Covers(XY, 0., Floor) && Thing.Top > Floor + 20. && Thing.Ground < Floor - 200.) Out.Add(TEXT("through a floor above"), Name, Thing.At, Thing.Top - Floor);
			}
			for (const FVector& Good : Goods) if (FMath::Abs(Good.Z - Thing.Ground) < 400. && IsClose(FVector2D(Good), 60.)) Out.Add(TEXT("in a chest, shop or shrine"), Name, Good, Thing.Ground - Good.Z);
		}

		// Two and two, from left to right
		TArray<const FThing*> Row;
		for (const FThing& Thing : Map.Things) if (Thing.Hulls.Num()) Row.Add(&Thing);
		Row.StableSort([](const FThing& A, const FThing& B) { return A.Bounds.Min.X < B.Bounds.Min.X; });
		for (int32 I = 0; I < Row.Num(); ++I)
		{
			for (int32 J = I + 1; J < Row.Num() && Row[J]->Bounds.Min.X < Row[I]->Bounds.Max.X + 200.; ++J)
			{
				const FThing& A = *Row[I], & B = *Row[J];
				if (A.Bounds.Min.Y > B.Bounds.Max.Y + 200. || B.Bounds.Min.Y > A.Bounds.Max.Y + 200. || FMath::Abs(A.Ground - B.Ground) > 400. || (A.bBase && B.bBase)) continue;
				double Closest = MAX_dbl, Shared = 0., AreaA = 0., AreaB = 0.;
				for (const FHull& H : B.Hulls) AreaB += Area(H);
				for (const FHull& G : A.Hulls)
				{
					AreaA += Area(G);
					for (const FHull& H : B.Hulls)
					{
						Closest = FMath::Min(Closest, Gap(G, H));
						Shared += Overlap(G, H);
					}
				}
				const FVector Middle = .5 * (A.At + B.At);
				const FString Names = Map.Meshes[A.Mesh] + TEXT(" + ") + Map.Meshes[B.Mesh];
				// Rocks may grow out of rocks
				auto IsRock = [&](const FThing& T) { const FString& N = Map.Meshes[T.Mesh]; return N == TEXT("SM_CragPeak") || N == TEXT("SM_IslandRock") || N == TEXT("SM_BasaltCluster") || N == TEXT("SM_GlacierSpire"); };
				if (Shared > .35 * FMath::Min(AreaA, AreaB) && !(IsRock(A) && IsRock(B))) Out.Add(TEXT("inside another"), Names, Middle, 100. * Shared / FMath::Min(AreaA, AreaB));
				if (Closest > 90. && Closest < 200. && Land.IsReachable(FVector(FVector2D(Middle), .5 * (A.Ground + B.Ground))) && !A.bDeck) Out.Add(TEXT("a gap to get stuck in"), Names, Middle, Closest);
			}
		}
		return Out;
	}

	/** Two places touch where a hero can walk from one into the other */
	void Neighbours(const FDuckRegion& Land, int32& OutPairs, int32& OutAlike, TArray<int32>& OutRoom)
	{
		constexpr int32 Grid = FDuckRegion::Grid;
		TArray<int32> Of;
		Of.Init(INDEX_NONE, Grid * Grid);
		OutRoom.Init(0, Land.Places.Num());
		for (int32 I = 0; I < Of.Num(); ++I)
		{
			const FVector2D XY = FDuckRegion::PointXY(I % Grid, I / Grid);
			if (!Land.IsReachable(XY)) continue;
			Of[I] = Land.PlaceAt(XY);
			if (Of[I] != INDEX_NONE) ++OutRoom[Of[I]];
		}
		TMap<FIntPoint, int32> Border;
		for (int32 I = 0; I < Of.Num() - Grid - 1; ++I) for (const int32 Next : {I + 1, I + Grid})
		{
			if (Of[I] != INDEX_NONE && Of[Next] != INDEX_NONE && Of[I] != Of[Next]) ++Border.FindOrAdd(FIntPoint(FMath::Min(Of[I], Of[Next]), FMath::Max(Of[I], Of[Next])));
		}
		OutPairs = OutAlike = 0;
		for (const auto& [Pair, Length] : Border)
		{
			if (Length < 6) continue;
			++OutPairs;
			OutAlike += Land.Places[Pair.X].Kind == Land.Places[Pair.Y].Kind;
		}
	}
}

/**
 * Do the places make sense? Measured on what stands on the map, not on how it got there: 15 drawn maps and 4 invented ones.
 * With any of these it checks one map only and then looks at every place of it, from above and from the eyes of a player:
 *   -DuckShots  -DuckChapter=1..5 (1)  -DuckVariant=0..2 (0) or -DuckSeed=N  -DuckWild for an invented one  -DuckKind=Wood for one kind only
 * Writes over.png, and <place>-<kind>-air.png and -eye.png for each.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckPlacesTest, "Duck.Places",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckPlacesTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	FString Run, Kind;
	if (GIsEditor || !Mode || !Mode->GetWorldBuilder() || World->GetNetMode() != NM_Standalone || !FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run))
	{
		AddError(TEXT("Run in a fresh standalone arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	auto* Layout = const_cast<ADuckWorldBuilder*>(Mode->GetWorldBuilder());
	auto* PC = World->GetFirstPlayerController();
	using namespace DuckPlacesQA;
	const TCHAR* Line = FCommandLine::Get();
	int32 Chapter = 1, Variant = 0, Seed = 0;
	bool bOne = FParse::Param(Line, TEXT("DuckShots")) || FParse::Param(Line, TEXT("DuckWild"));
	bOne |= FParse::Value(Line, TEXT("DuckChapter="), Chapter);
	bOne |= FParse::Value(Line, TEXT("DuckVariant="), Variant);
	bOne |= FParse::Value(Line, TEXT("DuckKind="), Kind);
	if (FParse::Value(Line, TEXT("DuckSeed="), Seed)) bOne = true;
	else Seed = DuckTerrainQA::SeedFor(Variant, 0);
	const bool bWild = FParse::Param(Line, TEXT("DuckWild"));

	Mode->StartSinglePlayerRun(0);
	if (auto* PS = PC->GetPlayerState<ADuckPlayerState>()) PS->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	if (Mode->ThreatDirector) Mode->ThreatDirector->SetDirectorPaused(true);

	// --- The division alone, over many seeds: no kind of place may tell where the rift is ---
	for (int32 Map = 1; Map <= 10 && !bOne; ++Map)
	{
		const bool bInvented = Map > 5;
		const int32 Stage = bInvented ? Map - 5 : Map;
		const FString Name = FString::Printf(TEXT("Stage %d%s"), Stage, bInvented ? TEXT(" invented") : TEXT(""));
		constexpr int32 Seeds = 200;
		int32 AtRift[Kinds] = {}, AtHubs[Kinds] = {}, Hubs = 0, Fewest = MAX_int32, FewestKinds = MAX_int32;
		for (int32 N = 0; N < Seeds; ++N)
		{
			FDuckRegion Land;
			Land.BuildLayout(Stage, 7919 * (N + 1), bInvented);
			TSet<int32> Found;
			for (const FDuckRegion::FPlace& Place : Land.Places) Found.Add(int32(Place.Kind));
			Fewest = FMath::Min(Fewest, Land.Places.Num());
			FewestKinds = FMath::Min(FewestKinds, Found.Num());
			for (int32 H = 1; H < Land.Hubs.Num() && Land.Places.Num(); ++H)
			{
				int32* Count = H == Land.Hubs.Num() - 1 ? AtRift : AtHubs;
				++Count[int32(Land.Places[Land.PlaceAt(FVector2D(Land.Hubs[H]))].Kind)];
				Hubs += Count == AtHubs;
			}
		}
		FString Text;
		double Worst = 0.;
		for (int32 K = 0; K < Kinds; ++K)
		{
			const double Rift = double(AtRift[K]) / Seeds, Others = double(AtHubs[K]) / FMath::Max(1, Hubs);
			Worst = FMath::Max(Worst, FMath::Abs(Rift - Others));
			Text += FString::Printf(TEXT(" %s %.2f/%.2f"), KindNames[K], Rift, Others);
		}
		AddInfo(FString::Printf(TEXT("PLACES seeds %s: at the rift / at other clearings:%s, fewest places %d, fewest kinds %d"), *Name, *Text, Fewest, FewestKinds));
		TestTrue(Name + FString::Printf(TEXT(": no kind of place marks the rift (%.2f)"), Worst), Worst <= .15);
		TestTrue(Name + FString::Printf(TEXT(": places on the poorest of %d maps %d"), Seeds, Fewest), Fewest >= (Stage == 3 || Stage == 5 ? 5 : 8));
		TestTrue(Name + FString::Printf(TEXT(": kinds on the poorest of %d maps %d"), Seeds, FewestKinds), FewestKinds >= 4);
	}

	// --- Whole maps ---
	struct FJob { int32 Chapter, Seed; bool bWild; FString Tag; };
	TArray<FJob> Jobs;
	if (bOne) Jobs.Add({Chapter, Seed, bWild, FString::Printf(TEXT("%d-%d"), Chapter, Seed)});
	else
	{
		for (int32 C = 1; C <= 5; ++C) for (int32 V = 0; V < FDuckRegion::NumVariants; ++V) Jobs.Add({C, DuckTerrainQA::SeedFor(V, 0), false, FString::Printf(TEXT("%d-%d"), C, V)});
		for (int32 C = 1; C <= 5; ++C) for (int32 N = 0; N < 4; ++N) Jobs.Add({C, 5000 + 7919 * N, true, FString::Printf(TEXT("w-%d-%d"), C, N)});
	}
	struct FSum { int32 Pairs = 0, Alike = 0; };
	const TSharedRef<FSum> All = MakeShared<FSum>();
	for (const FJob& Job : Jobs)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			const FString Tag = Job.Tag + TEXT(" ");
			double Built[2], Drawn = FPlatformTime::Seconds();
			{
				FDuckRegion Alone;
				if (Job.bWild) Alone.BuildRock(Job.Chapter, Job.Seed);
				else Alone.Build(Job.Chapter, Job.Seed);
				Drawn = FPlatformTime::Seconds() - Drawn;
			}
			uint32 Hash = 0;
			FMap Map;
			for (double& Time : Built)
			{
				Hash = Map.Hash;
				Time = FPlatformTime::Seconds();
				Layout->GenerateCampaignLayout(Job.Chapter, Job.Seed, Job.bWild);
				Time = FPlatformTime::Seconds() - Time;
				Map = Read(Layout);
			}
			PC->GetPawn()->SetActorLocation(Layout->StageSpawnCenter, false, nullptr, ETeleportType::TeleportPhysics);
			TestEqual(Tag + TEXT("same seed, same scenery"), Map.Hash, Hash);
			const FDuckRegion& Land = *Layout->GetRegion();

			int32 Pairs, Alike, Cramped = 0, PerKind[Kinds] = {};
			TArray<int32> Room;
			Neighbours(Land, Pairs, Alike, Room);
			for (const int32 N : Room) Cramped += N < 100;
			for (const FDuckRegion::FPlace& Place : Land.Places) ++PerKind[int32(Place.Kind)];
			int32 Found = 0;
			for (const int32 N : PerKind) Found += N > 0;
			const bool bIslands = Job.Chapter == 3 || Job.Chapter == 5;
			TestTrue(Tag + FString::Printf(TEXT("places %d"), Land.Places.Num()), Land.Places.Num() >= (bIslands ? 5 : 8));
			TestTrue(Tag + FString::Printf(TEXT("kinds of places %d"), Found), Found >= 4);
			TestTrue(Tag + FString::Printf(TEXT("neighbours of the same kind %d of %d"), Alike, Pairs), Alike <= .25 * Pairs);
			TestEqual(Tag + TEXT("places a hero cannot use"), Cramped, 0);

			All->Pairs += Pairs;
			All->Alike += Alike;

			const FFigures F = Measure(Land, Map);
			const int32 Open = int32(FDuckRegion::EPlace::Open), Wood = int32(FDuckRegion::EPlace::Wood);
			AddInfo(FString::Printf(TEXT("PLACES map %s nearest %.2f uneven %.2f apart %.2f taller %.2f density O %.1f W %.1f S %.1f R %.1f H %.1f quiet O %.2f W %.2f S %.2f R %.2f H %.2f, ground O %.0f W %.0f S %.0f R %.0f H %.0f"), *Tag,
				F.Nearest, F.Uneven, F.Apart, F.Taller, F.Density[0], F.Density[1], F.Density[2], F.Density[3], F.Density[4], F.Quiet[0], F.Quiet[1], F.Quiet[2], F.Quiet[3], F.Quiet[4], F.Ground[0], F.Ground[1], F.Ground[2], F.Ground[3], F.Ground[4]));
			AddInfo(FString::Printf(TEXT("PLACES cost %s solid %d loose %d grass %d components %d, land %.0f ms, whole layout %.0f and %.0f ms"), *Tag, Map.Solid, Map.Loose, Map.Grass, Map.Components, Drawn * 1000., Built[0] * 1000., Built[1] * 1000.));

			// The limits lie between the old scatter by dice, which has to fail (more even than rain, which is 1; apart .03 to .19, taller .94 to 1.02,
			// woods as full as fields), and maps with places. The way to the nearest says less: trees in a full wood keep their distance too.
			TestTrue(Tag + FString::Printf(TEXT("things stand in groups (nearest %.2f, uneven %.2f)"), F.Nearest, F.Uneven), F.Uneven >= 1.1);
			for (int32 K = 0; K < Kinds && F.Apart < .4; ++K)
			{
				FString Mix;
				for (const auto& [Name, Share] : F.Mix[K]) Mix += FString::Printf(TEXT(" %s %.2f"), *Name, Share);
				AddInfo(FString::Printf(TEXT("PLACES mix %s %s:%s"), *Tag, KindNames[K], *Mix));
			}
			TestTrue(Tag + FString::Printf(TEXT("each kind of place has things of its own (%.2f)"), F.Apart), F.Apart >= .4);
			if (F.Ground[Open] > .5 && F.Ground[Wood] > .5)
			{
				TestTrue(Tag + FString::Printf(TEXT("a wood is full (%.1f) and open country is not (%.1f)"), F.Density[Wood], F.Density[Open]), F.Density[Wood] >= 2.5 * FMath::Max(.1, F.Density[Open]));
				TestTrue(Tag + FString::Printf(TEXT("open country is quiet (%.2f), a wood is not (%.2f)"), F.Quiet[Open], F.Quiet[Wood]), F.Quiet[Open] >= F.Quiet[Wood] + .2);
			}
			if (Job.Chapter <= 2) TestTrue(Tag + FString::Printf(TEXT("trees are taller deep in a wood (%.2f)"), F.Taller), F.Taller >= 1.05);

			const FFaults Faults = FindFaults(Layout, Map);
			for (const TCHAR* What : {TEXT("on a road"), TEXT("on a way up"), TEXT("on a pad or its landing"), TEXT("in a flight"), TEXT("on a perch"), TEXT("in front of a bridge"),
				TEXT("through a floor above"), TEXT("in a chest, shop or shrine")}) TestEqual(Tag + TEXT("things ") + What, Faults.Of(What), 0);
			// Slopes and heaps leave a few doubtful ones
			for (const TCHAR* What : {TEXT("floats"), TEXT("buried"), TEXT("inside another")})
				TestTrue(Tag + FString::Printf(TEXT("%s: %d of %d things"), What, Faults.Of(What), Map.Solid), Faults.Of(What) <= .01 * Map.Solid);
			FString Text;
			for (const auto& [What, N] : Faults.Count) Text += FString::Printf(TEXT(", %s %d"), *What, N);
			AddInfo(TEXT("PLACES faults ") + Tag + Text);
			// The big ones are 184 wide and know no scenery: leave 260 or close it
			const int32 Tight = Faults.Of(TEXT("a gap to get stuck in"));
			TestTrue(Tag + FString::Printf(TEXT("gaps of 90 to 200 between things: %d"), Tight), Tight <= 15);
			for (const FString& Example : Faults.Examples) AddInfo(TEXT("PLACES fault ") + Tag + Example);
			return true;
		}));
	}
	if (!bOne)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			AddInfo(FString::Printf(TEXT("PLACES all: neighbours alike %d of %d"), All->Alike, All->Pairs));
			// By chance it would be a fifth or more
			TestTrue(FString::Printf(TEXT("All maps: neighbours of the same kind %d of %d"), All->Alike, All->Pairs), All->Alike <= .15 * All->Pairs);
			return true;
		}));
		return true;
	}

	// --- The tour ---
	Layout->GenerateCampaignLayout(Chapter, Seed, bWild);
	const TSharedRef<FDuckRegion> Drawn = MakeShared<FDuckRegion>(*Layout->GetRegion());
	const FDuckRegion* Land = &*Drawn;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
	{
		UDuckStageThemeComponent::ApplyAtmosphereVisuals(World, nullptr, false, Chapter);
		if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
		return true;
	}));

	ACameraActor* Camera = World->SpawnActor<ACameraActor>();
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	auto Shoot = [&](const FString& Name, const FVector& Eye, const FVector& At, float Settle)
	{
		const FString Shot = Output / Name + TEXT(".png");
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
		{
			Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
			Camera->GetCameraComponent()->SetFieldOfView(80.f);
			PC->SetViewTarget(Camera);
			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Shot]() { FScreenshotRequest::RequestScreenshot(Shot, false, false); }, Settle));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Shot]() { return IFileManager::Get().FileSize(*Shot) > 0; },
			[this, Shot]() { AddError(TEXT("Missing screenshot ") + Shot); return true; }, 10.f));
	};
	Shoot(TEXT("over"), FVector(-27000., -15000., 25000.), FVector(-2500., -1500., 0.), 2.f);
	for (int32 I = 0; I < Land->Places.Num(); ++I)
	{
		const FDuckRegion::FPlace& Place = Land->Places[I];
		const FString Name = KindNames[int32(Place.Kind)];
		if (!Kind.IsEmpty() && Kind != Name) continue;
		const FVector Middle(Place.At, Layout->SampleGroundZ(Place.At, 0.f));
		const FVector2D Side = FVector2D(1., 0.).GetRotated(Place.Axis + 35.);
		AddInfo(FString::Printf(TEXT("PLACES place %d %s at %.0f %.0f, ground %.0f over the sea%s"), I, *Name, Place.At.X, Place.At.Y, Land->Sample(Land->Height, Place.At) - Land->Sea, Land->IsReachable(Place.At) ? TEXT("") : TEXT(", out of reach")));
		const FString Tag = FString::Printf(TEXT("%02d-%s"), I, *Name);
		Shoot(Tag + TEXT("-air"), Middle - FVector(Side * 3900., -3300.), Middle, .7f);
		// Where a player first sees it: from its edge, on the side with the widest view of its middle
		FVector Eye = Middle + FVector(0., 0., 300.);
		double Best = -MAX_dbl;
		FVector2D Look = Side;
		for (int32 Turn = 0; Turn < 16; ++Turn)
		{
			const FVector2D Way = Side.GetRotated(Turn * 22.5);
			FVector2D Edge = Place.At;
			double Inside;
			for (int32 Step = 0; Step < 30 && Land->PlaceAt(Edge - Way * 100., &Inside) == I && Inside > 450. && Land->IsReachable(Edge - Way * 100.); ++Step) Edge -= Way * 100.;
			const FVector From(Edge, Layout->SampleGroundZ(Edge, 0.f) + 300.);
			const double Away = FVector2D::Distance(Edge, Place.At);
			// Inside a trunk or right behind one there is nothing to see
			if (World->OverlapAnyTestByObjectType(From, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(110.f))) continue;
			double Score = FMath::Min(Away, 2500.);
			for (const double Aside : {-25., 0., 25.})
			{
				const FVector2D Ray = Way.GetRotated(Aside);
				double Free = 0.;
				const double Drop = Aside == 0. && Away > 300. ? (Middle.Z + 120. - From.Z) / Away : 0.;
				while (Free < 5000. && Layout->SampleGroundZ(Edge + Ray * (Free + 150.), -1.e4f) < From.Z + Drop * FMath::Min(Free + 150., Away)) Free += 150.;
				Score += Free;
				if (Aside == 0. && Free < Away - 300.) Score -= 1.e5;	// the middle is hidden
			}
			if (Score <= Best) continue;
			Best = Score;
			Eye = From;
			Look = Way;
		}
		const double Away = FMath::Max(600., FVector2D::Distance(FVector2D(Eye), Place.At));
		Shoot(Tag + TEXT("-eye"), Eye, Eye + FVector(Look * Away, FMath::Clamp(Middle.Z + 200. - Eye.Z, -.35 * Away, .35 * Away)), .5f);
	}
	if (!Kind.IsEmpty()) return true;
	// The layers: every bridge from beside and from the ground under it, and the ledges of every hill
	auto Stand = [&](const FVector2D& XY, double Up) { return FVector(XY, Layout->SampleGroundZ(XY, 0.f) + Up); };
	for (int32 I = 0; I < Land->Decks.Num(); ++I)
	{
		const FDuckRegion::FDeck& Deck = Land->Decks[I];
		if (Deck.IsRound()) continue;
		const FVector Middle = .5 * (Deck.A + Deck.B) + FVector(0., 0., Deck.Bow);
		const FVector2D Way = FVector2D(Deck.B - Deck.A).GetSafeNormal(), Side = Way.GetRotated(90.);
		const FString Tag = FString::Printf(TEXT("deck%02d-%d"), I, int32(Deck.Kind));
		const FVector Above = Middle + FVector(Side * (Deck.Half + 2600.) - Way * 1300., 1500.);
		Shoot(Tag + TEXT("-above"), Above, Middle, .5f);
		const FVector Below = Stand(FVector2D(Middle) + Side * (Deck.Half + 1300.) + Way * 200., 250.);
		Shoot(Tag + TEXT("-below"), Below, Middle, .5f);
		AddInfo(FString::Printf(TEXT("PLACES deck %d kind %d at %.0f %.0f %.0f"), I, int32(Deck.Kind), Middle.X, Middle.Y, Middle.Z));
	}
	for (int32 I = 0; I < Land->Hills.Num(); ++I)
	{
		const FDuckRegion::FHill& Hill = Land->Hills[I];
		if (Hill.Radius <= 0.) continue;
		const FVector Eye = Stand(Hill.At + FVector2D(Hill.Radius + 2700., 0.).GetRotated(Hill.Face + 24.), 420.);
		Shoot(FString::Printf(TEXT("hill%02d"), I), Eye, FVector(Hill.At, Hill.Top - 150.), .5f);
		AddInfo(FString::Printf(TEXT("PLACES hill %d at %.0f %.0f %.0f"), I, Hill.At.X, Hill.At.Y, Hill.Top));
	}
	return true;
}

/**
 * What a map costs to draw: the first drawing of stages 1, 2 and 4 from the same six spots every time. Compares nothing by itself:
 * grep "FRAME" and hold it against an earlier run. Take the best of three runs: only draw calls do not depend on what else the machine is doing.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckFrameCostTest, "Duck.FrameCost",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

bool FDuckFrameCostTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode<ADuckGameMode>() : nullptr;
	if (GIsEditor || !Mode || !Mode->GetWorldBuilder() || World->GetNetMode() != NM_Standalone)
	{
		AddError(TEXT("Run in a fresh standalone arena game"));
		return false;
	}
	auto* Layout = const_cast<ADuckWorldBuilder*>(Mode->GetWorldBuilder());
	auto* PC = World->GetFirstPlayerController();
	Mode->StartSinglePlayerRun(0);
	if (auto* PS = PC->GetPlayerState<ADuckPlayerState>()) PS->GetDuckASC()->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 1);
	if (Mode->ThreatDirector) Mode->ThreatDirector->SetDirectorPaused(true);
	if (PC->MyHUD) PC->MyHUD->bShowHUD = false;
	// About what a 1080p window draws
	for (const TCHAR* Setting : {TEXT("r.ScreenPercentage 150"), TEXT("r.VSync 0"), TEXT("t.MaxFPS 0")}) GEngine->Exec(World, Setting);
	ACameraActor* Camera = World->SpawnActor<ACameraActor>();
	Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
	Camera->GetCameraComponent()->SetFieldOfView(90.f);

	enum { Gpu, Draw, Rhi, Game, Whole, Calls, Triangles, Numbers };
	struct FTake { TArray<double> Of[Numbers]; double Start = 0., Last = 0.; double Sum[Numbers] = {}; };
	const TSharedRef<FTake> Take = MakeShared<FTake>();
	constexpr int32 Views = 6;
	for (const int32 Chapter : {1, 2, 4})
	{
		for (int32 View = 0; View < Views; ++View)
		{
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
			{
				if (View == 0)
				{
					*Take = FTake();
					Layout->GenerateCampaignLayout(Chapter, DuckTerrainQA::SeedFor(0, 0), FParse::Param(FCommandLine::Get(), TEXT("DuckWild")));
					UDuckStageThemeComponent::ApplyAtmosphereVisuals(World, nullptr, false, Chapter);
					PC->GetPawn()->SetActorLocation(Layout->StageSpawnCenter, false, nullptr, ETeleportType::TeleportPhysics);
				}
				const auto Points = Layout->GetDistricts();
				FVector Eye(-27000., -15000., 25000.), At(-2500., -1500., 0.);
				if (View)
				{
					// From a clearing towards the middle of the map, with most of the scenery before the eye
					const FVector2D Hub(Points[(View - 1) * (Points.Num() - 1) / (Views - 2)]);
					const FVector2D Look = Hub.IsNearlyZero(1.) ? FVector2D(1., 0.) : (-Hub).GetSafeNormal();
					Eye = FVector(Hub - Look * 700., Layout->SampleGroundZ(Hub, 0.f) + 420.);
					At = Eye + FVector(Look, -.03) * 1000.;
				}
				Camera->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
				PC->SetViewTarget(Camera);
				for (auto& List : Take->Of) List.Reset();
				Take->Start = Take->Last = FPlatformTime::Seconds();
				return true;
			}));
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
			{
				const double Now = FPlatformTime::Seconds();
				if (Now - Take->Start > (View ? 1.5 : 4.))
				{
					const double Values[] = {FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(GRHIThreadTime),
						FPlatformTime::ToMilliseconds(GGameThreadTime), (Now - Take->Last) * 1000., double(GNumDrawCallsRHI[0]), double(GNumPrimitivesDrawnRHI[0])};
					for (int32 I = 0; I < Numbers; ++I) Take->Of[I].Add(Values[I]);
				}
				Take->Last = Now;
				if (Now - Take->Start < (View ? 4.5 : 7.)) return false;
				// The quick frames: those the other processes on this machine left alone
				double Quick[Numbers];
				for (int32 I = 0; I < Numbers; ++I)
				{
					Take->Of[I].Sort();
					Quick[I] = Take->Of[I][Take->Of[I].Num() / 10];
					Take->Sum[I] += Quick[I] / Views;
				}
				auto Say = [&](const FString& Name, const double* V)
				{
					AddInfo(FString::Printf(TEXT("FRAME stage %d %s: gpu %.2f draw %.2f rhi %.2f game %.2f whole %.2f ms, calls %.0f, triangles %.0f k"), Chapter, *Name, V[Gpu], V[Draw], V[Rhi], V[Game], V[Whole], V[Calls], V[Triangles] / 1000.));
				};
				Say(FString::Printf(TEXT("view %d"), View), Quick);
				if (View == Views - 1) Say(TEXT("all"), Take->Sum);
				return true;
			}));
		}
	}
	return true;
}
#endif
