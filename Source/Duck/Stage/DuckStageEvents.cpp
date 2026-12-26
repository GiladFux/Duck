#include "Stage/DuckStageEvents.h"
#include "Boss/DuckBossPortal.h"
#include "Character/DuckPlayerCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckParty.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Core/DuckSkins.h"
#include "Enemies/DuckRivalDuck.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckHighlandPaths.h"
#include "Stage/DuckPathfinder.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "World/DuckEventSites.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"

namespace
{
	const TCHAR* CurseName(EDuckCurse Curse)
	{
		return Curse == EDuckCurse::Frailty ? TEXT("Frailty") : Curse == EDuckCurse::Frenzy ? TEXT("Frenzy") : TEXT("the Hunt");
	}

	FString CurseEffect(EDuckCurse Curse)
	{
		const auto& Rules = DuckBalance::EventRules().Trove;
		switch (Curse)
		{
		case EDuckCurse::Frailty: return FString::Printf(TEXT("%.0f%% less max health"), Rules.FrailtyHealthPercent);
		case EDuckCurse::Frenzy: return FString::Printf(TEXT("enemies %.0f%% faster, %.0f%% stronger"), Rules.FrenzySpeedPercent, Rules.FrenzyAttackPercent);
		default: return TEXT("elite packs hunt the party");
		}
	}

	FString Sentence(FString Text)
	{
		if (!Text.IsEmpty()) Text[0] = FChar::ToUpper(Text[0]);
		return Text;
	}

	const TCHAR* BellTerms = TEXT(". Win a relic for each player. Losing costs nothing.");

	int32 SlayTarget(int32 Players)
	{
		const auto& Rules = DuckBalance::EventRules().Trial;
		return Rules.SlayKills + Rules.SlayKillsPerPlayer * (Players - 1);
	}

	/** Keeps the health bar as full as it was when MaxHealth was Before. */
	void KeepHealthShare(UDuckAbilitySystemComponent* Target, float Health, float Before)
	{
		const float After = Target->GetNumericAttribute(UDuckAttributeSet::GetMaxHealthAttribute());
		if (Health > 0.f && Before > 0.f) Target->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), FMath::Max(1.f, Health * After / Before));
	}

	void DescribeSlay(ADuckTrialBell* Bell, int32 Players)
	{
		Bell->Detail = FString::Printf(TEXT("Defeat %d foes inside the ring in %.0f s"), SlayTarget(Players), DuckBalance::EventRules().Trial.SlaySeconds);
		Bell->Hint = Bell->Detail + BellTerms;
	}

	float FeatherSeconds(const FVector& From, const TArray<FVector>& Route)
	{
		const auto& Rules = DuckBalance::EventRules().Trial;
		double Length = 0.;
		FVector Last = From;
		for (const FVector& Spot : Route)
		{
			Length += FVector::Dist(Last, Spot);
			Last = Spot;
		}
		return FMath::CeilToFloat(Rules.FeatherStartSeconds + Length / Rules.FeatherPace);
	}
}

UDuckStageEventComponent::UDuckStageEventComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

ADuckGameState* UDuckStageEventComponent::State() const
{
	return GetWorld() ? GetWorld()->GetGameState<ADuckGameState>() : nullptr;
}

ADuckWorldBuilder* UDuckStageEventComponent::Land() const
{
	TActorIterator<ADuckWorldBuilder> It(GetWorld());
	return It ? *It : nullptr;
}

float UDuckStageEventComponent::Now() const
{
	const auto* GS = State();
	return GS ? GS->GetServerWorldTimeSeconds() : 0.f;
}

bool UDuckStageEventComponent::IsActive() const
{
	const auto* GS = State();
	return GS && GS->Event.State == EDuckEventState::Active;
}

// ---------------------------------------------------------------------------
// Stage life

void UDuckStageEventComponent::BeginStage(int32 StageIndex)
{
	EndStage();
	const auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
	if (!Mode || Mode->IsSandbox() || !Land()) return;
	bStageOpen = true;

	TArray<EDuckStageEvent> Pool = {EDuckStageEvent::CursedTrove, EDuckStageEvent::RivalDuck, EDuckStageEvent::Trial};
	if (StageIndex > 1) Pool.RemoveAll([this](EDuckStageEvent Type) { return LastStage.Contains(Type); });
	LastStage.Reset();

	const auto& Rules = DuckBalance::EventRules();
	int32 Wanted = FMath::FRand() * 100.f < Rules.ChancePercent ? 1 : 0;
	if (Wanted && StageIndex >= Rules.SecondEventFromStage && FMath::FRand() * 100.f < Rules.SecondEventChancePercent) ++Wanted;
	while (Wanted > 0 && !Pool.IsEmpty())
	{
		const int32 Pick = FMath::RandRange(0, Pool.Num() - 1);
		const EDuckStageEvent Type = Pool[Pick];
		Pool.RemoveAt(Pick);
		if (Type == EDuckStageEvent::RivalDuck) RivalIn = Rules.Rival.ArriveSeconds;
		else
		{
			FVector Ground;
			if (!FindSpot(Ground) || !PlaceSite(Type, Ground))
			{
				UE_LOG(LogTemp, Warning, TEXT("DuckEvents: no room for event %d in stage %d."), int32(Type), StageIndex);
				continue;
			}
		}
		LastStage.Add(Type);
		--Wanted;
	}
}

