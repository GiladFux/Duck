#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

struct FDuckRegion;

/** Geometry shared by the ground, the caves and the bridges of a stage */
namespace DuckDistrict
{
	enum { Ground, Lane, Rock, Water, Count };

	struct FCorner
	{
		FVector P, N;
		double Wall, Lane;
	};

	struct FSurface
	{
		TArray<FVector> Vertices, Normals;
		TArray<FVector2D> UV;
		TArray<int32> Faces;
		TArray<int32> Shared;	// grid point to vertex

		int32 Add(const FVector& P, const FVector& N)
		{
			Normals.Add(N);
			UV.Add(FVector2D(P.X + P.Z * .5, P.Y + P.Z * .5) / 450.);
			return Vertices.Add(P);
		}
		// Rock keeps part of each facet's own light so walls look broken, not poured
		void Triangle(const FCorner& A, const FCorner& B, const FCorner& C, double Facet)
		{
			const FVector Area = (B.P - A.P) ^ (C.P - A.P);
			if (Area.SizeSquared() < 1.) return;
			const FVector N = Area.GetSafeNormal();
			const int32 I = Vertices.Num();
			for (const FCorner* K : {&A, &B, &C}) Add(K->P, FMath::Lerp(K->N, N, Facet).GetSafeNormal());
			Faces.Append({I, I + 2, I + 1});
		}
		void Emit(UProceduralMeshComponent* Mesh, int32 Section, bool bSolid)
		{
			TArray<FProcMeshTangent> Tangents;
			Tangents.Reserve(Normals.Num());
			for (const FVector& N : Normals)
			{
				const FVector Side = FMath::Abs(N.Y) < .9 ? FVector::YAxisVector : FVector::XAxisVector;
				Tangents.Add(FProcMeshTangent((Side ^ N).GetSafeNormal(UE_SMALL_NUMBER, FVector::XAxisVector), false));
			}
			Mesh->CreateMeshSection(Section, Vertices, Faces, Normals, UV, TArray<FColor>(), Tangents, bSolid);
		}
	};

	/** Splits a convex shape where a value crosses zero. Returns the part above it. */
	using FShape = TArray<FCorner, TInlineAllocator<6>>;
	inline FShape Clip(const FShape& In, double FCorner::* Value, double Sign)
	{
		FShape Out;
		for (int32 I = 0; I < In.Num(); ++I)
		{
			const FCorner& A = In[I];
			const FCorner& B = In[(I + 1) % In.Num()];
			const double VA = A.*Value * Sign, VB = B.*Value * Sign;
			if (VA >= 0.) Out.Add(A);
			if ((VA >= 0.) != (VB >= 0.))
			{
				const double T = VA / (VA - VB);
				Out.Add({FMath::Lerp(A.P, B.P, T), FMath::Lerp(A.N, B.N, T).GetSafeNormal(),
					FMath::Lerp(A.Wall, B.Wall, T), FMath::Lerp(A.Lane, B.Lane, T)});
			}
		}
		return Out;
	}

	inline void Fan(FSurface& S, const FShape& Shape, double Facet)
	{
		for (int32 J = 2; J < Shape.Num(); ++J) S.Triangle(Shape[0], Shape[J - 1], Shape[J], Facet);
	}

	/** The skin of a land of rock (DuckRockMesh.cpp) */
	void BuildRockGround(const FDuckRegion& Land, FSurface (&Out)[Count]);

	/** Adds a bent sheet of quads, Point(0..NU, 0..NV), lit from the side its winding faces */
	inline void Sheet(FSurface& S, int32 NU, int32 NV, double Facet, TFunctionRef<FVector(int32, int32)> Point)
	{
		TArray<FVector> P;
		for (int32 U = 0; U <= NU; ++U) for (int32 V = 0; V <= NV; ++V) P.Add(Point(U, V));
		auto At = [&](int32 U, int32 V)
		{
			const FVector DU = P[FMath::Min(U + 1, NU) * (NV + 1) + V] - P[FMath::Max(U - 1, 0) * (NV + 1) + V];
			const FVector DV = P[U * (NV + 1) + FMath::Min(V + 1, NV)] - P[U * (NV + 1) + FMath::Max(V - 1, 0)];
			return FCorner{P[U * (NV + 1) + V], (DU ^ DV).GetSafeNormal(), 0., 0.};
		};
		for (int32 U = 0; U < NU; ++U)
		{
			for (int32 V = 0; V < NV; ++V)
			{
				const FCorner A = At(U, V), B = At(U + 1, V), C = At(U + 1, V + 1), D = At(U, V + 1);
				S.Triangle(A, B, C, Facet);
				S.Triangle(A, C, D, Facet);
			}
		}
	}
}
