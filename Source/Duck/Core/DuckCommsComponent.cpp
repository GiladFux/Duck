#include "Core/DuckCommsComponent.h"
#include "Boss/DuckBossPortal.h"
#include "Boss/DuckBossPylon.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckCombatJuiceComponent.h"
#include "Combat/DuckVfxBurst.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Enemies/DuckEnemyData.h"
#include "EngineUtils.h"
#include "Haven/DuckHaven.h"
#include "Items/DuckItemData.h"
#include "Items/DuckRelicData.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "UI/DuckHUD.h"
#include "World/DuckCraftingStation.h"
#include "World/DuckInteractableInterface.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"
#include "World/DuckReviveTotem.h"
#include "World/DuckRiskShrine.h"
#include "World/DuckShop.h"

namespace
{
	const TCHAR* QuackSound = TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack");

	/** True when nothing solid stands between the eye and the target. */
	bool IsClear(const UWorld* World, const FVector& Eye, const AActor* Target, const AActor* Viewer)
	{
		const FBox Box = UDuckCommsComponent::GetPingBox(Target);
		const FVector Center = Box.GetCenter();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(DuckPing), false);
		Params.AddIgnoredActor(Target);
		if (Viewer) Params.AddIgnoredActor(Viewer);
		for (const FVector& Point : { Center, FVector(Center.X, Center.Y, Box.Max.Z) })
		{
			FHitResult Hit;
			if (!World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Params)) return true;
			// Pedestals and counters touch what stands on them.
			if (Box.ExpandBy(40.).IsInsideOrOn(Hit.ImpactPoint)) return true;
		}
		return false;
	}

	const ADuckReviveTotem* FindTotem(const ADuckPlayerState* Player)
	{
		// Two players may share a name, so take the totem nearest the body.
		const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
		const ADuckReviveTotem* Best = nullptr;
		double BestDist = TNumericLimits<double>::Max();
		for (TActorIterator<ADuckReviveTotem> It(Player->GetWorld()); It; ++It)
		{
			if (It->DownedPlayerName != Player->GetPlayerName()) continue;
			const double Dist = Pawn ? FVector::DistSquared(Pawn->GetActorLocation(), It->GetActorLocation()) : 0.;
			if (Dist < BestDist) { Best = *It; BestDist = Dist; }
		}
		return Best;
	}
}

bool FDuckCommsLimiter::Allow(double Now, double Slack)
{
	if (Now - Sent[Oldest] < Window - Slack) return false;
	Sent[Oldest] = Now;
	Oldest = (Oldest + 1) % Burst;
	return true;
}

UDuckCommsComponent::UDuckCommsComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UDuckCommsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDuckCommsComponent, Ping);
}

// ---------------------------------------------------------------- What can be pinged