void UDuckStageEventComponent::EndStage()
{
	bStageOpen = false;
	RivalIn = -1.f;
	Cleanup();
	for (const auto& Site : Sites) if (Site.IsValid()) Site->Destroy();
	Sites.Reset();
	CardLeft = 0.f;
	if (auto* GS = State()) GS->Event = FDuckEventHud{};
}

/** Everything that belongs to the running event. The card and the idle sites stay. */
void UDuckStageEventComponent::Cleanup()
{
	LiftCurse();
	for (const auto& Prop : Props) if (Prop.IsValid()) Prop->Destroy();
	Props.Reset();
	if (Rift.IsValid()) Rift->Destroy();
	Rift.Reset();
	if (Rival.IsValid() && !Rival->IsDead()) Rival->Destroy();
	Rival.Reset();
	for (const auto& Foe : Wave) if (Foe.IsValid() && !Foe->IsDead()) Foe->Destroy();
	Wave.Reset();
	Counted.Reset();
	Current.Reset();
}

void UDuckStageEventComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	auto* GS = State();
	if (!bStageOpen || !GS) return;

	if (IsActive())
	{
		switch (GS->Event.Type)
		{
		case EDuckStageEvent::CursedTrove: TickCurse(DeltaTime); break;
		case EDuckStageEvent::RivalDuck: RivalStay += DeltaTime; TickRival(); break;
		case EDuckStageEvent::Trial: TickTrial(DeltaTime); break;
		default: break;
		}
	}
	else
	{
		if (CardLeft > 0.f && (CardLeft -= DeltaTime) <= 0.f) GS->Event = FDuckEventHud{};
		if (RivalIn >= 0.f && (RivalIn -= DeltaTime) < 0.f)
		{
			// It comes for a chest nobody is standing next to.
			TArray<TPair<double, FVector>> Far;
			bool bChestLeft = false;
			for (TActorIterator<ADuckLootChest> It(GetWorld()); It; ++It)
			{
				if (It->bIsOpened || It->bGuaranteedRareOrBetter) continue;
				bChestLeft = true;
				double Alone = MAX_dbl;
				for (TActorIterator<ADuckPlayerCharacter> Hero(GetWorld()); Hero; ++Hero)
				{
					Alone = FMath::Min(Alone, FVector::Dist2D(Hero->GetActorLocation(), It->GetActorLocation()));
				}
				if (Alone > 2600.) Far.Emplace(Alone, It->GetActorLocation());
			}
			// Somewhere the party has a chance to reach in time, not at the other end of the stage.
			Far.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
			Far.SetNum(FMath::Min(Far.Num(), 6));
			// Try again shortly when heroes stand by every chest, it finds no landing or a won card still shows.
			if (CardLeft > 0.f || (Far.IsEmpty() ? bChestLeft : !SpawnRival(Far[FMath::RandRange(0, Far.Num() - 1)].Value))) RivalIn = 3.f;
		}
	}

	if (const int32 Players = DuckParty::Size(GetWorld()); Players != BellPlayers)
	{
		BellPlayers = Players;
		for (const auto& Site : Sites)
		{
			auto* Bell = Cast<ADuckTrialBell>(Site.Get());
			if (Bell && Bell->State == EDuckEventState::Idle && Bell->RingRadius > 0.f) DescribeSlay(Bell, Players);
		}
	}

	const bool bBusy = IsActive();
	for (const auto& Site : Sites) if (Site.IsValid()) Site->bWaiting = bBusy && Site != Current;
}

FDuckEventHud* UDuckStageEventComponent::Show(EDuckStageEvent Type, const FString& Title, const FString& Objective, float Seconds, AActor* Marker)
{
	auto* GS = State();
	FDuckEventHud Card;
	Card.Type = Type;
	Card.State = EDuckEventState::Active;
	Card.Title = Title;
	Card.Objective = Objective;
	Card.Duration = Seconds;
	EndsAt = Seconds > 0.f ? Now() + Seconds : 0.f;
	Card.EndServerTime = EndsAt;
	Card.Marker = Marker;
	GS->Event = Card;
	return &GS->Event;
}

