#include "Core/DuckSessionSubsystem.h"
#include "Core/DuckGameState.h"
#include "Core/DuckParty.h"
#include "Core/DuckPlayerController.h"
#include "Common/UdpSocketBuilder.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetDriver.h"
#include "Engine/PendingNetGame.h"
#include "Engine/World.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformProcess.h"
#include "IPAddress.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "TimerManager.h"

namespace DuckSession
{
	constexpr int32 GamePort = 7777;
	constexpr int32 BeaconPort = 47777;
	constexpr int32 MaxPacket = 256;
	constexpr double SearchSeconds = 1.2;
	constexpr double JoinSeconds = 20.;
	const TCHAR* Section = TEXT("Duck.Multiplayer");
	const TCHAR* Query = TEXT("DUCK1?");
	const TCHAR* Answer = TEXT("DUCK1!");
	const TCHAR* Map = TEXT("/Game/Duck/Maps/L_DuckArena");

	void Save(const TCHAR* Key, const FString& Value)
	{
		// Automated co-op runs must not replace the player's own name and address.
		if (FParse::Param(FCommandLine::Get(), TEXT("DuckCoopQA"))) return;
		GConfig->SetString(Section, Key, *Value, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}

	bool Send(FSocket* Socket, const FString& Text, const FInternetAddr& To)
	{
		const FTCHARToUTF8 Bytes(*Text);
		int32 Sent = 0;
		return Socket->SendTo(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length(), Sent, To);
	}

	bool Receive(FSocket* Socket, FString& OutText, FInternetAddr& From)
	{
		uint8 Buffer[MaxPacket + 1];
		int32 Read = 0;
		if (!Socket->RecvFrom(Buffer, MaxPacket, Read, From) || Read <= 0) return false;
		Buffer[Read] = 0;
		OutText = FString(UTF8_TO_TCHAR(reinterpret_cast<const ANSICHAR*>(Buffer)));
		return true;
	}

	// Addresses friends are likely to reach come first: home networks, then VPNs such as Tailscale.
	int32 Rank(uint32 Ip)
	{
		const uint32 A = Ip >> 24, B = (Ip >> 16) & 255;
		if (A == 127 || A == 0 || (A == 169 && B == 254)) return INDEX_NONE;
		if (A == 192 && B == 168) return 0;
		if (A == 10) return 1;
		if (A == 100 && B >= 64 && B < 128) return 2;
		if (A == 172 && B >= 16 && B < 32) return 4;	// Often a container bridge
		return 3;
	}

	TArray<uint32> LocalAddresses()
	{
		TArray<TSharedPtr<FInternetAddr>> Adapters;
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->GetLocalAdapterAddresses(Adapters);
		TArray<uint32> Result;
		for (const auto& Adapter : Adapters)
		{
			if (!Adapter || Adapter->GetProtocolType() != FNetworkProtocolTypes::IPv4) continue;
			uint32 Ip = 0;
			Adapter->GetIp(Ip);
			if (Rank(Ip) != INDEX_NONE) Result.AddUnique(Ip);
		}
		Result.StableSort([](uint32 L, uint32 R) { return Rank(L) < Rank(R); });
		return Result;
	}

	FString ToText(uint32 Ip)
	{
		return FString::Printf(TEXT("%u.%u.%u.%u"), Ip >> 24, (Ip >> 16) & 255, (Ip >> 8) & 255, Ip & 255);
	}
}

UDuckSessionSubsystem* UDuckSessionSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* Instance = World ? World->GetGameInstance() : nullptr;
	return Instance ? Instance->GetSubsystem<UDuckSessionSubsystem>() : nullptr;
}

void UDuckSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FString Saved;
	GConfig->GetString(DuckSession::Section, TEXT("PlayerName"), Saved, GGameUserSettingsIni);
	PlayerName = SanitizeName(Saved);
	if (PlayerName.IsEmpty()) PlayerName = SanitizeName(FPlatformProcess::UserName());
	if (PlayerName.IsEmpty()) PlayerName = TEXT("Duck");
	GConfig->GetString(DuckSession::Section, TEXT("LastAddress"), LastAddress, GGameUserSettingsIni);

	FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UDuckSessionSubsystem::OnMapLoaded);
	GEngine->OnNetworkFailure().AddUObject(this, &UDuckSessionSubsystem::OnNetworkFailure);
	GEngine->OnTravelFailure().AddUObject(this, &UDuckSessionSubsystem::OnTravelFailure);
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UDuckSessionSubsystem::Tick), 0.f);
}

void UDuckSessionSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.RemoveAll(this);
	if (GEngine)
	{
		GEngine->OnNetworkFailure().RemoveAll(this);
		GEngine->OnTravelFailure().RemoveAll(this);
	}
	CloseBeacon(HostBeacon);
	CloseBeacon(SearchBeacon);
	Super::Deinitialize();
}

// ---------------------------------------------------------------- Connection

void UDuckSessionSubsystem::HostGame()
{
	if (IsBusy() || IsOnline()) return;
	ClearNotice();
	CloseBeacon(SearchBeacon);
	bSearching = false;
	Connection = EDuckConnection::StartingHost;
	UGameplayStatics::OpenLevel(GetGameInstance(), DuckSession::Map, true,
		TEXT("listen?DuckName=") + EncodeName(PlayerName));
}

bool UDuckSessionSubsystem::JoinAddress(const FString& Address)
{
	if (IsBusy() || IsOnline()) return false;
	FString Host;
	int32 Port = 0;
	if (!ParseAddress(Address, Host, Port))
	{
		Notice = TEXT("That address does not look right. Try something like 192.168.1.20:7777");
		return false;
	}
	APlayerController* PC = GetGameInstance()->GetFirstLocalPlayerController();
	if (!PC) return false;

	ClearNotice();
	LastAddress = FString::Printf(TEXT("%s:%d"), *Host, Port);
	DuckSession::Save(TEXT("LastAddress"), LastAddress);
	Connection = EDuckConnection::Joining;
	JoinStarted = FPlatformTime::Seconds();
	PC->ClientTravel(LastAddress + TEXT("?DuckName=") + EncodeName(PlayerName), TRAVEL_Absolute);
	return true;
}

void UDuckSessionSubsystem::Disconnect()
{
	bLeaving = true;
	if (UWorld* World = GetGameInstance()->GetWorld()) GEngine->HandleDisconnect(World, World->GetNetDriver());
}

void UDuckSessionSubsystem::CancelJoin()
{
	if (Connection != EDuckConnection::Joining) return;
	bReopenJoinScreen = true;
	Disconnect();
}

void UDuckSessionSubsystem::LeaveGame()
{
	UWorld* World = GetGameInstance()->GetWorld();
	if (!World || !IsOnline() || bLeaving) return;
	ClearNotice();
	bLeaving = true;
	CloseBeacon(HostBeacon);
	if (Connection != EDuckConnection::Hosting || World->GetNumPlayerControllers() <= 1)
	{
		Disconnect();
		return;
	}
	// Tell guests first, then give the message a moment to arrive.
	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
	{
		if (APlayerController* PC = It->Get(); PC && !PC->IsLocalController())
		{
			PC->ClientReturnToMainMenuWithTextReason(FText::FromString(TEXT("The host closed the game.")));
		}
	}
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		Disconnect();
		return false;
	}), 0.6f);
}

void UDuckSessionSubsystem::OnPartyClosed(const FString& Reason)
{
	if (bLeaving || Connection == EDuckConnection::Offline) return;
	Notice = Reason.Left(120);
	Disconnect();
}

bool UDuckSessionSubsystem::ConsumeReopenJoinScreen()
{
	const bool bReopen = bReopenJoinScreen;
	bReopenJoinScreen = false;
	return bReopen;
}

void UDuckSessionSubsystem::OnMapLoaded(UWorld* World)
{
	if (!World || World->GetGameInstance() != GetGameInstance()) return;
	const EDuckConnection Previous = Connection;
	bLeaving = false;
	switch (World->GetNetMode())
	{
	case NM_ListenServer:
		Connection = EDuckConnection::Hosting;
		ClearNotice();
		CloseBeacon(HostBeacon);
		HostBeacon = OpenBeacon(DuckSession::BeaconPort);
		UE_LOG(LogTemp, Display, TEXT("Duck: hosting, invite %s"), *FString::Join(GetInviteAddresses(), TEXT(" ")));
		break;
	case NM_Client:
		Connection = EDuckConnection::Joined;
		ClearNotice();
		break;
	default:
		Connection = EDuckConnection::Offline;
		CloseBeacon(HostBeacon);
		if (Previous == EDuckConnection::StartingHost) Notice = TEXT("Could not open a game on this computer. Another program may be using the network port.");
		break;
	}
}

