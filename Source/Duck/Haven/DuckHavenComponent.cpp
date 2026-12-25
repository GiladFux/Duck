#include "Haven/DuckHavenComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "Haven/DuckHaven.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Net/UnrealNetwork.h"

UDuckHavenComponent::UDuckHavenComponent()
{
	SetIsReplicatedByDefault(true);
}

void UDuckHavenComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDuckHavenComponent, DuckPower);
	DOREPLIFETIME(UDuckHavenComponent, Bonus);
	DOREPLIFETIME(UDuckHavenComponent, Gain);
	DOREPLIFETIME(UDuckHavenComponent, ConvertedGold);
	DOREPLIFETIME(UDuckHavenComponent, ConvertedPower);
	DOREPLIFETIME(UDuckHavenComponent, ChestPrice);
	DOREPLIFETIME(UDuckHavenComponent, BoughtOffers);
	DOREPLIFETIME(UDuckHavenComponent, UsedAltarTiers);
	DOREPLIFETIME(UDuckHavenComponent, bReady);
	DOREPLIFETIME(UDuckHavenComponent, RacePhase);
	DOREPLIFETIME(UDuckHavenComponent, NextGate);
	DOREPLIFETIME(UDuckHavenComponent, RaceStartTime);
	DOREPLIFETIME(UDuckHavenComponent, RaceTime);
	DOREPLIFETIME(UDuckHavenComponent, RaceFalls);
	DOREPLIFETIME(UDuckHavenComponent, RacePowerWon);
	DOREPLIFETIME(UDuckHavenComponent, RaceRelicsWon);
}

ADuckPlayerState* UDuckHavenComponent::GetPlayer() const
{
	return CastChecked<ADuckPlayerState>(GetOwner());
}

ADuckPlayerCharacter* UDuckHavenComponent::GetHero() const
{
	return Cast<ADuckPlayerCharacter>(GetPlayer()->GetPawn());
}

void UDuckHavenComponent::ResetForNewRun()
{
	DuckPower = 0;
	for (float& Amount : Bonus) Amount = 0.f;
	BeginVisit(0);
}

void UDuckHavenComponent::BeginVisit(int32 InChestPrice)
{
	ChestPrice = InChestPrice;
	auto* Inventory = GetPlayer()->GetInventoryComponent();
	ConvertedPower = ChestPrice > 0 ? Inventory->Gold / ChestPrice : 0;
	ConvertedGold = ConvertedPower * ChestPrice;
	if (Inventory->SpendGold(ConvertedGold)) DuckPower += ConvertedPower;

	BoughtOffers = 0;
	UsedAltarTiers = 0;
	bReady = false;
	RacePhase = EDuckRacePhase::Idle;
	NextGate = 0;
	RaceTime = 0.f;
	RacePowerWon = RaceRelicsWon = RaceFalls = 0;
}

bool UDuckHavenComponent::SpendDuckPower(int32 Amount)
{
	if (Amount < 0 || DuckPower < Amount) return false;
	DuckPower -= Amount;
	return true;
}

bool UDuckHavenComponent::BuyStat(EDuckHavenStat Stat, int32 Count)
{
	Count = FMath::Min(Count, DuckPower);
	if (Stat >= EDuckHavenStat::Count || Count <= 0) return false;

	ADuckPlayerState* Player = GetPlayer();
	const auto* Attributes = Player->GetDuckAttributeSet();
	const float OldMaxHealth = Attributes->GetMaxHealth();
	const int32 Index = static_cast<int32>(Stat);
	DuckPower -= Count;
	Bonus[Index] += Gain[Index] * Count;
	Player->ApplyLevelStats();

	// Bought health arrives filled, like a relic that raises it.
	const float Added = Attributes->GetMaxHealth() - OldMaxHealth;
	if (Added > 0.f)
	{
		Player->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Attributes->GetHealth() + Added);
	}
	static const FLinearColor Colors[] = {{0.25f, 1.f, 0.45f}, {1.f, 0.35f, 0.2f}, {0.3f, 0.75f, 1.f}};
	Celebrate(Colors[Index]);
	return true;
}

void UDuckHavenComponent::ServerBuyStat_Implementation(EDuckHavenStat Stat, int32 Count)
{
	if (ADuckHaven::IsAtStation(GetHero(), EDuckHavenStation::Stats)) BuyStat(Stat, Count);
}

TArray<UDuckRelicData*> UDuckHavenComponent::GetAltarRewards(EDuckRarity Rarity, TConstArrayView<FName> Given) const
{
	TArray<UDuckRelicData*> Pool;
	const auto* Registry = UDuckContentRegistry::Get(this);
	if (!Registry) return Pool;
	for (UDuckRelicData* Relic : Registry->GetAllRelics())
	{
		if (Relic->Rarity == Rarity) Pool.Add(Relic);
	}
	TArray<UDuckRelicData*> Others = Pool.FilterByPredicate([&](const UDuckRelicData* Relic) { return !Given.Contains(Relic->RelicId); });
	return Others.IsEmpty() ? Pool : Others;
}