bool UDuckCommsComponent::Classify(const AActor* Actor, EDuckPing& OutKind, FString& OutName)
{
	OutName.Reset();
	if (!IsValid(Actor) || Actor->IsHidden()) return false;

	if (const auto* Enemy = Cast<ADuckEnemyCharacter>(Actor))
	{
		if (Enemy->IsDead() || Enemy->IsBurrowed()) return false;
		OutKind = EDuckPing::Danger;
		OutName = Enemy->DisplayTitle;
		if (OutName.IsEmpty() && Enemy->EnemyData) OutName = Enemy->EnemyData->DisplayName.ToString();
		OutName.Split(TEXT(" — "), &OutName, nullptr);	// Bosses add their stage
		if (OutName.IsEmpty()) OutName = TEXT("Enemy");
		return true;
	}
	if (const auto* Pylon = Cast<ADuckBossPylon>(Actor))
	{
		OutKind = EDuckPing::Danger;
		OutName = TEXT("Pylon");
		return Pylon->IsPylonActive();
	}
	if (Actor->IsA<ADuckShop>())
	{
		OutKind = EDuckPing::Loot;
		OutName = TEXT("Shop");
		return true;
	}

	const auto* Useful = Cast<IDuckInteractableInterface>(Actor);
	if (!Useful) return false;
	OutKind = EDuckPing::Interact;
	OutName = Useful->GetPingName();
	auto NameIt = [&](const FString& Name) { if (OutName.IsEmpty()) OutName = Name; };

	if (const auto* Totem = Cast<ADuckReviveTotem>(Actor))
	{
		OutKind = EDuckPing::Help;
		NameIt(ADuckHUD::CleanPlayerName(Totem->DownedPlayerName) + TEXT(" needs help"));
	}
	else if (const auto* Chest = Cast<ADuckLootChest>(Actor))
	{
		OutKind = EDuckPing::Loot;
		return !Chest->bIsOpened;
	}
	else if (const auto* Pickup = Cast<ADuckLootPickup>(Actor))
	{
		OutKind = EDuckPing::Loot;
		if (Pickup->PickupKind == EDuckPickupKind::Gold) NameIt(TEXT("Gold"));
		else if (Pickup->RelicData) NameIt(Pickup->RelicData->DisplayName.ToString());
		else if (Pickup->ItemData) NameIt(Pickup->ItemData->DisplayName.ToString());
	}
	else if (const auto* Offer = Cast<ADuckShopOffer>(Actor))
	{
		OutKind = EDuckPing::Loot;
		if (Offer->bSold || !Offer->Relic) return false;
		NameIt(Offer->Relic->DisplayName.ToString());
	}
	else if (const auto* Shrine = Cast<ADuckRiskShrine>(Actor))
	{
		NameIt(TEXT("Blood Shrine"));
		return !Shrine->bCleared;
	}
	else if (const auto* Station = Cast<ADuckCraftingStation>(Actor))
	{
		NameIt(Station->StationAction == EDuckStationAction::UpgradeWeapon ? TEXT("Rift Forge")
			: Station->StationAction == EDuckStationAction::CraftHealthPotion ? TEXT("Elixir Brewer") : TEXT("Relic Forge"));
	}
	else if (const auto* Portal = Cast<ADuckBossPortal>(Actor))
	{
		NameIt(Portal->PortalMode == EDuckPortalMode::EnterBossArena ? TEXT("Boss Rift")
			: Portal->PortalMode == EDuckPortalMode::AdvanceNextStage ? TEXT("Rift to Duck Haven") : TEXT("Rift"));
		return Portal->bPortalActive;
	}
	else if (const auto* Place = Cast<ADuckHavenStation>(Actor))
	{
		NameIt(ADuckHavenStation::GetTitle(Place->Kind));
	}
	return true;
}

