#include "Haven/DuckHaven.h"
#include "Boss/DuckBossPortal.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Haven/DuckHavenComponent.h"
#include "Items/DuckRelicData.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "World/DuckShop.h"

namespace
{
	UStaticMesh* LoadMesh(const TCHAR* Name)
	{
		return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Duck/Meshes/%s.%s"), Name, Name));
	}

	bool IsVisiting(const UWorld* World)
	{
		const auto* State = World->GetGameState<ADuckGameState>();
		return State && State->StagePhase == EDuckStagePhase::Haven;
	}

	// The layout matches Tools/blender/build_haven.py: angle and distance from the center.
	FVector AtAngle(double Degrees, double Radius)
	{
		return FRotator(0., Degrees, 0.).Vector() * Radius;
	}
	constexpr double BoardAngle = 72.;

	struct FSceneryPart { const TCHAR* Mesh; bool bSolid; bool bShadow; };
	const FSceneryPart SceneryParts[] = {
		{TEXT("SM_HavenTrack"), true, false}, {TEXT("SM_HavenVillage"), true, true},
		{TEXT("SM_HavenTrees"), false, true}, {TEXT("SM_HavenGrove"), false, true}, {TEXT("SM_HavenPlants"), false, false},
		{TEXT("SM_HavenWater"), false, false}, {TEXT("SM_HavenFalls"), false, false}, {TEXT("SM_HavenHorizon"), false, false}};

	struct FFloatingDuck { FVector Spot; float Yaw; float Size; };
	TArray<FFloatingDuck> MakeFloatingDucks()
	{
		// One plays under the waterfall and one floats on every pond by the track.
		TArray<FFloatingDuck> Out = {{FVector(850., -260., -30.), 150.f, 1.5f}};
		static const FVector2D Lakes[] = {{18., 2950.}, {100., 2920.}, {160., 3010.}, {232., 2960.}, {305., 2930.}};
		for (const FVector2D& Lake : Lakes)
		{
			const double Level = ADuckHaven::TrackPoint(FMath::DegreesToRadians(Lake.X)).Z - ADuckHaven::Center.Z;
			Out.Add({AtAngle(Lake.X, Lake.Y) + FVector(0., 0., Level - 30.), static_cast<float>(Lake.X * 3.), 2.6f});
		}
		// Giants watch the race from the lagoon.
		for (int32 I = 0; I < 7; ++I) Out.Add({AtAngle(20. + I * 51.4, 7300. + 900. * (I % 3)) + FVector(0., 0., -260.), 200.f + I * 51.4f, 17.f + 3.f * (I % 3)});
		return Out;
	}
	const FVector Pond(-900., 620., -28.);
	constexpr int32 Ducklings = 5;
}

// ============================================================================
// STATIONS
// ============================================================================

ADuckHavenStation::ADuckHavenStation()
{
	bReplicates = true;

	InteractSphere = CreateDefaultSubobject<USphereComponent>(TEXT("InteractSphere"));
	InteractSphere->InitSphereRadius(200.f);
	InteractSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractSphere->SetCollisionObjectType(ECC_WorldDynamic);
	InteractSphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	SetRootComponent(InteractSphere);

	Model = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Model"));
	Model->SetupAttachment(InteractSphere);
	Model->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
}

void ADuckHavenStation::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckHavenStation, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckHavenStation, OpensAfterStage, COND_InitialOnly);
}

void ADuckHavenStation::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Meshes[] = {TEXT("SM_DuckFountain"), TEXT("SM_SacrificeAltar"), TEXT("SM_RaceBoard")};
	Model->SetStaticMesh(LoadMesh(Meshes[static_cast<uint8>(Kind)]));
}

const TCHAR* ADuckHavenStation::GetTitle(EDuckHavenStation Kind)
{
	const TCHAR* Titles[] = {TEXT("Duck Power Fountain"), TEXT("Altar of Sacrifice"), TEXT("Duck Haven Race")};
	return Titles[static_cast<uint8>(Kind)];
}

bool ADuckHavenStation::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return Interactor && !Interactor->IsDead();
}

