#include "Stage/DuckDresser.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"

/*
 * What stands in the open country, so that no wide stretch of it is empty: boulders as tall as houses, towers of ice, basalt,
 * bones, statues. It looks for the middle of the widest gap between everything tall, puts something there, and goes on
 * with the next one. Whoever walks in the open always has something ahead, and something to run around.
 */
namespace DuckOpen
{
	using namespace DuckDressing;

	struct FBig
	{
		const TCHAR* Tag;
		const TCHAR* Mesh;
		double Low, High;		// how tall, in cm
		double Foot;			// what is solid near the ground, as a share of half its width
		int32 Few, Many;		// smaller ones around it
		double Share;			// how often, compared to the others of its stage
		const TCHAR* Fallback = nullptr;
	};

	TConstArrayView<FBig> Things(int32 Chapter)
	{
		static const FBig Highlands[] = {
			{TEXT("OpenCrag"), TEXT("SM_CragPeak"), 850., 1450., .85, 2, 4, 5.},
			{TEXT("OpenStone"), TEXT("SM_StandingStone"), 700., 1050., .9, 2, 4, 3., TEXT("SM_RuinPillar")},
			{TEXT("OpenArch"), TEXT("SM_EldenRuinsArch"), 900., 1200., .95, 0, 1, 1.},
		};
		static const FBig Mire[] = {
			{TEXT("OpenIce"), TEXT("SM_GlacierSpire"), 1000., 1700., .85, 2, 4, 4.},
			{TEXT("OpenShards"), TEXT("SM_IceShards"), 550., 850., .85, 1, 3, 3., TEXT("SM_GlacierSpire")},
			{TEXT("OpenCrag"), TEXT("SM_CragPeak"), 750., 1250., .85, 1, 3, 3.},
		};
		static const FBig Cliffs[] = {
			{TEXT("OpenCrag"), TEXT("SM_CragPeak"), 550., 850., .85, 1, 2, 4.},
			{TEXT("OpenCrystals"), TEXT("SM_MoonCrystals"), 450., 700., .85, 1, 3, 3., TEXT("SM_GlacierSpire")},
			{TEXT("OpenObelisk"), TEXT("SM_MoonObelisk"), 1000., 1400., 1., 0, 1, 2., TEXT("SM_EldenMonument")},
		};
		static const FBig Caldera[] = {
			{TEXT("OpenBasalt"), TEXT("SM_BasaltCluster"), 1100., 1900., .95, 2, 4, 5., TEXT("SM_IslandRock")},
			{TEXT("OpenCrag"), TEXT("SM_CragPeak"), 750., 1250., .85, 1, 3, 4.},
			{TEXT("OpenRibs"), TEXT("SM_BeastRibs"), 750., 1000., 1., 0, 0, 2., TEXT("SM_IslandRock")},
		};
		static const FBig Spire[] = {
			{TEXT("OpenStatue"), TEXT("SM_SpireStatue"), 950., 1300., 1.05, 0, 0, 4., TEXT("SM_BossPylon")},
			{TEXT("OpenFountain"), TEXT("SM_SpireFountain"), 330., 420., 1.05, 0, 0, 2., TEXT("SM_DuckFountain")},
			{TEXT("OpenGiant"), TEXT("SM_SanctumColossusPillar"), 1700., 2300., 1., 0, 0, 2.},
		};
		switch (Chapter)
		{
		case 1: return Highlands;
		case 2: return Mire;
		case 3: return Cliffs;
		case 4: return Caldera;
		default: return Spire;
		}
	}
}

