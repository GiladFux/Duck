#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckBossBody.h"
#include "Boss/DuckDuelBoss.h"
#include "DuckCrowKing.generated.h"

class ADuckCrowEcho;
class ADuckCrowGloom;
class ADuckCrowKing;
class ADuckCrowScythe;
class ADuckCrowSpell;
enum class EDuckCrowSpell : uint8;
class ADuckCrowSun;
class UPointLightComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

enum class ECrowPose : uint8
{
	Roam, CutRight, CutLeft, Chop, Thrust, Throw, Hop, Clap, Gather, Emerge, Roar, TakeOff, Fly, Perch, Dive, DiveLand, Summon, Toss, Catch, Drink, Worn, Tumble, Death, Sit, Rise,
	Hurl, Snatch, Conduct, Vanish, Claw, Pull, Stuck,	// The blade and the murder
	Juggle, Cross, Devour, Seize,		// The shadow
	Point, Sweep, Ascend,				// The dawn
	Count
};

/** Where his hands, blade, feet and wings are. Hands are in the space of the chest, feet in that of the body. */
struct FCrowStance
{
	FVector Hand = FVector(8., 60., -26.);		// Right hand
	FVector Blade = FVector(-.9, .34, -.26);	// Where the blade points
	FVector Edge = FVector(0., 0., -1.);		// Where its edge looks
	FVector Free = FVector(16., -58., -22.);	// Left hand, when it does not hold the pole
	float Grip = 0.f;							// 1: the left hand holds the pole too
	FVector Hips = FVector(0., 0., -12.);
	FRotator HipsTurn = FRotator::ZeroRotator;
	FRotator Chest = FRotator(-6.f, 0.f, 0.f);
	FRotator Head = FRotator::ZeroRotator;
	FVector FootL = FVector(8., -26., 0.);
	FVector FootR = FVector(-12., 26., 0.);
	float Wings = 0.f;							// 0 folded, 1 open
	float Lift = 0.f;							// Degrees above the horizon
	float Sweep = 0.f;							// Degrees back
	float Jaw = 0.f;
	float Cape = 0.f;							// Degrees away from his back
	float Glow = 0.f;
	FRotator Turn = FRotator::ZeroRotator;		// Of the whole body
	FVector Move = FVector::ZeroVector;
};

/** Malcor: a crow of three and a half metres who wears the broken shell of a golden egg. Limbs are bent from where hands and feet should be. */
UCLASS()
class DUCK_API UDuckCrowBody : public UDuckBossBody
{
	GENERATED_BODY()

public:
	static constexpr float Radius = 95.f;
	static constexpr float HalfHeight = 205.f;
	/** Added to the stage of whoever does not wear the crown: a dull body without a light */
	static constexpr uint8 Bare = 16;
	/** The same while his blade is out of his hand */
	static constexpr uint8 Unarmed = 32;

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	/** Where feathers leave his left hand */
	FVector GetHandPlace() const;
	/** At once full of the golden light, or empty. Otherwise that takes its time. */
	/** How high the seat of his throne is above the place of his feet, and how far behind it (SM_Arena_Throne) */
	static constexpr double SeatHeight = 128., SeatBack = 84.;
	void SetGilt(float Share) { Gilt = Share; Paint(); }
	/** How much of the light still reaches him in the last phase, 0 to 1. He glows, burns and strikes as wide as that. */
	void SetFire(float Share) { Fire = Share; }

protected:
	virtual void Describe(TArray<FDuckJoint>& Out) const override;
	virtual void Compose(FDuckBossKey& Key, uint8 Pose, float Time, float Duration) const override;
	virtual float BlendInto(uint8 Pose) const override;
	virtual void OnStage(uint8 InStage) override;

	FCrowStance Roam() const;
	FCrowStance StanceAt(ECrowPose Pose, float Time, float Duration) const;
	void Apply(const FCrowStance& Stance, FDuckBossKey& Key) const;