FText ADuckHavenStation::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
	if (OpensAfterStage > 0)
	{
		return FText::FromString(FString::Printf(TEXT("%s \u00b7 Opens after stage %d"), GetTitle(Kind), OpensAfterStage));
	}
	if (Kind == EDuckHavenStation::Race)
	{
		const auto* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
		if (PS && PS->GetHaven()->RacePhase == EDuckRacePhase::Finished)
		{
			return FText::FromString(FString::Printf(TEXT("%s \u00b7 Finished in %.2f s"), GetTitle(Kind), PS->GetHaven()->RaceTime));
		}
		return FText::FromString(TEXT("[E] Go to the start line"));
	}
	return FText::FromString(FString::Printf(TEXT("[E] %s"), GetTitle(Kind)));
}

void ADuckHavenStation::Interact_Implementation(ADuckPlayerCharacter* Interactor)
{
	auto* PS = Interactor ? Interactor->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!HasAuthority() || !PS || OpensAfterStage > 0 || Interactor->IsDead()) return;
	if (Kind == EDuckHavenStation::Race)
	{
		PS->GetHaven()->StartRace();
	}
	else if (auto* PC = Cast<ADuckPlayerController>(Interactor->GetController()))
	{
		PC->ClientOpenHavenPanel(Kind);
	}
}

// ============================================================================
// ISLAND
// ============================================================================

ADuckHaven::ADuckHaven()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;

	Ground = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Ground"));
	SetRootComponent(Ground);
	// A movable floor counts as a moving platform. Guests who join later would then see heroes standing on it far away.
	Ground->SetMobility(EComponentMobility::Stationary);
	Ground->SetCollisionObjectType(ECC_WorldStatic);
	Ground->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Ground->SetCollisionResponseToAllChannels(ECR_Block);

	auto AddPart = [this](const FName Name, TArray<TObjectPtr<UStaticMeshComponent>>& Parts)
	{
		auto* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(Ground);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Parts.Add(Part);
		return Part;
	};
	for (const FSceneryPart& Info : SceneryParts)
	{
		auto* Part = AddPart(Info.Mesh, Scenery);
		Part->SetCastShadow(Info.bShadow);
		if (!Info.bSolid) continue;
		Part->SetMobility(EComponentMobility::Stationary);
		Part->SetCollisionObjectType(ECC_WorldStatic);
		Part->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Part->SetCollisionResponseToAllChannels(ECR_Block);
		// The camera looks through houses and lanterns.
		if (Info.bShadow) Part->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
	for (int32 I = 0; I < NumGates; ++I) AddPart(FName(TEXT("Gate"), I + 1), Gates);
	const TArray<FFloatingDuck> Floating = MakeFloatingDucks();
	for (int32 I = 0; I < Floating.Num() + Ducklings; ++I)
	{
		// The giants are too far out for their shadows to matter.
		AddPart(FName(TEXT("Duck"), I + 1), Ducks)->SetCastShadow(I >= Floating.Num() || Floating[I].Size < 10.f);
	}

	NextGateRing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("NextGateRing"));
	NextGateRing->SetupAttachment(Ground);
	NextGateRing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	NextGateRing->SetCastShadow(false);
	NextGateRing->SetVisibility(false);
}

FVector ADuckHaven::TrackPoint(double Angle)
{
	const double Radius = 3680. + 260. * FMath::Sin(5. * Angle) + 150. * FMath::Sin(3. * Angle + 1.1);
	const double Height = 70. * (1. - FMath::Cos(4. * Angle)) + 45. * (1. - FMath::Cos(7. * Angle));
	return Center + FVector(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle), Height);
}

FTransform ADuckHaven::GetGate(int32 Index)
{
	const double Angle = UE_DOUBLE_TWO_PI * (Index % NumGates) / NumGates;
	const FVector Along = (TrackPoint(Angle + 0.01) - TrackPoint(Angle - 0.01)).GetSafeNormal2D();
	return FTransform(Along.Rotation(), TrackPoint(Angle));
}

