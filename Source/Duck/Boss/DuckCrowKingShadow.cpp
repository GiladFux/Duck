#include "Boss/DuckCrowKing.h"
#include "Boss/DuckCrowKingShared.h"
#include "Boss/DuckCrowShadow.h"
#include "Boss/DuckFoxMark.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Stage/DuckWorldBuilder.h"
#include "EngineUtils.h"

/** Malcor and his shade, and what he keeps of it. */
namespace DuckShadow
{
	constexpr float RoundSlide = .38f;
	constexpr double RoundRadius = 900.;
	constexpr int32 Throws = 5;
	constexpr float ThrowWindup[Throws] = {.80f, .52f, .44f, .38f, .34f};
	constexpr float ThrowFlight[Throws] = {.60f, .48f, .40f, .35f, .32f};
	constexpr double TurnRate[Throws] = {34., 48., 60., 70., 80.};
	constexpr float ThrowDamage = .6f;

	constexpr float MirrorRadius = 660.f, MirrorSide = 67.5f, MirrorStand = 590.f;
	constexpr float SlamRadius = 470.f, SlamHeight = 60.f;

	constexpr float DevourMelt = .7f, DevourDamage = .7f;
	const FLinearColor EchoRed(1.f, .03f, .04f);
}

bool ADuckCrowKing::BeginShadow(ECrowAttack Next, ADuckPlayerCharacter& Target)
{
	if (!Shade.IsValid()) return false;
	++SinceSwap;
	DuetsShown |= 1u << (int32(Next) - int32(ECrowAttack::Juggle));
	switch (Next)
	{
	case ECrowAttack::Juggle: BeginJuggle(); return true;
	case ECrowAttack::Mirror: BeginMirror(); return true;
	case ECrowAttack::Devour: BeginDevour(); return true;
	default: return false;
	}
}

/** The three great duets come first, each once. After that they still come most of the time. Never the same one twice. */
ECrowAttack ADuckCrowKing::PickShadow()
{
	TArray<TPair<ECrowAttack, float>, TInlineAllocator<8>> Options;
	float Sum = 0.f;
	auto Offer = [&](ECrowAttack Option, float Weight)
	{
		if (int32(Option) == LastAttack) return;
		Options.Emplace(Option, Weight);
		Sum += Weight;
	};
	for (ECrowAttack Option : {ECrowAttack::Juggle, ECrowAttack::Mirror, ECrowAttack::Devour})
	{
		// While the shade is a flood, the one who stays has to be the one who bleeds.
		if (Option == ECrowAttack::Devour && Crowned != this) continue;
		const bool bShown = (DuetsShown >> (int32(Option) - int32(ECrowAttack::Juggle))) & 1;
		Offer(Option, bShown ? 5.f : 500.f);
	}
	Offer(ECrowAttack::Scissors, 2.f);
	Offer(ECrowAttack::Pincer, 1.f);
	Offer(ECrowAttack::Carousel, 1.f);
	float Roll = FMath::FRand() * Sum;
	for (const auto& Option : Options) if ((Roll -= Option.Value) <= 0.f) return Option.Key;
	return Options[0].Key;
}

void ADuckCrowKing::StrikeBoth(ECrowPose Pose, float Duration)
{
	Strike(Pose, Duration);
	if (Shade.IsValid()) Shade->GetBody()->Strike(uint8(Pose), Duration);
}

void ADuckCrowKing::PlaceShade(const FVector& Floor, const FVector& LookAt)
{
	if (!Shade.IsValid()) return;
	Glides.RemoveAll([this](const FGlide& Glide) { return Glide.Who == Shade; });
	Shade->SetActorLocationAndRotation(Floor + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.), (LookAt - Floor).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector).Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
	Shade->ForceNetUpdate();
}

// ---------------------------------------------------------------- Juggle

/** Between the two heroes they hunt, or around the only one. Wide enough to have both on the line. */
FVector ADuckCrowKing::RoundHub(double& OutRadius) const
{
	OutRadius = DuckShadow::RoundRadius;
	const ADuckPlayerCharacter* Focus = GetFocusTarget();
	const ADuckPlayerCharacter* Other = ShadeTarget();
	if (!Focus) return Feet();
	const FVector Mine = Focus->GetCharacterMovement()->GetActorFeetLocation();
	if (!Other || Other == Focus) return Mine;
	const FVector Theirs = Other->GetCharacterMovement()->GetActorFeetLocation();
	const double Apart = FVector::Dist2D(Mine, Theirs);
	// Too far from each other for one line: he takes his own.
	if (Apart > 1900.) return Mine;
	OutRadius = FMath::Clamp(Apart * .5 + 480., DuckShadow::RoundRadius, 1350.);
	return (Mine + Theirs) * .5;
}