void UDuckStageEventComponent::Finish(bool bWon, const FString& Title, const FString& Objective)
{
	auto* GS = State();
	const EDuckEventState Result = bWon ? EDuckEventState::Won : EDuckEventState::Lost;
	if (Current.IsValid()) Current->SetState(Result);
	if (Rift.IsValid()) Rift->Close();
	Rift.Reset();	// It removes itself
	Cleanup();
	GS->Event.State = Result;
	GS->Event.Title = Title;
	GS->Event.Objective = Objective;
	GS->Event.EndServerTime = GS->Event.Duration = 0.f;
	GS->Event.Marker = nullptr;
	CardLeft = 5.f;
	if (!bWon) return;
	for (APlayerState* Player : GS->PlayerArray)
	{
		auto* Member = Cast<ADuckPlayerState>(Player);
		if (Member && !Member->IsChoosingChampion()) ++Member->RunStats.Events;
	}
}

// ---------------------------------------------------------------------------
// Placement

bool UDuckStageEventComponent::FindSpot(FVector& OutGround) const
{
	const ADuckWorldBuilder* World = Land();
	if (!World) return false;
	TArray<FVector2D> Taken;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		if (It->Implements<UDuckInteractableInterface>() && !It->IsA<ADuckLootPickup>()) Taken.Emplace(It->GetActorLocation());
	}
	auto* Paths = UDuckPathfinder::Get(GetWorld());
	const FVector2D Start(World->StageSpawnCenter);
	const FVector2D Portal(IsValid(World->StageBossPortal) ? World->StageBossPortal->GetActorLocation() : World->StageSpawnCenter);
	const auto Districts = World->GetDistricts();
	const bool bHubs = Districts.Num() > 2;
	const int32 Tries = bHubs ? 2600 : 900, Strict = bHubs ? 1700 : 500;
	for (int32 Try = 0; Try < Tries; ++Try)
	{
		FVector2D XY;
		if (bHubs && Try % 3 > 0)
		{
			// Anywhere on the stage: side valleys, terraces and caves as well as the hubs.
			const double Reach = World->GetPlayableStageRadius() * FMath::Sqrt(FMath::FRand());
			XY = FVector2D(Reach, 0.).GetRotated(FMath::FRandRange(0.f, 360.f));
		}
		else if (bHubs)
		{
			const FVector& Center = Districts[FMath::RandRange(1, Districts.Num() - 2)];
			XY = FVector2D(Center) + FVector2D(FMath::FRandRange(0.f, 1900.f), 0.f).GetRotated(FMath::FRandRange(0.f, 360.f));
		}
		else
		{
			// Beside a road, where everyone can walk.
			const auto& Road = DuckStageLandmarks::Roads[FMath::RandRange(0, int32(UE_ARRAY_COUNT(DuckStageLandmarks::Roads)) - 1)];
			const double Along = FMath::FRandRange(0.08f, 0.92f);
			XY = Road.At(Along) + Road.Direction(Along).GetRotated(90.) * FMath::FRandRange(-1900.f, 1900.f);
		}
		// Crowded maps have to give a little.
		const double Space = Try < Strict ? 950. : 650.;
		if (XY.Size() > World->GetPlayableStageRadius() - 1000. || FVector2D::Distance(XY, Start) < 3000. || FVector2D::Distance(XY, Portal) < 2000.) continue;
		if (Taken.ContainsByPredicate([&](const FVector2D& Other) { return FVector2D::Distance(XY, Other) < Space; })) continue;
		if (bHubs && (!World->IsReachable(XY) || (Paths && !Paths->IsConnected(XY)))) continue;
		FVector Normal;
		const FVector Ground(XY, World->SampleGroundZWithNormal(XY, -500.f, Normal));
		if (Ground.Z < ADuckWorldBuilder::MinLandZ || Normal.Z < (Try < Strict ? 0.94f : 0.88f)) continue;
		if (!World->IsClearOfFoliage(Ground, 300.f)) continue;
		if (!World->IsSafeStandingSpot(Ground)) continue;
		// Waves enter 7.5 to 12.5 m away.
		int32 Open = 0;
		for (int32 Side = 0; Side < 8; ++Side)
		{
			const FVector2D Edge = XY + FVector2D(1000., 0.).GetRotated(Side * 45.);
			const float Z = World->SampleGroundZWithNormal(Edge, -500.f, Normal);
			Open += FMath::Abs(Z - Ground.Z) < 420. && Normal.Z >= 0.78f && (!bHubs || World->IsReachable(Edge)) && World->IsClearOfFoliage(FVector(Edge, Z), 120.f);
		}
		if (Open < (Try < Strict ? 6 : 4)) continue;
		OutGround = Ground;
		return true;
	}
	return false;
}