FBox UDuckCommsComponent::GetPingBox(const AActor* Actor)
{
	const FVector Spot = Actor->GetActorLocation();
	if (const auto* Body = Cast<ACharacter>(Actor))
	{
		const FVector Half(Body->GetCapsuleComponent()->GetScaledCapsuleRadius(), Body->GetCapsuleComponent()->GetScaledCapsuleRadius(),
			Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
		return FBox(Spot - Half, Spot + Half);
	}
	// The gate's foundation goes deep into the ground.
	if (const auto* Rift = Cast<ADuckBossPortal>(Actor)) return FBox(Spot - FVector(200., 200., 0.), FVector(Spot.X + 200., Spot.Y + 200., Rift->GetRiftTop().Z));
	// Solid meshes only: loot beams reach the sky.
	FBox Box(ForceInit);
	Actor->ForEachComponent<UStaticMeshComponent>(false, [&Box](const UStaticMeshComponent* Mesh)
	{
		if (Mesh->GetStaticMesh() && Mesh->IsVisible() && Mesh->IsCollisionEnabled()) Box += Mesh->Bounds.GetBox();
	});
	if (!Box.IsValid) return FBox(Spot - FVector(45., 45., 30.), Spot + FVector(45., 45., 70.));
	// Very large props keep a target of a sensible size around their middle.
	const FVector Center = Box.GetCenter();
	const FVector Half = Box.GetExtent().ComponentMin(FVector(200., 200., 300.));
	return FBox(FVector(Center.X, Center.Y, Box.Min.Z + Half.Z) - Half, FVector(Center.X, Center.Y, Box.Min.Z + Half.Z) + Half);
}

FVector UDuckCommsComponent::GetPingAnchor(const AActor* Actor)
{
	const FBox Box = GetPingBox(Actor);
	const FVector Center = Box.GetCenter();
	return FVector(Center.X, Center.Y, Box.Max.Z + 30.);
}

const TCHAR* UDuckCommsComponent::GetEmoteName(EDuckEmote Which)
{
	static const TCHAR* Names[NumEmotes] = { TEXT("Quack"), TEXT("Wave"), TEXT("Dance"), TEXT("Laugh"), TEXT("Cry"), TEXT("Angry"), TEXT("Thumbs up"), TEXT("Love") };
	return Which < EDuckEmote::MAX ? Names[static_cast<uint8>(Which)] : TEXT("");
}

// ---------------------------------------------------------------- Who is talking

ADuckPlayerController* UDuckCommsComponent::GetController() const
{
	const auto* Player = Cast<ADuckPlayerState>(GetOwner());
	return Player ? Cast<ADuckPlayerController>(Player->GetPlayerController()) : nullptr;
}

bool UDuckCommsComponent::IsLocal() const
{
	const auto* PC = GetController();
	return PC && PC->IsLocalController();
}

const ADuckPlayerCharacter* UDuckCommsComponent::GetViewer() const
{
	const auto* PC = GetController();
	if (!PC) return nullptr;
	// ServerWatch keeps the server's view target on the hero being watched.
	const auto* Watched = Cast<ADuckPlayerCharacter>(PC->GetViewTarget());
	return Watched ? Watched : Cast<ADuckPlayerCharacter>(PC->GetPawn());
}

const AActor* UDuckCommsComponent::GetBody() const
{
	const auto* Player = Cast<ADuckPlayerState>(GetOwner());
	if (!Player) return nullptr;
	if (Player->IsDowned())
	{
		if (const auto* Totem = FindTotem(Player)) return Totem;
	}
	return Player->GetPawn();
}

bool UDuckCommsComponent::MayTalk() const
{
	const auto* Player = Cast<ADuckPlayerState>(GetOwner());
	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	return Player && State && !Player->IsChoosingChampion() && State->StagePhase != EDuckStagePhase::MainMenu
		&& State->StagePhase != EDuckStagePhase::TeamWipe && State->StagePhase != EDuckStagePhase::GameOver;
}

float UDuckCommsComponent::GetPingAge() const
{
	const auto* State = GetWorld()->GetGameState();
	return State ? FMath::Max(0.f, float(State->GetServerWorldTimeSeconds()) - Ping.StartServerTime) : 0.f;
}

EDuckEmote UDuckCommsComponent::GetEmote(float& OutAge) const
{
	OutAge = GetWorld()->GetTimeSeconds() - EmoteTime;
	return OutAge < EmoteSeconds ? Emote : EDuckEmote::MAX;
}

// ---------------------------------------------------------------- Pings

bool UDuckCommsComponent::PingAim()
{
	const auto* PC = GetController();
	if (!PC || !PC->IsLocalController() || !MayTalk()) return false;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	const FVector Dir = Look.Vector();
	const auto* Viewer = GetViewer();
	// Start level with the hero, so things between the camera and the hero are never picked.
	const double Skip = Viewer ? FMath::Max(0., FVector::DotProduct(Viewer->GetActorLocation() - Eye, Dir)) : 0.;
	const FVector Start = Eye + Dir * Skip;
	const FVector End = Eye + Dir * PingRange;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DuckPing), false);
	if (Viewer) Params.AddIgnoredActor(Viewer);
	FHitResult Hit;
	const bool bGround = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);

	// Small things far away are hard to hit exactly, so the closest one to the crosshair wins.
	const AActor* Best = nullptr;
	double BestMiss = 1.;
	auto Consider = [&](const AActor* Actor)
	{
		EDuckPing Kind;
		FString Name;
		if (!Classify(Actor, Kind, Name)) return;
		const FBox Box = GetPingBox(Actor);
		const FVector Center = Box.GetCenter();
		const double Depth = FVector::DotProduct(Center - Eye, Dir);
		if (Depth < Skip || Depth > PingRange) return;
		const double Half = Box.GetExtent().Z;
		FVector OnRay, OnTarget;
		FMath::SegmentDistToSegmentSafe(Start, End, Center - FVector(0., 0., Half), Center + FVector(0., 0., Half), OnRay, OnTarget);
		const double Reach = Box.GetExtent().Size2D() * 0.75 + Depth * 0.02;
		const double Miss = FVector::Dist(OnRay, OnTarget) / Reach;
		if (Miss < BestMiss && IsClear(GetWorld(), Eye, Actor, Viewer))
		{
			BestMiss = Miss;
			Best = Actor;
		}
	};
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->IsA<ADuckEnemyCharacter>() || It->IsA<ADuckBossPylon>() || It->IsA<ADuckShop>() || It->Implements<UDuckInteractableInterface>()) Consider(*It);
	}
	const auto* Player = CastChecked<ADuckPlayerState>(GetOwner());
	// Nothing out there: only a downed player still has something to say.
	if (!Best && !bGround && !Player->IsDowned()) return false;
	if (!LocalLimit.Allow(FPlatformTime::Seconds())) return false;
	ServerPing(const_cast<AActor*>(Best), Best ? GetPingAnchor(Best) : bGround ? FVector(Hit.ImpactPoint) : FVector::ZeroVector);
	return true;
}

