#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Containers/Ticker.h"
#include "Engine/EngineBaseTypes.h"
#include "DuckSessionSubsystem.generated.h"

class FSocket;
class FInternetAddr;
class UNetDriver;

UENUM()
enum class EDuckConnection : uint8
{
	Offline,	// Title screen or a solo run
	StartingHost,
	Joining,
	Hosting,
	Joined
};

/** One game found on the local network. */
struct FDuckFoundGame
{
	FString HostName;
	FString Address;	// ip:port, accepted by JoinAddress
	int32 Players = 1;
	int32 MaxPlayers = 4;
	int32 PingMs = 0;
	int32 StageIndex = 0;	// 0 while the party is still in its lobby
	bool IsFull() const { return Players >= MaxPlayers; }
};

/** Hosting, discovery and joining. Lives across map travel, so the menus read all connection state from here. */
UCLASS()
class DUCK_API UDuckSessionSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UDuckSessionSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	EDuckConnection GetConnection() const { return Connection; }
	bool IsBusy() const { return Connection == EDuckConnection::StartingHost || Connection == EDuckConnection::Joining; }
	bool IsOnline() const { return Connection == EDuckConnection::Hosting || Connection == EDuckConnection::Joined; }

	void HostGame();
	/** Accepts "ip", "ip:port" or a host name. An invalid address sets a notice and returns false. */
	bool JoinAddress(const FString& Address);
	void CancelJoin();
	/** Host closes the party for everyone, a guest leaves it. Both return to the title screen. */
	void LeaveGame();

	void RefreshGames();
	bool IsSearching() const { return bSearching; }
	const TArray<FDuckFoundGame>& GetFoundGames() const { return FoundGames; }

	/** Addresses friends can type, best first (ip:port). Empty unless hosting. */
	TArray<FString> GetInviteAddresses() const;
	bool CopyInviteAddress() const;

	/** Saved per machine. Trimmed, 1-16 printable characters. */
	const FString& GetPlayerName() const { return PlayerName; }
	void SetPlayerName(const FString& Name);
	const FString& GetLastAddress() const { return LastAddress; }

	/** Short player-facing message such as "The host closed the game." Empty when there is nothing to show. */
	const FString& GetNotice() const { return Notice; }
	void SetNotice(const FString& Text) { Notice = Text; }
	void ClearNotice() { Notice.Reset(); }

	/** The host told us why the party ended, ahead of the connection dropping. */
	void OnPartyClosed(const FString& Reason);
	/** True once after a failed or cancelled join, so the title can reopen the join screen. */
	bool ConsumeReopenJoinScreen();

	/** Names travel hex-encoded because URL options cannot hold every character. */
	static FString EncodeName(const FString& Name);
	static FString DecodeName(const FString& Encoded);
	/** Printable, trimmed and at most 16 characters. Empty when nothing usable is left. */
	static FString SanitizeName(const FString& Name);

	static bool ParseAddress(const FString& Text, FString& OutHost, int32& OutPort);

protected:
	bool Tick(float DeltaTime);
	void OnMapLoaded(UWorld* World);
	void OnNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
	void OnTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
	void Disconnect();
	int32 GetHostPort() const;

	// LAN discovery: a searcher broadcasts a query and each host answers it directly.
	FSocket* OpenBeacon(int32 Port) const;
	void CloseBeacon(FSocket*& Socket);
	void AnswerQueries();
	void ReadAnswers();

	FSocket* HostBeacon = nullptr;
	FSocket* SearchBeacon = nullptr;
	double SearchStarted = 0.;
	int32 SearchId = 0;
	TMap<FString, int32> LastSeenSearch;

	FTSTicker::FDelegateHandle TickHandle;
	double JoinStarted = 0.;
	bool bLeaving = false;
	bool bReopenJoinScreen = false;

	EDuckConnection Connection = EDuckConnection::Offline;
	bool bSearching = false;
	TArray<FDuckFoundGame> FoundGames;
	FString PlayerName;
	FString LastAddress;
	FString Notice;
};