bool UDuckStageEventComponent::CanWalk(const FVector& From, const FVector& To) const
{
	const ADuckWorldBuilder* World = Land();
	const bool bHubs = !World->GetDistricts().IsEmpty();
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(From, To) / 45.));
	const FVector2D Side = FVector2D(To - From).GetSafeNormal().GetRotated(90.) * 70.;
	FVector Last = From;
	for (int32 I = 1; I <= Steps; ++I)
	{
		const FVector2D XY = FMath::Lerp(FVector2D(From), FVector2D(To), double(I) / Steps);
		FVector Normal;
		const FVector Next(XY, World->SampleGroundZWithNormal(XY, -500.f, Normal));
		FHitResult Hit;
		if (Next.Z < ADuckWorldBuilder::MinLandZ || Normal.Z < 0.78f || FMath::Abs(Next.Z - Last.Z) > 42. || (bHubs && !(World->IsReachable(XY) && World->IsReachable(XY + Side) && World->IsReachable(XY - Side))) ||
			GetWorld()->SweepSingleByObjectType(Hit, Last + FVector(0., 0., 120.), Next + FVector(0., 0., 120.), FQuat::Identity,
				FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(45.f))) return false;
		Last = Next;
	}
	return true;
}

bool UDuckStageEventComponent::PlanFeathers(const FVector& From, TArray<FVector>& Out) const
{
	const ADuckWorldBuilder* World = Land();
	const int32 Count = DuckBalance::EventRules().Trial.FeatherCount;
	Out.Reset();
	// Start beside the bell, not inside it.
	for (int32 Attempt = 0; World && Attempt < 12 && Out.Num() < Count; ++Attempt)
	{
		TArray<FVector> Route;
		double Heading = FMath::FRandRange(0.f, 360.f);
		FVector Last = From;
		for (int32 Try = 0; Try < Count * 26 && Route.Num() < Count; ++Try)
		{
			const double Turn = FMath::FRandRange(-1.f, 1.f) * (35. + (Try % 26) * 6.);
			const FVector2D Way = FVector2D(1., 0.).GetRotated(Heading + Turn);
			const FVector2D XY = FVector2D(Last) + Way * FMath::FRandRange(750.f, 1300.f);
			if (XY.Size() > World->GetPlayableStageRadius() || Route.ContainsByPredicate([&](const FVector& Other) { return FVector2D::Distance(XY, FVector2D(Other)) < 650.; })) continue;
			FVector Normal;
			const FVector Ground(XY, World->SampleGroundZWithNormal(XY, -500.f, Normal));
			if (!World->IsClearOfFoliage(Ground, 130.f) || !World->IsSafeStandingSpot(Ground)) continue;
			// The first steps leave the bell itself behind, which would block the sweep
			bool bLeaves = true;
			for (double Away = 40.; Route.IsEmpty() && !World->GetDistricts().IsEmpty() && Away < 260.; Away += 40.) bLeaves &= World->IsReachable(FVector2D(From) + Way * Away);
			if (!bLeaves) continue;
			if (!CanWalk(Route.IsEmpty() ? From + FVector(Way * 260., 0.) : Last, Ground)) continue;
			Route.Add(Ground);
			Last = Ground;
			Heading += Turn;
		}
		if (Route.Num() > Out.Num()) Out = Route;
	}
	return Out.Num() >= FMath::Min(Count, 5);
}

