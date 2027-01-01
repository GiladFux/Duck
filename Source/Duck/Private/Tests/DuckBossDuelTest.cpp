#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Boss/DuckEclipseVeil.h"
#include "Boss/DuckBossCharacter.h"
#include "Boss/DuckCrowKing.h"
#include "Boss/DuckFoxBoss.h"
#include "Boss/DuckFoxMark.h"
#include "Boss/DuckFoxMirage.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckHazardZone.h"
#include "Combat/DuckProjectile.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerState.h"
#include "Core/DuckProgression.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayAbility.h"
#include "GAS/DuckGameplayTags.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformOutputDevices.h"
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckWorldBuilder.h"
#include "UnrealClient.h"
#include "World/DuckLootPickup.h"

namespace
{
	struct FStageDuelSpec
	{
		int32 Stage;
		const TCHAR* BossName;
		int32 Level;
		float SoloThreat;
		float ArrivalMinutes;
		int32 RelicCount;
		int32 WeaponUpgrade;
	};

	static constexpr FStageDuelSpec StageDuelSpecs[] = {
		{ 1, TEXT("Sorrel"),      4, 1.55f,  5.43f,  6, 0 },
		{ 2, TEXT("GlacierRook"), 6, 2.20f,  9.02f, 12, 1 },
		{ 3, TEXT("Eclipse"),     8, 3.30f, 14.78f, 18, 2 },
		{ 4, TEXT("Caldera"),    11, 4.80f, 21.30f, 24, 3 },
		{ 5, TEXT("Malcor"),     13, 6.60f, 27.42f, 30, 4 }
	};

	// Deterministic, non-instant-kill progression roster across Stages 1-5 (6 relics per stage).
	static const TCHAR* const StageDuelRelicIds[30] = {
		// Stage 1 (6: 4 Common + 2 Rare)
		TEXT("IronKnuckle"),
		TEXT("SwiftSpool"),
		TEXT("HawksEye"),
		TEXT("BastionSigil"),
		TEXT("VoltCoil"),
		TEXT("LotusWard"),
		// Stage 2 (+6 = 12: 4 Common + 2 Rare; GlacialHeart also exercises boss slow floor)
		TEXT("WindrunnerBell"),
		TEXT("SpringDrum"),
		TEXT("IronKnuckle"),
		TEXT("DownyNest"),
		TEXT("ExecutionerSeal"),
		TEXT("GlacialHeart"),
		// Stage 3 (+6 = 18: 3 Common + 2 Rare + 1 Epic)
		TEXT("SwiftSpool"),
		TEXT("HawksEye"),
		TEXT("BastionSigil"),
		TEXT("PhantomFeather"),
		TEXT("MaestroLyre"),
		TEXT("CrimsonFang"),
		// Stage 4 (+6 = 24: 3 Common + 2 Rare + 1 Epic)
		TEXT("IronKnuckle"),
		TEXT("SpringDrum"),
		TEXT("BrassSpyglass"),
		TEXT("VoltCoil"),
		TEXT("LotusWard"),
		TEXT("HourglassPearl"),
		// Stage 5 (+6 = 30: 3 Common + 1 Rare + 2 Epic)
		TEXT("SwiftSpool"),
		TEXT("HawksEye"),
		TEXT("BastionSigil"),
		TEXT("ExecutionerSeal"),
		TEXT("TempestQuiver"),
		TEXT("SunfireLantern")
	};

	UWorld* BossDuelArenaWorld(FAutomationTestBase& Test)
	{
		UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		const auto* State = World ? World->GetGameState<ADuckGameState>() : nullptr;
		if (!GIsEditor && World && World->GetNetMode() == NM_Standalone && State &&
			State->StagePhase == EDuckStagePhase::MainMenu &&
			World->GetPackage()->GetName() == TEXT("/Game/Duck/Maps/L_DuckArena"))
		{
			return World;
		}
		Test.AddError(TEXT("Run in an isolated arena game with -DuckQA=<id>"));
		return nullptr;
	}