void ADuckCrowKing::BeginJuggle()
{
	using namespace DuckShadow;
	After(0.f, [this]()
	{
		if (!Shade.IsValid()) return;
		Circuit.Hub = RoundHub(Circuit.Radius);
		const ADuckPlayerCharacter* Focus = GetFocusTarget();
		const ADuckPlayerCharacter* Other = ShadeTarget();
		// With two heroes each of them stands behind his own prey.
		FVector Out = Feet() - Circuit.Hub;
		if (Focus && Other && Focus != Other && Circuit.Radius > 0.)
		{
			const FVector Line = Focus->GetActorLocation() - Other->GetActorLocation();
			if (Line.Size2D() < 1900. && Line.Size2D() > 200.) Out = Line;
		}
		Circuit.Yaw = Out.GetSafeNormal2D(UE_SMALL_NUMBER, GetActorForwardVector()).Rotation().Yaw;
		Circuit.Rate = FMath::RandBool() ? 1. : -1.;
		const FVector Way = FRotator(0., Circuit.Yaw, 0.).Vector() * Circuit.Radius;
		StrikeBoth(ECrowPose::Hop, 0.f);
		FVector Mine, Theirs;
		if (!FindRoom(Circuit.Hub + Way, Mine)) Mine = Feet();
		if (!FindRoom(Circuit.Hub - Way, Theirs)) Theirs = Shade->GetCharacterMovement()->GetActorFeetLocation();
		Glide(*this, Mine, RoundSlide, ECrowGlide::Floor);
		Glide(*Shade, Theirs, RoundSlide, ECrowGlide::Floor);
		FaceNow(Circuit.Hub);
		Cry(TEXT("SFX_DashWhoosh"), .7f);
	});
	After(RoundSlide + .03f, [this]()
	{
		if (!Shade.IsValid()) return;
		// They keep walking, whatever they do with their hands.
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->SetMovementMode(MOVE_None);
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
		bAloft = true;
		Circuit.bOn = true;
		FActorSpawnParameters Params;
		Params.Owner = this;
		Juggled = GetWorld()->SpawnActor<ADuckCrowScythe>(Circuit.Hub, FRotator::ZeroRotator, Params);
		Juggled->SetLifeSpan(12.f);
	});
	float At = RoundSlide + .05f;
	for (int32 I = 0; I < Throws; ++I)
	{
		After(At, [this, I]()
		{
			if (!Shade.IsValid() || !Juggled.IsValid()) return;
			const bool bMine = I % 2 == 0;
			Circuit.Rate = FMath::Sign(Circuit.Rate) * TurnRate[I];
			(bMine ? GetCrow() : Shade->GetBody())->Strike(uint8(ECrowPose::Juggle), ThrowWindup[I]);
			// Whoever has just caught it is still turning with it; the other one opens his claws.
			(bMine ? Shade->GetBody() : GetCrow())->Strike(uint8(ECrowPose::Seize), ThrowWindup[I] + ThrowFlight[I]);
			if (bMine) Juggled->Throw(*this, *Shade, ThrowWindup[I], ThrowFlight[I]);
			else Juggled->Throw(*Shade, *this, ThrowWindup[I], ThrowFlight[I]);
			Cry(TEXT("SFX_ScytheThrow"), .8f + .1f * I, .7f);
		});
		After(At + ThrowWindup[I], [this, I]()
		{
			if (!Shade.IsValid()) return;
			MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ShardFan.SFX_ShardFan"), (I % 2 ? static_cast<AActor*>(Shade.Get()) : this)->GetActorLocation(), 1.f, .6f + .08f * I);
		});
		At += ThrowWindup[I] + ThrowFlight[I];
		After(At, [this, I]()
		{
			if (!Shade.IsValid()) return;
			const FVector Hand = (I % 2 ? GetActorLocation() : Shade->GetActorLocation()) + FVector(0., 0., 40.);
			MulticastSpawnVfx(Hand, DuckShadow::EchoRed, 40.f, 260.f, .22f, EDuckVfxShape::SphereBurst);
			MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ScytheCut.SFX_ScytheCut"), Hand, 1.f, .7f + .1f * I);
			if (I % 2 == 0) return;
			// Malcor rams it into the floor as he catches it. Leaving the line is not enough any more.
			Cry(TEXT("SFX_StoneSlam"), 1.05f, .9f);
			Shockwave(Feet(), 180.f, 2000.f, 1150.f, .5f);
		});
		At += .06f;
	}
	After(At + .12f, [this]()
	{
		if (Juggled.IsValid()) Juggled->Destroy();
		Circuit.bOn = false;
		Land();
		EndDuet(1.6f);
	});
}