ADuckEventSite* UDuckStageEventComponent::PlaceSite(EDuckStageEvent Type, const FVector& Ground, int32 Variant)
{
	const auto& Rules = DuckBalance::EventRules();
	UClass* Class = Type == EDuckStageEvent::CursedTrove ? ADuckCursedTrove::StaticClass() : Type == EDuckStageEvent::Trial ? ADuckTrialBell::StaticClass() : nullptr;
	const ADuckWorldBuilder* World = Land();
	if (!Class || !World) return nullptr;
	const FTransform Pose(FRotator(0.f, (World->StageSpawnCenter - Ground).Rotation().Yaw, 0.f), Ground);
	auto* Site = GetWorld()->SpawnActorDeferred<ADuckEventSite>(Class, Pose, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	if (auto* Trove = Cast<ADuckCursedTrove>(Site))
	{
		Trove->Curse = static_cast<EDuckCurse>(Variant >= 0 ? Variant : FMath::RandRange(0, 2));
		const FString Name = FString(TEXT("Curse of ")) + CurseName(Trove->Curse);
		Trove->Title = TEXT("Cursed Trove");
		Trove->Hint = FString::Printf(TEXT("A free relic for each player. Opening it curses the party for %.0f s: %s."), Rules.Trove.CurseSeconds, *CurseEffect(Trove->Curse));
		Trove->Detail = FString::Printf(TEXT("%s, %.0f s: %s"), *Name, Rules.Trove.CurseSeconds, *CurseEffect(Trove->Curse));
	}
	else if (auto* Bell = Cast<ADuckTrialBell>(Site))
	{
		const bool bFeathers = Variant != 0 && (Variant == 1 || FMath::RandBool()) && PlanFeathers(Ground, Bell->Feathers);
		Bell->Title = TEXT("Trial Bell");
		if (bFeathers)
		{
			const float Seconds = FeatherSeconds(Ground, Bell->Feathers);
			Bell->Detail = FString::Printf(TEXT("Catch %d golden feathers in %.0f s"), Bell->Feathers.Num(), Seconds);
			Bell->Hint = Bell->Detail + BellTerms;
		}
		else
		{
			Bell->RingRadius = Rules.Trial.RingRadius;
			DescribeSlay(Bell, DuckParty::Size(GetWorld()));
		}
	}
	Site->FinishSpawning(Pose);
	Sites.Add(Site);
	bStageOpen = true;
	return Site;
}

bool UDuckStageEventComponent::ForceEvent(EDuckStageEvent Type, const FVector& Location)
{
	const ADuckWorldBuilder* World = Land();
	if (!World || !State()) return false;
	EndStage();
	bStageOpen = true;
	if (Type == EDuckStageEvent::RivalDuck) return SpawnRival(Location);
	const FVector2D XY(Location);
	auto* Site = PlaceSite(Type, FVector(XY, World->SampleGroundZ(XY, Location.Z)));
	return Site && StartAt(Site);
}

// ---------------------------------------------------------------------------
// Starting from a site

bool UDuckStageEventComponent::StartAt(ADuckEventSite* Site)
{
	if (!bStageOpen || !Site || Site->State != EDuckEventState::Idle || IsActive()) return false;
	const auto& Rules = DuckBalance::EventRules();
	const int32 Players = DuckParty::Size(GetWorld());
	Cleanup();
	Current = Site;
	if (auto* Trove = Cast<ADuckCursedTrove>(Site))
	{
		Curse = Trove->Curse;
		TArray<UDuckRelicData*> Relics;
		for (int32 I = DuckParty::RewardRelics(Rules.Trove.Relics, Players); I > 0; --I) Relics.Add(RollChestRelic());
		DropRelics(Site->GetActorLocation() + FVector(0.f, 0.f, 130.f), Relics, Rules.Trove.Gold);
		Show(EDuckStageEvent::CursedTrove, FString(TEXT("Curse of ")) + CurseName(Curse),
			Sentence(CurseEffect(Curse)) + TEXT(". Outlast it."), Rules.Trove.CurseSeconds, nullptr);
		PackIn = 2.5f;
		ApplyCurse();
	}
	else if (auto* Bell = Cast<ADuckTrialBell>(Site))
	{
		if (Bell->RingRadius > 0.f)
		{
			auto* Card = Show(EDuckStageEvent::Trial, TEXT("Trial of Slaying"), TEXT("Defeat foes inside the glowing ring before time runs out."), Rules.Trial.SlaySeconds, Bell);
			Card->Target = SlayTarget(Players);
			PackIn = 0.8f;
		}
		else
		{
			auto* Card = Show(EDuckStageEvent::Trial, TEXT("Trial of Feathers"), TEXT("Run through every golden feather before time runs out."), FeatherSeconds(Bell->GetActorLocation(), Bell->Feathers), nullptr);
			Card->Target = Bell->Feathers.Num();
			for (const FVector& Spot : Bell->Feathers)
			{
				Props.Add(GetWorld()->SpawnActor<ADuckTrialFeather>(Spot + FVector(0.f, 0.f, 70.f), FRotator::ZeroRotator));
			}
		}
	}
	Site->SetState(EDuckEventState::Active);
	return true;
}

// ---------------------------------------------------------------------------
// Curses

void UDuckStageEventComponent::ApplyCurse()
{
	const auto& Rules = DuckBalance::EventRules().Trove;
	auto Bind = [this](UDuckAbilitySystemComponent* Target, const FDuckStatBonus& Change)
	{
		if (!Target || Cursed.ContainsByPredicate([Target](const FCursed& Entry) { return Entry.Target == Target; })) return;
		Cursed.Add({Target, Target->ApplyStatBonusesEffect(Change, 1.f, 0.f)});
	};
	if (Curse == EDuckCurse::Frailty)
	{
		for (APlayerState* Player : State()->PlayerArray)
		{
			auto* Member = Cast<ADuckPlayerState>(Player);
			if (!Member || Member->IsChoosingChampion()) continue;
			auto* Target = Member->GetDuckASC();
			FCursed* Entry = Cursed.FindByPredicate([Target](const FCursed& Each) { return Each.Target == Target; });
			const float Health = Target->GetNumericAttribute(UDuckAttributeSet::GetHealthAttribute());
			const float Before = Target->GetNumericAttribute(UDuckAttributeSet::GetMaxHealthAttribute());
			// Follows a champion swap, a level or a relic during the curse.
			const float Take = (Before + (Entry ? Entry->HealthTaken : 0.f)) * Rules.FrailtyHealthPercent / 100.f;
			if (Entry && FMath::Abs(Take - Entry->HealthTaken) < 1.f) continue;
			if (!Entry) Entry = &Cursed.Add_GetRef({Target, {}, 0.f});
			else Target->RemoveActiveGameplayEffect(Entry->Effect);
			FDuckStatBonus Change;
			Change.MaxHealth = -Take;
			Entry->Effect = Target->ApplyStatBonusesEffect(Change, 1.f, 0.f);
			Entry->HealthTaken = Take;
			KeepHealthShare(Target, Health, Before);
		}
	}
	else if (Curse == EDuckCurse::Frenzy)
	{
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsBoss() || It->IsDead() || !It->EnemyData) continue;
			FDuckStatBonus Change;
			Change.MoveSpeed = It->GetDuckAttributeSet()->GetMoveSpeed() * Rules.FrenzySpeedPercent / 100.f;
			Change.AttackPower = It->GetDuckAttributeSet()->GetAttackPower() * Rules.FrenzyAttackPercent / 100.f;
			Bind(It->GetDuckASC(), Change);
		}
	}
}