void UDuckSessionSubsystem::OnNetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
{
	// The event is engine-wide, and PIE can run several game instances.
	const FWorldContext* Context = GetGameInstance()->GetWorldContext();
	const bool bOurs = (World && World->GetGameInstance() == GetGameInstance()) ||
		(Context && Context->PendingNetGame && Context->PendingNetGame->NetDriver == Driver);
	if (!bOurs || bLeaving || Connection == EDuckConnection::Offline) return;
	// One guest dropping must not end the host's game or show it an error.
	if (Connection == EDuckConnection::Hosting) return;

	UE_LOG(LogTemp, Display, TEXT("Duck: connection ended, %s: %s"), ENetworkFailure::ToString(Type), *Error);
	const bool bWasJoining = Connection == EDuckConnection::Joining;
	bReopenJoinScreen = bWasJoining;
	if (Connection == EDuckConnection::StartingHost)
	{
		Notice = TEXT("Could not open a game on this computer. Another program may be using the network port.");
	}
	else if (Type == ENetworkFailure::OutdatedClient || Type == ENetworkFailure::OutdatedServer || Type == ENetworkFailure::NetGuidMismatch || Type == ENetworkFailure::NetChecksumMismatch)
	{
		Notice = TEXT("You and the host have different versions of the game.");
	}
	else if (Error.Contains(TEXT("party is full")))
	{
		Notice = TEXT("This party is full.");
	}
	else if (bWasJoining)
	{
		Notice = FString::Printf(TEXT("Could not reach %s. Check the address and that the host is still open."), *LastAddress);
	}
	else if (Type == ENetworkFailure::ConnectionTimeout)
	{
		Notice = TEXT("Lost connection to the host.");
	}
	else if (Notice.IsEmpty())
	{
		Notice = TEXT("The host closed the game.");
	}
}

void UDuckSessionSubsystem::OnTravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
	if (!IsBusy() || bLeaving || (World && World->GetGameInstance() != GetGameInstance())) return;
	UE_LOG(LogTemp, Display, TEXT("Duck: travel failed, %s: %s"), ETravelFailure::ToString(Type), *Error);
	bReopenJoinScreen = Connection == EDuckConnection::Joining;
	Notice = Connection == EDuckConnection::Joining
		? FString::Printf(TEXT("Could not reach %s. Check the address and that the host is still open."), *LastAddress)
		: FString(TEXT("Could not open a game on this computer."));
	Disconnect();
}

int32 UDuckSessionSubsystem::GetHostPort() const
{
	const UWorld* World = GetGameInstance()->GetWorld();
	UNetDriver* Driver = World ? World->GetNetDriver() : nullptr;
	// The engine moves to the next free port when 7777 is taken.
	if (Driver && Driver->GetLocalAddr().IsValid() && Driver->GetLocalAddr()->GetPort() > 0) return Driver->GetLocalAddr()->GetPort();
	return World ? World->URL.Port : DuckSession::GamePort;
}

TArray<FString> UDuckSessionSubsystem::GetInviteAddresses() const
{
	TArray<FString> Result;
	if (Connection != EDuckConnection::Hosting) return Result;
	const int32 Port = GetHostPort();
	for (const uint32 Ip : DuckSession::LocalAddresses()) Result.Add(FString::Printf(TEXT("%s:%d"), *DuckSession::ToText(Ip), Port));
	if (Result.IsEmpty()) Result.Add(FString::Printf(TEXT("127.0.0.1:%d"), Port));
	return Result;
}

bool UDuckSessionSubsystem::CopyInviteAddress() const
{
	const TArray<FString> Addresses = GetInviteAddresses();
	if (Addresses.IsEmpty()) return false;
	FPlatformApplicationMisc::ClipboardCopy(*Addresses[0]);
	return true;
}

// ---------------------------------------------------------------- LAN discovery

FSocket* UDuckSessionSubsystem::OpenBeacon(int32 Port) const
{
	FUdpSocketBuilder Builder(TEXT("DuckBeacon"));
	Builder.AsNonBlocking().WithBroadcast().BoundToAddress(FIPv4Address::Any).BoundToPort(static_cast<uint16>(Port));
	if (Port != 0) Builder.AsReusable();
	FSocket* Socket = Builder.Build();
	if (!Socket)
	{
		UE_LOG(LogTemp, Warning, TEXT("Duck: no LAN discovery socket on port %d. Joining by address still works."), Port);
	}
	return Socket;
}

void UDuckSessionSubsystem::CloseBeacon(FSocket*& Socket)
{
	if (!Socket) return;
	Socket->Close();
	ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Socket);
	Socket = nullptr;
}

