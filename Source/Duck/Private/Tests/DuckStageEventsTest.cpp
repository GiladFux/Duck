#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Boss/DuckBossPortal.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Character/DuckPlayerCharacter.h"
#include "Core/DuckBalance.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckRivalDuck.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckStageEvents.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"
#include "World/DuckEventSites.h"
#include "World/DuckLootChest.h"
#include "World/DuckLootPickup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckStageEventsTest, "Duck.StageEvents",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

/** Places events in every stage, then plays each one to a win and a loss and checks that nothing is left behind. */
bool FDuckStageEventsTest::RunTest(const FString& Parameters)
{
	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	FString Run;
	FGuid Id;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone ||
		World->GetPackage()->GetName() != TEXT("/Game/Duck/Maps/L_DuckArena") ||
		!FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) || !FGuid::ParseExact(Run, EGuidFormats::Digits, Id))
	{
		AddError(TEXT("Run in an isolated arena game with -DuckQA=<32 hex digits>"));
		return false;
	}
	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* State = World->GetGameState<ADuckGameState>();
	auto* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	if (!Mode || !State || !PC || State->StagePhase != EDuckStagePhase::MainMenu) return false;
	const FString Output = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
	IFileManager::Get().MakeDirectory(*Output, true);
	auto* Events = Mode->StageEvents.Get();
	auto& Rules = const_cast<DuckBalance::FEventRules&>(DuckBalance::EventRules());

	struct FShared
	{
		FVector Spot = FVector::ZeroVector;
		float MaxHealth = 0.f;
		UDuckCharacterClassData* SwapBack = nullptr;
		int32 Won = 0;
		int32 Pickups = 0;
		int32 Routes = 0;
		double FarthestSite = 0.;
		TWeakObjectPtr<ADuckEventSite> Site;
		TWeakObjectPtr<ADuckEnemyCharacter> Foe;
		TWeakObjectPtr<ADuckPlayerState> Guest;
		float FoeAttack = 0.f;
	};
	const TSharedRef<FShared> Data = MakeShared<FShared>();
	auto Hero = [PC]() { return CastChecked<ADuckPlayerCharacter>(PC->GetPawn()); };
	auto Player = [PC]() { return PC->GetPlayerState<ADuckPlayerState>(); };
	auto Step = [](float Delay, TFunction<void()> Work)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Work = MoveTemp(Work)]() { Work(); }, Delay));
	};
	auto Until = [this](const TCHAR* What, float Seconds, TFunction<bool()> Done)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([Done = MoveTemp(Done)]() { return Done(); },
			[this, Text = FString(What)]() { AddError(TEXT("Timed out: ") + Text); return true; }, Seconds));
	};
	auto Shot = [&](float Delay, const TCHAR* Name)
	{
		const FString Path = Output / Name + TEXT(".png");
		Step(Delay, [Path]() { FScreenshotRequest::RequestScreenshot(Path, true, false); });
		Until(*(TEXT("screenshot ") + Path), 10.f, [Path]() { return IFileManager::Get().FileSize(*Path) > 0; });
	};
	auto Stand = [=](const FVector& Ground, const FVector& LookAt, float Pitch = -12.f)
	{
		Hero()->GetCharacterMovement()->StopMovementImmediately();
		const FRotator Aim(Pitch, (LookAt - Ground).Rotation().Yaw, 0.f);
		// On the floor it belongs to: a feather in a hall is not on its roof
		FVector Normal;
		const float Z = Mode->GetWorldBuilder()->SampleNearZ(Ground, Ground.Z, Normal);
		Hero()->SetActorLocationAndRotation(FVector(Ground.X, Ground.Y, Z + 100.f), FRotator(0.f, Aim.Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(Aim);
	};
	auto StandBefore = [=](const AActor* Target, float Distance, float Side = 0.f)
	{
		Stand(Target->GetActorLocation() + Target->GetActorTransform().TransformVector(FVector(Distance, Side, 0.f)), Target->GetActorLocation());
	};
	auto Press = [&, PC](const FKey& Key, float Delay = 0.06f)
	{
		Step(Delay, [PC, Key]() { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f)); });
		Step(0.05f, [PC, Key]() { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f)); });
	};
	auto Kill = [=](AActor* Target)
	{
		Hero()->GetDuckASC()->ApplyDamageToTarget(Target, 1.e7f, 0.f, DuckTags::Damage_Physical, 0.f, Hero(), nullptr);
	};
	auto CountRelics = [World]()
	{
		int32 Count = 0;
		for (TActorIterator<ADuckLootPickup> It(World); It; ++It) Count += It->PickupKind == EDuckPickupKind::Relic;
		return Count;
	};
	auto ClearLoot = [World]()
	{
		for (TActorIterator<ADuckLootPickup> It(World); It; ++It) It->Destroy();
	};
	// Whatever the event made is gone. The card may still show the result.
	auto CheckClean = [=, this](const TCHAR* When, bool bSites, bool bCard)
	{
		int32 Actors = 0;
		for (TActorIterator<ADuckTrialFeather> It(World); It; ++It) ++Actors;
		for (TActorIterator<ADuckRivalDuck> It(World); It; ++It) Actors += !It->IsDead();
		for (TActorIterator<ADuckEventSite> It(World); bSites && It; ++It) ++Actors;
		TestEqual(FString(When) + TEXT(": no event actors left"), Actors, 0);
		// Kills in between can raise the level and with it the base.
		TestEqual(FString(When) + TEXT(": max health is back"), Player()->GetDuckAttributeSet()->GetMaxHealth(),
			Player()->GetDuckASC()->GetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute()), 0.5f);
		if (bCard) TestTrue(FString(When) + TEXT(": no card"), State->Event.Type == EDuckStageEvent::None);
	};
	auto CheckResult = [=, this](const TCHAR* When, bool bWon)
	{
		TestTrue(FString(When) + TEXT(": card shows the result"), State->Event.State == (bWon ? EDuckEventState::Won : EDuckEventState::Lost));
		Data->Won += bWon;
		TestEqual(FString(When) + TEXT(": events counted for the summary"), Player()->RunStats.Events, Data->Won);
	};
	auto Place = [=, this](EDuckStageEvent Type, int32 Variant)
	{
		Events->EndStage();
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		ClearLoot();
		Data->Site = Events->PlaceSite(Type, Data->Spot, Variant);
		TestTrue(TEXT("Site placed"), Data->Site.IsValid());
	};

	// --- Placement on every campaign map ---
	Mode->StartSinglePlayerRun(0);
	for (int32 Stage = 1; Stage <= 5; ++Stage)
	{
		Step(0.2f, [=, this]()
		{
			Mode->StartStage(Stage);
			Hero()->GetDuckASC()->AddLooseGameplayTag(DuckTags::State_Invulnerable);
			const auto* Land = Mode->GetWorldBuilder();
			TSet<EDuckStageEvent> Before;
			for (int32 Round = 0; Round < 9; ++Round)
			{
				Events->BeginStage(Stage);
				TSet<EDuckStageEvent> Types;
				if (Events->IsRivalDue()) Types.Add(EDuckStageEvent::RivalDuck);
				for (TActorIterator<ADuckEventSite> Site(World); Site; ++Site)
				{
					Types.Add(Site->Type);
					const FVector At = Site->GetActorLocation();
					TestTrue(TEXT("Away from the start"), FVector::Dist2D(At, Land->StageSpawnCenter) >= 2999.);
					TestTrue(FString::Printf(TEXT("Stage %d: site can be reached"), Stage), Land->IsReachable(At) && Land->IsSafeStandingSpot(At));
					// Under a roof the ground is the floor below the feet
					FVector Slope;
					TestTrue(TEXT("Site is on the ground"), FMath::Abs(Land->SampleNearZ(At, -500.f, Slope) - At.Z) < 60.);
					if (const auto* Bell = Cast<ADuckTrialBell>(*Site); Bell && Bell->RingRadius == 0.f)
					{
						// Walk the route in small steps: no chasm, no wall and no cliff on the way.
						FVector From = At;
						for (const FVector& Feather : Bell->Feathers)
						{
							const int32 Steps = FMath::CeilToInt(FVector::Dist2D(From, Feather) / 100.);
							double Last = Land->SampleNearZ(From, -500.f, Slope);
							bool bOpen = true;
							for (int32 I = 1; I <= Steps; ++I)
							{
								const FVector2D XY = FMath::Lerp(FVector2D(From), FVector2D(Feather), double(I) / Steps);
								const double Z = Land->SampleNearZ(FVector(XY, Last), -500.f, Slope);
								bOpen &= Land->IsReachable(FVector(XY, Z)) && FMath::Abs(Z - Last) < 105.;
								Last = Z;
							}
							TestTrue(FString::Printf(TEXT("Stage %d: feathers can be followed on foot"), Stage), bOpen);
							From = Feather;
						}
						++Data->Routes;
					}
					TestTrue(TEXT("Away from the portal"), FVector::Dist2D(At, Land->StageBossPortal->GetActorLocation()) >= 1999.);
					for (TActorIterator<AActor> Other(World); Other; ++Other)
					{
						if (*Other != *Site && Other->Implements<UDuckInteractableInterface>() && !Other->IsA<ADuckLootPickup>())
						{
							TestTrue(FString::Printf(TEXT("Stage %d: site clear of %s"), Stage, *Other->GetName()), FVector::Dist2D(At, Other->GetActorLocation()) >= 649.);
						}
					}
					Data->FarthestSite = FMath::Max(Data->FarthestSite, At.Size2D());
					if (Stage == 1) Data->Spot = At;
				}
				TestTrue(FString::Printf(TEXT("Stage %d has an event"), Stage), !Types.IsEmpty());
				if (Stage > 1 && Round > 0) TestTrue(TEXT("No type twice in a row"), Types.Intersect(Before).IsEmpty());
				Before = Types;
			}
			Events->EndStage();
			AddInfo(FString::Printf(TEXT("Stage %d placed"), Stage));
		});
	}

	Step(0.2f, [=, this]()
	{
		AddInfo(FString::Printf(TEXT("%d feather routes walked, farthest site %.0f from the middle"), Data->Routes, Data->FarthestSite));
		TestTrue(TEXT("Feather routes were planned"), Data->Routes > 0);
		Mode->StartStage(1);
		Events->EndStage();
		// The layout is new, so ask for a spot in it.
		Data->Spot = FVector::ZeroVector;
		for (int32 I = 0; I < 20 && Data->Spot.IsZero(); ++I)
		{
			Events->BeginStage(1);
			for (TActorIterator<ADuckEventSite> Site(World); Site; ++Site) Data->Spot = Site->GetActorLocation();
		}
		Events->EndStage();
		TestFalse(TEXT("Found a spot"), Data->Spot.IsZero());
		Data->MaxHealth = Player()->GetDuckAttributeSet()->GetMaxHealth();
		Player()->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Data->MaxHealth);
	});

	// --- Cursed Trove: win ---
	Step(0.2f, [=]() { Place(EDuckStageEvent::CursedTrove, 0); StandBefore(Data->Site.Get(), 1500.f, 300.f); });
	Shot(6.f, TEXT("1-trove-far"));
	Step(0.1f, [=]() { StandBefore(Data->Site.Get(), 290.f, 60.f); });
	Shot(0.8f, TEXT("2-trove-prompt"));
	Step(0.f, [&Rules]() { Rules.Trove.CurseSeconds = 9.f; });
	Press(EKeys::E);
	Shot(0.35f, TEXT("3-trove-open"));
	Step(0.8f, [=, this]()
	{
		TestTrue(TEXT("The curse runs"), Events->IsActive() && State->Event.Type == EDuckStageEvent::CursedTrove);
		TestEqual(TEXT("Frailty takes 35%"), Player()->GetDuckAttributeSet()->GetMaxHealth(), Data->MaxHealth * 0.65f, 0.5f);
		TestEqual(TEXT("One relic when solo"), CountRelics(), 1);
		TestFalse(TEXT("Only one event at a time"), Events->StartAt(Events->PlaceSite(EDuckStageEvent::Trial, Data->Spot + FVector(0.f, 900.f, 0.f), 0)));
		// Swapping champion moves the penalty to the new one. CheckClean below also proves that it lifts.
		Data->SwapBack = Player()->GetSelectedClass();
		auto* Registry = UDuckContentRegistry::Get(World);
		Player()->SelectCharacterClass(Registry->GetClassByIndex(Registry->GetClassByIndex(0) == Data->SwapBack ? 1 : 0));
		// A guest who joins during the curse
		Data->Guest = World->SpawnActor<ADuckPlayerState>();
		Data->Guest->GetDuckASC()->InitAbilityActorInfo(Data->Guest.Get(), Data->Guest.Get());
		Data->Foe = nullptr;
	});
	Shot(0.5f, TEXT("4-curse-card"));
	Step(0.f, [=, this]()
	{
		const auto* Mine = Player()->GetDuckAttributeSet();
		const float Whole = Player()->GetDuckASC()->GetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute());
		TestEqual(TEXT("Frailty follows a champion swap"), Mine->GetMaxHealth(), Whole * 0.65f, 1.5f);
		TestTrue(TEXT("The swap keeps a full bar"), Mine->GetHealth() > Mine->GetMaxHealth() * 0.9f);
		Player()->SelectCharacterClass(Data->SwapBack);
		if (Data->Guest.IsValid())
		{
			const auto* Set = Data->Guest->GetDuckAttributeSet();
			TestTrue(TEXT("A late joiner is cursed too"), Data->Guest->GetDuckASC()->GetNumericAttribute(UDuckAttributeSet::GetMaxHealthAttribute())
				< Data->Guest->GetDuckASC()->GetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute()) - 1.f && Set);
			Data->Guest->Destroy();
		}
	});
	Until(TEXT("the curse to lift"), 12.f, [=]() { return !Events->IsActive(); });
	Step(0.3f, [=]() { CheckResult(TEXT("Trove won"), true); CheckClean(TEXT("Trove won"), false, false); });
	Shot(0.1f, TEXT("5-curse-lifted"));
	Step(5.5f, [=, this]() { TestTrue(TEXT("The result card leaves"), State->Event.Type == EDuckStageEvent::None); });

	// --- Frenzy, cut short by the rift ---
	Step(0.1f, [=, this]()
	{
		Place(EDuckStageEvent::CursedTrove, 1);
		const auto Pack = Mode->SpawnShrineAmbush(Data->Spot);
		if (TestTrue(TEXT("A pack to enrage"), !Pack.IsEmpty()))
		{
			Data->Foe = Pack[0];
			Data->FoeAttack = Pack[0]->GetDuckAttributeSet()->GetAttackPower();
		}
		TestTrue(TEXT("Frenzy starts"), Events->StartAt(Data->Site.Get()));
	});
	Step(0.4f, [=, this]()
	{
		if (Data->Foe.IsValid()) TestEqual(TEXT("Frenzy strengthens enemies"), Data->Foe->GetDuckAttributeSet()->GetAttackPower(), Data->FoeAttack * 1.3f, 0.2f);
		Events->EndStage();
		if (Data->Foe.IsValid()) TestEqual(TEXT("Frenzy ends with the stage"), Data->Foe->GetDuckAttributeSet()->GetAttackPower(), Data->FoeAttack, 0.2f);
		CheckClean(TEXT("Frenzy cut short"), true, true);
	});

	// --- Hunted ---
	Step(0.1f, [=, &Rules]() { Rules.Trove.CurseSeconds = 30.f; Place(EDuckStageEvent::CursedTrove, 2); Events->StartAt(Data->Site.Get()); });
	Until(TEXT("the hunters"), 8.f, [=]()
	{
		int32 Elites = 0;
		for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It) Elites += It->EliteAffix != EDuckEliteAffix::None;
		return Elites >= 2;
	});
	Shot(0.8f, TEXT("6-hunted"));

	// --- Trial of Slaying ---
	Step(0.1f, [=, &Rules]()
	{
		Rules.Trial.SlayKills = 5;
		Place(EDuckStageEvent::Trial, 0);
		StandBefore(Data->Site.Get(), 300.f, 50.f);
	});
	Shot(1.f, TEXT("7-bell-prompt"));
	Press(EKeys::E);
	Shot(0.3f, TEXT("8-slay-start"));
	Step(1.2f, [=, this]() { TestTrue(TEXT("The trial runs"), Events->IsActive() && State->Event.Target == 5); });
	Step(0.1f, [=]()
	{
		const FVector Eye = Data->Spot + FVector(-2300., -1300., 1900.);
		auto* Camera = World->SpawnActor<ACameraActor>(Eye, (Data->Spot - Eye).Rotation());
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		PC->SetViewTarget(Camera);
	});
	Shot(0.6f, TEXT("9-slay-ring"));
	Step(0.1f, [=]() { PC->SetViewTarget(Hero()); });
	Until(TEXT("five kills in the ring"), 40.f, [=]()
	{
		for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
		{
			if (!It->IsDead() && FVector::Dist2D(It->GetActorLocation(), Data->Spot) < 1350.) { Kill(*It); break; }
		}
		return !Events->IsActive();
	});
	Step(0.3f, [=, this]() { CheckResult(TEXT("Slay won"), true); CheckClean(TEXT("Slay won"), false, false); TestEqual(TEXT("Slay pays one relic"), CountRelics(), 1); });
	Shot(0.2f, TEXT("10-slay-won"));
	Step(0.1f, [=, &Rules]() { Rules.Trial.SlaySeconds = 3.f; Place(EDuckStageEvent::Trial, 0); Events->StartAt(Data->Site.Get()); });
	Until(TEXT("the slay clock"), 6.f, [=]() { return !Events->IsActive(); });
	Step(0.5f, [=, this]()
	{
		CheckResult(TEXT("Slay lost"), false);
		CheckClean(TEXT("Slay lost"), false, false);
		TestEqual(TEXT("Nothing paid"), CountRelics(), 0);
	});
	Shot(0.1f, TEXT("11-slay-lost"));

	// --- Trial of Feathers ---
	Step(0.1f, [=, this]()
	{
		Place(EDuckStageEvent::Trial, 1);
		const auto* Bell = Cast<ADuckTrialBell>(Data->Site.Get());
		TestTrue(TEXT("Feather route planned"), Bell && Bell->RingRadius == 0.f && Bell->Feathers.Num() >= 5);
		StandBefore(Data->Site.Get(), 300.f, 50.f);
	});
	Shot(0.8f, TEXT("12-feather-prompt"));
	Press(EKeys::E);
	Step(0.5f, [=, this]()
	{
		int32 Count = 0;
		const ADuckTrialFeather* First = nullptr;
		for (TActorIterator<ADuckTrialFeather> It(World); It; ++It) { ++Count; if (!First) First = *It; }
		TestTrue(TEXT("Feathers appear"), Count > 0 && Count == State->Event.Target);
		if (First) Stand(First->GetActorLocation() + (Data->Spot - First->GetActorLocation()).GetSafeNormal2D() * 480., First->GetActorLocation());
	});
	Shot(0.7f, TEXT("13-feather"));
	Until(TEXT("every feather"), 20.f, [=]()
	{
		if (TActorIterator<ADuckTrialFeather> It(World); It) Stand(It->GetActorLocation(), Data->Spot);
		return !Events->IsActive();
	});
	Step(0.3f, [=, this]() { CheckResult(TEXT("Feathers won"), true); CheckClean(TEXT("Feathers won"), false, false); TestTrue(TEXT("Relics paid"), CountRelics() >= 1); });
	Shot(0.3f, TEXT("14-feathers-won"));
	Step(0.1f, [=, &Rules]() { Rules.Trial.FeatherStartSeconds = 1.f; Rules.Trial.FeatherPace = 2000.f; Place(EDuckStageEvent::Trial, 1); StandBefore(Data->Site.Get(), 100.f); Events->StartAt(Data->Site.Get()); });
	Until(TEXT("the feather clock"), 12.f, [=]() { return !Events->IsActive(); });
	Step(0.2f, [=]() { CheckResult(TEXT("Feathers lost"), false); CheckClean(TEXT("Feathers lost"), false, false); });

	// --- Rival: win ---
	auto NearChest = [=](bool bFar) -> ADuckLootChest*
	{
		ADuckLootChest* Best = nullptr;
		double Score = 0.;
		for (TActorIterator<ADuckLootChest> It(World); It; ++It)
		{
			if (It->bIsOpened || It->bGuaranteedRareOrBetter) continue;
			const double Dist = FVector::Dist2D(It->GetActorLocation(), Data->Spot);
			if (!Best || (bFar ? Dist > Score : Dist < Score)) { Best = *It; Score = Dist; }
		}
		return Best;
	};
	Step(0.1f, [=, this]()
	{
		ClearLoot();
		const auto* Chest = NearChest(false);
		if (TestNotNull(TEXT("A chest for the rival"), Chest))
		{
			TestTrue(TEXT("The rival arrives"), Events->ForceEvent(EDuckStageEvent::RivalDuck, Chest->GetActorLocation()));
			StandBefore(Chest, 1600.f);
		}
	});
	Shot(1.6f, TEXT("15-rival-arrives"));
	Until(TEXT("the first stolen chest"), 25.f, [=]() { return State->Event.Count >= 1; });
	Shot(0.3f, TEXT("16-rival-loots"));
	Step(0.1f, [=, this]()
	{
		auto* Rival = Events->GetRival();
		if (!TestNotNull(TEXT("Rival"), Rival)) return;
		TestFalse(TEXT("The rival is no player"), Rival->IsA<ADuckPlayerCharacter>());
		StandBefore(Rival, 330.f, 120.f);
		PC->SetControlRotation(FRotator(-8.f, (Rival->GetActorLocation() - Hero()->GetActorLocation()).Rotation().Yaw, 0.f));
	});
	Shot(0.45f, TEXT("17-rival-close"));
	Step(0.1f, [=]()
	{
		// Its back, sack and all
		auto* Rival = Events->GetRival();
		if (!Rival) return;
		Rival->GetDuckASC()->ApplyTimedTagEffect(DuckTags::State_Stunned, 1.5f);
		const FVector Eye = Rival->GetActorTransform().TransformPosition(FVector(-330.f, 190.f, 90.f));
		auto* Camera = World->SpawnActor<ACameraActor>(Eye, (Rival->GetActorLocation() - Eye).Rotation());
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		PC->SetViewTarget(Camera);
	});
	Shot(0.25f, TEXT("18-rival-sack"));
	Step(0.1f, [=]() { PC->SetViewTarget(Hero()); });
	Step(5.f, [=]() { Data->Pickups = CountRelics(); });
	Until(TEXT("the rival to fall"), 8.f, [=]()
	{
		if (auto* Rival = Events->GetRival()) Kill(Rival);
		return !Events->IsActive();
	});
	Step(0.8f, [=, this]() { CheckResult(TEXT("Rival won"), true); CheckClean(TEXT("Rival won"), true, false); TestTrue(TEXT("It drops loot"), CountRelics() > Data->Pickups); });
	Shot(0.2f, TEXT("19-rival-beaten"));

	// --- Rival: loss ---
	Step(0.1f, [=, this, &Rules]()
	{
		Rules.Rival.ChestsToSteal = 1;
		Rules.Rival.LootSeconds = 0.5f;
		Rules.Rival.EscapeSeconds = 7.f;
		ClearLoot();
		const auto* Chest = NearChest(true);
		if (!TestNotNull(TEXT("Another chest"), Chest)) return;
		Stand(Data->Spot, Chest->GetActorLocation());
		TestTrue(TEXT("The rival returns"), Events->ForceEvent(EDuckStageEvent::RivalDuck, Chest->GetActorLocation()));
	});
	Until(TEXT("its rift"), 25.f, [=]() { return State->Event.EndServerTime > 0.f; });
	Step(2.4f, [=, this]()
	{
		TActorIterator<ADuckRivalRift> Rift(World);
		if (!TestTrue(TEXT("Rift opened"), bool(Rift))) return;
		const FVector Eye = Rift->GetActorTransform().TransformPosition(FVector(850.f, 420.f, 330.f));
		auto* Camera = World->SpawnActor<ACameraActor>(Eye, (Rift->GetActorLocation() + FVector(0.f, 0.f, 120.f) - Eye).Rotation());
		Camera->GetCameraComponent()->SetConstraintAspectRatio(false);
		PC->SetViewTarget(Camera);
	});
	Shot(0.4f, TEXT("20-rival-rift"));
	Until(TEXT("the escape"), 12.f, [=]() { return !Events->IsActive(); });
	Step(1.6f, [=, this]()
	{
		CheckResult(TEXT("Rival lost"), false);
		CheckClean(TEXT("Rival lost"), true, false);
		TestFalse(TEXT("The rift is gone"), bool(TActorIterator<ADuckRivalRift>(World)));
		TestEqual(TEXT("The loot is gone too"), CountRelics(), 0);
	});
	Shot(0.1f, TEXT("21-rival-lost"));
	Step(0.1f, [=]() { PC->SetViewTarget(Hero()); });

	// --- The stage ends under a running event ---
	Step(0.1f, [=, this, &Rules]()
	{
		Rules.Trial.SlaySeconds = 60.f;
		TestTrue(TEXT("Forced trial"), Events->ForceEvent(EDuckStageEvent::Trial, Data->Spot));
		Stand(Data->Spot + FVector(300.f, 0.f, 0.f), Data->Spot);
	});
	Step(1.5f, [=, this]()
	{
		Hero()->GetDuckASC()->RemoveLooseGameplayTag(DuckTags::State_Invulnerable, 100);
		Player()->GetDuckASC()->ApplyDamageToTarget(Hero(), 1.e7f, 0.f, DuckTags::Damage_Physical, 0.f, Hero(), nullptr);
	});
	Until(TEXT("the wipe"), 5.f, [=]() { return State->StagePhase == EDuckStagePhase::TeamWipe; });
	Step(0.2f, [=]() { CheckClean(TEXT("Wipe"), true, true); });
	Step(0.1f, [=, this]() { Mode->RestartRun(); TestTrue(TEXT("Restart places new events"), Events->IsRivalDue() || bool(TActorIterator<ADuckEventSite>(World))); });
	Step(0.5f, [=, this]()
	{
		Data->MaxHealth = Player()->GetDuckAttributeSet()->GetMaxHealth();
		TestTrue(TEXT("Forced curse"), Events->ForceEvent(EDuckStageEvent::CursedTrove, Mode->GetWorldBuilder()->StageSpawnCenter + FVector(600.f, 0.f, 0.f)));
		// A wounded hero must not gain health from the curse lifting.
		const auto* Mine = Player()->GetDuckAttributeSet();
		Events->EndStage();
		Player()->GetDuckASC()->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Data->MaxHealth * 0.4f);
		Events->StartAt(Events->PlaceSite(EDuckStageEvent::CursedTrove, Mode->GetWorldBuilder()->StageSpawnCenter + FVector(600.f, 0.f, 0.f), 0));
		TestEqual(TEXT("Frailty scales a wounded bar"), Mine->GetHealth(), Data->MaxHealth * 0.26f, 1.f);
		Mode->ActivateBossPortal();
		TestEqual(TEXT("Lifting it gives back only what it took"), Mine->GetHealth(), Data->MaxHealth * 0.4f, 1.f);
		CheckClean(TEXT("Boss rift"), true, true);
		Mode->ReturnToMainMenu();
		CheckClean(TEXT("Menu"), true, true);
	});
	Step(0.5f, [=, this]()
	{
		TestTrue(TEXT("Sandbox opens"), Mode->StartSandbox(0));
		TestFalse(TEXT("No events in the sandbox"), Events->IsRivalDue() || bool(TActorIterator<ADuckEventSite>(World)));
	});
	return true;
}
#endif