void UDuckStageEventComponent::LiftCurse()
{
	for (const FCursed& Entry : Cursed)
	{
		auto* Target = Entry.Target.Get();
		if (!Target) continue;
		const float Health = Target->GetNumericAttribute(UDuckAttributeSet::GetHealthAttribute());
		const float Before = Target->GetNumericAttribute(UDuckAttributeSet::GetMaxHealthAttribute());
		Target->RemoveActiveGameplayEffect(Entry.Effect);
		if (Entry.HealthTaken > 0.f) KeepHealthShare(Target, Health, Before);
	}
	Cursed.Reset();
}

void UDuckStageEventComponent::TickCurse(float DeltaTime)
{
	// Covers late joiners and enemies that arrive during the curse.
	ApplyCurse();
	if (Curse == EDuckCurse::Hunted && (PackIn -= DeltaTime) <= 0.f)
	{
		TArray<ADuckPlayerCharacter*> Living;
		for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It) if (!It->IsDead()) Living.Add(*It);
		auto* Mode = GetWorld()->GetAuthGameMode<ADuckGameMode>();
		const auto Pack = Living.IsEmpty() ? TArray<TWeakObjectPtr<ADuckEnemyCharacter>>()
			: Mode->ThreatDirector->SpawnAmbushPack(Living[FMath::RandRange(0, Living.Num() - 1)]->GetActorLocation(), State()->ThreatLevel, true);
		Wave.Append(Pack);
		PackIn = Pack.IsEmpty() ? 3.f : DuckBalance::EventRules().Trove.HuntedPackSeconds;
	}
	if (Now() >= EndsAt) Finish(true, TEXT("Curse lifted"), TEXT("You outlasted it. The loot is yours."));
}

// ---------------------------------------------------------------------------
// Rival