bool UDuckHavenComponent::Sacrifice(EDuckRarity Rarity, const TArray<FName>& Given, const TArray<FName>& Rewards)
{
	const auto* Registry = UDuckContentRegistry::Get(this);
	const auto& Rules = DuckBalance::RewardRules();
	auto* Relics = GetPlayer()->GetRelicComponent();
	if (!Registry || Rarity > EDuckRarity::Legendary || HasUsedAltar(Rarity) || Rewards.Num() != Rules.AltarItemsChosen) return false;

	UDuckRelicData* Token = Registry->GetSacrifice(Rarity);
	const bool bToken = Given.Num() == 1 && Token && Given[0] == Token->RelicId;
	if (!bToken && Given.Num() != Rules.AltarItemsGiven) return false;
	TMap<UDuckRelicData*, int32> Payment;
	for (const FName Id : Given)
	{
		UDuckRelicData* Relic = Registry->FindRelic(Id);
		if (!Relic || Relic->Rarity != Rarity || Relic->IsSacrifice() != bToken) return false;
		if (++Payment.FindOrAdd(Relic) > Relics->GetRelicStacks(Relic)) return false;
	}
	const TArray<UDuckRelicData*> Pool = GetAltarRewards(Rarity, Given);
	TArray<UDuckRelicData*> Chosen;
	for (const FName Id : Rewards)
	{
		UDuckRelicData* Relic = Registry->FindRelic(Id);
		if (!Pool.Contains(Relic)) return false;
		Chosen.Add(Relic);
	}

	for (const auto& Pair : Payment)
	{
		for (int32 I = 0; I < Pair.Value; ++I) Relics->RemoveOneRelic(Pair.Key);
	}
	UsedAltarTiers |= 1 << static_cast<uint8>(Rarity);
	for (UDuckRelicData* Relic : Chosen) GrantRelic(Relic);
	Celebrate(DuckColors::GetRarityColor(Rarity));
	return true;
}

void UDuckHavenComponent::ServerSacrifice_Implementation(EDuckRarity Rarity, const TArray<FName>& Given, const TArray<FName>& Rewards)
{
	if (ADuckHaven::IsAtStation(GetHero(), EDuckHavenStation::Altar)) Sacrifice(Rarity, Given, Rewards);
}

void UDuckHavenComponent::GrantRelic(UDuckRelicData* Relic)
{
	if (!Relic) return;
	auto* Relics = GetPlayer()->GetRelicComponent();
	Relics->AddRelic(Relic);
	if (auto* PC = Cast<ADuckPlayerController>(GetPlayer()->GetPlayerController()))
	{
		PC->ClientNotifyRelicAcquired(Relic, Relics->GetRelicStacks(Relic));
	}
}

void UDuckHavenComponent::Celebrate(const FLinearColor& Color) const
{
	ADuckPlayerCharacter* Hero = GetHero();
	if (!Hero) return;
	const FVector Feet = Hero->GetActorLocation() - FVector(0.f, 0.f, 80.f);
	Hero->MulticastSpawnVfx(Feet, Color, 30.f, 230.f, 0.4f, EDuckVfxShape::ShockwaveRing);
	Hero->MulticastSpawnNiagara(Hero->GetActorLocation(), FRotator::ZeroRotator, TEXT("/Game/Duck/VFX/NS_ItemReceive.NS_ItemReceive"), 1.f);
}

int32 UDuckHavenComponent::GetLane() const
{
	return FMath::Max(0, GetWorld()->GetGameState()->PlayerArray.IndexOfByKey(GetPlayer())) % 4;
}

void UDuckHavenComponent::MoveHero(const FTransform& Pose) const
{
	ADuckPlayerCharacter* Hero = GetHero();
	const FRotator Facing = Pose.Rotator();
	Hero->GetCharacterMovement()->StopMovementImmediately();
	Hero->SetActorLocationAndRotation(Pose.GetLocation(), Facing, false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Controller = Hero->GetController())
	{
		Controller->SetControlRotation(Facing);
		Controller->ClientSetRotation(Facing, true);
	}
}

void UDuckHavenComponent::TickVisit(float DeltaTime)
{
	TickRace();
	const ADuckPlayerCharacter* Hero = GetHero();
	if (!Hero || Hero->IsDead() || RacePhase == EDuckRacePhase::Running || ADuckHaven::IsInGarden(Hero->GetActorLocation()))
	{
		AwayTime = 0.f;
		return;
	}
	// Someone who waits at the start line gets more time, but nobody is stuck out there.
	AwayTime += DeltaTime;
	if (AwayTime < (RacePhase == EDuckRacePhase::Ready ? 25.f : ReturnDelay)) return;
	if (RacePhase == EDuckRacePhase::Ready) RacePhase = EDuckRacePhase::Idle;
	MoveHero(ADuckHaven::GetRaceReturn(GetLane()));
}

