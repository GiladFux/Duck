#include "Haven/DuckHaven.h"
#include "Boss/DuckBossPortal.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckMusicSubsystem.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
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

	FVector AtAngle(double Degrees, double Radius)
	{
		return FRotator(0., Degrees, 0.).Vector() * Radius;
	}
	// The layout matches Tools/blender/build_haven.py. Garden distances are the ones from there, before it grows.
	FTransform InGarden(double Degrees, double Radius)
	{
		const FVector Spot = AtAngle(Degrees, Radius * ADuckHaven::Grow);
		return FTransform((-Spot).Rotation(), ADuckHaven::Center + Spot);
	}
	constexpr double BoardAngle = 72.;
	constexpr double Lagoon = -70.;
	constexpr double DeckHeights[] = {0., 0., 0., 480., 0., 0., 300., 300., 0.};
	static_assert(UE_ARRAY_COUNT(DeckHeights) == ADuckHaven::NumSections + 1);
	// The start deck has room for the whole party.
	double GetGateSize(int32 Index) { return Index == 0 ? 0.86 : 0.7; }
	// The pen in front of the station. Half its width, and how far the gate and the back are away.
	constexpr double PenHalf = 290., PenFront = 300., PenBack = -580.;

	struct FSceneryPart { const TCHAR* Mesh; bool bSolid; bool bShadow; };
	const FSceneryPart SceneryParts[] = {
		{TEXT("SM_HavenTrack"), true, true}, {TEXT("SM_HavenVillage"), true, true},
		{TEXT("SM_HavenTrees"), false, true}, {TEXT("SM_HavenGrove"), false, true}, {TEXT("SM_HavenPlants"), false, false},
		{TEXT("SM_HavenWater"), false, false}, {TEXT("SM_HavenFalls"), false, false}, {TEXT("SM_HavenHorizon"), false, false}};

	struct FFloatingDuck { FVector Spot; float Yaw; float Size; };
	TArray<FFloatingDuck> MakeFloatingDucks()
	{
		// One plays under the waterfall.
		TArray<FFloatingDuck> Out = {{FVector(850., -260., -30.) * ADuckHaven::Grow, 150.f, 1.5f}};
		// Spectators float between the islets.
		static const FVector2D Spots[] = {{26., 4700.}, {54., 4550.}, {83., 5300.}, {112., 4900.}, {140., 5000.}, {167., 5200.},
			{194., 4800.}, {218., 4750.}, {241., 5300.}, {266., 5000.}, {291., 4900.}, {317., 5000.}, {342., 4800.}};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Spots); ++I)
		{
			Out.Add({AtAngle(Spots[I].X, Spots[I].Y) + FVector(0., 0., Lagoon - 4.), static_cast<float>(Spots[I].X + 180. + 35. * FMath::Sin(I * 2.1)), 2.2f + 0.7f * (I % 3)});
		}
		// Giants watch the race from further out.
		for (int32 I = 0; I < 7; ++I) Out.Add({AtAngle(20. + I * 51.4, 7600. + 900. * (I % 3)) + FVector(0., 0., Lagoon - 20.), 200.f + I * 51.4f, 17.f + 3.f * (I % 3)});
		return Out;
	}
	const FVector Pond = FVector(-900., 620., -27.) * ADuckHaven::Grow;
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

	for (auto* Part : {&Pen, &Bars})
	{
		*Part = CreateDefaultSubobject<UStaticMeshComponent>(Part == &Pen ? TEXT("Pen") : TEXT("Bars"));
		(*Part)->SetupAttachment(InteractSphere);
		(*Part)->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	}
	Bars->SetRelativeLocation(FVector(PenFront, 0., 0.));

	auto AddText = [this](const TCHAR* Name, float Z, float Size, const FColor& Color)
	{
		auto* Text = CreateDefaultSubobject<UTextRenderComponent>(Name);
		Text->SetupAttachment(Bars);
		Text->SetRelativeLocation(FVector(21., 0., Z));
		Text->SetHorizontalAlignment(EHTA_Center);
		Text->SetVerticalAlignment(EVRTA_TextCenter);
		Text->SetWorldSize(Size);
		Text->SetText(FText::GetEmpty());
		Text->SetTextRenderColor(Color);
		return Text;
	};
	SignTitle = AddText(TEXT("SignTitle"), 350.f, 19.f, FColor(70, 38, 20));
	SignText = AddText(TEXT("SignText"), 308.f, 34.f, FColor(150, 20, 24));
}