bool UDuckStageEventComponent::SpawnRival(const FVector& Near)
{
	const ADuckWorldBuilder* World = Land();
	const auto* GS = State();
	if (!World || !GS || IsActive()) return false;
	Cleanup();

	// Levitating Solaris has no bandit walk.
	TArray<const FDuckSkinDef*> Looks;
	for (const FDuckSkinDef& Skin : DuckSkins::GetAll())
	{
		if (!Skin.IsDefault() && Skin.ClassId != TEXT("PyreSeer")) Looks.Add(&Skin);
	}
	if (Looks.IsEmpty()) return false;
	auto* Paths = UDuckPathfinder::Get(GetWorld());
	const FDuckSkinDef* Look = Looks[FMath::RandRange(0, Looks.Num() - 1)];

	for (int32 Try = 0; Try < 200; ++Try)
	{
		const FVector2D XY = FVector2D(Near) + FVector2D(FMath::FRandRange(450.f, 700.f + Try * 8.f), 0.f).GetRotated(FMath::FRandRange(0.f, 360.f));
		FVector Normal;
		const FVector Ground(XY, World->SampleGroundZWithNormal(XY, -500.f, Normal));
		if (Ground.Z < ADuckWorldBuilder::MinLandZ || Normal.Z < 0.8f || !World->IsReachable(XY) || !World->IsSafeStandingSpot(Ground) || !World->IsClearOfFoliage(Ground, 100.f)) continue;
		if (const auto* Field = Paths ? Paths->FindField(Near) : nullptr)
		{
			// On this side of the cliff
			const double Walk = Paths->GetWalk(*Field, XY);
			if (Walk < 0. || Walk > 2600.) continue;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
		auto* Duck = GetWorld()->SpawnActor<ADuckRivalDuck>(Ground + FVector(0.f, 0.f, 112.f), FRotator(0.f, (Near - Ground).Rotation().Yaw, 0.f), Params);
		if (!Duck) continue;
		Duck->Setup(Look->ClassId, Look->SkinId, GS->ThreatLevel);
		Rival = Duck;
		RivalStay = 0.f;
		auto* Card = Show(EDuckStageEvent::RivalDuck, TEXT("Rival Duck"), TEXT("It is emptying the chests for itself. Beat it to take everything back."), 0.f, Duck);
		Card->Target = DuckBalance::EventRules().Rival.ChestsToSteal;
		State()->SetStageBanner(TEXT("A rival duck is here"), TEXT("Stop it before it leaves with your loot"), 4.f);
		Duck->MulticastSpawnVfx(Ground, FLinearColor(1.f, 0.3f, 0.12f), 30.f, 260.f, 0.5f, EDuckVfxShape::PillarBeam);
		return true;
	}
	return false;
}

void UDuckStageEventComponent::TickRival()
{
	const auto& Rules = DuckBalance::EventRules().Rival;
	auto* GS = State();
	auto* Duck = Rival.Get();
	auto* Mind = Duck ? Cast<ADuckRivalController>(Duck->GetController()) : nullptr;
	if (Duck && Duck->IsDead())
	{
		TArray<UDuckRelicData*> Relics;
		int32 Items = 0;
		const auto* Registry = UDuckContentRegistry::Get(this);
		for (const auto& Take : Mind ? Mind->Stolen : TArray<ADuckRivalController::FStolen>())
		{
			Items += Take.bEquipment;
			for (int32 I = 0; I < Take.Relics; ++I) Relics.Add(Registry->GetRandomRelic(false));
		}
		for (int32 I = DuckParty::RewardRelics(Rules.Relics, DuckParty::Size(GetWorld())); I > 0; --I) Relics.Add(Registry->GetRandomRelic(true));
		// The bandit itself pays the gold, like any enemy.
		DropRelics(Duck->GetActorLocation(), Relics, 0, Items);
		Finish(true, TEXT("Rival beaten"), TEXT("It dropped everything it stole, and a prize."));
		return;
	}
	if (!Duck || !Mind)
	{
		Finish(false, TEXT("The rival left"), TEXT("It got away."));
		return;
	}
	GS->Event.Count = Mind->Stolen.Num();
	Mind->bWantsOut |= RivalStay > Rules.MaxStaySeconds;
	if (Mind->bWantsOut && !Rift.IsValid())
	{
		const ADuckWorldBuilder* World = Land();
		const FVector Here = Duck->GetActorLocation();
		FVector Exit = Here - FVector(0.f, 0.f, 92.f);
		if (auto* Paths = UDuckPathfinder::Get(GetWorld())) Paths->FindStandingSpot(FVector2D(Here), 2000., Exit);
		for (int32 Try = 0; Try < 60; ++Try)
		{
			const FVector2D XY = FVector2D(Here) + FVector2D(FMath::FRandRange(700.f, 1300.f), 0.f).GetRotated(FMath::FRandRange(0.f, 360.f));
			FVector Normal;
			const FVector Ground(XY, World->SampleGroundZWithNormal(XY, -500.f, Normal));
			if (Normal.Z < 0.85f || !World->IsSafeStandingSpot(Ground) || !World->IsClearOfFoliage(Ground, 180.f) || !CanWalk(Here - FVector(0.f, 0.f, 92.f), Ground)) continue;
			Exit = Ground;
			break;
		}
		Rift = GetWorld()->SpawnActor<ADuckRivalRift>(Exit, FRotator(0.f, (Here - Exit).Rotation().Yaw, 0.f));
		Mind->Rift = Exit;
		auto* Card = Show(EDuckStageEvent::RivalDuck, TEXT("Rival escaping"), TEXT("It leaves with the loot when the clock runs out. Beat it now!"), Rules.EscapeSeconds, Duck);
		Card->Count = Mind->Stolen.Num();
		Card->Target = Rules.ChestsToSteal;
		return;
	}
	if (Rift.IsValid() && Now() >= EndsAt)
	{
		Finish(false, TEXT("Rival got away"), TEXT("The stolen loot is gone."));
	}
}

// ---------------------------------------------------------------------------
// Trial

void UDuckStageEventComponent::TickTrial(float DeltaTime)
{
	auto* GS = State();
	auto* Bell = Cast<ADuckTrialBell>(Current.Get());
	if (!Bell)
	{
		Finish(false, TEXT("Trial over"), FString());
		return;
	}
	const auto& Rules = DuckBalance::EventRules().Trial;
	auto& Card = GS->Event;
	if (Bell->RingRadius > 0.f)
	{
		int32 Alive = 0;
		for (TActorIterator<ADuckEnemyCharacter> It(GetWorld()); It; ++It)
		{
			if (It->IsBoss()) continue;
			const bool bInside = FVector::Dist2D(It->GetActorLocation(), Bell->GetActorLocation()) <= Bell->RingRadius;
			if (!It->IsDead()) Alive += Wave.Contains(*It);
			else if (bInside && !Counted.Contains(*It))
			{
				Counted.Add(*It);
				++Card.Count;
			}
		}
		PackIn -= DeltaTime;
		if (Alive <= 2 && PackIn <= 0.f && Card.Count < Card.Target)
		{
			const auto Pack = GetWorld()->GetAuthGameMode<ADuckGameMode>()->ThreatDirector->SpawnAmbushPack(Bell->GetActorLocation(), GS->ThreatLevel, false);
			Wave.Append(Pack);
			PackIn = Pack.IsEmpty() ? 0.5f : 2.f;
		}
	}
	else
	{
		for (int32 I = Props.Num() - 1; I >= 0; --I)
		{
			AActor* Feather = Props[I].Get();
			bool bCaught = !Feather;
			for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It && !bCaught; ++It)
			{
				const FVector Gap = It->GetActorLocation() - Feather->GetActorLocation();
				bCaught = !It->IsDead() && Gap.Size2D() < 150. && FMath::Abs(Gap.Z) < 210.;
			}
			if (!bCaught) continue;
			if (Feather)
			{
				Bell->MulticastCaught(Feather->GetActorLocation(), Card.Count);
				Feather->Destroy();
			}
			Props.RemoveAt(I);
			++Card.Count;
		}
	}

	if (Card.Count >= Card.Target)
	{
		const float Left = FMath::Max(0.f, EndsAt - Now());
		TArray<UDuckRelicData*> Relics;
		for (int32 I = DuckParty::RewardRelics(Rules.Relics, DuckParty::Size(GetWorld())); I > 0; --I) Relics.Add(RollChestRelic());
		// The reward waits by the bell, but the winner may be at the end of the route.
		FVector At = Bell->GetActorLocation() + FVector(0.f, 0.f, 120.f);
		if (Bell->RingRadius <= 0.f)
		{
			double Best = MAX_dbl;
			const FVector Goal = Bell->Feathers.Last();
			for (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It; ++It)
			{
				if (!It->IsDead() && FVector::Dist(It->GetActorLocation(), Goal) < Best)
				{
					Best = FVector::Dist(It->GetActorLocation(), Goal);
					At = It->GetActorLocation() + FVector(0.f, 0.f, 60.f);
				}
			}
		}
		DropRelics(At, Relics, Rules.Gold);
		Finish(true, TEXT("Trial won"), FString::Printf(TEXT("%.0f s to spare. %d relic%s dropped."), Left,
			Relics.Num(), Relics.Num() == 1 ? TEXT("") : TEXT("s")));
	}
	else if (Now() >= EndsAt) Finish(false, TEXT("Time is up"), TEXT("The trial is over. It cost you nothing."));
}