	void ClearView();
	void Paint();
	float Gilt = 0.f;		// How much of the light he has drunk
	float Fire = 1.f;
	bool IsBare() const { return (Stage & Bare) != 0; }
	int32 GetPhase() const { return Stage & 15; }

	uint8 Stage = 1;
	bool bCleared = false;
	mutable float Shine = 0.f;
	/** What a material looked like before a phase painted it */
	struct FSkin { TWeakObjectPtr<UMaterialInstanceDynamic> Skin; FLinearColor Base, Accent, Shine; float Light; };
	TArray<FSkin> Looks;
	UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Halo;
};

UENUM()
enum class EDuckCrowSwarm : uint8
{
	Darts,		// Feathers on their way from his hand into the floor
	Stream,		// The crows he turns into, on their way to a feather
	Crown,		// The crown, from one head to the other
	Row			// A front of crows with gaps, from one side of the hall to the other
};

/** What he lets fly. All of it follows from the time it began, so each machine draws it alone. He deals the damage. */
UCLASS()
class DUCK_API ADuckCrowSwarm : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowSwarm();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(Replicated) EDuckCrowSwarm Kind = EDuckCrowSwarm::Darts;
	UPROPERTY(Replicated) double StartTime = 0.;
	UPROPERTY(Replicated) TArray<FVector_NetQuantize> Goals;
	UPROPERTY(Replicated) float Speed = 3800.f;
	UPROPERTY(Replicated) float Delay = 0.f;		// They gather for this long before they set out
	UPROPERTY(Replicated) float Shift = 0.f;		// Moves the gaps of a row sideways
	UPROPERTY(Replicated) bool bGolden = false;

	// A row: blocks of crows with gaps between them, seen from its middle line
	static constexpr int32 RowBlocks = 5;
	static constexpr float RowPeriod = 1100.f;
	static constexpr float RowHalf = 330.f;
	static double RowBlock(int32 Index, float Shift) { return (Index - RowBlocks / 2) * RowPeriod + Shift; }

	static ADuckCrowSwarm* Begin(ADuckCrowKing& King, EDuckCrowSwarm Kind, const FVector& From, const TArray<FVector>& Goals, float Speed, float Delay = 0.f, float Shift = 0.f);
	float GetAge() const;
	/** True once for each player that a feather touches between the last frame and this one */
	bool Touches(const ADuckPlayerCharacter& Player, float DeltaTime);

protected:
	FVector GetPlace(int32 Index, float Age) const;
	void Draw();
	static void AddBird(TArray<FTransform>& Birds, TArray<FTransform>& Feathers, const FTransform& Bird, float Beat);
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Bodies;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Wings;
	TSet<TWeakObjectPtr<const AActor>> Touched;
};

/** One of his feathers, stuck in the floor. He can step out of it, until the heroes have cut it down. It is worth nothing. */
UCLASS()
class DUCK_API ADuckCrowRoad : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckCrowRoad();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual bool IsBurrowed() const override { return IsHidden() || Super::IsBurrowed(); }
	virtual bool IsIllusion() const override { return true; }
	virtual void PlayHitFlash(FLinearColor FlashColor) override { Flash = 1.f; }

	static constexpr float HalfHeight = 115.f;
	static constexpr int32 HitsToBreak = 3;

	static ADuckCrowRoad* Plant(ADuckCrowKing& King, const FVector& Floor, float Yaw);
	FVector GetFloor() const { return GetActorLocation() - FVector(0., 0., HalfHeight); }
	bool IsStanding() const { return !IsHidden(); }
	/** Lights up: he will step out of this one in so many seconds */
	void Call(float Seconds);
	void Break();

protected:
	UPROPERTY(VisibleAnywhere, Category = "Crow") TObjectPtr<UStaticMeshComponent> Feather;
	UPROPERTY(Replicated) float CallSeconds = 0.f;
	UPROPERTY(ReplicatedUsing = OnRep_Called) uint8 Called = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Hits) uint8 Hits = 0;
	UFUNCTION() void OnRep_Called() { CallAge = 0.f; }
	UFUNCTION() void OnRep_Hits() { Flash = 1.f; }

	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins;
	TArray<float> Lights;
	float CallAge = 1000.f;
	float Age = 0.f;
	float Flash = 0.f;
	double LastHit = 0.;

	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override { Break(); }
};

