#include "Stage/DuckWorldBuilder.h"
#include "ProceduralMeshComponent.h"
#include "Stage/DuckRegion.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "NiagaraComponent.h"

namespace DuckDressing
{
#define DUCK_MESH(Name) TEXT("/Game/Duck/Meshes/" Name "." Name)
#define DUCK_CAMPAIGN_MI(Name) TEXT("/Game/Duck/Materials/Campaign/" Name "." Name)

	/** One kind of scenery. Instances are collected first and handed over together. */
	struct FKind
	{
		UInstancedStaticMeshComponent* Mesh = nullptr;
		TArray<FTransform> At;

		void Add(const FVector& P, const FRotator& R, const FVector& Scale) { if (Mesh) At.Emplace(R, P, Scale); }
		void Add(const FVector& P, double Yaw, double Scale) { Add(P, FRotator(0., Yaw, 0.), FVector(Scale)); }
		void Flush()
		{
			if (Mesh && At.Num()) Mesh->AddInstances(At, false, true, false);
			At.Reset();
		}
	};

	/** Keeps scenery from growing through other scenery */
	struct FRoom
	{
		static constexpr double Cell = 900.;
		TMap<FIntPoint, TArray<FVector>> Taken;

		static FIntPoint Key(const FVector2D& XY) { return FIntPoint(FMath::FloorToInt32(XY.X / Cell), FMath::FloorToInt32(XY.Y / Cell)); }
		void Take(const FVector2D& XY, double R) { Taken.FindOrAdd(Key(XY)).Emplace(XY.X, XY.Y, R); }
		bool IsFree(const FVector2D& XY, double R) const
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
		bool Claim(const FVector2D& XY, double R)
		{
			if (!IsFree(XY, R)) return false;
			Take(XY, R);
			return true;
		}
	};

	struct FLook
	{
		const TCHAR* Cliff;
		const TCHAR* Top;
		const TCHAR* Far;
		const TCHAR* Accent;		// tall rock or stone standing on ledges and beside roads
		const TCHAR* AccentFallback;
		const TCHAR* Gate;
		const TCHAR* Lamp;
		double AccentRadius, AccentMin, AccentMax;
		FLinearColor Glow;
		FLinearColor CaveGlow;
	};
	const FLook& Look(int32 Chapter)
	{
		static const FLook Looks[] = {
			{DUCK_CAMPAIGN_MI("MI_HighlandsCrag"), DUCK_CAMPAIGN_MI("MI_HighlandsCragTop"), DUCK_CAMPAIGN_MI("MI_HighlandsCrag"),
				DUCK_MESH("SM_RuinPillar"), DUCK_MESH("SM_IslandRock"), DUCK_MESH("SM_AbbeyGate"), DUCK_MESH("SM_Votive"),
				90., 1.3, 2.5, {1.f, .38f, .095f}, {1.f, .55f, .20f}},
			{DUCK_CAMPAIGN_MI("MI_MireCliff"), DUCK_CAMPAIGN_MI("MI_MireSnow"), DUCK_CAMPAIGN_MI("MI_MireFar"),
				DUCK_MESH("SM_GlacierSpire"), DUCK_MESH("SM_IslandRock"), DUCK_MESH("SM_GlacierArch"), DUCK_MESH("SM_Votive"),
				190., .7, 1.7, {1.f, .78f, .44f}, {.30f, .80f, 1.f}},
			{DUCK_CAMPAIGN_MI("MI_MoonCliff"), DUCK_CAMPAIGN_MI("MI_MoonGround"), DUCK_CAMPAIGN_MI("MI_MoonFar"),
				DUCK_MESH("SM_MoonObelisk"), DUCK_MESH("SM_EldenMonument"), DUCK_MESH("SM_MoonArch"), DUCK_MESH("SM_MoonBridgePier"),
				130., .8, 1.8, {.68f, .48f, 1.f}, {.62f, .36f, 1.f}},
			{DUCK_CAMPAIGN_MI("MI_CalderaCliff"), DUCK_CAMPAIGN_MI("MI_CalderaAsh"), DUCK_CAMPAIGN_MI("MI_CalderaFar"),
				DUCK_MESH("SM_BasaltCluster"), DUCK_MESH("SM_IslandRock"), DUCK_MESH("SM_CalderaGate"), DUCK_MESH("SM_SanctumBrazierTower"),
				180., .7, 1.7, {1.f, .36f, .08f}, {1.f, .32f, .07f}},
			{DUCK_CAMPAIGN_MI("MI_SpireWall"), DUCK_CAMPAIGN_MI("MI_SpireFar"), DUCK_CAMPAIGN_MI("MI_SpireFar"),
				DUCK_MESH("SM_SpireButtress"), DUCK_MESH("SM_RuinPillar"), DUCK_MESH("SM_SpireGate"), DUCK_MESH("SM_SanctumBrazierTower"),
				170., .9, 1.3, {1.f, .64f, .16f}, {1.f, .58f, .16f}},
		};
		return Looks[FMath::Clamp(Chapter, 1, 5) - 1];
	}

	FQuat GroundCover(const FVector& Normal)
	{
		return FQuat::FindBetweenNormals(FVector::UpVector, (Normal + FVector::UpVector * .12).GetSafeNormal());
	}
}