bool UDuckCommsComponent::CanSee(const AActor* Target) const
{
	const auto* PC = GetController();
	const auto* Viewer = GetViewer();
	if (!PC || !Viewer || FVector::DistSquared(Viewer->GetActorLocation(), Target->GetActorLocation()) > FMath::Square(double(PingRange) + 1000.)) return false;
	FVector Eye;
	FRotator Look;
	PC->GetPlayerViewPoint(Eye, Look);
	// The camera of a remote player may lag behind, or be missing. It never strays far from the hero.
	const FVector Head = Viewer->GetActorLocation() + FVector(0., 0., 80.);
	return IsClear(GetWorld(), Head, Target, Viewer)
		|| (FVector::DistSquared(Eye, Head) < FMath::Square(900.) && IsClear(GetWorld(), Eye, Target, Viewer));
}

void UDuckCommsComponent::ServerPing_Implementation(AActor* Target, FVector_NetQuantize Point)
{
	const auto* Viewer = GetViewer();
	if (!MayTalk() || !Viewer || Point.ContainsNaN() || !ServerLimit.Allow(FPlatformTime::Seconds(), 0.25)) return;

	EDuckPing Kind = EDuckPing::Go;
	FString Name;
	if (Target && (!Classify(Target, Kind, Name) || !CanSee(Target)))
	{
		// It died or moved out of sight on the way here. Say nothing about it.
		Target = nullptr;
		Kind = EDuckPing::Go;
		Name.Reset();
	}
	const auto* Player = CastChecked<ADuckPlayerState>(GetOwner());
	if (!Target && Player->IsDowned())
	{
		// Pinging the ground while downed calls for help.
		Target = const_cast<ADuckReviveTotem*>(FindTotem(Player));
		if (Target) Classify(Target, Kind, Name);
	}
	if (!Target && FVector::DistSquared(Viewer->GetActorLocation(), Point) > FMath::Square(double(PingRange) + 1000.)) return;

	const auto* State = GetWorld()->GetGameState<ADuckGameState>();
	++Ping.Serial;
	Ping.bLive = true;
	Ping.Kind = Kind;
	Ping.Target = Target;
	Ping.Location = Target ? GetPingAnchor(Target) : FVector(Point);
	Ping.Name = Name;
	Ping.StartServerTime = State->GetServerWorldTimeSeconds();
	PingPhase = static_cast<uint8>(State->StagePhase);
	SetComponentTickEnabled(true);
	GetOwner()->ForceNetUpdate();
	OnRep_Ping();
}

void UDuckCommsComponent::OnRep_Ping()
{
	if (Ping.Serial == PingSeen) return;
	PingSeen = Ping.Serial;
	// Someone who joins later sees a ping that is still up, without the fanfare.
	if (!Ping.bLive || GetPingAge() > 1.5f || GetNetMode() == NM_DedicatedServer) return;

	static const struct { const TCHAR* Sound; float Volume; float Pitch; } Cues[] = {
		{ TEXT("SFX_JumpPop"), 0.6f, 1.35f },
		{ TEXT("SFX_BossTelegraph"), 0.5f, 1.6f },
		{ TEXT("SFX_RelicPickup"), 0.45f, 1.35f },
		{ TEXT("SFX_RuneCast"), 0.5f, 1.35f },
		{ TEXT("SFX_ReviveChime"), 0.6f, 1.2f } };
	const auto& Cue = Cues[static_cast<uint8>(Ping.Kind)];
	UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Duck/Audio/%s.%s"), Cue.Sound, Cue.Sound)),
		Cue.Volume * (IsLocal() ? 0.7f : 1.f), Cue.Pitch);
	if (Ping.Kind == EDuckPing::Go)
	{
		ADuckVfxBurst::SpawnBurst(GetWorld(), Ping.Location + FVector(0., 0., 12.), FLinearColor(1.f, 0.78f, 0.36f), 20.f, 150.f, 0.45f, EDuckVfxShape::ShockwaveRing);
	}
}