void ADuckCrowKing::TickRound(float DeltaTime)
{
	using namespace DuckShadow;
	if (!Circuit.bOn) return;
	if (!Shade.IsValid()) { Circuit.bOn = false; Land(); return; }
	double Radius;
	const FVector Want = RoundHub(Radius);
	// The middle creeps after its prey, slower than anyone walks.
	FVector Step = (Want - Circuit.Hub).GetClampedToMaxSize2D(290. * DeltaTime);
	Step.Z = 0.;
	Circuit.Hub += Step;
	Circuit.Radius = FMath::FInterpConstantTo(Circuit.Radius, Radius, DeltaTime, 260.);
	Circuit.Yaw += Circuit.Rate * DeltaTime;
	auto Put = [&](ADuckEnemyCharacter& Who, double Yaw)
	{
		FVector Place = Circuit.Hub + FRotator(0., Yaw, 0.).Vector() * Circuit.Radius, Floor;
		// Around the piers, not through them: closer to the middle where the way is blocked
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(UDuckCrowBody::Radius, UDuckCrowBody::HalfHeight - 30.f);
		FHitResult Wall;
		const FVector Lift(0., 0., UDuckCrowBody::HalfHeight + 30.);
		const FVector Inner = FVector(Circuit.Hub.X, Circuit.Hub.Y, FloorZ()) + Lift, Outer = FVector(Place.X, Place.Y, FloorZ()) + Lift;
		if (GetWorld()->SweepSingleByObjectType(Wall, Inner, Outer, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), Shape) && !Wall.bStartPenetrating) Place = Wall.Location - Lift;
		if (!FindFloor(Place, Floor)) Floor = FVector(Place.X, Place.Y, FloorZ());
		const FVector Here = Who.GetCharacterMovement()->GetActorFeetLocation();
		const FVector Next = FMath::VInterpConstantTo(Here, Floor, DeltaTime, 1900.f);
		Who.SetActorLocationAndRotation(Next + FVector(0., 0., UDuckCrowBody::HalfHeight + 2.), FRotator(0., (Circuit.Hub - Next).Rotation().Yaw, 0.), false, nullptr, ETeleportType::TeleportPhysics);
	};
	Put(*this, Circuit.Yaw);
	Put(*Shade, Circuit.Yaw + 180.);
	if (!Juggled.IsValid() || !Juggled->IsFlying()) return;
	for (ADuckPlayerCharacter* Player : LivingPlayers())
	{
		if (!Juggled.IsValid()) return;
		if (Juggled->Touches(*Player, DeltaTime)) Hurt(*Player, ThrowDamage);
		if (IsDead()) return;
	}
}

// ---------------------------------------------------------------- Mirror