// ---------------------------------------------------------------------------
// Rewards

UDuckRelicData* UDuckStageEventComponent::RollChestRelic() const
{
	const auto* Registry = UDuckContentRegistry::Get(this);
	UDuckRelicData* Relic = Registry->GetRandomRelic();
	if (Relic && FMath::FRand() < DuckBalance::RewardRules().SacrificeChancePercent / 100.f) Relic = Registry->GetSacrifice(Relic->Rarity);
	return Relic;
}

void UDuckStageEventComponent::DropRelics(const FVector& From, const TArray<UDuckRelicData*>& Relics, int32 Gold, int32 Items) const
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const int32 Total = Relics.Num() + Items;
	if (Relics.ContainsByPredicate([](const UDuckRelicData* Relic) { return Relic && Relic->IsSacrifice(); }))
	{
		// Any hero can carry the sound to everyone.
		if (TActorIterator<ADuckPlayerCharacter> It(GetWorld()); It)
		{
			It->MulticastWorldSfx(TEXT("/Game/Duck/Audio/SFX_SacrificeRise.SFX_SacrificeRise"), From, 1.f, 1.f);
		}
	}
	const float Turn = FMath::FRandRange(0.f, 360.f);
	for (int32 I = 0; I < Total; ++I)
	{
		auto* Pickup = GetWorld()->SpawnActor<ADuckLootPickup>(From, FRotator::ZeroRotator, Params);
		if (!Pickup) continue;
		if (I < Relics.Num()) Pickup->InitAsRelic(Relics[I]);
		else Pickup->InitAsActiveItem(UDuckContentRegistry::Get(this)->GetRandomActiveItem(nullptr));
		// Far enough apart to take one at a time.
		Pickup->SetLaunchVelocity(FRotator(0.f, Turn + I * 360.f / Total, 0.f).Vector() * (Total > 4 ? 290.f : 210.f) + FVector(0.f, 0.f, 430.f));
	}
	if (Gold <= 0) return;
	if (auto* Coins = GetWorld()->SpawnActor<ADuckLootPickup>(From, FRotator::ZeroRotator, Params))
	{
		Coins->InitAsGold(DuckScaling::ComputeGoldReward(Gold, State()->ThreatLevel, false));
	}
}
