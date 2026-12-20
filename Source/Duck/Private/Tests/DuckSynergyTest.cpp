#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckProjectile.h"
#include "Combat/DuckHazardZone.h"
#include "Core/DuckContentRegistry.h"
#include "Core/DuckGameMode.h"
#include "Core/DuckGameState.h"
#include "Core/DuckPlayerController.h"
#include "Core/DuckPlayerState.h"
#include "Enemies/DuckEnemyCharacter.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GAS/DuckAbilitySystemComponent.h"
#include "GAS/DuckAttributeSet.h"
#include "GAS/DuckGameplayTags.h"
#include "Items/DuckRelicComponent.h"
#include "Items/DuckRelicData.h"
#include "Stage/DuckThreatDirectorComponent.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDuckSynergyTest, "Duck.Synergy",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter | EAutomationTestFlags::NonNullRHI)

namespace DuckSynergyTestHelpers
{
	static UDuckRelicData* FindRelic(const UDuckContentRegistry* Registry, FName RelicId)
	{
		if (!Registry) return nullptr;
		for (UDuckRelicData* Relic : Registry->GetAllRelics())
		{
			if (Relic && Relic->RelicId == RelicId)
			{
				return Relic;
			}
		}
		return nullptr;
	}

	static void ClearProjectiles(UWorld* World)
	{
		if (!World) return;
		// Piercing projectiles leave live damage sources that otherwise prime later test targets.
		for (TActorIterator<ADuckHazardZone> It(World); It; ++It)
		{
			if (It->IsFriendlyElementalTrail()) It->Destroy();
		}
		TArray<ADuckProjectile*> Existing;
		for (TActorIterator<ADuckProjectile> It(World); It; ++It)
		{
			Existing.Add(*It);
		}
		for (ADuckProjectile* Proj : Existing)
		{
			if (IsValid(Proj)) Proj->Destroy();
		}
	}

	static TArray<ADuckProjectile*> CollectFriendlyProjectiles(UWorld* World)
	{
		TArray<ADuckProjectile*> Out;
		if (!World) return Out;
		for (TActorIterator<ADuckProjectile> It(World); It; ++It)
		{
			if (IsValid(*It) && !It->IsActorBeingDestroyed() && It->bFriendlyToPlayers)
			{
				Out.Add(*It);
			}
		}
		return Out;
	}

	static void ClearEnemies(UWorld* World)
	{
		if (!World) return;
		TArray<ADuckEnemyCharacter*> Existing;
		for (TActorIterator<ADuckEnemyCharacter> It(World); It; ++It)
		{
			Existing.Add(*It);
		}
		for (ADuckEnemyCharacter* Enemy : Existing)
		{
			if (IsValid(Enemy)) Enemy->Destroy();
		}
	}

	static ADuckEnemyCharacter* SpawnDummyEnemy(UWorld* World, const UDuckContentRegistry* Registry, const FVector& Location, float HealthOverride = 5000.f)
	{
		if (!World || !Registry || Registry->GetAllEnemies().IsEmpty()) return nullptr;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADuckEnemyCharacter* Enemy = World->SpawnActor<ADuckEnemyCharacter>(Location, FRotator::ZeroRotator, Params);
		if (Enemy)
		{
			Enemy->InitializeEnemy(Registry->GetAllEnemies()[0], 100.f);
			// Keep the target stationary and prevent AI abilities such as invulnerable burrowing.
			if (AController* AI = Enemy->GetController()) AI->UnPossess();
			Enemy->GetCharacterMovement()->DisableMovement();
			if (UDuckAbilitySystemComponent* EnemyASC = Enemy->GetDuckASC())
			{
				EnemyASC->SetNumericAttributeBase(UDuckAttributeSet::GetMaxHealthAttribute(), HealthOverride);
				EnemyASC->SetNumericAttributeBase(UDuckAttributeSet::GetHealthAttribute(), HealthOverride);
			}
		}
		return Enemy;
	}
}