/** Both vanish and stand on two sides of their prey. Each cut takes the floor from his side of the free quarter to its far end. */
float ADuckCrowKing::MirrorCut(float At, float Gather, float Windup, int32 Number)
{
	using namespace DuckShadow;
	constexpr float Travel = .28f;
	After(At, [this, Gather]()
	{
		StrikeBoth(ECrowPose::Gather, Gather);
		Cry(TEXT("SFX_ShadowCast"), 1.2f, .9f);
	});
	After(At + Gather, [=, this]()
	{
		if (!Shade.IsValid()) return;
		// One after the other, when there are two of them
		const ADuckPlayerCharacter* Target = Number ? ShadeTarget() : GetFocusTarget();
		if (!Target) return;
		MirrorAt = Lead(*Target, .12f);
		FVector Floor;
		if (FindFloor(MirrorAt, Floor)) MirrorAt = Floor;
		// The free quarter must be open ground, and never where it was.
		TArray<double, TInlineAllocator<4>> Ways;
		if (Number) { const double Side = FMath::RandBool() ? 90. : -90.; Ways = {MirrorYaw + Side, MirrorYaw - Side, MirrorYaw + 180.}; }
		else { const double First = FMath::RandRange(0, 3) * 90. + 45.; Ways = {First, First + 90., First + 180., First + 270.}; }
		double Best = -1.;
		for (double Way : Ways)
		{
			const double Free = FMath::Min(500., ClearPath(MirrorAt, FRotator(0., Way, 0.).Vector(), 500.));
			if (Free <= Best + 1.) continue;
			Best = Free;
			MirrorYaw = Way;
		}
		FVector Mine, Theirs;
		const FVector Left = FRotator(0., MirrorYaw - 112.5, 0.).Vector(), Right = FRotator(0., MirrorYaw + 112.5, 0.).Vector();
		if (!FindRoom(MirrorAt + Left * MirrorStand, Mine)) Mine = Feet();
		if (!FindRoom(MirrorAt + Right * MirrorStand, Theirs)) Theirs = Shade->GetCharacterMovement()->GetActorFeetLocation();
		// Ring in ring, so that the free quarter is the only calm piece of floor
		for (float Share : {1.f, .68f, .36f}) for (const FVector& Way : {Left, Right}) WarnFan(MirrorAt, Way, MirrorRadius * Share, MirrorSide, Travel + Windup);
		const FVector Chest(0., 0., UDuckCrowBody::HalfHeight);
		for (const auto& [From, To] : {TPair<FVector, FVector>(GetActorLocation(), Mine + Chest), TPair<FVector, FVector>(Shade->GetActorLocation(), Theirs + Chest)})
		{
			Swarms.Add(ADuckCrowSwarm::Begin(*this, EDuckCrowSwarm::Stream, From, {To}, float(FMath::Max(200., FVector::Dist(From, To))) / Travel));
			MulticastSpawnVfx(From, GetSpellColor(), 60.f, 260.f, .3f, EDuckVfxShape::SphereBurst);
		}
		Body->SetGone(true);
		Shade->GetBody()->SetGone(true);
		Cry(TEXT("SFX_PhantomStep"), .8f);
		After(GetAttackTime() + Travel, [=, this]()
		{
			if (!Shade.IsValid()) return;
			Blink(Mine);
			FaceNow(MirrorAt);
			PlaceShade(Theirs, MirrorAt);
			Body->SetGone(false);
			Shade->GetBody()->SetGone(false);
			StrikeBoth(ECrowPose::Cross, Windup);
			Cry(TEXT("SFX_ScytheThrow"), .7f, .8f);
		});
	});
	const float Blow = At + Gather + Travel + Windup;
	After(Blow, [this]()
	{
		Cry(TEXT("SFX_ScytheCut"), .6f);
		if (Shade.IsValid()) MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ScytheCut.SFX_ScytheCut"), Shade->GetActorLocation(), 1.f, .8f);
		const FVector Open = FRotator(0., MirrorYaw, 0.).Vector();
		for (ADuckPlayerCharacter* Player : LivingPlayers())
		{
			const FVector To = Player->GetCharacterMovement()->GetActorFeetLocation() - MirrorAt;
			if (To.Size2D() > MirrorRadius + 25. || To.Z > 190. || To.Z < -160.) continue;
			// Both blades meet over the middle. One of them is enough.
			if (To.Size2D() > 90. && FVector::DotProduct(To.GetSafeNormal2D(), Open) > FMath::Cos(FMath::DegreesToRadians(112.5 - MirrorSide))) continue;
			if (!HasSight(MirrorAt + FVector(0., 0., 90.), *Player)) continue;
			Hurt(*Player, .8f);
			if (IsDead()) return;
		}
	});
	return Blow;
}

