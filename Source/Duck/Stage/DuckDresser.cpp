#include "Stage/DuckDresser.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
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
		if (Land.bWild) Trails = Land.FindTrails();
		int32 Seen[int32(FDuckRegion::EPlace::Num)] = {};
		for (int32& First : Seen) First = Seed & 0xff;
		for (const FDuckRegion::FPlace& Place : Land.Places) Turns.Add(Seen[int32(Place.Kind)]++);
	}

	FKind& FDresser::Adopt(const TCHAR* Tag, UInstancedStaticMeshComponent* Mesh)
	{
		FKind& New = *Kinds.Add(Tag, MakeUnique<FKind>());
		New.Mesh = Mesh;
		return New;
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
		// Wide feet are probed closely, or a ledge fits between the probes
		for (double Out = Radius; Radius > 900. && Out > 100.; Out -= 300.)
		{
			const int32 Num = FMath::CeilToInt32(Out / 40.);
			for (int32 I = 0; I < Num; ++I)
			{
				const FDuckRegion::EHillPart Part = Land.HillPart(XY + FVector2D(Out, 0.).GetRotated(I * 360. / Num));
				if (Part == FDuckRegion::EHillPart::Road || Part == FDuckRegion::EHillPart::Ledge) return true;
			}
		}
		const int32 Probes = Radius > 450. || Land.Blocks.Num() ? 16 : 8;
		for (int32 I = 0; I <= 2 * Probes; ++I)
		{
			const FDuckRegion::EHillPart Part = Land.HillPart(I ? XY + FVector2D(I <= Probes ? Radius : .5 * Radius, 0.).GetRotated(I * 360. / Probes) : XY);
			if (Part == FDuckRegion::EHillPart::Road || Part == FDuckRegion::EHillPart::Ledge) return true;
		}
		return false;
	}

	bool FDresser::AtBridge(const FVector& Foot, double Radius) const
	{
		return Land.Decks.ContainsByPredicate([&](const FDuckRegion::FDeck& Deck)
		{
			if (Deck.IsRound()) return false;
			for (const FVector& End : {Deck.A, Deck.B}) if (FMath::Abs(End.Z - Foot.Z) < 400. && FVector::Dist2D(End, Foot) < Radius) return true;
			return false;
		});
	}

	bool FDresser::InFlight(const FVector& Foot, double Radius, double Tall) const
	{
		for (const FDuckJumpPad& Pad : Land.Pads)
		{
			const double Seconds = Pad.GetSeconds();
			for (int32 I = 1; I < 40; ++I)
			{
				const FVector At = Pad.Along(Seconds * I / 40.);
				if (At.Z > Foot.Z - 100. && At.Z < Foot.Z + Tall && FVector::DistSquared2D(At, Foot) < FMath::Square(Radius)) return true;
			}
		}
		return false;
	}

	bool FDresser::MayStand(const FSpot& S, double Radius) const
	{
		const FVector2D XY(S.P);
		for (const FDuckRegion::FRamp& Ramp : Land.Ramps) if (FVector2D::Distance(XY, FMath::ClosestPointOnSegment2D(XY, FVector2D(Ramp.A), FVector2D(Ramp.B))) < 650. + Radius) return false;
		for (const FDuckRegion::FRavine& Pass : Land.Ravines) if (Pass.bPass && FVector2D::Distance(XY, FMath::ClosestPointOnSegment2D(XY, Pass.Line[0], Pass.Line[1])) < 900. + Radius) return false;
		if (OnTrail(XY, 200. + Radius) || AtBridge(S.P, 260. + Radius)) return false;
		return S.bLand && S.Hub > 1250. + Radius && S.Road > (Chapter == 3 ? 500. + Radius : Chapter == 5 && Land.Rock ? 440. + Radius : 660. + 1.6 * Radius) && !InTunnel(XY) && !InView(XY, 200. + Radius) && !OnClimb(XY, 230. + Radius);
	}

	void FDresser::AddRock(const FVector& P, const FVector& N, double Size, double Yaw, double Lean)
	{
		const FVector Down = Sink(N, 90. * Size);
		Kind(TEXT("Boulder"), TEXT("SM_CragPeak")).Add(P + Down - FVector::UpVector * 40. * Size, FRotator(Lean * 5., Yaw, Lean * 4.), FVector(.24, .24, .16) * Size);
	}

	bool FDresser::InRavine(const FVector2D& XY) const
	{
		double Beside, Deep;
		return Land.RavineAt(XY, Beside, Deep) != INDEX_NONE && Beside < 480. && Deep > 60.;
	}

	bool FDresser::Strew(FKind& Kind, const FVector2D& XY, double Yaw, double Scale) const
	{
		const FSpot S = Probe(XY);
		if (!S.bLand || S.N.Z < .74 || S.Road < 520. || S.Hub < 1000. || InTunnel(XY) || OnClimb(XY, 60.)) return false;
		// Not over an edge or a crest, where one side would stick out
		for (int32 I = 0; I < 6; ++I)
		{
			const FVector2D Off = FVector2D(85., 0.).GetRotated(I * 60.);
			float Z = -1.e4f;
			FVector N;
			Land.SampleGround(XY + Off, Z, N);
			if (Z < S.P.Z - (S.N.X * Off.X + S.N.Y * Off.Y) / S.N.Z - 9.) return false;
		}
		const FQuat Lean = FQuat::FindBetweenNormals(FVector::UpVector, (S.N + FVector::UpVector * .12).GetSafeNormal());
		if (!Kind.Mesh) return true;
		const double Tall = FMath::Min(Scale, 45. / FMath::Max(1., Kind.Mesh->GetStaticMesh()->GetBoundingBox().Max.Z));
		const double Wide = FMath::Min(Scale, Tall * 1.7);
		Kind.At.Emplace(Lean * FQuat(FVector::UpVector, FMath::DegreesToRadians(Yaw)), S.P - FVector::UpVector * 5., FVector(Wide, Wide, Tall));
		return true;
	}

	// ---------------------------------------------------------------- Ground
	namespace
	{
		FVector2D Way(double Yaw) { return FVector2D(1., 0.).GetRotated(Yaw); }
		FVector2D Whole(const FVector2D& XY) { return FVector2D(FMath::RoundToDouble(XY.X), FMath::RoundToDouble(XY.Y)); }
		double Ease(double A, double B, double X) { return FMath::SmoothStep(A, B, X); }
	}

	bool FComposer::IsHere(const FSpot& S, double Inside) const
	{
		double In;
		const FVector2D XY(S.P);
		return S.bLand && S.Margin > -120. && Land.PlaceAt(XY, &In) == Index && In >= Inside && Land.HillPart(XY) == FDuckRegion::EHillPart::None && !D.InRavine(XY);
	}

	double FComposer::Ground(const FVector2D& XY) const
	{
		float Z = -1.e4f;
		FVector N;
		return Land.SampleGround(XY, Z, N) ? double(Z) : -1.e4;
	}

	double FComposer::Shelter(const FVector2D& XY, double Reach) const
	{
		double Sum = 0.;
		for (int32 I = 0; I < 8; ++I) Sum += FMath::Clamp(Ground(XY + Way(I * 45.) * Reach), -600., 6000.);
		return Sum / 8. - Ground(XY);
	}

	bool FComposer::FindSite(double Radius, FVector2D& Out, TFunctionRef<double(const FSpot&)> Score)
	{
		double Best = -MAX_dbl;
		for (int32 Try = 0; Try < 80; ++Try)
		{
			const double R = Place.Radius * 1.2 * FMath::Sqrt(In(0., 1.));
			const double Angle = Turn();
			const FVector2D XY = Whole(Try == 0 ? Place.Heart : Place.At + Way(Angle) * R);
			const FSpot S = D.Probe(XY);
			if (!IsHere(S, FMath::Min(Radius * .6, 700.)) || !D.MayStand(S, FMath::Min(Radius * .5, 500.)) || !D.Room.IsFree(XY, FMath::Min(Radius, 1100.))) continue;
			double Low = S.P.Z, High = S.P.Z, Bad = 0.;
			for (int32 I = 0; I < 16; ++I)
			{
				const FVector2D At = XY + Way(I * 45. + (I < 8 ? 0. : 22.5)) * Radius * (I < 8 ? 1. : .55);
				const FSpot Side = D.Probe(At);
				if (!Side.bLand || Side.Margin < -120. || Side.Road < 640. || Land.HillPart(At) != FDuckRegion::EHillPart::None || D.InRavine(At)) { Bad += 1.; continue; }
				Low = FMath::Min(Low, Side.P.Z);
				High = FMath::Max(High, Side.P.Z);
			}
			const double Value = Score(S) - (High - Low) - 110. * Bad - .09 * FVector2D::Distance(XY, Place.Heart);
			if (Bad < 8. && Value > Best) { Best = Value; Out = XY; }
		}
		return Best > -MAX_dbl;
	}

	bool FComposer::FindWall(double Length, FVector2D& OutFoot, FVector2D& OutAway)
	{
		double Best = -MAX_dbl;
		for (int32 Try = 0; Try < 90; ++Try)
		{
			const double R = Place.Radius * 1.4 * FMath::Sqrt(In(0., 1.));
			FVector2D XY = Whole(Place.At + Way(Turn()) * R);
			const FSpot S = D.Probe(XY);
			if (!IsHere(S) || S.N.Z < .8 || !D.MayStand(S, 100.)) continue;
			if (Walls.ContainsByPredicate([&](const FVector2D& W) { return FVector2D::Distance(W, XY) < 1900.; })) continue;
			for (int32 I = 0; I < 12; ++I)
			{
				const FVector2D Up = Way(I * 30.);
				const double Rise = FMath::Min(Ground(XY + Up * 480.) - S.P.Z, 700.);
				if (Rise < 260.) continue;
				double Rough = 0., Last = S.P.Z;
				for (int32 K = 1; K <= 3; ++K)
				{
					const FSpot Out = D.Probe(XY - Up * Length * K / 3.);
					Rough += FMath::Max(0., Out.P.Z - Last) + (!Out.bLand || Out.Road < 640. ? 260. : 0.);
					Last = Out.P.Z;
				}
				const double Value = Rise - 1.4 * Rough;
				if (Value <= Best) continue;
				Best = Value;
				OutAway = -Up;
				OutFoot = XY;
				// Up to where it gets steep
				for (int32 K = 0; K < 7; ++K)
				{
					const FSpot Next = D.Probe(OutFoot + Up * 60.);
					if (Next.N.Z < .78 || !IsHere(Next)) break;
					OutFoot += Up * 60.;
				}
			}
		}
		if (Best <= 60.) return false;
		Walls.Add(OutFoot);
		return true;
	}

	double FComposer::Depth(const FVector2D& XY, double Edge) const
	{
		double Inside;
		if (Land.PlaceAt(XY, &Inside) != Index) return 0.;
		double Far = FMath::Min(Inside + 150., double(Land.Sample(Land.Road, XY)) - 640.);
		for (const FVector& G : Glades) Far = FMath::Min(Far, FVector2D::Distance(XY, FVector2D(G)) - G.Z);
		return FMath::Clamp(Far / Edge, 0., 1.);
	}

	// ---------------------------------------------------------------- Single things
	void FComposer::Close()
	{
		for (const FVector& H : Held) D.Room.Take(FVector2D(H), H.Z);
		Held.Reset();
		bOpen = false;
	}

	bool FComposer::Stand(FKind& Kind, const FVector2D& XY, const FStand& How, double Yaw, const FVector& Scale)
	{
		const FSpot S = D.Probe(XY);
		if (S.N.Z < How.Steep || !IsHere(S) || !D.MayStand(S, How.Foot) || !D.Room.IsFree(XY, How.Foot + How.Gap)) return false;
		if (!D.IsFirm(S.P, How.Foot, How.Uneven)) return false;
		Hold(XY, How.Foot + How.Gap);
		Kind.Add(S.P + FDresser::Sink(S.N, How.Foot * .7) - FVector::UpVector * How.Bury, FRotator(How.Pitch, Yaw, How.Roll), Scale);
		return true;
	}

	bool FComposer::Lay(FKind& Kind, const FVector2D& XY, double Yaw, double HalfLength, double HalfWidth, double Scale, bool bFollow, double Bury)
	{
		const FVector2D Dir = Way(Yaw);
		constexpr double Gap = 140.;
		const int32 Steps = FMath::Max(2, FMath::CeilToInt32(2. * HalfLength / 220.));
		double Low = MAX_dbl, High = -MAX_dbl;
		for (int32 I = 0; I <= Steps; ++I)
		{
			const FVector2D At = XY + Dir * HalfLength * (2. * I / Steps - 1.);
			const FSpot S = D.Probe(At);
			if (S.N.Z < .78 || !IsHere(S) || !D.MayStand(S, HalfWidth) || !D.Room.IsFree(At, HalfWidth + Gap)) return false;
			Low = FMath::Min(Low, S.P.Z);
			High = FMath::Max(High, S.P.Z);
		}
		const double A = Ground(XY - Dir * HalfLength), B = Ground(XY + Dir * HalfLength), Mid = Ground(XY);
		FVector P(XY, Low);
		double Pitch = 0.;
		if (bFollow)
		{
			if (FMath::Abs(Mid - .5 * (A + B)) > 45. + HalfWidth * .4 || FMath::Abs(B - A) > HalfLength * .8) return false;
			P.Z = FMath::Min(Mid, .5 * (A + B));
			Pitch = FMath::RadiansToDegrees(FMath::Atan2(B - A, 2. * HalfLength));
		}
		else if (High - Low > 180. * Scale) return false;
		for (int32 I = 0; I <= Steps; ++I) Hold(XY + Dir * HalfLength * (2. * I / Steps - 1.), HalfWidth + Gap);
		Kind.Add(P - FVector::UpVector * Bury, FRotator(Pitch, Yaw, 0.), FVector(Scale));
		return true;
	}

	bool FComposer::Rock(const FVector2D& XY, double Size, double Yaw, double Gap)
	{
		const double Lean = In(-4., 4.);
		const FSpot S = D.Probe(XY);
		const double Foot = 115. * Size;
		if (S.N.Z < .7 || !IsHere(S) || !D.MayStand(S, Foot) || !D.Room.IsFree(XY, Foot + Gap)) return false;
		Hold(XY, Foot + Gap);
		D.AddRock(S.P, S.N, Size, Yaw, Lean);
		return true;
	}

	void FComposer::Crumb(const FVector2D& XY, double Size, double Yaw)
	{
		const FSpot S = D.Probe(XY);
		if (S.N.Z < .7 || !IsHere(S) || !D.MayStand(S, 40.) || !D.Room.IsFree(XY, -100.)) return;
		D.Kind(TEXT("Crumb"), TEXT("SM_IslandRock"), false).Add(S.P - FVector::UpVector * 6., FRotator(0., Yaw, 0.), FVector(1., .85, .8) * Size);
	}

	// ---------------------------------------------------------------- Compositions
	void FComposer::Grow(const FGrowth& G, TFunctionRef<double(const FVector2D&)> Shape)
	{
		const int32 Reach = FMath::CeilToInt32(Place.Radius * 2.1 / G.Pitch);
		const FVector2D Off(Place.Seed % 83 + .6, Place.Seed % 79 + .2);
		// Terraces cut the invented woods into narrow ones. They close up sooner.
		const double Edge = Land.bWild ? .7 * G.Edge : G.Edge;
		for (int32 Y = -Reach; Y <= Reach; ++Y)
		{
			for (int32 X = -Reach; X <= Reach; ++X)
			{
				const double JX = In(-.42, .42), JY = In(-.42, .42);
				const double Roll = In(0., 1.), Size = In(0., 1.);
				const double Yaw = Turn(), Lean = In(-2.5, 2.5);
				const FVector2D XY = Place.At + FVector2D(X + JX, Y + JY) * G.Pitch;
				const double Deep = Depth(XY, Edge) * Shape(XY);
				if (Deep <= .04) continue;
				if (Deep < .38 && G.Bush && Roll > .5)
				{
					if (Roll > .78) continue;
					const double Wide = G.BushSize * (.7 + .5 * Size);
					Stand(*G.Bush, XY, {.Foot = G.BushFoot * Wide, .Steep = .75, .Uneven = 70., .Bury = 8.}, Yaw, Wide);
					continue;
				}
				// Groves with small clearings between them
				const double Bare = Land.bWild && Place.Kind != FDuckRegion::EPlace::Wood ? .07 : 0.;	// wider ones where it is not a wood
				const double Grove = Ease(-.12 + Bare, Bare, FMath::PerlinNoise2D(XY / 1350. + Off));
				if (Roll > G.Fill * Ease(0., .6, Deep) * Grove) continue;
				// It closes up sooner, but does not grow up sooner
				const double Old = Land.bWild ? Depth(XY, 1.15 * G.Edge) * Shape(XY) : Deep;
				const double Tall = FMath::Lerp(G.Young * (.85 + .3 * Size), FMath::Lerp(G.Small, G.Big, Land.Rock ? .3 + .7 * Size * Size : Size * Size), Ease(.15, 1., Old));
				Stand(*G.Tree, XY, {.Foot = G.Trunk * Tall, .Gap = 130., .Steep = .74, .Uneven = 75., .Bury = 16., .Pitch = Lean}, Yaw, FVector(Tall, Tall, Tall * (.94 + .2 * Roll)));
			}
		}
		if (G.Fern) Patches(*G.Fern, 260., .7, 1.35, [&](const FVector2D& XY) { return Ease(.3, .8, Depth(XY, Edge) * Shape(XY)); });
	}

	void FComposer::Patches(FKind& Kind, double Pitch, double Small, double Big, TFunctionRef<double(const FVector2D&)> Where)
	{
		const int32 Reach = FMath::CeilToInt32(Place.Radius * 2.1 / Pitch);
		const FVector2D Off(Place.Seed % 97 + .3, Place.Seed % 89 + .7);
		for (int32 Y = -Reach; Y <= Reach; ++Y)
		{
			for (int32 X = -Reach; X <= Reach; ++X)
			{
				const double JX = In(-.45, .45), JY = In(-.45, .45);
				const double Roll = In(0., 1.), Yaw = Turn();
				const FVector2D XY = Place.At + FVector2D(X + JX, Y + JY) * Pitch;
				const double Patch = FMath::PerlinNoise2D(XY / 850. + Off);
				if (Patch < .02 || Land.PlaceAt(XY) != Index || (Land.Chapter <= 2 && Land.HillPart(XY) != FDuckRegion::EHillPart::None)) continue;	// green hills are dressed apart
				const double Much = Where(XY) * Ease(.0, .3, Patch);
				if (Roll < Much) Strew(Kind, XY, Yaw, FMath::Lerp(Small, Big, Much - Roll));
			}
		}
	}

	bool FComposer::Boulders(const FVector2D& XY, double Big, double Yaw)
	{
		Open();
		const bool bStood = Rock(XY, Big, Yaw);
		const double First = Turn();
		const FSpot S = D.Probe(XY);
		const double Down = S.N.Size2D() > .06 ? FMath::RadiansToDegrees(FMath::Atan2(S.N.Y, S.N.X)) : First;
		for (int32 I = 0; I < 2; ++I)
		{
			const double Size = Big * In(.42, .62);
			const double Angle = Down + (I ? 32. : -32.) + In(-5., 5.);	// side by side, no gap to get stuck in
			const double Turned = Yaw + In(-25., 25.);
			if (bStood) Rock(XY + Way(Angle) * 100. * (Big + Size), Size, Turned);
		}
		const int32 Crumbs = Num(4, 7);
		for (int32 I = 0; I < Crumbs; ++I)
		{
			const double Size = In(.13, .26);
			const double Angle = Down + In(-85., 85.);
			const double Out = 115. * Big * In(1.35, 2.7);
			const double Turned = Turn();
			if (bStood) Crumb(XY + Way(Angle) * Out, Size, Turned);
		}
		Close();
		return bStood;
	}

	void FComposer::Scree(const FVector2D& Foot, const FVector2D& Away, double Length, int32 Count, double Big)
	{
		const FVector2D Side(-Away.Y, Away.X);
		const double Strike = FMath::RadiansToDegrees(FMath::Atan2(Side.Y, Side.X));
		const double Least = FMath::Max(.36, .27 * Big);
		// The biggest lie against the wall in one heap
		constexpr int32 Heap = 4;
		Open();
		double Edge[2] = {0., 0.};
		for (int32 I = 0; I < Heap; ++I)
		{
			const int32 Hand = I % 2;
			const double Size = Big * (1. - .16 * I) * In(.9, 1.1), Out = In(0., 60.) * (I + 1), Yaw = Strike + In(-20., 20.);
			const double V = I ? Edge[Hand] + 100. * Size : 0.;
			if (I) Edge[Hand] += 200. * Size;
			else Edge[0] = Edge[1] = 100. * Size;
			Rock(Foot + Away * Out + Side * V * (Hand ? 1. : -1.), Size, Yaw);
		}
		Close();
		// And the others rolled out from there
		for (int32 I = Heap; I < Count; ++I)
		{
			const double Far = double(I) / Count;	// the bigger ones first, so that they get the room
			const double S = Length * FMath::Pow(Far, 1.3) * In(.75, 1.15) + 30.;
			const double Left = In(-1., 1.), Right = In(-1., 1.);
			const double V = (330. + .4 * S) * (Left + Right) * .75 * FMath::Max(1., Big / 2.4);	// most of them in the middle
			const double Size = FMath::Max(Least, FMath::Lerp(Big, Least, FMath::Pow(Far, .8)) * In(.85, 1.15));
			const double Yaw = Strike + In(-25., 25.) * (1. + 3. * Far);
			Rock(Foot + Away * S + Side * V, Size, Yaw);
		}
		// Rubble only between the big ones
		for (int32 I = 0; I < Count; ++I)
		{
			const double S = Length * In(.03, .5), Across = In(-1., 1.), Size = In(.16, .26), Yaw = Turn();
			Crumb(Foot + Away * S + Side * Across * (380. + .45 * S), Size, Yaw);
		}
	}

	void FComposer::Ring(const FVector2D& Centre, double Radius, int32 Count, TFunctionRef<void(const FVector2D&, double, int32)> Put)
	{
		const double First = Turn();
		for (int32 I = 0; I < Count; ++I)
		{
			const double Angle = First + 360. * I / Count;
			Put(Centre + Way(Angle) * Radius, Angle, I);
		}
	}

	void FComposer::Row(const FVector2D& From, const FVector2D& To, double Spacing, TFunctionRef<void(const FVector2D&, int32)> Put)
	{
		const int32 Count = FMath::FloorToInt32(FVector2D::Distance(From, To) / Spacing);
		for (int32 I = 0; I <= Count; ++I) Put(FMath::Lerp(From, To, double(I) / FMath::Max(1, Count)), I);
	}

	bool FComposer::FallenTree(FKind& Stump, FKind& Log, const FVector2D& XY, double Yaw, double Scale)
	{
		// Where it fell matters less than that it fits
		for (int32 I = 0; I < 8; ++I)
		{
			const FVector2D Dir = Way(Yaw + I * 45.);
			Open();
			const bool bDown = Lay(Log, XY + Dir * 365. * Scale, Yaw + I * 45., 290. * Scale, 72. * Scale, Scale, true);
			if (bDown) Stand(Stump, XY, {.Foot = 78. * Scale, .Uneven = 80.}, Yaw, Scale);
			Close();
			if (bDown) return true;
		}
		return false;
	}

	void FComposer::Column(const FMasonry& M, const FVector2D& XY, double Yaw, double FellYaw, double WearShare)
	{
		const double Dice = In(0., 1.), Askew = In(-3., 3.);
		const double Left = Dice - WearShare;	// above zero: something stands
		if (Left > .38) Stand(*M.Column, XY, {.Foot = M.ColumnFoot, .Uneven = 80., .Bury = 25.}, Yaw, M.ColumnSize);
		else if (Left > -.45 && M.Broken)
		{
			if (Stand(*M.Broken, XY, {.Foot = M.ColumnFoot, .Uneven = 80., .Bury = 20.}, Yaw + 90. * FMath::FloorToDouble(Dice * 4.), M.BrokenSize) && M.Fallen)
				Lay(*M.Fallen, XY + Way(FellYaw + Askew) * (M.ColumnFoot + 5. + 250. * M.FallenSize), FellYaw + Askew, 245. * M.FallenSize, 55. * M.FallenSize, M.FallenSize, true, 18.);
		}
	}

	bool FComposer::Wall(const FMasonry& M, const FVector2D& XY, double Yaw)
	{
		return Lay(*M.Wall, XY, Yaw, 300. * M.WallSize, M.WallFootHalf * M.WallSize, M.WallSize, false, 14.);
	}

	void FComposer::Nave(const FMasonry& M, const FVector2D& Centre, double Yaw, int32 Bays)
	{
		const double Bay = 600. * M.WallSize, Room = .5 + .5 * M.WallSize, Aisle = 430. * Room, Out = 960. * Room;
		const FVector2D X = Way(Yaw), Y = X.GetRotated(90.);
		const int32 DoorSide = Chance(.5) ? 1 : -1, DoorBay = Num(1, FMath::Max(1, Bays - 2));
		auto At = [&](double U, double V) { return Centre + X * (U - .5 * Bays * Bay) + Y * V; };
		Open();
		// The outline stays whole: corners at both ends with the way through between them, and two long walls
		for (const double Side : {-1., 1.})
		{
			Wall(M, At(-40., Side * (Out - .5 * Bay)), Yaw + 90.);
			Wall(M, At(Bays * Bay + 40., Side * (Out - .5 * Bay)), Yaw + 90.);
			for (int32 I = 0; I < Bays; ++I) if (!(I == DoorBay && Side == DoorSide)) Wall(M, At((I + .5) * Bay, Side * Out), Yaw + (Side > 0. ? 180. : 0.));
		}
		// Two straight rows. A broken one lies in its row, towards the door.
		for (int32 I = 1; I < Bays; ++I)
		{
			for (const double Side : {-1., 1.}) Column(M, At(I * Bay, Side * Aisle), Yaw, Yaw, .62 * double(I) / Bays);
		}
		Close();
		for (int32 I = 0; I < Bays; ++I) Wear(At((I + .5) * Bay, 0.), 900. * Room, .12);
	}

	void FComposer::Court(const FMasonry& M, const FVector2D& Centre, double Yaw)
	{
		const double Bay = 600. * M.WallSize, Out = 1.5 * Bay + 40., Arcade = .56 * Out;
		const int32 Second = Num(1, 3);
		const int32 Worst = Num(0, 3);	// the corner that fell first
		Open();
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const FVector2D Away = Way(Yaw + Side * 90.), Along = Away.GetRotated(90.);
			for (int32 I = -1; I <= 1; ++I)
			{
				if (I == 0 && (Side == 0 || Side == Second)) continue;	// the doors
				if (I == 1 && Side == Worst) continue;
				Wall(M, Centre + Away * Out + Along * I * Bay, Yaw + Side * 90. + 90.);
			}
			Column(M, Centre + Away * Arcade + Along * Arcade, Yaw, Yaw + Side * 90. + 180., Side == Worst ? .6 : .1);
		}
		Close();
		Wear(Centre, Out - 60., .15);
	}

	void FComposer::Hamlet(const FMasonry& M, const FVector2D& Centre, double Yaw, int32 Houses, TFunctionRef<void(const FVector2D&, int32)> Inside)
	{
		const FVector2D X = Way(Yaw), Y = X.GetRotated(90.);
		const double Half = 300. * M.WallSize;
		for (int32 I = 0; I < Houses; ++I)
		{
			const double Side = I % 2 ? -1. : 1.;
			const double Off = In(-90., 90.), Back = Half + In(530., 660.);
			const FVector2D House = Centre + X * ((I / 2 - .25 * (Houses - 1) + .25) * (2. * Half + 750.) + Off) + Y * Side * Back;
			const int32 Lost = Num(0, 5);	// one of its walls is gone, or none
			Open();
			if (Lost != 0) Wall(M, House + Y * Side * Half, Yaw + (Side > 0. ? 180. : 0.));
			if (Lost != 1) Wall(M, House + X * Half, Yaw + 90. * Side);
			if (Lost != 2) Wall(M, House - X * Half, Yaw + 90. * Side);
			Close();
			Wear(House, Half + 30., .1);
			Inside(House, I);
		}
		Row(Centre - X * Houses * 340., Centre + X * Houses * 340., 300., [&](const FVector2D& XY, int32) { Wear(XY, 260., .25); });
	}
}