void ADuckHaven::BeginPlay()
{
	Super::BeginPlay();
	Ground->SetStaticMesh(LoadMesh(TEXT("SM_HavenIsland")));
	for (int32 I = 0; I < Scenery.Num(); ++I) Scenery[I]->SetStaticMesh(LoadMesh(SceneryParts[I].Mesh));
	for (UStaticMeshComponent* Duck : Ducks) Duck->SetStaticMesh(LoadMesh(TEXT("SM_RubberDuck")));
	for (int32 I = 0; I < NumGates; ++I)
	{
		Gates[I]->SetStaticMesh(LoadMesh(TEXT("SM_RaceGate")));
		Gates[I]->SetWorldTransform(GetGate(I));
	}
	NextGateRing->SetStaticMesh(LoadMesh(TEXT("SM_RaceRing")));
	if (HasAuthority()) SetActorHiddenInGame(true);
}

FTransform ADuckHaven::GetRaceReturn(int32 Lane)
{
	const FVector Out = AtAngle(BoardAngle, 1.);
	const FVector Side = AtAngle(BoardAngle + 90., 1.);
	return FTransform(Out.Rotation(), Center + Out * 850. + Side * (Lane - 1.5) * 100. + FVector(0., 0., 115.));
}

void ADuckHaven::MoveDucks(float DeltaTime)
{
	const double Now = GetWorld()->GetTimeSeconds();
	static const TArray<FFloatingDuck> Floating = MakeFloatingDucks();
	for (int32 I = 0; I < Ducks.Num(); ++I)
	{
		const int32 Swimmer = I - Floating.Num();
		FVector Spot;
		FRotator Turn;
		double Size, Pace = 1.6;
		if (Swimmer < 0)
		{
			const FFloatingDuck& Duck = Floating[I];
			Spot = Duck.Spot;
			Size = Duck.Size;
			Pace = 1.9 / FMath::Sqrt(Size);
			Turn.Yaw = Duck.Yaw + 14. * FMath::Sin(Now * Pace * 0.31 + I);
		}
		else
		{
			// The mother leads and the ducklings follow in a line.
			const double Angle = Now * 0.42 - (Swimmer ? 0.36 + 0.34 * Swimmer : 0.);
			const double Radius = 118. + 14. * FMath::Sin(Angle * 3.);
			Spot = Pond + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.) * Radius;
			Size = Swimmer ? 0.36 : 0.78;
			Pace = Swimmer ? 4. : 2.4;
			Turn.Yaw = FMath::RadiansToDegrees(Angle) + 90. + 5. * FMath::Sin(Now * Pace + I);
		}
		Turn.Pitch = 3.5 * FMath::Sin(Now * Pace + I * 1.7);
		Turn.Roll = 4. * FMath::Sin(Now * Pace * 0.8 + I);
		Spot.Z += 3. * Size * FMath::Sin(Now * Pace * 1.1 + I * 2.1);
		Ducks[I]->SetWorldTransform(FTransform(Turn, Center + Spot, FVector(Size)));
	}

	QuackTimer -= DeltaTime;
	if (QuackTimer < 0.f)
	{
		QuackTimer = FMath::FRandRange(8.f, 17.f);
		UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack")),
			FMath::FRandRange(0.12f, 0.24f), FMath::FRandRange(1.05f, 1.7f));
	}
}

