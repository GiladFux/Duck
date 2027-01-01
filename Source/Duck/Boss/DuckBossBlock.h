#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DuckBossBlock.generated.h"

class ADuckDuelBoss;
class UBoxComponent;
class UInstancedStaticMeshComponent;

UENUM()
enum class EDuckBossBlock : uint8
{
	IceWall,	// 440 wide and 320 high, rises out of the ground
	Merlon,		// Thrown, bursts where it lands
	Boulder,	// Thrown, stays as cover that a hero can jump onto
	Spouts		// Lava out of a crack, 2700 along its front. Only to look at, and it sinks back.
};

UENUM()
enum class EDuckBlockState : uint8
{
	Coming,
	Standing,
	Broken
};

/** Something heavy that a boss puts into the arena. While it stands it blocks everyone alike; the boss deals the damage. */
UCLASS()
class DUCK_API ADuckBossBlock : public AActor
{
	GENERATED_BODY()

public:
	ADuckBossBlock();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// Server only
	/** Comes up at the end of Delay. Warn first. Lasts is how long it stands. */
	static ADuckBossBlock* Raise(ADuckDuelBoss& Boss, const FVector& Floor, float Yaw, float Delay, float Lasts);
	static ADuckBossBlock* Spout(ADuckDuelBoss& Boss, const FVector& Floor, float Yaw);
	/** Flies an arc and calls Landed. A boulder stays there for Lasts seconds, a merlon bursts. */
	static ADuckBossBlock* Throw(ADuckDuelBoss& Boss, EDuckBossBlock Kind, const FVector& From, const FVector& Floor, float Seconds, float Height, float Lasts, TFunction<void()> Landed);
	/** Replaces what Throw was given, for work that needs the block itself */
	void OnLanded(TFunction<void()> Work) { Landed = MoveTemp(Work); }
	void Shatter();

	EDuckBossBlock GetKind() const { return Kind; }
	bool IsStanding() const { return State == EDuckBlockState::Standing; }
	bool IsBroken() const { return State == EDuckBlockState::Broken; }
	static FVector HalfSize(EDuckBossBlock Kind);
	/** All that this boss has not broken yet, the oldest first */
	static TArray<ADuckBossBlock*> Of(const ADuckDuelBoss& Boss, EDuckBossBlock Kind);

	static constexpr float RiseSeconds = .26f;
	static constexpr float SpoutRise = .1f;

protected:
	static ADuckBossBlock* Begin(ADuckDuelBoss& Boss, EDuckBossBlock Kind, const FVector& Place, float Yaw);
	/** Nobody may be caught inside. False while somebody still is. */
	bool MakeRoom();
	void Settle();
	void ShowState();
	float GetAge() const;
	UFUNCTION() void OnRep_State() { ShowState(); }

	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Solid;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mesh;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Shards;
	UPROPERTY(Replicated) EDuckBossBlock Kind = EDuckBossBlock::IceWall;
	UPROPERTY(Replicated) FVector_NetQuantize From = FVector::ZeroVector;
	UPROPERTY(Replicated) float Seconds = 0.f;		// Until it has risen or landed
	UPROPERTY(Replicated) float Height = 0.f;
	UPROPERTY(Replicated) double StartTime = 0.;
	UPROPERTY(ReplicatedUsing = OnRep_State) EDuckBlockState State = EDuckBlockState::Coming;
	float Lasts = 0.f;
	float Crowded = 0.f;		// How long somebody has been in the way
	TFunction<void()> Landed;
	TArray<FVector> ShardSpeeds;
	float ShardAge = 0.f;
};
