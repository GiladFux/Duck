#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckBossCharacter.h"
#include "DuckDuelBoss.generated.h"

class ADuckFoxMark;
class UDuckBossBody;

/**
 * Base of the bosses of stages 2 to 5. A fight is a list of phases, each with its own attacks; an attack is a few timed
 * steps (After) that aim, warn and strike. Everything that hurts runs on the server; the body shows it everywhere.
 */
UCLASS(Abstract)
class DUCK_API ADuckDuelBoss : public ADuckBossCharacter
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter) override;
	virtual bool IsBurrowed() const override;
	virtual void PlayHitFlash(FLinearColor FlashColor) override;

	UDuckBossBody* GetBody() const { return Body; }
	/** Of the warnings on the ground. Must stand out from the floor of its arena. */
	virtual FLinearColor GetMarkColor() const { return GetSpellColor(); }
	/** 0 between attacks. Kinds number their own. */
	int32 GetAttack() const { return Attack; }
	int32 GetPhases() const { return PhaseStarts().Num() + 1; }
	virtual TArray<float> GetPhaseMarks() const override { return TArray<float>(PhaseStarts()); }
	/** For tests and pictures: drops everything and begins this attack */
	bool ForceAttack(int32 Next);
	/** For tests and pictures: goes to the health at which this phase starts */
	void ForcePhase(int32 Phase);

	/** Out of sight and out of the fight while the film of its entrance runs */
	void Hold();
	/** The fight starts. bSeen: the players watched the whole entrance. */
	void Release(bool bSeen);
	bool IsHeld() const { return bHeld; }