void ADuckHavenStation::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(ADuckHavenStation, Kind, COND_InitialOnly);
	DOREPLIFETIME_CONDITION(ADuckHavenStation, OpensInStages, COND_InitialOnly);
}

void ADuckHavenStation::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Meshes[] = {TEXT("SM_DuckFountain"), TEXT("SM_SacrificeAltar"), TEXT("SM_RaceBoard")};
	Model->SetStaticMesh(LoadMesh(Meshes[static_cast<uint8>(Kind)]));

	if (HasPen()) Pen->SetStaticMesh(LoadMesh(TEXT("SM_HavenPen")));
	if (HasPen() && !IsOpen())
	{
		Bars->SetStaticMesh(LoadMesh(TEXT("SM_HavenBars")));
		SignTitle->SetText(FText::FromString(FString(GetTitle(Kind)).ToUpper()));
		SignText->SetText(FText::FromString(FString::Printf(TEXT("OPENS IN<br>%d %s"), OpensInStages, OpensInStages == 1 ? TEXT("STAGE") : TEXT("STAGES"))));
	}
}

bool ADuckHavenStation::IsTrespassing(const FVector& Location) const
{
	const FVector Local = GetActorTransform().InverseTransformPosition(Location);
	return HasPen() && !IsOpen() && Local.X > PenBack && Local.X < PenFront - 45. && FMath::Abs(Local.Y) < PenHalf - 25. && Local.Z < 300.;
}

const TCHAR* ADuckHavenStation::GetTitle(EDuckHavenStation Kind)
{
	const TCHAR* Titles[] = {TEXT("Duck Power Fountain"), TEXT("Altar of Sacrifice"), TEXT("Duck Haven Race")};
	return Titles[static_cast<uint8>(Kind)];
}

bool ADuckHavenStation::CanInteract_Implementation(ADuckPlayerCharacter* Interactor) const
{
	return Interactor && !Interactor->IsDead() && IsOpen();
}