void ADuckCrowKing::BeginMirror()
{
	using namespace DuckShadow;
	float End = MirrorCut(0.f, .28f, .62f, 0);
	End = MirrorCut(End + .24f, .18f, .58f, 1);
	// Both come at once, and there is no free quarter.
	constexpr float Slide = .28f, Windup = .84f;
	After(End + .34f, [this]()
	{
		const ADuckPlayerCharacter* Target = GetFocusTarget();
		if (!Target || !Shade.IsValid()) return;
		MirrorAt = Lead(*Target, .15f);
		FVector Floor;
		if (FindFloor(MirrorAt, Floor)) MirrorAt = Floor;
		WarnFan(MirrorAt, FVector::ForwardVector, SlamRadius, 180.f, Slide + Windup);
		const FVector Way = (Feet() - MirrorAt).GetSafeNormal2D(UE_SMALL_NUMBER, GetActorRightVector());
		StrikeBoth(ECrowPose::Hop, 0.f);
		FVector Mine, Theirs;
		if (FindRoom(MirrorAt + Way * 350., Mine)) { FaceNow(MirrorAt); Glide(*this, Mine, Slide, ECrowGlide::Floor); }
		if (FindRoom(MirrorAt - Way * 350., Theirs)) Glide(*Shade, Theirs, Slide, ECrowGlide::Floor);
		Cry(TEXT("SFX_DuckQuack"), .42f, 1.1f);
	});
	After(End + .34f + Slide + .02f, [this]()
	{
		if (!Shade.IsValid()) return;
		FaceNow(MirrorAt);
		Shade->SetActorRotation((MirrorAt - Shade->GetActorLocation()).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector).Rotation());
		StrikeBoth(ECrowPose::Clap, Windup - .02f);
	});
	After(End + .34f + Slide + Windup, [this]()
	{
		Cry(TEXT("SFX_StoneSlam"), 1.f);
		Cry(TEXT("SFX_GaleCast"), .7f);
		MulticastSpawnVfx(MirrorAt + FVector(0., 0., 20.), EchoRed, 90.f, SlamRadius, .3f, EDuckVfxShape::ImpactWave);
		MulticastSpawnVfx(MirrorAt + FVector(0., 0., 30.), GetSpellColor(), 90.f, SlamRadius, .32f, EDuckVfxShape::ShockwaveRing);
		// It stays close to the floor: whoever is in the air lets it pass below.
		HitFan(MirrorAt, FVector::ForwardVector, SlamRadius, 180.f, SlamHeight, .9f, 600.f);
	});
	After(End + .34f + Slide + Windup + .3f, [this]() { EndDuet(1.5f); });
}

// ---------------------------------------------------------------- Devour