/** His second self, torn from his cloak. Whoever of the two wears the crown can be hurt; what hits this one counts for him. */
UCLASS()
class DUCK_API ADuckCrowShade : public ADuckEnemyCharacter
{
	GENERATED_BODY()

public:
	ADuckCrowShade();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsBurrowed() const override { return Body->IsGone() || Super::IsBurrowed(); }
	virtual bool IsIllusion() const override { return !bCrowned; }
	virtual void PlayHitFlash(FLinearColor FlashColor) override { Body->FlashHit(FlashColor); }

	static ADuckCrowShade* Tear(ADuckCrowKing& King, const FVector& Floor);
	UDuckCrowBody* GetBody() const { return Body; }
	void SetCrowned(bool bNow);

protected:
	UPROPERTY(VisibleAnywhere, Category = "Crow") TObjectPtr<UDuckCrowBody> Body;
	bool bCrowned = false;		// Server only
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override {}
};

/** A bit of the light that he drank. Blows shake it out of him; whoever picks it up glows, and their next blow fells him. */
UCLASS()
class DUCK_API ADuckCrowSpark : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowSpark();
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	static ADuckCrowSpark* Shake(ADuckCrowKing& King, const FVector& Floor);

	UPROPERTY(Replicated) TObjectPtr<AActor> Carrier;
	static constexpr float LieSeconds = 11.f;
	static constexpr float CarrySeconds = 14.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Crow") TObjectPtr<UStaticMeshComponent> Core;
	UPROPERTY(VisibleAnywhere, Category = "Crow") TObjectPtr<UPointLightComponent> Light;
	UPROPERTY(Replicated) FVector_NetQuantize From = FVector::ZeroVector;	// It flies from here to its place
	float Age = 0.f;
	float CarryAge = 0.f;
};

/** The rays from the cage of the egg into his back. Each strike with a spark puts one out. */
UCLASS()
class DUCK_API ADuckCrowDawn : public AActor
{
	GENERATED_BODY()

public:
	ADuckCrowDawn();
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	static constexpr int32 MostRays = 4;
	UPROPERTY(Replicated) int32 Lit = 0;
	UPROPERTY(Replicated) TObjectPtr<ADuckCrowKing> King;

protected:
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Rays;
	/** One burning feather behind his head and one flame on his blade for each ray */
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Plumes;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Flames;
	void DrawFire();
	float Thick[MostRays] = {};
	float Age = 0.f;
};

enum class ECrowAttack : int32
{
	None,
	Chain,		// Three cuts, the last one late
	Plant,		// Throws feathers that stay in the floor
	Road,		// Bursts into crows and steps out of a feather
	Lunge,		// Legacy test ID for the sidestepping feather volley
	Clap,		// Both wings, for whoever hugs him
	Dive,		// Takes off and swoops along two lanes
	Rows,		// Calls rows of crows from high up, then swoops
	Pincer,		// Blade, dart, then the falling scythe
	Scissors,	// A chop between two volleys
	Carousel,	// The shade circles as Malcor closes in
	Swap,		// The crown flies to the other head
	Sunburst,	// Golden feathers to all sides, three times, each time through the gaps of the last
	// The blade and the murder (DuckCrowKingBlade.cpp)
	Reaper,		// The scythe flies out, circles and comes back to his hand
	Web,		// Violet threads between his feathers, snapping one after the other
	Maelstrom,	// A storm of crows whose arms turn round the hall
	Nightfall,	// Out of sight into the dark, and down again on whoever his shadow follows
	// The shadow (DuckCrowKingShadow.cpp)
	Juggle,		// The scythe flies between him and his shade
	Mirror,		// Both strike the same cross, from two sides
	Devour,		// The shade drinks the floor dark but for a few islands
	// The dawn (DuckCrowKingDawn.cpp)
	Sundial,	// A beam from the cage turns through the hall
	Wings,		// Two golden wings, one half of the hall after the other
	Sunfall,	// Drops of the sun, then he himself
	Beg			// Without a ray left he turns to the cage and begs for one. Blows break it off.
};

