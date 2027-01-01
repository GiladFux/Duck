#pragma once

#include "CoreMinimal.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckFoxRigComponent.h"
#include "DuckFoxBoss.generated.h"

class ADuckFoxMark;
class ADuckFoxMirage;
class UDuckFoxBody;

enum class EDuckFoxAttack : uint8
{
	None,
	EmberDash,
	ClawCombo,
	Pounce,
	FoxfireFan,
	TailSlam,		// From phase 2
	WildfireHunt,	// Phase 3
	Masquerade		// Once each at 66% and 33%
};

/** Every number of the fight that is not health, attack power or speed. Damage is a share of her attack power. */
namespace DuckFox
{
	inline constexpr float TrickAt[] = {.66f, .33f};

	inline constexpr float DashSpeed = 4300.f;
	inline constexpr float DashHalfWidth = 150.f;
	inline constexpr float BloomRadius = 206.f;
	inline constexpr float DashDamage = 1.f;
	inline constexpr float TrailDamage = .4f;

	inline constexpr float ClawRadius = 430.f;
	inline constexpr float HeavyClawRadius = 560.f;
	inline constexpr float ClawHalfAngle = 75.f;
	inline constexpr float ClawDamage = .7f;
	inline constexpr float HeavyClawDamage = 1.35f;

	inline constexpr float PounceRadius = 340.f;
	inline constexpr float PounceDamage = 1.25f;
	inline constexpr float PounceFlight = .72f;
	inline constexpr float WaveDelay = .40f;
	inline constexpr float WaveRadius = 1250.f;
	inline constexpr float WaveSpeed = 1300.f;
	inline constexpr float WaveDamage = .75f;

	inline constexpr float WispDamage = .5f;
	inline constexpr int32 SlamLines = 7;
	inline constexpr float SlamLength = 1900.f;
	inline constexpr float SlamHalfWidth = 65.f;
	inline constexpr float SlamDamage = 1.05f;

	inline constexpr float RingSize = 720.f;
	inline constexpr float RingDamage = .3f;		// Every half second outside
	inline constexpr float RingGrace = 1.4f;

	inline constexpr float MirageDashDamage = .75f;
	inline constexpr float BurstRadius = 290.f;
	inline constexpr float BurstDelay = .85f;
	inline constexpr float BurstDamage = .8f;
	inline constexpr float FoundBonus = .40f;
	inline constexpr float FoundRest = 3.0f;

	inline constexpr float FlinchDelay = .4f;		// All that a stun does to her
	inline constexpr float FlinchCooldown = 7.f;
}

/** Sorrel, the Nine-Tailed Fox: commander of the Gilded Highlands. */
UCLASS()
class DUCK_API ADuckFoxBoss : public ADuckBossCharacter
{
	GENERATED_BODY()

public:
	ADuckFoxBoss();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void InitBossForStage(int32 StageIndex, float ThreatLevel, const FVector& InArenaCenter) override;
	virtual bool IsBurrowed() const override;
	virtual TArray<float> GetPhaseMarks() const override;

	UDuckFoxBody* GetBody() const { return Body; }
	void HandleMirageBurst(ADuckFoxMirage& Mirage, AActor* Striker);

	EDuckFoxAttack GetAttack() const { return Attack; }
	static int32 WispCount(int32 Phase, int32 Players) { return 3 + 2 * Phase + 2 * (Players - 1); }
	static int32 MirageCount(int32 Phase, int32 Players) { return 2 + Phase + (Players - 1); }
	static int32 BloomCount(int32 Phase) { return Phase == 1 ? 2 : 3; }
	/** Picks from what fits the distance, and never the same attack three times in a row. */
	static EDuckFoxAttack PickAttack(int32 Phase, double Distance, bool bPerched, bool bHuntReady, EDuckFoxAttack Last, EDuckFoxAttack BeforeLast);

protected:
	UPROPERTY(VisibleAnywhere, Category = "Fox")
	TObjectPtr<UDuckFoxBody> Body;

	virtual void OnRep_Form() override;
	virtual void TickFight(float DeltaTime) override;
	virtual void ResetMove(float Delay) override;
	virtual FString GetTell() const override;
	virtual bool IsMasked() const override { return Attack == EDuckFoxAttack::Masquerade; }
	virtual FGameplayTag GetBossElementTag() const override;
	virtual FLinearColor GetSpellColor() const override;
	virtual void ApplyEffectiveMoveSpeed(float BaseMoveSpeed) override;
	virtual void HandleDamageTaken(AActor* InstigatorActor, float Damage, bool bWasCrit, FVector HitLocation) override;
	virtual void HandleEnemyDeath(AActor* KillerActor, AActor* Causer, float KillingDamage) override;