void ADuckCrowKing::BeginDevour()
{
	using namespace DuckShadow;
	using G = ADuckCrowGloom;
	BitesDone = 0;
	constexpr float Start = .38f;		// The flood begins while the shade still sinks
	After(0.f, [this]()
	{
		if (!Shade.IsValid()) return;
		Aim();
		Strike(ECrowPose::Summon, .6f);
		Shade->GetBody()->Strike(uint8(ECrowPose::Devour), DevourMelt);
		Cry(TEXT("SFX_ShadowCast"), .55f);
	});
	After(Start, [this]()
	{
		if (!Shade.IsValid()) return;
		const FVector From = Shade->GetCharacterMovement()->GetActorFeetLocation();
		// Inside the storm, on open floor
		auto Find = [this](const FVector& Near, const TArray<FVector_NetQuantize>& Others, int32 Step, double Apart, FVector& Out)
		{
			FVector Floor;
			FVector Spot = Near - ArenaCenter;
			Spot = ArenaCenter + FVector(Spot.X, Spot.Y, 0.).GetClampedToMaxSize2D(G::Reach - 650.);
			Spot.Z = FloorZ();
			if (!FindRoom(Spot, Floor) || FVector::Dist2D(Floor, Spot) > 300.) return false;
			for (int32 I = Step; I < Others.Num(); I += G::Bites) if (FVector::Dist2D(Floor, FVector(Others[I])) < Apart) return false;
			Out = Floor;
			return true;
		};
		TArray<FVector_NetQuantize> Spots;
		auto AddIsland = [&](const FVector& Near, double Far)
		{
			const double First = FMath::FRand() * 360.;
			for (int32 Try = 0; Try < 12; ++Try)
			{
				FVector A, B, C;
				const FVector Way = FRotator(0., First + Try * 30., 0.).Vector();
				if (!Find(Near + Way * Far, Spots, 0, 820., A)) continue;
				// Each walks away twice, round a bend
				const double Bend = FMath::RandBool() ? 1. : -1.;
				bool bFound = false;
				for (double Turn : {100., 60., 150., -100., 0.})
				{
					const FVector Go = Way.RotateAngleAxis(Turn * Bend, FVector::UpVector);
					if (!Find(A + Go * 400., Spots, 1, 640., B) || FVector::Dist2D(A, B) > 560.) continue;
					if (!Find(B + Go.RotateAngleAxis(70. * Bend, FVector::UpVector) * 360., Spots, 2, 540., C) || FVector::Dist2D(B, C) > 520.) continue;
					bFound = true;
					break;
				}
				if (!bFound) continue;
				Spots.Append({A, B, C});
				return;
			}
		};
		// One within reach of every hero, and one or two more
		const TArray<ADuckPlayerCharacter*> Heroes = LivingPlayers();
		for (const ADuckPlayerCharacter* Hero : Heroes)
		{
			const FVector Foot = Hero->GetCharacterMovement()->GetActorFeetLocation();
			bool bNear = false;
			for (int32 I = 0; I < Spots.Num(); I += G::Bites) bNear |= FVector::Dist2D(Foot, FVector(Spots[I])) < 900.;
			if (!bNear) AddIsland(Foot, 640.);
		}
		for (int32 I = 0; I < 2 && Spots.Num() < 5 * G::Bites; ++I)
			if (!Heroes.IsEmpty()) AddIsland(Heroes[I % Heroes.Num()]->GetCharacterMovement()->GetActorFeetLocation(), 1150.);
		if (Spots.IsEmpty()) { EndDuet(.3f); return; }
		// Where the shade will stand up again: where it went down
		const FTransform Place(From);
		auto* Flood = GetWorld()->SpawnActorDeferred<G>(G::StaticClass(), Place, this, this, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Flood->Spots = Spots;
		Flood->Home = From;
		Flood->StartTime = GetWorld()->GetTimeSeconds();
		Flood->SetLifeSpan(G::Gone + .1f);
		Flood->FinishSpawning(Place);
		Gloom = Flood;
	});
	After(DevourMelt, [this]()
	{
		if (!Shade.IsValid()) return;
		Shade->GetBody()->SetGone(true);
		MulticastSpawnVfx(Shade->GetActorLocation() - FVector(0., 0., 190.), GetSpellColor(), 60.f, 700.f, .5f, EDuckVfxShape::ShockwaveRing);
		Cry(TEXT("SFX_PhantomStep"), .5f);
	});
	for (int32 I = 0; I < G::Bites; ++I)
	{
		// It growls before it bites.
		After(Start + G::BiteTimes[I] - .9f, [this, I]() { Cry(TEXT("SFX_BossTelegraph"), .55f + .1f * I); });
		// The light is the whole answer: nothing else may drive his prey off an island before the next bite.
		if (I + 1 < G::Bites) After(Start + G::BiteTimes[I] + 1.25f, [this]() { Aim(); Strike(ECrowPose::Summon, .3f); });
	}
	After(Start + G::Recede, [this]() { Cry(TEXT("SFX_ShadowCast"), .9f); });
	After(Start + G::Gone - .12f, [this]()
	{
		if (!Shade.IsValid()) return;
		if (const ADuckPlayerCharacter* Target = ShadeTarget()) PlaceShade(Shade->GetCharacterMovement()->GetActorFeetLocation(), Target->GetActorLocation());
		Shade->GetBody()->SetGone(false);
		Shade->GetBody()->Strike(uint8(ECrowPose::Emerge), .4f);
		MulticastSpawnVfx(Shade->GetActorLocation(), GetSpellColor(), 60.f, 340.f, .35f, EDuckVfxShape::SphereBurst);
	});
	After(Start + G::Gone + .3f, [this]() { EndDuet(1.6f); });
}

// ---------------------------------------------------------------- Scissors

/** He and his shade bring their blades down at once, over the same hero from two sides. With two heroes each has his own. */
float ADuckCrowKing::BothChop(float At, float Windup, double Side)
{
	using namespace DuckCrow;
	constexpr float Slide = .28f;
	After(At, [this, Side]()
	{
		const ADuckPlayerCharacter* Mine = Aim();
		const ADuckPlayerCharacter* Theirs = ShadeTarget();
		if (!Mine || !Theirs || !Shade.IsValid()) return;
		StrikeBoth(ECrowPose::Hop, 0.f);
		Cry(TEXT("SFX_DashWhoosh"), .8f, .8f);
		const FVector Prey = Lead(*Mine, .2f), Other = Lead(*Theirs, .2f);
		const FVector Out = (Feet() - Prey).GetSafeNormal2D(UE_SMALL_NUMBER, -GetActorForwardVector());
		FVector Floor;
		if (FindRoom(Prey + Out * 430., Floor)) Glide(*this, Floor, Slide, ECrowGlide::Floor);
		if (FindRoom(Other + Out.RotateAngleAxis(85. * Side, FVector::UpVector) * 430., Floor)) Glide(*Shade, Floor, Slide, ECrowGlide::Floor);
	});
	After(At + Slide + .03f, [this, Windup]()
	{
		const ADuckPlayerCharacter* Theirs = ShadeTarget();
		if (!Aim() || !Theirs || !Shade.IsValid()) return;
		const FVector Foot = Shade->GetCharacterMovement()->GetActorFeetLocation();
		Shade->SetActorRotation((Theirs->GetActorLocation() - Foot).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector).Rotation());
		StrikeBoth(ECrowPose::Chop, Windup);
		WarnLane(Feet(), Feet() + GetActorForwardVector() * ChopLength, ChopWidth, Windup);
		WarnLane(Foot, Foot + Shade->GetActorForwardVector() * ChopLength, ChopWidth, Windup);
		Cry(TEXT("SFX_DuckQuack"), .45f, .9f);
	});
	After(At + Slide + .03f + Windup, [this]()
	{
		if (!Shade.IsValid()) return;
		Cry(TEXT("SFX_StoneSlam"), 1.1f);
		const FVector Foot = Shade->GetCharacterMovement()->GetActorFeetLocation();
		for (const auto& [From, Way] : {TPair<FVector, FVector>(Feet(), GetActorForwardVector()), TPair<FVector, FVector>(Foot, Shade->GetActorForwardVector())})
		{
			MulticastSpawnVfx(From + Way * 380., GetSpellColor(), 60.f, 300.f, .35f, EDuckVfxShape::ShockwaveRing);
			HitLane(From, From + Way * ChopLength, ChopWidth, 190.f, .5f, 0.f);
			if (IsDead()) return;
		}
	});
	return At + Slide + .03f + Windup;
}