// ---------------------------------------------------------------- Emotes

bool UDuckCommsComponent::SendEmote(EDuckEmote NewEmote)
{
	if (NewEmote >= EDuckEmote::MAX || !IsLocal() || !MayTalk()) return false;
	LastEmote = NewEmote;
	if (!LocalLimit.Allow(FPlatformTime::Seconds())) return false;
	ServerEmote(NewEmote);
	return true;
}

void UDuckCommsComponent::ServerEmote_Implementation(EDuckEmote NewEmote)
{
	if (NewEmote >= EDuckEmote::MAX || !MayTalk() || !ServerLimit.Allow(FPlatformTime::Seconds(), 0.25)) return;
	MulticastEmote(NewEmote);
}

void UDuckCommsComponent::MulticastEmote_Implementation(EDuckEmote NewEmote)
{
	if (NewEmote >= EDuckEmote::MAX || GetNetMode() == NM_DedicatedServer) return;
	Emote = NewEmote;
	EmoteTime = GetWorld()->GetTimeSeconds();
	const auto* Player = Cast<ADuckPlayerState>(GetOwner());
	if (auto* Hero = Player ? Cast<ADuckPlayerCharacter>(Player->GetPawn()) : nullptr; Hero && !Hero->IsDead()) Hero->PlayEmote(NewEmote);

	static const TArray<TPair<double, float>> Tunes[NumEmotes] = {
		{ { 0., 1.f } },
		{ { 0., 1.2f }, { 0.2, 1.4f } },
		{ { 0., 1.1f }, { 0.28, 1.4f }, { 0.56, 1.1f }, { 0.84, 1.6f } },
		{ { 0., 1.45f }, { 0.13, 1.6f }, { 0.26, 1.45f }, { 0.39, 1.6f }, { 0.52, 1.35f } },
		{ { 0., 0.8f }, { 0.35, 0.68f }, { 0.75, 0.56f } },
		{ { 0., 0.62f }, { 0.16, 0.55f } },
		{ { 0., 1.3f } },
		{ { 0., 1.3f }, { 0.22, 1.65f } } };
	Quacks.Reset();
	for (const auto& Note : Tunes[static_cast<uint8>(NewEmote)])
	{
		if (Note.Key <= 0.) PlayQuack(Note.Value);
		else Quacks.Emplace(EmoteTime + Note.Key, Note.Value);
	}
	if (Quacks.Num()) SetComponentTickEnabled(true);
}

void UDuckCommsComponent::PlayQuack(float Pitch) const
{
	const AActor* Body = GetBody();
	// A downed player watches from elsewhere and should still hear their own quack.
	if (IsLocal() || !Body) UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, QuackSound), 0.7f, Pitch);
	else UDuckCombatJuiceComponent::PlayWorldSfx(GetWorld(), QuackSound, Body->GetActorLocation(), 0.95f, Pitch, 0.f);
}

void UDuckCommsComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	const double Now = GetWorld()->GetTimeSeconds();
	while (Quacks.Num() && Quacks[0].Key <= Now)
	{
		PlayQuack(Quacks[0].Value);
		Quacks.RemoveAt(0);
	}

	const bool bWatchPing = GetOwner()->HasAuthority() && Ping.bLive;
	if (bWatchPing)
	{
		const auto* State = GetWorld()->GetGameState<ADuckGameState>();
		EDuckPing Kind;
		FString Name;
		// A target that is gone takes its marker along, and so does the end of the stage.
		const bool bGone = Ping.Kind != EDuckPing::Go && !Classify(Ping.Target, Kind, Name);
		if (bGone || GetPingAge() >= PingSeconds || !State || static_cast<uint8>(State->StagePhase) != PingPhase)
		{
			Ping.bLive = false;
			Ping.Target = nullptr;
			Ping.Name.Reset();
			GetOwner()->ForceNetUpdate();
		}
		else if (Ping.Target)
		{
			// Keeps the marker moving for players too far away to have the actor.
			const FVector Anchor = GetPingAnchor(Ping.Target);
			if (FVector::DistSquared(Anchor, Ping.Location) > FMath::Square(60.)) Ping.Location = Anchor;
		}
	}
	if (!Quacks.Num() && !(GetOwner()->HasAuthority() && Ping.bLive)) SetComponentTickEnabled(false);
}
