#include "Stage/DuckDresser.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Stage/DuckWorldBuilder.h"

namespace DuckDressing
{
	void FKind::Flush()
	{
		if (Mesh && At.Num()) Mesh->AddInstances(At, false, true, false);
		At.Reset();
	}

	bool FRoom::IsFree(const FVector2D& XY, double R) const
	{
		const FIntPoint K = Key(XY);
		for (int32 Y = -2; Y <= 2; ++Y)
		{
			for (int32 X = -2; X <= 2; ++X)
			{
				const TArray<FVector>* List = Taken.Find(K + FIntPoint(X, Y));
				if (!List) continue;
				for (const FVector& T : *List) if (FVector2D::DistSquared(XY, FVector2D(T)) < FMath::Square(R + T.Z)) return false;
			}
		}
		return true;
	}

	FDresser::FDresser(ADuckWorldBuilder& InBuilder, int32 InSeed)
		: Builder(InBuilder), Land(*InBuilder.GetRegion()), Chapter(Land.Chapter), Seed(InSeed), bVisual(InBuilder.GetNetMode() != NM_DedicatedServer)
	{
		// Tunnels and arches stay open, and nothing on the hill may hang into them
		for (const FDuckRegion::FCave& Cave : Land.Caves)
		{
			FVector2D Way;
			const FVector2D A = Land.AlongLink(Cave.Link, Cave.From, Way), B = Land.AlongLink(Cave.Link, Cave.To, Way);
			Tunnels.Add({A - Way * 250., B + Way * 250., Cave.bArch ? 1250. : 2050.});
		}
	}

	FKind& FDresser::Kind(const TCHAR* Tag, const TCHAR* Mesh, bool bSolid, const TCHAR* Fallback, const TCHAR* Mat0, const TCHAR* Mat1)
	{
		if (const TUniquePtr<FKind>* Old = Kinds.Find(Tag)) return **Old;
		FKind& New = *Kinds.Add(Tag, MakeUnique<FKind>());
		if (!bSolid && !bVisual) return New;
		auto Path = [](const TCHAR* Name) { return Name ? FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), Name, Name) : FString(); };
		const FString First = Path(Mesh), Second = Path(Fallback);
		New.Mesh = Builder.CreateChapterISM(*FString::Printf(TEXT("%s_%d_%d_%s"), bSolid ? TEXT("ChISM") : TEXT("ChVista"), Chapter, Seed, Tag),
			*First, Fallback ? *Second : nullptr, bSolid, true, true, Mat0, Mat1);
		return New;
	}

	FSpot FDresser::Probe(const FVector2D& XY) const
	{
		FSpot Out;
		float Z = -1.e4f;
		Out.N = FVector::UpVector;
		Out.bLand = Land.SampleGround(XY, Z, Out.N) && Z > Land.Sea + 60.;
		Out.P = FVector(XY, Z);
		Out.Margin = Land.Sample(Land.Margin, XY);
		Out.Road = Land.Sample(Land.Road, XY);
		Out.Hub = MAX_dbl;
		for (const FVector& Hub : Land.Hubs) Out.Hub = FMath::Min(Out.Hub, FVector2D::Distance(XY, FVector2D(Hub)));
		return Out;
	}

	bool FDresser::IsFirm(const FVector& P, double Radius, double Tolerance) const
	{
		for (int32 I = 0; I < 6; ++I)
		{
			float Z = -1.e4f;
			FVector N;
			if (!Land.SampleGround(FVector2D(P) + FVector2D(Radius, 0.).GetRotated(I * 60.), Z, N) || FMath::Abs(Z - P.Z) > Tolerance) return false;
		}
		return true;
	}

	bool FDresser::InTunnel(const FVector2D& XY) const
	{
		for (const FTunnel& T : Tunnels)
		{
			if (FVector2D::DistSquared(XY, FMath::ClosestPointOnSegment2D(XY, T.A, T.B)) < T.Wide * T.Wide) return true;
		}
		return false;
	}

	bool FDresser::InView(const FVector2D& XY, double Pad) const
	{
		const FVector2D Spawn(Land.Hubs[0]), Sight(Builder.SpawnFacingRotation.Vector());
		const FVector2D From = XY - Spawn;
		const double Along = From | Sight;
		if (Along > -900. && Along < 2300. && FMath::Abs(From ^ Sight) < 620. + Pad) return true;
		if (Chapter != 1) return false;
		const FVector2D ToTree = FVector2D(Land.TreeSite) - Spawn;
		const double T = (From | ToTree) / ToTree.SizeSquared();
		return T > 0. && T < 1. && FMath::Abs(From ^ ToTree.GetSafeNormal()) < 380. + Pad + 900. * FMath::Min(T, .5);
	}

	bool FDresser::OnClimb(const FVector2D& XY, double Radius) const
	{
		for (int32 I = 0; I < 9; ++I)
		{
			const FDuckRegion::EHillPart Part = Land.HillPart(I ? XY + FVector2D(Radius, 0.).GetRotated(I * 45.) : XY);
			if (Part == FDuckRegion::EHillPart::Road || Part == FDuckRegion::EHillPart::Ledge) return true;
		}
		return false;
	}

	bool FDresser::MayStand(const FSpot& S, double Radius) const
	{
		const FVector2D XY(S.P);
		return S.bLand && S.Hub > 1250. + Radius && S.Road > (Chapter == 3 ? 500. : 620.) + Radius && !InTunnel(XY) && !InView(XY, 200. + Radius) && !OnClimb(XY, 230. + Radius);
	}
}
