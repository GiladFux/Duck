#pragma once

#include "CoreMinimal.h"
#include "Stage/DuckRegion.h"

class ADuckWorldBuilder;
class UInstancedStaticMeshComponent;

/**
 * Tools for whoever puts scenery on the land: knows the ground, what is taken, and where nothing may stand.
 * DressRegion (DuckRegionDressing.cpp) sets it up and does gates, lamps and landmarks. DuckScenery::Dress* then fill
 * the places, one by one, each from its own stream.
 */
namespace DuckDressing
{
	/** One kind of scenery. Instances are collected first and handed over together. */
	struct FKind
	{
		UInstancedStaticMeshComponent* Mesh = nullptr;
		TArray<FTransform> At;

		void Add(const FVector& P, const FRotator& R, const FVector& Scale) { if (Mesh) At.Emplace(R, P, Scale); }
		void Add(const FVector& P, double Yaw, double Scale) { Add(P, FRotator(0., Yaw, 0.), FVector(Scale)); }
		void Flush();
	};

	/** Keeps scenery from growing through other scenery */
	struct FRoom
	{
		static constexpr double Cell = 900.;
		TMap<FIntPoint, TArray<FVector>> Taken;

		static FIntPoint Key(const FVector2D& XY) { return FIntPoint(FMath::FloorToInt32(XY.X / Cell), FMath::FloorToInt32(XY.Y / Cell)); }
		void Take(const FVector2D& XY, double R) { Taken.FindOrAdd(Key(XY)).Emplace(XY.X, XY.Y, R); }
		bool IsFree(const FVector2D& XY, double R) const;
		bool Claim(const FVector2D& XY, double R)
		{
			if (!IsFree(XY, R)) return false;
			Take(XY, R);
			return true;
		}
	};

	struct FSpot
	{
		FVector P, N;
		double Margin;	// inside open country above zero, up a wall or down a drop below
		double Road;	// distance to the middle of the closest road
		double Hub;		// and of the closest clearing
		bool bLand;		// dry
	};

	struct FDresser
	{
		ADuckWorldBuilder& Builder;
		const FDuckRegion& Land;
		const int32 Chapter, Seed;
		const bool bVisual;		// false on a dedicated server, which only needs what is solid
		FRoom Room;
		TMap<FName, TUniquePtr<FKind>> Kinds;

		FDresser(ADuckWorldBuilder& InBuilder, int32 InSeed);

		/**
		 * The kind of that name, made at the first call. Mesh is a name in /Game/Duck/Meshes. A solid kind collides with its mesh's own
		 * collision and exists on every machine, so place it by dice that every machine rolls. Never null: without a mesh it takes
		 * instances and shows nothing.
		 */
		FKind& Kind(const TCHAR* Tag, const TCHAR* Mesh, bool bSolid = true, const TCHAR* Fallback = nullptr, const TCHAR* Mat0 = nullptr, const TCHAR* Mat1 = nullptr);

		FSpot Probe(const FVector2D& XY) const;
		/** Level ground under a whole foot */
		bool IsFirm(const FVector& P, double Radius, double Tolerance) const;
		bool InTunnel(const FVector2D& XY) const;
		/** In the way of the first look of the party */
		bool InView(const FVector2D& XY, double Pad) const;
		/** The road or the ledges of a hill are within Radius */
		bool OnClimb(const FVector2D& XY, double Radius) const;
		/** Something solid with a foot this wide may stand here: dry, off roads, ways up, tunnels and the first view. Takes nothing. */
		bool MayStand(const FSpot& S, double Radius) const;
		/** Moves a foot down so that its low side does not hang in the air */
		static FVector Sink(const FVector& N, double Radius) { return FVector::UpVector * -FMath::Min(Radius * N.Size2D() / FMath::Max(N.Z, .3), Radius * 2.2); }

		struct FTunnel { FVector2D A, B; double Wide; };
		TArray<FTunnel> Tunnels;
	};
}

/** Fill one place with what belongs there. Everything random comes from Rng, in the same order on every machine. */
namespace DuckScenery
{
	void DressHighlands(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);	// stage 1
	void DressMire(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);		// stage 2
	void DressCliffs(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);		// stage 3
	void DressCaldera(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);	// stage 4
	void DressSpire(DuckDressing::FDresser& D, int32 Place, FRandomStream& Rng);		// stage 5
}