void UDuckSessionSubsystem::RefreshGames()
{
	if (bSearching || IsBusy() || IsOnline()) return;
	if (!SearchBeacon) SearchBeacon = OpenBeacon(0);
	if (!SearchBeacon) return;
	bSearching = true;
	SearchStarted = FPlatformTime::Seconds();
	++SearchId;

	TArray<uint32> Targets = { 0xFFFFFFFFu, 0x7F000001u };
	// The limited broadcast only leaves through one adapter, so also address each local subnet.
	for (const uint32 Ip : DuckSession::LocalAddresses()) Targets.AddUnique(Ip | 255u);
	const FString Packet = FString::Printf(TEXT("%s%d"), DuckSession::Query, SearchId);
	for (const uint32 Ip : Targets)
	{
		const TSharedRef<FInternetAddr> To = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
		To->SetIp(Ip);
		To->SetPort(DuckSession::BeaconPort);
		DuckSession::Send(SearchBeacon, Packet, *To);
	}
}

void UDuckSessionSubsystem::AnswerQueries()
{
	const UWorld* World = GetGameInstance()->GetWorld();
	const ADuckGameState* GS = World ? World->GetGameState<ADuckGameState>() : nullptr;
	if (!GS) return;
	const TSharedRef<FInternetAddr> From = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
	FString Text;
	for (int32 Budget = 0; Budget < 16 && DuckSession::Receive(HostBeacon, Text, *From); ++Budget)
	{
		if (!Text.RemoveFromStart(DuckSession::Query)) continue;
		DuckSession::Send(HostBeacon, FString::Printf(TEXT("%s%d|%d|%d|%d|%d|%s"), DuckSession::Answer, FCString::Atoi(*Text.Left(9)),
			GetHostPort(), GS->PlayerArray.Num(), DuckParty::MaxPlayers,
			GS->StagePhase == EDuckStagePhase::MainMenu ? 0 : GS->StageIndex, *EncodeName(PlayerName)), *From);
	}
}

void UDuckSessionSubsystem::ReadAnswers()
{
	const TSharedRef<FInternetAddr> From = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
	FString Text;
	for (int32 Budget = 0; Budget < 32 && DuckSession::Receive(SearchBeacon, Text, *From); ++Budget)
	{
		// Anyone on the network can send these, so accept only complete, in-range answers to this search.
		TArray<FString> Parts;
		if (!Text.RemoveFromStart(DuckSession::Answer) || Text.ParseIntoArray(Parts, TEXT("|"), false) != 6 || FCString::Atoi(*Parts[0]) != SearchId) continue;
		const int32 Port = FCString::Atoi(*Parts[1]);
		if (Port < 1 || Port > 65535) continue;
		FDuckFoundGame Game;
		Game.Address = FString::Printf(TEXT("%s:%d"), *From->ToString(false), Port);
		Game.MaxPlayers = FMath::Clamp(FCString::Atoi(*Parts[3]), 1, DuckParty::MaxPlayers);
		Game.Players = FMath::Clamp(FCString::Atoi(*Parts[2]), 1, Game.MaxPlayers);
		Game.StageIndex = FMath::Clamp(FCString::Atoi(*Parts[4]), 0, 999);
		Game.HostName = DecodeName(Parts[5]);
		if (Game.HostName.IsEmpty()) Game.HostName = TEXT("Duck");
		Game.PingMs = FMath::Clamp(FMath::RoundToInt((FPlatformTime::Seconds() - SearchStarted) * 1000.), 1, 999);

		// This computer's own game answers on both loopback and its LAN address. List it once.
		const bool bLoopback = Game.Address.StartsWith(TEXT("127."));
		const FString Suffix = FString::Printf(TEXT(":%d"), Port);
		const TArray<uint32> Mine = DuckSession::LocalAddresses();
		auto IsMine = [&](const FString& Address) { return Mine.ContainsByPredicate([&](uint32 Ip) { return Address == DuckSession::ToText(Ip) + Suffix; }); };
		if (bLoopback && FoundGames.ContainsByPredicate([&](const FDuckFoundGame& Other) { return IsMine(Other.Address); })) continue;
		if (IsMine(Game.Address))
		{
			FoundGames.RemoveAll([&](const FDuckFoundGame& Other) { return Other.Address == TEXT("127.0.0.1") + Suffix || (Other.Address != Game.Address && IsMine(Other.Address)); });
		}

		LastSeenSearch.Add(Game.Address, SearchId);
		if (FDuckFoundGame* Known = FoundGames.FindByPredicate([&](const FDuckFoundGame& Other) { return Other.Address == Game.Address; })) *Known = Game;
		else if (FoundGames.Num() < 24) FoundGames.Add(Game);
	}
}