	EDuckFoxAttack Attack = EDuckFoxAttack::None;
	EDuckFoxAttack Last = EDuckFoxAttack::None;
	EDuckFoxAttack BeforeLast = EDuckFoxAttack::None;
	int32 Beat = 0;				// Step within the attack
	float Timer = 0.f;			// Until the next step, or between attacks until the next one
	bool bChained = false;		// This is the second of two attacks without a pause
	bool bResting = false;
	float Strafe = 1.f;

	/** False when there is no room for it here. */
	bool StartAttack(EDuckFoxAttack Next);
	void TickAttack(float DeltaTime);
	void FinishAttack(float Rest = -1.f);
	void Prowl(float DeltaTime);
	void Face(const FVector& Point, float DeltaTime, float Rate);
	void ShrugOffStuns();
	void ClearFight(bool bEverything);
	void Cry(const TCHAR* Sound, float Pitch = 1.f, float Volume = 1.f);

	// Ground
	FVector Feet() const;
	bool IsFloor(const FVector& Point, FVector& OutFloor) const;
	/** How far a fox can run from here before a wall, a ledge or the edge of the arena. */
	double ClearPath(const FVector& From, const FVector& Direction, double Wanted) const;
	bool HasSight(const FVector& From, const ADuckPlayerCharacter& Player) const;
	void PutOnFloor(ADuckEnemyCharacter& Fox, const FVector& Floor) const;
	TArray<ADuckPlayerCharacter*> LivingPlayers() const;
	void Hurt(ADuckPlayerCharacter& Player, float Damage, const FVector& Push = FVector::ZeroVector);

	// Dashes, hers and those of her illusions
	struct FDash
	{
		TWeakObjectPtr<ADuckEnemyCharacter> Runner;
		TWeakObjectPtr<ADuckFoxMark> Mark;
		TSet<TWeakObjectPtr<AActor>> Passed;
		FVector Start = FVector::ZeroVector;
		FVector Dir = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		FVector LastTrail = FVector::ZeroVector;
		double Length = 0.;
		double Traveled = 0.;
		float Windup = 0.f;
		float Damage = 0.f;
		bool bTrail = false;
		bool bRunning = false;
		bool bCollisionSwapped = false;
	};
	TArray<FDash> Dashes;
	TArray<FVector> Blossoms;
	void AimBlossoms(const ADuckPlayerCharacter& Target);
	bool StartDash(ADuckEnemyCharacter& Runner, const FVector& Through, float Windup, double Overshoot, float Damage, bool bTrail);
	bool StartDashInternal(ADuckEnemyCharacter& Runner, const FVector& Through, float Windup, double Overshoot, float Damage, bool bTrail, bool bSteerAround);
	void EndDash(FDash& Dash);
	void TickDashes(float DeltaTime);
	bool IsDashing(const ADuckEnemyCharacter* Runner) const;

	// Claws
	FVector ClawFrom = FVector::ZeroVector;
	FVector ClawSpot = FVector::ZeroVector;
	float ClawWindup = 0.f;
	void AimClaw();
	void StrikeClaw();

	// Pounce
	FVector PounceSpot = FVector::ZeroVector;
	bool bAirborne = false;
	bool AimPounce();
	void EndLeap();
	struct FWave { FVector Center; float Delay; float Radius; TSet<TWeakObjectPtr<AActor>> Passed; };
	TArray<FWave> Waves;
	void TickWaves(float DeltaTime);

	// Wisps
	TArray<TWeakObjectPtr<ADuckProjectile>> Wisps;
	int32 WispsLeft = 0;
	int32 WispsTotal = 0;
	void LaunchWisp(int32 Index);
	void TickWisps();

	// Tail slam
	TArray<FVector> SlamEnds;
	void AimSlam(float Offset, float Windup);
	void StrikeSlam();

	// Wildfire
	TWeakObjectPtr<ADuckFoxMark> Ring;
	float RingTick = 0.f;
	double NextHunt = 0.;
	bool LightRing();
	void TickRing(float DeltaTime);

	// Masquerade
	int32 TricksDone = 0;
	bool bTrickDue = false;
	bool bFound = false;
	float TrickTime = 0.f;
	int32 Performance = 0;
	TWeakObjectPtr<ADuckFoxMark> StageMark;
	TArray<TWeakObjectPtr<ADuckEnemyCharacter>> Troupe;		// Illusions and herself, in the order they attack
	void BeginMasquerade();
	void TakeTheStage();
	void TickMasquerade(float DeltaTime);
	void EndMasquerade();

	float Flinch = 0.f;
	double NextFlinch = 0.;
};
