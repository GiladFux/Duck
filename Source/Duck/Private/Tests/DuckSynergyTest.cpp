#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Character/DuckCharacterClassData.h"
#include "Character/DuckPlayerCharacter.h"
#include "Combat/DuckProjectile.h"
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
#include "Items/DuckInventoryComponent.h"
#include "Items/DuckItemData.h"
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
			TEXT("AetherPrism"),
			TEXT("EchoArmory")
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
		TestTrue(TEXT("Order-independent WeaponShotScale"), Forward.WeaponShotScale > 0.f && FMath::IsNearlyEqual(Reverse.WeaponShotScale, Forward.WeaponShotScale, 0.0001f));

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
		TestTrue(TEXT("Full combo activates triggers and modifiers"), Forward.HasAnyTrigger() && Forward.HasAnyModifier());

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
		}
		AddById(TEXT("HourglassPearl"), 2);
		TestEqual(TEXT("HourglassPearl x3 WaveCount (2 + 2*0.5)"), Relics->GetSynergyProfile().WaveCount, 3);
		Relics->ClearRelics();

		AddById(TEXT("EchoArmory"), 1);
		TestEqual(TEXT("EchoArmory x1 WeaponShotScale"), Relics->GetSynergyProfile().WeaponShotScale, 1.f);
		TestFalse(TEXT("EchoArmory is not a projectile modifier"), Relics->GetSynergyProfile().HasAnyModifier());
		AddById(TEXT("EchoArmory"), 2);
		TestEqual(TEXT("EchoArmory x3 WeaponShotScale"), Relics->GetSynergyProfile().WeaponShotScale, 2.f);
		Relics->ClearRelics();

		AddById(TEXT("RiptideComb"), 1);
		{
			const FDuckSynergyProfile P = Relics->GetSynergyProfile();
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
	// Modifiers alone no longer add a crescent. Echoing Armory does, and it must reach past the melee overlap.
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
		auto Swing = [&]()
		{
			DuckASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::Cooldown_Primary));
			DuckASC->AbilityInputTagPressed(DuckTags::Ability_Primary);
			DuckASC->AbilityInputTagReleased(DuckTags::Ability_Primary);
		};
		Swing();
		TestEqual(TEXT("Modifiers alone add no crescent"), CollectFriendlyProjectiles(Game).Num(), 0);
		if (auto* Data = FindRelic(Reg, TEXT("EchoArmory"))) RelicComp->AddRelic(Data, 1);
		Swing();
		const auto Shots = CollectFriendlyProjectiles(Game);
		TestEqual(TEXT("Echoing Armory adds one crescent per sword swing"), Shots.Num(), 1);
		for (auto* Shot : Shots)
		{
			TestTrue(TEXT("Wave velocity follows aim after deferred spawn"),
				FVector::DotProduct(Shot->MovementComp->Velocity.GetSafeNormal(), Aim) > 0.99);
		}
	}, 0.25f));
	QueueCapture(TEXT("first-swing.png"), 0.12f);
	ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, Target]()
	{
		TestTrue(TEXT("Crescent damages a target six metres away"),
			Target->IsValid() && Target->Get()->GetDuckAttributeSet()->GetHealth() < 5000.f);
	}, 0.40f));
	QueueCapture(TEXT("first-impact.png"), 0.01f);

	// 3A. Melee Character Identity (Aegis, Class 0) + melee-wave.png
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
		TestTrue(TEXT("Aegis 3rd melee swing unleashes Crescent Waves"), Waves.Num() >= 2);
		for (const ADuckProjectile* Wave : Waves)
		{
			TestTrue(TEXT("Melee synergy wave uses CrescentWave style"), Wave->VisualStyle == EDuckProjectileStyle::CrescentWave);
			TestTrue(TEXT("Melee synergy wave chills"), Wave->ChillDuration >= 1.f);
			TestTrue(TEXT("Melee synergy wave inherits BriarMirror SplitCount >= 2"), Wave->SplitCount >= 2);
			TestTrue(TEXT("Melee synergy wave inherits IronKnuckle BlastRadius >= 180"), Wave->ExplosionRadius >= 180.f);
			TestEqual(TEXT("Melee synergy wave enforces ProcCoefficient == 0 (no infinite loop)"), Wave->ProcCoefficient, 0.f);
		}
	}, 0.25f));
	QueueCapture(TEXT("melee-wave.png"), 0.08f);

	// =========================================================================
	// 3B. Ranged Character Identity (Strider, Class 1) + ranged-dash.png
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

		const TArray<ADuckProjectile*> PrimaryShots = CollectFriendlyProjectiles(Game);
		TestTrue(TEXT("Strider primary fires ranged projectile(s)"), PrimaryShots.Num() >= 1);
		for (const ADuckProjectile* Shot : PrimaryShots)
		{
			TestTrue(TEXT("Ranged primary inherits Pierce >= 1"), Shot->RemainingPierces >= 1);
			TestTrue(TEXT("Ranged primary inherits Bounce >= 1"), Shot->RemainingBounces >= 1);
			TestTrue(TEXT("Ranged primary inherits Split >= 2"), Shot->SplitCount >= 2);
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
				TestEqual(TEXT("Dash wave enforces ProcCoefficient == 0"), Proj->ProcCoefficient, 0.f);
			}
		}
		TestTrue(TEXT("Strider dash spawns piercing Gale Fan Crescent Waves"), DashWaveCount >= 2);
	}, 0.25f));
	QueueCapture(TEXT("ranged-dash.png"), 0.08f);

	// =========================================================================
	// 4. Orbitals and relic chill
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

		TestEqual(TEXT("2x AetherPrism readies 3 orbitals"), RelicComp->GetReadyOrbitalCount(), 3);
		TestEqual(TEXT("Hero replicates 3 ready orbitals"), Pawn->GetReplicatedOrbitalCount(), 3);

		const FVector Forward = Pawn->GetActorForwardVector().GetSafeNormal2D();
		const FVector BaseLoc = Pawn->GetActorLocation();
		ADuckEnemyCharacter* OrbTarget = SpawnDummyEnemy(Game, Reg, BaseLoc + Forward * 460.f, 5000.f);
		if (!TestNotNull(TEXT("OrbTarget"), OrbTarget)) return;

		// Launch all 3 ready orbiting Aether Prisms
		const bool bLaunched = RelicComp->TryLaunchReadyOrbitals(BaseLoc + FVector(0.f, 0.f, 45.f), Forward, OrbTarget);
		TestTrue(TEXT("TryLaunchReadyOrbitals succeeds"), bLaunched);
		TestEqual(TEXT("Orbitals consumed on launch"), RelicComp->GetReadyOrbitalCount(), 0);
		TestEqual(TEXT("Hero replicated orbitals updated to 0"), Pawn->GetReplicatedOrbitalCount(), 0);

		const TArray<ADuckProjectile*> Orbs = CollectFriendlyProjectiles(Game);
		TestEqual(TEXT("3 PrismOrb projectiles spawned"), Orbs.Num(), 3);
		for (const ADuckProjectile* Orb : Orbs)
		{
			TestTrue(TEXT("Orbital projectile uses PrismOrb style"), Orb->VisualStyle == EDuckProjectileStyle::PrismOrb);
			TestTrue(TEXT("Orbital projectile chills"), Orb->ChillDuration >= 1.f);
			TestEqual(TEXT("Orbital projectile enforces ProcCoefficient == 0"), Orb->ProcCoefficient, 0.f);
		}
		ClearProjectiles(Game);

		OrbTarget->ApplyRelicChill(0.f);
		TestFalse(TEXT("Zero chill does nothing"), OrbTarget->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		OrbTarget->ApplyRelicChill(1.f);
		TestTrue(TEXT("Relic chill applies State_Chilled"), OrbTarget->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Chilled));
		ClearEnemies(Game);
	}, 0.1f));

	// =========================================================================
	// 4B. Echoing Armory: every weapon fires its own shot from the real primary attack
	// =========================================================================
	struct FWeaponCase
	{
		int32 ClassIndex;
		const TCHAR* ClassId;
		const TCHAR* Weapon;	// Weapon to equip, or null for the hero's own
		EDuckWeaponKind Kind;
		EDuckProjectileStyle Style;
		int32 Shots;
		const TCHAR* Capture;
	};
	static const FWeaponCase WeaponCases[] = {
		{0, TEXT("Aegis"), nullptr, EDuckWeaponKind::Greatsword, EDuckProjectileStyle::CrescentWave, 3, TEXT("armory-sword.png")},
		{1, TEXT("Strider"), nullptr, EDuckWeaponKind::Carbine, EDuckProjectileStyle::Bolt, 1, TEXT("armory-carbine.png")},
		{2, TEXT("PyreSeer"), nullptr, EDuckWeaponKind::Staff, EDuckProjectileStyle::FallingStar, 1, TEXT("armory-staff.png")},
		{3, TEXT("UmbraBlade"), nullptr, EDuckWeaponKind::Scythe, EDuckProjectileStyle::VoidOrb, 1, TEXT("armory-scythe.png")},
		{4, TEXT("VerdantWarden"), nullptr, EDuckWeaponKind::Halberd, EDuckProjectileStyle::ThornSpike, 3, TEXT("armory-halberd.png")},
		// The weapon decides, not the hero.
		{0, TEXT("Aegis"), TEXT("Voidfang"), EDuckWeaponKind::Scythe, EDuckProjectileStyle::VoidOrb, 1, TEXT("armory-aegis-scythe.png")},
	};
	struct FWeaponCheck
	{
		TWeakObjectPtr<ADuckEnemyCharacter> Near;
		TWeakObjectPtr<ADuckEnemyCharacter> Side;
		float NearHealth = 0.f;
		float SideHealth = 0.f;
		double Gap = 0.;
		bool bSawStun = false;
	};
	for (const FWeaponCase& Case : WeaponCases)
	{
		auto Check = MakeShared<FWeaponCheck>();
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([WeakState, &Case]()
		{
			UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
			auto* Controller = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
			if (!Controller) return;
			ClearProjectiles(Game);
			ClearEnemies(Game);
			Controller->ServerSelectClassByIndex(Case.ClassIndex);
		}, 0.1f));
		ADD_LATENT_AUTOMATION_COMMAND(FDelayedFunctionLatentCommand([this, WeakState, &Case, Check]()
		{
			UWorld* Game = WeakState.IsValid() ? WeakState->GetWorld() : nullptr;
			auto* Controller = Game ? Cast<ADuckPlayerController>(Game->GetFirstPlayerController()) : nullptr;
			auto* PlayerState = Controller ? Controller->GetPlayerState<ADuckPlayerState>() : nullptr;
			auto* Pawn = Controller ? Cast<ADuckPlayerCharacter>(Controller->GetPawn()) : nullptr;
			auto* RelicComp = PlayerState ? PlayerState->GetRelicComponent() : nullptr;
			auto* DuckASC = PlayerState ? PlayerState->GetDuckASC() : nullptr;
			const auto* Reg = Game ? UDuckContentRegistry::Get(Game) : nullptr;
			const FString Label(Case.Capture);
			if (!TestTrue(Label + TEXT(" setup"), Pawn && RelicComp && DuckASC && Reg)) return;
			TestTrue(Label + TEXT(" hero"), PlayerState->GetSelectedClass() && PlayerState->GetSelectedClass()->ClassId == Case.ClassId);

			if (Case.Weapon)
			{
				for (UDuckItemData* Item : Reg->GetAllItems())
				{
					if (Item->Category == EDuckItemCategory::Weapon && Item->ItemId.ToString().Contains(Case.Weapon))
					{
						PlayerState->GetInventoryComponent()->EquipWeaponDirect(Item, 0);
						break;
					}
				}
			}
			TestTrue(Label + TEXT(" weapon kind"), RelicComp->GetWeaponKind() == Case.Kind);
			RelicComp->ClearRelics();
			if (auto* Data = FindRelic(Reg, TEXT("EchoArmory"))) RelicComp->AddRelic(Data, 1);

			const FVector Aim = Pawn->GetActorForwardVector().GetSafeNormal2D();
			const FVector Side = Pawn->GetActorRightVector().GetSafeNormal2D();
			Controller->SetControlRotation(FRotator(-6.f, Aim.Rotation().Yaw, 0.f));
			Check->Near = SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Aim * 700.f);
			Check->Side = SpawnDummyEnemy(Game, Reg, Pawn->GetActorLocation() + Aim * 780.f + Side * 200.f);
			if (!Check->Near.IsValid() || !Check->Side.IsValid()) return;
			for (auto* Enemy : {Check->Near.Get(), Check->Side.Get()})
			{
				// Let launches move them even though no AI is driving.
				Enemy->GetCharacterMovement()->bRunPhysicsWithNoController = true;
				Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
			}

			for (int32 Attack = 0; Attack < 3; ++Attack)
			{
				DuckASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(DuckTags::Cooldown_Primary));
				DuckASC->AbilityInputTagPressed(DuckTags::Ability_Primary);
				DuckASC->AbilityInputTagReleased(DuckTags::Ability_Primary);
			}

			// Keep only the relic's own shots (Proc 0), so later damage can only come from them.
			int32 Found = 0;
			for (ADuckProjectile* Shot : CollectFriendlyProjectiles(Game))
			{
				if (Shot->ProcCoefficient > 0.f)
				{
					Shot->Destroy();
					continue;
				}
				++Found;
				TestTrue(Label + TEXT(" shot style"), Shot->VisualStyle == Case.Style);
				if (Case.Kind == EDuckWeaponKind::Carbine) TestTrue(Label + TEXT(" bounces"), Shot->RemainingBounces >= 4);
			}
			TestEqual(Label + TEXT(" shots after three attacks"), Found, Case.Shots);
			Check->NearHealth = Check->Near->GetDuckAttributeSet()->GetHealth();
			Check->SideHealth = Check->Side->GetDuckAttributeSet()->GetHealth();
			Check->Gap = FVector::Dist2D(Check->Near->GetActorLocation(), Check->Side->GetActorLocation());
		}, 0.35f));
		QueueCapture(Case.Capture, 0.2f);
		// Stuns are short, so watch for them while the shot lands.
		const double Watch = 1.6;
		auto End = MakeShared<double>(0.);
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Check, End, Watch]()
		{
			const double Now = FPlatformTime::Seconds();
			if (*End == 0.) *End = Now + Watch;
			if (Check->Near.IsValid() && Check->Near->GetDuckASC()->HasMatchingGameplayTag(DuckTags::State_Stunned)) Check->bSawStun = true;
			return Now >= *End;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, &Case, Check]()
		{
			const FString Label(Case.Capture);
			if (!TestTrue(Label + TEXT(" targets alive"), Check->Near.IsValid() && Check->Side.IsValid())) return true;
			TestTrue(Label + TEXT(" hurts the aimed foe"), Check->Near->GetDuckAttributeSet()->GetHealth() < Check->NearHealth);
			if (Case.Kind == EDuckWeaponKind::Carbine || Case.Kind == EDuckWeaponKind::Staff || Case.Kind == EDuckWeaponKind::Scythe)
			{
				TestTrue(Label + TEXT(" reaches the second foe"), Check->Side->GetDuckAttributeSet()->GetHealth() < Check->SideHealth);
			}
			if (Case.Kind == EDuckWeaponKind::Scythe)
			{
				const double Gap = FVector::Dist2D(Check->Near->GetActorLocation(), Check->Side->GetActorLocation());
				TestTrue(FString::Printf(TEXT("%s pulls foes together (%.0f -> %.0f)"), *Label, Check->Gap, Gap), Gap < Check->Gap - 40.);
			}
			TestEqual(Label + TEXT(" stuns only with the halberd"), Check->bSawStun, Case.Kind == EDuckWeaponKind::Halberd);
			return true;
		}));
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
			{TEXT("EchoArmory"), 1},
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
		TestTrue(TEXT("Sandbox showcase activates full weave"), Profile.HasAnyTrigger() && Profile.HasAnyModifier() && Profile.WeaponShotScale > 0.f);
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