bool UDuckSessionSubsystem::Tick(float DeltaTime)
{
	if (HostBeacon && Connection == EDuckConnection::Hosting) AnswerQueries();
	if (SearchBeacon) ReadAnswers();
	if (bSearching && FPlatformTime::Seconds() - SearchStarted > DuckSession::SearchSeconds)
	{
		bSearching = false;
		// Forgive one lost packet before dropping a game from the list.
		FoundGames.RemoveAll([this](const FDuckFoundGame& Game) { return LastSeenSearch.FindRef(Game.Address) < SearchId - 1; });
	}
	if (Connection == EDuckConnection::Joining && !bLeaving && FPlatformTime::Seconds() - JoinStarted > DuckSession::JoinSeconds)
	{
		const FWorldContext* Context = GetGameInstance()->GetWorldContext();
		// Once accepted, loading the map may take much longer than the handshake.
		if (!Context || !Context->PendingNetGame || !Context->PendingNetGame->bSuccessfullyConnected)
		{
			Notice = FString::Printf(TEXT("No answer from %s. Check the address, and that UDP port 7777 is open on the host."), *LastAddress);
			bReopenJoinScreen = true;
			Disconnect();
		}
	}
	return true;
}

// ---------------------------------------------------------------- Text

FString UDuckSessionSubsystem::SanitizeName(const FString& Name)
{
	FString Result;
	for (const TCHAR C : Name)
	{
		if (FChar::IsPrint(C) && !FChar::IsControl(C) && C != TEXT('|')) Result.AppendChar(C);
	}
	return Result.TrimStartAndEnd().Left(16).TrimEnd();
}

void UDuckSessionSubsystem::SetPlayerName(const FString& Name)
{
	const FString Clean = SanitizeName(Name);
	if (Clean.IsEmpty() || Clean == PlayerName) return;
	PlayerName = Clean;
	DuckSession::Save(TEXT("PlayerName"), PlayerName);
}

FString UDuckSessionSubsystem::EncodeName(const FString& Name)
{
	const FTCHARToUTF8 Bytes(*SanitizeName(Name));
	return BytesToHex(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length());
}

FString UDuckSessionSubsystem::DecodeName(const FString& Encoded)
{
	if (Encoded.Len() % 2 != 0 || Encoded.Len() > 128) return FString();
	for (const TCHAR C : Encoded)
	{
		if (!FChar::IsHexDigit(C)) return FString();
	}
	uint8 Bytes[65] = {};
	HexToBytes(Encoded, Bytes);
	return SanitizeName(FString(UTF8_TO_TCHAR(reinterpret_cast<const ANSICHAR*>(Bytes))));
}

bool UDuckSessionSubsystem::ParseAddress(const FString& Text, FString& OutHost, int32& OutPort)
{
	const FString Clean = Text.TrimStartAndEnd();
	FString PortText;
	OutHost = Clean;
	OutPort = DuckSession::GamePort;
	if (Clean.Split(TEXT(":"), &OutHost, &PortText))
	{
		if (PortText.IsEmpty() || PortText.Len() > 5) return false;
		for (const TCHAR C : PortText)
		{
			if (!FChar::IsDigit(C)) return false;
		}
		OutPort = FCString::Atoi(*PortText);
		if (OutPort < 1 || OutPort > 65535) return false;
	}
	if (OutHost.IsEmpty() || OutHost.Len() > 128 || OutHost.StartsWith(TEXT(".")) || OutHost.StartsWith(TEXT("-"))) return false;
	bool bNumeric = true;
	for (const TCHAR C : OutHost)
	{
		// Letters, digits, dots and hyphens only, so the text can never add travel URL options.
		if (C > 127 || !(FChar::IsAlnum(C) || C == TEXT('.') || C == TEXT('-'))) return false;
		bNumeric &= FChar::IsDigit(C) || C == TEXT('.');
	}
	if (!bNumeric) return true;
	TArray<FString> Octets;
	if (OutHost.ParseIntoArray(Octets, TEXT("."), false) != 4) return false;
	return !Octets.ContainsByPredicate([](const FString& Part) { return Part.IsEmpty() || Part.Len() > 3 || FCString::Atoi(*Part) > 255; });
}