FText ADuckHavenStation::GetInteractPrompt_Implementation(ADuckPlayerCharacter* Interactor) const
{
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
	if (!HasAuthority() || !PS || !IsOpen() || Interactor->IsDead()) return;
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
	for (int32 I = 0; I <= NumSections; ++I) AddPart(FName(TEXT("Gate"), I + 1), Gates);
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

FTransform ADuckHaven::GetGate(int32 Index)
{
	Index = FMath::Clamp(Index, 0, NumSections);
	const double Angle = FirstGateAngle + SectionAngle * Index;
	return FTransform(FRotator(0., Angle + 90., 0.), Center + AtAngle(Angle, CourseRadius) + FVector(0., 0., DeckHeights[Index]));
}

FTransform ADuckHaven::GetCheckpoint(int32 Index, int32 Lane)
{
	const FTransform Gate = GetGate(Index);
	return FTransform(Gate.GetRotation(), Gate.TransformPosition(FVector(-110., (Lane - 1.5) * 95., 115.)));
}

bool ADuckHaven::IsOffCourse(const FVector& Location)
{
	// Feet well below the surface, on the beach or on the islets
	const double Distance = FVector::Dist2D(Location, Center);
	return Location.Z - Center.Z < Lagoon + 50. || Distance < CourseRadius - 325. || Distance > CourseRadius + 480.;
}

void ADuckHaven::BeginPlay()
{
	Super::BeginPlay();
	Ground->SetStaticMesh(LoadMesh(TEXT("SM_HavenIsland")));
	for (int32 I = 0; I < Scenery.Num(); ++I) Scenery[I]->SetStaticMesh(LoadMesh(SceneryParts[I].Mesh));
	for (UStaticMeshComponent* Duck : Ducks) Duck->SetStaticMesh(LoadMesh(TEXT("SM_RubberDuck")));
	for (int32 I = 0; I < Gates.Num(); ++I)
	{
		FTransform Gate = GetGate(I);
		Gate.SetScale3D(FVector(GetGateSize(I)));
		Gates[I]->SetStaticMesh(LoadMesh(TEXT("SM_RaceGate")));
		Gates[I]->SetWorldTransform(Gate);
	}
	NextGateRing->SetStaticMesh(LoadMesh(TEXT("SM_RaceRing")));
	if (HasAuthority()) SetActorHiddenInGame(true);
}

FTransform ADuckHaven::GetRaceReturn(int32 Lane)
{
	// Outside the gate of the pen
	const FVector Out = AtAngle(BoardAngle, 1.);
	const FVector Side = AtAngle(BoardAngle + 90., 1.);
	return FTransform(Out.Rotation(), Center + Out * 960. + Side * (Lane - 1.5) * 100. + FVector(0., 0., 115.));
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

	auto AddStation = [&](EDuckHavenStation Kind, const FTransform& Pose, int32 Every)
	{
		auto* Station = World->SpawnActorDeferred<ADuckHavenStation>(ADuckHavenStation::StaticClass(), Pose, nullptr, nullptr,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		Station->Kind = Kind;
		Station->OpensInStages = (Every - ClearedStage % Every) % Every;
		Station->FinishSpawning(Pose);
		Stations.Add(Station);
	};
	AddStation(EDuckHavenStation::Stats, FTransform(FRotator(0.f, 180.f, 0.f), Center + FVector(30., 190., 4.) * Grow), 1);
	AddStation(EDuckHavenStation::Altar, InGarden(112., 1090.), Rules.AltarEveryStages);
	AddStation(EDuckHavenStation::Race, InGarden(BoardAngle, 1130.), Rules.RaceEveryStages);

	if (const auto* Registry = UDuckContentRegistry::Get(this))
	{
		// A row of stalls, the cheapest next to the nest
		for (int32 Rarity = 0; Rarity < UE_ARRAY_COUNT(Rules.HavenShopItems); ++Rarity)
		{
			const auto Tier = static_cast<EDuckRarity>(Rarity);
			const TArray<UDuckRelicData*> Stock = Registry->RollShopRelics(Tier, FMath::Min(Rules.HavenShopItems[Rarity], ADuckShop::Slots));
			if (Stock.IsEmpty()) continue;
			Stations.Add(ADuckShop::Open(World, InGarden(-113. + 21. * Rarity, 1120.), Tier, Stock, true, Rarity * ADuckShop::Slots));
		}
	}

	const FTransform RiftPose = InGarden(30., 1130.);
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
		if (It->Kind == Kind) return It->IsOpen() && FVector::Dist2D(It->GetActorLocation(), Hero->GetActorLocation()) < 800.f;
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
			auto* Player = Cast<ADuckPlayerState>(Member);
			if (!Player) continue;
			Player->GetHaven()->TickVisit(DeltaTime);
			const auto* Hero = Cast<ADuckPlayerCharacter>(Player->GetPawn());
			if (!Hero || !Hero->GetCharacterMovement()->IsMovingOnGround()) continue;
			for (AActor* Station : Stations)
			{
				const auto* Closed = Cast<ADuckHavenStation>(Station);
				if (!Closed || !Closed->IsTrespassing(Hero->GetActorLocation())) continue;
				const FTransform Pose = Closed->GetActorTransform();
				Player->GetHaven()->MoveHero(FTransform((-Pose.GetUnitAxis(EAxis::X)).Rotation(), Pose.TransformPosition(FVector(PenFront + 150., 0., 115.))));
			}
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
		Gate.SetScale3D(FVector(1.f, Pulse, Pulse) * GetGateSize(Haven->NextGate));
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
		Play(TEXT("/Game/Duck/Audio/SFX_RelicPickup.SFX_RelicPickup"), 0.5f, 0.9f + 0.05f * Haven->NextGate);
	}
	if (Haven->RaceFalls > LastFalls)
	{
		Play(TEXT("/Game/Duck/Audio/SFX_JumpPop.SFX_JumpPop"), 0.8f, 0.55f);
		Play(TEXT("/Game/Duck/Audio/SFX_DuckQuack.SFX_DuckQuack"), 0.5f, 0.75f);
	}
	LastFalls = Haven->RaceFalls;
	LastPhase = Phase;
	LastGate = Haven->NextGate;
}