// ---------------------------------------------------------------- What he keeps

/** The shade goes back where it came from, for good. His wings close over it. */
float ADuckCrowKing::Swallow()
{
	constexpr float Seconds = .58f;
	const FVector From = ShadeWas.IsZero() ? Feet() + GetActorRightVector() * 750. : ShadeWas;
	Ghosts.RemoveAll([](const auto& Ghost) { return !Ghost.IsValid(); });
	while (Ghosts.Num() < 2) Ghosts.Add(ADuckCrowEcho::Begin(*this));
	FaceNow(From);
	Ghosts[0]->FlyInto(From, Feet() + FVector(0., 0., 120.), Seconds);
	Strike(ECrowPose::Clap, Seconds);
	Cry(TEXT("SFX_PhantomStep"), .45f);
	After(Seconds, [this]()
	{
		Cry(TEXT("SFX_ObsidianShatter"), .5f);
		MulticastSpawnVfx(GetActorLocation(), DuckShadow::EchoRed, 420.f, 60.f, .3f, EDuckVfxShape::SphereBurst);
		MulticastSpawnVfx(Feet() + FVector(0., 0., 30.), DuckShadow::EchoRed, 90.f, 620.f, .4f, EDuckVfxShape::ShockwaveRing);
	});
	return Seconds + .1f;
}

void ADuckCrowKing::EchoFan(ECrowPose Pose, float Radius, float HalfAngle, float Damage, float Delay)
{
	BeginEcho(Pose, {Feet(), GetActorForwardVector(), Delay, Radius, HalfAngle, Damage, true});
}

void ADuckCrowKing::EchoLane(ECrowPose Pose, float Length, float HalfWidth, float Damage, float Delay)
{
	BeginEcho(Pose, {Feet(), GetActorForwardVector(), Delay, Length, HalfWidth, Damage, false});
}

