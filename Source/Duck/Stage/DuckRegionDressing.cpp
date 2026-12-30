#include "Stage/DuckWorldBuilder.h"
#include "ProceduralMeshComponent.h"
#include "Stage/DuckDresser.h"
#include "Stage/DuckRock.h"
#include "Stage/DuckRegion.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "NiagaraComponent.h"

namespace DuckDressing
{
#define DUCK_CAMPAIGN_MI(Name) TEXT("/Game/Duck/Materials/Campaign/" Name "." Name)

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
				TEXT("SM_RuinPillar"), TEXT("SM_IslandRock"), TEXT("SM_AbbeyGate"), TEXT("SM_Votive"),
				90., 1.3, 2.5, {1.f, .38f, .095f}, {1.f, .55f, .20f}},
			{DUCK_CAMPAIGN_MI("MI_MireCliff"), DUCK_CAMPAIGN_MI("MI_MireSnow"), DUCK_CAMPAIGN_MI("MI_MireFar"),
				TEXT("SM_GlacierSpire"), TEXT("SM_IslandRock"), TEXT("SM_GlacierArch"), TEXT("SM_Votive"),
				190., .7, 1.7, {1.f, .78f, .44f}, {.30f, .80f, 1.f}},
			{DUCK_CAMPAIGN_MI("MI_MoonCliff"), DUCK_CAMPAIGN_MI("MI_MoonGround"), DUCK_CAMPAIGN_MI("MI_MoonFar"),
				TEXT("SM_MoonObelisk"), TEXT("SM_EldenMonument"), TEXT("SM_MoonArch"), TEXT("SM_MoonBridgePier"),
				130., .8, 1.8, {.68f, .48f, 1.f}, {.62f, .36f, 1.f}},
			{DUCK_CAMPAIGN_MI("MI_CalderaCliff"), DUCK_CAMPAIGN_MI("MI_CalderaAsh"), DUCK_CAMPAIGN_MI("MI_CalderaFar"),
				TEXT("SM_BasaltCluster"), TEXT("SM_IslandRock"), TEXT("SM_CalderaGate"), TEXT("SM_SanctumBrazierTower"),
				180., .7, 1.7, {1.f, .36f, .08f}, {1.f, .32f, .07f}},
			{DUCK_CAMPAIGN_MI("MI_SpireWall"), DUCK_CAMPAIGN_MI("MI_SpireFar"), DUCK_CAMPAIGN_MI("MI_SpireFar"),
				TEXT("SM_SpireButtress"), TEXT("SM_RuinPillar"), TEXT("SM_SpireGate"), TEXT("SM_SanctumBrazierTower"),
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
	FDresser Dresser(*this, Seed);
	FRoom& Room = Dresser.Room;
	const FLook& Theme = Look(Chapter);
	const bool bWoods = Chapter <= 2, bGold = Chapter == 1, bKeep = Chapter == 5;
	const bool bVisual = GetNetMode() != NM_DedicatedServer;
	const FVector Up = FVector::UpVector;
	using EPlace = FDuckRegion::EPlace;

	FKind& None = Dresser.Adopt(TEXT("None"), nullptr);
	FKind& Boulder = Dresser.Kind(TEXT("Boulder"), TEXT("SM_CragPeak"), true, TEXT("SM_IslandRock"), Theme.Cliff, Theme.Top);
	FKind& Crag = Dresser.Kind(TEXT("Crag"), TEXT("SM_CragPeak"), true, TEXT("SM_IslandRock"), Theme.Cliff, Theme.Top);
	FKind& Crumb = Dresser.Kind(TEXT("Crumb"), TEXT("SM_IslandRock"), false, nullptr, Theme.Cliff, Theme.Top);
	FKind& HighCrag = Dresser.Kind(TEXT("HighCrag"), TEXT("SM_CragPeak"), true, TEXT("SM_IslandRock"), Theme.Cliff, Theme.Top);
	// Crags are broken from the walls beside them, so all but their tops is that rock
	for (FKind* Kind : {&Boulder, &Crag, &Crumb, &HighCrag})
	{
		if (!bVisual || !Kind->Mesh || !CaveMesh || !CaveMesh->GetMaterial(0)) continue;
		for (int32 Slot = 0; Slot < Kind->Mesh->GetNumMaterials(); ++Slot)
		{
			const UMaterialInterface* Old = Kind->Mesh->GetMaterial(Slot);
			if (Old && FString(Theme.Cliff).EndsWith(TEXT(".") + Old->GetName())) Kind->Mesh->SetMaterial(Slot, CaveMesh->GetMaterial(0));
		}
	}
	FKind& Accent = Dresser.Kind(TEXT("Accent"), Theme.Accent, true, Theme.AccentFallback);
	FKind& HighAccent = Dresser.Kind(TEXT("HighAccent"), Theme.Accent, true, Theme.AccentFallback);
	FKind& Lamp = Dresser.Kind(TEXT("Lamp"), Theme.Lamp, true, TEXT("SM_Votive"));
	FKind& Gate = Dresser.Kind(TEXT("Gate"), Theme.Gate, true, TEXT("SM_AbbeyGate"));
	FKind& Monument = Dresser.Adopt(TEXT("Monument"), MonumentsISM);
	FKind& Tower = Dresser.Adopt(TEXT("Tower"), bGold ? WatchtowersISM.Get() : nullptr);
	FKind& Colossus = bKeep ? Dresser.Kind(TEXT("Colossus"), TEXT("SM_SanctumColossusPillar"), true, TEXT("SM_RuinPillar")) : None;
	FKind& Root = Chapter == 3 || Chapter == 4 ? Dresser.Kind(TEXT("Root"), TEXT("SM_SanctumGnarledRoot")) : None;
	// Something huge for the open country
	FKind& Ring = bGold ? Dresser.Kind(TEXT("Ring"), TEXT("SM_GreatRing"), true, nullptr, Theme.Cliff, Theme.Top) : None;
	const TCHAR* const Giants[] = {nullptr, nullptr, TEXT("SM_SanctumEclipseMonolith"), TEXT("SM_BasaltCluster"), TEXT("SM_SanctumColossusPillar")};
	FKind& Giant = Giants[Chapter - 1] ? Dresser.Kind(TEXT("Giant"), Giants[Chapter - 1]) : None;
	const double GiantFoot = Chapter == 3 ? 260. : Chapter == 4 ? 180. : 230.;
	const double GiantMin = Chapter == 3 ? .9 : Chapter == 4 ? 2.6 : 1.2, GiantMax = Chapter == 3 ? 1.4 : Chapter == 4 ? 4.6 : 1.7;
	double RingTurn = 0.;
	if (Ring.Mesh)
	{
		const FVector Size = Ring.Mesh->GetStaticMesh()->GetBoundingBox().GetSize();
		if (Size.X > Size.Y) RingTurn = 90.;
	}
	FKind& Tree = Dresser.Adopt(TEXT("Tree"), bWoods ? TreesISM.Get() : nullptr);
	FKind& HighTree = bWoods ? Dresser.Kind(TEXT("HighTree"), bGold ? TEXT("SM_BlackPine") : TEXT("SM_SnowPine")) : None;
	FKind& Maple = Dresser.Adopt(TEXT("Maple"), bGold ? GoldenTreesISM.Get() : nullptr);
	FKind& HighMaple = bGold ? Dresser.Kind(TEXT("HighMaple"), TEXT("SM_AmberMaple")) : None;
	FKind& Leaves = Dresser.Adopt(TEXT("Leaves"), bGold ? FallingLeaves.Get() : nullptr);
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
	auto Spin = [&Rng]() { return double(Rng.FRandRange(0.f, 360.f)); };
	auto Pick = [&Rng](double A, double B) { return FMath::Lerp(A, B, double(Rng.FRand())); };

	// Deep enough that the downhill side of a foot this wide does not hang in the air
	auto Sink = [](const FVector& N, double Radius) { return FDresser::Sink(N, Radius); };
	auto PutCrag = [&](FKind& Kind, const FVector& P, const FVector& N, double Wide, double Tall, double Yaw, double Lean)
	{
		Kind.Add(P + Sink(N, 430. * Wide) - Up * 70. * Wide, FRotator(Lean, Yaw, Lean * .5), FVector(Wide, Wide * .9, Tall));
	};

	auto Probe = [&](const FVector2D& XY) { return Dresser.Probe(XY); };
	auto IsFirm = [&](const FVector& P, double Radius, double Tolerance) { return Dresser.IsFirm(P, Radius, Tolerance); };
	auto InTunnel = [&](const FVector2D& XY) { return Dresser.InTunnel(XY); };
	auto InView = [&](const FVector2D& XY, double Pad) { return Dresser.InView(XY, Pad); };
	auto OnClimb = [&](const FVector2D& XY, double Radius) { return Dresser.OnClimb(XY, Radius); };
	const FVector2D Sight(SpawnFacingRotation.Vector());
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
			// Beside a cliff it is the upper edge that counts
			double Floor = Land.Sample(Land.Height, FVector2D(At));
			for (int32 Turn = 0; Turn < 8; ++Turn) Floor = FMath::Max(Floor, double(Land.Sample(Land.Height, FVector2D(At) + FVector2D(500., 0.).GetRotated(Turn * 45.))));
			if (At.Z - Floor < (!Land.Rock ? 1700. : Chapter == 5 ? 5000. : 2800.)) Room.Take(FVector2D(At), 340.);	// crowns are wider than trunks
		}
	}
	// Where a narrow arch leaves the ground, growth and rocks close in on both sides of it
	for (int32 I = 0; I < Land.Decks.Num() && bWoods; ++I)
	{
		const FDuckRegion::FDeck& Deck = Land.Decks[I];
		if (Deck.Kind != FDuckRegion::EDeck::Arch || Deck.Half >= 280.) continue;
		FKind& Bush = Dresser.Kind(TEXT("Bush"), bGold ? TEXT("SM_BerryBush") : TEXT("SM_SnowBush"));
		FKind& Fern = bGold ? Dresser.Kind(TEXT("Fern"), TEXT("SM_FernClump"), false) : None;
		for (const bool bFar : {false, true})
		{
			const FVector End = bFar ? Deck.B : Deck.A;
			const FVector2D Back = FVector2D(bFar ? Deck.B - Deck.A : Deck.A - Deck.B).GetSafeNormal();	// away from the arch
			const int32 Leafy = Rng.RandRange(0, 1);
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FVector2D Out = Back.GetRotated(Side ? 90. : -90.);
				const double Size = Rng.FRand(), Yaw = Spin(), Along = Pick(40., 200.);
				const bool bTree = Side == Leafy;
				const double Foot = bTree ? 48. * (.9 + .5 * Size) : 115. * (.7 + .5 * Size);
				// As close to the arch as the ground allows
				for (double Off = Deck.Half + 90. + Foot; Off < Deck.Half + 420.; Off += 60.)
				{
					const FVector2D XY = FVector2D(End) + Back * Along + Out * Off;
					const FSpot At = Probe(XY);
					if (At.N.Z < .78 || FMath::Abs(At.P.Z - End.Z) > 260. || !Dresser.MayStand(At, Foot) || !IsFirm(At.P, Foot, 60.) || !Room.IsFree(XY, Foot + 60.)) continue;
					bool bFree = true;
					for (const FVector& Point : Busy) bFree &= FVector2D::Distance(FVector2D(Point), XY) > Foot + 260.;
					for (int32 K = 0; K < Land.Decks.Num(); ++K)
					{
						const FDuckRegion::FDeck& Other = Land.Decks[K];
						double Floor;
						if (K != I) bFree &= !Other.Covers(XY, -200., Floor) && FVector2D::Distance(FVector2D(Other.A), XY) > Foot + 260. && FVector2D::Distance(FVector2D(Other.B), XY) > Foot + 260.;
					}
					if (!bFree) continue;
					if (bTree) Tree.Add(At.P - Up * 18., Yaw, .9 + .5 * Size);
					else Dresser.AddRock(At.P, At.N, .7 + .5 * Size, Yaw, 0.);
					// A bush leans on it, on the side away from the arch
					const FSpot Beside = Probe(XY + Out * (Foot + 80.) + Back * 40.);
					if (Beside.N.Z > .78 && Dresser.MayStand(Beside, 100.) && IsFirm(Beside.P, 80., 60.) && Room.IsFree(FVector2D(Beside.P), 160.))
					{
						Bush.Add(Beside.P - Up * 8., Yaw + 70., 1. + .25 * Size);
						Room.Take(FVector2D(Beside.P), 240.);
					}
					for (int32 K = 0; K < 4; ++K) Dresser.Strew(Fern, XY + Back.GetRotated(Yaw + K * 90.) * (Foot + 120.), Yaw + 50. * K, 1. + .3 * Size);
					Room.Take(XY, Foot + 140.);
					break;
				}
			}
		}
	}
	for (const FDuckRegion::FDeck& Deck : Land.Decks)
	{
		if (Deck.IsRound())
		{
			double Clear = Deck.A.Z - Land.Sample(Land.Height, FVector2D(Deck.A));
			for (int32 I = 0; I < 8; ++I) Clear = FMath::Min(Clear, Deck.A.Z - Land.Sample(Land.Height, FVector2D(Deck.A) + FVector2D(Deck.Half, 0.).GetRotated(I * 45.)));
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
		// The widest gap between its roots, 240 degrees round, looks at the place for a chest behind it
		const FDuckRegion::FHill* Hill = Land.Hills.FindByPredicate([](const FDuckRegion::FHill& H) { return H.bTree; });
		GreatTreeMesh->SetWorldLocationAndRotation(GreatTreeLocation, FRotator(0., Hill ? Hill->Face - 60. : -24., 0.));
		if (Land.Rock)
		{
			// It grows in the hall of the mountain, slim enough for it, and its crown comes out of the roof
			double Top = GreatTreeLocation.Z;
			for (int32 I = 0; I < 48; ++I) Top = FMath::Max(Top, double(Land.Sample(Land.Height, FVector2D(GreatTreeLocation) + FVector2D(I < 24 ? 3000. : 4000., 0.).GetRotated(15. * I))));
			GreatTreeMesh->SetWorldScale3D(FVector(1., 1., FMath::Clamp((Top - GreatTreeLocation.Z + 500.) / 3300., 1.25, 2.)));
		}
		else GreatTreeMesh->SetWorldScale3D(FVector(1.55, 1.55, 1.6));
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

	if (Land.Rock) DressGiants(Dresser, Busy);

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
					if (!Foot.bLand || Foot.Margin < (bKeep ? 190. : 60.) || (!bKeep && (Foot.Road < 640. || OnClimb(FVector2D(Foot.P), 420.)))) continue;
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

	// The caves through the blocks have lamps along both walls
	for (const FDuckRegion::FRavine& Pass : Land.Ravines)
	{
		if (!Pass.bPass) continue;
		const double Length = Pass.Length();
		for (int32 I = 0; I < 2; ++I)
		{
			const double Along = Length * (I ? .68 : .32), Hand = I ? 1. : -1.;
			FVector2D Way;
			const FVector2D Mid = Pass.At(Along, Way), Out = Way.GetRotated(90. * Hand);
			const FSpot Foot = Probe(Mid + Out * (Pass.Width(Along, Hand) - 60.));
			Lamp.Add(Foot.P - Up * 10., FVector(Way, 0.).Rotation().Yaw - 90. * Hand, bWoods ? 1.1 : .85);
			AddChapterPointLight(*FString::Printf(TEXT("CaveLight_%d_%d_%d"), Chapter, Seed, LightIndex++), Probe(Mid + Out * 200.).P + Up * 430., Theme.CaveGlow, bGold ? 42000.f : 52000.f, 2300.f);
		}
	}

	// --- Landmarks. Any clearing may get one: they say nothing about the rift. ---
	for (int32 D = 1; D < Districts.Num(); ++D)
	{
		int32 Kind = Rng.RandRange(0, 9);
		const double First = Spin();
		const double Wide = Land.HubRadius[D];
		const FVector2D Hub(Districts[D]);
		// The rift stands alone, and so do half of the other clearings
		if (Kind >= 5 || D == Districts.Num() - 1) continue;
		// The tower belongs to those who built the ruins, the gate to open country
		const EPlace Around = Land.Places[Land.PlaceAt(Hub)].Kind;
		if (Around == EPlace::Ruin) Kind = 0;
		else if (Around != EPlace::Open) Kind = 2;
		for (int32 Try = 0; Try < 14; ++Try)
		{
			const double Angle = First + Try * 25.7;
			const FVector2D Out = FVector2D(1., 0.).GetRotated(Angle);
			const FSpot Site = Probe(Hub + Out * (Wide * .72));
			if (!Site.bLand || Land.HillPart(FVector2D(Site.P)) != FDuckRegion::EHillPart::None || Site.Road < 1050. || Site.N.Z < .9 || Site.Margin < 180. || !Room.IsFree(FVector2D(Site.P), 650.) || Dresser.OnTrail(FVector2D(Site.P), 700.)) continue;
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
					if (!Foot.bLand || Foot.Road < 620. || OnClimb(FVector2D(Foot.P), 120. + .75 * Theme.AccentRadius * Theme.AccentMax) || !IsFirm(Foot.P, 110., 45.) || Dresser.OnTrail(FVector2D(Foot.P), 400.) || !Room.Claim(FVector2D(Foot.P), I == 1 ? 130. : FMath::Max(130., .75 * Theme.AccentRadius * Theme.AccentMax))) continue;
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
	if (Land.Rock) DressRock(Dresser, Theme.CaveGlow);
	for (int32 I = 0; I < Spans.Num() && !Land.Rock; ++I)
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
			FVector2D Mid = Land.AlongLink(I, FVector::Dist2D(Districts[Spans[I].X], Districts[Spans[I].Y]) * Share, Way);
			if (Land.Rock)
			{
				const TArray<FVector>& Line = Land.Rock->Ways[Rng.RandRange(0, Land.Rock->Ways.Num() - 1)].Line;
				const int32 At = FMath::FloorToInt32(Share * Line.Num());
				if (At < 1 || Land.IsRoofed(Line[At] * 100.)) continue;
				Mid = FVector2D(Line[At] * 100.);
				Way = FVector2D(Line[At] - Line[At - 1]).GetSafeNormal();
			}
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
			const FVector2D XY = !Land.HasCoast() ? FVector2D(Out, 0.).GetRotated(Angle) : Land.PickLand(Rng, 2600.);
			const EPlace Around = Land.Places[Land.PlaceAt(XY)].Kind;
			if (Chapter == 4 && Around != EPlace::Stone && Around != EPlace::Hollow) continue;
			const FSpot Site = Probe(XY);
			const double Wide = GiantFoot * FMath::Lerp(GiantMin, GiantMax, Size);
			if (!Site.bLand || Site.Margin < Wide + (Chapter == 3 ? 60. : 250.) || Site.Road < Wide + 560. || Site.Hub < (Chapter == 3 ? 1150. : 1900.) || InTunnel(XY) || InView(XY, 500.)) continue;
			if (Land.HillPart(XY) != FDuckRegion::EHillPart::None || OnClimb(XY, Wide + 380.) || Dresser.OnTrail(XY, Wide + 260.) || !IsFirm(Site.P, Wide, .5 * Wide) || !Room.Claim(XY, Wide + 260.)) continue;
			Giant.Add(Site.P - Up * (bKeep ? 30. : .3 * Wide), bKeep ? 90. * FMath::RoundToDouble(Yaw / 90.) : Yaw, FMath::Lerp(GiantMin, GiantMax, Size));
			--Left;
		}
	}

	DuckScenery::DressOpen(Dresser, Busy);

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
			if (!bFree || Dresser.InFlight(P, 330., 700.)) continue;
			if (I % 3 == 0) Accent.Add(P - Up * 40., Yaw, FMath::Lerp(Theme.AccentMin, Theme.AccentMax, Size) * .55);
			else Dresser.AddRock(P, Up, .8 + .9 * Size, Yaw, 0.);
		}
	}

	// --- Ravines: what fell from the walls lies at their feet, damp growth between it, and the middle stays free ---
	for (const FDuckRegion::FRavine& Ravine : Land.Ravines)
	{
		FKind& Fern = bGold ? Dresser.Kind(TEXT("Fern"), TEXT("SM_FernClump"), false) : None;
		FKind& Bush = bWoods ? Dresser.Kind(TEXT("Bush"), bGold ? TEXT("SM_BerryBush") : TEXT("SM_SnowBush")) : None;
		const double Length = Ravine.Length();
		for (double S = 300.; S < Length - 300.; S += 230.)
		{
			for (const double Hand : {-1., 1.})
			{
				const double Along = S + Pick(-90., 90.), Off = Rng.FRand(), Roll = Rng.FRand(), Size = Rng.FRand(), Yaw = Spin(), Fall = Rng.FRand();
				if (Ravine.bPass || Ravine.Deep(Along) < 260.) continue;
				FVector2D Way;
				const FVector2D Mid = Ravine.At(Along, Way), Out = Way.GetRotated(90. * Hand);
				const double Wide = Ravine.Width(Along, Hand);
				// Thick in some stretches, bare in others
				const double Damp = FMath::PerlinNoise2D(Mid / 1300. + FVector2D(Hand * 3.7, .4));
				for (int32 I = 0; I < 2; ++I) if (Fall < .5 + Damp) Dresser.Strew(Fern, Mid + Out * (Wide - 60. - 330. * (I ? Off : Fall)) + Way * 130. * I, Yaw + 80. * I, .9 + .6 * Size);
				if (Roll < .3)
				{
					const double Big = .75 + 1.35 * Size * Size;
					const FSpot At = Probe(Mid + Out * (Wide + 30. - 70. * Off - 50. * Big));
					if (At.N.Z > .74 && Dresser.MayStand(At, 115. * Big) && Room.Claim(FVector2D(At.P), 115. * Big + 135.)) Dresser.AddRock(At.P, At.N, Big, Yaw, 0.);
				}
				else if (Roll < .62 && Damp > -.08 && Wide > 560.)
				{
					const bool bTree = Roll < .43;
					const FSpot At = Probe(Mid + Out * (Wide - 110. - 110. * Off));
					if (At.N.Z < .78 || !Dresser.MayStand(At, 70.) || !Room.Claim(FVector2D(At.P), 200.)) continue;
					if (bTree) Tree.Add(At.P - Up * 18., Yaw, .8 + .7 * Size);
					else Bush.Add(At.P - Up * 8., Yaw, 1. + .3 * Size);
				}
			}
		}
	}

	// --- The places: each is filled as one thing, by the recipes of its stage ---
	const double PlacesFrom = FPlatformTime::Seconds();
	for (int32 I = 0; I < Land.Places.Num(); ++I)
	{
		FRandomStream Own(Land.Places[I].Seed);
		static constexpr void (*Recipes[])(FDresser&, int32, FRandomStream&) = {&DuckScenery::DressHighlands, &DuckScenery::DressMire, &DuckScenery::DressCliffs, &DuckScenery::DressCaldera, &DuckScenery::DressSpire};
		Recipes[Chapter - 1](Dresser, I, Own);
	}
	UE_LOG(LogTemp, Display, TEXT("Scenery of %d places on land %d: %.0f ms"), Land.Places.Num(), Chapter, (FPlatformTime::Seconds() - PlacesFrom) * 1000.);

	// --- Land that crosses over land: things grow on both sides of it and leave a winding way through ---
	TArray<const FDuckRegion::FDeck*> Green;
	for (const FDuckRegion::FDeck& Deck : Land.Decks)
	{
		if (!bKeep && (Deck.Kind == FDuckRegion::EDeck::Land || (Deck.Kind == FDuckRegion::EDeck::Arch && Deck.Half >= 280.))) Green.Add(&Deck);
	}
	if (Green.Num())
	{
		static const TCHAR* const Trees[] = {nullptr, nullptr, TEXT("SM_PaleTree"), TEXT("SM_CharredTree")};
		static const TCHAR* const Bushes[] = {TEXT("SM_BerryBush"), TEXT("SM_SnowBush"), nullptr, nullptr};
		FKind& Tall = bWoods ? Tree : Dresser.Kind(TEXT("DeckTree"), Trees[Chapter - 1]);
		FKind& Low = Bushes[Chapter - 1] ? Dresser.Kind(TEXT("Bush"), Bushes[Chapter - 1]) : None;
		for (const FDuckRegion::FDeck* Deck : Green)
		{
			const FVector2D A(Deck->A), B(Deck->B), Way = (B - A).GetSafeNormal(), Right(-Way.Y, Way.X);
			const double Length = FVector2D::Distance(A, B), Phase = Pick(0., 6.);
			for (double S = 320.; S < Length - 320.; S += 235.)
			{
				for (const double Hand : {-1., 1.})
				{
					const double Share = Rng.FRand(), Roll = Rng.FRand(), Size = Rng.FRand(), Yaw = Spin(), Off = Pick(-80., 80.);
					// Trees at the very edge, with their crowns over the drop
					const double Out = FMath::Lerp(Roll < .5 ? .82 : .55, 1., Share);
					// Trees in groups, and the way passes on their other side
					const double Lane = FMath::Sin((S + Off) / 700. + Phase) * (Deck->Half - 200.) * .55;
					const double V = Hand * (Deck->Half - 40.) * Out;
					const bool bTree = Roll < .5;
					const double Foot = bTree ? 48. * (.8 + .7 * Size) : Roll < .72 ? 115. * (.35 + .4 * Size) : 85. * (1. + .2 * Size);
					if (FMath::Abs(V - Lane) < 185. + Foot || FMath::Abs(V) + .6 * Foot > Deck->Half + 20.) continue;
					const double T = (S + Off) / Length;
					const FVector P(FMath::Lerp(A, B, T) + Right * V, Deck->HeightAt(T));
					if (Busy.ContainsByPredicate([&](const FVector& Point) { return FVector::DistSquared2D(Point, P) < FMath::Square(430.) && FMath::Abs(Point.Z - P.Z) < 600.; }) || Dresser.InFlight(P, bTree ? 400. : 250., bTree ? 1700. : 300.)) continue;
					// Where it meets the land there may be a road at the same height
					if (Land.Sample(Land.Road, FVector2D(P)) < 660. + Foot && FMath::Abs(Land.Sample(Land.Height, FVector2D(P)) - P.Z) < 400.) continue;
					if (Land.Hubs.ContainsByPredicate([&](const FVector& Hub) { return FVector::DistSquared2D(Hub, P) < FMath::Square(1100.); })) continue;	// or a clearing
					if (bTree) Tall.Add(P - Up * 22., Yaw, .8 + .7 * Size);
					else if (Roll < .72) Dresser.AddRock(P, Up, .35 + .4 * Size, Yaw, 0.);
					else if (Roll < .92) Low.Add(P - Up * 8., Yaw, 1. + .2 * Size);
				}
			}
		}
	}

	// A narrow arch keeps its whole width to walk on: only what a foot goes through grows along its edges, in patches
	for (const FDuckRegion::FDeck& Deck : Land.Decks)
	{
		if (!bWoods || Deck.Kind != FDuckRegion::EDeck::Arch || Deck.Half >= 280.) continue;
		FKind& Fern = bGold ? Dresser.Kind(TEXT("Fern"), TEXT("SM_FernClump"), false) : None;
		const double Tall = Fern.Mesh ? 45. / FMath::Max(1., Fern.Mesh->GetStaticMesh()->GetBoundingBox().Max.Z) : 1.;
		const FVector2D A(Deck.A), B(Deck.B), Way = (B - A).GetSafeNormal(), Right(-Way.Y, Way.X);
		const double Length = FVector2D::Distance(A, B), Phase = Pick(0., 6.);
		for (double S = 120.; S < Length - 120.; S += 95.)
		{
			for (const double Hand : {-1., 1.})
			{
				const double Share = Rng.FRand(), Size = Rng.FRand(), Yaw = Spin(), In = Pick(20., 75.);
				// Thick near the ends, now on the left and now on the right further out
				const double Near = 1. - FMath::Min(S, Length - S) / (.5 * Length);
				if (Share > .25 + .5 * Near + .45 * Hand * FMath::Sin(S / 330. + Phase)) continue;
				const double T = S / Length;
				const FVector P(FMath::Lerp(A, B, T) + Right * Hand * (Deck.Half - In), Deck.HeightAt(T));
				if (Share < .12 || !bGold) Crumb.Add(P - Up * 6., FRotator(0., Yaw, 0.), FVector(1., .85, .8) * (.14 + .1 * Size));
				else
				{
					const double High = FMath::Min(.8 + .6 * Size, Tall);
					Fern.Add(P - Up * 5., FRotator(0., Yaw, 0.), FVector(FMath::Min(.8 + .6 * Size, High * 1.7), FMath::Min(.8 + .6 * Size, High * 1.7), High));
				}
			}
		}
	}

	// Roots grow tall: not where they would come through an island or a bridge
	auto IsRoofed = [&](const FVector& P)
	{
		double Floor;
		return Land.Decks.ContainsByPredicate([&](const FDuckRegion::FDeck& Deck) { return Deck.Covers(FVector2D(P), -400., Floor) && Floor > P.Z && Floor < P.Z + 2500.; });
	};

	// --- Hilltops: a crown at the back shows from below which place the hill stands in ---
	FKind& HillBush = bWoods ? Dresser.Kind(TEXT("Bush"), bGold ? TEXT("SM_BerryBush") : TEXT("SM_SnowBush")) : None;
	FKind& HillFern = bGold ? Dresser.Kind(TEXT("Fern"), TEXT("SM_FernClump"), false) : None;
	for (int32 I = 0; I < Land.Hills.Num() && !bKeep; ++I)
	{
		const FDuckRegion::FHill& Hill = Land.Hills[I];
		const int32 At = Land.PlaceAt(Hill.At);
		const EPlace Around = Land.Places[At].Kind;
		FKind& Crown = bGold && DuckScenery::IsRed(Dresser, At) ? Maple : Tree;
		FRandomStream Own(Land.Places[At].Seed ^ (I * 7919));
		auto Between = [&Own](double A, double B) { return FMath::Lerp(A, B, double(Own.FRand())); };
		auto May = [&](const FVector2D& XY, double Foot)
		{
			const FVector2D Out = XY - Hill.At;
			const double Turn = FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X));
			int32 On = INDEX_NONE;
			if (FMath::Abs(FRotator::NormalizeAxis(Turn - Hill.Face)) < 62. || FMath::Abs(FRotator::NormalizeAxis(Turn - Hill.Road)) < 50.) return false;
			if (Land.HillPart(XY, &On) != FDuckRegion::EHillPart::Top || On != I || OnClimb(XY, 330.) || InView(XY, 200.)) return false;
			const FSpot S = Probe(XY);
			return S.bLand && S.N.Z > .8 && S.Road > 700. && !Dresser.OnTrail(XY, 250. + Foot) && !Dresser.AtBridge(S.P, 280. + Foot) && IsFirm(S.P, Foot, 60.);
		};
		const bool bStones = !bWoods || Around == EPlace::Stone || Around == EPlace::Ruin;
		// Woods close up along the rim. In the open a few trees stand together. Built or fallen stone keeps to an arc.
		const double Step = bStones ? 470. : 400.;
		const double Start = Between(0., 360.);
		for (double In = 210.; Hill.Radius - In > Hill.Radius * (Around == EPlace::Wood || Around == EPlace::Hollow ? .45 : .7); In += Step)
		{
			const int32 Count = FMath::Max(1, FMath::FloorToInt32(UE_DOUBLE_TWO_PI * (Hill.Radius - In) / Step));
			for (int32 K = 0; K < Count; ++K)
			{
				const double Size = Between(0., 1.), Yaw = Between(0., 360.), Roll = Between(0., 1.), Loose = bStones ? 0. : Between(-90., 90.);
				const double Angle = Start + 360. * K / Count;
				const FVector2D XY = Hill.At + FVector2D(Land.HillRadius(Hill, Angle) - In + Loose, Loose * .7).GetRotated(Angle);
				// Off the middle of the back, a stand of three or four
				const double Aside = FMath::Abs(FRotator::NormalizeAxis(Angle - Hill.Face - 180. + 25. * (I % 3 - 1)));
				if (Around == EPlace::Open ? Aside > 34. : Roll > (bStones ? .75 : .9)) continue;
				if (!May(XY, bStones ? Theme.AccentRadius : 60.) || !Room.Claim(XY, bStones ? 230. : 200.)) continue;
				const FVector P(XY, Probe(XY).P.Z);
				if (!bStones)
				{
					Crown.Add(P - Up * 16., Yaw, .9 + .6 * Size);
					// Growth gathers at its foot
					const double Beside = Yaw + 130.;
					const FVector2D ByIt = XY + FVector2D(150., 0.).GetRotated(Beside);
					if (Roll < .4 && May(ByIt, 70.)) HillBush.Add(Probe(ByIt).P - Up * 8., Yaw, 1.05 + .2 * Size);
					for (int32 F = 0; F < 4; ++F)
					{
						const FVector2D Under = XY + FVector2D(150. + 45. * F, 0.).GetRotated(Yaw + F * 65.);
						if (Land.HillPart(Under) == FDuckRegion::EHillPart::Top) Dresser.Strew(HillFern, Under, Yaw + F * 80., 1. + .5 * Size);
					}
				}
				else if (Around == EPlace::Stone && bWoods && K % 3) Dresser.AddRock(P, Up, .6 + 1.1 * Size, Angle + 90., 0.);
				else Accent.Add(P - Up * 28., Angle, FMath::Lerp(Theme.AccentMin, Theme.AccentMax, .2 + .3 * Size) * (Roll > .6 ? .55 : 1.));
			}
			if (bStones) break;	// one row
		}
		// A few tufts of growth on the rim, close together, and nothing in the middle
		for (int32 K = 0; K < 5 && bWoods; ++K)
		{
			const double Angle = Start + 72. * K + Between(-18., 18.), Size = Between(0., 1.), Yaw = Between(0., 360.);
			const FVector2D Out = FVector2D(1., 0.).GetRotated(Angle), Rim = Hill.At + Out * (Land.HillRadius(Hill, Angle) - 190.);
			if (!May(Rim, 90.) || !Room.Claim(Rim, 240.)) continue;
			HillBush.Add(Probe(Rim).P - Up * 8., Yaw, 1.05 + .25 * Size);
			for (int32 F = 0; F < 4; ++F)
			{
				const FVector2D Under = Rim - Out * 30. + Out.GetRotated(90.) * (F < 2 ? -1. : 1.) * (130. + 85. * (F % 2));
				if (Land.HillPart(Under) == FDuckRegion::EHillPart::Top) Dresser.Strew(HillFern, Under, Yaw + F * 80., .9 + .5 * Size);
			}
		}
	}

	// --- The ridges and rims nobody plays on ---
	const double Gap = Chapter == 5 ? 330. : 300.;
	const bool bCoast = Land.HasCoast();
	const int32 Reach = FMath::FloorToInt32((bCoast ? 27000. : 25800.) / Gap);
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
			if (bCoast ? Land.Inland(XY) < -2200. : XY.SizeSquared() > FMath::Square(25800.)) continue;
			const FSpot S = Probe(XY);
			if (!S.bLand || S.Road < 480. || InTunnel(XY)) continue;
			// The islands have little ground, so what there is may be fuller
			const double Dense = Chapter == 3 ? 3.8 : 1.;
			const double Rare = Roll / Dense;
			if (S.Margin > -120. || S.Hub < 1500.) continue;
			if ((InView(XY, 420.) && S.Margin > -900.) || OnClimb(XY, 420.) || Dresser.OnTrail(XY, 400.)) continue;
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
			// What grows below climbs up the slopes
			const int32 Below = bWoods ? Land.PlaceAt(XY) : INDEX_NONE;
			static constexpr double Wooded[] = {.26, .62, .16, .36, .56};	// by kind of place
			if (bWoods && S.N.Z > (bGold ? .70 : .74) && Roll < Wooded[int32(Land.Places[Below].Kind)] && S.Road > 700. && !Dresser.InFlight(S.P, 400., 1900.) && Room.Claim(XY, 205. + 90. * Size))
			{
				const bool bMaple = bGold && DuckScenery::IsRed(Dresser, Below);
				FKind& Kind = bMaple ? (bBeside ? Maple : HighMaple) : (bBeside ? Tree : HighTree);
				const double Tall = 1. + .85 * Size;
				// Down to where the low side of its foot has ground, but not over an edge
				double Drop = 0.;
				for (int32 I = 0; I < 6; ++I) Drop = FMath::Max(Drop, S.P.Z - Probe(XY + FVector2D(62. * Tall, 0.).GetRotated(I * 60.)).P.Z);
				if (Drop > 120.) continue;
				Kind.Add(S.P - Up * FMath::Max(16., Drop - 5.), FRotator(Lean * .6, Yaw, 0.), FVector(Tall, Tall, Tall * (.95 + .2 * Roll)));
			}
			else if (const double Wide = .55 + 1.05 * Size; Roll > .955 && S.N.Z < .86 && S.Road > 500. + 480. * Wide && !OnClimb(XY, 150. + 740. * Wide) && Room.Claim(XY, 620.))
			{
				// Broken crests and shoulders over the smooth height field
				FKind& Kind = bBeside ? Crag : HighCrag;
				PutCrag(Kind, S.P, S.N, Wide, Wide * Pick(.6, 1.05), Yaw, Lean * 1.5);
			}
			else if (Roll > (Chapter == 3 ? .85 : .915) && Room.Claim(XY, 330.))
			{
				if (bBeside) { if (S.N.Z > .6 && S.Road > 480. + 150. * (1.3 + Size)) Dresser.AddRock(S.P, S.N, 1.3 + Size, Yaw, Lean); }
				else if (Root.Mesh && Roll > .955 && S.Road > 500. + 1300. * (.6 + .5 * Size) && !IsRoofed(S.P)) Root.Add(S.P + Sink(S.N, 260.), FRotator(0., Yaw, 0.), FVector(.6 + .5 * Size));
				else if (!bGold && IsFirm(S.P, Theme.AccentRadius, Chapter == 2 ? 170. : 110.)) HighAccent.Add(S.P - Up * 60., FRotator(Lean, Yaw, 0.), FVector(FMath::Lerp(Theme.AccentMin, Theme.AccentMax, Size) * 1.5));
			}
		}
	}

	if (Land.Rock)
	{
		DuckScenery::TidyRock(Dresser);
		DuckScenery::OpenRock(Dresser);
	}
	if (Leaves.Mesh && bVisual)
	{
		for (const FTransform& T : Maple.At) Leaves.At.Emplace(FQuat::Identity, T.GetLocation(), T.GetScale3D());
	}
	for (auto& [Tag, Kind] : Dresser.Kinds) Kind->Flush();

	if (!bVisual) return;

	// --- Meadow ---
	if (bGold)
	{
		FRandomStream Meadow(Seed ^ 0x4D454144);
		TArray<FTransform> Tufts, Flowers;
		Tufts.Reserve(24000);
		// How the ground is covered in the five kinds of places: share of the spots, height, and flowers above this
		struct FCover { double Share, Tall, Bloom; };
		static constexpr FCover Covers[] = {{1., 1.35, .02}, {.42, .62, .55}, {.5, .7, .3}, {.8, .85, .16}, {1., 1.3, .5}};
		static constexpr FCover Border = {.85, .95, .22};
		constexpr double Step = 236.;
		const int32 Num = FMath::FloorToInt32((bCoast ? 26500. : 25500.) / Step);
		for (int32 Y = -Num; Y <= Num; ++Y)
		{
			for (int32 X = -Num; X <= Num; ++X)
			{
				const double JX = Meadow.FRandRange(-.45f, .45f);
				const double JY = Meadow.FRandRange(-.45f, .45f);
				const float Size = Meadow.FRand();
				const float Turn = Meadow.FRandRange(0.f, UE_TWO_PI);
				const float Roll = Meadow.FRand();
				const float Dice = Meadow.FRand();
				const FVector2D XY = FVector2D(X + JX, Y + JY) * Step;
				float Z;
				FVector N;
				if (Land.Sample(Land.Margin, XY) < -1100.f || !Land.SampleGround(XY, Z, N) || Z < -180.f || N.Z < .8 || InTunnel(XY)) continue;
				const float Trail = Land.Sample(Land.Lane, XY);
				if (Trail > -40.f) continue;
				double Inside;
				const FCover& Own = Covers[int32(Land.Places[Land.PlaceAt(XY, &Inside)].Kind)];
				const double Deep = FMath::Min(1., Inside / 600.);
				double Share = FMath::Lerp(Border.Share, Own.Share, Deep);
				for (const FDresser::FWorn& W : Dresser.Worn)
				{
					const double Far = FVector2D::Distance(XY, FVector2D(W.At)) / W.At.Z;
					if (Far < 1.25) Share = FMath::Min(Share, FMath::Lerp(W.Grass, 1., FMath::Clamp((Far - .85) / .4, 0., 1.)));
				}
				if (Dice > Share) continue;
				const double Growth = (.56 + .30 * FMath::PerlinNoise2D(XY / 1400. + Drift)) * FMath::Lerp(Border.Tall, Own.Tall, Deep);
				const double Bloom = FMath::PerlinNoise2D(XY / 1100. + FVector2D(Drift.Y, Drift.X));
				const FQuat Rot = GroundCover(N) * FQuat(Up, Turn);
				if (Bloom > FMath::Lerp(Border.Bloom, Own.Bloom, Deep) && Roll < .5)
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
		for (const FDuckRegion::FDeck* Deck : Green)
		{
			const FVector2D Way = FVector2D(Deck->B - Deck->A).GetSafeNormal();
			for (double S = 60.; S < FVector::Dist2D(Deck->A, Deck->B); S += 55.)
			{
				const double V = Meadow.FRandRange(-1.f, 1.f) * Deck->Half, T = S / FVector::Dist2D(Deck->A, Deck->B);
				const float Turn = Meadow.FRandRange(0.f, 360.f), Size = Meadow.FRandRange(.9f, 1.5f);
				Tufts.Emplace(FRotator(0., Turn, 0.), FVector(FMath::Lerp(FVector2D(Deck->A), FVector2D(Deck->B), T) + FVector2D(-Way.Y, Way.X) * V, Deck->HeightAt(T) - 6.), FVector(Size, Size, .75));
			}
		}
		GrassISM->AddInstances(Tufts, false, true, false);
		WildflowersISM->AddInstances(Flowers, false, true, false);
	}

	// --- The far horizon, beyond anything that can be reached ---
	FRandomStream Vista(Seed ^ 0x56495354);
	FKind& FarCrag = Dresser.Kind(TEXT("FarCrag"), TEXT("SM_CragPeak"), false, TEXT("SM_IslandRock"), Theme.Far, Theme.Top);
	FKind& FarAccent = Dresser.Kind(TEXT("FarAccent"), bKeep ? TEXT("SM_SpireButtress") : Theme.Accent, false, Theme.AccentFallback);
	FKind& FarColossus = bKeep ? Dresser.Kind(TEXT("FarColossus"), TEXT("SM_SanctumColossusPillar"), false) : None;
	FKind& FarEclipse = Chapter == 3 ? Dresser.Kind(TEXT("FarEclipse"), TEXT("SM_SanctumEclipseMonolith"), false) : None;
	FKind& Floes = Chapter == 2 ? Dresser.Kind(TEXT("Floes"), TEXT("SM_FrozenFloe"), false) : None;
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
			// The corners of the land may reach out this far
			if (bCoast && Land.Inland(FVector2D(R, 0.).GetRotated(Angle)) > -3600. - 620. * Wide) continue;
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
#undef DUCK_CAMPAIGN_MI
}