void ADuckWorldBuilder::DressRegion(int32 Seed)
{
	using namespace DuckDressing;
	const FDuckRegion& Land = *Region;
	const FLook& Theme = Look(Chapter);
	const bool bWoods = Chapter <= 2, bGold = Chapter == 1, bKeep = Chapter == 5;
	const bool bVisual = GetNetMode() != NM_DedicatedServer;
	const FVector Up = FVector::UpVector;

	auto Make = [&](const TCHAR* Tag, const TCHAR* Mesh, const TCHAR* Fallback, bool bSolid, const TCHAR* Mat0 = nullptr, const TCHAR* Mat1 = nullptr)
	{
		FKind Kind;
		if (!bSolid && !bVisual) return Kind;
		Kind.Mesh = CreateChapterISM(*FString::Printf(TEXT("%s_%d_%d_%s"), bSolid ? TEXT("ChISM") : TEXT("ChVista"), Chapter, Seed, Tag),
			Mesh, Fallback, bSolid, true, true, Mat0, Mat1);
		return Kind;
	};
	// The mossy boulder belongs to the green stages. Elsewhere splinters of crag lie about.
	const bool bMoss = Chapter == 1;
	FKind Boulder = bMoss ? Make(TEXT("Boulder"), DUCK_MESH("SM_IslandRock"), nullptr, true)
		: Make(TEXT("Boulder"), DUCK_MESH("SM_CragPeak"), DUCK_MESH("SM_IslandRock"), true, Theme.Cliff, Theme.Top);
	FKind Crag = Make(TEXT("Crag"), DUCK_MESH("SM_CragPeak"), DUCK_MESH("SM_IslandRock"), true, Theme.Cliff, Theme.Top);
	FKind HighCrag = Make(TEXT("HighCrag"), DUCK_MESH("SM_CragPeak"), DUCK_MESH("SM_IslandRock"), true, Theme.Cliff, Theme.Top);
	// Crags are broken from the walls beside them
	for (FKind* Kind : {&Boulder, &Crag, &HighCrag})
	{
		if (!bMoss && bVisual && Kind->Mesh && CaveMesh && CaveMesh->GetMaterial(0)) Kind->Mesh->SetMaterial(0, CaveMesh->GetMaterial(0));
	}
	FKind Accent = Make(TEXT("Accent"), Theme.Accent, Theme.AccentFallback, true);
	FKind HighAccent = Make(TEXT("HighAccent"), Theme.Accent, Theme.AccentFallback, true);
	FKind Lamp = Make(TEXT("Lamp"), Theme.Lamp, DUCK_MESH("SM_Votive"), true);
	FKind Gate = Make(TEXT("Arch"), Theme.Gate, DUCK_MESH("SM_AbbeyGate"), true);
	FKind Monument;
	Monument.Mesh = MonumentsISM;
	FKind Tower, Colossus, Root;
	if (bGold) Tower.Mesh = WatchtowersISM;
	if (bKeep) Colossus = Make(TEXT("Colossus"), DUCK_MESH("SM_SanctumColossusPillar"), DUCK_MESH("SM_RuinPillar"), true);
	if (Chapter == 3 || Chapter == 4) Root = Make(TEXT("Root"), DUCK_MESH("SM_SanctumGnarledRoot"), nullptr, true);
	FKind Vent;
	if (Chapter == 4) Vent = Make(TEXT("Vent"), DUCK_MESH("SM_VolcanicVent"), nullptr, true);
	// Something huge for the open country
	FKind Ring, Giant;
	double GiantFoot = 0., GiantMin = 1., GiantMax = 1., RingTurn = 0.;
	if (bGold) Ring = Make(TEXT("Ring"), DUCK_MESH("SM_GreatRing"), nullptr, true, Theme.Cliff, Theme.Top);
	if (Chapter == 2) { Giant = Make(TEXT("Giant"), DUCK_MESH("SM_GlacierSpire"), nullptr, true); GiantFoot = 190.; GiantMin = 2.4; GiantMax = 3.6; }
	if (Chapter == 3) { Giant = Make(TEXT("Giant"), DUCK_MESH("SM_SanctumEclipseMonolith"), nullptr, true); GiantFoot = 260.; GiantMin = .9; GiantMax = 1.4; }
	if (Chapter == 4) { Giant = Make(TEXT("Giant"), DUCK_MESH("SM_BasaltCluster"), nullptr, true); GiantFoot = 180.; GiantMin = 2.6; GiantMax = 4.6; }
	if (bKeep) { Giant = Make(TEXT("Giant"), DUCK_MESH("SM_SanctumColossusPillar"), nullptr, true); GiantFoot = 230.; GiantMin = 1.2; GiantMax = 1.7; }
	if (Ring.Mesh)
	{
		const FVector Size = Ring.Mesh->GetStaticMesh()->GetBoundingBox().GetSize();
		if (Size.X > Size.Y) RingTurn = 90.;
	}
	FKind Tree, Maple, HighTree, HighMaple, Leaves;
	if (bWoods)
	{
		Tree.Mesh = TreesISM;
		HighTree = Make(TEXT("HighTree"), bGold ? DUCK_MESH("SM_BlackPine") : DUCK_MESH("SM_SnowPine"), nullptr, true);
	}
	if (bGold)
	{
		Maple.Mesh = GoldenTreesISM;
		HighMaple = Make(TEXT("HighMaple"), DUCK_MESH("SM_AmberMaple"), nullptr, true);
		Leaves.Mesh = FallingLeaves;
	}
	for (FKind* Kind : {&HighTree, &HighMaple})
	{
		if (Kind->Mesh) Kind->Mesh->SetWorldPositionOffsetDisableDistance(6000);
	}

	double GateTurn = 0.;
	if (Gate.Mesh)
	{
		const FVector Size = Gate.Mesh->GetStaticMesh()->GetBoundingBox().GetSize();
		if (Size.X > Size.Y) GateTurn = 90.;
	}

	FRandomStream Rng(Seed ^ 0x44524553);
	FRoom Room;
	auto Spin = [&Rng]() { return double(Rng.FRandRange(0.f, 360.f)); };
	auto Pick = [&Rng](double A, double B) { return FMath::Lerp(A, B, double(Rng.FRand())); };

	// Deep enough that the downhill side of a foot this wide does not hang in the air
	auto Sink = [](const FVector& N, double Radius) { return FVector::UpVector * -FMath::Min(Radius * N.Size2D() / FMath::Max(N.Z, .3), Radius * 2.2); };
	auto PutRock = [&](const FVector& P, const FVector& N, double Size, double Yaw, double Lean)
	{
		if (bMoss) Boulder.Add(P + Sink(N, 95. * Size) - Up * 22. * Size, FRotator(Lean, Yaw, -Lean), FVector(Size, Size * (.9 + .02 * Lean), Size * (1. + .03 * Lean)));
		else Boulder.Add(P + Sink(N, 90. * Size) - Up * 40. * Size, FRotator(Lean * 5., Yaw, Lean * 4.), FVector(.24, .24, .16) * Size);
	};
	auto PutCrag = [&](FKind& Kind, const FVector& P, const FVector& N, double Wide, double Tall, double Yaw, double Lean)
	{
		Kind.Add(P + Sink(N, 430. * Wide) - Up * 70. * Wide, FRotator(Lean, Yaw, Lean * .5), FVector(Wide, Wide * .9, Tall));
	};

	struct FSpot { FVector P, N; double Margin, Road, Hub; bool bLand; };
	auto Probe = [&](const FVector2D& XY)
	{
		FSpot Out;
		float Z = -1.e4f;
		Out.bLand = Land.SampleGround(XY, Z, Out.N) && Z > Land.Sea + 60.;
		Out.P = FVector(XY, Z);
		Out.Margin = Land.Sample(Land.Margin, XY);
		Out.Road = Land.Sample(Land.Road, XY);
		Out.Hub = MAX_dbl;
		for (const FVector& Hub : Districts) Out.Hub = FMath::Min(Out.Hub, FVector2D::Distance(XY, FVector2D(Hub)));
		return Out;
	};

	// Pillars, lamps and gates need level ground under the whole foot
	auto IsFirm = [&](const FVector& P, double Radius, double Tolerance)
	{
		for (int32 I = 0; I < 6; ++I)
		{
			float Z = -1.e4f;
			FVector N;
			if (!Land.SampleGround(FVector2D(P) + FVector2D(Radius, 0.).GetRotated(I * 60.), Z, N) || FMath::Abs(Z - P.Z) > Tolerance) return false;
		}
		return true;
	};

	// Tunnels and arches stay open, and nothing on the hill may hang into them
	struct FTunnel { FVector2D A, B; double Wide; };
	TArray<FTunnel> Tunnels;
	for (const FDuckRegion::FCave& Cave : Land.Caves)
	{
		FVector2D Way;
		const FVector2D A = Land.AlongLink(Cave.Link, Cave.From, Way), B = Land.AlongLink(Cave.Link, Cave.To, Way);
		Tunnels.Add({A - Way * 250., B + Way * 250., Cave.bArch ? 1250. : 2050.});
	}
	auto InTunnel = [&](const FVector2D& XY)
	{
		for (const FTunnel& T : Tunnels)
		{
			if (FVector2D::DistSquared(XY, FMath::ClosestPointOnSegment2D(XY, T.A, T.B)) < T.Wide * T.Wide) return true;
		}
		return false;
	};

	const FVector2D SpawnXY(Districts[0]);
	const FVector2D Sight(SpawnFacingRotation.Vector());
	auto InView = [&](const FVector2D& XY, double Pad)
	{
		const FVector2D From = XY - SpawnXY;
		const double Along = From | Sight;
		if (Along > -900. && Along < 2300. && FMath::Abs(From ^ Sight) < 620. + Pad) return true;
		if (!bGold) return false;
		const FVector2D ToTree = FVector2D(GreatTreeLocation) - SpawnXY;
		const double T = (From | ToTree) / ToTree.SizeSquared();
		return T > 0. && T < 1. && FMath::Abs(From ^ ToTree.GetSafeNormal()) < 380. + Pad + 900. * FMath::Min(T, .5);
	};

	/** The road or the ledges of a hill are within Radius */
	auto OnClimb = [&](const FVector2D& XY, double Radius)
	{
		for (int32 I = 0; I < 9; ++I)
		{
			const FDuckRegion::EHillPart Part = Land.HillPart(I ? XY + FVector2D(Radius, 0.).GetRotated(I * 45.) : XY);
			if (Part == FDuckRegion::EHillPart::Road || Part == FDuckRegion::EHillPart::Ledge) return true;
		}
		return false;
	};

	// Rewards, flights and floors above need their room before anything grows
	TArray<FVector> Busy;	// on the islands
	for (const FDuckRegion::FPerch& Perch : Land.Perches)
	{
		if (Perch.Deck == INDEX_NONE) Room.Take(FVector2D(Perch.At), 420.);
		else Busy.Add(Perch.At);
	}
	for (const FDuckJumpPad& Pad : Land.Pads)
	{
		Busy.Add(Pad.From);
		Busy.Add(Pad.To);
		Room.Take(FVector2D(Pad.From), 420.);
		Room.Take(FVector2D(Pad.To), 420.);
		const double Seconds = Pad.GetSeconds();
		for (int32 I = 1; I < 40; ++I)
		{
			const FVector At = Pad.Along(Seconds * I / 40.);
			if (At.Z - Land.Sample(Land.Height, FVector2D(At)) < 1700.) Room.Take(FVector2D(At), 260.);
		}
	}
	for (const FDuckRegion::FDeck& Deck : Land.Decks)
	{
		if (Deck.IsRound())
		{
			const double Clear = Deck.A.Z - Land.Sample(Land.Height, FVector2D(Deck.A));
			Room.Take(FVector2D(Deck.A), Clear < 1900. ? Deck.Half * 1.1 + 120. : Deck.Foot + 350.);
			continue;
		}
		Busy.Add(Deck.A);
		Busy.Add(Deck.B);
		const int32 Steps = FMath::CeilToInt32(FVector::Dist2D(Deck.A, Deck.B) / 300.);
		for (int32 I = 0; I <= Steps; ++I)
		{
			const double T = double(I) / Steps;
			const FVector2D XY(FMath::Lerp(Deck.A, Deck.B, T));
			if (Deck.HeightAt(T) - Land.Sample(Land.Height, XY) < 1900.) Room.Take(XY, Deck.Half + (I && I < Steps ? 200. : 420.));
		}
	}

	if (bGold)
	{
		GreatTreeLocation = Land.TreeSite - Up * 120.;
		GreatTreeMesh->SetWorldLocation(GreatTreeLocation);
		GreatTreeLight->SetWorldLocation(GreatTreeLocation + Up * 1550.);
		GreatTreeMotes->SetWorldLocation(GreatTreeLocation + Up * 1650.);
		Room.Take(FVector2D(GreatTreeLocation), 1000.);
	}

	// --- The first clearing: a gate with two lights ---
	{
		const FSpot Site = Probe(FVector2D(SpawnArchLocation));
		SpawnArchLocation = Site.P;
		Gate.Add(Site.P - Up * 18., SpawnFacingRotation.Yaw + GateTurn, 1.08);
		Room.Take(FVector2D(Site.P), 620.);
		const FVector Side = Up ^ FVector(Sight, 0.);
		for (int32 I = 0; I < GateLights.Num(); ++I)
		{
			const double Hand = I ? 1. : -1.;
			const FSpot At = Probe(FVector2D(SpawnArchLocation + Side * (470. * Hand)) - Sight * 245.);
			Lamp.Add(At.P - Up * 9., SpawnFacingRotation.Yaw - 15. * Hand, bWoods ? 1.05 : .9);
			GateLights[I]->SetVisibility(true);
			GateLights[I]->SetLightColor(Theme.Glow);
			GateLights[I]->SetIntensity(bGold ? 3900.f : 7600.f);
			GateLights[I]->SetAttenuationRadius(bGold ? 640.f : 1200.f);
			GateLights[I]->SetWorldLocation(At.P + Up * (bGold ? 211. : 255.));
		}
	}

	// --- Tunnels: lamps, a few lights, stone teeth and a pair of guardian rocks at each mouth ---
	int32 LightIndex = 0;
	for (const FDuckRegion::FCave& Cave : Land.Caves)
	{
		FVector2D Way;
		Land.AlongLink(Cave.Link, 0., Way);
		const FVector2D Right(-Way.Y, Way.X);
		const double Yaw = FVector(Way, 0.).Rotation().Yaw;
		auto At = [&](double S, double V) { return Probe(Land.AlongLink(Cave.Link, S, Way) + Right * V); };
		for (double Side : {-1., 1.})
		{
			for (const double S : {Cave.From - 330., Cave.To + 330.})
			{
				// Just inside the foot of the wall, wherever that is
				for (double V = 1250.; V >= Cave.HalfWidth - 20.; V -= 60.)
				{
					const FSpot Foot = At(S, Side * V);
					if (!Foot.bLand || Foot.Margin < (bKeep ? 190. : 60.)) continue;
					if (bKeep) { if (IsFirm(Foot.P, 150., 60.)) Accent.Add(Foot.P - Up * 40., Yaw - 90. * Side, 1.05); }
					else
					{
						const double Wide = Pick(.28, .40);
						const double Tall = Pick(.24, .5);
						const double Turn = Spin();
						PutCrag(Crag, Foot.P, Foot.N, Wide, Tall, Turn, Pick(-5., 5.));
					}
					Room.Take(FVector2D(Foot.P), 380.);
					break;
				}
			}
		}
		if (Cave.bArch) continue;
		const double Length = Cave.To - Cave.From;
		const int32 Lights = FMath::Clamp(FMath::RoundToInt32(Length / 850.), 2, 4);
		for (int32 I = 0; I < Lights; ++I)
		{
			const double S = Cave.From + Length * (I + .5) / Lights;
			const double Side = I % 2 ? 1. : -1.;
			const FSpot Foot = At(S, Side * (Cave.HalfWidth - 70.));
			Lamp.Add(Foot.P - Up * 10., Yaw - 90. * Side, bWoods ? 1.1 : bKeep ? .8 : .85);
			if (Chapter == 2 || Chapter == 3)
			{
				Accent.Add(At(S + 260., -Side * (Cave.HalfWidth + 60.)).P - Up * 40., FRotator(9. * Side, Yaw, 9. * Side), FVector(.42, .42, .34));
			}
			AddChapterPointLight(*FString::Printf(TEXT("CaveLight_%d_%d_%d"), Chapter, Seed, LightIndex++),
				At(S, Side * (Cave.HalfWidth - 260.)).P + Up * 430., Theme.CaveGlow, bGold ? 42000.f : 52000.f, 2300.f);
		}
		if (!bKeep)
		{
			// Hanging teeth stay well above anyone's head
			const int32 Teeth = FMath::RoundToInt32(Length / 260.);
			for (int32 I = 0; I < Teeth; ++I)
			{
				const double S = Pick(Cave.From + 200., Cave.To - 200.);
				const double V = Pick(-.72, .72) * Cave.HalfWidth;
				const double Size = Pick(.10, .19);
				const double Roof = Cave.Height * FMath::Sqrt(1. - FMath::Square(V / (Cave.HalfWidth + 560.))) + 60.;
				const double Turn = Spin();
				HighCrag.Add(At(S, V).P + Up * Roof, FRotator(180., Turn, 0.), FVector(Size, Size, Size * Pick(1., 1.5)));
			}
		}
	}

	// --- Landmarks. Any clearing may get one: they say nothing about the rift. ---
	for (int32 D = 1; D < Districts.Num(); ++D)
	{
		const int32 Kind = Rng.RandRange(0, 9);
		const double First = Spin();
		const double Wide = Land.HubRadius[D];
		const FVector2D Hub(Districts[D]);
		// The rift stands alone, and so do half of the other clearings
		if (Kind >= 5 || D == Districts.Num() - 1) continue;
		for (int32 Try = 0; Try < 14; ++Try)
		{
			const double Angle = First + Try * 25.7;
			const FVector2D Out = FVector2D(1., 0.).GetRotated(Angle);
			const FSpot Site = Probe(Hub + Out * (Wide * .72));
			if (!Site.bLand || Land.HillPart(FVector2D(Site.P)) != FDuckRegion::EHillPart::None || Site.Road < 1050. || Site.N.Z < .9 || Site.Margin < 180. || !Room.IsFree(FVector2D(Site.P), 650.)) continue;
			const FVector2D Side = Out.GetRotated(90.);
			const double Face = Angle + 180.;
			Room.Take(FVector2D(Site.P), 520.);
			if (!IsFirm(Site.P, 380., 120.)) continue;
			if (Kind == 0 && Tower.Mesh) Tower.Add(Site.P - Up * 40., Face, Pick(1.2, 1.9));
			else if (Kind == 0 && Colossus.Mesh) Colossus.Add(Site.P - Up * 30., Face, Pick(.8, 1.1));
			else if (Kind == 1) Gate.Add(Site.P - Up * 45., Face + GateTurn, Pick(1.1, 1.4));
			else Monument.Add(Site.P - Up * 20., Face, Pick(1.1, 1.6));
			for (double Hand : {-1., 1.})
			{
				for (int32 I = 0; I < 3; ++I)
				{
					const FSpot Foot = Probe(FVector2D(Site.P) + Side * Hand * (560. + 270. * I) - Out * (130. * I * I));
					if (!Foot.bLand || Foot.Road < 620. || !IsFirm(Foot.P, 110., 45.) || !Room.Claim(FVector2D(Foot.P), 130.)) continue;
					if (I == 1) Lamp.Add(Foot.P - Up * 9., Face, bWoods ? 1. : .8);
					else
					{
						const double Turn = Face + Pick(-20., 20.);
						Accent.Add(Foot.P - Up * 30., Turn, Pick(Theme.AccentMin, Theme.AccentMax) * .75);
					}
				}
			}
			break;
		}
	}

	// --- Lamps along every road, so none looks like the right one ---
	for (int32 I = 0; I < Spans.Num(); ++I)
	{
		const double Length = FVector::Dist2D(Districts[Spans[I].X], Districts[Spans[I].Y]);
		FVector2D Way;
		int32 Step = Rng.RandRange(0, 1);
		for (double S = Pick(2350., 2900.); S < Length - 2300.; S += Pick(1500., 2200.), ++Step)
		{
			const FVector2D Mid = Land.AlongLink(I, S, Way);
			const FVector2D Side = FVector2D(-Way.Y, Way.X) * (Step % 2 ? 1. : -1.);
			for (const double Out : {640., 560., 780.})
			{
				const FSpot Foot = Probe(Mid + Side * Out);
				if (Foot.Margin < 70. || !IsFirm(Foot.P, 90., 50.) || Foot.Road < 520. || InTunnel(FVector2D(Foot.P)) || InView(FVector2D(Foot.P), 0.)) continue;
				if (!Room.Claim(FVector2D(Foot.P), 150.)) continue;
				Lamp.Add(Foot.P - Up * 9., FVector(-Side, 0.).Rotation().Yaw, bWoods ? .95 : .72);
				break;
			}
		}
	}

	// --- What a stage is remembered by, seen from far away ---
	if (Ring.Mesh)
	{
		// Half sunk across a road, like a gate for giants
		int32 Left = 1;
		for (int32 Try = 0; Try < 40 && Left > 0; ++Try)
		{
			const int32 I = Rng.RandRange(0, Spans.Num() - 1);
			const double Share = Pick(.36, .64);
			FVector2D Way;
			const FVector2D Mid = Land.AlongLink(I, FVector::Dist2D(Districts[Spans[I].X], Districts[Spans[I].Y]) * Share, Way);
			const FSpot Site = Probe(Mid);
			const FVector2D Side(-Way.Y, Way.X);
			if (!Site.bLand || Site.Hub < 2300. || Site.Margin < 1500. || InTunnel(Mid) || InView(Mid, 900.)) continue;
			bool bLevel = true;
			for (const double Out : {-1400., -900., 900., 1400.})
			{
				const FSpot Foot = Probe(Mid + Side * Out);
				bLevel &= Foot.bLand && FMath::Abs(Foot.P.Z - Site.P.Z) < 330. && Land.HillPart(Mid + Side * Out) == FDuckRegion::EHillPart::None && Room.IsFree(Mid + Side * Out, 300.);
			}
			if (!bLevel) continue;
			for (const double Out : {-1350., 1350.}) Room.Take(Mid + Side * Out, 520.);
			Room.Take(Mid, 700.);
			Ring.Add(Site.P - Up * 620., FVector(Way, 0.).Rotation().Yaw + RingTurn, 1.);
			--Left;
		}
	}
	if (Giant.Mesh)
	{
		int32 Left = Chapter == 4 ? 9 : Chapter == 5 ? 6 : 5;
		for (int32 Try = 0; Try < 260 && Left > 0; ++Try)
		{
			const double Angle = Spin();
			const double Out = 21000. * FMath::Sqrt(Rng.FRand());
			const double Size = Rng.FRand();
			const double Yaw = Spin();
			const FVector2D XY = FVector2D(Out, 0.).GetRotated(Angle);
			const FSpot Site = Probe(XY);
			const double Wide = GiantFoot * FMath::Lerp(GiantMin, GiantMax, Size);
			if (!Site.bLand || Site.Margin < Wide + (Chapter == 3 ? 60. : 250.) || Site.Road < Wide + 560. || Site.Hub < (Chapter == 3 ? 1150. : 1900.) || InTunnel(XY) || InView(XY, 500.)) continue;
			if (Land.HillPart(XY) != FDuckRegion::EHillPart::None || OnClimb(XY, Wide + 380.) || !IsFirm(Site.P, Wide, .5 * Wide) || !Room.Claim(XY, Wide + 260.)) continue;
			Giant.Add(Site.P - Up * (bKeep ? 30. : .3 * Wide), bKeep ? 90. * FMath::RoundToDouble(Yaw / 90.) : Yaw, FMath::Lerp(GiantMin, GiantMax, Size));
			--Left;
		}
	}

	// --- Islands: a few stones at the edge, away from bridges, landings and the reward ---
	for (const FDuckRegion::FDeck& Deck : Land.Decks)
	{
		if (Deck.Kind != FDuckRegion::EDeck::Isle || Deck.Half < 800.) continue;
		for (int32 I = 0; I < 9; ++I)
		{
			const double Angle = I * 40. + Pick(-14., 14.);
			const double Size = Rng.FRand();
			const double Yaw = Spin();
			const FVector P = Deck.A + FVector(FVector2D(Deck.Half * .82, 0.).GetRotated(Angle), 0.);
			bool bFree = Size < .75;
			for (const FVector& Point : Busy) bFree &= FVector::DistSquared2D(Point, P) > FMath::Square(560.) || FMath::Abs(Point.Z - P.Z) > 400.;
			if (!bFree) continue;
			if (I % 3 == 0) Accent.Add(P - Up * 40., Yaw, FMath::Lerp(Theme.AccentMin, Theme.AccentMax, Size) * .55);
			else PutRock(P, Up, .8 + .9 * Size, Yaw, 0.);
		}
	}

	// --- Rocks, trees and ruins over all the land ---
	const double Gap = Chapter == 5 ? 330. : 300.;
	const int32 Reach = FMath::FloorToInt32(25800. / Gap);
	const FVector2D Drift(Rng.FRandRange(0.f, 150.f), 40.);
	for (int32 IY = -Reach; IY <= Reach; ++IY)
	{
		for (int32 IX = -Reach; IX <= Reach; ++IX)
		{
			const double JX = Rng.FRandRange(-.46f, .46f);
			const double JY = Rng.FRandRange(-.46f, .46f);
			const double Roll = Rng.FRand();
			const double Size = Rng.FRand();
			const double Yaw = Spin();
			const double Lean = Rng.FRandRange(-4.f, 4.f);
			const FVector2D XY = FVector2D(IX + JX, IY + JY) * Gap;
			if (XY.SizeSquared() > FMath::Square(25800.)) continue;
			const FSpot S = Probe(XY);
			if (!S.bLand || S.Road < 480. || InTunnel(XY)) continue;
			// The islands have little ground, so what there is may be fuller
			const double Dense = Chapter == 3 ? 3.8 : 1.;
			const double Rare = Roll / Dense;
			const double Grove = FMath::PerlinNoise2D(XY / 2300. + Drift);

			if (S.Margin > -120. || S.Hub < 1500.)
			{
				// Open country: woods and stone fields with clear ground between them, and nothing on any way up
				int32 On = INDEX_NONE;
				const FDuckRegion::EHillPart Part = Land.HillPart(XY, &On);
				if (S.Hub < 1250. || S.Road < (Chapter == 3 ? 560. : 700.) || S.N.Z < .8 || InView(XY, 200.) || OnClimb(XY, 330.)) continue;
				if (Part == FDuckRegion::EHillPart::Cliff) continue;
				if (Part == FDuckRegion::EHillPart::Top)
				{
					// A crown on the back of the hill shows from below where it is
					const FDuckRegion::FHill& Hill = Land.Hills[On];
					const FVector2D Out = XY - Hill.At;
					const double Turn = FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X));
					if (bKeep || Out.Size() < Hill.Radius * .62 || Out.Size() > Hill.Radius - 130. || Roll > .5 ||
						FMath::Abs(FRotator::NormalizeAxis(Turn - Hill.Face)) < 62. || FMath::Abs(FRotator::NormalizeAxis(Turn - Hill.Road)) < 50.) continue;
					if (bWoods && Roll < .36 && Room.Claim(XY, 260.)) (bGold && Hill.Rise > 700. ? Maple : Tree).Add(S.P - Up * 16., FRotator(Lean * .5, Yaw, 0.), FVector(.95 + .45 * Size));
					else if (IsFirm(S.P, Theme.AccentRadius, 60.) && Room.Claim(XY, 380.)) Accent.Add(S.P - Up * 28., Yaw, FMath::Lerp(Theme.AccentMin, Theme.AccentMax, Size * .7));
					continue;
				}
				double Lake = MAX_dbl;
				for (const FDuckRegion::FZone& Zone : Land.Zones) if (Zone.Kind == FDuckRegion::EZone::Flat) Lake = FMath::Min(Lake, Zone.Distance(XY));
				if (Lake < 250.)
				{
					// Bare ice, with shards along the bank
					if (Lake > -700. && Roll < .05 && Room.Claim(XY, 420.)) Accent.Add(S.P - Up * 40., FRotator(Lean * 2., Yaw, Lean), FVector(FMath::Lerp(.45, 1.1, Size)));
					continue;
				}
				if (bKeep)
				{
					if (Roll < .018 && IsFirm(S.P, 260., 30.) && Room.Claim(XY, 620.)) Colossus.Add(S.P - Up * 30., 90. * FMath::RoundToDouble(Yaw / 90.), .55 + .35 * Size);
					else if (Roll < .045 && IsFirm(S.P, Theme.AccentRadius, 40.) && Room.Claim(XY, 520.)) Accent.Add(S.P - Up * 30., 90. * FMath::RoundToDouble(Yaw / 90.), .7 + .5 * Size);
					else if (Roll < .065 && Room.Claim(XY, 420.)) PutRock(S.P, S.N, .9 + .8 * Size, Yaw, Lean);
					continue;
				}
				if (Rare < .010 && S.Margin > 250. && Room.Claim(XY, 480.)) PutCrag(Crag, S.P, S.N, .34 + .26 * Size, .3 + .3 * Size, Yaw, Lean);
				else if (Rare < (Chapter == 4 ? .045 : Chapter == 3 ? .055 : .030) && Room.Claim(XY, Chapter == 3 ? 250. : 330.)) PutRock(S.P, S.N, 1. + 1.2 * Size, Yaw, Lean);
				else if (bWoods && S.N.Z > .84 && Roll < (Grove > .12 ? .36 : Grove > -.05 ? .055 : .034) && Room.Claim(XY, Grove > .12 ? 300. : 420.))
				{
					FKind& Kind = bGold && Grove < .33 ? Maple : Tree;
					Kind.Add(S.P - Up * 16., FRotator(Lean * .5, Yaw, 0.), FVector(1. + .6 * Size));
				}
				else if (Vent.Mesh && S.N.Z > .95 && Roll > .985 && Room.Claim(XY, 480.)) Vent.Add(S.P - Up * 14., Yaw, 1. + Size);
				else if (Root.Mesh && Roll > .5 && Roll < .5 + .012 * Dense && Room.Claim(XY, 420.)) Root.Add(S.P + Sink(S.N, 120.), Yaw, .32 + .3 * Size);
				else if (Roll > 1. - Dense * (bWoods ? .008 : Grove > .1 ? .07 : .025) && IsFirm(S.P, Theme.AccentRadius, 60.) && Room.Claim(XY, Theme.AccentRadius + 260.))
				{
					Accent.Add(S.P - Up * 28., Yaw, FMath::Lerp(Theme.AccentMin, Theme.AccentMax, Size));
				}
				continue;
			}
			if ((InView(XY, 420.) && S.Margin > -900.) || OnClimb(XY, 420.)) continue;
			const bool bBeside = S.Margin > -420.;	// close enough to touch

			// Ridges, ledges and spires
			if (bKeep)
			{
				if (S.N.Z > .97 && Roll < .03 && IsFirm(S.P, 330., 40.) && Room.Claim(XY, 420.))
				{
					if (Roll < .02 && Colossus.Mesh) HighAccent.Add(S.P - Up * 30., 0., 1.7 + 1.2 * Size);
					else HighAccent.Add(S.P - Up * 30., 0., 1. + .9 * Size);
				}
				continue;
			}
			if (bWoods && S.N.Z > (bGold ? .70 : .74) && Grove > -.22 && Roll < .62 && Room.Claim(XY, 205. + 90. * Size))
			{
				const bool bMaple = bGold && Grove > .19;
				FKind& Kind = bMaple ? (bBeside ? Maple : HighMaple) : (bBeside ? Tree : HighTree);
				const double Tall = 1. + .85 * Size;
				Kind.Add(S.P - Up * 16. + Sink(S.N, 42.), FRotator(Lean * .6, Yaw, 0.), FVector(Tall, Tall, Tall * (.95 + .2 * Roll)));
			}
			else if (const double Wide = .55 + 1.05 * Size; Roll > .955 && S.N.Z < .86 && S.Road > 230. + 430. * Wide && Room.Claim(XY, 620.))
			{
				// Broken crests and shoulders over the smooth height field
				FKind& Kind = bBeside ? Crag : HighCrag;
				PutCrag(Kind, S.P, S.N, Wide, Wide * Pick(.6, 1.05), Yaw, Lean * 1.5);
			}
			else if (Roll > (Chapter == 3 ? .85 : .915) && Room.Claim(XY, 330.))
			{
				if (bBeside) { if (S.N.Z > .6) PutRock(S.P, S.N, 1.3 + Size, Yaw, Lean); }
				else if (Root.Mesh && Roll > .955) Root.Add(S.P + Sink(S.N, 260.), FRotator(0., Yaw, 0.), FVector(.6 + .5 * Size));
				else if (!bGold && IsFirm(S.P, Theme.AccentRadius, Chapter == 2 ? 170. : 110.)) HighAccent.Add(S.P - Up * 60., FRotator(Lean, Yaw, 0.), FVector(FMath::Lerp(Theme.AccentMin, Theme.AccentMax, Size) * 1.5));
			}
		}
	}

	if (Leaves.Mesh && bVisual)
	{
		for (const FTransform& T : Maple.At) Leaves.At.Emplace(FQuat::Identity, T.GetLocation(), T.GetScale3D());
	}
	for (FKind* Kind : {&Boulder, &Crag, &HighCrag, &Accent, &HighAccent, &Lamp, &Gate, &Monument, &Tower, &Colossus, &Root, &Vent, &Ring, &Giant,
		&Tree, &Maple, &HighTree, &HighMaple, &Leaves}) Kind->Flush();

	if (!bVisual) return;

	// --- Meadow ---
	if (bGold)
	{
		FRandomStream Meadow(Seed ^ 0x4D454144);
		TArray<FTransform> Tufts, Flowers;
		Tufts.Reserve(24000);
		constexpr double Step = 236.;
		const int32 Num = FMath::FloorToInt32(25500. / Step);
		for (int32 Y = -Num; Y <= Num; ++Y)
		{
			for (int32 X = -Num; X <= Num; ++X)
			{
				const double JX = Meadow.FRandRange(-.45f, .45f);
				const double JY = Meadow.FRandRange(-.45f, .45f);
				const float Size = Meadow.FRand();
				const float Turn = Meadow.FRandRange(0.f, UE_TWO_PI);
				const float Roll = Meadow.FRand();
				const FVector2D XY = FVector2D(X + JX, Y + JY) * Step;
				float Z;
				FVector N;
				if (Land.Sample(Land.Margin, XY) < -1100.f || !Land.SampleGround(XY, Z, N) || Z < -180.f || N.Z < .8 || InTunnel(XY)) continue;
				const float Trail = Land.Sample(Land.Lane, XY);
				if (Trail > -40.f) continue;
				const double Growth = .56 + .30 * FMath::PerlinNoise2D(XY / 1400. + Drift);
				const double Bloom = FMath::PerlinNoise2D(XY / 1100. + FVector2D(Drift.Y, Drift.X));
				const FQuat Rot = GroundCover(N) * FQuat(Up, Turn);
				if (Bloom > .2 && Roll < .42)
				{
					const double Wide = .9 + .6 * Size;
					Flowers.Emplace(Rot, FVector(XY, Z - 7.), FVector(Wide, Wide, Wide * .75));
				}
				else
				{
					const double Wide = 1.15 + .6 * Size;
					Tufts.Emplace(Rot, FVector(XY, Z - 6.), FVector(Wide, Wide, Growth * (.8 + .45 * Roll)));
				}
			}
		}
		GrassISM->AddInstances(Tufts, false, true, false);
		WildflowersISM->AddInstances(Flowers, false, true, false);
	}

	// --- The far horizon, beyond anything that can be reached ---
	FRandomStream Vista(Seed ^ 0x56495354);
	FKind FarCrag = Make(TEXT("FarCrag"), DUCK_MESH("SM_CragPeak"), DUCK_MESH("SM_IslandRock"), false, Theme.Far, Theme.Top);
	FKind FarAccent = Make(TEXT("FarAccent"), bKeep ? DUCK_MESH("SM_SpireButtress") : Theme.Accent, Theme.AccentFallback, false);
	FKind FarColossus, FarEclipse, Floes;
	if (bKeep) FarColossus = Make(TEXT("FarColossus"), DUCK_MESH("SM_SanctumColossusPillar"), nullptr, false);
	if (Chapter == 3) FarEclipse = Make(TEXT("FarEclipse"), DUCK_MESH("SM_SanctumEclipseMonolith"), nullptr, false);
	if (Chapter == 2) Floes = Make(TEXT("Floes"), DUCK_MESH("SM_FrozenFloe"), nullptr, false);
	auto Horizon = [&](FKind& Kind, int32 Num, double Near, double Far, double Foot, double Small, double Big, double Tall)
	{
		if (!Kind.Mesh) return;
		Kind.Mesh->SetCastShadow(false);
		for (int32 I = 0; I < Num; ++I)
		{
			const double Angle = (I + Vista.FRandRange(-.4f, .4f)) * 360. / Num;
			const double R = Vista.FRandRange(float(Near), float(Far));
			const double Wide = Vista.FRandRange(float(Small), float(Big));
			const double High = Wide * Tall * Vista.FRandRange(.8f, 1.35f);
			Kind.Add(FVector(FVector2D(R, 0.).GetRotated(Angle), Foot), FRotator(0., Angle + 180., 0.), FVector(Wide, Wide, High));
		}
	};
	const double Sea = Land.Sea;
	if (!bGold) Horizon(FarCrag, 54, 32000., 46000., Sea - 700., 5.5, 10.5, 1.);
	switch (Chapter)
	{
	case 2:
		Horizon(FarAccent, 26, 30000., 38000., Sea - 300., 5., 9., 1.2);
		Horizon(Floes, 40, 27500., 33000., Sea - 25., 2.4, 6., .5);
		break;
	case 3:
		Horizon(FarAccent, 22, 30500., 38000., Sea + 200., 4., 7., 1.4);
		Horizon(FarEclipse, 6, 31000., 36000., 2600., 3., 4.2, 1.);
		break;
	case 4:
		Horizon(FarAccent, 34, 30000., 39000., Sea - 260., 5., 9., 1.25);
		break;
	case 5:
		Horizon(FarAccent, 40, 31000., 42000., Sea - 450., 5.5, 9., 1.35);
		Horizon(FarColossus, 24, 33000., 44000., Sea - 300., 4., 6.5, 1.5);
		break;
	default:
		break;
	}
	for (FKind* Kind : {&FarCrag, &FarAccent, &FarColossus, &FarEclipse, &Floes}) Kind->Flush();
#undef DUCK_MESH
#undef DUCK_CAMPAIGN_MI
}