void DuckScenery::DressOpen(DuckDressing::FDresser& D, TConstArrayView<FVector> Busy)
{
	using namespace DuckOpen;
	const FDuckRegion& Land = D.Land;
	const bool bIslands = D.Chapter == 3, bCity = D.Chapter == 5;
	const double Least = bIslands ? 800. : bCity ? 1000. : 1150.;	// nothing tall within this
	FRandomStream Rng(D.Seed ^ 0x4F50454E);

	// How far it is to the closest thing that is tall, or not ground at all
	constexpr double Step = 500.;
	constexpr int32 Half = 54, Side = 2 * Half + 1;
	auto At = [](int32 I) { return FVector2D(I % Side - Half, I / Side - Half) * Step; };
	TArray<float> Away;
	Away.Init(0.f, Side * Side);
	for (int32 I = 0; I < Away.Num(); ++I)
	{
		const FVector2D XY = At(I);
		const int32 X = I % Side, Y = I / Side;
		if (X < 1 || Y < 1 || X >= Side - 1 || Y >= Side - 1 || !Land.IsReachable(XY) || Land.HillPart(XY) != FDuckRegion::EHillPart::None) continue;
		const FSpot S = D.Probe(XY);
		if (S.bLand && S.N.Z > .8 && !D.InTunnel(XY)) Away[I] = 1.e5f;
	}
	auto Pull = [&](int32 I, int32 From, float Far) { Away[I] = FMath::Min(Away[I], Away[From] + Far); };
	constexpr float Straight = float(Step), Slant = float(Step * 1.41421356);
	for (int32 I = Side + 1; I < Away.Num() - Side - 1; ++I)
	{
		if (Away[I] <= 0.f) continue;
		Pull(I, I - 1, Straight); Pull(I, I - Side, Straight); Pull(I, I - Side - 1, Slant); Pull(I, I - Side + 1, Slant);
	}
	for (int32 I = Away.Num() - Side - 2; I > Side; --I)
	{
		if (Away[I] <= 0.f) continue;
		Pull(I, I + 1, Straight); Pull(I, I + Side, Straight); Pull(I, I + Side + 1, Slant); Pull(I, I + Side - 1, Slant);
	}

	const TConstArrayView<FBig> All = Things(D.Chapter);
	auto Stand = [&](const FBig& Big, const FVector2D& XY, double Tall, double Yaw, double Gap, double* OutFoot)
	{
		FKind& Kind = D.Kind(Big.Tag, Big.Mesh, true, Big.Fallback);
		if (!Kind.Mesh || !Kind.Mesh->GetStaticMesh()) return false;
		const FBox Box = Kind.Mesh->GetStaticMesh()->GetBoundingBox();
		const FVector Size = Box.GetSize();
		const double Scale = Tall / FMath::Max(1., Size.Z), Foot = .5 * FMath::Max(Size.X, Size.Y) * Scale * Big.Foot;
		const FSpot S = D.Probe(XY);
		if (S.N.Z < .88 || S.Margin < Foot + (bIslands ? 60. : 200.) || !D.MayStand(S, Foot) || D.InRavine(XY) || !D.IsFirm(S.P, Foot, bCity ? 40. : .3 * Foot + 40.) || !D.Room.IsFree(XY, Foot + Gap)) return false;
		for (const FVector& Point : Busy) if (FVector2D::Distance(FVector2D(Point), XY) < Foot + 420.) return false;
		// Nor up through a bridge or an island
		for (const FDuckRegion::FDeck& Deck : Land.Decks) for (int32 I = 0; I < 9; ++I)
		{
			double Floor;
			if (Deck.Covers(XY + FVector2D(I ? Foot + 120. : 0., 0.).GetRotated(I * 45.), 0., Floor) && Floor < S.P.Z + Tall + 250.) return false;
		}
		D.Room.Take(XY, Foot + .5 * Gap);
		const double Bury = bCity ? 12. : .05 * Tall + 20.;
		Kind.Add(S.P + FDresser::Sink(S.N, .6 * Foot) - FVector::UpVector * (Box.Min.Z * Scale + Bury), Yaw, Scale);
		if (OutFoot) *OutFoot = Foot;
		return true;
	};

	int32 Left = bIslands ? 14 : bCity ? 16 : 26;
	for (int32 Try = 0; Try < 700 && Left > 0; ++Try)
	{
		int32 Best = 0;
		for (int32 I = 1; I < Away.Num(); ++I) if (Away[I] > Away[Best]) Best = I;
		if (Away[Best] < Least) break;
		const double Free = Away[Best];
		const double Slide = Rng.FRand(), Turn = 360. * Rng.FRand(), Tall = Rng.FRand(), Yaw = 360. * Rng.FRand(), Lot = Rng.FRand();
		const FVector2D XY = At(Best) + (bCity ? FVector2D::ZeroVector : FVector2D(.4 * Step * Slide, 0.).GetRotated(Turn));
		Away[Best] = 0.f;
		// Woods and ruins fill up on their own
		const FDuckRegion::EPlace Around = Land.Places[Land.PlaceAt(XY)].Kind;
		if (!bIslands && !bCity && Around == FDuckRegion::EPlace::Wood) continue;
		double Sum = 0.;
		for (const FBig& Big : All) Sum += Big.Share;
		const FBig* Pick = &All.Last();
		double Run = Lot * Sum;
		for (const FBig& Big : All) if ((Run -= Big.Share) <= 0.) { Pick = &Big; break; }
		// The wider the country, the taller
		const double Grand = FMath::Clamp(.35 * Tall + .65 * (Free - Least) / 1500., 0., 1.);
		double Foot = 0.;
		if (!Stand(*Pick, XY, FMath::Lerp(Pick->Low, Pick->High, Grand), bCity ? 90. * FMath::RoundToDouble(Yaw / 90.) : Yaw, 260., &Foot)) continue;
		--Left;
		const int32 Num = Rng.RandRange(Pick->Few, Pick->Many);
		const double First = 360. * Rng.FRand();
		for (int32 I = 0; I < Num; ++I)
		{
			const double Off = Rng.FRand(), Small = Rng.FRand(), Spin = 360. * Rng.FRand();
			const FVector2D Beside = XY + FVector2D(Foot * 1.5 + 330. + 420. * Off, 0.).GetRotated(First + I * 137.5);
			Stand(*Pick, Beside, FMath::Lerp(Pick->Low, Pick->High, Grand) * FMath::Lerp(.28, .5, Small), Spin, 170., nullptr);
		}
		for (int32 I = 0; I < Away.Num(); ++I) if (Away[I] > 0.f) Away[I] = FMath::Min(Away[I], float(FVector2D::Distance(At(I), XY) - Foot));
	}
	UE_LOG(LogTemp, Display, TEXT("Open country of stage %d: %d big things"), D.Chapter, (bIslands ? 14 : bCity ? 16 : 26) - Left);
}