	FString ResolveDuelOutputDir()
	{
		FString Run;
		if (FParse::Value(FCommandLine::Get(), TEXT("DuckQA="), Run) &&
			!Run.IsEmpty() && !Run.Contains(TEXT("..")) && !Run.Contains(TEXT("/")) && !Run.Contains(TEXT("\\")))
		{
			const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / Run);
			IFileManager::Get().MakeDirectory(*Dir, true);
			return Dir;
		}
		const FString Dir = FPaths::GetPath(FPaths::ConvertRelativePathToFull(FPlatformOutputDevices::GetAbsoluteLogFilename()));
		IFileManager::Get().MakeDirectory(*Dir, true);
		return Dir;
	}

	ADuckBossCharacter* FindLivingBoss(UWorld* World)
	{
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It)
		{
			if (IsValid(*It) && !It->IsDead()) return *It;
		}
		return nullptr;
	}

	FVector DuelFeetOf(const ACharacter& Character)
	{
		return Character.GetCharacterMovement()->GetActorFeetLocation();
	}

	/** Smart multi-boss bot: dodges Sorrel marks + Bosses 2-5 hazards, projectiles, sweeps and shockwaves. */
	struct FBossDuelBot
	{
		float Reaction = 0.30f;
		float SinceDash = 9.f;
		float SinceJump = 9.f;
		TMap<TWeakObjectPtr<AActor>, float> Noticed;

		static void Dash(ADuckPlayerCharacter& Hero)
		{
			const auto* PS = Hero.GetPlayerState<ADuckPlayerState>();
			if (!PS || !PS->GetSelectedClass() || !PS->GetSelectedClass()->UtilityAbility) return;
			Hero.GetDuckASC()->TryActivateAbilityByClass(TSubclassOf<UGameplayAbility>(PS->GetSelectedClass()->UtilityAbility.Get()), true);
		}

		FVector Think(
			ADuckBossCharacter& Boss,
			ADuckPlayerCharacter& Hero,
			const ADuckGameState& State,
			const FVector& ArenaCenter,
			float DeltaTime)
		{
			UWorld* World = Boss.GetWorld();
			const FVector Me = DuelFeetOf(Hero);
			const FVector BossFeet = DuelFeetOf(Boss);
			SinceDash += DeltaTime;
			SinceJump += DeltaTime;

			FVector Way = FVector::ZeroVector;
			bool bHurry = false;

			// 1. Sorrel (Stage 1) foxfire lanes, fans, waves and closing fire ring.
			for (TActorIterator<ADuckFoxMark> It(World); It; ++It)
			{
				if (It->Shape == EDuckFoxMarkShape::Wave)
				{
					const double Gap = FVector::Dist2D(Me, It->GetCenter()) - It->GetRadius();
					if (Gap > 0. && Gap < DuckFox::WaveSpeed * 0.32 && SinceJump > 0.45f)
					{
						Hero.Jump();
						SinceJump = 0.f;
					}
					continue;
				}
				if (It->Shape == EDuckFoxMarkShape::FireRing)
				{
					const FVector In = It->GetCenter() - Me;
					if (In.Size2D() > It->GetRadius() - 330.)
					{
						Way = Way.GetSafeNormal2D() * 0.5 + In.GetSafeNormal2D();
					}
					continue;
				}

				float& Seen = Noticed.FindOrAdd(*It);
				Seen += DeltaTime;
				if (Seen < Reaction) continue;

				const FVector From = It->GetActorLocation();
				const FVector Ahead = It->GetActorForwardVector();
				const FVector To = Me - From;
				if (It->Shape == EDuckFoxMarkShape::Lane)
				{
					const FVector Side(-Ahead.Y, Ahead.X, 0.);
					const double Off = FVector::DotProduct(To, Side);
					const double Along = FVector::DotProduct(To, Ahead);
					const double Need = It->Width + 75.;
					if (Along < -120. || Along > It->Length + 120. || FMath::Abs(Off) > Need) continue;
					double Out = Off >= 0. ? 1. : -1.;
					for (TActorIterator<ADuckHazardZone> Fire(World); Fire && FMath::Abs(Off) < 90.; ++Fire)
					{
						if (!Fire->bDamagesPlayers) continue;
						const double There = FVector::DotProduct(Fire->GetActorLocation() - Me, Side);
						if (FVector::Dist2D(Fire->GetActorLocation(), Me) < 520.)
						{
							Out = There > 0. ? -1. : 1.;
							break;
						}
					}
					Way += Side * Out;
					const double Left = Need - FMath::Abs(Off);
					bHurry |= It->Width > 100.f && Left > (It->Duration - It->GetAge()) * 560.;
				}
				else if (It->Shape == EDuckFoxMarkShape::Fan)
				{
					const bool bWhole = It->Width >= 180.f;
					if (To.Size2D() > It->Length + 60.f) continue;
					if (!bWhole && To.Size2D() > 120. &&
						FVector::DotProduct(To.GetSafeNormal2D(), Ahead) < FMath::Cos(FMath::DegreesToRadians(It->Width + 8.f)))
					{
						continue;
					}
					if (It->Width < 60.f)
					{
						// A narrow fan is left sideways. Two that face each other would otherwise hold the hero in place.
						const FVector Side(-Ahead.Y, Ahead.X, 0.);
						const double Off = FVector::DotProduct(To, Side);
						const double Hand = FMath::Abs(Off) > 25. ? Off : FVector::DotProduct(Side, FVector(.37, .93, 0.));
						Way += Side * (Hand >= 0. ? 1. : -1.);
						bHurry |= To.Size2D() * FMath::Tan(FMath::DegreesToRadians(It->Width + 8.f)) - FMath::Abs(Off) > (It->Duration - It->GetAge()) * 560.;
						continue;
					}
					Way += To.GetSafeNormal2D();
					bHurry |= It->Length + 60.f - To.Size2D() > (It->Duration - It->GetAge()) * 560.;
				}
			}

			// The Veil: to the nearest place that no sun and no moon covers.
			TArray<const ADuckVeilMark*> Skies;
			double SkyLeft = 100.;
			for (TActorIterator<ADuckVeilMark> It(World); It; ++It) if ((Noticed.FindOrAdd(*It) += DeltaTime) > Reaction && It->GetAge() < It->Duration) Skies.Add(*It);
			auto Burns = [&](const FVector& Spot)
			{
				bool bBurns = false;
				for (const ADuckVeilMark* Mark : Skies) for (int32 I = 0; I < 8; ++I) if (Mark->Covers(Spot + FRotator(0., 45. * I, 0.).Vector() * 55.))
				{
					SkyLeft = FMath::Min(SkyLeft, double(Mark->Duration - Mark->GetAge()));
					bBurns = true;
					break;
				}
				return bBurns;
			};
			if (Burns(Me))
			{
				const double Left = SkyLeft;
				bool bFound = false;
				for (double Out = 60.; Out < 1800. && !bFound; Out += 60.) for (int32 I = 0; I < 24 && !bFound; ++I)
				{
					const FVector To = FRotator(0., 15. * I, 0.).Vector();
					if (Burns(Me + To * Out)) continue;
					bFound = true;
					Way += To * 2.;
					bHurry |= Out > Left * 560.;
				}
			}

			// 2. Bosses 1-5 hazard zones (ground spikes, magma pools, sky strikes, blizzard zones, star seals).
			for (TActorIterator<ADuckHazardZone> It(World); It; ++It)
			{
				if (!It->bDamagesPlayers) continue;
				float& Seen = Noticed.FindOrAdd(*It);
				Seen += DeltaTime;
				if (Seen < Reaction * 0.7f) continue;

				const FVector Away = Me - It->GetActorLocation();
				const double Dist = Away.Size2D();
				const double SafeRadius = static_cast<double>(It->Radius) + 85.;
				if (Dist < SafeRadius)
				{
					FVector Dir = Away.GetSafeNormal2D();
					if (Dir.IsNearlyZero()) Dir = (ArenaCenter - Me).GetSafeNormal2D();
					Way += Dir * 1.25;
					bHurry |= (SafeRadius - Dist) > 210.;
				}
			}

			// 3. Incoming enemy projectiles (wisps, frost crescents, void orbs, cleavers, feathers).
			for (TActorIterator<ADuckProjectile> It(World); It; ++It)
			{
				if (It->bFriendlyToPlayers) continue;
				const FVector ProjLoc = It->GetActorLocation();
				const double Dist = FVector::Dist2D(ProjLoc, Me);
				if (Dist > 680.) continue;
				FVector VelDir = It->GetVelocity().GetSafeNormal2D();
				if (VelDir.IsNearlyZero()) VelDir = It->GetActorForwardVector().GetSafeNormal2D();
				const FVector ToMe = (Me - ProjLoc).GetSafeNormal2D();
				if (FVector::DotProduct(VelDir, ToMe) < 0.35) continue;

				const FVector Perp(-VelDir.Y, VelDir.X, 0.);
				const double SideSign = FVector::DotProduct(ToMe, Perp) >= 0. ? 1. : -1.;
				Way += Perp * SideSign * 1.1;
				if (Dist < 420.) bHurry = true;
			}

			// 4. Boss tells: close-range SWEEP/SLAM, RUSH, PRISM RAYS, and jumpable shockwaves.
			const FString& Tell = State.BossGimmickPrompt;
			const FVector FromBoss = Me - BossFeet;
			const double DistBoss = FromBoss.Size2D();
			if ((Tell.Contains(TEXT("SWEEP")) || Tell.Contains(TEXT("SLAM"))) && DistBoss < 620.)
			{
				FVector Out = FromBoss.GetSafeNormal2D();
				if (Out.IsNearlyZero()) Out = (ArenaCenter - Me).GetSafeNormal2D();
				Way += Out * 1.6;
				if (DistBoss < 480.) bHurry = true;
			}
			else if ((Tell.Contains(TEXT("RUSH")) || Tell.Contains(TEXT("PRISM RAYS"))) && DistBoss < 2400.)
			{
				const FVector Dir = FromBoss.GetSafeNormal2D();
				const FVector Perp(-Dir.Y, Dir.X, 0.);
				Way += Perp * 1.25;
				if (Tell.Contains(TEXT("PRISM RAYS"))) bHurry = true;
			}

			// Jump over ground shockwaves (Caldera Quake, Malcor Sovereign Gale, Glacier Rook Ice Front).
			const bool bJumpWave =
				(Tell.Contains(TEXT("QUAKE")) && DistBoss < 1700.) ||
				(Tell.Contains(TEXT("SOVEREIGN GALE")) && DistBoss < 1380.) ||
				(Tell.Contains(TEXT("ICE FRONT")) && DistBoss < 1220.);
			if (bJumpWave && SinceJump > 0.55f && Hero.GetCharacterMovement()->IsMovingOnGround())
			{
				Hero.Jump();
				SinceJump = 0.f;
			}

			// 5. Stay comfortably inside the boss arena floor perimeter.
			const FVector FromCenter = Me - ArenaCenter;
			if (FromCenter.Size2D() > ADuckWorldBuilder::BossFloorRadius - 720.)
			{
				Way += (-FromCenter).GetSafeNormal2D() * 1.5;
			}

			Way = Way.GetSafeNormal2D();
			if (!Way.IsNearlyZero()) Hero.AddMovementInput(Way, 1.f);
			if (bHurry && SinceDash > 0.50f && Hero.GetDashCharges() > 0)
			{
				SinceDash = 0.f;
				Dash(Hero);
			}
			return Way;
		}
	};

	void CleanArenaActors(UWorld* World)
	{
		for (TActorIterator<ADuckBossCharacter> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ADuckHazardZone> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ADuckProjectile> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ADuckFoxMark> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ADuckVeilMark> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ADuckFoxMirage> It(World); It; ++It) It->Destroy();
		for (TActorIterator<ADuckLootPickup> It(World); It; ++It) It->Destroy();
	}
}

