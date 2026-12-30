#include "Stage/DuckWorldBuilder.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckParty.h"
#include "Core/DuckProgression.h"
#include "Stage/DuckHighlandPaths.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckRegion.h"
#include "Boss/DuckBossPortal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Items/DuckRelicData.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckLootChest.h"
#include "World/DuckRiskShrine.h"
#include "World/DuckShop.h"

void ADuckWorldBuilder::PlaceHighlandRewards(FRandomStream& Stream, int32 StageIndex)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World) return;

	const bool bDistrictMap = !Districts.IsEmpty();
	const FVector2D Spawn(StageSpawnCenter);
	const FVector2D Portal = IsValid(StageBossPortal) ? FVector2D(StageBossPortal->GetActorLocation()) : FVector2D::ZeroVector;
	const ADuckGameState* GS = World->GetGameState<ADuckGameState>();
	const float FloorThreat = GS ? FMath::Max(1.f, GS->ThreatLevel) : DuckScaling::ComputeThreatLevel(StageIndex, 0.f);
	constexpr int32 RegularBaseCost = 45;
	constexpr int32 VaultBaseCost = 90;
	const int32 BaseCost = DuckScaling::ComputeChestCost(RegularBaseCost, FloorThreat);
	const int32 VaultCost = DuckScaling::ComputeChestCost(VaultBaseCost, FloorThreat);
	const auto& Rules = DuckBalance::RewardRules();
	const int32 VaultTarget = bDistrictMap ? Rules.Vaults : 4;
	const int32 ChestTarget = bDistrictMap ? FMath::Max(VaultTarget, Stream.RandRange(Rules.MinChests, FMath::Max(Rules.MinChests, Rules.MaxChests))) : Stream.RandRange(16, 20);
	const int32 ShrineTarget = bDistrictMap ? Stream.RandRange(Rules.MinShrines, FMath::Max(Rules.MinShrines, Rules.MaxShrines)) : Stream.RandRange(5, 6);
	const int32 ShopTarget = bDistrictMap ? Rules.ShopsPerStage : 2;
	// A party gets the whole solo layout first. The extra stops then fill around
	// it without drawing from the stream.
	const int32 PartyChests = DuckParty::ChestCount(ChestTarget, RewardPartySize);
	const int32 PartyVaults = DuckParty::VaultCount(VaultTarget, RewardPartySize);
	const int32 PartyShrines = DuckParty::ShrineCount(ShrineTarget, RewardPartySize);

	using namespace DuckStageLandmarks;
	auto NearestClearing = [](const FVector2D& XY)
	{
		int32 Best = 0;
		for (int32 I = 1; I < NumClearings; ++I)
		{
			if (FVector2D::DistSquared(XY, Clearings[I]) < FVector2D::DistSquared(XY, Clearings[Best])) Best = I;
		}
		return Best;
	};
	const int32 Start = NearestClearing(Spawn);
	const int32 Rift = NearestClearing(Portal);
	const TArray<const FRoad*> LitRoute = bDistrictMap ? TArray<const FRoad*>() : RouteToRift(Start, Rift);

	// Favor unlit branches, breaking ties by the detour from spawn to rift.
	struct FSite
	{
		FVector2D Center;
		FVector2D Inward;
		double Travel;
		bool bOnRoute;
		bool bTower;
	};
	TArray<FSite> Sites;
	for (int32 I = 0; !bDistrictMap && I < NumClearings; ++I)
	{
		if (I == Start || I == Rift) continue;
		const FVector2D Center = Clearings[I];
		const double Travel = FVector2D::Distance(Spawn, Center) + FVector2D::Distance(Center, Portal);
		const bool bOnRoute = LitRoute.ContainsByPredicate([I](const FRoad* Road) { return Road->A == I || Road->B == I; });
		Sites.Add(FSite{Center, -Center.GetSafeNormal(), Travel, bOnRoute, false});
	}
	// Retain the clearing as a fallback if its structure failed a terrain check.
	auto AlignSites = [&](const UInstancedStaticMeshComponent* Mesh, bool bTower)
	{
		if (!Mesh) return;
		for (int32 Index = 0; Index < Mesh->GetInstanceCount(); ++Index)
		{
			FTransform Transform;
			if (!Mesh->GetInstanceTransform(Index, Transform, true)) continue;
			const FVector2D Center(Transform.GetLocation());
			for (FSite& Site : Sites)
			{
				if (FVector2D::Distance(Site.Center, Center) > 1500.) continue;
				Site.Center = Center;
				Site.Inward = FVector2D(Transform.GetRotation().GetForwardVector());
				Site.bTower = bTower;
				break;
			}
		}
	};
	AlignSites(MonumentsISM.Get(), false);
	AlignSites(WatchtowersISM.Get(), true);
	Sites.StableSort([](const FSite& A, const FSite& B)
	{
		return A.bOnRoute == B.bOnRoute ? A.Travel > B.Travel : !A.bOnRoute;
	});

	// Sample the same 7.5–12.5 m ring used by SpawnAmbushPack before
	// committing a shrine. The director still checks each guardian's capsule.
	auto HasGuardSpace = [&](const FVector& Center)
	{
		int32 Open = 0;
		const float Level = bDistrictMap ? Center.Z : 0.f;
		for (int32 Step = 0; Step < 8; ++Step)
		{
			const FVector2D XY = FVector2D(Center) + FVector2D(1000., 0.).GetRotated(Step * 45.);
			FVector Normal;
			const float Z = SampleNearZ(FVector(XY, Center.Z), -500.f, Normal);
			if (bDistrictMap && (!IsReachable(FVector(XY, Z)) || FMath::Abs(Z - Level) > 420.f)) continue;
			if (Z >= -180.f && Normal.Z >= 0.78f && IsClearOfFoliage(FVector(XY, Z), 140.f))
			{
				if (++Open >= 4) return true;
			}
		}
		return false;
	};

	enum class EReward { Starter, Chest, Vault, Shrine };
	TArray<FVector2D> Chests;
	TArray<FVector> ChestFeet;
	TArray<FTransform> RegularChests;
	TArray<FVector2D> Shrines;
	TArray<FVector> ShrineFeet;
	int32 Vaults = 0;
	// Solo spacing. Only the last party passes tighten it, never below 1050 between chests.
	double ChestSpacing = bDistrictMap ? 1700. : 1800.;
	double ShrineSpacing = bDistrictMap ? 3400. : 2600.;
	auto* Paths = UDuckPathfinder::Get(World);
	// Enemies come after whoever stands there, so not where hardly any ground lies within their reach
	auto IsNook = [&](const FVector& Feet)
	{
		if (!bDistrictMap || !Paths) return false;
		const auto* Around = Paths->FindField(Feet);
		return !Around || Around->Reached.Num() <= 420;
	};
	auto LaneDistance = [this](const FVector& Feet)
	{
		if (Region && Region->Rock) return Region->RoadAt(Feet);
		const FVector2D XY(Feet);
		double Best = MAX_dbl;
		for (const FIntPoint& Span : Spans)
		{
			const FVector2D A(Districts[Span.X]), B(Districts[Span.Y]);
			const double T = FMath::Clamp(((XY - A) | (B - A)) / FMath::Max(1., (B - A).SizeSquared()), 0., 1.);
			Best = FMath::Min(Best, FVector2D::Distance(XY, FMath::Lerp(A, B, T)));
		}
		return Best;
	};
	// The middle of every hub stays free, not only the one with the rift. A gap there tells nobody where it is.
	auto IsOpenPlace = [&](const FVector& Feet, double HubGapWanted)
	{
		const FVector2D XY(Feet);
		if (!IsOnStage(XY) || !IsReachable(Feet) || (Paths && !Paths->IsConnected(Feet)) || LaneDistance(Feet) < 330.) return false;
		for (int32 I = 1; I < Districts.Num(); ++I)
		{
			if (FVector2D::Distance(FVector2D(Districts[I]), XY) < HubGapWanted) return false;
		}
		return FVector2D::Distance(Portal, XY) >= HubGapWanted &&
			!(IsValid(LoopPortal) && FVector2D::Distance(FVector2D(LoopPortal->GetActorLocation()), XY) < 700.);
	};
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// High is a perch: the floor there may be a deck, which the ground queries do not know
	// Level says which of the floors is meant, where there is one above the other
	auto TryPlace = [&](EReward Kind, const FVector2D& XY, const FVector2D& FaceTowards, const FVector* High = nullptr, const float* Level = nullptr)
	{
		FVector Normal;
		float Z = High || Level ? SampleNearZ(FVector(XY, High ? High->Z : *Level), -500.f, Normal) : SampleGroundZWithNormal(XY, -500.f, Normal);
		const bool bRoofed = Region && Region->IsRoofed(FVector(XY, Z));
		const bool bShrine = Kind == EReward::Shrine;
		const double SpawnBuffer = bShrine ? 2000. : (Kind == EReward::Starter ? 850. : 1300.);
		if ((bDistrictMap ? !IsOnStage(XY) : XY.Size() > 16500.) || FVector2D::Distance(Spawn, XY) < SpawnBuffer ||
			(bDistrictMap ? !High && Kind != EReward::Starter && !IsOpenPlace(FVector(XY, Z), bShrine ? 1150. : 1000.) :
				FVector2D::Distance(Portal, XY) < (bShrine ? 1400. : 1200.))) return false;
		if (High ? Paths && !Paths->IsConnected(*High) : bDistrictMap && (!IsReachable(FVector(XY, Z)) || (Paths && !Paths->IsConnected(FVector(XY, Z))))) return false;
		if (!High && !bRoofed && GetRegion() && GetRegion()->IsUnderFlight(XY, bShrine ? 520. : 380.)) return false;
		// The middle of a clearing stays free, for the rift and for fights
		if (High && GetRegion()->Rock) for (int32 I = 1; I < Districts.Num(); ++I) if (FMath::Abs(Districts[I].Z - Z) < 300. && FVector2D::Distance(FVector2D(Districts[I]), XY) < 1000.) return false;
		if (High && GetRegion()->Rock && GetRegion()->Pads.ContainsByPredicate([&](const FDuckJumpPad& Pad) { return FMath::Min(FVector::Dist(Pad.To, FVector(XY, Z)), FVector::Dist(Pad.From, FVector(XY, Z))) < 300.; })) return false;
		// Guards of a shrine must not stand on top of a chest.
		const double MixedSpacing = FMath::Min(ChestSpacing, 1400.);
		for (const FVector2D& Chest : Chests)
		{
			if (FVector2D::Distance(Chest, XY) < (bShrine ? (bDistrictMap ? MixedSpacing : ShrineSpacing) : ChestSpacing)) return false;
		}
		for (const FVector2D& Shrine : Shrines)
		{
			if (FVector2D::Distance(Shrine, XY) < (bDistrictMap && !bShrine ? MixedSpacing : ShrineSpacing)) return false;
		}

		if (High && FMath::Abs(High->Z - Z) > 60.)
		{
			Z = High->Z;
			Normal = FVector::UpVector;
		}
		const FVector Ground(XY, Z);
		// Not on the end of a bridge, where it would stand in the way
		double Deck;
		if (!High && GetRegion() && GetRegion()->FindDeck(XY, Z, 60., Deck, -150., true)) return false;
		if (Z < (High ? MinLandZ : -180.f) || Normal.Z < (bShrine ? 0.9f : bDistrictMap ? 0.86f : 0.78f) ||
			!IsClearOfFoliage(Ground, bShrine ? 260.f : 140.f) || !IsSafeStandingSpot(Ground) || IsNook(Ground)) return false;
		const FRotator Facing = FVector(FaceTowards - XY, 0.).Rotation();
		if (bShrine)
		{
			if (!HasGuardSpace(Ground)) return false;
			ADuckRiskShrine* Shrine = World->SpawnActor<ADuckRiskShrine>(Ground, Facing, Params);
			if (!Shrine) return false;
			DynamicStageActors.Add(Shrine);
			Shrines.Add(XY);
			ShrineFeet.Add(Ground);
		}
		else if (Kind != EReward::Vault)
		{
			RegularChests.Emplace(Facing, Ground);
			Chests.Add(XY);
			ChestFeet.Add(Ground);
		}
		else
		{
			// BeginPlay reads rarity to set the beam and chest scale.
			const FTransform Pose(Facing, Ground);
			ADuckLootChest* Chest = World->SpawnActorDeferred<ADuckLootChest>(
				ADuckLootChest::StaticClass(), Pose, nullptr, nullptr, Params.SpawnCollisionHandlingOverride);
			if (!Chest) return false;
			Chest->bGuaranteedRareOrBetter = true;
			Chest->BaseGoldCost = VaultBaseCost;
			Chest->GoldCost = VaultCost;
			Chest->FinishSpawning(Pose);
			DynamicStageActors.Add(Chest);
			Chests.Add(XY);
			ChestFeet.Add(Ground);
			++Vaults;
		}
		return true;
	};

	struct FCandidate
	{
		FVector2D XY;
		float Bias;
		float Luck;
		bool bFlat;
		bool bCave;
		float Z;
	};
	TArray<FCandidate> Pool;
	TArray<FVector2D> VaultSpots;

	// Just beyond the welcome arch, facing the party. Leave the relic lane open.
	const FVector2D Forward(SpawnFacingRotation.Vector());
	for (double Distance : {1350., 1550., 1150., 1650.})
	{
		for (double Angle : {14., -14., 24., -24., 35., -35., 46., -46., 0.})
		{
			if (TryPlace(EReward::Starter, Spawn + Forward.GetRotated(Angle) * Distance, Spawn)) break;
		}
		if (!Chests.IsEmpty()) break;
	}

	// Spread the extra vaults through the extra chests, and never run out of stops for them.
	int32 SoloChests = 0, SoloVaults = 0;
	auto ExtraKind = [&]()
	{
		const int32 VaultsLeft = PartyVaults - Vaults;
		if (VaultsLeft <= 0) return EReward::Chest;
		const bool bDue = (Chests.Num() - SoloChests) * (PartyVaults - SoloVaults) >= (Vaults - SoloVaults) * (PartyChests - SoloChests);
		return bDue || PartyChests - Chests.Num() <= VaultsLeft ? EReward::Vault : EReward::Chest;
	};

	if (bDistrictMap)
	{
		// Candidates cover everything a hero can walk to: hubs, side pockets, terraces, link verges and caves.
		// Each reward then takes the best one left, which is far from the others and rather off the straight way.
		for (int32 Draw = 0; Draw < 9000 && Pool.Num() < 1100; ++Draw)
		{
			const double Angle = Stream.FRandRange(0.f, 360.f);
			const double Reach = GetPlayableStageRadius() * FMath::Sqrt(Stream.FRand());
			FVector2D XY = GetRegion() && GetRegion()->Coast.Num() ? GetRegion()->PickLand(Stream, 0.) : FVector2D(Reach, 0.).GetRotated(Angle);
			FVector Normal, Feet;
			// Of a land of rock every floor counts, so the halls get their share
			const bool bRock = Region && Region->Rock && Region->PickFloor(Stream, Feet);
			if (bRock) XY = FVector2D(Feet);
			const FVector Ground(XY, bRock ? SampleNearZ(Feet, -500.f, Normal) : SampleGroundZWithNormal(XY, -500.f, Normal));
			if (FVector2D::Distance(XY, Spawn) < 1300. || !IsOpenPlace(Ground, 1000.)) continue;
			if (Ground.Z < -180.f || Normal.Z < 0.86f || !IsSafeStandingSpot(Ground) || !IsClearOfFoliage(Ground, 140.f)) continue;
			// A roof overhead: whoever explores a cave should find something in it.
			FHitResult Roof;
			const bool bCave = bRock ? Region->IsRoofed(Ground) : World->LineTraceSingleByObjectType(Roof, Ground + FVector(0., 0., 150.), Ground + FVector(0., 0., 2200.),
				FCollisionObjectQueryParams(ECC_WorldStatic)) && Roof.GetActor() == this;
			const float Bias = 0.35f * FMath::Clamp((LaneDistance(Ground) - 330.) / 1700., 0., 1.) + (bCave ? 0.3f : 0.f);
			Pool.Add({XY, Bias, Stream.FRand(), Normal.Z >= 0.9f, bCave, float(Ground.Z)});
		}
		double Farthest = 0.;
		for (const FCandidate& Place : Pool) Farthest = FMath::Max(Farthest, FVector2D::Distance(Place.XY, Spawn));

		auto PlaceBest = [&](EReward Kind)
		{
			const bool bShrine = Kind == EReward::Shrine;
			TArray<TPair<double, int32>> Ranked;
			for (int32 I = 0; I < Pool.Num(); ++I)
			{
				const FCandidate& Place = Pool[I];
				if (bShrine && !Place.bFlat) continue;
				const double Away = FVector2D::Distance(Place.XY, Spawn);
				double Nearest = 5200., SameKind = 9000.;
				for (const FVector2D& Chest : Chests) Nearest = FMath::Min(Nearest, FVector2D::Distance(Chest, Place.XY));
				for (const FVector2D& Shrine : Shrines)
				{
					const double Gap = FVector2D::Distance(Shrine, Place.XY);
					Nearest = FMath::Min(Nearest, Gap);
					if (bShrine) SameKind = FMath::Min(SameKind, Gap);
				}
				if (Nearest < 1050.) continue;
				double Score = Nearest / 5200. + Place.Bias + 0.35 * Place.Luck;
				if (bShrine) Score += SameKind / 9000.;
				if (Kind == EReward::Vault)
				{
					for (const FVector2D& Vault : VaultSpots) SameKind = FMath::Min(SameKind, FVector2D::Distance(Vault, Place.XY));
					Score += 1.4 * SameKind / 9000. + 1.2 * FMath::Min(1., Away / FMath::Max(1., 0.55 * Farthest));
				}
				Ranked.Emplace(Score, I);
			}
			Ranked.Sort([](const auto& A, const auto& B) { return A.Key == B.Key ? A.Value < B.Value : A.Key > B.Key; });
			for (const auto& Next : Ranked)
			{
				const FVector2D XY = Pool[Next.Value].XY;
				// Turn towards the closest hub, where most heroes come from.
				FVector2D Face = Spawn;
				for (const FVector& Hub : Districts) if (FVector2D::Distance(FVector2D(Hub), XY) < FVector2D::Distance(Face, XY)) Face = FVector2D(Hub);
				if (!TryPlace(Kind, XY, Face, nullptr, &Pool[Next.Value].Z)) continue;
				if (Kind == EReward::Vault) VaultSpots.Add(XY);
				Pool.RemoveAtSwap(Next.Value);
				return true;
			}
			return false;
		};
		// Most chests wait where the view is best, the large ones first: on hills, roofs and islands.
		auto PlaceHigh = [&](int32 VaultCount, int32 ChestCount)
		{
			if (!Region) return;
			TArray<FVector> Places;
			for (const FDuckRegion::FPerch& Perch : Region->Perches) Places.Add(Perch.At);
			for (int32 I = Places.Num() - 1; I > 0; --I) Places.Swap(I, Stream.RandRange(0, I));
			// The far ones are the ones worth hiding a large chest on
			TArray<FVector> ByReach = Places;
			ByReach.StableSort([&](const FVector& A, const FVector& B) { return FVector2D::DistSquared(FVector2D(A), Spawn) > FVector2D::DistSquared(FVector2D(B), Spawn); });
			auto Use = [&](EReward Kind, const FVector& At)
			{
				FVector2D Face = Spawn;
				for (const FVector& Hub : Districts) if (FVector2D::Distance(FVector2D(Hub), FVector2D(At)) < FVector2D::Distance(Face, FVector2D(At))) Face = FVector2D(Hub);
				if (!TryPlace(Kind, FVector2D(At), Face, &At)) return false;
				if (Kind == EReward::Vault) VaultSpots.Add(FVector2D(At));
				return true;
			};
			for (const FVector& At : ByReach)
			{
				if (Vaults >= VaultCount || FVector2D::Distance(FVector2D(At), Spawn) < 6000.) break;	// a journey away, nearest ones last
				if (VaultSpots.ContainsByPredicate([&](const FVector2D& Vault) { return FVector2D::Distance(Vault, FVector2D(At)) < 7000.; })) continue;
				Use(EReward::Vault, At);
			}
			const int32 Share = FMath::Min(FMath::RoundToInt32(.6 * ChestCount), FMath::CeilToInt32(.85 * Places.Num()));
			int32 High = 0;
			for (const FVector& At : Places) High += Chests.ContainsByPredicate([&](const FVector2D& Chest) { return FVector2D::Distance(Chest, FVector2D(At)) < 200.; });
			for (const FVector& At : Places)
			{
				if (High >= Share || Chests.Num() >= ChestCount - (VaultCount - Vaults)) break;
				bool bPlaced = Use(EReward::Chest, At);
				FVector Normal;
				// On firm ground a step aside is as good
				for (int32 I = 0; I < 8 && !bPlaced && FMath::Abs(SampleNearZ(At, -1.e4f, Normal) - At.Z) < 40.; ++I)
				{
					const FVector2D XY = FVector2D(At) + FVector2D(190., 0.).GetRotated(45. * I);
					const FVector Aside(XY, SampleNearZ(FVector(XY, At.Z), -1.e4f, Normal));
					if (FMath::Abs(Aside.Z - At.Z) < 120.) bPlaced = Use(EReward::Chest, Aside);
				}
				High += bPlaced;
			}
		};
		// The spacing gives way only when a stage has no room left at all.
		constexpr double Tighter[][2] = {{1700., 3400.}, {1400., 2600.}, {1200., 1900.}, {1050., 1900.}};
		auto PlaceUpTo = [&](int32 ShrineCount, int32 VaultCount, int32 ChestCount)
		{
			for (const auto& Spacing : Tighter)
			{
				ChestSpacing = Spacing[0];
				ShrineSpacing = Spacing[1];
				// The pickiest first: shrines need a ring for their guards, vaults the far end of the stage.
				while (Shrines.Num() < ShrineCount && PlaceBest(EReward::Shrine)) {}
				while (Vaults < VaultCount && PlaceBest(EReward::Vault)) {}
				while (Chests.Num() < ChestCount - (VaultCount - Vaults) && PlaceBest(EReward::Chest)) {}
			}
		};
		if (Chests.IsEmpty())
		{
			// No room by the arch. The closest place that has some.
			TArray<FCandidate> Close = Pool;
			Close.StableSort([&](const FCandidate& A, const FCandidate& B) { return FVector2D::DistSquared(A.XY, Spawn) < FVector2D::DistSquared(B.XY, Spawn); });
			for (const FCandidate& Place : Close) if (TryPlace(EReward::Starter, Place.XY, Spawn, nullptr, &Place.Z)) break;
		}
		PlaceHigh(VaultTarget, ChestTarget);
		PlaceUpTo(ShrineTarget, VaultTarget, ChestTarget);
		if (RewardPartySize > 1) PlaceHigh(PartyVaults, PartyChests);
		if (RewardPartySize > 1) PlaceUpTo(PartyShrines, PartyVaults, PartyChests);
		ensureMsgf(Chests.Num() == PartyChests && Vaults == PartyVaults && Shrines.Num() == PartyShrines,
			TEXT("District reward placement incomplete in stage %d (%d/%d chests, %d/%d shrines, %d vaults)"), StageIndex, Chests.Num(), PartyChests, Shrines.Num(), PartyShrines, Vaults);
	}
	else
	{
		// Look behind the monument or around the tower flank opposite its basalt
		// outcrop. Search the same courtyard before giving the vault to another site.
		for (const FSite& Site : Sites)
		{
			const EReward Kind = Vaults < VaultTarget ? EReward::Vault : EReward::Chest;
			const FVector2D Approach = Site.Center + Site.Inward * 1500.;
			const FVector2D Side = Site.Inward.GetRotated(Site.bTower ? 80. : 145.);
			const int32 Before = Chests.Num();
			for (double Radius : {Site.bTower ? 820. : 530., 980., 1280., 1580.})
			{
				for (double Angle : {0., 25., -25., 50., -50., 90., -90., 135., -135., 180.})
				{
					if (TryPlace(Kind, Site.Center + Side.GetRotated(Angle) * Radius, Approach)) break;
				}
				if (Chests.Num() > Before) break;
			}
		}

		// Reserve a separate forecourt on each approach before filling the roads.
		for (const FSite& Site : Sites)
		{
			if (Shrines.Num() >= ShrineTarget) break;
			const int32 Before = Shrines.Num();
			for (double Distance : {3300., 3800., 4300.})
			{
				for (double Angle : {-16., 16., 0., -32., 32., -55., 55., -80., 80.})
				{
					const FVector2D XY = Site.Center + Site.Inward.GetRotated(Angle) * Distance;
					if (TryPlace(EReward::Shrine, XY, Site.Center)) break;
				}
				if (Shrines.Num() > Before) break;
			}
		}

		// Walk the roads in passes so each route gets a stop before any gets
		// a second. Missing structures or blocked courts get first claim on these.
		for (double Fraction : {0.56, 0.76, 0.34, 0.9})
		{
			for (const auto& Road : DuckStageLandmarks::Roads)
			{
				if (Chests.Num() >= ChestTarget && Shrines.Num() >= ShrineTarget) break;
				const FVector2D Stop = Road.At(Fraction);
				const FVector2D Across = Road.Direction(Fraction).GetRotated(90.);
				const EReward Kind = Vaults < VaultTarget ? EReward::Vault :
					(Shrines.Num() < ShrineTarget ? EReward::Shrine : EReward::Chest);
				for (double Offset : {650., -650., 1100., -1100., 1600., -1600.})
				{
					if (TryPlace(Kind, Stop + Across * Offset, Stop)) break;
				}
			}
		}

		// A missing landmark or a blocked road can leave too few stops. Sweep
		// the hills in a fixed order without relaxing any placement checks.
		for (int32 Step = 0; Step < 320 && (Chests.Num() < ChestTarget || Shrines.Num() < ShrineTarget); ++Step)
		{
			const double Radius = 3200. + (Step % 9) * 1500.;
			const FVector2D XY = Forward.GetRotated(Step * 137.508) * Radius;
			if (Shrines.Num() < ShrineTarget && TryPlace(EReward::Shrine, XY, FVector2D::ZeroVector)) continue;
			if (Chests.Num() < ChestTarget)
			{
				TryPlace(Vaults < VaultTarget ? EReward::Vault : EReward::Chest, XY, FVector2D::ZeroVector);
			}
		}

		if (RewardPartySize > 1)
		{
			// Roadside first, then the open hills. Tighten the spacing only if
			// a crowded layout still falls short.
			SoloChests = Chests.Num();
			SoloVaults = Vaults;
			auto NeedsMore = [&]() { return Chests.Num() < PartyChests || Shrines.Num() < PartyShrines; };
			auto PlaceExtra = [&](const FVector2D& XY, const FVector2D& Face)
			{
				if (Shrines.Num() < PartyShrines && TryPlace(EReward::Shrine, XY, Face)) return true;
				return Chests.Num() < PartyChests && TryPlace(ExtraKind(), XY, Face);
			};
			for (double Spacing : {1800., 1400., 1050.})
			{
				ChestSpacing = Spacing;
				ShrineSpacing = Spacing + 800.;
				for (double Fraction : {0.46, 0.66, 0.24, 0.84, 0.14})
				{
					for (const auto& Road : DuckStageLandmarks::Roads)
					{
						if (!NeedsMore()) break;
						const FVector2D Stop = Road.At(Fraction);
						const FVector2D Across = Road.Direction(Fraction).GetRotated(90.);
						for (double Offset : {650., -650., 1100., -1100., 1700., -1700.})
						{
							if (PlaceExtra(Stop + Across * Offset, Stop)) break;
						}
					}
				}
				for (int32 Step = 0; Step < 700 && NeedsMore(); ++Step)
				{
					PlaceExtra(Forward.GetRotated(Step * 137.508) * (2600. + (Step % 23) * 600.), FVector2D::ZeroVector);
				}
			}
			ensureMsgf(!NeedsMore() && Vaults >= PartyVaults, TEXT("Highlands party rewards incomplete (%d/%d chests, %d/%d shrines, %d vaults)"),
				Chests.Num(), PartyChests, Shrines.Num(), PartyShrines, Vaults);
		}
	}

	// Randomly round the fractional chest, then sample ordinary sites without replacement.
	// A separate stream keeps the layout and shrine rolls independent of the reward split.
	FRandomStream Rewards(Stream.GetCurrentSeed() ^ 0x45717569);
	auto Portion = [&](float Fraction) { return FMath::FloorToInt(Chests.Num() * Fraction + Rewards.FRand()); };
	const int32 EquipmentCount = FMath::Min(RegularChests.Num(), Portion(Rules.EquipmentChestFraction));
	const int32 TwinEnd = EquipmentCount + Portion(Rules.TwinChestFraction);
	const int32 CursedEnd = TwinEnd + Portion(Rules.CursedChestFraction);
	const int32 GambleEnd = CursedEnd + Portion(Rules.GambleChestFraction);
	for (int32 Index = 0; Index < RegularChests.Num(); ++Index)
	{
		if (Index < GambleEnd) RegularChests.Swap(Index, Rewards.RandRange(Index, RegularChests.Num() - 1));
		const FTransform& Pose = RegularChests[Index];
		if (ADuckLootChest* Chest = World->SpawnActorDeferred<ADuckLootChest>(
			ADuckLootChest::StaticClass(), Pose, nullptr, nullptr, Params.SpawnCollisionHandlingOverride))
		{
			Chest->bEquipmentChest = Index < EquipmentCount;
			Chest->Kind = Index < EquipmentCount || Index >= GambleEnd ? EDuckChestKind::Relic :
				Index < TwinEnd ? EDuckChestKind::Twin : Index < CursedEnd ? EDuckChestKind::Cursed : EDuckChestKind::Gamble;
			Chest->BaseGoldCost = RegularBaseCost;
			Chest->GoldCost = BaseCost;
			Chest->FinishSpawning(Pose);
			DynamicStageActors.Add(Chest);
		}
	}

	// Place 2 Rift Forges (1 UpgradeWeapon Forge, 1 ForgeRandomRelic Rift Anvil) on
	// safe plaza/road verges after chests & shrines so RNG streams and counts never shift.
	TArray<TPair<FVector2D, FVector2D>> RoadSegments;
	if (!bDistrictMap)
	{
		for (const FRoad& Road : Roads)
		{
			for (int32 Step = 0; Step < 24; ++Step)
			{
				RoadSegments.Emplace(Road.At(Step / 24.), Road.At((Step + 1) / 24.));
			}
		}
	}
	auto IsOnRoad = [&](const FVector2D& XY, double Radius)
	{
		const double RadiusSq = Radius * Radius;
		for (const auto& Segment : RoadSegments)
		{
			const FVector2D Delta = Segment.Value - Segment.Key;
			const FVector2D Offset = XY - Segment.Key;
			const double T = FMath::Clamp((Offset | Delta) / Delta.SizeSquared(), 0., 1.);
			if ((Offset - T * Delta).SizeSquared() < RadiusSq) return true;
		}
		return false;
	};

	TArray<TPair<FVector2D, FVector2D>> WatchtowerDoorways;
	if (!bDistrictMap && WatchtowersISM)
	{
		for (int32 Index = 0; Index < WatchtowersISM->GetInstanceCount(); ++Index)
		{
			FTransform Transform;
			if (WatchtowersISM->GetInstanceTransform(Index, Transform, true))
			{
				const FVector2D TowerXY(Transform.GetLocation());
				const FVector2D TowerFwd = FVector2D(Transform.GetRotation().GetForwardVector()).GetSafeNormal();
				WatchtowerDoorways.Emplace(TowerXY, TowerFwd);
			}
		}
	}

	auto IsBlockingSightline = [&](const FVector2D& XY)
	{
		// Keep the opening welcome-arch sightline completely clear.
		const FVector2D FromSpawn = XY - Spawn;
		const double SpawnAlong = FromSpawn | Forward;
		if (SpawnAlong > -300. && SpawnAlong < 4500. && FMath::Abs(FromSpawn ^ Forward) < 1100.)
		{
			return true;
		}
		// Keep every Belfry doorway & inspection corridor clear.
		for (const auto& Door : WatchtowerDoorways)
		{
			const FVector2D FromTower = XY - Door.Key;
			const double TowerAlong = FromTower | Door.Value;
			if (TowerAlong > -200. && TowerAlong < 2500. && FMath::Abs(FromTower ^ Door.Value) < 850.)
			{
				return true;
			}
		}
		return false;
	};

	// Forges and shops share these checks and keep apart from each other.
	TArray<FVector2D> Stations;
	auto FindStationGround = [&](const FVector2D& XY, float Clearance, FVector& Ground) -> bool
	{
		if ((bDistrictMap ? !IsOnStage(XY) : XY.Size() > 16200.) || FVector2D::Distance(Spawn, XY) < 2000. || (bDistrictMap ? !IsOpenPlace(FVector(XY, SampleGroundZ(XY, -500.f)), 1000.) : FVector2D::Distance(Portal, XY) < 1400.))
		{
			return false;
		}
		if (GetRegion() && GetRegion()->IsUnderFlight(XY, Clearance + 320.)) return false;
		if (!bDistrictMap && (IsOnRoad(XY, 430.) || IsBlockingSightline(XY)))
		{
			return false;
		}
		for (const FVector2D& Chest : Chests)
		{
			if (FVector2D::Distance(Chest, XY) < 700.) return false;
		}
		for (const FVector2D& Shrine : Shrines)
		{
			if (FVector2D::Distance(Shrine, XY) < 800.) return false;
		}
		for (const FVector2D& Other : Stations)
		{
			if (FVector2D::Distance(Other, XY) < 2400.) return false;
		}

		FVector Normal;
		const float Z = SampleGroundZWithNormal(XY, -500.f, Normal);
		Ground = FVector(XY, Z);
		return Z >= -180.f && Normal.Z >= 0.84f && IsClearOfFoliage(Ground, Clearance) && IsSafeStandingSpot(Ground);
	};
	/** How many rewards nobody can walk to */
	auto CountCutOff = [&]()
	{
		int32 Num = 0;
		if (!bDistrictMap || !Paths) return Num;
		Paths->InvalidateObstacles();
		for (const FVector& Feet : ChestFeet) Num += !Paths->IsConnected(Feet);
		for (const FVector& Shrine : ShrineFeet) Num += !Paths->IsConnected(Shrine);
		for (int32 I = 0; I < FMath::Min(2, Stations.Num()); ++I) Num += !Paths->IsConnected(Stations[I]);	// the forges
		return Num + !Paths->IsConnected(Portal);
	};
	const int32 CutOff = CountCutOff();	// before any station
	if (CutOff)
	{
		FString Which;
		for (const FVector& Feet : ChestFeet) if (!Paths->IsConnected(Feet)) Which += TEXT(" chest ") + Feet.ToCompactString();
		for (const FVector& Shrine : ShrineFeet) if (!Paths->IsConnected(Shrine)) Which += TEXT(" shrine ") + Shrine.ToString();
		if (!Paths->IsConnected(Portal)) Which += TEXT(" rift ") + Portal.ToString();
		UE_LOG(LogTemp, Warning, TEXT("Out of reach in stage %d, seed %d:%s"), StageIndex, StageLayoutSeed, *Which);
	}
	int32 Sealed = 0;	// stations taken away again. Each costs a whole new flood of the map.
	// A station can fit on level ground and still seal the only approach to a chest
	auto SealsOff = [&](const FVector& Feet)
	{
		bool bSeals = CountCutOff() > CutOff;
		// Or it leaves a chest close by with hardly any ground around
		for (int32 I = 0; I < ChestFeet.Num() && !bSeals; ++I) bSeals = FVector::Dist2D(ChestFeet[I], Feet) < 3500. && IsNook(ChestFeet[I]);
		Sealed += bSeals;
		return bSeals;
	};
	auto TryPlaceForge = [&](EDuckStationAction Action, const FVector2D& XY, const FVector2D& FaceTowards) -> bool
	{
		FVector Ground;
		if (Sealed > 40 || !FindStationGround(XY, 220.f, Ground)) return false;

		const FRotator Facing = FVector(FaceTowards - XY, 0.).Rotation();
		const FTransform Pose(Facing, Ground);
		ADuckCraftingStation* Forge = World->SpawnActorDeferred<ADuckCraftingStation>(
			ADuckCraftingStation::StaticClass(), Pose, nullptr, nullptr, Params.SpawnCollisionHandlingOverride);
		if (!Forge) return false;
		Forge->StationAction = Action;
		Forge->FinishSpawning(Pose);
		if (SealsOff(Ground) || IsNook(Ground))
		{
			Forge->Destroy();
			Paths->InvalidateObstacles();
			return false;
		}
		DynamicStageActors.Add(Forge);
		Stations.Add(XY);
		return true;
	};
	auto TryPlaceShop = [&](const FVector2D& XY, const FVector2D& FaceTowards) -> bool
	{
		FVector Ground;
		const auto* Registry = UDuckContentRegistry::Get(World);
		if (!Registry || Sealed > 40 || !FindStationGround(XY, 300.f, Ground)) return false;
		// One rarity for the whole cart, with the chances of a chest
		const UDuckRelicData* Roll = Registry->GetRandomRelic();
		if (!Roll) return false;
		ADuckShop* Shop = ADuckShop::Open(World, FTransform(FVector(FaceTowards - XY, 0.).Rotation(), Ground), Roll->Rarity,
			Registry->RollShopRelics(Roll->Rarity, ADuckShop::Slots));
		if (!Shop) return false;
		// Checks the actual footprint of the stall
		if (SealsOff(Ground) || IsNook(Ground))
		{
			Shop->Destroy(); // also removes its offers
			Paths->InvalidateObstacles();
			return false;
		}
		DynamicStageActors.Add(Shop);
		Stations.Add(XY);
		return true;
	};

	if (bDistrictMap)
	{
		// Weapon upgrades near the start, relic forging far out, shops in between. By distance alone: never by the way to the rift.
		// Under the sky, where their light shows from afar
		if (Region && Region->Rock) Pool.RemoveAll([](const FCandidate& Place) { return Place.bCave; });
		double Farthest = 0.;
		for (const FCandidate& Place : Pool) Farthest = FMath::Max(Farthest, FVector2D::Distance(Place.XY, Spawn));
		auto PlaceStation = [&](double Share, TFunctionRef<bool(const FVector2D&, const FVector2D&)> Place)
		{
			TArray<TPair<double, int32>> Ranked;
			for (int32 I = 0; I < Pool.Num(); ++I)
			{
				if (!Pool[I].bFlat) continue;
				double Hub = MAX_dbl, Other = 9000.;
				for (const FVector& District : Districts) Hub = FMath::Min(Hub, FVector2D::Distance(FVector2D(District), Pool[I].XY));
				for (const FVector2D& Station : Stations) Other = FMath::Min(Other, FVector2D::Distance(Station, Pool[I].XY));
				// Close to a hub, where the party passes, and away from the other stations.
				Ranked.Emplace(FMath::Abs(FVector2D::Distance(Pool[I].XY, Spawn) / FMath::Max(1., Farthest) - Share)
					+ FMath::Max(0., Hub - 1900.) / 9000. - 0.5 * Other / 9000. + 0.1 * Pool[I].Luck, I);
			}
			Ranked.Sort([](const auto& A, const auto& B) { return A.Key == B.Key ? A.Value < B.Value : A.Key < B.Key; });
			for (const auto& Next : Ranked)
			{
				const FVector2D XY = Pool[Next.Value].XY;
				FVector2D Face = Spawn;
				for (const FVector& Hub : Districts) if (FVector2D::Distance(FVector2D(Hub), XY) < FVector2D::Distance(Face, XY)) Face = FVector2D(Hub);
				if (Place(XY, Face)) return true;
			}
			return false;
		};
		PlaceStation(0.25, [&](const FVector2D& XY, const FVector2D& Face) { return TryPlaceForge(EDuckStationAction::UpgradeWeapon, XY, Face); });
		PlaceStation(0.8, [&](const FVector2D& XY, const FVector2D& Face) { return TryPlaceForge(EDuckStationAction::ForgeRandomRelic, XY, Face); });
		ensureMsgf(Stations.Num() == 2, TEXT("District forge placement incomplete in stage %d"), StageIndex);
		for (int32 Shop = 0; Shop < ShopTarget; ++Shop)
		{
			if (!PlaceStation(0.35 + 0.5 * Shop / FMath::Max(1, ShopTarget - 1), TryPlaceShop))
			{
				UE_LOG(LogTemp, Warning, TEXT("No room for shop %d in stage %d"), Shop + 1, StageIndex);
			}
		}
		return;
	}

	struct FPlazaCandidate
	{
		int32 Index;
		FVector2D Center;
		FVector2D Inward;
		double DistFromSpawn;
		bool bOnRoute;
		bool bIsTower;
	};
	TArray<FPlazaCandidate> Plazas;
	for (int32 I = 0; I < NumClearings; ++I)
	{
		if (I == Start || I == Rift) continue;
		const FVector2D Center = Clearings[I];
		const FVector2D Inward = (I == 1) ? FVector2D(1., 0.) : (Clearings[1] - Center).GetSafeNormal();
		const bool bOnRoute = LitRoute.ContainsByPredicate([I](const FRoad* Road) { return Road->A == I || Road->B == I; });
		const bool bIsTower = WatchtowerDoorways.ContainsByPredicate([&](const TPair<FVector2D, FVector2D>& Door)
		{
			return FVector2D::Distance(Door.Key, Center) < 1500.;
		});
		Plazas.Add(FPlazaCandidate{I, Center, Inward, FVector2D::Distance(Spawn, Center), bOnRoute, bIsTower});
	}

	auto PlaceOnPlazaVerge = [&](const FPlazaCandidate& Plaza, EDuckStationAction Action) -> bool
	{
		for (double Radius : {740., 940., 1140., 600.})
		{
			for (double Angle : {90., -90., 62., -62., 118., -118., 38., -38., 145., -145.})
			{
				const FVector2D XY = Plaza.Center + Plaza.Inward.GetRotated(Angle) * Radius;
				if (TryPlaceForge(Action, XY, Plaza.Center)) return true;
			}
		}
		return false;
	};

	auto PlaceForgeWithFallbacks = [&](EDuckStationAction Action, int32& InOutUsedClearing, bool bPreferOnRoute)
	{
		Plazas.StableSort([&](const FPlazaCandidate& A, const FPlazaCandidate& B)
		{
			const bool bAUsed = (A.Index == InOutUsedClearing);
			const bool bBUsed = (B.Index == InOutUsedClearing);
			if (bAUsed != bBUsed) return !bAUsed;
			if (A.bIsTower != B.bIsTower) return !A.bIsTower;
			if (A.bOnRoute != B.bOnRoute) return bPreferOnRoute ? A.bOnRoute : !A.bOnRoute;
			return A.DistFromSpawn < B.DistFromSpawn;
		});

		for (const FPlazaCandidate& Plaza : Plazas)
		{
			if (PlaceOnPlazaVerge(Plaza, Action))
			{
				InOutUsedClearing = Plaza.Index;
				return;
			}
		}

		// Fallback 1: road verges (lit route first for UpgradeWeapon, all roads otherwise)
		if (bPreferOnRoute)
		{
			for (const FRoad* Road : LitRoute)
			{
				for (double Fraction : {0.46, 0.64, 0.30, 0.78})
				{
					const FVector2D Stop = Road->At(Fraction);
					const FVector2D Across = Road->Direction(Fraction).GetRotated(90.);
					for (double Offset : {580., -580., 840., -840.})
					{
						if (TryPlaceForge(Action, Stop + Across * Offset, Stop)) return;
					}
				}
			}
		}
		for (double Fraction : {0.50, 0.34, 0.68})
		{
			for (const FRoad& Road : Roads)
			{
				const FVector2D Stop = Road.At(Fraction);
				const FVector2D Across = Road.Direction(Fraction).GetRotated(90.);
				for (double Offset : {580., -580., 840., -840.})
				{
					if (TryPlaceForge(Action, Stop + Across * Offset, Stop)) return;
				}
			}
		}

		// Fallback 2: golden-angle hill sweep with all safety & sightline checks intact
		for (int32 Step = 0; Step < 240; ++Step)
		{
			const double Radius = 3400. + (Step % 8) * 1450.;
			const FVector2D XY = Forward.GetRotated(Step * 137.508) * Radius;
			if (TryPlaceForge(Action, XY, FVector2D::ZeroVector)) return;
		}
	};

	int32 FirstForgeClearing = INDEX_NONE;
	PlaceForgeWithFallbacks(EDuckStationAction::UpgradeWeapon, FirstForgeClearing, true);
	PlaceForgeWithFallbacks(EDuckStationAction::ForgeRandomRelic, FirstForgeClearing, false);

	// Shops stand by the clearings, the first ones closest to the start.
	Plazas.Sort([](const FPlazaCandidate& A, const FPlazaCandidate& B) { return A.DistFromSpawn < B.DistFromSpawn; });
	auto PlaceShop = [&](int32 Shop)
	{
		for (int32 I = 0; I < Plazas.Num(); ++I)
		{
			const FPlazaCandidate& Plaza = Plazas[(I + Plazas.Num() * Shop / ShopTarget) % Plazas.Num()];
			for (double Radius : {900., 1150., 1400., 1700.})
			{
				for (double Angle : {65., -65., 100., -100., 40., -40., 140., -140.})
				{
					if (TryPlaceShop(Plaza.Center + Plaza.Inward.GetRotated(Angle) * Radius, Plaza.Center)) return;
				}
			}
		}
		for (int32 Step = 0; Step < 240; ++Step)
		{
			if (TryPlaceShop(Forward.GetRotated(Step * 137.508) * (3400. + (Step % 8) * 1450.), FVector2D::ZeroVector)) return;
		}
		UE_LOG(LogTemp, Warning, TEXT("No room for shop %d in stage %d"), Shop + 1, StageIndex);
	};
	for (int32 Shop = 0; Shop < ShopTarget; ++Shop) PlaceShop(Shop);
}