void ADuckCrowKing::BeginEcho(ECrowPose Pose, FEcho Echo)
{
	if (!HasAuthority() || BossPhase != 4 || IsDead()) return;
	// As quick as the light makes him, but never too quick to answer
	Echo.Left = FMath::Max(.5f, Fervor(Echo.Left));
	Ghosts.RemoveAll([](const auto& Ghost) { return !Ghost.IsValid(); });
	auto* Free = Ghosts.FindByPredicate([](const auto& Ghost) { return Ghost->IsFree(); });
	// Two at once are enough. A third blow has none.
	if (!Free && Ghosts.Num() >= 2) return;
	ADuckCrowEcho* Ghost = Free ? Free->Get() : Ghosts.Add_GetRef(ADuckCrowEcho::Begin(*this)).Get();
	// A step beside him, or he would stand in front of it. It looks at the same spot.
	const double Side = Ghosts.Num() > 1 && Ghost == Ghosts[1].Get() ? 1. : -1.;
	const FVector Place = Echo.Place - Echo.Facing * 40. + FVector(-Echo.Facing.Y, Echo.Facing.X, 0.) * Side * 190.;
	Ghost->Repeat(Place, (Echo.Place + Echo.Facing * 420. - Place).GetSafeNormal2D().Rotation(), uint8(Pose), Echo.Left);
	ADuckFoxMark* Mark = Echo.bFan ? ADuckFoxMark::Fan(*this, Echo.Place, Echo.Facing, Echo.Reach, Echo.Width, Echo.Left)
		: ADuckFoxMark::Lane(*this, Echo.Place, Echo.Place + Echo.Facing * Echo.Reach, Echo.Width, Echo.Left);
	Mark->Tint = DuckShadow::EchoRed.ToFColor(true);
	EchoMarks.RemoveAll([](const auto& Old) { return !Old.IsValid(); });
	EchoMarks.Add(Mark);
	Echoes.Add(Echo);
}

// ---------------------------------------------------------------- Every frame

void ADuckCrowKing::TickShadow(float DeltaTime)
{
	using namespace DuckShadow;
	if (Shade.IsValid()) ShadeWas = Shade->GetCharacterMovement()->GetActorFeetLocation();
	TickRound(DeltaTime);
	if (IsDead()) return;

	if (const ADuckCrowGloom* Flood = Gloom.Get(); Flood && BitesDone < ADuckCrowGloom::Bites && Flood->GetAge() >= ADuckCrowGloom::BiteTimes[BitesDone])
	{
		++BitesDone;
		Cry(TEXT("SFX_ObsidianShatter"), .5f);
		Cry(TEXT("SFX_StoneSlam"), .7f);
		for (ADuckPlayerCharacter* Player : LivingPlayers())
		{
			const FVector Foot = Player->GetCharacterMovement()->GetActorFeetLocation();
			// Thorns as tall as a door, all over the floor of the hall
			if (Flood->IsLit(Foot) || Foot.Z - FloorZ() > 260. || FVector::Dist2D(Foot, ArenaCenter) > ADuckCrowGloom::Reach) continue;
			Hurt(*Player, DevourDamage, FVector(0., 0., 420.));
			if (IsDead() || !Gloom.IsValid()) return;
		}
	}

	for (int32 I = Echoes.Num() - 1; I >= 0; --I)
	{
		if ((Echoes[I].Left -= DeltaTime) > 0.f) continue;
		const FEcho Echo = Echoes[I];
		Echoes.RemoveAt(I);
		MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_ScytheCut.SFX_ScytheCut"), Echo.Place, .8f, .5f);
		if (Echo.bFan) HitFan(Echo.Place, Echo.Facing, Echo.Reach, Echo.Width, 190.f, Echo.Damage, 0.f);
		else HitLane(Echo.Place, Echo.Place + Echo.Facing * Echo.Reach, Echo.Width, 190.f, Echo.Damage, 0.f);
		if (IsDead()) return;
	}
}

void ADuckCrowKing::ClearShadow()
{
	Circuit.bOn = false;
	if (Juggled.IsValid()) Juggled->Destroy();
	if (Gloom.IsValid()) Gloom->Destroy();
	for (const auto& Mark : EchoMarks) if (Mark.IsValid()) Mark->Destroy();
	for (const auto& Ghost : Ghosts) if (Ghost.IsValid()) Ghost->Destroy();
	Juggled.Reset();
	Gloom.Reset();
	EchoMarks.Reset();
	Ghosts.Reset();
	Echoes.Reset();
	// An attack may end while the shade is out of sight.
	if (Shade.IsValid() && Shade->GetBody()->IsGone())
	{
		Shade->GetBody()->SetGone(false);
		Shade->GetBody()->Strike(uint8(ECrowPose::Roam));
	}
}