protected:
	/** Shows itself after Release, or at once when there is no film */
	virtual void Appear(bool bSeen) {}
	/** For constructors: gives the boss its size and its body */
	template <class T> T* MakeBody(float Radius, float HalfHeight)
	{
		T* Made = CreateDefaultSubobject<T>(TEXT("BossBody"));
		Mount(Made, Radius, HalfHeight);
		return Made;
	}

	// --- What a kind decides ---
	/** Health shares at which phases 2, 3 and so on begin. No hit skips one. */
	virtual TConstArrayView<float> PhaseStarts() const PURE_VIRTUAL(ADuckDuelBoss::PhaseStarts, return {};);
	/** Which attack next. Distance is over the ground. 0 waits a moment. */
	virtual int32 PickAttack(ADuckPlayerCharacter& Target, double Distance) PURE_VIRTUAL(ADuckDuelBoss::PickAttack, return 0;);
	/** Lays out its steps. False when there is no room for it here. */
	virtual bool BeginAttack(int32 Next, ADuckPlayerCharacter& Target) PURE_VIRTUAL(ADuckDuelBoss::BeginAttack, return false;);
	/** A new phase begins: pose, arena, entrance. Nothing hurts the boss until this many seconds have passed. */
	virtual float BeginPhase(int32 Phase) { return 1.2f; }
	/** Seconds between two attacks */
	virtual float Pause() const { return .7f; }
	/** Between attacks: moves and turns. The default walks up to the target. */
	virtual void Stalk(ADuckPlayerCharacter& Target, float DeltaTime);
	/** Every server frame, whatever it does */
	virtual void TickKind(float DeltaTime) {}
	/** Ends everything it left in the world, before a phase, a reset and death */
	virtual void ClearKind() {}
	virtual uint8 DeathPose() const { return 0; }
	virtual float DeathSeconds() const { return 1.6f; }
	/** Shown in the boss bar during an attack, such as "Hammer  ·  Jump the wave". Same style as GetTell of the other bosses. */
	virtual FString DescribeAttack() const { return FString(); }

	// --- Timing ---
	/** Runs Work this many seconds after the attack began. Dropped when the attack ends early. */
	void After(float Seconds, TFunction<void()> Work);
	/** Called by the last step, or never: an attack also ends when its steps and its moves are over. Rest above 0 leaves it open to attack. */
	void FinishAttack(float Rest = 0.f);
	bool IsEnteringPhase() const { return bEnteringPhase; }
	float GetEntranceRemaining() const { return Entrance; }
	float GetAttackTime() const { return Time; }

	// --- Moves, all swept against walls and kept inside the arena ---
	/** Runs at a fixed speed after the wind-up and hits everyone on the way once. False when a wall is too near. */
	bool Dash(const FVector& To, float Windup, float Speed, float HalfWidth, float Damage, TFunction<void()> Then = nullptr, bool bWarn = true);
	/** Flies an arc and lands on the spot, whatever stands there */
	bool Leap(const FVector& To, float Seconds, float Height, TFunction<void()> Then);
	/** Gone at once, and there at once. Warn first. */
	bool Blink(const FVector& To);
	bool IsMoving() const { return bDashing || bLeaping; }
	void Face(const FVector& Point, float DeltaTime, float Rate);
	void FaceNow(const FVector& Point);

	// --- Blows. Each hits a player once and returns how many. Height is the reach above the floor: jump over it. ---
	int32 HitFan(const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Height, float Damage, float Push = 500.f);
	int32 HitLane(const FVector& From, const FVector& To, float HalfWidth, float Height, float Damage, float Push = 500.f);
	/** A ring that runs outward along the floor. Jump over it, or stand higher. Walls stop it. */
	void Shockwave(const FVector& Center, float From, float To, float WaveSpeed, float Damage, float Delay = 0.f);
	void Hurt(ADuckPlayerCharacter& Player, float Damage, const FVector& Push = FVector::ZeroVector);

	// --- Warnings in the colour of the boss ---
	void WarnFan(const FVector& Center, const FVector& Facing, float Radius, float HalfAngle, float Seconds);
	void WarnLane(const FVector& From, const FVector& To, float HalfWidth, float Seconds);

	// --- Ground ---
	FVector Feet() const;
	double FloorZ() const { return ArenaCenter.Z - 140.; }
	bool FindFloor(const FVector& Point, FVector& OutFloor) const;
	/** The nearest place inside the arena where the boss has room to stand */
	bool FindRoom(const FVector& Near, FVector& OutFloor) const;
	double ClearPath(const FVector& From, const FVector& Direction, double Wanted) const;
	bool HasSight(const FVector& From, const ADuckPlayerCharacter& Player) const;
	TArray<ADuckPlayerCharacter*> LivingPlayers() const;
	/** Where the player will be, if they keep running */
	FVector Lead(const ADuckPlayerCharacter& Player, float Seconds) const;
	void PutOnFloor(const FVector& Floor);
	/** Tells the arena to change. 0 is how it looks at the start. */
	void SetArena(uint8 Act);
	void Cry(const TCHAR* Sound, float Pitch = 1.f, float Volume = 1.f);

	virtual void OnRep_Form() override;
	virtual void TickFight(float DeltaTime) override;
	virtual void ResetMove(float Delay) override;
	virtual FString GetTell() const override;
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override;

	UPROPERTY(VisibleAnywhere, Category = "Boss") TObjectPtr<UDuckBossBody> Body;
	int32 Attack = 0;
	int32 LastAttack = 0;
	bool bResting = false;

private:
	void Mount(UDuckBossBody* Made, float Radius, float HalfHeight);
	void ClearFight();
	void StopMoves();
	void TickDash(float DeltaTime);
	void TickLeap(float DeltaTime);
	void TickWaves(float DeltaTime);
	void TickArena(float DeltaTime);

	struct FStep { float At; TFunction<void()> Work; };
	TArray<FStep> Steps;
	float Time = 0.f;
	float Wait = 1.f;
	float Entrance = 0.f;		// Left of the start of a phase
	bool bEnteringPhase = false;
	bool bPhaseDue = false;
	bool bHeld = false;
	int32 PendingPhase = 1;
	double NextFlinch = 0.;
	float ArenaTick = 0.f;
	TArray<TWeakObjectPtr<ADuckFoxMark>> Marks;

	bool bDashing = false, bLeaping = false;
	float MoveWindup = 0.f, MoveSpeed = 0.f, MoveWidth = 0.f, MoveDamage = 0.f;
	float MoveAge = 0.f, MoveSeconds = 0.f, MoveHeight = 0.f;
	double MoveLength = 0.;
	FVector MoveFrom = FVector::ZeroVector, MoveTo = FVector::ZeroVector;
	TSet<TWeakObjectPtr<AActor>> Passed;
	TFunction<void()> MoveThen;
	struct FWave { FVector Center; float Radius, Last, Speed, Damage, Delay; bool bShown; TSet<TWeakObjectPtr<AActor>> Passed; };
	TArray<FWave> Waves;
};