bool FDuckSynergyTest::RunTest(const FString& Parameters)
{
	using namespace DuckSynergyTestHelpers;

	UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
	if (GIsEditor || !World || World->GetNetMode() != NM_Standalone)
	{
		AddError(TEXT("Run Duck.Synergy in a standalone Duck -game process on /Game/Duck/Maps/L_DuckArena."));
		return false;
	}

	ADuckGameMode* Mode = World->GetAuthGameMode<ADuckGameMode>();
	ADuckGameState* State = World->GetGameState<ADuckGameState>();
	const UDuckContentRegistry* Registry = UDuckContentRegistry::Get(World);
	if (!TestNotNull(TEXT("Game mode"), Mode) || !TestNotNull(TEXT("Game state"), State) ||
		!TestNotNull(TEXT("Content registry"), Registry))
	{
		return false;
	}

	const FString OutputDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DuckQA") / (TEXT("synergy-") + FGuid::NewGuid().ToString()));
	IFileManager::Get().MakeDirectory(*OutputDir, true);

	// Start a clean single-player run on Class 0 (Aegis, Melee) and suppress ambient spawns.
	Mode->StartSinglePlayerRun(0);
	if (Mode->ThreatDirector)
	{
		Mode->ThreatDirector->ClearAllNonBossEnemies();
		Mode->ThreatDirector->SetComponentTickEnabled(false);
	}
	State->BannerExpireServerTime = 0.0;

	ADuckPlayerController* PC = Cast<ADuckPlayerController>(World->GetFirstPlayerController());
	ADuckPlayerState* PS = PC ? PC->GetPlayerState<ADuckPlayerState>() : nullptr;
	ADuckPlayerCharacter* Hero = PC ? Cast<ADuckPlayerCharacter>(PC->GetPawn()) : nullptr;
	UDuckRelicComponent* Relics = PS ? PS->GetRelicComponent() : nullptr;
	UDuckAbilitySystemComponent* ASC = PS ? PS->GetDuckASC() : nullptr;
	if (!TestNotNull(TEXT("PlayerController"), PC) || !TestNotNull(TEXT("PlayerState"), PS) ||
		!TestNotNull(TEXT("Hero"), Hero) || !TestNotNull(TEXT("RelicComponent"), Relics) ||
		!TestNotNull(TEXT("ASC"), ASC))
	{
		return false;
	}

	auto AddById = [&](FName Id, int32 Count = 1)
	{
		UDuckRelicData* Data = FindRelic(Registry, Id);
		if (TestNotNull(FString::Printf(TEXT("Relic asset %s"), *Id.ToString()), Data))
		{
			Relics->AddRelic(Data, Count);
		}
	};

	// =========================================================================
	// 1. Pickup-Order Independence
	// =========================================================================
	{
		const TArray<FName> ComboIds = {
			TEXT("ExecutionerSeal"),
			TEXT("GaleFan"),
			TEXT("WindrunnerBell"),
			TEXT("VoltCoil"),
			TEXT("GlacialHeart"),
			TEXT("BriarMirror"),
			TEXT("IronKnuckle"),
			TEXT("SunfireLantern"),
			TEXT("AetherPrism")
		};

		Relics->ClearRelics();
		for (const FName& Id : ComboIds) AddById(Id, 1);
		const FDuckSynergyProfile Forward = Relics->GetSynergyProfile();

		Relics->ClearRelics();
		for (int32 i = ComboIds.Num() - 1; i >= 0; --i) AddById(ComboIds[i], 1);
		const FDuckSynergyProfile Reverse = Relics->GetSynergyProfile();

		TestEqual(TEXT("Order-independent WaveHitsRequired"), Reverse.WaveHitsRequired, Forward.WaveHitsRequired);
		TestEqual(TEXT("Order-independent WaveCount"), Reverse.WaveCount, Forward.WaveCount);
		TestTrue(TEXT("Order-independent WaveDamageScale"), FMath::IsNearlyEqual(Reverse.WaveDamageScale, Forward.WaveDamageScale, 0.0001f));
		TestEqual(TEXT("Order-independent DashCount"), Reverse.DashCount, Forward.DashCount);
		TestTrue(TEXT("Order-independent DashDamageScale"), FMath::IsNearlyEqual(Reverse.DashDamageScale, Forward.DashDamageScale, 0.0001f));
		TestEqual(TEXT("Order-independent OrbitalCount"), Reverse.OrbitalCount, Forward.OrbitalCount);
		TestTrue(TEXT("Order-independent OrbitalDamageScale"), FMath::IsNearlyEqual(Reverse.OrbitalDamageScale, Forward.OrbitalDamageScale, 0.0001f));

		TestEqual(TEXT("Order-independent PierceCount"), Reverse.PierceCount, Forward.PierceCount);
		TestEqual(TEXT("Order-independent BounceCount"), Reverse.BounceCount, Forward.BounceCount);
		TestEqual(TEXT("Order-independent SplitCount"), Reverse.SplitCount, Forward.SplitCount);
		TestTrue(TEXT("Order-independent HomingStrength"), FMath::IsNearlyEqual(Reverse.HomingStrength, Forward.HomingStrength, 0.0001f));
		TestTrue(TEXT("Order-independent SizeMultiplier"), FMath::IsNearlyEqual(Reverse.SizeMultiplier, Forward.SizeMultiplier, 0.0001f));
		TestTrue(TEXT("Order-independent SpeedMultiplier"), FMath::IsNearlyEqual(Reverse.SpeedMultiplier, Forward.SpeedMultiplier, 0.0001f));

		TestTrue(TEXT("Order-independent BlastRadius"), FMath::IsNearlyEqual(Reverse.BlastRadius, Forward.BlastRadius, 0.0001f));
		TestTrue(TEXT("Order-independent ChillDuration"), FMath::IsNearlyEqual(Reverse.ChillDuration, Forward.ChillDuration, 0.0001f));
		TestTrue(TEXT("Order-independent ReactionDamageBonus"), FMath::IsNearlyEqual(Reverse.ReactionDamageBonus, Forward.ReactionDamageBonus, 0.0001f));
		TestEqual(TEXT("Order-independent ElementFlags"), static_cast<int32>(Reverse.ElementFlags), static_cast<int32>(Forward.ElementFlags));

		TestEqual(TEXT("Order-independent bHasWaveTrigger"), Reverse.bHasWaveTrigger, Forward.bHasWaveTrigger);
		TestEqual(TEXT("Order-independent bHasDashTrigger"), Reverse.bHasDashTrigger, Forward.bHasDashTrigger);
		TestEqual(TEXT("Order-independent bHasOrbitalTrigger"), Reverse.bHasOrbitalTrigger, Forward.bHasOrbitalTrigger);
		TestEqual(TEXT("Order-independent bHasBackstabTrigger"), Reverse.bHasBackstabTrigger, Forward.bHasBackstabTrigger);
		TestEqual(TEXT("Order-independent bHasAerialTrigger"), Reverse.bHasAerialTrigger, Forward.bHasAerialTrigger);
		TestEqual(TEXT("Order-independent bHasCritTrigger"), Reverse.bHasCritTrigger, Forward.bHasCritTrigger);
		TestEqual(TEXT("Order-independent bHasKillSparkTrigger"), Reverse.bHasKillSparkTrigger, Forward.bHasKillSparkTrigger);
		TestEqual(TEXT("Order-independent bHasBarrierShardTrigger"), Reverse.bHasBarrierShardTrigger, Forward.bHasBarrierShardTrigger);
		TestEqual(TEXT("Order-independent bHasLandingWaveTrigger"), Reverse.bHasLandingWaveTrigger, Forward.bHasLandingWaveTrigger);

		TestEqual(TEXT("Order-independent HasAnyTrigger"), Reverse.HasAnyTrigger(), Forward.HasAnyTrigger());
		TestEqual(TEXT("Order-independent HasAnyModifier"), Reverse.HasAnyModifier(), Forward.HasAnyModifier());
		TestEqual(TEXT("Order-independent LeavesElementalTrail"), Reverse.LeavesElementalTrail(), Forward.LeavesElementalTrail());
		TestTrue(TEXT("Order-independent DominantElementTag"), Reverse.GetDominantElementTag() == Forward.GetDominantElementTag());
		TestTrue(TEXT("Order-independent DominantColor"), Reverse.GetDominantColor().Equals(Forward.GetDominantColor(), 0.001f));
		TestTrue(TEXT("Full combo activates triggers, modifiers & trails"), Forward.HasAnyTrigger() && Forward.HasAnyModifier() && Forward.LeavesElementalTrail());

		Relics->ClearRelics();
	}

	// =========================================================================
	// 2. Stacking Evolution (ExecutionerSeal, IronKnuckle, AetherPrism)
	// =========================================================================
	{
		// ExecutionerSeal: 1 -> 2 -> 3 -> 5 -> 6 (cap at 5)
		Relics->ClearRelics();
		AddById(TEXT("ExecutionerSeal"), 1);
		TestEqual(TEXT("ExecutionerSeal x1 WaveCount"), Relics->GetSynergyProfile().WaveCount, 1);
		AddById(TEXT("ExecutionerSeal"), 1);
		TestEqual(TEXT("ExecutionerSeal x2 WaveCount"), Relics->GetSynergyProfile().WaveCount, 2);
		AddById(TEXT("ExecutionerSeal"), 1);
		TestEqual(TEXT("ExecutionerSeal x3 WaveCount"), Relics->GetSynergyProfile().WaveCount, 3);
		AddById(TEXT("ExecutionerSeal"), 2);
		TestEqual(TEXT("ExecutionerSeal x5 WaveCount"), Relics->GetSynergyProfile().WaveCount, 5);
		AddById(TEXT("ExecutionerSeal"), 1);
		TestEqual(TEXT("ExecutionerSeal x6 caps WaveCount at 5"), Relics->GetSynergyProfile().WaveCount, 5);

		// IronKnuckle: 180 -> 225 -> 270 -> 360 -> 450 cap
		Relics->ClearRelics();
		AddById(TEXT("IronKnuckle"), 1);
		TestEqual(TEXT("IronKnuckle x1 BlastRadius"), Relics->GetSynergyProfile().BlastRadius, 180.f);
		AddById(TEXT("IronKnuckle"), 1);
		TestEqual(TEXT("IronKnuckle x2 BlastRadius"), Relics->GetSynergyProfile().BlastRadius, 225.f);
		AddById(TEXT("IronKnuckle"), 1);
		TestEqual(TEXT("IronKnuckle x3 BlastRadius"), Relics->GetSynergyProfile().BlastRadius, 270.f);
		AddById(TEXT("IronKnuckle"), 2);
		TestEqual(TEXT("IronKnuckle x5 BlastRadius"), Relics->GetSynergyProfile().BlastRadius, 360.f);
		AddById(TEXT("IronKnuckle"), 2);
		TestEqual(TEXT("IronKnuckle x7 caps BlastRadius at 450cm"), Relics->GetSynergyProfile().BlastRadius, 450.f);
		AddById(TEXT("IronKnuckle"), 1);
		TestEqual(TEXT("IronKnuckle x8 stays capped at 450cm"), Relics->GetSynergyProfile().BlastRadius, 450.f);

		// AetherPrism (Legendary): 2 -> 3 -> 4 -> 5 -> 5 (cap at 5) + replicated hero orbital count sync
		Relics->ClearRelics();
		for (int32 Step = 1; Step <= 5; ++Step)
		{
			AddById(TEXT("AetherPrism"), 1);
			const int32 Expected = FMath::Min(Step + 1, 5);
			TestEqual(FString::Printf(TEXT("AetherPrism x%d OrbitalCount"), Step), Relics->GetSynergyProfile().OrbitalCount, Expected);
			TestEqual(FString::Printf(TEXT("AetherPrism x%d ReadyOrbitalCount"), Step), Relics->GetReadyOrbitalCount(), Expected);
			TestEqual(FString::Printf(TEXT("AetherPrism x%d Hero ReplicatedOrbitalCount"), Step), Hero->GetReplicatedOrbitalCount(), Expected);
		}
		Relics->ClearRelics();
		TestEqual(TEXT("ClearRelics resets Hero ReplicatedOrbitalCount"), Hero->GetReplicatedOrbitalCount(), 0);

		// Refined matrix synergy profile checks (SoulChalice, HourglassPearl, CrimsonFang, RiptideComb, GlassCrown, FoxMask)
		AddById(TEXT("SoulChalice"), 1);
		{
			const FDuckSynergyProfile P = Relics->GetSynergyProfile();
			TestEqual(TEXT("SoulChalice x1 OrbitalCount"), P.OrbitalCount, 2);
			TestEqual(TEXT("SoulChalice x1 Frost element"), static_cast<int32>(P.ElementFlags), static_cast<int32>(DuckSynergyElement::Frost));
			TestEqual(TEXT("SoulChalice x1 ReadyOrbitalCount"), Relics->GetReadyOrbitalCount(), 2);
			TestEqual(TEXT("SoulChalice x1 Hero ReplicatedOrbitalCount"), Hero->GetReplicatedOrbitalCount(), 2);
		}
		AddById(TEXT("SoulChalice"), 3);
		TestEqual(TEXT("SoulChalice x4 caps OrbitalCount at 5"), Relics->GetSynergyProfile().OrbitalCount, 5);
		Relics->ClearRelics();

		AddById(TEXT("HourglassPearl"), 1);
		{
			const FDuckSynergyProfile P = Relics->GetSynergyProfile();
			TestEqual(TEXT("HourglassPearl x1 WaveCount"), P.WaveCount, 2);
			TestEqual(TEXT("HourglassPearl x1 Frost element"), static_cast<int32>(P.ElementFlags), static_cast<int32>(DuckSynergyElement::Frost));
		}
		AddById(TEXT("HourglassPearl"), 2);
		TestEqual(TEXT("HourglassPearl x3 WaveCount (2 + 2*0.5)"), Relics->GetSynergyProfile().WaveCount, 3);
		Relics->ClearRelics();

		AddById(TEXT("CrimsonFang"), 1);
		TestEqual(TEXT("CrimsonFang has no elemental Synergy flag"), static_cast<int32>(Relics->GetSynergyProfile().ElementFlags), static_cast<int32>(DuckSynergyElement::None));
		Relics->ClearRelics();

		AddById(TEXT("RiptideComb"), 1);
		{
			const FDuckSynergyProfile P = Relics->GetSynergyProfile();
			TestEqual(TEXT("RiptideComb x1 Frost element"), static_cast<int32>(P.ElementFlags), static_cast<int32>(DuckSynergyElement::Frost));
			TestEqual(TEXT("RiptideComb has no DashCount"), P.DashCount, 0);
			TestFalse(TEXT("RiptideComb has no Dash trigger"), P.bHasDashTrigger);
			TestTrue(TEXT("RiptideComb adds no extra Chill duration"), FMath::IsNearlyZero(P.ChillDuration));
		}
		Relics->ClearRelics();

		AddById(TEXT("GlassCrown"), 1);
		{
			const FDuckSynergyProfile P = Relics->GetSynergyProfile();
			TestEqual(TEXT("GlassCrown x1 SplitCount"), P.SplitCount, 1);
			TestTrue(TEXT("GlassCrown adds no SizeMultiplier"), FMath::IsNearlyEqual(P.SizeMultiplier, 1.f, 0.0001f));
		}
		Relics->ClearRelics();

		AddById(TEXT("FoxMask"), 2);
		TestEqual(TEXT("FoxMask x2 PierceCount (1 + 1)"), Relics->GetSynergyProfile().PierceCount, 2);
		Relics->ClearRelics();
		TestEqual(TEXT("ClearRelics after matrix checks resets Hero ReplicatedOrbitalCount"), Hero->GetReplicatedOrbitalCount(), 0);
	}

	TWeakObjectPtr<ADuckGameState> WeakState(State);

	auto QueueCapture = [this, OutputDir](const FString& FileName, float DelaySeconds)
	{
		const FString ShotPath = OutputDir / FileName;
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([ShotPath]()
		{
			FScreenshotRequest::RequestScreenshot(ShotPath, false, false);
		}, DelaySeconds));
		ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([ShotPath]()
		{
			return IFileManager::Get().FileSize(*ShotPath) > 0;
		}, [this, ShotPath]()
		{
			AddError(TEXT("Missing synergy screenshot: ") + ShotPath);
			return true;
		}, 10.f));
	};

	// =========================================================================
	// A single modifier-only attack must reach a real target beyond the melee overlap.
	auto Target = MakeShared<TWeakObjectPtr<ADuckEnemyCharacter>>();
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, Target]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!TestNotNull(TEXT("Melee test world"), Game)) return;
		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
		auto* Pawn = Controller ? Cast<ADuckPlayerCharacter>(Controller->GetPawn()) : nullptr;
		auto* RelicComp = PlayerState ? PlayerState->GetRelicComponent() : nullptr;
		auto* DuckASC = PlayerState ? PlayerState->GetDuckASC() : nullptr;
		const auto* Reg = UDuckContentRegistry::Get(Game);
		if (!Controller || !PlayerState || !Pawn || !RelicComp || !DuckASC || !Reg) return;

		ClearProjectiles(Game);
		ClearEnemies(Game);
		RelicComp->ClearRelics();
		for (FName Key : {FName(TEXT("GlacialHeart")), FName(TEXT("VoltCoil"))})
		{
			if (auto* Data = FindRelic(Reg, Key)) RelicComp->AddRelic(Data, 1);
		}
		const FVector Aim = Pawn->GetActorForwardVector().GetSafeNormal2D();
		Controller->SetControlRotation(Aim.Rotation());
		*Target = SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Aim * 600.f);
		DuckASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::Cooldown_Primary));
		DuckASC->AbilityInputTagPressed(DuckTags::Ability_Primary);
		DuckASC->AbilityInputTagReleased(DuckTags::Ability_Primary);
		const auto Shots = CollectFriendlyProjectiles(Game);
		TestEqual(TEXT("One short wave without wave trigger"), Shots.Num(), 1);
		for (auto* Shot : Shots)
		{
			TestTrue(TEXT("Wave velocity follows aim after deferred spawn"),
				FVector::DotProduct(Shot->MovementComp->Velocity.GetSafeNormal(), Aim) > 0.99);
		}
	}, 0.25f));
	QueueCapture(TEXT("first-swing.png"), 0.12f);
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, Target]()
	{
		TestTrue(TEXT("First swing damages a target six metres away"),
			Target->IsValid() && Target->Get()->GetDuckAttributeSet()->GetHealth() < 5000.f);
	}, 0.40f));
	QueueCapture(TEXT("first-impact.png"), 0.01f);

	// 3A. Melee Character Identity (Aegis, Class 0) + melee-frost-wave.png
	// =========================================================================
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game) return;
		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
		auto* Pawn = Controller ? Cast<ADuckPlayerCharacter>(Controller->GetPawn()) : nullptr;
		auto* RelicComp = PlayerState ? PlayerState->GetRelicComponent() : nullptr;
		auto* DuckASC = PlayerState ? PlayerState->GetDuckASC() : nullptr;
		const auto* Reg = UDuckContentRegistry::Get(Game);
		if (!Controller || !PlayerState || !Pawn || !RelicComp || !DuckASC || !Reg) return;

		ClearProjectiles(Game);
		ClearEnemies(Game);
		RelicComp->ClearRelics();
		for (const TPair<FName, int32>& Pair : TArray<TPair<FName, int32>>{
			{TEXT("ExecutionerSeal"), 2}, {TEXT("GlacialHeart"), 1}, {TEXT("BriarMirror"), 1}, {TEXT("IronKnuckle"), 1}})
		{
			if (UDuckRelicData* Data = FindRelic(Reg, Pair.Key)) RelicComp->AddRelic(Data, Pair.Value);
		}

		const FVector Forward = Pawn->GetActorForwardVector().GetSafeNormal2D();
		Controller->SetControlRotation(FRotator(-8.f, Forward.Rotation().Yaw, 0.f));
		SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Forward * 700.f, 5000.f);
		SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Forward * 950.f + Pawn->GetActorRightVector() * 140.f, 5000.f);

		// Fire 3 real melee primary swings on Aegis
		for (int32 Swing = 0; Swing < 3; ++Swing)
		{
			DuckASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::Cooldown_Primary));
			DuckASC->AbilityInputTagPressed(DuckTags::Ability_Primary);
			DuckASC->AbilityInputTagReleased(DuckTags::Ability_Primary);
		}

		const TArray<ADuckProjectile*> Waves = CollectFriendlyProjectiles(Game);
		TestTrue(TEXT("Aegis 3rd melee swing unleashes Frost Crescent Waves"), Waves.Num() >= 2);
		for (const ADuckProjectile* Wave : Waves)
		{
			TestTrue(TEXT("Melee synergy wave uses CrescentWave style"), Wave->VisualStyle == EDuckProjectileStyle::CrescentWave);
			TestTrue(TEXT("Melee synergy wave carries Frost element"), (Wave->ReplicatedElementFlags & DuckSynergyElement::Frost) != 0);
			TestTrue(TEXT("Melee synergy wave inherits BriarMirror SplitCount >= 2"), Wave->SplitCount >= 2);
			TestTrue(TEXT("Melee synergy wave inherits IronKnuckle BlastRadius >= 180"), Wave->ExplosionRadius >= 180.f);
			TestEqual(TEXT("Melee synergy wave enforces ProcCoefficient == 0 (no infinite loop)"), Wave->ProcCoefficient, 0.f);
		}
	}, 0.25f));
	QueueCapture(TEXT("melee-frost-wave.png"), 0.08f);

	// =========================================================================
	// 3B. Ranged Character Identity (Strider, Class 1) + ranged-lightning-fire.png
	// =========================================================================
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game) return;
		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		if (!Controller) return;
		ClearProjectiles(Game);
		ClearEnemies(Game);
		Controller->ServerSelectClassByIndex(1); // Strider (Ranged)
	}, 0.1f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game) return;
		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
		auto* Pawn = Controller ? Cast<ADuckPlayerCharacter>(Controller->GetPawn()) : nullptr;
		auto* RelicComp = PlayerState ? PlayerState->GetRelicComponent() : nullptr;
		auto* DuckASC = PlayerState ? PlayerState->GetDuckASC() : nullptr;
		const auto* Reg = UDuckContentRegistry::Get(Game);
		if (!Controller || !PlayerState || !Pawn || !RelicComp || !DuckASC || !Reg) return;

		TestTrue(TEXT("Switched to Strider (Class 1)"), PlayerState->GetSelectedClass() && PlayerState->GetSelectedClass()->ClassId == TEXT("Strider"));
		ClearProjectiles(Game);
		ClearEnemies(Game);
		RelicComp->ClearRelics();
		for (const FName& Id : {FName(TEXT("GaleFan")), FName(TEXT("WindrunnerBell")), FName(TEXT("VoltCoil")), FName(TEXT("SunfireLantern")), FName(TEXT("BriarMirror"))})
		{
			if (UDuckRelicData* Data = FindRelic(Reg, Id)) RelicComp->AddRelic(Data, 1);
		}

		const FVector Forward = Pawn->GetActorForwardVector().GetSafeNormal2D();
		Controller->SetControlRotation(FRotator(-6.f, Forward.Rotation().Yaw, 0.f));
		SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Forward * 760.f, 5000.f);
		SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Forward * 1020.f - Pawn->GetActorRightVector() * 140.f, 5000.f);

		// Fire Strider primary ranged shot
		DuckASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::Cooldown_Primary));
		DuckASC->AbilityInputTagPressed(DuckTags::Ability_Primary);
		DuckASC->AbilityInputTagReleased(DuckTags::Ability_Primary);

		const uint8 ExpectedElements = DuckSynergyElement::Fire | DuckSynergyElement::Lightning;
		const TArray<ADuckProjectile*> PrimaryShots = CollectFriendlyProjectiles(Game);
		TestTrue(TEXT("Strider primary fires ranged projectile(s)"), PrimaryShots.Num() >= 1);
		for (const ADuckProjectile* Shot : PrimaryShots)
		{
			TestTrue(TEXT("Ranged primary inherits Pierce >= 1"), Shot->RemainingPierces >= 1);
			TestTrue(TEXT("Ranged primary inherits Bounce >= 1"), Shot->RemainingBounces >= 1);
			TestTrue(TEXT("Ranged primary inherits Split >= 2"), Shot->SplitCount >= 2);
			TestEqual(TEXT("Ranged primary inherits Fire|Lightning elements"),
				static_cast<int32>(Shot->ReplicatedElementFlags & ExpectedElements), static_cast<int32>(ExpectedElements));
		}

		// Dash triggers piercing Gale Fan Crescent Waves with Windrunner Bell Pierce
		Pawn->LastDashDirection = Forward;
		FGameplayEventData DodgeEvent;
		DodgeEvent.EventTag = DuckTags::Event_Combat_OnDodge;
		DodgeEvent.Instigator = Pawn;
		DodgeEvent.Target = Pawn;
		DuckASC->HandleGameplayEvent(DodgeEvent.EventTag, &DodgeEvent);

		int32 DashWaveCount = 0;
		for (const ADuckProjectile* Proj : CollectFriendlyProjectiles(Game))
		{
			if (Proj->VisualStyle == EDuckProjectileStyle::CrescentWave)
			{
				++DashWaveCount;
				TestTrue(TEXT("Dash wave inherits Pierce >= 1"), Proj->RemainingPierces >= 1);
				TestTrue(TEXT("Dash wave inherits Bounce >= 1"), Proj->RemainingBounces >= 1);
				TestTrue(TEXT("Dash wave inherits Split >= 2"), Proj->SplitCount >= 2);
				TestEqual(TEXT("Dash wave carries Fire|Lightning"),
					static_cast<int32>(Proj->ReplicatedElementFlags & ExpectedElements), static_cast<int32>(ExpectedElements));
				TestEqual(TEXT("Dash wave enforces ProcCoefficient == 0"), Proj->ProcCoefficient, 0.f);
			}
		}
		TestTrue(TEXT("Strider dash spawns piercing Gale Fan Crescent Waves"), DashWaveCount >= 2);
	}, 0.25f));
	QueueCapture(TEXT("ranged-lightning-fire.png"), 0.08f);

	// =========================================================================
	// 4. Orbitals + Cross-Elemental Reactions (Thermal Shatter, Superconduct, Overload)
	// =========================================================================
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game) return;
		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
		auto* Pawn = Controller ? Cast<ADuckPlayerCharacter>(Controller->GetPawn()) : nullptr;
		auto* RelicComp = PlayerState ? PlayerState->GetRelicComponent() : nullptr;
		auto* DuckASC = PlayerState ? PlayerState->GetDuckASC() : nullptr;
		const auto* Reg = UDuckContentRegistry::Get(Game);
		if (!Controller || !PlayerState || !Pawn || !RelicComp || !DuckASC || !Reg) return;

		ClearProjectiles(Game);
		ClearEnemies(Game);
		RelicComp->ClearRelics();

		if (UDuckRelicData* Prism = FindRelic(Reg, TEXT("AetherPrism"))) RelicComp->AddRelic(Prism, 2);
		if (UDuckRelicData* Frost = FindRelic(Reg, TEXT("GlacialHeart"))) RelicComp->AddRelic(Frost, 1);
		if (UDuckRelicData* Fire = FindRelic(Reg, TEXT("SunfireLantern"))) RelicComp->AddRelic(Fire, 1);

		TestEqual(TEXT("2x AetherPrism readies 3 orbitals"), RelicComp->GetReadyOrbitalCount(), 3);
		TestEqual(TEXT("Hero replicates 3 ready orbitals"), Pawn->GetReplicatedOrbitalCount(), 3);

		const FVector Forward = Pawn->GetActorForwardVector().GetSafeNormal2D();
		const FVector BaseLoc = Pawn->GetActorLocation();
		ADuckEnemyCharacter* ShatterPrimary = SpawnDummyEnemy(Game, Reg, BaseLoc + Forward * 460.f, 5000.f);
		ADuckEnemyCharacter* ShatterNeighbor = SpawnDummyEnemy(Game, Reg, BaseLoc + Forward * 580.f, 5000.f);
		ADuckEnemyCharacter* ConductPrimary = SpawnDummyEnemy(Game, Reg, BaseLoc + Forward * 1250.f, 5000.f);
		ADuckEnemyCharacter* ConductNeighbor = SpawnDummyEnemy(Game, Reg, BaseLoc + Forward * 1420.f, 5000.f);
		ADuckEnemyCharacter* OverloadTarget = SpawnDummyEnemy(Game, Reg, BaseLoc + Forward * 2100.f, 5000.f);
		if (!TestNotNull(TEXT("ShatterPrimary"), ShatterPrimary) || !TestNotNull(TEXT("ShatterNeighbor"), ShatterNeighbor) ||
			!TestNotNull(TEXT("ConductPrimary"), ConductPrimary) || !TestNotNull(TEXT("ConductNeighbor"), ConductNeighbor) ||
			!TestNotNull(TEXT("OverloadTarget"), OverloadTarget))
		{
			return;
		}

		// Launch all 3 ready orbiting Aether Prisms
		const bool bLaunched = RelicComp->TryLaunchReadyOrbitals(BaseLoc + FVector(0.f, 0.f, 45.f), Forward, ShatterPrimary);
		TestTrue(TEXT("TryLaunchReadyOrbitals succeeds"), bLaunched);
		TestEqual(TEXT("Orbitals consumed on launch"), RelicComp->GetReadyOrbitalCount(), 0);
		TestEqual(TEXT("Hero replicated orbitals updated to 0"), Pawn->GetReplicatedOrbitalCount(), 0);

		const TArray<ADuckProjectile*> Orbs = CollectFriendlyProjectiles(Game);
		TestEqual(TEXT("3 PrismOrb projectiles spawned"), Orbs.Num(), 3);
		const uint8 ExpectedOrbElements = DuckSynergyElement::Frost | DuckSynergyElement::Fire | DuckSynergyElement::Arcane;
		for (const ADuckProjectile* Orb : Orbs)
		{
			TestTrue(TEXT("Orbital projectile uses PrismOrb style"), Orb->VisualStyle == EDuckProjectileStyle::PrismOrb);
			TestEqual(TEXT("Orbital projectile carries Frost|Fire|Arcane"),
				static_cast<int32>(Orb->ReplicatedElementFlags & ExpectedOrbElements), static_cast<int32>(ExpectedOrbElements));
			TestEqual(TEXT("Orbital projectile enforces ProcCoefficient == 0"), Orb->ProcCoefficient, 0.f);
		}
		ClearProjectiles(Game);

		const float BaseAP = PlayerState->GetDuckAttributeSet() ? PlayerState->GetDuckAttributeSet()->GetAttackPower() : 25.f;

		// Reaction A: Frost + Fire -> Thermal Shatter
		ShatterPrimary->ApplyElementalSynergy(Pawn, DuckASC, DuckSynergyElement::Frost, BaseAP, 1.5f, 0.f);
		TestTrue(TEXT("Frost primes State_Chilled"), ShatterPrimary->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		const float ShatterHP0 = ShatterPrimary->GetDuckAttributeSet()->GetHealth();
		const float ShatterHP1 = ShatterNeighbor->GetDuckAttributeSet()->GetHealth();

		ShatterPrimary->ApplyElementalSynergy(Pawn, DuckASC, DuckSynergyElement::Fire, BaseAP, 1.5f, 0.25f);
		TestFalse(TEXT("Thermal Shatter consumes State_Chilled"), ShatterPrimary->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		TestFalse(TEXT("Thermal Shatter consumes State_Scorched"), ShatterPrimary->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Scorched));
		TestTrue(TEXT("Thermal Shatter damages primary target"), ShatterPrimary->GetDuckAttributeSet()->GetHealth() < ShatterHP0);
		TestTrue(TEXT("Thermal Shatter splashes nearby target"), ShatterNeighbor->GetDuckAttributeSet()->GetHealth() < ShatterHP1);

		const TArray<ADuckProjectile*> Shrapnel = CollectFriendlyProjectiles(Game);
		TestEqual(TEXT("Thermal Shatter spawns 3 Gen-2 Crystal Shards"), Shrapnel.Num(), 3);
		for (const ADuckProjectile* Shard : Shrapnel)
		{
			TestTrue(TEXT("Thermal Shatter shrapnel uses CrystalShard style"), Shard->VisualStyle == EDuckProjectileStyle::CrystalShard);
			TestEqual(TEXT("Thermal Shatter shrapnel is Gen-2 (max cap)"), static_cast<int32>(Shard->SynergyGeneration), 2);
			TestEqual(TEXT("Gen-2 shrapnel cannot split again (no infinite recursion)"), Shard->SplitCount, 0);
			TestEqual(TEXT("Gen-2 shrapnel enforces ProcCoefficient == 0"), Shard->ProcCoefficient, 0.f);
		}
		ClearProjectiles(Game);

		// Reaction B: Frost + Lightning -> Superconduct
		ConductPrimary->ApplyElementalSynergy(Pawn, DuckASC, DuckSynergyElement::Frost, BaseAP, 1.5f, 0.f);
		TestTrue(TEXT("Superconduct Frost primer applied"), ConductPrimary->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		const float ConductHP0 = ConductPrimary->GetDuckAttributeSet()->GetHealth();
		const float ConductHP1 = ConductNeighbor->GetDuckAttributeSet()->GetHealth();
		ConductPrimary->ApplyElementalSynergy(Pawn, DuckASC, DuckSynergyElement::Lightning, BaseAP, 1.5f, 0.25f);
		TestTrue(TEXT("Superconduct damages primary target"), ConductPrimary->GetDuckAttributeSet()->GetHealth() < ConductHP0);
		TestTrue(TEXT("Superconduct arcs to nearby target"), ConductNeighbor->GetDuckAttributeSet()->GetHealth() < ConductHP1);
		TestTrue(TEXT("Superconduct stuns primary target"), ConductPrimary->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Stunned));
		TestTrue(TEXT("Superconduct stuns chained neighbor"), ConductNeighbor->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Stunned));

		// Reaction C: Fire + Lightning -> Overload
		OverloadTarget->ApplyElementalSynergy(Pawn, DuckASC, DuckSynergyElement::Fire, BaseAP, 0.f, 0.f);
		TestTrue(TEXT("Overload Fire primer applies State_Scorched"), OverloadTarget->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Scorched));
		const float OverloadHP = OverloadTarget->GetDuckAttributeSet()->GetHealth();
		OverloadTarget->ApplyElementalSynergy(Pawn, DuckASC, DuckSynergyElement::Lightning, BaseAP, 0.f, 0.25f);
		TestTrue(TEXT("Overload blasts target"), OverloadTarget->GetDuckAttributeSet()->GetHealth() < OverloadHP);
		TestFalse(TEXT("Overload consumes State_Scorched"), OverloadTarget->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Scorched));
		TestFalse(TEXT("Overload consumes State_Charged"), OverloadTarget->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Charged));

		ClearProjectiles(Game);
		ClearEnemies(Game);
	}, 0.1f));

	// 4B. 3-Element Reaction Rotation (Frost | Fire | Lightning cycles Shatter -> Superconduct -> Overload)
	{
		struct FTriElementRotationState
		{
			TWeakObjectPtr<ADuckEnemyCharacter> Target;
			double NextHitTime = 0.0;
			bool bSawShatter = false;
			bool bSawSuperconduct = false;
			bool bSawOverload = false;
		};
		TSharedRef<FTriElementRotationState> RotationState = MakeShared<FTriElementRotationState>();

		auto FireTriElementStep = [this, WeakState, RotationState](int32 StepIndex)
		{
			UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
			if (!Game) return;
			auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
			auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
			auto* Pawn = Controller ? Cast<ADuckPlayerCharacter>(Controller->GetPawn()) : nullptr;
			auto* RelicComp = PlayerState ? PlayerState->GetRelicComponent() : nullptr;
			auto* DuckASC = PlayerState ? PlayerState->GetDuckASC() : nullptr;
			const auto* Reg = UDuckContentRegistry::Get(Game);
			if (!Controller || !PlayerState || !Pawn || !RelicComp || !DuckASC || !Reg) return;

			if (StepIndex == 0)
			{
				ClearProjectiles(Game);
				ClearEnemies(Game);
				RelicComp->ClearRelics();
				const FVector Forward = Pawn->GetActorForwardVector().GetSafeNormal2D();
				RotationState->Target = SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Forward * 900.f, 10000.f);
			}

			ADuckEnemyCharacter* Target = RotationState->Target.Get();
			if (!TestNotNull(FString::Printf(TEXT("3-element rotation target step %d"), StepIndex + 1), Target) ||
				!TestFalse(FString::Printf(TEXT("3-element rotation target alive step %d"), StepIndex + 1), Target->IsDead()))
			{
				return;
			}

			ClearProjectiles(Game);
			const float BaseAP = PlayerState->GetDuckAttributeSet() ? PlayerState->GetDuckAttributeSet()->GetAttackPower() : 25.f;
			const float HPBefore = Target->GetDuckAttributeSet()->GetHealth();
			const uint8 AllThree = DuckSynergyElement::Frost | DuckSynergyElement::Fire | DuckSynergyElement::Lightning;

			RotationState->NextHitTime = Game->GetTimeSeconds() + 0.75;
			Target->ApplyElementalSynergy(Pawn, DuckASC, AllThree, BaseAP, 1.5f, 0.25f);

			const float HPAfter = Target->GetDuckAttributeSet()->GetHealth();
			TestTrue(FString::Printf(TEXT("3-element hit %d deals reaction damage"), StepIndex + 1), HPAfter < HPBefore);

			UDuckAbilitySystemComponent* TargetASC = Target->GetDuckASC();
			const bool bChilled = TargetASC && TargetASC->HasMatchingGameplayTag(DuckTags::State_Chilled);
			const bool bScorched = TargetASC && TargetASC->HasMatchingGameplayTag(DuckTags::State_Scorched);
			const bool bCharged = TargetASC && TargetASC->HasMatchingGameplayTag(DuckTags::State_Charged);
			const bool bStunned = TargetASC && TargetASC->HasMatchingGameplayTag(DuckTags::State_Stunned);
			const int32 ShardsSpawned = CollectFriendlyProjectiles(Game).Num();

			if (ShardsSpawned >= 3 && !bChilled && !bScorched)
			{
				RotationState->bSawShatter = true;
			}
			else if (bStunned && !bChilled && !bCharged)
			{
				RotationState->bSawSuperconduct = true;
			}
			else if (!bScorched && !bCharged && bChilled && !bStunned && ShardsSpawned == 0)
			{
				RotationState->bSawOverload = true;
			}

			ClearProjectiles(Game);
			if (StepIndex == 2)
			{
				TestTrue(TEXT("3-element rotation triggered Thermal Shatter"), RotationState->bSawShatter);
				TestTrue(TEXT("3-element rotation triggered Superconduct"), RotationState->bSawSuperconduct);
				TestTrue(TEXT("3-element rotation triggered Overload"), RotationState->bSawOverload);
				ClearEnemies(Game);
			}
		};

		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([FireTriElementStep]() { FireTriElementStep(0); }, 0.05f));
		// Reaction cooldown and stun both run on the world clock, including during hit stop.
		for (int32 Step = 1; Step <= 2; ++Step)
		{
			ADD_LATENT_AUTOMATION_COMMAND(FUntilCommand([WeakState, RotationState, FireTriElementStep, Step]()
			{
				if (!WeakState.IsValid() || WeakState->GetWorld()->GetTimeSeconds() < RotationState->NextHitTime) return false;
				FireTriElementStep(Step);
				return true;
			}, [this]()
			{
				AddError(TEXT("Timed out waiting for reaction cooldown"));
				return true;
			}, 5.f));
		}
	}

	// =========================================================================
	// 5. Sandbox Synergy UI & Tab Inventory Synergy UI Captures
	// =========================================================================
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game) return;
		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		if (!Controller) return;
		Controller->ServerReturnToMainMenu();
		Controller->OpenCharacterSelect();
		Controller->EmbarkSandbox();
	}, 0.15f));
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game) return;
		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
		auto* RelicComp = PlayerState ? PlayerState->GetRelicComponent() : nullptr;
		const auto* Reg = UDuckContentRegistry::Get(Game);
		if (!Controller || !RelicComp || !Reg) return;

		TestTrue(TEXT("Entered Sandbox with panel open"), Controller->IsSandbox() && Controller->bSandboxPanelOpen);
		Controller->ClearSandboxRelics();

		const TArray<TPair<FName, int32>> ShowcaseCombo = {
			{TEXT("ExecutionerSeal"), 3},
			{TEXT("AetherPrism"), 2},
			{TEXT("GaleFan"), 1},
			{TEXT("GlacialHeart"), 2},
			{TEXT("VoltCoil"), 2},
			{TEXT("BriarMirror"), 2},
			{TEXT("IronKnuckle"), 1},
			{TEXT("SunfireLantern"), 1},
			{TEXT("WindrunnerBell"), 1}
		};
		for (const auto& Entry : ShowcaseCombo)
		{
			if (UDuckRelicData* Data = FindRelic(Reg, Entry.Key))
			{
				for (int32 n = 0; n < Entry.Value; ++n)
				{
					Controller->AdjustSandboxRelic(Data, 1);
				}
			}
		}

		const FDuckSynergyProfile Profile = RelicComp->GetSynergyProfile();
		TestEqual(TEXT("Sandbox showcase holds 15 relics"), RelicComp->GetTotalRelicCount(), 15);
		TestTrue(TEXT("Sandbox showcase activates full weave"), Profile.HasAnyTrigger() && Profile.HasAnyModifier() && Profile.LeavesElementalTrail());
		TestEqual(TEXT("Sandbox showcase has all 4 elemental flags"), static_cast<int32>(Profile.ElementFlags),
			static_cast<int32>(DuckSynergyElement::Fire | DuckSynergyElement::Frost | DuckSynergyElement::Lightning | DuckSynergyElement::Arcane));
	}, 0.25f));
	QueueCapture(TEXT("sandbox-synergy.png"), 0.3f);

	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game) return;
		auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController());
		if (!Controller) return;
		if (Controller->bSandboxPanelOpen)
		{
			Controller->ToggleSandboxPanel();
		}
		Controller->bShowInventoryOverlay = true;
	}, 0.1f));
	QueueCapture(TEXT("inventory-synergy.png"), 0.3f);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([WeakState]()
	{
		UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
		if (!Game) return true;
		if (auto* Controller = Cast<ADuckPlayerController>(Game->GetFirstPlayerController()))
		{
			Controller->bShowInventoryOverlay = false;
		}
		return true;
	}));

	return true;
}

#endif