void ADuckHaven::Open(int32 ClearedStage)
{
	Close();
	SetActorHiddenInGame(false);
	const auto& Rules = DuckBalance::RewardRules();
	UWorld* World = GetWorld();

	auto Place = [](double Degrees, double Radius)
	{
		const FVector Spot = AtAngle(Degrees, Radius);
		return FTransform((-Spot).Rotation(), Center + Spot);
	};
	auto AddStation = [&](EDuckHavenStation Kind, const FTransform& Pose, int32 Every)
	{
		auto* Station = World->SpawnActorDeferred<ADuckHavenStation>(ADuckHavenStation::StaticClass(), Pose, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Station->Kind = Kind;
		Station->OpensAfterStage = ClearedStage % Every ? (ClearedStage / Every + 1) * Every : 0;
		Station->FinishSpawning(Pose);
		Stations.Add(Station);
	};
	AddStation(EDuckHavenStation::Stats, FTransform(FRotator(0.f, 180.f, 0.f), Center + FVector(30., 190., 5.)), 1);
	AddStation(EDuckHavenStation::Altar, Place(112., 1090.), Rules.AltarEveryStages);
	AddStation(EDuckHavenStation::Race, Place(BoardAngle, 1130.), Rules.RaceEveryStages);

	if (const auto* Registry = UDuckContentRegistry::Get(this))
	{
		const TArray<UDuckRelicData*> Stock = Registry->RollShopRelics(Rules.HavenItemCount);
		for (int32 First = 0; First < Stock.Num(); First += ADuckShop::Slots)
		{
			const FTransform Pose = Place(First ? -62. : -98., 1120.);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Shop = World->SpawnActor<ADuckShop>(Pose.GetLocation(), Pose.Rotator(), Params);
			if (!Shop) continue;
			Shop->Stock(MakeArrayView(Stock).Slice(First, FMath::Min(ADuckShop::Slots, Stock.Num() - First)), true, First);
			Stations.Add(Shop);
		}
	}

	const FTransform RiftPose = Place(30., 1130.);
	auto* Rift = World->SpawnActorDeferred<ADuckBossPortal>(ADuckBossPortal::StaticClass(), RiftPose, nullptr, nullptr,
		ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Rift->PortalMode = EDuckPortalMode::LeaveHaven;
	Rift->FinishSpawning(RiftPose);
	Stations.Add(Rift);
}

void ADuckHaven::Close()
{
	for (AActor* Station : Stations)
	{
		if (IsValid(Station)) Station->Destroy();
	}
	Stations.Reset();
	SetActorHiddenInGame(true);
}

bool ADuckHaven::IsAtStation(const ADuckPlayerCharacter* Hero, EDuckHavenStation Kind)
{
	if (!Hero || Hero->IsDead() || !IsVisiting(Hero->GetWorld())) return false;
	for (TActorIterator<ADuckHavenStation> It(Hero->GetWorld()); It; ++It)
	{
		if (It->Kind == Kind) return It->OpensAfterStage == 0 && FVector::Dist2D(It->GetActorLocation(), Hero->GetActorLocation()) < 800.f;
	}
	return false;
}

void ADuckHaven::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!IsVisiting(GetWorld())) return;
	if (HasAuthority())
	{
		for (APlayerState* Member : GetWorld()->GetGameState()->PlayerArray)
		{
			if (auto* Player = Cast<ADuckPlayerState>(Member)) Player->GetHaven()->TickVisit(DeltaTime);
		}
	}
	if (GetNetMode() != NM_DedicatedServer)
	{
		MoveDucks(DeltaTime);
		UpdateLocalRace(DeltaTime);
	}
}

void ADuckHaven::UpdateLocalRace(float DeltaTime)
{
	const auto* PC = GetWorld()->GetFirstPlayerController();
	const auto* Player = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	if (!Player) return;
	const auto* Haven = Player->GetHaven();
	const bool bRacing = Haven->RacePhase == EDuckRacePhase::Ready || Haven->RacePhase == EDuckRacePhase::Running;
	if (NextGateRing->IsVisible() != bRacing) NextGateRing->SetVisibility(bRacing);
	if (bRacing)
	{
		FTransform Gate = GetGate(Haven->NextGate);
		const float Pulse = 1.f + 0.03f * FMath::Sin(GetWorld()->GetTimeSeconds() * 7.f);
		Gate.SetScale3D(FVector(1.f, Pulse, Pulse));
		NextGateRing->SetWorldTransform(Gate);
	}

	const int32 Phase = static_cast<int32>(Haven->RacePhase);
	auto Play = [this](const TCHAR* Path, float Volume, float Pitch)
	{
		UDuckMusicSubsystem::PlayScaledSfx2D(this, LoadObject<USoundBase>(nullptr, Path), Volume, Pitch);
	};
	if (Phase != LastPhase)
	{
		if (Haven->RacePhase == EDuckRacePhase::Finished) Play(TEXT("/Game/Duck/Audio/SFX_ReviveChime.SFX_ReviveChime"), 0.7f, 1.35f);
		else if (Haven->RacePhase == EDuckRacePhase::TooSlow) Play(TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack"), 0.8f, 0.6f);
	}
	if (Haven->RacePhase == EDuckRacePhase::Running && Haven->NextGate != LastGate)
	{
		Play(TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup"), 0.5f, 0.9f + 0.03f * Haven->NextGate);
	}
	LastPhase = Phase;
	LastGate = Haven->NextGate;
}