void UDuckHavenComponent::StartRace()
{
	ADuckPlayerCharacter* Hero = GetHero();
	if (!Hero || Hero->IsDead() || RacePhase == EDuckRacePhase::Finished) return;

	RacePhase = EDuckRacePhase::Ready;
	NextGate = 0;
	RaceFalls = 0;
	RaceTime = 0.f;
	bReady = false;
	AwayTime = 0.f;
	ReturnToCourse();
}

void UDuckHavenComponent::ReturnToCourse()
{
	// Racers line up side by side, a few steps before the gate.
	const FTransform Pose = ADuckHaven::GetCheckpoint(FMath::Max(0, NextGate - 1), GetLane());
	MoveHero(Pose);
	LastRaceLocation = Pose.GetLocation();
}

void UDuckHavenComponent::ServerLeaveRace_Implementation()
{
	if (!IsRacing() || !GetHero()) return;
	RacePhase = EDuckRacePhase::Idle;
	RaceTime = 0.f;
	MoveHero(ADuckHaven::GetRaceReturn(GetLane()));
}

float UDuckHavenComponent::GetRaceClock() const
{
	const auto* State = GetWorld()->GetGameState();
	return RacePhase == EDuckRacePhase::Running && State
		? FMath::Max(0.f, static_cast<float>(State->GetServerWorldTimeSeconds() - RaceStartTime)) : RaceTime;
}

void UDuckHavenComponent::TickRace()
{
	ADuckPlayerCharacter* Hero = GetHero();
	if (!Hero || Hero->IsDead() || !IsRacing()) return;

	const double Now = GetWorld()->GetGameState()->GetServerWorldTimeSeconds();
	const FVector Location = Hero->GetActorLocation();
	const FTransform Gate = ADuckHaven::GetGate(NextGate);
	const FVector Before = Gate.InverseTransformPosition(LastRaceLocation);
	const FVector After = Gate.InverseTransformPosition(Location);
	LastRaceLocation = Location;

	if (Before.X < 0.f && After.X >= 0.f)
	{
		// The moment of crossing, not of the next tick, so the frame rate cannot change a result.
		const double Alpha = Before.X / (Before.X - After.X);
		const FVector Crossing = FMath::Lerp(Before, After, Alpha);
		const double Time = Now - GetWorld()->GetDeltaSeconds() * (1. - Alpha);
		if (FMath::Abs(Crossing.Y) <= ADuckHaven::GateHalfWidth && Crossing.Z > 0.f && Crossing.Z < 2000.f)
		{
			if (RacePhase == EDuckRacePhase::Ready)
			{
				RacePhase = EDuckRacePhase::Running;
				RaceStartTime = Time;
			}
			else if (NextGate == ADuckHaven::NumSections)
			{
				FinishRace(static_cast<float>(Time - RaceStartTime));
				return;
			}
			++NextGate;
		}
	}
	if (RacePhase == EDuckRacePhase::Running && Now - RaceStartTime > DuckBalance::RewardRules().RaceMaxSeconds)
	{
		RaceTime = 0.f;
		RacePhase = EDuckRacePhase::TooSlow;
		return;
	}
	// A fall costs the way since the last gate. The clock keeps running.
	if (ADuckHaven::IsOffCourse(Location))
	{
		if (RacePhase == EDuckRacePhase::Running) ++RaceFalls;
		Hero->MulticastSpawnVfx(Location, FLinearColor(0.45f, 0.9f, 1.f), 30.f, 260.f, 0.45f, EDuckVfxShape::ShockwaveRing);
		ReturnToCourse();
	}
}

void UDuckHavenComponent::FinishRace(float Seconds)
{
	const auto* Reward = DuckBalance::RewardRules().RaceReward(Seconds);
	RaceTime = Seconds;
	RacePhase = Reward ? EDuckRacePhase::Finished : EDuckRacePhase::TooSlow;
	if (!Reward) return;

	RacePowerWon = Reward->DuckPower;
	RaceRelicsWon = Reward->Relics;
	DuckPower += RacePowerWon;
	const auto* Registry = UDuckContentRegistry::Get(this);
	for (int32 I = 0; I < RaceRelicsWon && Registry; ++I) GrantRelic(Registry->GetRandomRelic());
	Celebrate(FLinearColor(1.f, 0.8f, 0.2f));
}

void UDuckHavenComponent::CountReady(const AGameStateBase* State, int32& OutReady, int32& OutTotal)
{
	OutReady = OutTotal = 0;
	if (!State) return;
	for (const APlayerState* Member : State->PlayerArray)
	{
		const auto* Player = Cast<ADuckPlayerState>(Member);
		// Someone still picking a champion has no body here and must not hold the party back.
		if (!Player || Player->IsOnlyASpectator() || Player->IsChoosingChampion()) continue;
		++OutTotal;
		if (Player->GetHaven()->bReady) ++OutReady;
	}
}