/** Diagnostic combat benchmark for Bosses 1-5 with realistic stage arrival builds and rendered screenshots. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckBossDuelTest, "Duck.BossDuel",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FDuckBossDuelTest::RunTest(const FString& Parameters)
{
	UWorld* World = BossDuelArenaWorld(*this);
	if (!World) return false;

	auto* Mode = World->GetAuthGameMode<ADuckGameMode>();
	auto* State = World->GetGameState<ADuckGameState>();
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(World);
	if (!Mode || !State || !Registry)
	{
		AddError(TEXT("Missing GameMode, GameState or ContentRegistry"));
		return false;
	}

	int32 RequestedStage = 0;
	int32 HeroClass = 1;
	int32 PartySize = 1;
	int32 RelicsFlag = 1;
	FParse::Value(FCommandLine::Get(), TEXT("DuckStage="), RequestedStage);
	FParse::Value(FCommandLine::Get(), TEXT("DuckHero="), HeroClass);
	FParse::Value(FCommandLine::Get(), TEXT("DuckParty="), PartySize);
	FParse::Value(FCommandLine::Get(), TEXT("DuckRelics="), RelicsFlag);

	HeroClass = FMath::Clamp(HeroClass, 0, 4);
	PartySize = FMath::Clamp(PartySize, 1, 4);
	const bool bUseRelics = (RelicsFlag != 0);
	const FString OutputDir = ResolveDuelOutputDir();

	TArray<int32> StagesToRun;
	if (RequestedStage >= 1 && RequestedStage <= 5)
	{
		StagesToRun.Add(RequestedStage);
	}
	else
	{
		StagesToRun = { 1, 2, 3, 4, 5 };
	}

	Mode->StartSinglePlayerRun(HeroClass);

	for (int32 StageIdx = 0; StageIdx < StagesToRun.Num(); ++StageIdx)
	{
		const FStageDuelSpec Spec = StageDuelSpecs[StagesToRun[StageIdx] - 1];
		const float EffectiveThreat = (PartySize <= 1)
			? Spec.SoloThreat
			: DuckScaling::ComputeThreatLevel(Spec.Stage, Spec.ArrivalMinutes * 60.f, PartySize);

		// Stage transition & portal entry (always use PartySize=1 during portal countdown to keep transitions crisp).
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([=]()
		{
			State->PartySize = 1;
			if (StageIdx > 0 || Spec.Stage != 1)
			{
				CleanArenaActors(World);
				if (auto* Hero = Cast<ADuckPlayerCharacter>(World->GetFirstPlayerController()->GetPawn()))
				{
					if (Hero->IsDead()) Hero->ReviveAtLocation(Hero->GetActorLocation());
					Hero->GetCharacterMovement()->StopMovementImmediately();
				}
				Mode->StartStage(Spec.Stage);
			}
		}, StageIdx == 0 ? 0.35f : 0.45f));

		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([Mode]()
		{
			Mode->ActivateBossPortal();
		}, 0.45f));

		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=]()
		{
			return State->StagePhase == EDuckStagePhase::BossFight && FindLivingBoss(World) != nullptr;
		}, [this, Spec]()
		{
			AddError(FString::Printf(TEXT("Stage %d (%s) boss never spawned"), Spec.Stage, Spec.BossName));
			return true;
		}, 15.f));

		struct FDuelState
		{
			FBossDuelBot Bot;
			float Seconds = 0.f;
			float Taken = 0.f;
			float Biggest = 0.f;
			float Life = 0.f;
			float BossMaxHP = 0.f;
			float BossAP = 0.f;
			float PhaseTime[3] = { 0.f, 0.f, 0.f };
			float NextAbility[3] = { 0.f, 0.f, 0.f };
			float BlockedTime = 0.f;
			float FlankSign = 1.f;
			float Shot0Time = -10.f;
			int32 Hits = 0;
			int32 Deaths = 0;
			bool bReady = false;
			bool bShot0 = false;
			bool bShot1 = false;
			FDelegateHandle DamageHandle;
			FActiveGameplayEffectHandle PartyDpsHandle;
			TWeakObjectPtr<const UDuckAttributeSet> WatchedStats;
			TWeakObjectPtr<UDuckAbilitySystemComponent> WatchedASC;

			void Cleanup()
			{
				if (WatchedStats.IsValid() && DamageHandle.IsValid())
				{
					WatchedStats->OnDamageTaken.Remove(DamageHandle);
					DamageHandle.Reset();
				}
				if (WatchedASC.IsValid() && PartyDpsHandle.IsValid())
				{
					WatchedASC->RemoveActiveGameplayEffect(PartyDpsHandle);
					PartyDpsHandle.Invalidate();
				}
			}
		};

		TSharedRef<FDuelState> Duel = MakeShared<FDuelState>();

		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([=, this]()
		{
			auto* PC = World->GetFirstPlayerController();
			auto* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
			if (!Hero)
			{
				Duel->Cleanup();
				return true;
			}
			auto* PS = Hero->GetPlayerState<ADuckPlayerState>();
			auto* ASC = Hero->GetDuckASC();
			const auto* Stats = Hero->GetDuckAttributeSet();
			ADuckBossCharacter* Boss = FindLivingBoss(World);

			if (!Duel->bReady)
			{
				if (!Boss || !PS || !ASC || !Stats) return false;
				Duel->bReady = true;

				// 1. Clean reset of hero progression, weapon, relics and cooldowns for this stage.
				PS->ResetRunStats();
				if (UDuckRelicComponent* RelicComp = PS->GetRelicComponent())
				{
					RelicComp->ClearRelics();
					RelicComp->ResetProcState();
				}
				if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent())
				{
					Inv->ResetForNewRun();
				}
				if (UDuckCharacterClassData* ClassData = Registry->GetClassByIndex(HeroClass))
				{
					PS->SelectCharacterClass(ClassData);
				}

				// 2. Apply realistic stage arrival level, weapon upgrade and deterministic relic roster.
				while (PS->GetRunLevel() < Spec.Level)
				{
					PS->AddRunXP(PS->GetXPToNextLevel());
				}
				if (bUseRelics)
				{
					if (UDuckInventoryComponent* Inv = PS->GetInventoryComponent(); Inv && Inv->EquippedWeapon && Spec.WeaponUpgrade > 0)
					{
						Inv->EquipWeaponDirect(Inv->EquippedWeapon, Spec.WeaponUpgrade);
					}
					if (UDuckRelicComponent* RelicComp = PS->GetRelicComponent())
					{
						const int32 Count = FMath::Min(Spec.RelicCount, static_cast<int32>(UE_ARRAY_COUNT(StageDuelRelicIds)));
						for (int32 I = 0; I < Count; ++I)
						{
							if (UDuckRelicData* Relic = Registry->FindRelic(StageDuelRelicIds[I]))
							{
								RelicComp->AddRelic(Relic, 1);
							}
							else
							{
								AddWarning(FString::Printf(TEXT("BossDuel missing relic %s"), StageDuelRelicIds[I]));
							}
						}
					}
				}

				// 3. Party DPS scaling when simulating P > 1 players against a PartySize=P boss.
				if (PartySize > 1)
				{
					FDuckStatBonus PartyBonus;
					PartyBonus.DamageBonus = static_cast<float>(PartySize - 1) * (1.f + Stats->GetDamageBonus());
					Duel->PartyDpsHandle = ASC->ApplyStatBonusesEffect(PartyBonus, 1.f, -1.f);
				}

				// 4. Clear leftover invulnerability, refill hero vitals/dashes, and initialize boss for this stage/party/threat.
				ASC->SetLooseGameplayTagCount(DuckTags::State_Invulnerable, 0);
				ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::State_Invulnerable));
				ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
				ASC->SetNumericAttributeBase(UDuckAttributeSet::GetShieldAttribute(),
					FMath::Min(Stats->GetMaxShield(), Stats->GetMaxHealth()));
				Hero->RefillDashCharges();

				State->PartySize = PartySize;
				Boss->InitBossForStage(Spec.Stage, EffectiveThreat, Mode->GetWorldBuilder()->BossArenaCenter);

				Duel->Life = Stats->GetHealth() + Stats->GetShield();
				Duel->BossMaxHP = Boss->AttributeSet ? Boss->AttributeSet->GetMaxHealth() : 0.f;
				Duel->BossAP = Boss->AttributeSet ? Boss->AttributeSet->GetAttackPower() : 0.f;
				Duel->WatchedStats = Stats;
				Duel->WatchedASC = ASC;
				Duel->DamageHandle = Stats->OnDamageTaken.AddLambda([Duel](AActor*, float Damage, bool, FVector)
				{
					Duel->Taken += Damage;
					Duel->Biggest = FMath::Max(Duel->Biggest, Damage);
					++Duel->Hits;
				});

				UE_LOG(LogTemp, Display,
					TEXT("BOSSDUEL_SETUP stage=%d boss=%s hero=%d party=%d relics=%d lv=%d wep=+%d heroHP=%.0f heroShield=%.0f heroAP=%.1f dmgBonus=%.2f bossHP=%.0f bossAP=%.1f bossSpd=%.0f"),
					Spec.Stage, Spec.BossName, HeroClass, PartySize, bUseRelics ? Spec.RelicCount : 0,
					PS->GetRunLevel(), bUseRelics ? Spec.WeaponUpgrade : 0,
					Stats->GetMaxHealth(), Stats->GetMaxShield(), Stats->GetAttackPower(), Stats->GetDamageBonus(),
					Duel->BossMaxHP, Duel->BossAP, Boss->AttributeSet ? Boss->AttributeSet->GetMoveSpeed() : 0.f);
			}

			if (!Boss)
			{
				Duel->Cleanup();
				const FString Summary = FString::Printf(
					TEXT("BOSSDUEL stage=%d boss=%s hero=%d party=%d threat=%.2f bossHP=%.0f bossAP=%.1f ttk=%.1fs hits=%d dmg=%.0f/%.0f biggest=%.1f fell=%d p1=%.1fs p2=%.1fs p3=%.1fs"),
					Spec.Stage, Spec.BossName, HeroClass, PartySize, EffectiveThreat,
					Duel->BossMaxHP, Duel->BossAP, Duel->Seconds,
					Duel->Hits, Duel->Taken, Duel->Life, Duel->Biggest, Duel->Deaths,
					Duel->PhaseTime[0], Duel->PhaseTime[1], Duel->PhaseTime[2]);
				UE_LOG(LogTemp, Display, TEXT("%s"), *Summary);
				AddInfo(Summary);
				TestTrue(FString::Printf(TEXT("Stage %d (%s) defeated within 240s"), Spec.Stage, Spec.BossName), Duel->Seconds <= 240.f);
				return true;
			}

			const float DeltaTime = FMath::Max(World->GetDeltaSeconds(), KINDA_SMALL_NUMBER);
			Duel->Seconds += DeltaTime;
			Duel->PhaseTime[FMath::Clamp(Boss->BossPhase - 1, 0, 2)] += DeltaTime;

			// Patch hero up when below 25% HP (or downed), matching Duck.FoxDuel so the full fight completes.
			if (Hero->IsDead() || Stats->GetHealth() < Stats->GetMaxHealth() * 0.25f)
			{
				++Duel->Deaths;
				if (Hero->IsDead())
				{
					Hero->ReviveAtLocation(Mode->GetWorldBuilder()->BossArenaCenter + FVector(-900., 0., 0.));
				}
				ASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), Stats->GetMaxHealth());
			}

			// Select aim target (during Sorrel's Masquerade, target nearest unburrowed living fox).
			ADuckEnemyCharacter* Aim = Boss;
			if (const ADuckFoxBoss* Fox = Cast<ADuckFoxBoss>(Boss); Fox && Fox->GetAttack() == EDuckFoxAttack::Masquerade)
			{
				for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
				{
					if (It->IsBurrowed() || It->IsDead()) continue;
					if (Aim->IsBurrowed() ||
						FVector::Dist(It->GetActorLocation(), Hero->GetActorLocation()) <
						FVector::Dist(Aim->GetActorLocation(), Hero->GetActorLocation()))
					{
						Aim = *It;
					}
				}
			}

			// Malcor and his second self: only the one with the crown can be hurt.
			if (const ADuckCrowKing* King = Cast<ADuckCrowKing>(Boss); King && King->GetCrowned()) Aim = King->GetCrowned();

			const FVector ArenaCenter = Mode->GetWorldBuilder()->BossArenaCenter;
			const FVector Eye = Hero->GetActorLocation() + FVector(0., 0., 60.);
			PC->SetControlRotation((Aim->GetActorLocation() - Eye).Rotation());

			// Capture two rendered combat screenshots per stage: opening engagement (~3s) and Phase 2+.
			if (!Duel->bShot0 && (Duel->Seconds >= 3.0f || Boss->GetHealthPercent() <= 0.72f))
			{
				Duel->bShot0 = true;
				Duel->Shot0Time = Duel->Seconds;
				FScreenshotRequest::RequestScreenshot(
					OutputDir / FString::Printf(TEXT("BossDuel-S%d-0.png"), Spec.Stage), true, false);
			}
			else if (Duel->bShot0 && !Duel->bShot1 && Boss->BossPhase >= 2 &&
				(Duel->Seconds >= Duel->Shot0Time + 0.8f || (Boss->GetHealthPercent() <= 0.25f && Duel->Seconds >= Duel->Shot0Time + 0.25f)))
			{
				Duel->bShot1 = true;
				FScreenshotRequest::RequestScreenshot(
					OutputDir / FString::Printf(TEXT("BossDuel-S%d-1.png"), Spec.Stage), true, false);
			}

			const FVector Way = Duel->Bot.Think(*Boss, *Hero, *State, ArenaCenter, DeltaTime);
			const double Gap = FVector::Dist2D(Aim->GetActorLocation(), Hero->GetActorLocation());
			const bool bMelee = (HeroClass == 0 || HeroClass == 3 || HeroClass == 4);
			const bool bBlocked = World->LineTraceTestByObjectType(Eye, Aim->GetActorLocation(), FCollisionObjectQueryParams(ECC_WorldStatic));

			if (bBlocked)
			{
				Duel->BlockedTime += DeltaTime;
				if (Duel->BlockedTime > 2.5f)
				{
					Duel->FlankSign = -Duel->FlankSign;
					Duel->BlockedTime = 0.f;
				}
			}
			else
			{
				Duel->BlockedTime = 0.f;
			}

			if (Way.IsNearlyZero())
			{
				const FVector To = (Aim->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
				const FVector Side(-To.Y, To.X, 0.);
				const double Best = bMelee ? 260. : 1050.;
				if (bBlocked)
				{
					Hero->AddMovementInput((Side * Duel->FlankSign + To * 0.45).GetSafeNormal2D(), 1.f);
				}
				else
				{
					Hero->AddMovementInput((Gap > Best + 80. ? To : Gap < Best - 80. ? -To : Side * Duel->FlankSign).GetSafeNormal2D(), 1.f);
				}
			}

			// Realistic ~65% combat uptime (no firing while actively dodging or obstructed at range).
			if (Aim->IsBurrowed() || !Way.IsNearlyZero() || (bBlocked && !bMelee) || FMath::Fmod(Duel->Seconds, 2.f) > 1.3f)
			{
				return false;
			}

			const FGameplayTag Inputs[] = { DuckTags::Ability_Primary, DuckTags::Ability_Secondary, DuckTags::Ability_Special };
			for (int32 I = 0; I < 3; ++I)
			{
				if ((Duel->NextAbility[I] -= DeltaTime) > 0.f) continue;
				Duel->NextAbility[I] = I ? 1.1f : 0.12f;
				ASC->AbilityInputTagPressed(Inputs[I]);
				ASC->AbilityInputTagReleased(Inputs[I]);
			}
			return false;
		}, [this, World, Spec, HeroClass, PartySize, EffectiveThreat, Duel]()
		{
			Duel->Cleanup();
			const ADuckBossCharacter* Boss = FindLivingBoss(World);
			const float Pct = Boss ? Boss->GetHealthPercent() * 100.f : 0.f;
			UE_LOG(LogTemp, Error,
				TEXT("BOSSDUEL_TIMEOUT stage=%d boss=%s hero=%d party=%d threat=%.2f bossHP=%.0f bossAP=%.1f remHP=%.0f%% ttk=%.1fs hits=%d dmg=%.0f/%.0f biggest=%.1f fell=%d p1=%.1fs p2=%.1fs p3=%.1fs"),
				Spec.Stage, Spec.BossName, HeroClass, PartySize, EffectiveThreat,
				Duel->BossMaxHP, Duel->BossAP, Pct, Duel->Seconds,
				Duel->Hits, Duel->Taken, Duel->Life, Duel->Biggest, Duel->Deaths,
				Duel->PhaseTime[0], Duel->PhaseTime[1], Duel->PhaseTime[2]);
			AddError(FString::Printf(TEXT("Stage %d (%s) timed out at 240s with %.0f%% HP remaining"), Spec.Stage, Spec.BossName, Pct));
			return true;
		}, 240.f));
	}

	// Allow the final stage's combat screenshot to flush before test teardown / Quit.
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([]() {}, 0.45f));

	return true;
}

#endif