enum class ECrowGlide : uint8
{
	Floor,		// Along the ground
	Air,		// Straight through the air, and stays up there
	Swoop,		// Down to the ground and along it
	SwoopUp		// The same, and up again at the end
};

/**
 * The last boss. He stole the Golden Egg and lives off its light. His feathers are his roads: he steps out of any that still
 * stands, always after it has lit up, and falls out of it when the heroes break it in time.
 */
UCLASS()
class DUCK_API ADuckCrowKing : public ADuckDuelBoss
{
	GENERATED_BODY()

public:
	ADuckCrowKing();
	virtual void InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter) override;
	/** Violet to the end. Gold would be lost on the floor of the hall at dawn. */
	virtual FLinearColor GetMarkColor() const override { return FLinearColor(.72f, .12f, 1.f); }

	UDuckCrowBody* GetCrow() const;
	ECrowAttack GetCrowAttack() const { return ECrowAttack(Attack); }
	TArray<ADuckCrowRoad*> GetRoads() const;
	static constexpr int32 MostRoads = 6;
	ADuckCrowShade* GetShade() const { return Shade.Get(); }
	/** Whoever the shade currently targets: the nearest other hero in co-op, or the focus target alone. */
	ADuckPlayerCharacter* ShadeTarget() const;
	ADuckPlayerCharacter* GetShadeTarget() const { return ShadeTarget(); }
	/** Whoever can be hurt: he, or in the third phase the self that wears the crown. Nobody while it flies. */
	ADuckEnemyCharacter* GetCrowned() const { return Crowned; }
	virtual const AActor* GetCompassPoint() const override { return Crowned ? static_cast<const AActor*>(Crowned.Get()) : this; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	/** What hits his crowned second self hurts him. */
	int32 GetRays() const { return Dawn.IsValid() ? Dawn->Lit : 0; }
	TArray<ADuckCrowSpark*> GetSparks() const;
	void TakeForShade(AActor* InstigatorActor, float Damage, bool bWasCrit, const FVector& HitLocation);
	/** For tests and pictures: plants one feather and begins to step out of it */
	bool ForceRoad(const FVector& Floor, ECrowAttack Next = ECrowAttack::Road);
	/** For tests and pictures: so many rays reach him */
	void ForceRays(int32 Count);
	/** Each ray makes him quicker, without any he is slow. Never below what one can answer. */
	float Fervor(float Windup) const;

protected:
	virtual TConstArrayView<float> PhaseStarts() const override;
	virtual int32 PickAttack(ADuckPlayerCharacter& Target, double Distance) override;
	virtual bool BeginAttack(int32 Next, ADuckPlayerCharacter& Target) override;
	virtual float BeginPhase(int32 Phase) override;
	virtual void Appear(bool bSeen) override;
	virtual float Pause() const override { return BossPhase == 4 ? .75f - .135f * GetRays() : BossPhase <= 2 ? .2f : .27f; }
	virtual void Stalk(ADuckPlayerCharacter& Target, float DeltaTime) override;
	virtual void TickKind(float DeltaTime) override;
	virtual void ClearKind() override;
	virtual uint8 DeathPose() const override { return uint8(ECrowPose::Death); }
	virtual float DeathSeconds() const override { return 2.1f; }
	virtual FString DescribeAttack() const override;
	virtual FLinearColor GetSpellColor() const override { return BossPhase >= 4 ? FLinearColor(1.f, .60f, .12f) : FLinearColor(.62f, .16f, 1.f); }
	virtual FString GetTell() const override;
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;

private:
	void Strike(ECrowPose Pose, float Duration = 0.f) { Body->Strike(uint8(Pose), Duration); }
	/** Turns to whoever he fights right now */
	ADuckPlayerCharacter* Aim();

	// Parts of attacks. Each begins at a time after the start of the attack and returns when it is over.
	float Close(float At, double Gap);
	float SideStep(float At);
	float Cut(float At, bool bRight, float Windup, float Damage);
	float Chop(float At, float Windup);
	float Dart(float At, float Windup, bool bShade);
	float Throw(float At, int32 Count);
	float StepOut(float At, bool bRight);
	float TakeOff(float At);
	float Swoop(float At, bool bLand);
	float Row(float At, float Shift);
	float Perch(float At, double Turn);
	void ThrowCrown();
	void EndDuet(float Rest);
	float Burst(float At, double Turn);
	float DrinkDawn(float At = 0.f);
	void TickDawn();

	ADuckCrowRoad* FindRoad(const ADuckPlayerCharacter& Target) const;

	/** Carries him, or his second self, in this many seconds to a place for his feet. Width above 0 hurts whoever is touched. */
	void Glide(ADuckEnemyCharacter& Who, const FVector& To, float Seconds, ECrowGlide Way, float Width = 0.f, float Damage = 0.f);
	void TickGlides(float DeltaTime);
	void Land();
	void PlantRow(const FVector& Floor);
	bool IsSupported() const;

	struct FGlide
	{
		TWeakObjectPtr<ADuckEnemyCharacter> Who;
		FVector From, To;
		float Age, Seconds;
		ECrowGlide Way;
		float Width, Damage;
		TSet<TWeakObjectPtr<AActor>> Passed;
	};
	TArray<FGlide> Glides;

	void SetCrowned(ADuckEnemyCharacter* Who);
	bool FindShadeSpot(FVector Direction, FVector& Floor) const;
	void TickShade(float DeltaTime);
	TWeakObjectPtr<ADuckCrowShade> Shade;
	UPROPERTY(Replicated) TObjectPtr<ADuckEnemyCharacter> Crowned;
	int32 SinceSwap = 0;
	TWeakObjectPtr<ADuckCrowDawn> Dawn;
	TArray<TWeakObjectPtr<ADuckCrowSpark>> Sparks;
	TWeakObjectPtr<ADuckPlayerCharacter> Felled;	// Who struck him with a spark, until the next frame
	float Shaken = 0.f;			// Damage since the last spark
	bool bAloft = false;
	ECrowAttack Opening = ECrowAttack::None;	// What a phase begins with
	FVector SwoopEnd = FVector::ZeroVector;
	FVector RowWay = FVector::ForwardVector;

	// ---- The blade and the murder: phases 1 and 2 (DuckCrowKingBlade.cpp)
	bool BeginBlade(ECrowAttack Next, ADuckPlayerCharacter& Target);
	void TickBlade(float DeltaTime);
	void ClearBlade();
	ECrowAttack PickGrand();
	bool BeginReaper();
	bool BeginWeb();
	bool BeginMaelstrom();
	bool BeginNightfall();
	void Rake(float At);
	void Pound(float At);
	void Lash(float At, float Heat, int32 Most, bool bOnlyOutside);
	/** How long he is open after an attack. He hardly tires in the first half of the fight. */
	float Breath(float Rest) const { return BossPhase <= 2 ? Rest * .7f : Rest; }
	void Ascend();
	float Crash(float At, float Hunt, float Notice, bool bLast);
	float Scatter(float At);
	float CutDance();
	void SetArmed(bool bNow);
	ADuckCrowSpell* Conjure(EDuckCrowSpell Kind, const FVector& Place, TFunctionRef<void(ADuckCrowSpell&)> Setup);
	void EndSpell(float Fade);
	TWeakObjectPtr<ADuckCrowSpell> Spell;
	TArray<TWeakObjectPtr<ADuckCrowRoad>> WebFeathers;
	TWeakObjectPtr<ADuckPlayerCharacter> NightPrey;
	float NightHunt = 0.f;			// Seconds his shadow takes to grow. 0 when it does not hunt.
	bool bArmed = true;
	int32 Dance = 0;
	int32 GrandPhase = 0, GrandTurn = 0, SmallLeft = 0;
public:
	bool IsArmed() const { return bArmed; }
	ADuckCrowSpell* GetSpell() const { return Spell.Get(); }
private:
	// ---- end of blade

	// ---- The shadow: phase 3, and what he keeps of it (DuckCrowKingShadow.cpp)
	bool BeginShadow(ECrowAttack Next, ADuckPlayerCharacter& Target);
	void TickShadow(float DeltaTime);
	void ClearShadow();
	ECrowAttack PickShadow();
	/** Draws the shade back into himself. Returns when it is done. */
	float Swallow();
	/** In the last phase an afterimage repeats a blow that he strikes right now, from where he stands, a moment later.
	 *  Call it at the moment of the blow. It marks, strikes and cleans up by itself, and does nothing in other phases. */
	void EchoFan(ECrowPose Pose, float Radius, float HalfAngle, float Damage, float Delay = .62f);
	void EchoLane(ECrowPose Pose, float Length, float HalfWidth, float Damage, float Delay = .62f);
	struct FEcho { FVector Place, Facing; float Left, Reach, Width, Damage; bool bFan; };
	TArray<FEcho> Echoes;
	TArray<TWeakObjectPtr<ADuckCrowEcho>> Ghosts;
	TArray<TWeakObjectPtr<AActor>> EchoMarks;
	void BeginEcho(ECrowPose Pose, FEcho Echo);

	void BeginJuggle();
	void BeginMirror();
	void BeginDevour();
	float MirrorCut(float At, float Gather, float Windup, int32 Turn);
	float BothChop(float At, float Windup, double Side);
	void StrikeBoth(ECrowPose Pose, float Duration);
	void PlaceShade(const FVector& Floor, const FVector& LookAt);
	/** Both walk round this point, face to face */
	struct FRound { FVector Hub; double Yaw, Rate, Radius; bool bOn = false; } Circuit;
	void TickRound(float DeltaTime);
	FVector RoundHub(double& OutRadius) const;
	FVector MirrorAt = FVector::ZeroVector;
	double MirrorYaw = 0.;
	TWeakObjectPtr<ADuckCrowScythe> Juggled;
	TWeakObjectPtr<ADuckCrowGloom> Gloom;
	int32 BitesDone = 0;
	uint32 DuetsShown = 0;
	FVector ShadeWas = FVector::ZeroVector;		// Where it stood last, for the moment he swallows it
	// ---- end of shadow

	// ---- The dawn: phase 4 (DuckCrowKingDawn.cpp)
	bool BeginDawn(ECrowAttack Next, ADuckPlayerCharacter& Target);
	void TickSun(float DeltaTime);
	void ClearSun();
	/** The next of the great attacks, or None when it is the turn of a small one */
	ECrowAttack PickSun();
	float FarCut() const;
	float FarChop() const;
	void BeginSundial(ADuckPlayerCharacter& Target);
	void BeginWings(ADuckPlayerCharacter& Target);
	void BeginSunfall(ADuckPlayerCharacter& Target);
	void BeginBeg();
	float Recall(float At, double Turn);
	void DropSun(const FVector& Place);
	TWeakObjectPtr<ADuckCrowSun> Sun;
	TArray<ECrowAttack> SunDeck;
	int32 SinceSmall = 0;
	float BegHealth = 0.f;
	TMap<TWeakObjectPtr<AActor>, double> Scorched;	// When the light last burned them
	TSet<TWeakObjectPtr<AActor>> Shut;				// Whom the walls of feathers have passed
	// ---- end of dawn

	TArray<TWeakObjectPtr<ADuckCrowRoad>> Roads;
	TArray<TWeakObjectPtr<ADuckCrowSwarm>> Swarms;
	TWeakObjectPtr<ADuckCrowRoad> Door;		// The feather he is on his way to
	FVector WayOut = FVector::ZeroVector;
	float Circle = 1.f;
	float CircleLeft = 0.f;
	bool bKeepRoads = false;
};
