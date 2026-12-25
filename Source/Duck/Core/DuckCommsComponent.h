#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DuckCommsComponent.generated.h"

UENUM()
enum class EDuckPing : uint8
{
	Go,			// Bare ground
	Danger,		// An enemy or boss
	Loot,		// Chest, pickup, shop
	Interact,	// Shrine, event, rift, station
	Help		// A downed teammate, or the sender while downed
};

UENUM()
enum class EDuckEmote : uint8
{
	Quack,
	Wave,
	Dance,
	Laugh,
	Cry,
	Angry,
	ThumbsUp,
	Heart,
	MAX UMETA(Hidden)
};

/** At most three pings or emotes in two seconds. */
struct FDuckCommsLimiter
{
	static constexpr int32 Burst = 3;
	static constexpr double Window = 2.;

	/** Slack forgives network jitter on the server. */
	bool Allow(double Now, double Slack = 0.);

private:
	double Sent[Burst] = { -100., -100., -100. };
	int32 Oldest = 0;
};

/** The mark one player has up. */
USTRUCT()
struct FDuckPing
{
	GENERATED_BODY()

	UPROPERTY() uint8 Serial = 0;
	UPROPERTY() bool bLive = false;
	UPROPERTY() EDuckPing Kind = EDuckPing::Go;
	/** Null for bare ground, and on clients too far away to have the actor. Location is right either way. */
	UPROPERTY() TObjectPtr<AActor> Target;
	/** Where the marker's tip points: the ground, or just above the target */
	UPROPERTY() FVector_NetQuantize Location = FVector::ZeroVector;
	UPROPERTY() FString Name;
	UPROPERTY() float StartServerTime = 0.f;
};

/** Pings and emotes of one player. Lives on the player state, so it works without a body too. */
UCLASS()
class DUCK_API UDuckCommsComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDuckCommsComponent();

	static constexpr float PingSeconds = 6.f;
	static constexpr float PingRange = 15000.f;
	static constexpr float EmoteSeconds = 2.6f;
	static constexpr int32 NumEmotes = static_cast<int32>(EDuckEmote::MAX);

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** False for things that cannot be pinged now: opened chests, dead enemies, anything hidden. */
	static bool Classify(const AActor* Actor, EDuckPing& OutKind, FString& OutName);
	/** The part of an actor worth aiming at */
	static FBox GetPingBox(const AActor* Actor);
	/** Just above that part */
	static FVector GetPingAnchor(const AActor* Actor);
	static const TCHAR* GetEmoteName(EDuckEmote Which);

	// --- Local player. Both return false when nothing was sent. ---
	/** Marks whatever is under the crosshair. */
	bool PingAim();
	bool SendEmote(EDuckEmote NewEmote);
	EDuckEmote LastEmote = EDuckEmote::Quack;

	const FDuckPing* GetPing() const { return Ping.bLive ? &Ping : nullptr; }
	/** Seconds the ping has been up */
	float GetPingAge() const;

	/** The emote on show, and for how long. MAX when there is none. */
	EDuckEmote GetEmote(float& OutAge) const;
	/** The hero, or the totem of a downed one. Null without a body. */
	const AActor* GetBody() const;

protected:
	UPROPERTY(ReplicatedUsing = OnRep_Ping)
	FDuckPing Ping;

	UFUNCTION(Server, Reliable)
	void ServerPing(AActor* Target, FVector_NetQuantize Point);
	UFUNCTION(Server, Reliable)
	void ServerEmote(EDuckEmote NewEmote);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastEmote(EDuckEmote NewEmote);
	UFUNCTION()
	void OnRep_Ping();

	/** In a run, and past the champion screen */
	bool MayTalk() const;
	/** The server's own check that this player could really see the target */
	bool CanSee(const AActor* Target) const;
	bool IsLocal() const;
	class ADuckPlayerController* GetController() const;
	/** The hero the camera follows: their own, or a teammate's while downed */
	const class ADuckPlayerCharacter* GetViewer() const;

	FDuckCommsLimiter ServerLimit;
	FDuckCommsLimiter LocalLimit;
	uint8 PingSeen = 0;
	uint8 PingPhase = 0;
	EDuckEmote Emote = EDuckEmote::MAX;
	double EmoteTime = -100.;
	/** Quacks still to come: when, and at what pitch */
	TArray<TPair<double, float>> Quacks;
	void PlayQuack(float Pitch) const;
};
